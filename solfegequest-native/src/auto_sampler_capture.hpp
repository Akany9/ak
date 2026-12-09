// Auto-échantillonneur : pilote un instrument virtuel externe (Standalone) par la sortie MIDI, enregistre ce qu'il
// joue (boucle de retour WASAPI sous Windows) et fabrique une banque .sqbank v2 autonome et déterministe.
//
//   1. plan : notes lowNote..highNote par pas « step », couches de vélocité, tenue 2,0 s + relâchement 1,2 s ;
//   2. tampon de capture préalloué (aucune allocation dans le fil audio), compteur de trames atomique ;
//   3. horloge = trames capturées : chaque note part à une trame précise de l'enregistrement ;
//   4. normalisation globale (−1 dBFS, même gain pour toutes les notes : les couches restent proportionnées),
//      découpage (wav_auto_slicer), hauteurs de référence = notes jouées, écriture atomique.
//
// Le moteur est indépendant du matériel (interfaces NoteSink / Recorder) : le test l'exerce avec un synthétiseur
// simulé ; sqbank_packer --capture-midi le branche sur MidiOutPort et miniaudio (définir SQ_CAPTURE_MINIAUDIO et
// inclure miniaudio.h avant ce fichier).
#pragma once
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <thread>
#include <vector>

#include "core/wav_auto_slicer.hpp"

namespace audio::capture {

struct Plan {
    int lowNote = 40, highNote = 76, step = 3;
    std::vector<int> velocities{100};
    double holdSec = 2.0, releaseSec = 1.2;
    double preRollSec = 0.5, tailSec = 0.8;
    uint32_t rate = 48000;
    int channels = 2;
    int midiChannel = 0;
    double normalizeDb = -1.0;
    struct Ev { double t; int note, vel; bool on; };
    std::vector<Ev> events() const {
        std::vector<Ev> e;
        double t = preRollSec;
        for (int n = lowNote; n <= highNote; n += std::max(1, step))
            for (int v : velocities) {
                e.push_back({t, n, v, true});
                e.push_back({t + holdSec, n, 0, false});
                t += holdSec + releaseSec;
            }
        return e;
    }
    std::vector<int> playedNotes() const {
        std::vector<int> r;
        for (auto& e : events()) if (e.on) r.push_back(e.note);
        return r;
    }
    double totalSec() const {
        auto e = events();
        return (e.empty() ? preRollSec : e.back().t + releaseSec) + tailSec;
    }
};

struct NoteSink {
    virtual ~NoteSink() = default;
    virtual void noteOn(int channel, int note, int vel) = 0;
    virtual void noteOff(int channel, int note) = 0;
    virtual void allNotesOff(int channel) = 0;
};

// Enregistreur : remplit un tampon préalloué ; frames() progresse depuis le fil audio.
struct Recorder {
    virtual ~Recorder() = default;
    virtual bool start(uint32_t rate, int channels, size_t maxFrames, std::string& err) = 0;
    virtual size_t frames() const = 0;
    virtual void stop() = 0;
    virtual const std::vector<float>& data() const = 0;   // entrelacé, [−1, 1]
    virtual double elapsedSec() const = 0;                 // horloge de l'enregistrement
    virtual void waitMs(double ms) { std::this_thread::sleep_for(std::chrono::microseconds(int64_t(ms * 1000))); }
};

struct Result {
    std::string error, report;
    size_t frames = 0;
    double gainDb = 0;
    slicer::Result slice;
};

inline Result run(const Plan& P, NoteSink& midi, Recorder& rec, const std::filesystem::path& out,
                  const std::function<void(const std::string&)>& progress = {}) {
    Result R;
    auto events = P.events();
    if (events.empty()) { R.error = "aucune note à jouer"; return R; }
    size_t maxFrames = size_t(std::ceil((P.totalSec() + 2.0) * P.rate));
    if (!rec.start(P.rate, P.channels, maxFrames, R.error)) return R;
    const size_t total = size_t(P.totalSec() * P.rate);
    int played = 0, count = int(events.size() / 2);
    auto waitUntil = [&](size_t frame) {
        double t = double(frame) / P.rate;
        while (rec.elapsedSec() < t) rec.waitMs(std::clamp((t - rec.elapsedSec()) * 500.0, 0.2, 5.0));
    };
    for (auto& e : events) {
        waitUntil(size_t(e.t * P.rate));
        if (e.on) {
            midi.noteOn(P.midiChannel, e.note, e.vel);
            ++played;
            if (progress) progress("note " + std::to_string(played) + "/" + std::to_string(count) + " : " + std::to_string(e.note) + " vél. " + std::to_string(e.vel));
        } else midi.noteOff(P.midiChannel, e.note);
    }
    waitUntil(total);
    midi.allNotesOff(P.midiChannel);
    rec.stop();
    const auto& d = rec.data();
    size_t frames = std::min(rec.frames(), d.size() / size_t(P.channels));
    R.frames = frames;
    if (frames < size_t(P.rate)) { R.error = "capture trop courte (" + std::to_string(frames) + " trames)"; return R; }
    // normalisation globale
    float peak = 0;
    for (size_t i = 0; i < frames * size_t(P.channels); ++i) peak = std::max(peak, std::fabs(d[i]));
    if (peak < 1e-5f) { R.error = "silence capturé : l'instrument externe reçoit-il le port MIDI, et joue-t-il sur la sortie audio par défaut ?"; return R; }
    double gain = std::pow(10.0, P.normalizeDb / 20.0) / peak;
    R.gainDb = 20 * std::log10(gain);
    std::vector<int16_t> pcm(frames * size_t(P.channels));
    for (size_t i = 0; i < pcm.size(); ++i) pcm[i] = int16_t(std::lround(std::clamp(d[i] * gain, -1.0, 1.0) * 32767.0));
    slicer::Params sp;
    sp.expectedNotes = P.playedNotes();
    R.slice = slicer::sliceToBank(pcm, P.channels, P.rate, out, sp);
    R.error = R.slice.error;
    char head[160];
    std::snprintf(head, sizeof head, "capture : %.2f s, %d canaux, %u Hz, gain de normalisation %+.1f dB\n", frames / double(P.rate), P.channels, P.rate, R.gainDb);
    R.report = head + R.slice.report;
    return R;
}

#ifdef SQ_CAPTURE_MINIAUDIO
// Enregistreur miniaudio : boucle de retour WASAPI (Windows), sinon entrée par défaut (p. ex. moniteur PulseAudio).
class MaRecorder : public Recorder {
public:
    bool loopback = true;
    std::string deviceInfo;
    bool start(uint32_t rate, int channels, size_t maxFrames, std::string& err) override {
        buf_.assign(maxFrames * size_t(channels), 0.f);   // préallocation (le rappel audio n'alloue jamais)
        cap_ = maxFrames;
        ch_ = channels;
        n_.store(0);
        ma_device_type type = ma_device_type_capture;
#ifdef _WIN32
        if (loopback) type = ma_device_type_loopback;
#endif
        ma_device_config cfg = ma_device_config_init(type);
        cfg.capture.format = ma_format_f32;
        cfg.capture.channels = ma_uint32(channels);
        cfg.sampleRate = rate;
        cfg.dataCallback = &MaRecorder::cb;
        cfg.pUserData = this;
        ma_backend backends[] = {ma_backend_wasapi};
        ma_result r;
#ifdef _WIN32
        r = ma_device_init_ex(loopback ? backends : nullptr, loopback ? 1 : 0, nullptr, &cfg, &dev_);
#else
        (void)backends;
        r = ma_device_init(nullptr, &cfg, &dev_);
#endif
        if (r != MA_SUCCESS) { err = std::string("périphérique de capture : ") + ma_result_description(r); return false; }
        deviceInfo = dev_.capture.name;
        rate_ = rate;
        t0_ = std::chrono::steady_clock::now();
        if (ma_device_start(&dev_) != MA_SUCCESS) { ma_device_uninit(&dev_); err = "démarrage de la capture impossible"; return false; }
        running_ = true;
        return true;
    }
    size_t frames() const override { return n_.load(std::memory_order_acquire); }
    double elapsedSec() const override { return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0_).count(); }
    void stop() override {
        if (!running_) return;
        ma_device_uninit(&dev_);
        running_ = false;
        // silence final non délivré par la boucle de retour : complété jusqu'à l'horloge
        size_t want = std::min(cap_, size_t(elapsedSec() * rate_)), n = n_.load();
        if (want > n) { std::fill_n(buf_.data() + n * size_t(ch_), (want - n) * size_t(ch_), 0.f); n_.store(want); }
    }
    const std::vector<float>& data() const override { return buf_; }
    ~MaRecorder() override { stop(); }

private:
    ma_device dev_{};
    bool running_ = false;
    std::vector<float> buf_;
    size_t cap_ = 0;
    int ch_ = 2;
    std::atomic<size_t> n_{0};
    uint32_t rate_ = 48000;
    std::chrono::steady_clock::time_point t0_;
    static void cb(ma_device* d, void*, const void* in, ma_uint32 count) {
        auto* self = static_cast<MaRecorder*>(d->pUserData);
        size_t n = self->n_.load(std::memory_order_relaxed);
        // la boucle de retour WASAPI ne délivre rien pendant les silences : on comble l'écart avec l'horloge
        // (au-delà de 100 ms de retard) pour garder l'enregistrement aligné sur les notes envoyées
        double el = std::chrono::duration<double>(std::chrono::steady_clock::now() - self->t0_).count();
        size_t expect = size_t(el * self->rate_);
        if (expect > n + count + self->rate_ / 10) {
            size_t gap = std::min(expect - n - count, self->cap_ - std::min(self->cap_, n));
            std::fill_n(self->buf_.data() + n * size_t(self->ch_), gap * size_t(self->ch_), 0.f);
            n += gap;
        }
        size_t k = std::min<size_t>(count, self->cap_ - std::min(self->cap_, n));
        if (k && in) std::copy_n(static_cast<const float*>(in), k * size_t(self->ch_), self->buf_.data() + n * size_t(self->ch_));
        else if (k) std::fill_n(self->buf_.data() + n * size_t(self->ch_), k * size_t(self->ch_), 0.f);
        self->n_.store(n + k, std::memory_order_release);
    }
};
#endif

}  // namespace audio::capture

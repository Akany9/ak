// Test bout en bout de l'auto-slicer : WAV synthétique (6 notes × 2 vélocités, timbres riches en harmoniques,
// séparées par des silences) → tranches → hauteurs → couches → .sqbank v2 → MappedSoundBank → contrôles :
//   nombre de zones, notes racines, couverture [0..127] sans trou pour chaque couche, PCM relu à l'identique,
//   lecture par PolyphonicSampler pendant qu'un second fil lit la télémétrie (TSan).
#include <atomic>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <random>
#include <thread>
#include <vector>

#include "ncw_decoder.hpp"
#include "smf.hpp"
#include "sqbank_loader.hpp"
#include "voice_engine.hpp"
#include "wav_auto_slicer.hpp"

namespace fs = std::filesystem;

static int fails = 0;
#define CHECK(c, ...)                                   \
    do {                                                \
        if (!(c)) {                                     \
            std::fprintf(stderr, "[ECHEC] " __VA_ARGS__); \
            std::fputc('\n', stderr);                   \
            ++fails;                                    \
        }                                               \
    } while (0)

int main() {
    const uint32_t rate = 44100;
    const int ch = 2;
    const int notes[6] = {40, 45, 52, 57, 64, 76};
    const float amps[2] = {0.22f, 0.85f};
    std::vector<int16_t> pcm;
    std::vector<std::pair<size_t, size_t>> truth;   // (début, fin) de chaque note en trames
    std::mt19937 rng(7);
    auto silence = [&](double s) { pcm.insert(pcm.end(), size_t(s * rate) * ch, 0); };
    silence(0.3);
    for (int n : notes)
        for (float a : amps) {
            double f = 440.0 * std::pow(2.0, (n - 69) / 12.0);
            size_t len = size_t(0.9 * rate), start = pcm.size() / ch;
            for (size_t i = 0; i < len; ++i) {
                double t = double(i) / rate;
                double env = std::exp(-2.5 * t) * std::min(1.0, t / 0.003) * std::min(1.0, double(len - i) / (0.02 * rate));
                double x = std::sin(2 * M_PI * f * t) + 0.5 * std::sin(4 * M_PI * f * t) + 0.25 * std::sin(6 * M_PI * f * t + 0.3);
                for (int c = 0; c < ch; ++c) {
                    double v = a * env * x / 1.6 * (c ? 0.9 : 1.0);
                    pcm.push_back(int16_t(std::lround(std::clamp(v, -1.0, 1.0) * 32767)));
                }
            }
            truth.push_back({start, start + len});
            silence(0.6);
        }
    // WAV en mémoire, écrit puis relu par le décodeur du noyau (même chemin que l'outil)
    fs::path dir = fs::temp_directory_path() / ("sq_slicer_" + std::to_string(rng()));
    fs::create_directories(dir);
    fs::path wav = dir / "bounce.wav", bankPath = dir / "test.sqbank";
    {
        std::string d;
        auto u32 = [&](uint32_t x) { for (int i = 0; i < 4; ++i) d += char((x >> (8 * i)) & 0xff); };
        auto u16 = [&](uint16_t x) { d += char(x & 0xff); d += char(x >> 8); };
        uint32_t bytes = uint32_t(pcm.size() * 2);
        d += "RIFF"; u32(36 + bytes); d += "WAVEfmt "; u32(16); u16(1); u16(ch); u32(rate); u32(rate * ch * 2); u16(ch * 2); u16(16);
        d += "data"; u32(bytes);
        d.append(reinterpret_cast<const char*>(pcm.data()), pcm.size() * 2);
        std::ofstream(wav, std::ios::binary).write(d.data(), std::streamsize(d.size()));
    }
    audio::import::AudioSampleBuffer b = audio::import::loadAudioFile(wav);
    CHECK(b.interleaved == pcm, "WAV relu différent de la source");

    audio::slicer::Result r = audio::slicer::sliceToBank(b.interleaved, b.channels, b.sampleRate, bankPath);
    std::fputs(r.report.c_str(), stdout);
    CHECK(r.error.empty(), "erreur d'empaquetage : %s", r.error.c_str());
    CHECK(r.slices.size() == 12, "12 tranches attendues, %zu trouvées", r.slices.size());
    CHECK(!fs::exists(fs::path(bankPath.string() + ".tmp")), "fichier temporaire laissé en place");

    audio::bank::MappedSoundBank bank(bankPath);
    auto zones = bank.zones();
    CHECK(zones.size() == 12, "12 zones attendues, %zu", zones.size());
    // notes racines : chaque note attendue présente deux fois (deux couches)
    for (int n : notes) {
        int count = 0;
        for (auto& z : zones) count += z.rootNote == n;
        CHECK(count == 2, "note %d : %d zone(s) au lieu de 2", n, count);
    }
    // couverture : pour chaque (note, vélocité 1..127), exactement une zone ; notes 0..127 sans trou
    for (int note = 0; note < 128; ++note)
        for (int vel = 1; vel < 128; ++vel) {
            int hit = 0;
            for (auto& z : zones) hit += z.covers(uint8_t(note)) && vel >= z.lowVel && vel <= z.highVel;
            if (hit != 1) { CHECK(false, "note %d vélocité %d couverte %d fois", note, vel, hit); note = 128; break; }
        }
    // couche forte = prise la plus forte
    for (auto& z : zones) {
        bool loud = z.lowVel > 1;
        for (auto& s : r.slices)
            if (s.rootNote == z.rootNote && (s.peak > 0.5f) != loud && s.lowVel == z.lowVel) CHECK(false, "couche de vélocité incohérente (note %d)", z.rootNote);
    }
    // PCM : préchargement + trames décodées = tranche source (hors fondu final de 5 ms)
    size_t fade = size_t(0.005 * rate);
    for (size_t zi = 0; zi < zones.size(); ++zi) {
        auto& z = zones[zi];
        auto& s = r.slices[zi];
        std::vector<int16_t> dec;
        auto pre = bank.getPreloadBuffer(z);
        dec.assign(pre.begin(), pre.end());
        for (uint32_t f = 0; f < z.compressedFrameCount; ++f) {
            std::array<int16_t, audio::codec::FRAME_SLOTS> blk{};
            size_t used = 0;
            bool ok = audio::codec::decodeFrameSelfDelimited(bank.getCompressedFrame(z, f), blk, used);
            CHECK(ok, "trame %u de la zone %zu illisible", f, zi);
            dec.insert(dec.end(), blk.begin(), blk.end());
        }
        dec.resize(size_t(z.totalFrames) * z.channels);
        size_t cmp = (z.totalFrames - fade) * z.channels;
        CHECK(std::memcmp(dec.data(), pcm.data() + s.begin * ch, cmp * 2) == 0, "PCM de la zone %zu différent", zi);
        // la tranche englobe bien la note (pré-attaque de 2 ms, fin après la queue)
        // la tranche commence 2 ms avant l'attaque et ne laisse de côté, en fin de note, que des échantillons sous −65 dBFS
        bool inside = false;
        const int16_t quiet = int16_t(std::lround(std::pow(10.0, -65.0 / 20) * 32768));
        for (auto& [a, e] : truth) {
            if (!(s.begin <= a && a - s.begin <= size_t(0.003 * rate) + 1)) continue;
            bool tailQuiet = true;
            for (size_t i = s.end; i < e; ++i)
                for (int c = 0; c < ch; ++c) tailQuiet &= std::abs(pcm[i * ch + size_t(c)]) <= quiet;
            inside = tailQuiet && s.end > a + size_t(0.5 * rate);
        }
        CHECK(inside, "tranche %zu mal placée (%zu–%zu)", zi, s.begin, s.end);
    }
    // lecture par l'échantillonneur du noyau, télémétrie lue en parallèle
    audio::engine::PolyphonicSampler smp;
    smp.setSampleRate(48000);
    smp.setSoundBank(&bank, 0);
    audio::engine::TelemetryTripleBuffer tel;
    std::atomic<bool> stop{false};
    std::atomic<int> seen{0};
    std::thread ui([&] {
        audio::engine::EngineTelemetryFrame f;
        while (!stop.load(std::memory_order_relaxed)) {
            tel.snapshot(f);
            if (f.activeCount > 0) seen.fetch_add(1, std::memory_order_relaxed);
            std::this_thread::yield();
        }
    });
    std::vector<float> L(256), R(256);
    double energy = 0;
    bool finite = true;
    smp.noteOn(60, 100);
    smp.noteOn(43, 30);
    for (int blk = 0; blk < 400; ++blk) {
        if (blk == 200) smp.allNotesOff();
        smp.processAudio(L, R);
        for (size_t i = 0; i < L.size(); ++i) {
            energy += double(L[i]) * L[i] + double(R[i]) * R[i];
            finite &= std::isfinite(L[i]) && std::isfinite(R[i]);
        }
        auto& f = tel.writeBuffer();
        smp.fillTelemetry(f);
        tel.publish();
    }
    stop = true;
    ui.join();
    CHECK(finite, "échantillons non finis");
    CHECK(energy > 1.0, "aucun son produit par l'échantillonneur (énergie %g)", energy);
    CHECK(seen.load() > 0, "télémétrie jamais vue active");
    // MIDI de calibration : écrit puis relu
    {
        audio::smf::Writer w(480);
        w.tempo(0, 120);
        w.noteOn(0, 0, 40, 45);
        w.noteOff(2400, 0, 40);
        fs::path mid = dir / "c.mid";
        CHECK(w.save(mid).empty(), "écriture MIDI");
        auto F = audio::smf::readFile(mid);
        CHECK(F.error.empty() && F.tracks.size() == 1 && F.tracks[0].notes.size() == 1, "relecture MIDI");
        if (F.tracks.size() == 1 && F.tracks[0].notes.size() == 1)
            CHECK(std::fabs(F.tracks[0].notes[0].secs - 2.5) < 1e-9 && F.tracks[0].notes[0].vel == 45, "durée / vélocité MIDI");
    }
    std::error_code ec;
    fs::remove_all(dir, ec);
    if (fails) { std::fprintf(stderr, "%d échec(s)\n", fails); return 1; }
    std::printf("[OK] auto-slicer : 12 zones, notes et couverture exactes, PCM identique, lecture et télémétrie\n");
    return 0;
}

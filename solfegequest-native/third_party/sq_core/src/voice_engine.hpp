#pragma once
#include "dpcm_rice_codec.hpp"
#include "sqbank_loader.hpp"
#include "voice_telemetry.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <span>

namespace audio::engine {

constexpr size_t MAX_VOICES = 64;
static_assert(MAX_VOICES == TELEMETRY_MAX_VOICES, "la telemetrie doit couvrir toutes les voix");

class Voice {
public:
    const bank::SampleZone* zone() const noexcept { return zone_; }
    bool active() const noexcept { return active_; }
    float env() const noexcept { return env_; }
    uint64_t age() const noexcept { return age_; }
    uint8_t note() const noexcept { return note_; }

    void start(const bank::MappedSoundBank* bk, const bank::SampleZone* z,
               std::span<const int16_t> preload, uint8_t note,
               double increment, float gain, double hostRate) noexcept {
        bank_ = bk; zone_ = z; preload_ = preload; note_ = note; inc_ = increment;
        channels_ = (z->channels == 2) ? 2 : 1;
        framesPerBlock_ = codec::FRAME_SLOTS / channels_;
        pos_ = 0.0; env_ = 0.0f; peak_ = gain;
        // Pas d'enveloppe en millisecondes reelles, independant de la frequence hote.
        attackStep_ = gain / float(0.002 * hostRate);
        releaseStep_ = gain / float(double(z->releaseMs()) * 0.001 * hostRate);
        cacheValid_ = false; curBlock_ = UINT32_MAX;
        blocks_ = z->compressedFrameCount;
        stage_ = Stage::Attack; active_ = true; age_ = 0; sustainedByPedal_ = false;
    }

    void release() noexcept { if (active_) { stage_ = Stage::Release; sustainedByPedal_ = false; } }
    // Pédale de sustain : la voix ignore son note-off et reste tenue jusqu'au relâchement de la pédale.
    void holdByPedal() noexcept { if (active_ && stage_ != Stage::Release) sustainedByPedal_ = true; }
    bool sustainedByPedal() const noexcept { return sustainedByPedal_; }
    bool releasing() const noexcept { return stage_ == Stage::Release; }

    // Avance d'une frame et produit les deux canaux (mono duplique en L/R).
    void render(float& l, float& r) noexcept {
        l = r = 0.0f;
        if (!active_ || !zone_) return;
        if (stage_ == Stage::Attack) {
            env_ += attackStep_;
            if (env_ >= peak_) { env_ = peak_; stage_ = Stage::Sustain; }
        } else if (stage_ == Stage::Release) {
            env_ -= releaseStep_;
            if (env_ <= 0.0f) { env_ = 0.0f; active_ = false; return; }
        }
        ++age_;
        const float s0 = interp(0);
        const float s1 = (channels_ == 2) ? interp(1) : s0;
        l = s0 * env_;
        r = s1 * env_;
        pos_ += inc_;
        if (zone_->loopMode == 1 && zone_->loopEndFrame > zone_->loopStartFrame &&
            pos_ >= double(zone_->loopEndFrame))
            pos_ -= double(zone_->loopEndFrame - zone_->loopStartFrame);
        else if (pos_ >= double(zone_->totalFrames))
            active_ = false;
    }

private:
    enum class Stage : uint8_t { Attack, Sustain, Release };

    // p est exprime en frames PAR CANAL.
    float raw(double p, size_t ch) const noexcept {
        if (p < 0.0) return 0.0f;
        if (p < double(bank::PRELOAD_SAMPLES)) {
            const size_t slot = size_t(p) * channels_ + ch;
            return slot < preload_.size() ? float(preload_[slot]) / 32768.0f : 0.0f;
        }
        const double rel = p - double(bank::PRELOAD_SAMPLES);
        const uint32_t blk = uint32_t(rel) / uint32_t(framesPerBlock_);
        const size_t off = size_t(rel) % framesPerBlock_;
        if (!cacheFor(blk) || off >= framesInBlock_) return 0.0f;
        return float(deint_[ch][off]) / 32768.0f;
    }

    float interp(size_t ch) const noexcept {
        const float a = raw(pos_, ch);
        const float b = raw(pos_ + 1.0, ch);
        const float t = float(pos_ - double(size_t(pos_)));
        return a + (b - a) * t;
    }

    bool cacheFor(uint32_t blk) const noexcept {
        if (cacheValid_ && curBlock_ == blk) return true;
        cacheValid_ = false;
        if (!bank_ || !zone_ || blk >= blocks_) return false;

        auto src = bank_->getCompressedFrame(*zone_, blk);
        if (src.empty()) return false;
        size_t used = 0;
        if (!codec::decodeFrameSelfDelimited(src, staging_, used)) return false;

        const size_t compressedTotalFrames =
            (size_t(zone_->totalFrames) > bank::PRELOAD_SAMPLES)
                ? (size_t(zone_->totalFrames) - bank::PRELOAD_SAMPLES) : 0;
        if (size_t(blk) * framesPerBlock_ >= compressedTotalFrames) return false;
        framesInBlock_ = std::min(framesPerBlock_, compressedTotalFrames - size_t(blk) * framesPerBlock_);

        if (channels_ == 1) {
            std::memcpy(deint_[0].data(), staging_.data(), framesInBlock_ * sizeof(int16_t));
        } else {
            // Une frontiere de canal ne doit jamais etre traversee en stereo.
            for (size_t f = 0; f < framesInBlock_; ++f)
                for (size_t c = 0; c < channels_; ++c)
                    deint_[c][f] = staging_[f * channels_ + c];
        }
        curBlock_ = blk;
        cacheValid_ = true;
        return true;
    }

    const bank::MappedSoundBank* bank_ = nullptr;
    const bank::SampleZone* zone_ = nullptr;
    std::span<const int16_t> preload_{};
    mutable std::array<int16_t, codec::FRAME_SLOTS> staging_{};
    mutable std::array<std::array<int16_t, codec::FRAME_SLOTS>, 2> deint_{};
    mutable uint32_t curBlock_ = UINT32_MAX;
    mutable size_t framesInBlock_ = 0;
    mutable bool cacheValid_ = false;
    size_t channels_ = 1;
    size_t framesPerBlock_ = codec::FRAME_SLOTS;
    uint32_t blocks_ = 0;
    uint8_t note_ = 0;
    double pos_ = 0.0, inc_ = 1.0;
    float env_ = 0.0f, peak_ = 1.0f, attackStep_ = 1.0f, releaseStep_ = 1.0f;
    Stage stage_ = Stage::Attack;
    bool active_ = false;
    bool sustainedByPedal_ = false;
    uint64_t age_ = 0;
};

class PolyphonicSampler {
public:
    void setSampleRate(double sr) noexcept { rate_ = sr > 0.0 ? sr : 48000.0; }

    void setSoundBank(const bank::MappedSoundBank* bk, uint8_t instrumentId) {
        bank_ = bk;
        if (bank_) lookup_.build(instrumentId, bank_->zones());
    }

    void noteOn(uint8_t note, uint8_t vel) noexcept {
        if (!bank_) return;
        const bank::SampleZone* z = lookup_.find(note, vel);
        if (!z) return;
        Voice* v = allocate();
        if (!v) return;
        const double ratio = double(bank_->header().sampleRate) / rate_;
        const double inc = ratio * std::pow(2.0, (double(note) - double(z->rootNote)) / 12.0);
        float gain = (float(vel) / 127.0f) * (float(vel) / 127.0f);
        if (z->velMode() == 2) gain = 0.15f + 0.85f * std::pow(float(vel) / 127.0f, 1.6f);   // une seule nuance
        if (z->velMode() == 1) {   // couches de nuances : le timbre vient de la couche, gain doux à l'intérieur
            const float span = float(std::max(1, int(z->highVel) - int(z->lowVel)));
            const float t = std::clamp((float(vel) - float(z->lowVel)) / span, 0.0f, 1.0f);
            gain = 0.62f + 0.38f * t;
        }
        v->start(bank_, z, bank_->getPreloadBuffer(*z), note, inc, gain, rate_);
    }

    void noteOff(uint8_t note) noexcept {
        for (Voice& v : voices_)
            if (v.active() && v.note() == note && !v.releasing()) {
                if (sustainPedal_) v.holdByPedal();   // CC 64 enfoncé : la voix reste tenue
                else v.release();
            }
    }

    // Contrôleurs : 64 = pédale de sustain (≥ 64 enfoncée) ; 120 / 123 = tout couper.
    void controlChange(uint8_t cc, uint8_t value) noexcept {
        if (cc == 64) {
            const bool down = value >= 64;
            if (sustainPedal_ && !down)
                for (Voice& v : voices_)
                    if (v.active() && v.sustainedByPedal()) v.release();
            sustainPedal_ = down;
        } else if (cc == 120 || cc == 123) {
            allNotesOff();
        }
    }
    bool sustainPedal() const noexcept { return sustainPedal_; }

    void allNotesOff() noexcept {
        sustainPedal_ = false;
        for (Voice& v : voices_) v.release();
    }

    void processAudio(std::span<float> left, std::span<float> right) noexcept {
        std::fill(left.begin(), left.end(), 0.0f);
        std::fill(right.begin(), right.end(), 0.0f);
        for (Voice& v : voices_) {
            if (!v.active()) continue;
            for (size_t i = 0; i < left.size(); ++i) {
                float l = 0.0f, r = 0.0f;
                v.render(l, r);
                left[i] += l;
                right[i] += r;
            }
        }
    }

    void fillTelemetry(EngineTelemetryFrame& f) const noexcept {
        uint32_t n = 0;
        for (size_t i = 0; i < voices_.size(); ++i) {
            const Voice& v = voices_[i];
            f.voices[i].note = v.active() ? v.note() : 0;
            f.voices[i].active = v.active() ? 1 : 0;
            f.voices[i].pad = 0;
            f.voices[i].env = v.active() ? v.env() : 0.0f;
            if (v.active()) ++n;
        }
        f.activeCount = n;
    }

private:
    Voice* allocate() noexcept {
        for (Voice& v : voices_) if (!v.active()) return &v;
        Voice* oldest = nullptr;
        for (Voice& v : voices_) if (!oldest || v.age() > oldest->age()) oldest = &v;
        return oldest;
    }

    std::array<Voice, MAX_VOICES> voices_{};
    bank::InstrumentLookupTable lookup_{};
    const bank::MappedSoundBank* bank_ = nullptr;
    double rate_ = 48000.0;
    bool sustainPedal_ = false;
};

} // namespace audio::engine

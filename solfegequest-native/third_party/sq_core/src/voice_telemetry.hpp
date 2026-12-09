#pragma once
#include <array>
#include <atomic>
#include <cstdint>

namespace audio::engine {

constexpr size_t TELEMETRY_MAX_VOICES = 64;

struct VoiceStateSnapshot {
    uint8_t note = 0;
    uint8_t active = 0;
    uint16_t pad = 0;
    float env = 0.0f;
};
static_assert(sizeof(VoiceStateSnapshot) == 8);

struct EngineTelemetryFrame {
    std::array<VoiceStateSnapshot, TELEMETRY_MAX_VOICES> voices{};
    uint32_t activeCount = 0;
    float peakLeft = 0.0f;
    float peakRight = 0.0f;
    char detectedChord[32] = {};   // accord reconnu sur les notes actives (« Am/E »), vide sinon
    int8_t keySignature = 0;       // armure courante (−7…+7)
};

// Triple-buffer SPSC wait-free: l'audio n'attend jamais, l'UI lit toujours un
// etat complet et coherent. writeIdx_/readIdx_/state_ sont isoles sur des
// lignes de cache distinctes pour eviter le false sharing entre threads.
class TelemetryTripleBuffer {
public:
    EngineTelemetryFrame& writeBuffer() noexcept { return buffers_[writeIdx_]; }

    void publish() noexcept {
        const uint8_t prev = state_.exchange(uint8_t(writeIdx_ | kNewDataBit), std::memory_order_acq_rel);
        writeIdx_ = prev & 0x03u;
    }

    // Copie explicite: le slot lu peut devenir la cible d'ecriture de l'audio
    // des le prochain publish() - une reference serait donc pendante.
    void snapshot(EngineTelemetryFrame& out) noexcept {
        const uint8_t current = state_.load(std::memory_order_acquire);
        if (current & kNewDataBit) {
            const uint8_t prev = state_.exchange(readIdx_, std::memory_order_acq_rel);
            readIdx_ = prev & 0x03u;
        }
        out = buffers_[readIdx_];
    }

private:
    static constexpr uint8_t kNewDataBit = 0x04u;
    alignas(64) std::array<EngineTelemetryFrame, 3> buffers_{};
    alignas(64) uint8_t writeIdx_ = 0;   // thread audio uniquement
    alignas(64) uint8_t readIdx_ = 1;    // thread UI uniquement
    alignas(64) std::atomic<uint8_t> state_{2};
};

} // namespace audio::engine

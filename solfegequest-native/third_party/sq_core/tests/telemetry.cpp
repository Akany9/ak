#include "voice_telemetry.hpp"
#include <atomic>
#include <cassert>
#include <chrono>
#include <cstdint>
#include <iostream>
#include <thread>

using namespace audio::engine;

int main() {
    TelemetryTripleBuffer buf;
    std::atomic<bool> stop{false};

    std::thread producer([&] {
        uint32_t n = 0;
        while (!stop.load(std::memory_order_relaxed)) {
            auto& f = buf.writeBuffer();
            f.activeCount = n % (TELEMETRY_MAX_VOICES + 1);
            for (uint32_t i = 0; i < f.activeCount; ++i)
                f.voices[i] = {uint8_t(n % 128), 1, 0, float(n % 100) / 100.0f};
            buf.publish();
            ++n;
            std::this_thread::sleep_for(std::chrono::microseconds(500));
        }
    });

    EngineTelemetryFrame snap;
    uint64_t checked = 0;
    const auto tStart = std::chrono::steady_clock::now();
    while (std::chrono::steady_clock::now() - tStart < std::chrono::milliseconds(300)) {
        buf.snapshot(snap);
        assert(snap.activeCount <= TELEMETRY_MAX_VOICES);
        for (uint32_t v = 0; v < snap.activeCount; ++v) {
            assert(snap.voices[v].note < 128);
            assert(snap.voices[v].env >= 0.0f && snap.voices[v].env <= 1.0f);
        }
        ++checked;
        std::this_thread::sleep_for(std::chrono::milliseconds(8));
    }

    stop.store(true, std::memory_order_relaxed);
    producer.join();

    if (checked < 5) {
        std::cerr << "[ECHEC] trop peu de snapshots verifies (" << checked << ")\n";
        return 1;
    }
    std::cout << "[OK] TelemetryTripleBuffer: " << checked << " snapshots valides, aucune incoherence.\n";
    return 0;
}

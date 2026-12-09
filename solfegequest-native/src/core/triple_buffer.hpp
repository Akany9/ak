// Triple tampon sans verrou (un écrivain : fil audio, un lecteur : fil de l'interface), aligné sur 64 octets.
// L'écrivain remplit writeBuffer() puis publish() ; le lecteur copie la dernière trame publiée avec snapshot().
#pragma once
#include <array>
#include <atomic>
#include <cstdint>

namespace sq {

template <class T>
class TripleBuffer {
public:
    T& writeBuffer() noexcept { return buf_[w_].v; }
    void publish() noexcept {
        const uint8_t prev = state_.exchange(uint8_t(w_ | kNew), std::memory_order_acq_rel);
        w_ = prev & 3u;
    }
    void snapshot(T& out) noexcept {
        if (state_.load(std::memory_order_acquire) & kNew) {
            const uint8_t prev = state_.exchange(r_, std::memory_order_acq_rel);
            r_ = prev & 3u;
        }
        out = buf_[r_].v;
    }

private:
    static constexpr uint8_t kNew = 4;
    struct alignas(64) Slot { T v{}; };
    std::array<Slot, 3> buf_{};
    alignas(64) uint8_t w_ = 0;
    alignas(64) uint8_t r_ = 1;
    alignas(64) std::atomic<uint8_t> state_{2};
};

}  // namespace sq

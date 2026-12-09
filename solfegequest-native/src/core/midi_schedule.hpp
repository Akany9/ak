// Lecteur MIDI natif : le moteur audio planifie les notes des pistes routées vers la sortie MIDI (instrument
// externe en Standalone : Omnisphere, Kontakt, Korg Collection… via loopMIDI / IAC) ; un fil d'envoi les émet à
// l'heure exacte. Ce fichier ne dépend de rien :
//   SpscRing      — file sans verrou un producteur / un consommateur (fil audio → fil d'envoi), sans allocation.
//   MidiScheduler — côté fil d'envoi : tri par date (trame audio), « re-déclenchement » propre d'une note déjà
//                   tenue (note-off puis note-on), note-off ignoré s'il appartient à une note déjà relancée,
//                   panique (note-off de tout ce qui sonne).
// Testé par tests/midi_schedule.cpp.
#pragma once
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <queue>
#include <vector>

namespace sq::midisched {

template <class T, size_t N>
class SpscRing {
    static_assert((N & (N - 1)) == 0, "N doit être une puissance de 2");
public:
    bool push(const T& v) {   // producteur seulement ; false si plein (l'événement est perdu)
        size_t w = w_.load(std::memory_order_relaxed), r = r_.load(std::memory_order_acquire);
        if (w - r >= N) return false;
        buf_[w & (N - 1)] = v;
        w_.store(w + 1, std::memory_order_release);
        return true;
    }
    bool pop(T& v) {           // consommateur seulement
        size_t r = r_.load(std::memory_order_relaxed), w = w_.load(std::memory_order_acquire);
        if (r == w) return false;
        v = buf_[r & (N - 1)];
        r_.store(r + 1, std::memory_order_release);
        return true;
    }
    size_t size() const { return w_.load(std::memory_order_acquire) - r_.load(std::memory_order_acquire); }
private:
    std::array<T, N> buf_{};
    alignas(64) std::atomic<size_t> w_{0};
    alignas(64) std::atomic<size_t> r_{0};
};

// Événement daté en trames audio (horloge du moteur). tag relie un note-off à son note-on.
struct Ev {
    uint64_t frame = 0;
    uint8_t status = 0, d1 = 0, d2 = 0;
    uint32_t tag = 0;
};

class MidiScheduler {
public:
    using Send = std::function<void(uint8_t, uint8_t, uint8_t)>;

    void add(const Ev& e) { q_.push({e, seq_++}); }
    size_t pending() const { return q_.size(); }

    // Émet tout ce qui est dû à la trame now (comprise), dans l'ordre (à date égale : note-off d'abord).
    void due(uint64_t now, const Send& send) {
        while (!q_.empty() && q_.top().e.frame <= now) {
            Ev e = q_.top().e;
            q_.pop();
            emit(e, send);
        }
    }
    // Arrêt / retour au début : les notes en attente sont abandonnées, tout ce qui sonne reçoit son note-off.
    void panic(const Send& send) {
        while (!q_.empty()) q_.pop();
        for (int c = 0; c < 16; ++c)
            for (int n = 0; n < 128; ++n)
                if (tag_[size_t(c)][size_t(n)]) {
                    send(uint8_t(0x80 | c), uint8_t(n), 0);
                    tag_[size_t(c)][size_t(n)] = 0;
                }
    }
    int sounding() const {
        int k = 0;
        for (auto& c : tag_)
            for (auto t : c) k += t != 0;
        return k;
    }

private:
    struct Item { Ev e; uint64_t seq; };
    struct Later {
        static int rank(const Ev& e) { int s = e.status & 0xF0; return s == 0x80 ? 0 : s == 0x90 ? 2 : 1; }   // off, autres, on
        bool operator()(const Item& a, const Item& b) const {
            if (a.e.frame != b.e.frame) return a.e.frame > b.e.frame;
            if (rank(a.e) != rank(b.e)) return rank(a.e) > rank(b.e);
            return a.seq > b.seq;
        }
    };
    void emit(const Ev& e, const Send& send) {
        int s = e.status & 0xF0, c = e.status & 0x0F;
        uint32_t& cur = tag_[size_t(c)][size_t(e.d1 & 127)];
        if (s == 0x90 && e.d2 > 0) {
            if (cur) send(uint8_t(0x80 | c), e.d1, 0);   // note déjà tenue : on la relâche avant de la rejouer
            cur = e.tag ? e.tag : 0xFFFFFFFFu;
            send(e.status, e.d1, e.d2);
        } else if (s == 0x80 || (s == 0x90 && e.d2 == 0)) {
            if (!cur || (e.tag && cur != e.tag)) return;   // note relancée entre-temps : ce note-off n'est plus le sien
            cur = 0;
            send(uint8_t(0x80 | c), e.d1, 0);
        } else {
            send(e.status, e.d1, e.d2);
        }
    }
    std::priority_queue<Item, std::vector<Item>, Later> q_;
    uint64_t seq_ = 0;
    std::array<std::array<uint32_t, 128>, 16> tag_{};
};

// Conversion trame audio ↔ temps réel : le moteur publie (trame, instant) au début de chaque bloc.
inline uint64_t frameAt(uint64_t refFrame, int64_t refNs, int64_t nowNs, double rate, double offsetMs) {
    double f = double(refFrame) + double(nowNs - refNs) * rate * 1e-9 - offsetMs * rate * 1e-3;
    return f <= 0 ? 0 : uint64_t(f);
}

}  // namespace sq::midisched

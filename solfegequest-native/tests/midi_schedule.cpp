// Lecteur MIDI natif : file sans verrou, ordre d'émission, re-déclenchement, note-off périmé, panique, horloge.
#include <cassert>
#include <cstdio>
#include <thread>
#include <tuple>
#include <vector>

#include "../src/core/midi_schedule.hpp"

using namespace sq::midisched;
using Msg = std::tuple<int, int, int>;

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    // 1. file SPSC : capacité, ordre, et transfert entre deux fils
    {
        SpscRing<int, 8> r;
        for (int i = 0; i < 8; ++i) assert(r.push(i));
        assert(!r.push(99) && r.size() == 8);
        int v;
        for (int i = 0; i < 8; ++i) assert(r.pop(v) && v == i);
        assert(!r.pop(v));
        SpscRing<int, 1024> q;
        const int N = 200000;
        std::thread prod([&] { for (int i = 0; i < N;) if (q.push(i)) ++i; });
        long long sum = 0;
        int got = 0, last = -1;
        while (got < N)
            if (q.pop(v)) { assert(v == last + 1); last = v; sum += v; ++got; }
        prod.join();
        assert(sum == (long long)N * (N - 1) / 2);
    }
    std::vector<Msg> out;
    auto send = [&](uint8_t s, uint8_t a, uint8_t b) { out.emplace_back(s, a, b); };
    // 2. ordre : par date, puis note-off avant programme avant note-on à date égale
    {
        MidiScheduler m;
        m.add({100, 0x90, 60, 100, 1});
        m.add({50, 0x90, 64, 90, 2});
        m.add({100, 0xC0, 5, 0, 0});
        m.add({100, 0x80, 64, 0, 2});
        m.add({200, 0x80, 60, 0, 1});
        m.due(49, send);
        assert(out.empty());
        m.due(100, send);
        assert((out == std::vector<Msg>{{0x90, 64, 90}, {0x80, 64, 0}, {0xC0, 5, 0}, {0x90, 60, 100}}));
        assert(m.sounding() == 1 && m.pending() == 1);
        out.clear();
        m.due(1000, send);
        assert((out == std::vector<Msg>{{0x80, 60, 0}}) && m.sounding() == 0);
        out.clear();
    }
    // 3. même note relancée avant la fin de la précédente : off puis on, et l'ancien note-off est ignoré
    {
        MidiScheduler m;
        m.add({0, 0x91, 60, 100, 7});
        m.add({480, 0x81, 60, 0, 7});    // fin de la 1re note, après le début de la 2e
        m.add({240, 0x91, 60, 80, 8});
        m.add({720, 0x81, 60, 0, 8});
        m.due(10000, send);
        assert((out == std::vector<Msg>{{0x91, 60, 100}, {0x81, 60, 0}, {0x91, 60, 80}, {0x81, 60, 0}}));
        out.clear();
    }
    // 4. panique : abandon des notes en attente, note-off de tout ce qui sonne (canaux distincts)
    {
        MidiScheduler m;
        m.add({0, 0x90, 60, 100, 1});
        m.add({0, 0x99, 36, 110, 2});
        m.add({10, 0x90, 67, 100, 3});
        m.add({500, 0x80, 60, 0, 1});
        m.due(5, send);
        out.clear();
        m.panic(send);
        assert(out.size() == 2 && m.pending() == 0 && m.sounding() == 0);
        assert((out[0] == Msg{0x80, 60, 0} && out[1] == Msg{0x89, 36, 0}));
        out.clear();
        m.due(100000, send);
        assert(out.empty());
    }
    // 5. horloge : trame courante d'après la dernière référence publiée par le moteur, décalage en ms
    {
        assert(frameAt(48000, 1'000'000'000, 1'500'000'000, 48000, 0) == 72000);
        assert(frameAt(48000, 1'000'000'000, 1'500'000'000, 48000, 100) == 67200);   // envoi 100 ms plus tard
        assert(frameAt(0, 0, 0, 48000, 50) == 0);
    }
    std::puts("midi_schedule : OK");
    return 0;
}

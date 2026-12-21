// Batteur virtuel : déterminisme, styles, parties, remplissages, mesures composées.
#include <cassert>
#include <cmath>
#include <cstdio>

#include "../src/core/drummer.hpp"

using namespace sq::drummer;

static int count(const std::vector<Hit>& v, int m) { int n = 0; for (auto& h : v) n += h.m == m; return n; }

int main() {
    assert(styles().size() == 10);
    for (auto& s : styles()) {
        Params q; q.style = s.id;
        auto a = generate(q, 16, 4, 4, "r1"), b = generate(q, 16, 4, 4, "r1");
        assert(!a.empty() && a.size() == b.size());
        for (size_t i = 0; i < a.size(); ++i) assert(a[i].t == b[i].t && a[i].m == b[i].m && a[i].v == b[i].v);
        for (size_t i = 1; i < a.size(); ++i) assert(a[i - 1].t <= a[i].t);
        for (auto& h : a) assert(h.t >= 0 && h.t < 16 && h.v >= 8 && h.v <= 127);
        assert(count(a, 36) >= 4);  // au moins une grosse caisse par mesure
    }
    // parties désactivées
    Params q; q.style = "rock"; q.kick = false; q.hat = false;
    auto v = generate(q, 16, 4, 4, "x");
    assert(count(v, 36) == 0 && count(v, 42) == 0 && count(v, 38) > 0);
    // la graine change le motif, la force de jeu change les vélocités
    Params a; a.style = "funk"; a.c = 0.9; Params b = a; b.seed = 3;
    auto ga = generate(a, 32, 4, 4, "r"), gb = generate(b, 32, 4, 4, "r");
    bool diff = ga.size() != gb.size();
    for (size_t i = 0; !diff && i < ga.size(); ++i) diff = ga[i].t != gb[i].t || ga[i].m != gb[i].m || ga[i].v != gb[i].v;
    assert(diff);
    // pas de remplissage avec fills = 0
    Params nf; nf.style = "pop"; nf.fills = 0;
    auto f = generate(nf, 32, 4, 4, "r");
    assert(count(f, 50) == 0 && count(f, 47) == 0);
    // 6/8 : caisse claire sur le 4e temps de croche (6e double croche)
    Params s68; s68.style = "rock"; s68.c = 0.1;
    auto c = generate(s68, 3, 6, 8, "r");
    bool snare = false;
    for (auto& h : c) if (h.m == 38 || h.m == 37) snare = snare || std::fabs(h.t - 1.5) < 1e-6;
    assert(snare);
    // couloirs de l'aperçu
    assert(laneOf(36) == 0 && laneOf(38) == 1 && laneOf(42) == 2 && laneOf(50) == 3 && laneOf(49) == 4 && laneOf(60) == -1);
    std::puts("drummer: ok");
    return 0;
}

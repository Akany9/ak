#include <cassert>
#include <cmath>
#include <cstdio>
#include <vector>

#include "../src/core/legato.hpp"

struct N { double t, d; int m, v; float gl = 0, gs = 0.5f; unsigned char gc = 0; };

int main() {
    using namespace sq::legato;
    Params p;
    p.bpm = 60;   // 1 noire = 1 s
    // ligne liée : do → ré → mi, puis respiration, puis sol
    std::vector<N> v = {{0, 1, 60, 90}, {1, 1, 62, 90}, {2, 0.8, 64, 90}, {3.5, 1, 67, 90}};
    int n = sq::legato::bind(v, p);
    assert(n == 2);
    assert(v[0].gl == 2 && v[1].gl == 2 && v[2].gl == 0);   // pas de lien après la respiration
    assert(v[0].d > 1.0 && v[0].d < 1.2);                     // déborde sur la suivante (fondu)
    assert(v[0].gs > 0.6f && v[0].gs < 0.95f);                // glisse sur la fin seulement
    assert(v[1].v < 90 && v[3].v == 90);                      // attaque liée adoucie
    // accords : pas de legato
    std::vector<N> c = {{0, 1, 60, 90}, {0, 1, 64, 90}, {1, 1, 62, 90}, {1, 1, 65, 90}};
    assert(sq::legato::bind(c, p) == 0);
    // grand saut : fondu sans glissement
    std::vector<N> j = {{0, 1, 60, 90}, {1, 1, 74, 90}};
    assert(sq::legato::bind(j, p) == 1 && j[0].gl == 0 && j[0].d > 1.0);
    // glissement écrit conservé
    std::vector<N> w = {{0, 1, 60, 90, 3.f, 0.5f, 1}, {1, 1, 62, 90}};
    sq::legato::bind(w, p);
    assert(w[0].gl == 3.f && w[0].d == 1);
    std::puts("legato OK");
    return 0;
}

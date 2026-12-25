// Glissements de notes : formes de courbe, écart dans le temps, portamento vers la note suivante.
#include <cmath>
#include <cstdio>
#include <vector>

#include "glide.hpp"

using namespace sq::glide;

static int fails = 0;
#define CHECK(c, ...)                                   \
    do {                                                \
        if (!(c)) {                                     \
            std::fprintf(stderr, "[ECHEC] " __VA_ARGS__); \
            std::fputc('\n', stderr);                   \
            ++fails;                                    \
        }                                               \
    } while (0)

struct N { double t, d; int m; float gl = 0, gs = 0.5f; uint8_t gc = 0; };

int main() {
    // 1. formes : bornes 0 → 1, monotones
    for (int c = 0; c < kCurveCount; ++c) {
        CHECK(shape(0, uint8_t(c)) == 0 && std::fabs(shape(1, uint8_t(c)) - 1) < 1e-12, "bornes de la courbe %d", c);
        double prev = 0;
        for (int k = 1; k <= 100; ++k) {
            double v = shape(k / 100.0, uint8_t(c));
            CHECK(v + 1e-12 >= prev, "courbe %d non monotone", c);
            prev = v;
        }
    }
    CHECK(shape(0.25, Fast) > 0.25 && shape(0.25, Slow) < 0.25, "rapide / lente");
    // 2. écart : nul avant le début, plein à la fin
    CHECK(offsetAt(0.4, 2, 0.5f, Linear) == 0, "avant le début");
    CHECK(std::fabs(offsetAt(0.75, 2, 0.5f, Linear) - 1) < 1e-9, "à mi-chemin");
    CHECK(std::fabs(offsetAt(1, -12, 0.5f, Smooth) + 12) < 1e-9, "arrivée");
    CHECK(std::fabs(ratioAt(1, 12, 0, Linear) - 2) < 1e-9, "octave = rapport 2");
    CHECK(ratioAt(0.3, 0, 0, Linear) == 1, "sans glissement");
    // 3. portamento : vers la note qui suit, la plus proche en hauteur à égalité
    std::vector<N> ns = {{0, 1, 60}, {1, 1, 67}, {1, 1, 62}, {2, 1, 55}, {8, 1, 40}};
    CHECK(nextIdx(ns, 0) == 2, "suivante la plus proche (%d)", nextIdx(ns, 0));
    CHECK(toNext(ns, 0) && ns[0].gl == 2, "écart vers Ré");
    CHECK(nextIdx(ns, 2) == 3, "Ré → Sol grave");
    CHECK(!toNext(ns, 3), "trop loin : pas de suivante");
    CHECK(nextIdx(ns, 4) == -1, "dernière note");
    // 5. slide d'accord : le barré La (45 52 57) glisse vers Do (48 55 60) : +3 pour les trois notes
    {
        std::vector<N> c = {{0, 2, 45}, {0, 2, 52}, {0, 2, 57}, {2, 2, 48}, {2, 2, 55}, {2, 2, 60}};
        int n = chordSlide(c, {0, 1, 2});
        CHECK(n == 3 && c[0].gl == 3 && c[1].gl == 3 && c[2].gl == 3 && c[3].gl == 0, "slide d'accord en bloc");
        CHECK(chordSlide(c, {3, 4, 5}) == 0, "dernier accord : rien à rejoindre");
    }
    // 6. glissement d'accord voix par voix : Do (48 52 55) → Fa/Do (48 53 57) : basse tenue, +1 et +2
    {
        std::vector<N> c = {{0, 1.5, 52}, {0, 1.5, 48}, {0, 1.5, 55}, {2, 2, 57}, {2, 2, 48}, {2, 2, 53}};
        int n = chordVoiceGlide(c, {0, 1, 2}, 0.5);
        CHECK(n == 2 && c[1].gl == 0 && c[0].gl == 1 && c[2].gl == 2, "voix par voix (%d : %g %g %g)", n, c[1].gl, c[0].gl, c[2].gl);
        CHECK(std::fabs(c[0].d - 2) < 1e-9, "la note tient jusqu'à l'accord suivant");
        CHECK(std::fabs((1 - c[0].gs) * c[0].d - 0.5) < 1e-6, "durée du glissement en temps");
        CHECK(std::fabs(startForLength(4, 1) - 0.75f) < 1e-6, "début pour 1 temps sur 4");
    }
    if (fails) { std::fprintf(stderr, "%d échec(s)\n", fails); return 1; }
    std::puts("glide : OK");
    return 0;
}

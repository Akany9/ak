// Tests des pédales de piano (core/pedal.hpp)
#include <cmath>
#include <cstdio>
#include <vector>

#include "pedal.hpp"

using namespace sq::pedal;
static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { ++fails; std::fprintf(stderr, "ÉCHEC : " __VA_ARGS__); std::fputc('\n', stderr); } } while (0)

struct N { double t, d; int m; };

static bool near(double a, double b) { return std::fabs(a - b) < 1e-9; }

int main() {
    // 1. par mesure : les croches d'un arpège tiennent jusqu'à la barre suivante
    {
        std::vector<N> ns = {{0, 0.5, 48}, {0.5, 0.5, 55}, {1, 0.5, 60}, {4, 0.5, 53}, {4.5, 0.5, 60}};
        applySustain(ns, Bar, 4, 8);
        CHECK(near(ns[0].d, 4) && near(ns[1].d, 3.5) && near(ns[2].d, 3), "tenue jusqu'à la barre");
        CHECK(near(ns[3].d, 4) && near(ns[4].t + ns[4].d, 8), "deuxième mesure jusqu'à la fin");
    }
    // 2. même hauteur rejouée : la note précédente s'arrête là
    {
        std::vector<N> ns = {{0, 0.5, 60}, {1, 0.5, 60}};
        applySustain(ns, Bar, 4, 4);
        CHECK(near(ns[0].d, 1) && near(ns[1].d, 3), "étouffoir sur la même corde");
    }
    // 3. par accord : relevé quand la basse change, pas sur la mélodie
    {
        std::vector<N> ns = {{0, 1, 48}, {0, 1, 64}, {1, 0.5, 67}, {2, 1, 43}, {2, 1, 62}};
        auto L = lifts(ns, Harmony, 4, 8);
        CHECK(L.size() == 2 && near(L[0], 2) && near(L[1], 8), "relevés : 2 puis fin (%zu)", L.size());
        applySustain(ns, Harmony, 4, 8);
        CHECK(near(ns[0].d, 2) && near(ns[2].t + ns[2].d, 2) && near(ns[3].t + ns[3].d, 8), "accord tenu jusqu'au suivant");
    }
    // 4. tenue : tout sonne jusqu'à la fin ; sans pédale : rien ne change ; jamais raccourci
    {
        std::vector<N> ns = {{0, 0.25, 72}, {3, 2, 74}};
        auto a = ns;
        applySustain(a, Hold, 4, 4);
        CHECK(near(a[0].d, 4) && near(a[1].d, 2), "tenue jusqu'à la fin sans raccourcir");
        auto b = ns;
        applySustain(b, Off, 4, 4);
        CHECK(near(b[0].d, 0.25), "sans pédale");
    }
    CHECK(softVelocity(100) == 74 && softVelocity(1) == 1, "una corda");
    if (fails) { std::fprintf(stderr, "%d échec(s)\n", fails); return 1; }
    std::puts("pedal : OK");
    return 0;
}

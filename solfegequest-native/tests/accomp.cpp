// Accompagnement : conduite des voix (glissements d'accords) et accords de la tonalité.
#include <cstdio>
#include <cstdlib>

#include "accomp.hpp"

using namespace sq::accomp;

static int fails = 0;
#define CHECK(c, ...)                                   \
    do {                                                \
        if (!(c)) {                                     \
            std::fprintf(stderr, "[ECHEC] " __VA_ARGS__); \
            std::fputc('\n', stderr);                   \
            ++fails;                                    \
        }                                               \
    } while (0)

int main() {
    // I – vi – IV – V en Do majeur
    std::vector<Chord> cs;
    for (int d : {0, 5, 3, 4}) cs.push_back(chordAt(0, false, d));
    CHECK(cs[1].name == "Am" && cs[3].name == "G", "noms : %s %s", cs[1].name.c_str(), cs[3].name.c_str());
    auto led = voiceLeadAll(cs, 62);
    int ledTotal = 0, rootTotal = 0;
    std::vector<std::vector<int>> roots;
    for (auto& c : cs) {
        std::vector<int> r;
        for (int x : c.rel) r.push_back(60 + c.rootPc + x - (c.rootPc > 6 ? 12 : 0));
        roots.push_back(r);
    }
    for (size_t i = 1; i < cs.size(); ++i) {
        ledTotal += leadCost(led[i - 1], led[i]);
        rootTotal += leadCost(roots[i - 1], roots[i]);
        // chaque voicing contient bien les notes de l'accord, sans doublure, de bas en haut
        CHECK(led[i].size() == cs[i].pcs.size(), "taille %zu", i);
        for (size_t k = 1; k < led[i].size(); ++k) CHECK(led[i][k] > led[i][k - 1], "ordre");
        for (int n : led[i]) {
            bool ok = false;
            for (int pc : cs[i].pcs) ok = ok || pcOf(n) == pc;
            CHECK(ok, "note hors accord %d", n);
        }
    }
    CHECK(ledTotal < rootTotal, "conduite des voix plus douce : %d < %d", ledTotal, rootTotal);
    CHECK(ledTotal <= 10, "mouvement total faible : %d", ledTotal);
    // Do → La m : deux notes communes, une voix monte d'un ton
    CHECK(leadCost(led[0], led[1]) == 2, "C → Am : %d", leadCost(led[0], led[1]));
    // septièmes : 4 voix, appariement conservé
    ChordOpt o;
    o.sev = true;
    std::vector<Chord> j = {chordAt(0, false, 1, o), chordAt(0, false, 4, o), chordAt(0, false, 0, o)};   // ii7 V7 Imaj7
    auto jl = voiceLeadAll(j, 62);
    for (size_t i = 1; i < jl.size(); ++i) CHECK(leadCost(jl[i - 1], jl[i]) <= 4, "ii-V-I lisse : %d", leadCost(jl[i - 1], jl[i]));
    CHECK(leadLinks(jl[0], jl[1]).size() == 4, "liaisons 4 voix");
    // registre borné
    for (auto& v : led)
        for (int n : v) CHECK(n >= 48 && n <= 81, "registre %d", n);
    if (fails) { std::fprintf(stderr, "%d échec(s)\n", fails); return 1; }
    std::puts("accomp : OK");
    return 0;
}

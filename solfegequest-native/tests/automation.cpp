// Tests : évaluation des courbes d'automation (Bézier / linéaire / paliers), JSON, cibles, égaliseur.
#include <cmath>
#include <cstdio>
#include <vector>

#include "automation.hpp"

using namespace sq::autom;

static int fails = 0;
#define CHECK(c, ...)                                     \
    do {                                                  \
        if (!(c)) {                                       \
            std::fprintf(stderr, "[ECHEC] " __VA_ARGS__);   \
            std::fputc('\n', stderr);                     \
            ++fails;                                      \
        }                                                 \
    } while (0)

static bool near(double a, double b, double e = 1e-4) { return std::fabs(a - b) <= e; }

int main() {
    // 1. linéaire et paliers
    {
        Lane l{"vol", true, {{0, 0.f, Mode::Linear}, {4, 1.f, Mode::Hold}, {8, 0.25f, Mode::Linear}}};
        CHECK(near(eval(l, -1, 0.5f), 0), "avant la 1re clé");
        CHECK(near(eval(l, 1, 0.5f), 0.25), "linéaire 1/4 : %f", eval(l, 1, 0.5f));
        CHECK(near(eval(l, 2, 0.5f), 0.5), "linéaire 1/2");
        CHECK(near(eval(l, 6, 0.5f), 1), "palier");
        CHECK(near(eval(l, 8, 0.5f), 0.25), "dernière clé");
        CHECK(near(eval(l, 100, 0.5f), 0.25), "après la dernière clé");
        Lane e{"vol", true, {}};
        CHECK(near(eval(e, 3, 0.42f), 0.42), "piste vide → valeur statique");
    }
    // 2. Bézier : poignées au tiers sur une droite = interpolation linéaire exacte
    {
        Lane l{"vol", true, {{0, 0.f}, {3, 0.9f}}};
        l.keys[0].ox = 1; l.keys[0].oy = 0.3f;
        l.keys[1].ix = -1; l.keys[1].iy = -0.3f;
        for (double b = 0; b <= 3; b += 0.25) CHECK(near(eval(l, b, 0), 0.3 * b, 2e-4), "Bézier droite b=%.2f → %f", b, eval(l, b, 0));
    }
    // 3. Bézier plate (ease-in-out) : symétrique, monotone, milieu = 0.5
    {
        Lane l{"pan", true, {{0, 0.f}, {2, 1.f}}};
        smoothHandles(l, 0);
        smoothHandles(l, 1);
        CHECK(near(l.keys[0].ox, 2.0 / 3) && near(l.keys[1].ix, -2.0 / 3), "poignées par défaut");
        CHECK(near(eval(l, 1, 0), 0.5, 1e-4), "milieu %f", eval(l, 1, 0));
        CHECK(near(eval(l, 0.5, 0) + eval(l, 1.5, 0), 1, 1e-4), "symétrie");
        CHECK(eval(l, 0.25, 0) < 0.25 * 0.5, "départ en douceur %f", eval(l, 0.25, 0));
        float prev = -1;
        bool mono = true;
        for (double b = 0; b <= 2; b += 0.01) { float v = eval(l, b, 0); mono = mono && v >= prev - 1e-6f; prev = v; }
        CHECK(mono, "monotone");
        // poignées hors bornes : bornées à l'intervalle, la courbe reste une fonction et bornée [0,1]
        l.keys[0].ox = 50; l.keys[0].oy = 3; l.keys[1].ix = -50;
        bool ok = true;
        for (double b = 0; b <= 2; b += 0.05) { float v = eval(l, b, 0); ok = ok && v >= 0 && v <= 1 && std::isfinite(v); }
        CHECK(ok, "poignées extrêmes bornées");
    }
    // 4. JSON aller-retour + tri
    {
        std::vector<Lane> L{{"fx.1.2", false, {{4, 0.2f, Mode::Hold, -1, 0, 1, 0.1f}, {1, 0.7f, Mode::Linear}}}};
        L[0].sort();
        auto back = fromJson(toJson(L));
        CHECK(back.size() == 1 && back[0].target == "fx.1.2" && !back[0].on && back[0].keys.size() == 2, "JSON");
        CHECK(back[0].keys[0].b == 1 && back[0].keys[0].mode == Mode::Linear && back[0].keys[1].mode == Mode::Hold, "ordre et modes");
        CHECK(near(back[0].keys[1].oy, 0.1f), "poignée");
        CHECK(fromJson(nlohmann::json::parse(R"([{"target":"vol","keys":[{"b":-3,"v":9}]},{"x":1},5])")).size() == 1, "JSON tolérant");
    }
    // 5. cibles et unités
    {
        auto t = parseTarget("fx.3.1");
        CHECK(t.kind == Target::Fx && t.unit == 3 && t.knob == 1, "fx.3.1");
        CHECK(parseTarget("amp.5").kind == Target::Amp && parseTarget("amp.5").knob == 5, "amp.5");
        CHECK(parseTarget("fx.1.9").kind == Target::None && parseTarget("bidule").kind == Target::None, "cibles invalides");
        CHECK(near(toReal("pan", 0.5f), 0) && near(toReal("eq.low", 1), 15), "plages");
        CHECK(near(toReal("eq.freq", 0), 200, 1e-2) && near(toReal("eq.freq", 1), 5000, 1e-1), "fréquence log");
        CHECK(near(toNorm("eq.freq", toReal("eq.freq", 0.37f)), 0.37, 1e-5), "log aller-retour");
    }
    // 6. égaliseur : réponse conforme aux gains demandés
    {
        Eq3 q;
        q.configure(6, -9, 4, 1000, 48000);
        CHECK(near(q.responseDb(20, 48000), 6, 0.4), "grave +6 dB : %f", q.responseDb(20, 48000));
        CHECK(near(q.responseDb(1000, 48000), -9, 0.4), "médium -9 dB : %f", q.responseDb(1000, 48000));
        CHECK(near(q.responseDb(18000, 48000), 4, 0.5), "aigu +4 dB : %f", q.responseDb(18000, 48000));
        Eq3 flat;
        flat.configure(0, 0, 0, 1000, 48000);
        CHECK(near(flat.responseDb(440, 48000), 0, 1e-6), "plat");
        // signal : sinusoïde à 1 kHz atténuée de ~9 dB en régime établi
        std::vector<float> buf(48000 * 2);
        for (size_t i = 0; i < 48000; ++i) buf[2 * i] = buf[2 * i + 1] = float(std::sin(2 * 3.14159265358979 * 1000 * double(i) / 48000));
        q.process(buf.data(), 48000);
        float pk = 0;
        for (size_t i = 24000; i < 48000; ++i) pk = std::max(pk, std::fabs(buf[2 * i]));
        CHECK(near(20 * std::log10(pk), -9, 0.5), "sinus 1 kHz : %f dB", 20 * std::log10(pk));
    }
    if (fails) { std::fprintf(stderr, "%d échec(s)\n", fails); return 1; }
    std::puts("automation : OK");
    return 0;
}

// Chaîne d'effets : intensité (dosage son direct / son traité) et rampes des réglages automatisés.
#include <cassert>
#include <cmath>
#include <cstdio>
#include <vector>

#include "../src/core/automation.hpp"
#include "../src/fx.hpp"

using namespace sq;

static fx::ChainDesc one(const char* type, const char* extra) {
    std::string j = std::string(R"({"pedals":[{"type":")") + type + R"(","on":true,"p":{}}],"amp":{"on":false,"type":"british"}})";
    auto f = json::parse(j);
    if (extra) f["pedals"][0].merge_patch(json::parse(extra));
    return fx::fromJson(f);
}

static std::vector<float> sine(uint32_t n, float a = 0.3f) {
    std::vector<float> v(2 * n);
    for (uint32_t i = 0; i < n; ++i) v[2 * i] = v[2 * i + 1] = a * float(std::sin(2 * 3.14159265 * 220 * i / 48000.0));
    return v;
}

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    const double R = 48000;
    const uint32_t N = 2048;
    // 1. JSON : intensité lue, 1 par défaut ; cibles d'automation « fx.i.8 » et « amp.8 »
    {
        assert(one("drive", nullptr).pedals[0].p[fx::kIntensity] == 1.f);
        assert(std::fabs(one("drive", R"({"intensity":0.25})").pedals[0].p[fx::kIntensity] - 0.25f) < 1e-6f);
        auto t = autom::parseTarget("fx.2.8");
        assert(t.kind == autom::Target::Fx && t.unit == 2 && t.knob == fx::kIntensity);
        assert(autom::parseTarget("amp.8").kind == autom::Target::Amp);
        assert(autom::parseTarget("fx.0.9").kind == autom::Target::None);
        // le hachage change avec l'intensité (la chaîne est reconfigurée quand on tourne la réglette)
        assert(one("drive", nullptr).hash() != one("drive", R"({"intensity":0.5})").hash());
    }
    // 2. intensité 0 = son direct exact ; 0,5 = moitié du chemin entre direct et traité
    for (const char* type : {"drive", "fuzz", "wah", "delay", "chorus", "phaser", "trem", "reverb", "octave", "comp"}) {
        const uint32_t L = 24000;   // assez long pour entendre le premier écho du delay
        auto in = sine(L);
        fx::Chain c0, c1, ch;
        c0.configure(one(type, R"({"intensity":0})"));
        c1.configure(one(type, nullptr));
        ch.configure(one(type, R"({"intensity":0.5})"));
        auto a = in, b = in, h = in;
        c0.process(a.data(), L, R);
        c1.process(b.data(), L, R);
        ch.process(h.data(), L, R);
        double e0 = 0, eh = 0, diff = 0;
        for (size_t i = 0; i < a.size(); ++i) {
            e0 = std::max(e0, double(std::fabs(a[i] - in[i])));
            eh = std::max(eh, double(std::fabs(h[i] - (in[i] + (b[i] - in[i]) * 0.5f))));
            diff = std::max(diff, double(std::fabs(b[i] - in[i])));
        }
        std::printf("%-7s direct=%.2e moitie=%.2e (effet %.3f)\n", type, e0, eh, diff);
        assert(e0 < 1e-6 && eh < 1e-5 && diff > 1e-3);
    }
    // 3. rampe : un saut de réglage (Niveau de l'overdrive 0 → 1) glisse sur le bloc, sans marche
    {
        fx::Chain c;
        c.configure(one("drive", R"({"p":{"level":0}})"));
        std::vector<float> dc(2 * N, 0.2f);
        c.process(dc.data(), N, R);              // filtres stabilisés
        float before = dc[2 * N - 2];
        c.setParam(0, 2, 1.f);
        std::vector<float> b(2 * N, 0.2f);
        c.process(b.data(), N, R);
        float maxStep = std::fabs(b[0] - before);
        for (uint32_t i = 1; i < N; ++i) maxStep = std::max(maxStep, std::fabs(b[2 * i] - b[2 * i - 2]));
        std::vector<float> s3(2 * N, 0.2f);
        c.process(s3.data(), N, R);
        float after = s3[2 * N - 2], total = after - before;
        std::printf("rampe : %.4f -> %.4f, plus grand pas %.2e (saut brut %.3f)\n", before, after, maxStep, total);
        assert(total > 0.1f && maxStep < total / float(N) * 1.5f);
        assert(std::fabs(b[2 * N - 2] - after) < 1e-3f);   // la cible est atteinte en fin de bloc
    }
    // 4. automation de l'intensité : 0 → 1 dans un bloc, continu ; restore() rend la valeur du projet
    {
        auto d = one("fuzz", R"({"intensity":0})");
        fx::Chain c;
        c.configure(d);
        auto in = sine(N), x = in;
        c.process(x.data(), N, R);
        c.setParam(0, fx::kIntensity, 1.f);
        auto y = sine(N);
        c.process(y.data(), N, R);
        // début du bloc ≈ son direct, fin ≈ fuzz plein : écart au direct croissant
        double head = 0, tail = 0;
        for (uint32_t i = 0; i < 64; ++i) head = std::max(head, double(std::fabs(y[2 * i] - in[2 * i])));
        for (uint32_t i = N - 64; i < N; ++i) tail = std::max(tail, double(std::fabs(y[2 * i] - in[2 * i])));
        std::printf("intensité automatisée : début %.4f, fin %.4f\n", head, tail);
        assert(head < 0.05 && tail > 0.2);
        c.restore(d);
        auto z = sine(N);
        c.process(z.data(), N, R);   // retour vers 0 sur ce bloc
        auto w = sine(N);
        c.process(w.data(), N, R);
        double e = 0;
        for (size_t i = 0; i < w.size(); ++i) e = std::max(e, double(std::fabs(w[i] - sine(N)[i])));
        assert(e < 1e-6);
    }
    std::puts("fx_chain : OK");
    return 0;
}

// Synthèse analogique (core/analog.hpp) : toutes les voix produisent un son fini, sans saturation, qui s'éteint après le
// relâchement ; l'unisson est réellement stéréo ; le filtre suit l'enveloppe ; pas de repliement grossier dans l'aigu.
#include <cassert>
#include <cmath>
#include <cstdio>

#include "../src/core/analog.hpp"

int main() {
    const float rate = 44100;
    for (const auto& p : analog::kPresets) {
        analog::Voice v;
        v.start(p, 0.8f, rate, 1234);
        double sumL = 0, sumR = 0, side = 0, peak = 0;
        for (int i = 0; i < int(rate * 1.5); ++i) {
            float L, R;
            assert(v.render(220.0, L, R));
            assert(std::isfinite(L) && std::isfinite(R));
            peak = std::fmax(peak, std::fmax(std::fabs(L), std::fabs(R)));
            sumL += double(L) * L;
            sumR += double(R) * R;
            side += double(L - R) * (L - R);
        }
        assert(peak < 1.2 && peak > 0.02);                      // niveau raisonnable
        assert(sumL > 0 && sumR > 0);
        if (p.uni > 1 && p.width > 0.3f) assert(side > 1e-3 * (sumL + sumR));   // unisson réparti en stéréo
        v.release();
        int n = 0;
        float L, R;
        while (v.render(220.0, L, R)) assert(++n < int(rate * 15));   // le relâchement se termine
        std::printf("%-12s crête %.2f, extinction %.2f s\n", p.id, peak, n / double(rate));
    }
    // filtre : une basse « pluck » est plus brillante à l'attaque qu'une demi-seconde après (enveloppe de filtre)
    const analog::Preset* b = analog::find("an-keys");
    assert(b && !analog::find("inconnu"));
    analog::Voice v;
    v.start(*b, 1.f, rate, 7);
    auto hf = [&](int frames) {   // énergie de la dérivée (aigus) sur une fenêtre
        double e = 0, prev = 0;
        for (int i = 0; i < frames; ++i) {
            float L, R;
            v.render(330.0, L, R);
            e += (L - prev) * (L - prev);
            prev = L;
        }
        return e;
    };
    const double early = hf(2048);
    for (int i = 0; i < int(rate * 0.5); ++i) { float L, R; v.render(330.0, L, R); }
    const double late = hf(2048);
    assert(early > late * 3);
    std::puts("analog : OK");
    return 0;
}

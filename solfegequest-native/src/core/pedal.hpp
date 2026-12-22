// Pédales de piano appliquées à une suite de notes (lecture du projet, export) :
//   pédale de sustain (forte) simulée en prolongeant les notes jusqu'au prochain relevé de pédale ;
//   una corda (pédale douce) : nuance adoucie (voir softVelocity).
// Modes de sustain :
//   Off      : aucune ;
//   Bar      : pédale changée à chaque barre de mesure ;
//   Harmony  : pédale changée à chaque changement de basse (accord nouveau), comme un pianiste ;
//   Hold     : pédale tenue jusqu'à la fin de la région (effets de résonance, arpèges harpe).
// Une note rejouée à la même hauteur coupe la précédente (l'étouffoir retombe sur la corde). Fonctions pures.
#pragma once
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace sq::pedal {

enum Sustain : int { Off = 0, Bar = 1, Harmony = 2, Hold = 3 };
inline constexpr const char* kSustainNames[4] = {"Sans pédale", "Changée à chaque mesure", "Changée à chaque accord (basse)", "Tenue jusqu'à la fin"};

// Instruments à pédales (pianos, célesta, vibraphone : barre d'étouffoirs)
inline bool hasPedals(const std::string& inst) {
    return inst == "grand" || inst == "upright" || inst == "epiano" || inst == "celesta" || inst == "vibes";
}

// una corda : nuance réduite d'environ un quart (timbre plus feutré sur les banques à couches)
inline int softVelocity(int v) { return std::max(1, int(std::lround(v * 0.74))); }

// Instants (en noires, relatifs à la région) où la pédale est relevée
template <class N>
std::vector<double> lifts(const std::vector<N>& ns, int mode, double barBeats, double regionLen) {
    std::vector<double> out;
    if (mode == Bar) {
        for (double b = barBeats; b < regionLen - 1e-9 && barBeats > 1e-6; b += barBeats) out.push_back(b);
    } else if (mode == Harmony) {
        // groupes d'attaques simultanées ; on relève quand la basse du groupe change
        std::vector<std::pair<double, int>> on;   // (début, hauteur)
        for (auto& n : ns) on.push_back({n.t, n.m});
        std::sort(on.begin(), on.end());
        int prevBass = -1;
        for (size_t i = 0; i < on.size();) {
            size_t j = i;
            int bass = on[i].second;
            while (j < on.size() && on[j].first - on[i].first < 1e-6) bass = std::min(bass, on[j++].second);
            // une note isolée plus aiguë que la basse en cours (mélodie) ne change pas l'harmonie
            bool melodic = j - i == 1 && prevBass >= 0 && bass > prevBass;
            if (prevBass >= 0 && bass != prevBass && !melodic) out.push_back(on[i].first);
            if (!melodic) prevBass = bass;
            i = j;
        }
    }
    out.push_back(regionLen);
    return out;
}

// Prolonge les notes selon le mode de sustain (sans les raccourcir)
template <class N>
void applySustain(std::vector<N>& ns, int mode, double barBeats, double regionLen) {
    if (mode == Off || ns.empty()) return;
    const std::vector<double> L = lifts(ns, mode, barBeats, regionLen);
    const std::vector<N> orig = ns;
    for (auto& n : ns) {
        auto it = std::upper_bound(L.begin(), L.end(), n.t + 1e-6);
        double lift = it == L.end() ? regionLen : *it;
        double end = std::max(n.t + n.d, std::min(lift, regionLen));
        for (auto& o : orig)   // même corde rejouée : l'étouffoir retombe
            if (o.m == n.m && o.t > n.t + 1e-6 && o.t < end) end = std::max(n.t + n.d, o.t);
        n.d = end - n.t;
    }
}

}  // namespace sq::pedal

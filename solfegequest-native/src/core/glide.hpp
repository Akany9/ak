// Glissements de notes (bend / portamento), à la manière des piano rolls à courbes d'expression :
// chaque note peut glisser, sur la fin de sa durée, d'un nombre (fractionnaire) de demi-tons.
//   gl : écart d'arrivée en demi-tons (0 = pas de glissement)
//   gs : début du glissement, en fraction de la durée de la note (0 = dès l'attaque, 0,9 = tout à la fin)
//   gc : forme de la courbe (voir Curve)
// Fonctions pures, sans allocation : utilisables dans le rappel audio.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <vector>

namespace sq::glide {

enum Curve : uint8_t { Smooth = 0, Linear = 1, Fast = 2, Slow = 3, Step = 4 };
inline constexpr const char* kCurveNames[5] = {"Douce (S)", "Linéaire", "Rapide puis lente", "Lente puis rapide", "Marche (saut)"};
inline constexpr int kCurveCount = 5;

// Forme normalisée : u ∈ [0, 1] → [0, 1]
inline double shape(double u, uint8_t c) {
    u = std::clamp(u, 0.0, 1.0);
    switch (c) {
        case Linear: return u;
        case Fast: return 1 - (1 - u) * (1 - u) * (1 - u);
        case Slow: return u * u * u;
        case Step: return u >= 0.5 ? 1.0 : 0.0;
        default: return u * u * (3 - 2 * u);
    }
}

// Écart en demi-tons au temps x (en fraction de la durée de la note, 0..1)
inline double offsetAt(double x, float gl, float gs, uint8_t gc) {
    if (gl == 0) return 0;
    double s = std::clamp(double(gs), 0.0, 0.99);
    if (x <= s) return 0;
    return gl * shape((x - s) / (1 - s), gc);
}

// Rapport de fréquence correspondant
inline double ratioAt(double x, float gl, float gs, uint8_t gc) {
    double o = offsetAt(x, gl, gs, gc);
    return o == 0 ? 1.0 : std::exp2(o / 12.0);
}

// Note suivante pour un portamento : celle qui commence le plus tôt après le début de la note i (au plus tard
// une demi-mesure après sa fin) ; à égalité de départ, la plus proche en hauteur. −1 s'il n'y en a pas.
// N : type avec t, d, m (sq::Note).
template <class N>
int nextIdx(const std::vector<N>& ns, int i, double maxGap = 2.0) {
    if (i < 0 || i >= int(ns.size())) return -1;
    const N& a = ns[size_t(i)];
    int best = -1;
    for (int k = 0; k < int(ns.size()); ++k) {
        if (k == i) continue;
        const N& b = ns[size_t(k)];
        if (b.t <= a.t + 1e-6 || b.t > a.t + a.d + maxGap) continue;
        if (best < 0) { best = k; continue; }
        const N& c = ns[size_t(best)];
        if (b.t < c.t - 1e-6 || (std::fabs(b.t - c.t) <= 1e-6 && std::abs(b.m - a.m) < std::abs(c.m - a.m))) best = k;
    }
    return best;
}

// Portamento vers la note suivante : l'écart d'arrivée est l'intervalle jusqu'à elle. Rend false sans suivante.
template <class N>
bool toNext(std::vector<N>& ns, int i, float startFrac = 0.6f) {
    int k = nextIdx(ns, i);
    if (k < 0) return false;
    ns[size_t(i)].gl = float(ns[size_t(k)].m - ns[size_t(i)].m);
    ns[size_t(i)].gs = startFrac;
    return true;
}

// Slide d'accord à la guitare (barré déplacé) : chaque accord des notes choisies (notes qui commencent ensemble)
// glisse en bloc, de l'intervalle entre sa basse et celle de l'accord suivant de la région. Rend le nombre de notes.
template <class N>
int chordSlide(std::vector<N>& ns, const std::vector<int>& sel, float startFrac = 0.78f, uint8_t curve = Linear) {
    int changed = 0;
    std::vector<int> done;
    for (int i : sel) {
        if (i < 0 || i >= int(ns.size()) || std::find(done.begin(), done.end(), i) != done.end()) continue;
        const double t0 = ns[size_t(i)].t;
        std::vector<int> grp;
        for (int k : sel)
            if (k >= 0 && k < int(ns.size()) && std::fabs(ns[size_t(k)].t - t0) < 1e-6) grp.push_back(k);
        done.insert(done.end(), grp.begin(), grp.end());
        int low = grp[0];
        double end = 0;
        for (int k : grp) {
            if (ns[size_t(k)].m < ns[size_t(low)].m) low = k;
            end = std::max(end, ns[size_t(k)].t + ns[size_t(k)].d);
        }
        // accord suivant : premières notes qui commencent après celui-ci (au plus deux temps après sa fin)
        double tn = 1e18;
        for (auto& n : ns)
            if (n.t > t0 + 1e-6 && n.t <= end + 2.0) tn = std::min(tn, n.t);
        if (tn > 1e17) continue;
        int nlow = -1;
        for (int k = 0; k < int(ns.size()); ++k)
            if (std::fabs(ns[size_t(k)].t - tn) < 1e-6 && (nlow < 0 || ns[size_t(k)].m < ns[size_t(nlow)].m)) nlow = k;
        const float iv = float(ns[size_t(nlow)].m - ns[size_t(low)].m);
        if (iv == 0) continue;
        for (int k : grp) {
            ns[size_t(k)].gl = iv;
            ns[size_t(k)].gs = startFrac;
            ns[size_t(k)].gc = curve;
            ++changed;
        }
    }
    return changed;
}

}  // namespace sq::glide

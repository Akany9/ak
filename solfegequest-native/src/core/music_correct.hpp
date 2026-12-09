// Correction automatique des fausses notes — tonalité, gamme et contexte, résolue mathématiquement.
//
// 1. Tonalité : corrélation de Pearson entre l'histogramme des hauteurs (pondéré par la durée) et les profils de
//    Krumhansl–Kessler des 24 tonalités ; la meilleure corrélation donne tonique et mode.
// 2. Correction : pour chaque note, des hauteurs candidates autour de la hauteur observée (± 2 demi-tons, et l'octave
//    pour l'audio). On cherche la suite de hauteurs qui minimise, par programmation dynamique (Viterbi) sur la ligne
//    mélodique, une énergie
//        E = Σ α·(c − observé)²                       fidélité à ce qui a été joué / chanté
//          + Σ β·horsGamme(c)·(1 − ρ)                  appartenance à la gamme, atténuée (ρ) pour les notes de passage
//                                                       et broderies chromatiques courtes qui se résolvent par ½ ton
//          + Σ γ·log2(1 + |cᵢ − cᵢ₋₁|) + δ·[triton, seconde augmentée]   régularité mélodique
//          + ρ·[cᵢ = cᵢ₋₁ alors que les notes observées différaient]     répétition artificielle
//          + Σ κ·dissonance(c, notes simultanées)       contexte harmonique (accords, autres voix)
//    Les notes jouées ensemble (accords) sont corrigées ensuite, voix par voix, avec le terme harmonique.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <string>
#include <vector>

namespace audio::music {

struct NoteIn {
    double t = 0, d = 0.5;   // début et durée (en temps)
    double pitch = 60;       // hauteur observée, éventuellement fractionnaire (audio)
    int vel = 90;
};

struct Key {
    int tonic = 0;           // classe de hauteur 0..11
    bool minor = false;
    double score = 0;        // corrélation (−1..1)
    std::string name() const {
        static const char* n[12] = {"Do", "Do♯", "Ré", "Mi♭", "Mi", "Fa", "Fa♯", "Sol", "La♭", "La", "Si♭", "Si"};
        return std::string(n[tonic]) + (minor ? " mineur" : " majeur");
    }
};

inline std::array<bool, 12> scaleMask(const Key& k) {
    static const int maj[7] = {0, 2, 4, 5, 7, 9, 11};
    static const int minH[8] = {0, 2, 3, 5, 7, 8, 10, 11};   // mineur naturel + sensible (harmonique)
    std::array<bool, 12> m{};
    if (k.minor)
        for (int i : minH) m[size_t((k.tonic + i) % 12)] = true;
    else
        for (int i : maj) m[size_t((k.tonic + i) % 12)] = true;
    return m;
}

inline Key detectKey(const std::vector<NoteIn>& notes) {
    static const double kMaj[12] = {6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88};
    static const double kMin[12] = {6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17};
    double h[12] = {};
    double total = 0, tEnd = -1e18, tBeg = 1e18;
    int pcEnd = -1, pcBeg = -1;
    for (auto& n : notes) {
        int pc = ((int(std::lround(n.pitch)) % 12) + 12) % 12;
        h[pc] += std::max(0.05, n.d);
        total += std::max(0.05, n.d);
        if (n.t > tEnd || (n.t == tEnd && n.pitch < notes[0].pitch)) { tEnd = n.t; pcEnd = pc; }   // note finale (la plus grave si accord)
        if (n.t < tBeg) { tBeg = n.t; pcBeg = pc; }
    }
    // centre tonal : la cadence finale et l'attaque pèsent davantage (une note fausse isolée ne doit pas
    // faire basculer la tonalité, p. ex. un sol♯ en do majeur qui ressemblerait à la sensible de la mineur)
    if (pcEnd >= 0) h[pcEnd] += 0.12 * total;
    if (pcBeg >= 0) h[pcBeg] += 0.05 * total;
    auto corr = [&](const double* prof, int rot) {
        double mx = 0, my = 0;
        for (int i = 0; i < 12; ++i) { mx += h[i]; my += prof[i]; }
        mx /= 12; my /= 12;
        double sxy = 0, sxx = 0, syy = 0;
        for (int i = 0; i < 12; ++i) {
            double x = h[(i + rot) % 12] - mx, y = prof[i] - my;
            sxy += x * y; sxx += x * x; syy += y * y;
        }
        return sxx > 0 && syy > 0 ? sxy / std::sqrt(sxx * syy) : 0.0;
    };
    Key best;
    best.score = -2;
    for (int t = 0; t < 12; ++t)
        for (int m = 0; m < 2; ++m) {
            double c = corr(m ? kMin : kMaj, t);
            if (c > best.score) { best.score = c; best.tonic = t; best.minor = m == 1; }
        }
    // tonalités relatives presque à égalité : celle dont la tonique est la note finale l'emporte
    Key rel = best;
    rel.minor = !best.minor;
    rel.tonic = best.minor ? (best.tonic + 3) % 12 : (best.tonic + 9) % 12;
    rel.score = corr(rel.minor ? kMin : kMaj, rel.tonic);
    if (pcEnd == rel.tonic && pcEnd != best.tonic && best.score - rel.score < 0.08) return rel;
    return best;
}

struct Options {
    double alpha = 1.0;        // fidélité (coût quadratique de l'écart, en demi-tons)
    double beta = 3.0;         // note hors gamme
    double gamma = 0.35;       // régularité mélodique
    double repeatCost = 0.35;  // répétition introduite par la correction
    double delta = 0.8;        // intervalles « faux » (triton, seconde augmentée)
    double kappa = 1.2;        // dissonance avec les notes simultanées
    int maxShift = 2;          // demi-tons d'écart autorisés
    bool allowOctave = false;  // l'audio peut confondre les octaves
    double octaveCost = 2.5;
    double passingRelief = 0.85;  // atténuation pour une note chromatique de passage courte
};

// Préréglages : MIDI joué (on garde ce qui est voulu, on ne corrige que les fausses notes nettes)
// et audio transcrit (hauteurs fractionnaires, erreurs d'octave possibles).
inline Options midiOptions() { return {}; }
inline Options audioOptions() {
    Options o;
    o.alpha = 2.0;
    o.beta = 2.2;
    o.allowOctave = true;
    return o;
}

struct Result {
    std::vector<int> pitch;    // hauteurs corrigées (même ordre que l'entrée)
    int changed = 0;
    Key key;
};

namespace detail {
inline double dissonance(int a, int b) {
    int iv = std::abs(a - b) % 12;
    switch (iv) {
        case 1: case 11: return 1.0;   // seconde mineure, septième majeure
        case 2: case 10: return 0.35;  // seconde majeure, septième mineure
        case 6: return 0.6;            // triton
        default: return 0.0;
    }
}
inline double badInterval(int a, int b, const std::array<bool, 12>& sc) {
    int iv = std::abs(a - b);
    if (iv == 6) return 1.0;
    // seconde augmentée entre deux notes de la gamme (ex. mineur harmonique) : tolérée ; sinon, pénalisée
    if (iv == 3 && !(sc[size_t(((a % 12) + 12) % 12)] && sc[size_t(((b % 12) + 12) % 12)])) return 0.5;
    return 0.0;
}
}  // namespace detail

inline Result correct(const std::vector<NoteIn>& in, const Options& O, const Key* forced = nullptr) {
    Result R;
    R.key = forced ? *forced : detectKey(in);
    const auto sc = scaleMask(R.key);
    auto inScale = [&](int p) { return sc[size_t(((p % 12) + 12) % 12)]; };
    const size_t n = in.size();
    R.pitch.resize(n);
    if (!n) return R;
    // ordre temporel ; groupes de notes simultanées (attaques à moins d'un 1/32 de temps)
    std::vector<size_t> ord(n);
    for (size_t i = 0; i < n; ++i) ord[i] = i;
    std::sort(ord.begin(), ord.end(), [&](size_t a, size_t b) { return in[a].t < in[b].t || (in[a].t == in[b].t && in[a].pitch > in[b].pitch); });
    std::vector<std::vector<size_t>> groups;
    for (size_t k : ord) {
        if (!groups.empty() && std::fabs(in[k].t - in[groups.back()[0]].t) < 0.125) groups.back().push_back(k);
        else groups.push_back({k});
    }
    // candidats d'une note
    auto cands = [&](const NoteIn& x) {
        std::vector<int> c;
        int r = int(std::lround(x.pitch));
        for (int s = -O.maxShift; s <= O.maxShift; ++s) c.push_back(r + s);
        if (O.allowOctave) { c.push_back(r + 12); c.push_back(r - 12); }
        c.erase(std::remove_if(c.begin(), c.end(), [](int p) { return p < 0 || p > 127; }), c.end());
        return c;
    };
    // note de passage / broderie : courte, encadrée par des voisines observées à ±2 demi-tons
    auto relief = [&](size_t gi) {
        const NoteIn& x = in[groups[gi][0]];
        if (gi == 0 || gi + 1 >= groups.size()) return 0.0;
        double pp = in[groups[gi - 1][0]].pitch, np = in[groups[gi + 1][0]].pitch;
        bool stepwise = std::fabs(x.pitch - pp) <= 2.2 && std::fabs(np - x.pitch) <= 2.2;
        bool shortNote = x.d <= 0.5 + 1e-9;
        return stepwise && shortNote ? O.passingRelief : 0.0;
    };
    auto emit = [&](const NoteIn& x, int c, double rel) {
        double dev = c - x.pitch;
        double e = std::abs(c - int(std::lround(x.pitch))) >= 12 ? O.octaveCost + O.alpha * std::pow(std::fabs(dev) - 12, 2)   // autre octave
                                                                  : O.alpha * dev * dev;
        if (!inScale(c)) e += O.beta * (1 - rel);
        return e;
    };
    // 1) ligne mélodique (note la plus aiguë de chaque groupe) : Viterbi
    const size_t G = groups.size();
    std::vector<std::vector<int>> C(G);
    std::vector<std::vector<double>> cost(G);
    std::vector<std::vector<int>> back(G);
    for (size_t g = 0; g < G; ++g) {
        const NoteIn& x = in[groups[g][0]];
        C[g] = cands(x);
        double rel = relief(g);
        cost[g].assign(C[g].size(), std::numeric_limits<double>::infinity());
        back[g].assign(C[g].size(), -1);
        for (size_t j = 0; j < C[g].size(); ++j) {
            double e = emit(x, C[g][j], rel);
            if (g == 0) { cost[g][j] = e; continue; }
            for (size_t i = 0; i < C[g - 1].size(); ++i) {
                int a = C[g - 1][i], b = C[g][j];
                double tr = O.gamma * std::log2(1.0 + std::abs(b - a)) + O.delta * detail::badInterval(a, b, sc);
                // répétition créée par la correction (absente de l'original) : un mouvement conjoint est plus probable
                double obsA = in[groups[g - 1][0]].pitch, obsB = x.pitch;
                if (a == b && std::abs(obsA - obsB) > 0.5) tr += O.repeatCost;
                double v = cost[g - 1][i] + tr + e;
                if (v < cost[g][j]) { cost[g][j] = v; back[g][j] = int(i); }
            }
        }
    }
    std::vector<int> melody(G);
    size_t bj = size_t(std::min_element(cost[G - 1].begin(), cost[G - 1].end()) - cost[G - 1].begin());
    for (size_t g = G; g-- > 0;) {
        melody[g] = C[g][bj];
        if (g > 0) bj = size_t(back[g][bj]);
    }
    // 2) autres voix des accords : fidélité + gamme + consonance avec les notes déjà choisies du groupe
    for (size_t g = 0; g < G; ++g) {
        std::vector<int> chosen = {melody[g]};
        R.pitch[groups[g][0]] = melody[g];
        for (size_t k = 1; k < groups[g].size(); ++k) {
            const NoteIn& x = in[groups[g][k]];
            int best = int(std::lround(x.pitch));
            double bestE = std::numeric_limits<double>::infinity();
            for (int c : cands(x)) {
                double e = emit(x, c, 0.0);
                for (int o : chosen) e += O.kappa * detail::dissonance(c, o) * 0.5;
                if (e < bestE) { bestE = e; best = c; }
            }
            chosen.push_back(best);
            R.pitch[groups[g][k]] = best;
        }
    }
    for (size_t i = 0; i < n; ++i) R.changed += R.pitch[i] != int(std::lround(in[i].pitch));
    return R;
}

}  // namespace audio::music

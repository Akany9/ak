// Batteur virtuel (port fidèle du générateur de la 1.6, fonction drummerNotes) :
// dix styles, complexité (densité) et force de jeu (pavé XY), remplissages, swing,
// parties activables (grosse caisse, caisse claire, charleston et cymbales, toms, percussions)
// et graine de variation. Génération déterministe : mêmes réglages → même motif.
// Sans dépendance (pas d'ImGui, pas de JSON) : testable seul.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

namespace sq::drummer {

struct Style {
    const char* id = "";
    const char* name = "";
    const char* kit = "";                       // kit-<kit>
    std::vector<int> k, kx, s, g, h, hx, oh;  // pas de doubles croches (0–15)
    bool ride = false, clap = false, rimS = false, dbl = false;
    double swing = 0;
    std::vector<int> rideP, foot, rim;
};

inline const std::vector<Style>& styles() {
    using V = std::vector<int>;
    auto mk = [](const char* id, const char* n, const char* kit, V k, V kx, V sn, V g, V h, V hx, V oh) {
        Style st;
        st.id = id; st.name = n; st.kit = kit;
        st.k = std::move(k); st.kx = std::move(kx); st.s = std::move(sn); st.g = std::move(g);
        st.h = std::move(h); st.hx = std::move(hx); st.oh = std::move(oh);
        return st;
    };
    static const std::vector<Style> v = [&] {
        const V eighths = {0, 2, 4, 6, 8, 10, 12, 14}, odds = {1, 3, 5, 7, 9, 11, 13, 15};
        std::vector<Style> r;
        r.push_back(mk("rock", "Rock", "acoustic", {0, 8}, {10, 7, 14}, {4, 12}, {15, 7}, eighths, odds, {14}));
        r.push_back(mk("pop", "Pop", "acoustic", {0, 8, 11}, {6, 14}, {4, 12}, {7, 15}, eighths, {3, 11}, {6}));
        r.push_back(mk("funk", "Funk", "acoustic", {0, 6, 10}, {3, 13, 15}, {4, 12}, {1, 7, 9, 15}, eighths, odds, {10}));
        r.push_back(mk("hiphop", "Hip-hop", "lofi", {0, 7, 10}, {3, 14}, {4, 12}, {15}, eighths, {1, 9}, {14}));
        r.back().swing = 0.35;
        r.push_back(mk("trap", "Trap", "trap", {0, 10}, {3, 7, 14}, {8}, {}, eighths, odds, {14}));
        r.back().clap = true;
        r.push_back(mk("house", "House", "e909", {0, 4, 8, 12}, {}, {}, {}, {2, 6, 10, 14}, {0, 4, 8, 12}, {2, 6, 10, 14}));
        r.back().clap = true;
        r.push_back(mk("jazz", "Jazz", "jazz", {0}, {10, 14}, {}, {3, 6, 11, 14}, {}, {}, {}));
        r.back().ride = true; r.back().swing = 0.62; r.back().rideP = {0, 4, 6, 8, 12, 14}; r.back().foot = {4, 12};
        r.push_back(mk("bossa", "Bossa nova", "jazz", {0, 6, 8, 14}, {3}, {}, {}, eighths, {}, {}));
        r.back().rim = {0, 3, 6, 10, 13};
        r.push_back(mk("reggae", "Reggae", "acoustic", {8}, {0}, {8}, {}, eighths, {}, {6}));
        r.back().rimS = true;
        r.push_back(mk("metal", "Metal", "acoustic", {0, 2, 3, 8, 10, 11}, {1, 6, 7, 14, 15}, {4, 12}, {}, eighths, {}, {}));
        r.back().dbl = true;
        return r;
    }();
    return v;
}

inline const Style& style(std::string_view id) {
    for (auto& s : styles())
        if (id == s.id) return s;
    return styles()[0];  // rock par défaut, comme la 1.6
}

struct Params {
    std::string style = "pop";
    double c = 0.5;       // complexité (horizontal du pavé)
    double l = 0.6;       // force de jeu (vertical du pavé)
    double fills = 0.5;   // remplissages
    double swing = -1;    // < 0 : swing du style
    int seed = 0;         // « Nouvelle variation »
    bool kick = true, snare = true, hat = true, toms = true, perc = true;
};

struct Hit { double t, d; int m, v; };

// Générateur de la 1.6 (mulberry32 modifié), à l'identique.
struct Rng {
    uint32_t s;
    explicit Rng(uint32_t seed) : s(seed) {}
    double operator()() {
        s += 1831565813u;
        uint32_t q = s;
        q = (q ^ (q >> 15)) * (q | 1u);
        q ^= q + (q ^ (q >> 7)) * (q | 61u);
        return double(q ^ (q >> 14)) / 4294967296.0;
    }
};

inline uint32_t hashStr(std::string_view s) {
    uint32_t v = 2166136261u;
    for (unsigned char c : s) { v ^= c; v *= 16777619u; }
    return v;
}

// Motif d'une région de `len` noires, mesure tsNum/tsDen. `key` identifie la région (graine stable).
inline std::vector<Hit> generate(const Params& q, double len, int tsNum, int tsDen, std::string_view key) {
    const Style& g = style(q.style);
    char buf[256];
    std::snprintf(buf, sizeof buf, "%s|%.4f|%.4f|%.4f|%.4f|%d|%d%d%d%d%d|%.4f|%d/%d|", q.style.c_str(), q.c, q.l, q.fills, q.swing, q.seed,
                  q.kick, q.snare, q.hat, q.toms, q.perc, len, tsNum, tsDen);
    Rng o(hashStr(std::string(buf) + std::string(key)));
    const double s = std::clamp(q.c, 0.0, 1.0), B = std::clamp(q.l, 0.0, 1.0), M = std::clamp(q.fills, 0.0, 1.0);
    const double e = tsNum * 4.0 / std::max(1, tsDen);
    const int bars = std::max(1, int(std::lround(len / e)));
    const int I = int(std::lround(e * 4));
    const double D = 0.5 + 0.5 * B;
    const double a = q.swing < 0 ? g.swing : q.swing;
    const std::string_view st = g.id;
    std::vector<Hit> C;
    auto t = [&](double G, int Y, double m, double x = 0.22) {
        if (G >= len - 1e-6) return;
        int v = int(std::floor(m * D + (o() - 0.5) * 8 + 0.5));
        C.push_back({std::round(G * 1e4) / 1e4, x, Y, std::clamp(v, 8, 127)});
    };
    auto w = [&](int G) { double Y = G / 4.0; return (G % 2 == 1 && a != 0) ? Y + a * 0.0833 : Y; };
    auto U = [&](int G) { return std::floor(G / 4) + (G % 4 == 2 ? 0.5 + a * 0.27 : (G % 4) / 4.0); };
    auto has = [](const std::vector<int>& v, int x) { return std::find(v.begin(), v.end(), x) != v.end(); };
    auto filt = [&](const std::vector<int>& v, double p) {
        std::vector<int> r;
        for (int x : v) if (o() < p) r.push_back(x);
        return r;
    };

    for (int G = 0; G < bars; ++G) {
        const double Y = G * e;
        const bool m = G % 4 == 3 || G == bars - 1;
        const bool x = q.toms && m && M > 0.08 && bars > 1 && o() < 0.35 + M * 0.65;
        const int l = x ? I - 4 : I;
        std::vector<int> K, c, p = g.k, k = g.s, y = g.h;
        if (I != 16) {
            p = {0};
            k = I == 12 ? (tsDen == 8 ? std::vector<int>{6} : std::vector<int>{4, 8}) : std::vector<int>{I / 2};
            y.clear();
            for (int W = 0; W < I; W += 2) y.push_back(W);
            if (tsDen == 8 && I == 12) { p = {0}; k = {6}; }
        }
        if (s > 0.35) c = filt(g.kx, s);
        if (s > 0.45) K = filt(g.g, s * 0.9);
        std::vector<int> Z = p;
        Z.insert(Z.end(), c.begin(), c.end());
        if (q.kick) {
            for (int W : Z)
                if (W < l) t(Y + w(W), 36, (has(p, W) ? 104 : 80) + (W % 4 == 0 ? 8 : 0), 0.25);
            if (g.dbl && s > 0.6)
                for (int W = 0; W < l; W += 2)
                    if (!has(p, W)) t(Y + W / 4.0, 36, 78, 0.12);
        }
        if (q.snare) {
            for (int W : k) {
                if (W >= l) continue;
                if (g.clap) t(Y + w(W), 39, 100);
                else if (B < 0.22 && st != "metal" && st != "funk") t(Y + w(W), 37, 90);
                else t(Y + w(W), 38, 106);
            }
            for (int W : K)
                if (W < l && !g.clap && s > 0.45) { double vv = 34 + o() * 12; t(Y + w(W), 38, vv, 0.1); }
            if (g.rimS)
                for (int W : k) t(Y + w(W), 37, 70);
        }
        if (q.hat) {
            if (g.ride) {
                std::vector<int> rp = g.rideP.empty() ? std::vector<int>{0, 4, 8, 12} : g.rideP;
                for (int W : rp)
                    if (W < l) t(Y + U(W), 51, W % 8 == 0 ? 92 : 74);
                for (int W : g.foot)
                    if (W < l) t(Y + W / 4.0, 42, 70, 0.1);
                if (s > 0.4)
                    for (int W : {3, 11})
                        if (o() < s) { double vv = 30 + o() * 14; t(Y + U(W), 38, vv, 0.1); }
            } else if (st == "house") {
                for (int W : g.hx) if (W < l) t(Y + W / 4.0, 42, 70, 0.08);
                for (int W : g.oh) if (W < l) t(Y + W / 4.0, 46, 86, 0.2);
                if (s > 0.5)
                    for (int W = 1; W < l; W += 2)
                        if (o() < s * 0.6) t(Y + W / 4.0, 42, 44, 0.06);
            } else if (st == "bossa") {
                for (int W : y) if (W < l) t(Y + W / 4.0, 42, W % 4 == 0 ? 80 : 58, 0.1);
                for (int W : g.rim) if (W < l) t(Y + W / 4.0, 37, 72, 0.1);
            } else {
                std::vector<int> Wv;
                if (s < 0.35) {
                    for (int z : y) if (z % 4 == 0 || (st != "rock" && z % 4 == 2)) Wv.push_back(z);
                } else Wv = y;
                std::vector<int> O;
                if (st == "trap") {
                    O = g.h;
                    if (s > 0.4) { auto f = filt(g.hx, s * 0.8); O.insert(O.end(), f.begin(), f.end()); }
                } else if (s > 0.75) {
                    O = y;
                    O.insert(O.end(), g.hx.begin(), g.hx.end());
                } else O = Wv;
                const int X = B > 0.72 && st != "funk" && st != "hiphop" ? 51 : 42;
                for (int z : O) {
                    if (z >= l) continue;
                    double R = z % 4 == 0 ? 1 : z % 2 == 0 ? 0.78 : 0.55;
                    t(Y + w(z), X, 84 * R, X == 51 ? 0.4 : 0.1);
                }
                if (s > 0.5 && q.perc && o() < s * 0.8)
                    for (int z : g.oh)
                        if (z < l && o() < 0.6) t(Y + w(z), 46, 80, 0.25);
            }
        }
        if (q.perc && st == "reggae" && s > 0.5) t(Y + 3.5, 70, 60);
        if (q.perc && (st == "pop" || st == "rock") && s > 0.65 && o() < 0.5) t(Y + 3.5, 54, 52);
        if (G % 4 == 0 && B > 0.7 && q.hat && (G == 0 || o() < 0.5)) t(Y, 49, 100, 1.5);
        if (x) {
            const double W = e - 1;
            static const int O[4][2] = {{50, 0}, {50, 25}, {47, 50}, {43, 75}}, X[4][2] = {{38, 0}, {38, 25}, {50, 50}, {47, 75}};
            const auto& F = o() < 0.5 ? O : X;
            for (int J = 0; J < 4; ++J) t(Y + W + F[J][1] / 100.0, F[J][0], 84 + J * 5, 0.2);
            if (s > 0.5 && o() < 0.6) t(Y + W, 36, 100);
            if (G == bars - 1 && B > 0.5) t(Y + e, 49, 108, 1.2);
        }
    }
    std::stable_sort(C.begin(), C.end(), [](const Hit& A, const Hit& Bh) { return A.t < Bh.t; });
    return C;
}

// Couloirs de l'aperçu (comme la 1.6)
struct Lane { const char* name; std::array<int, 7> notes; };
inline const std::array<Lane, 5>& lanes() {
    static const std::array<Lane, 5> L = {{{"Grosse caisse", {36, 35}},
                                           {"Caisse claire", {38, 37, 39, 40}},
                                           {"Charleston", {42, 44, 46}},
                                           {"Toms", {50, 47, 43, 45, 48, 41}},
                                           {"Cymbales & perc.", {49, 51, 57, 53, 54, 56, 70}}}};
    return L;
}
inline int laneOf(int m) {
    for (size_t i = 0; i < lanes().size(); ++i)
        for (int n : lanes()[i].notes)
            if (n && n == m) return int(i);
    return -1;
}

}  // namespace sq::drummer

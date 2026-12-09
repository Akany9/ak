// Reconnaissance optique de partitions (OMR) sur une image en niveaux de gris, sans dépendance.
//   1. binarisation (Otsu) et redressement (inclinaison estimée par projection, cisaillement) ;
//   2. statistiques de plages : épaisseur de ligne t et interligne d (mode des plages noires / blanches) ;
//   3. portées : rangées à forte projection groupées par 5 à intervalle régulier, étendue horizontale ;
//      systèmes : portées reliées à gauche par un trait vertical (accolade de piano, conducteur) ;
//   4. effacement des lignes de portée et des lignes supplémentaires (pixels dont la plage verticale ≤ t + 2) ;
//   5. clés (sol / fa / ut) par la hauteur et la position de la première grande composante, armure (dièses
//      ou bémols consécutifs après la clé) ;
//   6. têtes de notes : pleines (taux de remplissage d'une boîte d × 0,6d sur la grille des degrés), creuses
//      (anneau noir + centre blanc), suppression des non-maxima ; hampes (plage verticale ≥ 2,3d), crochets et
//      ligatures (plages traversées le long de la hampe), points, altérations accidentelles (traits verticaux) ;
//   7. silences (pause, demi-pause, soupir, demi-soupir) par la forme des composantes isolées ;
//   8. barres de mesure (trait couvrant exactement la portée, sans tête), mesures, temps : les événements
//      d'une même colonne commencent ensemble, la colonne suivante démarre après la plus courte durée ;
//      la longueur de mesure la plus fréquente donne le chiffrage.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>

#include "image_decode.hpp"

namespace omr {

struct Staff {
    std::array<double, 5> line{};   // ordonnées des lignes (haut → bas)
    double d = 10, t = 2;           // interligne, épaisseur
    int x0 = 0, x1 = 0;             // étendue horizontale
    int clef = 0;                   // 0 sol, 1 fa, 2 ut 3e
    int keySharps = 0;              // armure (+ dièses, − bémols)
    int system = 0, index = 0;      // système, rang dans le système
    int headerEnd = 0;              // x après clé + armure (+ chiffrage)
    double top() const { return line[0]; }
    double bottom() const { return line[4]; }
};
struct Head {
    double x = 0, y = 0;            // centre
    int staff = 0, step = 0;        // degré : 0 = ligne du bas, +1 par demi-interligne vers le haut
    bool filled = true, stem = false, dot = false;
    int stemX = 0, stemEnd = 0, stemDir = 0;   // +1 vers le haut, −1 vers le bas
    int beams = 0;
    int acc = 0;                    // 1 ♯, −1 ♭, 2 ♮
    double beats = 1;
    int midi = 60;
};
struct Rest { double x = 0, y = 0; int staff = 0; double beats = 1; bool whole = false; };
struct Bar { double x = 0; int staff = 0; };

struct Page {
    int w = 0, h = 0;
    double skewDeg = 0;
    std::vector<Staff> staves;
    std::vector<Head> heads;
    std::vector<Rest> rests;
    std::vector<Bar> bars;
    std::string log;
};

struct OutNote { double beat = 0, beats = 1; int midi = 60, vel = 90; };
struct Score {
    std::vector<std::vector<OutNote>> parts;   // une partie par rang de portée dans le système
    std::vector<int> partClef;
    int tsNum = 4, tsDen = 4, keySharps = 0;
    double measureBeats = 4;
    int measures = 0;
    std::string log;
};

namespace detail {
struct Bin {
    int w = 0, h = 0;
    std::vector<uint8_t> b;   // 1 = noir
    bool at(int x, int y) const { return x >= 0 && y >= 0 && x < w && y < h && b[size_t(y) * size_t(w) + size_t(x)]; }
    void set(int x, int y, bool v) { if (x >= 0 && y >= 0 && x < w && y < h) b[size_t(y) * size_t(w) + size_t(x)] = v; }
};
struct Integral {
    int w = 0, h = 0;
    std::vector<int> s;
    void build(const Bin& B) {
        w = B.w;
        h = B.h;
        s.assign(size_t(w + 1) * size_t(h + 1), 0);
        for (int y = 0; y < h; ++y) {
            int row = 0;
            for (int x = 0; x < w; ++x) {
                row += B.b[size_t(y) * size_t(w) + size_t(x)];
                s[size_t(y + 1) * size_t(w + 1) + size_t(x + 1)] = s[size_t(y) * size_t(w + 1) + size_t(x + 1)] + row;
            }
        }
    }
    int sum(int x0, int y0, int x1, int y1) const {   // [x0,x1) × [y0,y1)
        x0 = std::clamp(x0, 0, w); x1 = std::clamp(x1, 0, w); y0 = std::clamp(y0, 0, h); y1 = std::clamp(y1, 0, h);
        if (x1 <= x0 || y1 <= y0) return 0;
        auto S = [&](int x, int y) { return s[size_t(y) * size_t(w + 1) + size_t(x)]; };
        return S(x1, y1) - S(x0, y1) - S(x1, y0) + S(x0, y0);
    }
    double ratio(double cx, double cy, double hw, double hh) const {
        int x0 = int(std::lround(cx - hw)), x1 = int(std::lround(cx + hw)), y0 = int(std::lround(cy - hh)), y1 = int(std::lround(cy + hh));
        int area = std::max(1, (x1 - x0) * (y1 - y0));
        return double(sum(x0, y0, x1, y1)) / area;
    }
};
struct Comp { int x0, y0, x1, y1, n; };   // boîte englobante inclusive, nombre de pixels

inline int otsu(const Gray& g) {
    std::array<double, 256> hist{};
    for (uint8_t v : g.px) hist[v] += 1;
    double total = double(g.px.size()), sum = 0;
    for (int i = 0; i < 256; ++i) sum += i * hist[size_t(i)];
    double sumB = 0, wB = 0, best = -1;
    int thr = 128;
    for (int t = 0; t < 256; ++t) {
        wB += hist[size_t(t)];
        if (wB == 0) continue;
        double wF = total - wB;
        if (wF == 0) break;
        sumB += t * hist[size_t(t)];
        double mB = sumB / wB, mF = (sum - sumB) / wF, v = wB * wF * (mB - mF) * (mB - mF);
        if (v > best) { best = v; thr = t; }
    }
    return std::clamp(thr, 40, 220);
}

// longueur de la plage verticale noire passant par (x, y), avec tolérance de « gap » pixels blancs
inline int vRun(const Bin& B, int x, int y, int dir, int maxLen, int gap = 1) {
    int len = 0, miss = 0, last = 0;
    for (int k = 0; k < maxLen; ++k) {
        int yy = y + dir * k;
        if (yy < 0 || yy >= B.h) break;
        if (B.at(x, yy)) { miss = 0; last = k + 1; }
        else if (++miss > gap) break;
        len = last;
    }
    return len;
}

inline std::vector<Comp> components(const Bin& B, std::vector<int>& label) {
    label.assign(B.b.size(), -1);
    std::vector<Comp> out;
    std::vector<int> stack;
    for (int y = 0; y < B.h; ++y)
        for (int x = 0; x < B.w; ++x) {
            size_t i = size_t(y) * size_t(B.w) + size_t(x);
            if (!B.b[i] || label[i] >= 0) continue;
            int id = int(out.size());
            Comp c{x, y, x, y, 0};
            stack.assign(1, int(i));
            label[i] = id;
            while (!stack.empty()) {
                int p = stack.back();
                stack.pop_back();
                int px = p % B.w, py = p / B.w;
                ++c.n;
                c.x0 = std::min(c.x0, px); c.x1 = std::max(c.x1, px); c.y0 = std::min(c.y0, py); c.y1 = std::max(c.y1, py);
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx) {
                        int qx = px + dx, qy = py + dy;
                        if (qx < 0 || qy < 0 || qx >= B.w || qy >= B.h) continue;
                        size_t q = size_t(qy) * size_t(B.w) + size_t(qx);
                        if (B.b[q] && label[q] < 0) { label[q] = id; stack.push_back(int(q)); }
                    }
            }
            out.push_back(c);
        }
    return out;
}

// altération : 1 ♯, −1 ♭, 2 ♮, 0 inconnue. cy : ordonnée de la note visée (ou NaN pour l'armure)
inline int classifyAccidental(const Bin& B, const Comp& c, double d) {
    double h = c.y1 - c.y0 + 1, w = c.x1 - c.x0 + 1;
    if (h < 1.6 * d || h > 3.8 * d || w < 0.35 * d || w > 1.5 * d) return 0;
    // traits verticaux : colonnes dont la plus longue plage ≥ 1,3d
    struct S { int x, top, bot; };
    std::vector<S> strokes;
    for (int x = c.x0; x <= c.x1; ++x) {
        int best = 0, bTop = 0, run = 0, top = 0;
        for (int y = c.y0; y <= c.y1 + 1; ++y) {
            if (y <= c.y1 && B.at(x, y)) { if (!run) top = y; ++run; }
            else { if (run > best) { best = run; bTop = top; } run = 0; }
        }
        if (best >= 1.3 * d) {
            if (!strokes.empty() && x - strokes.back().x <= std::max(2.0, 0.15 * d)) {
                strokes.back().top = std::min(strokes.back().top, bTop);
                strokes.back().bot = std::max(strokes.back().bot, bTop + best - 1);
                strokes.back().x = x;
            } else strokes.push_back({x, bTop, bTop + best - 1});
        }
    }
    if (strokes.size() == 1) {
        // bémol : trait à gauche, panse en bas à droite
        if (strokes[0].x - c.x0 < 0.4 * w) return -1;
        return 0;
    }
    if (strokes.size() >= 2) {
        auto& a = strokes.front();
        auto& b = strokes.back();
        double dTop = b.top - a.top, dBot = b.bot - a.bot;
        if (dTop > 0.45 * d && dBot > 0.45 * d) return 2;   // bécarre : trait gauche haut, trait droit bas
        return 1;
    }
    return 0;
}
}  // namespace detail

// ---------------------------------------------------------------------------- analyse d'une page
inline Page analyze(const Gray& gIn) {
    using namespace detail;
    Page P;
    P.w = gIn.w;
    P.h = gIn.h;
    if (gIn.w < 64 || gIn.h < 64) { P.log = "image trop petite"; return P; }
    Bin B;
    B.w = gIn.w;
    B.h = gIn.h;
    B.b.resize(gIn.px.size());
    int thr = otsu(gIn);
    size_t blackCount = 0;
    for (size_t i = 0; i < gIn.px.size(); ++i) { B.b[i] = gIn.px[i] < thr; blackCount += B.b[i]; }
    if (blackCount > gIn.px.size() * 6 / 10)   // négatif
        for (auto& v : B.b) v ^= 1;

    // ---- inclinaison : variance de la projection horizontale pour des angles de −2° à 2°
    {
        std::vector<std::pair<int, int>> pts;
        for (int y = 0; y < B.h; y += 2)
            for (int x = 0; x < B.w; x += 3)
                if (B.at(x, y)) pts.push_back({x, y});
        double bestA = 0, bestS = -1;
        std::vector<int> hist(size_t(B.h) + 400);
        for (int ai = -20; ai <= 20; ++ai) {
            double a = ai * 0.1 * 3.14159265358979 / 180, ta = std::tan(a);
            std::fill(hist.begin(), hist.end(), 0);
            for (auto& [x, y] : pts) {
                int r = int(std::lround(y - x * ta)) + 200;
                if (r >= 0 && r < int(hist.size())) ++hist[size_t(r)];
            }
            double s = 0;
            for (int v : hist) s += double(v) * v;
            if (s > bestS * 1.0005) { bestS = s; bestA = a; }
        }
        P.skewDeg = bestA * 180 / 3.14159265358979;
        if (std::abs(P.skewDeg) >= 0.05) {
            double ta = std::tan(bestA);
            Bin R = B;
            std::fill(R.b.begin(), R.b.end(), 0);
            for (int x = 0; x < B.w; ++x) {
                int off = int(std::lround(x * ta));
                for (int y = 0; y < B.h; ++y) R.set(x, y, B.at(x, y + off));
            }
            B = std::move(R);
        }
    }

    // ---- épaisseur de ligne et interligne
    std::vector<int> blackRuns(256, 0), whiteRuns(512, 0);
    for (int x = 0; x < B.w; x += 2) {
        int run = 0;
        bool col = false;
        for (int y = 0; y <= B.h; ++y) {
            bool v = y < B.h && B.at(x, y);
            if (y < B.h && v == col) { ++run; continue; }
            if (run > 0) {
                if (col && run < 256) ++blackRuns[size_t(run)];
                else if (!col && run < 512) ++whiteRuns[size_t(run)];
            }
            col = v;
            run = 1;
        }
    }
    int t = int(std::max_element(blackRuns.begin() + 1, blackRuns.end()) - blackRuns.begin());
    int sp = int(std::max_element(whiteRuns.begin() + 2, whiteRuns.end()) - whiteRuns.begin());
    double d0 = t + sp;
    if (sp < 3 || d0 < 5) { P.log = "aucune portée détectée"; return P; }

    // ---- lignes de portée : projection horizontale
    std::vector<int> proj(size_t(B.h), 0);
    for (int y = 0; y < B.h; ++y) {
        int c = 0;
        for (int x = 0; x < B.w; ++x) c += B.b[size_t(y) * size_t(B.w) + size_t(x)];
        proj[size_t(y)] = c;
    }
    int mx = *std::max_element(proj.begin(), proj.end());
    struct L { double y; int y0, y1; };
    std::vector<L> lines;
    for (int y = 0; y < B.h;) {
        if (proj[size_t(y)] < mx * 0.35) { ++y; continue; }
        int y0 = y;
        double sw = 0, sy = 0;
        while (y < B.h && proj[size_t(y)] >= mx * 0.35) { sw += proj[size_t(y)]; sy += double(y) * proj[size_t(y)]; ++y; }
        if (y - y0 <= std::max(3 * t, t + 4)) lines.push_back({sy / sw, y0, y - 1});
    }
    for (size_t i = 0; i + 4 < lines.size();) {
        std::array<double, 4> gaps;
        bool ok = true;
        for (int k = 0; k < 4; ++k) {
            gaps[size_t(k)] = lines[i + size_t(k) + 1].y - lines[i + size_t(k)].y;
            if (gaps[size_t(k)] < 0.6 * d0 || gaps[size_t(k)] > 1.5 * d0) ok = false;
        }
        if (ok) {
            double gmin = *std::min_element(gaps.begin(), gaps.end()), gmax = *std::max_element(gaps.begin(), gaps.end());
            ok = gmax < gmin * 1.35;
        }
        if (!ok) { ++i; continue; }
        Staff S;
        for (int k = 0; k < 5; ++k) S.line[size_t(k)] = lines[i + size_t(k)].y;
        S.d = (S.line[4] - S.line[0]) / 4;
        S.t = t;
        // étendue : colonnes où ≥ 4 lignes sur 5 sont noires
        auto onLine = [&](int x, int k) {
            int yc = int(std::lround(S.line[size_t(k)]));
            for (int dy = -t; dy <= t; ++dy) if (B.at(x, yc + dy)) return true;
            return false;
        };
        int best0 = 0, best1 = -1, cur0 = -1;
        int gap = 0;
        for (int x = 0; x <= B.w; ++x) {
            int cnt = 0;
            if (x < B.w) for (int k = 0; k < 5; ++k) cnt += onLine(x, k);
            if (cnt >= 4) { if (cur0 < 0) cur0 = x; gap = 0; }
            else if (cur0 >= 0 && ++gap > int(S.d)) {
                int end = x - gap;
                if (end - cur0 > best1 - best0) { best0 = cur0; best1 = end; }
                cur0 = -1;
                gap = 0;
            }
        }
        S.x0 = best0;
        S.x1 = best1;
        if (S.x1 - S.x0 > 10 * S.d) P.staves.push_back(S);
        i += 5;
    }
    if (P.staves.empty()) { P.log = "aucune portée détectée"; return P; }
    double d = 0;
    for (auto& S : P.staves) d += S.d;
    d /= double(P.staves.size());

    // ---- systèmes : portées reliées par un trait vertical au début
    {
        int sys = 0, idx = 0;
        for (size_t i = 0; i < P.staves.size(); ++i) {
            if (i > 0) {
                auto& A = P.staves[i - 1];
                auto& Bs = P.staves[i];
                bool linked = false;
                int xa = std::max(A.x0, Bs.x0);
                for (int x = xa - int(0.6 * d); x <= xa + int(0.6 * d) && !linked; ++x) {
                    int y0 = int(A.bottom()), y1 = int(Bs.top());
                    int blk = 0;
                    for (int y = y0; y <= y1; ++y) blk += B.at(x, y);
                    linked = y1 > y0 && blk >= (y1 - y0 + 1) * 0.92;
                }
                if (linked) ++idx;
                else { ++sys; idx = 0; }
            }
            P.staves[i].system = sys;
            P.staves[i].index = idx;
        }
    }

    // ---- effacement des lignes de portée et des lignes supplémentaires
    Bin N = B;
    auto eraseRow = [&](double yc, int xa, int xb, double tt) {
        int yi = int(std::lround(yc));
        int half = int(std::ceil(tt / 2)) + 1;
        for (int x = std::max(0, xa); x <= std::min(B.w - 1, xb); ++x) {
            int yy = -1;
            for (int dy = 0; dy <= half && yy < 0; ++dy) {
                if (B.at(x, yi + dy)) yy = yi + dy;
                else if (B.at(x, yi - dy)) yy = yi - dy;
            }
            if (yy < 0) continue;
            int up = vRun(B, x, yy, -1, int(tt) * 3 + 6, 0), dn = vRun(B, x, yy, 1, int(tt) * 3 + 6, 0);
            if (up + dn - 1 <= tt + 2)
                for (int y = yy - up + 1; y <= yy + dn - 1; ++y) N.set(x, y, false);
        }
    };
    for (auto& S : P.staves) {
        for (int k = 0; k < 5; ++k) eraseRow(S.line[size_t(k)], S.x0 - 2, S.x1 + 2, S.t);
        for (int k = 1; k <= 5; ++k)
            for (double yc : {S.top() - k * S.d, S.bottom() + k * S.d}) {
                // lignes supplémentaires : plages horizontales de 1 à 3,5 interlignes
                int yi = int(std::lround(yc));
                for (int x = S.x0; x <= S.x1;) {
                    int yy = -1;
                    for (int dy = -1; dy <= 1 && yy < 0; ++dy) if (B.at(x, yi + dy)) yy = yi + dy;
                    if (yy < 0) { ++x; continue; }
                    int x2 = x;
                    while (x2 <= S.x1 && (B.at(x2, yy) || B.at(x2, yy - 1) || B.at(x2, yy + 1))) ++x2;
                    if (x2 - x >= 1.0 * S.d && x2 - x <= 3.5 * S.d) eraseRow(yy, x, x2 - 1, S.t);
                    x = x2 + 1;
                }
            }
    }
    Integral I;
    I.build(N);
    std::vector<int> label;
    auto comps = components(N, label);
    std::vector<bool> usedComp(comps.size(), false);   // altérations, clés : exclues des silences

    // ---- clé et armure
    for (auto& S : P.staves) {
        double ds = S.d;
        int clefIdx = -1;
        for (size_t c = 0; c < comps.size(); ++c) {
            auto& C = comps[c];
            if (C.x0 < S.x0 - ds || C.x0 > S.x0 + 4 * ds) continue;
            if (C.y1 < S.top() - ds || C.y0 > S.bottom() + ds) continue;
            double h = C.y1 - C.y0 + 1;
            if (h < 2.4 * ds || C.x1 - C.x0 + 1 > 4 * ds || C.x1 - C.x0 < 0.6 * ds) continue;
            if (clefIdx < 0 || C.x0 < comps[size_t(clefIdx)].x0) clefIdx = int(c);
        }
        int hdr = S.x0 + int(ds);
        if (clefIdx >= 0) {
            auto& C = comps[size_t(clefIdx)];
            double above = S.top() - C.y0, below = C.y1 - S.bottom();
            if (above > 0.8 * ds && below > 0.6 * ds) S.clef = 0;
            else if (C.y1 < S.bottom() - 0.7 * ds) S.clef = 1;
            else S.clef = 2;
            hdr = C.x1 + 1;
            // armure : altérations consécutives
            int sharps = 0, flats = 0, x = hdr;
            for (int guard = 0; guard < 8; ++guard) {
                int bestC = -1;
                for (size_t c = 0; c < comps.size(); ++c) {
                    auto& A = comps[c];
                    if (A.x0 < x || A.x0 > x + 1.6 * ds || A.y1 - A.y0 < 0.8 * ds) continue;
                    if (A.y1 < S.top() - 2 * ds || A.y0 > S.bottom() + 1.5 * ds) continue;
                    if (bestC < 0 || A.x0 < comps[size_t(bestC)].x0) bestC = int(c);
                }
                if (bestC < 0) break;
                int k = classifyAccidental(N, comps[size_t(bestC)], ds);
                if (k == 1 && !flats) ++sharps;
                else if (k == -1 && !sharps) ++flats;
                else break;
                x = comps[size_t(bestC)].x1 + 1;
                hdr = x;
            }
            S.keySharps = std::min(sharps, 7) - std::min(flats, 7);
        } else if (S.index == 1) S.clef = 1;
        // chiffrage éventuel : chiffres empilés juste après (deux composantes l'une au-dessus de l'autre)
        for (size_t c = 0; c < comps.size(); ++c) {
            auto& A = comps[c];
            if (A.x0 < hdr || A.x0 > hdr + 1.8 * ds) continue;
            double h = A.y1 - A.y0 + 1;
            bool inUpper = A.y0 >= S.top() - 0.4 * ds && A.y1 <= S.line[2] + 0.4 * ds;
            bool inLower = A.y0 >= S.line[2] - 0.4 * ds && A.y1 <= S.bottom() + 0.4 * ds;
            if ((inUpper || inLower) && h > 1.4 * ds && h < 2.4 * ds) hdr = std::max(hdr, A.x1 + 1);
        }
        S.headerEnd = hdr;
    }

    // ---- têtes de notes
    struct Cand { double x, y, score; int staff, step; bool filled; };
    std::vector<Cand> cands;
    for (size_t si = 0; si < P.staves.size(); ++si) {
        auto& S = P.staves[si];
        double ds = S.d;
        for (int step = -10; step <= 18; ++step) {
            double y = S.bottom() - step * ds / 2;
            if (y < ds || y > N.h - ds) continue;
            for (int x = S.headerEnd + int(ds / 2); x < S.x1 - int(ds / 3); ++x) {
                double r = I.ratio(x, y, 0.45 * ds, 0.3 * ds);
                if (r > 0.8) {
                    double rv = I.ratio(x, y, 0.22 * ds, 0.42 * ds);
                    double rl = I.ratio(x - 1.25 * ds, y, 0.45 * ds, 0.3 * ds), rr = I.ratio(x + 1.25 * ds, y, 0.45 * ds, 0.3 * ds);
                    if (rv > 0.8 && !(rl > 0.6 && rr > 0.6)) cands.push_back({double(x), y, r + rv, int(si), step, true});
                    continue;
                }
                // tête creuse : anneau noir, centre blanc
                double rc = I.ratio(x, y, 0.16 * ds, 0.1 * ds);
                if (rc > 0.25) continue;
                int hit = 0;
                for (int k = 0; k < 16; ++k) {
                    double a = k * 3.14159265358979 / 8;
                    double px = x + std::cos(a) * 0.58 * ds, py = y + std::sin(a) * 0.4 * ds;
                    bool on = false;
                    for (int dd = -1; dd <= 1 && !on; ++dd) on = N.at(int(std::lround(px + dd * std::cos(a) * ds * 0.08)), int(std::lround(py + dd * std::sin(a) * ds * 0.08)));
                    hit += on;
                }
                if (hit >= 13) {
                    // largeur du contour : les têtes ont un trou ≤ 0,8d de large
                    double wr = I.ratio(x, y, 0.75 * ds, 0.55 * ds);
                    if (wr > 0.3 && wr < 0.75) cands.push_back({double(x), y, hit / 16.0 + 0.5, int(si), step, false});
                }
            }
        }
    }
    std::sort(cands.begin(), cands.end(), [](const Cand& a, const Cand& b) { return a.score > b.score; });
    std::vector<Cand> kept;
    for (auto& c : cands) {
        double ds = P.staves[size_t(c.staff)].d;
        bool clash = false;
        for (auto& k : kept)
            if (std::abs(k.x - c.x) < 0.85 * ds && std::abs(k.y - c.y) < 0.7 * ds) { clash = true; break; }
        if (!clash) kept.push_back(c);
    }
    // centrage horizontal : milieu de la plage noire de la tête
    for (auto& c : kept) {
        int y = int(std::lround(c.y)), x = int(std::lround(c.x));
        if (!c.filled) continue;
        int a = x, b = x;
        while (a > 0 && N.at(a - 1, y) && x - a < P.staves[size_t(c.staff)].d) --a;
        while (b < N.w - 1 && N.at(b + 1, y) && b - x < P.staves[size_t(c.staff)].d) ++b;
        c.x = (a + b) / 2.0;
    }

    // ---- hampes, ligatures, crochets, points
    for (auto& c : kept) {
        auto& S = P.staves[size_t(c.staff)];
        double ds = S.d;
        Head H;
        H.x = c.x;
        H.y = c.y;
        H.staff = c.staff;
        H.step = c.step;
        H.filled = c.filled;
        int bestLen = 0, bestX = 0, bestDir = 0;
        for (int dir : {1, -1}) {
            int xa = int(c.x + (dir > 0 ? 0.3 : -0.85) * ds), xb = int(c.x + (dir > 0 ? 0.85 : -0.3) * ds);
            for (int x = xa; x <= xb; ++x)
                for (int dy = -int(0.3 * ds); dy <= int(0.3 * ds); dy += std::max(1, int(ds / 8))) {
                    int len = vRun(N, x, int(c.y) + dy, dir > 0 ? -1 : 1, int(8 * ds), 2);
                    if (len > bestLen) { bestLen = len; bestX = x; bestDir = dir; H.stemEnd = int(c.y) + dy + (dir > 0 ? -len : len); }
                }
        }
        auto thinAt = [&](int x, int y) {
            int a = x, b = x;
            while (a > 0 && N.at(a - 1, y) && x - a < ds) --a;
            while (b < N.w - 1 && N.at(b + 1, y) && b - x < ds) ++b;
            return b - a + 1 <= std::max(3.0, 0.4 * ds);
        };
        if (bestLen >= 2.3 * ds) {
            int thin = 0;
            for (double f : {0.45, 0.65, 0.85}) thin += thinAt(bestX, int(std::lround(c.y + (H.stemEnd - c.y) * f)));
            if (thin < 2) bestLen = 0;
            // une hampe dépasse la tête la plus éloignée qu'elle traverse d'au moins 1,8 interligne
            double far = c.y;
            for (auto& k : kept)
                if (std::abs(k.x - c.x) < 0.9 * ds && (k.y - c.y) * (H.stemEnd - c.y) > 0 && std::abs(k.y - c.y) < std::abs(H.stemEnd - c.y))
                    if (std::abs(k.y - c.y) > std::abs(far - c.y)) far = k.y;
            if (std::abs(H.stemEnd - far) < 1.8 * ds) bestLen = 0;
        }
        if (bestLen >= 2.3 * ds) {
            H.stem = true;
            H.stemX = bestX;
            H.stemDir = bestDir;
        }
        if (c.filled && !H.stem) continue;    // une tête pleine a toujours une hampe
        if (H.stem) {
            // compte les plages noires traversées à côté de la hampe, de l'extrémité vers la tête
            int best = 0;
            for (double off : {0.35, -0.35, 0.6}) {
                int x = int(std::lround(H.stemX + off * ds));
                int from = H.stemEnd, to = int(c.y - H.stemDir * 1.0 * ds);
                int step = from < to ? 1 : -1, runs = 0, run = 0;
                for (int y = from - step * int(0.2 * ds); y != to; y += step) {
                    if (N.at(x, y)) ++run;
                    else { if (run >= 0.22 * ds) ++runs; run = 0; }
                }
                if (run >= 0.22 * ds) ++runs;
                best = std::max(best, runs);
            }
            H.beams = c.filled ? std::min(best, 4) : 0;
        }
        // point de prolongation
        for (double dyf : {0.0, -0.5}) {
            double px = c.x + 1.25 * ds, py = c.y + dyf * ds;
            if (H.stem && H.stemDir > 0 && std::abs(px - H.stemX) < 0.4 * ds) px += 0.3 * ds;
            double r = I.ratio(px, py, 0.17 * ds, 0.17 * ds), ring = I.ratio(px, py, 0.45 * ds, 0.45 * ds);
            if (r > 0.6 && ring < 0.35) { H.dot = true; break; }
        }
        // durée
        if (!c.filled) H.beats = H.stem ? 2 : 4;
        else H.beats = 1.0 / double(1 << H.beams);
        if (H.dot) H.beats *= 1.5;
        // altération accidentelle à gauche
        for (size_t ci = 0; ci < comps.size(); ++ci) {
            auto& A = comps[ci];
            if (A.x1 < c.x - 2.8 * ds || A.x1 > c.x - 0.55 * ds) continue;
            if (c.y < A.y0 || c.y > A.y1) continue;
            int k = classifyAccidental(N, A, ds);
            if (!k) continue;
            double rel = (c.y - A.y0) / std::max(1, A.y1 - A.y0);
            if (k == -1 && rel < 0.45) continue;             // bémol : la note est au niveau de la panse (en bas)
            if ((k == 1 || k == 2) && (rel < 0.25 || rel > 0.75)) continue;
            H.acc = k;
            usedComp[ci] = true;
            break;
        }
        P.heads.push_back(H);
    }

    // ---- barres de mesure
    for (size_t si = 0; si < P.staves.size(); ++si) {
        auto& S = P.staves[si];
        double ds = S.d;
        double lastX = -1e9;
        for (int x = S.headerEnd; x <= S.x1 + 1; ++x) {
            int y0 = int(std::lround(S.top())) + 1, y1 = int(std::lround(S.bottom())) - 1;
            int blk = 0;
            for (int y = y0; y <= y1; ++y) blk += N.at(x, y);
            if (blk < (y1 - y0 + 1) * 0.95) continue;
            bool beyondUp = N.at(x, int(S.top() - 0.6 * ds)), beyondDn = N.at(x, int(S.bottom() + 0.6 * ds));
            bool linkedDn = si + 1 < P.staves.size() && P.staves[si + 1].system == S.system && N.at(x, int(S.bottom() + 1.2 * ds));
            bool linkedUp = si > 0 && P.staves[si - 1].system == S.system && N.at(x, int(S.top() - 1.2 * ds));
            if ((beyondUp && !linkedUp) || (beyondDn && !linkedDn)) continue;
            bool stemOfHead = false;
            for (auto& h : P.heads)
                if (h.staff == int(si) && h.stem && std::abs(h.stemX - x) <= 2) { stemOfHead = true; break; }
            if (stemOfHead) continue;
            // une barre est fine : pas de tête pleine juste à côté
            if (I.ratio(x - 0.6 * ds, S.line[2], 0.25 * ds, 1.5 * ds) > 0.5 && I.ratio(x + 0.6 * ds, S.line[2], 0.25 * ds, 1.5 * ds) > 0.5) continue;
            if (x - lastX > 1.0 * ds) P.bars.push_back({double(x), int(si)});
            lastX = x;
        }
    }

    // ---- silences
    for (size_t ci = 0; ci < comps.size(); ++ci) {
        if (usedComp[ci]) continue;
        auto& C = comps[ci];
        double w = C.x1 - C.x0 + 1, h = C.y1 - C.y0 + 1;
        for (size_t si = 0; si < P.staves.size(); ++si) {
            auto& S = P.staves[si];
            double ds = S.d;
            if (C.x0 < S.headerEnd || C.x1 > S.x1) continue;
            double cy = (C.y0 + C.y1) / 2.0, cx = (C.x0 + C.x1) / 2.0;
            if (cy < S.top() - 0.5 * ds || cy > S.bottom() + 0.5 * ds) continue;
            bool nearHead = false;
            for (auto& hd : P.heads)
                if (hd.staff == int(si) && hd.x > C.x0 - 0.7 * ds && hd.x < C.x1 + 0.7 * ds && hd.y > C.y0 - 0.7 * ds && hd.y < C.y1 + 0.7 * ds) { nearHead = true; break; }
            if (nearHead) break;
            double fill = double(C.n) / (w * h);
            Rest R;
            R.x = cx;
            R.y = cy;
            R.staff = int(si);
            if (w >= 0.8 * ds && w <= 1.7 * ds && h >= 0.3 * ds && h <= 0.7 * ds && fill > 0.75) {
                bool hangs = std::abs(C.y0 - S.line[1]) < 0.45 * ds;    // pause : sous la 4e ligne
                R.whole = hangs;
                R.beats = hangs ? 4 : 2;
            } else if (h >= 2.1 * ds && h <= 3.4 * ds && w >= 0.55 * ds && w <= 1.4 * ds && fill > 0.25 && fill < 0.7 && std::abs(cy - S.line[2]) < 0.8 * ds) R.beats = 1;
            else if (h >= 1.3 * ds && h < 2.1 * ds && w >= 0.6 * ds && w <= 1.4 * ds && fill > 0.2 && fill < 0.6) R.beats = 0.5;
            else break;
            P.rests.push_back(R);
            break;
        }
    }

    // ---- hauteurs (armure + altérations accidentelles, valables jusqu'à la barre)
    static const int letterPc[7] = {0, 2, 4, 5, 7, 9, 11};
    static const int sharpOrder[7] = {3, 0, 4, 1, 5, 2, 6};   // fa do sol ré la mi si (indices de lettre)
    static const int flatOrder[7] = {6, 2, 5, 1, 4, 0, 3};    // si mi la ré sol do fa
    std::vector<size_t> order(P.heads.size());
    for (size_t i = 0; i < order.size(); ++i) order[i] = i;
    std::sort(order.begin(), order.end(), [&](size_t a, size_t b) { return P.heads[a].x < P.heads[b].x; });
    std::map<std::pair<int, int>, int> local;   // (portée, degré diatonique) → altération
    std::map<int, double> lastBar;
    for (size_t oi : order) {
        auto& H = P.heads[oi];
        auto& S = P.staves[size_t(H.staff)];
        double barX = -1;
        for (auto& b : P.bars) if (b.staff == H.staff && b.x < H.x) barX = std::max(barX, b.x);
        if (lastBar[H.staff] != barX) {
            for (auto it = local.begin(); it != local.end();) it = it->first.first == H.staff ? local.erase(it) : std::next(it);
            lastBar[H.staff] = barX;
        }
        int base = S.clef == 0 ? 2 : S.clef == 1 ? -10 : -4;   // ligne du bas : mi4, sol2, fa3 (diatonique, do4 = 0)
        int D = base + H.step;
        int letter = ((D % 7) + 7) % 7, octave = 4 + (D >= 0 ? D / 7 : -((-D + 6) / 7));
        int alt = 0;
        for (int k = 0; k < std::abs(S.keySharps); ++k)
            if ((S.keySharps > 0 ? sharpOrder : flatOrder)[k] == letter) alt = S.keySharps > 0 ? 1 : -1;
        auto key = std::make_pair(H.staff, D);
        if (H.acc) local[key] = H.acc == 2 ? 0 : H.acc;
        if (auto it = local.find(key); it != local.end()) alt = it->second;
        H.midi = std::clamp(12 * (octave + 1) + letterPc[letter] + alt, 0, 127);
    }
    char buf[160];
    std::snprintf(buf, sizeof buf, "%zu portée(s), interligne %.1f px, %zu tête(s), %zu silence(s), %zu barre(s), inclinaison %.2f°",
                  P.staves.size(), d, P.heads.size(), P.rests.size(), P.bars.size(), P.skewDeg);
    P.log = buf;
    return P;
}

// ---------------------------------------------------------------------------- assemblage en parties
inline Score assemble(const std::vector<Page>& pages) {
    Score R;
    struct Ev { double x, beats; std::vector<int> midi; bool rest; bool whole; };
    struct Measure { std::vector<Ev> evs; };
    // rang de portée → suite de mesures (tous systèmes et pages confondus)
    std::map<int, std::vector<Measure>> parts;
    std::map<int, int> clefOf;
    int keyVotes[15] = {};
    for (auto& P : pages) {
        int nSys = 0;
        for (auto& S : P.staves) nSys = std::max(nSys, S.system + 1);
        for (int sys = 0; sys < nSys; ++sys) {
            // barres communes au système : on prend la portée qui en a le plus
            std::vector<size_t> st;
            for (size_t i = 0; i < P.staves.size(); ++i) if (P.staves[i].system == sys) st.push_back(i);
            std::vector<double> bars;
            for (size_t i : st) {
                std::vector<double> b;
                for (auto& x : P.bars) if (x.staff == int(i)) b.push_back(x.x);
                if (b.size() > bars.size()) bars = b;
            }
            std::sort(bars.begin(), bars.end());
            for (size_t i : st) {
                auto& S = P.staves[i];
                ++keyVotes[std::clamp(S.keySharps, -7, 7) + 7];
                clefOf.emplace(S.index, S.clef);
                std::vector<Ev> evs;
                // accords : têtes partageant la hampe (ou têtes de rondes alignées)
                std::vector<const Head*> hs;
                for (auto& h : P.heads) if (h.staff == int(i)) hs.push_back(&h);
                std::vector<bool> used(hs.size(), false);
                for (size_t a = 0; a < hs.size(); ++a) {
                    if (used[a]) continue;
                    Ev e{hs[a]->x, hs[a]->beats, {hs[a]->midi}, false, false};
                    used[a] = true;
                    for (size_t b = a + 1; b < hs.size(); ++b) {
                        if (used[b]) continue;
                        bool same = hs[a]->stem && hs[b]->stem ? (std::abs(hs[a]->stemX - hs[b]->stemX) <= 3 && hs[a]->stemDir == hs[b]->stemDir)
                                                               : (!hs[a]->stem && !hs[b]->stem && std::abs(hs[a]->x - hs[b]->x) < 0.6 * S.d);
                        if (same) {
                            used[b] = true;
                            e.midi.push_back(hs[b]->midi);
                            e.x = std::min(e.x, hs[b]->x);
                            e.beats = std::min(e.beats, hs[b]->beats);
                        }
                    }
                    evs.push_back(e);
                }
                for (auto& r : P.rests) if (r.staff == int(i)) evs.push_back({r.x, r.beats, {}, true, r.whole});
                std::sort(evs.begin(), evs.end(), [](const Ev& a, const Ev& b) { return a.x < b.x; });
                auto& M = parts[S.index];
                size_t first = M.size();
                M.resize(first + bars.size() + 1);
                for (auto& e : evs) {
                    size_t m = size_t(std::upper_bound(bars.begin(), bars.end(), e.x) - bars.begin());
                    M[first + m].evs.push_back(e);
                }
                // supprime une mesure vide finale (après la dernière barre)
                while (M.size() > first && M.back().evs.empty()) M.pop_back();
            }
            // aligne le nombre de mesures entre portées du système
            size_t mx = 0;
            for (auto& [k, M] : parts) mx = std::max(mx, M.size());
            for (auto& [k, M] : parts) M.resize(mx);
        }
    }
    int bestKey = 7;
    for (int k = 0; k < 15; ++k) if (keyVotes[k] > keyVotes[bestKey]) bestKey = k;
    R.keySharps = bestKey - 7;
    // longueur des mesures : colonnes simultanées, avance de la plus courte durée
    auto layout = [&](const Measure& m, std::vector<double>& starts, double ds) {
        starts.assign(m.evs.size(), 0);
        double tcur = 0, end = 0;
        for (size_t i = 0; i < m.evs.size();) {
            size_t j = i;
            double mn = 1e9;
            while (j < m.evs.size() && m.evs[j].x - m.evs[i].x < ds) { mn = std::min(mn, m.evs[j].beats); starts[j] = tcur; end = std::max(end, tcur + m.evs[j].beats); ++j; }
            tcur += mn;
            i = j;
        }
        return end;
    };
    std::map<int, int> lenVotes;
    double ds = 12;
    for (auto& P : pages) for (auto& S : P.staves) { ds = S.d * 0.7; break; }
    for (auto& [k, M] : parts)
        for (size_t mi = 1; mi < M.size(); ++mi) {
            bool onlyWhole = M[mi].evs.size() == 1 && M[mi].evs[0].whole;
            if (M[mi].evs.empty() || onlyWhole) continue;
            std::vector<double> s;
            double L = layout(M[mi], s, ds);
            ++lenVotes[int(std::lround(L * 4))];
        }
    int bestL = 16;
    int bestV = -1;
    for (auto& [l, v] : lenVotes) if (v > bestV && l > 0) { bestV = v; bestL = l; }
    double L = bestL / 4.0;
    R.measureBeats = L;
    if (std::abs(L - std::round(L)) < 1e-9) { R.tsNum = int(L); R.tsDen = 4; }
    else { R.tsNum = int(std::lround(L * 2)); R.tsDen = 8; }
    if (R.tsNum <= 0) { R.tsNum = 4; R.tsDen = 4; R.measureBeats = L = 4; }
    // placement : première mesure plus courte = levée
    int nParts = parts.empty() ? 0 : parts.rbegin()->first + 1;
    R.parts.assign(size_t(nParts), {});
    R.partClef.assign(size_t(nParts), 0);
    for (auto& [k, c] : clefOf) if (k < nParts) R.partClef[size_t(k)] = c;
    double pickup = 0;
    if (!parts.empty() && !parts.begin()->second.empty()) {
        std::vector<double> s;
        double L0 = 0;
        for (auto& [k, M] : parts) if (!M.empty()) L0 = std::max(L0, layout(M[0], s, ds));
        if (L0 > 0 && L0 < L - 1e-6) pickup = L - L0;
    }
    for (auto& [k, M] : parts) {
        R.measures = std::max(R.measures, int(M.size()));
        for (size_t mi = 0; mi < M.size(); ++mi) {
            std::vector<double> s;
            layout(M[mi], s, ds);
            double base = mi * L + (mi == 0 ? pickup : 0);
            for (size_t e = 0; e < M[mi].evs.size(); ++e) {
                auto& ev = M[mi].evs[e];
                if (ev.rest) continue;
                double dur = std::min(ev.beats, L);
                for (int m : ev.midi) R.parts[size_t(k)].push_back({base + s[e], dur, m, 90});
            }
        }
    }
    char buf[160];
    std::snprintf(buf, sizeof buf, "%d partie(s), %d mesure(s) en %d/%d, armure %+d%s", nParts, R.measures, R.tsNum, R.tsDen, R.keySharps,
                  pickup > 0 ? ", avec levée" : "");
    R.log = buf;
    return R;
}

}  // namespace omr

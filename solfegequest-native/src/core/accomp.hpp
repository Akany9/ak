// Accompagnement automatique de la 1.6 (chordAt, voiceChord, genBass, genComp, genPad) :
// accords des degrés d'une tonalité, conduite des voix au plus près d'un centre, motifs de basse
// et de jeu d'accords par style. Sans dépendance : testable seul.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>
#include <string_view>
#include <vector>

namespace sq::accomp {

struct Ev { double t, d; int m, v; };

struct Chord {
    std::vector<int> pcs;   // classes de hauteur
    std::vector<int> rel;   // intervalles depuis la fondamentale
    int rootPc = 0;
    std::string name;       // « Am7 »
    int deg = 0;
};

struct ChordOpt { bool sev = false, domV = false, dom = false; };

inline int pcOf(int m) { return ((m % 12) + 12) % 12; }

// armure (dièses > 0, bémols < 0) d'une tonalité
inline int keyKs(int root, bool minor) {
    static const int maj[12] = {0, -5, 2, -3, 4, -1, 6, 1, -4, 3, -2, 5};
    return maj[pcOf(minor ? root + 3 : root)];
}

inline Chord chordAt(int root, bool minor, int deg, ChordOpt q = {}) {
    static const int MAJ[] = {0, 2, 4, 5, 7, 9, 11}, MIN[] = {0, 2, 3, 5, 7, 8, 10};
    const int* g = minor ? MIN : MAJ;
    auto o = [&](int C) { int r = ((C % 7) + 7) % 7; return root + g[r] + 12 * int(std::floor(C / 7.0)); };
    std::vector<int> s = {o(deg), o(deg + 2), o(deg + 4)};
    if (q.sev) s.push_back(o(deg + 6));
    if (q.domV && deg == 4) s[1] = s[0] + 4;
    if (q.dom) s = {o(deg), o(deg) + 4, o(deg) + 7, o(deg) + 10};
    Chord c;
    c.rootPc = pcOf(s[0]);
    const int M = s[1] - s[0];
    std::string Q = M == 3 ? (s[2] - s[0] == 6 ? "dim" : "m") : "";
    std::string i = Q;
    const bool sev = q.sev || q.dom;
    if (sev) {
        int e = s[3] - s[0];
        i = Q == "m" ? (e == 10 ? "m7" : "mM7") : Q == "dim" ? "m7♭5" : e == 11 ? "maj7" : "7";
    }
    static const char* SH[] = {"C", "C♯", "D", "D♯", "E", "F", "F♯", "G", "G♯", "A", "A♯", "B"};
    static const char* FL[] = {"C", "D♭", "D", "E♭", "E", "F", "G♭", "G", "A♭", "A", "B♭", "B"};
    c.name = std::string((keyKs(root, minor) < 0 ? FL : SH)[c.rootPc]) + i;
    for (int x : s) { c.pcs.push_back(pcOf(x)); c.rel.push_back(x - s[0]); }
    c.deg = deg;
    return c;
}

// Renversement dont la hauteur moyenne est la plus proche de V
inline std::vector<int> voiceChord(const Chord& A, int V = 60) {
    const auto& g = A.pcs;
    const int E = int(g.size());
    double best = 1e9;
    std::vector<int> out;
    for (int s = 0; s < E; ++s) {
        std::vector<int> B;
        int M = -1;
        for (int i = 0; i < E; ++i) {
            int C = g[size_t((s + i) % E)] + 12 * int(std::floor((V - 8) / 12.0));
            while (C <= M) C += 12;
            while (C < V - 9 && i == 0) C += 12;
            B.push_back(C);
            M = C;
        }
        double Q = 0;
        for (int x : B) Q += x;
        Q /= E;
        double e = std::fabs(Q - V);
        if (e < best) { best = e; out = B; }
    }
    return out;
}

// ---------------------------------------------------------------- conduite des voix (glissements d'accords)
// Mouvement entre deux accords : chaque note va vers la note la plus proche de l'autre accord (dans les deux sens).
inline int leadCost(const std::vector<int>& a, const std::vector<int>& b) {
    if (a.empty() || b.empty()) return 0;
    if (a.size() == b.size()) {   // voix appariées dans l'ordre (de la basse à l'aigu)
        int c = 0;
        for (size_t i = 0; i < a.size(); ++i) c += std::abs(a[i] - b[i]);
        return c;
    }
    int c = 0;
    for (int x : b) { int m = 1 << 20; for (int y : a) m = std::min(m, std::abs(x - y)); c += m; }
    for (int y : a) { int m = 1 << 20; for (int x : b) m = std::min(m, std::abs(x - y)); c += m; }
    return c / 2;
}

// Liaisons voix → voix pour l'affichage : (indice dans a, indice dans b)
inline std::vector<std::pair<int, int>> leadLinks(const std::vector<int>& a, const std::vector<int>& b) {
    std::vector<std::pair<int, int>> l;
    if (a.size() == b.size()) {
        for (size_t i = 0; i < a.size(); ++i) l.push_back({int(i), int(i)});
        return l;
    }
    for (size_t j = 0; j < b.size(); ++j) {
        int bi = 0;
        for (size_t i = 1; i < a.size(); ++i)
            if (std::abs(a[i] - b[j]) < std::abs(a[size_t(bi)] - b[j])) bi = int(i);
        l.push_back({bi, int(j)});
    }
    return l;
}

// Renversement (position serrée, entre lo et hi) le plus proche du voicing précédent.
inline std::vector<int> voiceLead(const std::vector<int>& prev, const Chord& C, int lo = 48, int hi = 81) {
    const int E = int(C.pcs.size());
    std::vector<int> best;
    int bestCost = 1 << 30;
    double center = 0;
    for (int x : prev) center += x;
    center = prev.empty() ? (lo + hi) / 2.0 : center / double(prev.size());
    for (int inv = 0; inv < E; ++inv)
        for (int base = lo; base < lo + 12; ++base) {
            if (pcOf(base) != C.pcs[size_t(inv)]) continue;
            for (int oct = 0; base + oct <= hi; oct += 12) {
                std::vector<int> v;
                int last = -1;
                for (int i = 0; i < E; ++i) {
                    int n = i == 0 ? base + oct : last + 1;
                    while (pcOf(n) != C.pcs[size_t((inv + i) % E)]) ++n;
                    v.push_back(n);
                    last = n;
                }
                if (v.back() > hi) continue;
                int c = prev.empty() ? 0 : leadCost(prev, v);
                double mean = 0;
                for (int x : v) mean += x;
                mean /= E;
                // à mouvement égal : le plus proche du registre courant
                int score = c * 100 + int(std::fabs(mean - center) * 4);
                if (score < bestCost) { bestCost = score; best = v; }
            }
        }
    return best.empty() ? voiceChord(C, int(center)) : best;
}

// Suite d'accords enchaînés : le premier autour de `center`, les suivants par conduite des voix.
inline std::vector<std::vector<int>> voiceLeadAll(const std::vector<Chord>& cs, int center = 62) {
    std::vector<std::vector<int>> out;
    for (size_t i = 0; i < cs.size(); ++i) out.push_back(i == 0 ? voiceChord(cs[i], center) : voiceLead(out.back(), cs[i]));
    return out;
}

struct Step { double t, d; int x; };   // x : intervalle (basse) ou indice/code (accords)
enum : int { ALL = -1, TOP = -2, LOW = -3 };

struct BassPat { const char* id; const char* name; std::vector<Step> p; bool walk = false; };
struct CompPat { const char* id; const char* name; std::vector<Step> p; bool arp = false; };

inline const std::vector<BassPat>& bassPatterns() {
    static const std::vector<BassPat> v = [] {
        std::vector<BassPat> r(7);
        r[0] = {"root", "Fondamentale", {{0, 1.5, 0}, {2, 1.5, 0}, {3.5, 0.5, 7}}, false};
        r[1] = {"pop", "Pop croches", {{0, .5, 0}, {.5, .5, 0}, {1.5, .5, 0}, {2, .5, 0}, {3, .5, 7}, {3.5, .5, 0}}, false};
        r[2] = {"walk", "Walking jazz", {{0, 1, 0}, {1, 1, 2}, {2, 1, 4}, {3, 1, 5}}, true};
        r[3] = {"funk", "Funk 16ᵉ", {{0, .25, 0}, {.5, .25, 12}, {.75, .25, 0}, {1.5, .25, 0}, {2, .5, 0}, {2.75, .25, 10}, {3, .5, 7}, {3.5, .25, 0}}, false};
        r[4] = {"disco", "Disco octaves", {{0, .5, 0}, {.5, .5, 12}, {1, .5, 0}, {1.5, .5, 12}, {2, .5, 0}, {2.5, .5, 12}, {3, .5, 0}, {3.5, .5, 12}}, false};
        r[5] = {"half", "Rondes", {{0, 4, 0}}, false};
        r[6] = {"reggae", "Reggae", {{1.5, .5, 0}, {2, 1, 7}, {3.5, .5, 0}}, false};
        return r;
    }();
    return v;
}

inline const std::vector<CompPat>& compPatterns() {
    static const std::vector<CompPat> v = [] {
        std::vector<CompPat> r(8);
        r[0] = {"block", "Accords liés", {{0, 4, ALL}}, false};
        r[1] = {"pop", "Pop", {{0, 1.5, ALL}, {1.5, .5, ALL}, {2, 1.5, ALL}, {3.5, .5, ALL}}, false};
        r[2] = {"ballad", "Ballade", {{0, 2, ALL}, {2, 1.5, ALL}, {3.5, .5, TOP}}, false};
        r[3] = {"arp", "Arpège", {{0, .5, 0}, {.5, .5, 1}, {1, .5, 2}, {1.5, .5, 3}, {2, .5, 2}, {2.5, .5, 1}, {3, .5, 2}, {3.5, .5, 1}}, true};
        r[4] = {"stab", "Stabs funk", {{.5, .25, ALL}, {1.5, .25, ALL}, {2.75, .25, ALL}, {3.5, .25, ALL}}, false};
        r[5] = {"waltz", "Valse", {{0, 1, LOW}, {1, 1, TOP}, {2, 1, TOP}}, false};
        r[6] = {"swing", "Comping jazz", {{0, 1.5, ALL}, {2.5, 1, ALL}}, false};
        r[7] = {"off", "Contretemps", {{.5, .5, ALL}, {1.5, .5, ALL}, {2.5, .5, ALL}, {3.5, .5, ALL}}, false};
        return r;
    }();
    return v;
}

template <class T>
const T& find(const std::vector<T>& v, std::string_view id, size_t fallback = 0) {
    for (auto& x : v) if (id == x.id) return x;
    return v[fallback];
}

inline std::vector<Ev> genBass(const std::vector<Chord>& A, std::string_view style, double barBeats) {
    std::vector<Ev> E;
    const BassPat& o = find(bassPatterns(), style);
    for (size_t B = 0; B < A.size(); ++B) {
        const Chord& s = A[B];
        const int M = 28 + (s.rootPc - 4 + 12) % 12;
        const double Q = B * barBeats;
        for (auto& st : o.p) {
            if (st.t >= barBeats) continue;
            int C;
            if (o.walk) {
                const auto& D = s.rel;
                int r1 = D.size() > 1 && D[1] ? D[1] : 3, r2 = D.size() > 2 && D[2] ? D[2] : 7;
                const int tbl[4] = {0, r1, r2, r1};
                C = M + tbl[std::min(3, int(std::lround(st.t)))];
            } else C = M + st.x;
            E.push_back({Q + st.t, st.d, std::clamp(C, 28, 60), 96 - (std::fmod(st.t, 1.0) != 0 ? 12 : 0)});
        }
    }
    return E;
}

inline std::vector<Ev> genComp(const std::vector<Chord>& A, std::string_view style, double barBeats, int center = 62) {
    std::vector<Ev> o;
    const CompPat& s = find(compPatterns(), style, 1);   // « pop » par défaut, comme la 1.6
    for (size_t Q = 0; Q < A.size(); ++Q) {
        const auto e = voiceChord(A[Q], center);
        const double i = Q * barBeats;
        for (auto& st : s.p) {
            if (st.t >= barBeats) continue;
            std::vector<int> ns;
            if (s.arp) ns = {e[size_t(st.x) % e.size()] + (st.x >= int(e.size()) ? 12 : 0)};
            else if (st.x == ALL) ns = e;
            else if (st.x == TOP) ns.assign(e.begin() + 1, e.end());
            else if (st.x == LOW) ns = {e[0] - 12};
            else ns = e;
            for (size_t w = 0; w < ns.size(); ++w)
                o.push_back({i + st.t + (s.arp ? 0 : w * 0.012), std::max(0.1, st.d - 0.05), ns[w], s.arp ? 82 : 76 - int(w) * 2});
        }
    }
    return o;
}

inline std::vector<Ev> genPad(const std::vector<Chord>& A, double barBeats, int center = 64) {
    std::vector<Ev> E;
    for (size_t s = 0; s < A.size(); ++s) {
        auto v = voiceChord(A[s], center);
        for (size_t M = 0; M < v.size(); ++M) E.push_back({s * barBeats, barBeats, v[M], 62 - int(M) * 3});
    }
    return E;
}

// Rôles de l'accompagnement par style du Batteur : {jeu d'accords, basse, instrument d'accords}
struct StyleMap { const char* comp; const char* bass; const char* inst; };
inline StyleMap styleMap(std::string_view st) {
    if (st == "rock") return {"rock", "pop", "eclean"};
    if (st == "funk") return {"funk", "funk", "epiano"};
    if (st == "jazz") return {"swing", "walk", "grand"};
    if (st == "bossa") return {"off", "root", "nylon"};
    if (st == "reggae") return {"off", "reggae", "organ"};
    if (st == "hiphop") return {"ballad", "half", "epiano"};
    if (st == "house") return {"stab", "disco", "sweep"};
    if (st == "trap") return {"block", "half", "pad"};
    if (st == "metal") return {"block", "pop", "edrive"};
    return {"pop", "pop", "grand"};
}
inline const char* bassInst(std::string_view st) { return st == "jazz" ? "upbass" : (st == "house" || st == "trap") ? "sub808" : "ebass"; }

}  // namespace sq::accomp

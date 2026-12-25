// Saisie rythmique de la partition : valeurs (ronde → triple croche, points, triolets, quintolets,
// liaisons, silences), motifs rythmiques écrits en texte, hauteurs (solfège, lettres, MIDI, accords),
// insertion précise dans une région (remplacer / insérer en décalant / superposer), ajustement à la
// gamme, décomposition des silences et classement des durées pour l'affichage.
//
// Motif : jetons séparés par des espaces (ou « | » pour la lisibilité des mesures)
//   4 = noire, 8 = croche, 16 = double, 2 = blanche, 1 = ronde, 32 = triple croche
//   « . » / « .. » : pointée / double pointée      r4 : soupir (silence)      t8 : croche de triolet
//   q16 : double croche de quintolet               4~8 : noire liée à une croche (une seule note)
// Hauteurs : do ré mi fa sol la si (ou ut), C D E F G A B, avec # ♯ / b ♭, octave facultative (do4 = 60) ;
//   sans octave, la plus proche de la note précédente. Nombre MIDI accepté (60). Accord : [do mi sol].
//   « _ » : reprend la hauteur précédente.
#pragma once
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

namespace sq::rin {

struct Value {
    int den = 4;          // 1 ronde, 2 blanche, 4 noire, 8 croche, 16 double, 32 triple
    int dots = 0;
    int tuplet = 0;       // 0 : aucun ; 3 : triolet (3 pour 2) ; 5 : quintolet (5 pour 4) ; 6 : sextolet (6 pour 4)
    bool rest = false;
    bool tie = false;     // liée à la valeur suivante (même hauteur, une seule note)
    double beats() const {
        double b = 4.0 / den;
        double d = b, add = b;
        for (int i = 0; i < dots; ++i) { add /= 2; d += add; }
        if (tuplet == 3) d *= 2.0 / 3;
        else if (tuplet == 5) d *= 4.0 / 5;
        else if (tuplet == 6) d *= 4.0 / 6;
        return d;
    }
};

struct Rhythm { std::vector<Value> vals; std::string error; };

inline bool validDen(int d) { return d == 1 || d == 2 || d == 4 || d == 8 || d == 16 || d == 32; }

inline Rhythm parseRhythm(std::string_view s) {
    Rhythm R;
    size_t i = 0;
    auto sep = [](char c) { return c == ' ' || c == '\t' || c == ',' || c == '|' || c == ';' || c == '\n'; };
    while (i < s.size()) {
        while (i < s.size() && sep(s[i])) ++i;
        if (i >= s.size()) break;
        size_t st = i;
        Value v;
        for (bool more = true; more && i < s.size();) {
            char c = char(std::tolower((unsigned char)s[i]));
            if (c == 'r' || c == 'z' || c == 's') { v.rest = true; ++i; }
            else if (c == 't') { v.tuplet = 3; ++i; }
            else if (c == 'q') { v.tuplet = 5; ++i; }
            else if (c == 'x') { v.tuplet = 6; ++i; }
            else more = false;
        }
        int den = 0;
        bool any = false;
        while (i < s.size() && s[i] >= '0' && s[i] <= '9') { den = den * 10 + (s[i] - '0'); ++i; any = true; }
        while (i < s.size() && s[i] == '.') { ++v.dots; ++i; }
        if (i < s.size() && s[i] == '~') { v.tie = true; ++i; }
        if (!any || !validDen(den) || v.dots > 2 || (i < s.size() && !sep(s[i]) && !v.tie)) {
            size_t e = i;
            while (e < s.size() && !sep(s[e])) ++e;
            R.error = "Valeur inconnue : « " + std::string(s.substr(st, e - st)) + " » (ex. : 4 8 8 r4 4. t8 16~8)";
            R.vals.clear();
            return R;
        }
        v.den = den;
        if (v.rest) v.tie = false;
        R.vals.push_back(v);
    }
    return R;
}

inline std::string toText(const std::vector<Value>& vals) {
    std::string o;
    for (auto& v : vals) {
        if (!o.empty()) o += ' ';
        if (v.rest) o += 'r';
        if (v.tuplet == 3) o += 't';
        else if (v.tuplet == 5) o += 'q';
        else if (v.tuplet == 6) o += 'x';
        o += std::to_string(v.den);
        o.append(size_t(v.dots), '.');
        if (v.tie) o += '~';
    }
    return o;
}

inline double totalBeats(const std::vector<Value>& vals) {
    double t = 0;
    for (auto& v : vals) t += v.beats();
    return t;
}

// Bibliothèque de motifs usuels
struct Pattern { const char* name; const char* text; };
inline const std::vector<Pattern>& patterns() {
    static const std::vector<Pattern> p = {
        {"Noire", "4"},
        {"2 croches", "8 8"},
        {"4 doubles croches", "16 16 16 16"},
        {"Croche pointée + double", "8. 16"},
        {"Double + croche pointée (lombard)", "16 8."},
        {"Croche + 2 doubles", "8 16 16"},
        {"2 doubles + croche", "16 16 8"},
        {"Double + croche + double (syncope)", "16 8 16"},
        {"Triolet de croches", "t8 t8 t8"},
        {"Triolet de noires", "t4 t4 t4"},
        {"Triolet croche–noire", "t8 t4"},
        {"Sextolet de doubles", "x16 x16 x16 x16 x16 x16"},
        {"Quintolet de doubles", "q16 q16 q16 q16 q16"},
        {"Noire pointée + croche", "4. 8"},
        {"Blanche pointée", "2."},
        {"Syncope croche–noire–croche", "8 4 8"},
        {"Charleston", "4. 8~2"},
        {"Habanera", "8. 16 8 8"},
        {"Tresillo (3+3+2)", "8. 8. 8"},
        {"Soupir + croche + croche", "r4 8 8"},
        {"Demi-soupir + croche", "r8 8"},
        {"Galop (croche + 2 doubles ×2)", "8 16 16 8 16 16"},
        {"Valse (blanche + noire)", "2 4"},
        {"Mesure de noires (4/4)", "4 4 4 4"},
        {"Mesure de croches (4/4)", "8 8 8 8 8 8 8 8"},
        {"4 croches", "8 8 8 8"},
        {"Croche + 2 doubles + croche", "8 16 16 8"},
        {"Noire + 2 croches", "4 8 8"},
        {"2 croches + noire", "8 8 4"},
        {"8 doubles croches", "16 16 16 16 16 16 16 16"},
        {"Triolet de doubles", "t16 t16 t16"},
        {"2 triolets de doubles", "t16 t16 t16 t16 t16 t16"},
        {"Triolet noire–croche", "t4 t8"},
        {"Triolet avec soupir central", "t8 rt8 t8"},
        {"Double pointée + triple", "16. 32"},
        {"4 triples croches", "32 32 32 32"},
        {"Double + 2 triples", "16 32 32"},
        {"Demi-soupir + 2 doubles", "r8 16 16"},
        {"Quart de soupir + 3 doubles", "r16 16 16 16"},
        {"Noire pointée + 2 doubles", "4. 16 16"},
    };
    return p;
}

// ---------------------------------------------------------------- hauteurs
using Group = std::vector<int>;          // une note ou un accord
struct Pitches { std::vector<Group> groups; std::string error; };

inline int nearestOctave(int pc, int prev) {
    int best = pc + 60, bd = 1000;
    for (int o = -1; o <= 9; ++o) {
        int m = pc + 12 * (o + 1);
        int d = std::abs(m - prev);
        if (d < bd || (d == bd && m > best)) { bd = d; best = m; }
    }
    return best;
}

// Lit un nom de note à partir de s[i] ; renvoie -1 si aucun.
inline int readPitch(std::string_view s, size_t& i, int prev) {
    auto low = [&](size_t k) { return k < s.size() ? char(std::tolower((unsigned char)s[k])) : '\0'; };
    auto starts = [&](const char* w) {
        size_t n = std::char_traits<char>::length(w);
        if (i + n > s.size()) return false;
        for (size_t k = 0; k < n; ++k)
            if (low(i + k) != w[k]) return false;
        return true;
    };
    int pc = -1;
    size_t st = i;
    // solfège (« ré » : e accent aigu en UTF-8 = C3 A9)
    if (starts("do")) { pc = 0; i += 2; }
    else if (starts("ut")) { pc = 0; i += 2; }
    else if (starts("r\xc3\xa9")) { pc = 2; i += 3; }
    else if (starts("re")) { pc = 2; i += 2; }
    else if (starts("mi")) { pc = 4; i += 2; }
    else if (starts("fa")) { pc = 5; i += 2; }
    else if (starts("sol")) { pc = 7; i += 3; }
    else if (starts("la")) { pc = 9; i += 2; }
    else if (starts("si")) { pc = 11; i += 2; }
    else {
        static const char* L = "cdefgab";
        static const int pcs[] = {0, 2, 4, 5, 7, 9, 11};
        const char* f = std::strchr(L, low(i));
        if (f && low(i) != '\0') { pc = pcs[f - L]; i += 1; }
    }
    if (pc < 0) { i = st; return -1; }
    int acc = 0;
    for (;;) {
        if (i < s.size() && s[i] == '#') { ++acc; ++i; }
        else if (i < s.size() && (s[i] == 'b' || s[i] == 'B')) { --acc; ++i; }
        else if (s.substr(i, 3) == "\xe2\x99\xaf") { ++acc; i += 3; }   // ♯
        else if (s.substr(i, 3) == "\xe2\x99\xad") { --acc; i += 3; }   // ♭
        else if (s.substr(i, 3) == "\xe2\x99\xae") { i += 3; }          // ♮
        else break;
    }
    bool neg = false;
    if (i < s.size() && s[i] == '-') { neg = true; ++i; }
    int oct = -100;
    if (i < s.size() && s[i] >= '0' && s[i] <= '9') { oct = s[i] - '0'; ++i; }
    else if (neg) { --i; neg = false; }
    if (neg) oct = -oct;
    int m;
    if (oct > -100) m = 12 * (oct + 1) + pc + acc;
    else m = nearestOctave(((pc + acc) % 12 + 12) % 12, prev);
    return std::clamp(m, 0, 127);
}

inline Pitches parsePitches(std::string_view s, int prev = 60) {
    Pitches P;
    size_t i = 0;
    auto sep = [](char c) { return c == ' ' || c == '\t' || c == ',' || c == '|' || c == ';' || c == '\n'; };
    auto bad = [&](size_t st) {
        size_t e = st;
        while (e < s.size() && !sep(s[e]) && s[e] != ']') ++e;
        P.error = "Hauteur inconnue : « " + std::string(s.substr(st, std::max<size_t>(1, e - st))) + " » (ex. : do4 mi sol, C#5, sib3, 60, [do mi sol])";
        P.groups.clear();
    };
    while (i < s.size()) {
        while (i < s.size() && sep(s[i])) ++i;
        if (i >= s.size()) break;
        size_t st = i;
        if (s[i] == '[') {
            ++i;
            Group g;
            int p = prev;
            while (i < s.size() && s[i] != ']') {
                while (i < s.size() && sep(s[i])) ++i;
                if (i < s.size() && s[i] == ']') break;
                size_t k = i;
                int m = -1;
                if (i < s.size() && std::isdigit((unsigned char)s[i])) { m = std::atoi(std::string(s.substr(i, 3)).c_str()); while (i < s.size() && std::isdigit((unsigned char)s[i])) ++i; }
                else m = readPitch(s, i, p);
                if (m < 0 || m > 127 || i == k) { bad(k); return P; }
                g.push_back(m);
                p = m;
            }
            if (i >= s.size() || g.empty()) { bad(st); return P; }
            ++i;
            std::sort(g.begin(), g.end());
            prev = g.front();
            P.groups.push_back(g);
        } else if (s[i] == '_') {
            ++i;
            if (P.groups.empty()) P.groups.push_back({prev});
            else P.groups.push_back(P.groups.back());
        } else if (std::isdigit((unsigned char)s[i])) {
            int m = 0;
            while (i < s.size() && std::isdigit((unsigned char)s[i])) { m = m * 10 + (s[i] - '0'); ++i; }
            if (m > 127) { bad(st); return P; }
            P.groups.push_back({m});
            prev = m;
        } else {
            int m = readPitch(s, i, prev);
            if (m < 0) { bad(st); return P; }
            P.groups.push_back({m});
            prev = m;
        }
        if (i < s.size() && !sep(s[i]) && s[i] != '[') { bad(st); return P; }
    }
    return P;
}

// ---------------------------------------------------------------- gamme
inline int snapToScale(int midi, int root, bool minor) {
    static const int maj[] = {0, 2, 4, 5, 7, 9, 11}, minr[] = {0, 2, 3, 5, 7, 8, 10};
    const int* sc = minor ? minr : maj;
    int best = midi, bd = 99;
    for (int d = 0; d <= 2 && bd == 99; ++d)
        for (int sgn : {1, -1}) {   // à égalité : vers le haut (sensible conservée)
            int m = midi + sgn * d;
            int pc = ((m - root) % 12 + 12) % 12;
            for (int k = 0; k < 7; ++k)
                if (sc[k] == pc && d < bd) { bd = d; best = m; }
        }
    return best;
}

// ---------------------------------------------------------------- construction et insertion
struct NoteV { double t = 0, d = 1; int m = 60, v = 92; };

struct Built {
    std::vector<NoteV> notes;   // positions absolues dans la région
    double start = 0, end = 0;
};

// Pose les valeurs à partir de start ; chaque valeur sonore prend le groupe suivant (cyclique).
// Valeur liée : sa durée s'ajoute à la note suivante (sans consommer de hauteur).
inline Built build(const std::vector<Value>& vals, const std::vector<Group>& groups, double start, int vel = 92) {
    Built B;
    B.start = start;
    double t = start;
    size_t gi = 0;
    double tiedFrom = -1, tiedDur = 0;
    for (auto& v : vals) {
        double d = v.beats();
        if (v.rest) { t += d; tiedFrom = -1; tiedDur = 0; continue; }
        if (v.tie) {
            if (tiedFrom < 0) tiedFrom = t;
            tiedDur += d;
            t += d;
            continue;
        }
        double s0 = tiedFrom >= 0 ? tiedFrom : t, dur = tiedDur + d;
        tiedFrom = -1;
        tiedDur = 0;
        if (!groups.empty()) {
            const Group& g = groups[gi % groups.size()];
            ++gi;
            for (int m : g) B.notes.push_back({s0, dur, m, vel});
        }
        t += d;
    }
    if (tiedFrom >= 0 && !groups.empty())   // liaison finale sans suite : la note dure jusqu'au bout
        for (int m : groups[gi % groups.size()]) B.notes.push_back({tiedFrom, tiedDur, m, vel});
    B.end = t;
    return B;
}

enum class Mode { Replace, Insert, Merge };

inline bool approxLess(double a, double b) { return a < b - 1e-9; }

// Applique l'insertion à une région ; renvoie la longueur minimale nécessaire (fin de la dernière note).
inline double apply(std::vector<NoteV>& notes, const Built& b, Mode mode) {
    double span = b.end - b.start;
    if (mode == Mode::Replace) {
        std::vector<NoteV> keep;
        for (auto n : notes) {
            bool startsIn = !approxLess(n.t, b.start) && approxLess(n.t, b.end);
            if (startsIn) continue;
            if (approxLess(n.t, b.start) && n.t + n.d > b.start + 1e-9) n.d = b.start - n.t;   // raccourcie au début du motif
            keep.push_back(n);
        }
        notes.swap(keep);
    } else if (mode == Mode::Insert) {
        for (auto& n : notes) {
            if (!approxLess(n.t, b.start)) n.t += span;
            else if (n.t + n.d > b.start + 1e-9) n.d = b.start - n.t;
        }
    }
    for (auto& n : b.notes) notes.push_back(n);
    std::stable_sort(notes.begin(), notes.end(), [](const NoteV& x, const NoteV& y) { return x.t < y.t || (x.t == y.t && x.m < y.m); });
    double need = b.end;
    for (auto& n : notes) need = std::max(need, n.t + n.d);
    return need;
}

// ---------------------------------------------------------------- affichage
struct Shape { double base = 1; int dots = 0; int tuplet = 0; bool exact = false; };

// Valeur écrite la plus proche d'une durée (noires) : base, points, triolet.
inline Shape classify(double d) {
    Shape best;
    double be = 1e9;
    for (double base : {4.0, 2.0, 1.0, 0.5, 0.25, 0.125})
        for (int dots = 0; dots <= 2; ++dots)
            for (int tup : {0, 3, 5, 6}) {
                if (tup && dots) continue;
                Value v;
                v.den = int(4 / base);
                v.dots = dots;
                v.tuplet = tup;
                double x = v.beats();
                bool ex = std::fabs(x - d) < 1e-6;
                // valeur exacte : toujours retenue ; sinon les valeurs simples sont préférées (notes jouées)
                double e = ex ? (tup ? 1e-3 : 0) + dots * 5e-4 : std::fabs(std::log(std::max(d, 1e-4) / x)) + (tup ? 0.08 : 0) + dots * 0.07 + 0.01;
                if (e < be) { be = e; best = {base, dots, tup, std::fabs(x - d) < 1e-6}; }
            }
    return best;
}

// Silences pour combler [from, to) dans une mesure qui commence à barStart (durée barLen) : valeurs
// alignées sur leur propre durée (une blanche commence sur un temps pair…) ; mesure entière = pause.
struct RestGlyph { double t, beats; };
inline std::vector<RestGlyph> restsFor(double from, double to, double barStart, double barLen) {
    std::vector<RestGlyph> out;
    if (to - from < 1e-6) return out;
    if (std::fabs(from - barStart) < 1e-6 && std::fabs(to - (barStart + barLen)) < 1e-6) { out.push_back({from, barLen}); return out; }
    double p = from;
    int guard = 0;
    while (p < to - 1e-6 && guard++ < 256) {
        double rel = p - barStart, chosen = 0;
        for (double v : {2.0, 1.0, 0.5, 0.25, 0.125, 0.0625}) {
            if (v > barLen + 1e-9) continue;
            double q = rel / v;
            bool aligned = std::fabs(q - std::round(q)) < 1e-6;
            if (aligned && p + v <= to + 1e-6) { chosen = v; break; }
        }
        if (chosen == 0) chosen = std::min(to - p, 0.0625);
        out.push_back({p, chosen});
        p += chosen;
    }
    return out;
}

}  // namespace sq::rin

// Notation musicale (voir notation.hpp). Reprend le langage de portée de la 1.6 et ses règles :
// degrés diatoniques (do4 = 28), armures, altérations accidentelles valables jusqu'à la barre de mesure.
#include "notation.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <regex>

#include "theme.hpp"

namespace sq::nota {

const char* const kFR[7] = {"Do", "Ré", "Mi", "Fa", "Sol", "La", "Si"};
const int kStepPc[7] = {0, 2, 4, 5, 7, 9, 11};
static const int kSharpOrder[7] = {3, 0, 4, 1, 5, 2, 6};
static const int kFlatOrder[7] = {6, 2, 5, 1, 4, 0, 3};

int stepOf(int d) { return ((d % 7) + 7) % 7; }
static int floorDiv(int a, int b) { return int(std::floor(double(a) / b)); }
int dMidi(int d, int acc) { return 12 * (floorDiv(d, 7) + 1) + kStepPc[stepOf(d)] + acc; }
int ksAcc(int ks, int step) {
    if (ks > 0) {
        for (int i = 0; i < ks && i < 7; ++i)
            if (kSharpOrder[i] == step) return 1;
    } else if (ks < 0) {
        for (int i = 0; i < -ks && i < 7; ++i)
            if (kFlatOrder[i] == step) return -1;
    }
    return 0;
}
std::string accSym(int a) {
    switch (a) {
        case -2: return "𝄫";
        case -1: return "♭";
        case 1: return "♯";
        case 2: return "𝄪";
        default: return "";
    }
}
static std::string accTok(int a) { return a == 2 ? "##" : a == 1 ? "#" : a == -1 ? "b" : a == -2 ? "bb" : ""; }
std::string tokOf(int d, int acc) { return std::string(1, "CDEFGAB"[stepOf(d)]) + accTok(acc) + std::to_string(floorDiv(d, 7)); }

Spelled spell(int midi, int ks) {
    int q = ((midi % 12) + 12) % 12;
    auto E = [&](int o, int s) { return Spelled{7 * (int(std::lround(double(midi - s - kStepPc[o]) / 12)) - 1) + o, s}; };
    for (int o = 0; o < 7; ++o) {
        int s = ksAcc(ks, o);
        if ((((kStepPc[o] + s) % 12) + 12) % 12 == q) return E(o, s);
    }
    bool sharp = ks >= 0;
    for (int o = 0; o < 7; ++o) {
        if (sharp && (kStepPc[o] + 1) % 12 == q) return E(o, 1);
        if (!sharp && ((kStepPc[o] - 1) % 12 + 12) % 12 == q) return E(o, -1);
    }
    for (int o = 0; o < 7; ++o)
        if ((kStepPc[o] + 1) % 12 == q) return E(o, 1);
    return {28, 0};
}

const std::vector<ScaleDef>& scales() {
    static const std::vector<ScaleDef> v = {
        {"maj", "Majeure", {0, 2, 4, 5, 7, 9, 11}},          {"min", "Mineure naturelle", {0, 2, 3, 5, 7, 8, 10}},
        {"harm", "Mineure harmonique", {0, 2, 3, 5, 7, 8, 11}}, {"mel", "Mineure mélodique", {0, 2, 3, 5, 7, 9, 11}},
        {"dor", "Dorien", {0, 2, 3, 5, 7, 9, 10}},            {"phr", "Phrygien", {0, 1, 3, 5, 7, 8, 10}},
        {"lyd", "Lydien", {0, 2, 4, 6, 7, 9, 11}},            {"mix", "Mixolydien", {0, 2, 4, 5, 7, 9, 10}},
        {"loc", "Locrien", {0, 1, 3, 5, 6, 8, 10}},           {"pmaj", "Pentatonique majeure", {0, 2, 4, 7, 9}},
        {"pmin", "Pentatonique mineure", {0, 3, 5, 7, 10}},   {"blues", "Blues", {0, 3, 5, 6, 7, 10}},
        {"chrom", "Chromatique", {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11}},
        // gammes du monde (tempérament égal)
        {"in", "Gamme in (Japon)", {0, 1, 5, 7, 8}},          {"hijaz", "Hijaz (phrygien dominant)", {0, 1, 4, 5, 7, 8, 10}},
        {"bebop", "Bebop de dominante", {0, 2, 4, 5, 7, 9, 10, 11}}, {"bmaj", "Blues majeur", {0, 2, 3, 4, 7, 9}},
    };
    return v;
}
const ScaleDef* scale(const std::string& id) {
    for (auto& s : scales())
        if (id == s.id) return &s;
    return nullptr;
}
const std::vector<ChordDef>& chords() {
    static const std::vector<ChordDef> v = {
        {"", "Majeur", "majeur", {0, 4, 7}},        {"m", "Mineur", "mineur", {0, 3, 7}},
        {"dim", "Diminué", "diminué", {0, 3, 6}},   {"aug", "Augmenté", "augmenté", {0, 4, 8}},
        {"sus2", "Sus2", "sus2", {0, 2, 7}},        {"sus4", "Sus4", "sus4", {0, 5, 7}},
        {"7", "7ᵉ de dominante", "7ᵉ de dominante", {0, 4, 7, 10}}, {"maj7", "7ᵉ majeure", "7ᵉ majeure", {0, 4, 7, 11}},
        {"m7", "Mineur 7", "mineur 7", {0, 3, 7, 10}}, {"m7♭5", "Demi-diminué", "demi-diminué", {0, 3, 6, 10}},
        {"dim7", "Diminué 7", "diminué 7", {0, 3, 6, 9}}, {"6", "Sixte ajoutée", "6", {0, 4, 7, 9}},
        {"m6", "Mineur 6", "m6", {0, 3, 7, 9}},     {"add9", "Add9", "add9", {0, 4, 7, 14}},
        {"9", "9ᵉ", "9", {0, 4, 7, 10, 14}},
        {"maj9", "9ᵉ majeure", "9ᵉ majeure", {0, 4, 7, 11, 14}}, {"m9", "Mineur 9", "mineur 9", {0, 3, 7, 10, 14}},
        {"7♯9", "7♯9", "7♯9 (accord « funk »)", {0, 4, 7, 10, 15}},
    };
    return v;
}
const ChordDef* chord(const std::string& id) {
    for (auto& c : chords())
        if (id == c.id) return &c;
    return nullptr;
}
const std::vector<MajKey>& majKeys() {
    static const std::vector<MajKey> v = {{0, "Do", "La"},   {1, "Sol", "Mi"},   {2, "Ré", "Si"},     {3, "La", "Fa♯"},   {4, "Mi", "Do♯"},
                                          {5, "Si", "Sol♯"}, {6, "Fa♯", "Ré♯"},  {7, "Do♯", "La♯"},   {-1, "Fa", "Ré"},   {-2, "Si♭", "Sol"},
                                          {-3, "Mi♭", "Do"}, {-4, "La♭", "Fa"},  {-5, "Ré♭", "Si♭"},  {-6, "Sol♭", "Mi♭"}, {-7, "Do♭", "La♭"}};
    return v;
}

Root parseRoot(const std::string& n) {
    static const char* names[] = {"Do", "Ré", "Mi", "Fa", "Sol", "La", "Si"};
    Root r;
    int best = -1;
    size_t bl = 0;
    for (int i = 0; i < 7; ++i) {
        size_t l = std::strlen(names[i]);
        if (n.compare(0, l, names[i]) == 0 && l > bl) { best = i; bl = l; }
    }
    if (best < 0 && n.compare(0, 2, "Re") == 0) { best = 1; bl = 2; }
    if (best < 0) return r;
    std::string a = n.substr(bl);
    int acc = 0;
    if (a == "##" || a == "♯♯" || a == "𝄪") acc = 2;
    else if (a == "#" || a == "♯") acc = 1;
    else if (a == "bb" || a == "♭♭" || a == "𝄫") acc = -2;
    else if (a == "b" || a == "♭") acc = -1;
    r.idx = best;
    r.acc = acc;
    r.pc = ((kStepPc[best] + acc) % 12 + 12) % 12;
    return r;
}

std::vector<ScaleNote> scaleNotes(const std::string& root, const std::vector<int>& iv, int oct, int count, int preferFlats) {
    Root o = parseRoot(root);
    std::vector<ScaleNote> s;
    bool seven = iv.size() == 7;
    int M = count > 0 ? count : int(iv.size()) + 1;
    bool flats = preferFlats >= 0 ? preferFlats != 0 : o.acc < 0;
    for (int e = 0; e < M; ++e) {
        int i = e % int(iv.size()), I = e / int(iv.size());
        int C = (o.pc + iv[size_t(i)]) % 12;
        if (seven) {
            int D = (o.idx + i) % 7;
            int a = ((C - kStepPc[D]) % 12 + 12) % 12;
            if (a > 6) a -= 12;
            s.push_back({D, a, C, oct + I + (o.idx + i) / 7});
        } else {
            int midi = 12 * (oct + 1) + kStepPc[o.idx] + o.acc + iv[size_t(i)] + 12 * I;
            Spelled sp = spell(midi, flats ? -1 : 0);
            s.push_back({stepOf(sp.d), sp.a, C, floorDiv(sp.d, 7)});
        }
    }
    return s;
}
int midiOf(const ScaleNote& n) { return 12 * (n.oct + 1) + kStepPc[n.idx] + n.acc; }

int ksOfType(const std::string& root, const std::string& type) {
    static const std::map<std::string, int> modeDeg = {{"maj", 0}, {"min", 5}, {"harm", 5}, {"mel", 5}, {"dor", 1}, {"phr", 2},
                                                       {"lyd", 3}, {"mix", 4}, {"loc", 6}, {"pmaj", 0}, {"pmin", 5}, {"blues", 5}};
    auto it = modeDeg.find(type);
    if (it == modeDeg.end()) return 0;
    Root q = parseRoot(root);
    int g = it->second, E = ((q.idx - g) % 7 + 7) % 7;
    static const int majIv[] = {0, 2, 4, 5, 7, 9, 11};
    int s = ((((q.pc - majIv[g]) % 12 + 12) % 12 - kStepPc[E]) % 12 + 12) % 12;
    if (s > 6) s -= 12;
    if (std::abs(s) > 1) return 0;
    std::string nm = std::string(kFR[E]) + accSym(s);
    for (auto& k : majKeys())
        if (nm == k.maj) return k.ks;
    return 0;
}

static std::string dslNote(const ScaleNote& n, int ks) {
    std::string a = n.acc == 0 ? (ksAcc(ks, n.idx) != 0 ? "n" : "") : accTok(n.acc);
    return std::string(1, "CDEFGAB"[n.idx]) + a + std::to_string(n.oct);
}

Dsl scaleDsl(const std::string& root, const std::string& type, const std::string& clef, bool down) {
    const ScaleDef* g = scale(type);
    if (!g) g = scale("maj");
    int oct = clef == "bass" ? 3 : 4;
    int ks = ksOfType(root, type);
    std::vector<ScaleNote> M = scaleNotes(root, g->iv, oct, down ? int(g->iv.size()) * 2 + 1 : -1, type == "blues" || type == "in" ? 1 : -1);
    if (down) {
        std::vector<ScaleNote> up(M.begin(), M.begin() + long(g->iv.size()) + 1);
        std::vector<ScaleNote> rv(M.begin(), M.begin() + long(g->iv.size()));
        std::reverse(rv.begin(), rv.end());
        up.insert(up.end(), rv.begin(), rv.end());
        M = up;
    }
    int per = M.size() == 8 ? 4 : M.size() <= 6 ? int(M.size()) : 4;
    std::string ts = M.size() <= 6 ? std::to_string(M.size()) + "/4" : M.size() == 7 ? "7/4" : "4/4";
    Dsl r;
    r.ks = ks;
    r.dsl = clef + " " + ts + " K" + (ks >= 0 ? "+" : "") + std::to_string(ks) + " | ";
    for (size_t a = 0; a < M.size(); ++a) {
        r.dsl += dslNote(M[a], ks) + (a == 0 ? ":q" : "") + " ";
        if ((a + 1) % size_t(per) == 0 && a + 1 < M.size()) r.dsl += "| ";
        r.midis.push_back(midiOf(M[a]));
    }
    r.dsl += "|]";
    r.name = root + " " + g->name;
    return r;
}

Dsl chordDsl(const std::string& root, const std::string& type, const std::string& clef) {
    const ChordDef* g = chord(type);
    if (!g) g = chord("");
    int oct = clef == "bass" ? 3 : 4;
    Root s = parseRoot(root);
    std::vector<int> Q = g->iv.size() == 4 ? std::vector<int>{0, 2, 4, 6} : g->iv.size() == 5 ? std::vector<int>{0, 2, 4, 6, 1} : std::vector<int>{0, 2, 4};
    Dsl r;
    std::vector<std::string> toks;
    for (size_t C = 0; C < g->iv.size(); ++C) {
        int I = g->iv[C];
        int D = C < Q.size() ? Q[C] : 0;
        if (type == "sus4") D = std::vector<int>{0, 3, 4}[C];
        if (type == "sus2") D = std::vector<int>{0, 1, 4}[C];
        if (type == "6" || type == "m6") D = std::vector<int>{0, 2, 4, 5}[C];
        if (type == "add9") D = std::vector<int>{0, 2, 4, 1}[C];
        if (type == "9" || type == "maj9" || type == "m9" || type == "7♯9") D = std::vector<int>{0, 2, 4, 6, 1}[C];
        int a = (s.idx + D) % 7;
        int w = (((s.pc + I) % 12 - kStepPc[a]) % 12 + 12) % 12;
        if (w > 6) w -= 12;
        int U = oct + (s.idx + D) / 7;
        ScaleNote n{a, w, 0, U};
        r.midis.push_back(midiOf(n));
        toks.push_back(std::string(1, "CDEFGAB"[a]) + (w ? accTok(w) : "") + std::to_string(U));
    }
    r.dsl = clef + " 4/4 K+0 | [";
    for (size_t i = 0; i < toks.size(); ++i) r.dsl += (i ? " " : "") + toks[i];
    r.dsl += "]:w |]";
    r.name = std::string(kFR[s.idx]) + accSym(s.acc) + (type.empty() ? " majeur" : " " + std::string(g->fr));
    return r;
}

int dynVel(const std::string& k) {
    static const std::map<std::string, int> v = {{"ppp", 22}, {"pp", 35}, {"p", 50}, {"mp", 66}, {"mf", 82}, {"f", 98}, {"ff", 112}, {"fff", 124},
                                                 {"sf", 110}, {"sfz", 115}, {"fp", 98}};
    auto it = v.find(k);
    return it == v.end() ? 0 : it->second;
}

// ======================================================================== analyse
namespace {

struct ClefInfo { int bot; int line; ImWchar glyph; int ksSharp, ksFlat; bool one = false, drum = false; };
ClefInfo clefInfo(const std::string& c) {
    if (c == "treble8") return {30, 1, 0xE052, 38, 34};
    if (c == "bass") return {18, 3, 0xE062, 24, 20};
    if (c == "alto") return {24, 2, 0xE05C, 31, 27};
    if (c == "tenor") return {22, 3, 0xE05C, 24, 27};
    if (c == "perc") return {24, 2, 0, 38, 34, true};
    if (c == "perc5") return {0, 2, 0xE069, 38, 34, false, true};
    return {30, 1, 0xE050, 38, 34};
}
bool isClef(const std::string& c) {
    return c == "treble" || c == "treble8" || c == "bass" || c == "alto" || c == "tenor" || c == "perc" || c == "perc5";
}
double durBeats(char d) {
    switch (d) {
        case 'w': return 4;
        case 'h': return 2;
        case 'e': return 0.5;
        case 's': return 0.25;
        case 't': return 0.125;
        default: return 1;
    }
}
double durLen(char d, int dots) {
    double q = durBeats(d), g = q;
    for (int i = 0; i < dots; ++i) { g /= 2; q += g; }
    return q;
}
char durFromNum(const std::string& s) {
    if (s == "1") return 'w';
    if (s == "2") return 'h';
    if (s == "4") return 'q';
    if (s == "8") return 'e';
    if (s == "16") return 's';
    if (s == "32") return 't';
    return s.empty() ? 'q' : s[0];
}
int tupIn(int n) {
    switch (n) {
        case 2: return 3;
        case 3: return 2;
        case 4: return 3;
        case 5: case 6: case 7: return 4;
        case 9: return 8;
        default: return 2;
    }
}
struct DrumPos { int pos; char head; };
DrumPos drumStaff(int m) {
    static const std::map<int, DrumPos> t = {{36, {1, 'n'}}, {35, {1, 'n'}}, {38, {5, 'n'}}, {40, {5, 'n'}}, {37, {5, 'x'}}, {39, {5, 'x'}},
                                             {42, {10, 'x'}}, {44, {-1, 'x'}}, {46, {10, 'o'}}, {50, {7, 'n'}}, {48, {7, 'n'}}, {47, {6, 'n'}},
                                             {45, {4, 'n'}}, {43, {3, 'n'}}, {41, {2, 'n'}}, {49, {11, 'x'}}, {57, {11, 'x'}}, {51, {9, 'x'}},
                                             {53, {9, 'x'}}, {56, {8, 'x'}}, {54, {8, 'x'}}, {70, {8, 'x'}}};
    auto it = t.find(m);
    return it == t.end() ? DrumPos{5, 'n'} : it->second;
}

bool parseKey(const std::string& w, Key& k) {
    if (w == "x") { k = Key{}; k.d = 28; k.x = true; k.ex = true; return true; }
    if (w.size() > 1 && w[0] == 'g' && std::isdigit(static_cast<unsigned char>(w[1]))) {
        int m = std::atoi(w.c_str() + 1);
        DrumPos p = drumStaff(m);
        k = Key{};
        k.d = p.pos;
        k.gm = m;
        k.head = p.head;
        k.ex = true;
        return true;
    }
    static const std::regex re("^([A-G])(##|#|bb|b|n)?(-?\\d)$");
    std::smatch m;
    if (!std::regex_match(w, m, re)) return false;
    k = Key{};
    int Y = int(std::string("CDEFGAB").find(m[1].str()[0]));
    int oct = std::stoi(m[3].str());
    k.d = 7 * oct + Y;
    if (m[2].matched) {
        std::string a = m[2].str();
        k.a = a == "#" ? 1 : a == "##" ? 2 : a == "b" ? -1 : a == "bb" ? -2 : 0;
        k.ex = true;
    }
    return true;
}

void resolveAcc(Score& sc) {
    for (auto& ms : sc.m)
        for (int s = 0; s < 2; ++s) {
            std::map<int, int> E;
            for (auto& ev : ms.st[s])
                for (auto& k : ev.keys) {
                    if (k.x || k.gm >= 0) { k.ea = 0; k.show = false; continue; }
                    int M = ksAcc(sc.ks, stepOf(k.d));
                    int e = E.count(k.d) ? E[k.d] : M;
                    if (!k.ex) { k.ea = e; k.show = false; }
                    else { k.ea = k.a; k.show = k.a != e; E[k.d] = k.a; }
                }
        }
}

std::vector<std::string> tokenize(const std::string& s) {
    std::vector<std::string> out;
    size_t i = 0, n = s.size();
    while (i < n) {
        while (i < n && std::isspace(static_cast<unsigned char>(s[i]))) ++i;
        if (i >= n) break;
        size_t j = i;
        // texte entre guillemets : _"…" (paroles) ou ^"…" / "…" (texte)
        size_t q = i;
        if (s[q] == '_' || s[q] == '^') ++q;
        if (q < n && s[q] == '^') ++q;
        if (q < n && s[q] == '"') {
            size_t e = s.find('"', q + 1);
            if (e == std::string::npos) e = n - 1;
            out.push_back(s.substr(i, e + 1 - i));
            i = e + 1;
            continue;
        }
        if (s[i] == '[' || (s[i] == '(' && i + 1 < n && s[i + 1] == '[')) {
            size_t e = s.find(']', i);
            if (e == std::string::npos) e = n - 1;
            j = e + 1;
            while (j < n && !std::isspace(static_cast<unsigned char>(s[j]))) ++j;
            out.push_back(s.substr(i, j - i));
            i = j;
            continue;
        }
        while (j < n && !std::isspace(static_cast<unsigned char>(s[j]))) ++j;
        out.push_back(s.substr(i, j - i));
        i = j;
    }
    return out;
}

int gEvId = 0;

}  // namespace

Score parse(const std::string& A, const std::string& clef, bool finalBar) {
    Score q;
    q.clefs = {clef};
    char g = 'q';
    int E = 0;
    Measure o;
    Ev pend;   // attributs en attente (nuance, texte, accord)
    bool hasPend = false;
    int tupN = 0, tupM = 0, tupId = -1;
    std::vector<Ev*> tupEvs;
    int slurStartId = -1;
    auto D = [&](const std::string& bar) {
        if (!o.st[0].empty() || bar == "final") {
            o.bar = bar.empty() ? "single" : bar;
            q.m.push_back(o);
            o = Measure{};
        } else if (bar == "repeatEnd" && !q.m.empty()) {
            q.m.back().bar = "repeatEnd";
        }
    };
    static const std::regex reTs("^(\\d+)/(\\d+)$"), reK("^K([+-]?\\d+)$"), reV("^V(\\d)$"), reTup("^\\{(\\d+)$");
    static const std::regex reNote("^(r|x|g\\d+|[A-G](?:##|#|bb|b|n)?-?\\d)(.*)$");
    static const std::regex reTail("^(?::([whqest]|\\d+)(\\.*))?([~'>\\-@+%)]*)$");
    std::smatch U;
    std::vector<std::pair<int, int>> slurLinks;  // (id début, id fin)
    for (const std::string& w0 : tokenize(A)) {
        std::string w = w0;
        if (isClef(w)) { q.clefs[0] = w; continue; }
        if (w == "grand") continue;
        if (std::regex_match(w, U, reTs)) { q.tsN = std::stoi(U[1]); q.tsD = std::stoi(U[2]); continue; }
        if (w == "C") { q.tsN = 4; q.tsD = 4; q.tsSym = "common"; continue; }
        if (w == "C|") { q.tsN = 2; q.tsD = 2; q.tsSym = "cut"; continue; }
        if (std::regex_match(w, U, reK)) { q.ks = std::stoi(U[1]); continue; }
        if (w == "|") { D("single"); continue; }
        if (w == "||") { D("double"); continue; }
        if (w == "|]") { D("final"); continue; }
        if (w == ":|") { D("repeatEnd"); continue; }
        if (w == "|:") { D("single"); o.startBar = "repeatStart"; continue; }
        if (w == ":|:") { D("repeatEnd"); o.startBar = "repeatStart"; continue; }
        if (std::regex_match(w, U, reV)) { o.volta = U[1].str() + "."; continue; }
        if (std::regex_match(w, U, reTup)) { tupN = std::stoi(U[1]); tupM = tupIn(tupN); tupId = ++gEvId; tupEvs.clear(); continue; }
        if (w == "}") { tupN = 0; tupId = -1; continue; }
        if (w[0] == '!') {
            std::string K = w.substr(1);
            if (K != "<" && K != ">" && K != "!") { pend.dyn = K; hasPend = true; }
            continue;
        }
        if (w[0] == '$') { pend.chordSym = w.substr(1); hasPend = true; continue; }
        {
            size_t qi = 0;
            bool lyr = false;
            if (w[qi] == '_') { lyr = true; ++qi; }
            if (qi < w.size() && w[qi] == '^') ++qi;
            if (qi < w.size() && w[qi] == '"') {
                std::string t = w.substr(qi + 1, w.size() - qi - 2);
                (lyr ? pend.lyr : pend.txt) = t;
                hasPend = true;
                continue;
            }
        }
        bool G = false;
        std::string Y = w;
        if (!Y.empty() && Y[0] == '(') { G = true; Y = Y.substr(1); }
        std::vector<Key> m;
        std::string x;
        bool rest = false;
        if (!Y.empty() && Y[0] == '[') {
            size_t K = Y.find(']');
            std::string inner = Y.substr(1, K - 1);
            for (auto& t : tokenize(inner)) {
                Key k;
                if (parseKey(t, k)) m.push_back(k);
            }
            x = Y.substr(K + 1);
        } else if (std::regex_match(Y, U, reNote)) {
            if (U[1] == "r") rest = true;
            else {
                Key k;
                if (parseKey(U[1], k)) m.push_back(k);
            }
            x = U[2];
        } else {
            continue;
        }
        if (m.empty()) rest = true;
        std::smatch S;
        if (!std::regex_match(x, S, reTail)) continue;
        if (S[1].matched) { g = durFromNum(S[1]); E = int(S[2].length()); }
        std::string n = S[3];
        Ev r;
        r.id = ++gEvId;
        r.rest = rest;
        r.dur = g;
        r.dots = E;
        r.keys = m;
        r.tie = n.find('~') != std::string::npos;
        r.stacc = n.find('\'') != std::string::npos;
        r.accent = n.find('>') != std::string::npos;
        r.ten = n.find('-') != std::string::npos;
        r.ferm = n.find('@') != std::string::npos;
        r.trill = n.find('+') != std::string::npos;
        r.mord = n.find('%') != std::string::npos;
        if (G) { r.slurS = true; slurStartId = r.id; }
        if (n.find(')') != std::string::npos) {
            r.slurE = true;
            if (slurStartId >= 0) slurLinks.push_back({slurStartId, r.id});
            slurStartId = -1;
        }
        if (hasPend) {
            if (!pend.dyn.empty()) r.dyn = pend.dyn;
            if (!pend.txt.empty()) r.txt = pend.txt;
            if (!pend.lyr.empty()) r.lyr = pend.lyr;
            if (!pend.chordSym.empty()) r.chordSym = pend.chordSym;
            pend = Ev{};
            hasPend = false;
        }
        r.len = durLen(g, E);
        if (tupN) {
            r.tupN = tupN;
            r.tupM = tupM;
            r.tupId = tupId;
            r.len *= double(tupM) / tupN;
        }
        o.st[0].push_back(r);
    }
    if (!o.st[0].empty()) { o.bar = "single"; q.m.push_back(o); }
    if (!q.m.empty() && q.m.back().bar == "single") q.m.back().bar = finalBar ? "final" : "single";
    // débuts / fins de n-olets, liaisons d'expression
    for (auto& ms : q.m)
        for (size_t i = 0; i < ms.st[0].size(); ++i) {
            Ev& e = ms.st[0][i];
            if (e.tupId < 0) continue;
            bool first = i == 0 || ms.st[0][i - 1].tupId != e.tupId;
            bool last = i + 1 == ms.st[0].size() || ms.st[0][i + 1].tupId != e.tupId;
            e.tupFirst = first;
            e.tupLast = last;
        }
    for (auto& [a, b] : slurLinks)
        for (auto& ms : q.m)
            for (auto& e : ms.st[0])
                if (e.id == a) e.slurTo = b;
    resolveAcc(q);
    return q;
}

Score parseGrand(const std::string& tr, const std::string& bs) {
    Score g = parse(tr, "treble");
    Score E = parse(bs, "bass");
    Score s;
    s.clefs = {"treble", "bass"};
    s.tsN = g.tsN;
    s.tsD = g.tsD;
    s.tsSym = g.tsSym;
    s.ks = g.ks;
    size_t n = std::max(g.m.size(), E.m.size());
    double ml = g.measureLen();
    for (size_t i = 0; i < n; ++i) {
        Measure M;
        auto fill = [&](const Score& src, int st) {
            if (i < src.m.size()) M.st[st] = src.m[i].st[0];
            else {
                Ev r;
                r.id = ++gEvId;
                r.dur = 'w';
                r.len = ml;
                r.full = true;
                M.st[st].push_back(r);
            }
        };
        fill(g, 0);
        fill(E, 1);
        const Measure& ref = i < g.m.size() ? g.m[i] : E.m[i];
        M.bar = ref.bar;
        M.startBar = ref.startBar;
        M.volta = ref.volta;
        s.m.push_back(M);
    }
    resolveAcc(s);
    return s;
}

std::vector<PlayNote> events(const Score& sc, double* lenOut, int vel0) {
    std::vector<PlayNote> out;
    double total = 0;
    int nst = int(sc.clefs.size());
    for (int st = 0; st < nst && st < 2; ++st) {
        bool perc = sc.clefs[size_t(st)] == "perc";
        bool tr8 = sc.clefs[size_t(st)] == "treble8";
        double M = 0;
        int v = vel0 ? vel0 : 78;
        std::map<int, size_t> tied;
        for (auto& ms : sc.m) {
            double I = 0;
            for (auto& C : ms.st[st]) {
                if (!C.dyn.empty() && !vel0) v = dynVel(C.dyn) ? dynVel(C.dyn) : v;
                double b = M + I;
                if (!C.rest)
                    for (auto& k : C.keys) {
                        int m = k.gm >= 0 ? k.gm : perc || k.x ? -37 : dMidi(k.d, k.ea) + (tr8 ? -12 : 0);
                        auto it = tied.find(m);
                        if (it != tied.end()) {
                            out[it->second].d += C.len;
                            if (!C.tie) tied.erase(it);
                            continue;
                        }
                        double d = C.len;
                        int vv = v + (C.accent ? 18 : 0);
                        if (C.stacc) d = std::min(d, 0.5) * 0.5;
                        if (C.ferm) d *= 1.8;
                        out.push_back({b, d, m, std::clamp(vv, 10, 127)});
                        if (C.tie) tied[m] = out.size() - 1;
                    }
                I += C.len;
            }
            M += I;
        }
        total = std::max(total, M);
    }
    std::sort(out.begin(), out.end(), [](auto& a, auto& b) { return a.b < b.b; });
    if (lenOut) *lenOut = total;
    return out;
}

// ======================================================================== mise en page et dessin
namespace {

std::string utf8(ImWchar c) {
    std::string s;
    unsigned u = c;
    if (u < 0x80) s += char(u);
    else if (u < 0x800) { s += char(0xC0 | (u >> 6)); s += char(0x80 | (u & 0x3F)); }
    else { s += char(0xE0 | (u >> 12)); s += char(0x80 | ((u >> 6) & 0x3F)); s += char(0x80 | (u & 0x3F)); }
    return s;
}
struct Pen {
    ImDrawList* dl;
    float sp;
    ImU32 ink;
    float size() const { return sp * 4 * 4.024f; }
    void g(ImWchar c, float x, float y, ImU32 col = 0) const {
        if (!dl) return;
        ImFont* f = theme().f.music;
        std::string u = utf8(c);
        dl->AddText(f, size(), ImVec2(x, y - size() * 0.5f), col ? col : ink, u.c_str());
    }
    float w(ImWchar c) const {
        ImFont* f = theme().f.music;
        std::string u = utf8(c);
        return f->CalcTextSizeA(size(), FLT_MAX, 0, u.c_str()).x;
    }
};

ImWchar restGlyph(char d) {
    switch (d) {
        case 'w': return 0xE4E3;
        case 'h': return 0xE4E4;
        case 'e': return 0xE4E6;
        case 's': return 0xE4E7;
        case 't': return 0xE4E8;
        default: return 0xE4E5;
    }
}
int flagsOf(char d) { return d == 'e' ? 1 : d == 's' ? 2 : d == 't' ? 3 : 0; }
ImWchar headGlyph(char dur, char head) {
    if (head == 'x') return dur == 'w' ? 0xE0A7 : dur == 'h' ? 0xE0A8 : 0xE0A9;
    if (head == 'o') return 0xE0B3;
    return dur == 'w' ? 0xE0A2 : dur == 'h' ? 0xE0A3 : 0xE0A4;
}
ImWchar accGlyph(int a) { return a == 1 ? 0xE262 : a == -1 ? 0xE260 : a == 2 ? 0xE263 : a == -2 ? 0xE264 : 0xE261; }

struct Slot { double t; float x; float w; };
struct Placed { const Ev* ev; int st; float x; double onset; int measure; int system; };

}  // namespace

ImVec2 draw(ImDrawList* dl, ImVec2 origin, const Score& sc, const DrawOpt& o) {
    const float sp = o.sp;
    Pen pen{dl, sp, o.ink};
    int nst = std::min<int>(2, int(sc.clefs.size()));
    ClefInfo ci[2] = {clefInfo(sc.clefs[0]), clefInfo(nst > 1 ? sc.clefs[1] : sc.clefs[0])};
    const double ml = sc.measureLen();
    // largeur de chaque mesure (créneaux de temps communs aux portées)
    struct MLay { std::vector<Slot> slots; float w; };
    std::vector<MLay> lay;
    for (auto& ms : sc.m) {
        std::vector<double> ts;
        std::map<double, double> minDur;
        std::map<double, bool> accAt, dotAt;
        for (int s = 0; s < nst; ++s) {
            double t = 0;
            for (auto& e : ms.st[s]) {
                double k = std::round(t * 960) / 960;
                ts.push_back(k);
                minDur[k] = minDur.count(k) ? std::min(minDur[k], e.len) : e.len;
                for (auto& kk : e.keys)
                    if (kk.show) accAt[k] = true;
                if (e.dots) dotAt[k] = true;
                t += e.len;
            }
        }
        std::sort(ts.begin(), ts.end());
        ts.erase(std::unique(ts.begin(), ts.end()), ts.end());
        MLay L;
        float x = sp * 1.4f;
        for (size_t i = 0; i < ts.size(); ++i) {
            double d = minDur[ts[i]];
            if (i + 1 < ts.size()) d = std::min(d, ts[i + 1] - ts[i]);
            float w = sp * (2.0f + 2.6f * float(std::sqrt(std::max(0.125, d))));
            if (accAt[ts[i]]) x += sp * 1.1f;
            L.slots.push_back({ts[i], x, w});
            x += w + (dotAt[ts[i]] ? sp * 0.6f : 0);
        }
        L.w = std::max(x + sp * 0.6f, sp * 6);
        lay.push_back(L);
    }
    // en-tête d'un système : clé + armure (+ chiffrage au premier)
    int nks = std::abs(sc.ks);
    float headW = sp * 4.2f + nks * sp * 1.05f;
    float tsW = o.showTs ? sp * 2.6f : 0;
    // coupure en systèmes
    std::vector<std::vector<int>> systems;
    {
        std::vector<int> cur;
        float x = headW + tsW;
        for (size_t i = 0; i < lay.size(); ++i) {
            if (o.maxW > 0 && !cur.empty() && x + lay[i].w > o.maxW) {
                systems.push_back(cur);
                cur.clear();
                x = headW;
            }
            cur.push_back(int(i));
            x += lay[i].w;
        }
        if (!cur.empty()) systems.push_back(cur);
    }
    const float staffGap = sp * 10;          // entre les deux portées d'une grand-portée
    const float top = sp * 5.5f;              // marge au-dessus de la portée (lignes supplémentaires, texte)
    const float sysH = top + sp * 4 + (nst > 1 ? staffGap + sp * 4 : 0) + sp * 6;
    float totalW = 0;
    for (auto& sy : systems) {
        float w = headW + (&sy == &systems[0] ? tsW : 0);
        for (int i : sy) w += lay[size_t(i)].w;
        totalW = std::max(totalW, w);
    }
    if (o.maxW > 0 && systems.size() > 1) totalW = o.maxW;
    ImVec2 size(totalW + sp * 1.5f, sysH * float(systems.size()));
    if (!dl) return size;

    float offX = 0;
    if (o.center && o.maxW > 0 && systems.size() == 1) offX = std::round((o.maxW - totalW) / 2);
    std::vector<Placed> placed;
    std::map<int, ImVec2> headPos;   // id → position de la tête (pour liaisons)
    for (size_t si = 0; si < systems.size(); ++si) {
        auto& sy = systems[si];
        float y0 = origin.y + float(si) * sysH + top;
        float x0 = origin.x + offX;
        float natural = headW + (si == 0 ? tsW : 0);
        for (int i : sy) natural += lay[size_t(i)].w;
        bool justify = o.maxW > 0 && (si + 1 < systems.size() || natural > o.maxW * 0.7f);
        float avail = o.maxW > 0 ? o.maxW : natural;
        float stretch = justify ? std::max(1.f, (avail - headW - (si == 0 ? tsW : 0)) / std::max(1.f, natural - headW - (si == 0 ? tsW : 0))) : 1.f;
        float sysW = justify ? avail : natural;
        float staffY[2] = {y0, y0 + sp * 4 + staffGap};
        // lignes de portée
        for (int s = 0; s < nst; ++s) {
            if (ci[s].one) dl->AddLine(ImVec2(x0, staffY[s] + sp * 2), ImVec2(x0 + sysW, staffY[s] + sp * 2), o.ink, std::max(1.f, sp * 0.1f));
            else
                for (int l = 0; l < 5; ++l)
                    dl->AddLine(ImVec2(x0, std::round(staffY[s] + l * sp) + 0.5f), ImVec2(x0 + sysW, std::round(staffY[s] + l * sp) + 0.5f), o.ink, std::max(1.f, sp * 0.1f));
        }
        if (nst > 1) {
            dl->AddLine(ImVec2(x0, staffY[0]), ImVec2(x0, staffY[1] + sp * 4), o.ink, std::max(1.f, sp * 0.12f));
            // accolade (tracée : absente du sous-ensemble Bravura embarqué)
            float bx = x0 - sp * 0.5f, ya = staffY[0], yb2 = staffY[1] + sp * 4, ym = (ya + yb2) / 2;
            for (float th : {0.f, sp * 0.35f}) {
                dl->AddBezierCubic(ImVec2(bx, ya), ImVec2(bx - sp * 1.2f, ya + sp * 2), ImVec2(bx + sp * 0.2f - th, ym - sp * 3), ImVec2(bx - sp * 1.1f, ym), o.ink, 1.4f, 20);
                dl->AddBezierCubic(ImVec2(bx - sp * 1.1f, ym), ImVec2(bx + sp * 0.2f - th, ym + sp * 3), ImVec2(bx - sp * 1.2f, yb2 - sp * 2), ImVec2(bx, yb2), o.ink, 1.4f, 20);
            }
        }
        // clé, armure, chiffrage
        for (int s = 0; s < nst; ++s) {
            float yb = staffY[s] + sp * 4;
            if (ci[s].glyph) pen.g(ci[s].glyph, x0 + sp * 0.8f, yb - ci[s].line * sp);
            else if (ci[s].one) dl->AddRectFilled(ImVec2(x0 + sp * 0.8f, staffY[s] + sp), ImVec2(x0 + sp * 1.4f, staffY[s] + sp * 3), o.ink);
            if (!ci[s].drum && !ci[s].one && sc.ks != 0) {
                static const int sh[7] = {0, -3, 1, -2, -5, -1, -4}, fl[7] = {0, 3, -1, 2, -2, 1, -3};
                for (int k = 0; k < nks; ++k) {
                    int d = sc.ks > 0 ? ci[s].ksSharp + sh[k] : ci[s].ksFlat + fl[k];
                    float y = yb - (d - ci[s].bot) * sp * 0.5f;
                    pen.g(sc.ks > 0 ? 0xE262 : 0xE260, x0 + sp * 3.9f + k * sp * 1.05f, y);
                }
            }
            if (si == 0 && o.showTs) {
                float tx = x0 + headW;
                if (sc.tsSym == "common") pen.g(0xE08A, tx, staffY[s] + sp * 2);
                else if (sc.tsSym == "cut") pen.g(0xE08B, tx, staffY[s] + sp * 2);
                else if (ci[s].one) {
                    std::string a = std::to_string(sc.tsN), b = std::to_string(sc.tsD);
                    for (size_t c = 0; c < a.size(); ++c) pen.g(ImWchar(0xE080 + (a[c] - '0')), tx + c * sp * 1.2f, staffY[s] + sp * 1);
                    for (size_t c = 0; c < b.size(); ++c) pen.g(ImWchar(0xE080 + (b[c] - '0')), tx + c * sp * 1.2f, staffY[s] + sp * 3);
                } else {
                    std::string a = std::to_string(sc.tsN), b = std::to_string(sc.tsD);
                    float wa = a.size() * sp * 1.6f, wb = b.size() * sp * 1.6f, wm = std::max(wa, wb);
                    for (size_t c = 0; c < a.size(); ++c) pen.g(ImWchar(0xE080 + (a[c] - '0')), tx + (wm - wa) / 2 + c * sp * 1.6f, staffY[s] + sp * 1);
                    for (size_t c = 0; c < b.size(); ++c) pen.g(ImWchar(0xE080 + (b[c] - '0')), tx + (wm - wb) / 2 + c * sp * 1.6f, staffY[s] + sp * 3);
                }
            }
        }
        float x = x0 + headW + (si == 0 ? tsW : 0);
        double onsetBase = 0;
        for (int i = 0; i < sy.front(); ++i) {
            double l = 0;
            for (auto& e : sc.m[size_t(i)].st[0]) l += e.len;
            onsetBase += std::max(l, 0.0);
        }
        for (int mi : sy) {
            const Measure& ms = sc.m[size_t(mi)];
            const MLay& L = lay[size_t(mi)];
            float mw = L.w * stretch;
            float mx = x;
            // barre de reprise au début
            if (ms.startBar == "repeatStart") {
                for (int s = 0; s < nst; ++s) {
                    dl->AddRectFilled(ImVec2(mx + sp * 0.2f, staffY[s]), ImVec2(mx + sp * 0.7f, staffY[s] + sp * 4), o.ink);
                    dl->AddLine(ImVec2(mx + sp * 1.1f, staffY[s]), ImVec2(mx + sp * 1.1f, staffY[s] + sp * 4), o.ink, std::max(1.f, sp * 0.12f));
                    dl->AddCircleFilled(ImVec2(mx + sp * 1.7f, staffY[s] + sp * 1.5f), sp * 0.25f, o.ink);
                    dl->AddCircleFilled(ImVec2(mx + sp * 1.7f, staffY[s] + sp * 2.5f), sp * 0.25f, o.ink);
                }
            }
            if (!ms.volta.empty()) {
                float vy = staffY[0] - sp * 3.2f;
                dl->AddLine(ImVec2(mx + sp * 0.3f, vy + sp * 1.2f), ImVec2(mx + sp * 0.3f, vy), o.ink, 1.2f);
                dl->AddLine(ImVec2(mx + sp * 0.3f, vy), ImVec2(mx + mw - sp * 0.5f, vy), o.ink, 1.2f);
                ImFont* tf = theme().f.small;
                sharpText(dl, tf, sp * 1.3f, ImVec2(mx + sp * 0.7f, vy + sp * 0.1f), o.ink, ms.volta.c_str());
            }
            double mOnset = onsetBase;
            for (int s = 0; s < nst; ++s) {
                const ClefInfo& C = ci[s];
                float yb = staffY[s] + sp * 4;
                auto yOf = [&](int d) { return yb - (d - C.bot) * sp * 0.5f; };
                float midY = staffY[s] + sp * 2;
                double t = 0;
                // ligatures : groupes de notes à crochets dans un même temps (ou un même n-olet)
                double beat = (sc.tsD == 8 && sc.tsN % 3 == 0) ? 1.5 : sc.tsD == 2 ? 2.0 : 1.0;
                struct NoteLay { const Ev* e; float hx; float yTop, yBot; bool up; float stemX, stemEnd; int flags; double on; };
                std::vector<NoteLay> nl;
                for (auto& e : ms.st[s]) {
                    double k = std::round(t * 960) / 960;
                    float sx = mx;
                    for (auto& sl : L.slots)
                        if (std::fabs(sl.t - k) < 1e-6) { sx = mx + sl.x * stretch; break; }
                    double abs = mOnset + t;
                    bool hi = o.hiBeat >= 0 && o.hiBeat >= abs - 1e-6 && o.hiBeat < abs + e.len - 1e-6;
                    ImU32 col = hi ? o.hi : o.ink;
                    placed.push_back({&e, s, sx, abs, mi, int(si)});
                    if (e.rest) {
                        bool full = e.full || (e.dur == 'w' && ms.st[s].size() == 1);
                        float rx = full ? mx + mw / 2 - sp * 0.7f : sx;
                        float ry = e.dur == 'w' ? staffY[s] + sp : e.dur == 'h' ? staffY[s] + sp * 2 : midY;
                        if (C.one) ry = e.dur == 'w' ? midY - sp : midY;
                        pen.g(restGlyph(full ? 'w' : e.dur), rx, ry, col);
                        for (int dt = 0; dt < e.dots; ++dt) dl->AddCircleFilled(ImVec2(rx + sp * (1.8f + dt * 0.6f), midY - sp * 0.5f), sp * 0.2f, col);
                        if (!e.dyn.empty()) {
                            float dx = rx;
                            for (char c : e.dyn) {
                                ImWchar gch = c == 'p' ? 0xE520 : c == 'm' ? 0xE521 : c == 'f' ? 0xE522 : c == 's' ? 0xE524 : c == 'z' ? 0xE525 : 0xE523;
                                pen.g(gch, dx, yb + sp * 3.2f);
                                dx += pen.w(gch) * 0.92f;
                            }
                        }
                        t += e.len;
                        continue;
                    }
                    // têtes, altérations, lignes supplémentaires, points
                    float hw = pen.w(headGlyph(e.dur, 'n'));
                    int dmin = 999, dmax = -999;
                    for (auto& k : e.keys) { dmin = std::min(dmin, k.d); dmax = std::max(dmax, k.d); }
                    for (auto& k : e.keys) {
                        float y = C.one ? midY : yOf(k.d);
                        if (!C.one && !C.drum) {
                            for (int d = C.bot - 2; d >= k.d; d -= 2) dl->AddLine(ImVec2(sx - sp * 0.4f, yOf(d)), ImVec2(sx + hw + sp * 0.4f, yOf(d)), o.ink, std::max(1.f, sp * 0.12f));
                            for (int d = C.bot + 10; d <= k.d; d += 2) dl->AddLine(ImVec2(sx - sp * 0.4f, yOf(d)), ImVec2(sx + hw + sp * 0.4f, yOf(d)), o.ink, std::max(1.f, sp * 0.12f));
                        }
                        pen.g(headGlyph(e.dur, k.head), sx, y, col);
                        if (k.show) pen.g(accGlyph(k.ea), sx - sp * 1.25f, y, col);
                        for (int dt = 0; dt < e.dots; ++dt) {
                            float dy = (((k.d - C.bot) % 2) == 0 && !C.one) ? -sp * 0.5f : 0;
                            dl->AddCircleFilled(ImVec2(sx + hw + sp * (0.5f + dt * 0.6f), y + dy), sp * 0.2f, col);
                        }
                        headPos[e.id] = ImVec2(sx + hw / 2, y);
                    }
                    float yTop = C.one ? midY : yOf(dmax), yBot = C.one ? midY : yOf(dmin);
                    bool up = C.one ? true : ((dmin + dmax) / 2.0 < C.bot + 4);
                    NoteLay n{&e, sx, yTop, yBot, up, up ? sx + hw - sp * 0.06f : sx + sp * 0.06f, 0, flagsOf(e.dur), t};
                    n.stemEnd = up ? yTop - sp * 3.5f : yBot + sp * 3.5f;
                    if (e.dur != 'w') nl.push_back(n);
                    // articulations, nuances, textes
                    float ay = up ? yBot + sp * 1.3f : yTop - sp * 1.3f;
                    float acx = sx + hw / 2;
                    if (e.stacc) pen.g(up ? 0xE4A3 : 0xE4A2, acx - pen.w(0xE4A2) / 2, ay, col);
                    if (e.accent) pen.g(up ? 0xE4A1 : 0xE4A0, acx - pen.w(0xE4A0) / 2, ay + (up ? sp * 0.6f : -sp * 0.6f), col);
                    if (e.ten) pen.g(up ? 0xE4A5 : 0xE4A4, acx - pen.w(0xE4A4) / 2, ay, col);
                    if (e.ferm) pen.g(0xE4C0, acx - pen.w(0xE4C0) / 2, std::min(staffY[s], yTop - sp * 4) - sp * 0.8f, col);
                    if (e.trill) pen.g(0xE566, acx - pen.w(0xE566) / 2, std::min(staffY[s], yTop - sp * 4) - sp * 0.8f, col);
                    if (e.mord) pen.g(0xE56C, acx - pen.w(0xE56C) / 2, std::min(staffY[s], yTop - sp * 4) - sp * 0.8f, col);
                    if (!e.dyn.empty()) {
                        float dx = sx - sp * 0.3f;
                        for (char c : e.dyn) {
                            ImWchar gch = c == 'p' ? 0xE520 : c == 'm' ? 0xE521 : c == 'f' ? 0xE522 : c == 's' ? 0xE524 : c == 'z' ? 0xE525 : 0xE523;
                            pen.g(gch, dx, std::max(yb + sp * 3.2f, yBot + sp * 2.8f));
                            dx += pen.w(gch) * 0.92f;
                        }
                    }
                    ImFont* tf = theme().f.small;
                    float fs = sp * 1.35f;
                    if (!e.txt.empty()) dl->AddText(tf, fs, ImVec2(sx, std::min(staffY[s] - sp * 2.4f, yTop - sp * 5)), o.ink, e.txt.c_str());
                    if (!e.chordSym.empty()) sharpText(dl, theme().f.bold, fs * 1.05f, ImVec2(sx, std::min(staffY[s] - sp * 2.6f, yTop - sp * 5)), o.ink, e.chordSym.c_str());
                    if (!e.lyr.empty()) {
                        ImVec2 ls = tf->CalcTextSizeA(fs, FLT_MAX, 0, e.lyr.c_str());
                        dl->AddText(tf, fs, ImVec2(sx + hw / 2 - ls.x / 2, std::max(yb + sp * 2.4f, yBot + sp * 2.2f)), o.ink, e.lyr.c_str());
                    }
                    t += e.len;
                }
                // groupes ligaturés
                std::vector<std::vector<size_t>> groups;
                for (size_t i = 0; i < nl.size(); ++i) {
                    if (nl[i].flags == 0) { groups.push_back({i}); continue; }
                    long key = nl[i].e->tupId >= 0 ? -nl[i].e->tupId : long(std::floor(nl[i].on / beat + 1e-6));
                    bool join = false;
                    if (!groups.empty()) {
                        auto& g = groups.back();
                        const NoteLay& p = nl[g.back()];
                        long pk = p.e->tupId >= 0 ? -p.e->tupId : long(std::floor(p.on / beat + 1e-6));
                        double gapT = nl[i].on - (p.on + p.e->len);
                        join = p.flags > 0 && pk == key && gapT < 1e-6;
                    }
                    if (join) groups.back().push_back(i);
                    else groups.push_back({i});
                }
                float stemW = std::max(1.f, sp * 0.12f);
                for (auto& g : groups) {
                    if (g.size() == 1) {
                        NoteLay& n = nl[g[0]];
                        ImU32 col = (o.hiBeat >= mOnset + n.on - 1e-6 && o.hiBeat < mOnset + n.on + n.e->len - 1e-6) ? o.hi : o.ink;
                        float ys = n.up ? n.yBot : n.yTop;
                        dl->AddLine(ImVec2(n.stemX, ys), ImVec2(n.stemX, n.stemEnd), col, stemW);
                        if (n.flags) {
                            ImWchar fg = ImWchar((n.up ? 0xE240 : 0xE241) + 2 * (n.flags - 1));
                            pen.g(fg, n.stemX - stemW * 0.5f, n.stemEnd, col);
                        }
                        continue;
                    }
                    // direction commune
                    float avg = 0;
                    for (size_t i : g) avg += (nl[i].yTop + nl[i].yBot) / 2;
                    avg /= g.size();
                    bool up = avg > midY;
                    for (size_t i : g) {
                        NoteLay& n = nl[i];
                        float hw = pen.w(0xE0A4);
                        n.up = up;
                        n.stemX = up ? n.hx + hw - sp * 0.06f : n.hx + sp * 0.06f;
                        n.stemEnd = up ? n.yTop - sp * 3.5f : n.yBot + sp * 3.5f;
                    }
                    NoteLay& f = nl[g.front()];
                    NoteLay& l = nl[g.back()];
                    float dx = std::max(1.f, l.stemX - f.stemX);
                    float slope = std::clamp((l.stemEnd - f.stemEnd) / dx, -0.18f, 0.18f);
                    float adj = 0;
                    for (size_t i : g) {
                        NoteLay& n = nl[i];
                        float yb2 = f.stemEnd + slope * (n.stemX - f.stemX);
                        if (up) adj = std::min(adj, (n.yTop - sp * 2.8f) - yb2);
                        else adj = std::max(adj, (n.yBot + sp * 2.8f) - yb2);
                    }
                    auto beamY = [&](float xx) { return f.stemEnd + adj + slope * (xx - f.stemX); };
                    float bt = sp * 0.48f, gap = sp * 0.76f;
                    for (size_t i : g) {
                        NoteLay& n = nl[i];
                        dl->AddLine(ImVec2(n.stemX, up ? n.yBot : n.yTop), ImVec2(n.stemX, beamY(n.stemX)), o.ink, stemW);
                    }
                    auto beam = [&](float xa, float xb, int lvl) {
                        float off = (up ? 1 : -1) * gap * lvl;
                        float ya = beamY(xa) + off, yb2 = beamY(xb) + off;
                        float hb = up ? bt : -bt;
                        dl->AddQuadFilled(ImVec2(xa, ya), ImVec2(xb, yb2), ImVec2(xb, yb2 + hb), ImVec2(xa, ya + hb), o.ink);
                    };
                    beam(f.stemX, l.stemX, 0);
                    for (int lvl = 1; lvl < 3; ++lvl)
                        for (size_t j = 0; j < g.size(); ++j) {
                            NoteLay& n = nl[g[j]];
                            if (n.flags <= lvl) continue;
                            bool prev = j > 0 && nl[g[j - 1]].flags > lvl, next = j + 1 < g.size() && nl[g[j + 1]].flags > lvl;
                            if (next) beam(n.stemX, nl[g[j + 1]].stemX, lvl);
                            else if (!prev) beam(j + 1 < g.size() ? n.stemX : n.stemX - sp * 1.1f, j + 1 < g.size() ? n.stemX + sp * 1.1f : n.stemX, lvl);
                        }
                    // n-olet
                    if (f.e->tupN) {
                        std::string tn = std::to_string(f.e->tupN);
                        float cx = (f.stemX + l.stemX) / 2, cy = beamY(cx) + (up ? -sp * 1.4f : sp * 1.4f);
                        float tw = 0;
                        for (char c : tn) tw += pen.w(ImWchar(0xE880 + (c - '0')));
                        float tx = cx - tw / 2;
                        for (char c : tn) { pen.g(ImWchar(0xE880 + (c - '0')), tx, cy + sp * 0.5f); tx += pen.w(ImWchar(0xE880 + (c - '0'))); }
                    }
                }
                // n-olets non ligaturés (noires de triolet…)
                for (size_t i = 0; i < nl.size(); ++i) {
                    const Ev* e = nl[i].e;
                    if (!e->tupFirst || e->tupN == 0 || nl[i].flags) continue;
                    size_t j = i;
                    while (j + 1 < nl.size() && nl[j + 1].e->tupId == e->tupId) ++j;
                    float xa = nl[i].hx, xb = nl[j].hx + pen.w(0xE0A4);
                    float yy = std::min(staffY[s] - sp * 1.2f, std::min(nl[i].stemEnd, nl[j].stemEnd) - sp * 1.2f);
                    dl->AddLine(ImVec2(xa, yy + sp * 0.6f), ImVec2(xa, yy), o.ink, 1.f);
                    dl->AddLine(ImVec2(xa, yy), ImVec2(xb, yy), o.ink, 1.f);
                    dl->AddLine(ImVec2(xb, yy), ImVec2(xb, yy + sp * 0.6f), o.ink, 1.f);
                    std::string tn = std::to_string(e->tupN);
                    float cx = (xa + xb) / 2;
                    dl->AddRectFilled(ImVec2(cx - sp * 0.7f, yy - sp * 0.6f), ImVec2(cx + sp * 0.7f, yy + sp * 0.6f), o.paper ? IM_COL32(255, 253, 246, 255) : IM_COL32(30, 30, 32, 255));
                    pen.g(ImWchar(0xE880 + (tn[0] - '0')), cx - pen.w(0xE881) / 2, yy + sp * 0.5f);
                }
            }
            // barre de mesure
            float bx = mx + mw;
            for (int s = 0; s < nst; ++s) {
                float a = staffY[s], b = staffY[s] + sp * 4;
                if (ci[s].one) { a = staffY[s] + sp; b = staffY[s] + sp * 3; }
                if (nst > 1 && s == 0) b = staffY[1] + sp * 4;
                if (nst > 1 && s == 1) continue;
                float lw = std::max(1.f, sp * 0.12f);
                if (ms.bar == "final") {
                    dl->AddLine(ImVec2(bx - sp * 0.9f, a), ImVec2(bx - sp * 0.9f, b), o.ink, lw);
                    dl->AddRectFilled(ImVec2(bx - sp * 0.5f, a), ImVec2(bx, b), o.ink);
                } else if (ms.bar == "double") {
                    dl->AddLine(ImVec2(bx - sp * 0.5f, a), ImVec2(bx - sp * 0.5f, b), o.ink, lw);
                    dl->AddLine(ImVec2(bx, a), ImVec2(bx, b), o.ink, lw);
                } else if (ms.bar == "repeatEnd") {
                    dl->AddLine(ImVec2(bx - sp * 0.9f, a), ImVec2(bx - sp * 0.9f, b), o.ink, lw);
                    dl->AddRectFilled(ImVec2(bx - sp * 0.5f, a), ImVec2(bx, b), o.ink);
                    for (int s2 = 0; s2 < nst; ++s2) {
                        dl->AddCircleFilled(ImVec2(bx - sp * 1.5f, staffY[s2] + sp * 1.5f), sp * 0.25f, o.ink);
                        dl->AddCircleFilled(ImVec2(bx - sp * 1.5f, staffY[s2] + sp * 2.5f), sp * 0.25f, o.ink);
                    }
                } else {
                    dl->AddLine(ImVec2(bx, a), ImVec2(bx, b), o.ink, lw);
                }
            }
            double l = 0;
            for (auto& e : ms.st[0]) l += e.len;
            onsetBase += std::max(l, ml * 0 + l);
            x += mw;
        }
    }
    // liaisons de prolongation et d'expression (arcs)
    auto arc = [&](ImVec2 a, ImVec2 b, bool above) {
        float dir = above ? -1.f : 1.f;
        float h = std::min(sp * 1.6f, std::max(sp * 0.7f, (b.x - a.x) * 0.12f));
        ImVec2 c1(a.x + (b.x - a.x) * 0.25f, a.y + dir * h), c2(a.x + (b.x - a.x) * 0.75f, b.y + dir * h);
        dl->AddBezierCubic(a, c1, c2, b, o.ink, std::max(1.2f, sp * 0.16f), 16);
    };
    for (size_t i = 0; i < placed.size(); ++i) {
        const Placed& p = placed[i];
        if (p.ev->rest) continue;
        auto hp = headPos.find(p.ev->id);
        if (hp == headPos.end()) continue;
        if (p.ev->tie) {
            for (size_t j = i + 1; j < placed.size(); ++j) {
                if (placed[j].st != p.st) continue;
                auto hq = headPos.find(placed[j].ev->id);
                if (hq == headPos.end()) break;
                ImVec2 a(hp->second.x + sp * 0.5f, hp->second.y + sp * 0.7f), b(hq->second.x - sp * 0.5f, hq->second.y + sp * 0.7f);
                if (placed[j].system != p.system) b = ImVec2(a.x + sp * 3, a.y);
                arc(a, b, false);
                break;
            }
        }
        if (p.ev->slurS && p.ev->slurTo >= 0) {
            auto hq = headPos.find(p.ev->slurTo);
            if (hq != headPos.end()) {
                ImVec2 a(hp->second.x, hp->second.y - sp * 1.2f), b(hq->second.x, hq->second.y - sp * 1.2f);
                arc(a, b, true);
            }
        }
    }
    return size;
}

bool widget(const char* id, const Score& sc, DrawOpt o, float width) {
    float s = theme().scale;
    if (width <= 0) width = ImGui::GetContentRegionAvail().x;
    float pad = o.sp * 1.6f;
    o.maxW = width - pad * 2;
    ImVec2 sz = draw(nullptr, ImVec2(0, 0), sc, o);
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImVec2 box(width, sz.y + pad);
    ImGui::PushID(id);
    ImGui::SetNextItemAllowOverlap();   // les boutons posés par-dessus (« Écouter ») restent cliquables
    bool clicked = ImGui::InvisibleButton("##score", box);
    ImGui::PopID();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    if (o.paper) {
        dl->AddRectFilled(p, ImVec2(p.x + box.x, p.y + box.y), IM_COL32(255, 253, 246, 255), 10 * s);
        dl->AddRect(p, ImVec2(p.x + box.x, p.y + box.y), IM_COL32(0, 0, 0, 40), 10 * s);
    }
    dl->PushClipRect(p, ImVec2(p.x + box.x, p.y + box.y), true);
    draw(dl, ImVec2(p.x + pad, p.y + pad * 0.3f), sc, o);
    dl->PopClipRect();
    return clicked;
}

}  // namespace sq::nota

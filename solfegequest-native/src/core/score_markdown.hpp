// « Partition en texte » : langage d'écriture de partition façon Markdown, en solfège français.
//
//   ---
//   titre: Au clair de la lune
//   tempo: 100
//   mesure: 4/4
//   tonalité: do majeur
//   clé: sol
//   ---
//   ## Mélodie (piano)
//   do4(noire) do do ré | mi(blanche) ré | do(noire) mi ré ré | do(ronde) |
//
// Notes : do ré mi fa sol la si (ou ut ; re sans accent ; C D E F G A B en majuscules).
//   Altérations : # b = (bécarre), ♯ ♭ ♮. L'armure de la tonalité s'applique, et une altération écrite vaut
//   jusqu'à la barre de mesure (comme sur la partition).
//   Octave : chiffre (do4 = do central) ; sans chiffre, la note la plus proche de la précédente (à une quarte
//   près, comme on lit sur la portée) ; ' monte d'une octave, , descend. La 1re note part de la ligne du
//   milieu de la clé choisie.
// Rythme entre parenthèses, conservé pour les notes suivantes : (noire) (croche pointée) (double croche)
//   (blanche double pointée) ou (n) (c.) (dc) (b..) ou (4) (8.) (16) (2..).
// Silences : soupir, demi-soupir, quart-de-soupir, huitième-de-soupir, demi-pause, pause (mesure entière),
//   ou -(croche) / silence(noire) ; « - » seul = silence de la valeur courante.
// Accords : [do mi sol](blanche). Liaison : do(blanche)~ do(croche). Nolets : triolet{do ré mi}(croche),
//   triolet(croche){…}, quintolet{…}, sextolet{…}. Reprises : |: … :| ou {…}x3.
// Nuances : @pp @p @mp @mf @f @ff @fff. Articulations après la note : > accent, ! staccato.
// Mesures : « | » vérifie la durée de chaque mesure (1re mesure plus courte = anacrouse).
// Sections : « ## Nom (instrument, clé de fa) » = une piste. « # texte » en début de ligne = commentaire.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <string_view>
#include <vector>

#include "rhythm_input.hpp"

namespace sq::smd {

enum class Clef { Sol, Fa, Ut3, Ut4 };

inline const char* clefName(Clef c) { return c == Clef::Fa ? "fa" : c == Clef::Ut3 ? "ut3" : c == Clef::Ut4 ? "ut4" : "sol"; }
// degré diatonique (do4 = 28) de la ligne du bas et de la ligne du milieu
inline int clefBottom(Clef c) { return c == Clef::Fa ? 18 : c == Clef::Ut3 ? 24 : c == Clef::Ut4 ? 22 : 30; }
inline int clefMiddle(Clef c) { return clefBottom(c) + 4; }

struct Event {
    double t = 0, d = 1;        // position et durée écrite (noires)
    double play = 0;            // durée jouée (0 : toute la durée ; staccato = moitié)
    std::vector<int> m;         // hauteurs (vide = silence)
    std::vector<int> acc;       // altération à afficher pour chaque hauteur (-2…2, 9 = aucune)
    std::vector<int> dia;       // degré écrit de chaque hauteur (do4 = 28), pour la portée
    int vel = 92;
    int tuplet = 0;
    bool tieNext = false;       // liée à la suivante (affichage)
    bool pending = false;       // parenthèse pas encore fermée (aperçu pendant la saisie)
    bool copy = false;          // issue d'une reprise
    size_t src0 = 0, src1 = 0;  // position dans le texte
    bool rest() const { return m.empty(); }
};

struct Issue { size_t pos = 0, len = 1; std::string msg; bool warning = false; };

struct Section {
    std::string name, inst;
    Clef clef = Clef::Sol;
    bool hasClef = false;
    std::vector<Event> evs;
    std::vector<double> bars;     // positions des barres écrites
    std::vector<double> badBars;  // barres dont la mesure est fausse
    double anacrusis = 0;         // durée de l'anacrouse (0 : aucune)
    double end = 0;
    size_t src0 = 0;
};

struct Completion { size_t pos = std::string::npos; std::string insert, label; };

struct Header {
    std::string title;
    double tempo = 0;
    int tsNum = 0, tsDen = 0;
    int keyRoot = -1;
    bool minor = false;
    bool hasClef = false;
    Clef clef = Clef::Sol;
};

struct Doc {
    Header h;
    std::vector<Section> secs;
    std::vector<Issue> issues;
    Completion completion;
    int errors() const { int n = 0; for (auto& i : issues) n += !i.warning; return n; }
};

struct Options {
    Clef clef = Clef::Sol;       // clé choisie au préalable (l'en-tête « clé: » la remplace)
    int tsNum = 4, tsDen = 4;
    int keyRoot = 0;
    bool minor = false;
    size_t cursor = std::string::npos;   // pour la complétion
};

// ---------------------------------------------------------------- outils texte
inline std::string fold(std::string_view s) {   // minuscules, sans accents
    std::string o;
    for (size_t i = 0; i < s.size(); ++i) {
        unsigned char c = (unsigned char)s[i];
        if (c == 0xC3 && i + 1 < s.size()) {
            unsigned char d = (unsigned char)s[i + 1];
            ++i;
            if ((d >= 0xA8 && d <= 0xAB) || (d >= 0x88 && d <= 0x8B)) o += 'e';
            else if ((d >= 0xA0 && d <= 0xA5) || (d >= 0x80 && d <= 0x85)) o += 'a';
            else if ((d >= 0xAC && d <= 0xAF) || (d >= 0x8C && d <= 0x8F)) o += 'i';
            else if ((d >= 0xB2 && d <= 0xB6) || (d >= 0x92 && d <= 0x96)) o += 'o';
            else if ((d >= 0xB9 && d <= 0xBC) || (d >= 0x99 && d <= 0x9C)) o += 'u';
            else if (d == 0xA7 || d == 0x87) o += 'c';
            else o += '?';
        } else o += char(std::tolower(c));
    }
    return o;
}
inline std::string trim(std::string_view s) {
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r')) ++a;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r')) --b;
    return std::string(s.substr(a, b - a));
}
inline std::string fmtBeats(double b) {   // « 2,5 »
    char buf[32];
    std::snprintf(buf, sizeof buf, "%.4g", b);
    std::string r = buf;
    for (auto& c : r) if (c == '.') c = ',';
    return r;
}

// ---------------------------------------------------------------- durées
struct DurName { const char* key; double beats; const char* display; };
inline const std::vector<DurName>& durNames() {
    static const std::vector<DurName> v = {
        {"ronde", 4, "ronde"}, {"blanche", 2, "blanche"}, {"noire", 1, "noire"}, {"croche", 0.5, "croche"},
        {"double croche", 0.25, "double croche"}, {"triple croche", 0.125, "triple croche"}, {"quadruple croche", 0.0625, "quadruple croche"},
        {"r", 4, "ronde"}, {"b", 2, "blanche"}, {"n", 1, "noire"}, {"c", 0.5, "croche"}, {"dc", 0.25, "double croche"},
        {"tc", 0.125, "triple croche"}, {"qc", 0.0625, "quadruple croche"}};
    return v;
}

// Analyse le contenu d'une parenthèse. Renvoie la durée (noires), 0 si invalide.
inline double parseDur(std::string_view raw) {
    std::string s = fold(raw);
    for (auto& c : s) if (c == '-' || c == '_') c = ' ';
    s = trim(s);
    int dots = 0;
    while (!s.empty() && s.back() == '.') { ++dots; s.pop_back(); s = trim(s); }
    // mots
    std::vector<std::string> w;
    {
        size_t i = 0;
        while (i < s.size()) {
            while (i < s.size() && s[i] == ' ') ++i;
            size_t j = i;
            while (j < s.size() && s[j] != ' ') ++j;
            if (j > i) w.push_back(s.substr(i, j - i));
            i = j;
        }
    }
    if (!w.empty() && (w.back() == "pointee" || w.back() == "pointe")) {
        w.pop_back();
        dots += 1;
        if (!w.empty() && (w.back() == "double" || w.back() == "doublement") && w.size() >= 2) { w.pop_back(); dots += 1; }
    }
    std::string base;
    for (auto& x : w) base += (base.empty() ? "" : " ") + x;
    double b = 0;
    if (!base.empty() && std::all_of(base.begin(), base.end(), [](char c) { return c >= '0' && c <= '9'; })) {
        int den = std::atoi(base.c_str());
        if (rin::validDen(den) || den == 64) b = 4.0 / den;
    } else {
        if (base == "doublecroche") base = "double croche";
        if (base == "triplecroche") base = "triple croche";
        for (auto& d : durNames())
            if (base == d.key) { b = d.beats; break; }
    }
    if (b <= 0 || dots > 2) return 0;
    double r = b, add = b;
    for (int i = 0; i < dots; ++i) { add /= 2; r += add; }
    return r;
}

// Complétion d'une parenthèse en cours : meilleur nom commençant par ce qui est tapé.
inline std::string completeDur(std::string_view raw) {
    std::string s = fold(raw);
    if (s.empty()) return "";
    static const char* full[] = {"noire", "croche", "blanche", "ronde", "double croche", "triple croche", "noire pointée",
                                 "croche pointée", "blanche pointée", "ronde pointée", "double croche pointée", "quadruple croche"};
    for (const char* f : full) {
        std::string ff = fold(f);
        if (ff.size() > s.size() && ff.compare(0, s.size(), s) == 0) {
            // reste à insérer, en gardant les accents du nom complet
            std::string out = f;
            size_t cut = 0, k = 0;   // avance d'autant de caractères repliés que la saisie
            while (cut < out.size() && k < s.size()) {
                unsigned char c = (unsigned char)out[cut];
                cut += c == 0xC3 ? 2 : 1;
                ++k;
            }
            return out.substr(cut);
        }
    }
    return "";
}

inline std::string durText(double beats, bool longNames) {
    for (double base : {4.0, 2.0, 1.0, 0.5, 0.25, 0.125, 0.0625})
        for (int dots = 0; dots <= 2; ++dots) {
            double r = base, add = base;
            for (int i = 0; i < dots; ++i) { add /= 2; r += add; }
            if (std::fabs(r - beats) > 1e-9) continue;
            if (!longNames) {
                std::string o = std::to_string(int(std::lround(4 / base)));
                o.append(size_t(dots), '.');
                return o;
            }
            std::string n;
            for (auto& d : durNames())
                if (std::fabs(d.beats - base) < 1e-12) { n = d.display; break; }
            if (dots == 1) n += " pointée";
            if (dots == 2) n += " double pointée";
            return n;
        }
    return "";
}

// ---------------------------------------------------------------- tonalité
inline int keyFifths(int root, bool minor) {
    static const int f[12] = {0, -5, 2, -3, 4, -1, 6, 1, -4, 3, -2, 5};
    return f[((minor ? root + 3 : root) % 12 + 12) % 12];
}
// altération de l'armure pour chaque degré (0 = do … 6 = si)
inline void keyAccs(int fifths, int out[7]) {
    for (int i = 0; i < 7; ++i) out[i] = 0;
    static const int sh[7] = {3, 0, 4, 1, 5, 2, 6}, fl[7] = {6, 2, 5, 1, 4, 0, 3};
    for (int i = 0; i < std::min(7, std::abs(fifths)); ++i) out[fifths > 0 ? sh[i] : fl[i]] = fifths > 0 ? 1 : -1;
}

inline const int kPcs[7] = {0, 2, 4, 5, 7, 9, 11};
inline int floorDiv(int a, int b) { return int(std::floor(double(a) / b)); }
inline int midiOf(int dia, int acc) { int o = floorDiv(dia, 7); return 12 * (o + 1) + kPcs[dia - 7 * o] + acc; }

// Nom de note au début du mot : renvoie le degré 0–6 et la longueur lue, -1 sinon.
inline int noteName(std::string_view w, size_t* len) {
    static const struct { const char* n; int deg; } N[] = {{"sol", 4}, {"do", 0}, {"ut", 0}, {"r\xc3\xa9", 1}, {"R\xc3\xa9", 1}, {"re", 1}, {"mi", 2},
                                                           {"fa", 3}, {"la", 5}, {"si", 6}};
    for (auto& x : N) {
        size_t n = std::char_traits<char>::length(x.n);
        if (w.size() >= n && fold(w.substr(0, n)) == fold(x.n)) { *len = n; return x.deg; }
    }
    if (!w.empty() && w[0] >= 'A' && w[0] <= 'G') {
        static const int L[7] = {5, 6, 0, 1, 2, 3, 4};   // A B C D E F G
        *len = 1;
        return L[w[0] - 'A'];
    }
    return -1;
}

inline bool parseKey(std::string_view raw, int* root, bool* minor) {
    std::string s = trim(raw);
    size_t n = 0;
    int deg = noteName(s, &n);
    if (deg < 0) return false;
    int acc = 0;
    size_t i = n;
    while (i < s.size()) {
        if (s[i] == '#') { ++acc; ++i; }
        else if (s[i] == 'b') { --acc; ++i; }
        else if (s.compare(i, 3, "\xe2\x99\xaf") == 0) { ++acc; i += 3; }
        else if (s.compare(i, 3, "\xe2\x99\xad") == 0) { --acc; i += 3; }
        else break;
    }
    std::string rest = fold(trim(s.substr(i)));
    *minor = rest == "m" || rest.rfind("min", 0) == 0;
    *root = ((kPcs[deg] + acc) % 12 + 12) % 12;
    return true;
}

inline bool parseClef(std::string_view raw, Clef* c) {
    std::string s = fold(trim(raw));
    if (s.rfind("cle de ", 0) == 0) s = s.substr(7);
    if (s.rfind("cle ", 0) == 0) s = s.substr(4);
    s.erase(std::remove(s.begin(), s.end(), ' '), s.end());
    if (s == "sol" || s == "g") { *c = Clef::Sol; return true; }
    if (s == "fa" || s == "f" || s == "fa4") { *c = Clef::Fa; return true; }
    if (s == "ut3" || s == "do3" || s == "ut" || s == "alto") { *c = Clef::Ut3; return true; }
    if (s == "ut4" || s == "do4" || s == "tenor" || s == "tenor4") { *c = Clef::Ut4; return true; }
    return false;
}

// ---------------------------------------------------------------- analyse
namespace detail {

struct State {
    const Options* opt;
    Doc* doc;
    Section* sec = nullptr;
    std::string_view text;
    double t = 0, cur = 1, barStart = 0, bb = 4;
    int barNo = 0;
    int prevDia = 34;
    int keyAcc[7] = {};
    std::map<int, int> carry;     // altérations de la mesure (degré absolu → altération)
    int vel = 92;
    bool tiePending = false;
    size_t repStartEv = std::string::npos;
    double repStartT = 0;
    double ratio = 1;             // nolet en cours
    int tupletN = 0;
    void issue(size_t pos, size_t len, std::string msg, bool warn = false) { doc->issues.push_back({pos, std::max<size_t>(1, len), std::move(msg), warn}); }
};

inline bool isWordByte(char c) { unsigned char u = (unsigned char)c; return std::isalpha(u) || u >= 0x80 || c == '-'; }

// Lit « (…) » à partir de i (qui pointe sur '(') ; renvoie la durée, pose pending si pas de ')'.
inline double readParen(State& S, size_t& i, bool* pending, size_t* contentEnd) {
    std::string_view s = S.text;
    size_t j = i + 1;
    while (j < s.size() && s[j] != ')' && s[j] != '\n' && s[j] != '(') ++j;
    bool closed = j < s.size() && s[j] == ')';
    std::string_view content = s.substr(i + 1, j - i - 1);
    *contentEnd = j;
    double d = parseDur(content);
    if (!closed) {
        *pending = true;
        std::string comp = completeDur(content);
        if (d <= 0) {
            std::string guess = std::string(content) + comp;
            d = parseDur(guess);
        }
        S.doc->completion = {j, comp + ")", trim(std::string(content) + comp)};
        if (d <= 0) d = S.cur;
        i = j;
        return d;
    }
    if (d <= 0) {
        S.issue(i, j - i + 1, "Rythme inconnu : « " + std::string(content) + " » (ex. : noire, croche pointée, double croche, 4, 8.)");
        d = S.cur;
    }
    i = j + 1;
    return d;
}

inline void closeBar(State& S, size_t pos, bool final) {
    double len = S.t - S.barStart;
    if (len > 1e-9 || !final) {
        bool first = S.sec->bars.empty() && S.barStart < 1e-9;
        if (std::fabs(len - S.bb) > 1e-6) {
            if (first && len < S.bb) S.sec->anacrusis = len;
            else if (!final) {
                double unit = 4.0 / S.opt->tsDen;
                char msg[160];
                std::snprintf(msg, sizeof msg, "Mesure %d : %s temps au lieu de %s", S.barNo + (S.sec->anacrusis > 0 ? 0 : 1), fmtBeats(len / unit).c_str(),
                              fmtBeats(S.bb / unit).c_str());
                S.issue(pos, 1, msg, true);   // remarque : la musique reste jouable
                S.sec->badBars.push_back(S.t);
            }
        }
    }
    if (!final) {
        S.sec->bars.push_back(S.t);
        ++S.barNo;
    }
    S.barStart = S.t;
    S.carry.clear();
}

inline void addEvent(State& S, Event e, size_t src0, size_t src1, double written) {
    e.src0 = src0;
    e.src1 = src1;
    e.t = S.t;
    e.d = written * S.ratio;
    if (e.play <= 0 || e.play > e.d) e.play = e.d;
    e.tuplet = S.tupletN;
    // liaison avec l'événement précédent de même hauteur : fusion
    if (S.tiePending && !S.sec->evs.empty()) {
        Event& p = S.sec->evs.back();
        if (!e.rest() && p.m == e.m && std::fabs(p.t + p.d - S.t) < 1e-9) {
            p.tieNext = true;
            Event cont = e;   // gardée pour l'affichage (note liée), sans son propre départ
            S.sec->evs.push_back(cont);
            S.sec->evs.back().vel = -1;   // -1 : continuation (pas d'attaque)
            S.t += e.d;
            S.tiePending = false;
            return;
        }
        S.issue(src0, src1 - src0, "Liaison entre deux hauteurs différentes (ou séparées) : ignorée", true);
    }
    S.tiePending = false;
    S.sec->evs.push_back(e);
    S.t += e.d;
}

// Lit une hauteur (nom + altérations + octave + ' ,) à partir de i ; -1 si ce n'est pas une note.
inline int readPitch(State& S, size_t& i, int* shownAcc, size_t* errLen) {
    std::string_view s = S.text;
    size_t n = 0;
    int deg = noteName(s.substr(i), &n);
    if (deg < 0) return -1;
    size_t j = i + n;
    int acc = 0;
    bool explicitAcc = false;
    for (;;) {
        if (j < s.size() && s[j] == '#') { ++acc; ++j; explicitAcc = true; }
        else if (j < s.size() && s[j] == 'b') { --acc; ++j; explicitAcc = true; }
        else if (j < s.size() && s[j] == '=') { ++j; explicitAcc = true; }
        else if (s.compare(j, 3, "\xe2\x99\xaf") == 0) { ++acc; j += 3; explicitAcc = true; }
        else if (s.compare(j, 3, "\xe2\x99\xad") == 0) { --acc; j += 3; explicitAcc = true; }
        else if (s.compare(j, 3, "\xe2\x99\xae") == 0) { j += 3; explicitAcc = true; }
        else break;
    }
    int dia;
    if (j < s.size() && s[j] >= '0' && s[j] <= '9') {
        int oct = s[j] - '0';
        ++j;
        dia = 7 * oct + deg;
    } else {
        // la plus proche de la précédente, à une quarte près
        int base = S.prevDia - floorDiv(S.prevDia, 7) * 7;
        int o = floorDiv(S.prevDia, 7);
        dia = 7 * o + deg;
        if (dia - S.prevDia > 3) dia -= 7;
        if (S.prevDia - dia > 3) dia += 7;
        (void)base;
    }
    while (j < s.size() && (s[j] == '\'' || s[j] == ',')) { dia += s[j] == '\'' ? 7 : -7; ++j; }
    if (j < s.size() && isWordByte(s[j]) && s[j] != '-') { *errLen = j - i + 1; return -2; }
    if (explicitAcc) S.carry[dia] = acc;
    else {
        auto it = S.carry.find(dia);
        acc = it != S.carry.end() ? it->second : S.keyAcc[deg];
    }
    *shownAcc = explicitAcc ? acc : 9;
    S.prevDia = dia;
    i = j;
    return std::clamp(midiOf(dia, acc), 0, 127);
}

inline void readSuffix(State& S, size_t& i, Event& e) {
    std::string_view s = S.text;
    while (i < s.size()) {
        if (s[i] == '>') { e.vel = std::min(127, e.vel + 20); ++i; }
        else if (s[i] == '!') { e.play = -0.5; ++i; }
        else break;
    }
}

}  // namespace detail

inline Doc parse(std::string_view text, const Options& opt) {
    using namespace detail;
    Doc doc;
    Options o = opt;
    State S;
    S.opt = &o;
    S.doc = &doc;
    S.text = text;
    size_t i = 0;
    // en-tête
    {
        size_t p = 0;
        while (p < text.size() && (text[p] == ' ' || text[p] == '\n' || text[p] == '\r' || text[p] == '\t')) ++p;
        if (text.compare(p, 3, "---") == 0) {
            size_t ls = text.find('\n', p);
            size_t q = ls == std::string::npos ? text.size() : ls + 1;
            bool closed = false;
            while (q < text.size()) {
                size_t le = text.find('\n', q);
                if (le == std::string::npos) le = text.size();
                std::string line = trim(text.substr(q, le - q));
                if (line == "---") { closed = true; q = le + 1; break; }
                size_t c = line.find(':');
                if (!line.empty() && c != std::string::npos) {
                    std::string k = fold(trim(line.substr(0, c))), v = trim(line.substr(c + 1));
                    if (k == "titre" || k == "title") doc.h.title = v;
                    else if (k == "tempo") {
                        doc.h.tempo = std::atof(v.c_str());
                        if (doc.h.tempo < 20 || doc.h.tempo > 400) { S.issue(q, line.size(), "Tempo entre 20 et 400"); doc.h.tempo = 0; }
                    } else if (k == "mesure" || k == "chiffrage") {
                        int a = 0, b = 0;
                        std::string fv = fold(v);
                        if (fv == "c") { a = 4; b = 4; }
                        else if (fv == "c|" || fv == "c barre") { a = 2; b = 2; }
                        else if (std::sscanf(v.c_str(), "%d/%d", &a, &b) != 2 || a < 1 || a > 16 || !(b == 2 || b == 4 || b == 8 || b == 16)) {
                            S.issue(q, line.size(), "Mesure : écrivez par exemple 3/4, 6/8 ou C");
                            a = b = 0;
                        }
                        doc.h.tsNum = a;
                        doc.h.tsDen = b;
                    } else if (k == "tonalite" || k == "ton" || k == "armure") {
                        int r = 0;
                        bool mi = false;
                        if (parseKey(v, &r, &mi)) { doc.h.keyRoot = r; doc.h.minor = mi; }
                        else S.issue(q, line.size(), "Tonalité : écrivez par exemple « sol majeur », « ré mineur », « sib »");
                    } else if (k == "cle") {
                        Clef c;
                        if (parseClef(v, &c)) { doc.h.hasClef = true; doc.h.clef = c; }
                        else S.issue(q, line.size(), "Clé : sol, fa, ut3 ou ut4");
                    } else S.issue(q, line.size(), "Champ d'en-tête inconnu : « " + trim(line.substr(0, c)) + " »", true);
                }
                q = le + 1;
            }
            if (!closed) S.issue(p, 3, "En-tête non fermé : ajoutez une ligne « --- »", true);
            i = std::min(q, text.size());
        }
    }
    if (doc.h.tsNum) { o.tsNum = doc.h.tsNum; o.tsDen = doc.h.tsDen; }
    if (doc.h.keyRoot >= 0) { o.keyRoot = doc.h.keyRoot; o.minor = doc.h.minor; }
    if (doc.h.hasClef) o.clef = doc.h.clef;
    S.bb = o.tsNum * 4.0 / o.tsDen;
    keyAccs(keyFifths(o.keyRoot, o.minor), S.keyAcc);

    auto newSection = [&](std::string name, std::string inst, bool hasClef, Clef c, size_t at) {
        if (S.sec) closeBar(S, at, true), S.sec->end = S.t;
        doc.secs.push_back({});
        S.sec = &doc.secs.back();
        S.sec->name = std::move(name);
        S.sec->inst = std::move(inst);
        S.sec->hasClef = hasClef;
        S.sec->clef = hasClef ? c : o.clef;
        S.sec->src0 = at;
        S.t = 0; S.barStart = 0; S.barNo = 0; S.cur = 1; S.vel = 92; S.tiePending = false;
        S.prevDia = clefMiddle(S.sec->clef);
        S.carry.clear();
        S.repStartEv = std::string::npos;
    };

    std::string_view s = text;
    bool lineStart = true;
    while (i < s.size()) {
        char c = s[i];
        if (c == '\n') { lineStart = true; ++i; continue; }
        if (c == ' ' || c == '\t' || c == '\r') { ++i; continue; }
        if (lineStart && c == '#') {
            size_t le = s.find('\n', i);
            if (le == std::string::npos) le = s.size();
            if (s.compare(i, 3, "## ") == 0 || (s.compare(i, 2, "##") == 0 && i + 2 < s.size() && s[i + 2] != '#')) {
                std::string line = trim(s.substr(i + 2, le - i - 2));
                std::string name = line, inst;
                bool hc = false;
                Clef cl = o.clef;
                size_t lp = line.find('(');
                if (lp != std::string::npos) {
                    size_t rp = line.find(')', lp);
                    std::string in = line.substr(lp + 1, rp == std::string::npos ? std::string::npos : rp - lp - 1);
                    name = trim(line.substr(0, lp));
                    size_t a = 0;
                    while (a <= in.size()) {
                        size_t b = in.find(',', a);
                        if (b == std::string::npos) b = in.size();
                        std::string item = trim(in.substr(a, b - a));
                        Clef cc;
                        if (!item.empty()) {
                            if (fold(item).rfind("cle", 0) == 0) {
                                if (parseClef(item, &cc)) { hc = true; cl = cc; }
                                else S.issue(i, le - i, "Clé inconnue : « " + item + " » (sol, fa, ut3, ut4)");
                            } else inst = item;
                        }
                        a = b + 1;
                    }
                }
                newSection(name, inst, hc, cl, i);
            }
            i = le;
            continue;
        }
        lineStart = false;
        if (!S.sec) newSection("", "", false, o.clef, i);
        size_t st = i;
        // barres et reprises
        if (c == '|') {
            if (i + 1 < s.size() && s[i + 1] == ':') {
                if (S.t - S.barStart > 1e-9) closeBar(S, i, false);
                S.repStartEv = S.sec->evs.size();
                S.repStartT = S.t;
                i += 2;
                continue;
            }
            closeBar(S, i, false);
            i += (i + 1 < s.size() && (s[i + 1] == '|' || s[i + 1] == ']')) ? 2 : 1;
            continue;
        }
        if (c == ':' && i + 1 < s.size() && s[i + 1] == '|') {
            closeBar(S, i, false);
            size_t from = S.repStartEv == std::string::npos ? 0 : S.repStartEv;
            double t0 = S.repStartEv == std::string::npos ? 0 : S.repStartT;
            double span = S.t - t0;
            size_t n = S.sec->evs.size();
            for (size_t k = from; k < n; ++k) { Event e = S.sec->evs[k]; e.t += span; e.copy = true; S.sec->evs.push_back(e); }
            for (double b : std::vector<double>(S.sec->bars)) if (b > t0 + 1e-9 && b <= S.t + 1e-9) S.sec->bars.push_back(b + span);
            S.t += span;
            S.barStart = S.t;
            S.repStartEv = std::string::npos;
            i += 2;
            continue;
        }
        if (c == '~') {
            if (S.sec->evs.empty() || S.sec->evs.back().rest()) S.issue(i, 1, "Liaison sans note avant");
            else S.tiePending = true;
            ++i;
            continue;
        }
        if (c == '@') {
            size_t j = i + 1;
            while (j < s.size() && std::isalpha((unsigned char)s[j])) ++j;
            std::string d = std::string(s.substr(i + 1, j - i - 1));
            static const std::map<std::string, int> dyn = {{"ppp", 28}, {"pp", 40}, {"p", 60}, {"mp", 76}, {"mf", 92}, {"f", 106}, {"ff", 118}, {"fff", 127}};
            auto it = dyn.find(d);
            if (it != dyn.end()) S.vel = it->second;
            else S.issue(i, j - i, "Nuance inconnue : @" + d + " (@pp @p @mp @mf @f @ff)");
            i = j;
            continue;
        }
        if (c == '[') {   // accord
            size_t j = i + 1;
            Event e;
            e.vel = S.vel;
            int firstDia = -1000;
            bool bad = false;
            while (j < s.size() && s[j] != ']' && s[j] != '\n') {
                if (s[j] == ' ' || s[j] == ',') { if (s[j] == ',' && j > 0 && s[j - 1] != ' ') {} ++j; continue; }
                int sa = 9;
                size_t el = 0, k0 = j;
                int m = readPitch(S, j, &sa, &el);
                if (m < 0) {
                    size_t e2 = k0;
                    while (e2 < s.size() && s[e2] != ' ' && s[e2] != ']' && s[e2] != '\n') ++e2;
                    S.issue(k0, e2 - k0, "Note inconnue dans l'accord : « " + std::string(s.substr(k0, e2 - k0)) + " »");
                    j = e2;
                    bad = true;
                    continue;
                }
                if (firstDia == -1000) firstDia = S.prevDia;
                e.m.push_back(m);
                e.acc.push_back(sa);
                e.dia.push_back(S.prevDia);
            }
            bool closed = j < s.size() && s[j] == ']';
            if (!closed) { S.issue(i, j - i, "Accord non fermé : ajoutez « ] »", true); e.pending = true; }
            else ++j;
            if (firstDia != -1000) S.prevDia = firstDia;
            double d = S.cur;
            bool pend = false;
            size_t ce = 0;
            if (j < s.size() && s[j] == '(') { d = readParen(S, j, &pend, &ce); if (!pend) S.cur = d; }
            readSuffix(S, j, e);
            e.pending = e.pending || pend;
            if (e.play == -0.5) e.play = d * S.ratio * 0.5;
            if (!e.m.empty() && !bad) {
                // tri des hauteurs (et de leurs altérations)
                std::vector<std::array<int, 3>> z;
                for (size_t k = 0; k < e.m.size(); ++k) z.push_back({e.m[k], e.acc[k], e.dia[k]});
                std::sort(z.begin(), z.end());
                e.m.clear(); e.acc.clear(); e.dia.clear();
                for (auto& x : z) { e.m.push_back(x[0]); e.acc.push_back(x[1]); e.dia.push_back(x[2]); }
                addEvent(S, e, st, j, d);
            }
            i = j;
            continue;
        }
        if (c == '{' || isWordByte(c)) {
            // mot
            size_t j = i;
            int tup = 0;
            double groupDur = 0;
            std::string w;
            if (c != '{') {
                while (j < s.size() && isWordByte(s[j])) ++j;
                w = fold(s.substr(i, j - i));
            }
            if (c == '{' || w == "triolet" || w == "quintolet" || w == "sextolet" || w == "duolet") {
                tup = w == "triolet" ? 3 : w == "quintolet" ? 5 : w == "sextolet" ? 6 : w == "duolet" ? 2 : 0;
                bool pend = false;
                size_t ce = 0;
                if (tup && j < s.size() && s[j] == '(') groupDur = readParen(S, j, &pend, &ce);
                if (j >= s.size() || s[j] != '{') {
                    S.issue(i, j - i, "« " + std::string(s.substr(i, j - i)) + " » doit être suivi de { … } (ex. : triolet{do ré mi}(croche))");
                    i = j;
                    continue;
                }
                size_t close = s.find('}', j);
                size_t nextOpen = s.find('{', j + 1);
                if (close == std::string::npos || (nextOpen != std::string::npos && nextOpen < close)) {
                    S.issue(j, 1, "Groupe non fermé : ajoutez « } »", close == std::string::npos);
                    close = close == std::string::npos ? s.size() : close;
                }
                // durée écrite après l'accolade : (croche) ; répétitions : x2
                size_t after = close + 1;
                int times = 1;
                if (after < s.size() && s[after] == '(' && tup && groupDur == 0) {
                    size_t a2 = after;
                    bool p2 = false;
                    groupDur = readParen(S, a2, &p2, &ce);
                    after = a2;
                }
                if (!tup && after < s.size() && (s[after] == 'x' || s[after] == '*')) {
                    size_t a2 = after + 1;
                    times = 0;
                    while (a2 < s.size() && s[a2] >= '0' && s[a2] <= '9') times = times * 10 + (s[a2++] - '0');
                    if (times < 1 || times > 64) { S.issue(after, a2 - after, "Répétition : x2 à x64"); times = 1; }
                    after = a2;
                }
                double saveRatio = S.ratio, saveCur = S.cur;
                int saveTup = S.tupletN;
                if (tup) {
                    S.ratio = tup == 3 ? 2.0 / 3 : tup == 5 ? 4.0 / 5 : tup == 6 ? 4.0 / 6 : 3.0 / 2;
                    S.tupletN = tup;
                    if (groupDur > 0) S.cur = groupDur;
                }
                size_t evFrom = S.sec->evs.size();
                double t0 = S.t;
                // analyse récursive du contenu (même état)
                {
                    std::string_view inner = s.substr(0, close);
                    std::string_view keep = S.text;
                    S.text = inner;
                    size_t k = j + 1;
                    // réutilise la boucle principale via une petite lambda récursive
                    Doc sub;
                    (void)sub;
                    while (k < inner.size()) {
                        char cc = inner[k];
                        if (cc == ' ' || cc == '\n' || cc == '\t' || cc == '\r') { ++k; continue; }
                        size_t st2 = k;
                        if (cc == '[' || cc == '-' || isWordByte(cc) || cc == '~' || cc == '@') {
                            // notes, silences, accords dans le groupe : même grammaire que dehors
                            if (cc == '~') { if (!S.sec->evs.empty()) S.tiePending = true; ++k; continue; }
                            if (cc == '@') { size_t q = k + 1; while (q < inner.size() && std::isalpha((unsigned char)inner[q])) ++q; k = q; continue; }
                            Event e;
                            e.vel = S.vel;
                            double d = S.cur;
                            bool pend = false;
                            size_t ce2 = 0;
                            if (cc == '[') {
                                size_t q = k + 1;
                                int fd = -1000;
                                while (q < inner.size() && inner[q] != ']') {
                                    if (inner[q] == ' ') { ++q; continue; }
                                    int sa = 9; size_t el = 0, q0 = q;
                                    int m = readPitch(S, q, &sa, &el);
                                    if (m < 0) { while (q < inner.size() && inner[q] != ' ' && inner[q] != ']') ++q; S.issue(q0, q - q0, "Note inconnue dans l'accord"); continue; }
                                    if (fd == -1000) fd = S.prevDia;
                                    e.m.push_back(m); e.acc.push_back(sa); e.dia.push_back(S.prevDia);
                                }
                                if (fd != -1000) S.prevDia = fd;
                                k = q < inner.size() ? q + 1 : q;
                            } else if (cc == '-') {
                                ++k;
                            } else {
                                size_t q = k;
                                while (q < inner.size() && isWordByte(inner[q])) ++q;
                                std::string ww = fold(inner.substr(k, q - k));
                                if (ww == "silence") k = q;
                                else {
                                    int sa = 9; size_t el = 0;
                                    int m = readPitch(S, k, &sa, &el);
                                    if (m < 0) { S.issue(st2, std::max<size_t>(1, q - st2), "Note inconnue : « " + std::string(inner.substr(st2, q - st2)) + " »"); k = q; continue; }
                                    e.m.push_back(m); e.acc.push_back(sa); e.dia.push_back(S.prevDia);
                                }
                            }
                            if (k < inner.size() && inner[k] == '(') { d = readParen(S, k, &pend, &ce2); if (!pend) S.cur = d; }
                            readSuffix(S, k, e);
                            e.pending = pend;
                            if (e.play == -0.5) e.play = d * S.ratio * 0.5;
                            addEvent(S, e, st2, k, d);
                            continue;
                        }
                        size_t q = k;
                        while (q < inner.size() && inner[q] != ' ' && inner[q] != '\n') ++q;
                        S.issue(k, q - k, "Interdit dans un groupe : « " + std::string(inner.substr(k, q - k)) + " »");
                        k = q;
                    }
                    S.text = keep;
                }
                S.ratio = saveRatio;
                S.tupletN = saveTup;
                if (tup) S.cur = groupDur > 0 ? groupDur : saveCur;
                if (times > 1) {
                    size_t n = S.sec->evs.size();
                    double span = S.t - t0;
                    for (int r = 1; r < times; ++r)
                        for (size_t k = evFrom; k < n; ++k) { Event e = S.sec->evs[k]; e.t += span * r; e.copy = true; S.sec->evs.push_back(e); }
                    S.t += span * (times - 1);
                }
                i = std::max(after, close < s.size() ? close + 1 : close);
                continue;
            }
            // silences nommés
            static const std::map<std::string, double> rests = {{"soupir", 1}, {"demi-soupir", 0.5}, {"quart-de-soupir", 0.25},
                                                                {"huitieme-de-soupir", 0.125}, {"seizieme-de-soupir", 0.0625}, {"demi-pause", 2}};
            if (w == "pause" || rests.count(w)) {
                double d = w == "pause" ? S.bb : rests.at(w);
                size_t k = j;
                int dots = 0;
                while (k < s.size() && s[k] == '.') { ++dots; ++k; }
                double add = d;
                for (int q = 0; q < dots; ++q) { add /= 2; d += add; }
                Event e;
                addEvent(S, e, st, k, d / S.ratio * S.ratio);
                i = k;
                continue;
            }
            if (w == "silence" || c == '-') {
                size_t k = c == '-' && w.empty() ? i + 1 : j;
                if (c == '-' && !w.empty()) k = i + 1;
                double d = S.cur;
                bool pend = false;
                size_t ce = 0;
                if (k < s.size() && s[k] == '(') { d = readParen(S, k, &pend, &ce); if (!pend) S.cur = d; }
                Event e;
                e.pending = pend;
                addEvent(S, e, st, k, d);
                i = k;
                continue;
            }
            // note
            size_t k = i;
            int sa = 9;
            size_t el = 0;
            int m = readPitch(S, k, &sa, &el);
            if (m < 0) {
                size_t e2 = i;
                while (e2 < s.size() && s[e2] != ' ' && s[e2] != '\n' && s[e2] != '|' && s[e2] != '(') ++e2;
                size_t p2 = e2;
                if (p2 < s.size() && s[p2] == '(') { while (p2 < s.size() && s[p2] != ')' && s[p2] != '\n') ++p2; if (p2 < s.size() && s[p2] == ')') ++p2; }
                S.issue(i, e2 - i, "Note inconnue : « " + std::string(s.substr(i, e2 - i)) + " » (do ré mi fa sol la si, # b =, octave 4, ' ,)");
                i = std::max(p2, i + 1);
                continue;
            }
            Event e;
            e.vel = S.vel;
            e.m.push_back(m);
            e.acc.push_back(sa);
            e.dia.push_back(S.prevDia);
            double d = S.cur;
            bool pend = false;
            size_t ce = 0;
            if (k < s.size() && s[k] == '(') { d = readParen(S, k, &pend, &ce); if (!pend) S.cur = d; }
            readSuffix(S, k, e);
            e.pending = pend;
            if (e.play == -0.5) e.play = d * S.ratio * 0.5;
            addEvent(S, e, st, k, d);
            i = k;
            continue;
        }
        // inconnu
        size_t j = i;
        while (j < s.size() && s[j] != ' ' && s[j] != '\n') ++j;
        S.issue(i, j - i, "Signe inconnu : « " + std::string(s.substr(i, j - i)) + " »");
        i = std::max(j, i + 1);
    }
    if (S.sec) { closeBar(S, s.size(), true); S.sec->end = S.t; }
    // complétion : seulement si le curseur est dans la parenthèse ouverte
    if (opt.cursor != std::string::npos && doc.completion.pos != opt.cursor) doc.completion = {};
    for (auto& sec : doc.secs)
        for (auto& e : sec.evs)
            if (e.vel < 0) e.vel = 0;   // continuation de liaison (vélocité 0 = pas d'attaque)
    return doc;
}

// Notes jouées d'une section (les liaisons fusionnées).
struct PlayNote { double t, d; int m, v; };
inline std::vector<PlayNote> notesOf(const Section& s) {
    std::vector<PlayNote> out;
    for (size_t i = 0; i < s.evs.size(); ++i) {
        const Event& e = s.evs[i];
        if (e.rest() || e.vel == 0) continue;
        double d = e.play;
        size_t k = i;
        while (s.evs[k].tieNext && k + 1 < s.evs.size() && s.evs[k + 1].vel == 0) { ++k; d = s.evs[k].t + s.evs[k].play - e.t; }
        for (int m : e.m) out.push_back({e.t, d, m, e.vel});
    }
    return out;
}

// ---------------------------------------------------------------- écriture (notes → texte)
struct WriteOptions {
    int tsNum = 4, tsDen = 4, keyRoot = 0;
    bool minor = false;
    Clef clef = Clef::Sol;
    bool longNames = true;      // (noire) plutôt que (4)
    int barsPerLine = 4;
};

namespace detail {
struct Atom { int u = 0; std::vector<int> m; bool tie = false; bool trip = false; };
inline const char* degName(int d) { static const char* n[7] = {"do", "ré", "mi", "fa", "sol", "la", "si"}; return n[d]; }
}  // namespace detail

inline std::string write(std::vector<PlayNote> notes, double len, const WriteOptions& w) {
    using namespace detail;
    // grille : 1/24 de noire (doubles croches de triolet et triples croches)
    const int U = 24;
    auto q = [&](double x) {
        double a = std::round(x * 8) / 8, b = std::round(x * 12) / 12;   // grille binaire ou ternaire la plus proche
        double r = std::fabs(a - x) <= std::fabs(b - x) + 1e-9 ? a : b;
        return int(std::lround(r * U));
    };
    struct On { int t, e; std::vector<int> m; };
    std::map<int, On> on;
    for (auto& n : notes) {
        int t = q(n.t), e = std::max(t + 3, q(n.t + n.d));
        auto& o = on[t];
        o.t = t;
        o.e = std::max(o.e, e);
        o.m.push_back(n.m);
    }
    int barU = int(std::lround(w.tsNum * 4.0 / w.tsDen * U));
    int endU = std::max(q(len), 0);
    for (auto& [t, o] : on) endU = std::max(endU, o.e);
    endU = int(std::ceil(double(endU) / barU)) * barU;
    // segments (notes / silences), coupés aux barres
    struct Seg { int t, u; std::vector<int> m; };
    std::vector<Seg> segs;
    int t = 0;
    for (auto it = on.begin(); it != on.end(); ++it) {
        auto nx = std::next(it);
        int e = std::min(it->second.e, nx == on.end() ? endU : nx->first);
        if (it->first > t) segs.push_back({t, it->first - t, {}});
        auto m = it->second.m;
        std::sort(m.begin(), m.end());
        m.erase(std::unique(m.begin(), m.end()), m.end());
        segs.push_back({it->first, e - it->first, m});
        t = e;
    }
    if (endU > t) segs.push_back({t, endU - t, {}});
    // atomes représentables, liés
    std::vector<Atom> atoms;
    std::vector<int> barAt;   // indice d'atome qui commence chaque mesure
    static const int plain[] = {96, 72, 48, 36, 24, 18, 12, 9, 6, 3};   // ronde … triple croche, pointées comprises
    static const int trip[] = {32, 16, 8, 4};                           // blanche … double croche de triolet
    for (auto& sg : segs) {
        int p = sg.t, rem = sg.u;
        while (rem > 0) {
            int toBar = barU - p % barU;
            int piece = std::min(rem, toBar);
            // décomposition : binaire si possible, sinon une part ternaire minimale
            int b = 0;
            while (b < 3 && (piece - 4 * b) % 3 != 0) ++b;
            if ((piece - 4 * b) % 3 != 0 || piece - 4 * b < 0) b = 0;
            int pl = piece - 4 * b, tr = 4 * b;
            std::vector<std::pair<int, bool>> parts;
            // alignement : valeurs prises de la plus grande à la plus petite
            for (int v : plain) while (pl >= v) { parts.push_back({v, false}); pl -= v; }
            for (int v : trip) while (tr >= v) { parts.push_back({v, true}); tr -= v; }
            if (pl > 0) parts.push_back({pl, false});
            for (size_t k = 0; k < parts.size(); ++k) {
                if (p % barU == 0 && (barAt.empty() || barAt.back() != int(atoms.size()))) barAt.push_back(int(atoms.size()));
                Atom a;
                a.u = parts[k].first;
                a.trip = parts[k].second;
                a.m = sg.m;
                a.tie = !sg.m.empty() && (k + 1 < parts.size() || rem - piece > 0);
                atoms.push_back(a);
                p += a.u;
            }
            rem -= piece;
        }
    }
    // texte
    std::string out;
    int keyAcc[7];
    keyAccs(keyFifths(w.keyRoot, w.minor), keyAcc);
    int fifths = keyFifths(w.keyRoot, w.minor);
    std::map<int, int> carry;
    int prevDia = clefMiddle(w.clef);
    bool first = true;
    double cur = -1;   // la première durée est toujours écrite
    int barIdx = 0, posU = 0;
    auto spell = [&](int m, int* dia, int* acc) {
        int pc = ((m % 12) + 12) % 12, oct = floorDiv(m, 12) - 1;
        static const int shD[12] = {0, 0, 1, 1, 2, 3, 3, 4, 4, 5, 5, 6}, shA[12] = {0, 1, 0, 1, 0, 0, 1, 0, 1, 0, 1, 0};
        static const int flD[12] = {0, 1, 1, 2, 2, 3, 4, 4, 5, 5, 6, 6}, flA[12] = {0, -1, 0, -1, 0, 0, -1, 0, -1, 0, -1, 0};
        int d = fifths < 0 ? flD[pc] : shD[pc], a = fifths < 0 ? flA[pc] : shA[pc];
        // la note de l'armure d'abord (ex. : mi♯ en fa♯ majeur reste fa ; si♭ en fa majeur)
        for (int k = 0; k < 7; ++k)
            if (keyAcc[k] != 0 && ((kPcs[k] + keyAcc[k]) % 12 + 12) % 12 == pc && a != keyAcc[k] && std::abs(kPcs[k] - pc) <= 2) { d = k; a = keyAcc[k]; }
        int o2 = oct;
        if (kPcs[d] + a < 0) o2 += 1;
        if (kPcs[d] + a > 11) o2 -= 1;
        *dia = 7 * o2 + d;
        *acc = a;
    };
    auto pitchText = [&](int m) {
        int dia, acc;
        spell(m, &dia, &acc);
        int deg = dia - floorDiv(dia, 7) * 7;
        std::string s = degName(deg);
        auto it = carry.find(dia);
        int expect = it != carry.end() ? it->second : keyAcc[deg];
        if (acc != expect) {
            s += acc == 0 ? "=" : acc > 0 ? std::string(size_t(acc), '#') : std::string(size_t(-acc), 'b');
            carry[dia] = acc;
        }
        if (first) { s += std::to_string(floorDiv(dia, 7)); first = false; }
        else {
            int o = floorDiv(prevDia, 7), near = 7 * o + deg;
            if (near - prevDia > 3) near -= 7;
            if (prevDia - near > 3) near += 7;
            int diff = (dia - near) / 7;
            if (diff > 0) s.append(size_t(diff), '\'');
            if (diff < 0) s.append(size_t(-diff), ',');
        }
        prevDia = dia;
        return s;
    };
    auto restName = [&](double b) -> std::string {
        if (std::fabs(b - barU / double(U)) < 1e-9 && posU % barU == 0) return "pause";
        if (std::fabs(b - 2) < 1e-9) return "demi-pause";
        if (std::fabs(b - 1) < 1e-9) return "soupir";
        if (std::fabs(b - 0.5) < 1e-9) return "demi-soupir";
        if (std::fabs(b - 0.25) < 1e-9) return "quart-de-soupir";
        if (std::fabs(b - 0.125) < 1e-9) return "huitième-de-soupir";
        return "";
    };
    size_t bi = 0;
    bool inTrip = false;
    int tripSum = 0;
    double tripCur = 0, tripGroup = 0;
    for (size_t k = 0; k < atoms.size(); ++k) {
        const Atom& a = atoms[k];
        if (bi < barAt.size() && barAt[bi] == int(k)) {
            if (k > 0) {
                if (inTrip) { out += "}"; inTrip = false; cur = tripGroup; }
                out += " |";
                ++barIdx;
                out += barIdx % std::max(1, w.barsPerLine) == 0 ? "\n" : " ";
                carry.clear();
            }
            ++bi;
        }
        if (a.trip && !inTrip) {
            double gv = a.u * 1.5 / U;
            out += (out.empty() || out.back() == '\n' || out.back() == ' ') ? "" : " ";
            out += "triolet(" + durText(gv, w.longNames) + "){";
            inTrip = true;
            tripSum = 0;
            tripCur = gv;
            tripGroup = gv;
        } else if (!a.trip && inTrip) {
            out += "} ";
            inTrip = false;
            cur = tripGroup;
        } else if (!out.empty() && out.back() != '\n' && out.back() != ' ' && out.back() != '{') out += ' ';
        double written = inTrip ? a.u * 1.5 / U : double(a.u) / U;
        double& c = inTrip ? tripCur : cur;
        std::string dt = durText(written, w.longNames);
        if (a.m.empty()) {
            std::string rn = inTrip ? "" : restName(written);
            if (!rn.empty()) out += rn;
            else { out += "-"; if (std::fabs(written - c) > 1e-9) { out += "(" + dt + ")"; c = written; } }
        } else {
            if (a.m.size() == 1) out += pitchText(a.m[0]);
            else {
                out += "[";
                int fd = 0;
                for (size_t j = 0; j < a.m.size(); ++j) {
                    if (j) out += ' ';
                    out += pitchText(a.m[j]);
                    if (j == 0) fd = prevDia;
                }
                out += "]";
                prevDia = fd;
            }
            if (std::fabs(written - c) > 1e-9) { out += "(" + dt + ")"; c = written; }
            if (a.tie) out += "~";
        }
        posU += a.u;
        if (inTrip) {
            tripSum += a.u;
            if (tripSum % 12 == 0 && (k + 1 >= atoms.size() || atoms[k + 1].trip)) { out += "}"; inTrip = false; cur = tripGroup; }
        }
    }
    if (inTrip) out += "}";
    out += " |\n";
    return out;
}

inline std::string header(const std::string& title, double tempo, int tsNum, int tsDen, int keyRoot, bool minor, Clef clef) {
    static const char* names[12] = {"do", "do#", "ré", "mib", "mi", "fa", "fa#", "sol", "lab", "la", "sib", "si"};
    std::string h = "---\n";
    if (!title.empty()) h += "titre: " + title + "\n";
    char b[64];
    std::snprintf(b, sizeof b, "tempo: %d\nmesure: %d/%d\n", int(std::lround(tempo)), tsNum, tsDen);
    h += b;
    h += std::string("tonalité: ") + names[((keyRoot % 12) + 12) % 12] + (minor ? " mineur" : " majeur") + "\n";
    h += std::string("clé: ") + clefName(clef) + "\n---\n";
    return h;
}

}  // namespace sq::smd

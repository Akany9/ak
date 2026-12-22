// Deux projets de démonstration originaux « dans l'esprit psychédélique de 1967 » : mellotron de flûtes, guitares
// jangle et Merseybeat avec slides, violoncelles, cuivres, clavecin, chœurs, changements de couleurs harmoniques
// (accords empruntés) et, pour l'hymne, une coda en fondu où des airs traditionnels du domaine public se superposent.
// Toutes les mélodies et grilles sont écrites pour Music Learning ; aucune n'est reprise d'une chanson existante.
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "catalog.hpp"
#include "project.hpp"

namespace sq {
void applyPatch(Track& t, const Patch& pt);

namespace {

int pitchClass(const char*& s) {
    static const int base[7] = {9, 11, 0, 2, 4, 5, 7};   // A B C D E F G
    int pc = base[(*s++ - 'A') % 7];
    if (*s == '#') { ++pc; ++s; }
    else if (*s == 'b') { --pc; ++s; }
    return (pc + 12) % 12;
}

// « C#5 » → 73
int noteNum(const char*& s) {
    int pc = pitchClass(s);
    int oct = int(std::strtol(s, const_cast<char**>(&s), 10));
    return 12 * (oct + 1) + pc;
}

struct Chord {
    int root = 0, bass = 0;          // classes de hauteur
    std::vector<int> iv;             // intervalles depuis la fondamentale
};

// « F#m7 », « Dmaj7 », « E7sus4 », « D/F# », « Am »
Chord chord(const std::string& name) {
    Chord c;
    const char* s = name.c_str();
    c.root = pitchClass(s);
    std::string q;
    while (*s && *s != '/') q += *s++;
    c.bass = c.root;
    if (*s == '/') { ++s; c.bass = pitchClass(s); }
    if (q == "m") c.iv = {0, 3, 7};
    else if (q == "m7") c.iv = {0, 3, 7, 10};
    else if (q == "7") c.iv = {0, 4, 7, 10};
    else if (q == "maj7") c.iv = {0, 4, 7, 11};
    else if (q == "sus4") c.iv = {0, 5, 7};
    else if (q == "7sus4") c.iv = {0, 5, 7, 10};
    else c.iv = {0, 4, 7};
    return c;
}

// Voicing serré au-dessus de lo (chaque note de l'accord une fois)
std::vector<int> voicing(const Chord& c, int lo) {
    std::vector<int> v;
    for (int i : c.iv) {
        int m = lo + ((c.root + i - lo) % 12 + 12) % 12;
        v.push_back(m);
    }
    std::sort(v.begin(), v.end());
    return v;
}
int bassNote(const Chord& c, int lo = 33) { return lo + ((c.bass - lo) % 12 + 12) % 12; }

struct Section {
    std::string name;
    std::vector<std::string> bars;   // un accord par mesure
    double s = 0;                    // début (noires)
};

struct Builder {
    Project P;
    Builder() { P.tracks.reserve(32); }   // les parties gardent des références vers leurs pistes
    double fadeFrom = 1e18, fadeTo = 1e18;   // fondu final (vélocités)

    Track& track(const char* name, const char* inst, const char* patchName, float vol, float pan, float rev, float soft = 0,
                 const char* realPatch = nullptr) {
        Track t;
        t.regions.reserve(32);
        t.id = newId('t');
        t.name = name;
        t.vol = vol;
        t.pan = pan;
        const Patch* found = nullptr;
        if (realPatch)
            for (auto& pt : catalog().patches)
                if (pt.name.find(realPatch) != std::string::npos) { found = &pt; break; }
        if (found) applyPatch(t, *found);
        else {
            Patch pt;
            pt.name = patchName;
            pt.inst = inst;
            pt.fx = {{"rev", rev}};
            applyPatch(t, pt);
        }
        if (found && rev > 0) t.extra["fx"]["rev"] = rev;
        if (soft > 0) t.extra["soft"] = soft;
        P.tracks.push_back(t);
        return P.tracks.back();
    }
    Region& region(Track& t, const Section& sec, double len = -1) {
        Region r;
        r.id = newId('r');
        r.name = sec.name;
        r.s = sec.s;
        r.len = r.ll = len > 0 ? len : double(sec.bars.size()) * 4;
        t.regions.push_back(r);
        return t.regions.back();
    }
    // nuance qui s'adoucit légèrement pendant le fondu (le fondu lui-même est une courbe de volume, voir finish)
    int fade(const Region& r, double t, int v) const {
        double b = r.s + t;
        if (b <= fadeFrom) return v;
        double k = std::clamp(1 - (b - fadeFrom) / (fadeTo - fadeFrom), 0.0, 1.0);
        return std::max(1, int(std::lround(v * (0.8 + 0.2 * k))));
    }
    // marqueurs de sections (montage : M, Maj+M pour sauter de l'un à l'autre)
    template <class Sec>
    void marks(const std::vector<Sec>& S) {
        nlohmann::json arr = nlohmann::json::array();
        int c = 0;
        for (auto& x : S) arr.push_back({{"t", x.s}, {"c", c++ % 6}, {"n", x.name}});
        P.extra["markers"] = arr;
    }
    // Fondu final façon fin de disque : keyframes de volume (Bézier) sur chaque piste, modifiables dans l'automation
    Project finish() {
        for (Track& t : P.tracks) {
            nlohmann::json keys = nlohmann::json::array();
            keys.push_back({{"b", fadeFrom}, {"v", t.vol}, {"mode", "bezier"}, {"ix", 0}, {"iy", 0}, {"ox", (fadeTo - fadeFrom) / 3}, {"oy", 0}});
            keys.push_back({{"b", fadeTo}, {"v", 0.0}, {"mode", "bezier"}, {"ix", -(fadeTo - fadeFrom) / 3}, {"iy", 0.12}, {"ox", 0}, {"oy", 0}});
            t.extra["auto"] = nlohmann::json::array({{{"target", "vol"}, {"on", true}, {"keys", keys}}});
        }
        return P;
    }
    void note(Region& r, double t, double d, int m, int v, float gl = 0, float gs = 0.5f, uint8_t gc = 0) {
        if (t >= r.len - 1e-6) return;
        Note n;
        n.t = t;
        n.d = std::min(d, r.len - t);
        n.m = std::clamp(m, 0, 127);
        n.v = std::clamp(fade(r, t, v), 1, 127);
        n.gl = gl;
        n.gs = gs;
        n.gc = gc;
        r.notes.push_back(n);
    }
    // Mélodie : « E4/1 A4/0.5 r/1 C4+E4+G4/2 E4/2~2 » ; « ! » accentue, « ~n » glisse de n demi-tons en fin de note
    double mel(Region& r, double t, const char* src, int vel, double transpose = 0) {
        const char* s = src;
        while (*s) {
            while (*s == ' ') ++s;
            if (!*s) break;
            std::vector<int> ms;
            bool rest = false;
            if (*s == 'r') { rest = true; ++s; }
            else
                for (;;) {
                    ms.push_back(noteNum(s) + int(transpose));
                    if (*s == '+') { ++s; continue; }
                    break;
                }
            double d = 1;
            if (*s == '/') { ++s; d = std::strtod(s, const_cast<char**>(&s)); }
            int v = vel;
            float gl = 0;
            while (*s == '!' || *s == '~') {
                if (*s == '!') { v = std::min(127, vel + 18); ++s; }
                else { ++s; gl = float(std::strtod(s, const_cast<char**>(&s))); }
            }
            if (!rest)
                for (int m : ms) note(r, t, d * 0.97, m, v, gl, 0.72f, gl != 0 ? 1 : 0);
            t += d;
        }
        return t;
    }
};

// ------------------------------------------------------------------ parties d'accompagnement
void bassLine(Builder& B, Region& r, const std::vector<std::string>& bars, int vel, bool walk) {
    for (size_t i = 0; i < bars.size(); ++i) {
        Chord c = chord(bars[i]);
        Chord nx = chord(bars[(i + 1) % bars.size()]);
        double t = double(i) * 4;
        int root = bassNote(c, 33), fifth = root + 7;
        if (fifth > 52) fifth -= 12;
        B.note(r, t, 1.4, root, vel + 8);
        B.note(r, t + 1.5, 0.5, root, vel - 12);
        B.note(r, t + 2, 1, fifth, vel);
        if (walk) {   // approche chromatique ou diatonique de la basse suivante
            int target = bassNote(nx, 33);
            int ap = target + (target > root ? -1 : 1);
            B.note(r, t + 3, 0.5, root + 12 <= 52 ? root + 12 : root, vel - 8);
            B.note(r, t + 3.5, 0.5, ap, vel - 4);
        } else B.note(r, t + 3, 1, root, vel - 6);
    }
}

void jangle(Builder& B, Region& r, const std::vector<std::string>& bars, int vel) {   // arpèges en croches
    static const int order[8] = {0, 1, 2, 3, 2, 1, 2, 3};
    for (size_t i = 0; i < bars.size(); ++i) {
        auto v = voicing(chord(bars[i]), 55);
        v.push_back(v[0] + 12);
        for (int k = 0; k < 8; ++k) B.note(r, double(i) * 4 + k * 0.5, 0.9, v[size_t(order[k]) % v.size()], vel - (k % 2 ? 10 : 0));
    }
}

// Rythmique Merseybeat : accords sur 2 et 4, coup étouffé sur le « et » ; slide d'accord (barré) vers la mesure suivante
void strum(Builder& B, Region& r, const std::vector<std::string>& bars, int vel, bool slides) {
    for (size_t i = 0; i < bars.size(); ++i) {
        Chord c = chord(bars[i]);
        auto v = voicing(c, 52);
        double t = double(i) * 4;
        int nxRoot = chord(bars[(i + 1) % bars.size()]).root;
        int iv = ((nxRoot - c.root) % 12 + 12) % 12;
        if (iv > 6) iv -= 12;
        for (double b : {1.0, 2.5, 3.0}) {
            bool last = b == 3.0;
            float gl = slides && last && std::abs(iv) <= 3 && iv != 0 ? float(iv) : 0;
            for (size_t k = 0; k < v.size(); ++k)
                B.note(r, t + b + 0.012 * double(k), b == 2.5 ? 0.25 : 0.9, v[k], b == 2.5 ? vel - 25 : vel, gl, 0.6f, gl != 0 ? 1 : 0);
        }
    }
}

void pads(Builder& B, Region& r, const std::vector<std::string>& bars, int lo, int vel, double len = 4) {
    for (size_t i = 0; i < bars.size(); ++i)
        for (int m : voicing(chord(bars[i]), lo)) B.note(r, double(i) * 4, len, m, vel);
}

void block(Builder& B, Region& r, const std::vector<std::string>& bars, int vel) {   // piano en noires (hymne)
    for (size_t i = 0; i < bars.size(); ++i) {
        auto v = voicing(chord(bars[i]), 60);
        int b = bassNote(chord(bars[i]), 45);
        for (int k = 0; k < 4; ++k) {
            if (k % 2 == 0) B.note(r, double(i) * 4 + k, 0.9, b, vel);
            for (int m : v) B.note(r, double(i) * 4 + k, 0.9, m, vel - (k % 2 ? 14 : 0));
        }
    }
}

void harpsi(Builder& B, Region& r, const std::vector<std::string>& bars, int vel) {   // clavecin en doubles croches brisées
    static const int order[8] = {0, 2, 1, 2, 0, 2, 1, 3};
    for (size_t i = 0; i < bars.size(); ++i) {
        auto v = voicing(chord(bars[i]), 62);
        v.push_back(v[0] + 12);
        for (int k = 0; k < 16; ++k) B.note(r, double(i) * 4 + k * 0.25, 0.3, v[size_t(order[k % 8]) % v.size()], vel - (k % 4 ? 12 : 0));
    }
}

void harpGliss(Builder& B, Region& r, double t, int from, int steps, int vel) {   // glissando de harpe (gamme)
    static const int sc[7] = {0, 2, 4, 5, 7, 9, 11};
    for (int k = 0; k < steps; ++k) {
        int m = from + 12 * (k / 7) + sc[k % 7];
        B.note(r, t + k * 0.0625, 2.5, m, vel - k / 2);
    }
}

// Batterie : 0 tenue toms (jungle), 1 rock 8 croches, 2 marche, 3 calme (rim + charleston) ; fill à la dernière mesure
void drums(Builder& B, Region& r, int bars, int style, int vel, bool fill = true, bool crashIn = true) {
    for (int i = 0; i < bars; ++i) {
        double t = double(i) * 4;
        bool fl = fill && i == bars - 1;
        if (i == 0 && crashIn) B.note(r, t, 1, 49, vel);
        if (style == 0) {   // toms lourds, grosse caisse lente, charleston ouvert
            B.note(r, t, 0.5, 36, vel + 6);
            B.note(r, t + 1.75, 0.25, 36, vel - 10);
            B.note(r, t + 2.5, 0.5, 36, vel);
            B.note(r, t + 1, 0.5, 38, vel + 10);
            B.note(r, t + 3, 0.5, 38, vel + 10);
            for (int k = 0; k < 4; ++k) B.note(r, t + k, 0.5, k % 2 ? 42 : 46, vel - 22);
            if (!fl) { B.note(r, t + 3.5, 0.25, 47, vel - 8); B.note(r, t + 3.75, 0.25, 43, vel - 4); }
        } else if (style == 1) {
            B.note(r, t, 0.5, 36, vel + 4);
            B.note(r, t + 2, 0.5, 36, vel);
            B.note(r, t + 2.5, 0.5, 36, vel - 12);
            B.note(r, t + 1, 0.5, 38, vel + 8);
            B.note(r, t + 3, 0.5, 38, vel + 8);
            for (int k = 0; k < 8; ++k) B.note(r, t + k * 0.5, 0.25, 42, vel - (k % 2 ? 30 : 16));
            B.note(r, t, 1, 54, vel - 30);
            B.note(r, t + 2, 1, 54, vel - 30);
        } else if (style == 2) {   // marche : caisse claire en ra, grosse caisse sur chaque temps
            for (int k = 0; k < 4; ++k) B.note(r, t + k, 0.5, 36, vel - (k % 2 ? 8 : 0));
            B.note(r, t + 1, 0.5, 38, vel + 6);
            B.note(r, t + 3, 0.5, 38, vel + 6);
            B.note(r, t + 2.75, 0.25, 38, vel - 24);
            B.note(r, t + 3.75, 0.25, 38, vel - 24);
            for (int k = 0; k < 4; ++k) B.note(r, t + k + 0.5, 0.25, 42, vel - 26);
        } else {
            B.note(r, t, 0.5, 36, vel - 6);
            B.note(r, t + 2.5, 0.5, 36, vel - 14);
            B.note(r, t + 1, 0.5, 37, vel - 6);
            B.note(r, t + 3, 0.5, 37, vel - 6);
            for (int k = 0; k < 8; ++k) B.note(r, t + k * 0.5, 0.25, 42, vel - (k % 2 ? 36 : 24));
        }
        if (fl) {   // fill de toms descendant en doubles croches
            static const int tom[8] = {50, 50, 48, 48, 47, 45, 43, 41};
            for (int k = 0; k < 8; ++k) B.note(r, t + 2 + k * 0.25, 0.25, tom[k], vel - 4 + k);
        }
    }
}

// ------------------------------------------------------------------ 1. « Le jardin des lanternes »
Project lanterns() {
    Builder B;
    Project& P = B.P;
    P.name = "Le jardin des lanternes";
    P.bpm = 88;
    P.keyRoot = 9;   // la majeur
    P.keyMode = "maj";
    std::vector<Section> S = {
        {"Intro", {"A", "F#m", "D", "E7sus4"}},
        {"Couplet 1", {"A", "F#m", "D", "E7sus4", "A", "C", "G", "D"}},
        {"Refrain", {"Dmaj7", "A/C#", "Bm7", "E", "F", "G", "Asus4", "A"}},
        {"Couplet 2", {"A", "F#m", "D", "E7sus4", "A", "C", "G", "D"}},
        {"Refrain", {"Dmaj7", "A/C#", "Bm7", "E", "F", "G", "Asus4", "A"}},
        {"Pont", {"F#m", "C#m", "D", "Am", "F", "C", "G", "E7"}},
        {"Refrain", {"Dmaj7", "A/C#", "Bm7", "E", "F", "G", "Asus4", "A"}},
        {"Coda", {"A", "C", "G", "D", "A", "C", "G", "A"}},
    };
    double t = 0;
    for (auto& s : S) { s.s = t; t += double(s.bars.size()) * 4; }
    B.marks(S);
    B.fadeFrom = S.back().s + 16;
    B.fadeTo = t + 2;

    const char* verse = "E4/1 A4/1 B4/0.5 C#5/1.5  C#5/1 B4/0.5 A4/0.5 F#4/2  r/0.5 F#4/0.5 A4/1 D5/1 C#5/1  B4/3 r/1 "
                        "E4/1 A4/1 C#5/1 E5/1  E5/1.5 D5/0.5 C5/1 G4/1  B4/1 D5/1 G4/1.5 A4/0.5  A4/4";
    const char* chorus = "F#5/2 E5/1 C#5/1  E5/3 C#5/1  D5/1 C#5/1 B4/1 A4/1  B4/4  "
                         "C5/1 A4/1 F4/1 A4/1  B4/1 D5/1 G5/2  E5/2 D5/2  C#5/4";
    const char* bridgeCello = "F#3/2 A3/2  G#3/2 E3/2  F#3/1 A3/1 D4/2  C4/2 E4/2  A3/2 F3/2  G3/2 E3/2  D3/1 G3/1 B3/2  G#3/2 D4/2";

    Track& flute = B.track("Mellotron de flûtes", "flute", "Mellotron de flûtes", 0.62f, -0.2f, 0.45f, 0.35f);
    Track& lead = B.track("Guitare jangle (mélodie)", "eclean", "", 0.66f, 0.1f, 0.3f, 0, "Jangle 12 cordes");
    Track& rhy = B.track("Guitare Merseybeat", "eclean", "", 0.5f, 0.35f, 0.2f, 0, "Merseybeat");
    Track& arp = B.track("Guitare arpèges", "eclean", "", 0.42f, -0.4f, 0.3f, 0, "Jangle 12 cordes");
    Track& cello = B.track("Violoncelles", "cello", "Violoncelles", 0.62f, -0.1f, 0.35f, 0.25f);
    Track& brass = B.track("Cuivres", "brass", "Cuivres", 0.5f, 0.2f, 0.3f);
    Track& harp = B.track("Harpe (glissandos)", "harp", "Harpe", 0.5f, 0.3f, 0.5f);
    Track& pad = B.track("Nappe à l'envers", "sweep", "Nappe à l'envers", 0.38f, 0, 0.6f, 1.0f);
    Track& bass = B.track("Basse", "ebass", "Basse", 0.72f, 0, 0.05f);
    Track& dr = B.track("Batterie", "kit-acoustic", "Batterie", 0.72f, 0, 0.12f);

    for (size_t i = 0; i < S.size(); ++i) {
        const Section& s = S[i];
        int n = int(s.bars.size());
        bool chorusSec = s.name == "Refrain", verseSec = s.name.rfind("Couplet", 0) == 0;
        if (s.name == "Intro" || s.name == "Coda" || chorusSec) {
            Region& r = B.region(flute, s);
            pads(B, r, s.bars, 64, s.name == "Intro" ? 84 : 70);
            if (s.name == "Intro")
                B.mel(r, 0, "E5/1.5 C#5/0.5 A4/2  C#5/1.5 A4/0.5 F#4/2  F#4/1 A4/1 D5/2  E5/3 r/1", 82);
        }
        if (verseSec) B.mel(B.region(lead, s), 0, verse, 92);
        if (chorusSec) {
            Region& r = B.region(lead, s);
            B.mel(r, 0, chorus, 96);
        }
        if (s.name == "Coda") B.mel(B.region(lead, s), 0, "E5/2~2 r/2  E5/1 D5/1 C5/2  B4/2~-2 r/2  A4/4  E5/2~2 r/2  G5/1 E5/1 C5/2  D5/2 B4/2  A4/4", 84);
        if (s.name != "Intro") strum(B, B.region(rhy, s), s.bars, chorusSec ? 82 : 72, true);
        if (verseSec || s.name == "Pont" || s.name == "Coda") jangle(B, B.region(arp, s), s.bars, 70);
        if (s.name == "Pont") {
            B.mel(B.region(cello, s), 0, bridgeCello, 96);
            Region& r = B.region(brass, s);
            for (int k = 0; k < n; ++k) {
                auto v = voicing(chord(s.bars[size_t(k)]), 58);
                for (int m : v) { B.note(r, k * 4 + 0, 0.7, m, 96); B.note(r, k * 4 + 2.5, 1.4, m, 88); }
            }
        } else if (chorusSec) {   // violoncelles : basses tenues en blanches
            Region& r = B.region(cello, s);
            for (int k = 0; k < n; ++k) B.note(r, k * 4, 3.9, bassNote(chord(s.bars[size_t(k)]), 45), 80);
        }
        if (i + 1 < S.size() && S[i + 1].name == "Refrain") {   // glissando de harpe qui annonce le refrain
            Region& r = B.region(harp, s);
            harpGliss(B, r, n * 4 - 1.5, 57, 22, 86);
        }
        if (s.name == "Intro" || s.name == "Coda") {   // nappe « à l'envers » : attaque très lente, enflée
            Region& r = B.region(pad, s);
            pads(B, r, s.bars, 57, 76, 4);
        }
        if (s.name != "Intro") bassLine(B, B.region(bass, s), s.bars, 88, chorusSec || s.name == "Pont");
        if (s.name == "Intro") {
            Region& r = B.region(dr, s);
            for (int k = 0; k < 8; ++k) B.note(r, 8 + k * 0.5, 0.5, k < 4 ? 43 : 38, 60 + k * 6);   // montée de toms
            B.note(r, 15, 1, 49, 96);
        } else drums(B, B.region(dr, s), n, s.name == "Pont" || verseSec ? 0 : 1, 88, s.name != "Coda");
    }
    return B.finish();
}

// ------------------------------------------------------------------ 2. « Hymne aux couleurs »
Project anthem() {
    Builder B;
    Project& P = B.P;
    P.name = "Hymne aux couleurs";
    P.bpm = 104;
    P.keyRoot = 7;   // sol majeur
    P.keyMode = "maj";
    const std::vector<std::string> ref = {"G", "D/F#", "Em", "C", "G", "Am7", "D7sus4", "D7"};
    const std::vector<std::string> cpl = {"Em", "C", "G", "D", "Em", "Am", "C", "D"};
    const std::vector<std::string> vamp = {"G", "C", "D", "G", "G", "C", "D", "G", "G", "C", "D", "G"};
    std::vector<Section> S = {
        {"Fanfare", {"G", "C", "Em", "D"}},  {"Refrain", ref},  {"Couplet 1", cpl}, {"Refrain", ref},
        {"Cordes", ref},                     {"Couplet 2", cpl}, {"Refrain", ref},   {"Refrain final", ref},
        {"Coda (fondu)", vamp},
    };
    double t = 0;
    for (auto& s : S) { s.s = t; t += double(s.bars.size()) * 4; }
    B.marks(S);
    B.fadeFrom = S.back().s + 12;
    B.fadeTo = t + 2;

    const char* refrain = "D5/1 D5/1 B4/1 D5/1  A4/2 r/1 A4/0.5 B4/0.5  B4/1 G4/1 E5/1.5 D5/0.5  C5/1 B4/1 A4/2  "
                          "B4/1 D5/1 G5/2!  E5/1 D5/1 C5/1 A4/1  D5/2 C5/1 A4/1  F#4/3 r/1";
    const char* couplet = "E4/1 G4/1 B4/2  C5/1 B4/0.5 A4/0.5 G4/2  D4/1 G4/1 B4/1 A4/1  A4/3 r/1  "
                          "E4/1 G4/1 B4/1 E5/1  E5/1 D5/1 C5/2  C5/1 E5/1 D5/1 C5/1  B4/2 A4/2";
    const char* violin = "G5/0.5 A5/0.5 B5/1 D6/2  C6/1 B5/1 A5/2  G5/1 B5/1 E6/2  E6/1 D6/1 C6/1 E5/1  "
                         "D6/2 B5/2  C6/1 A5/1 E5/1 G5/1  G5/1 A5/1 C6/2  A5/2 F#5/2";
    const char* fanfare = "G4+B4+D5/1! G4+B4+D5/0.5 G4+B4+D5/0.5 B4+D5+G5/2  C5+E5+G5/1 B4+D5+G5/1 A4+C5+E5/2  "
                          "G4+B4+E5/1 A4+C5+E5/1 B4+D5+G5/1 C5+E5+A5/1  B4+D5+G5/2 A4+D5+F#5/2";

    Track& choir = B.track("Chœur (refrain)", "choir", "Chœur", 0.7f, 0, 0.4f);
    Track& choirm = B.track("Chœur d'hommes (accords)", "choirm", "Chœur d'hommes", 0.46f, -0.15f, 0.45f, 0.3f);
    Track& clar = B.track("Clarinette (couplets)", "clarinet", "Clarinette", 0.62f, 0.15f, 0.3f);
    Track& vln = B.track("Violon solo", "violin", "Violon", 0.6f, 0.25f, 0.4f, 0.15f);
    Track& str = B.track("Cordes", "strings", "Cordes", 0.5f, -0.25f, 0.4f, 0.3f);
    Track& brass = B.track("Cuivres", "brass", "Cuivres", 0.56f, 0.1f, 0.3f);
    Track& tpt = B.track("Trompette piccolo", "trumpet", "Trompette", 0.5f, 0.3f, 0.3f);
    Track& hpsd = B.track("Clavecin", "harpsichord", "Clavecin", 0.5f, -0.35f, 0.25f);
    Track& pno = B.track("Piano bastringue", "upright", "Piano droit", 0.55f, 0.35f, 0.2f);
    Track& gtr = B.track("Guitare Merseybeat", "eclean", "", 0.45f, -0.45f, 0.2f, 0, "Merseybeat");
    Track& bass = B.track("Basse", "ebass", "Basse", 0.7f, 0, 0.05f);
    Track& dr = B.track("Batterie", "kit-acoustic", "Batterie", 0.7f, 0, 0.1f);

    for (const Section& s : S) {
        int n = int(s.bars.size());
        bool r = s.name.rfind("Refrain", 0) == 0, c = s.name.rfind("Couplet", 0) == 0, coda = s.name.rfind("Coda", 0) == 0;
        if (s.name == "Fanfare") {
            B.mel(B.region(brass, s), 0, fanfare, 100);
            Region& d = B.region(dr, s);
            for (int k = 0; k < 24; ++k) B.note(d, 8 + k * 0.25, 0.25, 38, 50 + k * 2);   // roulement de caisse claire
            B.note(d, 0, 1, 49, 100);
            B.note(d, 4, 1, 49, 90);
            bassLine(B, B.region(bass, s), s.bars, 84, false);
            continue;
        }
        if (r) {
            B.mel(B.region(choir, s), 0, refrain, s.name == "Refrain final" ? 104 : 96);
            pads(B, B.region(choirm, s), s.bars, 52, 74);
            block(B, B.region(pno, s), s.bars, 74);
            Region& b = B.region(brass, s);   // réponses de cuivres en fin de phrase
            B.mel(b, 0, "r/4 r/2 D5+F#5+A5/0.5! D5+F#5+A5/1.5  r/4 r/2 C5+E5+G5/0.5! C5+E5+G5/1.5  "
                        "r/4 r/2 C5+E5+A5/0.5! C5+E5+A5/1.5  r/4 C5+D5+F#5/1! C5+D5+F#5/1 B4+D5+G5/2", 92);
            if (s.name == "Refrain final")   // trompette piccolo en contre-chant aigu
                B.mel(B.region(tpt, s), 0, "G5/2 B5/2  A5/2 F#5/2  G5/1 B5/1 E6/2  E6/1 D6/1 C6/2  "
                                           "D6/2 G6/2  E6/2 C6/2  D6/1 C6/1 A5/2  F#5/2 A5/2", 90);
        }
        if (c) {
            B.mel(B.region(clar, s), 0, couplet, 92);
            harpsi(B, B.region(hpsd, s), s.bars, 76);
            pads(B, B.region(str, s), s.bars, 55, 66);
        }
        if (s.name == "Cordes") {
            B.mel(B.region(vln, s), 0, violin, 96);
            pads(B, B.region(str, s), s.bars, 55, 78);
            harpsi(B, B.region(hpsd, s), s.bars, 70);
        }
        if (coda) {   // fondu où se croisent des airs traditionnels du domaine public
            pads(B, B.region(choirm, s), s.bars, 52, 82);
            block(B, B.region(pno, s), s.bars, 78);
            Region& ch = B.region(choir, s);   // la tête du refrain, répétée en boucle
            for (int k = 0; k < 3; ++k) B.mel(ch, k * 16, "D5/1 D5/1 B4/1 D5/1  E5/2 C5/2  D5/1 C5/1 A4/2  B4/4", 96);
            // « Au clair de la lune » (trad. français)
            B.mel(B.region(tpt, s), 16, "G5/1 G5/1 G5/1 A5/1  B5/2 A5/2  G5/1 B5/1 A5/1 A5/1  G5/4", 86);
            // « Frère Jacques » (trad.) au clavecin, en canon avec la clarinette
            B.mel(B.region(hpsd, s), 24, "G5/1 A5/1 B5/1 G5/1  G5/1 A5/1 B5/1 G5/1  B5/1 C6/1 D6/2  B5/1 C6/1 D6/2", 80);
            B.mel(B.region(clar, s), 32, "G4/1 A4/1 B4/1 G4/1  G4/1 A4/1 B4/1 G4/1  B4/1 C5/1 D5/2", 82);
            // « Greensleeves » (trad. anglais), fragment au violon
            B.mel(B.region(vln, s), 20, "E5/1 G5/2 A5/1  B5/1.5 C6/0.5 B5/1 A5/2 F#5/1  D5/1.5 E5/0.5 F#5/1 G5/2 E5/1", 80);
            B.mel(B.region(brass, s), 40, "G4+B4+D5/2 r/2", 90);
        }
        strum(B, B.region(gtr, s), s.bars, r || coda ? 78 : 66, true);
        bassLine(B, B.region(bass, s), s.bars, 86, r || coda);
        drums(B, B.region(dr, s), n, r || coda ? 2 : s.name == "Cordes" ? 1 : 3, 86, !coda);
    }
    return B.finish();
}

}  // namespace

Project psychedelicDemo(int which) { return which == 0 ? lanterns() : anthem(); }

}  // namespace sq

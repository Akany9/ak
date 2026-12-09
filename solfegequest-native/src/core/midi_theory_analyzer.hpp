// Analyse harmonique en temps réel, sans allocation dynamique (utilisable dans le fil audio) :
//   spellMidiNote   — orthographe d'une hauteur MIDI selon l'armure (−7…+7) : degré diatonique 0–6 (do…si),
//                     octave scientifique, altération −2…+2 (Mi♯, Si♯, Do♭, Fa♭ dans les armures extrêmes) ;
//   MeasureSpeller  — même chose en tenant compte des altérations accidentelles déjà écrites dans la mesure
//                     (bécarre de rappel, altération inutile omise) ;
//   analyzeChord    — masque chromatique 12 bits, essai des 12 rotations : triades (majeur, m, dim, aug, sus2,
//                     sus4), quintes à vide, tétrades (maj7, 7, m7, m7b5, dim7, mMaj7) et renversements
//                     (« Am/E » quand la basse n'est pas la fondamentale).
// Testé par tests/midi_theory.cpp.
#pragma once
#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <cstdio>
#include <span>

namespace audio::theory {

inline constexpr std::array<int, 7> kNaturalPc = {0, 2, 4, 5, 7, 9, 11};      // do ré mi fa sol la si
inline constexpr std::array<const char*, 7> kLetter = {"C", "D", "E", "F", "G", "A", "B"};
inline constexpr std::array<const char*, 7> kSolfege = {"Do", "Ré", "Mi", "Fa", "Sol", "La", "Si"};

// Altération portée par chaque degré dans l'armure (dièses : fa do sol ré la mi si ; bémols : si mi la ré sol do fa).
inline constexpr std::array<int, 7> keyAccidentals(int keySig) noexcept {
    constexpr std::array<int, 7> sharpOrder = {3, 0, 4, 1, 5, 2, 6}, flatOrder = {6, 2, 5, 1, 4, 0, 3};
    std::array<int, 7> a{};
    if (keySig > 0)
        for (int i = 0; i < keySig && i < 7; ++i) a[size_t(sharpOrder[size_t(i)])] = 1;
    if (keySig < 0)
        for (int i = 0; i < -keySig && i < 7; ++i) a[size_t(flatOrder[size_t(i)])] = -1;
    return a;
}

struct SpellResult {
    int8_t diatonicStep = 0;   // 0 = do … 6 = si
    int8_t octave = 4;         // octave scientifique (do4 = do central = MIDI 60)
    int8_t accidental = 0;     // −2 double bémol … +2 double dièse (altération réelle)
    bool inKey = true;         // la note appartient à la gamme de l'armure
    bool showAccidental = false;   // MeasureSpeller : un signe doit être écrit (y compris bécarre si accidental == 0)
    int absoluteStep() const noexcept { return octave * 7 + diatonicStep; }   // do4 = 28
};

// Orthographe d'une hauteur dans une armure. Notes hors gamme : dièse dans les tonalités à dièses, bémol dans les
// tonalités à bémols, usage courant en do majeur (do♯, mi♭, fa♯, la♭, si♭).
inline SpellResult spellMidiNote(uint8_t midiNote, int8_t keySig) noexcept {
    const int pc = midiNote % 12;
    const auto ka = keyAccidentals(keySig);
    SpellResult r;
    int letter = -1, acc = 0;
    for (int l = 0; l < 7; ++l)   // 1. dans la gamme (y compris mi♯ / si♯ / do♭ / fa♭ des armures extrêmes)
        if (((kNaturalPc[size_t(l)] + ka[size_t(l)]) % 12 + 12) % 12 == pc) { letter = l; acc = ka[size_t(l)]; break; }
    if (letter < 0) {
        r.inKey = false;
        if (keySig == 0) {
            static constexpr std::array<int, 12> cl = {0, 0, 1, 2, 2, 3, 3, 4, 5, 5, 6, 6};
            static constexpr std::array<int, 12> ca = {0, 1, 0, -1, 0, 0, 1, 0, -1, 0, -1, 0};
            letter = cl[size_t(pc)];
            acc = ca[size_t(pc)];
        } else {
            // altération d'un demi-ton par rapport à la note de la gamme voisine
            int dir = keySig > 0 ? 1 : -1;
            for (int l = 0; l < 7; ++l) {
                int a = ka[size_t(l)] + dir;
                if (a >= -2 && a <= 2 && ((kNaturalPc[size_t(l)] + a) % 12 + 12) % 12 == pc) { letter = l; acc = a; break; }
            }
            if (letter < 0)   // dernier recours : l'autre sens
                for (int l = 0; l < 7; ++l) {
                    int a = ka[size_t(l)] - dir;
                    if (a >= -2 && a <= 2 && ((kNaturalPc[size_t(l)] + a) % 12 + 12) % 12 == pc) { letter = l; acc = a; break; }
                }
        }
    }
    r.diatonicStep = int8_t(letter);
    r.accidental = int8_t(acc);
    r.octave = int8_t((int(midiNote) - (kNaturalPc[size_t(letter)] + acc)) / 12 - 1);
    return r;
}

// Orthographe dans une mesure : retient l'altération courante de chaque (degré, octave) depuis la barre.
class MeasureSpeller {
public:
    explicit MeasureSpeller(int8_t keySig = 0) noexcept { setKey(keySig); }
    void setKey(int8_t keySig) noexcept { key_ = keySig; ka_ = keyAccidentals(keySig); newMeasure(); }
    void newMeasure() noexcept { cur_.fill(kUnset); }
    SpellResult spell(uint8_t midiNote) noexcept {
        SpellResult r = spellMidiNote(midiNote, key_);
        // une altération déjà écrite dans la mesure sur ce degré permet parfois une autre orthographe : on garde
        // celle du degré déjà altéré (ex. fa♯ puis fa : bécarre de rappel, pas de mi♯)
        size_t slot = size_t(std::clamp(r.absoluteStep(), 0, 74));
        int effective = cur_[slot] == kUnset ? ka_[size_t(r.diatonicStep)] : cur_[slot];
        r.showAccidental = effective != r.accidental;
        cur_[slot] = int8_t(r.accidental);
        return r;
    }
    int8_t key() const noexcept { return key_; }
private:
    static constexpr int8_t kUnset = 99;
    int8_t key_ = 0;
    std::array<int, 7> ka_{};
    std::array<int8_t, 75> cur_{};
};

inline int formatNoteName(char* out, size_t n, uint8_t pcLetter, int acc, bool french) noexcept {
    const char* base = french ? kSolfege[pcLetter % 7] : kLetter[pcLetter % 7];
    const char* sfx = acc == 2 ? (french ? "♯♯" : "##") : acc == 1 ? (french ? "♯" : "#") : acc == -1 ? (french ? "♭" : "b") : acc == -2 ? (french ? "♭♭" : "bb") : "";
    return std::snprintf(out, n, "%s%s", base, sfx);
}

enum class ChordQuality : uint8_t { None, Major, Minor, Dim, Aug, Sus2, Sus4, Power, Maj7, Dom7, Min7, HalfDim7, Dim7, MinMaj7 };

inline const char* qualitySuffix(ChordQuality q) noexcept {
    switch (q) {
        case ChordQuality::Major: return "";
        case ChordQuality::Minor: return "m";
        case ChordQuality::Dim: return "dim";
        case ChordQuality::Aug: return "aug";
        case ChordQuality::Sus2: return "sus2";
        case ChordQuality::Sus4: return "sus4";
        case ChordQuality::Power: return "5";
        case ChordQuality::Maj7: return "maj7";
        case ChordQuality::Dom7: return "7";
        case ChordQuality::Min7: return "m7";
        case ChordQuality::HalfDim7: return "m7b5";
        case ChordQuality::Dim7: return "dim7";
        case ChordQuality::MinMaj7: return "mMaj7";
        default: return "";
    }
}

struct ChordAnalysis {
    bool valid = false;
    ChordQuality quality = ChordQuality::None;
    uint8_t rootPitchClass = 0, bassPitchClass = 0;
    bool inversion = false;          // basse ≠ fondamentale
    uint16_t mask = 0;               // classes de hauteurs présentes (bit 0 = do)
    char name[32] = {};              // « Am/E », « F#dim7 », « Bbmaj7/D »
};

// Nom de classe de hauteur dans la tonalité (via l'orthographe de la note en octave 4).
inline int pitchClassName(char* out, size_t n, uint8_t pc, int8_t keySig, bool french = false) noexcept {
    SpellResult s = spellMidiNote(uint8_t(60 + pc), keySig);
    return formatNoteName(out, n, uint8_t(s.diatonicStep), s.accidental, french);
}

inline ChordAnalysis analyzeChord(std::span<const uint8_t> activeNotes, int8_t keySig) noexcept {
    ChordAnalysis a;
    if (activeNotes.empty()) return a;
    uint8_t bass = 127;
    for (uint8_t m : activeNotes) {
        a.mask = uint16_t(a.mask | (1u << (m % 12)));
        bass = m < bass ? m : bass;
    }
    a.bassPitchClass = uint8_t(bass % 12);
    struct T { uint16_t m; ChordQuality q; int prio; };
    // gabarits (intervalles depuis la fondamentale) ; prio : à égalité de rotation, la plus usuelle l'emporte
    static constexpr std::array<T, 13> tpl = {{
        {0b000010010001, ChordQuality::Major, 0},   // 0 4 7
        {0b000010001001, ChordQuality::Minor, 1},   // 0 3 7
        {0b100010010001, ChordQuality::Maj7, 2},    // 0 4 7 11
        {0b010010010001, ChordQuality::Dom7, 2},    // 0 4 7 10
        {0b010010001001, ChordQuality::Min7, 2},    // 0 3 7 10
        {0b010001001001, ChordQuality::HalfDim7, 3},// 0 3 6 10
        {0b001001001001, ChordQuality::Dim7, 3},    // 0 3 6 9
        {0b100010001001, ChordQuality::MinMaj7, 4}, // 0 3 7 11
        {0b000001001001, ChordQuality::Dim, 3},     // 0 3 6
        {0b000100010001, ChordQuality::Aug, 4},     // 0 4 8
        {0b000010000101, ChordQuality::Sus2, 5},    // 0 2 7
        {0b000010100001, ChordQuality::Sus4, 4},    // 0 5 7
        {0b000010000001, ChordQuality::Power, 6},   // 0 7
    }};
    int best = -1, bestScore = 1 << 30;
    uint8_t bestRoot = 0;
    for (int root = 0; root < 12; ++root) {
        // rotation : le masque vu depuis cette fondamentale
        uint16_t rot = uint16_t(((a.mask >> root) | (a.mask << (12 - root))) & 0x0FFFu);
        for (int t = 0; t < int(tpl.size()); ++t) {
            if (rot != tpl[size_t(t)].m) continue;
            // préférence : fondamentale à la basse (sus2/sus4, aug et dim7 sont symétriques), puis gabarit usuel
            int score = tpl[size_t(t)].prio + (root == a.bassPitchClass ? 0 : 10);
            if (score < bestScore) { bestScore = score; best = t; bestRoot = uint8_t(root); }
        }
    }
    if (best < 0) return a;
    a.valid = true;
    a.quality = tpl[size_t(best)].q;
    a.rootPitchClass = bestRoot;
    a.inversion = a.bassPitchClass != a.rootPitchClass;
    char r[8], b[8];
    pitchClassName(r, sizeof r, a.rootPitchClass, keySig);
    if (a.inversion) {
        pitchClassName(b, sizeof b, a.bassPitchClass, keySig);
        std::snprintf(a.name, sizeof a.name, "%s%s/%s", r, qualitySuffix(a.quality), b);
    } else {
        std::snprintf(a.name, sizeof a.name, "%s%s", r, qualitySuffix(a.quality));
    }
    return a;
}

}  // namespace audio::theory

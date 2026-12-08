// Notation musicale de la version 1.6, en C++ : langage de portée (« treble 4/4 K+1 | C4:q E4 G4 |] »),
// mise en page (systèmes, ligatures, liaisons, nuances, grand-portée), dessin Bravura et événements à jouer.
#pragma once
#include <string>
#include <vector>

#include "../third_party/imgui/imgui.h"

namespace sq::nota {

// ---- théorie (mêmes conventions que la 1.6 : d = degré diatonique, do4 = 28)
extern const char* const kFR[7];          // Do Ré Mi Fa Sol La Si
extern const int kStepPc[7];
int stepOf(int d);
int dMidi(int d, int acc = 0);            // degré + altération → MIDI
int ksAcc(int ks, int step);              // altération donnée par l'armure
std::string accSym(int a);                // ♯ ♭ 𝄪 𝄫
std::string tokOf(int d, int acc = 0);    // C4, F#5…
struct Spelled { int d, a; };
Spelled spell(int midi, int ks = 0);      // orthographe d'une hauteur dans une armure
struct ScaleDef { const char* id; const char* name; std::vector<int> iv; };
const std::vector<ScaleDef>& scales();
const ScaleDef* scale(const std::string& id);
struct ChordDef { const char* id; const char* name; const char* fr; std::vector<int> iv; };
const std::vector<ChordDef>& chords();
const ChordDef* chord(const std::string& id);
struct MajKey { int ks; const char* maj; const char* min; };
const std::vector<MajKey>& majKeys();
struct Root { int idx = 0, acc = 0, pc = 0; };
Root parseRoot(const std::string& name);  // « Fa♯ », « Si♭ »…
struct ScaleNote { int idx, acc, pc, oct; };
std::vector<ScaleNote> scaleNotes(const std::string& root, const std::vector<int>& iv, int oct = 4, int count = -1, int preferFlats = -1);
int midiOf(const ScaleNote& n);
int ksOfType(const std::string& root, const std::string& type);
struct Dsl { std::string dsl, name; std::vector<int> midis; int ks = 0; };
Dsl scaleDsl(const std::string& root, const std::string& type, const std::string& clef = "treble", bool down = false);
Dsl chordDsl(const std::string& root, const std::string& type, const std::string& clef = "treble");
int dynVel(const std::string& dyn);

// ---- partition
struct Key {
    int d = 28, a = 0, ea = 0;   // degré, altération écrite, altération effective
    bool ex = false, show = false, x = false;
    int gm = -1;                 // percussion : note MIDI
    char head = 'n';             // n, x, o
};
struct Ev {
    int id = 0;
    bool rest = true;
    std::vector<Key> keys;
    char dur = 'q';
    int dots = 0;
    double len = 1;
    bool tie = false, full = false;
    bool stacc = false, accent = false, ten = false, ferm = false, trill = false, mord = false;
    std::string dyn, txt, lyr, chordSym;
    int tupN = 0, tupM = 0, tupId = -1;
    bool tupFirst = false, tupLast = false;
    bool slurS = false, slurE = false;
    int slurTo = -1;             // id de l'événement de fin de liaison d'expression
};
struct Measure {
    std::vector<Ev> st[2];
    std::string bar = "single", startBar, volta;
};
struct Score {
    std::vector<std::string> clefs{"treble"};
    int tsN = 4, tsD = 4;
    std::string tsSym;           // common, cut
    int ks = 0;
    std::vector<Measure> m;
    double measureLen() const { return tsN * 4.0 / tsD; }
};
Score parse(const std::string& dsl, const std::string& clef = "treble", bool finalBar = true);
Score parseGrand(const std::string& treble, const std::string& bass);

struct PlayNote { double b, d; int m, v; };
std::vector<PlayNote> events(const Score& sc, double* len = nullptr, int vel = 0);

// ---- dessin
struct DrawOpt {
    float sp = 9;                // interligne (pixels)
    float maxW = 0;              // largeur disponible (0 : une seule ligne)
    bool showTs = true;
    bool paper = true;           // fond papier clair
    double hiBeat = -1;          // surligner les notes jouées à ce temps
    ImU32 ink = IM_COL32(29, 26, 36, 255), hi = IM_COL32(10, 132, 255, 255);
    bool center = false;         // centrer une portée courte
};
// dessine (dl peut être nul pour seulement mesurer) ; renvoie la taille occupée
ImVec2 draw(ImDrawList* dl, ImVec2 origin, const Score& sc, const DrawOpt& o);
// widget : partition sur papier, largeur disponible, renvoie vrai si cliquée
bool widget(const char* id, const Score& sc, DrawOpt o, float width = -1);

}  // namespace sq::nota

// Application : écrans (Accueil, Éducation, Studio, Composition), barre du haut, raccourcis.
#pragma once
#include <functional>
#include <map>
#include <string>

#include "panels.hpp"
#include "project.hpp"

namespace sq {

enum class Mode { Home, Edu, Studio, Comp };

// Réglages d'édition partagés entre panneaux (Composition et Studio)
struct EditState {
    float zoom = 28;          // Pistes : pixels par noire (avant échelle)
    float trackH = 66;        // Pistes : hauteur d'une piste (avant échelle)
    float prZoom = 60;        // Piano roll : pixels par noire
    double snap = 0.25;       // grille (en noires)
    double noteLen = 0.5;     // longueur des notes posées
    int scoreDur = 2;         // index dans kDurs (noire par défaut)
    int scoreAcc = 0;         // 0 armure, 1 ♯, -1 ♭
    // saisie rythmique de la partition (rhythm_input.hpp)
    int scoreDots = 0;        // 0, 1 ou 2 points
    int scoreTuplet = 0;      // 0 ou 3 (triolet)
    bool scoreRest = false;   // poser des silences
    bool scoreTie = false;    // lier à la note précédente de même hauteur
    int scoreInput = 0;       // 0 note à note, 1 motif rythmique
    int scoreMode = 0;        // 0 remplacer, 1 insérer (décaler la suite), 2 superposer
    bool scoreScale = false;  // ajuster les hauteurs à la gamme du projet
    bool scoreExtend = true;  // allonger la région si le motif dépasse
    char scorePattern[160] = "8 8 4";
    char scorePitches[160] = "";
    double scoreCaret = -1;   // curseur de saisie (noires, relatif à la région)
    std::string scoreCaretRegion;
    int scoreLastPitch = 67;
    int prTool = 0;           // 0 crayon, 1 sélection, 2 gomme, 3 glissement
    bool follow = true;       // suivre la tête de lecture
    bool clipKf = false;      // Pistes : ligne de volume et keyframes sur les régions (Premiere Pro)
    int plView = 1;           // Pistes : 0 blocs (motifs nommés, sans détail), 1 notes (miniatures)
    bool scoreVel = false;    // partition : courbe de vélocité sous la portée
    std::vector<int> prSel;   // notes sélectionnées (indices dans la région)
    bool prScale = false;     // verrouiller les notes dans la gamme du projet
    std::string prLane = "vel";   // couloir sous le piano roll : « vel » (vélocité), « » (masqué) ou une cible d'automation
    std::string renameTrack;  // piste en cours de renommage
    char renameBuf[64] = {};
};

// Piano flottant : fenêtre clavier jouable à la souris ou au clavier de l'ordinateur
struct PianoState {
    bool open = false;
    int octave = 4;           // octave de la touche « Do » la plus à gauche du jeu au clavier
    int vel = 96;
    bool hints = true;        // afficher les lettres du clavier d'ordinateur
    bool step = false;        // saisie pas à pas dans la région sélectionnée
    double stepPos = 0;       // position de saisie (en noires, relative à la région)
    std::string stepRegion;
    std::vector<int> held;    // notes tenues (souris + clavier)
    int mouseNote = -1;
    bool chordAdded = false;  // un accord est en cours de saisie
    // pédales (0 una corda, 1 sostenuto, 2 sustain) : enfoncée par la souris / Tab, ou verrouillée (clic droit)
    bool pedal[3] = {false, false, false};
    bool pedalLatch[3] = {false, false, false};
    std::vector<int> sustained;   // notes relâchées mais tenues par une pédale
    std::vector<int> sostenuto;   // notes saisies par la sostenuto au moment où elle a été enfoncée
};

class App {
public:
    Doc doc;
    PianoState piano;
    bool azerty = false;      // disposition du clavier d'ordinateur (France, Belgique)
    Mode mode = Mode::Home;
    Panels panels;
    EditState ed;
    int homeCard = 0;           // accueil : filtre des tuiles (0 tout, 1 Éducation, 2 Studio, 3 Composition)
    float homeScroll = -1;      // position animée du carrousel
    bool quit = false;
    bool splash = true;         // écran de chargement des premières secondes (coupé par les tests automatiques)
    double splashT0 = -1;
    double splashHold = -1;     // tests : instant figé de l'écran de chargement (s)
    bool drawSplash();          // vrai tant qu'il est affiché
    std::string toast;
    double toastUntil = 0;
    std::function<void(const char*)> setTitle;

    void init();
    void frame();               // un cadre d'interface (entre NewFrame et Render)
    void shutdown();
    void notify(const std::string& msg);

    // actions
    void newProject();
    void loadDemo(int which = -1);   // démonstration : −1 Bach (BWV 147), 0 « Le jardin des lanternes », 1 « Hymne aux couleurs », 2 Toccata et fugue BWV 565 (orchestre)
    void openProject();
    void saveProject(bool as);
    void addTrack(const std::string& inst, const std::string& name = "");
    bool pianoKey(ImGuiKey k, bool down, bool mods);   // touche venue d'une fenêtre de plug-in → note
    void go(Mode m);
    void applyModeAccent();
    int eduTab = 0;        // Éducation : Cours, Exercices, Outils, Partitions, Glossaire
    int eduChapter = -1;   // chapitre ouvert (-1 : sommaire)
    int eduLesson = -1;    // leçon ouverte dans le chapitre (-1 : liste)
    int studioPage = 4;    // Studio : 0 Instruments … 4 Console, 5 Accordeur
    char glossQuery[64] = {};

    // écrans
    void topBar(const char* title, const char* icon, bool unified = false);
    void transportBar(bool full);
    void homeScreen();
    void eduScreen();
    void studioScreen();
    void compScreen();

    // panneaux (comp_panels.cpp)
    void playlistPanel();
    void pianoRollPanel();
    void scorePanel();
    void mixerPanel(bool large);
    void browserPanel();
    void chordsPanel();
    void automationPanel();                   // automation_ui.cpp
    void autoLaneHeader(const std::string& tid, size_t idx, ImVec2 a, ImVec2 b);
    void autoLaneCurve(const std::string& tid, size_t idx, ImVec2 a, ImVec2 b, float x0, float ppb);
    void toggleAutoLanes(const std::string& tid);
    void pianoRollLane(Track& T, Region& R, float keyW, float laneH, float ppb, float scrollX);   // comp_panels.cpp
    // courbe d'expression (cible d'automation de la piste) dessinée dans une zone quelconque (piano roll…)
    void exprCurve(const std::string& tid, const std::string& target, ImVec2 a, ImVec2 b, float x0, float ppb);
    bool autoTargetCombo(const char* id, const std::string& tid, std::string* target, float width);
    void autoKeyNav(const std::string& tid, const std::string& target);   // U (After Effects) : toutes les courbes animées de la piste
    std::map<std::string, std::vector<std::string>> autoLanes_;   // couloirs ouverts dans Pistes : piste → réglages
    void drummerPanel();                      // drummer_ui.cpp
    void drumStepSeq(Track& t, Region& r);
    void mkDrummer();
    void smartPanel();                        // smart_ui.cpp
    void patchList(const char* query);
    void usePatch(const struct Patch& pt, bool newTrack);
    void splitAtPlayhead(const std::string& rid);
    void pasteRegion();
    void regionRenamePopup();
    Region regionClip_;
    bool hasRegionClip_ = false;
    std::string renameRegion_;
    char renameRegionBuf_[128] = {};
    void scoreTextPanel();                    // score_text_ui.cpp
    void trackColorPopup();
    void pianoWindow();                       // piano.cpp
    void studioPedals();                      // studio.cpp
    void studioBanks();
    void studioRecord();
    void studioDrums();
    void studioMidiPlayer();                  // midi_file_ui.cpp
    void pianoPress(int midi, bool on);
    void pianoPedal(int which, bool down);   // 0 una corda, 1 sostenuto, 2 sustain
    void pianoRelease(int midi);             // fin réelle du son d'une note (pédales relevées)

private:
    void shortcuts();
    void syncAudio();
    void drawToast();
    uint64_t audioVersion_ = ~0ull;
    double lastAutosave_ = 0;
    std::string colorTrack_;     // piste dont on édite la couleur
    bool openColorPopup_ = false;
    friend struct CompPanels;
public:
    void openTrackColor(const std::string& trackId) { colorTrack_ = trackId; openColorPopup_ = true; }
};

App& app();
void automationTestAction(App& a, const std::string& spec);
bool curveKeysHot();   // une courbe d'automation a la main sur le clavier (F9, Suppr, Ctrl+C/V…)
void scoreTestAction(App& a, const std::string& spec);
void scoreTextTestAction(App& a, const std::string& text);     // « text=do4(noire) ré\\n… »
std::string rhythmLabelFr(double beats);        // « 8 8 4/do4 mi sol/0/0 »   // banc d'essai : « vol:0,0.2|8,0.9 »

}  // namespace sq

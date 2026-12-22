// Icônes d'instruments illustrées (skeuomorphisme moderne) : chaque famille d'instruments est dessinée en
// vecteurs (Dear ImGui, sans image) sur une tuile de verre sombre : laque, bois, chrome, ivoire, ombres et
// reflets. Dessins originaux (inspiration : icônes d'applications musicales iOS / Logic Pro, sans reprise).
#pragma once
#include <string>

#include "../third_party/imgui/imgui.h"

namespace sq::art {

enum class Kind {
    Grand, Upright, EPiano, Organ, Synth, DrumMachine, Snare, Bongos, Mallets, Kalimba, SteelPan,
    Acoustic, Electric, Bass, Violin, Cello, Harp, Sax, Flute, Trumpet, Accordion, Mic, Sampler, Count
};

Kind kindFor(const std::string& instId, bool audioTrack = false);
const char* kindName(Kind k);

// Illustration seule dans le carré [a, a + size] (fond transparent)
void drawArt(ImDrawList* dl, Kind k, ImVec2 a, float size);
// Tuile complète : verre sombre, ombre portée, lueur de la couleur de la piste, illustration
void tile(ImDrawList* dl, Kind k, ImVec2 a, float size, ImU32 tint, float rounding = -1);
inline void tile(ImDrawList* dl, const std::string& instId, ImVec2 a, float size, ImU32 tint, float rounding = -1, bool audio = false) {
    tile(dl, kindFor(instId, audio), a, size, tint, rounding);
}

// illustrations 3D du menu d'accueil (tools/blender/home_icons.py → assets/homeart.bin), même ordre que ORDER
enum class Home {
    Edu, Studio, Comp,
    Cours, Exercices, Outils, Partitions, Glossaire,
    Instruments, Pedalier, Enregistreur, Boite, Console,
    Pistes, PianoRoll, Partition, Mixeur, Accords,
    // chapitres du cours (volet Éducation)
    ChBases, ChRythme, ChMesure, ChAlter, ChGammes, ChInter, ChHarm, ChNuances, ChOreille, Count
};
// illustration du chapitre n° i du cours (les chapitres « Lire une partition » et « Formes, instruments »
// reprennent les modèles Partition et Instruments)
Home chapterArt(int i);
// faux si l'atlas est absent (l'appelant dessine alors l'icône vectorielle)
bool drawHome(ImDrawList* dl, Home h, ImVec2 a, float size, ImU32 tint = IM_COL32_WHITE);
// icône de l'application (piano à queue, tools/blender/app_icon.py → assets/logo.bin) ; faux si absente
bool drawLogo(ImDrawList* dl, ImVec2 a, float size, ImU32 tint = IM_COL32_WHITE);

}  // namespace sq::art

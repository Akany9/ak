// Montage façon Premiere / After Effects dans la Composition (voir montage.hpp) : raccourcis, marqueurs et points
// d'entrée / sortie sur les règles, balayage audio, menu « Expressions », mains, motifs liés, hauteur des clips.
#pragma once
#include <functional>
#include <string>
#include <vector>

#include "imgui.h"

namespace sq {
class App;
struct Region;
struct Track;
}

namespace sq::montage_ui {

// ---- enregistrement en overdub (les notes s'ajoutent aux régions existantes, quantifiées à la volée)
struct RecSettings { int grid = 3; float strength = 1.f; };   // grid : 0 brut, 1 noire, 2 croche, 3 double, 4 triolet de croches
bool recording();
void recToggle(App& a);                                   // R / bouton du transport
void recNote(App& a, int midi, int vel, bool on);         // clavier à l'écran / d'ordinateur
void recTick(App& a);                                     // chaque image : entrée MIDI matérielle, fin de prise
void recButton(App& a, ImVec2 size);                      // bouton rouge du transport (clic droit : quantification)
void voltaMenu(App& a, double beat);                      // menu de la règle : reprise 1re / 2e fois
void shortcuts(App& a);                                   // M, Maj+M, Alt+M, I, O, Maj+Suppr, Ctrl+Maj+K, Ctrl+L, Alt+D, Ctrl+Maj+I
// Marqueurs + points I/O sur une règle. off : temps du bord gauche (0 pour les pistes, début de région pour le piano roll)
void drawRuler(App& a, ImDrawList* dl, ImVec2 origin, float ppb, float yTop, float rulerH, float yBottom, double off, const char* id);
double magnet(App& a, double beat, float ppb);            // tête de lecture aimantée aux marqueurs (8 px)
void scrub(App& a, double from, double to);               // balayage : joue les notes traversées
void syncLinked(App& a);                                  // motifs liés : la région modifiée met à jour ses instances
void expressionsButton(App& a, const std::string& rid);   // barre du piano roll : « Expressions »
void handsControl(App& a, const std::string& tid);        // Les deux / clé de Sol / clé de Fa
void noteInspector(App& a, const Region& r, const Track& t);   // note sélectionnée : hauteur, durée, vélocité ; analyse repliée
void regionMenuItems(App& a, const std::string& rid);     // menu d'une région : motif lié, rendre unique, hauteur du clip
void regionBadges(App& a, ImDrawList* dl, const Region& r, ImVec2 a0, ImVec2 a1);   // « ⛓ ×3 », « +3 dt »

void regionBlock(App& a, ImDrawList* dl, const Track& t, const Region& r, ImVec2 a0, ImVec2 a1);   // vue Blocs
void breadcrumb(App& a, const Track& t, const Region& r);  // fil d'Ariane du piano roll
void adjustMenu(App& a, double beat);                     // menu de la règle : calques de réglage
// courbe de vélocité sous une portée (partition) : xOf(beat local) ; renvoie true si une vélocité a changé
void scoreVelocityLane(App& a, const std::string& rid, ImDrawList* dl, ImVec2 p0, ImVec2 p1, const std::function<float(double)>& xOf,
                       double fromBeat, double toBeat);
void testAction(App& a, const std::string& k, const std::string& v);   // SQ_TEST : mtgmark, mtgio, mtglink, mtgnote, mtghand

}  // namespace sq::montage_ui

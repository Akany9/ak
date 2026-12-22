// Montage façon Premiere / After Effects dans la Composition (voir montage.hpp) : raccourcis, marqueurs et points
// d'entrée / sortie sur les règles, balayage audio, menu « Expressions », mains, motifs liés, hauteur des clips.
#pragma once
#include <string>
#include <vector>

#include "imgui.h"

namespace sq {
class App;
struct Region;
struct Track;
}

namespace sq::montage_ui {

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

void testAction(App& a, const std::string& k, const std::string& v);   // SQ_TEST : mtgmark, mtgio, mtglink, mtgnote, mtghand

}  // namespace sq::montage_ui

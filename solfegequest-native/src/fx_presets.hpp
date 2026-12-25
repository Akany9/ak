// Préréglages d'effets (panneau « Effets » de la bibliothèque, façon Premiere Pro) : chaînes de pédales réglées et
// courbes d'automation prêtes (fondus, balayages). On les glisse sur une piste (en-tête ou couloir) ou on double-clique.
// Bouton « fx » de l'en-tête de piste : doser ou couper chaque effet de la piste.
#pragma once
#include <string>

#include "../third_party/imgui/imgui.h"

namespace sq {
class App;
namespace fxpresets {
void browserList(App& a, const char* query);                     // liste de l'onglet « Effets »
bool dropTarget(App& a, const std::string& trackId, ImVec2 p0, ImVec2 p1);   // zone de dépôt (vrai si appliqué)
bool applyPreset(App& a, const std::string& trackId, int index);
void fxButton(App& a, const std::string& trackId, float size);   // bouton « fx » + fenêtre de dosage
int count();
}  // namespace fxpresets
}  // namespace sq

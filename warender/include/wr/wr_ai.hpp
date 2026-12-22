// wr_ai : quatre scores d'utilité (Couvrir, Flanquer, Supprimer, Avancer) et répartition des rôles dans une escouade.
// Aucun script de position : chaque agent réévalue sa situation. Uniquement + − × ÷ : même résultat au bit près sur toutes les cibles.
// Toutes les valeurs de Poids sont DÉCLARÉES (data/wr_declares.json, section « ia »), rechargeables à chaud.
#pragma once
#include <array>
#include <cstdint>
#include <span>
#include <string>

namespace wr::ai {

enum class Action : uint8_t { Couvrir, Flanquer, Supprimer, Avancer, Aucune };

// Mesures faites par le jeu (lancers de rayon, navigation). Les champs « 0..1 » sont bornés par evaluer().
struct Situation {
  float ligneDeMire = 0;       // 0..1 : part des rayons (tête, torse, jambes) qui atteignent la cible
  float exposition = 0;        // 0..1 : part de mon corps visible par les menaces
  float suppression = 0;       // 0..1 : tirs proches récents
  float sante = 1;             // 0..1
  float munitions = 1;         // 0..1 : chargeur restant
  float distance = 50;         // m jusqu'à la cible
  float distanceAbri = 1e9f;   // m jusqu'au meilleur abri ; grande valeur : aucun
  float qualiteAbri = 0;       // 0..1 : part du corps protégée à l'abri
  float cheminFlanc = 0;       // 0..1 : 0 aucun chemin, 1 chemin entièrement hors de vue
  float angleFlanc = 0;        // 0..1 : 0 dans l'axe du regard de la cible, 1 dans son dos
  float distanceAllie = 1e9f;  // m jusqu'à l'allié le plus proche
  bool allieFixe = false;      // un allié supprime déjà cette cible (rempli par deciderEscouade)
  bool allieBouge = false;     // un allié flanque ou avance (idem)
};
struct Poids {
  float porteeUtile = 60, distanceContact = 12;     // m
  float abriMax = 20, allieMax = 25;                // m : au-delà, l'abri / l'allié ne compte plus
  float fragilite = 0.6f;                           // part du danger due aux blessures
  float flancSeul = 0.35f;                          // utilité d'un flanc que personne ne couvre
  float tirSansBesoin = 0.6f;                       // utilité d'un tir de suppression quand aucun allié ne bouge
  float avanceSeul = 0.5f;                          // utilité d'une avance loin de tout allié
  float inertie = 0.10f, engagement = 0.8f;         // bonus de l'action en cours ; durée minimale (s)
  float urgence = 0.6f;                             // suppression qui permet de couper l'action pour se couvrir
  float flanqueursMax = 0.34f;                      // part de l'escouade qui flanque en même temps (au moins 1)
};
using Scores = std::array<float, 4>;                 // indice : Action
struct Agent { Situation s; Action action = Action::Aucune; float depuis = 0; Scores scores{}; };

Scores evaluer(const Situation& s, const Poids& p);
// Une passe d'escouade : les agents décident dans l'ordre du tableau, chacun voit les rôles déjà pris.
void deciderEscouade(std::span<Agent> escouade, float dt, const Poids& p);
bool chargerPoids(Poids& p, const std::string& texte, std::string& erreur);   // p inchangé en cas d'erreur

}  // namespace wr::ai

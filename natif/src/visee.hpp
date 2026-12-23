// Visée du joueur : lunettes (grossissement, champ, réticule, hausse), balancement, souffle retenu, recul, en première et en troisième personne.
#pragma once
#include <array>
#include <map>
#include <string>
#include <vector>
#include "rendu_armes.hpp"

struct Lunette { const char *modele, *nom; float grossissement, champ; int verres; std::array<float, 10> hausses; const char* source; };   // champ : degrés ; hausses : crans du tambour, m (0 : fin)
const Lunette* lunetteDe(const std::string& modele);
std::vector<std::string> lunettesPour(const std::string& arme);              // montages admis : weapons_1987.json

class Visee {
 public:
  bool premiere = false, active = false, souffleRetenu = false; float ads = 0, souffle = 1;   // ads : 0 à la hanche, 1 l'œil à la mire
  const Lunette* lunette = nullptr; int hausse = 0;
  // à chaque image, avant la caméra : arme en main (rang armes.wrar), état du joueur, coups partis
  void maj(float dt, float temps, RenduArmes& A, int modele, int arme, bool vise, bool retenir, float vitesse, float stress, float blessure, bool accroupi, bool poing, int tirs, float impulsion);
  float dLacet = 0, dTangage = 0;                                            // rad : balancement et recul, ajoutés au regard ET au tir
  bool dansLunette() const { return lunette && premiere && ads > 0.8f; }
  float champVertical(float base) const;                                     // degrés
  void changerLunette(RenduArmes& A, int modele); void cran(int sens);
  float metres() const;                                                      // hausse affichée
  void parametres(float* v, float aspect, float eblouissement) const;        // fs_visee.sc
  void dessiner(float largeur, float hauteur, float fov, int arme, bool explosif, float dispersion) const;   // réticule, chiffres, croix
  float recul = 0;                                                           // 0 à 1, pour l'arme à l'écran
 private:
  std::string arme_; std::map<std::string, int> monte_; float t_ = 0, kick_ = 0, kickV_ = 0, kx_ = 0, sx_ = 0, sy_ = 0, vit_ = 0, amp_ = 0; float zeroSimple_ = 100;
};

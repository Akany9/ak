// Conteneurs : caisses, coffres, casiers et râteliers (assets/conteneurs/conteneurs.wrar, outils/blender/conteneurs.py), même format et même programme que les armes. Trois pièces : boîte, couvercle ou porte, plateau.
// Le contenu n'est dessiné que si le conteneur est entrouvert (ouverture > 0,05) ou toujours ouvert (râtelier) : les armes sont celles du jeu, posées sur les ancres.
#pragma once
#include <functional>
#include <string>
#include <vector>
#include "rendu_armes.hpp"
#include "rendu_persos.hpp"

class RenduConteneurs {
 public:
  void init(const std::string& assets);
  void ajouter(RenduPersos& persos, const float* oeil, float dt, const std::function<bool(float, float, float, float)>& visible);   // après persos.debut(), avant persos.dessiner() ; visible : sphère dans le champ
  void coffres(RenduPersos& persos, const float* oeil, const std::function<bool(float, float, float, float)>& visible);   // armes posées dans les coffres, bennes, galeries et sur les sièges des véhicules
  int rangees = 0; RenduArmes modeles; int dessines = 0, contenus = 0;
 private:
  struct Contenu { int modele = -1, tas[3] = {-1, -1, -1}; bool arme = false; int partie = 0; };   // arme : le modèle est dans persos.armes
  struct Suivi { int ou = -1; bool bras = false, pousse = false; long image = -9; float p[4] = {}, de[4] = {}, t = 1; }; std::vector<Suivi> suivi_; long image_ = 0;   // x y z lacet : une caisse prise ou posée glisse d'une place à l'autre
  std::vector<int> cfg_; std::vector<Contenu> objets_; bool objetsPrets_ = false;
};

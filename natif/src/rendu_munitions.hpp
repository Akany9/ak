// Munitions de bord : ce qui pend sous les ailes et ce qui vole. Modèles : assets/munitions/munitions.wrar (outils/blender/munitions.py), dessinés comme les armes. Lit l'état du cœur, n'y change rien.
#pragma once
#include "effets.hpp"
#include "rendu_vehicules.hpp"

class RenduMunitions {
 public:
  void init(const std::string& assets);
  void ajouter(const RenduVehicules& V, Effets& effets, const float* oeil, float dt, int planche, const float* vue, const std::function<bool(float, float, float, float)>& visible);   // une fois par image ; planche : page du contrôle visuel, 0 : aucune
  bool traceuse(int munition) const { return size_t(munition) < fiches_.size() && fiches_[size_t(munition)].f[4] > 0; }   // les autres obus ne laissent pas de trait
  float retard() const { return retard_; }                   // s : le dessin suit le cœur de 50 ms, comme les véhicules
  RenduArmes modeles; int poses = 0, enVol = 0;
 private:
  struct Fiche { int modele = -1; float f[10] = {}; }; std::vector<Fiche> fiches_; int paniers_[3] = {-1, -1, -1}; float retard_ = 0, somme_ = 0;
};

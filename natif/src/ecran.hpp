// Ce que l'explosion, la blessure, le tir et la caméra font à l'image. Affichage seul : rien ne revient au cœur.
// EXTRAIT de Just Cause 4 : secousses (amplitude, fréquence, portée, durée) et éclats plein écran de chaque effet, secousse de chaque arme au tir (*.wtunec, ShakeSettings). DÉCLARÉ : ce que vaut une unité d'amplitude à l'écran.
// EXTRAIT de Crysis (Libs/MaterialEffects/Flowgraphs) : player_damage_1 et death_FX, la blessure et la mort seulement. Sinon DÉCLARÉ.
#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "wr/weapon_handling.hpp"

class Ecran {
 public:
  enum Style { NET, CINEMA, CAMESCOPE }; int style = CINEMA;
  void secousse(float distance, float debut, float duree, const float* amp, float frequence, float portee, float chute);   // d'un effet
  void eclat(float distance, float face, float debut, float duree, const float* teinte, float force, float portee, const float* courbe, bool file);   // plein écran ; face : cosinus entre le regard et l'explosion
  void tir(wr::handling::Family f, const std::string& arme);                  // le joueur vient de tirer
  void maj(float dt, float temps, float pv, float vitesse, bool premiere, float lacet, float tangage, float fov, float ads);
  void parametres(float* v, const float* soleil) const;                       // u_visee[2] à [6] ; soleil : x y à l'écran, force
  float dLacet = 0, dTangage = 0, roulis = 0, dy = 0;                         // rad, m : secousses ajoutées à l'image, pas au tir
  float champ(float fov, float ads) const { return style == CAMESCOPE ? fov + (84 - 65) * (1 - ads) : fov; }
 private:
  enum { BLESSURE, MORT, NB }; float t_[NB] = {1e9f, 1e9f}, k_[NB] = {}; struct Coup { float t, duree, a[3], f, phase; }; std::vector<Coup> coups_; struct Eclat { float t, duree, c[3], k, courbe[13]; bool file; }; std::vector<Eclat> eclats_;
  float pv_ = -1, temps_ = 0, lacet_ = 0, tang_ = 0, fx_ = 0, fy_ = 0, pas_ = 0, sprint_ = 0, graine_ = 0, lueur_ = 0, vert_ = 0.4f, file_ = 0; bool neuf_ = true;
};

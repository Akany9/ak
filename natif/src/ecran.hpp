// Ce que l'explosion, la blessure, le tir et la caméra font à l'image. Affichage seul : rien ne revient au cœur.
// EXTRAIT de Crysis (Libs/MaterialEffects/Flowgraphs) : default_explosion, dirt_explosion, player_damage_1, death_FX, close_law_firing. Sinon DÉCLARÉ.
#pragma once
#include <cstdint>

class Ecran {
 public:
  enum Style { NET, CINEMA, CAMESCOPE }; int style = CINEMA;
  void explosion(float distance, float rayon);
  void roquette() { t_[ROQUETTE] = 0; }                                       // le tireur a un lanceur sur l'épaule
  void maj(float dt, float temps, float pv, float vitesse, bool premiere, float lacet, float tangage, float fov, float ads);
  void parametres(float* v, const float* soleil) const;                       // u_visee[2] à [6] ; soleil : x y à l'écran, force
  float dLacet = 0, dTangage = 0, roulis = 0, dy = 0;                         // rad, m : secousses ajoutées à l'image, pas au tir
  float champ(float fov, float ads) const { return style == CAMESCOPE ? fov + (84 - 65) * (1 - ads) : fov; }
 private:
  enum { CHOC, TERRE, BLESSURE, MORT, ROQUETTE, NB }; float t_[NB] = {1e9f, 1e9f, 1e9f, 1e9f, 1e9f}, k_[NB] = {};
  float pv_ = -1, temps_ = 0, lacet_ = 0, tang_ = 0, fx_ = 0, fy_ = 0, pas_ = 0, sprint_ = 0, graine_ = 0, eclat_ = 0; bool neuf_ = true;
};

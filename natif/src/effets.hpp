// Effets : explosions, flammes de bouche, souffle arrière, impacts de terre, douilles. Affichage seul : rien ne revient au cœur.
// Durées, vitesses, tailles et cônes EXTRAITS des bibliothèques de particules de Crysis (Grenade_SCAR.soil, AssaultRifle.FY71_tp) ; dessin des particules : fs_particule.sc.
#pragma once
#include <functional>
#include <vector>
#include "rendu_armes.hpp"

class Effets {
 public:
  void init(); void shutdown();
  void explosion(Vec p, float rayon);
  void tir(const RenduArmes& A, int arme, const float* m, bool lanceur, bool poing);          // flamme et fumée à la bouche ; lanceur : souffle à la tuyère ; douille éjectée
  void chargeur(const RenduArmes& A, int arme, const float* m);                                // chargeur vide lâché : il tombe et reste au sol
  void nappe(Vec p, float rayon, bool feu, float age, float reste, float dt, const std::function<float(float, float)>& sol);   // à chaque image : flammes et fumée noire d'un Molotov, ou nuage d'un fumigène
  void vehicule(Vec p, float fumee, float flammes, float rayon, float dt);                     // à chaque image : moteur qui fume, véhicule ou chargement en feu
  void reflet(Vec p, float force);                                                             // éclat d'une lunette, une image
  void pas(float dt, const std::function<float(float, float)>& sol, RenduArmes& A, const float* oeil);
  void dessiner(bgfx::ViewId vue, const float* oeil, const std::function<void()>& uniformes);
  const float* lueurs() const { return lueur_; }                                                // u_lueur : les deux plus fortes
  int nombre() const { return int(p_.size()); } int douilles() const { return int(d_.size()); }
 private:
  enum Sorte { FLAMME, FUMEE, ETINCELLE, BOUCHE, ONDE, MOTTE };
  struct Particule { Vec p, v; float taille, croit, vie, t, air, poids, c[4], angle, tourne, etire; int sorte; float graine; };   // t < 0 : pas encore née ; poids : part de la pesanteur
  struct Douille { Vec p, v; float q[4], w[3]; float t, attente; int modele; bool posee; float chaleur; bool chargeur; Vec centre; };
  struct Inst { float a[4], b[4], c[4], d[4]; };
  struct Lueur { Vec p; float portee, t, vie, c[3]; bool explosion; }; std::vector<Lueur> l_; float lueur_[16] = {};
  float hasard(); Vec cone(Vec d, float degres); Particule& naitre(Sorte s, Vec p, Vec v, float taille, float vie, float attente = 0);
  std::vector<Particule> p_; std::vector<Douille> d_; uint32_t g_ = 0x9e3779b9u; bgfx::VertexBufferHandle vb_ = BGFX_INVALID_HANDLE; bgfx::ProgramHandle prog_ = BGFX_INVALID_HANDLE;
};

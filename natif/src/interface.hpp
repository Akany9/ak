// Interface propre au jeu, dessinée avec Dear ImGui : journal en français et mini-carte. LECTURE SEULE du cœur (g1/api.h).
#pragma once
#include <bgfx/bgfx.h>
#include <string>
#include <vector>

extern const char* const ORDRES[9];                          // même numérotation que g1_ordre
// Phrase du journal pour un événement du cœur (JSON déjà lu : voir evenements). `grave` : à montrer en rouge. Vide : rien à dire au joueur.
struct Evenement { std::string type, texte; bool grave = false; int de = -1, vers = -1, joueur = 0; float x = 0, y = 0, z = 0, r = 0, utilite = 0; };
std::vector<Evenement> evenements(const std::string& json);

// Mini-carte ronde orientée selon la vue, rayon 300 m : relief ombré et biomes, bâtiments, unités, nord.
class MiniCarte {
 public:
  void maj();                                                // relit le relief s'il a changé
  void dessiner(float cx, float cy, float rayon, const float* joueur, float lacet) const;
  void liberer();
 private:
  bgfx::TextureHandle t_ = BGFX_INVALID_HANDLE; int revision_ = -1, n_ = 0;
};

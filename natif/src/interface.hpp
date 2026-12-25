// Interface propre au jeu, dessinée avec Dear ImGui : journal en français et mini-carte. LECTURE SEULE du cœur (g1/api.h).
#pragma once
#include <wr/quick_cross_menu.hpp>
#include <bgfx/bgfx.h>
#include <string>
#include <vector>

void dessinerCroix(const wr::ui::QuickCrossState& s, float x, float y); void dessinerSac(bool* ouvert); extern bool ongletAtelier;   // contrôle : ouvre le sac sur l'atelier
extern const char* const ORDRES[10];                          // même numérotation que g1_ordre
// Phrase du journal pour un événement du cœur (JSON déjà lu : voir evenements). `grave` : à montrer en rouge. Vide : rien à dire au joueur.
struct Evenement { std::string type, texte; bool grave = false; int de = -1, vers = -1, joueur = 0; float x = 0, y = 0, z = 0, r = 0, utilite = 0, tnt = -1, sol = 0, cal = 0, d[3] = {}, l[3] = {}; int unite = -1, id = -1, genre = 0, effet = 0, surface = 0; std::string arme, nature, nom; };
std::vector<Evenement> evenements(const std::string& json);
void dessinerArmement(const float* vp, float largeur, float hauteur);   // véhicule armé : arme choisie, munitions, point d'impact calculé, accrochage infrarouge, vitesse, hauteur et facteur de charge

// Vue carte : limites et état des secteurs, contacts (écho inconnu « ? » ou identifié), frappes en route, retombées. vp : vue × projection.
class Theatre {
 public:
  void dessiner(const float* vp, float largeur, float hauteur, float (*sol)(float, float, const void*), const void* ctx);
  int divisionSous(float x, float y) const;                  // pixel de la vue ; 0 : aucune
  int choix = 0;                                             // division sélectionnée (identifiant de g1_divisions)
 private:
  struct Pion { int id; float x, y; }; std::vector<Pion> pions_;
  std::vector<float> bords_; const unsigned char* carte_ = nullptr;      // segments entre deux secteurs, repère du monde
};
std::string nomDivision(const float* d); std::string etatDivision(const float* d);   // une ligne de g1_divisions
std::string nomSecteur(int i); std::string etatPont(int i); std::string infrastructures(int bits);

// Mini-carte ronde orientée selon la vue, rayon 300 m : relief ombré et biomes, bâtiments, unités, nord.
class MiniCarte {
 public:
  void maj();                                                // relit le relief s'il a changé
  void dessiner(float cx, float cy, float rayon, const float* joueur, float lacet) const;
  void liberer();
 private:
  bgfx::TextureHandle t_ = BGFX_INVALID_HANDLE; int revision_ = -1, n_ = 0;
};

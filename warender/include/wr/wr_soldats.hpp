// wr_soldats : des personnages articulés à partir de l'état du jeu. Un pas prend position, cap, visée, état ; il rend 21 matrices par personnage
// (20 os et l'arme), prêtes pour un rendu par instances. LECTURE SEULE de la simulation : rien ne revient au cœur.
//
// Mouvements : mouvements.wrmv (clips Watch Dogs 2 recalés, écrits par g1_cuire_soldats). Sans ce fichier, une allure procédurale DÉCLARÉE.
// Corps : <modele>.wrpm (Warender Studio, même outil). Sans fichier, un mannequin articulé construit ici.
#pragma once
#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include <wr/wr_pose.hpp>

namespace wr::anim {
constexpr int OS_ARME = NB_OS, NB_MATRICES = NB_OS + 1, NB_LOD = 3;

struct SommetPerso {                                                          // 36 octets
  float p[3]; int8_t n[4]; float uv[2];
  uint8_t c[4];                                                               // rgb : multiplie la texture ; a : part de la couleur de la faction
  uint8_t os[4], poids[4];
};
struct Maillage { std::vector<SommetPerso> s; std::vector<uint32_t> i; };

// Construction de formes simples : mannequin, armes, casques et équipement.
struct Forme {
  Maillage m; uint32_t rgb = 0xffffff; uint8_t teinte = 0, os = 0; float uv[2] = {0, 0};
  void boite(Point centre, Point demi, Quat q = {}, float biseau = 0);
  void tube(Point a, Point b, float ra, float rb, int cotes = 10, float aplat = 1);       // bouts fermés ; aplat : écrase l'épaisseur (axe z)
  void tour(Point centre, const std::vector<std::array<float, 2>>& profil, int cotes, float sx = 1, float sz = 1);   // révolution autour de y : (rayon, hauteur)
  void triangle(Point a, Point b, Point c, Point na, Point nb, Point nc);
  void ajouter(const Maillage& o);
};

struct Modele {
  std::string nom; Armature a; Monde repos;                                   // sommets donnés dans cette pose
  float echelle = 1, cheville = 0, chevilleRef = 0;                           // hauteur du bassin : cheville + echelle × (cuisses du clip − chevilleRef)
  std::array<Maillage, NB_LOD> lod;
  int taille = 0; std::vector<uint8_t> couleur, normale;                      // atlas carré avec ses niveaux : BC1 et BC5 ; vide : couleurs des sommets seules
};
Modele mannequin();
Maillage maillageArme(const std::string& idArme);                             // repère de l'arme : canon +z, haut +y, origine à la poignée
bool lireModele(Modele& m, const std::vector<uint8_t>& o, std::string& erreur);
std::vector<uint8_t> ecrireModele(const Modele& m);

struct Tenue { Quat q; Point p, mainGauche; };                                // arme dans la main droite ; poignet gauche dans le repère de l'arme
struct Mouvement { std::string nom; int images = 1; float fps = 30, vitesse = 0; int cycles = 1; float phase = 0; std::vector<int16_t> d; };   // d : 20 quaternions, bassin, racine (x, z, lacet) par image
struct Mouvements {
  Armature a; Tenue tenue; std::vector<Mouvement> clips;
  int trouver(const std::string& nom) const;
  void lire(int clip, float image, bool boucle, PoseOs& p, Position* racine = nullptr) const;
};
constexpr size_t MOTS_MOUVEMENT = NB_OS * 4 + 6;
bool lireMouvements(Mouvements& m, const std::vector<uint8_t>& o, std::string& erreur);
std::vector<uint8_t> ecrireMouvements(const Mouvements& m);
void mesurerCycles(const Armature& a, Mouvement& m);                          // foulées d'une boucle et phase du pied gauche, MESURÉES sur les chevilles

struct EntreeSoldat {
  float x = 0, y = 0, z = 0, lacet = 0, tangage = 0, pv = 100;
  float recharge = 0, lancer = 0;                                             // s restantes ; lancer > 0 : bras armé
  bool mort = false, accroupi = false, vise = false, arme = true, peur = false;   // peur : civil recroquevillé
};
struct Reglages {                                                             // DÉCLARÉS
  float lissage = 18, reponse = 8, torsionMax = 1.2f, abaisse = 0.22f;        // 1/s ; 1/s ; rad ; m
};

class Soldat {
 public:
  explicit Soldat(uint32_t graine = 0) : graine_(graine) {}
  // Avance et écrit NB_MATRICES matrices 3 × 4 par lignes, dans le repère de l'entrée. echelle > 1 : vue de la carte.
  void pas(float dt, const EntreeSoldat& e, const Modele& m, const Mouvements* mv, float echelle, float* matrices, const Reglages& r = {});
  Point position() const { return ou_; }
  float lacet() const { return lacet_; }
  const Monde& monde() const { return monde_; }                               // repère du personnage, au sol
 private:
  void vivant(float dt, const EntreeSoldat& e, const Mouvements& mv, const Reglages& r, PoseOs& p);
  void procedural(float dt, const EntreeSoldat& e, const Modele& m, const Reglages& r, PoseOs& p);
  uint32_t graine_; bool vu_ = false; Point ou_, vitesse_; float lacet_ = 0, virage_ = 0, phase_ = 0, vise_ = 0, accroupi_ = 0, jambes_ = 0, temps_ = 0, pv_ = 100, choc_ = 1, mort_ = -1, geste_ = 0, rechargeMax_ = 0, main_ = 1;
  int gesteClip_ = -1, mortClip_ = -1; float gesteT_ = 0; bool recule_ = false; PoseOs derniere_; Monde monde_;
};
}  // namespace wr::anim

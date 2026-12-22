// wr_soldats : des personnages articulés à partir de l'état du jeu. Un pas prend position, cap, visée, état ; il rend 21 matrices par personnage
// (20 os et l'arme), prêtes pour un rendu par instances. LECTURE SEULE de la simulation : rien ne revient au cœur.
//
// Mouvements : mouvements.wrmv (écrit par g1_cuire_soldats) : clips Watch Dogs 2 ; en option, jambes de PES 2019 et mur de MGS2. Sans ce fichier, une allure procédurale DÉCLARÉE.
// Corps : <modele>.wrpm (Warender Studio, même outil). Sans fichier, un mannequin articulé construit ici.
#pragma once
#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include <wr/anim_scheduler.hpp>
#include <wr/body_masks.hpp>
#include <wr/contextual_blend.hpp>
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
  int pes[4][4] = {{-1, -1, -1, -1}, {-1, -1, -1, -1}, {-1, -1, -1, -1}, {-1, -1, -1, -1}}, nPes[4] = {}, mur = -1, saut[2] = {-1, -1};   // avant, arrière, vers +x, vers −x : allures par vitesse croissante ; dos au mur
  bool jambesPes() const { return nPes[0] && nPes[1] && nPes[2] && nPes[3]; }
  void ranger();                                                              // retrouve ces clips par leur nom
  void lire(int clip, float image, bool boucle, PoseOs& p, Position* racine = nullptr) const;
};
constexpr size_t MOTS_MOUVEMENT = NB_OS * 4 + 6;
bool lireMouvements(Mouvements& m, const std::vector<uint8_t>& o, std::string& erreur);
std::vector<uint8_t> ecrireMouvements(const Mouvements& m);
void mesurerCycles(const Armature& a, Mouvement& m, Point sens = {0, 0, 1});                          // foulées d'une boucle et phase du pied gauche, MESURÉES sur les chevilles

struct EntreeSoldat {
  float x = 0, y = 0, z = 0, lacet = 0, tangage = 0, pv = 100;
  float recharge = 0, lancer = 0;                                             // s restantes ; lancer > 0 : bras armé
  float stress = 0, mur = 0; Alertness alerte = Alertness::Calm; bool adosse = false;   // mur : cap qui tourne le dos au mur, quand adosse
  float saut = 0, sautCap = 0, sautAvant = VAULT_BEFORE_M; bool sautCourse = false, radio = false;   // franchissement : avancement (0 : aucun), cap, distance du départ à l'obstacle
  bool mort = false, accroupi = false, vise = false, arme = true, peur = false;   // peur : civil recroquevillé
};
struct Reglages {                                                             // DÉCLARÉS
  float lissage = 18, reponse = 8, torsionMax = 1.2f, abaisse = 0.22f;        // 1/s ; 1/s ; rad ; m
  bool circonstances = true, pes = true, buste = true, pieds = true; float fondu = 0.16f;   // circonstances fausses : tous les fondus linéaires et de cette durée (comparaison)
  float contact = 0.12f;                                                      // m : au plus, vers le mur quand il s'adosse (affichage seul)
};

class Soldat {
 public:
  explicit Soldat(uint32_t graine = 0) : graine_(graine) {}
  // Avance et écrit NB_MATRICES matrices 3 × 4 par lignes, dans le repère de l'entrée. echelle > 1 : vue de la carte.
  void pas(float dt, const EntreeSoldat& e, const Modele& m, const Mouvements* mv, float echelle, float* matrices, const Reglages& r = {});
  Point position() const { return ou_; }
  float lacet() const { return lacet_; }
  HandPair mains() const { return mains_; }
  const Monde& monde() const { return monde_; }                               // repère du personnage, au sol
 private:
  void verrouiller(float dt, const Modele& m, float cap, PoseOs& p); void fondus(float dt, const EntreeSoldat& e, float v, const Reglages& r); float jambesPes(const Mouvements& M, float vm, PoseOs& p);
  void vivant(float dt, const EntreeSoldat& e, const Mouvements& mv, const Reglages& r, PoseOs& p);
  void procedural(float dt, const EntreeSoldat& e, const Modele& m, const Reglages& r, PoseOs& p);
  bool sauter(float dt, const EntreeSoldat& e, const Modele& m, const Mouvements* M, PoseOs& p); void calerSaut(float dt, const EntreeSoldat& e, const Mouvements* M);
  float saut_ = 0, sautDerniere_ = 0, sautCap_ = 0, sautDist_ = 0; Point sautPoint_; Fade fSaut_; HandPair mains_;
  uint32_t graine_; bool vu_ = false; Point ou_, vitesse_; float lacet_ = 0, virage_ = 0, phase_ = 0, vise_ = 0, accroupi_ = 0, adosse_ = 0, jambes_ = 0, temps_ = 0, pv_ = 100, choc_ = 1, mort_ = -1, geste_ = 0, rechargeMax_ = 0, main_ = 1;
  int gesteClip_ = -1, mortClip_ = -1; float gesteT_ = 0; bool recule_ = false; PoseOs derniere_; Monde monde_;
  Stance posture_ = Stance::Calm; Fade fVise_, fAccroupi_, fMur_, fGeste_, fMain_; float sens_ = 0, sensDe_ = 0, sensT_ = 1, sensDuree_ = 0.12f, mur_ = 0, mortDuree_ = 0.15f, vAvant_ = 0, accel_ = 0; BlendCurve sensCourbe_ = BlendCurve::Linear, mortCourbe_ = BlendCurve::Linear; Buste buste_;
  int pole_ = 0, poleAvant_ = 0; float poleT_ = 1; struct Pied { bool tenu = false; float poids = 0; Point monde, brut; } pied_[2];   // allure du moment et celle qu'on quitte ; pieds verrouillés
};
}  // namespace wr::anim

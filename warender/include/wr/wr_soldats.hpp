// wr_soldats : des personnages articulés à partir de l'état du jeu. Un pas prend position, cap, visée, état ; il rend 45 matrices par personnage
// (20 os, l'arme, 20 phalanges, 4 relais de torsion des avant-bras), prêtes pour un rendu par instances. LECTURE SEULE de la simulation : rien ne revient au cœur.
//
// Mouvements : mouvements.wrmv (écrit par g1_cuire_soldats) : clips Watch Dogs 2 ; en option, jambes de PES 2019 et mur de MGS2. Sans ce fichier, une allure procédurale DÉCLARÉE.
// Corps : <modele>.wrpm (Warender Studio, même outil). Sans fichier, un mannequin articulé construit ici.
#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include <wr/vehicle_anim.hpp>
#include <wr/anim_scheduler.hpp>
#include <wr/body_masks.hpp>
#include <wr/lift_blend.hpp>
#include <wr/sling_blend.hpp>
#include <wr/melee.hpp>
#include <wr/contextual_blend.hpp>
#include <wr/weapon_handling.hpp>
#include <wr/wr_pose.hpp>

namespace wr::anim {
constexpr int OS_ARME = NB_OS, NB_PHALANGES = 20, OS_DOIGTS = NB_OS + 1, OS_TORSION = OS_DOIGTS + NB_PHALANGES, NB_MATRICES = OS_TORSION + 4, NB_LOD = 3;
constexpr int osDoigt(int main, int doigt, int bout) { return OS_DOIGTS + main * 10 + doigt * 2 + bout; }   // main : 0 gauche ; doigt : 0 pouce à 4 auriculaire ; bout : 0 base
constexpr int osTorsion(int main, int relais) { return OS_TORSION + main * 2 + relais; }   // relais 0 : la moitié de la torsion du poignet ; 1 : toute
struct Phalange { Point pivot, plier, opposer; };                             // dans la pose de repos du modèle ; axes nuls : le corps n'a pas ce doigt, il suit la main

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
  std::array<Phalange, NB_PHALANGES> doigts{}; bool aDoigts() const { return norme(doigts[2].plier) > 0.5f; }
  std::array<Maillage, NB_LOD> lod;
  int taille = 0; std::vector<uint8_t> couleur, normale;                      // atlas carré avec ses niveaux : BC1 et BC5 ; vide : couleurs des sommets seules
};
Modele mannequin();
Maillage maillageArme(const std::string& idArme);                             // repère de l'arme : canon +z, haut +y, origine à la poignée
bool lireModele(Modele& m, const std::vector<uint8_t>& o, std::string& erreur);
std::vector<uint8_t> ecrireModele(const Modele& m);

// Poignet : écart à la pose neutre (main dans l'axe de l'avant-bras), en radians. flexion > 0 vers la paume ; deviation > 0 vers l'auriculaire ; torsion autour de l'avant-bras.
struct Poignet { float flexion = 0, deviation = 0, torsion = 0; };
struct LimitesPoignet { float flexion = 1.31f, extension = 1.13f, radiale = 0.35f, ulnaire = 0.55f, torsion = 1.40f; };   // 75, 65, 20, 31 et 80° : amplitudes articulaires courantes chez l'adulte
Poignet poignet(const Modele& m, const Monde& w, int main);                  // main : 0 gauche, 1 droite
float roulis(const Modele& m, const Monde& w, int main, int haut, float* pli = nullptr);   // écart au plan du coude, rad ; haut : 1 pour le bras ; pli : sinus de la flexion du coude
Quat mainPour(const Modele& m, const Monde& w, int main, Poignet a);         // rotation de la main, repère du personnage
Poignet borner(Poignet a, const LimitesPoignet& l = {});
// Peau : le poids d'un sommet sur l'avant-bras passe aux relais selon sa place entre coude (aucune torsion) et poignet (toute).
inline void torsader(std::array<float, NB_MATRICES>& poids, Point p, const Monde& repos, int main) {
  const size_t a = main ? AVANT_BRAS_D : AVANT_BRAS_G; const float w = poids[a]; if (w <= 0) return; const Point d = repos.p[a + 1] - repos.p[a]; const float t = std::clamp(dot(p - repos.p[a], d) / dot(d, d), 0.f, 1.f) * 2, f = t < 1 ? t : t - 1;
  poids[a] = t < 1 ? w * (1 - f) : 0; poids[size_t(osTorsion(main, 0))] += t < 1 ? w * f : w * (1 - f); if (t >= 1) poids[size_t(osTorsion(main, 1))] += w * f;
}
// Bretelle d'une arme au dos : ressort amorti. Raideur 65, amortissement 10, écart de 0,22 rad au plus, cible −accélération × 0,015.
inline constexpr float SLING_DAMPING = 10, SLING_MAX = 0.22f, SLING_PULL = 0.015f, BOLT_S = 1.15f;   // BOLT_S : manœuvre d'un verrou, DÉCLARÉ
inline float gesteVerrou(float t) { const auto f = [](float x) { x = std::clamp(x, 0.f, 1.f); return x * x * (3 - 2 * x); }; return f((t - 0.38f) / 0.18f) - f((t - 0.6f) / 0.18f); }   // ouverture de la culasse selon l'avancement du geste
struct Tenue { Quat q; Point p, mainGauche; };                                // arme dans la main droite ; poignet gauche dans le repère de l'arme
struct Mouvement { std::string nom; int images = 1; float fps = 30, vitesse = 0; int cycles = 1; float phase = 0; std::vector<int16_t> d, main; };   // d : 20 quaternions, bassin, racine (x, z, lacet) par image ; main : maniement d'une arme, vide sinon (MOTS_MAIN par image)
struct Maniement { Point paume, normale, doigts, arme; Quat armeQ; float libre = 0; };   // main gauche dans le repère de l'arme : creux, vers où il regarde, direction des doigts ; libre (0 à 1) : la main droite n'est pas à la poignée, l'arme suit alors sa propre trajectoire : place comptée depuis le poignet droit, axes de la poitrine
struct Mouvements {
  Armature a; Tenue tenue; std::vector<Mouvement> clips;
  int trouver(const std::string& nom) const;
  int pes[4][4] = {{-1, -1, -1, -1}, {-1, -1, -1, -1}, {-1, -1, -1, -1}, {-1, -1, -1, -1}}, nPes[4] = {}, mur = -1, saut[2] = {-1, -1}, cac[melee::NB_MOVES][2] = {{-1, -1}, {-1, -1}, {-1, -1}, {-1, -1}, {-1, -1}, {-1, -1}};   // avant, arrière, vers +x, vers −x : allures par vitesse croissante ; dos au mur
  int veh[size_t(veh::Move::Count)], assis[size_t(veh::Seat::Count)]; Point vehBassin[size_t(veh::Move::Count)], assisBassin[size_t(veh::Seat::Count)];   // autour des véhicules, −1 : absent ; milieu des hanches une fois assis
  int man[handling::NB_FAMILIES][handling::NB_ACTS] = {};                     // gestes de Ghost Recon, −1 : absent
  float prise[handling::NB_FAMILIES][handling::NB_ACTS] = {}, prisEcart[handling::NB_FAMILIES][handling::NB_ACTS] = {};   // rechargements : image où la main gauche passe au plus près du chargeur encore en place, et à quelle distance (MESURÉ)
  Maniement maniement(int clip, float image) const;
  bool jambesPes() const { return nPes[0] && nPes[1] && nPes[2] && nPes[3]; }
  void ranger();                                                              // retrouve ces clips par leur nom
  void lire(int clip, float image, bool boucle, PoseOs& p, Position* racine = nullptr) const;
};
constexpr size_t MOTS_MOUVEMENT = NB_OS * 4 + 6, MOTS_MAIN = 17;
bool lireMouvements(Mouvements& m, const std::vector<uint8_t>& o, std::string& erreur);
std::vector<uint8_t> ecrireMouvements(const Mouvements& m);
void mesurerCycles(const Armature& a, Mouvement& m, Point sens = {0, 0, 1});                          // foulées d'une boucle et phase du pied gauche, MESURÉES sur les chevilles

// Une main et sa prise sur un tube, calculées sur le maillage de ce corps-ci, dans la pose de repos.
struct MesuresMain { bool fait = false; Point devant, normale, pouce; float creux = 0.09f, paume = 0.012f; std::array<float, 10> demi{}, bout{}; std::array<Point, 10> sens{}; };   // axes de la main ; creux : du poignet au tube ; paume : son épaisseur à cet endroit ; demi-épaisseur, longueur et sens des phalanges
struct Saisie { Point creux, axe, devant; FingerAngles doigts{}; float ecart = 0; };   // où passe l'axe du tube (depuis le poignet) et son sens, vers le pouce ; du poignet vers les doigts, perpendiculaire au tube ; phalanges au contact ; ecart : pire distance d'un bout de doigt au tube, m
MesuresMain mesurerMain(const Modele& m, int main);
Saisie saisir(const Modele& m, int main, const MesuresMain& mesures, float r, float biais, bool jante = true);   // biais : le tube traverse la paume de travers, rad (> 0 : plus loin du poignet côté pouce) ; jante : pouce le long du volant, sinon autour de la poignée

struct EntreeSoldat {
  float x = 0, y = 0, z = 0, lacet = 0, tangage = 0, pv = 100;
  float recharge = 0, lancer = 0;                                             // s restantes ; lancer > 0 : bras armé
  float stress = 0, mur = 0; Alertness alerte = Alertness::Calm; bool adosse = false;   // mur : cap qui tourne le dos au mur, quand adosse
  float saut = 0, sautCap = 0, sautAvant = VAULT_BEFORE_M; bool sautCourse = false, radio = false, poing = false; uint8_t soin = 0;   // poing : arme de poing en main ; soin : 1 se panse, 2 mange
  // franchissement : avancement (0 : aucun), cap, distance du départ à l'obstacle
  uint8_t cac = 0; bool cacVictime = false; float cacT = 0, cacX = 0, cacZ = 0, cacCap = 0;   // corps à corps : wr::melee::Move, temps, scène commune ; un mort garde la sienne
  // véhicule : wr::veh::Move et son temps (< 0 : il en fait le tour, à pied), wr::veh::Seat ; hanches sur le siège et cap du véhicule ; où vont les mains : volant (centre, axe vers lui, rayon ; axe nul : guidon) et son angle, ou coffre
  uint8_t vehGeste = 0, vehPosture = 0; float vehT = 0, vehCap = 0, volantAngle = 0, volantR = 0; Point siege, volant, volantAxe, vehMain;
  float volantTube = 0.013f, volantPrise = 0.49f; Point poigneeD; std::array<Point, 2> poigneeSens{};   // rayon du boudin (ou de la poignée) et angle de prise ; guidon : volant est la poignée gauche, poigneeD la droite, sens de chacune vers son bout
  bool mort = false, accroupi = false, vise = false, arme = true, peur = false;   // peur : civil recroquevillé
  float couche = 0; bool atelier = false;                                     // 0 à 1 : à plat ventre ; atelier : il travaille des deux mains, accroupi
  int tirs = 0; uint8_t verrou = 0; float course = 0; Point puits, levier;    // coups partis depuis l'image précédente ; 1 : verrou, 2 : pompe, 3 : arme qu'on casse ; recul de la culasse, m ; puits du chargeur (nul : inconnu) et levier d'armement, repère de l'arme
  int dosId = -1; bool dosPoing = false; float dosRaideur = 65;               // arme portée au dos ou à l'étui ; raideur de sa bretelle (tubes lourds : moins)
  float leve = 0;                                                             // caisse ramassée (avancement, 0 à 1) ou reposée (−1 à 0) ; 0 : portée, ou rien
  bool leveVehicule = false; Point leveOu;                                    // au bord d'un véhicule : milieu du dessous de la caisse, repère de l'entrée
  float leveS = 1.5f, caisseKg = 10, caisseLoin = 0.5f;                       // durée du geste, s ; masse ; distance de son bord proche au centre de l'homme, m
  Point caisse;                                                               // caisse portée à deux bras : largeur, hauteur, profondeur, m ; nulle : aucune (l'arme est alors au dos : arme = false)
  int armeId = -1; handling::Family famille = handling::Family::Rifle; bool vide = false; float change = 0, armeKg = 4.2f, dosKg = 4.2f; bool bretelleRapide = false;   // quelle arme, et de quelle sorte ; vide : chargeur vide ou arme enrayée ; change : s avant d'en tenir une autre ; armeKg, dosKg : masses de celle des mains et de celle du dos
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
  // Pièces de l'arme en main, matrices 3 × 4 du monde. chargeur : 0 en place, 1 absent, 2 dans la main gauche (chargeurM) ; culasse : part de sa course ; neuf : le chargeur montré est celui qui arrive. caisseM : caisse portée, origine au milieu de son fond, sa face avant (z) vers le porteur. Bretelles de l'arme en main et de celle du dos : passe, 0 elle pend sous l'arme, 1 elle est sur l'épaule ; tient : part de la main gauche dessus ; mainM : cette main, origine dans la paume.
  struct Pieces { int chargeur = 0; float culasse = 0; bool dos = false, neuf = false, caisse = false; float caisseM[12] = {}; float chargeurM[12] = {}, dosM[12] = {}, torse[12] = {}; float passe[2] = {}, tient[2] = {}, mainM[12] = {}; }; const Pieces& pieces() const { return pieces_; } Pieces& pieces() { return pieces_; }
  HandPair mains() const { return mains_; } Poignet poignetDe(int main) const { return poignet_[main]; }
  const LiftBlend& geste() const { return porte_; }
  const SlingBlend& bretelle(int k) const { return sang_[k]; }                // 0 : l'arme en main, 1 : celle du dos
  Point penche() const { return penche_; }                                    // de combien la tête a bougé parce qu'il se baisse, axes du monde
  const Monde& monde() const { return monde_; }                               // repère du personnage, au sol
 private:
  void verrouiller(float dt, const Modele& m, float cap, PoseOs& p); void fondus(float dt, const EntreeSoldat& e, float v, const Reglages& r); float jambesPes(const Mouvements& M, float vm, PoseOs& p);
  void changerCorps(PoseOs& p, bool debut);
  void vivant(float dt, const EntreeSoldat& e, const Mouvements& mv, const Reglages& r, PoseOs& p);
  void procedural(float dt, const EntreeSoldat& e, const Modele& m, const Reglages& r, PoseOs& p);
  bool sauter(float dt, const EntreeSoldat& e, const Modele& m, const Mouvements* M, PoseOs& p); void calerSaut(float dt, const EntreeSoldat& e, const Mouvements* M);
  bool luttant(float dt, const EntreeSoldat& e, const Mouvements* M, PoseOs& p); float rampe_ = 0; int cacClip_ = -1; float cacT_ = 0, cacErrCap_ = 0, dos_ = 0; Point cacErr_; Fade fCac_; PoseOs cacPose_, cacAvant_;
  bool embarquer(float dt, const EntreeSoldat& e, const Modele& m, const Mouvements* M, float k, Point avant, float cap0, PoseOs& p); void mainsVehicule(float dt, const EntreeSoldat& e, const Modele& m, PoseOs& p);   // wr_soldats_vehicules.cpp
  int vehCle_ = -1; float vehT_ = 0, vehBoucle_ = 0, vehErrCap_ = 0, vehSol_ = 0, vehMains_ = 0; std::array<MesuresMain, 2> saisie_{}; std::array<FingerAngles, 2> vehDoigts_{}, vehBut_{}; std::array<float, 2> vehBiaisPris_{}; std::array<float, 2> vehBiais_{0.2f, 0.2f}, vehCoude_{}; std::array<float, 2> vehTient_{}, vehReprend_{-1.f, -1.f}, vehDe_{}, vehVers_{}; bool vehSaisi_ = false; Point vehErr_, vehSiege_, vehCible_; Fade fVeh_; PoseOs vehPose_, vehAvant_;
  float saut_ = 0, sautDerniere_ = 0, sautCap_ = 0, sautDist_ = 0; Point sautPoint_; Fade fSaut_; HandPair mains_;
  uint32_t graine_; bool vu_ = false; Point ou_, vitesse_; float lacet_ = 0, virage_ = 0, phase_ = 0, vise_ = 0, accroupi_ = 0, adosse_ = 0, jambes_ = 0, temps_ = 0, pv_ = 100, choc_ = 1, mort_ = -1, geste_ = 0, rechargeMax_ = 0, main_ = 1, poing_ = 0, soin_ = 0, loin_ = 0.5f, dosPris_ = 1; bool arme_ = true; std::array<Quat, 6> ecartBras_{}, finBras_{}, trajetBras_{}; PoseOs finCorps_, ecartCorps_; float corpsPris_ = 1, peur_ = 0; Point caisse_, penche_, hisse_; LiftBlend porte_; SlingBlend sang_[2]; SlingStyle styleB_ = SLING_STAND; float echange_ = 0, presse_ = 0, tenueB_ = 1, gelB_ = 0; Quat tenueQ_, vueQ_; Point tenueP_, vueP_; std::array<Quat, 6> trajetB_[2]{}; std::array<Quat, 3> trajetFil_[2]{}; Point bord_; float creux_ = 1, penchant_ = 1, tend_ = 0; bool auBord_ = false; uint8_t soinQuoi_ = 1; std::array<FingerAngles, 2> doigts_{}; Poignet poignet_[2];
  int gesteClip_ = -1, mortClip_ = -1, armeId_ = -1; float gesteT_ = 0, sortir_ = 0, changeMax_ = 0, gesteFondu_ = 1; PoseOs gestePose_, gesteDe_, brasFin_, brasDe_; float brasFondu_ = 1; bool recule_ = false; PoseOs derniere_; Monde monde_;
  Stance posture_ = Stance::Calm; Fade fVise_, fAccroupi_, fMur_, fGeste_, fMain_; float sens_ = 0, sensDe_ = 0, sensT_ = 1, sensDuree_ = 0.12f, mur_ = 0, mortDuree_ = 0.15f, vAvant_ = 0, accel_ = 0; BlendCurve sensCourbe_ = BlendCurve::Linear, mortCourbe_ = BlendCurve::Linear; Buste buste_;
  Pieces pieces_; float recul_ = 0, reculV_ = 0, cycle_ = 9, verrouT_ = 9, balance_[2] = {}, balanceV_[2] = {};   // recul ; s depuis le dernier coup ; geste du verrou ; ballant de l'arme au dos (rad)
  int pole_ = 0, poleAvant_ = 0; float poleT_ = 1; struct Pied { bool tenu = false; float poids = 0; Point monde, brut; } pied_[2];   // allure du moment et celle qu'on quitte ; pieds verrouillés
};
}  // namespace wr::anim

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
#include <span>
#include <string>
#include <vector>

#include <wr/vehicle_anim.hpp>
#include <wr/anim_scheduler.hpp>
#include <wr/body_masks.hpp>
#include <wr/lift_blend.hpp>
#include <wr/reload_plan.hpp>
#include <wr/sling_blend.hpp>
#include <wr/melee.hpp>
#include <wr/body_hull.hpp>
#include <wr/contextual_blend.hpp>
#include <wr/corner.hpp>
#include <wr/fallen.hpp>
#include <wr/hit_reaction.hpp>
#include <wr/getup.hpp>
#include <wr/weapon_grip.hpp>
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

struct MesuresMain { bool fait = false; Point devant, normale, pouce; float creux = 0.09f, paume = 0.012f; std::array<float, 10> demi{}, bout{}; std::array<Point, 10> sens{}; };   // axes de la main ; creux : du poignet au tube ; paume : son épaisseur à cet endroit ; demi-épaisseur, longueur et sens des phalanges
struct Modele {
  std::string nom; Armature a; Monde repos;                                   // sommets donnés dans cette pose
  float echelle = 1, cheville = 0, chevilleRef = 0;                           // hauteur du bassin : cheville + echelle × (cuisses du clip − chevilleRef)
  std::array<Phalange, NB_PHALANGES> doigts{}; bool aDoigts() const { return norme(doigts[2].plier) > 0.5f; }
  std::array<Maillage, NB_LOD> lod;
  std::array<MesuresMain, 2> mains;                                           // mesurées au chargement
  Gabarit gabarit;                                                            // enveloppe du corps, mesurée au chargement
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
// Épaule et coude, rad, dans le repère de la poitrine. recul : bras derrière le plan du dos ; croise : bras en travers de la poitrine ; rotation : du bras sur lui-même, positive vers l'extérieur, comptée depuis le bras pendant, coude plié devant ; coude : flexion.
struct Bras3 { float recul = 0, croise = 0, rotation = 0, leve = 0, coude = 0; };
struct LimitesBras { float recul = 0.87f, croise = 0.79f, interne = 1.66f, externe = 1.57f, coude = 2.72f; };   // 50, 45, 95, 90 et 155° : amplitudes courantes chez l'adulte, omoplate comprise
Bras3 articulation(Quat poitrine, Point bras, Point avantBras, int main); float butee(const Bras3& a, const LimitesBras& l = {});   // poitrine : rotation depuis le repos ; butee : dépassement cumulé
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
  std::vector<int> muretEntre[2], muretSort[2];                               // derrière un muret : 0 le mur à sa droite, 1 à sa gauche ; muret : l'attente, avec arme et mains nues
  int pes[4][4] = {{-1, -1, -1, -1}, {-1, -1, -1, -1}, {-1, -1, -1, -1}, {-1, -1, -1, -1}}, nPes[4] = {}, mur = -1, murGlisse[2] = {-1, -1}, rampe[2] = {-1, -1}, coin[2][5] = {{-1, -1, -1, -1, -1}, {-1, -1, -1, -1, -1}}, muret[2][2] = {{-1, -1}, {-1, -1}}, saut[2] = {-1, -1}, cac[melee::NB_MOVES][2] = {{-1, -1}, {-1, -1}, {-1, -1}, {-1, -1}, {-1, -1}, {-1, -1}};   // avant, arrière, vers +x, vers −x : allures par vitesse croissante ; dos au mur
  std::vector<float> capFin; bool tournants = false; std::vector<float> leve, appui;   // de combien relever chaque foulée pour que le pied en appui soit au sol, m ; à quelle vitesse ce pied recule vraiment, par rapport à celle du clip (MESURÉS)
                           // de combien chaque départ tourne (rad, EXTRAIT)
  std::vector<int> voltes; std::vector<float> sommet;                         // demi-tours et virages lancés ; image à mi-virage (où il rebrousse), −1 pour les autres clips
  Position racine(int clip, float image) const; float devers(int clip, float image) const; float chemin(int clip, float image) const; std::vector<std::vector<float>> chemins;   // chemin : m parcourus depuis la mi-virage, négatifs avant
  std::vector<int> departs, arrets[2], paniques[2]; std::vector<float> relais;                                       // clips qui avancent vraiment (racine), chacun avec son miroir ; arrêts : vers l'avant, à reculons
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
struct Saisie { Point creux, axe, devant; FingerAngles doigts{}; float ecart = 0; };   // où passe l'axe du tube (depuis le poignet) et son sens, vers le pouce ; du poignet vers les doigts, perpendiculaire au tube ; phalanges au contact ; ecart : pire distance d'un bout de doigt au tube, m
MesuresMain mesurerMain(const Modele& m, int main);
constexpr float SANGLE_L = 0.028f, SANGLE_E = 0.002f;                         // largeur et épaisseur de la sangle, m : celles du ruban dessiné, DÉCLARÉES
struct Bloc { Point c, demi; Quat q; };                                       // un objet tenu, en boîte : centre depuis le poignet, demi-côtés, orientation ; axes de la main au repos
FingerAngles tenir(const Modele& m, int main, std::span<const Bloc> objets, const FingerAngles& depart, float* ecart = nullptr);   // chaque doigt se ferme jusqu'à toucher l'objet ; ecart : ce qui reste entre l'objet et le pouce ou l'index, m
FingerAngles doigtsPlats(const Modele& m, int main);                          // main ouverte, doigts tendus dans le plan de la paume, d'après ses propres os
FingerAngles plaquer(const Modele& m, int main, const Bloc& boite, float chair, float* ecart = nullptr);   // main à plat contre une boîte ; chair : m de pulpe écrasée
Saisie saisir(const Modele& m, int main, const MesuresMain& mesures, float r, float biais, bool jante = true);   // biais : le tube traverse la paume de travers, rad (> 0 : plus loin du poignet côté pouce) ; jante : pouce le long du volant, sinon autour de la poignée

struct Membre { Point a, b; float r; }; constexpr int MEMBRES_GISANT = 6;                 // un mort, vu par les pieds des autres : tronc, tête, cuisses, jambes, en capsules, monde, m
struct EntreeSoldat {
  float x = 0, y = 0, z = 0, lacet = 0, tangage = 0, pv = 100;
  bool civil = false;                                                        // un passant garde sa marche de passant
  struct Marches { int n = 0; float giron = 0.3f, hauteur = 0.2f, u = 0, y = 0; Point sens{0, 0, 1}; float haut(float u) const; } marches;   // escalier à sa portée : nombre de marches (0 : aucun), profondeur et hauteur de l'une, où il en est depuis la première, m, sa hauteur au-dessus du palier du bas, sens de la montée
  float libre = 1e9f, bout = 0.45f;                                          // m entre l'axe de son corps et le premier mur ou battant, dans la direction du canon ; de la poignée de l'arme à la bouche
  const Membre* gisants = nullptr; int nGisants = 0;                         // les corps à terre à sa portée : il les enjambe, son pied ne se pose pas dessus
  Point pente;                                                                // montée du sol par mètre vers x et vers z ; nulle : plat
  float recharge = 0, lancer = 0;                                             // s restantes ; lancer > 0 : bras armé
  float stress = 0, mur = 0; Alertness alerte = Alertness::Calm; bool adosse = false; uint8_t muret = 0; int8_t coin = 0; float guet = 0;   // coin : adossé, de quel côté le mur s'arrête (1 sa gauche, -1 sa droite) ; guet : s depuis qu'il s'y penche ; mur : cap qui tourne le dos au mur, quand adosse ou muret ; muret : accroupi contre un obstacle bas, 1 le mur à sa droite, 2 à sa gauche
  uint8_t battant = 0; float battantPrise = 0; bool battantMain = false; Point battantOu, battantN, battantD;   // main sur une porte ou une portière : 1 ouvre, 2 ferme, 3 pousse de l'épaule, 4 et 5 : ouvre et referme sa portière en montant ou en descendant ; 6 la referme du dehors, de la semelle (0 : rien) ; s avant le contact ; elle tient encore ; poignée, sens de la poussée et des doigts, monde
  float saut = 0, sautCap = 0, sautAvant = VAULT_BEFORE_M; bool sautCourse = false, radio = false, poing = false; uint8_t soin = 0;   // poing : arme de poing en main ; soin : 1 se panse, 2 mange
  // franchissement : avancement (0 : aucun), cap, distance du départ à l'obstacle
  uint8_t projete = 0; float projT = 0, projDuree = 1, projHaut = 0, projCap = 0;   // corps lancé : 1 projeté (un vivant se relève ensuite), 2 bousculé ; temps, durée du vol, hauteur atteinte, cap du vol
  uint8_t touche = 0; Point toucheOu, toucheSens; float toucheN = 0, masse = 72, boite = 0;   // coup reçu à l'instant et qui ne l'a pas mis à terre : 1 tête, 2 torse, 3 bras, 4 jambe ; point de contact depuis ses pieds et sens, monde ; N·s ; kg ; boite : jambe blessée, 0 à 1
  uint8_t sol = 0; float solT = 0;                                            // il se relève : wr::getup::Side, ce qui touche le sol ; s dans le clip. x, z, lacet sont alors ceux du départ du clip (releve)
  uint8_t cac = 0; bool cacVictime = false; float cacT = 0, cacX = 0, cacZ = 0, cacCap = 0, cacSol = 0; const Modele* cacAutre = nullptr; uint8_t cacLibre = 0; const float* cacCorps = nullptr;   // corps à corps : wr::melee::Move, temps, scène commune ; un mort garde la sienne ; cacLibre : l'autre n'est pas dans la scène, il fait ce qu'il veut (2 : le coup va porter) ; cacCorps : ses matrices de l'image d'avant ; cacAutre, cacSol : le corps de l'autre et la hauteur de ses pieds (nul : inconnu, les coups ne s'ajustent pas)
  // véhicule : wr::veh::Move et son temps (< 0 : il en fait le tour, à pied), wr::veh::Seat ; hanches sur le siège et cap du véhicule ; où vont les mains : volant (centre, axe vers lui, rayon ; axe nul : guidon) et son angle, ou coffre
  uint8_t vehGeste = 0, vehPosture = 0; float vehT = 0, vehCap = 0, volantAngle = 0, volantR = 0, plafond = 1e9f; Point siege, volant, volantAxe, vehMain, seuil, seuilDehors; bool parPortiere = false; bool garniture = false; Point garnitureOu, garnitureN;   // la portière à côté de lui : un point de sa face intérieure, et le sens de l'habitacle
 
  float volantTube = 0.013f, volantPrise = 0.49f; Point poigneeD; std::array<Point, 2> poigneeSens{};   // rayon du boudin (ou de la poignée) et angle de prise ; guidon : volant est la poignée gauche, poigneeD la droite, sens de chacune vers son bout
  bool regard = false;                                                        // vue par ses yeux : le corps suit le regard sans retard, sinon le joueur verrait l'intérieur de son épaule
  bool mort = false, accroupi = false, vise = false, arme = true, peur = false;   // peur : civil recroquevillé
  uint8_t emoi = 0;                                                                        // ce qu'un civil montre : 1 il s'arrête et regarde, 2 il recule, 3 mains en l'air, 4 recroquevillé, 5 il fuit
  float couche = 0; bool atelier = false;                                     // 0 à 1 : à plat ventre ; atelier : il travaille des deux mains, accroupi
  Chargement charge;                                                          // magasin fixe : comment cette arme se garnit (type Amovible : gestes des clips)
  int tirs = 0; uint8_t verrou = 0; float course = 0; Point puits, levier;    // coups partis depuis l'image précédente ; 1 : verrou, 2 : pompe, 3 : arme qu'on casse ; recul de la culasse, m ; puits du chargeur (nul : inconnu) et levier d'armement, repère de l'arme
  int dosId = -1; bool dosPoing = false; float dosRaideur = 65;               // arme portée au dos ou à l'étui ; raideur de sa bretelle (tubes lourds : moins)
  float leve = 0;                                                             // caisse ramassée (0,001 : il se prépare ; puis avancement, 0,01 à 1) ou reposée (−1 à 0) ; 0 : portée, ou rien
  bool leveVehicule = false; Point leveOu;                                    // au bord d'un véhicule : milieu du dessous de la caisse, repère de l'entrée
  bool caissePosee = false; Point caisseOu; float caisseCap = 1e9f;              // où elle est au sol, ou va l'être, repère de l'entrée : il la prend et la pose là, elle ne glisse pas
  float leveS = 1.5f, caisseKg = 10, caisseLoin = 0.5f;                       // durée du geste, s ; masse ; distance de son bord proche au centre de l'homme, m
  Point caisse;                                                               // caisse portée à deux bras : largeur, hauteur, profondeur, m ; nulle : aucune (l'arme est alors au dos : arme = false)
  int armeId = -1; handling::Family famille = handling::Family::Rifle; bool vide = false; float change = 0, armeKg = 4.2f, dosKg = 4.2f; bool bretelleRapide = false; const PriseArme *prise = nullptr, *dosPrise = nullptr;   // prises de ce corps-ci sur l'arme des mains et sur celle du dos (nul : la tenue du clip) ; quelle arme, et de quelle sorte ; vide : chargeur vide ou arme enrayée ; change : s avant d'en tenir une autre ; armeKg, dosKg : masses de celle des mains et de celle du dos
};
struct Reglages {                                                             // DÉCLARÉS
  float lissage = 18, reponse = 8, torsionMax = 1.2f, abaisse = 0.22f;        // 1/s ; 1/s ; rad ; m
  bool circonstances = true, pes = true, buste = true, pieds = true, passages = true; float fondu = 0.16f;   // circonstances fausses : tous les fondus de cette même durée (comparaison)
  float etire = 0.28f, baisse = 0.35f, incline = 0.56f, prise = 0.6f;         // pieds : écart rattrapé avant de lâcher, m ; bassin en pente, m ; semelle, rad ; vitesse sous laquelle le pied accroche, m/s (panneau « Animation »)
  float contact = 0.30f;                                                      // m : au plus, vers le mur quand il s'adosse (affichage seul) ; la vraie distance vient du dos de ce corps-ci
};

struct Releve { int clip = -1; float fin = 0, cap = 0, tour = 0; Point hanches, trajet; };   // fin : s jusqu'à debout ; cap : de son avant vers sa tête, à la première image ; tour, trajet : ce que le clip tourne et avance ; hanches : à la première image
Releve releve(const Mouvements& M, uint8_t cote, bool arme, bool poing);
class Soldat {
 public:
  explicit Soldat(uint32_t graine = 0) : graine_(graine) {}
  // Avance et écrit NB_MATRICES matrices 3 × 4 par lignes, dans le repère de l'entrée. echelle > 1 : vue de la carte.
  void pas(float dt, const EntreeSoldat& e, const Modele& m, const Mouvements* mv, float echelle, float* matrices, const Reglages& r = {});
  void pasUn(float dt, const EntreeSoldat& e, const Modele& m, const Mouvements* mv, float echelle, float* matrices, const Reglages& r);
  Point position() const { return ou_; }
  static void membres(const Modele& m, const float* matrices, Membre* o);       // les MEMBRES_GISANT capsules d'un corps, d'après ses matrices
  float lacet() const { return lacet_; }
  // Pièces de l'arme en main, matrices 3 × 4 du monde. chargeur : 0 en place, 1 absent, 2 dans la main gauche (chargeurM) ; culasse : part de sa course ; neuf : le chargeur montré est celui qui arrive. caisseM : caisse portée, origine au milieu de son fond, sa face avant (z) vers le porteur. Bretelles de l'arme en main et de celle du dos : passe, 0 elle pend sous l'arme, 1 elle est sur l'épaule ; tient : part de la main gauche dessus ; mainM : cette main, origine dans la paume.
  struct Pieces { Objet objet = Objet::Rien; int nObjet = 0, rang = 0; float bascule = 0, pousse = 0, cache = -1e9f, objetM[12] = {};   // cache : hauteur, repère de l'objet, sous laquelle l'arme cache les cartouches ; rechargement cartouche par cartouche : ce qui va à l'arme (objetM : repère de l'arme, déplacé), canons ouverts, rad ; pousse : cartouches chassées de la lame, m
    int chargeur = 0; float culasse = 0; bool dos = false, neuf = false, caisse = false; float caisseM[12] = {}; float chargeurM[12] = {}, dosM[12] = {}, torse[12] = {}; float passe[2] = {}, tient[2] = {}, mainM[12] = {}; }; const Pieces& pieces() const { return pieces_; } Pieces& pieces() { return pieces_; }
  HandPair mains() const { return mains_; } Poignet poignetDe(int main) const { return poignet_[main]; }
  float epauleSuit(int g) const { return clavicule_[g].x; } float contrepoids() const { return contre_.x; }   // contrôle, rad
  std::array<float, 3> trajetChoisi(int k) const { return {trajet_[k].but.large, trajet_[k].but.haut, trajet_[k].but.dessus}; }   // contrôle : le chemin qu'il a choisi pour son arme
  const LiftBlend& geste() const { return porte_; }
  const SlingBlend& bretelle(int k) const { return sang_[k]; }                // 0 : l'arme en main, 1 : celle du dos
  int passage() const { return pass_.clip; } float passT() const { return passT_; }
  float passImage() const { return pass_.image; }
  struct SurMarche { float part, vol; Point ou; bool tient; }; SurMarche surMarche(int g) const { return {grav_, foulee_[g].vol, foulee_[g].ou, gravTient_}; } struct Appui { bool tenu; float ecart, garde; }; Appui appui(int g) const { return {pied_[g].tenu, std::hypot(pied_[g].ecart.x, pied_[g].ecart.z), pied_[g].garde}; } float bassinPente() const { return bassinPente_; } Point pente() const { return pente_; } float phase() const { return phase_; } Point vitesse() const { return vitesse_; }   // contrôle, panneau « Animation »
  bool tournant() const { return tournant_; }
  bool volte() const { return volte_; }
  bool passageEtabli() const { return passT_ >= 1; } int nbPassages() const { return nPassages_; }   // contrôle : clip de départ ou d'arrêt en cours, −1 sinon
  Point penche() const { return penche_; }                                    // de combien la tête a bougé parce qu'il se baisse, axes du monde
  float ecartTenu(int main) const { return serreVue_[main] ? serreEcart_[main] : -1.f; }   // contrôle : de l'objet au pouce ou à l'index, m ; négatif : rien en main
  const Monde& monde() const { return monde_; }                               // repère du personnage, au sol
 private:
  void serrer(int g, const Modele& m, std::span<const Bloc> objets, const FingerAngles& depart, float dt, float plat = 0); FingerAngles serre_[2]{}; bool serreVue_[2] = {}; float serreT_[2] = {}, serreEcart_[2] = {};   // doigts au contact de ce que la main porte
  void cervicales(const Modele& m, PoseOs& p, Point plus, float dt, bool suite); Quat tete_; Point teteVit_; bool teteVue_ = false;   // cou et tête, amortis
  void degager(const Modele& m, PoseOs& p, int g, float k, float dt); void epauler(const EntreeSoldat& e, const Modele& m, PoseOs& p, Quat& q, Point& o, float vise); float ecarteCoude_[2] = {}; Point coudeAvant_[2]; bool coudeSuivi_[2] = {}, epauleLibre_ = true; Point pousse_[3]; PlanCharge plan_; float planT_ = 0, planVa_ = 0, planVeut_ = 0, planMax_ = 0; Poignet poignetPlan_; Point coudeVoulu_[2]; float coudePoids_ = 0, basse_ = 0, basseK_ = 0; FingerAngles futDoigts_{}; float facon_ = 0; int faconBut_ = 0; int priseId_ = -1; Tenue voulue_, reste_; float glis_ = 0;   // mains et coudes tenus hors du torse ; arme amenée à l'épaule ; écart qui s'efface quand l'arme change
  void verrouiller(float dt, const Modele& m, float cap, const Reglages& r, PoseOs& p); void fondus(float dt, const EntreeSoldat& e, float v, const Reglages& r, const Mouvements* M); int8_t coin_ = 0; int angleClip_ = -1; bool angleVa_ = false; PoseOs angleDe_, angleAvant_; CornerMove angleGeste_ = CornerMove::SwingOut, guetGeste_ = CornerMove::Lean; std::array<float, 3> angleP_{}, guetP_{}; float angleAge_ = 9, angleU_ = 0, angleT_ = 0, angleD_ = 1, angleK_ = 0, guetT_ = 0, guetK_ = 0; int guetClip_ = -1, guetDe_ = -1; float guetImage_ = 0, guetDeImage_ = 0, guetMele_ = 1; void angler(float dt, const EntreeSoldat& e, const Mouvements& M, bool change, float cap); float jambesPes(const Mouvements& M, float vm, PoseOs& p);
  void changerCorps(PoseOs& p, bool debut);
  void lancerCorps(const EntreeSoldat& e, const Mouvements& M); PoseOs corpsLance(const EntreeSoldat& e, const Mouvements& M, float& cap, Point& ou) const;   // vol, chute et relevé
  PoseOs sortie_; Quat sortieHaut_[8]; Point coudeOu_[2]; float coudeV_[2] = {0, 0}; bool coudeVu_[2] = {false, false}, plante_[2] = {false, false}; Point planteOu_[2], planteD_[2], planteV_[2], planteE_[2]; float planteT_[2] = {9, 9}; Point basculeOu_, coudeD_[2]; float basculeCap_ = 0, basculeK_ = 0, couche_ = 0, couche0_ = 0; bool basculeBas_ = false, coucheVue_ = false; float raccord_ = 3; int solClip_ = -1; float solFin_ = 0, solTour_ = 0; Point solTrajet_; int projClip_ = -1; float projVu_ = 1e9f, projEcart_ = 0; bool projDebout_ = false, projVivant_ = false;
  void vivant(float dt, const EntreeSoldat& e, const Mouvements& mv, const Reglages& r, PoseOs& p, float echelle);
  // départs et arrêts : un clip calé sur la distance parcourue (départ) ou qui reste (arrêt), choisi parce que les pieds y sont déjà presque au même endroit
  template <class B> void passer(float dt, const EntreeSoldat& e, const Mouvements& M, float echelle, const B& boucle, PoseOs& p);
  struct Passage { int clip = -1; float image = 0, fait = 0; bool arret = false; } pass_, passDe_; float passT_ = 1, passDuree_ = 0.12f, vEntree_[2] = {}; bool immobile_ = true, passVu_ = false; Point passE_, passOu_, cheville_[2], chevilleV_[2]; int nPassages_ = 0; bool tournant_ = false, volte_ = false, volteAttend_ = false, petit_ = false; Point vSens_[2], volteU_; float allureVolte_ = 0, volteFait_ = 0, volteDecal_ = 0, volteArret_ = 0, tourneEcart_ = 0, doute_ = 0, sol_ = 0.06f; float capRepos_ = 0, tourne_ = 0, tournePas_ = 0, aTourner_ = 0, devance_ = 0, tient_ = 0, rattrape_ = 0; bool pivotable(const EntreeSoldat& e) const; std::array<Quat, NB_OS> ecartHaut_{}; float hautT_ = 1;
  static void limiterPenche(const Armature& a, PoseOs& p, float poids); static void dresser(const Armature& a, PoseOs& p, float poids, float debout);   // courbure du dos
  void vivreBassin(float dt, const EntreeSoldat& e, const Modele& m, PoseOs& p, float tour, float pousse, float poids);
  float bassinK_ = 0, appui_ = 0, appuiDe_ = 0, appuiVers_ = 0, appuiT_ = 1, appuiS_ = 1, appuiAttend_ = 0.6f; uint32_t appuiN_ = 0;   // transfert de poids d'une jambe à l'autre
  struct Ressort { float x = 0, v = 0; float vers(float but, float dt, float demi) { const float y = 1.38629436f / demi, j0 = x - but, j1 = v + j0 * y, k = std::exp(-y * dt); x = (j0 + j1 * dt) * k + but; v = (v - j1 * y * dt) * k; return x; } };   // amorti critique : part et arrive en douceur, ne rebondit pas ; demi : s pour faire la moitié du chemin
  void absorber(float dt, const Modele& m, PoseOs& p); PoseOs inVoulu_, inMontre_; std::array<Point, NB_OS> inV_{}, inX_{}, inS_{}; Point inBassin_, inBassinV_; bool inVu_ = false, inNeuf_ = true; float inDuree_ = 1; bool debout_ = true;   // inertie des transitions
  std::array<Ressort, 2> allure_{}; Ressort tenueR_;
  Ressort clavicule_[2], contre_; float leveBras_[2] = {};
  struct Trajet { float large = 1, haut = 0, dessus = 0; };                    // écart au flanc, hauteur, m ; dessus : 1 par-dessus l'épaule droite
  struct Decision { Trajet la, but; float u = 9, posture = 0; }; Decision trajet_[2]; int decisions_ = 0; std::array<Quat, 3> departBras_{}, mainDroite_{}, trajetD_{}; bool repart_ = false; float repartK_ = 0;
  void procedural(float dt, const EntreeSoldat& e, const Modele& m, const Reglages& r, PoseOs& p);
  bool sauter(float dt, const EntreeSoldat& e, const Modele& m, const Mouvements* M, PoseOs& p); void calerSaut(float dt, const EntreeSoldat& e, const Mouvements* M);
  float cacSc_[3] = {}; bool luttant(float dt, const EntreeSoldat& e, const Mouvements* M, PoseOs& p, Point de, float capDe); void toucher(const EntreeSoldat& e, const Modele& m, const Mouvements& M, float echelle, PoseOs& p); float cacPas_ = 9; Point cacPied_[2], cacMain_[2][2], cacEcart_[2]; bool cacVu_ = false; float rampe_ = 0, rampeImage_ = 0; int rampeSens_ = 0, rampeClip_ = -1; std::array<float, 64> rampeTire_{}; Ressort rampeK_; int cacClip_ = -1; float cacT_ = 0, cacErrCap_ = 0, dos_ = 0, dosV_ = 0; Quat lacheQ_; Point lacheP_; Point cacErr_; Fade fCac_; PoseOs cacPose_, cacAvant_;   // cacMain_ : chaque main, vue du corps de l'autre, à l'image d'avant
  std::array<float, 4> coudeTour_{}; std::array<int8_t, 4> coudeCote_{};   /* bras gauche, droit, jambe gauche, droite */
  void resterDedans(float dt, const EntreeSoldat& e, const Modele& m, PoseOs& p); bool embarquer(float dt, const EntreeSoldat& e, const Modele& m, const Mouvements* M, float k, Point avant, float cap0, PoseOs& p); void mainsVehicule(float dt, const EntreeSoldat& e, const Modele& m, PoseOs& p);   // wr_soldats_vehicules.cpp
  int vehCle_ = -1; float vehT_ = 0, vehBoucle_ = 0, vehErrCap_ = 0, vehSol_ = 0, vehMains_ = 0, vehCourbe_ = 0; std::array<MesuresMain, 2> saisie_{}; std::array<FingerAngles, 2> vehDoigts_{}, vehBut_{}; std::array<float, 2> vehBiaisPris_{}; std::array<float, 2> vehBiais_{0.2f, 0.2f}, vehCoude_{}; std::array<float, 2> vehTient_{}, vehReprend_{-1.f, -1.f}, vehDe_{}, vehVers_{}; bool vehSaisi_ = false; Point vehErr_, vehSiege_, vehCible_; Fade fVeh_; PoseOs vehPose_, vehAvant_, vehBase_; bool murVise_ = false; float pietine_ = 0, vehLarge_ = 0, bordToit_ = 0, bordPlafond_ = 9; Point vehDev_, vehDevV_; std::array<Quat, NB_OS> vehTrajet_{}, vehTrajetV_{};
  float saut_ = 0, sautDerniere_ = 0, sautCap_ = 0, sautDist_ = 0; Point sautPoint_; Fade fSaut_; HandPair mains_;
  hit::Reaction coup_; void encaisser(const Armature& a, PoseOs& p, float dt, const EntreeSoldat& e, float v);
  uint32_t graine_; bool vu_ = false; Point ou_, vitesse_, but0_; float butCap0_ = 0, lacet_ = 0, virage_ = 0, phase_ = 0, vise_ = 0, accroupi_ = 0, adosse_ = 0, jambes_ = 0, temps_ = 0, pv_ = 100, choc_ = 1, toucheVue_ = 0, porteK_ = 0, mort_ = -1, geste_ = 0, rechargeMax_ = 0, main_ = 1, poing_ = 0, soin_ = 0, loin_ = 0.5f, dosPris_ = 1; bool arme_ = true; std::array<Quat, 6> ecartBras_{}, finBras_{}, trajetBras_{}; PoseOs finCorps_, ecartCorps_; float corpsPris_ = 1, peur_ = 0, emoiT_ = 9, mainsK_ = 0, tasse_ = 0, mainsT_ = 0, sursautK_ = 0, sursautT_ = 9; uint8_t emoi_ = 0; Point caisse_, penche_, hisse_, auSol_; bool devant_ = false, posee_ = false, envers_ = false; float capSol_ = 0, murSol_ = 9; LiftBlend porte_; SlingBlend sang_[2]; SlingStyle styleB_ = SLING_STAND; float echange_ = 0, presse_ = 0, tenueB_ = 1, gelB_ = 0; Quat tenueQ_, vueQ_, ecartQ_; Point ecartP_; int ecartId_ = -1; float arrivee_ = 0; Point tenueP_, vueP_; std::array<Quat, 6> trajetB_[2]{}; std::array<Quat, 4> trajetFil_[2]{}; Quat trajetCrosse_[2]; Point bord_; float creux_ = 1, penchant_ = 1, tend_ = 0; bool auBord_ = false; uint8_t soinQuoi_ = 1; std::array<FingerAngles, 2> doigts_{}; Poignet poignet_[2];
  int gesteClip_ = -1, mortClip_ = -1, armeId_ = -1; float gesteT_ = 0, sortir_ = 0, changeMax_ = 0, gesteFondu_ = 1; PoseOs gestePose_, gesteDe_, brasFin_, brasDe_; float brasFondu_ = 1; bool recule_ = false; PoseOs derniere_; Monde monde_;
  std::array<Reach, size_t(DoorChannel::Count)> auBattant_{}; uint8_t battant_ = 0; bool battantTient_ = false; float battantCap_ = 0, battantManque_ = 0, battantLoin_ = 1; Point battantOu_, battantN_{0, 0, 1}, battantD_{0, 1, 0}; std::array<float, 3> glisse_{}; float glissePh_ = 0; bool glisseG_ = false; float semT_ = -1, semLache_ = 0, semMain_ = 0; bool semTient_ = false; Point semAppui_, semOu_, semN_; void semelle(float dt, const EntreeSoldat& e, const Mouvements* M, PoseOs& p); void semellePieds(const Modele& m, float echelle, PoseOs& p); void pencherBattant(float dt, const EntreeSoldat& e, const Modele& m, const Mouvements* M, float echelle, PoseOs& p); void porteClip(float dt, const EntreeSoldat& e, const Mouvements* M, PoseOs& p); uint8_t porteQuoi_ = 0; std::array<Quat, 3> trajetBattant_{}; float porteImage_ = 0, portePoids_ = 0; Point versCorps(Point monde, float echelle) const;
  std::array<Reach, size_t(BoardingChannel::Count)> embarque_{}; int porteMain_ = -1, bordLibre_ = 0; uint8_t bordQuoi_ = 0; float bordPasse_ = 1; Point bordDeOu_, bordDeN_, bordDeD_, vehErr0_; float vehErrCap0_ = 0, vehErrT_ = 0, vehErrD_ = 0.5f; bool bordPris_ = false; float bordLoin_ = 1; Quat relQ_, finArmeQ_; Point relP_, finArmeP_, bordOu_, bordN_{0, 0, 1}, bordD_{0, 1, 0}; PoseOs finPose_, bordPose_; Quat bordArmeQ_; Point bordArmeP_; bool finArme_ = false, finBrasVus_ = false; int bordArme_ = -2; void mainsPortiere(float dt, const EntreeSoldat& e, const Modele& m, PoseOs& p);   // porteMain_ : celle qui tient seule l'arme (0 gauche, 1 droite) ; rel : l'arme dans cette main
  std::array<Reach, size_t(CoverChannel::Count)> auMur_{}; bool contreMur_ = false, recaler_ = false; float murTour_ = 0, decal_ = 0, decalV_ = 0, dosMur_ = 0; Point murP_;   // dos au mur : de combien il doit tourner pour y être (rad, sans repli), de combien son bassin l'a fait et à quelle vitesse, m jusqu'au contact ; déplacement affiché
  // muret : 0 rien, 1 il s'y met, 2 il attend, 3 il en sort ; clip et image ; cap et place affichés, ce qui les sépare du clip au départ, puis ce qui reste à rendre quand le clip lâche
  std::array<Reach, size_t(LowCover::Count)> auMuret_{}; Reach rendu_; uint8_t phaseM_ = 0; int coteM_ = 0, clipM_ = -1; float imageM_ = 0, debutM_ = 0, finM_ = 1, capMur_ = 0, capM_ = 0, ecartM_ = 0, repliM_ = 0; Point ecartMP_, offreM_, murV_; bool armeM_ = true; PoseOs sortieM_; Point placeM_; float decalM_ = 0;
  void muret(float dt, const EntreeSoldat& e, const Mouvements& M, float echelle); void poseMuret(const Mouvements& M, float repos, PoseOs& p); float dansMuret() const { return std::clamp(auMuret_[0].value, 0.f, 1.f); }
  Stance posture_ = Stance::Calm; Fade fVise_, fAccroupi_, fGeste_, fMain_; float sens_ = 0, sensDe_ = 0, sensT_ = 1, sensDuree_ = 0.12f, mur_ = 0, mortDuree_ = 0.15f, vAvant_ = 0, accel_ = 0; BlendCurve sensCourbe_ = BlendCurve::Smooth, mortCourbe_ = BlendCurve::Smooth; Buste buste_;
  Pieces pieces_; float recul_ = 0, reculV_ = 0, cycle_ = 9, verrouT_ = 9, balance_[2] = {}, balanceV_[2] = {};   // recul ; s depuis le dernier coup ; geste du verrou ; ballant de l'arme au dos (rad)
  // escalier (wr_soldats_marches.cpp) : où est chaque pied dans le monde, d'où il part, où il va, part du vol ; bassin
  struct Foulee { Point ou, de, but; float cap = 0, deCap = 0, vol = 1, u0 = 0, u1 = 0, duree = 0.5f, pli = 0, pose = 0; } foulee_[2]; void gravir(float dt, const EntreeSoldat& e, const Modele& m, float echelle, PoseOs& p); float grav_ = 0, gravBase_ = 0, gravSensV_ = 1, gravBas_ = 0, gravClip_ = 0, gravV_ = 0, gravTour_ = 0, gravBal_ = 0, gravPenche_ = 0, gravTete_ = 0, gravNu_ = 0, gravBras_[2] = {}; bool gravTient_ = false; Point gravSens_{0, 0, 1}, gravO_, gravPort_; EntreeSoldat::Marches gravE_;
  int pole_ = 0, poleAvant_ = 0; float poleT_ = 1, poleAge_ = 9; struct Enjambe { bool vu = false, tenu = true; float vol = 0, duree = 0.32f, haut = 0, hautV = 0; Point avant, pose, ecart, ecartV; } enjambe_[2]; void enjamber(float dt, const EntreeSoldat& e, const Modele& m, float cap, PoseOs& p); struct Pied { Point montre; bool montreVu = false; float tord = 0, tordDe = 0; bool tenu = false, leve = false, vu = false, neuf = true, loin = false, parti = false; float poids = 0, incline = 0, colle = 0, garde = 0; Point talon, avant, ecart, de; } pied_[2]; Point pente_; float bassinPente_ = 0, capPied_ = 0; bool capPiedVu_ = false;
  // se tourner sur place : vitesse et accélération du cap ; tronc, bassin et tête en avance sur les pieds, rad, et leurs vitesses ; s depuis qu'il est tourné de travers ; ses pieds sont en route
  void tourner_(float dt, const EntreeSoldat& e, float but, float frein, bool libre); void tordre_(float dt, const float* but); void pencher(float dt, const Modele& m, bool libre, PoseOs& p); Quat dosRelQ_; Point dosRelP_; int dosRelId_ = -1; float traine_ = 0, traineV_ = 0, canonTour_ = 0, besoinBas_ = 0, pentV_ = 0, visAv_ = 0, visV_ = 0, visCap_ = 0, visVit_ = 0, incl_ = 0, pencheV_ = 0, cotePenche_ = 0; Point vitPenche_; float capV_ = 0, capA_ = 0, tors_[3] = {}, torsV_[3] = {}, travers_ = 0; bool pieds_ = false; Point transfert_; bool gene_ = false; float etroit_ = 0; float aplomb_ = 0, arrive_ = 0;   // allure du moment et celle qu'on quitte ; pieds verrouillés
};
}  // namespace wr::anim

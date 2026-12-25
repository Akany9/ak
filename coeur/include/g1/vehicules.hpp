// Véhicules : fiche (data/vehicules_1987.json), état, et Parc, qui les fait vivre. Physique dans vehicule_physique.cpp, dégâts dans vehicule_degats.cpp, jeu dans vehicules.cpp.
// Repère d'un véhicule : x vers la gauche, y vers le haut, z vers l'avant ; origine au sol, au milieu des essieux. Lacet : comme partout, avant = (sin, cos).
#pragma once
#include <array>
#include <cmath>
#include <memory>
#include <string>
#include <vector>
#include "rng.hpp"
#include <wr/cargo_fire_chain.hpp>
#include <wr/cargo_manifest.hpp>
#include <wr/crash_budget.hpp>
#include <wr/vehicle_anim.hpp>
#include <wr/vehicle_panel_detach.hpp>
#include <wr/vehicle_storage.hpp>

namespace g1 {
class Monde; struct Projectile; struct Touche; struct Arme; struct Unite; struct Convoi;
struct V3 { double x = 0, y = 0, z = 0; V3 operator+(const V3& b) const { return {x + b.x, y + b.y, z + b.z}; } V3 operator-(const V3& b) const { return {x - b.x, y - b.y, z - b.z}; } V3 operator*(double k) const { return {x * k, y * k, z * k}; } void operator+=(const V3& b) { x += b.x; y += b.y; z += b.z; } };
inline double pt(const V3& a, const V3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; } inline V3 vx(const V3& a, const V3& b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
enum class Genre : uint8_t { Roues, Chenilles, DeuxRoues, Bateau, Avion, Helico, Remorque, Affut };
struct Marchandise { std::string id, nom, usage, visuel; wr::econ::CommodityDef def; };   // data/commodities_1987.json, rangées par CommodityId − 1
struct CanalRadio { std::string id, nom; double mhz = 88; std::vector<std::string> pistes; }; constexpr int NB_CANAUX = 5;
enum class Negoce : int { Vendre, Acheter, Utiliser, Livrer, Transborder, Jeter };
struct Ouvrant { char genre = 0; V3 p, axe, poignee; float course = 0; bool tourelle = false; V3 milieu() const { return genre == 'g' ? poignee : (p + poignee) * 0.5; } double demi() const { return genre == 'g' ? 0.5 : std::fabs(p.z - poignee.z) * 0.5 + 0.1; } };   // genre r : tourne de `course` rad autour de (p, axe) ; g : se déboîte de 7 cm selon p puis glisse de `course` m selon axe ; 0 : absent. Écrits par outils/blender/ouvrants.py
// Commandes que la main actionne (habitacle.cpp). Mêmes rangs que NOMS dans outils/blender/commandes.py
enum Bouton : int { Cle, Feux, FeuxRoute, Clignotant, EssuieGlace, LaveGlace, Starter, AllumeCigare, Detresse, Degivrage, Brouillard, Ventilateur, LevierVitesses, FreinMain, GlaceAvG, GlaceAvD, GlaceArG, GlaceArD, TireAvG, TireAvD, TireArG, TireArD, PoigneeAvG, PoigneeAvD, PoigneeArG, PoigneeArD, NB_BOUTONS };
struct Commande { char genre = 0; V3 p, axe, centre; float course = 0; int porteuse = -1; };   // genre r : tourne de `course` rad ; g : coulisse de `course` m ; 0 : absente du modèle ; porteuse : pièce ouvrante qui l'emporte
struct Decalque { std::string image, piece; V3 p, n, haut{0, 1, 0}; float largeur = 1, hauteur = 1, opacite = 1, usure = 0; bool miroir = false; };   // image PNG imprimée sur la carrosserie ; image « texte:MOT » : inscription. miroir : répétée sur l'autre flanc, dans le bon sens de lecture
struct Peinture { float rugosite = 0.1f, rugositeVernis = 0.1f, reflectance = 0.33f, reflectanceVernis = 0.30f, vernis = 0.25f, metal = 0, paillettes = 0; };   // valeurs par défaut EXTRAITES de Watch Dogs 2 (matériau « Global_Paint »)
struct Verre { float rugosite = 0.1f, reflectance = 0.5f, poussiere = 0; };   // EXTRAIT, même source, « Global_Glass »
// Coffre ou rangement (outils/blender/coffres.py, ancres mesurées sur le modèle). Lacet d'une ancre : axe du canon, 0 vers l'avant du véhicule, l'arme couchée sur le flanc.
struct Ancre { V3 p; float lacet = 0; };
struct Soute { wr::inv::TrunkArchetype type = wr::inv::TrunkArchetype::None; bool fixe = false, expose = false, petit = false;   /* petit : arme de poing seulement */ float angle = 0; V3 acces, feu; std::vector<Ancre> ancres; int piece = 3; };   // piece : l'ouvrant qui la ferme (Coffre, ou Capot si le moteur est derrière) ; −1 : aucun
// Un train de roues. Géométrie : à quelle hauteur le roulis pivote, comment la roue s'incline quand elle monte, ce que les bras reprennent au freinage.
enum class Suspension : uint8_t { Lames, Helicoidal, McPherson, Triangles, SemiTires, Oscillants, BrasTires, Count };   // les deux premières : essieu rigide
struct Train { Suspension type = Suspension::Lames; double hz = 1.3, detente = 0.3, compression = 0.18, frotte = 0, centre = 0.1, carrossage = 0, plongee = 0.05, barre = 0, nonSuspendue = 35; };   // fréquence propre ; amortissements réduits ; frottement (part du poids) ; hauteur du centre de roulis ; rad par m de débattement ; part de l'effort de freinage reprise ; barre antiroulis (part du ressort) ; kg par roue
enum class Lanceur : uint8_t { Pylone, Rail, Rail2, Bout, UB16, UB32, Matra };   // ce qui porte la munition sous l'aile : crochets, rail simple, rail double, rail de bout d'aile, paniers à roquettes
struct Emport { V3 p; int arme = 0, n = 1; Lanceur lanceur = Lanceur::Pylone; };   // p : dessous de l'aile, MESURÉ sur le modèle
struct Voilure { double S = 0, env = 0, masseMax = 0, sec = 0, pc = 0, gMax = 6, clMax = 1.2, cd0 = 0.02, tonneau = 3, vDec = 60; };   // avion : surface m², envergure m, masse kg, poussées N, facteur de charge, portance, traînée, rad/s, décollage m/s
constexpr size_t NB_PLANS = 21; extern const std::array<V3, NB_PLANS> PLANS; enum Ensemble : int { COQUE, TOURELLE, CANON, CHENILLE_G, CHENILLE_D, OUVRANT = 10, ROUE = 20 };   // OUVRANT + Piece, ROUE + rang
enum Morceau : int { M_TOURELLE, M_ROTOR, M_ANTICOUPLE, M_AILE_G, M_AILE_D, M_QUEUE, M_NEZ, NB_MORCEAUX, M_RESTE };   // bits de Vehicule::arrachees ; M_RESTE : la caisse, une fois le reste parti
constexpr int DEBRIS_MORCEAU = 8, DEBRIS_ROUE = 16, DEBRIS_ECLAT = 32, NB_ECLATS = 8;   // Debris::piece : 0 à 7 une Piece, puis 8 + Morceau, puis 16 + rang de la roue, puis 32 + éclat de tôle
struct Volume { int quoi = COQUE; std::array<float, NB_PLANS> lo{}, hi{}; }; std::vector<V3> sommets(const Volume& w);   // morceau convexe entre 21 paires de plans : vehicule_volumes.cpp
struct Contact { int quoi = COQUE; V3 o, n, d; };   // où une balle touche : point, face et direction, dans le repère de l'ensemble au repos
struct VehiculeCfg {
  std::string id, nom, categorie, branche, carburant, source; Genre genre = Genre::Roues; double masse = 1200, L = 4.4, l = 1.7, h = 1.45, avant = 0.8, voie = 1.4, voieAv = -1, rayon = 0.31, kw = 60, trMax = 5000, vmax = 40, reservoir = 50, coffre = 300; char motrices = 'A';
  std::vector<double> essieux; double xRoue(int i, int parEssieu = 2) const { return (i & 1 ? -1 : 1) * 0.5 * (i < parEssieu && voieAv >= 0 ? voieAv : voie); }   /* voieAv : train avant d'aéronef, 0 = roulette unique dans l'axe */ std::array<float, 3> blindage{}; std::vector<int> armes; std::vector<V3> sieges; int places = 4; float radar = 5, rarete = 0;
  std::vector<Emport> emports; std::vector<std::pair<std::string, int>> dotation; Voilure vol; double rotorD = 0, masseMax = 0; std::array<V3, 2> pivots{}; std::vector<std::vector<V3>> bouches; bool bouchesLues = false;   // dotation : coups par arme ; pivots de la tourelle puis du canon, et bouches de chaque arme : MESURÉS
  // déduits au chargement
  double hcg = 0.5, zcg = 0, course = 0.24, kAir = 0.4, zAvant = 2, zArriere = -2, garde = 0.2, frottement = 0.9; std::vector<double> rapports; int gaz0 = 0; bool tole = true, moteurArriere = false, diesel = false;   // tole : carrosserie mince, qui se froisse et que les balles traversent
  bool autoradio = false; double demult = 18;   // demult : tours de volant pour un tour de roue
  std::array<std::array<double, 3>, 4> cadrans{{{-2.2, 4.4, 180}, {-2.2, 4.4, 60}, {-0.9, 1.8, 1}, {-0.9, 1.8, 1}}};   // vitesse (km/h), compte-tours (×100), essence, eau : angle de repos, course (rad, sens horaire), valeur en bout de course ; écrits par outils/blender
  std::array<Ouvrant, 8> ouvrants{};   // rangés par Piece ; les blindés y mettent leurs écoutilles, les avions leur verrière
  std::array<Commande, NB_BOUTONS> commandes{}; std::vector<Soute> soutes; bool battants = false; std::array<float, 9> prise{}; std::array<float, 9> guidon{};   /* prise : centre du boudin, axe vers le conducteur, rayon à son âme, rayon du boudin, angle de prise ; axe nul : guidon, milieu et rayon de la poignée gauche ; guidon : sens de cette poignée vers le bout, pivot et axe de la fourche ; MESURÉ */ double valeur1987 = 0; float cote = 1, derive = 1; std::array<Train, 2> trains{};   /* cote : rareté ; tenue de côté des pneus ; trains : avant, arrière */   /* soutes : la principale, puis la fixe s'il y en a une ; battants : la porte arrière s'ouvre en deux (Coffre et PorteArG) */ Peinture peinture; Verre verre;
  std::vector<Volume> volumes; double portee = 5;   // MESURÉS sur les modèles ; portée : rayon qui contient tout, autour du centre de gravité
  int nbRoues() const { return int(essieux.size()) * (genre == Genre::DeuxRoues ? 1 : 2); }
};
constexpr int NX_DEF = 3, NY_DEF = 3, NZ_DEF = 8, NOEUDS_DEF = NX_DEF * NY_DEF * NZ_DEF;   // réseau de nœuds et de poutres de la carrosserie
struct Poutre { uint16_t a = 0, b = 0; double l = 1; };
struct Reseau { std::array<V3, NOEUDS_DEF> r{}; std::vector<Poutre> poutres; double cabAv = 1, cabAr = -1; };   // un par modèle ; r dans le repère du véhicule ; cabAv, cabAr : bouts de l'habitacle
struct Rect { double x, z, hx, hz, c, s; };   // vu de dessus ; axe x local : (c, −s) ; axe z local : (s, c)
bool recouvre(const Rect& a, const Rect& b, double& nx, double& nz, double& prof, double& px, double& pz);
enum Piece : int { PareChocsAv, PareChocsAr, Capot, Coffre, PorteAvG, PorteAvD, PorteArG, PorteArD, NB_PIECES };
enum Vitre : int { PareBrise, Lunette, VitresG, VitresD, PhareG, PhareD, FeuG, FeuD, NB_VITRES };
enum class Pilote : uint8_t { Aucun, Trafic, Patrouille, Garde, Ronde };       // Ronde : aéronef sur orbite
struct Vehicule {
  int cfg = 0, id = 0, faction = -1; V3 p, v, w; double q[4] = {1, 0, 0, 0};   // p : centre de gravité ; q : w x y z
  struct Roue { float comp = 0, omega = 0, angle = 0, charge = 0, glisse = 0, pv = 1; bool sol = false, crevee = false, perdue = false; float dx = 0, dz = 0, pince = 0, carrossage = 0; }; std::vector<Roue> roues;   // dx dz pince carrossage : train faussé par un choc
  float gaz = 0, volant = 0, monte = 0; bool freinMain = true, klaxon = false, phares = false; float braquage = 0, tr = 0, bascule = 0, puissance = 0; int rapport = 1; bool marche = false, cale = false;   // bascule : s restantes du changement de rapport ; puissance : 0 à 1, pour le son et l'échappement
  float essence = 30, fuite = 0, temperature = 20, moteur = 1, caisse = 1, feu = 0, minuterie = 0, salete = 0.1f; double km = 0; bool epave = false, chute = false;   // feu : s depuis l'inflammation (0 : aucun) ; minuterie : s avant l'explosion
  std::array<V3, NOEUDS_DEF> def{}; std::array<float, 4> gabarit{}; std::array<float, 5> ecrase{};   /* def : déplacement de chaque nœud. gabarit : x et z extrêmes de la tôle. ecrase : m rentrés, avant arrière gauche droite toit. */
  struct Choc { bool actif = false; float calme = 0, vite = 0, dv = 0, recharge = 0; V3 v0; std::array<float, 6> enfonce{}, fait{}; } choc;   // en cours : la tôle cède ; vite : m/s au premier contact ; v0 : vitesse d'avant ; dv : vitesse perdue ; enfonce : m, par zone, depuis le début ; fait : pendant ce pas ; recharge : s avant qu'un choc de corps rigide compte de nouveau
  std::array<float, 8> ouverture{}; uint32_t faussees = 0; uint32_t arrachees = 0, detachees = 0, ouvertes = 0, vitres = 0, felees = 0, portes = 0; wr::veh::VehicleBodyPanels panneaux; wr::veh::CargoFireState feuFret; bool deforme = false;   // ouverture : 0 fermé, 1 grand ouvert ; ouvertes : l'état voulu ; faussées : serrures arrachées par un choc ; bits de Piece, bits de Vitre (cassées ; fêlées : un impact de petit calibre, la suivante casse) ; panneaux : tenue de chaque pièce sous les balles et 32 derniers impacts ; feuFret : incendie du chargement ; portes : sièges dont la portière bouge
  std::vector<int> occupants; wr::inv::VehicleStorage rangement; struct Tube { int arme = 0, munitions = 0; float cadence = 0, recharge = 0; int charge = 0, tir = 0, base = 0; std::vector<int> stocks; std::vector<int> points; }; std::vector<Tube> tubes; std::vector<int> emports; int tube = 0; uint8_t passe = 0; float passeT = 0, charge_g = 1, incidence = 0, tremblote = 0; double masseVol = 0; float azimut = 0, site = 0, recul = 0; double viseAz = 0, viseSite = 0; bool vise = false;
  Pilote pilote = Pilote::Aucun; int equipage = 0; float pvEquipage = 0; std::vector<int> chemin; std::vector<V3> trajet; int etape = 0; double vCible = 0, pannique = 0, repos = 0, cx = 0, cz = 0, rayonOrbite = 600; int cible = -1, cibleV = -1, attele = -1; float voitDepuis = 0;   // équipage abstrait des véhicules de l'IA et des civils
  bool dormant = false, loin = false; float calme = 0; uint32_t couleur = 0xffffff; int controle = -1; float tControle = 0; uint8_t etatControle = 0; int laissez = -1; float chaleur = 0.2f, bruitMoteur = 0; V3 vAvant; float porteT = 0, coffreT = 0; int porteSiege = -1; bool radioMarche = false; uint8_t radioCanal = 0; float radioVolume = 0.6f, angleVolant = 0, tremble = 0;   // angleVolant : rad, positif vers la droite, tremblement compris
  std::array<float, 4> aiguilles{}; bool reserve = false;   // rotation de chaque aiguille depuis son repos, rad, sens horaire ; témoin de réserve
  std::array<float, 8> poignees{}; std::array<float, NB_BOUTONS> boutons{}; std::array<float, 4> glaces{}, glacesVoulues{}; int8_t cligno = 0; uint8_t essuie = 0; uint16_t actifs = 0; float essuieT = 0, clignoT = 0; bool clignoAllume = false, clignoArme = false;   // poignées tirées 0 à 1 ; boutons : position 0 à 1 (−1 à 1 pour le commodo) ; glaces : 0 fermée, 1 baissée ; actifs : bits de Bouton allumés ; essuieT : phase du balai
  uint32_t couleur2 = 0; bool couleur2Mise = false; Peinture peinture; Verre verre; std::vector<Decalque> decalques; uint32_t apparence = 0;   // apparence : augmente à chaque changement, le rendu ne relit que ce qui a bougé
  double chargeM = 0; V3 chargeC; float chargeH = 0; std::string plaque; uint8_t finition = 0; bool vendu = false; float kit = 0;   // charge utile (fret, armes, passagers) : masse, et centre dans le repère du véhicule
  wr::econ::CargoManifest fret; float bidon = 0, demarreur = 0, hausse = 0, bloque = 0; V3 visePoint; bool pointe = false;
};
struct VehiculeScenario { std::string id; double x = 0, z = 0; float lacet = 0; int faction = -1; std::string pilote; double versX = 0, versZ = 0; bool vers = false; uint32_t couleur = 0; std::string attele; };
// matrice de rotation : colonnes = axes du véhicule dans le monde
struct Axes { V3 g, h, a; V3 versMonde(const V3& l) const { return g * l.x + h * l.y + a * l.z; } V3 versLocal(const V3& m) const { return {pt(g, m), pt(h, m), pt(a, m)}; } };
Axes axesDe(const Vehicule& v);
class Parc {
 public:
  explicit Parc(Monde& m); std::vector<Vehicule> V; Rng alea; int traficMax = 0; long explosions = 0, renverses = 0, fouilles = 0; double coutUs = 0, usCrash = 0;   // µs du dernier tick ; usCrash : la part des chocs, jamais lue par la simulation
  int creer(int cfg, double x, double z, float lacet, int faction); int creer(const std::string& id, double x, double z, float lacet, int faction); void peupler();
  void tick(double dt); const VehiculeCfg& cfg(const Vehicule& v) const; V3 origine(const Vehicule& v) const; V3 siege(const Vehicule& v, int s) const; double vitesse(const Vehicule& v) const;   // m/s dans l'axe
  // joueur
  double rouler(Vehicule& v, double limite, double dt);                             // IA au volant : suit v.trajet, rend les mètres restants
  int proche(const Unite& u, double max) const; bool interagir(); bool monter(Unite& u, int v, int siege); bool descendre(Unite& u, bool force = false); void entree(Unite& u, Vehicule& v, int siege, const V3& depart); void sortie(Unite& u, Vehicule& v, int siege); V3 contour(const Vehicule& v, const Unite& u, double* reste = nullptr) const; bool changerSiege(int sens); bool changerTube(); bool changerCharge(int sens = 1); void armer(Vehicule& v); void choisirCharge(Vehicule& v, int tube, int charge); int coups(const Vehicule& v, int tube) const; V3 bouche(const Vehicule& v, double az, double si, V3& d) const; bool impactPrevu(const Vehicule& v, V3& p, double* duree = nullptr) const; double masseTotale(const Vehicule& v) const; float accrochage = 0; int accrochee = -1; bool toucheCharge = false; void perforer(Vehicule& v, Projectile& p, const Arme& a, const V3& l, double bl, double perf, bool face); bool ranger(int emplacement, int nature, int place, bool deposer); void finirRangement(int quoi);
  // coffres et gestes (soutes.cpp) : l'arme posée est à sa place, on la voit dès que le coffre s'ouvre
  const Soute* soute(const Vehicule& v, int s) const; bool soutePortee(const Unite& u, const Vehicule& v, int s) const; void ouvrirSoute(Vehicule& v, int s, bool ouvre); bool souteVisible(const Vehicule& v, int s) const; struct ArmeRangee { int v = -1, nature = 0, place = 0, arme = -1, munitions = 0; float etat = 1; V3 p, canon, haut; bool visible = false, noircie = false; }; void armesRangees(std::vector<ArmeRangee>& r) const; bool armeEnVue(const Vehicule& v) const; int souteProche(int& s) const; bool echange(bool deposer);
  void geste(Unite& u, int quoi, Vehicule& v, int siege, const V3& depart, int soute = -1, int place = -1); void gestes(double dt); wr::veh::Seat posture(const Unite& u) const; bool rangerIA(Unite& u, Vehicule& v, bool deposer, int siege = -1); void charge(Vehicule& v) const;
  // valeur et personnalisation (garage.cpp)
  double valeur(const Vehicule& v) const; bool vendreVehicule(); bool acheterVehicule(const std::string& id); bool personnaliser(int quoi, int64_t valeur, const std::string& texte); int garage(const Unite& u) const;
  void commander(Unite& u, double dt); void aBord(Unite& u, double dt);
  bool atteler(int tracteur);
  // portières, coffre, capot, écoutilles (ouvrants.cpp)
  int ouvrantProche(const Unite& u, int* vehicule) const; bool ouvrir(int piece = -1); int porteDuSiege(const Vehicule& v, int s) const; bool passage(const Vehicule& v, int s, V3& seuil, V3& dehors) const; V3 poignee(const Vehicule& v, int piece) const; V3 tirant(const Vehicule& v, int piece) const; void ouvrants(Vehicule& v, double dt);
  // habitacle et apparence (habitacle.cpp)
  bool actionner(int bouton, int sens = 0); void habitacle(Vehicule& v, double dt); int boutonVise(const V3& o, const V3& d, double portee = 1.1) const; bool peindre(int v, uint32_t c1, int64_t c2 = -1); int decalquer(int v, const Decalque& d); bool effacerDecalque(int v, int rang);
  // cargaisons (cargaison.cpp)
  const wr::econ::CommodityDef* marchandise(wr::econ::CommodityId id) const; bool charger(Vehicule& v, wr::econ::CommodityId id, int n); int decharger(Vehicule& v, wr::econ::CommodityId id, int n); void garnir(Vehicule& v); wr::econ::Province profil(double x, double z, int* structure = nullptr) const; double prix(wr::econ::CommodityId id, double x, double z) const;
  bool radio(int action); bool negocier(Negoce quoi, int marchandise, int quantite); void finirNegoce(); bool soudoyer(); double potDeVin(const Vehicule& v) const; bool contrebandeVisible(const Vehicule& v) const; void saisirConvoi(const Convoi& c); void convoiPerdu(const Convoi& c); void marche(double heures); std::vector<float> tension; double bourse = 250;   // tension : par structure, ce que la pénurie ajoute aux prix
  // dégâts
  bool rayon(const Vehicule& v, const V3& o, const V3& d, double max, double& t, Contact* contact = nullptr) const; bool versEnsemble(const Vehicule& v, int quoi, V3& o, V3& d) const; Volume volumeActuel(const Vehicule& v, const Volume& w) const; V3 plusProche(const Vehicule& v, const V3& l) const; bool rayonDebris(const V3& o, const V3& d, double max, double& t) const; int naissances = 0; static std::array<float, 6> boiteEclat(const VehiculeCfg& c, int i); void trainee(double h); void eclater(Vehicule& v); std::array<float, 6> boiteDe(const Vehicule& v, int morceau) const; bool heurte(const Vehicule& v, double x, double z, double y0, double y1, double rayon, double* dx = nullptr, double* dz = nullptr) const; static void preparerVolumes(VehiculeCfg& c); static bool cede(const VehiculeCfg& c); void impact(int v, Projectile& p, const Touche& t); void souffle(const V3& c, const Arme& a, int faction, int tireur); void choc(Vehicule& v, const V3& pl, const V3& dirl, double dv); void enflammer(Vehicule& v); void exploser(Vehicule& v); void arracher(Vehicule& v, int morceau, const V3& ejecte); void perdreRoue(Vehicule& v, int i, const V3& ejecte); void crever(Vehicule& v, int roue); void casser(Vehicule& v, int vitre); void detacher(Vehicule& v, int piece, const V3& ejecte = {}); void frapper(Vehicule& v, int piece, wr::veh::WeaponHitType t, float base, const V3& ejecte); int pieceEn(const VehiculeCfg& c, const V3& l) const; void enflammerFret(Vehicule& v); void incendieFret(const Vehicule& v, bool& explosif, bool& carburant) const; void abandonner(Vehicule& v);
  void repousser(double& x, double& z, double y, double r) const; void coupDeFeu(double x, double z, double portee); void epaveConvoi(const Convoi& c); int modeleConvoi(const Convoi& c) const;
  int accrocher(const V3& o, const V3& d, double portee, double cosCone) const; void tirerTube(Vehicule& v, int tireur, bool force = false);
  void pas(Vehicule& v, double h); void instruments(Vehicule& v, double h); void deformer(Vehicule& v, const V3& pl, const V3& dirl, double ecrase, double demi = 0); bool blinde(const Vehicule& v) const; std::string nom(const Vehicule& v) const; void evenement(const Vehicule& v, const char* nature, double force = 0, int quoi = -1);
  const Reseau& reseau(int cfg) const; V3 champ(const Vehicule& v, const V3& p) const; Rect rectDe(const Vehicule& v) const;   // vehicule_souple.cpp
  static constexpr size_t NB_DEBRIS = 96; struct Debris { bool actif = false; int numero = 0; int vehicule = -1, piece = 0; float age = 0, masse = 18; V3 p, v, w, centre, demi; double q[4] = {1, 0, 0, 0}; std::array<float, 6> boite{}; }; std::array<Debris, NB_DEBRIS> debris{};   // pièces arrachées qui volent et roulent (parc_jolt.cpp)
 private:
  struct Liaison; std::shared_ptr<Liaison> jolt_; void ouvrirMonde(); void creerCorps(const Vehicule& v); void synchroniser(double h); void commander3D(Vehicule& v, double h, const V3& F, const V3& T); void avancer3D(double h); double roueMoyenne(const Vehicule& v) const; void regler3D(const Vehicule& v, double couple, double frein, double roulement, double mu); wr::veh::CrashEventQueue& fileChocs(); void refaireForme(const Vehicule& v); void lacher(const Vehicule& v, int piece, const V3& ejecte); void suivreDebris(double dt); friend struct Liaison;
  mutable std::vector<std::shared_ptr<Reseau>> reseaux_; void consequences(double h); void encaisser(const wr::veh::CrashEvent& e, double h); bool souplePossible(const Vehicule& v) const; void contourer(Vehicule& v); void suites(Vehicule& v); void alignerTrains(Vehicule& v);
  Monde& m_; std::vector<int> ponts_; struct Negociation { Negoce quoi = Negoce::Vendre; int v = -1, autre = -1, structure = -1, n = 0; wr::econ::CommodityId id = wr::econ::CommodityId::None; } nego_; void chargerConvoi(Vehicule& v, const Convoi& c); struct ACreer { int cfg; double x, z; float lacet; int faction; bool detruit; std::shared_ptr<Convoi> convoi; }; std::vector<ACreer> aCreer_; int exclu_ = -1; struct Mat { double mu = 0.9, roul = 0.015; bool eau = false; }; Mat sol(double x, double z) const; double hauteurSol(double x, double z) const; V3 normale(double x, double z) const;
  void moteur(Vehicule& v, double h, double vRoue, double& force, double& frein); void impulsion(Vehicule& v, const V3& j, const V3& point); void vol(Vehicule& v, double h, V3& F, V3& T); void flotter(Vehicule& v, double h, V3& F, V3& T);
  void pietons(Vehicule& v); void usure(Vehicule& v, double dt); void trafic(double dt); void conduire(Vehicule& v, double dt); void piloter(Vehicule& v, const V3& but, double vitesse, double dt); void loinDuJoueur(Vehicule& v, double dt); void tourelle(Vehicule& v, double dt); void viserIA(Vehicule& v, double dt); void rondeAerienne(Vehicule& v, double dt); void controles(double dt); void remorque(Vehicule& v); void roquettes(); bool ennemi(int fa, int fb) const; bool ennemiUnite(int fa, const Unite& u) const; int suivant(int noeud, int avant); double obstacleDevant(const Vehicule& v, double portee) const;
};
void deduire(VehiculeCfg& c); Train trainDe(Suspension t, const VehiculeCfg& c, bool avant);
}  // namespace g1

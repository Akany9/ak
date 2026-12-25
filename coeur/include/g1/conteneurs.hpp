// Conteneurs : caisses, coffres, casiers et râteliers (data/conteneurs_1987.json, écrit par outils/blender/conteneurs.py). On les ouvre, on y prend, on y dépose, on les porte, on les charge dans un véhicule.
// Repère d'un conteneur : x vers sa gauche, y vers le haut, z vers celui qui l'ouvre ; origine au sol, au milieu. Lacet : comme partout, z = (sin, cos).
#pragma once
#include <array>
#include <map>
#include <string>
#include <vector>
#include "vehicules.hpp"

namespace g1 {
enum class Archetype : uint8_t { TopLidChest, HingedDoorSingle, OpenShelfOrRack, SafeVault };
struct AncreCfg { V3 p, avant, haut; std::array<int, 3> appui{}; std::string genre; bool plateau = false, chargeur = false; };   // appui : wr point du contenu posé sur l'ancre, par axe (−1 bas, 0 milieu, 1 haut ; 2 : axe du canon)
struct ConteneurCfg { std::string id, nom; Archetype archetype = Archetype::TopLidChest; double L = 1, h = 0.3, l = 0.5; float masse = 10; V3 charniere, axe, plateau; float course = 0; std::vector<AncreCfg> ancres; };
struct ObjetCfg { std::string id, nom, effet, pile; int n = 1; float kg = 0; };           // effet : nom d'un wr::inv::ItemKind, ou grenade, roquette, renseignement, argent, objet, decor ; pile : préfixe des trois tas (_full, _half, _low)
struct CatalogueConteneurs {
  std::vector<ConteneurCfg> cfgs; std::vector<ObjetCfg> objets; std::map<std::string, std::map<std::string, std::vector<std::string>>> garnitures; std::map<std::string, std::vector<std::string>> lieux, camps; int depuis = 0;
  int objet(const std::string& id) const; int cfg(const std::string& id) const;
};
constexpr int NB_CASES = 6; enum class Lieu : uint8_t { Sol, Porte, Coffre, Siege, Perdu };
struct Case { uint8_t genre = 0; int quoi = -1, n = 0, plein = 0, munitions = 0, reserve = 0; float usure = 0; wr::inv::WeaponUpgradeLevels amel; };   // genre : 0 vide, 1 arme, 2 objet ; n sur plein : le tas baisse
struct Conteneur { int cfg = 0, id = 0, faction = -1, origine = -1, structure = -1, porteur = -1; double x = 0, y = 0, z = 0; float lacet = 0, ouverture = 0; bool ouvert = false, dedans = false, force = false, joueur = false, vole = false, pille = false, envers = false; Lieu ou = Lieu::Sol; int vehicule = -1; uint32_t sieges = 0; std::array<Case, NB_CASES> cases{}; };   // envers : prise par derrière, elle le reste dans les bras ; dedans : dans une salle ; force : serrure du coffre-fort ouverte ; sieges : bits des places prises ; faction : à qui il est, origine : d'où il vient ; porteur : le soldat qui l'a dans les bras (−1 : le joueur) ; joueur : il y a touché ; vole : pris aux siens, pas encore arrivé ; pille : pillage déjà annoncé
struct Butin { int unite = -1, source = -1; std::vector<Case> cases; };              // sac d'un voleur ; source : à qui c'était
struct Affaire { enum : uint8_t { Rien, Servir, Vider, Emporter, Rapporter, Livrer }; uint8_t quoi = 0; int c = -1, vehicule = -1, refus = -1, essais = 0; float t = 0, duree = 0, depuis = 0, pv = 0, repos = 0, refusA = 0, bloque = 0; double x = 0, z = 0; bool but = false, ouvre = false, raid = false, besoin = false, reserve = false; };   // ce qu'un soldat de l'IA fait d'un conteneur ; refus : celui qu'il n'a pas pu atteindre, jusqu'à refusA ; raid : parti loin de son escouade ; reserve : une caisse à portée a de quoi le servir
struct Depot { int genre = 0; V3 bord, poste; float cap = 0; };                     // charger ou décharger : 1 coffre ou benne, 2 siège ; bord : où les mains posent ou prennent la caisse (son dessous), au plus près de l'homme ; poste et cap : où il se tient, vers où il se tourne
struct Appret { float t = 0; double x = 0, z = 0; float cap = 0; bool sol = false; };   // avant de se baisser : durée, s ; où se placer et vers où se tourner, pour une caisse au sol
class Conteneurs {
 public:
  int place(const Conteneur& c, const Arme& a) const;                               // une ancre libre faite pour cette arme, −1 : aucune
  static float dureePrise(float kg) { return 1.3f + kg * 0.025f; } static float dureePose(float kg) { return 1 + kg * 0.012f; }   // s, DÉCLARÉS : se baisser, saisir, se relever ; plus lourd, plus lent
  static float dureeCharge(float kg) { return 1.9f + kg * 0.02f; }                   // s, DÉCLARÉE : hisser et pousser, ou tirer et prendre contre soi
  enum Op : int { Prendre, Deposer, Soulever, Poser, Charger, Asseoir, Decharger, Forcer };   // gestes du joueur qui prennent du temps
  static constexpr double PRISE_M = 0.36, POSE_M = 0.4;   // m, du centre de l'homme au bord proche de la caisse qu'il prend ou qu'il pose (DÉCLARÉS ; l'affichage lit la même place)
  static constexpr float APPRET = 0.001f; std::vector<Appret> apprets; float appreter(const Unite& u, const Conteneur& c);   // par homme. Il range d'abord son arme et se place devant la caisse ; geste() vaut APPRET pendant ce temps
  explicit Conteneurs(Monde& m); std::vector<Conteneur> C; int porte = -1;                // porte : celui que le joueur a dans les bras
  int creer(int cfg, double x, double z, float lacet, int faction, const std::string& camp, double y = -1e9); void peupler(); void tick(double dt);
  const ConteneurCfg& cfg(const Conteneur& c) const; float masse(const Conteneur& c) const; bool visible(const Conteneur& c) const;   // visible : contenu à dessiner
  V3 ancre(const Conteneur& c, int k) const; int vise(const Unite& u, int* uneCase) const;   // −1 : aucun à portée ; uneCase : la case pleine que montre la caméra, −1 : aucune
  bool ouvrir(); bool prendre(); bool deposer(); bool porter(); void finir(int quoi); void lacher();   // touches du joueur ; porter : soulève, pose, charge ou décharge selon le cas
  bool siegePris(int vehicule, int siege) const; bool fouille(int vehicule, bool vue) const;   // fouille : de quoi se faire arrêter ; vue : sans rien ouvrir
  void repousser(double& x, double& z, double y, double rayon) const; void perdus(int vehicule);
  // geste : caisse qu'il prend (APPRET tant qu'il se prépare, puis avancement, 0,01 à 1) ou pose (−1 à 0) à cet instant, au sol ou dans un véhicule ; 0 : ni l'un ni l'autre. Pour l'affichage
  float geste(const Unite& u, int& c, float* duree = nullptr) const; bool depot(const Unite& u, Depot& d) const; bool approcher(Unite& u, double dt);   // approcher : pendant le geste, un pas vers le bord du véhicule, et face à lui
  // soldats de l'IA (ia_conteneurs.cpp)
  std::vector<Butin> butins; std::vector<Affaire> affaires; long servis = 0; std::vector<float> raidA;   // raidA : par faction, heure du prochain coup de main
  bool utile(const Unite& u, const Case& q) const; void servir(Unite& u, Case& q); int valeur(const Case& q) const; float poids(const Case& q) const; int butinDe(int unite) const; int meilleure(const Conteneur& c, int unite) const; void ensacher(Conteneur& c, int k, const Unite& u); void livrer(const Unite& u); bool rendre(int mort);
  bool aServir(const Unite& u) const { return size_t(u.id) < affaires.size() && affaires[size_t(u.id)].reserve && u.munitions + u.reserve > 0; }   // il ira à la caisse : pas de ravitaillement d'office, sauf à sec
  bool emporter(Unite& u, int k); void tomber(Unite& u); bool adopter(Unite& u, int vehicule); bool sansGarde(const Vehicule& v) const; bool acces(const Conteneur& c, double& x, double& z) const; bool atteignable(const Conteneur& c, const Unite& u) const; bool tient(const Vehicule& v, const Conteneur& c) const { return rangees(v, &c, -1, nullptr, nullptr, nullptr); } void signaler(const Conteneur& c) { evenement(c, "pille"); }
 private:
  Monde& m_; float t_ = 0; int recevoir(Case& s, int source, std::string& nom, bool echanger); void devoiler(int faction);  void poserA(Conteneur& c, double x, double z, double y); void garnir(Conteneur& c, const std::string& camp, uint32_t graine); std::string campDe(int faction) const; void evenement(const Conteneur& c, const char* nature, const std::string& objet = ""); void mur(int s); void placer(const Conteneur& c, V3& p, float& lacet) const;
  bool rangees(const Vehicule& v, const Conteneur* plus, int cherche, V3* ou, float* lacet, const char** refus) const; uint32_t banquette(const Vehicule& v, const Conteneur& c, const Unite& u, const char** refus) const; bool derriere(const Vehicule& v, const Unite& u) const; bool deposable(const Unite& u, const Conteneur& c, double& x, double& z) const; bool tache(int op, int c, int k, float duree); void surprendre(const Conteneur& c);
};
}  // namespace g1

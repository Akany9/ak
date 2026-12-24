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
struct Conteneur { int cfg = 0, id = 0, faction = -1, structure = -1; double x = 0, y = 0, z = 0; float lacet = 0, ouverture = 0; bool ouvert = false, dedans = false, force = false; Lieu ou = Lieu::Sol; int vehicule = -1; uint32_t sieges = 0; std::array<Case, NB_CASES> cases{}; };   // dedans : dans une salle ; force : serrure du coffre-fort ouverte ; sieges : bits des places prises
class Conteneurs {
 public:
  explicit Conteneurs(Monde& m); std::vector<Conteneur> C; int porte = -1;                // porte : celui que le joueur a dans les bras
  int creer(int cfg, double x, double z, float lacet, int faction, const std::string& camp); void peupler(); void tick(double dt);
  const ConteneurCfg& cfg(const Conteneur& c) const; float masse(const Conteneur& c) const; bool visible(const Conteneur& c) const;   // visible : contenu à dessiner
  V3 ancre(const Conteneur& c, int k) const; int vise(const Unite& u, int* uneCase) const;   // −1 : aucun à portée ; uneCase : la case pleine que montre la caméra, −1 : aucune
  bool ouvrir(); bool prendre(); bool deposer(); bool porter(); void finir(int quoi); void lacher();   // touches du joueur ; porter : soulève, pose, charge ou décharge selon le cas
  bool siegePris(int vehicule, int siege) const; bool fouille(int vehicule, bool vue) const;   // fouille : de quoi se faire arrêter ; vue : sans rien ouvrir
  void repousser(double& x, double& z, double y, double rayon) const; void perdus(int vehicule);
 private:
  Monde& m_; float t_ = 0; void garnir(Conteneur& c, const std::string& camp, uint32_t graine); std::string campDe(int faction) const; void evenement(const Conteneur& c, const char* nature, const std::string& objet = ""); void mur(int s); void placer(const Conteneur& c, V3& p, float& lacet) const;
  bool atteignable(const Conteneur& c, const Unite& u) const; bool rangees(const Vehicule& v, const Conteneur* plus, int cherche, V3* ou, float* lacet, const char** refus) const; uint32_t banquette(const Vehicule& v, const Conteneur& c, const Unite& u, const char** refus) const; bool derriere(const Vehicule& v, const Unite& u) const; bool deposable(const Unite& u, const Conteneur& c, double& x, double& z) const; bool tache(int op, int c, int k, float duree); void surprendre(const Conteneur& c);
};
}  // namespace g1

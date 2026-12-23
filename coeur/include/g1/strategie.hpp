// Couche stratégique légère : secteurs et moral local, ravitaillement réel, radar et contacts, frappes et tension, coalitions.
// Règles de calcul : warender (wr/strategic_sector.hpp). Ici, le branchement sur le Monde. Deux cadences, en temps RÉEL :
//   couche 3, 0,5 Hz : présence ennemie, contacts, patrouilles alliées, violations de neutralité
//   couche 4, 0,2 Hz : infrastructures, ravitaillement, moral, insurrection, retombées, décisions de frappe
// Un secteur = les cellules les plus proches d'un point fort (QG, avant-poste, caserne, aérodrome…) ; il appartient à qui tient ce point.
#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <vector>
#include <wr/strategic_divisions.hpp>
#include <wr/strategic_sector.hpp>
#include <wr/world_hierarchy.hpp>
#include "core.hpp"

namespace g1 {
class Monde;
struct Secteur {
  wr::strat::StrategicSector s; int ancre = -1; double x = 0, z = 0; int cellules = 0; double pvDepart = 0; int amis = 0, hostiles = 0; bool relie = true, source = false;
};
struct Piste {   // contact tel qu'une faction le connaît : position estimée, jamais la composition tant qu'il n'est pas vu
  int id = 0; double x = 0, z = 0; float rayon = 0, age = 0; wr::strat::DetectionState etat = wr::strat::DetectionState::Unseen; int faction = -1, nb = 0; bool transmise = false;   // faction, nb : −1 et 0 tant qu'il est inconnu
};
// Pont abîmé ou détruit : qui le répare, ou pourquoi personne ne le fait. L'avancement est la solidité de la structure (Structure::pv).
enum class Arret : uint8_t { Aucun, Rive, Ennemi, Materiel, Interdit };              // en travaux ou intact ; aucune rive ravitaillée ; ennemi proche ; ni biens ni achat possible ; refus du Commandant
struct Chantier { int structure = -1, faction = -1; Arret arret = Arret::Aucun; bool interdit = false; std::vector<int> rives; };
struct Provisoire { int structure = -1, faction = -1, hommes = 0, escouade = -1; double x = 0, z = 0, avX = 0, avZ = 0; bool arretee = true; };   // x, z : où se tiennent les sapeurs ; escouade, avX, avZ : IA seulement, objectif à lui rendre
struct Frappe { wr::strat::StrikeKind type; int faction, cible; double x, z; uint64_t arrivee; bool represailles; wr::strat::TargetedBombardment b; };   // b : dégâts matériels non lus, ce sont les explosions qui les font
struct Retombee { double x, z; float rayon, heures; };

class Strategie {
 public:
  explicit Strategie(Monde& m);
  void tick();                                                                     // à chaque tick : ne fait rien hors de ses cadences
  int secteurDe(double x, double z) const;                                         // −1 : hors de la carte
  const Secteur* secteur(double x, double z) const { const int k = secteurDe(x, z); return k < 0 ? nullptr : &secteurs[size_t(k)]; }
  float production(const Structure& s) const;                                      // 0 à 1, doctrine non comprise
  float plafondMoral(const Unite& u) const;                                        // moral au plus d'un soldat, selon le secteur où il est
  void marquer() { aRefaire_ = true; }                                             // dépôt, pont ou point fort touché : ravitaillement refait au tick suivant
  void detruite(int structure); void bombarde(double x, double z, float rayon);
  // coalitions
  bool a(int de, int vers, wr::strat::TreatyFlags t) const { return de >= 0 && vers >= 0 && (traites[size_t(de) * nf + size_t(vers)] & t) != 0; }
  bool allies(int p, int q) const { return p == q || a(p, q, wr::strat::Alliance); }
  bool peutPasser(int faction, int proprio) const;                                 // chez soi, chez l'allié, avec un droit de passage, ou en pays ennemi
  bool noeudInterdit(int faction, int noeud) const;                                // un convoi ne traverse ni secteur ennemi, ni neutralité
  void fixer(int de, int vers, uint8_t t, bool actif);                             // sans condition (scénario, script) ; alliance et passage : réciproques
  bool traiter(int de, int vers, uint8_t t, bool actif, std::string& refus);       // proposition du joueur : l'autre accepte ou non
  void diplomatie(); void guerreDeclaree(int agresseur, int cible); float embargo(int f) const;   // part des partenaires qui ne commercent plus
  // escalade
  bool frapper(int faction, wr::strat::StrikeKind type, double x, double z, bool represailles, std::string& refus);
  // génie (genie.cpp)
  bool site(double x, double z, double dx, double dz, StructureCfg& c, std::string& refus) const;   // franchissement le plus court à cet endroit, ou axe du pont coupé
  const Provisoire* pontProvisoire(int faction, double x, double z, double dx, double dz, std::string& refus);   // nul si refusé
  void construire(double secondes); static bool vivante(const Unite& u);
  float moralMondial() const;
  void reparer(double heures);                                                     // ponts : par la faction dont une rive est ravitaillée et sans ennemi proche

  std::vector<Secteur> secteurs; std::vector<uint8_t> carte; std::vector<std::vector<Piste>> pistes;   // carte : secteur de chaque cellule ; pistes : par faction
  std::vector<Chantier> ponts; std::vector<Provisoire> provisoires; std::vector<uint8_t> traites; std::vector<Frappe> frappes; std::vector<Retombee> retombees; std::vector<std::array<int, 3>> arsenal; float tension = 0;
  size_t nf = 0; bool enFrappe = false; int civilesDetruites = -1; double coutUs = 0; int patrouilles() const { return int(patrouilles_.size()); }
  bool occupee(int faction, int escouade) const { for (auto& p : patrouilles_) if (p.faction == faction && p.escouade == escouade) return true; for (auto& p : provisoires) if (p.faction == faction && p.escouade == escouade) return true; return false; }   // en patrouille alliée ou sur un pont
  wr::strat::WorldHierarchy hierarchie; float delaiRadio(double x, double z, int f) const { const int k = secteurDe(x, z); return k < 0 || f < 0 ? 1.f : hierarchie.radio_factor(uint32_t(k), uint16_t(f)); }   // hierarchie.cpp
  std::vector<std::vector<int>> voisins;                                           // secteurs qui se touchent
 private:
  void batirHierarchie(); void copierProvinces(); void suivreHierarchie(double heures); std::vector<int> qg_;                    // structure de chaque QG
  struct Patrouille { int faction, escouade, secteur; double avX, avZ; };
  void presence(); void detecter(); void transmettre(); void patrouiller(); void neutralite(float dt);
  void infrastructures(); void ravitaillement(); void moral(double heures); void subirRetombees(double heures); void decider(); void impact(const Frappe& f);
  bool masque(double x0, double y0, double z0, double x1, double y1, double z1) const; const DoctrineCfg& doctrine(int f) const;
  void evenement(const std::string& corps); bool payer(int f, double biens); void ouvrir(Provisoire& p); void retirer(int structure); void sapeurs();
  Monde& m_; std::vector<int> noeudSecteur_; std::vector<char> desservi_; std::vector<char> avaitSource_; std::vector<float> violation_; std::vector<int> effectif_; std::vector<uint64_t> tireA_; std::vector<Patrouille> patrouilles_; bool aRefaire_ = true; int prochaine_ = 1; uint64_t derniereAlerte_ = 0;
};
}  // namespace g1

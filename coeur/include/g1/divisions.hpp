// Divisions : une vue commandable de ce que le jeu simule déjà. Infanterie = une escouade ; ravitaillement = un convoi ; bombardement = la batterie d'un dépôt.
// Itinéraire calculé seulement à l'ordre et quand le réseau change (pont coupé, réparé ou posé) ; suivi à 0,5 Hz. En temps compressé, la colonne avance au rythme du jeu.
#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include <wr/strategic_divisions.hpp>
#include <wr/strategic_intent.hpp>
#include "core.hpp"

namespace g1 {
class Monde;
class Divisions {
 public:
  enum class Etat : uint8_t { Arret, Marche, Contact, Bloque };
  struct Point { double x = 0, z = 0; float duree = 0; bool etape = false; };      // duree : s de jeu depuis le point précédent ; etape : posée par le joueur
  struct Division { wr::strat::StrategicDivision d; int groupe = -1, convoi = -1, effectif = 0; double x = 0, z = 0; Etat etat = Etat::Arret; std::vector<Point> trace; size_t suivant = 0; bool vue = false, contact = false, prudent = false; float calme = 0; double essaiX = 1e30, essaiZ = 1e30; };   // prudent : tracé d'état-major, contourne les ennemis connus
  explicit Divisions(Monde& m) : m_(m) {}
  void tick();
  bool deplacer(uint32_t id, double x, double z, bool ajouter, bool attaque, std::string& refus);
  void annuler(uint32_t id); void annulerGroupe(int groupe);
  void convoiPerdu(const Convoi& c); float ravitaillement(const Unite& u) const;
  bool acquise(int faction, double x, double z) const;                             // cible d'artillerie : vue par un éclaireur, écho radar récent, ou bâtiment porté sur la carte
  float duree(const Division& d) const;                                            // s de jeu jusqu'au bout
  // états-majors de l'IA (etat_major.cpp) : posture, puis itinéraires. Une opération : rassemblement hors de vue, puis assaut ensemble, chacun par son côté.
  struct Operation { int faction = -1, secteur = -1, hommes = 0; std::vector<uint32_t> divisions; std::vector<std::pair<float, float>> rassemblement; bool assaut = false; double age = 0, limite = 0; };   // s de jeu
  struct Camp { wr::strat::Intent intention; wr::strat::FrontPicture tableau; bool decide = false; double depuis = 1e9; std::vector<uint8_t> origine; };
  std::vector<Camp> camps; std::vector<Operation> operations; long ordresIA = 0;
  float ennemisConnus(int faction, int secteur) const;                             // d'après ses pistes ; un secteur ennemi dont on ne sait rien est supposé tenu par une escouade, deux pour un QG
  std::vector<Division> liste; double coutUs = 0; long calculs = 0;
 private:
  void etatsMajors(double secondes); void decider(int f); void conduire(double secondes); void rejoindre(); bool libre(const Division& d) const; bool lancer(Division& d, const std::vector<wr::strat::GpsWaypoint>& etapes); void annoncer(int f, const char* quoi, int secteur, int nb); bool danger(int f, double ax, double az, double bx, double bz, double ox, double oz) const;
  void recenser(); void corridors(); void suivre(Division& d); bool avancer(Division& d, double dt, bool premier); bool engager(const Division& d); bool franchi(Division& d); void deplacerConvoi(Division& d, std::string& refus, bool& ok);
  bool troncon(const Division& d, double ax, double az, double bx, double bz, std::vector<Point>& r); bool degage(double ax, double az, double bx, double bz, bool murs = true) const; float degats(double x, double z) const;
  bool refaire(Division& d); void evenement(const Division& d, const char* etat); void ordre(Division& d, double x, double z); Division* trouver(uint32_t id); int chef(const Division& d) const;
  Monde& m_; std::vector<wr::strat::CorridorEdge> champs_; size_t noeuds_ = 0; long reseau_ = -1; uint32_t prochain_ = 1;
};
}  // namespace g1

// Branchement de wr_combat (warender/) sur le Monde : perception, croyances, stress, moral, abris, ordres et transmissions des
// unités de la bulle TPS. Choisi par "ia": "wr" dans data/reglages.json ; "simple" garde Monde::tickIA.
//   - l'indice d'un soldat est celui de son unité ; une escouade = un groupe d'unités créées à la suite avec la même appartenance
//   - camps = factions, plus un camp pour le joueur : tant que sa couverture tient, personne ne le tient pour hostile
//   - wr_combat raisonne à plat (y = 0) : le relief et les ponts sont ajoutés ici, au moment du lancer de rayon
//   - une escouade entière est détaillée ou en sommeil (SimLOD), jamais coupée en deux
#pragma once
#include <memory>
#include <string>
#include <vector>
#include <wr/npc_roles.hpp>
#include <wr/wr_combat.hpp>
#include "core.hpp"

namespace g1 {
class Monde;
void deplacer(Monde& m, Unite& u, float vx, float vz, double dt);                  // combat.cpp : inertie, relief, eau, murs

class Navigation {   // grille de 2 m, calculée par tuiles de 128 m à la demande ; au-delà de 200 m, le graphe routier prend le relais
 public:
  explicit Navigation(const Monde& m) : m_(m) {}
  void actualiser();                                                              // à chaque tick : terrain modifié ou structure détruite → tuiles à refaire
  float sol(double x, double z) const;                                            // terrain, ou tablier de pont intact
  bool libre(double x, double z) const;
  bool direct(double ax, double az, double bx, double bz) const;
  bool chemin(wr::ai::Point a, wr::ai::Point b, std::vector<wr::ai::Point>& r) const;
  static bool dansSalle(const Monde& m, wr::ai::Point& p);                          // ramène p au large des murs s'il est dans un bâtiment ouvert
  void abris(wr::ai::Point c, float rayon, std::vector<wr::ai::Abri>& r) const;    // angles des bâtiments debout
 private:
  struct Case { float y = 0; bool plein = true; };
  struct Tuile { uint32_t version = 0; std::vector<Case> c; };
  struct Angles { uint32_t version = 0; std::vector<wr::ai::Abri> a; };
  const Case& lire(int i, int j) const; void remplir(int ti, int tj) const; int ix(double v) const; double centre(int i) const { return (i + 0.5) * PAS - moitie_; }
  bool passe(int i, int j, int u, int v) const; bool parDehors(wr::ai::Point a, wr::ai::Point b, std::vector<wr::ai::Point>& r) const; bool local(wr::ai::Point a, wr::ai::Point b, std::vector<wr::ai::Point>& r) const; int voisinLibre(double x, double z) const; bool degage(double x, double z) const;
  static constexpr double PAS = 2; static constexpr int COTE = 64, SECTEUR = 32;
  const Monde& m_; int n_ = 0, nt_ = 0, ns_ = 0; double moitie_ = 0; uint32_t version_ = 1; int revision_ = -1, debout_ = -1; size_t nb_ = 0;
  std::vector<std::vector<int>> secteurs_; mutable std::vector<Tuile> tuiles_; mutable std::vector<Angles> angles_; mutable std::vector<int> cout_, pere_; mutable std::vector<uint32_t> vu_; mutable uint32_t tour_ = 0;
};

class IaEscouade final : public wr::ai::Terrain {
 public:
  IaEscouade(Monde& m, const std::string& reglages, std::string& avertissement);
  void avant(double dt);                                                           // début du tick : état du Monde → wr_combat, sommeil, décisions
  void agir(Unite& u, double dt);                                                  // intention → déplacement, regard, tir
  bool detaillee(const Unite& u) const; bool enAssaut(int id) const;   // son escouade nettoie un bâtiment ou se bat : elle laisse les portes ouvertes derrière elle
 
  // faits du combat
  void tir(const Unite& u); void balle(const Unite& u, double distance, int tireur); void blesse(const Unite& u, float pvAvant, int tireur, bool silencieux = false); bool sait(const Unite& u, const Unite& ennemi) const; void souffle(const Unite& u); void grenade(double x, double z, float rayon, float delai);
  // Terrain
  bool vue(wr::ai::Point a, wr::ai::Point b) const override;
  void abris(wr::ai::Point c, float r, std::vector<wr::ai::Abri>& s) const override { nav.abris(c, r, s); }
  bool chemin(wr::ai::Point a, wr::ai::Point b, std::vector<wr::ai::Point>& r) const override { return nav.chemin(a, b, r); }
  wr::ai::Point poser(wr::ai::Point p) const override; wr::ai::Point ici(const Unite& u) const;   // hauteur au-dessus du terrain : celle d'un plancher, ou zéro

  // ordres du joueur : ils passent avant l'objectif de l'état-major, jusqu'à « Reprendre »
  enum class EtatOrdre : uint8_t { Aucun, Transmis, EnCours, EnPlace, Rompu, SansReponse };   // Rompu : l'escouade a cassé l'ordre (pertes, moral) ; elle le reprend une fois au calme
  static constexpr int SUIVRE = 8;                                                 // après TypeOrdre::Nettoyer
  struct VueEscouade { int id, unite, type, vivants, effectif; EtatOrdre etat; wr::ai::Point pos, cible; float moral; bool contact, commandable, detaillee, discrete; };
  std::vector<VueEscouade> escouades() const;                                      // celles de la faction du joueur qui ont encore quelqu'un
  bool ordre(int groupe, int type, bool discret, const wr::ai::Point* ou, std::string& refus);   // type : TypeOrdre (Autonome = reprendre l'objectif) ou SUIVRE ; ou : point désigné, facultatif

  // pour les divisions (divisions.hpp)
  void inscrire() { ajouter(); }                                                   // renforts arrivés pendant la vue stratégique, où l'IA de combat dort
  int nbGroupes() const { return int(G.size()); } const std::vector<int>& membres(int g) const { return G[size_t(g)].u; } int groupeDe(int unite) const { return unite >= 0 && size_t(unite) < groupe_.size() ? groupe_[size_t(unite)] : -1; }
  bool auContact(int g) const { return G[size_t(g)].detail && C.E[size_t(G[size_t(g)].esc)].aContact; } bool praticable(wr::ai::Point& p) const { return accessible(p); }
  bool disponible(int g) const { const Groupe& q = G[size_t(g)]; return !q.joueur && !q.ronde && !q.parJoueur && !q.muet; }   // ni au joueur, ni de ronde
  void marche(int g);                                                              // elle suit l'objectif de ses hommes : ni ordre du joueur, ni ronde, ni chef de bataillon
  void choc(double x, double z, float rayon, float force);                         // bombardement : stress immédiat, qui baisse avec la distance
  void ebranler(int faction, const std::vector<char>& secteurs, float force);       // QG perdu : stress des siens dans ces secteurs
  bool renseigner(int faction, double x, double z, float rayon, float portee);
  void bruit(double x, double z, bool tir) { F.bruit({float(x), 0, float(z)}, tir); }
  // équipée : l'escouade prend ses véhicules pour un long trajet ou un coup de main, et revient avec (ia_equipee.cpp)
  struct Equipee { enum Phase : uint8_t { Rien, Embarque, Roule, SurPlace }; uint8_t phase = Rien; bool force = false, raid = false, retour = false; float depuis = 0, repos = 1, calme = 0; double x = 0, z = 0, bx = 0, bz = 0, ox = 0, oz = 0; std::vector<int> v; std::vector<std::array<int, 3>> places; int partis = 0; };   // x z : but ; bx bz : d'où il est parti ; ox oz : l'objectif d'avant ; places : homme, véhicule, siège
  bool resteABord(const Unite& u) const; void armeABord(Unite& u); void armeDuSiege(Unite& u); bool enCoup(int u) const { const int g = groupeDe(u); return g >= 0 && G[size_t(g)].eq.raid; } const Equipee& equipee(int g) const { return G[size_t(g)].eq; }
  float adresse(const Unite& u) const;                                            // 0 : recrue ; 1 : tireur d'élite
  Navigation nav; wr::ai::Combat C; wr::npc::RoleTable roles, rolesCivils;   /* au numéro de l'unité, au numéro du civil */ wr::ai::Foule F; long bloques = 0, degagements = 0;   // degagements : pas de côté pour sortir le canon d'un mur
 private:
  struct Visee { int cible = -1, k = 0; float a = -1e9f, t = 0, eL = 0, eT = 0, h = 0, refaire = 0, cherche = 0; int8_t mur = 0; bool pas = false; double x = 0, z = 0; };   // ia_tir.cpp. k : point visé, −1 aucun ; a, t : dernière fois, durée ; eL, eT : erreur de la main, rad ; h : m au-dessus de ses pieds ; mur : 1 le décor, 2 un des siens ; pas : le pas de côté qui dégage la ligne
  struct Suivi { float ecartX = 0, ecartZ = 0, contactX = 0, contactZ = 0, vire = 0; float soupcon = 0; Visee visee; float son = 0, fige = 0; double x = 0, z = 0; bool repli = false; std::vector<wr::ai::Point> route; size_t etape = 0; double butX = 1e30, butZ = 1e30; float butY = 0; float refaire = 0; int64_t murDe = INT64_MIN; bool mur = false; float murX = 0, murZ = 0, murD = 0, murLong = 0, guet = 0; };   // murLong : de combien il s'écarte de l'angle ; guet : s passées contre lui depuis son dernier coup d'œil ; mur : celui de l'abri murDe, sens et distance
  struct Traque { int homme = -1, cible = -1; float depuis = 0, fige = 0, plante = 0; double x = 0, z = 0; };                          // un homme parti éliminer une sentinelle au corps à corps
  struct Groupe { std::array<Traque, 2> traques; float traqueA = 0; std::vector<int> u; int esc = -1; double objX = 0, objZ = 0; bool proche = false, detail = false, joueur = false, ronde = false; float calme = 0;
    bool parJoueur = false, suit = false, muet = false, arrive = false, designe = false; EtatOrdre etat = EtatOrdre::Aucun; wr::ai::Ordre ordre; wr::ai::Point vise; int iRonde = -1, cfg = -1, bat = -1, rang = 0; float releveA = 0, nettoieA = -1e9f, emis = 0, casse = 0; double avX = 0, avZ = 0; Equipee eq; uint8_t inv = 0; int invBat = -1; float invCalme = 0, guet = 0; wr::ai::Point guetP; bool guetOk = false; };   // inv : bâtiment ennemi à prendre, 1 approche, 2 fouille, 3 pris ; avX, avZ : objectif de l'état-major, rendu par « Reprendre »
  bool soupconner(Unite& u, Suivi& v, wr::ai::Soldat& s, double dt); void peupler(); void naitre(size_t civil); void trottoirs(); bool ecouterTemoin(Unite& u, Suivi& v, const wr::ai::Soldat& s, double dt); void civils(double dt); void ecarterCivils(double dt); void secourir(); void ecouter(); void voitures(); bool civilDansLaLigne(const Unite& u, double x, double z) const; std::vector<Suivi> suiviC_; public: int ajouterCivil(double x, double z, float lacet); long temoignages = 0; private:
  void relever(Groupe& g); void rattacher(size_t depuis); void detacher(Groupe& g); void reprendre(Groupe& g);
  std::vector<int> salles(int interieur, wr::ai::Point depuis); int batiment(wr::ai::Point p, double marge) const; void nettoyerSeul(Groupe& g);
  void equipees(double dt); void deciderEquipee(int k); void clore(Groupe& g); bool partir(Groupe& g, double x, double z, bool raid, bool retour); bool trajet(const Vehicule& v, double x, double z, double recul, std::vector<V3>& r) const; bool embarquer(Unite& u, Suivi& v, const wr::ai::Soldat& s, double dt); bool reprendrait(const Groupe& g, double x, double z, double rayon) const;   // ia_equipee.cpp
  bool investir(Groupe& g, const Unite& t, double dt); wr::ai::Point posteDeGuet(int interieur, wr::ai::Point porte, wr::ai::Point ici); bool discrete(int g) const { return g >= 0 && C.E[size_t(G[size_t(g)].esc)].ordre.posture == wr::ai::Posture::Discrete; }
  static constexpr double ROTATION_MAX = 4.2; bool ignore(const Groupe& g, const Unite& o) const; void traquer(int k, double dt); bool approcher(Unite& u, Suivi& v, const wr::ai::Soldat& s, double dt); bool enTraque(int g) const { return g >= 0 && (G[size_t(g)].traques[0].homme >= 0 || G[size_t(g)].traques[1].homme >= 0); }   // ia_traque.cpp
  bool porter(Unite& u, Suivi& v, const wr::ai::Soldat& s, double dt); bool cachable(const Unite& u) const; void rentrer(Unite& u); void reprendreArme(Unite& u); int nues_ = -1; void dire(const Unite& u, const char* quoi);   // ia_port.cpp
  enum class Range : uint8_t { Garder, Coffre, Siege }; Range ouRanger(const Unite& u, const Vehicule& v, int siege) const; bool auPoing(Unite& u, double reste, double dt); bool auCoffre(Unite& u, Suivi& v, Vehicule& q, double dt); bool vehicules(Unite& u, Suivi& v, const wr::ai::Soldat& s, double dt);   // ia_vehicules.cpp
  bool caisses(Unite& u, Suivi& v, const wr::ai::Soldat& s, double dt); bool affaire(Unite& u, const wr::ai::Soldat& s, bool sec);   // ia_conteneurs.cpp
  bool equiper(Unite& u, const wr::ai::Soldat& s, double dt); int corpsUtile(const Unite& u, double portee) const; const ArmeSol* sonArme(const Unite& u, double portee) const;   // gestes d'équipement ; vrai : le geste l'occupe tout entier
  bool derriereMuret(Unite& u, const wr::ai::Soldat& s, double dt) const; bool adosser(Unite& u, Suivi& v, const wr::ai::Soldat& s) const; void ajouter(); void sommeil(); void ordres(double dt); void tenirOrdre(int k, double dt); void emettreOrdre(Groupe& g, wr::ai::Point d); void annoncer(int k, const char* etat); bool commandable(const Groupe& g) const; int chef(const Groupe& g) const; bool accessible(wr::ai::Point& p) const; void relations(); void viser(Unite& u, const wr::ai::Intention& i, double dt); int ligneDeTir(const Unite& u, double cx, double cz, double cy, double x, double y, double z, int cible) const; int choisirPoint(const Unite& u, double cx, double cy, double cz, const Unite& o, double ecart, int& mur) const; void pointVise(const Unite& o, int k, double cx, double cz, double& x, double& y, double& z) const; bool placeDegagee(const Unite& u, const Unite& o, double ecart, double& x, double& z) const; void replier(Unite& u, Suivi& v, double dt); bool suivre(Unite& u, Suivi& v, double x, double z, float vitesse, double dt, float etage = 0);
  bool connu(int id) const { return id >= 0 && size_t(id) < C.S.size(); }
  Monde& m_; std::vector<Suivi> suivi_; std::vector<Groupe> G; std::vector<float> coupA_; std::vector<int> groupe_; uint64_t dernier_ = 0;
};
}  // namespace g1

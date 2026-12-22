// wr_combat : IA de combat, du duel au bataillon. Aucun agent ne lit la position réelle d'un ennemi qu'il ne voit pas : il agit sur ce qu'il croit.
//   soldat    : perception, croyance (position estimée et rayon d'incertitude), stress, moral, choix d'un abri vérifié par lancers de rayon
//   escouade  : chef, binômes d'appui et de manœuvre, secteurs, bonds alternés, ordres reçus par radio avec délai
//   bataillon : répartit les escouades (fixer, déborder, progresser, réserve, repli) d'après les seuls comptes rendus reçus
// Le jeu écrit pos, regard, vitesse, sante, munitions ; il lit Intention. Aucune trigonométrie : seulement + − × ÷ et sqrt.
// Toutes les valeurs de Reglages sont DÉCLARÉES (data/wr_declares.json, section « combat »).
#pragma once
#include <wr/wr_anim.hpp>
#include <wr/wr_vec.hpp>

#include <array>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace wr::ai {
using anim::Point;

inline uint32_t brasser(uint32_t g) { g += 0x9e3779b9u; g = (g ^ (g >> 16)) * 0x85ebca6bu; g = (g ^ (g >> 13)) * 0xc2b2ae35u; g ^= g >> 16; return g ? g : 1; }   // petites graines : premiers tirages quand même répartis
struct Abri { Point pos, tir; };                      // pos : à couvert, accroupi ; tir : d'où l'on tire (même point derrière un muret, un pas de côté à un angle)
class Terrain {                                       // fourni par le jeu (Jolt, navigation)
 public:
  virtual ~Terrain() = default;
  virtual bool vue(Point a, Point b) const = 0;                                        // rien de solide entre a et b
  virtual void abris(Point centre, float rayon, std::vector<Abri>& r) const = 0;       // ajoute à r
  virtual bool chemin(Point de, Point vers, std::vector<Point>& r) const = 0;          // remplit r, arrivée comprise ; faux : inaccessible
};

struct Reglages {
  float vueMax = 150, vueCone = 0.5f, vuePres = 4;                 // m ; cosinus du demi-angle ; m : perçu même hors du regard
  float reactionMin = 0.2f, reactionMax = 0.4f;                    // s : alerte, calme
  float incertVue = 0.5f, incertVitesse = 2.5f, incertMax = 40;    // m ; m/s ; m
  float oubli = 45, doute = 4;                                     // s sans nouvelle avant l'oubli ; s d'observation avant d'aller voir
  float ouieTir = 220, ouiePas = 12, ouieErreur = 0.15f;           // m ; m ; erreur de position, part de la distance
  float cri = 30, criDelai = 0.25f, radioMin = 0.3f, radioMax = 0.8f;   // m ; s
  float ballePres = 3, stressBalle = 0.12f, stressTouche = 0.35f, stressBaisse = 0.12f;   // m ; par balle au ras ; par blessure ; par s
  float cloue = 0.6f, rupture = 0.3f;                              // stress qui cloue au sol ; moral sous lequel l'agent décroche
  float moralAllie = 0.12f, moralChef = 0.2f, moralSeul = 0.04f, moralHausse = 0.01f;     // par perte ; idem ; par s, isolé ou en tenaille ; par s
  float succession = 3;                                            // s sans chef avant qu'un autre prenne la tête
  float abriRayon = 22, bond = 18, flanc = 40, portee = 120;       // m
  float rafale = 1.6f, pause = 1.4f, rechargeSeuil = 0.15f;        // s ; s ; part du chargeur
  float marche = 1.4f, course = 4.5f, tactique = 2.6f;             // m/s
  float dispersion = 0.004f, dispMouvement = 0.012f, dispStress = 0.03f;                  // rad
  float ligneAllie = 0.9f;                                         // m : marge autour d'un allié dans la ligne de tir
  float lodProche = 60, lodMoyen = 150;                            // m de la caméra : 10 Hz, 5 Hz, puis 2 Hz
};

enum class Alerte : uint8_t { Calme, Doute, Combat, Recherche };
enum class Origine : uint8_t { Vue, Son, Transmis };
struct Contact {
  int cible = -1;                                     // −1 : indice sans identité (bruit, tir subi)
  Point pos, vitesse; float vuA = -1e9f, rayon0 = 0;  // position estimée ; instant de l'information ; incertitude à cet instant
  float eveil = 0, connuA = 1e9f; bool visible = false, confirme = false; Origine origine = Origine::Vue;
};
enum class Geste : uint8_t { Patrouiller, Observer, Enqueter, Couvrir, Appuyer, Manoeuvrer, Recharger, Clouer, Decrocher };
struct Intention {
  Geste geste = Geste::Patrouiller; Point destination, regard{0, 0, 1};                    // regard : direction voulue, horizontale
  float vitesse = 0, dispersion = 0; bool accroupi = false, viser = false, tir = false, recharger = false; Point tirSur; int secteur = 0;
};
enum class Role : uint8_t { Appui, Manoeuvre };

struct Soldat {
  int camp = 0, escouade = -1; bool joueur = false;                                       // joueur : perçu et prévenu comme les autres, jamais commandé
  Point pos, regard{0, 0, 1}; float vitesse = 0, sante = 1, munitions = 1; bool accroupi = false;   // écrits par le jeu
  Intention intention; Alerte alerte = Alerte::Calme; float stress = 0, moral = 1;
  std::array<Contact, 5> contacts; Role role = Role::Appui;
  bool vivant() const { return sante > 0; }
  // interne
  uint32_t alea = 1;                                                                     // tirage propre à chacun : ce qui arrive à l'un ne change rien pour l'autre
  float prochain = 0, avant = 0, phaseTir = 0, douteDepuis = -1, replanifier = 0, bloque = 0; bool enRafale = false, aAbri = false; Abri abri; int64_t cleAbri = 0, cleEvitee = INT64_MIN;
  std::vector<Point> route; size_t etape = 0; Point but{1e9f, 0, 0}, menaceAbri;
};

enum class TypeOrdre : uint8_t { Autonome, Tenir, Supprimer, DeborderGauche, DeborderDroite, Bonds, Repli };
enum class Posture : uint8_t { Discrete, Defensive, Agressive };   // Discrete : ne tire que sur une cible vue
struct Ordre { TypeOrdre type = TypeOrdre::Autonome; Posture posture = Posture::Defensive; Point cible; float rayon = 12; float emisA = 0; bool accuse = false; };
struct Escouade {
  int camp = 0, chef = -1; std::vector<int> membres; int bataillon = -1; Ordre ordre;      // ordre reçu
  TypeOrdre effectif = TypeOrdre::Autonome;                                               // ce que l'escouade fait vraiment : le moral peut casser un ordre
  uint32_t alea = 1; float moral = 1, stress = 0; int vivants = 0; bool aContact = false; Point menace;       // croyance du chef
  float sansChefDepuis = -1, prochain = 0, bondDepuis = 0; int element = 0; int cote = 1;  // élément qui bouge ; côté du débordement
};
struct Bataillon {
  int camp = 0; std::vector<int> escouades; Point objectif; bool actif = true; float prochain = 0;
  struct Rapport { bool contact = false; Point pos, menace; float recuA = -1e9f, moral = 1; int vivants = 0; }; std::vector<Rapport> rapports;
};
enum class TypeMessage : uint8_t { ContactVu, Ordre, Compte };
struct Message { TypeMessage type = TypeMessage::ContactVu; int de = -1, escouade = -1, bataillon = -1; bool cri = false; float livreA = 0; Contact contact; Ordre ordre; Bataillon::Rapport rapport; };

class Combat {
 public:
  Combat(const Terrain& t, const Reglages& r, uint32_t graine = 1) : T(t), R(r), alea_(brasser(graine)) {}
  int escouade(int camp, const std::vector<Point>& places, Point regard);                  // le premier est le chef
  int bataillon(int camp, const std::vector<int>& escouades, Point objectif);
  void ordonner(int escouade, const Ordre& o, Point commandant);                           // le joueur ou le bataillon ; transmis par radio, sans délai à portée de voix
  void pas(float dt);
  // faits signalés par le jeu
  void tirEntendu(int tireur);
  void pasEntendu(int marcheur);
  void balleProche(int id, float distance, Point origine);
  void blesse(int id, float degats, Point origine);
  void signaler(int id, int ennemi, Point ou);                                             // renseignement sûr donné à un agent (joueur qui désigne une cible, caméra)
  const Contact* menace(int id) const;                                                     // contact confirmé le plus pressant, ou nul
  float incertitude(const Contact& c) const;

  std::vector<Soldat> S; std::vector<Escouade> E; std::vector<Bataillon> B; Point camera; float temps = 0;
  struct Compteurs { long rayons = 0, chemins = 0, messages = 0, perdus = 0, tirsRetenus = 0; } compteurs;

 private:
  const Terrain& T; Reglages R; uint32_t alea_; std::vector<Message> file_; std::unordered_map<int64_t, int> reserve_;
  std::unordered_map<int64_t, std::vector<int>> grille_; std::vector<Abri> tmpAbris_; std::vector<Point> tmpRoute_; float grilleA_ = -1; int cheminsPas_ = 0;
  bool vue(Point a, Point b); void regrouper(); Contact* place(Soldat& s, int cible, Point pos);
  void recevoir(int id, const Contact& c, Origine o, float marge); void annoncer(int id, const Contact& c); void livrer(const Message& m);
  void percevoir(int id, float dt); void ressentir(int id, float dt); void decider(int id, float dt); void conduire(Escouade& e, int ie); void commander(Bataillon& b, int ib);
  bool chercherAbri(int id, Point centre, float rayon, Point menace, bool tirer); void lacherAbri(Soldat& s);
  void aller(int id, Point but, float vitesse, const Point* menace); bool ligneAmie(int id, Point vers); void tirer(int id, const Contact& c, float dt); void mourir(int id);
};

anim::Commande versGraphe(const Soldat& s);           // vitesse et angle pour wr::anim::Graphe (couche PES)
bool chargerReglages(Reglages& r, const std::string& texte, std::string& erreur);

// Civils : calme → doute → fuite. Un point d'intérêt (banc, mur, téléphone) offre une place, un cap et un clip.
enum class TypePoint : uint8_t { Assis, Adosse, Telephone, Discussion };
struct PointInteret { TypePoint type = TypePoint::Assis; Point pos, cap{0, 0, 1}; int occupant = -1; };
enum class EtatCivil : uint8_t { Marche, Occupe, Doute, Fuite };
struct Civil { Point pos, regard{0, 0, 1}, but; EtatCivil etat = EtatCivil::Marche; float vitesse = 0; int point = -1; Point danger; float jusqua = 0, reagitA = 1e9f, prochain = 0; bool grave = false; };
struct ReglagesFoule { float marche = 1.3f, fuite = 4.8f, reactionMin = 0.2f, reactionMax = 0.45f, doute = 3, distanceFuite = 60, ouieTir = 120, ouieBruit = 15, proche = 30, moyen = 80; };
class Foule {
 public:
  Foule(const Terrain& t, const ReglagesFoule& r, uint32_t graine = 1) : T(t), R(r), alea_(brasser(graine)) {}
  void pas(float dt);                                 // le jeu déplace les civils selon vitesse et but, et écrit pos
  void bruit(Point p, bool tir);
  std::vector<Civil> C; std::vector<PointInteret> P; Point camera; float temps = 0;
 private:
  const Terrain& T; ReglagesFoule R; uint32_t alea_; float hasard(); void suite(int id);
};
}  // namespace wr::ai

// wr_combat : IA de combat, du duel au bataillon. Aucun agent ne lit la position réelle d'un ennemi qu'il ne voit pas : il agit sur ce qu'il croit.
//   soldat    : perception, croyance (position estimée et rayon d'incertitude), stress, moral, choix d'un abri vérifié par lancers de rayon
//   escouade  : chef, binômes d'appui et de manœuvre, secteurs, bonds alternés, ordres reçus par radio avec délai
//   tâches    : rondes et relèves, corps découverts, nettoyage de pièce (wr_combat_taches.cpp)
//   bataillon : répartit les escouades (fixer, déborder, progresser, réserve, repli) d'après les seuls comptes rendus reçus
// Le jeu écrit pos, regard, vitesse, sante, munitions ; il lit Intention. Aucune trigonométrie : seulement + − × ÷ et sqrt.
// Provenance de chaque valeur de Reglages : data/wr_declares.json, section « combat » (EXTRAIT de Crysis ou GRAW 2, MESURÉ sur MGS2, sinon DÉCLARÉ).
#pragma once
#include <wr/personality.hpp>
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
  virtual Point poser(Point p) const { return p; }                                     // y ramené à un vrai plancher (0 : le terrain)
};

struct Reglages {
  float vueMax = 150, vueCone = 0.1736f, vuePres = 4;              // m ; cosinus du demi-angle, vision périphérique comprise ; m : perçu même hors du regard
  float vueNette = 0.766f, vuePeriph = 0.4f;                       // cosinus du demi-angle de la vision nette ; vitesse de repérage en dehors
  float reactionMin = 0.2f, reactionMax = 0.4f;                    // s : alerte, calme
  float incertVue = 0.5f, incertVitesse = 2.5f, incertMax = 40;    // m ; m/s ; m
  float oubli = 45, doute = 4;                                     // s sans nouvelle avant l'oubli ; s d'observation avant d'aller voir
  float ouieTir = 220, ouiePas = 12, ouieErreur = 0.15f;           // m ; m ; erreur de position, part de la distance
  float cri = 30, criDelai = 0.25f, radioMin = 0.3f, radioMax = 0.8f;   // m ; s
  float ballePres = 3, stressBalle = 0.12f, stressTouche = 0.35f, stressBaisse = 0.12f;   // m ; par balle au ras ; par blessure ; par s
  float cloue = 0.583f, decloue = 0.5f, rupture = 0.3f;            // stress qui cloue au sol, stress sous lequel il se relève ; moral sous lequel l'agent décroche
  float moralAllie = 0.12f, moralChef = 0.2f, moralSeul = 0.04f, moralHausse = 0.01f;     // par perte ; idem ; par s, isolé ou en tenaille ; par s
  float succession = 3;                                            // s sans chef avant qu'un autre prenne la tête
  float abriRayon = 22, bond = 18, flanc = 40, portee = 120;       // m
  float rafale = 1.6f, pause = 1.4f, rechargeSeuil = 0.15f;        // s ; s ; part du chargeur
  float marche = 1.4f, course = 4.5f, tactique = 2.6f;             // m/s
  float dispersion = 0.004f, dispMouvement = 0.012f, dispStress = 0.03f;                  // rad
  float ligneAllie = 0.9f;                                         // m : marge autour d'un allié dans la ligne de tir
  float lodProche = 60, lodMoyen = 150;                            // m de la caméra : 10 Hz, 5 Hz, puis 2 Hz
  float rondeEcart = 3, releve = 2, releveRetard = 1.5f;           // m entre deux hommes ; s face à face ; durées d'un tour avant de s'inquiéter
  float corpsVue = 50, corpsPres = 2, corpsExamen = 1.5f, corpsRegard = 0.7f;              // m ; m ; s accroupi près du corps ; s par coup d'œil
  float quiVive = 120, fouilleRayon = 25, fouilleDuree = 40, fouilleRegardMin = 1, fouilleRegardMax = 3;   // s ; m ; s ; s ; s
  float pieceEcart = 0.5f, pieceAttente = 10, pieceDuree = 45;      // s entre deux entrées ; s au plus devant la porte ; s au plus dans la pièce
  float explosifMarge = 3, explosifSuite = 2;                     // m au-delà du rayon ; s à l'abri après l'explosion
  float criVoisin = 25, criPause = 6, renfortRayon = 130, renfortPause = 25;               // m, s : l'alerte criée aux autres escouades amies ; m, s : l'appel d'un officier
  float grenadeMin = 13, grenadeMax = 30, grenadePause = 20;        // m, m : distance de lancer ; s entre deux grenades d'une même escouade
};

enum class Alerte : uint8_t { Calme, Doute, Combat, Recherche };
enum class Origine : uint8_t { Vue, Son, Transmis };
struct Contact {
  int cible = -1;                                     // −1 : indice sans identité (bruit, tir subi)
  Point pos, vitesse; float vuA = -1e9f, rayon0 = 0;  // position estimée ; instant de l'information ; incertitude à cet instant
  float eveil = 0, connuA = 1e9f; bool visible = false, confirme = false; Origine origine = Origine::Vue;
};
enum class Geste : uint8_t { Patrouiller, Observer, Enqueter, Couvrir, Appuyer, Manoeuvrer, Recharger, Clouer, Decrocher, Relever, Examiner, Fouiller, Nettoyer, Fuir };
struct Intention {
  Geste geste = Geste::Patrouiller; Point destination, regard{0, 0, 1};                    // regard : direction voulue, horizontale
  float vitesse = 0, dispersion = 0; bool accroupi = false, viser = false, tir = false, recharger = false, grenade = false; Point tirSur; int secteur = 0;
};
enum class Role : uint8_t { Appui, Manoeuvre };

struct Soldat {
  int camp = 0, escouade = -1; bool joueur = false, actif = true;                         // inactif : mis en sommeil par le jeu (loin de la caméra), ne perçoit rien et n'est pas perçu ; à décider par escouade entière. joueur : perçu et prévenu comme les autres, jamais commandé
  Point pos, regard{0, 0, 1}; float vitesse = 0, sante = 1, munitions = 1; bool accroupi = false, couche = false, cache = false; float suspect = 1;   // écrits par le jeu ; cache : corps dissimulé, que personne ne peut voir ; suspect : vitesse à laquelle on le reconnaît au-delà de vuePres × 2 (arme cachée : bien moins vite)
  float portee = 1e9f;                                                                    // m : portée utile de son arme ; la plus petite des deux avec Reglages::portee
  float mur = 0;                                                                          // écrit par le jeu : s depuis lesquelles le décor coupe la ligne de son canon alors qu'il voit sa cible
  int grenades = 0;                                                                       // écrit par le jeu ; intention.grenade demande d'en lancer une sur tirSur
  Intention intention; Alerte alerte = Alerte::Calme; float stress = 0, moral = 1;
  std::array<Contact, 5> contacts; Role role = Role::Appui;
  bool vivant() const { return sante > 0; }
  bool present() const { return sante > 0 && actif; }
  // interne
  uint32_t alea = 1;                                                                     // tirage propre à chacun : ce qui arrive à l'un ne change rien pour l'autre
  float prochain = 0, avant = 0, phaseTir = 0, douteDepuis = -1, replanifier = 0, bloque = 0; bool enRafale = false, aAbri = false; Abri abri; int64_t cleAbri = 0, cleEvitee = INT64_MIN;
  std::vector<Point> route; size_t etape = 0; Point but{1e9f, 0, 0}, menaceAbri; bool cloue = false;
  int ronde = -1; bool rentre = false; Point repos;                                      // ronde suivie ; relevé, il rentre à repos et y reste
  Traits t; float jambe = 0, bras = 0; bool viseSurLui = false;          // tempérament (neutre par défaut) ; blessures écrites par le jeu, 0 à 1 ; un ennemi le tient en joue
  float chargeA = -1e9f; bool repliBlesse = false, charge = false;          // en train de charger
  [[nodiscard]] float soupcon() const { float r = 0; for (const Contact& c : contacts) r = std::max(r, c.confirme ? 1.f : std::min(1.f, c.eveil)); return r; }   // 0 rien, 1 certitude
  [[nodiscard]] Injury blessure() const { return injury_state(jambe, bras, sante); }
  std::vector<int> connuDe;                                                              // corps : escouades qui savent
  int corpsVu = -1, examen = -1, corpsSu = -1; float corpsEveil = 0, examenA = -1, examenLimite = 0, quiViveJusqua = -1e9f; bool transmis = false;   // corps en vue, corps examiné, dernier corps appris
  Point explosif; float explosifRayon = 0, fuirA = 1e9f, explosionA = 0, fuirJusqua = -1;       // explosif aperçu
  bool fouille = false; Point fouilleBut{1e9f, 0, 0}; float fouilleA = -1, fouilleAttente = 0; int entree = -1;   // rang d'entrée dans la pièce
};

enum class TypeOrdre : uint8_t { Autonome, Tenir, Supprimer, DeborderGauche, DeborderDroite, Bonds, Repli, Nettoyer };
enum class Posture : uint8_t { Discrete, Defensive, Agressive };   // Discrete : ne tire que sur une cible vue
struct Ordre { TypeOrdre type = TypeOrdre::Autonome; Posture posture = Posture::Defensive; Point cible; float rayon = 12; float emisA = 0; bool accuse = false; std::vector<int> pieces; Point cap; };   // pieces : pour Nettoyer, dans l'ordre ; cap : direction à surveiller une fois en place, nul : le sens de la marche
struct Escouade {
  int camp = 0, chef = -1; std::vector<int> membres; int bataillon = -1; Ordre ordre;      // ordre reçu
  TypeOrdre effectif = TypeOrdre::Autonome;                                               // ce que l'escouade fait vraiment : le moral peut casser un ordre
  uint32_t alea = 1; float moral = 1, stress = 0; int vivants = 0; bool aContact = false; Point menace;       // croyance du chef
  float sansChefDepuis = -1, prochain = 0, bondDepuis = 0; int element = 0; int cote = 1;  // élément qui bouge ; côté du débordement
  float combatJusqua = -1e9f; int corps = -1, couvreur = -1; float corpsLimite = 0;       // après un combat, un corps n'est plus une nouvelle ; corps en cours d'examen
  Point fouilleCentre; float fouilleJusqua = -1e9f; std::vector<int64_t> fouilles;         // endroits déjà pris ou vus
  float renfortA = -1e9f, criA = -1e9f; int chargeur = -1; bool couvre = false;                         // dernier appel aux escouades voisines ; celui qui charge ; un homme bouge : les autres le couvrent
  float radio = 1;                                                                        // facteur du délai des ordres : un relais proche le réduit
  int piece = -1, porte = 0, phase = 0, verificateur = -1; float phaseA = 0, grenadeA = -1e9f; Point aVerifier;                    // 0 devant la porte, 1 entrée, 2 vérification
};
struct Bataillon {
  int camp = 0; std::vector<int> escouades; Point objectif; bool actif = true; float prochain = 0;
  struct Rapport { bool contact = false; Point pos, menace; float recuA = -1e9f, moral = 1; int vivants = 0; }; std::vector<Rapport> rapports;
};
enum class TypeRonde : uint8_t { Boucle, AllerRetour, Unique };
struct PointRonde { Point pos, cap; float attente = 2; int regards = 1; };                // cap nul : sens d'arrivée ; regards : 1, puis 45° à gauche, puis 45° à droite
struct Ronde {
  std::vector<PointRonde> points; TypeRonde type = TypeRonde::Boucle; std::vector<int> hommes;
  std::vector<int> releve; Point repos; bool absent = false;                              // relève en route ; absent : elle n'a trouvé personne
  size_t etape = 0; int sens = 1; float arriveA = -1; Point dir{0, 0, 1}; size_t etapeR = 0; float releveA = -1, face = -1; bool recherche = false; int restants = 0;
};
struct Porte { Point pos, dedans; float largeur = 1; bool escalier = false; Point haut; };   // dedans : direction de l'entrée ; escalier : pos est au pied, un étage plus bas, dedans va vers la première marche, et l'on débouche en `haut`, dans la pièce
enum class EtatPiece : uint8_t { Inconnue, Claire, Incomplete };                         // Incomplete : temps écoulé, des recoins n'ont pas été vus
struct Piece { std::vector<Point> contour; std::vector<Porte> portes; EtatPiece etat = EtatPiece::Inconnue; Point centre; std::vector<Point> recoins; std::vector<char> vus; std::vector<float> tenuA; float maille = 1; int reste = 0; };   // contour convexe
enum class TypeMessage : uint8_t { ContactVu, Ordre, Compte, Corps, Fouille };
struct Message { TypeMessage type = TypeMessage::ContactVu; int de = -1, escouade = -1, bataillon = -1; bool cri = false; float livreA = 0; int corps = -1; Contact contact; Ordre ordre; Bataillon::Rapport rapport; };

class Combat {
 public:
  Combat(const Terrain& t, const Reglages& r, uint32_t graine = 1) : T(t), R(r), alea_(brasser(graine)) {}
  int escouade(int camp, const std::vector<Point>& places, Point regard);                  // le premier est le chef
  int bataillon(int camp, const std::vector<int>& escouades, Point objectif);
  void ordonner(int escouade, const Ordre& o, Point commandant);                           // le joueur ou le bataillon ; transmis par radio, sans délai à portée de voix
  int patrouille(const std::vector<int>& hommes, const std::vector<PointRonde>& points, TypeRonde type);   // le premier mène ; rend l'indice de la ronde
  void relever(int ronde, const std::vector<int>& nouveaux, Point repos);                  // les nouveaux vont au départ de la ronde ; les anciens rentrent à repos une fois relevés
  int piece(const std::vector<Point>& contour, const std::vector<Porte>& portes, const std::vector<Porte>& battants = {});   // contour convexe ; portes : par où l'on entre ; battants : toutes les portes de la pièce, dont un battant ouvert cache un recoin
  void nettoyer(int escouade, const std::vector<int>& pieces, Point commandant);
  void pas(float dt);
  // faits signalés par le jeu
  void tirEntendu(int tireur, float portee = 0);                 // portee : m où l'arme s'entend ; 0 : ouieTir
  void pasEntendu(int marcheur);
  void balleProche(int id, float distance, Point origine);
  void blesse(int id, float degats, Point origine, bool silencieux = false);              // silencieux : la chute ne s'entend pas
  void explosif(Point ou, float rayon, float delai);                                        // grenade ou charge au sol qui éclatera dans delai secondes : ceux qui la voient préviennent les leurs, à portée de voix
  void signaler(int id, int ennemi, Point ou, float rayon = -1);                                           // renseignement sûr donné à un agent (joueur qui désigne une cible, caméra)
  const Contact* menace(int id) const;                                                     // contact confirmé le plus pressant, ou nul
  float incertitude(const Contact& c) const;
  const Reglages& reglages() const { return R; }

  std::vector<Soldat> S; std::vector<Escouade> E; std::vector<Bataillon> B; std::vector<Ronde> rondes; std::vector<Piece> pieces; Point camera; float temps = 0;
  float visibilite = 1;                                                                    // part de la portée de vue : nuit, brume
  std::vector<char> allies;                                                                // camps × camps : partagent l'alerte ; vide : personne d'autre que son camp
  Relation relation(int a, int b) const { return a == b || (!allies.empty() && allies[size_t(a) * size_t(camps) + size_t(b)]) ? Relation::Allied : ennemis(a, b) ? Relation::Hostile : Relation::Neutral; }
  int camps = 0; std::vector<char> hostiles;                                               // camps × camps, écrit par le jeu ; vide : tout autre camp est ennemi
  bool ennemis(int a, int b) const { return a != b && (hostiles.empty() || hostiles[size_t(a) * size_t(camps) + size_t(b)]); }
  struct Compteurs { long rayons = 0, chemins = 0, messages = 0, perdus = 0, tirsRetenus = 0, corpsTrouves = 0, piecesClaires = 0, grenades = 0, renforts = 0, charges = 0, replis = 0, criVoisins = 0; } compteurs; long rayonsParPas = 30;   // 10 par image à 60 Hz, le combat avançant à 20 Hz
 

 private:
  const Terrain& T; Reglages R; uint32_t alea_; std::vector<Message> file_; std::unordered_map<int64_t, int> reserve_;
  std::unordered_map<int64_t, std::vector<int>> grille_, morts_; std::vector<Abri> tmpAbris_; std::vector<Point> tmpRoute_; float grilleA_ = -1; int cheminsPas_ = 0;
  bool vue(Point a, Point b); size_t reprise_ = 0; void regrouper(); Contact* place(Soldat& s, int cible, Point pos);
  void recevoir(int id, const Contact& c, Origine o, float marge); void annoncer(int id, const Contact& c); void livrer(const Message& m);
  void percevoir(int id, float dt); void ressentir(int id, float dt); void decider(int id, float dt); void conduire(Escouade& e, int ie); void appeler(Escouade& e, int ie, const Contact& c); float valeurAbri(int id, const Abri& a, Point m, bool tir); void commander(Bataillon& b, int ib);
  bool chercherAbri(int id, Point centre, float rayon, Point menace, bool tirer); void lacherAbri(Soldat& s);
  void aller(int id, Point but, float vitesse, const Point* menace); bool ligneAmie(int id, Point vers); void tirer(int id, const Contact& c, float dt); void mourir(int id, bool silencieux);
  // tâches
  bool fuirExplosif(int id); bool grenader(int id, const Contact& c); bool poster(int id, Point p, float v); bool rondeSuivie(int id); void releveSuivie(int id, Ronde& r); int tete(const std::vector<int>& h) const;
  void percevoirCorps(int id, float dt); void decouvrir(int id, int corps, bool temoin); void apprendre(const Message& m); bool tacheCorps(int id); void chercher(int id);
  void conduirePiece(Escouade& e); bool tachePiece(int id, const Contact* m, float dt); void voirPiece(int id); Point domination(const Piece& p, const Porte& q, int rang) const;
};

anim::Commande versGraphe(const Soldat& s);           // vitesse et angle pour wr::anim::Graphe (couche PES)
bool chargerReglages(Reglages& r, const std::string& texte, std::string& erreur);

// Civils : quatre niveaux d'une panique qui monte de 0 à 1 (calme, vigilance, recul, panique) selon ce qu'ils entendent et voient, et selon leur tempérament. La panique passe des uns aux autres.
// Au calme ils suivent les trottoirs, traversent en regardant, et s'arrêtent parfois : un mur, une façade, une conversation, un abri quand il pleut.
enum class TypePoint : uint8_t { Assis, Adosse, Telephone, Discussion, Vitrine, Abri };
struct PointInteret { TypePoint type = TypePoint::Assis; Point pos, cap{0, 0, 1}; int occupant = -1, autre = -1; };   // autre : la place en face, pour une conversation à deux
enum class EtatCivil : uint8_t { Marche, Occupe, Doute, Fuite, Mort, Recul, Fige, Cache, Previent, Voiture };   // Mort : écrit par le jeu ; Recul : face au danger, il s'écarte ; Fige : mains en l'air ou recroquevillé sur place ; Cache : accroupi derrière quelque chose ; Previent : il court le dire à quelqu'un ; Voiture : il court à une voiture garée, puis la conduit
struct Trottoir { Point pos; std::vector<int> voisins; std::vector<char> traverse; };        // traverse : ce tronçon coupe la chaussée
struct Menace { Point pos, regard{0, 0, 1}; float vitesse = 0; bool sortie = false, vise = false; };   // ce que le jeu montre aux civils : quelqu'un d'armé, l'arme sortie ou pointée, ou quelqu'un qui court
struct Civil { Point pos, regard{0, 0, 1}, but; EtatCivil etat = EtatCivil::Marche; float vitesse = 0; int point = -1; Point danger; float jusqua = 0, reagitA = 1e9f, prochain = 0; bool grave = false;
  Traits t; float panique = 0, recu = 0, avant = 0, allure = 1, crieA = -1e9f, refugeA = 0, attendA = 0; uint8_t vague = 0; int trottoir = -1, precedent = -1; bool mains = false, traverse = false, vuCorps = false, presse = false;
  bool temoin = false; Point vuOu; float vuA = 0, parleA = 0; int secours = -1; bool conduit = false, auVolant = false; int voiture = -1; float voitureA = 0; };   // temoin : il a vu ou entendu de ses yeux et ne l'a encore dit à personne ; vuOu, vuA : où et quand ; parleA : fin de son récit ; secours : à qui il court
struct VoitureLibre { Point porte; int id = -1; };                                          // garée, en état, et la place devant la portière du conducteur ; donnée par le jeu
struct Secours { Point pos; int id = -1; };                                                    // une patrouille ou un poste, donné par le jeu ; aucun téléphone : il faut y aller
struct Recit { int civil = -1, secours = -1; Point ou; float age = 0, rayon = 0; };            // ce qu'il a dit : à peu près où (m), il y a combien de temps (s)
   // recu : panique qu'il aura une fois qu'il aura compris ; allure : âge et corpulence ; vague : combien de bouches entre lui et le danger ; traverse : il est sur la chaussée, ou va l'être
struct ReglagesFoule { float marche = 1.3f, fuite = 4.8f, reactionMin = 0.2f, reactionMax = 0.45f, doute = 3, distanceFuite = 60, ouieTir = 120, ouieBruit = 15, proche = 45, moyen = 100, oubli = 0.045f, contagion = 12, contagionTimide = 6, criPause = 6, arret = 0.10f, arretPlus = 0.15f, abriRayon = 14, temoinTir = 45, voitureLoin = 26, secoursLoin = 220, secoursDanger = 18, recit = 2.6f; };   // proche, moyen : 8 Hz, 1,5 Hz, puis rien ; contagion : m, et ce qu'y ajoute un craintif ; arret : part des croisements où il s'arrête
class Foule {
 public:
  Foule(const Terrain& t, const ReglagesFoule& r, uint32_t graine = 1) : T(t), R(r), alea_(brasser(graine)) {}
  void pas(float dt);                                 // le jeu déplace les civils selon vitesse et but, et écrit pos
  void bruit(Point p, bool tir, float portee = 0); void frayeur(int id, float panique, Point source);   // frayeur : bousculé, frôlé par une voiture
  void descendu(int id, Point danger);                // il n'a pas eu la voiture, ou l'a quittée : il fuit à pied
  void naitre(int id, uint32_t graine);               // tempérament et allure, une fois pour toutes
  std::vector<Civil> C; std::vector<PointInteret> P; std::vector<Trottoir> N; std::vector<Menace> menaces; std::vector<Point> corps; std::vector<Secours> secours; std::vector<VoitureLibre> voitures; std::vector<Recit> recits; Point camera; float temps = 0; bool pluie = false; long contagions = 0, evaluations = 0;
 private:
  const Terrain& T; ReglagesFoule R; uint32_t alea_; float hasard(); void suite(int id); void sentir(Civil& c, float dt); void crier(int id); void changer(int id); void liberer(Civil& c); bool prevenir(int id); bool versVoiture(int id); void temoigner(Civil& c, Point ou);
};
}  // namespace wr::ai

// wr_anim : clips unifiés (PES 2019 / MGS2 / Watch Dogs 2) et graphe d'animation à trois couches.
//
//   couche 0  Locomotion    table d'angles (Animetable, 18 colonnes de 22,5°), appuis, départs / virages / arrêts
//   couche 1  Tactique      visée, couverture, accroupi, garde
//   couche 2  Contextuelle  franchissement, esquive, réception, gadget
//
// Ce module ne lit ni os ni maillage : il décide QUEL clip joue, à quelle image, avec quel poids, sur quelle partie du corps.
// Origine de chaque valeur : EXTRAIT (fichier d'un jeu), MESURÉ (calculé depuis un clip), DÉCLARÉ (choix, voir data/wr_declares.json).
#pragma once
#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <unordered_map>
#include <vector>

#include <wr/wr_vec.hpp>

namespace wr::anim {

enum class Source : uint8_t { PES, MGS2, WD2 };
enum class Couche : uint8_t { Locomotion, Tactique, Contextuelle };
enum class Origine : uint8_t { Absent, Extrait, Mesure, Declare };

enum Masque : uint8_t { JAMBES = 1, BASSIN = 2, TORSE = 4, BRAS_G = 8, BRAS_D = 16, TETE = 32,
                        BAS = JAMBES | BASSIN, HAUT = TORSE | BRAS_G | BRAS_D | TETE, CORPS = BAS | HAUT };

// Toutes les images sont des indices dans [0, images − 1], bornes incluses.
struct Appui { int debut = 0, fin = 0, pied = 0; };                       // pied : 0 gauche, 1 droit (convention `lr` de PivotInfo)
struct Fenetre { int ouverture = -1, fermeture = -1; Origine origine = Origine::Absent; };   // −1 : pas de fenêtre
struct Racine { float dx = 0, dz = 0, lacet = 0, vitesse = 0; };          // bilan du clip : m, m, rad, m/s

struct Clip {
  std::string nom, famille;
  Source source = Source::PES; Couche couche = Couche::Locomotion; uint8_t masque = CORPS;
  int images = 1; float fps = 30; bool boucle = false, miroir = false;
  int periode = 0;                                                         // images d'un tour de boucle ; 0 : images. PES répète la première image à la fin : images − 1
  float tour() const { return float(periode > 0 ? periode : images); }
  int allureEntree = -1, allureSortie = -1;                               // 0 arrêt … 4 sprint ; −1 : sans objet
  Racine racine;
  Fenetre cancel;                                                          // pendant la fenêtre, une autre action peut couper le clip
  int sortie = 0; Origine sortieOrigine = Origine::Absent;                // image où le clip rend la main (blend_start de PES)
  std::vector<Appui> appuis; Origine appuisOrigine = Origine::Absent;
  bool ancre(int pied, float image) const;
};

// Règle de fondu : la première qui convient s'applique. Un sélecteur est « * », un nom de couche, « famille:<nom> » ou « rien » (calque haut vide).
struct RegleFondu {
  std::string de = "*", vers = "*"; float duree = -1;                      // s ; −1 : durée générale ci-dessous
  bool lisse = false;                                                      // départ et arrivée progressifs (3t² − 2t³), sinon linéaire
  bool pied = false;                                                       // la boucle reprend sur le pied déjà posé
};

// Valeurs DÉCLARÉES, rechargeables à chaud : le graphe garde une référence et les relit à chaque pas.
struct Declares {
  float fonduEntree = 0.10f, fonduSortie = 0.15f, fonduSortieMin = 0.12f, fonduSortieMax = 0.18f;
  float fonduBoucle = 0.20f, fonduTransition = 0.15f;
  float cadenceMin = 0.7f, cadenceMax = 1.25f;                             // lecture d'une boucle hors de la plage des allures
  float virageAngleMin = 67;                                               // ° : en dessous, le cap tourne sans clip de virage
  float pivotAngleMin = 60;                                                // ° : à l'arrêt, écart à partir duquel le corps pivote par un clip
  float appuiHauteur = 0.10f, appuiVitesse = 1.8f; int appuiImagesMin = 3; // détection automatique des pieds posés
  std::vector<RegleFondu> fondus;                                          // vide : tout linéaire, durées générales
  float allures[5] = {0, 1.096f, 2.944f, 3.758f, 6.937f};                  // m/s : gameSpeed de run_1_1 … run_4_4 (EXTRAIT)
};
// Lignes d'Animetable employées (contenu EXTRAIT ; la situation associée à chaque ligne est DÉCLARÉE, cf. LigneTable de gameplay_cpp).
struct Lignes { int pivot = 2212, depart[5] = {-1, 2219, 2225, 2235, 2235}, arret[5] = {-1, 2257, 2256, 2267, 2274}, virage[5] = {-1, -1, 2314, 2325, 2332}; };

struct Banque {
  std::vector<Clip> clips;
  std::unordered_map<std::string, int> index;
  std::unordered_map<int, std::array<int, 18>> table;                      // ligne d'Animetable → clip par colonne (−1 : vide)
  std::array<int, 5> boucles{-1, -1, -1, -1, -1};                          // boucle de chaque allure
  Lignes lignes;
  int ajouter(Clip c);                                                     // −1 si le nom existe déjà
  int trouver(const std::string& nom) const;
  int cellule(int ligne, float angleDeg) const;                            // colonnes 9..17 : 0..+180° ; 8..0 : 0..−180°
};

// Contrôle d'un clip : chaîne vide si le clip est valide, sinon la première erreur.
std::string valider(const Clip& c);

// Appuis MESURÉS sur la trajectoire monde des chevilles (déplacement de la racine compris), pour les sources sans PivotInfo.
std::vector<Appui> detecterAppuis(std::span<const Point> gauche, std::span<const Point> droit, float fps, const Declares& d);

// ------------------------------------------------------------------------------------------------ graphe
// mix : boucle de l'allure voisine, lue à la même phase, pour une vitesse entre deux allures (−1 : aucune). cadence : facteur de lecture.
struct Lecture { int clip = -1; float image = 0; int mix = -1; float poidsMix = 0, cadence = 1; };
struct Voie {                                                              // un clip et celui qu'il remplace
  Lecture cur, prec; float ecoule = 0, duree = 0; bool lisse = false; int coupes = 0;   // coupes : fondus interrompus par un autre
  float poids() const { const float t = duree <= 0 || ecoule >= duree ? 1.f : ecoule / duree; return lisse ? t * t * (3 - 2 * t) : t; }   // poids de cur ; prec a le complément
};
struct Commande { float vitesse = 0, angleDeg = 0; };                      // vitesse voulue ; direction voulue moins cap (à l'arrêt : orientation voulue)
enum class Reponse : uint8_t { Accepte, FenetreFermee, VoieOccupee, Invalide };

class Graphe {
 public:
  Graphe(const Banque& b, const Declares& d);
  // Demandes d'un même pas, arbitrées ensemble : la couche la plus haute passe d'abord, l'ordre d'appel ne compte pas.
  std::vector<Reponse> arbitrer(std::span<const int> clips);
  Reponse demander(int clip) { return arbitrer(std::span<const int>(&clip, 1))[0]; }
  void relacherHaut();                                                     // fin d'une posture tenue (visée…)
  void relacherCorps();                                                    // fin d'une boucle corps entier (couverture…)
  void tick(float dt, const Commande& c);

  const Voie& corps() const { return corps_; }                             // corps entier : base de la pose
  const Voie& haut() const { return haut_; }                               // par-dessus, limité au masque du clip ; clip −1 : rien
  float poidsHaut() const;                                                 // poids total du calque haut sur la base
  float poidsBoucles() const;                                              // part des boucles de locomotion dans le corps (dosage de Buste)
  bool piedAncre(int pied) const;                                          // cible du verrou d'appui (IK deux os)
  bool interruptible(const Voie& v) const;
  bool enAction() const;                                                   // une action (couche 1 ou 2) tient le corps entier

 private:
  void jouer(Voie& v, int clip, float fondu, float image = 0);
  const RegleFondu* regle(int de, int vers) const;
  void accorder(Lecture& l, float pas) const;                              // allure voisine et cadence d'après la vitesse voulue
  float imageSurAppui(int boucle) const;                                   // début de l'appui du pied posé, 0 si aucun ou les deux
  void rendreMain(float fondu);
  void locomotion();
  float fonduSortie() const;
  const Clip& clip(int i) const { return B_.clips[size_t(i)]; }
  const Banque& B_; const Declares& D_; Voie corps_, haut_; Commande cmd_; int but_ = 0;
};

// ------------------------------------------------------------------------------------------------ buste procédural (wr_buste.cpp)
// Incline le buste vers l'intérieur du virage et dans les accélérations. À doser par Graphe::poidsBoucles : les clips de virage et de départ de PES
// portent déjà leur inclinaison (MESURÉ : 11 à 28° à 90° de virage, contre 5° au plus dans les boucles).
struct ReglagesBuste {                                                     // DÉCLARÉ, section « buste » de wr_declares.json
  float part = 0.35f, max = 10;                                            // part de l'angle d'équilibre atan(a / g) ; ° au plus
  float temps = 0.12f;                                                     // s : temps de réponse, sans dépassement
  float souffleAngle = 0.8f, souffleEpaules = 0.004f, soufflePeriode = 3.5f;   // ° ; m ; s
};
struct EntreeBuste {
  float vitesse = 0, lacetVitesse = 0, acceleration = 0;                   // m/s ; rad/s, + vers la gauche (+x) ; m/s² vers l'avant
  float dosage = 1, visee = 0;                                             // poidsBoucles ; poidsHaut : une arme tenue supprime le tangage
  float souffle = 0;                                                       // 0..1, seulement sur une pose vraiment fixe : les clips MGS2 respirent déjà
};
class Buste {
 public:
  void tick(float dt, const EntreeBuste& e, const ReglagesBuste& r);
  void appliquer(std::span<Point, 15> os) const;                           // points d'os_clips.bin ; jambes et longueurs du tronc et des bras inchangées
  Quat rotation() const;                                                   // à appliquer au ventre, repère du personnage (Animateur)
  float roulis() const { return roulis_.x; }                               // rad, + vers la gauche
  float tangage() const { return tangage_.x; }                             // rad, + vers l'avant
 private:
  struct Ressort { float x = 0, v = 0; void tick(float dt, float but, float temps); } roulis_, tangage_;
  float phase_ = 0, angle_ = 0, epaules_ = 0;
};

// ------------------------------------------------------------------------------------------------ franchissements (wr_franchir.cpp)
// Catalogue tiré des NOMS de fichiers de Watch Dogs 2 (EXTRAIT). Le mouvement lui-même peut manquer : `clip` vaut alors −1.
struct Franchissement {
  std::string nom, variante;                                               // variante : figure (frontdive, handstand…), vide pour le geste simple
  int allureEntree = 0, allureSortie = 0;                                  // allures du graphe ; sprint 4, jog 3, idle 0 : correspondance DÉCLARÉE
  int obstacleCm = 0, descenteCm = 0, clip = -1;
};
struct Obstacle { float longueur = 1, descente = 0; int allure = 0; bool arret = false; };   // m ; m sous le sol de départ ; allure courante ; s'arrêter derrière
// Geste simple qui convient, le plus court d'abord ; −1 si aucun. Avec jouables, seuls comptent ceux dont le clip est dans la banque.
int choisirFranchissement(std::span<const Franchissement> f, const Obstacle& o, bool jouables);

// ------------------------------------------------------------------------------------------------ JSON (wr_anim_json.cpp)
bool chargerFranchissements(std::vector<Franchissement>& f, const Banque& b, const std::string& texte, std::string& erreur);   // wr_wd2.catalogue/1
bool chargerReglagesBuste(ReglagesBuste& r, const std::string& texte, std::string& erreur);
// Lit la section « clips » + « animetable » de clips_jeu.json (gameplay_cpp). Avec toutLeJeu = false, ne garde que la locomotion :
// lignes 2179 à 2542 d'Animetable et les cinq boucles. Les gestes de football sont laissés de côté.
bool chargerPES(Banque& b, const std::string& texte, bool toutLeJeu, std::string& erreur);
bool chargerUnifie(Banque& b, const std::string& texte, std::string& erreur);   // ajoute à la banque ; rien n'est ajouté en cas d'erreur
std::string ecrireUnifie(const Banque& b);
bool chargerDeclares(Declares& d, const std::string& texte, std::string& erreur);   // section « anim » ; d inchangé en cas d'erreur

}  // namespace wr::anim

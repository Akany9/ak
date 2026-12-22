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
  int allureEntree = -1, allureSortie = -1;                               // 0 arrêt … 4 sprint ; −1 : sans objet
  Racine racine;
  Fenetre cancel;                                                          // pendant la fenêtre, une autre action peut couper le clip
  int sortie = 0; Origine sortieOrigine = Origine::Absent;                // image où le clip rend la main (blend_start de PES)
  std::vector<Appui> appuis; Origine appuisOrigine = Origine::Absent;
  bool ancre(int pied, float image) const;
};

// Valeurs DÉCLARÉES, rechargeables à chaud : le graphe garde une référence et les relit à chaque pas.
struct Declares {
  float fonduEntree = 0.10f, fonduSortie = 0.15f, fonduSortieMin = 0.12f, fonduSortieMax = 0.18f;
  float fonduBoucle = 0.20f, fonduTransition = 0.15f;
  float virageAngleMin = 67;                                               // ° : en dessous, le cap tourne sans clip de virage
  float pivotAngleMin = 60;                                                // ° : à l'arrêt, écart à partir duquel le corps pivote par un clip
  float appuiHauteur = 0.10f, appuiVitesse = 1.8f; int appuiImagesMin = 3; // détection automatique des pieds posés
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

struct Point { float x = 0, y = 0, z = 0; };
// Appuis MESURÉS sur la trajectoire monde des chevilles (déplacement de la racine compris), pour les sources sans PivotInfo.
std::vector<Appui> detecterAppuis(std::span<const Point> gauche, std::span<const Point> droit, float fps, const Declares& d);

// ------------------------------------------------------------------------------------------------ graphe
struct Lecture { int clip = -1; float image = 0; };
struct Voie {                                                              // un clip et celui qu'il remplace
  Lecture cur, prec; float ecoule = 0, duree = 0;
  float poids() const { return duree <= 0 || ecoule >= duree ? 1.f : ecoule / duree; }   // poids de cur ; prec a le complément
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
  bool piedAncre(int pied) const;                                          // cible du verrou d'appui (IK deux os)
  bool interruptible(const Voie& v) const;
  bool enAction() const;                                                   // une action (couche 1 ou 2) tient le corps entier

 private:
  void jouer(Voie& v, int clip, float fondu, float image = 0);
  void rendreMain(float fondu);
  void locomotion();
  float fonduSortie() const;
  const Clip& clip(int i) const { return B_.clips[size_t(i)]; }
  const Banque& B_; const Declares& D_; Voie corps_, haut_; Commande cmd_; int but_ = 0;
};

// ------------------------------------------------------------------------------------------------ JSON (wr_anim_json.cpp)
// Lit la section « clips » + « animetable » de clips_jeu.json (gameplay_cpp). Avec toutLeJeu = false, ne garde que la locomotion :
// lignes 2179 à 2542 d'Animetable et les cinq boucles. Les gestes de football sont laissés de côté.
bool chargerPES(Banque& b, const std::string& texte, bool toutLeJeu, std::string& erreur);
bool chargerUnifie(Banque& b, const std::string& texte, std::string& erreur);   // ajoute à la banque ; rien n'est ajouté en cas d'erreur
std::string ecrireUnifie(const Banque& b);
bool chargerDeclares(Declares& d, const std::string& texte, std::string& erreur);   // section « anim » ; d inchangé en cas d'erreur

}  // namespace wr::anim

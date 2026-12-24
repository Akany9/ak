// weapon_grip : où les deux mains tiennent CETTE arme-ci, mesuré sur son maillage. Orientation des mains : celle de Watch Dogs 2 (EXTRAIT de wd2_repos_combat). Place, inclinaison et fermeture de chaque doigt : MESURÉES au contact du métal et du bois.
#pragma once
#include <array>
#include <cstdint>
#include <span>
#include <vector>
#include <wr/body_masks.hpp>

namespace wr::anim {
struct Modele; struct MesuresMain; struct Tenue;

struct FormeArme {                                                            // repère de l'arme : canon +z, haut +y, origine à la poignée
  using Triangle = std::array<Point, 3>;
  bool mesurer(std::span<const Triangle> corps, std::span<const Triangle> chargeur, bool lanceur);   // corps : tout sauf le chargeur
  float loin(Point p) const;                                                  // distance à la surface, m ; plafonnée à LOIN
  float ecart(Point p) const;                                                 // la même, négative dans la matière
  bool fait = false, poignee = false, gachetteVue = false, lanceur = false, court = false;   // poignee : poignée pistolet ; sinon, col de crosse ; court : arme de poing
  Point centre, axe{0, 1, 0}, gachette{0, 0.01f, 0.045f};                     // axe de la poignée ou du col, vers le pouce ; devant de la queue de détente
  float pente = 0;                                                            // rad : 0 poignée droite, π/2 col de crosse horizontal
  float fut = 0.34f, futMin = 0.34f, futMax = 0.34f, futBas = 0;              // fût : z où la main gauche le tient, plage où elle peut glisser, hauteur de son dessous
  Point magBas, magHaut;                                                      // boîte du chargeur ; nulle : aucun
  Point talon; float talonDemi = 0.05f; bool crosse = false;                  // milieu de la plaque de couche, demi-hauteur
  static constexpr float LOIN = 0.03f;
 private:
  static constexpr float C = 0.006f; static constexpr int X = 37, Y = 64, Z = 124; static constexpr uint32_t VIDE = 0xffffffffu; std::vector<Point> pts_, nor_; std::vector<uint32_t> proche_; std::vector<uint8_t> air_; static int maille(Point p); void etendre();
};

struct PriseArme {                                                            // 0 : main gauche, 1 : droite
  bool fait = false; std::array<Quat, 2> q{}; std::array<Point, 2> p{};       // dans le repère de l'arme : orientation de l'os de la main, place du poignet
  struct Gauche { Quat q; Point p; FingerAngles doigts{}; float enfonce = 0; }; std::array<std::array<Gauche, 3>, 3> gauche{}; Gauche autourDuFut(float k, float glisse) const;   // main gauche : 0 sous le fût, 1 par le côté, 2 par-dessus ; chacune prise au recul, au milieu et à l'avance du fût
  std::array<FingerAngles, 2> doigts{}; std::array<float, 2> indexTir{};      // index allongé le long du pontet dans doigts[1] ; sur la détente : base et bout
  float glisseMin = 0, glisseMax = 0;                                         // m dont la main gauche peut reculer ou avancer sur le fût
  Point magBas, magHaut;                                                      // boîte du chargeur amovible, repère de l'arme
  Point talon; float talonDemi = 0.05f; bool crosse = false, lanceur = false, col = false; float mire = 0;          // plaque de couche ; col : crosse droite, sans poignée pistolet ; hauteur de la ligne de mire (0 : inconnue)
  Point pince; float pinceEcart = 0;                                          // de combien la main se décale pour que le pouce et l'index se referment sur la cartouche (x : travers, y : paume, z : doigts)
  float jeu = 0, enfonce = 0, detente = 0;                                    // contrôle : écart moyen des doigts à la surface, pire enfoncement, de l'index à la détente, m
};
struct Chargement; void accorder(PriseArme& r, const Chargement& c, const Modele& m);   // calcule pince pour les armes rechargées à la cartouche
PriseArme prendre(const FormeArme& f, const Modele& m, const std::array<MesuresMain, 2>& mains, const Tenue& wd2);
}  // namespace wr::anim

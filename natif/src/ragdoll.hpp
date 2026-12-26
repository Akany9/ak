// ragdoll : les corps qui ne se tiennent plus. Un monde Jolt à part, pour l'affichage seulement : le cœur dit qui tombe, où le coup a porté et avec quelle force ; rien ne lui revient, son déterminisme est intact.
// Seize segments dont les masses viennent de sa carrure (parts de Winter, body_build.hpp), enveloppés de leurs vrais sommets (sac et casque compris) ; articulations dans les limites d'un corps humain.
#pragma once
#include <functional>
#include <map>
#include <memory>
#include <vector>
#include <wr/body_build.hpp>
#include <wr/wr_soldats.hpp>

class Ragdolls {
 public:
  struct Coup { wr::anim::Point ou, sens; float impulsion = 0; float vitesse[3] = {}, haut = 0; };   // ou : point de contact, monde ; sens : unitaire ; impulsion : N·s ; vitesse : tout le corps lancé, m/s ; haut > 0 : seulement ce qui est au-dessous de cette hauteur du sol, le reste à demi (un capot)
  struct Boite { float c[3], d[3]; wr::anim::Quat q; };                                              // centre, demi-côtés
  struct Vehicule { int id = 0; Boite caisse, cabine; bool haut = false; };                           // haut : une seule boîte (camion, char)
  // ce qui entoure un corps : sol, puis boîtes fixes proches (murs, planchers, conteneurs)
  std::function<float(float x, float z)> sol; std::function<void(float x, float y, float z, float r, std::vector<Boite>&)> decor;

  Ragdolls(); ~Ragdolls();
  void debut(float dt, double origineX, double origineZ, const std::vector<Vehicule>& V);            // une fois par image : avance la physique
  bool actif(uint32_t cle) const; bool pret(uint32_t cle) const;                                       // pret : on l'a vu à l'image d'avant, il peut tomber de là
  void suivre(uint32_t cle, const wr::anim::Modele& m, const float* matrices, float dt);              // chaque image d'un homme debout et proche : d'où il partira, et à quelle vitesse
  // les armes : leur forme vient de leurs propres sommets, leur poids du jeu. Un mort garde la sienne un instant, la main droite s'ouvre, elle tombe ; un vivant blessé au bras la laisse tomber
  struct Arme { int modele; float kg; Arme(int k = -1, float poids = 4) : modele(k), kg(poids) {} };
  bool formeArme(int modele) const; void formerArme(int modele, const std::vector<wr::anim::Point>& triangles);
  bool armeLibre(uint32_t id, const Arme& a, uint32_t homme, const wr::anim::Point& ou, float cap, bool fraiche, float* m);   // chaque image, tant qu'elle est par terre ; fraiche : elle vient de quitter la main de cet homme ; sinon elle est déjà couchée en `ou` ; m : 3 × 4 du monde
  bool armeQuittee(uint32_t cle) const; struct MesureArme { bool la = false, tenue = false, dort = false; float vite = 0, tourne = 0; }; MesureArme mesurerArme(uint32_t cle, bool libre) const;
  bool lacher(uint32_t cle, const wr::anim::Modele& m, const Coup& c, float tonus, bool vivant = false, const wr::body::Build& corps = {}, const Arme& arme = Arme());                   // tonus, s : le temps que ses muscles mettent à céder ; 0 : il s'effondre d'un coup ; vivant : il garde son arme en main, et se relèvera
  bool tourne(uint32_t cle) const;   // le fondu est fini mais un bras ou une jambe pivote encore vers sa pose : continuer d'écrire, part 0
  bool ecrire(uint32_t cle, const wr::anim::Modele& m, float* matrices, float part);                  // remplace les matrices ; part < 1 : il reprend la main
  void guider(uint32_t cle, float x, float z, float force = 1); void retenir(uint32_t cle, bool oui); void mourir(uint32_t cle); bool image(uint32_t cle, float* matrices) const; float cap(uint32_t cle) const; wr::anim::Point place(uint32_t cle) const; wr::anim::Point joint(uint32_t cle, int segment) const; void poitrine(uint32_t cle, wr::anim::Point& avant, wr::anim::Point& gauche) const; float lent(uint32_t cle) const;                                                        // un corps lancé : il finit là où le cœur le pose ; mourir : il ne se relèvera pas ; image : son corps à l'image d'avant ; cap : vers où pointe sa tête ; poitrine : ses axes, monde ; lent : s depuis lesquelles son bassin ne bouge presque plus
  void rendre(uint32_t cle); void vider(); int nombre() const;
  struct Mesure { float genou = 0, coude = 0, envers = 0, separe = 0, vite = 0, sous = 0; int pas = 0; bool lutte = false; bool dort = false; }; Mesure mesurer(uint32_t cle) const;   // tests : degrés de flexion (envers : au plus, dans le mauvais sens), m d'écart aux articulations, m/s, m sous le sol
 private:
  struct Monde; std::unique_ptr<Monde> m_; void entourer(void* autour, wr::anim::Point o, float demi);
};

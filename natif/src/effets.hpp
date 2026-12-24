// Effets : explosions, bouches à feu, moteurs, incendies, douilles. Affichage seul : rien ne revient au cœur.
// Les recettes viennent des bibliothèques de particules de Crysis, lues par outils/effets_crysis.py dans assets/effets/effets.wref (jamais commité) ; les images d'origine sont dans l'atlas effets.dds ; ce fichier-ci les joue avec les règles de CryEngine 2 : générations, courbes d'âge, héritage de vitesse, réfraction. Les dessins sont calculés par fs_particule.sc.
#pragma once
#include <functional>
#include <map>
#include <string>
#include <vector>
#include "rendu_armes.hpp"

class Effets {
 public:
  enum Surface { SOL, BETON, METAL, EAU, AIR };
  void init(const std::string& assets); void shutdown();
  void lancer(const std::string& nom, Vec p, Vec d, Vec porteur, float echelle, bool enLAir = false);         // une fois ; d : axe de l'effet ; porteur : vitesse de ce qui le produit
  void origine(float x, float z);   // l'origine flottante du monde a pu bouger : tout ce qui vole se recale
  void tenir(uint64_t cle, const std::string& nom, Vec p, Vec d, Vec porteur, float echelle, float force = 1);   // à rappeler à chaque image ; s'éteint sinon
  void explosion(Vec p, float tnt, float rayon, int effet, int surface, const std::string& arme);              // choisit la recette d'après la munition et ce qu'elle a touché, à l'échelle de sa charge (racine cubique)
  void epave(Vec p, const std::string& nom, int genre, float masse);                                           // un véhicule explose : la recette de sa catégorie
  void rate(Vec p, float cal);                                                                                 // elle se plante sans exploser
  void canon(Vec p, Vec d, Vec porteur, float cal, float sol, bool aeronef);                                   // souffle à la bouche d'un canon de bord
  void depart(Vec p, Vec d, Vec porteur, float cal, bool filoguide);                                           // roquette ou missile qui quitte son tube
  void moteur(uint64_t cle, Vec p, Vec v, float calibre, bool guide);                                          // à chaque image, tant que le propulseur brûle
  void tir(const RenduArmes& A, int arme, const float* m, bool lanceur, bool poing);                           // bouche d'une arme à main ; douille éjectée
  void chargeur(const RenduArmes& A, int arme, const float* m);                                // chargeur vide lâché : il tombe et reste au sol
  void nappe(Vec p, float rayon, bool feu, float age, float reste, float dt, const std::function<float(float, float)>& sol);   // à chaque image : flammes et fumée noire d'un Molotov, ou nuage d'un fumigène
  void vehicule(uint64_t cle, Vec p, Vec porteur, float fumee, float flammes, float rayon, float dt);   // à chaque image : moteur qui fume, véhicule ou chargement en feu
  void reflet(Vec p, float force);                                                             // éclat d'une lunette, une image
  void pas(float dt, const std::function<float(float, float)>& sol, RenduArmes& A, const float* oeil);
  void dessiner(bgfx::ViewId vue, bgfx::ViewId vueOnde, const float* oeil, const std::function<void()>& uniformes);   // particules fondues contre la profondeur ; les réfractions vont dans leur propre passe
  const float* lueurs() const { return lueur_; }                                                // u_lueur : les deux plus fortes
  int nombre() const { return int(p_.size()); } bool pret() const { return !recettes_.empty(); } bool ondes = false;                            // ondes : au moins une réfraction à l'écran int douilles() const { return int(d_.size()); }
 private:
  enum Sorte { FLAMME, FUMEE, ETINCELLE, BOUCHE, ONDE, MOTTE, GERBE, TUYERE, REFRACTION };
  enum Drapeau { SECONDE = 1, CONTINU = 2, ADDITIF = 4, MUET = 8, FACE_VITESSE = 16, VERTICAL = 32, HEURTE = 64, SUIT = 128, AU_CHOC = 256, TOLE = 512, TERRE = 1024 };
  enum Grandeur { NOMBRE, EMISSION, DELAI, VIE, ALPHA, TAILLE, ETIRE, VITESSE, AIR_, PESANTEUR, FOYER, CONE, NB_GRANDEURS };
  template <int N> struct Courbe { int n = 0; float t[8], v[8][N]; void lire(float x, float* o) const; };
  struct Valeur { float base = 0, hasard = 0; Courbe<1> emetteur, age; };
  struct Emetteur { int parent, drapeaux, sorte; float flou; Valeur q[NB_GRANDEURS]; float c[3], cHasard; Courbe<3> cEmetteur, cAge; float azimut, pos[3], alea[3], posAlea, herite, emission, hdr, lumiere, portee, queue, tourne; int image; float cols, rangs, premiere, variantes, vues, cadence, boucle, diffus, melange; std::vector<int> enfants; };
  struct Recette { float tnt = 0; std::vector<Emetteur> e; };
  float origine_[2] = {}; bool originePosee_ = false;
  struct Actif { const Recette* r; int e; Vec p, v, u, d; float air, g, t, duree, reste, s, force; bool enLAir; uint64_t cle = 0; };                             // v : il se déplace seul (seconde génération) ; u : vitesse que ses particules héritent
  struct Tenu { std::vector<Actif> a; std::string nom; bool vu = false, suit = false; Vec p; };
  struct Particule { Vec p, v; float taille, croit, vie, t, air, poids, c[4], angle, tourne, etire; int sorte; float graine; const Emetteur* e; Vec u; uint64_t cle = 0; };   // e nul : particule réglée à la main (flaque de Molotov, fumigène) ; u : vitesse du porteur qu'elle suit
  void amorcer(std::vector<Actif>& L, const Recette& r, int e, Vec p, Vec v, Vec u, Vec d, float air, float g, float vieParent, float s, float force, bool enLAir); bool avancer(Actif& a, float dt, bool sansFin, const std::function<float(float, float)>& sol); void emettre(const Actif& a, const std::function<float(float, float)>& sol, float recul);
  float tirage(const Valeur& v, float x); const Recette* recette(const std::string& nom) const;
  std::map<std::string, Recette> recettes_; std::vector<Actif> actifs_, neufs_; std::map<uint64_t, Tenu> tenus_; Vec oeil_;
  struct Douille { Vec p, v; float q[4], w[3]; float t, attente; int modele; bool posee; float chaleur; bool chargeur; Vec centre; };
  struct Inst { float a[4], b[4], c[4], d[4], e[4]; }; struct Image { float x, y, w, h; }; std::vector<Image> images_; float cote_ = 1; bgfx::TextureHandle atlas_ = BGFX_INVALID_HANDLE; bgfx::UniformHandle sAtlas_ = BGFX_INVALID_HANDLE; Emetteur aMain_[3];
  struct Lueur { Vec p; float portee, t, vie, c[3]; bool explosion; }; std::vector<Lueur> l_; float lueur_[16] = {};
  float hasard(); Vec cone(Vec d, float degres); Particule& naitre(Sorte s, Vec p, Vec v, float taille, float vie, float attente = 0);
  std::vector<Particule> p_; std::vector<Douille> d_; uint32_t g_ = 0x9e3779b9u; bgfx::VertexBufferHandle vb_ = BGFX_INVALID_HANDLE; bgfx::ProgramHandle prog_ = BGFX_INVALID_HANDLE, progOnde_ = BGFX_INVALID_HANDLE;
};

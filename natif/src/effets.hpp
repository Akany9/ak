#pragma once
// Explosions, feux de bouche, flammes, fumées, réacteurs et sillages de Just Cause 4 ; douilles et chargeurs qui tombent. Affichage seul : rien ne revient au cœur.
// Les recettes sont lues par outils/effets_jc4.py dans assets/effets/effets.wref, les images dans effets.dds (jamais commités : sans eux, rien ne s'affiche). Ce fichier les joue avec les règles de l'Avalanche Engine : forme d'émission,
// courbes d'émetteur et de particule, étirement par la vitesse, asservissement à la vitesse et aux gaz, émission lue dans une rampe, réfraction, et pour chaque effet ses lumières, ses secousses de caméra et ses éclats plein écran.
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>
#include "rendu_armes.hpp"

class Effets {
 public:
  enum Surface { SOL, BETON, METAL, EAU, AIR };
  struct Secousse { Vec p; float debut, duree, amp[3], frequence, rayon, chute; };             // SECOUSSE de l'effet : amplitude, fréquence et portée EXTRAITES
  struct Ecran { Vec p; float debut, duree, c[3], force, portee, courbe[13]; bool file; };     // éclat plein écran, teinté ; file : l'image s'étire depuis le centre
  std::vector<Secousse> secousses; std::vector<Ecran> ecrans;                                  // celles des effets lancés depuis la dernière lecture : la caméra les vide
  void init(const std::string& assets); void shutdown();
  void lancer(const std::string& nom, Vec p, Vec d, Vec porteur, float echelle, bool enLAir = false);         // une fois ; d : axe de l'effet ; porteur : vitesse de ce qui le produit
  void origine(float x, float z);   // l'origine flottante du monde a pu bouger : tout ce qui vole se recale
  void tenir(uint64_t cle, const std::string& nom, Vec p, Vec d, Vec porteur, float echelle, float force = 1, float gaz = 1);   // à rappeler à chaque image ; s'éteint sinon
  void explosion(Vec p, float tnt, float rayon, int effet, int surface, const std::string& arme);              // choisit la recette d'après la munition et ce qu'elle a touché, à l'échelle de sa charge (racine cubique)
  void epave(Vec p, const std::string& nom, int genre, float masse);                                           // un véhicule explose : la recette de sa catégorie
  void rate(Vec p, float cal);                                                                                 // elle se plante sans exploser
  void canon(Vec p, Vec d, Vec porteur, float cal, float sol, bool aeronef);                                   // souffle à la bouche d'un canon de bord
  void depart(Vec p, Vec d, Vec porteur, float cal, bool aeronef);                                             // roquette ou missile qui quitte son tube
  void moteur(uint64_t cle, Vec p, Vec v, float calibre, bool guide);                                          // à chaque image, tant que le propulseur brûle
  void tir(const RenduArmes& A, int arme, const float* m, bool lanceur, bool poing);                           // bouche d'une arme à main ; douille éjectée
  void chargeur(const RenduArmes& A, int arme, const float* m);                                // chargeur vide lâché : il tombe et reste au sol
  void nappe(Vec p, float rayon, bool feu, float age, float reste);                            // à chaque image : flammes d'un Molotov, ou nuage d'un fumigène
  void vehicule(uint64_t cle, Vec p, Vec porteur, float fumee, float flammes, float rayon);    // à chaque image : moteur qui fume, véhicule ou chargement en feu
  void reflet(Vec p, float force);                                                             // éclat d'une lunette, une image
  void pas(float dt, const std::function<float(float, float)>& sol, RenduArmes& A, const float* oeil);
  float pose = 0;                                                               // durée de pose, s : un éclat rapide se dessine en traînée floue
  void dessiner(bgfx::ViewId vue, bgfx::ViewId vueOnde, const float* oeil, const float* vueM, const std::function<void()>& uniformes);   // particules fondues contre la profondeur ; les réfractions vont dans leur propre passe
  const float* lueurs() const { return lueur_; }                                                // u_lueur : les deux plus fortes
  int nombre() const { return int(p_.size()); } bool pret() const { return !recettes_.empty(); } bool ondes = false;   // ondes : au moins une réfraction à l'écran
 private:
  enum Drapeau { BOUCLE = 1, LOCAL = 2, REFRACTION = 4, EMISSIF = 8, CHOC = 16, MUET = 32, IPS_VIE = 64, FONDU = 128, VERS_VITESSE = 256, AIR_AGE = 512, EROSION = 1024, DEA = 2048 };   // DEA : planche diffus, émission, alpha
  enum Face { CAMERA, VITESSE_MONDE, VITESSE_VUE, VITESSE_ECRAN, AXE_X, AXE_Y, AXE_Z };        // VFXFacing : ce que le carré regarde
  // courbes, dans l'ordre du fichier : les premières se lisent sur la vie de l'émetteur, à partir de PTAILLE sur celle de la particule ; un nom suivi de H : hasard, en plus ou en moins
  enum Grandeur { DEBIT, DEBITH, VIE, VIEH, TAILLE, TAILLEH, ECLAT, ECLATH, OPAC, OPACH, ANGLE, ANGLEH, ROT, ROTH, VN, VNH, RAYON, RAYONH, LACET, LACETH, SITE, SITEH, VX, VXH, VY, VYH, VZ, VZH, HERITE, PX, PY, PZ, HAUT, HAUTH,
    PTAILLE, PR, PG, PB, PI_, POPAC, PPOIDS, PAIR, ETIRE, SX, SY, OX, OY, AJOUT, REFR, EMIS, IPS, NB_COURBES };
  enum Constante { CR, CG, CB, AX, AY, AZ, AXH, AYH, AZH, HDR, PRES, PRESF, LOIN, LOINF, FONDU_, RELIEF, CONTRE, SEUIL, ECLATE, REBOND, NB_CONSTANTES };
  struct Courbe { uint8_t n = 1; float v[16]; float lire(float x) const { if (n < 2) return v[0]; const float u = (x < 0 ? 0.f : x > 1 ? 1.f : x) * float(n - 1); const int i = u >= float(n - 1) ? n - 2 : int(u); return v[i] + (v[i + 1] - v[i]) * (u - float(i)); } };
  struct Retour { int quoi, source; float a, b, x, y; float de(float v) const { const float u = b > a ? (v - a) / (b - a) : 1.f; return x + (y - x) * (u < 0 ? 0.f : u > 1 ? 1.f : u); } };   // quoi : 0 débit, 1 taille, 2 vie, 3 vitesse, 4 opacité, 6 débit multiplié ; source : 0 vitesse (m/s), 1 gaz
  struct Emetteur { int parent, drapeaux, face, melange, forme, image, i0, i1, fin, reprise, maxi, rampe; float debut, duree, k[NB_CONSTANTES], total = 1; Courbe c[NB_COURBES]; std::vector<Retour> retour; std::vector<int> enfants; };
  struct Lumiere { float debut, vie, rayon, c[3], force, courbe[13]; };
  struct Recette { float tnt = 0; int axe = 0; std::vector<Emetteur> e; std::vector<Secousse> s; std::vector<Ecran> x; std::vector<Lumiere> l; };
  struct Actif { const Recette* r; int e; Vec p, v, u, X, Y, Z; float t, reste, emis, s, force, gaz, air, g, vie; bool enLAir; uint64_t cle = 0; };   // X Y Z : repère de l'effet ; v, air, g, vie : il suit la particule qui le porte (traînée)
  struct Tenu { std::vector<Actif> a; std::string nom; bool vu = false, local = false; Vec p; };
  struct Particule { Vec p, v, u, X, Y, dir; float t, vie, taille, opac, c[3], angle, rot, graine, i0, s; const Emetteur* e; bool enLAir; uint64_t cle = 0; };   // X Y : plan d'un carré orienté ; dir : direction de naissance
  Actif actif(const Recette& r, int e, Vec p, Vec u, Vec d, float s, float force, bool enLAir) const;
  bool avancer(Actif& a, float dt, const std::function<float(float, float)>& sol); void emettre(const Actif& a, float x, float recul, const std::function<float(float, float)>& sol); const Recette* recette(const std::string& nom) const; float autour(const Emetteur& e, int q, float x);
  float hasard(); float s1() { return hasard() * 2 - 1; }
  std::map<std::string, Recette> recettes_; std::vector<Actif> actifs_, neufs_; std::map<uint64_t, Tenu> tenus_; std::vector<Particule> p_; Vec oeil_; float origine_[2] = {}, rampe_[32][4] = {}, tremble_ = 0; bool originePosee_ = false;
  struct Image { float x, y, w, h; int cols, rangs; }; std::vector<Image> images_; float cote_[2] = {1, 1};
  struct Douille { Vec p, v; float q[4], w[3]; float t, attente; int modele; bool posee; float chaleur; bool chargeur; Vec centre; }; std::vector<Douille> d_;
  struct Lueur { Vec p; float portee, t, vie, c[3]; const float* courbe; }; std::vector<Lueur> l_; float lueur_[16] = {};
  struct Inst { float a[4], b[4], c[4], d[4], e[4]; }; uint32_t g_ = 0x9e3779b9u; bgfx::VertexBufferHandle vb_ = BGFX_INVALID_HANDLE; bgfx::ProgramHandle prog_ = BGFX_INVALID_HANDLE, progOnde_ = BGFX_INVALID_HANDLE; bgfx::TextureHandle atlas_ = BGFX_INVALID_HANDLE; bgfx::UniformHandle sAtlas_ = BGFX_INVALID_HANDLE, uRampe_ = BGFX_INVALID_HANDLE, uAtlas_ = BGFX_INVALID_HANDLE;
};

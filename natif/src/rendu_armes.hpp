// Armes, viseurs, grenades et douilles : assets/armes/armes.wrar (outils/blender/armes.py). Pièces séparées : corps, chargeur, culasse ; trois niveaux de détail ; un lot par pièce.
// Sangles : rubans simulés (14 points) entre les deux anneaux de l'arme ; autour du torse quand elle est au dos, pendants quand elle est en main.
#pragma once
#include <bgfx/bgfx.h>
#include <array>
#include <functional>
#include <map>
#include <string>
#include <vector>
#include <wr/reload_plan.hpp>

struct Vec { float x = 0, y = 0, z = 0; };
inline Vec operator+(Vec a, Vec b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec operator-(Vec a, Vec b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec operator*(Vec a, float k) { return {a.x * k, a.y * k, a.z * k}; }
inline float scal(Vec a, Vec b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec vect(Vec a, Vec b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
float longueur(Vec a); Vec unitaire(Vec a);
inline Vec point(const float* m, Vec p) { return {m[0] * p.x + m[1] * p.y + m[2] * p.z + m[3], m[4] * p.x + m[5] * p.y + m[6] * p.z + m[7], m[8] * p.x + m[9] * p.y + m[10] * p.z + m[11]}; }   // matrice 3 × 4 par lignes
inline Vec direction(const float* m, Vec p) { return {m[0] * p.x + m[1] * p.y + m[2] * p.z, m[4] * p.x + m[5] * p.y + m[6] * p.z, m[8] * p.x + m[9] * p.y + m[10] * p.z}; }

struct AspectArme { float clarte = 1, chaleur = 0.3f, usure = 0.3f; bool porte = false; };
struct TenueArme { int chargeur = 0; float culasse = 0; const float* chargeurM = nullptr; float balles = 1, bascule = 0; };   // bascule : canons ouverts, rad ; chargeur : 0 en place, 1 absent, 2 à chargeurM ; balles : part restante, de 0 à 1

class RenduArmes {
 public:
  enum { BOUCHE, EJECTION, CHARGEUR, LEVIER, LUNETTE, ANNEAU_AV, ANNEAU_AR, TUYERE, NB_POINTS };
  struct Place { Vec p; float tangage = 0; };
  struct Modele { std::string id; float taille = 1, course = 0; int verrou = 0; Vec p[NB_POINTS]; struct { uint32_t i0 = 0, ni = 0; } lod[3][3]; int optique = -1, douille = -1; bool cuir = false; Vec cran, guidon; int cartouche = -1, lame = -1; bool fixe = false, ouvert = false; std::vector<Place> places; Vec bas[3], haut[3]; wr::anim::Chargement charge; std::vector<Vec> tri[3]; };   // cran et guidon : ligne de mire, MESURÉE sur le modèle
  void init(const std::string& assets, const char* fichier = "armes/armes.wrar"); void shutdown(); bool pret() const { return !modeles_.empty(); } int nombre() const { return int(modeles_.size()); }
  int trouver(const std::string& id) const; const Modele& modele(int i) const { return modeles_[size_t(i)]; }
  void debut();
  void ajouter(int arme, const float* m, const AspectArme& a, float distance, const TenueArme& t = {});                              // arme entière, viseur compris ; m : 3 × 4 par lignes
  void chargeur(int arme, const float* m, const AspectArme& a, float distance, float balles);                                        // chargeur seul et ses cartouches, objets à part ; m : repère de l'arme. Magasin fixe : lame et cartouches
  void cartouches(int arme, const float* m, const AspectArme& a, float distance, wr::anim::Objet quoi, int n, int rang, float pousse, float cache);   // ce que la main apporte à une arme sans chargeur amovible : lame garnie, cartouches, étuis vides ; m : repère de l'arme, déplacé
  void sangle(uint32_t cle, int arme, const float* m, const float* torse, float dos, float tient, const float* main, float dt, const AspectArme& a, const std::function<Vec(Vec, bool)>& repousse, float bascule = 0);                 // personnages proches seulement
  void leguer(uint32_t de, uint32_t a) { if (const auto i = sangles_.find(de); i != sangles_.end() && !sangles_.count(a)) sangles_[a] = i->second; }   // l'arme change de main : c'est la même bretelle, là où elle est
  void dessiner(bgfx::ViewId vue, uint64_t etat, uint32_t stencil, const std::function<void()>& uniformes, uint32_t stencilPorte = 0);   // stencilPorte : pour ce qu'un personnage porte, tenu pour une part de lui (son contour ne le traverse pas)
  Vec oculaire(int optique) const;                                                                                                 // centre de l'œilleton, repère du viseur
  void monter(int arme, int optique) { if (arme >= 0 && arme < nombre()) modeles_[size_t(arme)].optique = optique; }
  void morceau(int arme, int partie, const float* m, const AspectArme& a, float distance) { if (arme >= 0 && arme < nombre()) piece(arme, partie, m, a, distance < 12 ? 0 : distance < 40 ? 1 : 2); }   // une seule pièce : couvercle d'un conteneur, roquette
  int triangles = 0;
 private:
  struct Inst { float m[12], c[4]; }; struct Som { float p[3]; int8_t n[4]; uint16_t uv[2]; uint8_t a[4]; };
  struct Sangle { std::array<Vec, 14> p, q; int arme = -1; float repos = 0; uint32_t image = 0; };
  void garnir(int arme, const float* m, const AspectArme& a, float distance, float balles);
  void poser(int modele, const Place& p, const float* m, const AspectArme& a, float distance);
  void piece(int arme, int partie, const float* m, const AspectArme& a, int niveau);
  std::vector<Modele> modeles_; std::vector<uint8_t> genres_; std::map<int, std::vector<Inst>> lots_; std::map<uint32_t, Sangle> sangles_; std::vector<Som> rubanS_; std::vector<uint16_t> rubanI_; uint32_t image_ = 0;
  bgfx::VertexLayout l_; bgfx::VertexBufferHandle vb_ = BGFX_INVALID_HANDLE; bgfx::IndexBufferHandle ib_ = BGFX_INVALID_HANDLE; bgfx::TextureHandle t_[3] = {BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE};
  bgfx::UniformHandle s_[3] = {BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE}, u_ = BGFX_INVALID_HANDLE; bgfx::ProgramHandle prog_ = BGFX_INVALID_HANDLE;
};

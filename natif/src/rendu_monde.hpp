// Rendu bgfx du monde simulé : LECTURE SEULE des tableaux exportés par le cœur (g1/api.h).
// Pipeline (document d'architecture r88, § 4) :
//   vue 0 (cible hors écran RGBA8 + D24S8) : terrain par chunks, bâtiments (SceneGraph + frustum culling), unités
//                                             (écriture stencil = 1), camions, lignes, eau ;
//   vue 1 (même cible) : contour d'escouade à travers les murs (profondeur GREATER, stencil ≠ 1, extrusion écran) ;
//   vue 2 (écran)      : post-traitement — copie, ou vision thermique FLIR (Ironbow, bruit capteur, vignettage).
#pragma once
#include <bgfx/bgfx.h>
#include <algorithm>
#include <cstdint>
#include <vector>
#include "render/frustum_culling.hpp"
#include "rendu_persos.hpp"
#include "rendu_conteneurs.hpp"
#include "rendu_vehicules.hpp"
#include "rendu_munitions.hpp"
#include "effets.hpp"
#include <map>
#include "scene/scene_graph.hpp"
#include <wr/tick_blend.hpp>

struct Eclairage { float soleil[4], couleurSoleil[4], ciel[4], sol[4], brouillard[4], params[4]; };
struct OptionsRendu {
  float view[16], proj[16], eye[3]; int largeur = 1, hauteur = 1; float echelleUnites = 1, temps = 0, dt = 0; int escouade = -1;   // escouade : celle que le joueur a choisie
  bool toutesTuiles = false, flir = false, contours = true, vitrine = false, projetes = false, armurerie = false, premiere = false, lunette = false; int nappe = 0, chargeurs = 0, munitions = 0;   // chargeurs : page du contrôle visuel ; premiere : par les yeux du joueur ; lunette : l'œil est dans l'oculaire, son corps ne se voit plus
  bool particules = true; float flouMouvement = 1.f / 96, halo = 0.55f;               // durée de pose (180° à 48 images par seconde) ; force du halo
  float visee[28] = {};                                      // fs_visee.sc // vitrine : un exemplaire de chaque personnage devant le joueur
};

class RenduMonde {
 public:
  void init(const std::string& assets, const std::string& catalogueVehicules);
  void shutdown();
  void majTerrain();                                        // chunks dont le relief a changé seulement (tampons dynamiques)
  void majTextures(int heatmap, bool incertitude);          // cartes de chaleur et brouillard d'information (≈ 4 Hz)
  void dessiner(const OptionsRendu& o, const Eclairage& E);
  void epave(Vec p, int id);                                // un véhicule du parc explose
  float hauteur(float xLocal, float zLocal) const;          // même interpolation que Monde::hauteur (caméra)
  void devancer(float dt, float p[3]);                      // où son corps sera dessiné dans cette image : la caméra, calculée avant lui, l'attend là
  float joueur[4] = {0, 0, 0, 0};                           // position lissée du joueur (x, y, z, lacet)
  int tirsJoueur = 0, armeJoueur = -1;                       // coups partis dans l'image, rang de son arme dans persos.armes
  int batimentsVisibles = 0, batimentsCulles = 0, chunksVisibles = 0, chunksMisAJour = 0;
  float coupe = 0;                                           // m : bâtiments ouverts montrés sans toit ni ce qui dépasse cette hauteur ; 0 : entiers
  bool grille = false;                                       // terrain d'essai gradué (fs_terrain.sc, grille.sh)
  RenduPersos persos; Effets effets; RenduConteneurs conteneurs; RenduVehicules vehicules; RenduMunitions munitions;
  void tirVehicule(int id, int genre, float cal, const float* local, const float* direction);   // un véhicule a tiré : souffle à sa bouche, là où il est dessiné
  static constexpr bgfx::ViewId VUE_OMBRE = 0, VUE_SCENE = 2, VUE_CONTOUR = 3, VUE_FX = 4, VUE_ONDE = 5, VUE_HALO = 6, VUE_IMAGE = 15, VUE_POST = 16, OMBRE = 2048;   // 0 et 1 : le soleil, près puis loin ; 4 : scène lissée puis particules ; 5 : réfractions ; 6 à 14 : halo ; 15 : assemblage
  void ombres(const OptionsRendu& o, const Eclairage& E); bgfx::FrameBufferHandle fbOmbre_ = BGFX_INVALID_HANDLE; bgfx::TextureHandle tOmbre_ = BGFX_INVALID_HANDLE, tSansOmbre_ = BGFX_INVALID_HANDLE; bgfx::UniformHandle sOmbres_ = BGFX_INVALID_HANDLE, uOmbre_ = BGFX_INVALID_HANDLE, uOmbreP_ = BGFX_INVALID_HANDLE; float ombre_[32] = {}, ombreP_[4] = {}; bool passeOmbre_ = false;
 private:
  struct Chunk { bgfx::DynamicVertexBufferHandle vb = BGFX_INVALID_HANDLE; uint32_t n = 0; int i0, j0, i1, j1; float cx, cz, rayon; };
  std::vector<Chunk> chunks_; std::vector<float> h_; std::vector<uint8_t> splat_; std::vector<float> inc_;
  int n_ = 0, revision_ = -1; float cell_ = 8, taille_ = 2048, eau_ = -1;
  bgfx::VertexLayout lTerrain_, lPos_, lPosNormale_, lCouleur_, lEcran_;
  bgfx::ProgramHandle pTerrain_ = BGFX_INVALID_HANDLE, pInstance_ = BGFX_INVALID_HANDLE, pCouleur_ = BGFX_INVALID_HANDLE,
                      pThermique_ = BGFX_INVALID_HANDLE, pCopie_ = BGFX_INVALID_HANDLE, pVisee_ = BGFX_INVALID_HANDLE; bgfx::UniformHandle uVisee_ = BGFX_INVALID_HANDLE, uLueur_, uPhares_ = BGFX_INVALID_HANDLE;
  bgfx::VertexBufferHandle vbBoite_ = BGFX_INVALID_HANDLE, vbAnneau_ = BGFX_INVALID_HANDLE;
  bgfx::TextureHandle tChaleur_ = BGFX_INVALID_HANDLE, tInc_ = BGFX_INVALID_HANDLE, tCouches_[4] = {}, tBruit_ = BGFX_INVALID_HANDLE;
  bgfx::FrameBufferHandle fb_ = BGFX_INVALID_HANDLE; bgfx::TextureHandle fbCouleur_ = BGFX_INVALID_HANDLE; int fbW_ = 0, fbH_ = 0;
  bgfx::UniformHandle uMonde_, uSoleil_, uCouleurSoleil_, uCiel_, uSol_, uBrouillard_, uOeil_, uParams_, uMode_, uContour_, uThermique_,
                      sChaleur_, sInc_, sCouches_[4], sGBuffer_, sBruit_;
  struct Coup { int arme = -1, munitions = 0; }; std::map<int, Coup> coups_; wr::anim::TickBlend unites_, passants_, murs_; const float* unitesVues(); struct Devance { float vu[3] = {}, cible[3] = {}, dit[3] = {}, dt = 0; double ox = 0, oz = 0; int n = 0; } devance_; std::map<int, Vec> grenades_;
  SceneGraph scene_; std::vector<Handle> noeudsBatiments_; FrustumCuller culler_;
  void uniformes(const float eye[3], const Eclairage& E, float mode);
  static constexpr int NIVEAUX = 5; bgfx::TextureHandle tFx_ = BGFX_INVALID_HANDLE, tOnde_ = BGFX_INVALID_HANDLE, tHalo_[NIVEAUX], tImage_ = BGFX_INVALID_HANDLE; bgfx::FrameBufferHandle fbFx_ = BGFX_INVALID_HANDLE, fbOnde_ = BGFX_INVALID_HANDLE, fbHalo_[NIVEAUX], fbImage_ = BGFX_INVALID_HANDLE;   // halo : 1/2 à 1/32
  bgfx::ProgramHandle pHalo_ = BGFX_INVALID_HANDLE, pImage_ = BGFX_INVALID_HANDLE, pRotor_ = BGFX_INVALID_HANDLE; bgfx::UniformHandle sScene_ = BGFX_INVALID_HANDLE, sOnde_ = BGFX_INVALID_HANDLE, sHalo_ = BGFX_INVALID_HANDLE, uHalo_ = BGFX_INVALID_HANDLE, uImage_ = BGFX_INVALID_HANDLE, uMobile_ = BGFX_INVALID_HANDLE, uRayons_ = BGFX_INVALID_HANDLE, uVpPrec_ = BGFX_INVALID_HANDLE; bgfx::VertexBufferHandle vbQuad_ = BGFX_INVALID_HANDLE;
  float vpPrec_[16] = {}, oeilPrec_[3] = {}, originePrec_[2] = {}, joueurPrec_[3] = {}; bool precedent_ = false; void liberer(); uint64_t ticksVus_ = 0;
  void triangle(bgfx::ViewId vue, bgfx::ProgramHandle p, uint64_t etat); void image(const OptionsRendu& o, const Eclairage& E);
  void construireChunk(Chunk& c, bool creer);
  void cible(int w, int h);
};

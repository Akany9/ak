// Personnages articulés : poses calculées par wr_soldats, envoyées dans une texture de matrices, dessinées par instances (un lot par modèle et niveau de détail).
// Modèles : assets/soldats.json et assets/personnages/*.wrpm, mouvements.wrmv (outils/creer_soldats.sh). Absents : mannequin et allure procédurale.
#pragma once
#include <bgfx/bgfx.h>
#include <functional>
#include <map>
#include <string>
#include <vector>
#include <wr/wr_soldats.hpp>

struct Perso { wr::anim::EntreeSoldat e; int modele = 0, arme = -1; float teinte[3] = {1, 1, 1}, clarte = 1, chaleur = 0.5f; uint32_t contour = 0; bool visible = true; float distance = 0; };   // contour : 0xrrggbb, 0 aucun

class RenduPersos {
 public:
  void init(const std::string& assets);                     // dossier assets ; vide ou incomplet : mannequin
  void shutdown();
  const std::vector<int>& deFaction(const std::string& id) const; const std::vector<int>& civils() const { return civils_; } int nombre() const { return int(modeles_.size()); }
  wr::handling::Family famille(int arme) const { return arme >= 0 && size_t(arme) < familles_.size() ? familles_[size_t(arme)] : wr::handling::Family::Rifle; }
  void debut() { n_ = 0; for (auto& l : lots_) l.second.clear(); contours_.clear(); }
  const wr::anim::Soldat& ajouter(uint32_t cle, const Perso& p, float dt, float echelle);   // cle : identité stable du personnage
  void envoyer();                                           // matrices de l'image → carte graphique
  void dessiner(bgfx::ViewId vue, uint64_t etat, uint32_t stencil, const std::function<void()>& uniformes);
  void contours(bgfx::ViewId vue, uint64_t etat, uint32_t stencil, const std::function<void()>& uniformes);
  wr::anim::Reglages reglages;                                                // panneau « Animation » : table de fondus ou fondu fixe
  float ms = 0; int dessines = 0; bool complets = false;
 private:
  struct Inst { float a[4], c[4]; };                        // a : colonne et ligne de la première matrice, clarté, chaleur ; c : couleur du camp
  struct Lod { bgfx::VertexBufferHandle vb = BGFX_INVALID_HANDLE; bgfx::IndexBufferHandle ib = BGFX_INVALID_HANDLE; };
  struct Gpu { Lod lod[wr::anim::NB_LOD]; bgfx::TextureHandle couleur = BGFX_INVALID_HANDLE, normale = BGFX_INVALID_HANDLE; };
  static constexpr int LARGEUR = 945, PAR_LIGNE = LARGEUR / (wr::anim::NB_MATRICES * 3), LIGNES = 512, CAPACITE = PAR_LIGNE * LIGNES;
  Lod charger(const wr::anim::Maillage& m); void lots(bgfx::ViewId vue, uint64_t etat, uint32_t stencil, const std::function<void()>& u, const std::map<int, std::vector<Inst>>& l, bgfx::ProgramHandle p);
  std::vector<wr::anim::Modele> modeles_; std::vector<Gpu> gpu_; std::map<std::string, std::vector<int>> factions_; std::vector<int> defaut_, civils_; wr::anim::Mouvements mouvements_; bool animes_ = false;
  std::vector<Lod> armes_; std::vector<wr::handling::Family> familles_; std::map<uint32_t, wr::anim::Soldat> soldats_; std::vector<float> matrices_; int n_ = 0; std::map<int, std::vector<Inst>> lots_, contours_;   // clé : modèle × 4 + niveau ; armes : après 1 << 20
  bgfx::VertexLayout l_; bgfx::ProgramHandle pPerso_ = BGFX_INVALID_HANDLE, pContour_ = BGFX_INVALID_HANDLE; bgfx::TextureHandle tOs_ = BGFX_INVALID_HANDLE, blanc_ = BGFX_INVALID_HANDLE, plat_ = BGFX_INVALID_HANDLE; bgfx::UniformHandle sOs_, sCouleur_, sNormale_;
};

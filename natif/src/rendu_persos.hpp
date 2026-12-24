// Personnages articulés : poses calculées par wr_soldats, envoyées dans une texture de matrices, dessinées par instances (un lot par modèle et niveau de détail).
// Modèles : assets/soldats.json et assets/personnages/*.wrpm, mouvements.wrmv (outils/creer_soldats.sh). Absents : mannequin et allure procédurale.
#pragma once
#include <bgfx/bgfx.h>
#include <array>
#include <functional>
#include <map>
#include <string>
#include <vector>
#include <wr/wr_soldats.hpp>
#include "rendu_armes.hpp"

struct Perso { wr::anim::EntreeSoldat e; int modele = 0, arme = -1, caisse = -1; float teinte[3] = {1, 1, 1}, clarte = 1, chaleur = 0.5f; uint32_t contour = 0; bool visible = true; float distance = 0; float usure = 0.3f; int dos = -1; bool premiere = false, assis = false; float penche[4] = {1, 0, 0, 0}; float balles = 1, ballesApres = 1; };   // assis : dans un véhicule, dont penche est l'inclinaison (w x y z, sans le cap) ; premiere : celui dont on prend les yeux   // contour : 0xrrggbb, 0 aucun

class RenduPersos {
 public:
  void init(const std::string& assets);                     // dossier assets ; vide ou incomplet : mannequin
  void shutdown();
  const std::vector<int>& deFaction(const std::string& id) const; const std::vector<int>& civils() const { return civils_; } int nombre() const { return int(modeles_.size()); }
  wr::handling::Family famille(int arme) const { return arme >= 0 && size_t(arme) < familles_.size() ? familles_[size_t(arme)] : wr::handling::Family::Rifle; }
  RenduArmes armes; int modeleArme(int arme) const { return arme >= 0 && size_t(arme) < modeleArme_.size() ? modeleArme_[size_t(arme)] : -1; }   // rang dans armes.wrar
  float penche[3] = {};                                       // première personne : de combien la tête descend quand il ramasse une caisse, à ajouter à l'œil
  float oeilBord[3] = {0, 0.72f, 0};                          // à bord, première personne : ses yeux depuis le point d'assise
  float armeM[12] = {}; bool armeVue = false;                 // arme du dernier personnage ajouté, 3 × 4 du monde
  struct Vue { float oeil[3] = {}, avant[3] = {0, 0, 1}, visee = 0, recul = 0, retard[2] = {}; } vue;   // première personne ; visee : 0 à la hanche, 1 l'œil dans la ligne de mire
  std::map<int, std::array<float, 12>> caisses;               // caisses dans les bras pendant cette image, par rang : matrice 3 × 4 du monde
  struct Chute { int arme; float m[12]; }; std::vector<Chute> chutes;   // chargeurs vides lâchés pendant cette image : à poser par les effets
  void debut() { armes.debut(); chutes.clear(); caisses.clear(); penche[0] = penche[1] = penche[2] = 0; n_ = 0; for (auto& l : lots_) l.second.clear(); contours_.clear(); }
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
  std::vector<Lod> armes_; std::vector<int> modeleArme_; std::vector<wr::handling::Family> familles_; std::map<uint32_t, wr::anim::Soldat> soldats_; std::map<uint32_t, float> incline_; struct Tenu { int etat = 0, arme = -1; float m[12] = {}; }; std::map<uint32_t, Tenu> tenus_; std::vector<float> matrices_; int n_ = 0; std::map<int, std::vector<Inst>> lots_, contours_;   // clé : modèle × 4 + niveau ; armes : après 1 << 20
  bgfx::VertexLayout l_; bgfx::ProgramHandle pPerso_ = BGFX_INVALID_HANDLE, pContour_ = BGFX_INVALID_HANDLE; bgfx::TextureHandle tOs_ = BGFX_INVALID_HANDLE, blanc_ = BGFX_INVALID_HANDLE, plat_ = BGFX_INVALID_HANDLE; bgfx::UniformHandle sOs_, sCouleur_, sNormale_;
};

// Personnages articulés : poses calculées par wr_soldats, envoyées dans une texture de matrices, dessinées par instances (un lot par modèle et niveau de détail).
// Modèles : assets/soldats.json et assets/personnages/*.wrpm, mouvements.wrmv (outils/creer_soldats.sh). Absents : mannequin et allure procédurale.
#pragma once
#include <bgfx/bgfx.h>
#include <array>
#include <condition_variable>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>
#include <wr/wr_soldats.hpp>
#include "ragdoll.hpp"
#include "releveur.hpp"
#include "rendu_armes.hpp"

struct Perso { wr::anim::EntreeSoldat e; int modele = 0, arme = -1, caisse = -1; float teinte[3] = {1, 1, 1}, clarte = 1, chaleur = 0.5f; uint32_t contour = 0; bool visible = true; float distance = 0; float usure = 0.3f; int dos = -1; bool premiere = false, assis = false; float penche[4] = {1, 0, 0, 0}; float balles = 1, ballesApres = 1; float coup[9] = {}; int64_t cacCle = -1; };   // coup : g1_unites, 81 à 89 ; cacCle : l'homme libre qu'il va frapper   // assis : dans un véhicule, dont penche est l'inclinaison (w x y z, sans le cap) ; premiere : celui dont on prend les yeux   // contour : 0xrrggbb, 0 aucun

class RenduPersos {
 public:
  void init(const std::string& assets);                     // dossier assets ; vide ou incomplet : mannequin
  void shutdown();
  const std::vector<int>& deFaction(const std::string& id) const; const std::vector<int>& civils() const { return civils_; } int nombre() const { return int(modeles_.size()); } const wr::anim::Modele* modele(int k) const { return k >= 0 && k < nombre() ? &modeles_[size_t(k)] : nullptr; }
  wr::handling::Family famille(int arme) const { return arme >= 0 && size_t(arme) < familles_.size() ? familles_[size_t(arme)] : wr::handling::Family::Rifle; }
  Ragdolls ragdolls;                                       // les corps qui ne se tiennent plus
  RenduArmes armes; int modeleArme(int arme) const { return arme >= 0 && size_t(arme) < modeleArme_.size() ? modeleArme_[size_t(arme)] : -1; }   // rang dans armes.wrar
  const wr::anim::Soldat* suivi = nullptr;                    // le joueur, pour le panneau « Animation » ; nul avant sa première image
  float penche[3] = {};                                       // première personne : de combien la tête descend quand il ramasse une caisse, à ajouter à l'œil
  float oeilBord[3] = {0, 0.72f, 0};                          // à bord, première personne : ses yeux depuis le point d'assise
  float armeM[12] = {}; bool armeVue = false;                 // arme du dernier personnage ajouté, 3 × 4 du monde
  struct Vue { float oeil[3] = {}, avant[3] = {0, 0, 1}, visee = 0, recul = 0, retard[2] = {}; } vue;   // première personne ; visee : 0 à la hanche, 1 l'œil dans la ligne de mire
  std::map<int, std::array<float, 12>> caisses;               // caisses dans les bras pendant cette image, par rang : matrice 3 × 4 du monde
  struct Chute { int arme; float m[12]; }; std::vector<Chute> chutes;   // chargeurs vides lâchés pendant cette image : à poser par les effets
  struct Membre { Vec a, b, c, v, w; float r, d, vite; };      // membre rapide pendant cette image : segment et rayon, bout qui bave, vitesse ramenée à l'origine, rotation, distance ; flou de mouvement
  std::vector<Membre> membres; float flouMembres = 0.6f;      // part de leur vitesse propre que voit l'obturateur (DÉCLARÉ, léger) ; 0 : désactivé
  void armeAuSol(const float* ligne, float dt, float distance);   // une ligne de g1_armes_sol ; à appeler avant ajouter : elle part de la main de celui qui la lâche, telle qu'à l'image d'avant
  void debut() { membres.clear(); ++image_; if (tenuesOrigine && !origineLue_) lireOrigines(); armes.debut(); recevoir(); chutes.clear(); caisses.clear(); penche[0] = penche[1] = penche[2] = 0; n_ = 0; for (auto& l : lots_) l.second.clear(); contours_.clear(); }
  const wr::anim::Soldat& ajouter(uint32_t cle, const Perso& p, float dt, float echelle);   // cle : identité stable du personnage
  void envoyer();                                           // matrices de l'image → carte graphique
  void dessiner(bgfx::ViewId vue, uint64_t etat, uint32_t stencil, const std::function<void()>& uniformes);
  void contours(bgfx::ViewId vue, uint64_t etat, uint32_t stencil, const std::function<void()>& uniformes);
  wr::anim::Reglages reglages = [] { wr::anim::Reglages r; r.lissage = 45; return r; }();                                                // panneau « Animation » : table de fondus ou fondu fixe
  const wr::anim::PriseArme* prise(int modele, int arme);     // où les mains de ce corps tiennent cette arme (rang dans armes.wrar) ; nul tant que ce n'est pas mesuré
  bool prisesPretes() { std::lock_guard g(verrou_); return demandes_.empty() && !occupe_; }
  float ms = 0; int dessines = 0; bool complets = false; bool tenuesOrigine = false; int origines() const;   // les corps d'origine du Studio, sans l'équipement ajouté (assets/personnages/origine) ; origines : combien sont là
 private:
  struct Inst { float a[4], c[4]; };                        // a : colonne et ligne de la première matrice, clarté, chaleur ; c : couleur du camp
  struct Lod { bgfx::VertexBufferHandle vb = BGFX_INVALID_HANDLE; bgfx::IndexBufferHandle ib = BGFX_INVALID_HANDLE; };
  struct Gpu { Lod lod[wr::anim::NB_LOD]; bgfx::TextureHandle couleur = BGFX_INVALID_HANDLE, normale = BGFX_INVALID_HANDLE; };
  static constexpr int LARGEUR = 945, PAR_LIGNE = LARGEUR / (wr::anim::NB_MATRICES * 3), LIGNES = 512, CAPACITE = PAR_LIGNE * LIGNES;
  Lod charger(const wr::anim::Maillage& m); void lots(bgfx::ViewId vue, uint64_t etat, uint32_t stencil, const std::function<void()>& u, const std::map<int, std::vector<Inst>>& l, bgfx::ProgramHandle p);
  std::vector<wr::anim::Modele> modeles_; std::vector<Gpu> gpu_, gpuO_; std::vector<std::string> noms_; std::string dossier_; bool origineLue_ = false; Gpu monter(wr::anim::Modele& m); void lireOrigines(); const Gpu& corps(int k) const { return tenuesOrigine && size_t(k) < gpuO_.size() && bgfx::isValid(gpuO_[size_t(k)].lod[0].vb) ? gpuO_[size_t(k)] : gpu_[size_t(k)]; } std::map<std::string, std::vector<int>> factions_; std::vector<int> defaut_, civils_; wr::anim::Mouvements mouvements_; bool animes_ = false;
  std::vector<Lod> armes_; std::vector<int> modeleArme_; std::vector<wr::handling::Family> familles_; std::map<uint32_t, wr::anim::Soldat> soldats_; std::map<uint32_t, float> incline_; void former(int arme); struct Gisant { std::array<wr::anim::Membre, wr::anim::MEMBRES_GISANT> m; uint32_t image = 0; }; std::map<uint32_t, Gisant> gisants_; struct Elan { Vec p[10]; uint32_t image = 0; }; std::map<uint32_t, Elan> elans_; uint32_t image_ = 0; std::map<uint32_t, Releveur> lances_; wr::body::Build carrure(uint32_t cle, const Perso& p) const; void corpsMou(uint32_t cle, const Perso& p, wr::anim::Soldat& s, float* o, float dt); void elan(uint32_t cle, const Perso& p, const float* o, float dt); struct Tenu { int etat = 0, arme = -1; float m[12] = {}; }; std::map<uint32_t, Tenu> tenus_; std::vector<float> matrices_; int n_ = 0; std::map<int, std::vector<Inst>> lots_, contours_;   // clé : modèle × 4 + niveau ; armes : après 1 << 20
  // prises : un quart de seconde de calcul pour chaque arme et chaque corps, dans un fil à part
  void recevoir(); void mesurer(); std::vector<wr::anim::Modele> corps_; std::map<std::pair<int, int>, std::unique_ptr<wr::anim::PriseArme>> prises_; std::set<std::pair<int, int>> vues_; std::deque<std::pair<int, int>> demandes_; std::vector<std::pair<std::pair<int, int>, std::unique_ptr<wr::anim::PriseArme>>> pretes_; std::mutex verrou_; std::condition_variable reveil_; std::thread fil_; bool fin_ = false, occupe_ = false;
  bgfx::VertexLayout l_; bgfx::ProgramHandle pPerso_ = BGFX_INVALID_HANDLE, pContour_ = BGFX_INVALID_HANDLE; bgfx::TextureHandle tOs_ = BGFX_INVALID_HANDLE, blanc_ = BGFX_INVALID_HANDLE, plat_ = BGFX_INVALID_HANDLE; bgfx::UniformHandle sOs_, sCouleur_, sNormale_;
};

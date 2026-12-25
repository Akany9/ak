// Véhicules : assets/vehicules/vehicules.wrvh (outils/blender/vehicules.py), un lot par pièce et par niveau de détail. Chaque pièce est posée d'après ce que le cœur exporte (g1/api.h) : roues, direction, portières, vitres, volant, cadrans, commandes, tourelle, chenilles, rotors, tôle déformée, pièces arrachées, impacts.
// LECTURE SEULE : rien ne revient au cœur. Un modèle n'est déplié et envoyé au GPU qu'à sa première apparition.
#pragma once
#include <bgfx/bgfx.h>
#include <array>
#include <functional>
#include <future>
#include <map>
#include <memory>
#include <string>
#include <vector>
#include <g1/api.h>
#include "effets.hpp"
#include "rendu_armes.hpp"

struct Mat { float m[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0}; };   // 3 × 4 par lignes
class RenduVehicules {
 public:
  void init(const std::string& assets, const std::string& catalogue); void shutdown(); bool pret() const { return !blocs_.empty(); }
  struct Vue { const float* oeil; float temps = 0, dt = 0, echelle = 1; int aBord = -1; bool carte = false; std::function<bool(float, float, float, float)> visible; std::function<bool(int, float, float)> cache; std::function<float(float, float)> sol; };
  struct Disque { float a[4], b[4], c[4], d[4]; };                               // vs_rotor.sc
  struct Mobile { float m[12]; float v[4], w[4], c[4]; float d; };             // engin ou débris qui bouge : monde → boîte unité, vitesse ramenée à l'origine, rotation, centre et rayon ; flou de mouvement
  std::vector<Disque> disques; std::vector<Mobile> mobiles;
  void suivre(float dt);                                                       // au début de l'image, avant la caméra : places lissées entre deux pas du cœur (50 ms)
  const float* ligne(int i) const { return &lignes_[size_t(i) * G1_STRIDE_VEHICULE]; } int nombre() const { return int(lignes_.size() / G1_STRIDE_VEHICULE); }   // comme g1_vehicules(), place, orientation et volant lissés
  void ajouter(const Vue& v, Effets& effets);                                    // une fois par image : lit l'état, remplit les lots
  void camion(int cle, int cfg, const float* xyzLacet, bool brule, const Vue& v);          // après ajouter()
  void envoyerEtat();                                                          // après les convois : une ligne par véhicule, lue par les shaders
  void dessiner(bgfx::ViewId vue, uint64_t etat, const std::function<void()>& uniformes);   // tôles
  void dessinerOmbres(bgfx::ViewId vue, const std::function<void()>& uniformes);            // profondeur vue du soleil
  void dessinerVitres(bgfx::ViewId vue, const std::function<void()>& uniformes);            // ombres, impacts et vitres, par-dessus tout ce qui est opaque
  const float* phares() const { return phares_; }                               // u_phares (lueurs.sh) : les quatre véhicules les plus proches qui éclairent
  float plafond(int cfg, Vec p);                                               // hauteur de la garniture au-dessus d'un point (repère de l'engin), mesurée sur le maillage ; 1e9 : rien
  int triangles = 0, dessines = 0;
 private:
  struct Bloc { std::string id; size_t debut = 0; uint32_t brut = 0, serre = 0; };
  struct Lot { uint32_t base = 0, sommets = 0, i0 = 0, opaque = 0, vitre = 0; };                                  // indices : la tôle, puis le verre
  struct Piece { int id = 0; Vec pivot, axe, centre, bas, haut; float rayon = 0; Lot lod[3]; };
  struct Brut; struct Modele { std::future<std::shared_ptr<Brut>> attente; bool pret = false, bon = false; std::vector<Piece> pieces; std::array<int16_t, 128> rang; uint32_t couleur = 0, seconde = 0; int motif = 0; float chX = 0, chPas = 0.1f, chLong = 0, chSens = 1; std::vector<std::array<float, 2>> chenille; std::vector<float> chS; std::vector<std::array<Vec, 3>> toit; bgfx::VertexBufferHandle vb = BGFX_INVALID_HANDLE; bgfx::IndexBufferHandle ib = BGFX_INVALID_HANDLE; };
  struct Fiche { int bloc = -1; int8_t lunette = -1, secours = -1, logo = -1; bool pli[2] = {}; Vec pliM[2]; float altitude[3] = {-2.2f, 4.4f, 60}; };   // ouvrant qui emporte la pièce ; articulation des portes pliantes
  struct Suivi { float angle[2] = {}, chenille[2] = {}, rotor = 0, train = 0; bool trainHaut = false; uint32_t image = 0; };
  // Entre deux pas du cœur : une courbe qui repart à la vitesse montrée et arrive à celle du pas, jamais une droite. 0 à 2 : position ; 3 à 6 : orientation ; 7 : une grandeur de plus
  struct Courbe { float vers[8] = {}, vue[8] = {}, t = 1; void poser(const float* b, int n); void viser(const float* b, int n); void pas(float dt, int n); private: float de[8] = {}, but[8] = {}, m0[8] = {}, m1[8] = {}, va[8] = {}; };
  struct Place : Courbe { uint32_t image = 0; }; std::map<int, Place> places_; struct Vole : Courbe { int numero = -1; }; std::array<Vole, G1_NB_DEBRIS> voles_; std::vector<float> debris_; std::vector<float> lignes_; uint32_t suivies_ = 0;   // x y z, quaternion, volant
  struct Som { float p[3]; int8_t n[4]; uint16_t uv[2]; uint8_t a[4]; }; struct Inst { float m[12], c[4], d[4]; };
  struct Brut { Modele m; std::vector<Som> som; std::vector<uint16_t> ind; };   // déplié par un autre fil, pas encore au GPU
  const Modele& modele(int bloc); Brut charger(int bloc) const; static void tailler(Brut& b, const float* boite, int id); void mouvoir(const Mat& m, Vec bas, Vec haut, Vec v, Vec w, float d); void poser(const Modele& M, int bloc, const Piece& p, int niveau, const Mat& m, const float* couleur, float drapeaux, float altitude, float chaleur, float pneu, bool sansVitre = false);
  void soumettre(bgfx::ViewId vue, uint64_t etat, const std::function<void()>& uniformes, int passe);
  std::vector<uint8_t> fichier_; std::vector<Bloc> blocs_; std::vector<Modele> modeles_; std::vector<Fiche> fiches_; std::vector<float> metal_, tuile_; std::map<uint32_t, std::vector<Inst>> tole_, verre_, portee_; bool champ_ = true; int niveauOmbre_ = -1; std::vector<Inst> ombres_, impacts_; std::map<int, Suivi> suivi_; uint32_t image_ = 0; std::vector<float> etat_; int rangs_ = 0; float phares_[32] = {}, temps_ = 0; int enCours_ = 0;
  bgfx::VertexLayout l_; bgfx::VertexBufferHandle carre_ = BGFX_INVALID_HANDLE; bgfx::TextureHandle t_[3] = {BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE}, tEtat_ = BGFX_INVALID_HANDLE; bgfx::UniformHandle s_[3] = {BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE}, sEtat_ = BGFX_INVALID_HANDLE, u_ = BGFX_INVALID_HANDLE; bgfx::ProgramHandle prog_ = BGFX_INVALID_HANDLE, progOmbre_ = BGFX_INVALID_HANDLE;
};

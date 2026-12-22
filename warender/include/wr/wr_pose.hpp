// wr_pose : du graphe à la pose affichée. Lit anim_clips.bin (« PGAN »), mélange, absorbe les fondus interrompus, penche le buste et tient au sol les pieds posés.
#pragma once
#include <array>
#include <span>
#include <string>
#include <unordered_map>
#include <vector>

#include <wr/wr_anim.hpp>

namespace wr::anim {
constexpr int NB_OS = 20;                                                     // ordre d'anim_clips.bin (cuire_os.cpp) ; tout parent précède ses enfants
enum Os { BASSIN_, HANCHE, CUISSE_G, TIBIA_G, PIED_G, CUISSE_D, TIBIA_D, PIED_D, VENTRE, POITRINE, COU, CRANE, EPAULE_G, BRAS_G_, AVANT_BRAS_G, MAIN_G, EPAULE_D, BRAS_D_, AVANT_BRAS_D, MAIN_D };
constexpr int POINT_OS[15] = {BASSIN_, POITRINE, CRANE, CUISSE_G, TIBIA_G, PIED_G, CUISSE_D, TIBIA_D, PIED_D, BRAS_G_, AVANT_BRAS_G, MAIN_G, BRAS_D_, AVANT_BRAS_D, MAIN_D};   // points d'os_clips.bin

struct Armature { std::array<int, NB_OS> parent{}; std::array<Point, NB_OS> t{}; std::array<Quat, NB_OS> repos{}; };   // translations fixes et repos local (squelette.glb)
struct PoseOs { std::array<Quat, NB_OS> q{}; Point bassin; };                 // rotations locales ; bassin en m, sur place (x = z = 0)
struct Monde { std::array<Quat, NB_OS> q{}; std::array<Point, NB_OS> p{}; };  // repère du personnage
Monde deployer(const Armature& a, const PoseOs& p);
PoseOs melanger(const PoseOs& a, const PoseOs& b, float w);
// Amène l'os c (cheville, main) sur `but` en tournant a et b ; le pli garde son côté, c son orientation. Rend la distance qui manque.
float ikDeuxOs(const Armature& s, PoseOs& p, int a, int b, int c, Point but);

class Poses {                                                                 // clips d'un ou plusieurs anim_clips.bin
 public:
  bool charger(std::vector<uint8_t> octets, std::string& erreur);             // les fichiers s'ajoutent ; nom en double : refus
  bool lire(const std::string& clip, float image, bool boucle, PoseOs& p) const;
  size_t nombre() const { return clips_.size(); }
 private:
  struct Entree { size_t fichier, position; int images; }; std::vector<std::vector<uint8_t>> fichiers_; std::unordered_map<std::string, Entree> clips_;
};

struct ReglagesPied { float fondu = 0.1f, virageDebut = 180, virageFin = 360, saut = 1, bassinMin = 0.6f, abaisseMax = 0.06f; };   // mêmes valeurs que clips.verrou* de reglages_declares.json : s, °/s, m, m ; abaisseMax, m : baisse du bassin permise à une jambe tendue
struct Position { float x = 0, z = 0, cap = 0; };                             // m, m, rad (+ vers la gauche)

class Animateur {
 public:
  Animateur(const Armature& a, const Banque& b, const Poses& p) : A_(a), B_(b), P_(p) {}
  // À appeler après Graphe::tick. `buste` peut être nul. Faux si la pose du clip courant manque : la dernière pose est gardée.
  bool pas(float dt, const Graphe& g, const Position& ou, const Buste* buste, const ReglagesPied& r);
  const PoseOs& pose() const { return pose_; }                                // à envoyer au rendu
  std::array<Point, 15> points() const;                                       // monde
  bool lissage = true, verrou = true;
 private:
  bool melange(const Graphe& g, PoseOs& p) const;
  void pieds(float dt, const Graphe& g, const Position& ou, const ReglagesPied& r);
  struct Pied { bool tenu = false; float poids = 0; Point monde; } pied_[2];
  const Armature& A_; const Banque& B_; const Poses& P_; PoseOs pose_, brute_, ecart_; Position ou_; int coupes_ = 0; float reste_ = 0, duree_ = 0, abaisse_ = 0, tenue_ = 1; bool vu_ = false;
};

bool lireArmature(Armature& a, std::span<const uint8_t> glb, std::string& erreur);   // squelette.glb (wr_anim_json.cpp)
bool chargerReglagesPied(ReglagesPied& r, const std::string& texte, std::string& erreur);   // section « pied » de wr_declares.json
}  // namespace wr::anim

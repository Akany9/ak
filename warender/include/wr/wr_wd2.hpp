// wr_wd2 : lecture des archives .fat / .dat de Watch Dogs 2 (« 5TAF », version 11). Outil HORS LIGNE.
// Lit aussi les animations (.mab) et le squelette des modèles (.xbg). Formats relevés sur les fichiers, sans documentation : voir LISEZMOI.md.
#pragma once
#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include <wr/wr_pose.hpp>

namespace wr::wd2 {
struct Entree { uint64_t nom = 0, position = 0; uint32_t stocke = 0, taille = 0; bool compresse = false; };   // octets dans le .dat, octets décompressés
uint64_t hacher(std::string chemin);                                       // FNV-1 64 bits du chemin en minuscules avec « \ », trois bits hauts fixés
bool lireFat(std::span<const uint8_t> fat, std::vector<Entree>& e, std::string& err);   // triées par nom, comme dans le fichier
const Entree* trouver(const std::vector<Entree>& e, uint64_t nom);
bool decompresser(std::span<const uint8_t> src, size_t taille, std::vector<uint8_t>& dst);   // LZ4LW ; faux si la taille finale n'est pas exacte

struct EnteteMab { float duree = 0, fps = 0; int images = 0; };            // s ; images = duree × fps + 1 (entier à 0,01 près sur les 51 fichiers lus)
bool lireEnteteMab(std::span<const uint8_t> mab, EnteteMab& e, std::string& err);

// Squelette d'un modèle .xbg (« GEOM »). Empreinte d'un os : CRC32 de son nom. Rotations et décalages locaux, au repos ; haut +z.
using anim::Point; using anim::Quat;
struct Noeud { std::string nom; uint32_t crc = 0; int parent = -1; Point t; Quat q; };
bool lireSquelette(std::span<const uint8_t> xbg, std::vector<Noeud>& s, std::string& err);   // parents avant enfants
uint32_t crc32(const std::string& nom);

// .mab complet. Une piste a une valeur par clé, ou une seule si elle est constante ; vide : os laissé au repos. Entre deux clés, interpolation linéaire.
struct PisteMab { uint32_t crc = 0; std::vector<Quat> q; std::vector<Point> t; };
struct Mab { EnteteMab e; std::vector<int> cles; std::vector<Quat> racineQ; std::vector<Point> racine; std::vector<PisteMab> os; };   // cles : images ; racine en m, haut +y
bool lireMab(std::span<const uint8_t> mab, Mab& m, std::string& err);         // m inchangé en cas d'erreur
void redresser(Mab& m);                                                       // MESURÉ : quelques clips (wd2_recharge_fusil) ont la scène entière avec le haut en +z ; les ramène à +y. Fait par lireMab
struct PoseMab { Point racine; Quat racineQ; std::vector<Point> p; std::vector<Quat> q; };   // os dans l'ordre du squelette, monde, haut +y
PoseMab evaluer(const std::vector<Noeud>& s, const Mab& m, float image);

// Pose sur le squelette de 20 os d'anim_clips.bin : orientations de la source, longueurs de la cible, chevilles ramenées par IK là où la source les pose.
struct Recalage { std::array<int, anim::NB_OS> src{}; std::array<Quat, anim::NB_OS> corr; float jambes = 1, chevilleSrc = 0, chevilleCible = 0; bool ik = true; };   // src : os du squelette lu ; corr : rotation cible au repos vue de l'os source ; jambes : longueur cible / source
bool preparer(const std::vector<Noeud>& s, const anim::Armature& a, float chevilleCible, Recalage& r, std::string& err, bool droit = false);   // droit : les deux repos sont debout, dos droit ; le tronc garde alors son inclinaison au lieu de suivre la ligne des articulations
// Repère gauche +x, haut +y, avant +z. pose : sur place, face à +z. racine : bassin au sol (x, z) et hauteur du sol ou de l'obstacle sous le personnage (y) ; lacet : cap, + vers la gauche.
struct PoseRecalee { anim::PoseOs pose; Point racine; float lacet = 0; std::array<float, 2> manque{}; };   // manque : distance au but de l'IK, pied gauche et droit (m)
PoseRecalee recaler(const Recalage& r, const anim::Armature& a, const PoseMab& p);

// Ce que dit le nom d'un franchissement (« vaultover » ) ; faux pour tout autre nom. 0 cm : non précisé. Allures : idle, jog, sprint.
struct NomFranchissement { std::string nom, entree, sortie, variante, posture, arme; int obstacleCm = 0, descenteCm = 0; };
bool lireNomFranchissement(const std::string& chemin, NomFranchissement& n);
std::string nomClip(const std::string& chemin);                               // « wd2_ » et le geste : deuxième partie du nom de fichier, sans le reste
}  // namespace wr::wd2

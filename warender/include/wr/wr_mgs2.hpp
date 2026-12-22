// wr_mgs2 : lecture des mouvements de Metal Gear Solid 2 Substance (PC) et recalage sur le squelette à 15 points de TYRANNY.
// Outil HORS LIGNE : rien ici ne tourne en jeu. Formats relevés sur les fichiers, sans documentation ; détail dans LISEZMOI.md.
#pragma once
#include <array>
#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <vector>

#include <wr/wr_pose.hpp>

namespace wr::mgs2 {
using anim::Point;
using anim::Quat;
using Octets = std::span<const uint8_t>;

// Image de disque ISO 9660 (secteurs de 2 048 octets) : lit un fichier par son chemin, sans extraire le reste.
using Lecteur = std::function<bool(uint64_t position, void* dst, size_t taille)>;
bool lireFichierDisque(const Lecteur& l, const std::string& chemin, std::vector<uint8_t>& sortie, std::string& err);
bool trouverDar(Octets dar, const std::string& nom, Octets& sortie, std::string& err);   // archive .dar : fichiers nommés

constexpr int OS_MGS2 = 21;
struct Squelette { std::array<int, OS_MGS2> parent{}; std::array<Point, OS_MGS2> decalage{}; };   // mm, relatif au parent
bool lireSquelette(Octets kmy, Squelette& s, std::string& err);

struct CleRot { int t; Quat q, controle; };
struct ClePos { int t; Point p, tangente; };                               // m ; tangente en m par image
struct Mouvement { int images = 0; bool boucle = false; std::vector<ClePos> racine; std::array<std::vector<CleRot>, OS_MGS2> rot; };
bool lireMar(Octets mar, std::vector<Mouvement>& m, std::string& err);
constexpr float FPS = 60;                                                  // DÉDUIT : boucle de course de 40 images pour deux foulées, 3,9 m/s

struct Pose { Point racine; std::array<Point, OS_MGS2> os; std::array<Quat, OS_MGS2> q; };              // m, monde : gauche +x, haut +y, avant +z
Pose evaluer(const Squelette& s, const Mouvement& m, float t);             // t de 1 à images

// Squelette de TYRANNY : 15 points de os_clips.bin (ordre de pg::OS_NOMS), longueurs en m.
constexpr int POINTS = 15;
struct Cible { float bassinPoitrine = 0.1672f, poitrineTete = 0.3785f, demiHanches = 0.090f, bassinHanches = 0.1461f, cuisse = 0.4213f, tibia = 0.4418f,
               demiEpaules = 0.193f, poitrineEpaules = 0.2164f, bras = 0.2900f, avantBras = 0.2100f, chevilleSol = 0.085f; };   // MESURÉ sur os_clips.bin
struct PoseCible { Point racine; float lacet = 0; std::array<Point, POINTS> os; std::array<float, 3> manque{}; };   // os : sur place (bassin en x = z = 0) ; manque : distance au but de l'IK (m) : pied gauche, pied droit, main gauche
PoseCible recaler(const Squelette& s, const Pose& p, const Cible& c, bool mainsJointes);
// Rotations des 20 os d'anim_clips.bin : orientation et torsion prises sur la source, pieds (et main gauche) ramenés par IK sur les points recalés.
anim::PoseOs versRotations(const anim::Armature& a, const Squelette& s, const Pose& p, const PoseCible& c, bool mainsJointes);
}  // namespace wr::mgs2

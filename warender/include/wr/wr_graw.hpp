// wr_graw : lecture des archives (.bundle) et des animations (.diesel) de Ghost Recon Advanced Warfighter 2. Outil HORS LIGNE.
// Formats relevés sur les fichiers, sans documentation : voir LISEZMOI.md. Sortie : le maniement d'une arme, image par image, indépendant du squelette de GRAW.
#pragma once
#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include <wr/wr_pose.hpp>

namespace wr::graw {
using anim::Point; using anim::Quat;
struct Entree { std::string chemin; uint64_t position = 0; uint32_t taille = 0; };
bool lireIndex(std::span<const uint8_t> debut, std::vector<Entree>& e, std::string& err);   // debut : au moins tailleIndex octets du .bundle
uint64_t tailleIndex(std::span<const uint8_t> seize);                         // d'après les 16 premiers octets ; 0 : pas un .bundle

struct Piste { std::vector<float> t; std::vector<std::array<float, 4>> v; };  // s ; quaternion x y z w, ou position en cm
struct Noeud { std::string nom; int parent = -1; Point t; Quat q; int rotation = -1, position = -1; };   // repos local ; rangs des pistes, −1 : immobile
struct Scene { float duree = 0; std::vector<Noeud> n; std::vector<Piste> p; int images() const; int trouver(const std::string& nom) const; };   // images à 30 i/s
bool lireDiesel(std::span<const uint8_t> o, Scene& s, std::string& err);      // s inchangée en cas d'erreur
struct Pose { std::vector<Quat> q; std::vector<Point> p; };                   // monde, repère du moteur : gauche +x, haut +y, avant +z ; m
Pose evaluer(const Scene& s, float t);

// Une image de maniement. tronc : ventre, poitrine, cou, crâne, écart à la garde (même arme, prête à tirer). arme : orientation, canon +z, haut +y. poignetD : écart à sa place en garde.
// mainG : poignet gauche ; paume : vers où elle regarde ; doigts : direction ; dans le repère de l'arme. Longueurs en m.
struct Image { std::array<Quat, 4> tronc; Quat arme; Point poignetD, prise, mainG, paume, doigts; };   // prise : poignet droit dans le repère de l'arme
struct Maniement { std::string nom; Point poignet; std::vector<Image> images; };   // poignet : poignet droit en garde, repère de l'arme
bool extraire(const Scene& s, bool gardeALaFin, Maniement& m, std::string& err);   // la garde est la première image, ou la dernière quand on sort l'arme
std::vector<uint8_t> ecrire(const std::vector<Maniement>& m);                 // « GRWM »
bool lire(std::span<const uint8_t> o, std::vector<Maniement>& m, std::string& err);
}  // namespace wr::graw

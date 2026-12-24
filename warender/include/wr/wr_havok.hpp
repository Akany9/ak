// wr_havok : lecture des animations et squelettes Havok 2016 (« TAG0 », fichiers .ban et .bsk du moteur Apex : Just Cause 4). Outil HORS LIGNE.
// Format relevé sur les fichiers ; compression : hkaSplineCompressedAnimation (courbes B-splines quantifiées, blocs de 256 images au plus).
#pragma once
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include <wr/wr_wd2.hpp>

namespace wr::havok {
using anim::Point; using anim::Quat;
bool lireSquelette(std::span<const uint8_t> bsk, std::vector<wd2::Noeud>& s, std::string& err);   // haut +y, avant +z ; parents avant enfants
struct Clip { float duree = 0, fps = 30; int images = 0; std::vector<std::string> pistes; std::vector<Quat> q; std::vector<Point> t; std::vector<Point> racine; std::vector<float> lacet; };   // q et t : images × pistes, repère du parent ; racine, lacet : déplacement extrait, par image
bool lireClip(std::span<const uint8_t> ban, Clip& c, std::string& err);
wd2::PoseMab evaluer(const std::vector<wd2::Noeud>& s, const std::vector<const Clip*>& couches, int image);   // couches : clips partiels joués ensemble (bras, jambes, tronc) ; os sans piste : au repos
}  // namespace wr::havok

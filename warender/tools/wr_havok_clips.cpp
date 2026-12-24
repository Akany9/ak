// Animations Havok 2016 (Just Cause 4) → clips du jeu, posées sur le squelette de TYRANNY.
//   wr_havok_clips <choix.json> <squelette.bsk> <dossier des .ban> <squelette.glb> <sortie.json> <anim.bin>
// choix.json (data/wr_jc4_choix.json) : « nom » et « fichiers » (chemins du jeu, « / » remplacé par « __ » ; plusieurs : calques joués ensemble). « root » : [x, z, lacet] par image, départ en 0 face à +z.
#include <wr/wr_havok.hpp>

#include <nlohmann/json.hpp>

#include <cmath>
#include <cstdio>
#include <iterator>
#include <map>

#include "ecrire_poses.hpp"

using namespace wr; using json = nlohmann::ordered_json;
static bool lire(const std::string& p, std::vector<uint8_t>& s) { std::ifstream f(p, std::ios::binary); if (!f) return false; s.assign(std::istreambuf_iterator<char>(f), {}); return true; }
static int echec(const std::string& e) { std::fprintf(stderr, "%s\n", e.c_str()); return 1; }

int main(int n, char** v) {
  if (n != 7) { std::fprintf(stderr, "wr_havok_clips <choix.json> <squelette.bsk> <dossier> <squelette.glb> <sortie.json> <anim.bin>\n"); return 2; }
  std::vector<uint8_t> b; std::string e; anim::Armature A; if (!lire(v[4], b) || !anim::lireArmature(A, b, e)) return echec(std::string(v[4]) + " : " + e);
  std::vector<wd2::Noeud> S; if (!lire(v[2], b) || !havok::lireSquelette(b, S, e)) return echec(std::string(v[2]) + " : " + e);
  // Le recalage écrit pour Watch Dogs 2 sert ici : mêmes noms d'os, haut +z au repos. MESURÉ : ce squelette regarde vers −z (orteils à −86 mm, gauche à −x) ; il faut le retourner, sinon coudes et genoux plient à l'envers.
  static const std::map<std::string, std::string> NOMS = {{"Hips_01", "Pelvis"}, {"LowerHips_01", "Hips"}, {"L_UpperLeg_01", "L Thigh"}, {"L_LowerLeg_01", "L Calf"}, {"L_Foot_01", "L Foot"}, {"R_UpperLeg_01", "R Thigh"}, {"R_LowerLeg_01", "R Calf"}, {"R_Foot_01", "R Foot"}, {"Spine_01", "Spine"}, {"Sternum_01", "Spine2"}, {"Neck_01", "Neck"}, {"Head_01", "Head"},
    {"L_Clavicle_01", "L Clavicle"}, {"L_UpperArm_01", "L UpperArm"}, {"L_LowerArm_01", "L Forearm"}, {"L_Hand_01", "L Hand"}, {"R_Clavicle_01", "R Clavicle"}, {"R_UpperArm_01", "R UpperArm"}, {"R_LowerArm_01", "R Forearm"}, {"R_Hand_01", "R Hand"}};
  const anim::Quat DEBOUT{0, 0.70710678f, 0.70710678f, 0}, RETOURNE{0, 1, 0, 0}; std::vector<wd2::Noeud> Z = S; for (auto& o : Z) { if (const auto i = NOMS.find(o.nom); i != NOMS.end()) o.nom = i->second; if (o.parent < 0) { o.t = anim::tourner(anim::inverse(DEBOUT) * RETOURNE, o.t); o.q = anim::inverse(DEBOUT) * RETOURNE * o.q; } }
  wd2::Recalage R; if (!wd2::preparer(Z, A, 0.085f, R, e, true)) return echec(e); R.ik = false;   // les angles de la source, tels quels : en l'air, ramener les chevilles tordrait les jambes
  if (!lire(v[1], b)) return echec(std::string(v[1]) + " illisible"); const json J = json::parse(b.begin(), b.end(), nullptr, false); if (!J.is_object() || !J.contains("clips")) return echec("choix : « clips » attendu");
  struct Suite { std::vector<anim::PoseOs> P; std::vector<double> root; float fps = 30, manque = 0; anim::Point fin; };
  const auto lireSuite = [&](const json& c, Suite& o) { std::vector<havok::Clip> L; for (const json& f : c["fichiers"]) { std::string p = f; for (size_t i; (i = p.find('/')) != std::string::npos;) p.replace(i, 1, "__"); L.emplace_back(); if (!lire(std::string(v[3]) + "/" + p, b) || !havok::lireClip(b, L.back(), e)) { e = p + " : " + e; return false; } }
    std::vector<const havok::Clip*> P; for (const auto& l : L) P.push_back(&l); anim::Point r0; float l0 = 0; o.fps = L[0].fps;
    for (int i = 0; i < L[0].images; ++i) { wd2::PoseMab s = havok::evaluer(S, P, i); s.racine.y = 0; s.racine = anim::tourner(RETOURNE, s.racine); for (auto& x : s.p) x = anim::tourner(RETOURNE, x); for (auto& x : s.q) x = RETOURNE * x; s.racineQ = s.racineQ * DEBOUT; const wd2::PoseRecalee p = wd2::recaler(R, A, s); if (!i) { r0 = p.racine; l0 = p.lacet; } o.fin = anim::tourner(anim::autour({0, 1, 0}, -l0), p.racine - r0); for (float x : p.manque) o.manque = std::max(o.manque, x); o.P.push_back(p.pose); for (double x : {double(o.fin.x), double(o.fin.z), double(std::remainder(p.lacet - l0, 6.2831853f))}) o.root.push_back(std::round(x * 1000) / 1000); } return true; };
  // Hauteur libre sous le corps : l'épaisseur de chaque os est DÉCLARÉE (cheville 85 mm, tronc 100, membres 55).
  const auto sousLui = [&](const anim::PoseOs& p) { const anim::Monde w = anim::deployer(A, p); float m = 9; for (int i = 0; i < anim::NB_OS; ++i) m = std::min(m, w.p[size_t(i)].y - (i == anim::PIED_G || i == anim::PIED_D ? 0.085f : i <= anim::HANCHE || (i >= anim::VENTRE && i <= anim::CRANE) ? 0.1f : 0.055f)); return m; };
  std::vector<Suite> releves; for (const json& c : J["clips"]) if (c.value("famille", "") == "releve") { releves.emplace_back(); if (!lireSuite(c, releves.back())) return echec(e); } if (releves.empty()) return echec("choix : clips « releve » attendus");
  constexpr int POSE = 12, ALLONGE = 5; constexpr float TOLERE = 60;   // images : du dernier instant du vol à la pose allongée ; immobile avant de se relever ; au-delà de cet angle moyen, le vol est écarté. DÉCLARÉS
  json sortie = {{"format", "wr_anim.clips/1"}, {"clips", json::array()}}; outils::Paquets paquets;
  for (const json& c : J["clips"]) { const std::string nom = c.value("nom", ""), fam = c.value("famille", ""); if (fam == "releve") continue; Suite s; if (!lireSuite(c, s)) return echec(e); const int vol = int(s.P.size()); std::vector<double> root = s.root; float haut = 0;
    if (fam == "projete") {   // le vol, la chute, le relevé qui lui ressemble le plus (sur le dos ou sur le ventre, au cap le plus proche) ; root : [hauteur libre 0 à 1, 0, 0], le cœur fait avancer le corps
      const anim::PoseOs f = s.P.back(); const Suite* r = &releves[0]; float cap = 0, mieux = 1e9f; const anim::Monde w = anim::deployer(A, f);
      for (const Suite& rq : releves) for (int k = 0; k < 72; ++k) { const float a = float(k) * 0.0872665f; anim::PoseOs z = rq.P[0]; z.q[0] = anim::autour({0, 1, 0}, a) * z.q[0]; const anim::Monde u = anim::deployer(A, z); float x = 0; for (size_t o : {size_t(anim::BASSIN_), size_t(anim::POITRINE)}) { const anim::Quat d = anim::inverse(w.q[o]) * u.q[o]; x += 2 * std::acos(std::min(1.f, std::fabs(d.w))); } if (x < mieux) { mieux = x; r = &rq; cap = a; } }
      if (mieux * 28.65f > TOLERE) { std::printf("%-22s écarté : raccord de %.0f°\n", nom.c_str(), double(mieux) * 28.65); continue; } const auto tourne = [&](anim::PoseOs p, float a) { p.q[0] = anim::normer(anim::autour({0, 1, 0}, a) * p.q[0]); return p; }; const anim::PoseOs sol = tourne(r->P[0], cap); if (cap > 3.14159265f) cap -= 6.2831853f;
      for (int k = 1; k <= POSE; ++k) { const float t = float(k) / POSE; s.P.push_back(anim::melanger(f, sol, t * t * (3 - 2 * t))); } for (int k = 0; k < ALLONGE; ++k) s.P.push_back(sol); const int n = int(r->P.size()); for (int k = 1; k < n; ++k) { const float t = std::min(1.f, float(k) / (0.8f * float(n))); s.P.push_back(tourne(r->P[size_t(k)], cap * (1 - t * t * (3 - 2 * t)))); }   // il se tourne en se relevant
      std::vector<float> libre; for (auto& p : s.P) { const float h = sousLui(p); libre.push_back(h); p.bassin.y -= h; haut = std::max(haut, h); } for (int k = 0; k < POSE; ++k) libre[size_t(vol + k)] = std::min(libre[size_t(vol + k)], libre[size_t(vol - 1)]); root.clear(); for (size_t k = 0; k < s.P.size(); ++k) for (double x : {k < size_t(vol + POSE) ? std::round(double(std::max(0.f, libre[k]) / haut) * 1000) / 1000 : 0.0, 0.0, 0.0}) root.push_back(x);
      std::printf("%-22s vol %2d images, %+.1f m à gauche, %+.1f m devant, %.1f m de haut ; raccord de %3.0f°, relevé %d ; %d images\n", nom.c_str(), vol, double(s.fin.x), double(s.fin.z), double(haut), double(mieux) * 28.65, int(r - releves.data()), int(s.P.size())); }
    else for (auto& p : s.P) p.bassin.y -= sousLui(p);
    if (fam != "projete") std::printf("%-22s %d images, IK %.0f mm\n", nom.c_str(), vol, double(s.manque) * 1000);
    std::vector<int16_t> W; for (const auto& p : s.P) outils::empiler(W, p);
    sortie["clips"].push_back({{"nom", nom}, {"famille", fam}, {"source", "JC4"}, {"images", s.P.size()}, {"fps", s.fps}, {"vol", vol}, {"provenance", c["fichiers"]}, {"root", root}}); paquets.emplace_back(nom, std::move(W)); }
  std::ofstream f(v[5], std::ios::binary); f << sortie.dump(1); f.close(); if (!f || !outils::ecrire(paquets, "PGAN", 20, 83, v[6])) return echec("écriture impossible"); std::printf("%zu clips\n", paquets.size());
}

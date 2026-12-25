// Extrait des animations de Watch Dogs 2 et les écrit au schéma wr_anim.clips/1, posées sur le squelette de TYRANNY.
//   wr_wd2_clips <choix.json> <noms.txt> <squelette.glb> <sortie.json> <poses.bin> <anim.bin> <x.fat> <x.dat> … [--declares wr_declares.json]
// choix.json (data/wr_wd2_choix.json) : quels chemins deviennent quels clips ; noms.txt : chemins .mab relevés, pour trouver les franchissements. poses.bin et anim.bin :
// dispositions d'os_clips.bin et d'anim_clips.bin. « root » : [x, z, lacet] par image, départ en 0 face à +z ; « obstacle » : origine du clip dans ce repère, là où le personnage passe l'obstacle (m), et
// hauteur atteinte par la racine.
#include <wr/contextual_blend.hpp>
#include <wr/wr_wd2.hpp>

#include <nlohmann/json.hpp>

#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>

#include "ecrire_poses.hpp"

using namespace wr;
using json = nlohmann::ordered_json;
static bool lire(const std::string& p, std::vector<uint8_t>& s) { std::ifstream f(p, std::ios::binary); if (!f) return false; s.assign(std::istreambuf_iterator<char>(f), {}); return true; }
static int echec(const std::string& e) { std::fprintf(stderr, "%s\n", e.c_str()); return 1; }
static std::string txt(const json& j, const char* k) { const auto i = j.find(k); return i != j.end() && i->is_string() ? i->get<std::string>() : std::string(); }

struct Archive { std::vector<wd2::Entree> e; std::ifstream d; };
static bool extraire(std::vector<Archive>& A, uint64_t nom, std::vector<uint8_t>& o) {
  for (Archive& a : A) if (const wd2::Entree* e = wd2::trouver(a.e, nom)) { std::vector<uint8_t> b(e->stocke); a.d.clear(); a.d.seekg(std::streamoff(e->position)); a.d.read(reinterpret_cast<char*>(b.data()), std::streamsize(b.size()));
    if (size_t(a.d.gcount()) != b.size()) return false;
    if (e->compresse) return wd2::decompresser(b, e->taille, o);
    o = std::move(b); return true; }
  return false;
}

int main(int argc, char** argv) {
  std::vector<std::string> pos; std::string cheminD; for (int i = 1; i < argc; ++i) { const std::string a = argv[i]; if (a == "--declares" && i + 1 < argc) cheminD = argv[++i]; else pos.push_back(a); }
  if (pos.size() < 8 || pos.size() % 2) { std::fprintf(stderr, "wr_wd2_clips <choix.json> <noms.txt> <squelette.glb> <sortie.json> <poses.bin> <anim.bin> <x.fat> <x.dat> … [--declares wr_declares.json]\n"); return 2; }
  std::vector<uint8_t> b; std::string e; anim::Declares D;
  if (!cheminD.empty() && (!lire(cheminD, b) || !anim::chargerDeclares(D, std::string(b.begin(), b.end()), e))) return echec(cheminD + " : " + e);
  anim::Armature arm; if (!lire(pos[2], b) || !anim::lireArmature(arm, b, e)) return echec(pos[2] + " : " + e);
  if (!lire(pos[0], b)) return echec(pos[0] + " illisible");
  const json J = json::parse(b.begin(), b.end(), nullptr, false); if (!J.is_object() || !J.contains("clips") || !J["clips"].is_array()) return echec(pos[0] + " : « clips » attendu");
  if (J.contains("appui_vitesse")) { if (!J["appui_vitesse"].is_number()) return echec("appui_vitesse : nombre attendu"); D.appuiVitesse = J["appui_vitesse"].get<float>(); }
  std::vector<Archive> A; for (size_t i = 6; i + 1 < pos.size(); i += 2) { Archive a; if (!lire(pos[i], b) || !wd2::lireFat(b, a.e, e)) return echec(pos[i] + " : " + e); a.d.open(pos[i + 1], std::ios::binary); if (!a.d) return echec(pos[i + 1] + " illisible"); A.push_back(std::move(a)); }
  std::vector<wd2::Noeud> S; if (!extraire(A, std::strtoull(txt(J, "squelette").c_str(), nullptr, 16), b) || !wd2::lireSquelette(b, S, e)) return echec("squelette : " + (e.empty() ? "modèle absent des archives" : e));
  wd2::Recalage R; if (!wd2::preparer(S, arm, 0.085f, R, e)) return echec(e);   // cheville à 85 mm du sol : MESURÉ sur os_clips.bin, comme pour MGS2
  const auto noeud = [&](const char* n) { for (size_t i = 0; i < S.size(); ++i) if (S[i].nom == n) return i; return size_t(0); }; const size_t orteil[2] = {noeud("L Toe"), noeud("R Toe")};

  struct Voulu { std::string nom, famille, couche, chemin; json masque; bool boucle; int obstacle; int de = 0, a = -1; }; std::vector<Voulu> V; const json corps = {"jambes", "bassin", "torse", "bras_g", "bras_d", "tete"};
  for (const json& c : J["clips"]) { Voulu v{txt(c, "nom"), txt(c, "famille"), txt(c, "couche"), txt(c, "chemin"), c.value("masque", corps), c.value("boucle", false), 0}; if (v.nom.empty() || v.nom.size() > 63 || v.chemin.empty()) return echec("choix : « nom » (63 octets au plus) et « chemin » attendus"); if (c.contains("extrait")) { const json& x = c["extrait"]; if (!x.is_array() || x.size() != 2 || !x[0].is_number_integer() || !x[1].is_number_integer() || x[0].get<int>() < 0 || x[1].get<int>() <= x[0].get<int>()) return echec("extrait : [première, dernière image] attendu"); v.de = x[0].get<int>(); v.a = x[1].get<int>(); } V.push_back(std::move(v)); }
  if (J.value("franchissements", false)) { std::ifstream f(pos[1]); if (!f) return echec(pos[1] + " illisible"); std::string l;
    while (std::getline(f, l)) { if (!l.empty() && l.back() == '\r') l.pop_back(); const size_t p = l.find("animations"); if (p != std::string::npos) l.erase(0, p); wd2::NomFranchissement n; const std::string nom = wd2::nomClip(l);
      if (!wd2::lireNomFranchissement(l, n) || std::any_of(V.begin(), V.end(), [&](const Voulu& v) { return v.nom == nom; })) continue;
      bool la = false; for (const Archive& a : A) la |= wd2::trouver(a.e, wd2::hacher(l)) != nullptr;
      if (la) V.push_back({nom, "vault", "contextuelle", l, corps, false, n.obstacleCm}); } }

  json sortie = {{"format", "wr_anim.clips/1"}, {"clips", json::array()}}; outils::Paquets poses, rotations;
  for (const Voulu& v : V) { wd2::Mab m; e = "absent des archives"; if (!extraire(A, wd2::hacher(v.chemin), b) || !wd2::lireMab(b, m, e)) return echec(v.chemin + " : " + e);
    if (v.a >= m.e.images) return echec(v.nom + " : extrait trop long"); const int n = v.a < 0 ? m.e.images : v.a - v.de + 1, joint = v.a >= 0 && v.boucle ? std::min(8, v.de) : 0; json root = json::array(); std::vector<int16_t> P, W; std::vector<anim::Point> pied[2], appui[2]; float haut = 0, manque = 0, l0 = 0, lp = 0, lt = 0; anim::Point r0, r1; anim::Quat c0; const auto mm = [](float x) { return std::round(double(x) * 1000) / 1000; };
    for (int f = 0; f < n; ++f) { const wd2::PoseMab src = wd2::evaluer(S, m, float(v.de + f)); wd2::PoseRecalee p = wd2::recaler(R, arm, src); if (joint && f > n - 1 - joint) p.pose = anim::melanger(p.pose, wd2::recaler(R, arm, wd2::evaluer(S, m, float(v.de + f - (n - 1)))).pose, anim::ease(anim::BlendCurve::Smooth, 1 - float(n - 1 - f) / float(joint)));   /* une foulée prise dans un clip plus long : la fin rejoint la foulée d'avant, du même clip */ const anim::Monde w = anim::deployer(arm, p.pose);
      if (f == 0) { l0 = lp = p.lacet; r0 = p.racine; c0 = anim::autour({0, 1, 0}, -l0); } lt += std::remainder(p.lacet - lp, 6.2831853f); lp = p.lacet; r1 = anim::tourner(c0, p.racine - r0); haut = std::max(haut, p.racine.y);
      for (float x : p.manque) manque = std::max(manque, x);
      outils::empiler(W, p.pose); for (int k : anim::POINT_OS) for (float x : {w.p[size_t(k)].x, w.p[size_t(k)].y, w.p[size_t(k)].z}) P.push_back(int16_t(std::lround(x * 1000)));
      for (double x : {mm(r1.x), mm(r1.z), mm(lt)}) root.push_back(x);
      const anim::Quat q = anim::autour({0, 1, 0}, lt); for (size_t g = 0; g < 2; ++g) { pied[g].push_back(anim::Point{r1.x, 0, r1.z} + anim::tourner(q, w.p[size_t(g ? anim::PIED_D : anim::PIED_G)])); appui[g].push_back(src.p[orteil[g]]); } }
    // Appuis d'après l'orteil de la source, le dernier à quitter le sol ; glissement mesuré à la cheville du personnage de TYRANNY, au milieu de l'appui (le talon se lève à la fin).
    const auto F = anim::detecterAppuis(appui[0], appui[1], m.e.fps, D); json jf = json::array(); float glisse = 0;
    for (const auto& a : F) { jf.push_back({a.debut, a.fin, a.pied}); const int d = (a.fin - a.debut) / 4; const auto &x = pied[a.pied][size_t(a.debut + d)], &y = pied[a.pied][size_t(a.fin - d)]; glisse = std::max(glisse, std::hypot(y.x - x.x, y.z - x.z)); }
    const float duree = float(std::max(1, n - 1)) / m.e.fps, raccord = [&] { float x = 0; for (size_t i = 0; i < 45; ++i) x = std::max(x, std::fabs(float(P[i] - P[P.size() - 45 + i]))); return x; }();
    json j = {{"nom", v.nom}, {"famille", v.famille}, {"source", "WD2"}, {"couche", v.couche}, {"masque", v.masque}, {"images", n}, {"fps", m.e.fps}, {"boucle", v.boucle}, {"miroir", false},
      {"root_motion", {{"dx", r1.x}, {"dz", r1.z}, {"lacet", lt}, {"vitesse", std::hypot(r1.x, r1.z) / duree}}}};
    if (v.boucle) j["periode"] = n - 1;                                        // la dernière image répète la première
    j["sortie"] = {{"image", n - 1}, {"origine", "ABSENT"}}; j["foot_lock"] = {{"origine", "MESURE"}, {"fenetres", jf}};
    j["provenance"] = {{"chemin", v.chemin}}; if (v.obstacle) { const anim::Point o = anim::tourner(c0, anim::Point{0, 0, 0} - r0); j["obstacle"] = {{"x", mm(o.x)}, {"z", mm(o.z)}, {"longueur_cm", v.obstacle}, {"hauteur", mm(haut)}}; }
    j["depart"] = {{"x", mm(r0.x)}, {"z", mm(r0.z)}, {"lacet", mm(l0)}};    // place dans la scène d'origine : deux clips joués ensemble (attaquant et victime) la partagent
    j["root"] = root;
    std::printf("%-58s %3d images, %.2f / %.2f m, %4.0f°, %zu appuis, glissement %.0f mm, IK manquée de %.0f mm%s\n", v.nom.c_str(), n, r1.x, r1.z, lt * 57.29578f, F.size(), glisse * 1000, manque * 1000, v.boucle ? (", raccord " + std::to_string(int(raccord)) + " mm").c_str() : "");
    sortie["clips"].push_back(std::move(j)); poses.emplace_back(v.nom, std::move(P)); rotations.emplace_back(v.nom, std::move(W)); }
  anim::Banque relu; const std::string s = sortie.dump(1); if (!anim::chargerUnifie(relu, s, e)) return echec("sortie refusée par wr_anim : " + e);
  std::ofstream f(pos[3], std::ios::binary); f << s; f.close(); if (!f) return echec(pos[3] + " : écriture impossible");
  if (!outils::ecrire(poses, "PGOS", 15, 45, pos[4])) return echec(pos[4] + " : écriture impossible");
  if (!outils::ecrire(rotations, "PGAN", 20, 83, pos[5])) return echec(pos[5] + " : écriture impossible");
  std::printf("%zu clips\n", poses.size());
}

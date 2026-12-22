// Extrait des mouvements de MGS2 Substance (PC) et les écrit au schéma wr_anim.clips/1, posés sur le squelette à 15 points.
//   wr_mgs2_clips <MGS2.mdf> <choix.json> <sortie.json> <poses.bin> [--declares wr_declares.json] [--squelette squelette.glb anim.bin]
// choix.json (data/wr_mgs2_choix.json) : quel mouvement de quelle archive devient quel clip. poses.bin : même disposition que os_clips.bin
// (« PGOS » v2, int16 mm, avec --squelette : positions recalculées depuis les rotations d'anim.bin, « PGAN » v2 comme anim_clips.bin, bassin sur place) ; la trajectoire de la racine [x, z, lacet] par image est dans « root », comme clips_jeu.json.
#include <wr/wr_mgs2.hpp>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>

using namespace wr;
using json = nlohmann::ordered_json;
static bool lire(const std::string& p, std::string& s) { std::ifstream f(p, std::ios::binary); if (!f) return false; std::stringstream t; t << f.rdbuf(); s = t.str(); return true; }
static int echec(const std::string& e) { std::fprintf(stderr, "%s\n", e.c_str()); return 1; }
static std::string txt(const json& j, const char* k) { const auto i = j.find(k); return i != j.end() && i->is_string() ? i->get<std::string>() : std::string(); }

int main(int argc, char** argv) {
  std::vector<std::string> pos; std::string cheminD, cheminS, cheminA;
  for (int i = 1; i < argc; ++i) { const std::string a = argv[i]; if (a == "--declares" && i + 1 < argc) cheminD = argv[++i]; else if (a == "--squelette" && i + 2 < argc) { cheminS = argv[++i]; cheminA = argv[++i]; } else pos.push_back(a); }
  if (pos.size() != 4) { std::fprintf(stderr, "wr_mgs2_clips <MGS2.mdf> <choix.json> <sortie.json> <poses.bin> [--declares wr_declares.json] [--squelette squelette.glb anim.bin]\n"); return 2; }
  std::string t, e; anim::Declares D;
  if (!cheminD.empty() && (!lire(cheminD, t) || !anim::chargerDeclares(D, t, e))) return echec(cheminD + " : " + e);
  anim::Armature arm; if (!cheminS.empty()) { if (!lire(cheminS, t)) return echec(cheminS + " illisible"); if (!anim::lireArmature(arm, std::span(reinterpret_cast<const uint8_t*>(t.data()), t.size()), e)) return echec(e); }
  if (!lire(pos[1], t)) return echec(pos[1] + " illisible");
  const json J = json::parse(t, nullptr, false); if (!J.is_object() || !J.contains("clips") || !J["clips"].is_array()) return echec(pos[1] + " : « clips » attendu");
  if (J.contains("appui_vitesse")) { if (!J["appui_vitesse"].is_number()) return echec("appui_vitesse : nombre attendu"); D.appuiVitesse = J["appui_vitesse"].get<float>(); }
  std::ifstream disque(pos[0], std::ios::binary); if (!disque) return echec(pos[0] + " illisible");
  const mgs2::Lecteur L = [&](uint64_t p, void* d, size_t n) { disque.clear(); disque.seekg(std::streamoff(p)); disque.read(static_cast<char*>(d), std::streamsize(n)); return size_t(disque.gcount()) == n; };
  std::vector<uint8_t> dar; if (!mgs2::lireFichierDisque(L, txt(J, "dar"), dar, e)) return echec(e);
  mgs2::Octets kmy, mar; if (!mgs2::trouverDar(dar, txt(J, "squelette"), kmy, e) || !mgs2::trouverDar(dar, txt(J, "mouvements"), mar, e)) return echec(e);
  mgs2::Squelette S; std::vector<mgs2::Mouvement> M; if (!mgs2::lireSquelette(kmy, S, e) || !mgs2::lireMar(mar, M, e)) return echec(e);

  constexpr float FPS = 30; constexpr int PAS = int(mgs2::FPS / FPS);      // 30 i/s comme PES : une image source sur deux, sans rééchantillonnage
  json sortie = {{"format", "wr_anim.clips/1"}, {"clips", json::array()}};
  struct Entree { char nom[64]; uint32_t images, position; }; static_assert(sizeof(Entree) == 72);
  std::vector<std::pair<std::string, std::vector<int16_t>>> poses, rotations;
  for (const json& c : J["clips"]) {
    const std::string nom = txt(c, "nom"); if (!c.contains("mouvement") || !c["mouvement"].is_number_integer() || nom.empty() || nom.size() > 63) return echec("choix : « nom » et « mouvement » attendus");
    const int im = c["mouvement"].get<int>(); if (im < 0 || size_t(im) >= M.size()) return echec(nom + " : mouvement hors de l'archive");
    const mgs2::Mouvement& m = M[size_t(im)]; const bool joint = c.value("mains_jointes", false), boucle = c.value("boucle", m.boucle);
    if (boucle && m.images % PAS) return echec(nom + " : boucle à nombre impair d'images");
    const int n = (m.images + PAS - 1) / PAS; json root = json::array(); std::vector<int16_t> P, W; std::vector<anim::Point> pied[2]; mgs2::Point r0, r1; float bas = 9, manque[3] = {};
    for (int f = 0; f < n; ++f) { const mgs2::Pose src = mgs2::evaluer(S, m, float(1 + f * PAS)); mgs2::PoseCible p = mgs2::recaler(S, src, {}, joint);
      if (!cheminS.empty()) { const anim::PoseOs o = mgs2::versRotations(arm, S, src, p, joint); const anim::Monde w = anim::deployer(arm, o); for (size_t k = 0; k < 15; ++k) p.os[k] = w.p[size_t(anim::POINT_OS[k])];
        for (const auto& q : o.q) for (float v : {q.x, q.y, q.z, q.w}) W.push_back(int16_t(std::lround(v * 32767))); for (float v : {o.bassin.x, o.bassin.y, o.bassin.z}) W.push_back(int16_t(std::lround(v * 1000))); } for (int g = 0; g < 3; ++g) manque[g] = std::max(manque[g], p.manque[size_t(g)]); if (f == 0) r0 = p.racine; r1 = p.racine;
      for (const auto& q : p.os) for (float v : {q.x, q.y, q.z}) P.push_back(int16_t(std::lround(v * 1000)));
      for (int g = 0; g < 2; ++g) { const auto& q = p.os[g ? 8 : 5]; pied[g].push_back({q.x + p.racine.x, q.y, q.z + p.racine.z}); bas = std::min(bas, q.y); }
      const auto mm = [](float v) { return std::round(double(v) * 1000) / 1000; }; for (double v : {mm(p.racine.x - r0.x), mm(p.racine.z - r0.z), 0.0}) root.push_back(v); }
    const auto A = anim::detecterAppuis(pied[0], pied[1], FPS, D); json F = json::array(); float glisse = 0;
    for (const auto& a : A) { F.push_back({a.debut, a.fin, a.pied}); const auto &u = pied[a.pied][size_t(a.debut)], &v = pied[a.pied][size_t(a.fin)]; glisse = std::max(glisse, std::hypot(v.x - u.x, v.z - u.z)); }
    const float dx = r1.x - r0.x, dz = r1.z - r0.z, duree = float(std::max(1, n - 1)) / FPS;
    json j = {{"nom", nom}, {"famille", txt(c, "famille")}, {"source", "MGS2"}, {"couche", "tactique"}, {"masque", c.value("masque", json::array())}, {"images", n}, {"fps", FPS}, {"boucle", boucle}, {"miroir", false},
      {"root_motion", {{"dx", dx}, {"dz", dz}, {"lacet", 0}, {"vitesse", std::hypot(dx, dz) / duree}}}};
    if (c.contains("cancel_window")) j["cancel_window"] = c["cancel_window"];
    j["sortie"] = c.value("sortie", json{{"image", n - 1}, {"origine", "ABSENT"}});
    j["foot_lock"] = {{"origine", "MESURE"}, {"fenetres", F}}; j["provenance"] = {{"archive", txt(J, "dar") + ":" + txt(J, "mouvements")}, {"mouvement", im}, {"images_60", m.images}}; j["root"] = root;
    std::printf("%-22s mouvement %3d : %3d images, %s, déplacement %.3f / %.3f m, %zu appuis (glissement max %.0f mm), cheville la plus basse %.0f mm, but d'IK manqué de %.0f / %.0f mm (pieds), %.0f mm (main)\n", nom.c_str(), im, n, boucle ? "boucle" : "un coup", dx, dz, A.size(), glisse * 1000, bas * 1000, manque[0] * 1000, manque[1] * 1000, manque[2] * 1000);
    sortie["clips"].push_back(std::move(j)); poses.emplace_back(nom, std::move(P)); rotations.emplace_back(nom, std::move(W)); }
  anim::Banque relu; const std::string s = sortie.dump(1); if (!anim::chargerUnifie(relu, s, e)) return echec("sortie refusée par wr_anim : " + e);
  std::ofstream f(pos[2], std::ios::binary); f << s; f.close(); if (!f) return echec(pos[2] + " : écriture impossible");
  const auto ecrire = [](auto v, const char* magie, uint32_t nb, size_t mots, const std::string& chemin) {
    std::sort(v.begin(), v.end());                                         // OsView cherche par dichotomie
    std::ofstream g(chemin, std::ios::binary); const uint32_t h[4] = {2, uint32_t(v.size()), nb, 1000}; g.write(magie, 4); g.write(reinterpret_cast<const char*>(h), sizeof h); uint32_t at = 0;
    for (const auto& [n, P] : v) { Entree x{}; std::memcpy(x.nom, n.data(), n.size()); x.images = uint32_t(P.size() / mots); x.position = at; at += uint32_t(P.size()); g.write(reinterpret_cast<const char*>(&x), sizeof x); }
    for (const auto& [n, P] : v) g.write(reinterpret_cast<const char*>(P.data()), std::streamsize(P.size() * 2));
    g.close(); return bool(g); };
  if (!ecrire(poses, "PGOS", 15, 45, pos[3])) return echec(pos[3] + " : écriture impossible");
  if (!cheminS.empty() && !ecrire(rotations, "PGAN", 20, 83, cheminA)) return echec(cheminA + " : écriture impossible");
}

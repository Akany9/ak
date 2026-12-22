// Archives de Watch Dogs 2.
//   wr_wd2_extrait <x.fat>                          résumé et taille attendue du .dat
//   wr_wd2_extrait <x.fat> <x.dat> --verifier       décompresse tout en mémoire, compte les échecs
//   wr_wd2_extrait <x.fat> <x.dat> <chemin> <sortie>   un fichier, par son chemin dans le jeu
//   wr_wd2_extrait --catalogue <noms.txt> <sortie.json> <x.fat> <x.dat | -> …   franchissements reconnus à leur nom ; « - » : .dat absent, donc sans durée
#include <wr/wr_wd2.hpp>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <set>

using namespace wr::wd2;
static bool lire(std::ifstream& d, const Entree& e, std::vector<uint8_t>& o, bool& echec) {
  std::vector<uint8_t> b(e.stocke); d.clear(); d.seekg(std::streamoff(e.position)); d.read(reinterpret_cast<char*>(b.data()), std::streamsize(b.size())); if (size_t(d.gcount()) != b.size()) return false;
  if (e.compresse) echec = !decompresser(b, e.taille, o); else { o = std::move(b); echec = false; } return true;
}
static int catalogue(int argc, char** argv) {
  if (argc < 6 || argc % 2) { std::fprintf(stderr, "wr_wd2_extrait --catalogue <noms.txt> <sortie.json> <x.fat> <x.dat | -> …\n"); return 2; }
  std::ifstream f(argv[2]); if (!f) { std::fprintf(stderr, "%s illisible\n", argv[2]); return 1; }
  std::vector<std::pair<std::string, NomFranchissement>> N; std::set<std::string> vus; std::string l, err;
  while (std::getline(f, l)) { if (!l.empty() && l.back() == '\r') l.pop_back(); const size_t p = l.find("animations"); if (p != std::string::npos) l.erase(0, p); NomFranchissement n; if (lireNomFranchissement(l, n) && vus.insert(n.nom).second) N.emplace_back(l, n); }
  std::sort(N.begin(), N.end(), [](const auto& a, const auto& b) { return a.second.nom < b.second.nom; });
  struct Archive { std::string nom; std::vector<Entree> e; std::ifstream d; bool dat; }; std::vector<Archive> A;
  for (int i = 4; i + 1 < argc; i += 2) { std::ifstream g(argv[i], std::ios::binary); const std::vector<uint8_t> b((std::istreambuf_iterator<char>(g)), {}); Archive a; a.nom = argv[i]; a.nom = a.nom.substr(a.nom.find_last_of('/') + 1); a.dat = std::string(argv[i + 1]) != "-";
    if (!lireFat(b, a.e, err)) { std::fprintf(stderr, "%s : %s\n", argv[i], err.c_str()); return 1; }
    if (a.dat) { a.d.open(argv[i + 1], std::ios::binary); if (!a.d) { std::fprintf(stderr, "%s illisible\n", argv[i + 1]); return 1; } } A.push_back(std::move(a)); }
  const auto allure = [](const std::string& a) { return a == "sprint" ? 4 : a == "jog" ? 3 : 0; };   // DÉCLARÉ
  nlohmann::ordered_json J = {{"format", "wr_wd2.catalogue/1"}, {"franchissements", nlohmann::ordered_json::array()}}; size_t dates = 0;
  for (const auto& [chemin, n] : N) for (Archive& a : A) { const Entree* e = trouver(a.e, hacher(chemin)); if (!e) continue;
    nlohmann::ordered_json j = {{"nom", n.nom}, {"clip", nomClip(chemin)}, {"allure_entree", allure(n.entree)}, {"allure_sortie", allure(n.sortie)}, {"obstacle_cm", n.obstacleCm}, {"descente_cm", n.descenteCm}, {"variante", n.variante}, {"posture", n.posture}, {"arme", n.arme}, {"archive", a.nom}};
    std::vector<uint8_t> o; bool echec = false; EnteteMab m;
    if (a.dat && lire(a.d, *e, o, echec) && !echec && lireEnteteMab(o, m, err)) { j["images"] = m.images; j["fps"] = m.fps; ++dates; }
    J["franchissements"].push_back(std::move(j)); break; }
  std::ofstream s(argv[3]); s << J.dump(1); s.close(); if (!s) { std::fprintf(stderr, "%s : écriture impossible\n", argv[3]); return 1; }
  std::printf("%zu franchissements, dont %zu avec durée\n", J["franchissements"].size(), dates); return 0;
}
int main(int argc, char** argv) {
  if (argc > 1 && std::string(argv[1]) == "--catalogue") return catalogue(argc, argv);
  const std::string mode = argc > 3 ? argv[3] : ""; if (argc != 2 && !(argc == 4 && mode == "--verifier") && argc != 5) { std::fprintf(stderr, "wr_wd2_extrait <x.fat> [<x.dat> --verifier | <x.dat> <chemin> <sortie>]\n"); return 2; }
  std::ifstream f(argv[1], std::ios::binary); const std::vector<uint8_t> b((std::istreambuf_iterator<char>(f)), {}); std::vector<Entree> E; std::string err;
  if (!lireFat(b, E, err)) { std::fprintf(stderr, "%s : %s\n", argv[1], err.c_str()); return 1; }
  uint64_t fin = 0; size_t comp = 0; for (const Entree& e : E) { fin = std::max(fin, e.position + e.stocke); comp += e.compresse; }
  if (argc < 5) std::printf("%zu entrées, %zu compressées, .dat de %llu octets au moins\n", E.size(), comp, static_cast<unsigned long long>(fin));
  if (argc == 2) return 0;
  std::ifstream d(argv[2], std::ios::binary); std::vector<uint8_t> o; bool echec = false;
  if (argc == 4) { size_t ko = 0; for (const Entree& e : E) { if (!lire(d, e, o, echec)) { std::fprintf(stderr, "%s : trop court\n", argv[2]); return 1; } ko += echec; } std::printf("%zu décompressions refusées sur %zu\n", ko, comp); return 0; }
  const Entree* e = trouver(E, hacher(mode)); if (!e) { std::fprintf(stderr, "%s : absent de l'archive\n", mode.c_str()); return 1; }
  if (!lire(d, *e, o, echec) || echec) { std::fprintf(stderr, "%s : %s\n", mode.c_str(), echec ? "décompression refusée" : ".dat absent ou trop court"); return 1; }
  std::ofstream g(argv[4], std::ios::binary); g.write(reinterpret_cast<const char*>(o.data()), std::streamsize(o.size())); g.close(); if (!g) { std::fprintf(stderr, "%s : écriture impossible\n", argv[4]); return 1; }
  std::printf("%zu octets\n", o.size());
}

// Archives de Watch Dogs 2.
//   wr_wd2_extrait <x.fat>                          résumé et taille attendue du .dat
//   wr_wd2_extrait <x.fat> <x.dat> --verifier       décompresse tout en mémoire, compte les échecs
//   wr_wd2_extrait <x.fat> <x.dat> <chemin> <sortie>   un fichier, par son chemin dans le jeu
#include <wr/wr_wd2.hpp>

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <iterator>

using namespace wr::wd2;
static bool lire(std::ifstream& d, const Entree& e, std::vector<uint8_t>& o, bool& echec) {
  std::vector<uint8_t> b(e.stocke); d.clear(); d.seekg(std::streamoff(e.position)); d.read(reinterpret_cast<char*>(b.data()), std::streamsize(b.size())); if (size_t(d.gcount()) != b.size()) return false;
  if (e.compresse) echec = !decompresser(b, e.taille, o); else { o = std::move(b); echec = false; } return true;
}
int main(int argc, char** argv) {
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

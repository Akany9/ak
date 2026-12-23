// Extrait de Ghost Recon Advanced Warfighter 2 les gestes de wr/weapon_handling.hpp : recharger, sortir et ranger une arme.
//   wr_graw_clips <sortie.bin> <quick.bundle | dossier où data/anims/… est déjà extrait>
#include <wr/weapon_handling.hpp>
#include <wr/wr_graw.hpp>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>

using namespace wr;
static int echec(const std::string& e) { std::fprintf(stderr, "%s\n", e.c_str()); return 1; }
int main(int argc, char** argv) {
  if (argc != 3) { std::fputs("wr_graw_clips <sortie.bin> <quick.bundle | dossier>\n", stderr); return 2; }
  const std::filesystem::path src = argv[2]; const bool dossier = std::filesystem::is_directory(src); std::ifstream f; std::vector<graw::Entree> I; std::string e; std::vector<uint8_t> b;
  const auto prendre = [&](uint64_t p, uint64_t n) { b.resize(size_t(n)); f.clear(); f.seekg(std::streamoff(p)); f.read(reinterpret_cast<char*>(b.data()), std::streamsize(n)); b.resize(size_t(f.gcount())); return b.size() == n; };
  if (!dossier) { f.open(src, std::ios::binary); if (!f) return echec(src.string() + " illisible"); prendre(0, 16); const uint64_t t = graw::tailleIndex(b); if (!t) return echec("ce n'est pas un .bundle de GRAW 2"); prendre(0, t); if (!graw::lireIndex(b, I, e)) return echec(e); }
  std::vector<graw::Maniement> L;
  for (size_t fa = 0; fa < handling::NB_FAMILIES; ++fa) for (size_t a = 0; a < handling::NB_ACTS; ++a) { const handling::Clip& c = handling::CLIPS[fa][a]; if (c.name.empty()) continue; const std::string ch = "data/anims/ghost/upper_body/" + std::string(c.path) + ".diesel";
    if (dossier) { std::ifstream g(src / ch, std::ios::binary); if (!g) return echec(ch + " absent"); b.assign(std::istreambuf_iterator<char>(g), {}); }
    else { const graw::Entree* q = nullptr; for (const auto& x : I) if (x.chemin == ch) q = &x; if (!q || !prendre(q->position, q->taille)) return echec(ch + " absent de l'archive"); }
    graw::Scene s; graw::Maniement m; m.nom = c.name; if (!graw::lireDiesel(b, s, e) || !graw::extraire(s, handling::Act(a) == handling::Act::Draw, m, e)) return echec(ch + " : " + e);
    if (int(m.images.size()) != c.t.frames) return echec(ch + " : " + std::to_string(m.images.size()) + " images, " + std::to_string(c.t.frames) + " attendues");
    float bas = 1, ailleurs = 0; for (const auto& i : m.images) { bas = std::min(bas, i.mainG.y); ailleurs += anim::norme(i.prise - m.poignet) > 0.05f; } std::printf("%-26s %3zu images, %.1f s, main gauche jusqu'à %.0f cm sous l'arme, main droite ailleurs qu'à la poignée : %.0f images\n", m.nom.c_str(), m.images.size(), double(m.images.size() - 1) / 30, double(-bas * 100), double(ailleurs)); L.push_back(std::move(m)); }
  const auto o = graw::ecrire(L); std::ofstream g(argv[1], std::ios::binary); g.write(reinterpret_cast<const char*>(o.data()), std::streamsize(o.size())); g.close(); if (!g) return echec(std::string(argv[1]) + " : écriture impossible"); std::printf("%zu gestes\n", L.size());
}

// Convertit clips_jeu.json (gameplay_cpp) au schéma unifié et mesure la détection des appuis contre PivotInfo.
//   wr_anim_unifier <clips_jeu.json> <sortie.json> [--tout] [--appuis dossier] [--declares wr_declares.json] [--moitie 0|1] [--ajouter clips.json]…
#include <wr/wr_anim.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <sstream>

using namespace wr::anim;
static bool lire(const std::string& p, std::string& s) { std::ifstream f(p, std::ios::binary); if (!f) return false; std::stringstream t; t << f.rdbuf(); s = t.str(); return true; }

// Détection des appuis contre PivotInfo / PivothitInfo, sur les CSV de appuis_pivotinfo (export_appuis.cpp) : pieds.csv donne les
// chevilles dans le repère fixe du clip, pivots.csv les fenêtres du jeu. Mêmes critères que comparer_appuis.cpp.
// moitie : 0 ou 1, un clip sur deux (régler sur l'une, vérifier sur l'autre) ; −1 : tous.
static std::vector<std::string> champs(const std::string& l) { std::vector<std::string> v; std::string x; std::stringstream q(l); while (std::getline(q, x, ',')) v.push_back(x); return v; }
static bool mesurer(const std::string& dossier, const Declares& d, int moitie) {
  struct Ref { std::vector<Point> p[2]; std::vector<Appui> fen; }; std::map<std::string, Ref> R; std::string l;
  std::ifstream fp(dossier + "/pieds.csv"), fv(dossier + "/pivots.csv"); if (!fp || !fv) return false;
  std::getline(fp, l); while (std::getline(fp, l)) { const auto v = champs(l); if (v.size() < 8) return false; const auto n = [&](size_t i) { return std::strtof(v[i].c_str(), nullptr); }; Ref& r = R[v[0]]; r.p[0].push_back({n(2), n(3), n(4)}); r.p[1].push_back({n(5), n(6), n(7)}); }
  std::getline(fv, l); while (std::getline(fv, l)) { const auto v = champs(l); if (v.size() < 5) return false; if (const auto it = R.find(v[0]); it != R.end()) it->second.fen.push_back({std::atoi(v[2].c_str()), std::atoi(v[3].c_str()), std::atoi(v[4].c_str())}); }
  long images = 0, vues = 0, seul = 0, oppose = 0, fen = 0, trouvees = 0; int rang = 0; double derive = 0, duree = 0;
  for (const auto& [nom, r] : R) {
    if (r.fen.empty() || (moitie >= 0 && rang++ % 2 != moitie)) continue;
    Clip m; m.appuis = detecterAppuis(r.p[0], r.p[1], 30, d);
    for (const Appui& a : r.fen) { int v = 0; const int fin = std::min(a.fin, int(r.p[0].size()) - 1); if (fin < a.debut) continue; ++fen;
      for (int i = a.debut; i <= fin; ++i) { const bool b = m.ancre(a.pied, float(i)), o = m.ancre(1 - a.pied, float(i)); ++images; v += b; seul += b && !o; oppose += o && !b; } vues += v; trouvees += 2 * v >= fin - a.debut + 1; }
    for (const Appui& a : m.appuis) { const Point &x = r.p[a.pied][size_t(a.debut)], &y = r.p[a.pied][size_t(a.fin)]; derive += std::hypot(y.x - x.x, y.z - x.z); duree += double(a.fin - a.debut) / 30; } }
  if (!images) return false; const double k = 100.0 / double(images);
  std::printf("appuis contre PivotInfo : images détectées %.1f %% ; bon pied seul %.1f %% ; pied opposé seul %.1f %% ; fenêtres trouvées %ld / %ld ; dérive %.3f m/s\n", double(vues) * k, double(seul) * k, double(oppose) * k, trouvees, fen, duree > 0 ? derive / duree : 0);
  return true;
}

int main(int argc, char** argv) {
  std::vector<std::string> pos, plus; std::string dossierAppuis, cheminD; bool tout = false; int moitie = -1;
  for (int i = 1; i < argc; ++i) { const std::string a = argv[i]; if (a == "--tout") tout = true; else if (a == "--appuis" && i + 1 < argc) dossierAppuis = argv[++i]; else if (a == "--declares" && i + 1 < argc) cheminD = argv[++i]; else if (a == "--moitie" && i + 1 < argc) moitie = std::atoi(argv[++i]); else if (a == "--ajouter" && i + 1 < argc) plus.push_back(argv[++i]); else pos.push_back(a); }
  if (pos.size() != 2) { std::fprintf(stderr, "wr_anim_unifier <clips_jeu.json> <sortie.json> [--tout] [--appuis dossier] [--declares wr_declares.json] [--moitie 0|1] [--ajouter clips.json]…\n"); return 2; }
  std::string t, e; Banque B; if (!lire(pos[0], t)) { std::fprintf(stderr, "%s illisible\n", pos[0].c_str()); return 1; }
  if (!chargerPES(B, t, tout, e)) { std::fprintf(stderr, "%s\n", e.c_str()); return 1; }
  Declares D; if (!cheminD.empty()) { std::string s; if (!lire(cheminD, s) || !chargerDeclares(D, s, e)) { std::fprintf(stderr, "%s : %s\n", cheminD.c_str(), e.c_str()); return 1; } }
  if (!dossierAppuis.empty() && !mesurer(dossierAppuis, D, moitie)) { std::fprintf(stderr, "%s : pieds.csv ou pivots.csv illisible\n", dossierAppuis.c_str()); return 1; }
  for (const std::string& p : plus) { std::string s; if (!lire(p, s)) { std::fprintf(stderr, "%s illisible\n", p.c_str()); return 1; } if (!chargerUnifie(B, s, e)) { std::fprintf(stderr, "%s : %s\n", p.c_str(), e.c_str()); return 1; } }
  long boucles = 0, ancres = 0, cellules = 0, parSource[3] = {}; for (const Clip& c : B.clips) { boucles += c.boucle; ancres += !c.appuis.empty(); ++parSource[size_t(c.source)]; } for (const auto& [n, l] : B.table) for (int x : l) cellules += x >= 0;
  const std::string s = ecrireUnifie(B); Banque relu; if (!chargerUnifie(relu, s, e) || ecrireUnifie(relu) != s) { std::fprintf(stderr, "relecture différente : %s\n", e.c_str()); return 1; }
  std::ofstream f(pos[1], std::ios::binary); f << s; f.close(); if (!f) { std::fprintf(stderr, "%s : écriture impossible\n", pos[1].c_str()); return 1; }
  std::printf("%zu clips (PES %ld, MGS2 %ld, WD2 %ld), %ld boucles, %ld avec appuis ; %zu lignes de table, %ld cellules ; %zu octets\n", B.clips.size(), parSource[0], parSource[1], parSource[2], boucles, ancres, B.table.size(), cellules, s.size());
}

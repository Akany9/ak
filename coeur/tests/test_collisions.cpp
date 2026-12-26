// Collisions entre hommes : ils se croisent, s'écartent, s'entassent sans se traverser ni entrer dans un mur ; et l'attaquant qui court au contact : g1_tests_collisions <dossier data>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <wr/getup.hpp>
#include <wr/melee.hpp>
#include "g1/ia_escouade.hpp"
#include "g1/monde.hpp"

using namespace g1;
static int echecs = 0, total = 0;
#define VERIFIER(c, ...) do { ++total; if (!(c)) { ++echecs; std::printf("ÉCHEC  "); } else std::printf("ok     "); std::printf(__VA_ARGS__); std::printf("\n"); } while (0)
static std::string lire(const std::string& p) { std::ifstream f(p, std::ios::binary); std::stringstream s; s << f.rdbuf(); return s.str(); }
constexpr double DT = 0.05;
static void poser(Monde& m, Unite& u, double x, double z) { u.x = x; u.z = z; u.y = m.hauteur(x, z); u.vx = u.vz = 0; u.macro = false; u.humain = false; u.adosse = u.muret = false; u.pose = 0; u.main = {}; u.cac = {}; }
static double ecart(const Unite& a, const Unite& b) { return dhypot(a.x - b.x, a.z - b.z); }

int main(int argc, char** argv) {
  const std::string D = argc > 1 ? argv[1] : "data"; std::string err; Donnees d; const auto l = [&](const char* n) { return lire(D + "/" + n); };
  if (!chargerDonnees(d, l("materiaux.json").c_str(), l("armes.json").c_str(), l("scenarios/terrain_gris.json").c_str(), l("reglages.json").c_str(), err, l("vehicules_1987.json").c_str(), nullptr, nullptr, l("conteneurs_1987.json").c_str())) { std::printf("%s\n", err.c_str()); return 1; }
  auto& s = d.scenario; s.quartiers.clear(); s.vehicules.clear(); s.routes.clear(); s.structures.clear(); s.trafic = s.stationnes = 0; { StructureCfg c; c.role = Role::Residentiel; c.faction = -1; c.x = 0; c.z = 0; c.l = 16; c.h = 6; c.p = 10; s.structures.push_back(c); }
  Monde m(d); const size_t N = 10; while (m.unites.size() < N) { Unite u = m.unites[0]; u.id = int(m.unites.size()); m.unites.push_back(u); }
  const auto ranger = [&] { for (size_t i = 0; i < m.unites.size(); ++i) poser(m, m.unites[i], 60 + double(i) * 3, 80); };
  Unite &a = m.unites[0], &b = m.unites[1]; const double Z = 40;
  for (const double v : {1.4, 5.0}) for (const double cote : {0.0, 0.2}) {   // de face, pile dans l'axe ou un peu décalés : chacun passe et arrive
    ranger(); poser(m, a, -8, Z); poser(m, b, 8, Z + cote); double pres = 9, pas = 0; int t = 0; for (; t < 400 && (a.x < 7 || b.x > -7); ++t) { const double x = a.x, z = a.z; deplacer(m, a, float(v), 0, DT); deplacer(m, b, float(-v), 0, DT); m.separer(DT); pres = std::min(pres, ecart(a, b)); pas = std::max(pas, dhypot(a.x - x, a.z - z)); }
    VERIFIER(pres > 0.38 && a.x >= 7 && b.x <= -7 && t * DT < 14 / v + 3 && pas < v * DT + 0.2, "deux hommes de face à %.1f m/s, décalés de %.1f m : ils se croisent à %.2f m, en %.1f s, %.2f m au plus par pas", v, cote, pres, t * DT, pas); }
  { ranger(); poser(m, a, 0, Z); poser(m, b, 0, Z); int t = 0; for (; t < 60 && ecart(a, b) < 0.49; ++t) m.separer(DT); VERIFIER(ecart(a, b) >= 0.49 && t > 1 && t < 20, "deux hommes au même endroit : séparés à %.2f m en %.2f s, sans saut", ecart(a, b), t * DT); }
  { ranger(); const Unite garde = a; poser(m, a, 0, Z); a.lacet = 0.6f; a.vx = 3; a.couche = true; double pas = 0, derive = 0; int t = 0, freine = 0; for (; t < 80 && a.pose < 1; ++t) { const double x = a.x, z = a.z; m.tickPose(a, DT); const double px = a.x, pz = a.z; deplacer(m, a, 5, 0, DT); if (a.pose <= 0) { ++freine; continue; } if (a.pose < 1) derive += dhypot(a.x - px, a.z - pz); pas = std::max(pas, dhypot(px - x, pz - z)); }   // il court, on lui dit de se coucher, puis de se lever, sans lâcher la commande de courir
    const double x1 = a.x, z1 = a.z; const int bas = t; a.couche = false; for (t = 0; t < 80 && a.pose > 0; ++t) { m.tickPose(a, DT); const double px = a.x, pz = a.z; if (a.pose > 0) { deplacer(m, a, 5, 0, DT); derive += dhypot(a.x - px, a.z - pz); } }
    const double d = dhypot(a.x - x1, a.z - z1), avance = (x1 - a.x) * dsin(0.6) + (z1 - a.z) * dcos(0.6); VERIFIER(freine > 0 && derive < 1e-9 && pas < 0.09 && std::fabs(d - double(wr::getup::PRONE_M)) < 0.01 && std::fabs(avance - d) < 0.01, "il se couche en %.2f s après avoir freiné, se relève en %.2f s : aucun pas pendant ce temps (%.3f m), sa place avance de %.2f m et revient", (bas - freine) * DT, t * DT, derive, d); a = garde; }
  { ranger(); poser(m, a, -5, Z); poser(m, b, 0, Z); b.adosse = true; const double x = b.x, z = b.z; double pres = 9; for (int t = 0; t < 200; ++t) { deplacer(m, a, 1.4f, 0, DT); m.separer(DT); pres = std::min(pres, ecart(a, b)); } VERIFIER(b.x == x && b.z == z && pres > 0.38 && a.x > 3, "un homme à couvert ne bouge pas, l'autre le contourne à %.2f m et continue (%.1f m plus loin)", pres, a.x); }
  { ranger(); for (size_t i = 0; i < N; ++i) poser(m, m.unites[i], -6 + double(i % 5) * 3, -12 - double(i / 5) * 3); bool dedans = false; double pres = 9; const Structure& q = m.structures[0]; for (int t = 0; t < 400; ++t) { for (size_t i = 0; i < N; ++i) { Unite& u = m.unites[i]; const double dx = 0 - u.x, dz = -5 - u.z, n = std::max(0.1, dhypot(dx, dz)); deplacer(m, u, float(dx / n * 3), float(dz / n * 3), DT); } m.separer(DT);
      for (size_t i = 0; i < N; ++i) { const Unite& u = m.unites[i]; dedans |= std::fabs(u.x - q.c.x) < q.c.l * 0.5 && std::fabs(u.z - q.c.z) < q.c.p * 0.5 && q.interieur < 0; if (t > 200) for (size_t j = i + 1; j < N; ++j) pres = std::min(pres, ecart(u, m.unites[j])); } }
    VERIFIER(!dedans && pres > 0.30, "dix hommes pressés contre un mur : à %.2f m au plus près, aucun dedans", pres); }
  { ranger(); const auto& T = wr::melee::TIMINGS[1]; bool ok = true; double tout = 0, bouge = 0, pas = 0; for (const double loin : {1.2, 1.6, 2.2}) { poser(m, a, 0, Z); poser(m, b, 0, Z + loin); a.lacet = 0; b.lacet = 3.14159f; b.pv = a.pv = 100; if (!m.demarrerCac(a, b, 1)) { ok = false; break; } const double z0 = b.z; int t = 0; while (a.cac.t < 0 && ++t < 60) { const double z = a.z; m.avancerCac(a, DT); m.avancerCac(b, DT); pas = std::max(pas, a.z - z); bouge = std::max(bouge, std::fabs(b.z - z0)); }
      ok &= a.cac.geste == 1 && a.cac.libre && !b.cac.geste && m.menaceCac(b) == a.id; tout = std::max(tout, t * DT); a.cac = b.cac = {}; }
    (void)T; VERIFIER(ok && bouge < 0.02 && pas < 0.32 && tout < 0.6, "attaquant parti de 1,2 à 2,2 m : il court au contact en %.2f s au plus, %.2f m par pas, l'autre reste libre et ne glisse pas (%.2f m)", tout, pas, bouge); }
  for (const int sens : {0, 1}) for (const double v : {1.4, 5.0}) {   // un mort en travers ou en long de son chemin, puis dans un passage étroit : il passe toujours, à côté ou par-dessus
    ranger(); poser(m, a, -6, Z); poser(m, b, 0, Z); b.etat = EtatUnite::Mort; b.pv = 0; b.couvert = false; b.lacet = sens ? 1.5708f : 0.f; double g[7]; const bool la = m.gisant(b, g); b.x -= (g[0] + g[4]) / 2; b.z -= (g[1] + g[5]) / 2 - Z; m.gisant(b, g); double pres = 9, nx, nz, pas = 0; int t = 0;
    for (; t < 400 && a.x < 6; ++t) { const double x = a.x, z = a.z; deplacer(m, a, float(v), 0, DT); m.separer(DT); pres = std::min(pres, Monde::ecartGisant(g, a.x, a.z, nx, nz)); pas = std::max(pas, dhypot(a.x - x, a.z - z)); }
    VERIFIER(la && a.x >= 6 && t * DT < 12 / v + 2.5 && pas < v * DT + 0.1 && (sens == 0 || pres > 0.3), "un corps %s à %.1f m/s : il passe à %.2f m de son axe, en %.1f s, écarté de %.2f m", sens ? "en long" : "en travers", v, pres, t * DT, a.z - Z);
    if (sens) { a.x = g[2]; a.z = g[3]; a.vx = a.vz = 0; for (t = 0; t < 60; ++t) m.separer(DT); const double d = Monde::ecartGisant(g, a.x, a.z, nx, nz); VERIFIER(d > 0.34, "arrêté sur un corps : il en descend, à %.2f m", d); } b.etat = EtatUnite::Patrouille; b.pv = 100; }
  std::printf("%d vérifications, %d échecs\n", total, echecs); return echecs ? 1 : 0;
}

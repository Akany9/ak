// Étages des bâtiments ouverts : planchers, escaliers, itinéraires, vue, caisses, nettoyage d'un immeuble : g1_tests_etages <dossier data>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <functional>
#include <sstream>
#include <string>
#include "g1/ia_escouade.hpp"
#include "g1/monde.hpp"
#include "g1/strategie.hpp"

using namespace g1;
static int echecs = 0, total = 0;
#define VERIFIER(c, ...) do { ++total; if (!(c)) { ++echecs; std::printf("ÉCHEC  "); } else std::printf("ok     "); std::printf(__VA_ARGS__); std::printf("\n"); } while (0)
static std::string lire(const std::string& p) { std::ifstream f(p, std::ios::binary); std::stringstream s; s << f.rdbuf(); return s.str(); }
static bool vit(const Unite& u) { return u.etat != EtatUnite::Mort && u.pv > 0; }
static Donnees d; static int E_, O_;
struct Lieu3 { float l, h, p, lacet; };
static Donnees net(const std::vector<Lieu3>& b, bool caisses = false) { Donnees x = d; auto& s = x.scenario; s.quartiers.clear(); s.structures.clear(); s.escouades.clear(); s.vehicules.clear(); s.routes.clear(); s.trafic = s.stationnes = 0; s.statut = Statut::Commandant; s.heureDepart = 12;
  for (size_t k = 0; k < b.size(); ++k) { StructureCfg c; c.role = caisses ? Role::Residentiel : Role::AvantPoste; c.butin = caisses; c.faction = caisses ? -1 : O_; c.x = double(k % 4) * 60 - 90; c.z = double(k / 4) * 60 - 60; c.l = b[k].l; c.h = b[k].h; c.p = b[k].p; c.lacet = b[k].lacet; c.interieur = 1; s.structures.push_back(c); } return x; }
static const std::vector<Lieu3> FORMES{{7, 6, 7, 0}, {10, 9, 10, 0.4f}, {18, 12, 12, 0}, {20, 16, 20, 1.1f}, {30, 9, 24, 0}, {36, 14, 30, -0.7f}, {12, 12, 8, 2.2f}, {8, 6, 28, 0}, {14, 4, 10, 0}, {40, 24, 10, 0.2f}};
// Il suit l'itinéraire comme le fait l'IA ; faux s'il se coince, tombe, ou passe dans un mur.
static bool marcher(Monde& m, Unite& u, wr::ai::Point but, double v, int& t, std::string& q) {
  std::vector<wr::ai::Point> r; if (!m.ia->nav.chemin(m.ia->ici(u), but, r)) { q = "sans chemin"; return false; } size_t e = 0; t = 0;
  u.humain = false; u.main = {}; u.porte = {}; for (; e < r.size() && t < 4000; ++t) { m.tickPortes(0.05); const double dx = r[e].x - u.x, dz = r[e].z - u.z, n = dhypot(dx, dz), y = u.y; if (u.saut.t > 0) { m.avancerSaut(u, 0.05); continue; } if (n < 0.8) { ++e; continue; } if (n > 1 && m.franchir(u, dx, dz)) continue; deplacer(m, u, float(dx / n * v), float(dz / n * v), 0.05); if (std::fabs(u.y - y) > 0.3) { q = "saut de " + std::to_string(u.y - y) + " m"; return false; }
    for (const Interieur& i : m.interieurs) { const Structure& s = m.structures[size_t(i.structure)]; double lx, lz; Monde::versLocal(s, u.x, u.z, lx, lz); if (std::fabs(lx) > s.c.l || std::fabs(lz) > s.c.p) continue; for (const Pan& p : i.murs) if (!p.sol && p.y0 < u.y - s.y + 1.6 && p.y1 > u.y - s.y + 0.5 && std::fabs(lx - p.x) < p.hx + 0.1 && std::fabs(lz - p.z) < p.hz + 0.1) { q = "dans un mur"; return false; } } }
  if (e < r.size()) { q = "coincé au point " + std::to_string(e) + "/" + std::to_string(r.size()); return false; } return true;
}

int main(int argc, char** argv) {
  const std::string D = argc > 1 ? argv[1] : "data"; std::string err; const auto l = [&](const char* n) { return lire(D + "/" + n); };
  if (!chargerDonnees(d, l("materiaux.json").c_str(), l("armes.json").c_str(), l("scenarios/terrain_gris.json").c_str(), l("reglages.json").c_str(), err, l("vehicules_1987.json").c_str(), nullptr, nullptr, l("conteneurs_1987.json").c_str())) { std::printf("%s\n", err.c_str()); return 1; }
  for (size_t f = 0; f < d.factions.size(); ++f) { if (d.factions[f].id == "ouest") O_ = int(f); if (d.factions[f].id == "est") E_ = int(f); }
  {  // chaque pièce de chaque étage, à pied depuis la rue puis retour, au pas et à la course
    Donnees k = net(FORMES); Monde m(k); m.ia->nav.actualiser(); int pieces = 0, bons = 0, etages = 0, long_ = 0; std::string pb; Unite& u = m.unites[size_t(m.joueur)]; bool plan = m.interieurs.size() == FORMES.size();
    for (const Interieur& r : m.interieurs) { const Structure& s = m.structures[size_t(r.structure)]; etages += r.niveaux; plan &= r.niveaux == std::min(5, int(s.c.h / 3 + 0.01));
      for (int c = 0; c < int(r.salles.size()); ++c) for (double v : {1.4, 5.0}) { ++pieces; double x, z; Monde::versMonde(s, 0, -s.c.p * 0.5 - 6, x, z); u.x = x; u.z = z; u.y = m.hauteur(x, z); u.vx = u.vz = 0; const wr::ai::Point rue = m.ia->ici(u); const Pan q = r.libre(c); Monde::versMonde(s, q.x, q.z, x, z); int t = 0, t2 = 0, ou = -1; std::string e;
        const bool la = marcher(m, u, {float(x), q.y0, float(z)}, v, t, e) && m.interieurDe(u.x, u.z, ou, u.y) == &r && ou == c && std::fabs(u.y - s.y - q.y0) < 0.4, retour = la && marcher(m, u, rue, v, t2, e) && std::fabs(u.y - m.hauteur(u.x, u.z)) < 0.1; bons += la && retour; long_ = std::max({long_, t, t2}); if (!(la && retour) && pb.size() < 900) pb += "\n         " + std::to_string(r.structure) + " pièce " + std::to_string(c) + " à " + std::to_string(int(v)) + " m/s " + (la ? "retour " : "aller ") + e; } }
    VERIFIER(plan && bons == pieces, "%d étages dans %zu bâtiments ; %d trajets sur %d rue-pièce-rue, au pas et à la course, sans se coincer, tomber ni traverser un mur (%.0f s au plus)%s", etages, m.interieurs.size(), bons, pieces, long_ * 0.05, pb.c_str());
    // d'un étage à l'autre, sans repasser par la rue
    int n = 0, ok = 0; pb.clear(); for (const Interieur& r : m.interieurs) { if (r.niveaux < 2) continue; const Structure& s = m.structures[size_t(r.structure)]; const int N = int(r.salles.size()); for (int c = 0; c < N; ++c) { const Pan a = r.libre(c), b = r.libre((c * 5 + 3) % N); double x, z, bx, bz; Monde::versMonde(s, a.x + a.hx * 0.6, a.z - a.hz * 0.6, x, z); Monde::versMonde(s, b.x - b.hx * 0.6, b.z + b.hz * 0.6, bx, bz); u.x = x; u.z = z; u.y = s.y + a.y0; u.vx = u.vz = 0; int t; std::string e; ++n; const bool la = marcher(m, u, {float(bx), b.y0, float(bz)}, 3.6, t, e) && std::fabs(u.y - s.y - b.y0) < 0.4; ok += la; if (!la && pb.size() < 600) pb += "\n         " + std::to_string(r.structure) + ":" + std::to_string(c) + " " + e; } }
    VERIFIER(n > 40 && ok == n, "%d trajets sur %d d'une pièce à une autre par l'escalier%s", ok, n, pb.c_str());
    // poussé contre les garde-corps et dans l'escalier, il ne tombe jamais d'un étage
    int chutes = 0, essais = 0; for (const Interieur& r : m.interieurs) { if (r.niveaux < 2) continue; const Structure& s = m.structures[size_t(r.structure)]; const Escalier& q = r.esc; for (int e = 1; e < r.niveaux; ++e) for (int a = 0; a < 24; ++a) { double x, z; Monde::versMonde(s, q.x + q.ux * q.course / 2 + q.wx * 2.2, q.z + q.uz * q.course / 2 + q.wz * 2.2, x, z); u.x = x; u.z = z; u.y = s.y + 3 * e; u.vx = u.vz = 0; ++essais; for (int t = 0; t < 80; ++t) { const double y = u.y; deplacer(m, u, float(dsin(a * 0.2618) * 6), float(dcos(a * 0.2618) * 6), 0.05); if (std::fabs(u.y - y) > 0.3) { ++chutes; break; } } } }
    VERIFIER(essais > 200 && !chutes, "%d courses droit devant près de la trémie : aucune chute", essais);
    // vue et balles : le plancher arrête, la salle laisse passer
    int voit = 0, coupe = 0, nb = 0; for (const Interieur& r : m.interieurs) for (int e = 1; e < r.niveaux; ++e) { const Structure& s = m.structures[size_t(r.structure)]; const int c = (r.esc.salle + 1) % r.parNiveau() + e * r.parNiveau(); const Pan p = r.libre(c); double x, z, bx, bz; Monde::versMonde(s, p.x - p.hx * 0.5, p.z, x, z); Monde::versMonde(s, p.x + p.hx * 0.5, p.z, bx, bz); const wr::ai::Point a{float(x), p.y0 + 1.6f, float(z)}, b{float(bx), p.y0 + 1.6f, float(bz)}, dessous{float(bx), p.y0 - 1.4f, float(bz)}; ++nb; voit += m.ia->vue(a, b); coupe += !m.ia->vue(a, dessous); }
    VERIFIER(nb > 15 && voit == nb && coupe == nb, "%d étages : on se voit d'un bout à l'autre d'une pièce (%d), jamais à travers le plancher (%d)", nb, voit, coupe); }
  {  // des caisses aux étages, posées sur le plancher
    std::vector<Lieu3> B; for (int k = 0; k < 16; ++k) B.push_back({12.f + float(k % 3) * 4, 9, 12, 0}); Donnees k = net(B, true); Monde m(k); int haut = 0, n = 0, mal = 0; for (auto& c : m.conteneurs->C) { ++n; int sa = 0; const Interieur* r = m.interieurDe(c.x, c.z, sa, c.y); if (!r) { ++mal; continue; } const Structure& s = m.structures[size_t(r->structure)]; haut += c.y > s.y + 2; mal += std::fabs(c.y - m.sol(c.x, c.z, c.y)) > 0.01 || Monde::volee(*r, s, c.x, c.z, c.y) >= 0; }
    VERIFIER(n > 30 && haut > n / 4 && !mal, "%d caisses, dont %d aux étages ; toutes sur un plancher, aucune dans l'escalier", n, haut); }
  for (int essai = 0, gagnes = 0, vus = 0, pertes = 0; essai < 4; ++essai) {   // une escouade nettoie un immeuble où l'ennemi se tient en haut : rien n'est commandé que l'objectif
    static float duree = 0; Donnees k = net({{18, 9, 12, 0}}); k.scenario.graine += uint64_t(essai); Monde m(k); for (auto& f : m.factions) f.c.ia = false; m.unites.reserve(32); Unite& J = m.unites[size_t(m.joueur)]; J.x = 200; J.z = 200; J.y = m.hauteur(200, 200); const Structure& s = m.structures[0]; const Interieur& r = m.interieurs[0]; std::vector<int> A, B;
    for (int q = 0; q < 6; ++q) { const int id = m.creerUnite(E_, s.c.x - 4 + q * 1.5, s.c.z - 45, m.D.arme(m.factions[size_t(E_)].c.arme), false); Unite& u = m.unites[size_t(id)]; u.escouade = 100; u.objX = s.c.x; u.objZ = s.c.z; m.doter(id, q == 0); A.push_back(id); }
    for (int q = 0; q < 2; ++q) { const Pan p = r.libre(int(r.salles.size()) - 1 - q); double x, z; Monde::versMonde(s, p.x, p.z, x, z); const int id = m.creerUnite(O_, x, z, m.D.arme(m.factions[size_t(O_)].c.arme), false); Unite& u = m.unites[size_t(id)]; u.y = s.y + p.y0; u.escouade = 101; u.objX = x; u.objZ = z; m.doter(id, q == 0); B.push_back(id); }
    m.guerre.assign(m.guerre.size(), 1); m.ia->inscrire(); J.x = s.c.x + 110; J.z = s.c.z - 110; J.pv = 1e9f; /* témoin : assez loin pour ne pas servir de cible, il ne meurt pas */ std::string j; int t = 0; double haut = 0; for (; t < 20 * 300 && j.find("\"etat\":\"fin\"") == std::string::npos; ++t) { ++m.ticks; m.temps += TICK; m.tickCombat(TICK); j += m.evenements(); for (int q : A) if (vit(m.unites[size_t(q)])) haut = std::max(haut, m.unites[size_t(q)].y - s.y); }
    int morts = 0, tues = 0; for (int q : A) morts += !vit(m.unites[size_t(q)]); for (int q : B) tues += !vit(m.unites[size_t(q)]); gagnes += tues == 2; vus += haut > 5.9; pertes += morts; duree = std::max(duree, t * 0.05f); std::printf("         essai %d : %.0f s, %d ennemis tués sur 2, %d pertes, monté à %.1f m\n", essai, t * 0.05, tues, morts, haut);
    if (essai == 3) VERIFIER(gagnes >= 3 && vus >= 3, "immeuble de trois étages tenu par le haut : vidé %d fois sur 4, dernier étage atteint %d fois, %d pertes", gagnes, vus, pertes); }
  std::printf("%d vérifications, %d échec(s)\n%d réussies\n", total, echecs, total - echecs); return echecs ? 1 : 0;
}

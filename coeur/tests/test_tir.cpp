// Le tir de l'IA : elle ne tire pas dans un mur, se dégage d'un pas, vise la tête quand elle le peut, et se trompe selon son niveau.
//   g1_tests_tir <dossier data>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <functional>
#include <sstream>
#include "g1/ia_escouade.hpp"
#include "g1/monde.hpp"
#include "g1/vehicules.hpp"

using namespace g1;
static int echecs = 0, total = 0;
#define VERIFIER(c, ...) do { ++total; if (!(c)) { ++echecs; std::printf("ÉCHEC  "); } else std::printf("ok     "); std::printf(__VA_ARGS__); std::printf("\n"); } while (0)
static std::string lire(const std::string& p) { std::ifstream f(p, std::ios::binary); std::stringstream s; s << f.rdbuf(); return s.str(); }
static Donnees d; static int E_, O_;
struct Bloc { double x, z; float l, h, p; };
struct Champ {   // terrain plat, un tireur à l'origine, une cible devant lui ; des blocs de béton entre les deux
  Donnees k; std::unique_ptr<Monde> w; int T = -1, C = -1; long tirs = 0, mur = 0, amis = 0; int zones[5] = {}; double premier = -1; std::vector<double> bas;
  Champ(const std::vector<Bloc>& B, float adresse, const char* arme, double loin, uint64_t graine = 1) : k(d) {
    auto& s = k.scenario; s.quartiers.clear(); s.structures.clear(); s.escouades.clear(); s.vehicules.clear(); s.routes.clear(); s.trafic = s.stationnes = 0; s.statut = Statut::Commandant; s.heureDepart = 12; s.graine = graine;
    for (const Bloc& b : B) { StructureCfg c; c.role = Role::Ruine; c.x = b.x; c.z = b.z; c.l = b.l; c.h = b.h - 1;   /* la boîte physique monte 1 m plus haut */ c.p = b.p; c.faction = -1; c.materiau = 0; for (size_t q = 0; q < k.materiaux.size(); ++q) if (k.materiaux[q].nom == "beton") c.materiau = int(q); s.structures.push_back(c); }
    EscouadeCfg e; e.faction = E_; e.nb = 0; e.adresse = adresse; s.escouades.push_back(e);
    w = std::make_unique<Monde>(k); Monde& m = *w; std::vector<uint16_t> px(16, 32768); m.chargerHeightmap16(px.data(), 4, 0, 100); for (auto& c : m.cellules) c.biome = Biome::Urbain; for (auto& f : m.factions) f.c.ia = false; for (auto& c : m.structures) { c.y = m.hauteur(c.c.x, c.c.z); c.pv = c.pvMax = 1e9f; } m.synchroniserPhysique(true); m.unites.reserve(16);
    Unite& j = m.unites[size_t(m.joueur)]; j.x = 115; j.z = -115; j.y = m.hauteur(115, -115); j.pv = 1e9f;
    T = homme(E_, 0, 0, arme, 0); C = homme(O_, 0, loin, arme, 1); m.guerre.assign(m.guerre.size(), 1); m.ia->inscrire(); m.ia->C.S[size_t(C)].joueur = true;   // la cible ne décide rien
  }
  int homme(int f, double x, double z, const char* arme, int esc) { Monde& m = *w; const int id = m.creerUnite(f, x, z, k.arme(arme), false); Unite& u = m.unites[size_t(id)]; u.escouade = esc; u.objX = x; u.objZ = z; u.y = m.hauteur(x, z); m.doter(id, true); u.grenades = 0; return id; }
  Unite& t() { return w->unites[size_t(T)]; } Unite& c() { return w->unites[size_t(C)]; }
  // La cible est tenue en place, soignée, désarmée ; vitesse : elle passe de gauche à droite, à ±10 m.
  void pas(int n, double vitesse = 0, const std::function<void()>& avant = {}) { Monde& m = *w; for (int i = 0; i < n; ++i) { Unite &a = t(), &b = c(); a.pv = 100; a.suppression = 0; b.pv = 100; b.munitions = b.reserve = 0; b.recharge = 1; b.suppression = 0; b.jambe = b.bras = a.jambe = a.bras = 0; b.grenades = a.grenades = 0; b.couvert = b.couche = false; b.pose = 0; if (a.reserve < 60) a.reserve = 300; a.enraye = false; a.usure = 0; if (avant) avant();
      if (vitesse > 0) { const double q = std::fmod(m.ticks * 0.05 * vitesse, 40.0); b.x = q < 20 ? q - 10 : 30 - q; b.vx = float(q < 20 ? vitesse : -vitesse); b.vz = 0; } const int mun = a.munitions; const double bx = b.x, bz = b.z; const float vx = b.vx;
      ++m.ticks; m.temps += TICK; m.tickCombat(TICK); b.x = bx; b.z = bz; b.vx = vx; b.vz = 0; b.etat = EtatUnite::Patrouille; b.pv = 100;
      if (a.munitions == mun - 1) { ++tirs; if (premier < 0) premier = m.ticks * 0.05; const double ox = a.x + dsin(a.lacet) * 0.3, oz = a.z + dcos(a.lacet) * 0.3, D = dhypot(b.x - ox, b.z - oz); Touche q; if (m.lancer(ox, a.y + Monde::hauteurCanon(a), oz, dsin(a.lacet) * dcos(a.tangage), dsin(a.tangage), dcos(a.lacet) * dcos(a.tangage), D - 0.6, a.id, q)) { mur += q.unite < 0; amis += q.unite >= 0; } }
      const std::string e = m.evenements(); for (size_t p = 0; (p = e.find("\"touche\"", p)) != std::string::npos; ++p) { const size_t z = e.find("partie\":", p); if (z != std::string::npos && e.find("\"unite\":" + std::to_string(C) + ",", p) == p + 9) ++zones[std::clamp(e[z + 8] - '0', 0, 4)]; } } }
  int touches() const { return zones[0] + zones[1] + zones[2] + zones[3] + zones[4]; } double part() const { return 100.0 * touches() / std::max(1l, tirs); } double tete() const { return 100.0 * zones[1] / std::max(1l, tirs); }
};

int main(int argc, char** argv) {
  const std::string D = argc > 1 ? argv[1] : "data"; std::string err; const auto l = [&](const char* n) { return lire(D + "/" + n); };
  if (!chargerDonnees(d, l("materiaux.json").c_str(), l("armes.json").c_str(), l("scenarios/terrain_gris.json").c_str(), l("reglages.json").c_str(), err, l("vehicules_1987.json").c_str(), nullptr, nullptr, l("conteneurs_1987.json").c_str())) { std::printf("%s\n", err.c_str()); return 1; }
  for (size_t f = 0; f < d.factions.size(); ++f) { if (d.factions[f].id == "ouest") O_ = int(f); if (d.factions[f].id == "est") E_ = int(f); }
  // niveau et distance : le même homme, la même arme, en terrain nu
  double tab[3][3], tt[3][3], prem[3][3]; const float A[3] = {0.1f, 0.5f, 0.9f}; const double L[3] = {12, 35, 80};
  for (int a = 0; a < 3; ++a) for (int q = 0; q < 3; ++q) { long n = 0, h = 0, te = 0; double p = 0; for (int g = 1; g <= 8; ++g) { Champ b({}, A[a], "akm", L[q], uint64_t(g)); b.pas(500); n += b.tirs; h += b.touches(); te += b.zones[1]; p += b.premier / 8; } tab[a][q] = 100.0 * h / std::max(1l, n); tt[a][q] = 100.0 * te / std::max(1l, n); prem[a][q] = p; std::printf("         adresse %.1f à %2.0f m : %4ld balles, %3.0f %% touchent, %3.0f %% à la tête, première à %.1f s\n", A[a], L[q], n, tab[a][q], tt[a][q], p); }
  { bool ordre = true; for (int q = 0; q < 3; ++q) ordre &= tab[0][q] < tab[1][q] + 3 && tab[1][q] < tab[2][q] + 3 && tt[0][q] < tt[2][q] + 1; for (int a = 0; a < 3; ++a) ordre &= tab[a][0] > tab[a][1] && tab[a][1] > tab[a][2];
    VERIFIER(ordre && tab[2][1] > 1.5 * tab[0][1], "adresse au tir : mieux avec l'entraînement, moins bien avec la distance ; à 35 m, %.0f %% pour une recrue, %.0f %% pour un tireur d'élite", tab[0][1], tab[2][1]);
    VERIFIER(tt[2][0] > 35 && tt[2][0] > tt[2][2], "de près, un bon tireur vise la tête : %.0f %% de ses balles à 12 m, %.0f %% à 80 m", tt[2][0], tt[2][2]);
    VERIFIER(prem[2][1] < prem[0][1] && tab[0][0] < 100 && tab[2][2] < 95, "personne n'est infaillible, et la recrue met plus de temps à épauler (%.1f s contre %.1f)", prem[0][1], prem[2][1]); }
  {  // cible qui court : plus dure à toucher
    long nf = 0, nm = 0; int hf = 0, hm = 0; for (int g = 1; g <= 8; ++g) { Champ f({}, 0.5f, "akm", 35, uint64_t(g)), m({}, 0.5f, "akm", 35, uint64_t(g)); f.pas(500); m.pas(500, 4.5); nf += f.tirs; hf += f.touches(); nm += m.tirs; hm += m.touches(); }
    const double a = 100.0 * hf / std::max(1l, nf), b = 100.0 * hm / std::max(1l, nm); VERIFIER(nm > 200 && b < a * 0.8 && b > 5, "cible à la course à 35 m : %.0f %% touchent, au lieu de %.0f %% à l'arrêt", b, a); }
  {  // un mur entre les deux : il sait où est l'autre, il ne tire pas dedans
    Champ b({{0, 15, 14, 4, 0.4f}}, 0.5f, "akm", 30); b.pas(300, 0, [&] { b.w->ia->C.signaler(b.T, b.C, {0, 0, 30}); b.t().x = 0; b.t().z = 0; }); VERIFIER(!b.tirs, "mur plein : ennemi signalé derrière, %ld balle dans le mur", b.tirs); }
  {  // muret à 1,52 m du sol, devant lui : les yeux passent (1,60 m), pas le canon (1,45 m)
    long tirs = 0, mur = 0, pas = 0; double bouge = 0; for (int g = 1; g <= 3; ++g) { Champ b({{0, 3.2, 2.6f, 1.52f, 0.3f}}, 0.5f, "akm", 30, uint64_t(g)); b.pas(400); tirs += b.tirs; mur += b.mur; pas += b.w->ia->degagements; bouge = std::max(bouge, std::fabs(b.t().x)); } VERIFIER(!mur && tirs > 20 && pas && bouge > 0.8, "muret plus haut que le canon : aucune balle dedans (%ld), il s'écarte de %.1f m et tire (%ld)", mur, bouge, tirs); }
  {  // l'autre derrière un parapet : seule la tête dépasse
    long tirs = 0; int z[5] = {}; for (int g = 1; g <= 4; ++g) { Champ b({{0, 24.3, 6, 1.45f, 0.3f}}, 0.8f, "akm", 25, uint64_t(g)); b.pas(400, 0, [&] { b.t().x = 0; }); tirs += b.tirs; for (int q = 0; q < 5; ++q) z[q] += b.zones[q]; } VERIFIER(tirs > 40 && z[1] > tirs / 8 && z[1] > 3 * (z[2] + z[3] + z[4]), "parapet : sur %ld balles, %d à la tête, %d ailleurs", tirs, z[1], z[2] + z[3] + z[4]); }
  {  // l'autre à demi caché par un angle : la moitié qui dépasse
    Champ b({{3.05, 24, 6, 4, 0.5f}}, 0.8f, "akm", 25); b.pas(400, 0, [&] { b.t().x = 0; }); VERIFIER(b.tirs > 15 && b.touches() > b.tirs / 5 && !b.mur, "à demi caché par un angle : %ld balles, %d touchent, %ld visaient le mur", b.tirs, b.touches(), b.mur); }
  {  // un camarade devant lui : jamais dans le dos
    Champ b({}, 0.5f, "akm", 35); const int k = b.homme(E_, 0, 5, "akm", 2); b.w->ia->inscrire(); long touche = 0; b.pas(400, 0, [&] { Unite& u = b.w->unites[size_t(k)]; if (u.pv < 100) ++touche; u.pv = 100; u.x = b.t().x * 5 / 6; u.z = 5; u.munitions = u.reserve = 0; u.recharge = 1; }); VERIFIER(!touche && !b.amis, "un camarade reste devant lui : %ld balle dans son dos", touche); }
  std::printf("%d vérifications, %d échec(s)\n%d réussies\n", total, echecs, total - echecs); return echecs ? 1 : 0;
}

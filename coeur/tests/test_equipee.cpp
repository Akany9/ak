// Coup de main en véhicule, port d'arme, sentinelles au corps à corps, prise d'un bâtiment : g1_tests_equipee <dossier data>
// Aucun acte n'est commandé : chaque banc pose des lieux, des hommes et des engins, puis laisse l'IA décider.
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
static Donnees d; static int E_, O_; static bool vit(const Unite& u) { return u.etat != EtatUnite::Mort && u.pv > 0; }
struct Banc {   // terrain plat, une route est-ouest ; camp de l'Est à (0, 0), camp de l'Ouest à (300, 0) si `cible` ; le joueur loin
  Donnees donnees; Monde m; int esc = 100;
  static Donnees net(bool cible, double heure) { Donnees x = d; auto& s = x.scenario; s.quartiers.clear(); s.structures.clear(); s.escouades.clear(); s.vehicules.clear(); s.routes.clear(); s.trafic = s.stationnes = 0; s.statut = Statut::Commandant; s.heureDepart = heure; s.routes.push_back({-300, 40, 420, 40});
    for (int k = 0; k < (cible ? 2 : 1); ++k) { StructureCfg c; c.role = Role::AvantPoste; c.faction = k ? O_ : E_; c.x = k * 300; c.l = 14; c.h = 4; c.p = 10; c.interieur = 1; s.structures.push_back(c); } return x; }
  explicit Banc(bool cible = true, double heure = 12) : donnees(net(cible, heure)), m(donnees) { m.heure = heure; for (auto& f : m.factions) f.c.ia = false; m.unites.reserve(64); Unite& u = m.unites[size_t(m.joueur)]; u.x = 150; u.z = -200; u.y = m.hauteur(u.x, u.z); m.ia->inscrire(); }
  Unite& U(int k) { return m.unites[size_t(k)]; }
  int escouade(int f, double x, double z, int n, float cap = 0) { const int a = int(m.unites.size()); for (int k = 0; k < n; ++k) { const int id = m.creerUnite(f, x + k * 1.5, z, m.D.arme(m.factions[size_t(f)].c.arme), false); Unite& u = U(id); u.escouade = esc; u.lacet = cap; m.doter(id, k == 0); } ++esc; m.ia->inscrire(); return a; }
  int voiture(const char* id, double x, double z, int f) { return m.parc->creer(std::string(id), x, z, 1.5708f, f); }
  int jusque(int max, const std::function<bool()>& f) { for (int k = 0; k < max; ++k) { if (f()) return k; ++m.ticks; m.temps += TICK; m.tickCombat(TICK); m.tickCapture(TICK); journal += m.evenements(); } return f() ? max : -1; } std::string journal; bool dit(const char* q) const { return journal.find(q) != std::string::npos; }
  int armes(int arme) const { int n = 0; for (auto& c : m.conteneurs->C) if (c.ou != Lieu::Perdu) for (auto& q : c.cases) n += q.genre == 1 && q.quoi == arme; for (auto& v : m.parc->V) for (auto& w : v.rangement.trunk_weapons) n += w.weapon_id == arme; for (auto& u : m.unites) n += (u.arme == arme) + (u.poche.arme == arme); return n; }
};

int main(int argc, char** argv) {
  const std::string D = argc > 1 ? argv[1] : "data"; std::string err; const auto l = [&](const char* n) { return lire(D + "/" + n); };
  if (!chargerDonnees(d, l("materiaux.json").c_str(), l("armes.json").c_str(), l("scenarios/terrain_gris.json").c_str(), l("reglages.json").c_str(), err, l("vehicules_1987.json").c_str(), nullptr, nullptr, l("conteneurs_1987.json").c_str())) { std::printf("%s\n", err.c_str()); return 1; }
  for (size_t f = 0; f < d.factions.size(); ++f) { if (d.factions[f].id == "ouest") O_ = int(f); if (d.factions[f].id == "est") E_ = int(f); }
  {  // le coup de main, d'un bout à l'autre
    Banc b; const int a = b.escouade(E_, -4, 12, 5), g = b.voiture("peugeot_j7", 0, 30, E_), ak = b.m.D.arme("ak74"), n0 = b.armes(ak); (void)g; const int t0 = b.jusque(600, [&] { return b.dit("\"coup\""); }); int nus = 0, dep = 0; const int t1 = b.jusque(2400, [&] { int n = 0; for (int k = 0; k < 5; ++k) n += b.U(a + k).vehicule >= 0 && b.U(a + k).monte <= 0; return n == 5; }); for (int k = 0; k < 5; ++k) { nus += b.U(a + k).port == 2; dep += b.U(a + k).depot >= 0; }
    VERIFIER(t0 >= 0 && t1 > 0 && nus >= 2 && nus == dep && b.armes(ak) == n0, "coup de main décidé en %.0f s ; tous à bord en %.0f s, %d armes longues au coffre, aucune perdue ni doublée", t0 * TICK, t1 * TICK, nus);
    const int t2 = b.jusque(2400, [&] { return b.dit("\"arrivee\""); }), t3 = b.jusque(2400, [&] { int n = 0; for (int k = 0; k < 5; ++k) n += b.U(a + k).port != 2 && b.U(a + k).arme == ak; return n == 5; }); VERIFIER(t2 > 0 && t3 >= 0, "arrivés en %.0f s, chacun reprend son arme au coffre (%.0f s)", t2 * TICK, t3 * TICK);
    const int t4 = b.jusque(9000, [&] { return b.dit("\"rentree\""); }); int butin = 0; for (auto& c : b.m.conteneurs->C) butin += c.origine == O_ && c.faction == E_; VERIFIER(t4 > 0 && butin > 0 && b.m.structures[1].c.faction == O_, "rentrés en %.0f s avec %d caisse(s) ; ils sont venus voler, le poste reste à l'Ouest", t4 * TICK, butin); }
  {  // le même coup, une patrouille surgit à 60 m quand ils descendent : le geste du coffre va au bout malgré l'alerte (ils restaient plantés derrière la voiture)
    Banc b; const int a = b.escouade(E_, -4, 12, 5); b.voiture("peugeot_j7", 0, 30, E_); const int t0 = b.jusque(6000, [&] { return b.dit("\"arrivee\""); }); int n0 = 0; for (int k = 0; k < 5; ++k) n0 += b.U(a + k).port == 2; const int p = b.escouade(O_, b.U(a).x, b.U(a).z + 60, 2, 3.14f); for (int k = 0; k < 5; ++k) b.U(a + k).pv = 1e6f; for (int k = 0; k < 2; ++k) b.U(p + k).pv = 1e6f;
    const int t = b.jusque(1200, [&] { int n = 0; for (int k = 0; k < 5; ++k) n += b.U(a + k).port == 2; return n == 0; }); VERIFIER(t0 > 0 && n0 >= 2 && t >= 0, "une patrouille à 60 m à la descente : les %d armes du coffre reprises en %.0f s", n0, t * TICK); }
  {  // au repos : dans le dos, puis pour certains dans une caisse du camp ; l'alerte les réarme
    Banc b(false); const int a = b.escouade(E_, -4, 12, 6), ak = b.m.D.arme("ak74"), n0 = b.armes(ak); const auto compte = [&](int p) { int n = 0; for (int k = 0; k < 6; ++k) n += b.U(a + k).port == p; return n; }; const int t0 = b.jusque(200, [&] { return compte(1) == 6; }), t1 = b.jusque(2400, [&] { return compte(2) >= 1; }); const int range = compte(2); const bool chef = b.U(a).port != 2; const int e = b.escouade(O_, 0, 95, 2, 3.14f); b.U(e).objZ = b.U(e + 1).objZ = 10; const int t2 = b.jusque(1200, [&] { return compte(1) == 0; }); (void)n0;
    VERIFIER(t0 >= 0 && t1 > 0 && chef && t2 >= 0, "au repos chez eux : à la bretelle en %.0f s, %d arme(s) dans une caisse en %.0f s, jamais celle du chef ; l'ennemi en vue, plus personne ne la garde dans le dos (%.1f s)", t0 * TICK, range, t1 * TICK, t2 * TICK); }
  {  // il ne tire pas l'arme dans le dos ; le geste prend du temps
    Banc b(false); const int a = b.escouade(E_, 60, 60, 2); b.jusque(200, [&] { return b.U(a).port == 1; }); b.escouade(O_, 60, 110, 1, 3.14f); int tot = 0, m0[2] = {b.U(a).munitions, b.U(a + 1).munitions}; bool viole = false; b.jusque(400, [&] { for (int k = 0; k < 2; ++k) { const Unite& u = b.U(a + k); if (u.munitions < m0[k]) { ++tot; viole |= u.port || u.portT > 0; } m0[k] = u.munitions; } return tot > 5; }); VERIFIER(tot && !viole, "l'arme dans le dos : il l'épaule avant le premier coup"); }
  {  // on ne monte pas avec l'arme en travers du dos : elle passe d'abord dans la main ; et chacun la retrouve
    Banc b; const int a = b.escouade(E_, -4, 12, 5), ak = b.m.D.arme("ak74"), n0 = b.armes(ak); b.voiture("peugeot_j7", 0, 30, E_); int montes = 0, dos = 0, presses = 0, sangles = 0; int avant[5] = {-1, -1, -1, -1, -1};
    b.jusque(6000, [&] { for (int k = 0; k < 5; ++k) { const Unite& u = b.U(a + k); sangles += u.port == 1; if (u.vehicule >= 0 && avant[k] < 0) { ++montes; dos += u.port == 1; presses += u.portT > 0; } avant[k] = u.vehicule; } return b.dit("\"arrivee\""); }); VERIFIER(montes >= 5 && sangles && !dos && !presses && b.armes(ak) == n0, "%d montées en voiture, %d l'arme au dos, %d avant la fin du geste", montes, dos, presses); }
  {  // au volant, seul devant : l'arme va sur le siège d'à côté, il la reprend en descendant ; un passager s'assied là, elle file au coffre ; un ennemi en vue, le passager garde la sienne
    Banc b(false); const int a = b.escouade(E_, 60, 60, 3), ak = b.m.D.arme("ak74"), g = b.voiture("uaz_469", 60, 70, E_), n0 = b.armes(ak); Vehicule& v = b.m.parc->V[size_t(g)]; Unite& J = b.U(b.m.joueur); J.x = v.p.x; J.z = v.p.z; J.pv = 1e6f; const bool lui = b.m.parc->monter(J, g, 2), c = b.m.parc->monter(b.U(a), g, 0);
    const int t = b.jusque(200, [&] { return v.rangement.seat_weapons[1].weapon_id == ak; }); const bool cache = b.U(a).port == 2 && b.U(a).depot == g * 8 + 5 && b.U(a).arme != ak && b.armes(ak) == n0 - 1; const bool sorti = b.m.parc->descendre(b.U(a)); VERIFIER(lui && c && t > 0 && cache && sorti && b.U(a).arme == ak && b.U(a).port == 0 && b.U(a).depot < 0 && v.rangement.seat_weapons[1].weapon_id < 0 && b.armes(ak) == n0, "au volant : posée sur le siège d'à côté en %.1f s, reprise en descendant", t * TICK);
    b.jusque(80, [] { return false; }); b.m.parc->monter(b.U(a), g, 0); b.jusque(200, [&] { return v.rangement.seat_weapons[1].weapon_id == ak; }); const bool p = b.m.parc->monter(b.U(a + 1), g, 1); const int d = b.U(a).depot; VERIFIER(p && d >= g * 8 && d < g * 8 + 4 && v.rangement.trunk_weapons[size_t(d & 3)].weapon_id == ak && b.armes(ak) == n0, "quelqu'un s'assied là : elle passe au coffre et il sait où (%d)", d); }
  {  // une sentinelle isolée qui tourne le dos : un homme part, elle meurt sans un coup de feu
    int faites = 0, coups = 0; for (int e = 0; e < 4; ++e) { Banc b(false, 23); const int a = b.escouade(E_, 60 + e * 6, 60, 4), s = b.escouade(O_, 70, 84 + e, 1, 0); int m0 = 0; for (int k = 0; k < 4; ++k) m0 += b.U(a + k).munitions; const int t = b.jusque(1600, [&] { return !vit(b.U(s)); }); b.jusque(2, [] { return false; }); int m1 = 0; for (int k = 0; k < 4; ++k) m1 += b.U(a + k).munitions; const bool main = t > 0 && b.dit("\"faite\"") && m1 == m0; faites += main; coups += m0 - m1; std::printf("       essai %d : %.0f s, %s\n", e, t * TICK, main ? "au corps à corps, en silence" : "autrement"); }
    VERIFIER(faites >= 3, "sentinelle de dos, la nuit : %d fois sur 4 éliminée au corps à corps sans tirer (%d cartouches en tout)", faites, coups); }
  std::printf("%d / %d vérifications réussies\n", total - echecs, total); return echecs != 0;
}

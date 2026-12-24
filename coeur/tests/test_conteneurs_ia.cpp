// Les soldats de l'IA et les conteneurs : g1_tests_conteneurs_ia <dossier data>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <functional>
#include <sstream>
#include <string>
#include "g1/divisions.hpp"
#include "g1/ia_escouade.hpp"
#include "g1/monde.hpp"
#include "g1/strategie.hpp"

using namespace g1;
static int echecs = 0, total = 0;
#define VERIFIER(c, ...) do { ++total; if (!(c)) { ++echecs; std::printf("ÉCHEC  "); } else std::printf("ok     "); std::printf(__VA_ARGS__); std::printf("\n"); } while (0)
static std::string lire(const std::string& p) { std::ifstream f(p, std::ios::binary); std::stringstream s; s << f.rdbuf(); return s.str(); }
static Donnees d; static int E_, O_;   // factions est et ouest (celle du joueur)
struct Banc {   // terrain plat ; un avant-poste de l'Est en (0, 0) et un de l'Ouest en (600, 0), une maison en (155, 78) ; le joueur, de l'Ouest, loin des affaires
  Monde m; Conteneurs& K; int esc = 100;
  static Donnees& net() { static Donnees n = [] { Donnees x = d; auto& s = x.scenario; s.quartiers.clear(); s.structures.clear(); s.escouades.clear(); s.routes.clear(); s.vehicules.clear(); s.trafic = s.stationnes = 0; s.statut = Statut::Commandant;
      for (int k = 0; k < 2; ++k) { StructureCfg c; c.role = Role::AvantPoste; c.faction = k ? O_ : E_; c.x = k * 600; c.l = 8; c.h = 2.5f; c.p = 6; s.structures.push_back(c); } { StructureCfg c; c.x = 155; c.z = 78; c.l = 6; c.h = 8; c.p = 18; s.structures.push_back(c); } return x; }(); return n; }
  Banc() : m(net()), K(*m.conteneurs) { std::vector<uint16_t> px(16, 32768); m.chargerHeightmap16(px.data(), 4, 0, 100); for (auto& f : m.factions) f.c.ia = false; K.C.clear(); m.unites.reserve(64); Unite& u = J(); u.x = 200; u.z = -150; u.y = m.hauteur(u.x, u.z); m.ia->inscrire(); }
  Unite& J() { return m.unites[size_t(m.joueur)]; } Unite& U(int k) { return m.unites[size_t(k)]; }
  int escouade(int f, double x, double z, int n) { const int a = int(m.unites.size()); for (int k = 0; k < n; ++k) { Unite& u = U(m.creerUnite(f, x + k * 1.5, z, m.D.arme(m.factions[size_t(f)].c.arme), false)); u.escouade = esc; } ++esc; m.ia->inscrire(); return a; }
  int mis(const char* id, double x, double z, int f, const char* camp = "est") { return K.creer(m.D.conteneurs.cfg(id), x, z, 0, f, camp); }
  int jusque(int max, const std::function<bool()>& f) { for (int k = 0; k < max; ++k) { if (f()) return k; ++m.ticks; m.temps += TICK; m.tickCombat(TICK); const auto e = m.evenements(); journal += e; } return f() ? max : -1; } std::string journal; bool dit(const char* q) const { return journal.find(q) != std::string::npos; }
  int armes() const { int n = 0; for (auto& c : K.C) if (c.ou != Lieu::Perdu) for (auto& q : c.cases) n += q.genre == 1; for (auto& b : K.butins) for (auto& q : b.cases) n += q.genre == 1; return n; }
};

int main(int argc, char** argv) {
  const std::string D = argc > 1 ? argv[1] : "data"; std::string err; const auto l = [&](const char* n) { return lire(D + "/" + n); };
  if (!chargerDonnees(d, l("materiaux.json").c_str(), l("armes.json").c_str(), l("scenarios/frontiere_1987.json").c_str(), l("reglages.json").c_str(), err, l("vehicules_1987.json").c_str(), nullptr, nullptr, l("conteneurs_1987.json").c_str())) { std::printf("%s\n", err.c_str()); return 1; }
  { Monde m(d); O_ = m.D.scenario.factionJoueur; for (size_t f = 0; f < m.factions.size(); ++f) if (int(f) != O_ && m.guerre[size_t(O_) * m.factions.size() + f] && m.factions[f].c.arme == "ak74") E_ = int(f); }
  {  // se servir : à sec, blessé
    Banc b; const int a = b.escouade(E_, 80, 60, 3), k = b.mis("caisse_armes", 95, 60, E_); Unite& u = b.U(a); u.munitions = u.reserve = 0; u.poche.arme = -1; const int n0 = b.armes(), t = b.jusque(900, [&] { return u.munitions + u.reserve > 0; }); const bool arme = u.arme != b.m.D.arme("ak74"); const int c0 = b.K.C[size_t(k)].cases[0].quoi;
    const int h = b.mis("cantine", 90, 75, E_); Unite& w = b.U(a + 1); w.pv = 45; w.poche.pansements = 0; const int t2 = b.jusque(900, [&] { return w.pv >= 100; }); b.jusque(60, [] { return false; });
    VERIFIER(t > 20 && arme && b.armes() == n0 + 1 && c0 >= 0 && t2 > 20 && !b.K.C[size_t(h)].cases[1].genre && b.K.C[size_t(k)].ou == Lieu::Sol, "se servir : à sec, il prend une arme de la caisse et y laisse la sienne (%.0f s) ; blessé, il prend la trousse de la cantine (%.0f s) ; la caisse reste en place", t * TICK, t2 * TICK); }
  {  // à qui est la caisse : la sienne ne se vole pas, celle d'un neutre non plus
    Banc b; b.escouade(E_, 80, 60, 4); const int k = b.mis("caisse_armes", 100, 60, E_); int neutre = -1; for (size_t f = 0; f < b.m.factions.size(); ++f) if (int(f) != E_ && !b.m.guerre[size_t(E_) * b.m.factions.size() + f]) neutre = int(f); const int q = neutre >= 0 ? b.mis("caisse_explosifs", 100, 70, neutre) : -1; b.jusque(600, [] { return false; });
    VERIFIER(b.K.C[size_t(k)].ou == Lieu::Sol && dhypot(b.K.C[size_t(k)].x - 100, b.K.C[size_t(k)].z - 60) < 0.01 && (q < 0 || b.K.C[size_t(q)].x == 100), "ses propres caisses et celles d'un camp avec qui il est en paix restent où elles sont"); }
  {  // caisse entière
    Banc b; const int a = b.escouade(E_, 80, 60, 4), k = b.mis("caisse_armes", 100, 60, O_); Conteneur& c = b.K.C[size_t(k)]; const int n0 = b.armes(); const int t = b.jusque(1200, [&] { return c.ou == Lieu::Porte; }); const int p = c.porteur; bool colle = t > 0; int fois = 0; const float kg = b.K.masse(c); double vit = 0; const int t2 = b.jusque(4000, [&] { if (c.ou == Lieu::Porte) { colle &= dhypot(c.x - b.U(p).x, c.z - b.U(p).z) < 1; vit = std::max(vit, double(dhypot(b.U(p).vx, b.U(p).vz))); fois += b.m.mainsPrises(b.U(p)); } return c.ou == Lieu::Sol; });
    VERIFIER(t > 0 && p != a && colle && fois > 10 && t2 > 0 && c.faction == E_ && !c.vole && dhypot(c.x, c.z) < 14 && b.armes() == n0 && b.dit("\"vol\"") && vit < 2.8, "caisse entière : %.0f kg soulevés en %.0f s par un homme (pas le chef), portés à %.1f m/s jusqu'à son avant-poste en %.0f s, contenu intact ; elle est à l'Est, le joueur est prévenu", double(kg), t * TICK, vit, t2 * TICK); }
  {  // coffre-fort : trop lourd, on ne prend que le contenu
    Banc b; b.escouade(E_, 60, 60, 4); const int k = b.mis("coffre_fort", 75, 60, O_, "defaut"); Conteneur& c = b.K.C[size_t(k)]; const double tr = b.m.factions[size_t(E_)].tresor; const int t = b.jusque(6000, [&] { return b.m.factions[size_t(E_)].tresor > tr + 1000; }); int reste = 0; for (auto& q : c.cases) reste += b.K.valeur(q) > 0;
    VERIFIER(t > 100 && c.x == 75 && c.force && reste < 5 && b.dit("\"pille\""), "coffre-fort : la porte est forcée, il reste sur place, l'argent (%.0f) arrive au trésor de l'Est en %.0f s ; il y reste %d choses de valeur", b.m.factions[size_t(E_)].tresor - tr, t * TICK, reste); }
  {  // menace, mort, reprise par le joueur
    Banc b; b.escouade(E_, 80, 60, 4); const int k = b.mis("caisse_explosifs", 100, 60, O_); Conteneur& c = b.K.C[size_t(k)]; b.jusque(1200, [&] { return c.ou == Lieu::Porte; }); const int p = c.porteur; b.jusque(60, [] { return false; }); b.U(p).pv -= 20; b.jusque(2, [] { return false; }); const bool touche = c.ou == Lieu::Sol && b.U(p).charge < 0 && c.faction == O_ && c.vole;
    b.jusque(1500, [&] { return c.ou == Lieu::Porte; }); const int q = c.porteur; const bool repris = q >= 0; if (repris) { b.U(q).pv = 0; b.U(q).etat = EtatUnite::Mort; } b.jusque(2, [] { return false; }); const bool mort = c.ou == Lieu::Sol && c.porteur < 0;
    VERIFIER(p >= 0 && touche && repris && mort, "touché, il la lâche ; un homme la reprend au calme ; tué, elle tombe (%d%d%d)", touche, repris, mort); }
  {  // sac d'un voleur abattu
    Banc b; const int a = b.escouade(E_, 80, 60, 1); const int k = b.mis("boite_munitions", 100, 60, O_); Conteneur& c = b.K.C[size_t(k)]; const int n0 = c.cases[0].n; b.K.ensacher(c, 0, b.U(a)); const int mis = b.K.butins[0].cases[0].n; b.U(a).pv = 0; b.U(a).etat = EtatUnite::Mort; Unite& u = b.J(); u.x = b.U(a).x + 0.5; u.z = b.U(a).z; u.y = b.m.hauteur(u.x, u.z); b.m.entree.lacetCam = 0; const int av = wr::inv::count(b.m.sac.l, wr::inv::ItemKind::AmmoBox762x39); const bool r = b.m.ramasser(); const int ap = wr::inv::count(b.m.sac.l, wr::inv::ItemKind::AmmoBox762x39);
    VERIFIER(c.cases[0].n + mis == n0 && mis >= 1 && r && ap == av + 1 && (b.K.butins.empty() || b.K.butins[0].cases[0].n == mis - 1), "voleur abattu : son sac se fouille (E), une boîte à la fois, rien de perdu ni de doublé (%d + %d = %d)", c.cases[0].n, mis, n0); }
  {  // dans la voiture du joueur
    Banc b; const int v = b.m.parc->creer(std::string("peugeot_504_pickup"), 100, 60, 0, O_); b.jusque(20, [] { return false; }); const int k = b.mis("caisse_explosifs", 100, 50, O_); Conteneur& c = b.K.C[size_t(k)]; Vehicule& V = b.m.parc->V[size_t(v)]; const float vide = V.rangement.current_cargo_kg; const bool tient = b.K.tient(V, c); c.ou = Lieu::Coffre; c.vehicule = v; c.joueur = true; V.rangement.current_cargo_kg += b.K.masse(c); const bool monte = b.m.parc->monter(b.J(), v, 0); b.escouade(E_, 80, 60, 4); b.J().monte = 0; b.jusque(200, [] { return false; }); const bool garde = c.ou == Lieu::Coffre; b.m.parc->descendre(b.J(), true); b.J().x = 200; b.J().z = -150; const int t = b.jusque(1600, [&] { return c.ou == Lieu::Porte; }); const bool allege = std::fabs(V.rangement.current_cargo_kg - vide) < 0.01f; const int t2 = b.jusque(4000, [&] { return c.ou == Lieu::Sol && c.faction == E_; });
    VERIFIER(tient && monte && garde && t >= 0 && allege && t2 > 0 && dhypot(c.x, c.z) < 14, "véhicule : rien ne se vole tant que le joueur est à bord ; garé et vide, la caisse est sortie de la benne puis rapportée (%d%d%d%d, %.0f s)", tient, monte, garde, allege, t2 * TICK); }
  {  // vers un véhicule de son camp, plus près que la base
    Banc b; const int v = b.m.parc->creer(std::string("ural_4320"), 250, 60, 0, E_); b.jusque(20, [] { return false; }); b.escouade(E_, 230, 80, 4); b.J().x = 200; b.J().z = -200; const int k = b.mis("caisse_armes", 245, 85, O_); Conteneur& c = b.K.C[size_t(k)]; int vus = 0; bool bon = true; const int t = b.jusque(3000, [&] { for (auto& u : b.m.unites) { int q = -1; Depot p; if (!u.humain && u.charge == k && b.K.geste(u, q) < 0 && b.K.depot(u, p)) { ++vus; bon &= q == k && p.genre == 1 && dhypot(u.x - p.poste.x, u.z - p.poste.z) < 1.6; } } return c.ou == Lieu::Coffre; }); VERIFIER(t > 0 && vus > 20 && bon && c.vehicule == v && c.faction == E_, "un camion de son camp est plus près que la base : la caisse y est chargée (%.0f s), avec le même geste (%.1f s)", t * TICK, vus * TICK); }
  {  // ordre du joueur : ses hommes ne partent pas voler
    Banc b; const int a = b.escouade(O_, 500, 60, 4), k = b.mis("caisse_explosifs", 520, 60, E_); Unite& u = b.J(); u.x = 490; u.z = 60; int g = -1; for (auto& e : b.m.ia->escouades()) if (e.unite >= a) g = e.id; std::string refus; const wr::ai::Point ici{500, 0, 60}; const bool ord = b.m.ia->ordre(g, int(wr::ai::TypeOrdre::Tenir), false, &ici, refus); b.jusque(500, [] { return false; }); const Conteneur& c = b.K.C[size_t(k)]; const bool sage = c.x == 520 && c.ou == Lieu::Sol; b.m.ia->ordre(g, int(wr::ai::TypeOrdre::Autonome), false, nullptr, refus); const int t = b.jusque(4000, [&] { return b.K.C[size_t(k)].faction == O_; });
    VERIFIER(ord && sage && t > 0 && b.dit("\"rapporte\""), "vos hommes : sous vos ordres, ils n'y touchent pas ; rendus à eux-mêmes, ils la rapportent (%d%d, %.0f s) %s", ord, sage, t * TICK, refus.c_str()); }
  {  // coup de main : loin, par un chemin libre, là où il n'y a presque personne ; les gardes sont derrière la maison : l'escouade reste au calme, seule compte la règle de la garde
    int t[2], de[2], n = 0, calme = 0; bool sage = true; for (int garde : {0, 4}) { Banc b; const int a = b.escouade(E_, 5, 60, 5), k = b.mis("caisse_explosifs", 180, 60, O_); if (garde) { b.escouade(O_, 175, 75, garde); for (int q = 0; q < garde; ++q) b.U(int(b.m.unites.size()) - 1 - q).munitions = b.U(int(b.m.unites.size()) - 1 - q).reserve = 0; } b.J().x = 200; b.J().z = -150; Conteneur& c = b.K.C[size_t(k)]; de[n] = 0;
      t[n] = b.jusque(garde ? 3000 : 9000, [&] { for (int q = 0; q < garde; ++q) { Unite& w = b.U(int(b.m.unites.size()) - 1 - q); w.pv = 100; w.grenades = 1; w.munitions = w.reserve = w.poche.munitions = w.poche.reserve = 0; w.x = 175 + q * 3; w.z = 75; w.lacet = 0; } if (garde) { bool c0 = true; for (int q = 0; q < 5; ++q) c0 &= b.m.ia->C.S[size_t(a + q)].alerte == wr::ai::Alerte::Calme; calme += c0 && b.m.ia->C.temps > 110; } int v = 0; for (int q = 0; q < 5; ++q) v += b.K.affaires.size() > size_t(a + q) && b.K.affaires[size_t(a + q)].raid; de[n] = std::max(de[n], v); return c.faction == E_; }); if (garde == 4) sage = de[n] == 0 && c.x == 180; ++n; }
    VERIFIER(t[0] > 900 && de[0] >= 1 && de[0] <= 2 && sage && calme > 400, "coup de main : une caisse sans garde à 170 m est rapportée en %.0f s par %d homme(s) au plus ; gardée par quatre hommes, personne n'y va (%d, %.0f s au calme)", t[0] * TICK, de[0], sage, calme * TICK); }
  std::printf("\n%d / %d vérifications réussies\n", total - echecs, total); return echecs ? 1 : 0;
}

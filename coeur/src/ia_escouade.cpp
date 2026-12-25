// Adaptateur entre le Monde et wr_combat : voir g1/ia_escouade.hpp. Ici, aucune décision tactique, seulement des conversions,
// l'intendance (cartouches, soins aux avant-postes) et l'exécution des intentions.
#include <wr/corner.hpp>
#include <wr/melee.hpp>
#include <algorithm>
#include <cmath>
#include "g1/ia_escouade.hpp"
#include "g1/monde.hpp"
#include "g1/strategie.hpp"

namespace g1 {
using wr::ai::Geste; using wr::ai::Point; using wr::ai::Soldat; using wr::ai::TypeOrdre;
namespace {
constexpr double APPROCHE_M = 90, ROTATION = 4.2;          // rad/s : les épaules suivent le regard voulu
constexpr double SOUTIEN = 180;           // m : escouades ennemies à cette distance d'une escouade détaillée, détaillées aussi
constexpr int EFFECTIF_MAX = 8;           // au-delà, un groupe est partagé en plusieurs escouades
const Point LOIN{1e6f, 0, 1e6f};          // ordres de l'état-major : toujours par radio
double angle(double a) { while (a > 3.14159265358979) a -= 6.28318530717959; while (a < -3.14159265358979) a += 6.28318530717959; return a; }
bool debout(const Unite& u) { return u.etat != EtatUnite::Mort; }
wr::ai::Reglages reglages(const Monde& m, const std::string& txt, std::string& av) {
  wr::ai::Reglages r; std::string e; if (!txt.empty() && !wr::ai::chargerReglages(r, txt, e)) av = "reglages.json, combat : " + e; r.vueMax = m.D.reglages.perception; return r;
}
}  // namespace

IaEscouade::IaEscouade(Monde& m, const std::string& txt, std::string& av) : nav(m), C(*this, reglages(m, txt, av), uint32_t(m.D.scenario.graine)), F(*this, {}, uint32_t(m.D.scenario.graine)), m_(m) { nav.actualiser(); relations(); ajouter(); peupler(); for (size_t a = 0; a < m.D.armes.size(); ++a) if (m.D.armes[a].id == "mains_nues") nues_ = int(a); }

Point IaEscouade::ici(const Unite& u) const { return {float(u.x), u.vehicule >= 0 ? 0.f : m_.etage(u.x, u.z, u.y), float(u.z)}; }
Point IaEscouade::poser(Point p) const { if (p.y != 0) p.y = m_.etage(p.x, p.z, m_.hauteur(p.x, p.z) + p.y); return p; }
bool IaEscouade::vue(Point a, Point b) const {
  const float ay = nav.sol(a.x, a.z) + a.y, dx = b.x - a.x, dy = nav.sol(b.x, b.z) + b.y - ay, dz = b.z - a.z, l = std::sqrt(dx * dx + dy * dy + dz * dz); if (l < 1e-3f) return true;
  float d; int boite; return !m_.physique->raycast(a.x, ay, a.z, dx, dy, dz, l, d, boite) && !m_.enfume(a.x, ay, a.z, b.x, ay + dy, b.z);
}
bool IaEscouade::detaillee(const Unite& u) const { return !connu(u.id) || C.S[size_t(u.id)].actif; }

bool IaEscouade::enAssaut(int id) const { const int k = groupeDe(id); if (k < 0) return false; const Groupe& g = G[size_t(k)]; const wr::ai::Escouade& e = C.E[size_t(g.esc)]; return e.aContact || e.ordre.type == TypeOrdre::Nettoyer || g.ordre.type == TypeOrdre::Nettoyer; }

void IaEscouade::relations() {   // la couverture du joueur : hostile à personne tant qu'il n'est pas démasqué, à toutes les autres factions ensuite
  const size_t N = m_.factions.size(); C.camps = int(N) + 1; C.hostiles.assign((N + 1) * (N + 1), 0); const bool couvert = m_.statut != Statut::Commandant && m_.suspicion < 1; const size_t fj = size_t(m_.D.scenario.factionJoueur);
  for (size_t a = 0; a < N; ++a) { for (size_t b = 0; b < N; ++b) C.hostiles[a * (N + 1) + b] = char(m_.guerre[a * N + b] != 0);
    const bool h = !couvert && a != fj && (m_.suspicion >= 1 || m_.guerre[a * N + fj]); C.hostiles[a * (N + 1) + N] = C.hostiles[N * (N + 1) + a] = char(h); }
  C.allies.assign((N + 1) * (N + 1), 0); for (size_t a = 0; a < N; ++a) for (size_t b = 0; b < N; ++b) C.allies[a * (N + 1) + b] = char(a != b && m_.relations.size() == N * N && wr::ai::relation(m_.guerre[a * N + b] != 0, std::min(m_.relations[a * N + b], m_.relations[b * N + a])) == wr::ai::Relation::Allied);   // alliés : ils se partagent l'alerte ; neutres : ils s'ignorent ; ennemis : ils se battent
  for (size_t a = 0; a < N; ++a) if (!C.hostiles[a * (N + 1) + N]) C.allies[a * (N + 1) + N] = C.allies[N * (N + 1) + a] = char(a == fj);
}

void IaEscouade::ajouter() {   // unités nouvelles : début de partie, renforts, script, insurrection
  auto& U = m_.unites; const auto& cfg = m_.D.scenario.escouades;
  const size_t avant = G.size(); while (C.S.size() < U.size()) {
    const size_t a = C.S.size(); size_t b = a + 1; while (b < U.size() && b - a < size_t(EFFECTIF_MAX) && U[b].faction == U[a].faction && U[b].escouade == U[a].escouade && U[b].humain == U[a].humain) ++b;
    Groupe g; g.joueur = U[a].humain; g.objX = U[a].objX; g.objZ = U[a].objZ; std::vector<Point> p; for (size_t k = a; k < b; ++k) { p.push_back({float(U[k].x), 0, float(U[k].z)}); g.u.push_back(int(k)); groupe_.push_back(int(G.size())); }
    const Point cap{dsin(U[a].lacet), 0, dcos(U[a].lacet)}; g.esc = C.escouade(g.joueur ? int(m_.factions.size()) : U[a].faction, p, cap); suivi_.resize(b);
    for (size_t k = a; k < b; ++k) { Soldat& s = C.S[k]; s.joueur = g.joueur; s.portee = m_.D.armes[size_t(U[k].arme) % m_.D.armes.size()].portee * 0.7f; if (!debout(U[k])) s.sante = 0;
      if (!g.joueur) { using wr::ai::Archetype; const uint32_t recette = wr::ai::brasser(uint32_t(m_.D.scenario.graine) * 7919u + uint32_t(k)); const Arme& w = m_.D.armes[size_t(U[k].arme) % m_.D.armes.size()]; const int ce = U[k].escouade; const float ad = ce >= 0 && size_t(ce) < cfg.size() ? cfg[size_t(ce)].adresse : -1.f, gr = wr::ai::grain(recette, 31);   // qui il est : le chef coordonne, le tireur à longue portée est prudent, la recrue flotte, un homme sur huit est du genre à foncer (DÉCLARÉ)
        const Archetype t = k == a && b - a > 2 ? Archetype::Officer : w.portee > 700 && !w.explosif && w.calibreMm < 9 && w.cadenceRpm < 200 ? Archetype::CarefulSniper : ad >= 0 && ad < 0.35f ? Archetype::GreenMilitia : gr > 0.75f ? Archetype::HeavyAssault : ad < 0 && gr < -0.6f ? Archetype::GreenMilitia : Archetype::SteadyRifleman; s.t = wr::ai::personal(t, recette);
        using wr::npc::RoleId; roles.assign(k, wr::npc::make(t == Archetype::Officer ? RoleId::Sergeant : t == Archetype::CarefulSniper ? RoleId::Specialist : t == Archetype::GreenMilitia ? RoleId::Recruit : RoleId::Regular, uint8_t(std::clamp(U[k].faction, 0, 254)))); roles.temper(k, t); } }
    const int e = U[a].escouade; if (!g.joueur && e >= 0 && size_t(e) < cfg.size() && cfg[size_t(e)].ronde.size() > 1 && int(a) == U[a].id && (a == 0 || U[a - 1].escouade != e)) {
      std::vector<wr::ai::PointRonde> pts; for (auto& q : cfg[size_t(e)].ronde) { wr::ai::PointRonde r; r.pos = {float(q[0]), 0, float(q[1])}; pts.push_back(r); } g.ronde = true; std::vector<int> h{int(a)}; if (b - a > 1) h.push_back(int(a) + 1); g.iRonde = C.patrouille(h, pts, wr::ai::TypeRonde::Boucle); g.cfg = e; }
    if (!g.joueur && !g.ronde && e >= 0 && size_t(e) < cfg.size() && (!cfg[size_t(e)].bataillon.empty() || cfg[size_t(e)].discret)) g.cfg = e;
    G.push_back(g); if (!g.joueur && !g.ronde) G.back().objX = 1e30;   // l'ordre part au premier tick
  }
  if (G.size() > avant) rattacher(avant);
}
void IaEscouade::rattacher(size_t depuis) {   // bataillons du scénario, formés une fois : même nom, même camp
  const auto& cfg = m_.D.scenario.escouades; for (size_t a = depuis; a < G.size(); ++a) { if (G[a].cfg < 0 || G[a].ronde || G[a].bat >= 0 || cfg[size_t(G[a].cfg)].bataillon.empty()) continue; const EscouadeCfg& c = cfg[size_t(G[a].cfg)]; std::vector<int> esc; std::vector<size_t> qui;
    for (size_t b = a; b < G.size(); ++b) if (G[b].cfg >= 0 && !G[b].ronde && cfg[size_t(G[b].cfg)].bataillon == c.bataillon && cfg[size_t(G[b].cfg)].faction == c.faction) { esc.push_back(G[b].esc); qui.push_back(b); }
    if (esc.size() < 2) continue; const int n = C.bataillon(C.E[size_t(G[a].esc)].camp, esc, {float(c.objX), 0, float(c.objZ)}); for (size_t k = 0; k < qui.size(); ++k) { G[qui[k]].bat = n; G[qui[k]].rang = int(k); } }
}
void IaEscouade::detacher(Groupe& g) { if (g.bat < 0) return; C.E[size_t(g.esc)].bataillon = -1; C.B[size_t(g.bat)].rapports[size_t(g.rang)].recuA = -1e9f; }   // prise en main par le joueur : le chef de bataillon ne la compte plus
void IaEscouade::reprendre(Groupe& g) { if (g.bat >= 0) C.E[size_t(g.esc)].bataillon = g.bat; }
void IaEscouade::relever(Groupe& g) {   // les deux suivants de l'escouade, valides et au repos, prennent la ronde
  const float p = m_.D.scenario.escouades[size_t(g.cfg)].releve; wr::ai::Ronde& r = C.rondes[size_t(g.iRonde)]; if (p <= 0 || C.temps - g.releveA < p || !r.releve.empty()) return; g.releveA = C.temps; if (C.E[size_t(g.esc)].aContact) return;
  int dernier = -1; for (int h : r.hommes) for (size_t k = 0; k < g.u.size(); ++k) if (g.u[k] == h) dernier = std::max(dernier, int(k)); std::vector<int> n;
  for (size_t k = 1; k <= g.u.size() && n.size() < 2; ++k) { const int q = g.u[size_t(dernier + int(k)) % g.u.size()]; const Unite& u = m_.unites[size_t(q)]; if (debout(u) && u.pv > 50 && std::find(r.hommes.begin(), r.hommes.end(), q) == r.hommes.end()) n.push_back(q); }
  if (n.empty()) return; const EscouadeCfg& c = m_.D.scenario.escouades[size_t(g.cfg)]; C.relever(g.iRonde, n, {float(c.x), 0, float(c.z)}); m_.emettre("{\"type\":\"releve\",\"unite\":" + std::to_string(n[0]) + "}");
}

void IaEscouade::sommeil() {
  const Unite& J = m_.unites[size_t(m_.joueur)]; const double bulle = m_.D.reglages.bulleTps; auto& U = m_.unites; struct Centre { double x = 0, z = 0; int n = 0; }; std::vector<Centre> c(G.size());
  for (size_t g = 0; g < G.size(); ++g) { G[g].proche = G[g].eq.phase != Equipee::Rien;   /* partie en équipée : suivie de près jusqu'au bout, si loin qu'elle aille */ for (int k : G[g].u) if (debout(U[size_t(k)])) { const Unite& u = U[size_t(k)]; c[g].x += u.x; c[g].z += u.z; ++c[g].n; G[g].proche |= u.humain || dhypot(u.x - J.x, u.z - J.z) <= bulle; } if (c[g].n) { c[g].x /= c[g].n; c[g].z /= c[g].n; } }
  for (size_t g = 0; g < G.size(); ++g) { bool d = G[g].proche; if (!d && c[g].n) for (size_t q = 0; q < G.size() && !d; ++q) d = G[q].proche && c[q].n && C.ennemis(C.E[size_t(G[g].esc)].camp, C.E[size_t(G[q].esc)].camp) && dhypot(c[g].x - c[q].x, c[g].z - c[q].z) < SOUTIEN;
    if (d && !G[g].detail) for (int k : G[g].u) { Soldat& s = C.S[size_t(k)]; s.route.clear(); s.contacts = {}; s.prochain = s.avant = C.temps; suivi_[size_t(k)].route.clear(); suivi_[size_t(k)].fige = 0; }                                 // réveil : rien de ce qu'il croyait n'est encore vrai
    G[g].detail = d; for (int k : G[g].u) C.S[size_t(k)].actif = d; }
}

void IaEscouade::ordres(double dt) {   // l'objectif stratégique devient un ordre ; il est redonné quand une attaque brisée s'est reprise
  for (size_t k = 0; k < G.size(); ++k) if (G[k].parJoueur) tenirOrdre(int(k), dt);
  for (Groupe& g : G) if (g.iRonde >= 0 && g.detail && !g.parJoueur) relever(g);
  for (Groupe& g : G) { if (g.joueur || g.parJoueur || g.ronde || !g.detail) continue; const wr::ai::Escouade& e = C.E[size_t(g.esc)]; const Unite* t = nullptr; for (int k : g.u) if (debout(m_.unites[size_t(k)])) { t = &m_.unites[size_t(k)]; break; } if (!t) continue;
    if (e.aContact) nettoyerSeul(g); if (g.eq.phase == Equipee::Embarque || g.eq.phase == Equipee::Roule) continue;
    if (g.bat >= 0) { if (!g.rang && dhypot(t->objX - g.objX, t->objZ - g.objZ) > 2) { g.objX = t->objX; g.objZ = t->objZ; C.B[size_t(g.bat)].objectif = {float(g.objX), 0, float(g.objZ)}; } continue; }   // son chef de bataillon lui donne ses ordres
    if (investir(g, *t, dt)) continue;
    const bool change = dhypot(t->objX - g.objX, t->objZ - g.objZ) > 2, repris = !e.aContact && e.moral >= 0.45f && e.effectif != TypeOrdre::Repli; g.calme = repris ? g.calme + float(dt) : 0.f;
    const bool perdu = g.calme > 15 && (std::fabs(e.ordre.cible.x - float(g.objX)) > 5 || std::fabs(e.ordre.cible.z - float(g.objZ)) > 5); if (!change && !perdu) continue;
    g.objX = t->objX; g.objZ = t->objZ; g.calme = 0; wr::ai::Ordre o; o.cible = {float(g.objX), 0, float(g.objZ)}; const double d = dhypot(g.objX - t->x, g.objZ - t->z); o.type = d > 25 ? TypeOrdre::Bonds : TypeOrdre::Tenir;
    o.cap = d > 25 ? Point{float((g.objX - t->x) / d), 0, float((g.objZ - t->z) / d)} : Point{dsin(t->garde), 0, dcos(t->garde)}; C.ordonner(g.esc, o, LOIN); }
}

// ---- ordres du joueur
int IaEscouade::chef(const Groupe& g) const { const int c = C.E[size_t(g.esc)].chef; if (c >= 0 && debout(m_.unites[size_t(c)])) return c; for (int k : g.u) if (debout(m_.unites[size_t(k)])) return k; return -1; }
bool IaEscouade::commandable(const Groupe& g) const {   // le Commandant : toutes ses escouades, par radio ; l'Agent : celles qui peuvent l'entendre ; le Voyageur : aucune
  const Unite& J = m_.unites[size_t(m_.joueur)]; const int c = chef(g); if (c < 0 || g.joueur || !debout(J) || m_.unites[size_t(c)].faction != m_.D.scenario.factionJoueur) return false;
  return m_.statut == Statut::Commandant || (m_.statut == Statut::Agent && dhypot(m_.unites[size_t(c)].x - J.x, m_.unites[size_t(c)].z - J.z) <= C.reglages().cri);
}
bool IaEscouade::accessible(Point& p) const {   // sur un toit, dans l'eau, dans un mur : l'endroit praticable le plus proche
  if (Navigation::dansSalle(m_, p) || nav.libre(p.x, p.z)) return true;
  for (int r = 1; r <= 20; ++r) for (int k = 0; k < 16; ++k) { const double x = p.x + dsin(k * 0.39269908169872) * r * 2, z = p.z + dcos(k * 0.39269908169872) * r * 2; if (nav.libre(x, z)) { p = {float(x), 0, float(z)}; return true; } }
  return false;
}
std::vector<IaEscouade::VueEscouade> IaEscouade::escouades() const {
  std::vector<VueEscouade> r;
  for (size_t k = 0; k < G.size(); ++k) { const Groupe& g = G[k]; const int c = chef(g); if (g.joueur || c < 0 || m_.unites[size_t(c)].faction != m_.D.scenario.factionJoueur) continue;
    const wr::ai::Escouade& e = C.E[size_t(g.esc)]; const Unite& u = m_.unites[size_t(c)]; VueEscouade v{int(k), c, g.parJoueur ? (g.suit ? SUIVRE : int(g.ordre.type)) : 0, 0, int(g.u.size()), g.etat, {float(u.x), float(u.y), float(u.z)}, {float(u.objX), 0, float(u.objZ)}, e.moral, g.detail && e.aContact, commandable(g), g.detail, g.ordre.posture == wr::ai::Posture::Discrete};
    if (g.parJoueur) v.cible = g.designe ? g.vise : g.ordre.cible; for (int q : g.u) v.vivants += debout(m_.unites[size_t(q)]); r.push_back(v); }
  return r;
}
void IaEscouade::annoncer(int k, const char* etat) { Groupe& g = G[size_t(k)]; if (!g.muet) m_.emettre("{\"type\":\"ordre\",\"escouade\":" + std::to_string(k) + ",\"ordre\":" + std::to_string(g.suit ? SUIVRE : int(g.ordre.type)) + ",\"etat\":\"" + etat + "\"}"); }
void IaEscouade::emettreOrdre(Groupe& g, Point de) { g.emis = C.temps; g.etat = EtatOrdre::Transmis; g.calme = g.casse = 0; C.ordonner(g.esc, g.ordre, de); }

bool IaEscouade::ordre(int groupe, int type, bool discret, const Point* ou, std::string& refus) {
  if (groupe < 0 || size_t(groupe) >= G.size() || type < 0 || type > SUIVRE) { refus = "ordre inconnu"; return false; }
  Groupe& g = G[size_t(groupe)]; if (m_.statut == Statut::Voyageur) { refus = "un Voyageur ne commande pas d'escouade"; return false; }
  if (!commandable(g)) { refus = m_.statut == Statut::Agent && chef(g) >= 0 && m_.unites[size_t(chef(g))].faction == m_.D.scenario.factionJoueur ? "escouade hors de portée de voix" : "cette escouade ne répond pas à vos ordres"; return false; }
  const Unite &J = m_.unites[size_t(m_.joueur)], &u = m_.unites[size_t(chef(g))]; const Point ici{float(J.x), 0, float(J.z)}, la{float(u.x), 0, float(u.z)}; const TypeOrdre t = type == SUIVRE ? TypeOrdre::Tenir : TypeOrdre(type);
  if (t == TypeOrdre::Autonome) {
    if (g.parJoueur) for (int k : g.u) { m_.unites[size_t(k)].objX = g.avX; m_.unites[size_t(k)].objZ = g.avZ; }
    g.parJoueur = g.suit = g.designe = false; g.etat = EtatOrdre::Aucun; g.ordre = {}; g.objX = 1e30; reprendre(g); if (g.ronde) C.ordonner(g.esc, {}, ici); return true; }
  const bool attaque = t == TypeOrdre::Supprimer || t == TypeOrdre::DeborderGauche || t == TypeOrdre::DeborderDroite; Point but = ou ? Point{ou->x, 0, ou->z} : la; bool designe = false;
  if (type == SUIVRE) but = ici;
  else if (attaque) { designe = ou != nullptr; if (!ou) { const wr::ai::Contact* c = C.menace(u.id); if (!c) { refus = "aucun ennemi signalé : désignez un endroit"; return false; } but = {c->pos.x, 0, c->pos.z}; } }
  else if (t == TypeOrdre::Bonds && !ou) { refus = "désignez un endroit"; return false; }
  else if (t == TypeOrdre::Repli && !ou) { double best = 1e30; const wr::ai::Contact* c = C.menace(u.id); if (c) { const double d = std::max(1.0, dhypot(la.x - c->pos.x, la.z - c->pos.z)); but = {float(la.x + (la.x - c->pos.x) / d * 80), 0, float(la.z + (la.z - c->pos.z) / d * 80)}; }
    for (auto& s : m_.structures) if ((s.c.role == Role::AvantPoste || s.c.role == Role::QG) && s.c.faction == u.faction && s.etat != 2) { const double d = dhypot(s.c.x - u.x, s.c.z - u.z); if (d < best) { best = d; but = {float(s.c.x), 0, float(s.c.z + s.c.p * 0.5 + 6)}; } }
    if (best > 1e29 && !c) { refus = "nulle part où se replier : désignez un endroit"; return false; } }
  int bat = -1; if (t == TypeOrdre::Nettoyer) { bat = batiment(ou ? but : la, ou ? 6 : 40); if (bat < 0) { refus = ou ? "ce bâtiment n'a pas d'intérieur accessible" : "aucun bâtiment à nettoyer à proximité"; return false; } }
  const Point vise = but; if (t == TypeOrdre::Supprimer) but = la;                                                              // fixer : depuis où l'on est
  if (!accessible(but)) { refus = "endroit inaccessible"; return false; }
  if (!g.parJoueur) { g.avX = u.objX; g.avZ = u.objZ; }
  detacher(g); g.parJoueur = true; g.suit = type == SUIVRE; g.muet = g.arrive = false; g.designe = designe; g.vise = vise; g.ordre = {}; g.ordre.type = t; g.ordre.posture = discret ? wr::ai::Posture::Discrete : attaque ? wr::ai::Posture::Agressive : wr::ai::Posture::Defensive; g.ordre.cible = but;
  const double d = dhypot(vise.x - la.x, vise.z - la.z); if (d > 3 && type != SUIVRE) g.ordre.cap = {float((vise.x - la.x) / d), 0, float((vise.z - la.z) / d)}; else if (type != SUIVRE) g.ordre.cap = {dsin(J.lacet), 0, dcos(J.lacet)};   // sur place : couvrir là où regarde celui qui commande
  if (t == TypeOrdre::Repli) g.ordre.cap = g.ordre.cap * -1.f;                                                                     // on se replie face à la menace
  if (bat >= 0) { g.ordre.pieces = salles(bat, la); g.ordre.cible = C.pieces[size_t(g.ordre.pieces[0])].portes[0].pos; g.ordre.posture = wr::ai::Posture::Agressive; }
  emettreOrdre(g, ici); return true;
}
int IaEscouade::batiment(Point p, double marge) const {   // bâtiment ouvert le plus proche de ce point
  int r = -1; double bd = marge; for (size_t k = 0; k < m_.interieurs.size(); ++k) { const Structure& s = m_.structures[size_t(m_.interieurs[k].structure)]; if (s.etat == 2) continue; double lx, lz; Monde::versLocal(s, p.x, p.z, lx, lz);
    const double d = dhypot(std::max(0.0, std::fabs(lx) - s.c.l * 0.5), std::max(0.0, std::fabs(lz) - s.c.p * 0.5)); if (d < bd) { bd = d; r = int(k); } }
  return r;
}
std::vector<int> IaEscouade::salles(int k, Point depuis) {   // toutes les salles, dans l'ordre depuis la porte la plus proche : chacune par la porte qui donne sur la précédente
  const Interieur& q = m_.interieurs[size_t(k)]; const Structure& s = m_.structures[size_t(q.structure)]; const auto P = [&](double x, double z) { double a, b; Monde::versMonde(s, x, z, a, b); return Point{float(a), 0, float(b)}; };
  const int N = q.parNiveau(); const Passage* entree = nullptr; float bd = 1e9f; for (const Passage& p : q.portes) if (p.a < 0) { const float d = wr::anim::norme(P(p.x, p.z) - depuis); if (d < bd) { bd = d; entree = &p; } } std::vector<int> r; if (!entree) return r;
  const auto contour = [&](int c) { const Pan t = q.libre(c); std::vector<Point> v{P(t.x - t.hx, t.z - t.hz), P(t.x + t.hx, t.z - t.hz), P(t.x + t.hx, t.z + t.hz), P(t.x - t.hx, t.z + t.hz)}; for (Point& o : v) o.y = t.y0; return v; };
  const auto battants = [&](int c) { std::vector<wr::ai::Porte> v; for (const Passage& o : q.portes) if (o.a == c || o.b == c) { Point ou = P(o.x, o.z); ou.y = o.y; v.push_back({ou, P(o.dx, o.dz) - P(0, 0), o.largeur}); } return v; };
  for (int e = 0; e < q.niveaux; ++e) for (int i = 0, de = e ? q.esc.salle : entree->b; i < N; ++i) { const int k0 = i < N - de ? de + i : N - 1 - i, c = e * N + k0; const bool sens = k0 > de;
    if (e && !i) {   // on arrive par l'escalier : on se regroupe au pied, on débouche dans la salle du dessus
      const Escalier& w = q.esc; const float y = 3.f * float(e), l = w.course + 0.6f; Point a = P(w.x - w.ux * 0.6f + w.wx * 1.3f, w.z - w.uz * 0.6f + w.wz * 1.3f), b = P(w.x + w.ux * l + w.wx * 1.3f, w.z + w.uz * l + w.wz * 1.3f), m = P(-w.wx, -w.wz) - P(0, 0); a.y = y - 3; b.y = y; wr::ai::Porte p{a, m, 1.2f}; p.escalier = true; p.haut = b; r.push_back(C.piece(contour(c), {p}, battants(c))); continue; }
     const Passage* p = i ? nullptr : entree; for (const Passage& o : q.portes) if (i && o.a >= 0 && (sens ? o.b == c : o.a == c)) p = &o; if (!p) break; const float d = !i || sens ? 1.f : -1.f;
    const Point o = P(0, 0), m = P(p->dx * d, p->dz * d); Point a = P(p->x, p->z); a.y = p->y; r.push_back(C.piece(contour(c), {wr::ai::Porte{a, m - o, p->largeur}}, battants(c))); }
  return r;
}
void IaEscouade::nettoyerSeul(Groupe& g) {   // un ennemi confirmé s'est caché dans un bâtiment ouvert tout proche : au moins trois hommes, qui tiennent le moral, vont l'y chercher
  const wr::ai::Escouade& e = C.E[size_t(g.esc)]; const int c = chef(g); if (c < 0 || C.temps - g.nettoieA < 40 || e.ordre.type == TypeOrdre::Nettoyer || e.effectif == TypeOrdre::Repli || e.moral < 0.6f) return;
  const wr::ai::Contact* k = C.menace(c); if (!k || k->visible || !k->confirme || C.temps - k->vuA < 4 || C.temps - k->vuA > 20) return; const Unite& u = m_.unites[size_t(c)]; if (dhypot(k->pos.x - u.x, k->pos.z - u.z) > 35) return; int n = 0; for (int q : g.u) n += debout(m_.unites[size_t(q)]); if (n < 3) return;
  const int b = batiment(k->pos, 0.5); if (b < 0) return; g.nettoieA = C.temps; const Point la{float(u.x), 0, float(u.z)}; C.nettoyer(g.esc, salles(b, la), la); m_.emettre("{\"type\":\"nettoyage\",\"escouade\":" + std::to_string(groupe_[size_t(c)]) + ",\"etat\":\"debut\"}");
}

void IaEscouade::tenirOrdre(int k, double dt) {
  Groupe& g = G[size_t(k)]; const wr::ai::Escouade& e = C.E[size_t(g.esc)]; const int c = chef(g); if (c < 0) { g.parJoueur = false; g.etat = EtatOrdre::Aucun; return; } const Unite &u = m_.unites[size_t(c)], &J = m_.unites[size_t(m_.joueur)];
  if (g.etat == EtatOrdre::Transmis) {
    if (e.ordre.accuse && e.ordre.emisA >= g.emis) { g.etat = EtatOrdre::EnCours; for (int q : g.u) { m_.unites[size_t(q)].objX = g.ordre.cible.x; m_.unites[size_t(q)].objZ = g.ordre.cible.z; } if (g.designe && g.detail) C.signaler(c, -1, g.vise); m_.unites[size_t(c)].radio = 2.5f; annoncer(k, "recu"); }
    else if (C.temps - g.emis > 1.5f) { annoncer(k, "sans_reponse"); g.parJoueur = g.suit = g.muet = g.designe = false; g.etat = EtatOrdre::SansReponse; g.objX = 1e30; reprendre(g); }   // le chef est tombé avant de l'entendre
    return; }
  if (g.ordre.type == TypeOrdre::Nettoyer) { int claires = 0, faites = 0; for (int q : g.ordre.pieces) { claires += C.pieces[size_t(q)].etat == wr::ai::EtatPiece::Claire; faites += C.pieces[size_t(q)].etat != wr::ai::EtatPiece::Inconnue; }
    if (faites == int(g.ordre.pieces.size())) { g.arrive = true; g.etat = EtatOrdre::EnPlace; annoncer(k, claires == faites ? "nettoye" : "incomplet"); g.ordre.type = TypeOrdre::Tenir; g.ordre.cible = C.pieces[size_t(g.ordre.pieces.back())].centre; g.ordre.posture = wr::ai::Posture::Defensive; g.ordre.pieces.clear(); g.designe = false; C.ordonner(g.esc, g.ordre, {float(u.x), 0, float(u.z)}); return; } }
  if (g.suit && debout(J) && C.temps - g.emis > 1.5f && dhypot(J.x - g.ordre.cible.x, J.z - g.ordre.cible.z) > 8) { Point p{float(J.x), 0, float(J.z)}; if (accessible(p)) { g.ordre.cible = p; g.muet = true; emettreOrdre(g, p); return; } }
  const bool tordu = g.detail && (e.effectif != g.ordre.type || std::fabs(e.ordre.cible.x - g.ordre.cible.x) > 5 || std::fabs(e.ordre.cible.z - g.ordre.cible.z) > 5); g.casse = tordu ? g.casse + float(dt) : 0.f;
  if (g.casse > 1) { if (g.etat != EtatOrdre::Rompu) { g.etat = EtatOrdre::Rompu; g.muet = false; annoncer(k, "rompu"); }
    g.calme = !e.aContact && e.moral >= 0.45f && e.effectif != TypeOrdre::Repli ? g.calme + float(dt) : 0.f; if (g.calme > 15) { g.designe = false; emettreOrdre(g, LOIN); } return; }
  if (tordu) return;
  const bool place = g.ordre.type != TypeOrdre::Nettoyer && dhypot(u.x - g.ordre.cible.x, u.z - g.ordre.cible.z) < g.ordre.rayon + 5; g.etat = place ? EtatOrdre::EnPlace : EtatOrdre::EnCours; if (place && !g.arrive) { g.arrive = true; annoncer(k, "en_place"); }
}

void IaEscouade::marche(int k) { Groupe& g = G[size_t(k)]; detacher(g); g.bat = -1; g.parJoueur = g.suit = g.designe = g.ronde = false; g.iRonde = -1; g.etat = EtatOrdre::Aucun; g.ordre = {}; g.objX = 1e30; for (int q : g.u) C.S[size_t(q)].ronde = -1; }
void IaEscouade::choc(double x, double z, float rayon, float force) { for (Soldat& s : C.S) if (s.vivant()) { const float d = float(dhypot(s.pos.x - x, s.pos.z - z)); if (d < rayon) s.stress = std::min(1.f, s.stress + force * (1 - d / rayon)); } }
void IaEscouade::ebranler(int f, const std::vector<char>& ou, float force) { for (size_t k = 0; k < C.S.size() && k < m_.unites.size(); ++k) { const Unite& u = m_.unites[k]; const int s = m_.strat->secteurDe(u.x, u.z); if (!u.humain && u.faction == f && s >= 0 && size_t(s) < ou.size() && ou[size_t(s)] && C.S[k].vivant()) C.S[k].stress = std::min(1.f, C.S[k].stress + force); } }
bool IaEscouade::renseigner(int faction, double x, double z, float rayon, float portee) {   // écho radar proche : l'escouade la plus voisine sait qu'il y a quelqu'un, ni qui ni combien
  int g = -1; double best = portee; for (size_t k = 0; k < G.size(); ++k) { const int c = chef(G[k]); if (G[k].joueur || !G[k].detail || c < 0 || m_.unites[size_t(c)].faction != faction || C.E[size_t(G[k].esc)].aContact) continue; const double d = dhypot(m_.unites[size_t(c)].x - x, m_.unites[size_t(c)].z - z); if (d < best) { best = d; g = int(k); } }
  if (g < 0) return false; C.signaler(chef(G[size_t(g)]), -1, {float(x), 0, float(z)}, rayon); return true;
}

void IaEscouade::avant(double dt) {
  auto& U = m_.unites; if (U.size() < C.S.size()) return; nav.actualiser(); relations(); ajouter(); const bool reprise = m_.ticks != dernier_ + 1; dernier_ = m_.ticks;
  for (size_t k = 0; k < U.size(); ++k) { const Unite& u = U[k]; Soldat& s = C.S[k]; s.pos = ici(u); if (!debout(u)) { s.sante = 0; continue; }
    s.regard = {dsin(u.lacet), 0, dcos(u.lacet)}; s.vitesse = std::sqrt(u.vx * u.vx + u.vz * u.vz); s.accroupi = u.couvert; s.couche = u.pose > 0.7f; s.suspect = u.vehicule >= 0 && u.port && m_.parc->V[size_t(u.vehicule)].tubes.empty() ? 0.06f : u.port == 2 && s.vitesse < 3 ? 0.12f : u.port == 1 ? 0.75f : 1.f; if (s.accroupi && C.visibilite < 0.7f && s.vitesse < 2) s.suspect *= s.vitesse < 0.3f ? 0.3f : 0.4f;   // ramassé dans le noir, on ne le distingue pas d'un muret
  s.sante = std::max(0.001f, u.pv / 100); s.jambe = u.jambe; s.bras = u.bras;
    s.portee = m_.D.armes[size_t(u.arme) % m_.D.armes.size()].portee * 0.7f; s.munitions = u.enraye || u.recharge > 0 || u.poche.t > 0 ? 0.f : float(u.munitions) / float(std::max(1, m_.D.armes[size_t(u.arme) % m_.D.armes.size()].chargeur)); s.grenades = u.lancer == 0 && u.recharge <= 0 && u.poche.t <= 0 ? u.grenades : 0; s.moral = std::min(s.moral, 0.6f + 0.4f * std::clamp(m_.factions[size_t(u.faction)].moral, 0.f, 1.f)); if (m_.strat && !u.humain) s.moral = std::min(s.moral, m_.strat->plafondMoral(u));
    if (reprise) { s.contacts = {}; s.stress = 0; s.route.clear(); } }                                                                                    // retour de la vue stratégique : des heures ont passé
  if (m_.strat && m_.ticks % 40 == 1) for (Groupe& g : G) if (const int c = chef(g); c >= 0) C.E[size_t(g.esc)].radio = m_.strat->delaiRadio(m_.unites[size_t(c)].x, m_.unites[size_t(c)].z, m_.unites[size_t(c)].faction);
  sommeil(); equipees(dt); ordres(dt); const Unite& J = U[size_t(m_.joueur)]; C.camera = {float(J.x), 0, float(J.z)}; C.visibilite = float(m_.porteeVue() / std::max(1.f, m_.D.reglages.perception));
  for (size_t k = 0; k < U.size(); ++k) { Suivi& v = suivi_[k]; v.son -= float(dt); if (C.S[k].present() && C.S[k].vitesse > 3 && v.son <= 0) { v.son = 0.5f; C.pasEntendu(int(k)); } }
  for (const Unite& u : U) if (u.cac.geste == 4 && u.cac.victime && debout(u)) C.S[size_t(u.id)].contacts = {};   // étranglé : il ne peut prévenir personne
  C.pas(float(dt)); for (size_t k = 0; k < G.size(); ++k) traquer(int(k), dt);   // avant le premier coup de feu
  for (size_t k = 0; k < U.size(); ++k) if (C.S[k].present()) U[k].suppression = C.S[k].stress;
  civils(dt);
}

bool IaEscouade::suivre(Unite& u, Suivi& v, double x, double z, float vitesse, double dt, float etage) {   // itinéraire hors combat, refait si le but change
  v.refaire -= float(dt); if (dhypot(x - v.butX, z - v.butZ) > 3 || std::fabs(etage - v.butY) > 1.5f || (v.route.empty() && v.refaire <= 0)) { v.butX = x; v.butZ = z; v.butY = etage; v.etape = 0; v.refaire = 3; if (!nav.chemin(ici(u), {float(x), etage, float(z)}, v.route)) v.route.clear(); }
  while (v.etape < v.route.size() && dhypot(v.route[v.etape].x - u.x, v.route[v.etape].z - u.z) < 0.8) ++v.etape; if (v.etape >= v.route.size()) { v.route.clear(); deplacer(m_, u, 0, 0, dt); return false; }
  const double dx = v.route[v.etape].x - u.x, dz = v.route[v.etape].z - u.z, d = dhypot(dx, dz), k = vitesse * wr::ai::gait_scale(wr::ai::injury_state(u.jambe, u.bras, u.pv / 100), u.jambe); if (d > 1) m_.franchir(u, dx, dz); deplacer(m_, u, float(dx / d * k), float(dz / d * k), dt); u.lacet = float(u.lacet + std::clamp(angle(datan2(dx, dz) - u.lacet), -ROTATION * dt, ROTATION * dt)); return true;
}

int IaEscouade::corpsUtile(const Unite& u, double portee) const {   // le mort le plus proche qui a encore des cartouches
  int r = -1; double best = portee; for (const Unite& m : m_.unites) if (!debout(m) && m.munitions + m.reserve > 0 && !m_.D.armes[size_t(m.arme) % m_.D.armes.size()].poing && std::fabs(m.y - u.y) < 1.5) { const double d = dhypot(m.x - u.x, m.z - u.z); if (d < best) { best = d; r = m.id; } } return r;
}
bool IaEscouade::equiper(Unite& u, const Soldat& s, double dt) {
  using namespace wr::inv; auto& q = u.poche; const wr::ai::Contact* c = C.menace(u.id); const bool vu = c && c->visible; const auto commencer = [&](uint8_t g, float t) { q.lache = false; q.sol = -1; q.geste = g; q.t = t; q.pv = u.pv; u.recharge = 0; };
  if (q.t > 0) { if (q.geste != 2 && (vu || u.pv < q.pv - 0.5f || s.intention.geste == Geste::Fuir)) { q.t = 0; q.geste = 0; return false; }   // pansement et fouille s'abandonnent s'il voit un ennemi, s'il est touché ou s'il doit fuir une grenade ; rien n'est perdu
    if ((q.t -= float(dt)) <= 0) { const uint8_t g = q.geste; q.t = 0; q.geste = 0; if (g == 1 && q.pansements) { --q.pansements; ++m_.gestes.pansements; u.pv = std::min(100.f, u.pv + 25); u.jambe = std::max(0.f, u.jambe - 0.5f); u.bras = std::max(0.f, u.bras - 0.5f); }
      if (g == 2 && q.lache) { q.lache = false; ++m_.gestes.degaines; } else if (g == 2) { m_.gestes.degaines += !q.enPoing; m_.echangerArme(u); } if (g == 3 && q.sol >= 0) { m_.reprendreAuSol(u, q.sol); q.sol = -1; } else if (g == 3 && q.corps >= 0 && !debout(m_.unites[size_t(q.corps)])) m_.fouiller(u, m_.unites[size_t(q.corps)]); return false; }
    return q.geste != 2; }
  if (u.lancer != 0 || m_.mainsPrises(u) || s.intention.grenade || s.intention.geste == Geste::Fuir) return false; const Arme& a = m_.D.armes[size_t(u.arme) % m_.D.armes.size()]; KitView v; v.sidearm_out = q.enPoing; v.jammed = u.enraye; v.enemy_visible = vu; v.in_fight = s.alerte == wr::ai::Alerte::Combat; v.covered = s.aAbri || u.couvert || u.adosse; v.mag = u.munitions; v.reserve = u.reserve; v.bandages = q.pansements;
  if (q.arme >= 0) { v.other_mag = q.munitions; v.other_reserve = q.reserve; } if (vu) v.enemy_m = float(dhypot(c->pos.x - u.x, c->pos.z - u.z)); v.reload_s = u.recharge > 0 ? u.recharge : a.rechargement * (1 + u.bras); v.health = u.pv / 100; v.wound = std::max(u.jambe, u.bras); v.arm = u.bras; v.stress = s.stress;
  switch (decide_kit(v)) { case KitAction::DrawSidearm: { const float t = m_.dureeChange(u, q.arme, draw_time(EquipAnchor::HolsterRight, {})); const bool tombe = u.bras > ARM_DROP && u.port != 1 && m_.lacherArme(u);   /* à la bretelle, elle y reste */ commencer(2, t); q.lache = tombe; return false; } case KitAction::BackToLong: commencer(2, m_.dureeChange(u, q.arme, draw_time(EquipAnchor::BackSlingLeft, {}))); return false; case KitAction::Bandage: commencer(1, use_time(ItemKind::MedBandage)); return true; default: break; }
  if (!vu && u.bras <= ARM_DROP) if (const ArmeSol* o = sonArme(u, 1.2)) { const int id = o->id; commencer(3, 1.4f); q.sol = id; q.corps = -1; return true; }   // le bras va mieux : il se baisse et reprend son arme
  if (!vu && (q.enPoing ? q.munitions + q.reserve <= 0 : u.munitions + u.reserve <= 0)) if (const int k = corpsUtile(u, 1.6); k >= 0) { q.corps = k; commencer(3, 2.f); return true; }
  return false;
}
const ArmeSol* IaEscouade::sonArme(const Unite& u, double portee) const {   // celle qu'il a lâchée, s'il n'a plus que son arme de poing
  if (u.humain || u.poche.arme >= 0 || m_.armesSol.empty() || !m_.D.armes[size_t(u.arme) % m_.D.armes.size()].poing) return nullptr; for (const ArmeSol& a : m_.armesSol) if (a.qui == u.id && std::fabs(a.y - u.y) < 1.5 && dhypot(a.x - u.x, a.z - u.z) < portee) return &a; return nullptr;
}
void IaEscouade::replier(Unite& u, Suivi& v, double dt) {   // plus une cartouche, ou grièvement blessé hors du combat : vers l'avant-poste ami le plus proche
  double best = 1e30, tx = u.objX, tz = u.objZ;
  for (auto& s : m_.structures) if ((s.c.role == Role::AvantPoste || s.c.role == Role::QG) && s.c.faction == u.faction && s.etat != 2) { const double d = dhypot(s.c.x - u.x, s.c.z - u.z); if (d < best) { best = d; tx = s.c.x; tz = s.c.z + s.c.p * 0.5 + 3; } }
  if ((u.poche.enPoing ? u.poche.munitions + u.poche.reserve : u.munitions + u.reserve) <= 0) if (const int k = corpsUtile(u, std::min(25.0, best)); k >= 0) { tx = m_.unites[size_t(k)].x; tz = m_.unites[size_t(k)].z; }   // un mort bien pourvu, plus près que l'avant-poste
  u.etat = EtatUnite::Repli; u.couvert = u.couche = false; u.cible = -1; if (dhypot(tx - u.x, tz - u.z) > 1.5) suivre(u, v, tx, tz, C.reglages().course, dt); else deplacer(m_, u, 0, 0, dt);
  if (best < m_.D.reglages.ravitaillementRayon) u.pv = std::max(u.pv, std::min(100.f, u.pv + 2 * float(dt)));
}

bool IaEscouade::adosser(Unite& u, Suivi& v, const Soldat& s) const {   // à l'angle d'un bâtiment, entre deux rafales : debout, dos au mur. Cloué, sans mur assez haut ou loin de l'abri : accroupi comme avant
  if (!s.aAbri || s.cloue || s.intention.geste != Geste::Appuyer || !s.intention.accroupi || dhypot(u.x - s.abri.pos.x, u.z - s.abri.pos.z) > (u.adosse || v.murDe == s.cleAbri ? 0.95 : 0.8)) return false;
  if (v.murDe != s.cleAbri) { v.murDe = s.cleAbri; v.mur = false; v.murD = 1.3f; const float y = nav.sol(s.abri.pos.x, s.abri.pos.z) + s.abri.pos.y + 1.7f;
    for (int k = 0; k < 16; ++k) { const float dx = float(dsin(k * 0.39269908169872)), dz = float(dcos(k * 0.39269908169872)); float d; int b; if (m_.physique->raycast(s.abri.pos.x, y, s.abri.pos.z, dx, 0, dz, 1.3f, d, b) && b >= 0 && d < v.murD) { v.mur = true; v.murD = d; v.murX = dx; v.murZ = dz; } }
    v.murLong = 0; if (v.mur) for (float cote : {-1.f, 1.f}) { const auto plein = [&](float l) { float d; int b; const float lx = v.murZ * l, lz = -v.murX * l; return m_.physique->raycast(s.abri.pos.x + lx, y, s.abri.pos.z + lz, v.murX, 0, v.murZ, 1.3f, d, b) && b >= 0 && std::fabs(d - v.murD) < 0.1f; }; if (plein(cote * 0.35f) && plein(cote * 0.7f) && plein(cote * 0.9f) && !plein(-cote * 1.0f)) v.murLong = cote * 0.4f; } }   // le mur s'arrête d'un côté : c'est l'angle. Entre deux rafales il s'en écarte de 40 cm, le dos contre le mur (DÉCLARÉ)
  if (!v.mur) return false; if (v.murLong != 0 && ((u.x - s.abri.pos.x) * v.murZ - (u.z - s.abri.pos.z) * v.murX) * v.murLong < -0.12 * std::fabs(v.murLong)) return false;   // encore devant l'angle, sans mur dans le dos : il revient d'abord derrière
  // à l'angle, il se penche pour voir, puis se rentre ; à couvert sous un feu nourri, il n'y pense pas. Le geste est celui de MGS2 : 0,28 m de côté (MESURÉ)
  float penche = 0; u.coin = v.murLong > 0 ? 1 : v.murLong < 0 ? -1 : 0; u.guet = 0; if (u.coin) { using namespace wr::cover; v.guet += float(TICK); const float t = v.guet - (LOOK_EVERY_S + 0.13f * float(u.id % 8)); if (t > LOOK_S) v.guet = -1; else if (t > 0) { u.guet = t; penche = look(t) * LOOK_M; } else if (s.stress > 0.75f) v.guet = std::min(v.guet, 0.f); }
  const double q = std::max(0.f, v.murD - 0.4f), long_ = v.murLong - double(u.coin) * penche, x = s.abri.pos.x + v.murX * q + v.murZ * long_, z = s.abri.pos.z + v.murZ * q - v.murX * long_; u.mur = float(datan2(-v.murX, -v.murZ)); u.couvert = false;
  const double d = dhypot(x - u.x, z - u.z); const float vit = float(std::min(0.75, d / TICK * 0.5)); deplacer(m_, u, d > 0.02 ? float((x - u.x) / d) * vit : 0.f, d > 0.02 ? float((z - u.z) / d) * vit : 0.f, TICK); return true;
}
bool IaEscouade::derriereMuret(Unite& u, const Soldat& s, double dt) const {   // son abri est un muret : accroupi contre lui tant qu'il ne se découvre pas, même cloué ou en rechargeant
  const auto& i = s.intention; if (!s.aAbri || !i.accroupi || u.lancer > 0 || (i.geste != Geste::Appuyer && i.geste != Geste::Clouer && i.geste != Geste::Recharger && i.geste != Geste::Couvrir) || dhypot(u.x - s.abri.pos.x, u.z - s.abri.pos.z) > 0.8) { u.muret = 0; return false; }
  return m_.abriter(u, dt);
}
void IaEscouade::agir(Unite& u, double dt) {
  if (!connu(u.id)) return; const uint8_t muret = u.muret; u.muret = 0; Soldat& s = C.S[size_t(u.id)]; Suivi& v = suivi_[size_t(u.id)]; const wr::ai::Intention& i = s.intention;
  if (u.cacRepos <= 0) if (int geste = 0, k = m_.cacCible(u, geste); k >= 0 && C.ennemis(s.camp, C.S[size_t(k)].camp) && m_.hostiles(u, m_.unites[size_t(k)])) { wr::melee::View w; const Unite& o = m_.unites[size_t(k)]; w.distance = float(dhypot(o.x - u.x, o.z - u.z)); w.victim_cos = geste >= 3 ? -1.f : 1.f; w.victim_aware = geste != 4;
    const bool su = sait(u, o); if (su && wr::melee::ai_wants(w, u.munitions > 0 && u.recharge <= 0 && !u.enraye && u.poche.t <= 0) && m_.attaquerCac(u)) { u.etat = EtatUnite::Engagement; return; } }
  if (s.alerte != wr::ai::Alerte::Calme && u.cacRepos <= 0 && u.jambe < 0.5f && m_.cacLibre(u)) for (const wr::ai::Contact& c : s.contacts) {   // aller au contact : dans le dos d'un homme qui ne se doute de rien, ou sur un ennemi tout proche quand l'arme est vide
    if (c.cible < 0 || !c.visible || size_t(c.cible) >= m_.unites.size()) continue; const Unite& o = m_.unites[size_t(c.cible)]; const double dx = o.x - u.x, dz = o.z - u.z, d = dhypot(dx, dz); if (d < 0.1 || d > wr::melee::STALK_M || std::fabs(o.y - u.y) > 0.4 || !m_.cacLibre(o) || !m_.hostiles(u, o)) continue;
    wr::melee::View w; w.distance = float(d); w.victim_cos = float(-(dsin(o.lacet) * dx + dcos(o.lacet) * dz) / d); w.victim_aware = o.humain ? w.victim_cos > -0.3f : sait(o, u); w.victim_busy = o.recharge > 0 || o.enraye || o.munitions <= 0 || o.poche.t > 0; w.attacker_health = u.pv / 100; const float vit = wr::melee::ai_closes(w, u.munitions > 0 && u.recharge <= 0 && !u.enraye && u.poche.t <= 0, s.stress); if (vit <= 0) continue;
    bool pris = false; for (const Unite& q : m_.unites) pris |= q.id != u.id && q.faction == u.faction && debout(q) && dhypot(q.x - o.x, q.z - o.z) < d; float r; int b; if (pris || (m_.physique && m_.physique->raycast(float(u.x), float(u.y + 0.7), float(u.z), float(dx / d), 0, float(dz / d), float(d), r, b))) continue;   // un seul y va, le plus proche, en ligne droite
    u.stress = s.stress; u.alerte = 2; u.adosse = u.couvert = u.couche = false; u.cible = o.id; u.etat = EtatUnite::Engagement; u.lacet = float(u.lacet + std::clamp(angle(datan2(dx, dz) - u.lacet), -ROTATION * dt, ROTATION * dt)); u.tangage = 0; deplacer(m_, u, float(dx / d) * vit, float(dz / d) * vit, dt); return; }
  if (soupconner(u, v, s, dt)) { u.stress = s.stress; u.alerte = 1; return; }
  if (ecouterTemoin(u, v, s, dt)) { u.stress = s.stress; u.alerte = 0; u.adosse = u.couvert = false; return; }
  if (approcher(u, v, s, dt)) { u.stress = s.stress; u.alerte = 1; return; }
  if (vehicules(u, v, s, dt)) { u.stress = s.stress; u.alerte = s.alerte == wr::ai::Alerte::Calme ? 0 : 1; u.adosse = false; return; }
  if (porter(u, v, s, dt)) { u.stress = s.stress; u.alerte = s.alerte == wr::ai::Alerte::Combat ? 2 : s.alerte == wr::ai::Alerte::Calme ? 0 : 1; return; }
  if (caisses(u, v, s, dt)) { u.stress = s.stress; u.alerte = s.alerte == wr::ai::Alerte::Combat ? 2 : s.alerte == wr::ai::Alerte::Calme ? 0 : 1; u.adosse = false; v.repli = false; return; }
  if (!m_.conteneurs || !m_.conteneurs->aServir(u)) m_.ravitailler(u); const bool occupe = equiper(u, s, dt); const Arme& a = m_.D.armes[size_t(u.arme) % m_.D.armes.size()];
  if (u.poche.t <= 0 && u.recharge <= 0 && u.reserve > 0) { if (u.enraye) u.recharge = a.rechargement * 1.5f; else if (u.munitions <= 0 || (i.recharger && u.munitions < a.chargeur)) u.recharge = a.rechargement * (1 + u.bras); }
  u.stress = s.stress; u.alerte = s.alerte == wr::ai::Alerte::Combat ? 2 : s.alerte == wr::ai::Alerte::Calme ? 0 : 1; u.adosse = false;
  if (occupe) { deplacer(m_, u, 0, 0, dt); u.couvert = true; u.cible = -1; u.etat = EtatUnite::Couverture; return; }   // accroupi, arrêté, le temps du geste
  const bool calme = s.alerte != wr::ai::Alerte::Combat, sec = (u.munitions <= 0 && u.reserve <= 0 && !(calme && (u.depot >= 0 || u.cache >= 0))) || (calme && u.poche.enPoing && u.depot < 0 && u.cache < 0 && u.poche.munitions + u.poche.reserve <= 0); v.repli = sec || (calme && u.pv < (v.repli ? 60 : 30)); if (v.repli) { replier(u, v, dt); return; }
  if (calme && u.bras <= wr::inv::ARM_DROP && u.poche.t <= 0) if (const ArmeSol* o = sonArme(u, 25)) { u.etat = EtatUnite::Repli; u.couvert = u.couche = false; u.cible = -1; suivre(u, v, o->x, o->z, C.reglages().course * 0.6f, dt); return; }   // plus personne en vue : il retourne la chercher

  if (i.grenade) m_.armerGrenade(u, i.tirSur.x, i.tirSur.z);
  if (u.lancer > 0) { deplacer(m_, u, 0, 0, dt); u.lacet = float(u.lacet + std::clamp(angle(datan2(u.lancerX - u.x, u.lancerZ - u.z) - u.lacet), -ROTATION * dt, ROTATION * dt)); u.couvert = false; u.etat = EtatUnite::Engagement; return; }   // debout, arrêté, le temps du geste
  const wr::ai::Contact* c = C.menace(u.id); u.cible = c && c->visible ? c->cible : -1; u.couvert = i.accroupi; u.couche = i.geste == Geste::Clouer && !s.aAbri && !a.explosif && i.vitesse <= 0;   // cloué en terrain nu : à plat ventre
  const bool attend = enTraque(groupeDe(u.id)), feutre = (attend || discrete(groupeDe(u.id))) && s.stress < 0.3f && s.alerte != wr::ai::Alerte::Combat;   // à pas de loup : moins de 3 m/s, on ne l'entend pas
  bool pres = false; if (feutre) { for (const wr::ai::Contact& o : s.contacts) pres |= o.cible >= 0 && C.temps - o.vuA < 20 && dhypot(o.pos.x - u.x, o.pos.z - u.z) < APPROCHE_M; if (pres || attend) u.couvert = true; }   // en vue de l'ennemi, il finit accroupi
  switch (i.geste) { case Geste::Decrocher: case Geste::Fuir: u.etat = EtatUnite::Repli; break; case Geste::Couvrir: case Geste::Clouer: case Geste::Recharger: u.etat = EtatUnite::Couverture; break; case Geste::Appuyer: case Geste::Nettoyer: u.etat = EtatUnite::Engagement; break;
    case Geste::Manoeuvrer: u.etat = c ? EtatUnite::Engagement : EtatUnite::Patrouille; break; default: u.etat = EtatUnite::Patrouille; }
  Point vers = i.destination; float allure = i.vitesse; if (Visee& w = v.visee; c && c->visible && c->cible >= 0 && i.viser && !i.accroupi && !u.poche.t) {   // la cible est en vue, un mur ou un des siens coupe la ligne du canon : un pas de côté, et il y reste tant qu'il la voit
      if (w.mur && s.mur > 0.25f && w.cherche <= 0) { w.cherche = 0.5f; w.pas = placeDegagee(u, m_.unites[size_t(c->cible)], 0.006, w.x, w.z); degagements += w.pas; } if (w.pas && (dhypot(i.destination.x - w.x, i.destination.z - w.z) > 4 || i.vitesse > C.reglages().marche + 0.1f)) w.pas = false;
      if (w.pas) { vers = {float(w.x), 0, float(w.z)}; allure = C.reglages().marche; if (s.mur > 2) w.pas = false; } } else v.visee.pas = false; v.visee.cherche -= float(dt);
  const double dx = vers.x - u.x, dz = vers.z - u.z, d = dhypot(dx, dz); const float vit = d > 0.05 ? std::min((feutre ? std::min(allure, attend ? 0.f : pres ? 1.5f : 2.4f) : allure) * wr::ai::gait_scale(s.blessure(), u.jambe), float(d / dt)) : 0.f; if (s.blessure() == wr::ai::Injury::Crawling && s.alerte != wr::ai::Alerte::Calme && !u.port && !u.poche.t) { u.couche = true; u.couvert = false; }   // la jambe ne le porte plus : il se traîne jusqu'à l'abri
 u.muret = muret; const bool bas = derriereMuret(u, s, dt); u.adosse = !bas && adosser(u, v, s); if (!u.adosse) v.guet = 0; if (!bas && !u.adosse && vit > 0.5f && d > 1) m_.franchir(u, dx, dz); if (!u.adosse) deplacer(m_, u, d > 0.05 ? float(dx / d) * vit : 0.f, d > 0.05 ? float(dz / d) * vit : 0.f, dt);
  if (u.saut.t > 0) return; if (!u.adosse && !bas && vit > 0.5f && d > 1) { v.fige += float(dt); if (dhypot(u.x - v.x, u.z - v.z) > 0.6) { v.fige = 0; v.x = u.x; v.z = u.z; } else if (v.fige > 2) { v.fige = 0; ++bloques; s.route.clear(); s.but = {1e9f, 0, 0}; s.replanifier = 0; } } else v.fige = 0;      // coincé : un autre itinéraire
  if (i.viser && (i.tir || (c && c->visible))) viser(u, i, dt); else { s.mur = std::max(0.f, s.mur - float(dt)); if (i.regard.x != 0 || i.regard.z != 0) { u.lacet = float(u.lacet + std::clamp(angle(datan2(i.regard.x, i.regard.z) - u.lacet), -ROTATION * dt, ROTATION * dt)); u.tangage = 0; } }
}

// Le joueur sous couverture, l'arme pointée sur quelqu'un qui n'est pas en guerre avec lui : l'homme doute, se tourne, recule en le tenant à l'œil, puis donne l'alerte. Le doute monte avec la proximité, retombe si l'arme se baisse
bool IaEscouade::soupconner(Unite& u, Suivi& v, Soldat& s, double dt) {
  const Unite& J = m_.unites[size_t(m_.joueur)]; if (m_.statut == Statut::Commandant || m_.suspicion >= 1 || !debout(J) || J.vehicule >= 0 || u.faction == J.faction || s.alerte != wr::ai::Alerte::Calme) { v.soupcon = 0; return false; }
  const double dx = J.x - u.x, dz = J.z - u.z, d = dhypot(dx, dz); const bool face = d < 0.1 || (dsin(u.lacet) * dx + dcos(u.lacet) * dz) / std::max(0.1, d) > (v.soupcon > 0.3f ? -0.2 : 0.17), arme = J.arme != nues_ && m_.entree.visee, sur = arme && d > 0.1 && -(dsin(J.lacet) * dx + dcos(J.lacet) * dz) / d > 0.985;
  const bool voit = arme && d < 30 && (face || d < 3) && vue({float(u.x), 1.6f, float(u.z)}, {float(J.x), 1.5f, float(J.z)}); v.soupcon = std::clamp(v.soupcon + float(dt) * (voit ? (sur ? 0.55f : 0.16f) * float(1.3 - d / 30) * s.t.senses(0.75f, 1.25f) : -0.15f), 0.f, 1.f);
  if (v.soupcon >= 1) { v.soupcon = 0; m_.suspicion = 1; m_.emettre("{\"type\":\"identite_revelee\"}"); m_.ralentir("identité révélée"); C.signaler(u.id, J.id, {float(J.x), 0, float(J.z)}); return false; }
  if (v.soupcon < 0.3f) return false; u.lacet = float(u.lacet + std::clamp(angle(datan2(dx, dz) - u.lacet), -ROTATION * 0.6 * dt, ROTATION * 0.6 * dt)); u.couvert = u.adosse = false; const float recul = sur && v.soupcon > 0.55f && d < 14 ? -1.1f * s.t.nerve(1.3f, 0.5f) : 0.f; deplacer(m_, u, float(dx / std::max(0.1, d)) * recul, float(dz / std::max(0.1, d)) * recul, dt); return true;
}
void IaEscouade::tir(const Unite& u) { if (!connu(u.id)) return; Suivi& v = suivi_[size_t(u.id)]; if (v.son > 0 && !u.humain) return; v.son = 0.5f; const float loin = m_.D.armes[size_t(u.arme) % m_.D.armes.size()].bruit; C.tirEntendu(u.id, loin); F.bruit({float(u.x), 0, float(u.z)}, true, loin * 0.55f); }
void IaEscouade::balle(const Unite& u, double distance, int tireur) { if (connu(u.id) && connu(tireur)) C.balleProche(u.id, float(distance), C.S[size_t(tireur)].pos); }
void IaEscouade::souffle(const Unite& u) { if (connu(u.id)) { Soldat& s = C.S[size_t(u.id)]; s.stress = std::min(1.f, s.stress + 0.8f); } }
void IaEscouade::grenade(double x, double z, float rayon, float delai) { C.explosif({float(x), 0, float(z)}, rayon, delai); }
bool IaEscouade::sait(const Unite& u, const Unite& o) const {   // il l'a reconnu, et le voit ou l'a vu il y a moins de 3 s ; sinon on peut le surprendre
  if (!connu(u.id)) return true; for (const wr::ai::Contact& c : C.S[size_t(u.id)].contacts) if (c.cible == o.id && c.confirme && (c.visible || C.temps - c.vuA < 3)) return true; return false;
}
void IaEscouade::blesse(const Unite& u, float avant, int tireur, bool silencieux) {
  if (!connu(u.id) || !C.S[size_t(u.id)].vivant()) return; Soldat& s = C.S[size_t(u.id)]; s.sante = std::max(0.001f, avant / 100); C.blesse(u.id, u.pv <= 0 ? 10.f : std::min(s.sante * 0.99f, (avant - u.pv) / 100), connu(tireur) ? C.S[size_t(tireur)].pos : s.pos, silencieux);
}
}  // namespace g1

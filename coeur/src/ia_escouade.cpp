// Adaptateur entre le Monde et wr_combat : voir g1/ia_escouade.hpp. Ici, aucune décision tactique, seulement des conversions,
// l'intendance (cartouches, soins aux avant-postes) et l'exécution des intentions.
#include <algorithm>
#include <cmath>
#include "g1/ia_escouade.hpp"
#include "g1/monde.hpp"

namespace g1 {
using wr::ai::Geste; using wr::ai::Point; using wr::ai::Soldat; using wr::ai::TypeOrdre;
namespace {
constexpr double ROTATION = 4.2;          // rad/s : les épaules suivent le regard voulu
constexpr double SOUTIEN = 180;           // m : escouades ennemies à cette distance d'une escouade détaillée, détaillées aussi
constexpr int EFFECTIF_MAX = 8;           // au-delà, un groupe est partagé en plusieurs escouades
const Point LOIN{1e6f, 0, 1e6f};          // ordres de l'état-major : toujours par radio
double angle(double a) { while (a > 3.14159265358979) a -= 6.28318530717959; while (a < -3.14159265358979) a += 6.28318530717959; return a; }
bool debout(const Unite& u) { return u.etat != EtatUnite::Mort; }
wr::ai::Reglages reglages(const Monde& m, const std::string& txt, std::string& av) {
  wr::ai::Reglages r; std::string e; if (!txt.empty() && !wr::ai::chargerReglages(r, txt, e)) av = "reglages.json, combat : " + e; r.vueMax = m.D.reglages.perception; return r;
}
}  // namespace

IaEscouade::IaEscouade(Monde& m, const std::string& txt, std::string& av) : nav(m), C(*this, reglages(m, txt, av), uint32_t(m.D.scenario.graine)), m_(m) { nav.actualiser(); relations(); ajouter(); }

bool IaEscouade::vue(Point a, Point b) const {
  const float ay = nav.sol(a.x, a.z) + a.y, dx = b.x - a.x, dy = nav.sol(b.x, b.z) + b.y - ay, dz = b.z - a.z, l = std::sqrt(dx * dx + dy * dy + dz * dz); if (l < 1e-3f) return true;
  float d; int boite; return !m_.physique->raycast(a.x, ay, a.z, dx, dy, dz, l, d, boite);
}
bool IaEscouade::detaillee(const Unite& u) const { return !connu(u.id) || C.S[size_t(u.id)].actif; }

void IaEscouade::relations() {   // la couverture du joueur : hostile à personne tant qu'il n'est pas démasqué, à toutes les autres factions ensuite
  const size_t N = m_.factions.size(); C.camps = int(N) + 1; C.hostiles.assign((N + 1) * (N + 1), 0); const bool couvert = m_.statut != Statut::Commandant && m_.suspicion < 1; const size_t fj = size_t(m_.D.scenario.factionJoueur);
  for (size_t a = 0; a < N; ++a) { for (size_t b = 0; b < N; ++b) C.hostiles[a * (N + 1) + b] = char(m_.guerre[a * N + b] != 0);
    const bool h = !couvert && a != fj && (m_.suspicion >= 1 || m_.guerre[a * N + fj]); C.hostiles[a * (N + 1) + N] = C.hostiles[N * (N + 1) + a] = char(h); }
}

void IaEscouade::ajouter() {   // unités nouvelles : début de partie, renforts, script, insurrection
  auto& U = m_.unites; const auto& cfg = m_.D.scenario.escouades;
  while (C.S.size() < U.size()) {
    const size_t a = C.S.size(); size_t b = a + 1; while (b < U.size() && b - a < size_t(EFFECTIF_MAX) && U[b].faction == U[a].faction && U[b].escouade == U[a].escouade && U[b].humain == U[a].humain) ++b;
    Groupe g; g.joueur = U[a].humain; g.objX = U[a].objX; g.objZ = U[a].objZ; std::vector<Point> p; for (size_t k = a; k < b; ++k) { p.push_back({float(U[k].x), 0, float(U[k].z)}); g.u.push_back(int(k)); groupe_.push_back(int(G.size())); }
    const Point cap{dsin(U[a].lacet), 0, dcos(U[a].lacet)}; g.esc = C.escouade(g.joueur ? int(m_.factions.size()) : U[a].faction, p, cap); suivi_.resize(b);
    for (size_t k = a; k < b; ++k) { Soldat& s = C.S[k]; s.joueur = g.joueur; s.portee = m_.D.armes[size_t(U[k].arme) % m_.D.armes.size()].portee * 0.7f; if (!debout(U[k])) s.sante = 0; }
    const int e = U[a].escouade; if (!g.joueur && e >= 0 && size_t(e) < cfg.size() && cfg[size_t(e)].ronde.size() > 1 && int(a) == U[a].id && (a == 0 || U[a - 1].escouade != e)) {
      std::vector<wr::ai::PointRonde> pts; for (auto& q : cfg[size_t(e)].ronde) { wr::ai::PointRonde r; r.pos = {float(q[0]), 0, float(q[1])}; pts.push_back(r); } g.ronde = true; std::vector<int> h{int(a)}; if (b - a > 1) h.push_back(int(a) + 1); C.patrouille(h, pts, wr::ai::TypeRonde::Boucle); }
    G.push_back(g); if (!g.joueur && !g.ronde) G.back().objX = 1e30;   // l'ordre part au premier tick
  }
}

void IaEscouade::sommeil() {
  const Unite& J = m_.unites[size_t(m_.joueur)]; const double bulle = m_.D.reglages.bulleTps; auto& U = m_.unites; struct Centre { double x = 0, z = 0; int n = 0; }; std::vector<Centre> c(G.size());
  for (size_t g = 0; g < G.size(); ++g) { G[g].proche = false; for (int k : G[g].u) if (debout(U[size_t(k)])) { const Unite& u = U[size_t(k)]; c[g].x += u.x; c[g].z += u.z; ++c[g].n; G[g].proche |= u.humain || dhypot(u.x - J.x, u.z - J.z) <= bulle; } if (c[g].n) { c[g].x /= c[g].n; c[g].z /= c[g].n; } }
  for (size_t g = 0; g < G.size(); ++g) { bool d = G[g].proche; if (!d && c[g].n) for (size_t q = 0; q < G.size() && !d; ++q) d = G[q].proche && c[q].n && C.ennemis(C.E[size_t(G[g].esc)].camp, C.E[size_t(G[q].esc)].camp) && dhypot(c[g].x - c[q].x, c[g].z - c[q].z) < SOUTIEN;
    if (d && !G[g].detail) for (int k : G[g].u) { Soldat& s = C.S[size_t(k)]; s.route.clear(); s.contacts = {}; s.prochain = s.avant = C.temps; suivi_[size_t(k)].route.clear(); suivi_[size_t(k)].fige = 0; }                                 // réveil : rien de ce qu'il croyait n'est encore vrai
    G[g].detail = d; for (int k : G[g].u) C.S[size_t(k)].actif = d; }
}

void IaEscouade::ordres(double dt) {   // l'objectif stratégique devient un ordre ; il est redonné quand une attaque brisée s'est reprise
  for (Groupe& g : G) { if (g.joueur || g.ronde || !g.detail) continue; const wr::ai::Escouade& e = C.E[size_t(g.esc)]; const Unite* t = nullptr; for (int k : g.u) if (debout(m_.unites[size_t(k)])) { t = &m_.unites[size_t(k)]; break; } if (!t) continue;
    const bool change = dhypot(t->objX - g.objX, t->objZ - g.objZ) > 2, repris = !e.aContact && e.moral >= 0.45f && e.effectif != TypeOrdre::Repli; g.calme = repris ? g.calme + float(dt) : 0.f;
    const bool perdu = g.calme > 15 && (std::fabs(e.ordre.cible.x - float(g.objX)) > 5 || std::fabs(e.ordre.cible.z - float(g.objZ)) > 5); if (!change && !perdu) continue;
    g.objX = t->objX; g.objZ = t->objZ; g.calme = 0; wr::ai::Ordre o; o.cible = {float(g.objX), 0, float(g.objZ)}; const double d = dhypot(g.objX - t->x, g.objZ - t->z); o.type = d > 25 ? TypeOrdre::Bonds : TypeOrdre::Tenir;
    o.cap = d > 25 ? Point{float((g.objX - t->x) / d), 0, float((g.objZ - t->z) / d)} : Point{dsin(t->garde), 0, dcos(t->garde)}; C.ordonner(g.esc, o, LOIN); }
}

void IaEscouade::avant(double dt) {
  auto& U = m_.unites; if (U.size() < C.S.size()) return; nav.actualiser(); relations(); ajouter(); const bool reprise = m_.ticks != dernier_ + 1; dernier_ = m_.ticks;
  for (size_t k = 0; k < U.size(); ++k) { const Unite& u = U[k]; Soldat& s = C.S[k]; s.pos = {float(u.x), 0, float(u.z)}; if (!debout(u)) { s.sante = 0; continue; }
    s.regard = {dsin(u.lacet), 0, dcos(u.lacet)}; s.vitesse = std::sqrt(u.vx * u.vx + u.vz * u.vz); s.accroupi = u.couvert; s.sante = std::max(0.001f, u.pv / 100);
    s.munitions = u.enraye || u.recharge > 0 ? 0.f : float(u.munitions) / float(std::max(1, m_.D.armes[size_t(u.arme) % m_.D.armes.size()].chargeur)); s.moral = std::min(s.moral, 0.6f + 0.4f * std::clamp(m_.factions[size_t(u.faction)].moral, 0.f, 1.f));
    if (reprise) { s.contacts = {}; s.stress = 0; s.route.clear(); } }                                                                                    // retour de la vue stratégique : des heures ont passé
  sommeil(); ordres(dt); const Unite& J = U[size_t(m_.joueur)]; C.camera = {float(J.x), 0, float(J.z)}; C.visibilite = float(m_.porteeVue() / std::max(1.f, m_.D.reglages.perception));
  for (size_t k = 0; k < U.size(); ++k) { Suivi& v = suivi_[k]; v.son -= float(dt); if (C.S[k].present() && C.S[k].vitesse > 3 && v.son <= 0) { v.son = 0.5f; C.pasEntendu(int(k)); } }
  C.pas(float(dt)); for (size_t k = 0; k < U.size(); ++k) if (C.S[k].present()) U[k].suppression = C.S[k].stress;
}

void IaEscouade::viser(Unite& u, const wr::ai::Intention& i, double dt) {
  const Arme& a = m_.D.armes[size_t(u.arme) % m_.D.armes.size()]; const wr::ai::Contact* c = C.menace(u.id); const bool vu = c && c->visible && c->cible >= 0; double tx = i.tirSur.x, tz = i.tirSur.z; const double d0 = dhypot(tx - u.x, tz - u.z);
  if (vu) { tx += c->vitesse.x * d0 / a.v0; tz += c->vitesse.z * d0 / a.v0; }                                                                        // un peu devant celui qui court
  const double dx = tx - u.x, dz = tz - u.z, d = dhypot(dx, dz), dy = nav.sol(tx, tz) + (vu && C.S[size_t(c->cible)].accroupi ? 0.8 : 1.25) - (u.y + (u.couvert ? 1.05 : 1.45)); if (d < 0.5) return;
  const double cap = datan2(dx, dz), ec = angle(cap - u.lacet); u.lacet = float(u.lacet + std::clamp(ec, -ROTATION * dt, ROTATION * dt)); u.tangage = float(datan2(dy, d) + 0.5 * m_.D.reglages.gravite * d / (a.v0 * a.v0));   // chute de la balle compensée
  if (!i.tir || std::fabs(ec) > 0.2 || (a.explosif && d < a.rayonExplosion * 2)) return;
  if (u.cadence > 0 || u.recharge > 0 || u.enraye || u.munitions <= 0) return; const double eL = m_.rng.gauss() * i.dispersion, eT = m_.rng.gauss() * i.dispersion; m_.tirer(u, float(cap + eL), float(u.tangage + eT));
}

bool IaEscouade::suivre(Unite& u, Suivi& v, double x, double z, float vitesse, double dt) {   // itinéraire hors combat, refait si le but change
  v.refaire -= float(dt); if (dhypot(x - v.butX, z - v.butZ) > 3 || (v.route.empty() && v.refaire <= 0)) { v.butX = x; v.butZ = z; v.etape = 0; v.refaire = 3; if (!nav.chemin({float(u.x), 0, float(u.z)}, {float(x), 0, float(z)}, v.route)) v.route.clear(); }
  while (v.etape < v.route.size() && dhypot(v.route[v.etape].x - u.x, v.route[v.etape].z - u.z) < 0.8) ++v.etape; if (v.etape >= v.route.size()) { v.route.clear(); deplacer(m_, u, 0, 0, dt); return false; }
  const double dx = v.route[v.etape].x - u.x, dz = v.route[v.etape].z - u.z, d = dhypot(dx, dz), k = vitesse * (1 - 0.6 * u.jambe); deplacer(m_, u, float(dx / d * k), float(dz / d * k), dt); u.lacet = float(u.lacet + std::clamp(angle(datan2(dx, dz) - u.lacet), -ROTATION * dt, ROTATION * dt)); return true;
}

void IaEscouade::replier(Unite& u, Suivi& v, double dt) {   // plus une cartouche, ou grièvement blessé hors du combat : vers l'avant-poste ami le plus proche
  double best = 1e30, tx = u.objX, tz = u.objZ;
  for (auto& s : m_.structures) if ((s.c.role == Role::AvantPoste || s.c.role == Role::QG) && s.c.faction == u.faction && s.etat != 2) { const double d = dhypot(s.c.x - u.x, s.c.z - u.z); if (d < best) { best = d; tx = s.c.x; tz = s.c.z + s.c.p * 0.5 + 3; } }
  u.etat = EtatUnite::Repli; u.couvert = false; u.cible = -1; if (dhypot(tx - u.x, tz - u.z) > 1.5) suivre(u, v, tx, tz, C.reglages().course, dt); else deplacer(m_, u, 0, 0, dt);
  if (best < m_.D.reglages.ravitaillementRayon) u.pv = std::max(u.pv, std::min(100.f, u.pv + 2 * float(dt)));
}

void IaEscouade::agir(Unite& u, double dt) {
  if (!connu(u.id)) return; Soldat& s = C.S[size_t(u.id)]; Suivi& v = suivi_[size_t(u.id)]; const wr::ai::Intention& i = s.intention; const Arme& a = m_.D.armes[size_t(u.arme) % m_.D.armes.size()];
  m_.ravitailler(u); if (u.recharge <= 0 && u.reserve > 0) { if (u.enraye) u.recharge = a.rechargement * 1.5f; else if (u.munitions <= 0 || (i.recharger && u.munitions < a.chargeur)) u.recharge = a.rechargement * (1 + u.bras); }
  const bool sec = u.munitions <= 0 && u.reserve <= 0, calme = s.alerte != wr::ai::Alerte::Combat; v.repli = sec || (calme && u.pv < (v.repli ? 60 : 30)); if (v.repli) { replier(u, v, dt); return; }

  const wr::ai::Contact* c = C.menace(u.id); u.cible = c && c->visible ? c->cible : -1; u.couvert = i.accroupi;
  switch (i.geste) { case Geste::Decrocher: case Geste::Fuir: u.etat = EtatUnite::Repli; break; case Geste::Couvrir: case Geste::Clouer: case Geste::Recharger: u.etat = EtatUnite::Couverture; break; case Geste::Appuyer: case Geste::Nettoyer: u.etat = EtatUnite::Engagement; break;
    case Geste::Manoeuvrer: u.etat = c ? EtatUnite::Engagement : EtatUnite::Patrouille; break; default: u.etat = EtatUnite::Patrouille; }
  const double dx = i.destination.x - u.x, dz = i.destination.z - u.z, d = dhypot(dx, dz); const float vit = d > 0.05 ? std::min(i.vitesse * (1 - 0.6f * u.jambe), float(d / dt)) : 0.f; deplacer(m_, u, d > 0.05 ? float(dx / d) * vit : 0.f, d > 0.05 ? float(dz / d) * vit : 0.f, dt);
  if (vit > 0.5f && d > 1) { v.fige += float(dt); if (dhypot(u.x - v.x, u.z - v.z) > 0.6) { v.fige = 0; v.x = u.x; v.z = u.z; } else if (v.fige > 2) { v.fige = 0; ++bloques; s.route.clear(); s.but = {1e9f, 0, 0}; s.replanifier = 0; } } else v.fige = 0;      // coincé : un autre itinéraire
  if (i.viser && (i.tir || (c && c->visible))) viser(u, i, dt); else if (i.regard.x != 0 || i.regard.z != 0) { u.lacet = float(u.lacet + std::clamp(angle(datan2(i.regard.x, i.regard.z) - u.lacet), -ROTATION * dt, ROTATION * dt)); u.tangage = 0; }
}

void IaEscouade::tir(const Unite& u) { if (!connu(u.id)) return; Suivi& v = suivi_[size_t(u.id)]; if (v.son > 0 && !u.humain) return; v.son = 0.5f; C.tirEntendu(u.id); }
void IaEscouade::balle(const Unite& u, double distance, int tireur) { if (connu(u.id) && connu(tireur)) C.balleProche(u.id, float(distance), C.S[size_t(tireur)].pos); }
void IaEscouade::souffle(const Unite& u) { if (connu(u.id)) { Soldat& s = C.S[size_t(u.id)]; s.stress = std::min(1.f, s.stress + 0.8f); } }
void IaEscouade::blesse(const Unite& u, float avant, int tireur) {
  if (!connu(u.id) || !C.S[size_t(u.id)].vivant()) return; Soldat& s = C.S[size_t(u.id)]; s.sante = std::max(0.001f, avant / 100); C.blesse(u.id, u.pv <= 0 ? 10.f : std::min(s.sante * 0.99f, (avant - u.pv) / 100), connu(tireur) ? C.S[size_t(tireur)].pos : s.pos);
}
}  // namespace g1

// Corps à corps à deux (paires de clips de Watch Dogs 2). Le cœur fixe la scène, avance les deux corps et porte les coups ; l'affichage joue les clips dans la même scène.
#include "g1/maths.hpp"
#include "g1/ia_escouade.hpp"
#include "g1/monde.hpp"
#include "g1/strategie.hpp"

#include <wr/melee.hpp>

#include <algorithm>
#include <cmath>

namespace g1 {
using wr::melee::Move; using wr::melee::Timing; using wr::melee::timing;
static bool vivant(const Unite& u) { return u.etat != EtatUnite::Mort; }
static wr::melee::View regarder(const Monde& m, const Unite& a, const Unite& v) {
  const double dx = v.x - a.x, dz = v.z - a.z, d = std::max(1e-3, dhypot(dx, dz)); wr::melee::View w; w.distance = float(d); w.attacker_cos = float((dsin(a.lacet) * dx + dcos(a.lacet) * dz) / d); w.victim_cos = float(-(dsin(v.lacet) * dx + dcos(v.lacet) * dz) / d); w.victim_health = v.pv / 100;
  w.victim_aware = v.humain || !m.ia || m.ia->sait(v, a); return w;
}
constexpr double ELAN_MS = 4.0;                                                // m/s : l'attaquant trop loin fait le reste du chemin en courant, avant la scène (DÉCLARÉ)
static void place(const Unite::Cac& c, float t, double& x, double& z) { const auto o = wr::melee::path(Move(c.geste), c.victime, t); const double s = dsin(c.cap), k = dcos(c.cap); x = c.x + o.x * k + o.z * s; z = c.z - o.x * s + o.z * k; }
static void lacher(Unite& u) { u.recharge = 0; u.lancer = std::min(u.lancer, 0.f); u.poche.t = 0; u.poche.geste = 0; u.radio = 0; u.couvert = u.muret = 0, u.adosse = false; u.vx = u.vz = 0; }

bool Monde::cacLibre(const Unite& u) const { return vivant(u) && !u.macro && !u.cac.geste && u.saut.t <= 0 && u.lancer <= 0; }
int Monde::cacCible(const Unite& u, int& geste) const {   // l'ennemi le plus proche qu'il peut saisir ; −1 : personne
  geste = 0; int r = -1; double best = 1e9; if (!cacLibre(u) || u.cacRepos > 0) return -1;
  for (const Unite& v : unites) { if (v.faction == u.faction || !cacLibre(v) || (strat && strat->allies(u.faction, v.faction)) || std::fabs(v.y - u.y) > 0.4 || std::fabs(v.x - u.x) > 3 || std::fabs(v.z - u.z) > 3) continue;
    const double d = dhypot(v.x - u.x, v.z - u.z); if (d >= best) continue; const Move m = wr::melee::choose(regarder(*this, u, v)); if (m == Move::None) continue; best = d; r = v.id; geste = int(m); }
  return r;
}
bool Monde::demarrerCac(Unite& a, Unite& v, int geste) {   // la scène se cale entre les deux hommes ; refusée s'il n'y a pas la place de la jouer
  const Timing& T = timing(Move(geste)); const double dx = v.x - a.x, dz = v.z - a.z; Unite::Cac c; c.geste = uint8_t(geste); c.cap = float(datan2(dx, dz)); const auto &k = T.k[0]; const double s = dsin(c.cap), q = dcos(c.cap), trop = dhypot(dx, dz) - (k.vz - k.az); const bool loin = trop > 0.12; const double mx = loin ? k.vx : (k.ax + k.vx) * 0.5, mz = loin ? k.vz : (k.az + k.vz) * 0.5, ox = loin ? v.x : (a.x + v.x) * 0.5, oz = loin ? v.z : (a.z + v.z) * 0.5; c.x = ox - (mx * q + mz * s); c.z = oz - (mz * q - mx * s); if (loin) c.t = float(-trop / ELAN_MS);   // trop loin : c'est l'attaquant qui vient, l'autre reste où il est
  if (physique) for (int i = 0; i < 2; ++i) { const Unite& u = i ? v : a; double x0 = u.x, z0 = u.z; c.victime = i; for (const auto& e : T.k) { double x, z; place(c, T.seconds(e.frame), x, z); const double l = dhypot(x - x0, z - z0); float r; int b; if (std::fabs(hauteur(x, z) - u.y) > 0.5) return false;
      if (l > 0.05 && physique->raycast(float(x0), float(u.y + 0.7), float(z0), float((x - x0) / l), 0, float((z - z0) / l), float(l + 0.3), r, b)) return false; x0 = x; z0 = z; } }
  if (physique) { float r; int b; const double l = std::max(0.1, dhypot(dx, dz)); if (physique->raycast(float(a.x), float(a.y + 1), float(a.z), float(dx / l), 0, float(dz / l), float(l), r, b)) return false; }
  for (Unite* u : {&a, &v}) { lacher(*u); if (u->humain) { sac.t = 0; sac.objet = 0; sac.arme = -1; } u->cac = c; u->cac.victime = u == &v; u->cac.autre = u == &v ? a.id : v.id; u->cac.ax = u->x; u->cac.az = u->z; u->cac.lacet = u->lacet; }
  return true;
}
bool Monde::attaquerCac(Unite& a) {
  int geste = 0; const int k = cacCible(a, geste); if (k < 0) return false; Unite& v = unites[size_t(k)]; const auto vue = regarder(*this, a, v); const bool occupe = v.recharge > 0 || v.poche.t > 0 || v.enraye;
  if (!v.humain) { const float chance = wr::melee::parry_chance(vue, v.stress, occupe); if (chance > 0 && rng.unif() < chance) geste = int(Move::Shove); }   // le joueur, lui, doit appuyer à temps
  if (!demarrerCac(a, v, geste)) return false; ++cacs.attaques; cacs.etouffes += geste == int(Move::Choke);
  if (a.humain && statut != Statut::Commandant && geste != int(Move::Choke)) suspicion = 1; if (v.humain) emettre("{\"type\":\"cac\",\"nature\":\"subi\"}"); return true;
}
bool Monde::parerCac(Unite& v) {   // la victime appuie juste avant le coup
  if (!vivant(v) || !v.cac.geste || !v.cac.victime) return false; const Timing& T = timing(Move(v.cac.geste)); if (!T.face_to_face || !T.lethal) return false; const float t = v.cac.t;
  const auto dans = [&](int f) { return f >= 0 && t <= T.seconds(f) && t >= T.seconds(f) - wr::melee::COUNTER_S; }; if (!dans(T.hit0) && !dans(T.hit1)) return false;
  Unite& a = unites[size_t(v.cac.autre)]; if (!vivant(a)) return false; const Unite::Cac ca = a.cac, cv = v.cac; a.cac = v.cac = {}; if (!demarrerCac(a, v, int(Move::Shove))) { a.cac = ca; v.cac = cv; return false; } return true;
}
void Monde::avancerCac(Unite& u, double dt) {
  Unite::Cac& c = u.cac; const Timing& T = timing(Move(c.geste)); Unite& o = unites[size_t(c.autre)];
  if (c.victime && vivant(u) && (!vivant(o) || !o.cac.geste || o.cac.autre != u.id)) { c = {}; return; }                           // l'autre est tombé : il se dégage
  if (!c.victime && !c.porte && o.cac.autre != u.id) { c = {}; return; }
  if (c.t < 0) { double sx, sz; place(c, 0, sx, sz); const double r = std::min(1.0, dt / -double(c.t)), l = dhypot(sx - u.x, sz - u.z), av = c.victime ? 0 : r; const double nx = u.x + (sx - u.x) * av, nz = u.z + (sz - u.z) * av; u.vx = float((nx - u.x) / dt); u.vz = float((nz - u.z) / dt); u.x = nx; u.z = nz; u.y = sol(nx, nz, u.y); if (!c.victime && l > 0.05) u.lacet = float(u.lacet + datan2(dsin(c.cap - u.lacet), dcos(c.cap - u.lacet)) * 0.6);
    c.t = c.t + float(dt) > -1e-4f ? 0.f : c.t + float(dt); c.ax = u.x; c.az = u.z; c.lacet = u.lacet; return; }   // l'élan
  const float avant = c.t; c.t = std::min(T.duration(), c.t + float(dt)); double x, z; place(c, c.t, x, z); const double k = std::min(1.0, c.t / 0.25);   // il rejoint le trajet du clip en un quart de seconde
  double x0, z0; place(c, 0, x0, z0); const double nx = x + (c.ax - x0) * (1 - k), nz = z + (c.az - z0) * (1 - k); u.vx = vivant(u) ? float((nx - u.x) / dt) : 0.f; u.vz = vivant(u) ? float((nz - u.z) / dt) : 0.f; u.x = nx; u.z = nz; u.y = sol(nx, nz, u.y);
  const double but = c.cap + (c.victime && T.face_to_face ? 3.14159265358979 : 0), e = datan2(dsin(but - c.lacet), dcos(but - c.lacet)); u.lacet = float(c.lacet + e * k); u.tangage = 0;
  if (!c.victime) for (const int f : {T.hit0, T.hit1}) if (f >= 0 && avant < T.seconds(f) && c.t >= T.seconds(f)) frapperCac(u, o, f == T.final_hit());
  if (c.t >= T.duration() && vivant(u)) { u.vx = u.vz = 0; c = {}; }                                                               // un mort garde sa scène : sa dernière pose
}
void Monde::frapperCac(Unite& a, Unite& v, bool dernier) {
  const Move m = Move(a.cac.geste); a.cac.porte = dernier; if (m == Move::Shove) { ++cacs.parades; a.cacRepos = wr::melee::REST_S; a.stress = std::min(1.f, a.stress + 0.3f); if (ia) ia->souffle(a); if (a.humain || v.humain) emettre(std::string("{\"type\":\"cac\",\"nature\":\"") + (v.humain ? "pare" : "repousse") + "\"}"); return; }
  if (!vivant(v)) return; const float avant = v.pv; v.pv = dernier ? 0.f : std::max(1.f, v.pv - wr::melee::COMBO_HIT);
  if (dernier) { v.vx = v.vz = 0; v.etat = EtatUnite::Mort; ++cacs.tues; emettre("{\"type\":\"mort\",\"unite\":" + std::to_string(v.id) + ",\"par\":" + std::to_string(a.id) + "}"); if (v.humain) ralentir("joueur abattu"); a.cacRepos = 0.5f; }
  if (ia) ia->blesse(v, avant, a.id, m == Move::Choke);
}
}  // namespace g1

// Le tir de l'IA : ce que le canon peut toucher, où viser, et l'erreur de la main. La décision de tirer reste à wr_combat.
//   - la ligne part du canon, pas des yeux : on peut voir par-dessus un mur ou au ras d'un angle sans pouvoir tirer
//   - le point visé est celui qui a le plus de chances d'arrêter l'homme avec cette arme, à cette distance, dans ces mains-là, parmi ceux qui dépassent
//   - l'erreur est un mouvement lent de la main, qui se resserre pendant qu'il vise ; elle n'est pas retirée au sort à chaque balle
// Valeurs DÉCLARÉES, sauf les zones du corps et leurs effets, lus dans Monde::lancer et Monde::tickProjectiles.
#include <algorithm>
#include <cmath>
#include "g1/ia_escouade.hpp"
#include "g1/monde.hpp"
#include "g1/vehicules.hpp"

namespace g1 {
namespace {
constexpr double ROTATION = 4.2, TOLERANCE = 0.12;        // rad/s ; rad : écart des épaules au-delà duquel il ne tire pas
constexpr double MOA = 0.000290888, RAYON_CORPS = 0.35;   // rayon : comme Monde::lancer
double angle(double a) { while (a > 3.14159265358979) a -= 6.28318530717959; while (a < -3.14159265358979) a += 6.28318530717959; return a; }
// Part d'une gaussienne sous x écarts types : polynôme plat aux deux bouts, à 0,015 près, sans fonction spéciale.
double part(double x) { const double t = std::clamp(x / 2.5, -1.0, 1.0); return 0.5 + t * (15 - 10 * t * t + 3 * t * t * t * t) / 16; }
struct Point2 { double h, l; };                            // part de la hauteur du corps ; m de côté, vu du tireur
constexpr Point2 POINTS[] = {{0.93, 0}, {0.80, 0}, {0.70, 0}, {0.93, 0.22}, {0.93, -0.22}, {0.70, 0.24}, {0.70, -0.24}, {0.35, 0}};
constexpr int NB_POINTS = int(sizeof POINTS / sizeof *POINTS);
}  // namespace

float IaEscouade::adresse(const Unite& u) const {   // 0 : recrue ; 1 : tireur d'élite. Celle de l'escouade si le scénario la donne, à 0,1 près d'un homme à l'autre ; sinon 0,25 à 0,75
  uint32_t h = uint32_t(u.id + 1) * 2654435761u ^ uint32_t(m_.D.scenario.graine) * 40503u; h ^= h >> 15; h *= 2246822519u; h ^= h >> 13; const float q = float(h >> 8) / 16777216.f;
  const auto& cfg = m_.D.scenario.escouades; const float e = u.escouade >= 0 && size_t(u.escouade) < cfg.size() ? cfg[size_t(u.escouade)].adresse : -1; return e >= 0 ? std::clamp(e + 0.2f * (q - 0.5f), 0.f, 1.f) : 0.25f + 0.5f * q;
}

// Ce que rencontre une balle partie d'ici vers (x, y, z) : 0 rien avant la cible, 1 le décor ou un véhicule, 2 un des siens ou un civil.
int IaEscouade::ligneDeTir(const Unite& u, double ux, double uz, double uy, double x, double y, double z, int cible) const {
  const double dx = x - ux, dy = y - uy, dz = z - uz, l = std::sqrt(dx * dx + dy * dy + dz * dz); if (l < 0.3) return 0; Touche T; const int vc = cible >= 0 ? m_.unites[size_t(cible)].vehicule : -1;
  m_.sansVehicule = u.vehicule; const bool t = m_.lancer(ux, uy, uz, dx / l, dy / l, dz / l, cible >= 0 ? l + 0.4 : l - 0.5, u.id, T); m_.sansVehicule = -1; if (!t) return 0;
  if (T.unite >= 0) return T.unite == cible || m_.unites[size_t(T.unite)].faction != u.faction ? 0 : 2; if (T.civil >= 0) return 2; if (T.vehicule >= 0 && (T.vehicule == vc || vc >= 0)) return 0; if (cible >= 0 && T.t > l - 0.1) return 0; return 1;
}

// Meilleur point découvert de la cible, vu du canon posé en (cx, cy, cz). ecart : erreur attendue, rad. Rend l'indice du point, ou −1 ; mur : pourquoi.
int IaEscouade::choisirPoint(const Unite& u, double cx, double cy, double cz, const Unite& o, double ecart, int& mur) const {
  const Arme& a = m_.D.armes[size_t(u.arme) % m_.D.armes.size()]; const double H = Monde::hauteurCorps(o), ex = o.x - cx, ez = o.z - cz, d = std::max(0.5, dhypot(ex, ez)), s = std::max(0.02, ecart * d), v = dexp(-a.traineeK * d); const bool plat = o.couche && o.pose > 0.5f;
  const auto effet = [&](double m) { return std::min(1.0, a.degats * v * v * m * std::max(1, a.plombs) / std::max(5.f, o.pv)); };   // part de ce qui lui reste de vie
  std::array<std::pair<double, int>, size_t(NB_POINTS)> r; for (int k = 0; k < NB_POINTS; ++k) { const double h = POINTS[k].h * H, l = POINTS[k].l; const auto entre = [&](double b, double c) { return part((c * H - h) / s) - part((b * H - h) / s); };
    r[size_t(k)] = {(part((RAYON_CORPS - l) / s) - part((-RAYON_CORPS - l) / s)) * (entre(0.86, 1) * effet(3) + entre(0.53, 0.86) * effet(0.85) + entre(0, 0.53) * effet(0.6)), k}; }   // 0,85 : torse et bras mêlés
  std::stable_sort(r.begin(), r.end(), [](const auto& p, const auto& q) { return p.first > q.first; }); mur = 0;
  for (const auto& [g, k] : r) { if (plat && k) continue; double x, y, z; pointVise(o, k, cx, cz, x, y, z); const int q = ligneDeTir(u, cx, cz, cy, x, y, z, o.id); if (!q) { mur = 0; return k; } mur = std::max(mur, q); if (plat) break; }
  return -1;
}
void IaEscouade::pointVise(const Unite& o, int k, double cx, double cz, double& x, double& y, double& z) const {
  if (o.vehicule >= 0) { x = o.x; y = o.y + 1.1; z = o.z; return; } if (o.couche && o.pose > 0.5f) { x = o.x + dsin(o.lacet) * 0.3; y = o.y + 0.3; z = o.z + dcos(o.lacet) * 0.3; return; }   // à plat ventre : la tête, devant
  const double dx = o.x - cx, dz = o.z - cz, d = std::max(0.1, dhypot(dx, dz)), l = POINTS[k].l; x = o.x + dz / d * l; y = o.y + Monde::hauteurCorps(o) * POINTS[k].h; z = o.z - dx / d * l;
}

// Un pas de côté d'où le canon voit la cible : le plus court d'abord, sans traverser de mur ni sortir du sol praticable.
bool IaEscouade::placeDegagee(const Unite& u, const Unite& o, double ecart, double& x, double& z) const {
  const double dx = o.x - u.x, dz = o.z - u.z, d = dhypot(dx, dz); if (d < 1) return false; const double ax = dx / d, az = dz / d, h = Monde::hauteurCanon(u);
  for (double e : {0.4, -0.4, 0.8, -0.8, 1.3, -1.3, 2.0, -2.0}) { const double s = (u.id & 1) ? e : -e, px = u.x + az * s, pz = u.z - ax * s, y = m_.sol(px, pz, u.y); if (std::fabs(y - u.y) > 0.5) continue;
    float t; int b; if (m_.physique->raycast(float(u.x), float(u.y + 0.9), float(u.z), float((px - u.x) / std::fabs(s)), 0, float((pz - u.z) / std::fabs(s)), float(std::fabs(s) + RAYON_CORPS), t, b)) continue;
    bool pris = false; for (const Unite& q : m_.unites) pris |= q.id != u.id && q.etat != EtatUnite::Mort && std::fabs(q.x - px) < 0.7 && std::fabs(q.z - pz) < 0.7 && std::fabs(q.y - y) < 1.5; if (pris) continue;
    int mur; if (choisirPoint(u, px + ax * 0.3, y + h, pz + az * 0.3, o, ecart, mur) >= 0) { x = px; z = pz; return true; } }
  return false;
}

void IaEscouade::viser(Unite& u, const wr::ai::Intention& i, double dt) {
  const Arme& a = m_.D.armes[size_t(u.arme) % m_.D.armes.size()]; const wr::ai::Contact* c = C.menace(u.id); const bool vu = c && c->visible && c->cible >= 0; Visee& v = suivi_[size_t(u.id)].visee; const float q = adresse(u); const Unite* o = vu ? &m_.unites[size_t(c->cible)] : nullptr;
  const double cx = u.x + dsin(u.lacet) * 0.3, cz = u.z + dcos(u.lacet) * 0.3, cy = u.y + Monde::hauteurCanon(u);
  // la main : à la première visée elle arrive à côté, puis l'erreur se resserre et tourne lentement autour du but
  const int but = vu ? c->cible : -2; if (but != v.cible || C.temps - v.a > 1.5f) { v.cible = but; v.t = 0; v.k = 0; v.refaire = 0; const float e = 0.03f * (1.4f - q); v.eL = m_.rng.gauss() * e; v.eT = m_.rng.gauss() * e; } v.a = C.temps; v.t += float(dt);
  double defile = 0; if (o) { const double dx = o->x - u.x, dz = o->z - u.z; defile = std::fabs((o->vx - u.vx) * dz - (o->vz - u.vz) * dx) / std::max(1.0, dx * dx + dz * dz); }   // rad/s : cible qui passe
  const double loin = std::max(2.0, dhypot(i.tirSur.x - u.x, i.tirSur.z - u.z)), hate = 0.22 * (1.15 - q) / loin;   // de près, tout bouge : la main se trompe de quelques centimètres, pas d'un angle
  const double ang = i.dispersion * (1.8 - 1.5 * q) + 0.12 * (1.2 - q) * std::min(1.0, defile), s = std::sqrt(ang * ang + hate * hate) * (1 + u.bras) * (u.couche && u.pose > 0.9f ? 0.6 : 1), tau = 0.55 - 0.3 * q, p = std::min(1.0, dt / tau), b = std::sqrt(2 * p) * s;
  v.eL += float(-v.eL * p + b * m_.rng.gauss()); v.eT += float(-v.eT * p + b * m_.rng.gauss());
  const double ecart = std::sqrt(s * s + double(a.dispersionMoa) * a.dispersionMoa * MOA * MOA);
  // où : la cible vue, point par point ; sinon la dernière place connue
  double x = i.tirSur.x, z = i.tirSur.z, y; v.refaire -= float(dt); const int8_t avant = v.mur;
  if (o) { if (v.refaire <= 0) { int m = 0; v.k = choisirPoint(u, cx, cy, cz, *o, ecart, m); v.mur = int8_t(m); v.refaire = 0.15f; } double yk; pointVise(*o, std::max(0, v.k), cx, cz, x, yk, z); y = yk; }
  else { y = nav.sol(x, z) + i.tirSur.y + 1.1; if (v.refaire <= 0) { v.mur = int8_t(ligneDeTir(u, cx, cz, cy, x, y, z, -1)); v.k = v.mur ? -1 : 2; v.refaire = 0.15f; } }
  wr::ai::Soldat& S = C.S[size_t(u.id)]; if (v.mur && avant) S.mur += float(dt); else if (!v.mur) S.mur = 0;
  { const double vise = y - u.y; v.h = v.t <= float(dt) * 1.5f ? float(vise) : float(v.h + (vise - v.h) * std::min(1.0, dt / 0.12)); y = u.y + v.h; }   // d'un point à l'autre, le canon glisse
  const double d0 = dhypot(x - cx, z - cz); if (o) { const double vol = d0 / a.v0 * (1 + 0.5 * a.traineeK * d0), k = 0.55 + 0.45 * q; x += o->vx * vol * k; z += o->vz * vol * k; }   // devant celui qui court ; une recrue pas assez
  const double dx = x - u.x, dz = z - u.z, d = dhypot(dx, dz); if (d < 0.5) return;
  const double cap = datan2(dx, dz), ec = angle(cap - u.lacet); u.lacet = float(u.lacet + std::clamp(ec, -ROTATION * dt, ROTATION * dt));
  const double tv = datan2(y - cy, std::max(0.3, d - 0.3)) + m_.chute(a, float(d)); u.tangage = float(u.tangage + std::clamp(tv - u.tangage, -ROTATION * dt, ROTATION * dt));
  if (vu && !u.humain && (discrete(groupeDe(u.id)) || enTraque(groupeDe(u.id))) && !sait(*o, u) && S.stress < 0.4f) return;   // discret : personne ne l'a vu, il approche au lieu de tirer
  if (!i.tir || v.k < 0 || std::fabs(ec) > TOLERANCE || std::fabs(tv - u.tangage) > TOLERANCE || (a.explosif && d < a.rayonExplosion * 2)) return;
  if (v.t < (0.1 + 0.5 * (1 - q)) * std::min(1.0, d / 60)) return;   // le temps de prendre sa visée : plus long de loin, et pour qui sait mal
  if (const double e = std::sqrt(double(v.eL) * v.eL + double(v.eT) * v.eT); e > std::max(0.2 / d, s * (2.6 - 1.2 * q))) return;   // il sent son arme sortir du but : il la ramène avant la balle suivante, d'où des rafales courtes de loin
  if (u.port || u.portT > 0 || u.cadence > 0 || u.recharge > 0 || u.enraye || u.munitions <= 0 || u.poche.t > 0 || civilDansLaLigne(u, x, z) || a.antiaerien || (a.souffle > 0 && m_.amiDerriere(u, a.souffle, cap))) return;
  if (o) { double px, py, pz; pointVise(*o, v.k, cx, cz, px, py, pz); if (ligneDeTir(u, cx, cz, cy, px, py, pz, o->id)) { v.refaire = 0; return; } }   // au moment de presser la détente, la ligne est encore libre
  m_.tirer(u, float(cap + v.eL), float(u.tangage + v.eT));
  if (u.cadence > 0) { const float r = a.poing ? 0.004f : 0.0025f * std::min(2.f, a.masseG / 8); v.eT += r * (1.3f - q); v.eL += r * 0.5f * (1.3f - q) * m_.rng.gauss(); }   // recul : la rafale monte, moins dans des mains sûres
}
}  // namespace g1

// Volumes de touche des véhicules : morceaux convexes MESURÉS sur nos modèles (outils/volumes_vehicules.py), rangés dans vehicules_1987.json. Les mêmes servent aux balles, au souffle, aux piétons et à Jolt.
// La tourelle et le canon suivent le pointage, une portière ouverte arrête ce qui la touche, une pièce arrachée n'arrête plus rien. Les roues sont des cylindres.
#include <algorithm>
#include <cmath>
#include "g1/maths.hpp"
#include "g1/monde.hpp"
#include "g1/vehicules.hpp"

namespace g1 {
static constexpr double R2 = 0.70710678118654752, C8 = 0.92387953251128674, S8 = 0.38268343236508977;
const std::array<V3, NB_PLANS> PLANS{{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {R2, R2, 0}, {R2, -R2, 0}, {R2, 0, R2}, {R2, 0, -R2}, {0, R2, R2}, {0, R2, -R2}, {C8, 0, S8}, {C8, 0, -S8}, {S8, 0, C8}, {S8, 0, -C8}, {0, C8, S8}, {0, C8, -S8}, {0, S8, C8}, {0, S8, -C8},
  {0.12963414261969486, 0.99156189371478804, 0}, {-0.12963414261969486, 0.99156189371478804, 0}, {0.26673143668883115, 0.96377089096581466, 0}, {-0.26673143668883115, 0.96377089096581466, 0}}};   // les mêmes que DIRS dans l'outil
static V3 tourner(const V3& r, const V3& k, double a) { const double c = dcos(a), s = dsin(a); return r * c + vx(k, r) * s + k * (pt(k, r) * (1 - c)); }

// Du repère du véhicule (origine au sol) à celui de l'ensemble mobile au repos ; faux : cet ensemble ne compte pas en ce moment.
bool Parc::versEnsemble(const Vehicule& v, int quoi, V3& o, V3& d) const {
  const VehiculeCfg& c = cfg(v);
  if (quoi == TOURELLE || quoi == CANON) {
    if (v.arrachees & 1) return false; if (!c.bouchesLues) return true;
    const double ca = dcos(v.azimut), sa = dsin(v.azimut); const auto lacet = [&](const V3& r) { return V3{r.x * ca - r.z * sa, r.y, r.x * sa + r.z * ca}; }; o = c.pivots[0] + lacet(o - c.pivots[0]); d = lacet(d); if (quoi == TOURELLE) return true;
    const double cs = dcos(v.site), ss = dsin(v.site); const auto site = [&](const V3& r) { return V3{r.x, r.y * cs - r.z * ss, r.y * ss + r.z * cs}; }; o = c.pivots[1] + site(o - c.pivots[1]); d = site(d); return true;
  }
  if (quoi < OUVRANT) return true; const int k = quoi - OUVRANT; if (k >= NB_PIECES) return false; const Ouvrant& t = c.ouvrants[size_t(k)]; const double u = v.ouverture[size_t(k)]; if (!t.genre || u < 0.08 || (v.detachees >> k & 1)) return false;   // fermé : il se confond avec la caisse
  if (t.genre == 'g') o = o - t.p * (0.07 * std::min(1.0, u / 0.15)) - t.axe * (t.course * std::max(0.0, u - 0.1) / 0.9); else { o = t.p + tourner(o - t.p, t.axe, -u * t.course); d = tourner(d, t.axe, -u * t.course); } return true;
}
// Un volume tel qu'il est : la tôle rentrée par un choc ou un tonneau n'arrête plus une balle là où elle était.
Volume Parc::volumeActuel(const Vehicule& v, const Volume& w) const {
  Volume q = w; if (w.quoi != COQUE) return q; const VehiculeCfg& c = cfg(v); if (v.arrachees >> M_AILE_G) { const auto b = boiteDe(v, M_RESTE); for (size_t k = 0; k < 3; ++k) { q.lo[k] = std::max(q.lo[k], b[k]); q.hi[k] = std::min(q.hi[k], b[k + 3]); } } if (v.deforme && v.gabarit[1] > v.gabarit[0]) { q.lo[0] = std::max(q.lo[0], v.gabarit[0]); q.hi[0] = std::min(q.hi[0], v.gabarit[1]); q.lo[2] = std::max(q.lo[2], v.gabarit[2]); q.hi[2] = std::min(q.hi[2], v.gabarit[3]); } if (v.ecrase[4] > 0) q.hi[1] = std::min(q.hi[1], float(c.h) - v.ecrase[4]); return q;
}
// Où un aéronef se coupe : ailes à l'emplanture (MESURÉE : la largeur du fuselage), queue et nez à une part DÉCLARÉE de la longueur. Rend x0 y0 z0 x1 y1 z1, au repère du sol ; le morceau est la vraie caisse, taillée à cette boîte.
std::array<float, 6> Parc::boiteDe(const Vehicule& v, int m) const {
  const VehiculeCfg& c = cfg(v); const float G = 60; float w = 0; for (const Volume& q : c.volumes) if (q.quoi == COQUE && q.lo[0] < 0 && q.hi[0] > 0 && std::max(-q.lo[0], q.hi[0]) < c.L * 0.10) w = std::max(w, std::max(-q.lo[0], q.hi[0])); if (w < 0.3f) w = float(c.L * 0.07); w += 0.05f;
  const bool hel = c.genre == Genre::Helico; const float zq = float(c.zArriere + c.L * (hel ? 0.42 : 0.27)), zn = float(c.zAvant - c.L * 0.22); const auto a = [&](int k) { return (v.arrachees >> k & 1) != 0; };
  if (m == M_AILE_G) return {w, -G, zq, G, G, zn}; if (m == M_AILE_D) return {-G, -G, zq, -w, G, zn}; if (m == M_QUEUE) return {-G, -G, -G, G, G, zq}; if (m == M_NEZ) return {-G, -G, zn, G, G, G};
  return {a(M_AILE_D) ? -w : -G, -G, a(M_QUEUE) ? zq : -G, a(M_AILE_G) ? w : G, G, a(M_NEZ) ? zn : G};
}
bool Parc::rayon(const Vehicule& v, const V3& o, const V3& d, double max, double& t, Contact* contact) const {
  const VehiculeCfg& c = cfg(v); const V3 e = o - v.p; const double R = c.portee; if (pt(e, e) > (max + R) * (max + R)) return false; if (const double b = pt(e, d); pt(e, e) - b * b > R * R || (b > 0 && pt(e, e) > R * R)) return false;
  const Axes A = axesDe(v); const V3 lo = A.versLocal(e) + V3{0, c.hcg, 0}, ld = A.versLocal(d); double best = max; bool vu = false; Contact C;
  int prec = -1; bool ok = false; V3 eo, ed; std::array<double, NB_PLANS> po{}, pd{};
  for (const Volume& w0 : c.volumes) {
    if (w0.quoi != prec) { prec = w0.quoi; eo = lo; ed = ld; ok = versEnsemble(v, prec, eo, ed); if (ok) for (size_t k = 0; k < NB_PLANS; ++k) { po[k] = pt(eo, PLANS[k]); pd[k] = pt(ed, PLANS[k]); } } if (!ok) continue;
    const Volume w = volumeActuel(v, w0); if (w.lo[0] > w.hi[0] || w.lo[2] > w.hi[2]) continue; double t0 = 0, t1 = best; int face = -1; size_t k = 0;
    for (; k < NB_PLANS; ++k) { const double a0 = w.lo[k], a1 = w.hi[k]; if (std::fabs(pd[k]) < 1e-9) { if (po[k] < a0 || po[k] > a1) break; continue; } double a = (a0 - po[k]) / pd[k], b = (a1 - po[k]) / pd[k]; if (a > b) std::swap(a, b); if (a > t0) { t0 = a; face = int(k); } t1 = std::min(t1, b); if (t0 > t1) break; }
    if (k < NB_PLANS || t0 >= best) continue; best = t0; vu = true; C.quoi = w.quoi; C.o = eo + ed * t0; C.d = ed; C.n = face < 0 ? ed * -1 : PLANS[size_t(face)] * (pd[size_t(face)] > 0 ? -1.0 : 1.0);
  }
  if (c.genre != Genre::Chenilles) for (size_t i = 0; i < v.roues.size(); ++i) {   // cylindres couchés
    if (v.roues[i].perdue) continue; const bool deux = c.genre == Genre::DeuxRoues; const V3 q = lo - V3{deux ? 0 : c.xRoue(int(i)), c.rayon, c.essieux[deux ? i : i / 2]}; const double l = c.rayon * (deux ? 0.18 : 0.34), a = ld.y * ld.y + ld.z * ld.z, b = q.y * ld.y + q.z * ld.z, g = q.y * q.y + q.z * q.z - c.rayon * c.rayon; double t0 = 0, t1 = best; bool rond = false;
    if (a < 1e-12) { if (g > 0) continue; } else { const double D = b * b - a * g; if (D <= 0) continue; const double s = std::sqrt(D); if ((-b - s) / a > 0) { t0 = (-b - s) / a; rond = true; } t1 = std::min(t1, (-b + s) / a); }
    if (std::fabs(ld.x) < 1e-12) { if (std::fabs(q.x) > l) continue; } else { double u = (-l - q.x) / ld.x, w = (l - q.x) / ld.x; if (u > w) std::swap(u, w); if (u > t0) { t0 = u; rond = false; } t1 = std::min(t1, w); } if (t0 > t1 || t0 >= best) continue;
    best = t0; vu = true; C.quoi = ROUE + int(i); C.o = lo + ld * t0; C.d = ld; C.n = rond ? V3{0, (q.y + ld.y * t0) / c.rayon, (q.z + ld.z * t0) / c.rayon} : V3{ld.x > 0 ? -1.0 : 1.0, 0, 0};
  }
  if (!vu) return false; t = best; if (contact) *contact = C; return true;
}
// Point du véhicule le plus proche de l, dans son repère au sol : projections répétées sur les plans dépassés, à quelques centimètres près.
V3 Parc::plusProche(const Vehicule& v, const V3& l) const {
  const VehiculeCfg& c = cfg(v); V3 mieux{0, c.hcg, 0}; double best = 1e30;
  for (const Volume& w0 : c.volumes) { V3 o = l, d; if (w0.quoi == CANON || w0.quoi >= OUVRANT || !versEnsemble(v, w0.quoi, o, d)) continue; const Volume w = volumeActuel(v, w0); if (w.lo[0] > w.hi[0] || w.lo[2] > w.hi[2]) continue; V3 q = o; for (int tour = 0; tour < 8; ++tour) { bool dedans = true; for (size_t k = 0; k < NB_PLANS; ++k) { const double s = pt(q, PLANS[k]), x = s < w.lo[k] ? w.lo[k] - s : s > w.hi[k] ? w.hi[k] - s : 0; if (std::fabs(x) > 1e-4) { q += PLANS[k] * x; dedans = false; } } if (dedans) break; } const V3 e = q - o; if (const double x = pt(e, e); x < best) { best = x; mieux = l + e; if (w0.quoi == TOURELLE && c.bouchesLues) { const double ca = dcos(v.azimut), sa = dsin(v.azimut); mieux = l + V3{e.x * ca + e.z * sa, e.y, e.z * ca - e.x * sa}; } } }
  return mieux;
}
// Un homme debout (segment vertical épais) contre les volumes : vrai s'il touche, avec le plus court déplacement à plat qui l'en sort.
bool Parc::heurte(const Vehicule& v, double x, double z, double y0, double y1, double rayon, double* dx, double* dz) const {
  const VehiculeCfg& c = cfg(v); if (y0 > v.p.y + c.portee || y1 < v.p.y - c.portee || std::fabs(x - v.p.x) > c.portee + rayon || std::fabs(z - v.p.z) > c.portee + rayon) return false; const Axes A = axesDe(v); const V3 h{0, c.hcg, 0}, bas = A.versLocal(V3{x, y0, z} - v.p) + h, haut = A.versLocal(V3{x, y1, z} - v.p) + h; bool touche = false; double fort = 0;
  for (const Volume& w0 : c.volumes) { if (w0.quoi == CANON || w0.quoi >= OUVRANT) continue; V3 a = bas, b = haut, r; { V3 nul; if (!versEnsemble(v, w0.quoi, a, nul) || !versEnsemble(v, w0.quoi, b, r)) continue; } const Volume w = volumeActuel(v, w0); if (w.lo[0] > w.hi[0] || w.lo[2] > w.hi[2]) continue; double court = 1e30; V3 sens; size_t k = 0;
    for (; k < NB_PLANS; ++k) { const double sa = pt(a, PLANS[k]), sb = pt(b, PLANS[k]), s0 = std::min(sa, sb) - w.hi[k], s1 = w.lo[k] - std::max(sa, sb); if (s0 >= rayon || s1 >= rayon) break; if (!dx) continue; V3 n = PLANS[k]; if (w0.quoi == TOURELLE && c.bouchesLues) { const double ca = dcos(v.azimut), si = dsin(v.azimut); n = {n.x * ca + n.z * si, n.y, n.z * ca - n.x * si}; } n = A.versMonde(n); const double p = dhypot(n.x, n.z); if (p < 0.6) continue; for (int c2 = 0; c2 < 2; ++c2) if (const double m = (rayon - (c2 ? s1 : s0)) / p; m < court) { court = m; sens = V3{n.x / p, 0, n.z / p} * (c2 ? -m : m); } }
    if (k < NB_PLANS) continue; touche = true; if (dx && court < 1e29 && court > fort) { fort = court; *dx = sens.x; *dz = sens.z; } }
  return touche;
}
// Huit éclats de tôle : l'endroit de la coque touché en venant de huit côtés, et une plaque autour (DÉCLARÉ : place et taille ; MESURÉ : la coque). Rend x0 y0 z0 x1 y1 z1 au repère du sol ; le rendu y taille le vrai maillage.
std::array<float, 6> Parc::boiteEclat(const VehiculeCfg& c, int i) {
  static const double V[NB_ECLATS][3] = {{1, 0.55, 0.72}, {-1, 0.55, 0.72}, {1, 0.5, -0.72}, {-1, 0.5, -0.72}, {0.25, 1, 0.28}, {-0.25, 1, -0.30}, {1, 0.30, 0.05}, {-1, 0.30, -0.05}};
  const double* q = V[i % NB_ECLATS]; const bool toit = i == 4 || i == 5; const V3 m{toit ? q[0] * c.l * 0.5 : 0, toit ? 0 : q[1] * c.h * 0.8, q[2] > 0 ? q[2] * c.zAvant : -q[2] * c.zArriere}, d = toit ? V3{0, -1, 0} : V3{-q[0], 0, 0}, o = m - d * 30.0; double best = 1e9;
  for (const Volume& w : c.volumes) { if (w.quoi != COQUE) continue; double t0 = 0, t1 = best; size_t k = 0; for (; k < NB_PLANS; ++k) { const double p = pt(o, PLANS[k]), v = pt(d, PLANS[k]); if (std::fabs(v) < 1e-9) { if (p < w.lo[k] || p > w.hi[k]) break; continue; } double a = (w.lo[k] - p) / v, b = (w.hi[k] - p) / v; if (a > b) std::swap(a, b); t0 = std::max(t0, a); t1 = std::min(t1, b); if (t0 > t1) break; } if (k == NB_PLANS) best = t0; }
  const V3 p = best < 1e8 ? o + d * best : m; const double s = std::min(0.55, std::max(0.12, c.L * (0.040 + 0.006 * ((i * 5) % 4)))), e = std::max(0.07, s * 0.35), x = toit ? s : e, y = toit ? e : s * 0.75; return {float(p.x - x), float(p.y - y), float(p.z - s), float(p.x + x), float(p.y + y), float(p.z + s)};
}
void Parc::preparerVolumes(VehiculeCfg& c) {   // un modèle sans mesure garde une boîte ; portée : rayon de la sphère qui contient tout, canon compris
  if (c.volumes.empty()) { Volume w; const float x = float(c.genre == Genre::Avion ? 1.2 : c.l * 0.5), b[6] = {-x, c.genre == Genre::Affut ? 0.f : float(c.garde * 0.6), float(c.zArriere), x, float(c.h), float(c.zAvant)}; for (size_t k = 0; k < NB_PLANS; ++k) { const V3& n = PLANS[k]; const double q[3] = {n.x, n.y, n.z}; double lo = 0, hi = 0; for (int i = 0; i < 3; ++i) { lo += std::min(q[i] * b[i], q[i] * b[i + 3]); hi += std::max(q[i] * b[i], q[i] * b[i + 3]); } w.lo[k] = float(lo); w.hi[k] = float(hi); } c.volumes.push_back(w); }
  double r = 0; for (const Volume& w : c.volumes) { const V3 p = w.quoi == TOURELLE || w.quoi == CANON ? c.pivots[0] : V3{}; double m[3]; const double g[3] = {p.x, p.y, p.z}; for (size_t i = 0; i < 3; ++i) m[i] = std::max(std::fabs(w.lo[i] - g[i]), std::fabs(w.hi[i] - g[i])); const V3 e = p - V3{0, c.hcg, 0}; r = std::max(r, std::sqrt(m[0] * m[0] + m[1] * m[1] + m[2] * m[2]) + std::sqrt(pt(e, e))); } c.portee = r + 1.3;   // 1,3 m : une portière ouverte
}
// Sommets d'un volume : chaque face est un grand carré recoupé par tous les autres plans. Pour les coques convexes de Jolt.
std::vector<V3> sommets(const Volume& w) {
  std::vector<V3> S; const double G = 100; const auto plan = [&](size_t j, V3& n) { n = PLANS[j / 2] * (j & 1 ? 1.0 : -1.0); return j & 1 ? double(w.hi[j / 2]) : -double(w.lo[j / 2]); };
  for (size_t f = 0; f < 2 * NB_PLANS; ++f) { V3 n; const double h = plan(f, n); const V3 u0 = vx(n, std::fabs(n.y) > 0.9 ? V3{1, 0, 0} : V3{0, 1, 0}), u = u0 * (1 / std::sqrt(pt(u0, u0))), t = vx(n, u), c = n * h; std::vector<V3> P{c + u * G + t * G, c + u * -G + t * G, c + u * -G + t * -G, c + u * G + t * -G}, Q;
    for (size_t g = 0; g < 2 * NB_PLANS && !P.empty(); ++g) { if (g == f) continue; V3 m; const double k = plan(g, m); Q.clear(); for (size_t i = 0; i < P.size(); ++i) { const V3 &a = P[i], &b = P[(i + 1) % P.size()]; const double sa = pt(a, m) - k, sb = pt(b, m) - k; if (sa <= 1e-9) Q.push_back(a); if ((sa < -1e-9 && sb > 1e-9) || (sa > 1e-9 && sb < -1e-9)) Q.push_back(a + (b - a) * (sa / (sa - sb))); } P.swap(Q); }
    for (const V3& p : P) if (std::none_of(S.begin(), S.end(), [&](const V3& q) { const V3 e = p - q; return pt(e, e) < 4e-4; })) S.push_back(p); }
  return S;
}
}  // namespace g1

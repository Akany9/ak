// La tôle. Chaque modèle a un réseau de 72 nœuds ; un choc les déplace et la voiture reste pliée. Jolt dit où ça touche et à quelle vitesse (file wr/crash_budget.hpp) ; ici, on décide.
// Pendant un choc, la tôle cède sous un effort qu'elle connaît : à chaque pas de 1/60 s elle freine le véhicule de cet effort et s'enfonce d'autant. Deux véhicules se partagent l'écrasement selon leur résistance,
// et la quantité de mouvement est conservée. Résistances DÉCLARÉES, calées pour qu'une berline s'enfonce d'environ 50 cm contre un mur à 50 km/h. Sous 3,5 m/s, et pour les blindés, Jolt traite le contact seul.
#include <algorithm>
#include <cmath>
#include "g1/ia_escouade.hpp"
#include "g1/maths.hpp"
#include "g1/monde.hpp"
#include "g1/vehicules.hpp"

namespace g1 {
static double borne(double x, double a, double b) { return x < a ? a : x > b ? b : x; }
static V3 unit(const V3& a) { const double l = std::sqrt(pt(a, a)); return l > 1e-12 ? a * (1 / l) : V3{0, 1, 0}; }
V3 inertie(const VehiculeCfg& c);
static int rang(int x, int y, int z) { return x + NX_DEF * (y + NY_DEF * z); }
bool Parc::souplePossible(const Vehicule& v) const { const Genre g = cfg(v).genre; return g == Genre::Roues || g == Genre::Chenilles || g == Genre::Remorque; }

const Reseau& Parc::reseau(int k) const {
  if (reseaux_.size() < m_.D.vehicules.size()) reseaux_.resize(m_.D.vehicules.size()); auto& R = reseaux_[size_t(k)]; if (R) return *R; R = std::make_shared<Reseau>(); const VehiculeCfg& c = m_.D.vehicules[size_t(k)];
  // hauteurs : le capot et la malle sont plus bas que le toit ; leurs charnières, mesurées sur le modèle, disent où et de combien
  const Ouvrant &ca = c.ouvrants[Capot], &co = c.ouvrants[Coffre]; double zCapot = 1e9, hCapot = c.h, zMalle = -1e9, hMalle = c.h; const double long_ = c.zAvant - c.zArriere;
  if (ca.genre == 'r' && std::fabs(ca.axe.x) > 0.7 && ca.p.y < c.h * 0.85 && ca.p.z > 0 && c.zAvant - ca.p.z > long_ * 0.08) { zCapot = ca.p.z; hCapot = ca.p.y; } if (co.genre == 'r' && std::fabs(co.axe.x) > 0.7 && co.p.y < c.h * 0.72 && co.p.z < 0) { zMalle = co.p.z; hMalle = co.p.y; }
  R->cabAv = zCapot < 1e8 ? zCapot : c.zAvant - long_ * 0.12; R->cabAr = zMalle > -1e8 ? zMalle : c.zArriere + long_ * 0.10;
  const double bas = c.garde + 0.05;
  for (int z = 0; z < NZ_DEF; ++z) for (int y = 0; y < NY_DEF; ++y) for (int x = 0; x < NX_DEF; ++x) { const double Z = c.zAvant - long_ * z / (NZ_DEF - 1), haut = Z > R->cabAv + 0.05 ? hCapot : Z < R->cabAr - 0.05 ? hMalle : c.h; R->r[size_t(rang(x, y, z))] = {(1 - x) * c.l * 0.5 * (y == 2 && haut >= c.h ? 0.86 : 1), y == 0 ? bas : y == 1 ? bas + (haut - bas) * 0.5 : haut * 0.97, Z}; }
  for (int z = 0; z < NZ_DEF; ++z) for (int y = 0; y < NY_DEF; ++y) for (int x = 0; x < NX_DEF; ++x) for (int dz = 0; dz <= 1; ++dz) for (int dy = -1; dy <= 1; ++dy) for (int dx = -1; dx <= 1; ++dx) { if (dz * 9 + dy * 3 + dx <= 0) continue; const int X = x + dx, Y = y + dy, Z = z + dz; if (X < 0 || X >= NX_DEF || Y < 0 || Y >= NY_DEF || Z >= NZ_DEF) continue;
    const int a = rang(x, y, z), b = rang(X, Y, Z); const V3 e = R->r[size_t(b)] - R->r[size_t(a)]; const double l = std::sqrt(pt(e, e)); if (l > 0.02) R->poutres.push_back({uint16_t(a), uint16_t(b), l}); }
  return *R;
}
// déplacement du réseau en un point quelconque du véhicule : trois interpolations
V3 Parc::champ(const Vehicule& v, const V3& p) const {
  if (!v.deforme) return {}; const VehiculeCfg& c = cfg(v); const double x = borne(1 - p.x * 2 / c.l, 0, 1.9999), y = borne((p.y - c.garde - 0.05) / std::max(0.1, c.h * 0.97 - c.garde - 0.05) * 2, 0, 1.9999), z = borne((c.zAvant - p.z) / (c.zAvant - c.zArriere) * (NZ_DEF - 1), 0, NZ_DEF - 1.0001); const int i = int(x), j = int(y), k = int(z); const double fx = x - i, fy = y - j, fz = z - k; V3 r{};
  for (int q = 0; q < 8; ++q) r += v.def[size_t(rang(i + (q & 1), j + (q >> 1 & 1), k + (q >> 2)))] * ((q & 1 ? fx : 1 - fx) * (q & 2 ? fy : 1 - fy) * (q & 4 ? fz : 1 - fz)); return r;
}
void Parc::contourer(Vehicule& v) {   // l'encombrement suit la tôle : une voiture raccourcie se gare plus près du mur
  const Reseau& R = reseau(v.cfg); double a[4] = {1e9, -1e9, 1e9, -1e9}; for (int i = 0; i < NOEUDS_DEF; ++i) { const V3 p = R.r[size_t(i)] + v.def[size_t(i)]; a[0] = std::min(a[0], p.x); a[1] = std::max(a[1], p.x); a[2] = std::min(a[2], p.z); a[3] = std::max(a[3], p.z); } for (int k = 0; k < 4; ++k) v.gabarit[size_t(k)] = float(a[k]); v.deforme = true; refaireForme(v);
}
// Pousse la tôle de s mètres dans la direction d, au point pl et sur `demi` mètres de part et d'autre ; le réseau suit, sans que ses poutres se raccourcissent de plus d'un cinquième. L'habitacle cède trois fois moins dans l'axe.
void Parc::deformer(Vehicule& v, const V3& pl, const V3& d, double s, double demi) {
  const VehiculeCfg& c = cfg(v); if (s < 0.004 || !souplePossible(v)) return; const Reseau& R = reseau(v.cfg); const double Q = 0.55 + s * 1.2 + c.l * 0.25;
  for (int i = 0; i < NOEUDS_DEF; ++i) { V3 e = R.r[size_t(i)] + v.def[size_t(i)] - pl; if (demi > 0) { if (std::fabs(d.z) > 0.6) { e.x = std::max(0.0, std::fabs(e.x) - demi) * 1.8; e.y *= 0.4; } else { e.z = std::max(0.0, std::fabs(e.z) - demi) * 1.3; e.y *= std::fabs(d.y) > 0.6 ? 1 : 0.6; } } const double cab = std::fabs(d.z) > 0.6 && R.r[size_t(i)].z < R.cabAv && R.r[size_t(i)].z > R.cabAr ? 0.35 : 1, q = std::sqrt(pt(e, e)) / Q; if (q >= 1.6) continue; const double k = 1 / (1 + q * q * q * 2.5) - 0.09; if (k > 0) v.def[size_t(i)] += d * (s * k * cab); }
  for (int tour = 0; tour < 5; ++tour) for (const Poutre& p : R.poutres) { const V3 e = R.r[p.b] + v.def[p.b] - R.r[p.a] - v.def[p.a]; const double l = std::sqrt(pt(e, e)), q = borne(l, p.l * 0.8, p.l * 1.1); if (q == l || l < 1e-6) continue; const V3 m = e * ((q / l - 1) * 0.4); v.def[p.b] += m; v.def[p.a] += m * -1; }
  const double mx = c.L * 0.22, my = c.h * 0.42, mt = c.l * 0.30; for (V3& e : v.def) { e.x = borne(e.x, -mt, mt); e.y = borne(e.y, -my, my * 0.6); e.z = borne(e.z, -mx, mx); } contourer(v); if (!v.choc.actif) alignerTrains(v);
}
bool Parc::cede(const VehiculeCfg& c) { return c.tole && (c.genre == Genre::Roues || c.genre == Genre::Remorque); }
static double souplesse(const Vehicule& v, const VehiculeCfg& c, const V3& P, const V3& n) { const Axes A = axesDe(v); const V3 r = P - v.p - A.versMonde({0, 0, c.zcg}), I = inertie(c), t = A.versLocal(vx(r, n)); return 1 / c.masse + pt(n, vx(A.versMonde({t.x / I.x, t.y / I.y, t.z / I.z}), r)); }
constexpr double MOLLE = 80, DURCIT = 510;   // m/s² qu'encaisse une berline de 1 200 kg à peine touchée, et de plus par mètre enfoncé
void Parc::encaisser(const wr::veh::CrashEvent& e, double h) {
  Vehicule& a = V[size_t(e.vehicle_id)]; Vehicule* b = e.other_id >= 0 ? &V[size_t(e.other_id)] : nullptr; const Axes A = axesDe(a); const V3 pa{e.p[0], e.p[1], e.p[2]}, P = a.p + A.versMonde(pa), N = A.versMonde({e.n[0], e.n[1], e.n[2]}); const VehiculeCfg& ca = cfg(a);
  struct Cote { Vehicule* v; const VehiculeCfg* c; V3 p, n; int z; double m, s, max; }; const auto cote = [&](Vehicule& v, const V3& n) { const VehiculeCfg& c = cfg(v); const Axes X = axesDe(v); Cote q{&v, &c, X.versLocal(P - v.p) + V3{0, c.hcg, 0}, X.versLocal(n), 0, 0, 0, 0}; q.z = int(wr::veh::zone_of(float(q.n.x), float(q.n.y), float(q.n.z))); const bool bout = q.z < 2;
    if (!cede(c)) { q.m = 1e12; return q; } q.m = (c.masse < 3500 ? std::sqrt(c.masse * 1200) : c.masse) * (c.masse > 3500 ? 1.15 : c.motrices == '4' ? 1.25 : 1) * (bout ? borne(0.45 + 0.55 * e.half / (c.l * 0.4), 0.55, 1) : 0.75); q.s = v.ecrase[size_t(q.z < 5 ? q.z : 4)] + v.choc.enfonce[size_t(q.z)]; q.max = bout ? c.L * 0.19 : c.l * 0.27; return q; };   // un coin ou un flanc résistent moins qu'un avant complet
  Cote q[2] = {cote(a, N), {}}; const int n = b ? 2 : 1; if (b) q[1] = cote(*b, N * -1);
  if (!e.yields) {   // corps rigides : Jolt a déjà rendu l'impulsion, on compte les dégâts
    const bool sol = !b && std::fabs(N.y) > 0.7; for (int k = 0; k < n; ++k) { Vehicule& v = *q[k].v; if (v.choc.recharge > 0) continue; v.choc.recharge = wr::veh::CrashEventQueue::kCooldown; const VehiculeCfg& c = *q[k].c; if ((c.genre == Genre::Avion || c.genre == Genre::Helico) && e.closing > 7 && !v.epave && v.minuterie <= 0) { v.minuterie = 0.01f; continue; }   // il s'écrase
      choc(v, q[k].p, q[k].n, (k ? e.dv * ca.masse / c.masse : double(e.dv)) * (sol ? 0.5 : 1)); }
    if (const int s = e.structure >= 0 && !sol ? m_.structureDe(e.structure) : -1; s >= 0 && e.closing > 6 && ca.masse > 3500 && a.choc.vite == 0) { a.choc.vite = e.closing; m_.degatsStructure(s, float(ca.masse * e.closing * 0.004), a.faction, P.x, P.z); } return; }
  const V3 r = a.v + vx(a.w, P - a.p) - (b ? b->v + vx(b->w, P - b->p) : V3{}); const double vn = -pt(r, N), k = souplesse(a, ca, P, N) + (b ? souplesse(*b, *q[1].c, P, N) : 0); double ds = e.closing * h; if (!a.choc.actif && (!b || !b->choc.actif)) ds += borne(e.depth, 0, ds);
  for (int i = 0; i < n; ++i) ds -= q[i].v->choc.fait[size_t(q[i].z)]; ds = std::max(0.0, ds);
  // partage : le même effort des deux côtés ; chacun durcit en s'enfonçant
  double part[2] = {ds, 0}; if (b) { const bool ma = q[0].m > 1e11, mb = q[1].m > 1e11; part[0] = ma ? 0 : mb ? ds : borne((q[1].m * (MOLLE + DURCIT * (q[1].s + ds)) - q[0].m * (MOLLE + DURCIT * q[0].s)) / (DURCIT * (q[0].m + q[1].m)), 0, ds); part[1] = ds - part[0]; }
  double F = 1e30, trop = 0; for (int i = 0; i < n; ++i) if (q[i].m < 1e11 && (part[i] > 0 || n == 1)) F = std::min(F, q[i].m * (MOLLE + DURCIT * (q[i].s + part[i] * 0.5))); double j = std::max(0.0, std::min(F * h, vn / k)); const double rend = ds > 0 ? std::min(0.6 * ds, 0.5 * j * k * h) : 0;   // pendant ce pas il a déjà ralenti : il s'enfonce d'autant moins
  for (int i = 0; i < n; ++i) { part[i] *= ds > 0 ? 1 - rend / ds : 0; if (q[i].m < 1e11 && q[i].s + part[i] > q[i].max) { trop += q[i].s + part[i] - q[i].max; part[i] = std::max(0.0, q[i].max - q[i].s); trop = std::min(trop, ds); } } if (trop > 0) j = std::max(0.0, vn / k);   // tassé à fond : plus rien ne cède
  const double Mb = b ? q[1].c->masse : 1e30, recul = rend + trop; a.p += N * (recul * Mb / (Mb + ca.masse)); if (b) b->p += N * (-recul * ca.masse / (Mb + ca.masse));
  const V3 va = a.v, vb = b ? b->v : V3{}; V3 t = r + N * vn; const double lt = std::sqrt(pt(t, t)); V3 J = N * j; if (lt > 0.01) J += t * (-std::min(0.4 * j, lt / k * 0.5) / lt); impulsion(a, J, P); if (b) impulsion(*b, J * -1, P);
  for (int i = 0; i < n; ++i) { Vehicule& v = *q[i].v; const VehiculeCfg& c = *q[i].c; auto& S = v.choc; const double m = std::sqrt(pt(J, J)) / c.masse;
    if (q[i].m > 1e11) { if (S.recharge <= 0) { S.recharge = wr::veh::CrashEventQueue::kCooldown; choc(v, q[i].p, q[i].n, m); } continue; }
    if (!S.actif) { S = {}; S.actif = true; S.v0 = i ? vb : va; S.vite = e.closing; evenement(v, "choc", e.closing); if (const int s = e.structure >= 0 ? m_.structureDe(e.structure) : -1; s >= 0 && e.closing > 6 && c.masse > 3500) m_.degatsStructure(s, float(c.masse * e.closing * 0.004), v.faction, P.x, P.z); }
    S.calme = 0; S.enfonce[size_t(q[i].z)] += float(part[i]); S.fait[size_t(q[i].z)] += float(part[i]); deformer(v, q[i].p, q[i].n, part[i] / 0.91, e.half); }
}
void Parc::consequences(double h) {   // une seule passe, juste après le pas de Jolt
  auto& Q = fileChocs(); for (uint8_t i = 0; i < Q.count; ++i) encaisser(Q.events[i], h); Q.clear();
  for (Vehicule& v : V) { auto& S = v.choc; if (S.recharge > 0 && (S.recharge -= float(h)) <= 0 && !S.actif) S.vite = 0; if (!S.actif) continue; S.fait = {}; { const V3 e = v.v - S.v0; S.dv = std::max(S.dv, float(std::sqrt(pt(e, e)))); } if ((S.calme += float(h)) < wr::veh::CrashEventQueue::kCooldown) continue; S.actif = false; alignerTrains(v); suites(v); S.enfonce = {}; }
}
// Choc de front, sans ceinture (1987) : la voiture s'arrête, l'homme de devant continue et sort par le pare-brise. Jamais sous 11 m/s de vitesse perdue, toujours au-dessus de 19 ; seulement si rien ne barre la route au-dessus du capot, sinon le tableau de bord le retient. Il garde 80 % de l'élan d'avant le choc. DÉCLARÉ.
void Parc::ejecter(Vehicule& v, double dv) {
  const VehiculeCfg& c = cfg(v); if (dv < 11 || c.genre != Genre::Roues || !c.tole || blinde(v) || c.sieges.empty()) return; const Axes A = axesDe(v); const V3 v0 = v.choc.v0, perdu = v0 - v.v; if (pt(v0, A.a) < 9 || pt(perdu, A.a) < 0.8 * std::sqrt(pt(perdu, perdu))) return;
  for (int k : std::vector<int>(v.occupants)) { if (k < 0) continue; Unite& u = m_.unites[size_t(k)]; const size_t place = size_t(std::clamp(u.siege, 0, int(c.sieges.size()) - 1)); if (c.sieges[place].z < c.sieges[0].z - 0.3) continue;
    const V3 o = origine(v); const double l = c.zAvant + 2; float d; int b; const double x0 = o.x + A.g.x * c.sieges[place].x, z0 = o.z + A.g.z * c.sieges[place].x, h = dhypot(A.a.x, A.a.z); if (h < 0.5 || alea.unif() > (dv - 11) / 8) continue;
    const double depart = c.zAvant + 0.05; if (m_.physique && m_.physique->raycast(float(x0 + A.a.x * depart), float(o.y + 1.35), float(z0 + A.a.z * depart), float(A.a.x / h), 0, float(A.a.z / h), float(l - c.zAvant + 1), d, b)) continue;
    casser(v, PareBrise); descendre(u, true); u.x = x0 + A.a.x * (c.zAvant + 0.4); u.z = z0 + A.a.z * (c.zAvant + 0.4); u.y = m_.solRoute(u.x, u.z); v.porteT = 0; if (u.etat != EtatUnite::Mort) u.renverse = 1.4f; m_.coupRecu(u, 4, 4, u.x, u.y + 1.3, u.z, v0.x, 0.01, v0.z, 0); m_.projeter(u, v0.x * 0.8, std::min(3.4, 1.3 + dv * 0.09), v0.z * 0.8); evenement(v, "ejecte", dv, k); }
}
// Ce que le choc laisse : l'écrasement de chaque face, lu sur le réseau, casse les vitres, fausse les serrures, arrache les pièces, blesse.
void Parc::suites(Vehicule& v) {
  const Reseau& R = reseau(v.cfg); const VehiculeCfg& c = cfg(v); const auto D = [&](int x, int y, int z) -> const V3& { return v.def[size_t(rang(x, y, z))]; }; const float dv = v.choc.dv; const bool civil = c.tole && c.genre == Genre::Roues; std::array<double, 5> s{};   // avant, arrière, gauche, droite, toit
  for (int x = 0; x < NX_DEF; ++x) for (int y = 0; y < NY_DEF; ++y) { s[0] = std::max(s[0], -D(x, y, 0).z); s[1] = std::max(s[1], D(x, y, NZ_DEF - 1).z); } for (int z = 1; z < NZ_DEF - 1; ++z) for (int y = 0; y < NY_DEF; ++y) { s[2] = std::max(s[2], -D(0, y, z).x); s[3] = std::max(s[3], D(NX_DEF - 1, y, z).x); } for (int z = 0; z < NZ_DEF; ++z) if (const double Z = R.r[size_t(rang(0, 2, z))].z; Z < R.cabAv && Z > R.cabAr) for (int x = 0; x < NX_DEF; ++x) s[4] = std::max(s[4], -D(x, 2, z).y);
  double neuf = 0; std::array<double, 5> plus{}; for (size_t k = 0; k < 5; ++k) { plus[k] = std::max(0.0, s[k] - v.ecrase[k]); neuf += plus[k] * (k == 4 ? 0.4 : k > 1 ? 0.8 : 0.55); v.ecrase[k] = std::max(v.ecrase[k], float(s[k])); } v.caisse -= float(std::min(0.6, neuf) + std::max(0.f, dv - 4) * 0.004);
  if (dv > 4) { const V3 o = origine(v); if (m_.ia) m_.ia->bruit(o.x, o.z, false); coupDeFeu(o.x, o.z, 25); }   // un choc s'entend
  const auto moteur = [&](double e, double p) { v.moteur -= float(std::max(0.0, e - 0.12) - std::max(0.0, e - p - 0.12)) * 1.3f; };
  if (civil) {
    const auto phare = [&](int x, int z, int k, double sens) { if (D(x, 1, z).z * sens > 0.05) casser(v, k); }; phare(0, 0, PhareG, -1); phare(2, 0, PhareD, -1); phare(0, NZ_DEF - 1, FeuG, 1); phare(2, NZ_DEF - 1, FeuD, 1);
    if (s[0] > 0.13) detacher(v, PareChocsAv); if (s[1] > 0.13) detacher(v, PareChocsAr); if (s[0] > 0.18 && !c.moteurArriere) { v.ouvertes |= 1u << Capot; v.faussees |= 1u << Capot; } if (s[1] > 0.18) { v.ouvertes |= 1u << Coffre; v.faussees |= 1u << Coffre; } if (s[0] > 0.60) detacher(v, Capot); if (s[1] > 0.60) detacher(v, Coffre); if (s[0] > 0.24 || s[4] > 0.10) casser(v, PareBrise); if (s[1] > 0.22 || s[4] > 0.12) casser(v, Lunette); if (s[2] > 0.09 || s[4] > 0.12) casser(v, VitresG); if (s[3] > 0.09 || s[4] > 0.12) casser(v, VitresD); if (s[1] > 0.30 && !c.moteurArriere) v.fuite += 0.02f; if (s[0] > 0.30 && !c.moteurArriere) v.temperature += 25;   // radiateur percé
    for (int p = PorteAvG; p <= PorteArD; ++p) if (const Ouvrant& o = c.ouvrants[size_t(p)]; o.genre) { const V3 a = champ(v, o.p), b = champ(v, o.poignee), h = champ(v, {o.p.x, c.h * 0.9, o.poignee.z}); const V3 e = b - a, f = h - a; const double tord = std::sqrt(pt(e, e)), voile = std::sqrt(pt(f, f)); if (tord > 0.10 || voile > 0.16) v.faussees |= 1u << p; if (tord > 0.24) { v.ouvertes |= 1u << p; } if (tord > 0.42) detacher(v, p); } }   // encadrement de travers : la portière se coince, puis s'ouvre, puis tombe
  moteur(s[c.moteurArriere ? 1 : 0], plus[c.moteurArriere ? 1 : 0]); if (v.moteur < 0) v.moteur = 0;
  if (dv > 5 && !blinde(v)) for (int k : std::vector<int>(v.occupants)) if (k >= 0) { Unite& o = m_.unites[size_t(k)]; if (o.etat == EtatUnite::Mort) continue; const V3 q = champ(v, c.sieges[size_t(std::clamp(o.siege, 0, int(c.sieges.size()) - 1))] + V3{0, 0.3, 0.55}); const double entre = std::max(0.0, std::sqrt(pt(q, q)) - 0.12); const float mal = float((dv - 5) * (dv - 5) * 0.38 + entre * 130); o.pv -= mal; if (o.pv <= 0) { o.etat = EtatUnite::Mort; m_.emettre("{\"type\":\"mort\",\"unite\":" + std::to_string(k) + ",\"par\":-1}"); if (o.humain) m_.ralentir("joueur abattu"); } }   // vitesse perdue, puis tableau de bord qui recule sur les genoux ; sans ceinture ni sac gonflable : 1987
  ejecter(v, dv); if (dv > 7) v.pvEquipage -= (dv - 7) * (dv - 7) * 0.55f; if (dv > 9 && v.marche && civil && !c.diesel && alea.unif() < 0.3f) { v.marche = false; v.cale = true; }
}
void Parc::alignerTrains(Vehicule& v) {   // les roues suivent les points d'ancrage : reculées, écartées, ouvertes ou couchées
  const VehiculeCfg& c = cfg(v); if (c.genre != Genre::Roues) return; for (size_t i = 0; i < v.roues.size(); ++i) { auto& r = v.roues[i]; const double x = c.xRoue(int(i)), z = c.essieux[i / 2], cote = x > 0 ? 1 : -1; const V3 b = champ(v, {x * 0.75, c.rayon, z}), h = champ(v, {x * 0.75, c.rayon + 0.45, z}), av = champ(v, {x * 0.75, c.rayon, z + 0.5}); r.dx = float(borne(b.x * 0.9, -0.35, 0.35)); r.dz = float(borne(b.z * 0.9, -0.6, 0.6)); r.pince = float(borne((av.x - b.x) * 0.7 - b.z * cote * 0.35, -0.4, 0.4)); r.carrossage = float(borne((h.x - b.x) * 0.9 - std::fabs(b.z) * cote * 0.15, -0.4, 0.4));
    const double e = std::sqrt(b.x * b.x + b.z * b.z); if (e > 0.24) crever(v, int(i)); if (e > 0.46 && !r.perdue) perdreRoue(v, int(i), {}); }
}
}  // namespace g1

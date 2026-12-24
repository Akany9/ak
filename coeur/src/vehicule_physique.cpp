// Physique des véhicules : corps rigide à six degrés de liberté, 10 sous-pas de 5 ms par tick, déterministe (+ − × ÷ √ et maths.hpp). Structure des voitures de Crysis
// (moteur, embrayage, boîte à seuils, suspension à rayon, frottement latéral, direction qui se raidit avec la vitesse) ; roulis souple à la GTA 4 ; chiffres de chaque engin : sa fiche.
#include <algorithm>
#include <cmath>
#include "g1/ia_escouade.hpp"
#include "g1/maths.hpp"
#include "g1/monde.hpp"
#include "g1/vehicules.hpp"

namespace g1 {
constexpr double G = 9.81, PI2 = 6.283185307179586;
static double borne(double x, double a, double b) { return x < a ? a : x > b ? b : x; }
static double signe(double x) { return x < 0 ? -1 : x > 0 ? 1 : 0; }
static V3 unit(const V3& a) { const double l = std::sqrt(pt(a, a)); return l > 1e-12 ? a * (1 / l) : V3{0, 1, 0}; }

void deduire(VehiculeCfg& c) {
  const std::string& k = c.categorie; if (c.genre == Genre::DeuxRoues) c.masse += 75;   // avec son pilote
  c.demult = c.genre == Genre::DeuxRoues ? 1 : c.genre == Genre::Chenilles ? 1.2 : c.genre == Genre::Bateau ? 9 : c.L > 7.5 ? 24 : c.masse > 3500 ? 21 : c.motrices == '4' ? 20 : 18;   // directions de l'époque, sans assistance ou peu : 3,3 à 5 tours de butée à butée (DÉCLARÉ)
  const bool roues = c.genre == Genre::Roues, lourd = c.masse > 3500; c.diesel = c.carburant == "diesel"; c.tole = c.blindage[1] <= 0; c.moteurArriere = c.id == "vw_combi_t2" || c.id == "vw_beetle" || c.id == "buggy_vw_sand" || k == "Tank" || k == "ArmoredCar" || c.id == "btr60pb" || c.id == "ratel_20" || c.id == "ratel_90" || (k == "CivilianBus" && c.id != "bus_mb_of1113");
  double z = 0; for (double e : c.essieux) z += e; if (!c.essieux.empty()) z /= double(c.essieux.size()); c.zAvant = c.essieux.empty() ? c.L * 0.5 : z + c.avant; c.zArriere = c.zAvant - c.L; for (double& e : c.essieux) e = z - e;   // désormais : z de chaque essieu
  c.hcg = c.h * (c.genre == Genre::Chenilles ? 0.40 : c.genre == Genre::DeuxRoues ? 0.52 : k == "CivilianBus" ? 0.33 : lourd ? 0.40 : 0.37); if (c.genre == Genre::Avion || c.genre == Genre::Helico) c.hcg = std::min(2.2, c.h * 0.42); if (c.genre == Genre::Bateau) c.hcg = c.h * (c.L > 30 ? 0.22 : 0.35);
  c.course = c.genre == Genre::Chenilles ? 0.34 : c.genre == Genre::DeuxRoues ? (k == "Motocross" ? 0.30 : 0.16) : lourd ? 0.30 : c.motrices == '4' ? 0.28 : 0.24; c.garde = c.genre == Genre::Chenilles ? 0.42 : std::max(0.12, c.rayon * (lourd || c.motrices == '4' ? 0.75 : 0.5)); if (c.genre == Genre::Helico || c.genre == Genre::Avion) c.garde = c.rayon + 0.3;
  c.frottement = c.genre == Genre::Chenilles ? 0.85 : k == "Sedan" || k == "Compact" || k == "Taxi" || k == "VIP_Sedan" ? 0.95 : c.genre == Genre::DeuxRoues ? 1.0 : lourd ? 0.78 : 0.88;
  const int n = c.genre == Genre::DeuxRoues ? (k == "Moped" || k == "Bicycle" ? 1 : k == "Scooter" ? 4 : 5) : c.genre == Genre::Chenilles ? (c.vmax < 5 ? 3 : 5) : lourd ? 5 : 4; const double etage = c.genre == Genre::DeuxRoues ? (n == 1 ? 1 : 2.8) : c.genre == Genre::Chenilles ? (c.vmax < 5 ? 2.6 : 5.5) : lourd ? 6.4 : 3.7;
  if (c.kw > 0 && c.rayon > 0 && c.vmax > 0) { const double haut = c.trMax * 0.94 * PI2 / 60 * c.rayon / c.vmax; c.rapports.clear(); double raison = 1; if (n > 1) { double a = 1, b = etage; for (int i = 0; i < 40; ++i) { raison = (a + b) * 0.5; double p = 1; for (int j = 1; j < n; ++j) p *= raison; (p < etage ? a : b) = raison; } } double r = haut; for (int i = 1; i < n; ++i) r *= raison; for (int i = 0; i < n; ++i) { c.rapports.push_back(r); r /= raison; } }
  const double cx = c.genre == Genre::DeuxRoues ? 0.45 : c.L > 5.8 || k == "Van" ? 0.72 * c.l * c.h * 0.85 : 0.44 * c.l * c.h * 0.85; c.kAir = 0.6 * cx;
  if (c.kw > 0 && c.vmax > 0) { const double dispo = c.kw * 850 / c.vmax - (c.genre == Genre::Chenilles ? 0.045 : 0.015) * c.masse * G; c.kAir = borne(dispo / (c.vmax * c.vmax), c.kAir * 0.25, c.kAir * 2.5); }   // calée pour que l'engin atteigne la vitesse de sa fiche, dans des limites plausibles
  (void)roues;
  // Tenue de route DÉCLARÉE, entre Watch Dogs 2 (obéit vite), GTA IV (la caisse vit) et BeamNG (elle vient des pièces) : pneus de 1987, environ 0,75 g de côté en berline ; suspensions longues et souples. Trains : vehicule_trains.cpp
  c.derive = c.genre != Genre::Roues ? 1.f : lourd ? 0.92f : 0.90f; if (c.genre == Genre::Roues || c.genre == Genre::Remorque) { const double e = c.essieux.size() > 1 ? c.essieux.front() - c.essieux.back() : 0; c.zcg = e * (c.genre == Genre::Remorque ? 0 : c.moteurArriere ? -0.09 : c.motrices == 'V' ? 0.11 : lourd ? 0.05 : 0.04); for (size_t t = 0; t < 2; ++t) c.trains[t] = trainDe(c.trains[t].type, c, t == 0); }
  const Ouvrant &og = c.ouvrants[PorteArG], &oc = c.ouvrants[Coffre]; c.battants = og.genre == 'r' && oc.genre == 'r' && std::fabs(og.p.z - oc.p.z) < 0.2 && og.p.x * oc.p.x < 0 && std::fabs(oc.axe.y) > 0.5;
  for (Soute& s : c.soutes) { s.piece = s.fixe ? -1 : c.id == "vw_beetle" ? int(Capot) : int(Coffre); if (s.piece >= 0 && !c.ouvrants[size_t(s.piece)].genre) s.piece = -1; }
}
Axes axesDe(const Vehicule& v) {
  const double w = v.q[0], x = v.q[1], y = v.q[2], z = v.q[3];
  return {{1 - 2 * (y * y + z * z), 2 * (x * y + w * z), 2 * (x * z - w * y)}, {2 * (x * y - w * z), 1 - 2 * (x * x + z * z), 2 * (y * z + w * x)}, {2 * (x * z + w * y), 2 * (y * z - w * x), 1 - 2 * (x * x + y * y)}};
}
static V3 inertie(const VehiculeCfg& c) { const double m = c.masse / 12, h = std::max(0.6, c.h * 0.8), l = c.genre == Genre::Avion ? std::min(c.l, 14.0) * 0.6 : std::max(0.5, c.l); return {m * (c.L * c.L * 0.8 + h * h), m * (c.L * c.L * 0.8 + l * l), m * (l * l + h * h)}; }
double Parc::hauteurSol(double x, double z) const { double y = m_.hauteur(x, z); for (int i : ponts_) { const Structure& s = m_.structures[size_t(i)]; double lx, lz; Monde::versLocal(s, x, z, lx, lz); if (std::fabs(lx) < s.c.l * 0.5 && std::fabs(lz) < s.c.p * 0.5) y = std::max(y, s.y + s.c.h); } return y; }
V3 Parc::normale(double x, double z) const { const double e = 0.6; return unit({hauteurSol(x - e, z) - hauteurSol(x + e, z), 2 * e, hauteurSol(x, z - e) - hauteurSol(x, z + e)}); }
Parc::Mat Parc::sol(double x, double z) const {   // adhérence DÉCLARÉE : bitume 0,95, terre 0,75, herbe 0,65, boue 0,45
  for (int i : ponts_) { const Structure& s = m_.structures[size_t(i)]; double lx, lz; Monde::versLocal(s, x, z, lx, lz); if (std::fabs(lx) < s.c.l * 0.5 && std::fabs(lz) < s.c.p * 0.5) return {0.9, 0.013, false}; }
  Mat r; const int c = m_.celluleIndex(x, z); if (c >= 0) switch (m_.cellules[size_t(c)].biome) { case Biome::Urbain: r = {0.95, 0.013, false}; break; case Biome::Roche: r = {0.8, 0.03, false}; break; case Biome::Sable: r = {0.6, 0.09, false}; break; case Biome::Marais: r = {0.45, 0.16, false}; break; case Biome::Eau: r = {0.4, 0.2, true}; break; case Biome::Foret: r = {0.62, 0.055, false}; break; default: r = {0.68, 0.045, false}; }
  for (const Arete& e : m_.aretes) { const Noeud &a = m_.noeuds[size_t(e.a)], &b = m_.noeuds[size_t(e.b)]; const double dx = b.x - a.x, dz = b.z - a.z, l2 = dx * dx + dz * dz; if (l2 < 1) continue; const double t = borne(((x - a.x) * dx + (z - a.z) * dz) / l2, 0, 1), ex = x - a.x - dx * t, ez = z - a.z - dz * t; if (ex * ex + ez * ez < 36) { r.mu = 0.92; r.roul = 0.014; r.eau = false; break; } }
  if (m_.meteo == 1 || m_.meteo == 3) r.mu *= 1 - 0.28 * m_.meteoIntensite; else if (m_.meteo == 4) r.mu *= 1 - 0.55 * m_.meteoIntensite; return r;
}
static double couple(const VehiculeCfg& c, double x) { if (x > 1.03) return 0; const double t = 1.2 * c.kw * 1000 / (0.9 * c.trMax * PI2 / 60); return t * std::max(0.35, 1 - 1.36 * (x - 0.55) * (x - 0.55)); }   // plein couple vers 55 % du régime, pleine puissance vers 90 %

void Parc::moteur(Vehicule& v, double h, double vRoue, double& force, double& frein) {
  const VehiculeCfg& c = cfg(v); force = 0; frein = 0; const double ralenti = c.genre == Genre::DeuxRoues ? 1300 : c.trMax * (c.diesel ? 0.26 : 0.17); const bool velo = c.carburant == "aucun";
  if (!v.marche || c.rapports.empty()) { v.tr = float(std::max(0.0, v.tr - 4000 * h)); v.puissance = 0; frein = 0.015 * c.masse * G; return; }
  const double av = vRoue; double g = v.gaz; bool arriere = v.rapport < 0; if (g < -0.05 && av < 1.2 && !arriere) { v.rapport = -1; arriere = true; v.bascule = 0.25f; } else if (g > 0.05 && av > -1.2 && arriere) { v.rapport = 1; arriere = false; v.bascule = 0.25f; }
  const double accel = arriere ? std::max(0.0, -g) : std::max(0.0, g), freine = arriere ? std::max(0.0, g) : std::max(0.0, -g); frein = freine * c.masse * G * (c.genre == Genre::DeuxRoues ? 0.95 : c.masse > 3500 ? 0.75 : 1.0);
  const double rap = arriere ? c.rapports[0] * 0.95 : c.rapports[size_t(std::clamp(v.rapport, 1, int(c.rapports.size())) - 1)], wr = std::fabs(av) / c.rayon, tRoue = wr * rap * 60 / PI2;
  if (v.bascule > 0) v.bascule -= float(h);
  else if (!arriere) { const double haut = c.trMax * (0.62 + 0.33 * accel), bas = c.trMax * (0.30 + 0.16 * accel); const int n = int(c.rapports.size()); if (tRoue > haut && v.rapport < n) { ++v.rapport; v.bascule = c.masse > 3500 ? 0.55f : 0.3f; } else if (tRoue < bas && v.rapport > 1) { const double d = c.rapports[size_t(v.rapport - 2)] / rap; if (tRoue * d < c.trMax * 0.88) { --v.rapport; v.bascule = 0.2f; } } }
  const double sante = v.moteur > 1 ? v.moteur : v.moteur > 0.5 ? 1 : 0.35 + 1.3 * v.moteur, patine = std::max(tRoue, ralenti + accel * (c.trMax * 0.48 - ralenti) * std::max(0.0, 1 - tRoue / (c.trMax * 0.45)));   // embrayage : au démarrage le moteur monte sans attendre les roues
  const double cible = velo ? tRoue : v.bascule > 0 ? ralenti + (patine - ralenti) * 0.7 : patine; v.tr = float(v.tr + (cible - v.tr) * std::min(1.0, h * 9)); if (v.moteur < 0.35 && (int(m_.temps * 7) + v.id) % 9 == 0) v.tr *= 0.985f;   // ratés
  if (v.bascule <= 0 && accel > 0) force = couple(c, v.tr / c.trMax) * rap * 0.86 * accel * sante / c.rayon * (arriere ? -1 : 1);
  if (c.genre == Genre::DeuxRoues) force = borne(force, -0.3 * c.masse * G, 0.62 * c.masse * G); if (tRoue > c.trMax * 1.02) force = 0; if (accel < 0.02 && std::fabs(av) > 0.3 && !velo) frein += 0.10 * couple(c, 0.55) * rap * std::min(1.0, tRoue / c.trMax) / c.rayon + 0.02 * c.masse;   // frein moteur
  v.puissance = float(borne(std::fabs(force * av) / (c.kw * 1000 + 1) + 0.12 * accel + 0.04, 0, 1));
  const double litres = velo ? 0 : (std::fabs(force * av) / 0.86 + 0.045 * c.kw * 1000 * v.tr / c.trMax) / (c.diesel ? 0.36 * 35.8e6 : c.carburant == "kerosene" ? 0.25 * 34.7e6 : 0.27 * 32.2e6) * h; v.essence = float(std::max(0.0, double(v.essence) - litres)); if (!velo && v.essence <= 0) { v.marche = false; v.cale = true; evenement(v, "panne"); }
}
void Parc::contactsCaisse(Vehicule& v, double h, V3& F, V3& T) {   // la caisse contre le sol : tonneaux, chocs de pare-chocs, épaves
  const VehiculeCfg& c = cfg(v); const Axes A = axesDe(v); const double hx = (c.genre == Genre::Avion ? 1.0 : c.l * 0.48), k = c.masse * G / 0.04, a = 0.55 * std::sqrt(k * c.masse); const bool couche = c.genre == Genre::DeuxRoues; const Reseau* R = souplePossible(v) ? &reseau(v.cfg) : nullptr;
  for (int i = 0; i < 12; ++i) {
    const double x = (i & 1 ? 1 : -1) * hx * (couche ? 0.9 : i & 2 ? 0.8 : 1), y = i & 2 ? c.h * 0.94 : c.garde, z = i < 4 ? c.zAvant * 0.96 : i < 8 ? c.zArriere * 0.96 : (c.zAvant + c.zArriere) * 0.5; if (couche && !(i & 2) && !v.chute) continue;
    const V3 l = R ? R->r[size_t((i & 1 ? 0 : 2) + 3 * ((i & 2 ? 2 : 0) + 3 * (i < 4 ? 0 : i < 8 ? NZ_DEF - 1 : NZ_DEF / 2)))] : V3{x, y, z}, r = A.versMonde((R ? l + v.def[size_t((i & 1 ? 0 : 2) + 3 * ((i & 2 ? 2 : 0) + 3 * (i < 4 ? 0 : i < 8 ? NZ_DEF - 1 : NZ_DEF / 2)))] : l) - V3{0, c.hcg, 0}); const V3 P = v.p + r; const double prof = hauteurSol(P.x, P.z) - P.y; if (prof <= 0) continue; const V3 n = normale(P.x, P.z), vp = v.v + vx(v.w, r); const double vn = pt(vp, n), N = std::max(0.0, std::min(8 * c.masse * G, k * std::min(prof, 0.4) - a * vn * 0.35)); if (N <= 0) continue;
    if ((c.genre == Genre::Avion || c.genre == Genre::Helico) && vn < -7 && !v.epave && v.minuterie <= 0) { v.minuterie = 0.01f; continue; }   // il s'écrase
    if (vn < -3.5 && R) { activer(v, -vn); if (v.choc.actif) return; }
    if (vn < -4 && v.calme < 0.4f) { choc(v, {x, y, z}, A.versLocal(n), std::min(-vn, 12.0) * 0.5); }
    V3 t = vp - n * vn; const double vt = std::sqrt(pt(t, t)); V3 f = n * N; if (vt > 1e-6) f += t * (-std::min(0.55 * N, vt * c.masse * 0.12 / h) / vt); F += f; T += vx(r, f); }
}
void Parc::flotter(Vehicule& v, double h, V3& F, V3& T) {   // six flotteurs ; hélice à l'arrière, qui pousse où regarde le gouvernail
  const VehiculeCfg& c = cfg(v); const Axes A = axesDe(v); const double eau = m_.D.scenario.niveauEau, tirant = borne(c.masse / (1000 * c.L * c.l * 0.55), 0.08, 4), k = c.masse * G / 6 / tirant; int mouille = 0;
  for (int i = 0; i < 6; ++i) { const V3 r = A.versMonde({(i & 1 ? 0.4 : -0.4) * c.l, -c.hcg, (i / 2 - 1) * 0.4 * c.L}), P = v.p + r; const double sol = m_.hauteur(P.x, P.z), prof = eau - P.y; const V3 vp = v.v + vx(v.w, r);
    if (prof > 0) { ++mouille; const double N = std::max(0.0, k * std::min(prof, tirant * 2.2) * (v.epave ? 0.45 : 1) - 0.9 * std::sqrt(k * c.masse / 6) * vp.y); F.y += N; T += vx(r, {0, N, 0}); }
    if (P.y < sol) { const double N = std::max(0.0, c.masse * G * 2 * (sol - P.y) - 2 * c.masse * vp.y); const V3 f{-vp.x * c.masse * 0.6, N, -vp.z * c.masse * 0.6}; F += f; T += vx(r, f); } }
  const double va = pt(v.v, A.a), vl = pt(v.v, A.g), m = mouille / 6.0; F += A.a * (-signe(va) * va * va * c.kw * 1000 * 0.55 / (c.vmax * c.vmax * c.vmax) * m - va * c.masse * 0.01 * m) + A.g * (-vl * c.masse * 0.9 * m); T += v.w * (-c.masse * c.L * c.L * 0.10 * m);
  if (v.marche && m > 0.2) { const double pousse = v.gaz * std::min(c.kw * 1000 * 0.55 / std::max(1.5, std::fabs(va)), c.masse * 2.2) * (v.gaz < 0 ? 0.4 : 1); const double a = v.braquage * 0.55; const V3 f = (A.a * dcos(a) + A.g * dsin(a)) * pousse; F += f; T.y += pt(vx(A.versMonde({0, 0, c.zArriere}), f), {0, 1, 0}) * 0.5; T.y += -v.braquage * va * c.masse * c.L * 0.05;
    v.puissance = float(std::fabs(v.gaz)); v.tr = float(v.tr + (c.trMax * (0.25 + 0.7 * std::fabs(v.gaz)) - v.tr) * h * 3); v.essence = float(std::max(0.0, double(v.essence) - std::fabs(v.gaz) * c.kw * 1000 / (0.27 * 32.2e6) * h)); } else v.puissance = 0;
}
void Parc::vol(Vehicule& v, double h, V3& F, V3& T) {   // pilotage simple : on commande une vitesse et un cap, l'assiette suit ; ce n'est pas un simulateur de vol
  const VehiculeCfg& c = cfg(v); const Axes A = axesDe(v); const V3 I = inertie(c); const bool vole = v.marche && !v.epave && v.moteur > 0.05f; v.tr = float(v.tr + ((vole ? 1.0 : 0.0) * c.trMax * (c.genre == Genre::Helico ? 1.0 : 0.3 + 0.7 * std::max(0.f, v.gaz)) - v.tr) * std::min(1.0, h * (c.genre == Genre::Helico ? 0.35 : 0.6))); if (!vole) { v.puissance = 0; F += v.v * (-c.masse * 0.03); T += v.w * (-I.y * 0.4); return; }
  const double regime = v.tr / c.trMax; v.essence = float(std::max(0.0, double(v.essence) - (c.genre == Genre::Helico ? 0.04 * c.kw / 200 : 0.35 + 0.7 * std::max(0.f, v.gaz)) * h)); if (v.essence <= 0) { v.marche = false; evenement(v, "panne"); } V3 avant, haut; double cap = v.viseAz;
  if (c.genre == Genre::Helico) {
    if (regime < 0.85) { v.puissance = float(regime * 0.4); return; } const V3 ca{dsin(cap), 0, dcos(cap)}, cg{dcos(cap), 0, -dsin(cap)}; const bool aide = v.moteur < 0.35f; const V3 veut = ca * (v.gaz * c.vmax * (v.gaz < 0 ? 0.3 : 0.92)) + cg * (-v.volant * c.vmax * 0.3); V3 acc = (veut - V3{v.v.x, 0, v.v.z}) * 0.55; const double l = std::sqrt(pt(acc, acc)); if (l > 4.5) acc = acc * (4.5 / l);
    const double az = borne((v.monte * 9 - (aide ? 5 : 0) - v.v.y) * 1.2, -6, 6); haut = unit({acc.x, G + az, acc.z}); avant = ca; const double pous = c.masse * (G + az) / std::max(0.6, A.h.y); F += A.h * borne(pous, 0, c.masse * 17); if (v.moteur < 0.2f) T.y += I.y * 1.6;   // rotor de queue touché : il part en vrille
    v.puissance = float(borne(0.45 + 0.08 * l + 0.05 * std::max(0.0, az), 0, 1));
  } else {
    const double va = pt(v.v, A.a), dec = c.vmax > 200 ? 78 : c.vmax > 120 ? 48 : 38, pousse = c.vmax > 300 ? 7.0 : c.vmax > 180 ? 5.5 : 3.0, port = borne(va * va / (dec * dec), 0, 1); v.puissance = std::max(0.f, v.gaz); F += A.a * (c.masse * (pousse * std::max(0.f, v.gaz) * (0.35 + 0.65 * v.moteur) - pousse * va * std::fabs(va) / (c.vmax * c.vmax * 0.75)));
    if (port < 0.25 && !(v.loin)) { F.y += c.masse * G * port; if (va > 2) T.y += -v.volant * I.y * std::min(1.0, va / 12) * 0.8 - v.w.y * I.y * 1.5; return; } const double site = borne(v.viseSite, -0.5, 0.45) * port; V3 but{dsin(cap) * dcos(site), dsin(site), dcos(cap) * dcos(site)}; const V3 d = but - A.a * pt(but, A.a); const double vira = std::min(1.6, 5.5 * G / std::max(60.0, va)); V3 tour = d * 1.4; const double lt = std::sqrt(pt(tour, tour)); if (lt > vira) tour = tour * (vira / lt); avant = unit(A.a + tour * 0.6); haut = unit(V3{0, G, 0} + tour * va * 0.9);
    const V3 vd = A.a * va; F += (vd - v.v) * (c.masse * 2.2 * port); F.y += c.masse * G * port; F += tour * (c.masse * va * port); }
  const V3 e = vx(A.h, haut) * 3.0 + vx(A.a, avant) * 2.2, l = A.versLocal(e), wl = A.versLocal(v.w); T += A.versMonde({I.x * (l.x * 2.2 - wl.x * 3.2), I.y * (l.y * 2.2 - wl.y * 3.2), I.z * (l.z * 2.2 - wl.z * 3.2)});
}

// Compteur entraîné par câble depuis la sortie de boîte : il lit les roues motrices, pas la route (il s'affole si elles patinent, tombe si elles se bloquent). Essence et eau : jauges électriques, au repos sans contact.
void Parc::instruments(Vehicule& v, double h) {
  const VehiculeCfg& c = cfg(v); double w = 0; int n = 0; const int ne = int(c.essieux.size()), parEssieu = c.genre == Genre::DeuxRoues ? 1 : 2;
  if (c.genre == Genre::Roues || c.genre == Genre::DeuxRoues) for (size_t i = 0; i < v.roues.size(); ++i) { const int e = int(i) / parEssieu; if (v.roues[i].perdue || (c.motrices == 'V' ? e != 0 : c.motrices == 'A' ? (ne > 2 ? e == 0 : e != ne - 1) : false)) continue; w += std::fabs(v.roues[i].omega); ++n; }
  const double kmh = 3.6 * (n ? w / n * c.rayon : std::sqrt(pt(v.v, v.v))), fouet = n && kmh > 3 ? borne(1 - kmh / 60, 0, 1) * 1.6 * dsin(double(v.roues.back().angle) * 1.3) : 0;   // fouet du câble à basse vitesse
  const bool contact = v.marche && !v.epave; const double plein = c.reservoir > 0 ? v.essence / c.reservoir : 0;
  const double val[4] = {kmh + fouet, v.tr / 100, contact ? plein : 0, contact ? (v.temperature - 40) / 85 : 0}, retard[4] = {0.12, 0.08, 1.4, 1.8};
  for (size_t k = 0; k < 4; ++k) { const double but = c.cadrans[k][1] * borne(val[k] / c.cadrans[k][2], 0, k < 2 ? 1.04 : 1.0); v.aiguilles[k] = float(v.aiguilles[k] + (but - v.aiguilles[k]) * std::min(1.0, h / retard[k])); }
  v.reserve = contact && plein < 0.12;
}
void Parc::pas(Vehicule& v, double h) {
  instruments(v, h);
  const VehiculeCfg& c = cfg(v); const Axes A = axesDe(v); V3 F{0, -c.masse * G, 0}, T; const bool deux = c.genre == Genre::DeuxRoues, chen = c.genre == Genre::Chenilles; const double av = pt(v.v, A.a), rapide = std::fabs(av);
  // direction : 33° à l'arrêt, 4° de moins par 10 km/h, jamais sous 6° ; les roues ne tournent pas instantanément
  const double maxi = deux ? std::min(0.62, datan2((c.essieux[0] - c.essieux.back()) * 6.5, std::max(1.0, av * av))) : borne((c.L > 5.8 ? 0.68 : 0.58) - rapide * 0.02, 0.09, 0.68), but = v.volant * (chen || c.genre == Genre::Bateau ? 1 : maxi); 
  if (deux || chen || c.genre == Genre::Bateau) v.braquage = float(v.braquage + borne(but - v.braquage, -2.0 * h, 2.0 * h));
  else {   // deux mains tournent un volant à trois tours par seconde au plus ; lâché, la chasse le ramène d'autant plus vite que l'on roule
    const double main = 19 / c.demult, rappel = main * borne(0.25 + rapide * 0.09, 0.25, 1), tx = std::fabs(but) < std::fabs(v.braquage) || but * v.braquage < 0 ? std::max(rappel, std::fabs(v.volant) > 0.05 ? main : 0.0) : main; v.braquage = float(v.braquage + borne(but - v.braquage, -tx * h, tx * h)); }
  { double creve = 0, saute = 0; for (size_t i = 0; i < 2 && i < v.roues.size(); ++i) { creve += v.roues[i].crevee ? 1 : 0; saute += v.roues[i].glisse; } const double phase = v.roues.empty() ? 0 : v.roues[0].angle, force = borne(rapide / 15, 0, 1) * (0.09 * creve + 0.035 * saute); v.tremble = float(force * dsin(phase) + force * 0.4 * dsin(phase * 2.7)); v.angleVolant = float(v.braquage * c.demult + (deux ? 0 : v.tremble)); }

  if (c.genre == Genre::Bateau) flotter(v, h, F, T); else if (c.genre == Genre::Roues || c.genre == Genre::Remorque) rouler(v, h, F, T);
  else {
    if (c.genre == Genre::Avion || c.genre == Genre::Helico) vol(v, h, F, T);
    double force = 0, frein = 0; if (c.kw > 0 && c.genre != Genre::Avion && c.genre != Genre::Helico) moteur(v, h, av, force, frein); else frein = v.freinMain || !v.marche ? c.masse * G * 0.5 : 0;
    if (v.chargeM > 0) {   // chargé : il accélère et freine moins, s'affaisse là où la charge est posée, et une charge haute le fait pencher en virage
      const double q = c.masse / (c.masse + v.chargeM); force *= q; frein *= q; const double m = c.masse * std::min(0.45, 0.4 * v.chargeM / c.masse); F.y -= m * G; const V3 r = A.versMonde(v.chargeC - V3{0, c.hcg, 0}); T += vx(r, V3{0, -m * G, 0}); if (rapide > 3 && !deux) { const V3 a = vx(v.w, v.v); T += vx(A.h * std::max(0.0, v.chargeC.y - c.hcg), a * (-m)); } }
    const int n = int(v.roues.size()), ne = int(c.essieux.size()), parE = deux ? 1 : 2; double motrices = 0; for (int e = 0; e < ne; ++e) motrices += c.motrices == '4' || c.motrices == 'T' ? 1 : c.motrices == 'V' ? e == 0 : ne > 2 ? e > 0 : e == ne - 1; motrices = std::max(1.0, motrices * parE);
    const double M = c.masse / std::max(1, n), s0 = c.course * 0.45, k = M * G / s0, amort = 2 * 0.42 * std::sqrt(k * M); double tourne = 0; if (chen) { const double veut = -v.braquage * (rapide < 1.5 ? 0.75 : 0.55), I = inertie(c).y, enPrise = v.marche && std::fabs(v.volant) > 0.02 ? 1 : 0; tourne = enPrise * ((veut - v.w.y) * I * 5 + signe(veut) * 0.35 * c.masse * G * (c.essieux[0] - c.essieux[size_t(ne - 1)]) * 0.30) / std::max(0.5, c.voie) / (n * 0.5); }
    std::array<double, 24> comp{}; const Mat ma = sol(v.p.x, v.p.z); int auSol = 0;
    for (int i = 0; i < n && i < 24; ++i) {
      Vehicule::Roue& r = v.roues[size_t(i)]; r.sol = false; r.glisse *= float(1 - 6 * h); if (r.perdue) { r.charge = 0; continue; } const int e = i / parE; const double x = deux ? 0 : c.xRoue(i, parE), z = c.essieux[size_t(e)], ray = c.rayon * (r.crevee ? 0.82 : 1); const V3 haut = A.versMonde({x, c.rayon + c.course * 0.55 - c.hcg, z}), P = v.p + haut;
      const double d = (P.y - hauteurSol(P.x, P.z)) / std::max(0.3, A.h.y), lon = d - ray, cp = c.course - lon; if (cp <= 0 || A.h.y < 0.25) { r.comp = 0; r.charge = 0; r.omega *= float(1 - 0.3 * h); r.angle = float(r.angle + r.omega * h); continue; }
      comp[size_t(i)] = cp; const V3 nr = normale(P.x, P.z), rc = haut - A.h * std::min(d, c.course + ray), vp = v.v + vx(v.w, rc); double N = k * cp + (cp > c.course ? k * 4 * (cp - c.course) : 0) - amort * pt(vp, A.h); N = borne(N, 0, M * G * 7); r.comp = float(std::min(cp, c.course)); r.charge = float(N); if (N <= 0) continue; r.sol = true; ++auSol;
      // freins : chaque roue selon sa charge, l'arrière retenu avant l'avant (répartiteur) ; sans lui la voiture part de travers en ligne droite
      const double st = chen || deux ? (deux && e == 0 ? v.braquage : 0) : e == 0 ? v.braquage : ne > 3 && e == 1 ? v.braquage * 0.7 : 0; V3 f = st != 0 ? A.a * dcos(st) - A.g * dsin(st) : A.a; f = unit(f - nr * pt(nr, f)); const V3 s = vx(nr, f); const double vlo = pt(vp, f), vla = pt(vp, s);
      const double mu = ma.mu * c.frottement * (r.crevee ? 0.6 : 1) / 0.92, prise = mu * N, mw = N / G; const bool motr = c.motrices == '4' || c.motrices == 'T' || (c.motrices == 'V' ? e == 0 : ne > 2 ? e > 0 : e == ne - 1), main = v.freinMain && (chen || e == ne - 1 || ne > 2 || !v.marche);
      double fx = (motr ? force / motrices : 0) - (chen ? (x > 0 ? 1 : -1) * tourne : 0), fr = (deux || chen ? frein / n : std::min(frein / n * N / (M * G), prise * (e == 0 ? 0.90 : 0.72))) + (main ? 0.9 * mu * N + M * 2 : 0) + (ma.roul + (chen ? 0.03 : 0)) * N * (r.crevee ? 4 : 1); const double stop = std::fabs(vlo) * mw / h * 0.4; fr = std::min(fr, stop); const double demande = fx - signe(vlo) * fr;
      const double alpha = datan2(vla, std::fabs(vlo) + 0.6); double fy = -(chen ? 0.62 : c.derive) * prise * dsin(1.35 * datan2((deux ? 10 : 8.5) * alpha, 1.0)); const double my = std::fabs(vla) * mw / h * 0.4; fy = borne(fy, -my, my); fx = demande;
      if (main && rapide > 2) fy *= 0.45; const double tot = std::sqrt(fx * fx + fy * fy); if (tot > prise) { const double q = prise / tot; fx *= q; fy *= q; } r.glisse = std::max(r.glisse, float(borne((tot / (prise + 1) - 0.92) * 2 + (std::fabs(vla) - 1.2) * 0.12, 0, 1)));
      const double roule = vlo / c.rayon; if (motr && std::fabs(force / motrices) > prise * 1.02) r.omega = float(r.omega + borne((std::fabs(force / motrices) - prise) * signe(force) * 0.004, -60, 60) * h * 60 * 0.2 + (roule - r.omega) * h * 2); else if (main && fr > 0.7 * prise && rapide > 1) r.omega *= float(1 - 12 * h); else r.omega = float(roule); r.angle = float(r.angle + r.omega * h);
      V3 fr3 = nr * N + f * fx + s * fy; F += fr3; V3 bras = rc; const double haute = deux ? 1.0 : c.masse > 3500 ? 0.35 : 0.42; T += vx(rc, nr * N); bras = rc + A.h * (std::fabs(rc.y) * haute); T += vx(bras, s * fy) + vx(rc + A.h * (std::fabs(rc.y) * (deux ? 0.9 : 0.55)), f * fx);   // efforts repris plus haut que le sol : la caisse penche, mais se couche moins volontiers
    }
    if (!deux && !chen) for (int e = 0; e < ne; ++e) { const double dc = comp[size_t(e * 2)] - comp[size_t(e * 2 + 1)], f = borne(dc * k * 0.9, -M * G * 1.5, M * G * 1.5); T += A.a * (f * c.voie * 0.5); }   // barre antiroulis : un côté comprimé, l'autre le retient
    if (deux && !v.chute) { const double pen = A.g.y, veut = borne(-v.w.y * av / G, -0.85, 0.85); const V3 I = inertie(c); const bool tenu = !v.occupants.empty() && v.occupants[0] >= 0; const double cible = c.id == "ural_sidecar" ? 0 : tenu || rapide > 3 ? dsin(datan2(veut, 1.0)) : -0.16; const double ks = 420, kd = 34; T += A.a * (I.z * (ks * (cible - pen) - kd * pt(v.w, A.a))); if (rapide < 8 && auSol) T += A.h * (I.y * (-pt(v.w, A.h) - v.braquage * av / std::max(1.0, c.essieux[0] - c.essieux[size_t(ne - 1)])) * 6); }   // le pilote ou la béquille tient la machine ; en virage elle penche comme il faut
    const double vv = std::sqrt(pt(v.v, v.v)); if (c.genre != Genre::Avion && c.genre != Genre::Helico) F += v.v * (-c.kAir * vv); if (ma.eau && c.genre != Genre::Helico) { const double prof = m_.D.scenario.niveauEau - (v.p.y - c.hcg); if (prof > 0) { F += v.v * (-c.masse * std::min(2.0, prof)); F.y += c.masse * G * std::min(0.9, prof * 0.35); } }
  }
  if (!v.choc.actif) contactsCaisse(v, h, F, T); const V3 I = inertie(c), tl = A.versLocal(T), w1 = v.w; v.v += F * (h / c.masse); v.w += A.versMonde({tl.x / I.x, tl.y / I.y, tl.z / I.z}) * h; v.w = v.w * (1 - 0.35 * h); const double lw = std::sqrt(pt(v.w, v.w)); if (lw > 9) v.w = v.w * (9 / lw);
  if (c.zcg != 0) { const V3 g = A.versMonde({0, 0, c.zcg}); v.v += vx(v.w - w1, g) * -1; }
  if (v.choc.actif) return;   // ses nœuds avancent seuls : chocs()
  v.p += v.v * h; const double w0 = v.q[0], x0 = v.q[1], y0 = v.q[2], z0 = v.q[3], hx = v.w.x * h * 0.5, hy = v.w.y * h * 0.5, hz = v.w.z * h * 0.5; v.q[0] = w0 - hx * x0 - hy * y0 - hz * z0; v.q[1] = x0 + hx * w0 + hy * z0 - hz * y0; v.q[2] = y0 + hy * w0 + hz * x0 - hx * z0; v.q[3] = z0 + hz * w0 + hx * y0 - hy * x0;
  const double l = std::sqrt(v.q[0] * v.q[0] + v.q[1] * v.q[1] + v.q[2] * v.q[2] + v.q[3] * v.q[3]); for (double& q : v.q) q /= l; const double lim = m_.taille * 0.5 - 4; if (c.genre != Genre::Avion) { v.p.x = borne(v.p.x, -lim, lim); v.p.z = borne(v.p.z, -lim, lim); }
}
void Parc::impulsion(Vehicule& v, const V3& j, const V3& P) { const VehiculeCfg& c = cfg(v); const Axes A = axesDe(v); v.v += j * (1 / c.masse); const V3 I = inertie(c), t = A.versLocal(vx(P - v.p, j)); v.w += A.versMonde({t.x / I.x, t.y / I.y, t.z / I.z}); v.dormant = false; v.calme = 0; }
static double souplesse(const Vehicule& v, const VehiculeCfg& c, const V3& P, const V3& n) { const Axes A = axesDe(v); const V3 I = inertie(c), t = A.versLocal(vx(P - v.p, n)); const V3 w = A.versMonde({t.x / I.x, t.y / I.y, t.z / I.z}); return 1 / c.masse + pt(n, vx(w, P - v.p)); }
void Parc::resoudre(Vehicule& a, Vehicule* b, const V3& n, double prof, const V3& P) {   // n : de l'obstacle vers a
  const VehiculeCfg& ca = cfg(a); const V3 va = a.v + vx(a.w, P - a.p), vb = b ? b->v + vx(b->w, P - b->p) : V3{}; const V3 r = va - vb; const double vn = pt(r, n), k = souplesse(a, ca, P, n) + (b ? souplesse(*b, cfg(*b), P, n) : 0), part = b ? cfg(*b).masse / (ca.masse + cfg(*b).masse) : 1; a.p += n * (prof * part); if (b) { b->p += n * (-prof * (1 - part)); if (prof > 0.02) b->dormant = false; }
  if (vn >= 0) return; const double j = -vn * (std::fabs(vn) > 4 ? 1.06 : 1.0) / k; V3 t = r - n * vn; const double lt = std::sqrt(pt(t, t)); V3 J = n * j; if (lt > 0.01) J += t * (-std::min(0.35 * j, lt / k * 0.5) / lt); impulsion(a, J, P); if (b) impulsion(*b, J * -1, P);
  if (-vn > 1.2) { const Axes A = axesDe(a); choc(a, A.versLocal(P - a.p) + V3{0, ca.hcg, 0}, A.versLocal(n), j / ca.masse); if (b) { const Axes B = axesDe(*b); choc(*b, B.versLocal(P - b->p) + V3{0, cfg(*b).hcg, 0}, B.versLocal(n * -1), j / cfg(*b).masse); } }
}
// rectangles orientés, vus de dessus : axe de moindre recouvrement ; faux : ils ne se touchent pas
bool recouvre(const Rect& a, const Rect& b, double& nx, double& nz, double& prof, double& px, double& pz) {
  const double dx = a.x - b.x, dz = a.z - b.z, ax[4][2] = {{a.c, -a.s}, {a.s, a.c}, {b.c, -b.s}, {b.s, b.c}}; prof = 1e30; for (auto& e : ax) { const double ra = a.hx * std::fabs(a.c * e[0] - a.s * e[1]) + a.hz * std::fabs(a.s * e[0] + a.c * e[1]), rb = b.hx * std::fabs(b.c * e[0] - b.s * e[1]) + b.hz * std::fabs(b.s * e[0] + b.c * e[1]), d = dx * e[0] + dz * e[1], r = ra + rb - std::fabs(d); if (r <= 0) return false; if (r < prof) { prof = r; const double s = d < 0 ? -1 : 1; nx = e[0] * s; nz = e[1] * s; } }
  double sx = 0, sz = 0, sp = 0; const auto coins = [&](const Rect& q, const Rect& o) { for (int i = 0; i < 4; ++i) { const double lx = (i & 1 ? 1 : -1) * q.hx, lz = (i & 2 ? 1 : -1) * q.hz, x = q.x + lx * q.c + lz * q.s, z = q.z - lx * q.s + lz * q.c, ex = (x - o.x) * o.c - (z - o.z) * o.s, ez = (x - o.x) * o.s + (z - o.z) * o.c; if (std::fabs(ex) <= o.hx + 0.05 && std::fabs(ez) <= o.hz + 0.05) { const double p = 0.02 + std::min(o.hx + 0.05 - std::fabs(ex), o.hz + 0.05 - std::fabs(ez)); sx += x * p; sz += z * p; sp += p; } } }; coins(a, b); coins(b, a);
  if (sp > 0) { px = sx / sp; pz = sz / sp; } else { px = a.x - nx * a.hx; pz = a.z - nz * a.hz; } return true;
}
Rect Parc::rectDe(const Vehicule& v) const { const VehiculeCfg& c = cfg(v); const Axes A = axesDe(v); const double l = std::max(1e-6, dhypot(A.a.x, A.a.z)), s = A.a.x / l, co = A.a.z / l; const bool g = v.deforme && v.gabarit[1] > v.gabarit[0]; const double x0 = g ? v.gabarit[0] : -c.l * 0.5, x1 = g ? v.gabarit[1] : c.l * 0.5, z0 = g ? v.gabarit[2] : c.zArriere, z1 = g ? v.gabarit[3] : c.zAvant, m = (z0 + z1) * 0.5, n = (x0 + x1) * 0.5; return {v.p.x + s * m + co * n, v.p.z + co * m - s * n, (c.genre == Genre::Avion ? 1.2 : (x1 - x0) * 0.5) + std::fabs(A.g.y) * c.h * 0.3, (z1 - z0) * 0.5, co, s}; }
void Parc::heurts(Vehicule& v) {   // bâtiments et murs
  const VehiculeCfg& c = cfg(v); if (v.loin || v.choc.actif || pt(v.v, v.v) < 1e-4) return; const double bas = v.p.y - c.hcg + c.garde, haut = bas + c.h * 0.8, R = c.L * 0.5 + 1; const Rect r = rectDe(v);
  for (int i : v.voisines) { const Boite& b = m_.boites[size_t(i)]; if (!b.active) continue; const double q = R + b.hx + b.hz; if (std::fabs(b.cx - r.x) > q || std::fabs(b.cz - r.z) > q || b.cy - b.hy > haut || b.cy + b.hy < bas + 0.25) continue;
    double nx, nz, p, px, pz; const Rect o{b.cx, b.cz, b.hx, b.hz, dcos(b.lacet), dsin(b.lacet)}; if (!recouvre(r, o, nx, nz, p, px, pz)) continue; const double avant = std::sqrt(pt(v.v, v.v)); resoudre(v, nullptr, {nx, 0, nz}, p, {px, borne(v.p.y, bas + 0.2, haut), pz});
    const int s = m_.structureDe(int(i)); if (s >= 0 && avant > 6 && c.masse > 3500) m_.degatsStructure(s, float(c.masse * avant * 0.004), v.faction, px, pz); }
}
void Parc::heurtsEntre() {
  for (size_t i = 0; i < V.size(); ++i) for (size_t j = i + 1; j < V.size(); ++j) { Vehicule &a = V[i], &b = V[j]; if ((a.dormant && b.dormant) || (a.loin && b.loin) || a.attele == int(j) || b.attele == int(i) || (a.choc.actif && b.choc.actif)) continue; const VehiculeCfg &ca = cfg(a), &cb = cfg(b); const double R = (ca.L + cb.L) * 0.55 + 1; if (std::fabs(a.p.x - b.p.x) > R || std::fabs(a.p.z - b.p.z) > R || std::fabs(a.p.y - b.p.y) > (ca.h + cb.h) * 0.5) continue;
    double nx, nz, p, px, pz; if (recouvre(rectDe(a), rectDe(b), nx, nz, p, px, pz)) resoudre(a, &b, {nx, 0, nz}, std::min(p, 0.35), {px, (a.p.y + b.p.y) * 0.5, pz}); }
}
void Parc::repousser(double& x, double& z, double y, double rayon) const {   // un piéton ne traverse pas une carrosserie
  for (const Vehicule& v : V) { const VehiculeCfg& c = cfg(v); const double R = c.L * 0.5 + c.l + 1; if (std::fabs(v.p.x - x) > R || std::fabs(v.p.z - z) > R) continue; const double b = v.p.y - c.hcg; if (y > b + c.h || y + 1.8 < b + (c.genre == Genre::Avion || c.genre == Genre::Helico ? 1.4 : 0)) continue; const Rect r = rectDe(v); double lx = (x - r.x) * r.c - (z - r.z) * r.s, lz = (x - r.x) * r.s + (z - r.z) * r.c; const double hx = r.hx + rayon, hz = r.hz + rayon; if (std::fabs(lx) >= hx || std::fabs(lz) >= hz) continue;
    if (hx - std::fabs(lx) < hz - std::fabs(lz)) lx = lx < 0 ? -hx : hx; else lz = lz < 0 ? -hz : hz; x = r.x + lx * r.c + lz * r.s; z = r.z - lx * r.s + lz * r.c; }
}
void Parc::pietons(Vehicule& v) {   // renversés : dégâts selon la vitesse ; à 50 km/h, presque toujours mortel
  const double vit = dhypot(v.v.x, v.v.z); if (vit < 2.2 || cfg(v).genre == Genre::Avion) return; const VehiculeCfg& c = cfg(v); const Rect r = rectDe(v); const auto touche = [&](const Unite& u) { if (u.etat == EtatUnite::Mort || u.vehicule >= 0 || std::fabs(u.x - r.x) > c.L + 1 || std::fabs(u.z - r.z) > c.L + 1 || u.y > v.p.y - c.hcg + c.h || u.y + 1.7 < v.p.y - c.hcg + c.garde * 0.5) return false; const double lx = (u.x - r.x) * r.c - (u.z - r.z) * r.s, lz = (u.x - r.x) * r.s + (u.z - r.z) * r.c; return std::fabs(lx) < r.hx + 0.25 && std::fabs(lz) < r.hz + 0.3; };
  const float d = float((vit - 2) * (vit - 2) * (c.genre == Genre::DeuxRoues ? 0.45 : 0.9)); int conducteur = v.occupants.empty() ? -1 : v.occupants[0];
  for (Unite& u : m_.unites) if (touche(u) && u.cac.t >= 0 && u.renverse <= 0) { const float avant = u.pv; u.pv -= d; u.renverse = 1.2f; u.vx = float(v.v.x * 0.8); u.vz = float(v.v.z * 0.8); u.suppression = 1; ++renverses; evenement(v, "renverse", vit, u.id); if (u.pv <= 0) { u.etat = EtatUnite::Mort; m_.emettre("{\"type\":\"mort\",\"unite\":" + std::to_string(u.id) + ",\"par\":" + std::to_string(conducteur) + "}"); if (u.humain) m_.ralentir("joueur abattu"); } if (m_.ia) m_.ia->blesse(u, avant, conducteur); v.v = v.v * (1 - std::min(0.25, 60 / c.masse)); choc(v, {0, c.h * 0.4, c.zAvant}, {0, 0, -1}, vit * 0.12); }
  for (size_t i = 0; i < m_.civils.size(); ++i) { Unite& u = m_.civils[i]; if (touche(u) && u.renverse <= 0) { u.renverse = 1.2f; ++renverses; evenement(v, "renverse", vit, -1); m_.blesserCivil(int(i), d, conducteur, conducteur >= 0 ? v.faction : -1); v.v = v.v * (1 - std::min(0.25, 60 / c.masse)); } }
}
}  // namespace g1

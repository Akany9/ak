// Physique des véhicules : corps rigide à six degrés de liberté, 10 sous-pas de 5 ms par tick, déterministe (+ − × ÷ √ et maths.hpp). Structure des voitures de Crysis
// (moteur, embrayage, boîte à seuils, suspension à rayon, frottement latéral, direction qui se raidit avec la vitesse) ; roulis souple à la GTA 4 ; chiffres de chaque engin : sa fiche.
#include <algorithm>
#include <cmath>
#include "g1/ia_escouade.hpp"
#include "g1/maths.hpp"
#include "g1/monde.hpp"
#include "g1/vehicules.hpp"

namespace g1 {
constexpr double G = 9.81, PI = 3.141592653589793, PI2 = 6.283185307179586;
static double borne(double x, double a, double b) { return x < a ? a : x > b ? b : x; }
static double ang(double a) { while (a > PI) a -= 2 * PI; while (a < -PI) a += 2 * PI; return a; }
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
V3 inertie(const VehiculeCfg& c) { const double m = c.masse / 12, h = std::max(0.6, c.h * 0.8), l = c.genre == Genre::Avion ? std::min(c.l, 14.0) * 0.6 : std::max(0.5, c.l); return {m * (c.L * c.L * 0.8 + h * h), m * (c.L * c.L * 0.8 + l * l), m * (l * l + h * h)}; }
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
  else if (!arriere) { const double haut = c.trMax * (0.62 + 0.33 * accel), bas = c.trMax * (0.30 + 0.16 * accel); const int n = int(c.rapports.size()); if (tRoue > haut && v.rapport < n && std::fabs(pt(v.v, axesDe(v).a)) > 0.7 * std::fabs(av)) { ++v.rapport; v.bascule = c.masse > 3500 ? 0.55f : 0.3f; } else if (tRoue < bas && v.rapport > 1) { const double d = c.rapports[size_t(v.rapport - 2)] / rap; if (tRoue * d < c.trMax * 0.88) { --v.rapport; v.bascule = 0.2f; } } }
  const double sante = v.moteur > 1 ? v.moteur : v.moteur > 0.5 ? 1 : 0.35 + 1.3 * v.moteur, patine = std::max(tRoue, ralenti + accel * (c.trMax * 0.48 - ralenti) * std::max(0.0, 1 - tRoue / (c.trMax * 0.45)));   // embrayage : au démarrage le moteur monte sans attendre les roues
  const double cible = velo ? tRoue : v.bascule > 0 ? ralenti + (patine - ralenti) * 0.7 : patine; v.tr = float(v.tr + (cible - v.tr) * std::min(1.0, h * 9)); if (v.moteur < 0.35 && (int(m_.temps * 7) + v.id) % 9 == 0) v.tr *= 0.985f;   // ratés
  if (v.bascule <= 0 && accel > 0) force = couple(c, v.tr / c.trMax) * rap * 0.86 * accel * sante / c.rayon * (arriere ? -1 : 1);
  if (c.genre == Genre::DeuxRoues) force = borne(force, -0.3 * c.masse * G, 0.62 * c.masse * G); if (tRoue > c.trMax * 1.02) force = 0; if (accel < 0.02 && std::fabs(av) > 0.3 && !velo) frein += 0.10 * couple(c, 0.55) * rap * std::min(1.0, tRoue / c.trMax) / c.rayon + 0.02 * c.masse;   // frein moteur
  v.puissance = float(borne(std::fabs(force * av) / (c.kw * 1000 + 1) + 0.12 * accel + 0.04, 0, 1));
  const double litres = velo ? 0 : (std::fabs(force * av) / 0.86 + 0.045 * c.kw * 1000 * v.tr / c.trMax) / (c.diesel ? 0.36 * 35.8e6 : c.carburant == "kerosene" ? 0.25 * 34.7e6 : 0.27 * 32.2e6) * h; v.essence = float(std::max(0.0, double(v.essence) - litres)); if (!velo && v.essence <= 0) { v.marche = false; v.cale = true; evenement(v, "panne"); }
}
void Parc::flotter(Vehicule& v, double h, V3& F, V3& T) {   // six flotteurs ; hélice à l'arrière, qui pousse où regarde le gouvernail
  const VehiculeCfg& c = cfg(v); const Axes A = axesDe(v); const double eau = m_.D.scenario.niveauEau, tirant = borne(c.masse / (1000 * c.L * c.l * 0.55), 0.08, 4), k = c.masse * G / 6 / tirant; int mouille = 0;
  for (int i = 0; i < 6; ++i) { const V3 r = A.versMonde({(i & 1 ? 0.4 : -0.4) * c.l, -c.hcg, (i / 2 - 1) * 0.4 * c.L}), P = v.p + r; const double prof = eau - P.y; const V3 vp = v.v + vx(v.w, r);
    if (prof > 0) { ++mouille; const double N = std::max(0.0, k * std::min(prof, tirant * 2.2) * (v.epave ? 0.45 : 1) - 0.9 * std::sqrt(k * c.masse / 6) * vp.y); F.y += N; T += vx(r, {0, N, 0}); }
  }
  const double va = pt(v.v, A.a), vl = pt(v.v, A.g), m = mouille / 6.0; F += A.a * (-signe(va) * va * va * c.kw * 1000 * 0.55 / (c.vmax * c.vmax * c.vmax) * m - va * c.masse * 0.01 * m) + A.g * (-vl * c.masse * 0.9 * m); T += v.w * (-c.masse * c.L * c.L * 0.10 * m);
  if (v.marche && m > 0.2) { const double pousse = v.gaz * std::min(c.kw * 1000 * 0.55 / std::max(1.5, std::fabs(va)), c.masse * 2.2) * (v.gaz < 0 ? 0.4 : 1); const double a = v.braquage * 0.55; const V3 f = (A.a * dcos(a) + A.g * dsin(a)) * pousse; F += f; T.y += pt(vx(A.versMonde({0, 0, c.zArriere}), f), {0, 1, 0}) * 0.5; T.y += -v.braquage * va * c.masse * c.L * 0.05;
    v.puissance = float(std::fabs(v.gaz)); v.tr = float(v.tr + (c.trMax * (0.25 + 0.7 * std::fabs(v.gaz)) - v.tr) * h * 3); v.essence = float(std::max(0.0, double(v.essence) - std::fabs(v.gaz) * c.kw * 1000 / (0.27 * 32.2e6) * h)); } else v.puissance = 0;
}
// Aéronefs : vraies forces, pilote automatique dessus. Portance et traînée tirées de la surface alaire, de l'allongement et des coefficients de la fiche ; décrochage au-delà de l'incidence maximale ; poussée, charge et carburant comptés.
// Le joueur montre une direction : l'automate incline, tire et corrige le dérapage, sans jamais pouvoir dépasser ce que l'aile, la structure et la vitesse permettent. F est ramenée à la masse à vide du corps Jolt.
void Parc::vol(Vehicule& v, double h, V3& F, V3& T) {
  const VehiculeCfg& c = cfg(v); const Axes A = axesDe(v); const V3 I = inertie(c); const bool heli = c.genre == Genre::Helico, vole = v.marche && !v.epave && v.moteur > 0.05f; const double gz = std::max(0.f, v.gaz);
  v.tr = float(v.tr + ((vole ? 1.0 : 0.0) * c.trMax * (heli ? 1.0 : 0.3 + 0.7 * gz) - v.tr) * std::min(1.0, h * (heli ? 0.35 : 0.6))); const double regime = c.trMax > 0 ? v.tr / c.trMax : vole ? 1 : 0, alt = v.p.y - c.hcg - m_.hauteur(v.p.x, v.p.z), rho = 1.17 * dexp(-std::max(0.0, v.p.y) / 9500), mt = v.masseVol = masseTotale(v), va = std::sqrt(pt(v.v, v.v)), aCorps = c.masse / mt;
  if (heli) {
    if (!vole || regime < 0.3) { v.puissance = 0; F += v.v * (-c.masse * 0.03); T += v.w * (-I.y * 0.4); if (alt > 2 && c.rotorD > 0) { F += A.h * (c.masse * borne(-v.v.y * 0.55, 0, 9.0)); T += v.w * (-I.y * 1.2); } return; }   // moteur coupé en vol : autorotation, la descente fait tourner le rotor
    if (regime < 0.85) { v.puissance = float(regime * 0.4); return; } const double cap = v.viseAz, Pd = c.kw * 1000 * 0.85 * (rho / 1.17) * std::min(1.0, 0.25 + 0.85 * v.moteur), W = mt * G; const V3 ca{dsin(cap), 0, dcos(cap)}, cg{dcos(cap), 0, -dsin(cap)}; const V3 veut = ca * (v.gaz * c.vmax * (v.gaz < 0 ? 0.3 : 0.92)) + cg * (-v.volant * c.vmax * 0.3); V3 acc = (veut - V3{v.v.x, 0, v.v.z}) * 0.55; const double l = std::sqrt(pt(acc, acc)); if (l > 4.5) acc = acc * (4.5 / l);
    const double az = borne((v.monte * 9 - v.v.y) * 1.2, -6, 6); const V3 haut = unit({acc.x, G + az, acc.z}); double pous = mt * (G + az) / std::max(0.6, A.h.y);
    if (c.rotorD > 0) {   // puissance : induite (Froude, allégée par la vitesse d'avancement et par l'effet de sol), de profil, de traînée ; ce qui manque s'enlève à la portance
      const double R = c.rotorD * 0.5, S = PI * R * R, Vf = dhypot(v.v.x, v.v.z), vh2 = pous / (2 * rho * S); double vi = std::sqrt(vh2); for (int k = 0; k < 5; ++k) vi = 0.5 * vi + 0.5 * vh2 / std::sqrt(Vf * Vf + vi * vi + 0.01); const double zr = alt + c.h * 0.9; if (zr < 2 * R) vi *= 1 - 0.0625 * (R / zr) * (R / zr) * 4 * 0.5; const double f = Pd * 0.5 / (0.5 * 1.17 * c.vmax * c.vmax * c.vmax), P0 = Pd * 0.13 * (1 + 2.5 * (Vf / 90) * (Vf / 90)), Pp = 0.5 * rho * f * Vf * Vf * Vf, Pi = pous * (vi * 1.15 + std::max(0.0, v.v.y)), P = Pi + P0 + Pp;
      if (P > Pd) pous *= dexp(2.0 / 3 * dlog(std::max(0.15, (Pd - P0 - Pp) / Pi))); v.puissance = float(borne(P / Pd, 0, 1)); F += v.v * (-0.5 * rho * f * Vf * aCorps); } else v.puissance = float(borne(0.45 + 0.08 * l, 0, 1));
    v.charge_g = float(pous / W); F += A.h * (borne(pous, 0, mt * 24) * aCorps); v.essence = float(std::max(0.0, double(v.essence) - v.puissance * c.kw * 0.32 / 3600 / 0.8 * h)); if (v.essence <= 0) { v.marche = false; evenement(v, "panne"); } if (v.moteur < 0.2f) T.y += I.y * 1.6;   // rotor de queue touché : il part en vrille
    const V3 e = vx(A.h, haut) * 3.0 + vx(A.a, unit(ca - haut * pt(ca, haut))) * 2.2, q = A.versLocal(e), wl = A.versLocal(v.w); T += A.versMonde({I.x * (q.x * 2.2 - wl.x * 3.2), I.y * (q.y * 2.2 - wl.y * 3.2), I.z * (q.z * 2.2 - wl.z * 3.2)}); return;
  }
  const Voilure& w = c.vol; if (w.S <= 0) return; const V3 vl = A.versLocal(v.v), vn = va > 0.5 ? v.v * (1 / va) : A.a; const double q = 0.5 * rho * va * va, qS = q * w.S, AR = w.env * w.env / w.S, K = 1 / (PI * 0.78 * AR), Cla = 2 * PI * AR / (2 + std::sqrt(4 + AR * AR)), alpha = va > 3 ? datan2(-vl.y, std::max(1.0, vl.z)) : 0, beta = va > 3 ? datan2(vl.x, std::max(1.0, vl.z)) : 0, M = va / 343, volets = borne((1.55 - va / w.vDec) * 2.5, 0, 1), clMax = w.clMax * (1 + 0.3 * volets), clV = 0.28 * volets, aMax = (clMax - clV) / Cla;
  double cl = Cla * alpha + clV, cdDec = 0; const double trop = std::fabs(alpha) - aMax; if (trop > 0) { cl = (alpha > 0 ? 1 : -1) * clMax * (1 - 0.45 * std::min(1.0, trop / 0.18)); cdDec = std::min(1.1, trop * 2.4); }   // au-delà de l'incidence maximale la portance s'effondre et la traînée monte
  double CdA = 0; for (size_t i = 0; i < v.emports.size(); ++i) { const Emport& e = c.emports[i]; CdA += (e.lanceur >= Lanceur::UB16 ? 0.055 : 0.012) + v.emports[i] * (e.lanceur == Lanceur::Pylone ? 0.045 : e.lanceur >= Lanceur::UB16 ? 0 : 0.018); } const double onde = borne((M - 0.86) / 0.22, 0, 1), cd = w.cd0 + K * cl * cl + cdDec + 0.030 * onde * onde * (3 - 2 * onde) + CdA / w.S * (1 + onde) + (v.freinMain ? 0.05 : 0) + 0.035 * volets;
  const bool helices = c.kw > 0; double pous = !vole ? 0 : helices ? std::min(w.sec, c.kw * 1000 * 0.78 / std::max(20.0, va)) * gz : gz < 0.85 ? w.sec * (0.04 + 0.96 * gz / 0.85) : w.sec + (w.pc - w.sec) * (gz - 0.85) / 0.15; pous *= borne(regime * 1.05, 0, 1) * (0.35 + 0.65 * v.moteur) * dexp(0.75 * dlog(rho / 1.17)) * (helices ? 1 : 1 - 0.12 * std::min(1.0, M) + (gz > 0.85 ? 0.25 * M * M : 0)); v.puissance = float(gz);
  if (vole) v.essence = float(std::max(0.0, double(v.essence) - (helices ? c.kw * gz * 0.3 / 3600 / 0.8 : pous / G * (gz > 0.85 ? 1.9 : 0.95) / 3600 / 0.8) * h)); if (vole && v.essence <= 0) { v.marche = false; evenement(v, "panne"); }
  V3 port = A.h - vn * pt(A.h, vn); port = unit(port); const double L = qS * cl; F += (A.a * pous + port * L - vn * (qS * cd) - A.g * (qS * 0.9 * borne(beta, -0.4, 0.4))) * aCorps; v.charge_g = float(L / (mt * G)); v.incidence = float(alpha); v.tremblote = float(borne((std::fabs(alpha) - aMax * 0.82) / (aMax * 0.2), 0, 1) * std::min(1.0, va / 60));
  const V3 wl = A.versLocal(v.w); const bool auSol = alt < 0.6; const double vRot = w.vDec * std::sqrt(mt / (0.85 * std::max(mt * 0.5, w.masseMax))) * 0.93, tenue = borne(q / (0.5 * 1.17 * w.vDec * w.vDec * 0.45), 0, 1); V3 veut;   // tenue : à basse vitesse les gouvernes ne mordent plus
  if (auSol) { if (va > 2) T.y += -v.volant * I.y * std::min(1.0, va / 12) * 0.8 - v.w.y * I.y * 1.5 + (va > 25 && std::fabs(v.volant) < 0.1f ? I.y * 0.6 * borne(vx(A.a, V3{dsin(v.viseAz), 0, dcos(v.viseAz)}).y, -0.15, 0.15) : 0); if (va < vRot * 0.55) return; const double assiette = va > vRot && gz > 0.4 ? 0.19 : 0; T += A.versMonde({I.x * tenue * (-(assiette - datan2(A.a.y, dhypot(A.a.x, A.a.z))) * 22.0 - wl.x * 7.0) * (va > vRot ? 1 : 0.4), 0, I.z * tenue * (-datan2(A.g.y, A.h.y) * 3 - wl.z * 3)}); return; }   // roulage aux roues ; à la vitesse de rotation, le nez se lève
  const double site = borne(v.viseSite, -1.35, 1.35); const double route = datan2(vn.x, vn.z), cap = std::fabs(vn.y) > 0.9 ? v.viseAz : route + borne(ang(v.viseAz - route), -1.2, 1.2); const V3 but{dsin(cap) * dcos(site), dsin(site), dcos(cap) * dcos(site)};   // demi-tour : par un virage à plat, jamais en passant sur le dos
  const double face = pt(but, vn); V3 err = but - vn * face; const double le = std::sqrt(pt(err, err)); if (face < 0 && le > 1e-6) err = err * (1 / le); V3 acc = err * (va * 1.3) + V3{0, G, 0} - vn * (vn.y * G);   // accélération normale voulue, pesanteur comprise
  const double nAile = qS * clMax * 0.93 / (mt * G), nMax = std::min(w.gMax * std::min(1.0, 0.75 * w.masseMax / mt + 0.25), nAile); if (std::fabs(vn.y) < 0.9) { const V3 cote = unit(vx(V3{0, 1, 0}, vn)); const double lat = pt(acc, cote); const V3 vert = acc - cote * lat; const double lv = std::sqrt(pt(vert, vert)), reste = std::sqrt(std::max(0.05, nMax * nMax * G * G * 0.9 - std::min(lv * lv, nMax * nMax * G * G * 0.85))); acc = vert + cote * borne(lat, -reste, reste); }   // on garde d'abord de quoi tenir l'altitude, le reste va au virage
  const double n = borne(pt(acc, A.h) / G, -1.5, nMax), aVeut = borne((n * mt * G / std::max(1.0, qS) - clV) / Cla, -aMax * 0.5, aMax * 0.95); const V3 hl = A.versLocal(acc); const double phi = datan2(hl.x, hl.y), pMax = w.tonneau * std::min(1.0, 0.15 + tenue) / (1 + 0.6 * (mt / c.masse - 1));
  veut.z = std::fabs(v.volant) > 0.3f ? v.volant * pMax : -borne(phi * 2.6, -pMax, pMax); veut.x = -((L / mt - G * A.h.y) / std::max(30.0, va) + 3.2 * (aVeut - alpha)); veut.y = 2.5 * beta - G * A.g.y / std::max(30.0, va); if (trop > 0) veut.x += 0.5 * tenue; if (!vole) veut = veut * 0.8;
  const double g1 = 5.5 * tenue; T += A.versMonde({I.x * ((veut.x - wl.x) * g1), I.y * ((veut.y - wl.y) * g1), I.z * ((veut.z - wl.z) * g1)}); if (tenue < 0.6) T += vx(A.a, vn) * (I.x * 0.6 * std::min(1.0, va / 25)) + V3{0, 0, 0} + v.w * (-I.y * 0.3);   // trop lent : la girouette remet le nez dans le vent, il pique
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
void Parc::pas(Vehicule& v, double h) {   // un pas de 1/60 s : ce que le conducteur, le moteur, l'air, l'eau et la charge demandent ; Jolt fait le reste (parc_jolt.cpp)
  instruments(v, h);
  const VehiculeCfg& c = cfg(v); const Axes A = axesDe(v); V3 F, T; const bool deux = c.genre == Genre::DeuxRoues, chen = c.genre == Genre::Chenilles; const double av = pt(v.v, A.a), rapide = std::fabs(av);
  // direction : 33° à l'arrêt, 4° de moins par 10 km/h, jamais sous 6° ; les roues ne tournent pas instantanément
  const double maxi = deux ? std::min(0.62, datan2((c.essieux[0] - c.essieux.back()) * 6.5, std::max(1.0, av * av))) : borne((c.L > 5.8 ? 0.68 : 0.58) - rapide * 0.02, 0.09, 0.68), but = v.volant * (chen || c.genre == Genre::Bateau ? 1 : maxi); 
  if (deux || chen || c.genre == Genre::Bateau) v.braquage = float(v.braquage + borne(but - v.braquage, -2.0 * h, 2.0 * h));
  else {   // deux mains tournent un volant à trois tours par seconde au plus ; lâché, la chasse le ramène d'autant plus vite que l'on roule
    const double main = 19 / c.demult, rappel = main * borne(0.25 + rapide * 0.09, 0.25, 1), tx = std::fabs(but) < std::fabs(v.braquage) || but * v.braquage < 0 ? std::max(rappel, std::fabs(v.volant) > 0.05 ? main : 0.0) : main; v.braquage = float(v.braquage + borne(but - v.braquage, -tx * h, tx * h)); }
  { double creve = 0, saute = 0; for (size_t i = 0; i < 2 && i < v.roues.size(); ++i) { creve += v.roues[i].crevee ? 1 : 0; saute += v.roues[i].glisse; } const double phase = v.roues.empty() ? 0 : v.roues[0].angle, force = borne(rapide / 15, 0, 1) * (0.09 * creve + 0.035 * saute); v.tremble = float(force * dsin(phase) + force * 0.4 * dsin(phase * 2.7)); v.angleVolant = float(v.braquage * c.demult + (deux ? 0 : v.tremble)); }

  const Mat ma = sol(v.p.x, v.p.z); double force = 0, frein = 0; if (c.genre == Genre::Bateau) flotter(v, h, F, T);
  else {
    const bool aile = c.genre == Genre::Avion || c.genre == Genre::Helico; if (aile) vol(v, h, F, T); if (c.kw > 0 && !aile) moteur(v, h, roueMoyenne(v), force, frein); else frein = !aile && (v.freinMain || (!v.marche && v.attele < 0 && c.genre == Genre::DeuxRoues)) ? c.masse * G * 0.5 : 0;
    if (v.chargeM > 0) {   // chargé : il accélère et freine moins, s'affaisse là où la charge est posée, et une charge haute le fait pencher en virage
      const double q = c.masse / (c.masse + v.chargeM); force *= q; frein *= q; const double m = c.masse * std::min(0.45, 0.4 * v.chargeM / c.masse); F.y -= m * G; const V3 r = A.versMonde(v.chargeC - V3{0, c.hcg, 0}); T += vx(r, V3{0, -m * G, 0}); if (rapide > 3 && !deux) { const V3 a = vx(v.w, v.v); T += vx(A.h * std::max(0.0, v.chargeC.y - c.hcg), a * (-m)); } }
    if (!aile) F += v.v * (-c.kAir * std::sqrt(pt(v.v, v.v))); if (ma.eau && c.genre != Genre::Helico) { const double prof = m_.D.scenario.niveauEau - (v.p.y - c.hcg); if (prof > 0) { F += v.v * (-c.masse * std::min(2.0, prof)); F.y += c.masse * G * std::min(0.9, prof * 0.35); } }
  }
  regler3D(v, force * c.rayon, frein, ma.roul + (chen ? 0.03 : 0), ma.mu * c.frottement / 0.92); commander3D(v, h, F, T);
}
void Parc::impulsion(Vehicule& v, const V3& j, const V3& P) { const VehiculeCfg& c = cfg(v); const Axes A = axesDe(v); const V3 r = A.versMonde({0, 0, c.zcg}), I = inertie(c), t = A.versLocal(vx(P - v.p - r, j)); const V3 g = v.v + vx(v.w, r) + j * (1 / c.masse); v.w += A.versMonde({t.x / I.x, t.y / I.y, t.z / I.z}); v.v = g - vx(v.w, r); v.dormant = false; v.calme = 0; }
// rectangles orientés, vus de dessus : axe de moindre recouvrement ; faux : ils ne se touchent pas
bool recouvre(const Rect& a, const Rect& b, double& nx, double& nz, double& prof, double& px, double& pz) {
  const double dx = a.x - b.x, dz = a.z - b.z, ax[4][2] = {{a.c, -a.s}, {a.s, a.c}, {b.c, -b.s}, {b.s, b.c}}; prof = 1e30; for (auto& e : ax) { const double ra = a.hx * std::fabs(a.c * e[0] - a.s * e[1]) + a.hz * std::fabs(a.s * e[0] + a.c * e[1]), rb = b.hx * std::fabs(b.c * e[0] - b.s * e[1]) + b.hz * std::fabs(b.s * e[0] + b.c * e[1]), d = dx * e[0] + dz * e[1], r = ra + rb - std::fabs(d); if (r <= 0) return false; if (r < prof) { prof = r; const double s = d < 0 ? -1 : 1; nx = e[0] * s; nz = e[1] * s; } }
  double sx = 0, sz = 0, sp = 0; const auto coins = [&](const Rect& q, const Rect& o) { for (int i = 0; i < 4; ++i) { const double lx = (i & 1 ? 1 : -1) * q.hx, lz = (i & 2 ? 1 : -1) * q.hz, x = q.x + lx * q.c + lz * q.s, z = q.z - lx * q.s + lz * q.c, ex = (x - o.x) * o.c - (z - o.z) * o.s, ez = (x - o.x) * o.s + (z - o.z) * o.c; if (std::fabs(ex) <= o.hx + 0.05 && std::fabs(ez) <= o.hz + 0.05) { const double p = 0.02 + std::min(o.hx + 0.05 - std::fabs(ex), o.hz + 0.05 - std::fabs(ez)); sx += x * p; sz += z * p; sp += p; } } }; coins(a, b); coins(b, a);
  if (sp > 0) { px = sx / sp; pz = sz / sp; } else { px = a.x - nx * a.hx; pz = a.z - nz * a.hz; } return true;
}
Rect Parc::rectDe(const Vehicule& v) const { const VehiculeCfg& c = cfg(v); const Axes A = axesDe(v); const double l = std::max(1e-6, dhypot(A.a.x, A.a.z)), s = A.a.x / l, co = A.a.z / l; const bool g = v.deforme && v.gabarit[1] > v.gabarit[0]; const double x0 = g ? v.gabarit[0] : -c.l * 0.5, x1 = g ? v.gabarit[1] : c.l * 0.5, z0 = g ? v.gabarit[2] : c.zArriere, z1 = g ? v.gabarit[3] : c.zAvant, m = (z0 + z1) * 0.5, n = (x0 + x1) * 0.5; return {v.p.x + s * m + co * n, v.p.z + co * m - s * n, (c.genre == Genre::Avion ? 1.2 : (x1 - x0) * 0.5) + std::fabs(A.g.y) * c.h * 0.3, (z1 - z0) * 0.5, co, s}; }
void Parc::repousser(double& x, double& z, double y, double rayon) const {   // un piéton ne traverse pas une carrosserie
  for (const Vehicule& v : V) if (double dx = 0, dz = 0; heurte(v, x, z, y + 0.35, y + 1.45, rayon, &dx, &dz)) { x += dx; z += dz; }   // il enjambe 35 cm et passe la tête sous une aile
}
void Parc::pietons(Vehicule& v) {   // renversés : dégâts selon la vitesse ; à 50 km/h, presque toujours mortel
  const double vit = dhypot(v.v.x, v.v.z); if (vit < 2.2 || cfg(v).genre == Genre::Avion) return; const VehiculeCfg& c = cfg(v); const auto touche = [&](const Unite& u) { if (u.etat == EtatUnite::Mort || u.vehicule >= 0) return false; return heurte(v, u.x, u.z, u.y + 0.2, u.y + 1.7, 0.28); };
  const float d = float((vit - 2) * (vit - 2) * (c.genre == Genre::DeuxRoues ? 0.45 : 0.9)); int conducteur = v.occupants.empty() ? -1 : v.occupants[0];
  const auto lancer = [&](Unite& u) { m_.projeter(u, v.v.x * 0.8, std::min(3.5, 0.8 + vit * 0.18) * (c.h > 2.2 ? 0.6 : 1), v.v.z * 0.8); };   // un capot soulève, une face haute pousse
  for (Unite& u : m_.unites) if (touche(u) && u.cac.t >= 0 && u.renverse <= 0) { const float avant = u.pv; u.pv -= d; u.suppression = 1; ++renverses; evenement(v, "renverse", vit, u.id); if (u.pv <= 0) { u.etat = EtatUnite::Mort; m_.emettre("{\"type\":\"mort\",\"unite\":" + std::to_string(u.id) + ",\"par\":" + std::to_string(conducteur) + "}"); if (u.humain) m_.ralentir("joueur abattu"); } u.renverse = 1.2f; lancer(u); if (m_.ia) m_.ia->blesse(u, avant, conducteur); v.v = v.v * (1 - std::min(0.25, 60 / c.masse)); choc(v, {0, c.h * 0.4, c.zAvant}, {0, 0, -1}, vit * 0.12); }
  for (size_t i = 0; i < m_.civils.size(); ++i) { Unite& u = m_.civils[i]; if (touche(u) && u.renverse <= 0) { u.renverse = 1.2f; ++renverses; evenement(v, "renverse", vit, -1); m_.blesserCivil(int(i), d, conducteur, conducteur >= 0 ? v.faction : -1); lancer(u); v.v = v.v * (1 - std::min(0.25, 60 / c.masse)); } }
}
}  // namespace g1

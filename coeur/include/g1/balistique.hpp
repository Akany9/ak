// Balistique extérieure, perforation, souffle et éclats des munitions de bord. Tout est déterministe : seules les fonctions de maths.hpp servent.
#pragma once
#include <algorithm>
#include "g1/core.hpp"
#include "g1/maths.hpp"

namespace g1 {
// Trainée selon le nombre de Mach, rapportée à sa valeur en régime supersonique (Mach 1,2) : allure du projectile type G7 pour un obus, presque constante pour une bombe ou une roquette à ailettes en subsonique.
inline double formeTrainee(int courbe, double mach) {
  if (!courbe) return 1; static constexpr double M[8] = {0, 0.8, 0.95, 1.05, 1.2, 2, 3, 5}, OBUS[8] = {0.36, 0.38, 0.55, 0.98, 1, 0.78, 0.63, 0.45}, AILETTES[8] = {0.62, 0.64, 0.8, 1.05, 1, 0.8, 0.66, 0.5}, BOMBE[8] = {1, 1.02, 1.5, 2.6, 3, 2.6, 2.2, 2}; const double* C = courbe == 1 ? OBUS : courbe == 2 ? AILETTES : BOMBE;
  if (mach >= M[7]) return C[7]; int i = 0; while (mach > M[i + 1]) ++i; return C[i] + (C[i + 1] - C[i]) * (mach - M[i]) / (M[i + 1] - M[i]);
}
inline double traineeDe(const Arme& a, double v, double age) { return a.traineeK * formeTrainee(a.courbe, v / 340.0) * (a.freinT > 0 ? age < a.freinT ? 1 : a.freinX : 1); }
// Un pas de vol : trainée, pesanteur, propulseur (poussée constante dans l'axe de la vitesse, jusqu'à la vitesse publiée).
inline void avancerBalle(const Arme& a, double age, double h, double g, double& vx, double& vy, double& vz) {
  const double v = std::sqrt(vx * vx + vy * vy + vz * vz), k = traineeDe(a, v, age) * v; double p = 0; if (a.pousseeS > 0 && age < a.pousseeS && v > 1e-6) p = (a.vFin - a.v0) / a.pousseeS / v + k;   // le propulseur compense la trainée : la vitesse publiée est atteinte à l'extinction
  vx += (p - k) * vx * h; vy += (p - k) * vy * h - (a.pousseeS > 0 && age < a.pousseeS * 0.25 ? 0 : g) * h; vz += (p - k) * vz * h;   // guidée par son tube, puis en vol
}
// Perforation restante, mm d'acier laminé : loi de De Marre pour un projectile plein (épaisseur ∝ vitesse^1,43), constante pour une charge creuse, qui ne doit rien à la vitesse.
inline double perforation(const Arme& a, double pen, double v) { if (a.effet == Effet::Rien) return pen; const double r = a.effet == Effet::HEAT || a.effet == Effet::HESH || a.effet == Effet::HE || a.effet == Effet::Missile || a.effet == Effet::HEI ? 1 : std::min(1.15, v / std::max(1.f, a.v0)); return pen * (r == 1 ? 1 : dexp(1.43 * dlog(std::max(1e-3, r)))); }
// Surpression incidente au ras du sol, kPa, et impulsion, Pa·s : ajustements de Swisdak (1994) des courbes de Kingery et Bulmash pour une charge hémisphérique ; d en m, W en kg de TNT.
inline double surpression(double d, double W) {
  if (W <= 0) return 0; const double Z = std::max(0.2, d / dcbrt(W)), l = dlog(Z); if (Z > 198) return 0;
  return dexp(Z < 2.9 ? 7.2106 + l * (-2.1069 + l * (-0.3229 + l * (0.1117 + l * 0.0685))) : Z < 23.8 ? 7.5938 + l * (-3.0523 + l * (0.40977 + l * (0.0261 - l * 0.01267))) : 6.0536 - 1.4066 * l);
}
inline double impulsionSouffle(double d, double W) {
  if (W <= 0) return 0; const double c = dcbrt(W), Z = std::clamp(d / c, 0.2, 158.0), l = dlog(Z);
  return c * dexp(Z < 0.96 ? 5.522 + l * (1.117 + l * (0.6 + l * (-0.292 - l * 0.087))) : Z < 2.38 ? 5.465 + l * (-0.308 + l * (-1.464 + l * (1.362 - l * 0.432))) : 5.2749 + l * (-0.4677 + l * (-0.2499 + l * (0.0588 - l * 0.00554))));
}
// Éclats : nombre et répartition des masses selon Mott, vitesse initiale selon Gurney (TNT : 2 370 m/s), freinés par l'air. Rend le nombre moyen d'éclats d'au moins 79 J reçus par une surface de `aire` m² à la distance d.
inline double eclatsRecus(const Arme& a, double d, double aire) {
  if (a.eclatsN <= 0) return 0; d = std::max(0.5, d); double m = 1e-4; for (int k = 0; k < 6; ++k) { const double v = a.eclatsV * dexp(-d * 0.5 * 1.2 * 1.2 * 0.0045 / dcbrt(m)); m = std::clamp(2 * 79 / std::max(1.0, v * v), 1e-5, 1.0); }
  return 1.7 * a.eclatsN * dexp(-std::sqrt(m) / a.eclatsM) * aire / (4 * 3.14159265358979 * d * d);   // 1,7 : l'acier part surtout par les flancs de l'obus, pas également dans toutes les directions (DÉCLARÉ)
}
inline double energieEclat(const Arme& a, double d, double u) {   // J à l'arrivée, pour un éclat tiré au sort (u de 0 à 1) dans la loi de Mott, parmi ceux qui blessent encore
  double m = 1e-4; for (int k = 0; k < 6; ++k) { const double v = a.eclatsV * dexp(-d * 0.5 * 1.2 * 1.2 * 0.0045 / dcbrt(m)); m = std::clamp(2 * 79 / std::max(1.0, v * v), 1e-5, 1.0); }
  const double r = std::sqrt(m) - a.eclatsM * dlog(std::max(1e-6, u)), M = r * r, v = a.eclatsV * dexp(-d * 0.5 * 1.2 * 1.2 * 0.0045 / dcbrt(M)); return 0.5 * M * v * v;
}
}  // namespace g1

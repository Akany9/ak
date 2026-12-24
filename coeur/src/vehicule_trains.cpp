// Trains roulants, par modèle (data/vehicules_1987.json, « suspension ») : types DÉDUITS de l'architecture connue de ces véhicules, chiffres DÉCLARÉS. parc_jolt.cpp en fait les suspensions de Jolt.
#include <algorithm>
#include <cmath>
#include "g1/maths.hpp"
#include "g1/monde.hpp"
#include "g1/vehicules.hpp"

namespace g1 {
static constexpr double G = 9.81, PI2 = 6.28318530717958647693; static double borne(double x, double a, double b) { return x < a ? a : x > b ? b : x; }
static V3 unit(const V3& a) { const double l = std::sqrt(pt(a, a)); return l > 1e-12 ? a * (1 / l) : V3{0, 1, 0}; }
Train trainDe(Suspension t, const VehiculeCfg& c, bool avant) {
  Train r; r.type = t; const bool lourd = c.masse > 3500, haut = c.motrices == '4'; const double R = c.rayon;
  switch (t) {
    case Suspension::Lames: r = {t, lourd ? 1.55 : 1.6, 0.26, 0.16, lourd ? 0.10 : 0.08, R * 1.02, 0, avant ? 0.04 : 0.16, 0, 0}; break;   // les lames frottent entre elles : raides aux petites bosses
    case Suspension::Helicoidal: r = {t, 1.35, 0.32, 0.18, 0.01, R * 0.95, 0, avant ? 0.06 : 0.20, 0, 0}; break;
    case Suspension::McPherson: r = {t, 1.15, 0.34, 0.18, 0.015, 0.07, 0.35, 0.05, 0.45, 0}; break;
    case Suspension::Triangles: r = {t, 1.25, 0.34, 0.19, 0.01, 0.08, 0.65, 0.10, 0.45, 0}; break;
    case Suspension::SemiTires: r = {t, 1.25, 0.32, 0.18, 0.01, 0.11, 1.0, 0.18, 0.15, 0}; break;
    case Suspension::Oscillants: r = {t, 1.25, 0.30, 0.18, 0.01, R * 1.1, 1.5, 0.10, 0, 0}; break;   // roulis très haut perché : la caisse se soulève en virage
    default: r = {t, c.id.rfind("citroen_2cv", 0) == 0 ? 0.95 : 1.3, 0.30, 0.17, 0.02, 0, 0, 0.12, lourd ? 0 : 0.3, 0}; break; }
  if (lourd && t != Suspension::Lames) { r.hz = 1.5; r.barre = 0.2; } if (haut && t != Suspension::Lames) r.hz += 0.1; const bool rigide = t <= Suspension::Helicoidal; r.nonSuspendue = c.masse / double(std::max(1, c.nbRoues())) * (rigide ? 0.17 : 0.12); return r;
}
}  // namespace g1

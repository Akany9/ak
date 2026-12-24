// Trains roulants. Chaque roue pèse, monte et descend entre son pneu (un ressort) et la caisse (ressort, amortisseur, barre, butées) ; les bras de suspension reprennent une part des efforts selon leur géométrie.
// Le pneu glisse un peu pour tenir : son effort vient du glissement en long et de la dérive, ensemble, passe par un maximum puis retombe ; il croît moins vite que la charge et met une fraction de tour à s'établir.
// Types de suspension par modèle (data/vehicules_1987.json, « suspension ») : DÉDUITS de l'architecture connue de ces véhicules ; chiffres DÉCLARÉS.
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
static double pneu(double s) { return s < 1 ? s * (1.5 - 0.5 * s * s) : 0.80 + 0.20 / (1 + (s - 1) * (s - 1) * 0.5); }   // effort ÷ prise ; s = 1 : glissement du maximum ; bloqué, il reste 80 %

void Parc::rouler(Vehicule& v, double h, V3& F, V3& T) {
  const VehiculeCfg& c = cfg(v); const Axes A = axesDe(v); const int n = std::min<int>(24, int(v.roues.size())), ne = n / 2; if (ne < 1) return; const double av = pt(v.v, A.a), rapide = std::fabs(av); const Mat ma = sol(v.p.x, v.p.z); std::array<bool, 12> motrice{}; int nm = 0; double tourne = 0;
  for (int e = 0; e < ne; ++e) { motrice[size_t(e)] = c.motrices == '4' || c.motrices == 'T' || (c.motrices == 'V' ? e == 0 : ne > 2 ? e > 0 : e == ne - 1); if (c.genre == Genre::Remorque) motrice[size_t(e)] = false; if (motrice[size_t(e)]) for (int g = 0; g < 2; ++g) { ++nm; tourne += v.roues[size_t(e * 2 + g)].omega; } }
  double force = 0, frein = 0; const double vr = nm ? tourne / nm * c.rayon : av; if (c.kw > 0) moteur(v, h, std::fabs(vr) > rapide && vr * av > -0.5 ? vr : av, force, frein); else frein = v.freinMain || !v.marche ? c.masse * G * 0.5 : 0;   // le moteur suit les roues : elles patinent, il s'emballe
  double rap = 0; if (nm && !c.rapports.empty() && v.bascule <= 0) rap = v.rapport < 0 ? c.rapports[0] : c.rapports[size_t(std::clamp(v.rapport, 1, int(c.rapports.size())) - 1)];
  if (v.chargeM > 0) { const double q = c.masse / (c.masse + v.chargeM); force *= q; frein *= q; const double m = c.masse * std::min(0.45, 0.4 * v.chargeM / c.masse); F.y -= m * G; const V3 r = A.versMonde(v.chargeC - V3{0, c.hcg, 0}); T += vx(r, V3{0, -m * G, 0}); if (rapide > 3) { const V3 a = vx(v.w, v.v); T += vx(A.h * std::max(0.0, v.chargeC.y - c.hcg), a * (-m)); } }   // chargé : il s'affaisse là où la charge est posée, et une charge haute le fait pencher
  double sz = 0; for (double z : c.essieux) sz += z * z; const double W0 = c.masse * G / n, s0 = c.course * 0.45, wb = std::max(0.5, c.essieux[0] - c.essieux[size_t(ne - 1)]), demi = std::max(0.2, c.voie * 0.5); const double gros = ma.roul > 0.02 ? std::min(0.022, (ma.roul - 0.014) * 0.4) : 0;
  for (int i = 0; i < n; ++i) {
    auto& r = v.roues[size_t(i)]; r.glisse *= float(1 - 6 * h); r.sol = false; if (r.perdue) { r.charge = 0; r.cote = 0; continue; }
    const int e = i / 2; const auto& autre = v.roues[size_t(i ^ 1)]; const Train& t = c.trains[e == 0 ? 0 : 1]; const double x = c.xRoue(i) + r.dx, z = c.essieux[size_t(e)] + r.dz, cote = x > 0 ? 1 : -1, W = sz > 0.01 ? W0 * (1 + c.zcg * c.essieux[size_t(e)] * ne / sz) : W0, mu = t.nonSuspendue, k = W / G * (t.hz * PI2) * (t.hz * PI2), R = c.rayon * (r.crevee ? 0.82 : 1);
    // le pneu sur le sol
    const V3 moyeu = A.versMonde({x, c.rayon + r.comp - s0 - c.hcg, z}), P = v.p + moyeu; double sol_ = hauteurSol(P.x, P.z); if (gros > 0) { const double a = (P.x + m_.taille) * 2.3, b = (P.z + m_.taille) * 1.9; sol_ += gros * (dsin(a) * dcos(b * 0.7) * 0.6 + dsin(a * 0.31 + b * 2.7) * 0.4); } const V3 nr = normale(P.x, P.z); const double haut = std::max(0.3, pt(A.h, nr)), dist = (P.y - sol_) * nr.y, ecrase = R - dist;
    const double kt = std::min(W / 0.016, 0.5 * mu / (h * h)), ct = 2 * 0.06 * std::sqrt(kt * mu); const V3 vm = v.v + vx(v.w, moyeu); const double approche = -(pt(vm, nr) + r.vz * haut); double N = ecrase > -W / kt && A.h.y > 0.15 ? W + kt * ecrase + ct * approche : 0; N = borne(N, 0, W * 9); r.charge = float(N);
    // efforts du pneu
    double fx = 0, fy = 0; V3 f, s; const double cr = c.rayon; const bool main = v.freinMain && (e == ne - 1 || ne > 2 || !v.marche); double Iw = 0.6 * mu * cr * cr; if (motrice[size_t(e)] && rap > 0) Iw += 0.10 * std::min(1.0, c.kw / 60) * rap * rap / nm; const double Tm = motrice[size_t(e)] ? force * cr / nm : 0;   // différentiel libre : même couple partout, la roue en l'air s'emballe
    const double adh = ma.mu * c.frottement * (r.crevee ? 0.6 : 1) / 0.92 * borne(1 - 0.13 * (N / W - 1), 0.6, 1.12) * (1 - 0.6 * std::min(0.3, std::fabs(double(r.tilt)))), prise = adh * N;
    double st = e == 0 ? v.braquage : ne > 3 && e == 1 ? v.braquage * 0.7 : 0; if (st != 0) st *= 1 + borne(-cote * st * demi / wb, -0.25, 0.25) ; st += r.pince * (e == 0 ? 1.0 : 0.6) * -1; const V3 a0 = st != 0 ? A.a * dcos(st) - A.g * dsin(st) : A.a; f = unit(a0 - nr * pt(nr, a0)); s = vx(nr, f);
    const V3 rc = moyeu - nr * std::max(0.05, dist), vp = v.v + vx(v.w, rc); const double vlo = pt(vp, f), vla = pt(vp, s), mr = c.masse / n;
    double Tb = std::min(frein / n * borne(N / W0, 0, 2), prise * (e == 0 ? 0.97 : 0.82)) * cr + (main ? (1.3 * prise + W * 0.2) * cr : 0) + (ma.roul + (std::fabs(double(r.pince)) + std::fabs(double(r.dz))) * 0.25) * N * cr * (r.crevee ? 4 : 1);   // le pied dose : à la limite du blocage ; frein à main : l'arrière bloque
    if (N > 0) {
      const double ref = std::max(std::fabs(vlo), 2.0), Sy = -vla / ref / 0.150, cap = 0.45 * mr / h; const auto long_ = [&](double w) { const double g = w * cr - vlo, Sx = g / ref / 0.115, q = std::sqrt(Sx * Sx + Sy * Sy); return q < 1e-9 ? 0.0 : borne(prise * pneu(q) * Sx / q, -std::fabs(g) * cap, std::fabs(g) * cap); };
      const auto resout = [&](double couple) { double lo = std::min(double(r.omega), vlo / cr) - (std::fabs(couple) + prise * cr) * h / Iw - 0.1, hi = std::max(double(r.omega), vlo / cr) + (std::fabs(couple) + prise * cr) * h / Iw + 0.1; for (int q = 0; q < 18; ++q) { const double w = (lo + hi) * 0.5; ((w - r.omega) * Iw / h - couple + long_(w) * cr > 0 ? hi : lo) = w; } return (lo + hi) * 0.5; };
      const double sens = std::fabs(double(r.omega)) > 0.05 ? (r.omega > 0 ? 1 : -1) : vlo > 0 ? 1 : -1; double w = resout(Tm - sens * Tb); if (w * sens < 0 && std::fabs(Tm) <= Tb + 1e-6) w = 0; else if (w * sens < 0) w = resout(Tm + sens * Tb); r.omega = float(w); fx = long_(w);
      const double g = w * cr - vlo, Sx = g / ref / 0.115, q = std::sqrt(Sx * Sx + Sy * Sy); double but = q < 1e-9 ? 0 : prise * c.derive * pneu(q) * Sy / q; but += N * 0.5 * borne(-r.tilt, -0.15, 0.15) * (q < 1 ? 1 - q * 0.7 : 0.3); but = borne(but, -std::fabs(vla) * cap - N * 0.02, std::fabs(vla) * cap + N * 0.02); const double suit = std::min(1.0, (std::fabs(vlo) + 3) * h / 0.28); fy = r.cote + (but - r.cote) * suit; const double tot = std::sqrt(fx * fx + fy * fy); if (tot > prise * 1.02) { const double b = prise * 1.02 / tot; fx *= b; fy *= b; } r.cote = float(fy);
      r.glisse = std::max(r.glisse, float(borne((q - 1.1) * 0.45, 0, 1) * std::min(1.0, dhypot(g, vla) / 1.5))); r.sol = true;
    } else { r.cote = 0; double w = r.omega + Tm / Iw * h; const double b = Tb / Iw * h + std::fabs(w) * 0.3 * h; w = std::fabs(w) <= b ? 0 : w - (w > 0 ? b : -b); r.omega = float(w); } if (r.omega > 400 || r.omega < -400) r.omega = r.omega > 0 ? 400 : -400; r.angle = float(r.angle + r.omega * h); if (r.angle > 6283.f || r.angle < -6283.f) r.angle = 0;
    // la suspension : ressort, amortisseur (plus ferme en détente), frottement, barre, butées, bras
    const double m = W / G, crit = 2 * std::sqrt(k * m), d = r.comp - s0, vz = r.vz; double am = crit * (vz > 0 ? t.compression : t.detente) * vz; const double coude = crit * t.detente * 0.45; if (am > coude) am = coude + (am - coude) * 0.35; else if (am < -coude) am = -coude + (am + coude) * 0.55; double S = W + k * d + am + t.frotte * W * borne(vz / 0.03, -1, 1) + t.barre * k * (r.comp - autre.comp) * 0.5;
    const double fin = c.course * 0.86, talon = c.course * 0.06; if (r.comp > fin) S += k * 14 * (r.comp - fin) + (vz > 0 ? crit * 0.6 * vz : 0); if (r.comp < talon) S += k * 10 * (r.comp - talon);
    const double bras = -cote * fy * t.centre / demi - fx * (e == 0 ? 1 : -1) * t.plongee; S += bras; S = borne(S, -W, W * 9); double nz = r.vz + (N * haut - S) / mu * h, pos = r.comp + nz * h; if (pos < 0) { pos = 0; if (nz < 0) nz = 0; } else if (pos > c.course * 1.05) { pos = c.course * 1.05; if (nz > 0) { S += std::min(W * 6, nz * mu / h * 0.5); nz = 0; } } r.comp = float(pos); r.vz = float(borne(nz, -8, 8));
    const double libre = r.comp <= 1e-6 && N <= 0 ? 0 : S;   // roue pendante : elle ne tire pas la caisse
    // inclinaison de la roue sur le sol : essieu rigide, les deux roues ensemble ; sinon la caisse, corrigée par la géométrie
    const double caisse = pt(A.g, nr); r.tilt = float((t.type <= Suspension::Helicoidal ? caisse + (cote > 0 ? r.comp - autre.comp : autre.comp - r.comp) / (2 * demi) : caisse + cote * t.carrossage * d) + r.carrossage);
    const V3 E = A.h * libre + f * fx + s * fy; F += E; T += vx(rc, E);
  }
  const double vv = std::sqrt(pt(v.v, v.v)); F += v.v * (-c.kAir * vv); if (ma.eau) { const double prof = m_.D.scenario.niveauEau - (v.p.y - c.hcg); if (prof > 0) { F += v.v * (-c.masse * std::min(2.0, prof)); F.y += c.masse * G * std::min(0.9, prof * 0.35); } }
  const V3 g = A.versMonde({0, 0, c.zcg}); T += vx(g, F + V3{0, c.masse * G, 0}) * -1;   // les efforts tournent autour du centre de gravité, pas du milieu des essieux (le poids, lui, y passe : voir pas())
}
}  // namespace g1

// Le personnage autour d'un véhicule : clips de Watch Dogs 2 (portière, siège, moto, bateau, conduite) rapportés au siège où il s'assied, mains guidées vers le volant, le guidon ou le coffre.
// Sans les clips (dépôt public, mannequin) : même trajet, pose assise calculée. Aucun clip de coffre n'existe dans les archives : ce geste-là est toujours calculé (DÉCLARÉ).
#include <wr/wr_soldats.hpp>
#include <algorithm>
#include <cmath>

namespace wr::anim {
void poserMain(const Modele& m, PoseOs& p, int g, Point centre, Point N, Point doigts, float libre);   // wr_soldats.cpp
namespace {
constexpr float PI = 3.14159265f;
float angle(float a) { return std::remainder(a, 2 * PI); }
float doux(float x) { x = std::clamp(x, 0.f, 1.f); return x * x * (3 - 2 * x); }
// Tourne une partie du corps, dans le repère du personnage, sans toucher au reste.
void tournerOs(const Armature& a, PoseOs& p, int os, Quat r) { const Monde w = deployer(a, p); const int d = a.parent[size_t(os)]; const Quat P = d >= 0 ? w.q[size_t(d)] : Quat{}; p.q[size_t(os)] = normer(inverse(P) * r * w.q[size_t(os)]); }
PoseOs assisCalcule(const Armature& a, bool monte) {   // cuisses à l'horizontale, tibias tombants, bras devant
  PoseOs p; p.q = a.repos; for (int c : {CUISSE_G, CUISSE_D}) { const float s = c == CUISSE_G ? 1.f : -1.f; tournerOs(a, p, c, autour({0, 1, 0}, s * (monte ? 0.35f : 0.1f)) * autour({1, 0, 0}, monte ? -1.05f : -1.35f)); tournerOs(a, p, c + 1, autour({1, 0, 0}, monte ? 1.35f : 0.5f)); }
  tournerOs(a, p, VENTRE, autour({1, 0, 0}, monte ? 0.2f : -0.12f)); for (int b : {BRAS_G_, BRAS_D_}) { const Monde w = deployer(a, p); const Point d = unite(w.p[size_t(b + 1)] - w.p[size_t(b)]), but = unite(Point{b == BRAS_G_ ? 0.12f : -0.12f, -0.75f, 0.6f}); const Point n = croix(d, but); if (norme(n) > 1e-3f) tournerOs(a, p, b, autour(n, std::acos(std::clamp(dot(d, but), -1.f, 1.f)))); }
  return p;
}
}  // namespace

// Rend vrai tant que le véhicule commande le corps entier : place, cap et pose. Faux à pied (tour du véhicule, coffre) : la marche habituelle continue.
bool Soldat::embarquer(float dt, const EntreeSoldat& e, const Modele& m, const Mouvements* M, float k, Point avant, float cap0, PoseOs& p) {
  using veh::Move; using veh::Seat; const Move g = Move(e.vehGeste); const bool geste = e.vehGeste && !veh::stowing(g) && e.vehT >= 0 && size_t(g) < size_t(Move::Count), assise = !geste && e.vehPosture && e.vehPosture < uint8_t(Seat::Count);
  if (!geste && !assise) { if (vehCle_ >= 0) { vehCle_ = -1; fVeh_.to(0, 0.2f, BlendCurve::Smooth); } fVeh_.tick(dt); return false; }
  const int cle = geste ? int(g) : 100 + e.vehPosture; const bool sort = geste && veh::leaving(g), debut = cle != vehCle_ || (geste && e.vehT < vehT_ - 0.3f), suite = vehCle_ >= 0; const veh::Timing& T = veh::timing(g);
  if (debut) { vehAvant_ = derniere_; fVeh_ = {}; fVeh_.to(1, assise && !suite ? 1e-3f : 0.22f, BlendCurve::Smooth); vehT_ = geste ? e.vehT : 0; vehSiege_ = e.siege; if (!suite) vehSol_ = avant.y; if (assise) vehBoucle_ = float(graine_ % 7) * 0.4f; }
  else if (geste) { vehT_ = std::min(veh::duration(g), vehT_ + dt); vehT_ += std::clamp(e.vehT - vehT_, -0.2f, 0.2f) * std::min(1.f, dt * 6); }   // l'état du jeu avance par pas de 50 ms : le geste, lui, est continu
  vehSiege_ = {vehSiege_.x + (e.siege.x - vehSiege_.x) * k, vehSiege_.y + (e.siege.y - vehSiege_.y) * k, vehSiege_.z + (e.siege.z - vehSiege_.z) * k}; if (norme(e.siege - vehSiege_) > 6) vehSiege_ = e.siege;
  const bool moto = assise ? Seat(e.vehPosture) == Seat::Ride : g == Move::MountLeft || g == Move::MountRight || g == Move::Dismount; const int c = !M ? -1 : geste ? M->veh[size_t(g)] : M->assis[e.vehPosture]; const float h = veh::handle_s(g), a = veh::seated_s(g), fin = veh::duration(g); Position r; Point hanches;
  if (c >= 0) { const Mouvement& q = M->clips[size_t(c)]; if (assise) { vehBoucle_ += dt; M->lire(c, vehBoucle_ * q.fps, true, vehPose_); hanches = M->assisBassin[e.vehPosture]; } else { M->lire(c, vehT_ * T.fps * T.speed, false, vehPose_, &r); hanches = M->vehBassin[size_t(g)]; } }
  else { const Armature& A = M ? M->a : m.a; const PoseOs s = assisCalcule(A, moto); PoseOs d; d.q = A.repos; const Monde w0 = deployer(A, d); d.bassin = {0, w0.p[BASSIN_].y - std::min(w0.p[PIED_G].y, w0.p[PIED_D].y) + (M ? 0.f : m.repos.p[PIED_G].y), 0}; PoseOs s2 = s; s2.bassin = d.bassin; const float u = !geste || g == Move::SlideLeft || g == Move::SlideRight ? 1.f : sort ? 1 - doux((vehT_ - h) / std::max(0.1f, a - h)) : doux((vehT_ - h) / std::max(0.1f, a - h));
    vehPose_ = melanger(d, s2, u); const Monde w = deployer(A, s2); hanches = (w.p[CUISSE_G] + w.p[CUISSE_D]) * 0.5f; const bool gauche = g == Move::EnterLeft || g == Move::ExitLeft || g == Move::BreakLeft || g == Move::MountLeft || g == Move::Dismount || g == Move::BoatEnter || g == Move::BoatExit, tourne = geste && g != Move::SlideLeft && g != Move::SlideRight; const float s1 = gauche ? 1.f : -1.f; if (tourne) r = {s1 * 0.9f * (1 - u), -0.33f * (1 - u), -s1 * PI / 2 * (1 - u) * (sort ? -1.f : 1.f)}; else if (geste) r.x = (g == Move::SlideRight ? 0.72f : -0.72f) * (1 - doux(vehT_ / fin)); }
  // hauteur des pieds pour que les hanches du modèle tombent sur le siège
  const float H = M ? m.cheville + m.echelle * (hanches.y - m.chevilleRef) : hanches.y, assis = vehSiege_.y - H, u = !geste || g == Move::SlideLeft || g == Move::SlideRight ? 1.f : sort ? 1 - doux((vehT_ - h) / std::max(0.1f, a - h)) : doux((vehT_ - h) / std::max(0.1f, a - h));
  const float s = std::sin(e.vehCap), q = std::cos(e.vehCap); Point but{vehSiege_.x + r.x * q + r.z * s, 0, vehSiege_.z - r.x * s + r.z * q}; float cap = e.vehCap + r.cap; if (sort) vehSol_ = e.y; { const float ch = (M ? m.echelle : 1.f) * u, x = -hanches.x * ch, z = -hanches.z * ch, s1 = std::sin(cap), c1 = std::cos(cap); but.x += x * c1 + z * s1; but.z += z * c1 - x * s1; } but.y = vehSol_ + (assis - vehSol_) * u;
  if (sort) { Position z; if (c >= 0) { PoseOs t; M->lire(c, 1e9f, false, t, &z); } else z = {r.x == 0 ? 0 : (r.x > 0 ? 0.9f : -0.9f), -0.33f, r.cap}; const Point bout{vehSiege_.x + z.x * q + z.z * s, 0, vehSiege_.z - z.x * s + z.z * q}; const float w = doux((vehT_ - h) / std::max(0.1f, fin - h)); but.x += (e.x - bout.x) * w; but.z += (e.z - bout.z) * w; if (c >= 0) cap += angle(e.lacet - (e.vehCap + z.cap)) * w; }   // le clip finit là où le cœur l'a posé
  if (debut) { vehErr_ = suite || !assise ? Point{avant.x - but.x, avant.y - but.y, avant.z - but.z} : Point{}; vehErrCap_ = suite || !assise ? angle(cap0 - cap) : 0; if (norme(vehErr_) > 3) { vehErr_ = {}; vehErrCap_ = 0; } }
  else { const float f = std::exp(-dt * 7); vehErr_ = vehErr_ * f; vehErrCap_ *= f; }
  ou_ = but + vehErr_; lacet_ = angle(cap + vehErrCap_); vehCle_ = cle; fVeh_.tick(dt); p = fVeh_.value < 1 ? melanger(vehAvant_, vehPose_, fVeh_.value) : vehPose_; return true;
}

// Mains : au volant tant qu'il conduit, au guidon, ou au coffre (poignée, puis emplacement) avec le buste qui se penche.
void Soldat::mainsVehicule(float dt, const EntreeSoldat& e, const Modele& m, PoseOs& p) {
  using veh::Move; using veh::Seat; const Move g = Move(e.vehGeste); const bool coffre = veh::stowing(g), conduit = !coffre && vehCle_ >= 0 && e.volantR > 0 && (vehCle_ >= 100 ? e.vehPosture != uint8_t(Seat::Passenger) : !veh::leaving(g) && vehT_ > veh::seated_s(g));
  const auto local = [&](Point q) { q = q - ou_; const float s = std::sin(-lacet_), c = std::cos(-lacet_); return Point{q.x * c + q.z * s, q.y, -q.x * s + q.z * c}; }; const auto dir = [&](Point q) { const float s = std::sin(-lacet_), c = std::cos(-lacet_); return Point{q.x * c + q.z * s, q.y, -q.x * s + q.z * c}; };
  const auto tendre = [&](int main, Point but, Point N, Point doigts, float poids) { if (poids <= 0.01f) return; PoseOs t = p; if (m.aDoigts()) poserMain(m, t, main, but, N, doigts, 0.5f); else ikDeuxOs(m.a, t, main ? BRAS_D_ : BRAS_G_, main ? AVANT_BRAS_D : AVANT_BRAS_G, main ? MAIN_D : MAIN_G, but); p = melanger(p, t, std::min(1.f, poids)); };
  if (!coffre) vehCible_ = {}; vehMains_ += ((conduit ? 1.f : 0.f) - vehMains_) * (1 - std::exp(-dt * 9)); if (!coffre && vehMains_ < 0.01f) return;
  if (coffre) {
    vehCible_ = norme(vehCible_) < 1e-4f ? e.vehMain : vehCible_ + (e.vehMain - vehCible_) * (1 - std::exp(-dt * 9)); const float h = veh::handle_s(g), a = veh::seated_s(g), d = veh::duration(g), rentre = 1 - doux((e.vehT - a) / std::max(0.1f, d - a)), wg = doux(e.vehT / std::max(0.1f, h)) * rentre, wd = (g == Move::Stow ? doux((e.vehT - h) / 0.5f) : doux(e.vehT / std::max(0.1f, a))) * rentre; const Point c = local(vehCible_);
    const Monde w = deployer(m.a, p); const Point ep = (w.p[BRAS_G_] + w.p[BRAS_D_]) * 0.5f; const float loin = norme(c - ep), penche = vehCle_ >= 0 ? 0.f : std::clamp((loin - 0.42f) / 0.5f, 0.f, 1.05f) * std::max(wg, wd); if (penche > 0.01f) { tournerOs(m.a, p, VENTRE, autour({1, 0, 0}, penche)); tournerOs(m.a, p, COU, autour({1, 0, 0}, -penche * 0.35f)); }
    tendre(0, c + Point{0.14f * wd, 0.03f, 0}, {0, -1, 0.15f}, {0, -0.1f, 1}, g == Move::StowSeat ? 0.f : wg); tendre(1, c + Point{-0.14f, 0.05f, 0}, {0, -1, 0.15f}, {0, -0.1f, 1}, wd); return; }
  const Point c = local(e.volant); const float R = e.volantR;
  if (norme(e.volantAxe) < 0.5f) { for (int k = 0; k < 2; ++k) tendre(k, c + Point{k ? -R : R, 0.035f, -0.01f}, {0, -1, 0.1f}, {k ? 0.15f : -0.15f, -0.15f, 1}, vehMains_); return; }
  const Point a = unite(dir(e.volantAxe)), haut = unite(Point{0, 1, 0} - a * a.y), cote = unite(croix(haut, a) * (croix(haut, a).x > 0 ? 1.f : -1.f)); const float tour = std::clamp(e.volantAngle, -0.95f, 0.95f);   // au-delà, la jante glisse dans les mains
  for (int k = 0; k < 2; ++k) { if (k && e.vehPosture == uint8_t(Seat::DriveReverse)) continue; const float f = 0.42f + (k ? -tour : tour); const Point n = cote * ((k ? -1.f : 1.f) * std::cos(f)) + haut * std::sin(f); tendre(k, c + n * (R + 0.012f) + a * 0.01f, n * -1.f + a * -0.35f, unite(a * -1.f + haut * 0.35f), vehMains_); }
}
}  // namespace wr::anim

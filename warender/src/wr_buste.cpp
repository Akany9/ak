#include <wr/wr_anim.hpp>

#include <algorithm>
#include <cmath>

namespace wr::anim {
static constexpr float RAD = 3.14159265f / 180, G = 9.81f;
static float fini(float v) { return std::isfinite(v) ? v : 0.f; }

// Ressort critique, solution exacte pour un but constant : même résultat quelle que soit la cadence du jeu.
void Buste::Ressort::tick(float dt, float but, float temps) {
  const float w = 1 / temps, d = x - but, t = (v + w * d) * dt, e = std::exp(-w * dt);
  v = (v - w * t) * e; x = but + (d + t) * e;
}

void Buste::tick(float dt, const EntreeBuste& e, const ReglagesBuste& r) {
  if (!(dt > 0) || !std::isfinite(dt)) return;
  const float dose = std::clamp(fini(e.dosage), 0.f, 1.f) * r.part, m = r.max * RAD, visee = std::clamp(fini(e.visee), 0.f, 1.f);
  const auto but = [&](float a) { return std::clamp(std::atan(fini(a) / G) * dose, -m, m); };
  roulis_.tick(dt, but(e.vitesse * e.lacetVitesse), r.temps); tangage_.tick(dt, but(e.acceleration) * (1 - visee), r.temps);
  phase_ = std::fmod(phase_ + dt / r.soufflePeriode, 1.f);
  const float s = std::clamp(fini(e.souffle), 0.f, 1.f) * 0.5f * (1 - std::cos(phase_ * 360 * RAD)); angle_ = -s * r.souffleAngle * RAD * (1 - visee); epaules_ = s * r.souffleEpaules;   // inspiration : buste redressé, épaules hautes
}

Quat Buste::rotation() const { return autour({0, 0, 1}, -roulis_.x) * autour({1, 0, 0}, tangage_.x + angle_); }

void Buste::appliquer(std::span<Point, 15> os) const {
  const Point b = os[0]; const float cr = std::cos(roulis_.x), sr = std::sin(roulis_.x), t = tangage_.x + angle_, ct = std::cos(t), st = std::sin(t);
  for (size_t i : {1, 2, 9, 10, 11, 12, 13, 14}) { Point p{os[i].x - b.x, os[i].y - b.y + (i >= 9 ? epaules_ : 0.f), os[i].z - b.z};
    p = {p.x, p.y * ct - p.z * st, p.z * ct + p.y * st}; p = {p.x * cr + p.y * sr, p.y * cr - p.x * sr, p.z};
    os[i] = {b.x + p.x, b.y + p.y, b.z + p.z}; }
}
}  // namespace wr::anim

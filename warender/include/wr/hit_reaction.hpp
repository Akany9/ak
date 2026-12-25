// hit_reaction : un vivant touché qui ne tombe pas. Des ressorts amortis sur la seule chaîne atteinte (buste, tête, épaule, jambe) ; l'animation continue dessous, les pieds restent où ils sont.
// Et la boiterie qui reste : la mauvaise jambe porte moins, le bassin tombe et le buste passe au-dessus d'elle. Repère du corps : +x sa gauche, +z devant. Constantes DÉCLARÉES.
#pragma once
#include <algorithm>
#include <cmath>
#include <wr/body_build.hpp>

namespace wr::hit {
struct Spring { float x = 0, v = 0; void step(float hz, float damping, float dt) noexcept { const float w = 6.2831853f * hz; v += (-w * w * x - 2 * damping * w * v) * dt; x += v * dt; } };
constexpr float TORSO_HZ = 1.7f, HEAD_HZ = 2.6f, SHOULDER_HZ = 2.0f, LEG_HZ = 1.5f, DAMPING = 0.5f;
constexpr float TORSO_MAX = 0.38f, HEAD_MAX = 0.55f, SHOULDER_MAX = 0.45f, DIP_MAX = 0.11f;   // rad ; m
struct Reaction {
  Spring lean[2], twist, head[2], shoulder[2], dip; int leg = -1; float t = 9;   // lean, head : vers x et vers z ; shoulder : 0 gauche ; leg : la jambe qui a cédé en dernier, 0 gauche
  // part : 1 tête, 2 torse, 3 bras, 4 jambe ; (cx, cz) : point de contact depuis l'axe du corps, m ; (dx, dz) : sens du coup ; impulse : N·s ; mass : kg
  void hit(int part, float cx, float cz, float dx, float dz, float impulse, float mass) noexcept {
    const float k = std::clamp(impulse / 70.f, 0.3f, 1.8f) * std::clamp(body::REF_KG / std::max(40.f, mass), 0.55f, 1.4f); t = 0;
    const float b = part == 2 ? 1.f : part == 3 ? 0.45f : part == 1 ? 0.35f : 0.25f, h = part == 1 ? 1.f : -0.45f * b;   // la tête reste en arrière du buste, puis le rattrape
    lean[0].v += 4.4f * k * b * dx; lean[1].v += 4.4f * k * b * dz; head[0].v += 9.f * k * h * dx; head[1].v += 9.f * k * h * dz; if (part != 4) twist.v += std::clamp((cz * dx - cx * dz) * 26.f, -5.f, 5.f) * k;
    if (part == 3 || part == 2) shoulder[cx < 0].v += (part == 3 ? 6.5f : 2.5f) * k * -dz; if (part == 4) { leg = cx < 0; dip.v += 1.6f * k; } }
  void step(float dt) noexcept { t += dt; for (float r = std::min(dt, 0.1f); r > 0; r -= 1 / 240.f) { const float h = std::min(r, 1 / 240.f); for (Spring* s : {&lean[0], &lean[1], &twist}) s->step(TORSO_HZ, DAMPING, h); for (Spring* s : {&head[0], &head[1]}) s->step(HEAD_HZ, 0.4f, h); for (Spring* s : {&shoulder[0], &shoulder[1]}) s->step(SHOULDER_HZ, DAMPING, h); dip.step(LEG_HZ, 0.75f, h); }
    const auto cap = [](Spring& a, Spring& b, float m) { if (const float n = std::sqrt(a.x * a.x + b.x * b.x); n > m) { a.x *= m / n; b.x *= m / n; a.v *= 0.5f; b.v *= 0.5f; } }; cap(lean[0], lean[1], TORSO_MAX); cap(head[0], head[1], HEAD_MAX); twist.x = std::clamp(twist.x, -0.35f, 0.35f); for (Spring& s : shoulder) s.x = std::clamp(s.x, -SHOULDER_MAX, SHOULDER_MAX); dip.x = std::clamp(dip.x, -0.02f, DIP_MAX); }
  [[nodiscard]] bool live() const noexcept { return t < 2.f; } };
// Boiterie : wound 0 à 1, support : combien la mauvaise jambe porte en ce moment, 0 à 1
struct Limp { float drop = 0, lean = 0, hike = 0, knee = 0; };                // m ; rad vers la mauvaise jambe ; rad du bassin ; m : elle traîne, son pied se lève moins
[[nodiscard]] constexpr Limp limp(float wound, float support, float speed) noexcept { const float a = std::clamp(speed / 1.2f, 0.f, 1.f) * std::clamp(wound * 1.25f, 0.f, 1.f); return {0.035f * a * support + 0.012f * a, 0.11f * a * support + 0.03f * a, 0.07f * a * support, 0.6f * a}; }
static_assert(limp(0, 1, 2).drop == 0 && limp(1, 1, 1.5f).drop > limp(1, 0, 1.5f).drop && limp(1, 1, 0).lean == 0);
}  // namespace wr::hit

// contextual_blend : quel fondu, sur quelle partie du corps, avec quelle durée, selon la circonstance. Fonctions pures, sans allocation.
// Durées et courbes : note de conception de l'utilisateur. Une règle par situation ; la première qui convient l'emporte.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace wr::anim {
enum class Stance : uint8_t { Calm, Moving, Aiming, Cover, Vault, Dead, Any };
enum class BlendCurve : uint8_t { Linear, EaseIn, EaseOut, Smooth };
enum class ClipSource : uint8_t { PES, MGS2, WD2 };
enum class Alertness : uint8_t { Calm, Suspicious, Combat };

struct BlendContext {
  float turn_deg = 0, speed_mps = 0, obstacle_m = 1e9f;      // spatial : écart de cap, vitesse, mur ou muret
  bool armed = true; Alertness alert = Alertness::Calm; float stress = 0;   // tactique
  int support_foot = -1; bool cancellable = true;            // physique : 0 gauche, 1 droit, −1 aucun ; le clip en cours peut-il être coupé
};
struct BlendRule {
  Stance from = Stance::Any, to = Stance::Any; float duration_s = 0.16f; BlendCurve curve = BlendCurve::Linear;
  ClipSource lower = ClipSource::PES, upper = ClipSource::WD2;
  bool upper_only = false, foot_sync = false, warp_to_contact = false, allow_cancel = true;
  float min_turn_deg = 0, min_stress = 0;                    // conditions : la règle ne vaut qu'au-delà
};
inline constexpr BlendRule BLEND_RULES[] = {
  {Stance::Any, Stance::Dead, 0.08f, BlendCurve::EaseIn, ClipSource::WD2, ClipSource::WD2, false, false, false, false},              // priorité absolue
  {Stance::Any, Stance::Vault, 0.14f, BlendCurve::Linear, ClipSource::WD2, ClipSource::WD2, false, false, true},
  {Stance::Vault, Stance::Any, 0.16f, BlendCurve::Linear, ClipSource::PES, ClipSource::PES, false, true},
  {Stance::Any, Stance::Cover, 0.14f, BlendCurve::EaseIn, ClipSource::MGS2, ClipSource::MGS2, false, false, true, true, 0, 0.5f},    // sous le feu
  {Stance::Any, Stance::Cover, 0.18f, BlendCurve::EaseIn, ClipSource::MGS2, ClipSource::MGS2, false, false, true},
  {Stance::Any, Stance::Aiming, 0.10f, BlendCurve::Linear, ClipSource::PES, ClipSource::WD2, true},                                  // la note demande MGS2 en haut : sa visée est une prise de pistolet (mains à 6 cm, MESURÉ), inutilisable au fusil
  {Stance::Moving, Stance::Moving, 0.12f, BlendCurve::EaseOut, ClipSource::PES, ClipSource::WD2, false, true, false, true, 22.5f},   // virage
  {},
};
[[nodiscard]] constexpr BlendRule resolve_blend_rule(Stance from, Stance to, const BlendContext& c) noexcept {
  for (const BlendRule& r : BLEND_RULES) if ((r.from == Stance::Any || r.from == from) && (r.to == Stance::Any || r.to == to) && c.turn_deg >= r.min_turn_deg && c.stress >= r.min_stress && (c.cancellable || to == Stance::Dead)) return r;
  return {};
}
[[nodiscard]] inline float compute_circumstantial_duration(const BlendRule& rule, float speed_mps, float stress_level, bool is_alerted) noexcept {
  float factor = 1.0f;
  if (is_alerted) factor *= 0.85f;
  if (stress_level > 0.5f) factor *= 0.75f;                  // plus nerveux sous le feu
  if (speed_mps > 4.5f) factor *= 0.80f;                     // en course, un fondu long traîne
  const float raw = rule.duration_s * factor;
  return (raw < 0.08f) ? 0.08f : raw;                        // plancher : jamais de saut
}
[[nodiscard]] constexpr float ease(BlendCurve c, float t) noexcept {
  t = std::clamp(t, 0.f, 1.f); return c == BlendCurve::EaseIn ? t * t : c == BlendCurve::EaseOut ? t * (2 - t) : c == BlendCurve::Smooth ? t * t * (3 - 2 * t) : t;
}
// Un poids qui va vers son but en un temps donné, d'où qu'il parte : interrompu, il repart de sa valeur, sans saut.
struct Fade {
  float value = 0, target = 0, from = 0, t = 1, duration = 0.16f; BlendCurve curve = BlendCurve::Linear;
  void to(float goal, float seconds, BlendCurve c) noexcept { if (goal == target) return; from = value; target = goal; t = 0; duration = std::max(1e-3f, seconds); curve = c; }
  void tick(float dt) noexcept { if (t >= 1) { value = target; return; } t = std::min(1.f, t + dt / duration); value = from + (target - from) * ease(curve, t); }
};
}  // namespace wr::anim

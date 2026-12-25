// corner : un homme dos au mur, à l'angle. Il se penche, regarde, se rentre ; il sort en se retournant pour viser ; il revient de même. Partagé par le cœur (où il est) et l'affichage (quels clips).
// Durées et écarts MESURÉS sur les mouvements 61 à 66 et 95 à 98 de MGS2 ; le reste DÉCLARÉ.
#pragma once
#include <algorithm>
#include <cmath>

namespace wr::cover {
inline constexpr float LEAN_S = 0.93f, HOLD_S = 1.1f, BACK_S = 0.83f, LOOK_S = LEAN_S + HOLD_S + BACK_S, LOOK_M = 0.28f, LOOK_EVERY_S = 0.7f;   // il se penche, regarde, se rentre ; m de côté ; s avant le premier coup d'œil
[[nodiscard]] constexpr float look(float t) noexcept {                         // 0 contre le mur, 1 penché : sans à-coup
  const float x = t < LEAN_S ? t / LEAN_S : t < LEAN_S + HOLD_S ? 1.f : 1 - (t - LEAN_S - HOLD_S) / BACK_S, y = x < 0 ? 0.f : x > 1 ? 1.f : x; return y * y * y * (y * (6 * y - 15) + 10); }
[[nodiscard]] inline float swing_seconds(bool out, float stress) noexcept { return (out ? 0.85f : 0.95f) * (1 - 0.25f * std::clamp(stress, 0.f, 1.f)); }   // sortir, rentrer. L'acteur : 0,43 et 0,60 s, à mains presque nues ; avec un fusil et un sac, un demi-tour prend plus de temps
inline constexpr float TURN_MIN = 1.9f, TURN_MAX = 4.4f;                       // rad : demi-tours que ces clips savent faire ; en deçà, un pivot ordinaire
}  // namespace wr::cover

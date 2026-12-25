// melee : corps à corps à deux. Règles pures, partagées par le cœur (qui frappe, quand le coup porte) et l'affichage (quels clips).
// Instants, distances et trajets MESURÉS sur les paires de clips de Watch Dogs 2 (attaquant et victime joués dans la même scène) ; seuils et chances DÉCLARÉS.
#pragma once
#include <algorithm>
#include <array>
#include <cstdint>

namespace wr::melee {
enum class Move : uint8_t { None, FrontCombo, FrontQuick, BackStrike, Choke, Shove };   // Shove : l'attaque est repoussée, c'est la victime qui agit
inline constexpr int NB_MOVES = 6;
struct Key { int frame; float ax, az, vx, vz; };                              // repère de la scène : l'attaquant part vers +z ; a : attaquant, v : victime (m)
struct Timing {
  int first, last, hit0, hit1, cancel; bool lethal, face_to_face; std::array<Key, 6> k;   // images à 30 i/s ; hit : coups portés (hit1 < 0 : un seul) ; cancel : l'attaquant peut repartir ; face_to_face : la victime regarde l'attaquant
  [[nodiscard]] constexpr float seconds(int frame) const noexcept { return float(frame - first) / 30.f; }
  [[nodiscard]] constexpr float duration() const noexcept { return seconds(last); }
  [[nodiscard]] constexpr int final_hit() const noexcept { return hit1 >= 0 ? hit1 : hit0; }
};
inline constexpr Timing TIMINGS[NB_MOVES] = {{},
    {8, 150, 22, 99, 130, true, true, {{{8, 0.18f, -0.93f, -0.02f, 0.51f}, {24, 0.08f, -0.51f, -0.02f, 0.46f}, {60, 0.01f, -0.56f, 0.15f, 0.97f}, {102, -0.15f, 0.03f, 0.03f, 0.97f}, {126, -0.07f, 0.20f, 0.25f, 2.04f}, {150, -0.15f, 0.46f, 0.49f, 2.64f}}}},
    {4, 78, 22, -1, 54, true, true, {{{4, -0.03f, -0.83f, 0.08f, 0.65f}, {23, 0.05f, -0.40f, -0.14f, 0.61f}, {42, 0.16f, -0.23f, -0.16f, 1.11f}, {54, 0.03f, -0.16f, -0.29f, 1.90f}, {66, -0.01f, -0.05f, -0.24f, 2.29f}, {78, -0.03f, 0.11f, -0.22f, 2.30f}}}},
    {4, 60, 19, -1, 48, true, false, {{{4, 0.09f, -0.92f, 0.12f, 0.33f}, {16, 0.04f, -0.34f, 0.11f, 0.33f}, {24, -0.04f, -0.15f, -0.03f, 0.61f}, {40, -0.25f, -0.11f, -0.33f, 1.41f}, {48, -0.43f, -0.22f, -0.41f, 1.73f}, {60, -0.61f, -0.28f, -0.43f, 1.80f}}}},
    {12, 176, 140, -1, 164, true, false, {{{12, 0.f, -1.40f, 0.f, 0.33f}, {32, 0.05f, 0.04f, 0.01f, 0.31f}, {64, -0.04f, 0.23f, -0.36f, 0.55f}, {104, 0.11f, -0.26f, -0.33f, -0.23f}, {144, 0.51f, -0.28f, 0.09f, -0.01f}, {176, 0.57f, -0.14f, 0.11f, 0.10f}}}},
    {8, 66, 20, -1, 52, false, true, {{{8, 0.01f, -1.34f, -0.02f, 0.17f}, {24, 0.01f, -1.49f, -0.04f, -0.52f}, {36, 0.17f, -2.18f, -0.02f, -0.59f}, {48, 0.20f, -2.86f, 0.06f, -0.43f}, {54, 0.19f, -3.10f, 0.06f, -0.42f}, {66, 0.07f, -3.29f, 0.f, -0.51f}}}}};
[[nodiscard]] constexpr const Timing& timing(Move m) noexcept { return TIMINGS[size_t(m)]; }
// Ce qui touche, et quand. MESURÉ sur les paires : l'image où les jointures arrivent à la surface du corps de l'autre.
struct Strike { bool victim = false, left = false, right = false; float from = -1, to = -1, rise = 0.16f, fall = 0.18f; };   // victim : c'est l'homme saisi qui frappe (il repousse) ; from..to : contact, s ; rise, fall : la main s'ajuste avant, revient après, s (DÉCLARÉ)
inline constexpr std::array<std::array<Strike, 2>, NB_MOVES> STRIKES{{{}, {{{false, true, false, 0.483f, 0.500f}, {false, false, true, 3.040f, 3.060f}}}, {{{false, false, true, 0.605f, 0.630f}}}, {{{false, true, false, 0.500f, 0.515f}}}, {{{false, true, true, 0.80f, 4.45f, 0.35f, 0.40f}}}, {{{true, true, true, 0.38f, 0.58f}}}}};
// Avant le contact, l'homme visé est libre. Le coup porte s'il l'atteint vraiment, à cet instant : à portée du bras, dans l'axe, sans rien entre eux.
[[nodiscard]] constexpr bool strikes_free(Move m) noexcept { return m == Move::FrontCombo || m == Move::FrontQuick || m == Move::BackStrike; }
inline constexpr float REACH_LONG = 0.30f, REACH_SIDE = 0.30f, REACH_NEAR = 0.55f, REACH_HEIGHT = 0.5f;   // m d'écart à la distance mesurée du clip : plus loin, de côté, plus près ; ce que le buste, la clavicule et le bras rattrapent (DÉCLARÉ)
inline constexpr float TRACK_MS = 1.5f, TRACK_RADS = 2.5f, COMMIT_S = 0.15f, MISS_S = 0.35f, MISS_REST_S = 1.0f;   // il suit sa cible d'un pas et du bassin, puis son poing est parti ; dans le vide, il va au bout du geste et se reprend (DÉCLARÉ)
inline constexpr float DODGE_MS = 2.6f, DODGE_S = 0.35f, DODGE_SEE_S = 0.30f, DODGE = 0.7f;                  // le pas de recul : vitesse, durée, combien de temps avant le coup, part de la chance de parer (DÉCLARÉ)
struct Offset { float x, z; };
[[nodiscard]] constexpr Offset path(Move m, bool victim, float t) noexcept {  // t : s depuis le début de la scène
  const Timing& T = timing(m); const float f = std::clamp(t * 30.f + float(T.first), float(T.first), float(T.last)); size_t i = 0; while (i + 2 < T.k.size() && f > float(T.k[i + 1].frame)) ++i;
  const Key &a = T.k[i], &b = T.k[i + 1]; const float w = std::clamp((f - float(a.frame)) / float(b.frame - a.frame), 0.f, 1.f); return victim ? Offset{a.vx + (b.vx - a.vx) * w, a.vz + (b.vz - a.vz) * w} : Offset{a.ax + (b.ax - a.ax) * w, a.az + (b.az - a.az) * w};
}

inline constexpr float PLACE_S = 0.32f;                                       // s : le temps de se placer, avant le premier coup (DÉCLARÉ)
inline constexpr float REACH_M = 2.0f, REACH_BACK_M = 2.3f, FACING = 0.5f;    // m, m, cosinus : il faut avoir sa cible devant soi (60°)
inline constexpr float COMBO_HIT = 40.f, COUNTER_S = 0.45f, REST_S = 2.0f, REFLEX = 0.45f;   // points du premier coup ; s avant un coup où il peut être paré ; s avant de rattaquer ; chance de parer d'un soldat calme et en pleine santé
struct View { float distance = 1e9f, attacker_cos = 1, victim_cos = 1; bool victim_aware = false; float victim_health = 1; bool victim_busy = false; float attacker_health = 1; };   // cos : 1 si l'un regarde l'autre, −1 s'il lui tourne le dos ; victim_busy : il recharge, se soigne, change d'arme ou son arme est vide
[[nodiscard]] constexpr Move choose(const View& v) noexcept {
  const bool dos = v.victim_cos < -0.5f; if (v.distance > (dos ? REACH_BACK_M : REACH_M) || v.attacker_cos < FACING) return Move::None;
  if (dos) return v.victim_aware ? Move::BackStrike : Move::Choke; return v.victim_health > 0.5f ? Move::FrontCombo : Move::FrontQuick;
}
[[nodiscard]] constexpr float parry_chance(const View& v, float stress, bool busy) noexcept {   // busy : il recharge, se soigne, lance
  if (!v.victim_aware || v.victim_cos < 0.f) return 0; return REFLEX * (1 - 0.5f * stress) * (0.4f + 0.6f * v.victim_health) * (busy ? 0.4f : 1.f);
}
[[nodiscard]] constexpr bool ai_wants(const View& v, bool can_shoot) noexcept {   // de près seulement ; de dos sans bruit ; sinon quand il ne peut pas tirer, ou à bout portant
  const Move m = choose(v); if (m == Move::None) return false; return m == Move::Choke || m == Move::BackStrike || !can_shoot || v.distance < 1.8f;
}
inline constexpr float STALK_M = 12.f, RUSH_M = 7.f, POINT_BLANK_M = 3.5f, STALK_MS = 2.5f, RUSH_MS = 5.f;   // m, m/s : plus lent que 3 m/s, son pas ne s'entend pas
[[nodiscard]] constexpr float ai_closes(const View& v, bool can_shoot, float stress) noexcept {   // vitesse à laquelle il va au contact, 0 : il n'y va pas
  if (!v.victim_aware && v.victim_cos < -0.3f && v.distance < STALK_M && stress < 0.4f) return STALK_MS;
  if (v.attacker_health < 0.35f || stress > 0.7f) return 0;                    // blessé ou cloué, il garde ses distances
  const bool ouverture = !can_shoot || v.victim_busy; return (ouverture && v.distance < RUSH_M) || v.distance < POINT_BLANK_M ? RUSH_MS : 0.f;   // il se jette sur un homme qui ne peut pas riposter, ou à bout portant
}
}  // namespace wr::melee

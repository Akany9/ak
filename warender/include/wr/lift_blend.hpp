// lift_blend : tables de fondus pour ramasser et poser une caisse, la charger dans un véhicule et l'en sortir. Une ligne par poids, une colonne par partie du corps ; entre deux lignes, on interpole.
// Aucune partie ne va à vitesse constante : chaque trajet suit le profil à secousse minimale du bras humain (Flash et Hogan, 1985), vitesse en cloche, nulle aux deux bouts. Fonctions pures, sans allocation.
// Instants et valeurs DÉCLARÉS, d'après ce qu'on voit d'un homme qui soulève : le regard part d'abord, puis les hanches et les bras ; lourd, il s'installe, pousse des jambes avant de redresser le dos, puis se cambre et se tasse.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace wr::anim {
enum class LiftChannel : uint8_t { Hips, Spine, Head, LeftArm, RightArm, Crate, Step, Brace, Reach };   // hanches descendues, dos penché, regard sur la caisse, prise de chaque main, hauteur de la caisse (0 sol, 1 portée), pied avancé, cambrure sous la charge, caisse avancée vers le véhicule (0 contre soi, 1 au bord)
inline constexpr size_t NB_LIFT = 9, NB_LIFT_KEYS = 5; inline constexpr float LIFT_GRIP = 0.42f, LIFT_END = 1.55f, PUT_END = 2.0f;   // LIFT_GRIP : la caisse passe aux mains
struct LiftKey { float u = 0, v = 0, skew = 1; };                        // valeur v atteinte à l'instant u (1 : la simulation a fini son geste ; au-delà, il se rétablit) ; skew : pic de vitesse tôt (< 1) ou tard (> 1) dans le trajet
struct LiftRow { float kg; LiftKey k[NB_LIFT][NB_LIFT_KEYS]; };

inline constexpr LiftRow LIFT_BLEND[3] = {
  {5, {{{0.06f, 0, 1}, {0.43f, 0.95f, 0.95f}, {0.53f, 1, 1}, {0.96f, 0, 0.95f}, {1.20f, 0, 1}},          // hanches
       {{0.03f, 0, 1}, {0.42f, 1, 0.95f}, {0.53f, 1, 1}, {0.94f, 0, 0.95f}, {1.20f, 0, 1}},              // dos : tout remonte ensemble
       {{0, 0, 1}, {0.18f, 1, 0.9f}, {0.52f, 1, 1}, {0.86f, 0.1f, 1}, {1.20f, 0, 1}},                    // tête
       {{0.10f, 0, 1}, {0.45f, 1, 1}, {0.60f, 1, 1}, {1, 1, 1}, {1.20f, 1, 1}},                          // main gauche
       {{0.06f, 0, 1}, {0.41f, 1, 1}, {0.60f, 1, 1}, {1, 1, 1}, {1.20f, 1, 1}},                          // main droite, un peu devant
       {{0.53f, 0, 1}, {1.00f, 1, 0.95f}, {1.10f, 1, 1}, {1.15f, 1, 1}, {1.20f, 1, 1}},                  // caisse
       {{0.04f, 0, 1}, {0.32f, 1, 1}, {0.64f, 1, 1}, {0.98f, 0, 1}, {1.20f, 0, 1}},                      // pas
       {{0.60f, 0, 1}, {1.02f, 0.30f, 1}, {1.30f, 0.2f, 1}, {1.35f, 0.2f, 1}, {1.40f, 0.2f, 1}}}},       // cambrure
  {20, {{{0.05f, 0, 1}, {0.41f, 0.94f, 1}, {0.56f, 1.02f, 1}, {0.96f, 0.05f, 1.05f}, {1.24f, 0, 1}},
        {{0.04f, 0, 1}, {0.42f, 1, 1}, {0.59f, 1.02f, 1}, {1.03f, 0, 1.1f}, {1.25f, 0, 1}},
        {{0, 0, 1}, {0.17f, 1, 0.9f}, {0.60f, 1, 1}, {0.92f, 0.15f, 1}, {1.30f, 0, 1}},
        {{0.09f, 0, 1}, {0.44f, 1, 1}, {0.60f, 1, 1}, {1, 1, 1}, {1.20f, 1, 1}},
        {{0.05f, 0, 1}, {0.40f, 1, 1}, {0.60f, 1, 1}, {1, 1, 1}, {1.20f, 1, 1}},
        {{0.57f, 0, 1}, {1.07f, 1, 1.1f}, {1.10f, 1, 1}, {1.15f, 1, 1}, {1.20f, 1, 1}},
        {{0.03f, 0, 1}, {0.31f, 1, 1}, {0.70f, 1, 1}, {1.05f, 0, 1}, {1.25f, 0, 1}},
        {{0.62f, 0, 1}, {1.07f, 0.85f, 1.05f}, {1.38f, 0.6f, 1}, {1.40f, 0.6f, 1}, {1.45f, 0.6f, 1}}}},
  {45, {{{0.04f, 0, 1}, {0.38f, 0.93f, 1}, {0.59f, 1.05f, 1}, {0.97f, 0.12f, 1.15f}, {1.32f, 0, 1}},     // s'installe plus bas, puis les jambes d'abord
        {{0.05f, 0, 1}, {0.41f, 1, 1}, {0.66f, 1.05f, 1}, {1.14f, 0, 1.2f}, {1.35f, 0, 1}},              // le dos suit
        {{0, 0, 1}, {0.15f, 1, 0.9f}, {0.62f, 1, 1}, {0.96f, 0.1f, 1}, {1.35f, 0, 1}},
        {{0.08f, 0, 1}, {0.43f, 1, 1}, {0.62f, 1, 1}, {1, 1, 1}, {1.20f, 1, 1}},
        {{0.04f, 0, 1}, {0.39f, 1, 1}, {0.62f, 1, 1}, {1, 1, 1}, {1.20f, 1, 1}},
        {{0.61f, 0, 1}, {1.16f, 1, 1.2f}, {1.18f, 1, 1}, {1.19f, 1, 1}, {1.20f, 1, 1}},
        {{0.03f, 0, 1}, {0.29f, 1, 1}, {0.78f, 1, 1}, {1.16f, 0, 1}, {1.35f, 0, 1}},
        {{0.64f, 0, 1}, {1.16f, 1.30f, 1.1f}, {1.50f, 1, 1}, {1.52f, 1, 1}, {1.55f, 1, 1}}}},             // se cambre trop, puis se tasse
};
inline constexpr LiftRow PUT_BLEND[3] = {
  {5, {{{0.05f, 0, 1}, {0.90f, 1, 0.95f}, {1.06f, 1, 1}, {1.62f, 0, 0.95f}, {1.80f, 0, 1}},
       {{0.03f, 0, 1}, {0.88f, 1, 0.95f}, {1.04f, 1, 1}, {1.58f, 0, 0.95f}, {1.80f, 0, 1}},
       {{0, 0, 1}, {0.24f, 1, 0.9f}, {1.02f, 1, 1}, {1.42f, 0, 1}, {1.60f, 0, 1}},
       {{0.05f, 1, 1}, {1.02f, 1, 1}, {1.50f, 0, 1}, {1.60f, 0, 1}, {1.70f, 0, 1}},
       {{0.05f, 1, 1}, {1.06f, 1, 1}, {1.55f, 0, 1}, {1.60f, 0, 1}, {1.70f, 0, 1}},
       {{0.06f, 1, 1}, {0.95f, 0, 0.9f}, {1, 0, 1}, {1.10f, 0, 1}, {1.20f, 0, 1}},
       {{0.03f, 0, 1}, {0.42f, 1, 1}, {1.12f, 1, 1}, {1.60f, 0, 1}, {1.80f, 0, 1}},
       {{0, 0.2f, 1}, {0.50f, 0, 1}, {1, 0, 1}, {1.10f, 0, 1}, {1.20f, 0, 1}}}},
  {20, {{{0.04f, 0, 1}, {0.93f, 1.02f, 0.88f}, {1.10f, 1, 1}, {1.72f, 0, 1}, {1.90f, 0, 1}},
        {{0.05f, 0, 1}, {0.93f, 1, 0.92f}, {1.08f, 1, 1}, {1.70f, 0, 1}, {1.90f, 0, 1}},
        {{0, 0, 1}, {0.22f, 1, 0.9f}, {1.08f, 1, 1}, {1.50f, 0, 1}, {1.70f, 0, 1}},
        {{0.05f, 1, 1}, {1.05f, 1, 1}, {1.55f, 0, 1}, {1.60f, 0, 1}, {1.70f, 0, 1}},
        {{0.05f, 1, 1}, {1.09f, 1, 1}, {1.60f, 0, 1}, {1.65f, 0, 1}, {1.70f, 0, 1}},
        {{0.05f, 1, 1}, {0.97f, 0, 0.85f}, {1, 0, 1}, {1.10f, 0, 1}, {1.20f, 0, 1}},
        {{0.02f, 0, 1}, {0.38f, 1, 1}, {1.16f, 1, 1}, {1.68f, 0, 1}, {1.90f, 0, 1}},
        {{0, 0.6f, 1}, {0.16f, 0.75f, 1}, {0.70f, 0, 1}, {1.10f, 0, 1}, {1.20f, 0, 1}}}},
  {45, {{{0.02f, 0, 1}, {0.95f, 1.05f, 0.8f}, {1.16f, 1, 1}, {1.85f, 0, 1.05f}, {2, 0, 1}},              // retient la charge : vite au début, puis il freine
        {{0.08f, 0, 1}, {0.96f, 1.02f, 0.9f}, {1.14f, 1, 1}, {1.90f, 0, 1.1f}, {2, 0, 1}},
        {{0, 0, 1}, {0.20f, 1, 0.9f}, {1.15f, 1, 1}, {1.60f, 0, 1}, {1.80f, 0, 1}},
        {{0.05f, 1, 1}, {1.10f, 1, 1}, {1.62f, 0, 1}, {1.65f, 0, 1}, {1.70f, 0, 1}},
        {{0.05f, 1, 1}, {1.14f, 1, 1}, {1.66f, 0, 1}, {1.68f, 0, 1}, {1.70f, 0, 1}},
        {{0.04f, 1, 1}, {0.99f, 0, 0.8f}, {1, 0, 1}, {1.10f, 0, 1}, {1.20f, 0, 1}},
        {{0.02f, 0, 1}, {0.34f, 1, 1}, {1.24f, 1, 1}, {1.80f, 0, 1}, {2, 0, 1}},
        {{0, 1, 1}, {0.14f, 1.2f, 1}, {0.80f, 0, 1}, {1.10f, 0, 1}, {1.20f, 0, 1}}}},
};

// Charger. Hanches et dos : part de ce qu'exige la hauteur du plancher. La caisse arrive d'abord à hauteur, puis avance jusqu'au bord ; il la pousse encore en la lâchant.
inline constexpr LiftRow LOAD_BLEND[3] = {
  {5, {{{0.08f, 0, 1}, {0.6f, 1, 1}, {1.02f, 1, 1}, {1.42f, 0, 1}, {1.6f, 0, 1}},
       {{0.12f, 0, 1}, {0.74f, 0.95f, 1}, {1, 1.05f, 1}, {1.48f, 0, 1}, {1.65f, 0, 1}},
       {{0, 0, 1}, {0.2f, 1, 0.9f}, {0.95f, 1, 1}, {1.28f, 0, 1}, {1.5f, 0, 1}},
       {{0.05f, 1, 1}, {1, 1, 1}, {1.38f, 0, 1}, {1.5f, 0, 1}, {1.6f, 0, 1}},
       {{0.05f, 1, 1}, {1.04f, 1, 1}, {1.44f, 0, 1}, {1.5f, 0, 1}, {1.6f, 0, 1}},
       {{0.1f, 1, 1}, {0.62f, 0.06f, 1}, {0.76f, 0, 1}, {1, 0, 1}, {1.1f, 0, 1}},
       {{0.1f, 0, 1}, {0.46f, 1, 1}, {1.06f, 1, 1}, {1.5f, 0, 1}, {1.6f, 0, 1}},
       {{0, 0.2f, 1}, {0.4f, 0.25f, 1}, {0.8f, 0, 1}, {1, 0, 1}, {1.1f, 0, 1}},
       {{0.22f, 0, 1}, {0.78f, 0.82f, 1}, {1, 1, 0.9f}, {1.1f, 1, 1}, {1.2f, 1, 1}}}},
  {20, {{{0.06f, 0, 1}, {0.62f, 1.02f, 0.95f}, {1.04f, 1, 1}, {1.54f, 0, 1}, {1.75f, 0, 1}},
        {{0.14f, 0, 1}, {0.76f, 0.95f, 1}, {1, 1.1f, 1}, {1.58f, 0, 1.05f}, {1.8f, 0, 1}},
        {{0, 0, 1}, {0.18f, 1, 0.9f}, {0.98f, 1, 1}, {1.36f, 0, 1}, {1.6f, 0, 1}},
        {{0.05f, 1, 1}, {1.02f, 1, 1}, {1.42f, 0, 1}, {1.5f, 0, 1}, {1.6f, 0, 1}},
        {{0.05f, 1, 1}, {1.06f, 1, 1}, {1.48f, 0, 1}, {1.55f, 0, 1}, {1.65f, 0, 1}},
        {{0.14f, 1, 1}, {0.64f, 0.06f, 1}, {0.76f, 0, 1}, {1, 0, 1}, {1.1f, 0, 1}},
        {{0.08f, 0, 1}, {0.42f, 1, 1}, {1.1f, 1, 1}, {1.6f, 0, 1}, {1.8f, 0, 1}},
        {{0, 0.6f, 1}, {0.34f, 0.8f, 1}, {0.82f, 0, 1}, {1, 0, 1}, {1.1f, 0, 1}},
        {{0.26f, 0, 1}, {0.8f, 0.8f, 1.05f}, {1, 1, 0.9f}, {1.1f, 1, 1}, {1.2f, 1, 1}}}},
  {45, {{{0.03f, 0, 1}, {0.64f, 1.05f, 0.9f}, {1.06f, 1, 1}, {1.66f, 0, 1.05f}, {1.95f, 0, 1}},
        {{0.18f, 0, 1}, {0.78f, 0.95f, 1}, {1, 1.18f, 1}, {1.72f, 0, 1.1f}, {1.98f, 0, 1}},
        {{0, 0, 1}, {0.16f, 1, 0.9f}, {1, 1, 1}, {1.45f, 0, 1}, {1.7f, 0, 1}},
        {{0.05f, 1, 1}, {1.04f, 1, 1}, {1.48f, 0, 1}, {1.55f, 0, 1}, {1.65f, 0, 1}},
        {{0.05f, 1, 1}, {1.08f, 1, 1}, {1.54f, 0, 1}, {1.6f, 0, 1}, {1.7f, 0, 1}},
        {{0.18f, 1, 1}, {0.66f, 0.05f, 1}, {0.78f, 0, 1}, {1, 0, 1}, {1.1f, 0, 1}},
        {{0.05f, 0, 1}, {0.38f, 1, 1}, {1.14f, 1, 1}, {1.72f, 0, 1}, {1.95f, 0, 1}},
        {{0, 1, 1}, {0.3f, 1.3f, 1}, {0.84f, 0, 1}, {1, 0, 1}, {1.1f, 0, 1}},
        {{0.3f, 0, 1}, {0.82f, 0.76f, 1.1f}, {1, 1, 0.9f}, {1.1f, 1, 1}, {1.2f, 1, 1}}}},
};
// Décharger. Les mains vont au bord, tirent la caisse à elles, puis la prennent ; lourde, il la garde contre lui et se cambre.
inline constexpr LiftRow UNLOAD_BLEND[3] = {
  {5, {{{0.05f, 0, 1}, {0.4f, 1, 1}, {0.6f, 1, 1}, {0.96f, 0, 1}, {1.15f, 0, 1}},
       {{0.05f, 0, 1}, {0.4f, 1, 1}, {0.58f, 0.9f, 1}, {0.94f, 0, 1}, {1.15f, 0, 1}},
       {{0, 0, 1}, {0.17f, 1, 0.9f}, {0.58f, 1, 1}, {0.9f, 0.1f, 1}, {1.15f, 0, 1}},
       {{0.12f, 0, 1}, {0.42f, 1, 1}, {0.6f, 1, 1}, {1, 1, 1}, {1.2f, 1, 1}},
       {{0.07f, 0, 1}, {0.38f, 1, 1}, {0.6f, 1, 1}, {1, 1, 1}, {1.2f, 1, 1}},
       {{0.56f, 0, 1}, {0.92f, 1, 1}, {1, 1, 1}, {1.1f, 1, 1}, {1.2f, 1, 1}},
       {{0.03f, 0, 1}, {0.32f, 1, 1}, {0.66f, 1, 1}, {1, 0, 1}, {1.2f, 0, 1}},
       {{0.58f, 0, 1}, {1, 0.3f, 1}, {1.3f, 0.2f, 1}, {1.35f, 0.2f, 1}, {1.4f, 0.2f, 1}},
       {{0.42f, 1, 1}, {0.6f, 0.88f, 1}, {0.98f, 0, 1}, {1.1f, 0, 1}, {1.2f, 0, 1}}}},
  {20, {{{0.05f, 0, 1}, {0.39f, 1, 1}, {0.62f, 1.02f, 1}, {1.02f, 0, 1.05f}, {1.25f, 0, 1}},
        {{0.05f, 0, 1}, {0.4f, 1, 1}, {0.6f, 0.92f, 1}, {1.02f, 0, 1.1f}, {1.25f, 0, 1}},
        {{0, 0, 1}, {0.16f, 1, 0.9f}, {0.62f, 1, 1}, {0.96f, 0.1f, 1}, {1.25f, 0, 1}},
        {{0.11f, 0, 1}, {0.41f, 1, 1}, {0.6f, 1, 1}, {1, 1, 1}, {1.2f, 1, 1}},
        {{0.06f, 0, 1}, {0.37f, 1, 1}, {0.6f, 1, 1}, {1, 1, 1}, {1.2f, 1, 1}},
        {{0.6f, 0, 1}, {1, 1, 1.05f}, {1.05f, 1, 1}, {1.1f, 1, 1}, {1.2f, 1, 1}},
        {{0.03f, 0, 1}, {0.3f, 1, 1}, {0.72f, 1, 1}, {1.1f, 0, 1}, {1.3f, 0, 1}},
        {{0.56f, 0, 1}, {1.02f, 0.85f, 1.05f}, {1.36f, 0.6f, 1}, {1.4f, 0.6f, 1}, {1.45f, 0.6f, 1}},
        {{0.42f, 1, 1}, {0.64f, 0.85f, 1}, {1.03f, 0, 1.05f}, {1.1f, 0, 1}, {1.2f, 0, 1}}}},
  {45, {{{0.04f, 0, 1}, {0.38f, 1, 1}, {0.66f, 1.05f, 1}, {1.08f, 0.08f, 1.1f}, {1.35f, 0, 1}},
        {{0.05f, 0, 1}, {0.4f, 1, 1}, {0.62f, 0.95f, 1}, {1.12f, 0, 1.2f}, {1.35f, 0, 1}},
        {{0, 0, 1}, {0.15f, 1, 0.9f}, {0.66f, 1, 1}, {1.02f, 0.1f, 1}, {1.35f, 0, 1}},
        {{0.1f, 0, 1}, {0.41f, 1, 1}, {0.6f, 1, 1}, {1, 1, 1}, {1.2f, 1, 1}},
        {{0.05f, 0, 1}, {0.37f, 1, 1}, {0.6f, 1, 1}, {1, 1, 1}, {1.2f, 1, 1}},
        {{0.64f, 0, 1}, {1.1f, 1, 1.15f}, {1.12f, 1, 1}, {1.15f, 1, 1}, {1.2f, 1, 1}},
        {{0.03f, 0, 1}, {0.28f, 1, 1}, {0.8f, 1, 1}, {1.22f, 0, 1}, {1.4f, 0, 1}},
        {{0.54f, 0, 1}, {1.1f, 1.3f, 1.1f}, {1.48f, 1, 1}, {1.5f, 1, 1}, {1.55f, 1, 1}},
        {{0.42f, 1, 1}, {0.68f, 0.8f, 1}, {1.12f, 0, 1.1f}, {1.15f, 0, 1}, {1.2f, 0, 1}}}},
};

[[nodiscard]] constexpr float minimum_jerk(float t) noexcept { t = std::clamp(t, 0.f, 1.f); return t * t * t * (10 - t * (15 - 6 * t)); }   // vitesse 30 t² (1 − t)² : pic de 1,875 fois la moyenne
[[nodiscard]] inline float sample_lift(const LiftRow (&rows)[3], float kg, LiftChannel channel, float u) noexcept {
  const size_t r = kg > rows[1].kg ? 1 : 0, c = size_t(channel); const float w = std::clamp((kg - rows[r].kg) / (rows[r + 1].kg - rows[r].kg), 0.f, 1.f);
  const auto key = [&](size_t i) { const LiftKey &a = rows[r].k[c][i], &b = rows[r + 1].k[c][i]; return LiftKey{a.u + (b.u - a.u) * w, a.v + (b.v - a.v) * w, a.skew + (b.skew - a.skew) * w}; };
  LiftKey a = key(0); if (u <= a.u) return a.v;
  for (size_t i = 1; i < NB_LIFT_KEYS; ++i) { const LiftKey b = key(i); if (u < b.u) return a.v + (b.v - a.v) * minimum_jerk(std::pow((u - a.u) / (b.u - a.u), b.skew)); a = b; }
  return a.v;
}

// Le geste d'un homme : son horloge suit celle de la simulation (20 pas par seconde) sans en prendre les saccades ; interrompu, il repart d'où il est, sans saut.
struct LiftBlend {
  enum Act : uint8_t { None, Lift, Put, Load, Unload }; Act act = None; bool held = false; float u = 0, kg = 10, seconds = 1.5f, rattrape = 1; std::array<float, NB_LIFT> value{}, ecart{};
  float operator[](LiftChannel c) const noexcept { return value[size_t(c)]; }
  bool prend() const noexcept { return act == Lift || act == Unload; } bool vehicule() const noexcept { return act == Load || act == Unload; }
  // progress : 0 à 1 il ramasse, −1 à 0 il pose, 0 ni l'un ni l'autre ; truck : dans un véhicule ; carries : une caisse dans les bras ; speed : m/s
  void tick(float dt, float progress, bool carries, float weight, float duration, float speed, bool first, bool truck = false, float libres = 1) noexcept {   // libres : part des deux mains disponible ; tant que l'arme les occupe, elles ne prennent pas la caisse
    const Act avant = act; const bool tenait = held; const float av = std::min(1.f, std::fabs(progress)), u0 = u; held = carries && progress <= 0; if (carries) kg = weight;
    const float retient = (prend() || progress > 0) && libres < 0.97f && u0 < LIFT_GRIP ? std::max(0.34f, u0) : 99.f;   // il attend, baissé, d'avoir les deux mains dessus
    if (progress > 0 && progress < 0.005f) { const Act a = truck ? Unload : Lift; act = a; u = 0; seconds = std::max(0.3f, duration); }   // il se prépare : rien ne part encore
    else if (progress != 0) { const Act a = progress > 0 ? truck ? Unload : Lift : truck ? Load : Put; if (act != a || av < u - 0.3f) { act = a; u = av; } else u = std::min(std::min(1.f, retient), u + dt / seconds * std::clamp(1 + 4 * (av + 0.025f / seconds - u), 0.6f, 1.6f)); seconds = std::max(0.3f, duration); }
    else if (act != None) { const bool suite = prend() ? carries && u > 0.02f : u > 0.75f && !carries; u = std::min(std::max(retient, u), u + dt / seconds * (prend() ? 1 + 0.6f * std::clamp((1 - u) * 3, 0.f, 1.f) : speed > 0.4f ? 1.6f : 1.f)); if (!suite || u >= (prend() ? LIFT_END : PUT_END)) act = None; }   // il finit de se rétablir, plus vite s'il repart
    const bool rompu = act != avant || (act == None && held != tenait) || (act != None && u < u0 - 0.2f); rattrape = first ? 1.f : rompu ? 0.f : std::min(1.f, rattrape + dt / 0.35f);
    for (size_t c = 0; c < NB_LIFT; ++c) { const LiftChannel k = LiftChannel(c); const float x = act == Lift ? sample_lift(LIFT_BLEND, kg, k, u) : act == Put ? sample_lift(PUT_BLEND, kg, k, u) : act == Load ? sample_lift(LOAD_BLEND, kg, k, u) : act == Unload ? sample_lift(UNLOAD_BLEND, kg, k, u) : held ? sample_lift(LIFT_BLEND, kg, k, LIFT_END) : k == LiftChannel::Crate ? 1.f : 0.f;
      if (rompu && !first) ecart[c] = value[c] - x; value[c] = x + ecart[c] * (1 - minimum_jerk(rattrape)); }
  }
};
}  // namespace wr::anim

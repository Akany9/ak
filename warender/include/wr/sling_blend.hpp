// sling_blend : tables de fondus pour passer une arme à son épaule par la bretelle, et l'en reprendre. Une ligne par poids, une colonne par partie du corps ; la posture, l'allure et le stress changent l'ampleur et la vitesse.
// Le geste : la main droite mène l'arme par le flanc droit, canon en l'air ; la gauche prend la bretelle, la passe par-dessus la tête, la pose sur l'épaule gauche puis la tire sur la poitrine. La droite glisse de la poignée à la crosse, la pousse dans le dos, et ne lâche qu'une fois l'arme en place : elle ne pivote jamais seule.
// Chaque trajet suit le profil à secousse minimale (voir lift_blend.hpp). Instants, durées et amplitudes DÉCLARÉS : aucun clip local ne montre ce geste. Fonctions pures, sans allocation ; le cœur et l'affichage lisent la même vitesse.
#pragma once
#include <wr/lift_blend.hpp>

namespace wr::anim {
enum class SlingChannel : uint8_t { Weapon, RightArm, LeftArm, Strap, Torso, Shoulder, Head };   // arme (0 en main, 1 au dos), main droite sur l'arme, main gauche sur la bretelle, trajet de la bretelle (0 devant l'arme, 0,5 au-dessus de la tête, 1 sur l'épaule, 1,5 tirée sur la poitrine), buste tourné, épaule haussée, tête baissée
inline constexpr size_t NB_SLING = 7; inline constexpr float SLING_END = 1.3f, SLING_S = 1.5f, UNSLING_S = 1.5f, HOLSTER_S = 0.5f, DRAW_PISTOL_S = 0.45f;   // s, à tempo 1
struct SlingRow { float kg; LiftKey k[NB_SLING][NB_LIFT_KEYS]; };

inline constexpr SlingRow SLING_BLEND[3] = {
  {2.8f, {{{0.06f, 0, 1}, {0.82f, 1, 0.95f}, {0.86f, 1, 1}, {1, 1, 1}, {1.1f, 1, 1}},                   // arme : d'un seul élan
          {{0, 0, 1}, {0.08f, 1, 1}, {0.80f, 1, 1}, {1.06f, 0, 1}, {1.1f, 0, 1}},                        // main droite : elle glisse vers la crosse, la pousse dans le dos et ne lâche qu'arrivée
          {{0, 0, 1}, {0.18f, 1, 1}, {0.74f, 1, 1}, {0.96f, 0, 1}, {1.1f, 0, 1}},                        // main gauche
          {{0.07f, 0, 1}, {0.58f, 1, 1}, {0.63f, 1, 1}, {0.80f, 1.5f, 0.9f}, {1, 1.5f, 1}},              // bretelle
          {{0.02f, 0, 1}, {0.38f, 0.75f, 1}, {0.80f, -0.10f, 1}, {1.05f, 0, 1}, {1.1f, 0, 1}},           // buste
          {{0.40f, 0, 1}, {0.62f, 0.6f, 1}, {0.90f, 0, 1}, {1, 0, 1}, {1.1f, 0, 1}},                     // épaule
          {{0.10f, 0, 1}, {0.34f, 0.9f, 0.9f}, {0.62f, 0, 1}, {1, 0, 1}, {1.1f, 0, 1}}}},                // tête : elle s'efface avant que la bretelle passe
  {4.2f, {{{0.08f, 0, 1}, {0.86f, 1, 1}, {0.92f, 1, 1}, {1, 1, 1}, {1.1f, 1, 1}},
          {{0, 0, 1}, {0.08f, 1, 1}, {0.84f, 1, 1}, {1.10f, 0, 1}, {1.15f, 0, 1}},
          {{0, 0, 1}, {0.21f, 1, 1}, {0.78f, 1, 1}, {1.02f, 0, 1}, {1.1f, 0, 1}},
          {{0.08f, 0, 1}, {0.60f, 1, 1}, {0.66f, 1, 1}, {0.84f, 1.5f, 0.9f}, {1, 1.5f, 1}},
          {{0.02f, 0, 1}, {0.42f, 1, 1}, {0.84f, -0.18f, 1}, {1.12f, 0, 1}, {1.2f, 0, 1}},
          {{0.42f, 0, 1}, {0.68f, 1, 1}, {0.92f, -0.10f, 1}, {1.12f, 0, 1}, {1.2f, 0, 1}},
          {{0.11f, 0, 1}, {0.37f, 1, 0.9f}, {0.66f, 0, 1}, {1, 0, 1}, {1.1f, 0, 1}}}},
  {9.5f, {{{0.14f, 0, 1}, {0.94f, 1, 1.18f}, {0.98f, 1, 1}, {1.05f, 1, 1}, {1.1f, 1, 1}},            // lourde : partie tard, lancée par le buste
          {{0, 0, 1}, {0.08f, 1, 1}, {0.92f, 1, 1}, {1.20f, 0, 1}, {1.25f, 0, 1}},
          {{0, 0, 1}, {0.20f, 1, 1}, {0.82f, 1, 1}, {1, 0, 1}, {1.1f, 0, 1}},
          {{0.10f, 0, 1}, {0.63f, 1, 1}, {0.70f, 1, 1}, {0.88f, 1.5f, 1}, {1, 1.5f, 1}},
          {{0, 0, 1}, {0.13f, -0.35f, 1}, {0.50f, 1.35f, 1}, {0.90f, -0.35f, 1}, {1.25f, 0, 1}},         // il s'arme d'abord dans l'autre sens
          {{0.44f, 0, 1}, {0.74f, 1.5f, 1}, {0.98f, -0.35f, 0.9f}, {1.25f, 0, 1}, {1.3f, 0, 1}},         // et se tasse quand le poids arrive
          {{0.12f, 0, 1}, {0.40f, 1.1f, 0.9f}, {0.70f, 0, 1}, {1, 0, 1}, {1.1f, 0, 1}}}},
};
inline constexpr SlingRow UNSLING_BLEND[3] = {
  {2.8f, {{{0.28f, 1, 1}, {0.90f, 0, 0.92f}, {1, 0, 1}, {1.1f, 0, 1}, {1.2f, 0, 1}},
          {{0.02f, 0, 1}, {0.30f, 1, 1}, {0.90f, 1, 1}, {1.05f, 0, 1}, {1.1f, 0, 1}},
          {{0, 0, 1}, {0.14f, 1, 1}, {0.82f, 1, 1}, {1.06f, 0, 1}, {1.1f, 0, 1}},
          {{0.10f, 1.5f, 1}, {0.86f, 0, 1}, {1, 0, 1}, {1.1f, 0, 1}, {1.2f, 0, 1}},
          {{0.02f, 0, 1}, {0.30f, 0.8f, 1}, {0.95f, 0, 1}, {1.1f, 0, 1}, {1.2f, 0, 1}},
          {{0.12f, 0, 1}, {0.32f, 0.6f, 1}, {0.60f, 0, 1}, {1, 0, 1}, {1.1f, 0, 1}},
          {{0.18f, 0, 1}, {0.42f, 0.9f, 1}, {0.68f, 0, 1}, {1, 0, 1}, {1.1f, 0, 1}}}},
  {4.2f, {{{0.31f, 1, 1}, {0.96f, 0, 1}, {1, 0, 1}, {1.1f, 0, 1}, {1.2f, 0, 1}},
          {{0.02f, 0, 1}, {0.33f, 1, 1}, {0.96f, 1, 1}, {1.1f, 0, 1}, {1.2f, 0, 1}},
          {{0, 0, 1}, {0.19f, 1, 1}, {0.86f, 1, 1}, {1.1f, 0, 1}, {1.15f, 0, 1}},
          {{0.09f, 1.5f, 1}, {0.94f, 0, 1}, {1, 0, 1}, {1.1f, 0, 1}, {1.2f, 0, 1}},
          {{0.02f, 0, 1}, {0.34f, 1, 1}, {0.90f, -0.08f, 1}, {1.1f, 0, 1}, {1.2f, 0, 1}},
          {{0.14f, 0, 1}, {0.36f, 1, 1}, {0.64f, 0, 1}, {1, 0, 1}, {1.1f, 0, 1}},
          {{0.20f, 0, 1}, {0.45f, 1, 1}, {0.72f, 0, 1}, {1, 0, 1}, {1.1f, 0, 1}}}},
  {9.5f, {{{0.35f, 1, 1}, {1.04f, 0, 1.15f}, {1.08f, 0, 1}, {1.15f, 0, 1}, {1.2f, 0, 1}},
          {{0.02f, 0, 1}, {0.37f, 1, 1}, {1.04f, 1, 1}, {1.16f, 0, 1}, {1.2f, 0, 1}},
          {{0, 0, 1}, {0.17f, 1, 1}, {0.90f, 1, 1}, {1.14f, 0, 1}, {1.2f, 0, 1}},
          {{0.13f, 1.5f, 1}, {0.94f, 0, 1}, {1, 0, 1}, {1.1f, 0, 1}, {1.2f, 0, 1}},
          {{0.02f, 0, 1}, {0.40f, 1.35f, 1}, {0.98f, -0.25f, 1}, {1.25f, 0, 1}, {1.3f, 0, 1}},
          {{0.14f, 0, 1}, {0.40f, 1.5f, 1}, {0.70f, 0, 1}, {1, 0, 1}, {1.1f, 0, 1}},
          {{0.22f, 0, 1}, {0.49f, 1.1f, 1}, {0.76f, 0, 1}, {1, 0, 1}, {1.1f, 0, 1}}}},
};
// Arme de poing : la main droite l'accompagne jusqu'à l'étui, ou va l'y prendre. Rien pour la gauche.
inline constexpr SlingRow HOLSTER_BLEND = {1, {{{0.04f, 0, 1}, {0.80f, 1, 1}, {0.9f, 1, 1}, {1, 1, 1}, {1.1f, 1, 1}}, {{0, 0, 1}, {0.05f, 1, 1}, {0.86f, 1, 1}, {1.2f, 0, 1}, {1.3f, 0, 1}}, {}, {}, {{0, 0, 1}, {0.6f, 0.2f, 1}, {1.1f, 0, 1}, {1.2f, 0, 1}, {1.3f, 0, 1}}, {}, {{0.05f, 0, 1}, {0.55f, 0.5f, 1}, {0.95f, 0, 1}, {1.1f, 0, 1}, {1.2f, 0, 1}}}};
inline constexpr SlingRow DRAW_BLEND = {1, {{{0.38f, 1, 1}, {1, 0, 0.9f}, {1.1f, 0, 1}, {1.2f, 0, 1}, {1.3f, 0, 1}}, {{0, 0, 1}, {0.36f, 1, 0.9f}, {1, 1, 1}, {1.15f, 0, 1}, {1.3f, 0, 1}}, {}, {}, {{0, 0, 1}, {0.4f, 0.2f, 1}, {0.9f, 0, 1}, {1, 0, 1}, {1.1f, 0, 1}}, {}, {}}};

// Dans quelles conditions il le fait. alert : aux aguets ; quick : bretelle à dégrafage rapide ; crouch, prone : 0 à 1.
struct SlingContext { float speed = 0, stress = 0, crouch = 0, prone = 0; bool alert = true, quick = false; };
struct SlingStyle { float tempo, loft, wide, twist, dip; };                    // durée ; hauteur de la main au-dessus de la tête ; écart de l'arme au flanc ; buste ; tête
inline constexpr SlingStyle SLING_STAND{1, 1, 1, 1, 1}, SLING_CALM{1.25f, 1.05f, 0.95f, 0.8f, 0.8f}, SLING_RUN{1.12f, 0.8f, 0.9f, 0.55f, 0.8f}, SLING_CROUCH{1.08f, 0.85f, 1.1f, 0.85f, 1.15f}, SLING_PRONE{1.35f, 0.15f, 1.35f, 1.5f, 0.4f}, SLING_STRESS{0.8f, 0.7f, 1.1f, 1.25f, 1.35f};   // couché : la bretelle rase la tête et il roule sur le côté ; sous le feu : vite, bas, plus brusque
[[nodiscard]] constexpr SlingStyle mix_style(const SlingStyle& a, const SlingStyle& b, float w) noexcept { w = std::clamp(w, 0.f, 1.f); return {a.tempo + (b.tempo - a.tempo) * w, a.loft + (b.loft - a.loft) * w, a.wide + (b.wide - a.wide) * w, a.twist + (b.twist - a.twist) * w, a.dip + (b.dip - a.dip) * w}; }
[[nodiscard]] constexpr SlingStyle scale_style(const SlingStyle& a, const SlingStyle& b, float w) noexcept { const SlingStyle k = mix_style(SLING_STAND, b, w); return {a.tempo * k.tempo, a.loft * k.loft, a.wide * k.wide, a.twist * k.twist, a.dip * k.dip}; }
[[nodiscard]] constexpr SlingStyle style_of(const SlingContext& c) noexcept {   // les conditions se composent : accroupi sous le feu, il fait les deux
  SlingStyle s = c.alert ? SLING_STAND : mix_style(SLING_CALM, SLING_STAND, c.stress * 2 + c.speed * 0.25f); s = scale_style(s, SLING_STRESS, c.stress); s = scale_style(s, SLING_RUN, (c.speed - 1.5f) / 2.5f); s = scale_style(s, SLING_CROUCH, c.crouch * (1 - c.prone)); return scale_style(s, SLING_PRONE, c.prone);
}
// Facteur de durée, 1 : debout, aux aguets, fusil ordinaire. Une arme de poing pèse trop peu pour compter (kg <= 0).
[[nodiscard]] constexpr float sling_tempo(const SlingContext& c, float kg) noexcept { return style_of(c).tempo * (kg > 0 ? std::clamp(1 + 0.045f * (kg - 4.2f), 0.88f, 1.35f) : 1.f); }

[[nodiscard]] inline float sample_sling(bool to_back, bool pistol, float kg, SlingChannel channel, float u, float stress = 0) noexcept {
  const SlingRow* R = to_back ? SLING_BLEND : UNSLING_BLEND; const size_t r = kg > R[1].kg ? 1 : 0, c = size_t(channel); const SlingRow &x = pistol ? (to_back ? HOLSTER_BLEND : DRAW_BLEND) : R[r], &y = pistol ? x : R[r + 1]; const float w = pistol ? 0.f : std::clamp((kg - x.kg) / (y.kg - x.kg), 0.f, 1.f), vif = 1 - 0.18f * std::clamp(stress, 0.f, 1.f);   // stress : l'effort part plus tôt dans chaque trajet
  const auto key = [&](size_t i) { const LiftKey &a = x.k[c][i], &b = y.k[c][i]; return LiftKey{a.u + (b.u - a.u) * w, a.v + (b.v - a.v) * w, (a.skew + (b.skew - a.skew) * w) * vif}; };
  LiftKey a = key(0); if (u <= a.u) return a.v;
  for (size_t i = 1; i < NB_LIFT_KEYS; ++i) { const LiftKey b = key(i); if (b.u <= a.u) break; if (u < b.u) return a.v + (b.v - a.v) * minimum_jerk(std::pow((u - a.u) / (b.u - a.u), b.skew)); a = b; }
  return a.v;
}

// Une arme et sa bretelle : où elle en est, entre la main et l'épaule. Coupé en route, il repart de là où est l'arme, sans saut.
struct SlingBlend {
  int id = -1; bool pistol = false, back = false, moving = false; float u = 0, seconds = 1, kg = 4.2f, stress = 0, rattrape = 1, hate = 0; std::array<float, NB_SLING> value{}, ecart{};
  float operator[](SlingChannel c) const noexcept { return value[size_t(c)]; }
  float at(SlingChannel c, float x) const noexcept { return sample_sling(back, pistol, kg, c, hate > 0 && back && !pistol && x > 0.08f ? 0.08f + (x - 0.08f) * (c == SlingChannel::RightArm ? 1 + 1.2f * hate : c == SlingChannel::Weapon ? 1 + 0.3f * hate : 1.f) : x, stress); }   // hate : la main droite est attendue à l'étui, elle lance l'arme et la lâche ; la gauche et la bretelle finissent
  void rest(int weapon, bool is_pistol, float weight, bool on_back) noexcept { *this = {}; id = weapon; pistol = is_pistol; kg = weight; back = on_back; value[0] = on_back ? 1.f : 0.f; value[size_t(SlingChannel::Strap)] = on_back && !is_pistol ? 1.5f : 0.f; }
  void go(bool to_back, float duration, float nerves, float hurry = 0) noexcept {
    hate = hurry;
    const float w = value[0]; back = to_back; seconds = std::max(0.15f, duration); stress = nerves; u = 0; moving = true;
    for (float x = 0, best = 0.02f; x <= 1; x += 0.02f) if (const float d = std::fabs(at(SlingChannel::Weapon, x) - w); d < best - 1e-4f && w > 0.02f && w < 0.98f) { best = d; u = x; }   // à mi-chemin : le même endroit sur le trajet du retour
    rattrape = 0; for (size_t c = 0; c < NB_SLING; ++c) ecart[c] = value[c] - at(SlingChannel(c), u);
  }
  void tick(float dt, float speed = 1) noexcept {
    if (!moving) return; u += dt / seconds * speed; rattrape = std::min(1.f, rattrape + dt / std::min(0.4f, seconds * 0.6f)); for (size_t c = 0; c < NB_SLING; ++c) value[c] = at(SlingChannel(c), u) + ecart[c] * (1 - minimum_jerk(rattrape));
    if (u >= SLING_END && rattrape >= 1) rest(id, pistol, kg, back);
  }
};
}  // namespace wr::anim

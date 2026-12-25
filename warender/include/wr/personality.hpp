// personality : le tempérament d'un PNJ. Cinq curseurs par archétype, puis un léger bruit tiré de sa graine : deux fusiliers disciplinés ne réagissent ni au même instant ni avec le même cran.
// Un octet suffit à la recette d'un personnage (l'indice de l'archétype) ; rien ici n'est tiré au hasard en cours de partie. Valeurs DÉCLARÉES.
#pragma once
#include <algorithm>
#include <array>
#include <cstdint>

namespace wr::ai {
struct PersonalityProfile { float bravery = 0.5f, aggression = 0.5f, cover_affinity = 0.5f, panic_threshold = 0.5f, alert_radius = 0.5f; };   // 0 à 1 ; tout à 0,5 : le comportement de base
enum class Archetype : uint8_t { Neutral, FearfulCivilian, CuriousCivilian, BoldCivilian, GreenMilitia, SteadyRifleman, CarefulSniper, Officer, HeavyAssault, Count };
constexpr std::array<PersonalityProfile, size_t(Archetype::Count)> PROFILES{{
  {}, {0.12f, 0.05f, 0.70f, 0.15f, 0.75f}, {0.45f, 0.10f, 0.35f, 0.55f, 0.60f}, {0.80f, 0.30f, 0.30f, 0.85f, 0.45f},
  {0.28f, 0.60f, 0.35f, 0.35f, 0.40f}, {0.62f, 0.50f, 0.65f, 0.70f, 0.55f}, {0.50f, 0.20f, 0.95f, 0.65f, 0.95f}, {0.75f, 0.45f, 0.60f, 0.80f, 0.85f}, {0.88f, 0.92f, 0.25f, 0.90f, 0.40f}}};
constexpr std::array<const char*, size_t(Archetype::Count)> PROFILE_NAMES{"neutre", "civil craintif", "civil curieux", "civil téméraire", "milicien novice", "fusilier discipliné", "sniper prudent", "officier coordinateur", "lourd agressif"};

struct Traits : PersonalityProfile { float reaction = 1; Archetype kind = Archetype::Neutral;   // reaction : facteur du temps de réaction
  [[nodiscard]] constexpr float nerve(float at0, float at1) const noexcept { return at0 + (at1 - at0) * bravery; }
  [[nodiscard]] constexpr float drive(float at0, float at1) const noexcept { return at0 + (at1 - at0) * aggression; }
  [[nodiscard]] constexpr float care(float at0, float at1) const noexcept { return at0 + (at1 - at0) * cover_affinity; }
  [[nodiscard]] constexpr float senses(float at0, float at1) const noexcept { return at0 + (at1 - at0) * alert_radius; }
  [[nodiscard]] constexpr float panic_at() const noexcept { return 0.60f + 0.30f * panic_threshold; } };                       // 0,60 à 0,90 : au-delà il panique
[[nodiscard]] constexpr float grain(uint32_t seed, uint32_t salt) noexcept { uint32_t g = (seed + salt * 0x9e3779b9u) * 0x85ebca6bu; g ^= g >> 15; g *= 0xc2b2ae35u; g ^= g >> 16; return float(g % 2001u) / 1000.f - 1.f; }   // −1 à 1
[[nodiscard]] constexpr Traits personal(Archetype a, uint32_t recipe_id) noexcept { Traits t; static_cast<PersonalityProfile&>(t) = PROFILES[size_t(a) % PROFILES.size()]; t.kind = a; if (a == Archetype::Neutral) return t;
  const auto n = [&](float& v, uint32_t s, float w) { v = std::clamp(v + grain(recipe_id, s) * w, 0.f, 1.f); }; n(t.bravery, 1, 0.10f); n(t.aggression, 2, 0.05f); n(t.cover_affinity, 3, 0.05f); n(t.panic_threshold, 4, 0.08f); n(t.alert_radius, 5, 0.05f);
  t.reaction = std::clamp(1.25f - 0.35f * t.alert_radius - 0.15f * t.bravery + 0.15f * grain(recipe_id, 6), 0.7f, 1.5f); return t; }
[[nodiscard]] constexpr Archetype civilian(uint32_t seed) noexcept { const float g = grain(seed, 11); return g < -0.1f ? Archetype::FearfulCivilian : g < 0.76f ? Archetype::CuriousCivilian : Archetype::BoldCivilian; }   // 45 %, 43 %, 12 %
static_assert(personal(Archetype::HeavyAssault, 7).aggression > personal(Archetype::CarefulSniper, 7).aggression && personal(Archetype::SteadyRifleman, 3).reaction == personal(Archetype::SteadyRifleman, 3).reaction);

// Les quatre niveaux d'un civil, d'après sa panique de 0 à 1
enum class Panic : uint8_t { Calm, Watchful, Alarmed, Panicked };
[[nodiscard]] constexpr Panic panic_level(float p, const Traits& t) noexcept { return p >= t.panic_at() ? Panic::Panicked : p >= 0.45f ? Panic::Alarmed : p >= 0.20f ? Panic::Watchful : Panic::Calm; }
// L'état de blessure, d'après ce que le jeu tient déjà (jambe, bras, vie : 0 à 1)
enum class Injury : uint8_t { None, Limping, Crawling, ArmHit, Grave };
[[nodiscard]] constexpr Injury injury_state(float leg, float arm, float health) noexcept { return health < 0.25f ? Injury::Grave : leg > 0.75f ? Injury::Crawling : arm > 0.65f ? Injury::ArmHit : leg > 0.15f ? Injury::Limping : Injury::None; }
[[nodiscard]] constexpr float gait_scale(Injury i, float leg) noexcept { return i == Injury::Crawling ? 0.12f : 1.f - 0.9f * std::clamp(leg, 0.f, 0.75f); }   // part de l'allure voulue : ramper à 0,5 m/s, boiter bas à 1,5 m/s au plus (DÉCLARÉ)
enum class Relation : uint8_t { Hostile, Neutral, Allied };
[[nodiscard]] constexpr Relation relation(bool war, float goodwill) noexcept { return war ? Relation::Hostile : goodwill >= 50.f ? Relation::Allied : Relation::Neutral; }   // goodwill : −100 à 100, la diplomatie du jeu
}  // namespace wr::ai

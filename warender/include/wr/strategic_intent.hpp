// strategic_intent : attaquer ou se défendre, et avec combien. Règles pures ; seuils et poids DÉCLARÉS. Le jeu fournit ce que ce camp SAIT, pas la vérité.
#pragma once
#include <algorithm>
#include <cstdint>

namespace wr::strat {
enum class Posture : uint8_t { Defend, Attack };
struct FrontPicture { float men = 0, enemy_known = 0, supply = 1, ammo = 1, morale = 0.85f, aggressiveness = 0.5f, prudence = 0.5f; int own_sectors = 1, threatened = 0; };
struct Intent { Posture posture = Posture::Defend; float attack = 0, defend = 0; };
inline constexpr float POSTURE_HYSTERESIS = 0.08f, ASSAULT_RATIO = 1.5f, HOME_RESERVE = 1.f / 3;   // on n'attaque pas à moins de 1,5 contre 1, ni sans garder un tiers chez soi

[[nodiscard]] constexpr float fullness(float v, float low, float high) noexcept { return std::clamp((v - low) / (high - low), 0.f, 1.f); }
[[nodiscard]] constexpr Intent resolve_posture(const FrontPicture& p, Posture current) noexcept {
  const float r = p.men / std::max(4.f, p.enemy_known), means = std::min(fullness(p.supply, 0.2f, 0.6f), fullness(p.ammo, 0.2f, 0.6f)), menace = float(p.threatened) / float(std::max(1, p.own_sectors));
  Intent i; i.attack = p.aggressiveness * (2 * r / (1 + r)) * means * (0.5f + 0.5f * p.morale); i.defend = 0.5f * p.prudence + 0.5f * menace + 0.3f * (1 - means);
  i.posture = i.attack > i.defend + (current == Posture::Attack ? -POSTURE_HYSTERESIS : POSTURE_HYSTERESIS) ? Posture::Attack : Posture::Defend; return i;
}
// Intérêt d'un secteur ennemi : ce qu'il contient, moins ceux qui le tiennent et la distance.
[[nodiscard]] constexpr float target_value(int infrastructures, bool was_ours, float enemy_known, float distance_m) noexcept { return 1.f + float(infrastructures) + (was_ours ? 2.f : 0.f) - enemy_known / 6 - distance_m / 600; }
[[nodiscard]] constexpr bool enough_to_assault(float men, float enemy_known) noexcept { return men >= ASSAULT_RATIO * std::max(4.f, enemy_known) - 0.01f; }
}  // namespace wr::strat

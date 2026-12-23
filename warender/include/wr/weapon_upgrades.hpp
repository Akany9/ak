// weapon_upgrades : paliers d'amélioration d'une arme (0 à 3), payés en pièces d'arme. Note de conception de l'utilisateur ; tout est DÉCLARÉ.
#pragma once
#include <algorithm>
#include <cstdint>

namespace wr::inv {
struct WeaponUpgradeLevels { uint8_t capacity_lvl = 0, recoil_lvl = 0, reload_lvl = 0, damage_lvl = 0; bool optic_mounted = false; [[nodiscard]] int packed() const noexcept { return capacity_lvl | recoil_lvl << 2 | reload_lvl << 4 | damage_lvl << 6 | int(optic_mounted) << 8; } };
enum class UpgradeKind : uint8_t { Capacity, Recoil, Reload, Damage };
inline constexpr int NB_UPGRADES = 4, UPGRADE_MAX = 3;
struct EffectiveWeaponStats { float damage, recoil, reload_s; int mag_capacity; };
[[nodiscard]] constexpr EffectiveWeaponStats compute_effective_stats(float damage, float recoil, float reload_s, int mag, const WeaponUpgradeLevels& u) noexcept {
  return {damage * (1.f + 0.05f * u.damage_lvl), recoil * (1.f - 0.10f * u.recoil_lvl), reload_s * (1.f - 0.08f * u.reload_lvl), mag <= 1 ? mag : std::max(mag + int(u.capacity_lvl > 0), int(float(mag) * (1.f + 0.10f * u.capacity_lvl) + 0.5f))};   // un coup unique le reste ; sinon le premier palier donne au moins une cartouche
}
[[nodiscard]] constexpr int upgrade_part_cost(int lvl) noexcept { return lvl == 0 ? 15 : lvl == 1 ? 30 : lvl == 2 ? 50 : 0; }
[[nodiscard]] constexpr uint8_t& level_of(WeaponUpgradeLevels& u, UpgradeKind k) noexcept { return k == UpgradeKind::Capacity ? u.capacity_lvl : k == UpgradeKind::Recoil ? u.recoil_lvl : k == UpgradeKind::Reload ? u.reload_lvl : u.damage_lvl; }
}  // namespace wr::inv

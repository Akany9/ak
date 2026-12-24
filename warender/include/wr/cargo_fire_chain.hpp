// cargo_fire_chain : incendie de la cargaison, explosion retardée, et ce que deviennent les armes et les munitions. Squelette de l'utilisateur, dans sa version corrigée :
// les munitions explosives sautent, les cartouches restent intactes, les armes survivent noircies, le carburant brûle.
#pragma once
#include <cstdint>

namespace wr::veh {
enum class LootDamageClass : uint8_t { Firearm, ExplosiveMunition, NonExplosiveAmmo, FlammableCargo };
struct ItemFate { float condition_01 = 1; bool fire_damaged = false, usable = true; };
[[nodiscard]] constexpr ItemFate explosion_fate(LootDamageClass c, float condition, float blast_01) noexcept {
  switch (c) {
    case LootDamageClass::NonExplosiveAmmo: return {condition, false, true};
    case LootDamageClass::ExplosiveMunition: return {0, true, false};
    case LootDamageClass::FlammableCargo: return {0, true, false};
    default: { const float q = condition - (0.35f + 0.35f * blast_01); return {q < 0.12f ? 0.12f : q, true, true}; } }   // jamais tout à fait détruite : elle tire encore, et s'enraye
}
struct CargoFireState {
  static constexpr float kFuse = 4.5f; float intensity_01 = 0, scorch_01 = 0, cook_off_s = kFuse; bool burning = false, detonated = false;   // intensity : flammes ; scorch : tôle noircie, reste après le feu
  void ignite() noexcept { if (!burning && !detonated) { burning = true; cook_off_s = kFuse; } }
  // vrai au moment exact où la cargaison saute
  [[nodiscard]] bool update(bool explosive_on_board, float dt) noexcept {
    if (!burning || detonated) return false; intensity_01 = intensity_01 + dt * 0.25f > 1 ? 1 : intensity_01 + dt * 0.25f; scorch_01 = scorch_01 + dt * 0.12f > 1 ? 1 : scorch_01 + dt * 0.12f;
    if (!explosive_on_board || (cook_off_s -= dt) > 0) return false; detonated = true; scorch_01 = 1; return true;
  }
};
}  // namespace wr::veh

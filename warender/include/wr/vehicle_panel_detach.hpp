// vehicle_panel_detach : ce que les armes font aux pièces amovibles. Squelette de l'utilisateur, adapté : les rangs sont ceux des pièces du jeu (pare-chocs, capot, coffre, portes).
#pragma once
#include <array>
#include <cstddef>
#include <cstdint>

namespace wr::veh {
enum class DetachablePart : uint8_t { BumperFront, BumperRear, Hood, TrunkOrGate, DoorFL, DoorFR, DoorRL, DoorRR, Count };
enum class PartState : uint8_t { Attached, Loose, Detached };                  // tenue ; charnière touchée, elle bâille ; arrachée
enum class WeaponHitType : uint8_t { PistolOrSMG, RifleOrLMG, Shotgun, Explosive };
[[nodiscard]] constexpr float panel_mult(WeaponHitType w) noexcept { return w == WeaponHitType::PistolOrSMG ? 0.35f : w == WeaponHitType::RifleOrLMG ? 1.f : w == WeaponHitType::Shotgun ? 1.65f : 3.5f; }
[[nodiscard]] constexpr WeaponHitType hit_type(bool explosive, int pellets, bool sidearm, float penetration_mm) noexcept { return explosive ? WeaponHitType::Explosive : pellets > 1 ? WeaponHitType::Shotgun : sidearm || penetration_mm < 10 ? WeaponHitType::PistolOrSMG : WeaponHitType::RifleOrLMG; }
struct PanelHealth { float hp = 1; PartState state = PartState::Attached; };
struct BulletDecal { float p[3]{}, n[3]{}, radius = 0; };                      // repère du véhicule
struct VehicleBodyPanels {
  static constexpr size_t kMaxDecals = 32; std::array<PanelHealth, size_t(DetachablePart::Count)> parts{}; std::array<BulletDecal, kMaxDecals> decals{}; uint32_t shots = 0;   // shots : total ; au 33e, le plus ancien est écrasé
  void add_decal(const BulletDecal& d) noexcept { decals[shots++ % kMaxDecals] = d; }
  [[nodiscard]] size_t decal_count() const noexcept { return shots < kMaxDecals ? shots : kMaxDecals; }
  // vrai si la pièce vient de se détacher ; `loosened` : elle vient de commencer à bâiller
  [[nodiscard]] bool apply_weapon_hit(DetachablePart part, WeaponHitType w, float base, bool* loosened = nullptr) noexcept {
    PanelHealth& p = parts[size_t(part)]; if (p.state == PartState::Detached) return false; p.hp -= base * panel_mult(w); if (p.hp <= 0) { p.hp = 0; p.state = PartState::Detached; return true; }
    if (p.hp < 0.45f && p.state == PartState::Attached) { p.state = PartState::Loose; if (loosened) *loosened = true; } return false;
  }
};
}  // namespace wr::veh

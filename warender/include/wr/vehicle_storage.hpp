// vehicle_storage : places et coffre d'un véhicule comme râteliers d'armes physiques. Squelette de l'utilisateur, adapté : ici −1 veut dire « vide » (0 est une vraie arme),
// et une arme garde son chargeur, sa réserve et son état. Aucune fonction ne perd ni ne double une arme : ou tout passe, ou rien ne bouge.
#pragma once
#include <array>
#include <cstdint>
#include "inventory_rig.hpp"

namespace wr::inv {
enum class VehicleSlotKind : uint8_t { UnoccupiedSeat, TrunkOrBed };           // siège libre : à portée de main depuis l'intérieur, visible ; coffre ou benne : de l'extérieur, caché
struct VehicleWeaponSlot { VehicleSlotKind kind = VehicleSlotKind::UnoccupiedSeat; int32_t weapon_id = -1; uint16_t ammo = 0; bool occupied_by_pax = false; int32_t reserve = 0; float condition = 1.f, weight_kg = 0; };
struct VehicleStorage {
  uint8_t seat_slots_total = 0;                                                // sièges où l'on peut poser une arme, 4 au plus ; deux-roues : 0
  float max_cargo_kg = 0, current_cargo_kg = 0; std::array<VehicleWeaponSlot, 4> seat_weapons{}, trunk_weapons{};
  VehicleStorage() { for (auto& s : trunk_weapons) s.kind = VehicleSlotKind::TrunkOrBed; }
  [[nodiscard]] bool can_seat_passenger(size_t i) const { return i < seat_slots_total && !seat_weapons[i].occupied_by_pax && seat_weapons[i].weapon_id < 0; }
};
enum class SeatResult : uint8_t { SeatedEmpty, SeatedMovedWeaponToTrunk, BlockedInvalidSeat, BlockedAlreadyOccupied, BlockedTrunkFull };
// S'asseoir où une arme est posée : elle passe au coffre s'il y a la place et le poids, sinon on ne s'assied pas.
[[nodiscard]] inline SeatResult try_seat_passenger(VehicleStorage& v, size_t seat) {
  if (seat >= v.seat_slots_total) return SeatResult::BlockedInvalidSeat; VehicleWeaponSlot& s = v.seat_weapons[seat]; if (s.occupied_by_pax) return SeatResult::BlockedAlreadyOccupied;
  if (s.weapon_id < 0) { s.occupied_by_pax = true; return SeatResult::SeatedEmpty; } if (v.current_cargo_kg + s.weight_kg > v.max_cargo_kg) return SeatResult::BlockedTrunkFull;
  for (VehicleWeaponSlot& t : v.trunk_weapons) if (t.weapon_id < 0) { t = s; t.kind = VehicleSlotKind::TrunkOrBed; t.occupied_by_pax = false; v.current_cargo_kg += s.weight_kg; s = {}; s.occupied_by_pax = true; return SeatResult::SeatedMovedWeaponToTrunk; }
  return SeatResult::BlockedTrunkFull;
}
inline void vacate_seat(VehicleStorage& v, size_t seat) { if (seat < v.seat_weapons.size()) v.seat_weapons[seat].occupied_by_pax = false; }
enum class TransferResult : uint8_t { Success, InvalidSlot, SeatOccupiedByPassenger, Overweight, SourceEmpty, TargetOccupied };
struct TransferRequest { uint8_t soldier_weapon_idx = 0; VehicleSlotKind target_kind = VehicleSlotKind::TrunkOrBed; uint8_t vehicle_slot_idx = 0; float weapon_weight_kg = 0; bool soldier_to_vehicle = true; };
[[nodiscard]] inline TransferResult transfer_weapon(SoldierLoadout& l, int32_t& soldier_reserve, VehicleStorage& v, const TransferRequest& r) {   // seul le coffre a une limite de poids
  const bool siege = r.target_kind == VehicleSlotKind::UnoccupiedSeat; if (r.soldier_weapon_idx >= l.weapons.size() || r.vehicle_slot_idx >= (siege ? size_t(v.seat_slots_total) : v.trunk_weapons.size())) return TransferResult::InvalidSlot;
  WeaponRigSlot& w = l.weapons[r.soldier_weapon_idx]; VehicleWeaponSlot& s = siege ? v.seat_weapons[r.vehicle_slot_idx] : v.trunk_weapons[r.vehicle_slot_idx]; if (siege && s.occupied_by_pax) return TransferResult::SeatOccupiedByPassenger;
  if (r.soldier_to_vehicle) {
    if (w.weapon_id < 0) return TransferResult::SourceEmpty; if (s.weapon_id >= 0) return TransferResult::TargetOccupied; if (!siege && v.current_cargo_kg + r.weapon_weight_kg > v.max_cargo_kg) return TransferResult::Overweight;
    s.weapon_id = w.weapon_id; s.ammo = w.ammo_in_mag; s.reserve = soldier_reserve; s.condition = w.condition; s.weight_kg = r.weapon_weight_kg; const EquipAnchor a = w.anchor; w = {}; w.anchor = a; soldier_reserve = 0; if (!siege) v.current_cargo_kg += r.weapon_weight_kg;
  } else {
    if (s.weapon_id < 0) return TransferResult::SourceEmpty; if (w.weapon_id >= 0) return TransferResult::TargetOccupied; w.weapon_id = s.weapon_id; w.ammo_in_mag = s.ammo; w.condition = s.condition; soldier_reserve = s.reserve;
    if (!siege) v.current_cargo_kg = std::max(0.f, v.current_cargo_kg - s.weight_kg); const VehicleSlotKind k = s.kind; s = {}; s.kind = k;
  }
  weigh(l); return TransferResult::Success;
}
}  // namespace wr::inv

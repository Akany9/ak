// inventory_rig : ce qu'un soldat porte, où, combien de temps il faut pour l'atteindre et ce que ça pèse. Note de conception de l'utilisateur ; durées, masses et effets DÉCLARÉS.
#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <vector>

namespace wr::inv {
enum class CarryContainer : uint8_t { Pocket, Satchel, Backpack };
enum class EquipAnchor : uint8_t { HandRight, HolsterRight, BackSlingLeft, BackSlingRight };
enum class ItemKind : uint8_t { Empty = 0, AmmoBox, MedBandage, MedKit, RationPack, OpticSight, WeaponPart, Cloth, Alcohol, SmokeMix, Powder, Food, Molotov, SmokeGrenade, AmmoBox762x39, AmmoBox9x19, Count };
[[nodiscard]] constexpr bool is_loose(ItemKind k) noexcept { return k >= ItemKind::WeaponPart && k <= ItemKind::Food; }   // en vrac : pèse, mais ne prend pas de place comptée ; LOOSE_CAP de chaque
inline constexpr int LOOSE_CAP = 99;
struct WeaponAttachmentMask { uint8_t flags = 0; };                            // bit 0 optique, 1 poignée, 2 chargeur étendu, 3 sangle rapide
struct WeaponRigSlot { int32_t weapon_id = -1; EquipAnchor anchor = EquipAnchor::BackSlingLeft; uint16_t ammo_in_mag = 0; float condition = 1.0f; WeaponAttachmentMask attachments; };
struct InventoryItem { ItemKind kind = ItemKind::Empty; CarryContainer container = CarryContainer::Pocket; uint8_t quantity = 0; float weight_kg = 0.1f; };
struct SoldierLoadout {
  std::array<WeaponRigSlot, 4> weapons{}; std::vector<InventoryItem> items;    // 0 : arme longue A, 1 : arme longue B, 2 : arme de poing, 3 : libre
  uint8_t pocket_cap = 4, satchel_cap = 8, backpack_cap = 16; float health = 1.0f, max_health = 1.0f, hunger_ration = 1.0f, total_weight = 0.0f; std::array<float, 4> weapon_kg{};   // poids propre d'une arme lourde ; 0 : poids ordinaire
};

struct ItemRule { CarryContainer container; float weight_kg, use_s; };          // use_s : une fois l'objet en main
[[nodiscard]] constexpr ItemRule rule_of(ItemKind k) noexcept {
  switch (k) { case ItemKind::AmmoBox: return {CarryContainer::Satchel, 0.9f, 1.5f}; case ItemKind::MedBandage: return {CarryContainer::Pocket, 0.1f, 2.5f}; case ItemKind::MedKit: return {CarryContainer::Backpack, 1.2f, 6.f};
    case ItemKind::RationPack: return {CarryContainer::Satchel, 0.6f, 4.f}; case ItemKind::OpticSight: return {CarryContainer::Backpack, 0.5f, 3.f}; case ItemKind::WeaponPart: return {CarryContainer::Backpack, 0.03f, 3.f};
    case ItemKind::Cloth: return {CarryContainer::Backpack, 0.05f, 1.f}; case ItemKind::Alcohol: return {CarryContainer::Backpack, 0.25f, 1.f}; case ItemKind::SmokeMix: return {CarryContainer::Backpack, 0.15f, 1.f}; case ItemKind::Powder: return {CarryContainer::Backpack, 0.1f, 1.f}; case ItemKind::Food: return {CarryContainer::Backpack, 0.2f, 1.f};
    case ItemKind::Molotov: return {CarryContainer::Satchel, 0.8f, 1.f}; case ItemKind::SmokeGrenade: return {CarryContainer::Satchel, 0.6f, 1.f}; case ItemKind::AmmoBox762x39: return {CarryContainer::Satchel, 1.0f, 1.5f}; case ItemKind::AmmoBox9x19: return {CarryContainer::Satchel, 0.7f, 1.5f}; default: return {CarryContainer::Pocket, 0.f, 0.f}; }
}
struct AccessRule { float reach_s, speed; bool crouched, interruptible; };      // poche : en marchant ; sacoche : ralentit ; sac à dos : accroupi, arrêté, et un choc interrompt
[[nodiscard]] constexpr AccessRule access_of(CarryContainer c) noexcept { return c == CarryContainer::Pocket ? AccessRule{0.4f, 0.8f, false, false} : c == CarryContainer::Satchel ? AccessRule{1.0f, 0.45f, false, false} : AccessRule{2.2f, 0.f, true, true}; }
[[nodiscard]] constexpr float use_time(ItemKind k) noexcept { return access_of(rule_of(k).container).reach_s + rule_of(k).use_s; }

[[nodiscard]] inline int capacity(const SoldierLoadout& l, CarryContainer c) { return c == CarryContainer::Pocket ? l.pocket_cap : c == CarryContainer::Satchel ? l.satchel_cap : l.backpack_cap; }
[[nodiscard]] inline int carried(const SoldierLoadout& l, CarryContainer c) { int n = 0; for (const InventoryItem& i : l.items) if (i.container == c && !is_loose(i.kind)) n += i.quantity; return n; }
[[nodiscard]] inline int count(const SoldierLoadout& l, ItemKind k) { int n = 0; for (const InventoryItem& i : l.items) if (i.kind == k) n += i.quantity; return n; }
[[nodiscard]] constexpr float weapon_weight(EquipAnchor a) noexcept { return a == EquipAnchor::HolsterRight ? 1.0f : 4.2f; }   // kg, chargeur compris
inline void weigh(SoldierLoadout& l) { float w = 0; for (const InventoryItem& i : l.items) w += i.weight_kg * float(i.quantity); for (size_t k = 0; k < l.weapons.size(); ++k) if (l.weapons[k].weapon_id >= 0) w += l.weapon_kg[k] > 0 ? l.weapon_kg[k] : weapon_weight(k == 2 ? EquipAnchor::HolsterRight : EquipAnchor::BackSlingLeft); l.total_weight = w; }
inline int store(SoldierLoadout& l, ItemKind k, int n) {                       // ce qui a pu entrer
  if (k == ItemKind::Empty || n <= 0) return 0; const ItemRule r = rule_of(k); n = std::min(n, is_loose(k) ? LOOSE_CAP - count(l, k) : capacity(l, r.container) - carried(l, r.container)); if (n <= 0) return 0;
  for (InventoryItem& i : l.items) if (i.kind == k) { i.quantity = uint8_t(i.quantity + n); weigh(l); return n; } l.items.push_back({k, r.container, uint8_t(n), r.weight_kg}); weigh(l); return n;
}
inline bool take(SoldierLoadout& l, ItemKind k) { for (size_t i = 0; i < l.items.size(); ++i) if (l.items[i].kind == k && l.items[i].quantity) { if (!--l.items[i].quantity) l.items.erase(l.items.begin() + long(i)); weigh(l); return true; } return false; }
// vitesse : pleine jusqu'à 8 kg portés, −25 % au plus à 28 kg ; la faim n'enlève que 15 %, et ne tue pas
[[nodiscard]] constexpr float speed_factor(float weight_kg, float hunger) noexcept { return (1.f - 0.25f * std::clamp((weight_kg - 8.f) / 20.f, 0.f, 1.f)) * (hunger < 0.25f ? 0.85f + 0.6f * std::max(0.f, hunger) : 1.f); }
[[nodiscard]] constexpr float draw_time(EquipAnchor a, WeaponAttachmentMask m) noexcept { return a == EquipAnchor::HolsterRight ? 0.55f : (m.flags & 8) ? 0.75f : 1.2f; }

// Ce qu'un soldat de l'IA fait de son équipement : une seule décision à la fois, sans tirage au sort. Seuils DÉCLARÉS.
enum class KitAction : uint8_t { None, DrawSidearm, BackToLong, Bandage };
inline constexpr float ARM_DROP = 0.65f;   // blessure du bras au-delà de laquelle on lâche l'arme longue (DÉCLARÉ)
struct KitView { float arm = 0;
  bool sidearm_out = false, jammed = false, enemy_visible = false, in_fight = false, covered = false; int mag = 0, reserve = 0, other_mag = 0, other_reserve = 0, bandages = 0;   // mag, reserve : arme en main ; other : l'autre
  float enemy_m = 1e9f, reload_s = 0, health = 1, wound = 0, stress = 0;       // wound : la pire des blessures aux membres
};
inline constexpr float SIDEARM_M = 15.f, PATCH_CALM = 0.65f, PATCH_FIGHT = 0.5f, PATCH_WOUND = 0.3f, PATCH_STRESS = 0.5f;
[[nodiscard]] constexpr KitAction decide_kit(const KitView& v) noexcept {
  const bool vide = v.mag <= 0 || v.jammed, sec = v.mag <= 0 && v.reserve <= 0, autre = v.other_mag + v.other_reserve > 0;
  if (!v.sidearm_out && autre && v.other_mag > 0 && v.arm > ARM_DROP && v.in_fight) return KitAction::DrawSidearm;   // le bras ne tient plus une arme longue : elle pend à la bretelle, il finit au pistolet
  if (!v.sidearm_out && autre && vide && (sec || (v.enemy_visible && v.enemy_m < SIDEARM_M && v.reload_s > draw_time(EquipAnchor::HolsterRight, {})))) return KitAction::DrawSidearm;   // de près, dégainer va plus vite que recharger
  if (v.sidearm_out && autre && (v.arm <= ARM_DROP || sec) && (sec || !v.enemy_visible)) return KitAction::BackToLong;
  const bool blesse = v.health < (v.in_fight ? PATCH_FIGHT : PATCH_CALM) || v.wound > PATCH_WOUND;
  if (v.bandages > 0 && blesse && !v.enemy_visible && (!v.in_fight || (v.covered && v.stress < PATCH_STRESS))) return KitAction::Bandage;
  return KitAction::None;
}
}  // namespace wr::inv

// crafting : fabriquer sur le terrain, accroupi, sac ouvert, en temps réel (d'après la note de l'utilisateur, inspirée de The Last of Us). Quantités et durées DÉCLARÉES.
#pragma once
#include <array>
#include <string_view>
#include "inventory_rig.hpp"

namespace wr::inv {
struct Ingredient { ItemKind kind = ItemKind::Empty; uint8_t n = 0; };
struct CraftingRecipe { std::string_view id, name; ItemKind out; uint8_t qty; float craft_s; std::array<Ingredient, 3> needs; };
inline constexpr std::array<CraftingRecipe, 7> RECIPES = {{
    {"MedBandage", "Bandage", ItemKind::MedBandage, 1, 2.5f, {{{ItemKind::Cloth, 1}, {ItemKind::Alcohol, 1}, {}}}},
    {"MedKit", "Trousse de soins", ItemKind::MedKit, 1, 6.f, {{{ItemKind::MedBandage, 1}, {ItemKind::Cloth, 2}, {ItemKind::Alcohol, 2}}}},
    {"Molotov", "Cocktail Molotov", ItemKind::Molotov, 1, 3.f, {{{ItemKind::Cloth, 1}, {ItemKind::Alcohol, 2}, {}}}},
    {"SmokeGrenade", "Grenade fumigène", ItemKind::SmokeGrenade, 1, 3.5f, {{{ItemKind::SmokeMix, 2}, {ItemKind::WeaponPart, 2}, {}}}},
    {"RationPack", "Ration", ItemKind::RationPack, 1, 4.f, {{{ItemKind::Food, 2}, {}, {}}}},
    {"AmmoBox_762x39", "Cartouches 7,62 x 39", ItemKind::AmmoBox762x39, 1, 5.f, {{{ItemKind::Powder, 2}, {ItemKind::WeaponPart, 4}, {}}}},
    {"AmmoBox_9x19", "Cartouches 9 x 19", ItemKind::AmmoBox9x19, 1, 4.f, {{{ItemKind::Powder, 1}, {ItemKind::WeaponPart, 3}, {}}}},
}};
enum class CraftRefusal : uint8_t { None, Unknown, MissingIngredient, NoRoom };
[[nodiscard]] inline CraftRefusal can_craft(const SoldierLoadout& l, int r) {
  if (r < 0 || size_t(r) >= RECIPES.size()) return CraftRefusal::Unknown; const CraftingRecipe& q = RECIPES[size_t(r)]; for (const Ingredient& i : q.needs) if (i.n && count(l, i.kind) < i.n) return CraftRefusal::MissingIngredient;
  int freed = 0; for (const Ingredient& i : q.needs) if (i.n && !is_loose(i.kind) && rule_of(i.kind).container == rule_of(q.out).container) freed += i.n;
  return carried(l, rule_of(q.out).container) - freed + q.qty > capacity(l, rule_of(q.out).container) ? CraftRefusal::NoRoom : CraftRefusal::None;
}
inline bool craft(SoldierLoadout& l, int r) {                                  // les ingrédients ne partent qu'à la fin : interrompu, on ne perd rien
  if (can_craft(l, r) != CraftRefusal::None) return false; const CraftingRecipe& q = RECIPES[size_t(r)]; for (const Ingredient& i : q.needs) for (int k = 0; k < i.n; ++k) take(l, i.kind); return store(l, q.out, q.qty) == q.qty;
}
// Ce qu'on trouve sur un mort : toujours la même chose sur le même homme
struct Loot { int cloth, alcohol, powder, mix, food, parts; };
[[nodiscard]] constexpr Loot loot_of(int id) noexcept { const unsigned h = unsigned(id) * 2654435761u; return {1 + int(h >> 5 & 1), int(h >> 9 & 1), int(h >> 13 & 1) + 1, int((h >> 17 & 3) == 0), int((h >> 21 & 3) == 1), 3 + int(h >> 25 & 7)}; }
}  // namespace wr::inv

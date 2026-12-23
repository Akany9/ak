// cargo_manifest : ce que transporte un véhicule, en lots, sans allocation. Squelette de l'utilisateur, complété : retrait, contrebande, inflammables.
#pragma once
#include <algorithm>
#include <array>
#include <cstdint>

namespace wr::econ {
enum class CommodityId : uint16_t { None = 0, FuelDrum200L = 1, CoffeeCocoaSack = 2, TimberLogs = 3, CopperIngotCrate = 4, RiceMaizeSack = 5, MedicalCrate = 6, CementPallet = 7, CorrugatedIron = 8, AmmoCrate762 = 9, WeaponPartsCrate = 10, ExplosivesBox = 11, RoughDiamondsCase = 12, Count = 13 };
enum class Province : uint8_t { Port, Mining, Rural, Frontline, Count };
struct CommodityDef { CommodityId id = CommodityId::None; float unit_weight_kg = 0, base_value_1987 = 0; bool flammable = false, contraband = false; std::array<float, 4> demand{1, 1, 1, 1}; };   // demand : par Province
struct CargoLot { CommodityId id = CommodityId::None; uint16_t quantity = 0; };
struct CargoManifest {
  std::array<CargoLot, 8> lots{}; float total_weight_kg = 0, total_value = 0;
  // Refuse si le poids dépasse ou s'il n'y a plus de lot libre ; dans ce cas rien ne change.
  [[nodiscard]] bool try_add_lot(const CommodityDef& d, uint16_t qty, float max_cargo_kg, float regional_demand_mult) noexcept {
    if (d.id == CommodityId::None || !qty) return false; const float w = d.unit_weight_kg * float(qty); if (total_weight_kg + w > max_cargo_kg + 0.01f) return false; CargoLot* but = nullptr;
    for (CargoLot& l : lots) if (l.id == d.id) { but = &l; break; } if (!but) for (CargoLot& l : lots) if (l.id == CommodityId::None) { but = &l; break; } if (!but || int(but->quantity) + qty > 65535) return false;
    but->id = d.id; but->quantity = uint16_t(but->quantity + qty); total_weight_kg += w; total_value += d.base_value_1987 * float(qty) * regional_demand_mult; return true;
  }
  [[nodiscard]] uint16_t remove(const CommodityDef& d, uint16_t qty) noexcept {   // rend ce qui est vraiment parti ; la valeur baisse au prorata
    for (CargoLot& l : lots) if (l.id == d.id && l.quantity) { const uint16_t n = std::min(qty, l.quantity); const float w = d.unit_weight_kg * float(n), part = total_weight_kg > 0 ? d.base_value_1987 * float(n) : 0; l.quantity = uint16_t(l.quantity - n); if (!l.quantity) l = {}; total_weight_kg = std::max(0.f, total_weight_kg - w); total_value = std::max(0.f, total_value - part); if (empty()) total_weight_kg = total_value = 0; return n; }
    return 0;
  }
  [[nodiscard]] uint16_t count(CommodityId id) const noexcept { for (const CargoLot& l : lots) if (l.id == id) return l.quantity; return 0; }
  [[nodiscard]] bool empty() const noexcept { for (const CargoLot& l : lots) if (l.quantity) return false; return true; }
};
}  // namespace wr::econ

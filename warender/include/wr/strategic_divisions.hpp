// strategic_divisions : divisions et itinéraires chaînés de la couche stratégique. Données et règles pures ; le jeu fournit la carte et exécute la marche.
#pragma once
#include <algorithm>
#include <cstdint>
#include <vector>

namespace wr::strat {
enum class UnitBranch : uint8_t { Infantry, Mechanized, Armor, AirForce, Navy, ArtilleryStrike, LogisticsSupply };
enum DomainFlags : uint8_t { Road = 1 << 0, Offroad = 1 << 1, Air = 1 << 2, Sea = 1 << 3, HeavyBridge = 1 << 4 };

struct GpsWaypoint { uint32_t sector_id = 0; float x = 0, z = 0; float eta_s = 0; bool attack_move = false; };   // eta_s : depuis l'étape précédente
struct StrategicDivision {
  uint32_t id = 0; uint8_t faction = 0; UnitBranch branch = UnitBranch::Infantry; uint8_t allowed_domains = Road | Offroad;
  float speed_mps = 1.4f, radar_sig = 0.15f, supply_ratio = 1, fuel_ratio = 1, ammo_ratio = 1, morale = 0.85f;
  uint32_t home_base_id = 0; std::vector<GpsWaypoint> gps_route;
};
struct TargetedBombardment { uint32_t source_unit_id = 0, target_sector = 0; float target_x = 0, target_z = 0, impact_eta_s = 0, blast_radius_m = 25, morale_shock = 0.25f, infra_damage = 0.30f; };

struct CorridorEdge { int a = -1, b = -1; float length_m = 0; uint8_t domains = Road; bool bridge = false, cut = false; };
[[nodiscard]] constexpr uint8_t domains_of(UnitBranch b) noexcept {
  switch (b) { case UnitBranch::Infantry: return Road | Offroad; case UnitBranch::Mechanized: return Road | Offroad; case UnitBranch::Armor: return Road | Offroad | HeavyBridge;
    case UnitBranch::AirForce: return Air; case UnitBranch::Navy: return Sea; case UnitBranch::LogisticsSupply: return Road; default: return 0; }
}
[[nodiscard]] constexpr bool traversable(UnitBranch b, uint8_t allowed, const CorridorEdge& e) noexcept {   // un pont provisoire porte tout sauf les chars
  return !e.cut && (allowed & e.domains & (Road | Offroad | Air | Sea)) && (b != UnitBranch::Armor || !e.bridge || (e.domains & HeavyBridge));
}
[[nodiscard]] constexpr float offroad_factor(UnitBranch b) noexcept { return b == UnitBranch::Infantry ? 0.8f : 0.45f; }   // DÉCLARÉ : part de la vitesse sur route
[[nodiscard]] constexpr float travel_time(const CorridorEdge& e, UnitBranch b, float speed_mps, float damage_ratio, float supply_ratio) noexcept {   // s ; ruines et ventre vide ralentissent (DÉCLARÉ)
  const float v = std::max(0.1f, speed_mps) * ((e.domains & Offroad) && !(e.domains & Road) ? offroad_factor(b) : 1.f) * (supply_ratio < 0.3f ? 0.75f : 1.f); return e.length_m / v * (1 + std::clamp(damage_ratio, 0.f, 1.f));
}
[[nodiscard]] constexpr float morale_cap(float supply_ratio) noexcept { return std::clamp(0.45f + 1.1f * supply_ratio, 0.45f, 1.f); }          // plein effet sous 50 % de ravitaillement
}  // namespace wr::strat

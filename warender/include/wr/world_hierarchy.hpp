// world_hierarchy : région > province > ville > QG > clan. Logique pure, sans échelle : aucune distance, aucun mètre. Note de conception de l'utilisateur ; poids DÉCLARÉS.
// La vraie carte n'aura qu'à fournir (x, z) → province_id ; aujourd'hui, c'est Strategie::secteurDe.
#pragma once
#include <algorithm>
#include <cstdint>
#include <vector>

namespace wr::strat {
inline constexpr uint16_t NO_CLAN = 0xffff; inline constexpr uint32_t NO_ID = 0xffffffffu;
struct ClanProfile { uint16_t clan_id = 0; uint8_t parent_faction = 0; float loyalty = 0.80f; uint8_t hostility_level = 0; };   // sous 0,35 : bascule, insurrection
struct Headquarters { uint32_t hq_id = 0, city_id = 0; uint16_t clan_id = 0; float x = 0, y = 0, z = 0; bool has_radio_relay = true, is_captured = false; };   // relais : les ordres arrivent plus vite autour
struct CityNode { uint32_t city_id = 0, province_id = 0; uint8_t infra_mask = 0; uint32_t main_hq_id = NO_ID; };
struct ProvinceZone { uint32_t province_id = 0; uint16_t region_id = 0, dominant_clan_id = NO_CLAN; uint8_t owner_faction = 255; float morale = 0.85f, supply_level = 1.0f, damage_ratio = 0.0f; std::vector<uint32_t> city_ids, neighbor_provinces; };
struct RegionDef { uint16_t region_id = 0; float tension = 0.25f; std::vector<uint32_t> province_ids; };

inline constexpr float LOYALTY_BREAK = 0.35f, LOYALTY_RISE = 0.01f, LOYALTY_FALL = 0.02f;     // par heure de jeu
inline constexpr float HQ_LOYALTY = 0.15f, HQ_MORALE = 0.15f, HQ_NEIGHBOR_MORALE = 0.05f, HQ_STRESS = 0.25f, RELAY_DELAY = 0.6f;

struct HqLoss { uint16_t clan = NO_CLAN; uint32_t province = NO_ID; std::vector<uint32_t> shaken; bool broke = false; };   // shaken : provinces voisines du même clan ; broke : la loyauté vient de passer sous le seuil
struct WorldHierarchy {
  std::vector<ClanProfile> clans; std::vector<Headquarters> hqs; std::vector<CityNode> cities; std::vector<ProvinceZone> provinces; std::vector<RegionDef> regions;

  [[nodiscard]] bool rebelling(uint16_t clan) const { return clan < clans.size() && clans[clan].loyalty < LOYALTY_BREAK; }
  [[nodiscard]] bool relay(uint32_t province, uint16_t clan) const {           // un relais du clan dans la province ou à côté
    for (const Headquarters& h : hqs) { if (h.clan_id != clan || !h.has_radio_relay || h.is_captured || h.city_id >= cities.size()) continue; const uint32_t p = cities[h.city_id].province_id; if (p == province) return true; if (province < provinces.size()) for (uint32_t v : provinces[province].neighbor_provinces) if (v == p) return true; }
    return false;
  }
  [[nodiscard]] float radio_factor(uint32_t province, uint16_t clan) const { return relay(province, clan) ? RELAY_DELAY : 1.f; }
  // Un QG tombe : le clan perd confiance, sa province et les voisines vacillent. Le jeu répercute sur le stress des escouades.
  HqLoss capture_hq(uint32_t hq) {
    HqLoss r; if (hq >= hqs.size() || hqs[hq].is_captured) return r; Headquarters& h = hqs[hq]; h.is_captured = true; r.clan = h.clan_id; r.province = h.city_id < cities.size() ? cities[h.city_id].province_id : NO_ID; if (r.clan >= clans.size()) return r;
    ClanProfile& c = clans[r.clan]; const float before = c.loyalty; c.loyalty = std::max(0.f, before - HQ_LOYALTY); c.hostility_level = uint8_t(std::min(255, c.hostility_level + 1)); r.broke = before >= LOYALTY_BREAK && c.loyalty < LOYALTY_BREAK; if (r.province >= provinces.size()) return r;
    ProvinceZone& p = provinces[r.province]; p.morale = std::max(0.f, p.morale - HQ_MORALE); for (uint32_t v : p.neighbor_provinces) if (v < provinces.size() && provinces[v].dominant_clan_id == r.clan) { provinces[v].morale = std::max(0.f, provinces[v].morale - HQ_NEIGHBOR_MORALE); r.shaken.push_back(v); }
    if (p.region_id < regions.size()) regions[p.region_id].tension = std::min(1.f, regions[p.region_id].tension + 0.2f); return r;
  }
  // La loyauté suit le moral des provinces du clan et la solidité de sa faction. Vrai si elle vient de passer sous le seuil.
  bool update_loyalty(uint16_t clan, float faction_stability, float hours) {
    if (clan >= clans.size()) return false; float s = 0; int n = 0; for (const ProvinceZone& p : provinces) if (p.dominant_clan_id == clan) { s += p.morale; ++n; } ClanProfile& c = clans[clan];
    const float target = n ? 0.6f * s / float(n) + 0.4f * std::clamp(faction_stability, 0.f, 1.f) : 0.f, before = c.loyalty; c.loyalty = std::clamp(before + std::clamp(target - before, -LOYALTY_FALL * hours, LOYALTY_RISE * hours), 0.f, 1.f); return before >= LOYALTY_BREAK && c.loyalty < LOYALTY_BREAK;   // sans terre, il se défait
  }
  void update_tension(float hours) { for (RegionDef& r : regions) { int faibles = 0; for (uint32_t p : r.province_ids) if (p < provinces.size()) faibles += provinces[p].morale < LOYALTY_BREAK; const float target = std::min(1.f, 0.25f + 0.75f * float(faibles) / float(std::max<size_t>(1, r.province_ids.size()))); r.tension += std::clamp(target - r.tension, -0.02f * hours, 0.05f * hours); } }
};
}  // namespace wr::strat

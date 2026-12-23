// Hiérarchie du monde (wr/world_hierarchy.hpp) branchée sur le jeu : une province = un secteur, avec une ville ; un clan par faction ; une région par clan de départ (DÉCLARÉ).
// Les secteurs restent la seule source : propriétaire, moral, ravitaillement sont recopiés ici, et seul le moral perdu avec un QG leur revient.
#include <algorithm>
#include "g1/ia_escouade.hpp"
#include "g1/monde.hpp"
#include "g1/strategie.hpp"

namespace g1 {
using namespace wr::strat;
void Strategie::batirHierarchie() {
  WorldHierarchy& H = hierarchie; H = {}; qg_.clear(); for (size_t f = 0; f < nf; ++f) { ClanProfile c; c.clan_id = uint16_t(f); c.parent_faction = uint8_t(f); H.clans.push_back(c); }
  for (size_t k = 0; k < secteurs.size(); ++k) { ProvinceZone p; p.province_id = uint32_t(k); p.city_ids = {uint32_t(k)}; for (int v : voisins[k]) p.neighbor_provinces.push_back(uint32_t(v)); H.provinces.push_back(p); CityNode c; c.city_id = c.province_id = uint32_t(k); H.cities.push_back(c); }
  copierProvinces(); for (auto& p : H.provinces) { uint16_t r = 0; while (r < H.regions.size() && H.provinces[H.regions[r].province_ids[0]].dominant_clan_id != p.dominant_clan_id) ++r; if (r == H.regions.size()) { RegionDef d; d.region_id = r; H.regions.push_back(d); } p.region_id = r; H.regions[r].province_ids.push_back(p.province_id); }
  for (size_t i = 0; i < m_.structures.size(); ++i) { const Structure& s = m_.structures[i]; const int k = secteurDe(s.c.x, s.c.z); if (s.c.role != Role::QG || s.c.faction < 0 || k < 0) continue; Headquarters h; h.hq_id = uint32_t(H.hqs.size()); h.city_id = uint32_t(k); h.clan_id = uint16_t(s.c.faction); h.x = float(s.c.x); h.z = float(s.c.z); h.has_radio_relay = s.etat < 2; H.cities[size_t(k)].main_hq_id = h.hq_id; H.hqs.push_back(h); qg_.push_back(int(i)); }
}
void Strategie::copierProvinces() { for (size_t k = 0; k < secteurs.size() && k < hierarchie.provinces.size(); ++k) { const StrategicSector& s = secteurs[k].s; ProvinceZone& p = hierarchie.provinces[k]; p.owner_faction = s.owner_faction; p.dominant_clan_id = s.owner_faction == NO_OWNER ? NO_CLAN : uint16_t(s.owner_faction); p.morale = s.morale; p.supply_level = s.supply_level; p.damage_ratio = s.damage_ratio; hierarchie.cities[k].infra_mask = s.infra_mask; } }
void Strategie::suivreHierarchie(double h) {
  WorldHierarchy& H = hierarchie; copierProvinces(); const auto romp = [&](int f) { evenement("\"clan\",\"nature\":\"bascule\",\"faction\":" + std::to_string(f)); };
  for (size_t i = 0; i < H.hqs.size(); ++i) { Headquarters& q = H.hqs[i]; const Structure& s = m_.structures[size_t(qg_[i])]; q.has_radio_relay = s.etat < 2; const bool pris = s.c.faction != int(q.clan_id), rase = s.etat == 2 && !q.is_captured; if (!pris && !rase) continue;
    if (!q.is_captured) { const HqLoss r = H.capture_hq(uint32_t(i)); if (r.clan != NO_CLAN) { std::vector<char> ou(secteurs.size(), 0); const auto rendre = [&](uint32_t p) { if (p >= secteurs.size()) return; ou[p] = 1; secteurs[p].s.morale = std::min(secteurs[p].s.morale, H.provinces[p].morale); }; rendre(r.province); for (uint32_t v : r.shaken) rendre(v);
        if (m_.ia) m_.ia->ebranler(int(r.clan), ou, HQ_STRESS); evenement("\"clan\",\"nature\":\"qg_perdu\",\"faction\":" + std::to_string(r.clan) + ",\"secteur\":" + std::to_string(int(r.province))); if (r.broke) romp(int(r.clan)); } }
    if (pris) { q.clan_id = uint16_t(std::max(0, s.c.faction)); q.is_captured = s.c.faction < 0 || s.etat == 2; } }
  for (size_t f = 0; f < nf; ++f) { bool terre = false; for (auto& p : H.provinces) terre |= p.dominant_clan_id == f; if (!terre && m_.factions[f].unitesVivantes == 0) continue; if (H.update_loyalty(uint16_t(f), m_.factions[f].stabilite, float(h))) romp(int(f));
    if (!H.rebelling(uint16_t(f))) continue; int pire = -1; for (size_t k = 0; k < secteurs.size(); ++k) if (secteurs[k].s.owner_faction == f && (pire < 0 || secteurs[k].s.morale < secteurs[size_t(pire)].s.morale)) pire = int(k);   // la révolte part de la province la plus à bout
    if (pire < 0 || m_.rng.unif() >= (LOYALTY_BREAK - H.clans[f].loyalty) * 0.1f * float(h)) continue; std::vector<int> z; for (size_t s = 0; s < m_.structures.size(); ++s) { const Structure& t = m_.structures[s]; if (t.c.role == Role::Residentiel && t.c.faction == int(f) && secteurDe(t.c.x, t.c.z) == pire) z.push_back(int(s)); } m_.soulever(int(f), z); }
  H.update_tension(float(h));
}
}  // namespace g1

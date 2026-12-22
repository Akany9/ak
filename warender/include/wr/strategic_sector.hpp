// Couche 4 (stratégie), types et règles de calcul : provinces, infrastructures, détection, escalade. Aucun état, aucune horloge,
// aucune allocation : le jeu appelle ces fonctions à 0,2 ou 0,5 Hz (voir coeur/src/strategie.cpp).
// Squelette fourni pour le projet (« wr_ai/strategic_sector.hpp ») : les noms et les valeurs par défaut sont les siens ; NavalBase est
// ajouté parce que le même document demande une base navale. Tous les réglages sont DÉCLARÉS, dans coeur/data/reglages.json.
#pragma once
#include <algorithm>
#include <cstdint>

namespace wr::strat {

enum class InfraFlags : uint8_t { None = 0, Barracks = 1 << 0, ArmorPlant = 1 << 1, Airfield = 1 << 2, SupplyDepot = 1 << 3, RadarStation = 1 << 4, NavalBase = 1 << 5 };
constexpr uint8_t bit(InfraFlags f) { return uint8_t(f); }
constexpr bool has(uint8_t mask, InfraFlags f) { return (mask & uint8_t(f)) != 0; }

enum class DetectionState : uint8_t { Unseen, RadarBlip, Identified };   // hors de portée ; point inconnu ; vu directement
enum class StrikeKind : uint8_t { Artillery, CruiseMissile, CBRN };      // escalade : conventionnel, lourd, CBRN
enum TreatyFlags : uint8_t { NoTreaty = 0, Alliance = 1, Transit = 2, Embargo = 4 };
constexpr uint8_t NO_OWNER = 255;

struct StrategicSector {
  uint32_t id = 0; uint8_t owner_faction = 0; uint8_t infra_mask = 0;    // InfraFlags
  float morale = 0.85f;            // [0..1] : résistance au stress
  float supply_level = 1.0f;       // [0..1] : munitions locales et accès au ravitaillement
  float damage_ratio = 0.0f;       // [0..1] : part du bâti détruite depuis le début
  bool is_contested = false;
  bool insurgency_risk = false;    // vrai si morale < seuil (0,35)
};
struct ContactSignature { float radar_range_km = 0.0f, visual_range_m = 0.0f, noise_level = 0.5f; DetectionState state = DetectionState::Unseen; };

struct SectorRules {
  float base = 0.4f, base_moral = 0.6f;                                  // moral d'équilibre : base + base_moral × moral de la faction
  float supply = 0.35f, damage = 0.4f, presence = 0.2f;                  // ce que coûtent au plus la pénurie, les ruines, l'ennemi
  float rise = 0.02f, fall = 0.05f;                                      // par heure de jeu
  float insurgency = 0.35f, full_production = 0.6f;                      // seuils de moral
  float garrison_min = 0.25f, garrison_full = 0.85f;                     // plafond du moral des soldats : à moral nul ; moral à partir duquel il n'y a plus de plafond
};

inline float u01(float v) { return std::clamp(v, 0.0f, 1.0f); }
// moral vers lequel tend un secteur ; ennemis : part d'hostiles parmi les combattants présents
inline float moraleTarget(const StrategicSector& s, float factionMorale, float hostiles, const SectorRules& r) {
  return u01(r.base + r.base_moral * u01(factionMorale) - r.supply * (1 - s.supply_level) - r.damage * s.damage_ratio - r.presence * u01(hostiles));
}
inline void updateMorale(StrategicSector& s, float target, float hours, const SectorRules& r) {
  const float d = target - s.morale, pas = (d < 0 ? r.fall : r.rise) * hours; s.morale = u01(s.morale + std::clamp(d, -pas, pas)); s.insurgency_risk = s.morale < r.insurgency;
}
inline void shock(StrategicSector& s, float loss, const SectorRules& r) { s.morale = u01(s.morale - loss); s.insurgency_risk = s.morale < r.insurgency; }
// production locale, de 0 à 1
inline float production(const StrategicSector& s, const SectorRules& r) { return u01(s.morale / r.full_production) * (0.4f + 0.6f * s.supply_level); }
// plafond du moral individuel d'une garnison (AgentStress) : dans un secteur à bout, les mêmes pertes la font décrocher plus tôt
inline float garrisonMorale(const StrategicSector& s, const SectorRules& r) { return r.garrison_min + (1 - r.garrison_min) * u01(s.morale / r.garrison_full); }
// état d'un contact : à vue s'il est à portée d'œil et visible ; sinon, au radar, un point sans identité
inline DetectionState detect(const ContactSignature& c, float visualDist, float visualLimit, bool lineOfSight, float radarDist, float radarLimit) {
  if (lineOfSight && visualDist <= std::min(c.visual_range_m, visualLimit)) return DetectionState::Identified;
  return radarDist <= std::min(c.radar_range_km * 1000, radarLimit) ? DetectionState::RadarBlip : DetectionState::Unseen;
}

}  // namespace wr::strat

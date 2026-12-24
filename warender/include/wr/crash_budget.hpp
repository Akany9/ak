// crash_budget : file fixe entre le moteur physique, qui dit où et avec quelle force ça frappe, et la logique de dégâts, qui décide des conséquences. Squelette de l'utilisateur, complété : aucune allocation.
// Quand la file est pleine, le choc le plus faible cède sa place : un gros choc arrivé en dernier n'est jamais perdu.
#pragma once
#include <array>
#include <cstddef>
#include <cstdint>

namespace wr::veh {
enum class ImpactZone : uint8_t { Front, Rear, Left, Right, Roof, Underbody, Count };
// n : direction locale de l'obstacle vers le véhicule (x gauche, y haut, z avant)
[[nodiscard]] constexpr ImpactZone zone_of(float nx, float ny, float nz) noexcept {
  const float ax = nx < 0 ? -nx : nx, ay = ny < 0 ? -ny : ny, az = nz < 0 ? -nz : nz;
  if (az >= ax && az >= ay) return nz < 0 ? ImpactZone::Front : ImpactZone::Rear; if (ax >= ay) return nx < 0 ? ImpactZone::Left : ImpactZone::Right; return ny < 0 ? ImpactZone::Roof : ImpactZone::Underbody;
}
struct CrashEvent {
  int32_t vehicle_id = -1, other_id = -1, structure = -1; ImpactZone zone = ImpactZone::Front;   // other_id : autre véhicule ; structure : boîte du décor ; −1 : aucun
  float dv = 0, closing = 0, depth = 0; bool yields = false; float p[3]{}, n[3]{}, half = 0.5f;                                   // m/s perdus si rien ne cède, m/s de rapprochement, m de recouvrement ; yields : la tôle cède, le moteur physique laisse passer ce contact ; point et direction dans le repère du véhicule ; demi-largeur touchée
};
struct CrashEventQueue {
  static constexpr size_t kMaxEvents = 8; static constexpr float kMinClosing = 3.5f, kCooldown = 0.15f;   // sous 3,5 m/s : ignoré ; s entre deux chocs d'un même véhicule
  std::array<CrashEvent, kMaxEvents> events{}; uint8_t count = 0;
  void push(const CrashEvent& e) noexcept {
    if (e.closing < kMinClosing) return; for (size_t i = 0; i < count; ++i) if (events[i].vehicle_id == e.vehicle_id && events[i].other_id == e.other_id && events[i].structure == e.structure) { if (e.dv > events[i].dv) events[i] = e; return; }   // un seul par paire et par pas : le plus fort
    if (count < kMaxEvents) { events[count++] = e; return; } size_t f = 0; for (size_t i = 1; i < count; ++i) if (events[i].dv < events[f].dv) f = i; if (events[f].dv < e.dv) events[f] = e;
  }
  void clear() noexcept { count = 0; }
};
}  // namespace wr::veh

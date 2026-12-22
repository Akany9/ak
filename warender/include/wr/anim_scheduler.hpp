// anim_scheduler : qui peut couper quoi. Note de conception de l'utilisateur ; fonctions pures, partagées par le cœur (règles) et l'affichage (clips).
#pragma once
#include <cstdint>
#include <wr/contextual_blend.hpp>

namespace wr::anim {
enum class AnimPriority : uint8_t { Locomotion, Pivot, UpperLayer, Contextual, Terminal };
struct ActiveClipState { uint32_t clip_id = 0; AnimPriority priority = AnimPriority::Locomotion; float norm_time = 0, cancel_window_from = 0; bool foot_left_planted = false; };
struct AnimRequest { uint32_t clip_id = 0; ClipSource source = ClipSource::PES; Stance state = Stance::Calm; AnimPriority priority = AnimPriority::Locomotion; bool force_cut = false; };

// La note fait attendre la fenêtre d'annulation même à une demande plus prioritaire ; son tableau dit que le rang 3 coupe 0, 1 et 2. On suit le tableau.
[[nodiscard]] constexpr bool can_preempt(const ActiveClipState& c, const AnimRequest& r) noexcept {
  if (r.force_cut || r.priority == AnimPriority::Terminal) return true;
  if (c.priority == AnimPriority::Terminal) return false;                       // on n'interrompt ni une mort ni une chute
  return r.priority > c.priority || c.norm_time >= c.cancel_window_from;
}

// Franchissement d'un appui de 1 m. MESURÉ sur les deux clips de Watch Dogs 2 : distances du corps à l'obstacle, instant où il est dessus, pied reposé.
struct VaultTiming { float duration_s, over, cancel_from; };
inline constexpr float VAULT_BEFORE_M = 1.40f, VAULT_AFTER_M = 1.56f, VAULT_HEIGHT_M = 1.0f;
inline constexpr VaultTiming VAULT_STAND{38 / 30.f, 22.6f / 38, 34 / 38.f}, VAULT_RUN{32 / 30.f, 16.6f / 32, 28 / 32.f};   // images 50 à 88 (arrêt), 38 à 70 (trot)
}  // namespace wr::anim

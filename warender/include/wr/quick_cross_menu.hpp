// quick_cross_menu : menu en croix. Horizontal : armes ; vertical : objets. Temps réel, jamais bloquant : une pression choisit, un appui tenu équipe ou utilise. Aucun affichage ici.
#pragma once
#include <algorithm>
#include <cstdint>

namespace wr::ui {
enum class CrossAxis : uint8_t { None, HorizontalWeapons, VerticalItems };
enum class CrossKey : uint8_t { None, Left, Right, Up, Down };
struct QuickCrossState { bool is_open = false; CrossAxis active_axis = CrossAxis::None; uint8_t selected_weapon = 0, selected_item = 0; float hold_swap_timer = 0.0f, auto_close_s = 0.0f; bool fired = false; CrossKey held = CrossKey::None; };
inline constexpr float CROSS_HOLD_S = 0.25f, CROSS_CLOSE_S = 2.0f; inline constexpr uint8_t CROSS_WEAPONS = 3, CROSS_ITEMS = 4;   // longue A, longue B, poing ; soin, ration, grenade, radio
struct CrossAction { CrossAxis axis = CrossAxis::None; uint8_t index = 0; };    // None : rien à faire

[[nodiscard]] inline CrossAction update_cross(QuickCrossState& s, CrossKey key, float dt) noexcept {
  dt = std::max(0.f, dt); CrossAction r;
  if (key != CrossKey::None && key != s.held) {                                 // nouvelle pression : la première ouvre sur le choix courant, les suivantes avancent
    const CrossAxis a = key == CrossKey::Left || key == CrossKey::Right ? CrossAxis::HorizontalWeapons : CrossAxis::VerticalItems; const bool deja = s.is_open && s.active_axis == a; const int pas = key == CrossKey::Right || key == CrossKey::Down ? 1 : -1;
    if (deja) { if (a == CrossAxis::HorizontalWeapons) s.selected_weapon = uint8_t((s.selected_weapon + CROSS_WEAPONS + pas) % CROSS_WEAPONS); else s.selected_item = uint8_t((s.selected_item + CROSS_ITEMS + pas) % CROSS_ITEMS); }
    s.is_open = true; s.active_axis = a; s.hold_swap_timer = 0; s.fired = false;
  }
  s.held = key; if (!s.is_open) return r;
  if (key != CrossKey::None) { s.auto_close_s = CROSS_CLOSE_S; s.hold_swap_timer += dt; if (!s.fired && s.hold_swap_timer >= CROSS_HOLD_S) { s.fired = true; r = {s.active_axis, s.active_axis == CrossAxis::HorizontalWeapons ? s.selected_weapon : s.selected_item}; } }
  else { s.hold_swap_timer = 0; if ((s.auto_close_s -= dt) <= 0) { s.is_open = false; s.active_axis = CrossAxis::None; } }
  return r;
}
}  // namespace wr::ui

// weapon_handling : maniement des armes (recharger, sortir, ranger). Règles pures, partagées par la conversion des clips et l'affichage.
// Clips et instants EXTRAITS de Ghost Recon Advanced Warfighter 2 (ghost_machine_*.xml, événements do_reload_*) ; correspondance entre nos armes de 1987 et les siennes DÉCLARÉE.
#pragma once
#include <array>
#include <cstdint>
#include <string_view>

namespace wr::handling {
enum class Family : uint8_t { Rifle, RockIn, Smg, MachineGun, Launcher, Pistol };   // Rifle : chargeur droit poussé vers le haut ; RockIn : chargeur basculé vers l'arrière (M14, AK)
enum class Act : uint8_t { ReloadEmpty, ReloadPartial, Draw, Stow };
inline constexpr int NB_FAMILIES = 6, NB_ACTS = 4;
struct Timing { int frames, take, insert, chamber; };                         // images à 30 i/s : la main prend le chargeur neuf ; il entre ; la culasse claque (−1 : pas dans ce geste)
struct Clip { std::string_view name, path; Timing t; };                       // path : sous data/anims/ghost/upper_body, sans .diesel ; vide : geste absent du jeu
inline constexpr std::array<std::array<Clip, NB_ACTS>, NB_FAMILIES> CLIPS = {{
    {{{"graw_fusil_vide", "rx4/upright/upright_rx4_full_reload", {110, 47, 70, 89}}, {"graw_fusil_entame", "rx4/upright/upright_rx4_tactical_reload", {151, 47, 70, -1}}, {"graw_fusil_sortir", "rx4/upright/upright_rx4_equip", {21, -1, -1, -1}}, {"graw_fusil_ranger", "rx4/upright/upright_rx4_unequip", {21, -1, -1, -1}}}},
    {{{"graw_bascule_vide", "m14/upright/upright_m14_full_reload", {98, 37, 62, 78}}, {"graw_bascule_entame", "m14/upright/upright_m14_tactical_reload", {111, 39, 63, -1}}, {"graw_bascule_sortir", "m14/upright/upright_m14_equip", {27, -1, -1, -1}}, {"graw_bascule_ranger", "m14/upright/upright_m14_unequip", {29, -1, -1, -1}}}},
    {{{"graw_pm_vide", "mp5/upright/upright_mp5_full_reload", {126, 64, 85, 101}}, {"graw_pm_entame", "mp5/upright/upright_mp5_tactical_reload", {103, 29, 49, -1}}, {"graw_pm_sortir", "mp5/upright/upright_mp5_equip", {36, -1, -1, -1}}, {"graw_pm_ranger", "mp5/upright/upright_mp5_unequip", {36, -1, -1, -1}}}},
    {{{"graw_mitrailleuse_vide", "saw/upright/upright_saw_reload_zeroleft", {196, 71, 94, 178}}, {"graw_mitrailleuse_entame", "saw/upright/upright_saw_reload_manyleft", {219, 94, 117, 201}}, {"graw_mitrailleuse_sortir", "saw/upright/upright_saw_equip", {31, -1, -1, -1}}, {"graw_mitrailleuse_ranger", "saw/upright/upright_saw_unequip", {31, -1, -1, -1}}}},
    {{{"graw_roquette_vide", "rpg7/upright/upright_rpg7_full_reload", {81, 15, 52, -1}}, {}, {"graw_roquette_sortir", "rpg7/upright/upright_rpg7_equip", {36, -1, -1, -1}}, {"graw_roquette_ranger", "rpg7/upright/upright_rpg7_unequip", {31, -1, -1, -1}}}},
    {{{"graw_poing_vide", "beretta/upright/upright_beretta_full_reload", {88, 14, 36, 72}}, {"graw_poing_entame", "beretta/upright/upright_beretta_tactical_reload", {106, 14, 36, -1}}, {"graw_poing_sortir", "beretta/upright/upright_beretta_equip", {26, -1, -1, -1}}, {"graw_poing_ranger", "beretta/upright/upright_beretta_unequip", {26, -1, -1, -1}}}}}};
[[nodiscard]] constexpr const Clip& clip_of(Family f, Act a) noexcept { const auto& l = CLIPS[size_t(f)]; return l[size_t(a)].name.empty() ? l[0] : l[size_t(a)]; }   // pas de geste « entamé » pour un lance-roquettes

[[nodiscard]] constexpr Family family_of(std::string_view id) noexcept {      // DÉCLARÉ. Les fusils à verrou n'ont pas d'équivalent dans GRAW 2 : geste du M14, faute de mieux
  const auto est = [&](std::string_view s) { return id.find(s) != std::string_view::npos; };
  if (est("tt33") || est("m1911") || est("beretta") || est("p38") || est("makarov") || est("browning_hp") || est("star_bm") || est("webley")) return Family::Pistol;
  if (est("rpg") || est("panzerfaust") || est("bazooka") || est("m72") || est("gustaf") || est("sa7")) return Family::Launcher;
  if (est("m60") || est("pkm") || est("mg42") || est("dp28") || est("rpd") || est("ss77") || est("bren")) return Family::MachineGun;
  if (est("mp40") || est("thompson") || est("ppsh") || est("uzi") || est("sten") || est("mat_49") || est("fbp") || est("skorpion")) return Family::Smg;
  return est("m16") || est("g3a3") || est("fal") ? Family::Rifle : Family::RockIn;
}
[[nodiscard]] constexpr float usual_weight(Family f) noexcept { return f == Family::Pistol ? 1.f : f == Family::Smg ? 3.6f : f == Family::MachineGun ? 9.f : f == Family::Launcher ? 6.5f : 4.2f; }   // kg, chargée ; DÉCLARÉ, pour une arme dont le poids n'est pas donné
inline constexpr float DRAW_S = 0.55f;                     // DÉCLARÉ : durée affichée du geste « sortir » ; un tir l'abrège
}  // namespace wr::handling

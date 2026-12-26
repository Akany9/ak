// getup : après une chute, quel relèvement jouer, et quand. Clips de Watch Dogs 2 (data/wr_wd2_releve.json) ; fonctions pures, sans allocation.
// On lit la face posée au sol sur l'axe de la poitrine : couché sur le dos, il roule sur un côté et pousse d'une main ; sur le ventre, il pousse des deux bras.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace wr::getup {
enum class Side : uint8_t { None, Back, Belly, Left, Right, Count };           // ce qui touche le sol
struct Clip { const char* name; int stand; };                                  // stand : image où il est debout, MESURÉE (bassin à moins de 3 cm de sa hauteur finale) ; après, le clip ne fait plus qu'attendre
inline constexpr Clip RIFLE[] = {{"", 0}, {"wd2_releve_dos_fusil", 104}, {"wd2_releve_ventre_fusil", 62}, {"wd2_releve_civil_gauche", 64}, {"wd2_releve_ventre_fusil", 62}};   // sur le flanc droit, sa main d'arme est dessous : il finit de rouler sur le ventre
inline constexpr Clip PISTOL[] = {{"", 0}, {"wd2_releve_dos_poing", 104}, {"wd2_releve_ventre_poing", 62}, {"wd2_releve_civil_gauche", 64}, {"wd2_releve_ventre_poing", 62}};
inline constexpr Clip UNARMED[] = {{"", 0}, {"wd2_releve_civil_dos", 72}, {"wd2_releve_civil_ventre", 60}, {"wd2_releve_civil_gauche", 64}, {"wd2_releve_civil_droite", 66}};
[[nodiscard]] constexpr const Clip& clip(Side s, bool armed, bool pistol) noexcept { return (armed ? pistol ? PISTOL : RIFLE : UNARMED)[size_t(s)]; }

inline constexpr float FPS = 30, SLOW_MPS = 0.35f, SLOW_S = 0.4f, LIMP_S = 0.5f, DOWN_S = 5.1f, TAKE_S = 0.72f, HOLD_S = 0.25f, DAZE_S = 0.7f;   // bassin tenu pour arrêté sous cette vitesse, pendant ce temps ; au moins ce temps sans se tenir ; du sol à debout, pour le cœur ; le corps mou rejoint la pose du clip ; le clip attend un peu qu'il l'ait rejointe ; il reste sonné au plus. DÉCLARÉS
// chest_up : part verticale de la normale de la poitrine (1 : sur le dos) ; left_up : celle de l'axe qui pointe vers sa gauche
[[nodiscard]] constexpr Side side(float chest_up, float left_up) noexcept {
  const float c = chest_up < 0 ? -chest_up : chest_up, l = left_up < 0 ? -left_up : left_up;
  if (l > c) return left_up < 0 ? Side::Left : Side::Right; return chest_up > 0 ? Side::Back : Side::Belly;
}
[[nodiscard]] constexpr float length(const Clip& c) noexcept { return float(c.stand) / FPS; }
// s après l'atterrissage où il commence à se lever : le temps d'être sonné (daze, 0 à 1, propre à chacun), sans dépasser ce que le cœur lui laisse
[[nodiscard]] constexpr float start(float settled, const Clip& c, float daze) noexcept { const float last = DOWN_S - length(c) - HOLD_S - 0.2f, t = settled + DAZE_S * daze; return t < last ? t : last > settled ? last : settled; }
[[nodiscard]] constexpr bool ready(float since_landing, float slow_for, const Clip& longest) noexcept { return since_landing >= LIMP_S && (slow_for >= SLOW_S || since_landing >= DOWN_S - length(longest) - HOLD_S - 0.2f); }   // arrêté ; ou il n'a plus le temps d'attendre
static_assert(DOWN_S - length(RIFLE[1]) - HOLD_S > 0.9f && side(0.9f, 0.1f) == Side::Back && side(-0.9f, 0.1f) == Side::Belly && side(0.2f, -0.9f) == Side::Left);

// Se coucher, se relever exprès : le vrai clip « ventre, au fusil », à l'endroit pour se lever, à l'envers pour descendre. Le poing puis la main se plantent, le bassin descend dessus, les jambes partent derrière. Le corps finit PRONE_M devant ses pieds : le cœur avance d'autant, l'affichage tient le clip à sa place.
inline constexpr float PRONE_DOWN_S = 1.5f, PRONE_UP_S = 1.7f, PRONE_M = 0.41f, PRONE_START_MPS = 0.6f;   // s : DÉCLARÉS (le clip dure 2,07 s, joué plus vite) ; m : bassin du clip à plat, sur nos squelettes (0,06 devant ses pieds, MESURÉ), moins celui de la pose à plat ventre (-0,35) ; m/s : plus vite, il freine d'abord
inline constexpr Clip PRONE = {"wd2_releve_ventre_fusil", 62};
[[nodiscard]] constexpr float ramp(float u) noexcept { u = u < 0 ? 0 : u > 1 ? 1 : u; return u * u * u * (u * (6 * u - 15) + 10); }
[[nodiscard]] constexpr float prone_travel(float pose) noexcept { return PRONE_M * ramp((pose - 0.15f) / 0.6f); }                      // m parcourus, pose de 0 (debout) à 1 (à plat ventre)
[[nodiscard]] constexpr float prone_frame(float pose) noexcept { return float(PRONE.stand) * (1 - (0.45f * pose + 0.55f * pose * pose * (3 - 2 * pose))); }   // image du clip : départ et arrivée retenus, le milieu plus vif
[[nodiscard]] constexpr bool prone_moving(bool down, float pose) noexcept { return down ? pose < 1 : pose > 0; }                       // en plein geste : il ne marche pas et ne tourne pas
}  // namespace wr::getup

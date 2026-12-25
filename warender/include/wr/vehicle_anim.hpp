// vehicle_anim : gestes autour d'un véhicule, joueur et IA. Clips de Watch Dogs 2 (data/wr_wd2_vehicules.json), images MESURÉES sur le squelette relu : main sur la poignée, bassin arrivé sur le siège, portière lâchée.
// Aucun clip de coffre n'existe dans les archives (358 candidats mesurés) : Stow et StowSeat sont calculés, les mains guidées vers la poignée puis l'ancre ; leurs durées sont DÉCLARÉES.
#pragma once
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace wr::veh {
enum class Move : uint8_t { None, EnterLeft, EnterRight, ExitLeft, ExitRight, BreakLeft, MountLeft, MountRight, Dismount, BoatEnter, BoatExit, SlideRight, SlideLeft, Stow, StowSeat, Count };
struct Timing { const char* clip; float first, handle, seated, last, fps, speed; float brake = 1e9f, slow = 0; };   // images : départ, main sur la poignée, assis (ou debout dehors), fin ; brake : à partir de là le clip ralentit peu à peu, chaque image finit par durer 1 + slow
inline constexpr std::array<Timing, size_t(Move::Count)> MOVES{{
  {"", 0, 0, 0, 0, 30, 1},
  {"veh_enter_left", 20, 34, 98, 128, 29.97f, 1.3f}, {"veh_enter_right", 20, 34, 98, 128, 29.97f, 1.3f},
  {"veh_exit_left", 18, 34, 72, 100, 29.97f, 1.1f, 58, 0.75f}, {"veh_exit_right", 10, 28, 66, 92, 30, 1.1f, 52, 0.75f},
  {"veh_break_left", 24, 46, 140, 150, 30, 1.55f},
  {"veh_mount_left", 6, 18, 60, 74, 30, 1.4f}, {"veh_mount_right", 6, 18, 60, 74, 30, 1.4f}, {"veh_dismount", 24, 26, 46, 54, 30, 1.2f},
  {"veh_boat_enter", 20, 40, 120, 140, 30, 1.6f}, {"veh_boat_exit", 10, 30, 100, 130, 30, 1.6f},
  {"veh_slide_right", 0, 10, 50, 50, 30, 1.3f}, {"veh_slide_left", 18, 30, 62, 80, 30, 1.4f},
  {"", 0, 12, 48, 66, 30, 1}, {"", 0, 6, 18, 27, 30, 1},
}};
[[nodiscard]] constexpr const Timing& timing(Move m) { return MOVES[size_t(m) < MOVES.size() ? size_t(m) : 0]; }
// Descendre : le clip arrache le corps de son siège à 3 m/s ; on le retient là où les hanches franchissent le seuil. BRAKE_N : images que met le ralentissement à s'installer.
inline constexpr float BRAKE_N = 6;
[[nodiscard]] constexpr float seconds(const Timing& t, float image) { const float d = image - t.brake, plus = d <= 0 ? 0 : d < BRAKE_N ? t.slow * d * d / (2 * BRAKE_N) : t.slow * (d - BRAKE_N / 2); return (image - t.first + plus) / (t.fps * t.speed); }
[[nodiscard]] inline float played(const Timing& t, float s) {   // l'inverse : images jouées depuis le départ
  const float x = s * t.fps * t.speed, d = x + t.first - t.brake; if (d <= 0 || t.slow <= 0) return x; const float k = t.slow / (2 * BRAKE_N), u = (std::sqrt(1 + 4 * k * d) - 1) / (2 * k); return t.brake - t.first + (u < BRAKE_N ? u : (d + t.slow * BRAKE_N / 2) / (1 + t.slow)); }
// la fin des clips de sortie referme la portière dans son dos, sans regarder : on les quitte dès que l'homme est debout dehors, et la fermeture devient un geste à part, face à la portière
[[nodiscard]] constexpr float duration(Move m) { const Timing& t = timing(m); return t.last <= t.first ? 0 : seconds(t, m == Move::ExitLeft ? 86.f : m == Move::ExitRight ? 78.f : t.last); }
[[nodiscard]] constexpr float handle_s(Move m) { const Timing& t = timing(m); return seconds(t, t.handle); }
[[nodiscard]] constexpr bool leaving(Move m) { return m == Move::ExitLeft || m == Move::ExitRight || m == Move::Dismount || m == Move::BoatExit; }
[[nodiscard]] constexpr float door_s(Move m) { return m == Move::ExitLeft || m == Move::ExitRight ? 0.28f : handle_s(m) + (m == Move::EnterLeft || m == Move::EnterRight ? 0.15f : 0.f); }   // la portière part quand la main a fini de se poser : 0,15 s DÉCLARÉ ; pour sortir il pousse d'abord, à 0,28 s DÉCLARÉ
// à la sortie le corps attend que le battant soit ouvert, puis rattrape le clip : le temps du clip ralentit (jusqu'au quart), puis accélère (jusqu’à 1,4 fois), sans à-coup ; 0,30 s d’attente DÉCLARÉ
[[nodiscard]] constexpr float clip_s(Move m, float t) { if (m != Move::ExitLeft && m != Move::ExitRight) return t; const auto k = [](float x) { x = x < 0 ? 0.f : x > 1 ? 1.f : x; return x * x * (3 - 2 * x); }; const float f = duration(m); return t - 0.30f * k((t - 0.15f) / 0.7f) * (1 - k((t - 1.2f) / (f - 1.2f))); }
[[nodiscard]] constexpr float seated_s(Move m) { const Timing& t = timing(m); return seconds(t, t.seated); }
// la portière repart : assis, dès qu'il a rentré la jambe ; dehors (coulissante, écoutille), à mi-chemin de la fin
[[nodiscard]] constexpr float close_s(Move m) { const float a = seated_s(m), f = duration(m); return leaving(m) ? a + (f - a) * 0.5f : a + (f - a) * 0.2f; }
// Refermer du dehors, à pied : de la main (il l'attrape par la tranche et l'accompagne) ou de la semelle (les mains prises, ou pressé). s, DÉCLARÉ.
inline constexpr float SHUT_REACH_S = 0.42f, SHUT_HAND_S = 0.85f, SHUT_BACK_S = 0.40f, KICK_WIND_S = 0.55f, KICK_SWING_S = 0.30f, KICK_BACK_S = 0.75f;
[[nodiscard]] constexpr bool stowing(Move m) { return m == Move::Stow || m == Move::StowSeat; }
// Posture assise tenue une fois installé. Le conducteur a les mains au volant (IK sur la jante, angleVolant), le reste vient du clip.
enum class Seat : uint8_t { None, DriveLow, DriveHigh, DriveReverse, Passenger, Ride, Boat, Count };
inline constexpr std::array<const char*, size_t(Seat::Count)> SEATS{"", "veh_drive_low", "veh_drive_high", "veh_drive_reverse", "veh_passenger", "veh_ride", "veh_boat"};
}  // namespace wr::veh

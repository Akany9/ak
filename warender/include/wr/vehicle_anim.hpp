// vehicle_anim : gestes autour d'un véhicule, joueur et IA. Clips de Watch Dogs 2 (data/wr_wd2_vehicules.json), images MESURÉES sur le squelette relu : main sur la poignée, bassin arrivé sur le siège, portière lâchée.
// Aucun clip de coffre n'existe dans les archives (358 candidats mesurés) : Stow et StowSeat sont calculés, les mains guidées vers la poignée puis l'ancre ; leurs durées sont DÉCLARÉES.
#pragma once
#include <array>
#include <cstddef>
#include <cstdint>

namespace wr::veh {
enum class Move : uint8_t { None, EnterLeft, EnterRight, ExitLeft, ExitRight, BreakLeft, MountLeft, MountRight, Dismount, BoatEnter, BoatExit, SlideRight, SlideLeft, Stow, StowSeat, Count };
struct Timing { const char* clip; float first, handle, seated, last, fps, speed; };   // images : départ, main sur la poignée, assis (ou debout dehors), fin
inline constexpr std::array<Timing, size_t(Move::Count)> MOVES{{
  {"", 0, 0, 0, 0, 30, 1},
  {"veh_enter_left", 20, 34, 98, 128, 29.97f, 1.55f}, {"veh_enter_right", 20, 34, 98, 128, 29.97f, 1.55f},
  {"veh_exit_left", 18, 34, 72, 100, 29.97f, 1.5f}, {"veh_exit_right", 10, 28, 66, 92, 30, 1.5f},
  {"veh_break_left", 24, 46, 140, 150, 30, 1.55f},
  {"veh_mount_left", 6, 18, 60, 74, 30, 1.4f}, {"veh_mount_right", 6, 18, 60, 74, 30, 1.4f}, {"veh_dismount", 24, 26, 46, 54, 30, 1.2f},
  {"veh_boat_enter", 20, 40, 120, 140, 30, 1.6f}, {"veh_boat_exit", 10, 30, 100, 130, 30, 1.6f},
  {"veh_slide_right", 0, 10, 50, 50, 30, 1.3f}, {"veh_slide_left", 18, 30, 62, 80, 30, 1.4f},
  {"", 0, 12, 48, 66, 30, 1}, {"", 0, 6, 18, 27, 30, 1},
}};
[[nodiscard]] constexpr const Timing& timing(Move m) { return MOVES[size_t(m) < MOVES.size() ? size_t(m) : 0]; }
[[nodiscard]] constexpr float seconds(const Timing& t, float image) { return (image - t.first) / (t.fps * t.speed); }
[[nodiscard]] constexpr float duration(Move m) { const Timing& t = timing(m); return t.last > t.first ? seconds(t, t.last) : 0; }
[[nodiscard]] constexpr float handle_s(Move m) { const Timing& t = timing(m); return seconds(t, t.handle); }
[[nodiscard]] constexpr float seated_s(Move m) { const Timing& t = timing(m); return seconds(t, t.seated); }
[[nodiscard]] constexpr bool leaving(Move m) { return m == Move::ExitLeft || m == Move::ExitRight || m == Move::Dismount || m == Move::BoatExit; }
[[nodiscard]] constexpr bool stowing(Move m) { return m == Move::Stow || m == Move::StowSeat; }
// Posture assise tenue une fois installé. Le conducteur a les mains au volant (IK sur la jante, angleVolant), le reste vient du clip.
enum class Seat : uint8_t { None, DriveLow, DriveHigh, DriveReverse, Passenger, Ride, Boat, Count };
inline constexpr std::array<const char*, size_t(Seat::Count)> SEATS{"", "veh_drive_low", "veh_drive_high", "veh_drive_reverse", "veh_passenger", "veh_ride", "veh_boat"};
}  // namespace wr::veh

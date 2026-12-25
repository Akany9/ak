// fallen : où gît un homme tombé. Partagé par le cœur (contourner un corps, l'enjamber) et l'affichage (quelle chute). Fonctions pures.
// L'homme de la simulation reste où il a été touché ; son corps, lui, finit jusqu'à 1,9 m plus loin. Places MESURÉES sur la dernière image des clips de Watch Dogs 2, os par os.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace wr::fallen {
struct Spot { float x, z; };                                                   // m, repère de l'homme au moment de sa mort : gauche +x, avant +z
struct Pose { Spot head, hips, feet; };
enum Fall : uint8_t { Front1, Front2, Back1, Head1, Head2, Cover, NB_FALLS };
inline constexpr Pose FALLS[NB_FALLS] = {{{-0.40f, -1.61f}, {-0.32f, -0.92f}, {-0.16f, -0.19f}}, {{-0.17f, -0.80f}, {0.09f, -1.46f}, {0.37f, -2.21f}}, {{0.15f, 2.10f}, {-0.03f, 1.44f}, {-0.01f, 0.58f}},
                                         {{-0.69f, -1.70f}, {-1.02f, -1.13f}, {-0.83f, -0.36f}}, {{-0.26f, -1.34f}, {-0.17f, -0.65f}, {0.05f, 0.02f}}, {{0.87f, -0.08f}, {0.31f, -0.16f}, {0.08f, 0.36f}}};
inline constexpr Pose MELEE[] = {{}, {{0.51f, -0.28f}, {-0.03f, 0.15f}, {-0.22f, 0.97f}}, {{0.57f, -0.11f}, {-0.07f, 0.13f}, {-0.51f, 0.86f}}, {{0.48f, 0.28f}, {-0.01f, -0.14f}, {-0.04f, -0.86f}}, {{0.33f, 0.44f}, {-0.13f, -0.05f}, {-0.89f, -0.36f}}};   // la victime, par wr::melee::Move
[[nodiscard]] constexpr uint32_t seed(uint32_t id) noexcept { return id * 2654435761u >> 7; }   // le tirage de l'affichage
[[nodiscard]] constexpr Fall fall(uint32_t seed_, bool behind_cover) noexcept { return behind_cover ? Cover : Fall(seed_ % 5); }
inline constexpr float RADIUS = 0.22f, CLEAR = 0.42f, AROUND = 0.65f, OVER_MPS = 4.9f, LOOK_S = 1.0f;   // m : demi-largeur d'un corps ; ce qu'il faut entre son axe et l'axe d'un homme qui passe à côté ; écart qu'il accepte pour le contourner, au-delà il l'enjambe ; m/s : sa vitesse en enjambant ; s : il le voit venir. DÉCLARÉS
// Un corps mou finit où le coup l'envoie : le long du coup, m depuis ses pieds. MESURÉ sur neuf corps et sept coups (natif/tests/test_ragdoll.cpp), à 0,2 m près.
struct Limp { float head, hips, feet; };
[[nodiscard]] constexpr Limp limp(int nature, int part, bool from_behind) noexcept {   // nature et partie : Unite::Coup
  if (nature == 3 || nature == 4) return {0.55f, 0.f, -0.65f};                 // projeté : le cœur a déjà fait le trajet
  if (nature == 5) return {0.70f, 0.08f, -0.25f}; if (part == 1) return {0.75f, 0.12f, -0.20f}; if (part == 4) return {0.95f, 0.50f, 0.12f}; return from_behind ? Limp{1.68f, 1.05f, 0.25f} : Limp{1.30f, 0.63f, 0.13f};
}
}  // namespace wr::fallen

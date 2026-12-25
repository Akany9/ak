// Petites fonctions communes à wr_combat.cpp et wr_combat_taches.cpp.
#pragma once
#include <wr/wr_combat.hpp>

#include <algorithm>
#include <cmath>

namespace wr::ai {
constexpr float CELL = 32;
inline float u01(float x) { return x > 0 ? (x < 1 ? x : 1.f) : 0.f; }
inline Point plat(Point a) { return {a.x, 0, a.z}; }
inline float dist(Point a, Point b) { const float h = std::fabs(a.y - b.y); return norme(plat(a - b)) + (h > 1.5f ? 2 * h : 0.f); }   // un étage d'écart compte double : il faut passer par l'escalier
inline Point vers(Point a, Point b) { return unite(plat(b - a)); }
inline Point gauche(Point d) { return {d.z, 0, -d.x}; }                 // avant +z → gauche +x
inline Point oeil(Point p, bool bas) { return {p.x, p.y + (bas ? 0.9f : 1.6f), p.z}; }
inline int64_t cle(float x, float z, float pas) { return (int64_t(std::floor(x / pas)) << 32) ^ (int64_t(std::floor(z / pas)) & 0xffffffff); }
inline float tirage(uint32_t& a) { a ^= a << 13; a ^= a >> 17; a ^= a << 5; return float(a >> 8) / 16777216.f; }
inline Point biais(Point d, float g) { return unite(d + gauche(d) * g); }   // tourne d vers la gauche ; g = tangente de l'angle
}  // namespace wr::ai

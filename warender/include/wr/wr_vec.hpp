// Vecteurs et quaternions communs. Repère : gauche +x, haut +y, avant +z.
#pragma once
#include <algorithm>
#include <cmath>

namespace wr::anim {
struct Point { float x = 0, y = 0, z = 0; };
struct Quat { float x = 0, y = 0, z = 0, w = 1; };

inline Point operator+(Point a, Point b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Point operator-(Point a, Point b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Point operator*(Point a, float k) { return {a.x * k, a.y * k, a.z * k}; }
inline float dot(Point a, Point b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Point croix(Point a, Point b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline float norme(Point a) { return std::sqrt(dot(a, a)); }
inline Point unite(Point a) { const float n = norme(a); return n > 1e-6f ? a * (1 / n) : Point{}; }

inline Quat operator*(Quat a, Quat b) {
  return {a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
          a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};
}
inline Quat inverse(Quat q) { return {-q.x, -q.y, -q.z, q.w}; }               // quaternion unitaire
inline Point tourner(Quat q, Point v) { const Point u{q.x, q.y, q.z}, t = croix(u, v) * 2; return v + t * q.w + croix(u, t); }
inline Quat normer(Quat q) { const float n = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w); return n > 1e-9f ? Quat{q.x / n, q.y / n, q.z / n, q.w / n} : Quat{}; }
inline Quat slerp(Quat a, Quat b, float t) {
  float c = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w; if (c < 0) { b = {-b.x, -b.y, -b.z, -b.w}; c = -c; }
  float ka = 1 - t, kb = t; if (c < 0.9995f) { const float o = std::acos(c), s = std::sin(o); ka = std::sin((1 - t) * o) / s; kb = std::sin(t * o) / s; }
  return normer({ka * a.x + kb * b.x, ka * a.y + kb * b.y, ka * a.z + kb * b.z, ka * a.w + kb * b.w});
}
inline Quat autour(Point axe, float rad) { const Point u = unite(axe) * std::sin(rad / 2); return {u.x, u.y, u.z, std::cos(rad / 2)}; }
inline Quat arc(Point de, Point vers) {                                       // plus petite rotation qui amène `de` sur `vers`
  const Point a = unite(de), b = unite(vers); const float c = dot(a, b); if (dot(a, a) < 0.5f || dot(b, b) < 0.5f) return {};
  if (c < -0.9999f) return autour(croix(a, std::fabs(a.x) < 0.9f ? Point{1, 0, 0} : Point{0, 1, 0}), 3.14159265f);
  const Point n = croix(a, b); return normer({n.x, n.y, n.z, 1 + c});
}
}  // namespace wr::anim

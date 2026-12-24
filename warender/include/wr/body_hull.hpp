// body_hull : l'enveloppe d'un corps, MESURÉE sur son maillage (vêtements et équipement compris) : torse en tranches ovales, tête en ellipsoïde, membres en capsules.
// Ce qui la touche en est repoussé : mains et avant-bras pendant les gestes, bretelles des armes. Pure géométrie, sans allocation.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <wr/wr_pose.hpp>

namespace wr::anim {
struct Repere { Point x{1, 0, 0}, y{0, 1, 0}, z{0, 0, 1}, o;                  // d'un point du corps au repos à sa place du moment
  Point vers(Point p) const { return x * p.x + y * p.y + z * p.z + o; } Point tourne(Point p) const { return x * p.x + y * p.y + z * p.z; }
  Point dans(Point p) const { const Point d = p - o; return {dot(d, x), dot(d, y), dot(d, z)}; } bool vrai() const { return dot(x, x) > 0.5f; } };
using Reperes = std::array<Repere, NB_OS>;

struct Gabarit {
  static constexpr int MAX = 24; static constexpr float PAS = 0.035f;
  enum Partie : unsigned { TORSE = 1, TETE = 2, COU_ = 4, BRAS_GAUCHE = 8, BRAS_DROIT = 16, CUISSES = 32, EPAULES = 64, TOUT = 127 };
  struct Tranche { float z = 0, ax = 0, az = 0; }; std::array<Tranche, MAX> t{}; int n = 0; float bas = 0;   // tranche k : hauteur bas + k·PAS ; centre z ; demi-largeur, demi-profondeur
  Point tete, teteDemi; std::array<float, NB_OS> rayon{};                     // rayon : capsules (cou, bras, avant-bras, cuisses), 0 : absente
  std::array<Point, NB_OS> pivot{};                                           // articulations au repos
  bool fait() const { return n > 1; }
  // Dessus des épaules : hauteur du tissu tous les 1,5 cm, en travers (de 6 à 19,5 cm de l'axe) et d'arrière en avant. C'est là que la sangle repose.
  static constexpr int EX = 10, EZ = 20; static constexpr float EPAS = 0.015f, EX0 = 0.06f, EZ0 = -0.145f; std::array<std::array<float, EX * EZ>, 2> dessus{};   // 0 gauche, 1 droite ; 0 : pas d'épaule ici
  // Pose q sur l'épaule s'il s'y enfonce ; coller : aussi s'il flotte au-dessus. Le relief suit la clavicule vers l'extérieur, la poitrine près du cou.
  Point epaule(const Reperes& R, Point q, float marge, bool coller) const {
    if (!R[POITRINE].vrai()) return q; const Point l0 = R[POITRINE].dans(q); const size_t g = l0.x < 0; const Repere& K = R[g ? EPAULE_D : EPAULE_G]; const float x0 = std::fabs(l0.x), w = K.vrai() ? std::clamp((x0 - 0.05f) / 0.09f, 0.f, 1.f) : 0.f; const Point l = l0 * (1 - w) + (w > 0 ? K.dans(q) : l0) * w;
    const float u = std::max(0.f, (std::fabs(l.x) - EX0) / EPAS), v = (l.z - EZ0) / EPAS; if (std::fabs(l.x) < 0.045f || u >= float(EX - 1) || v < 0 || v >= float(EZ - 1)) return q; const int i = int(u), j = int(v); const float a = u - float(i), b = v - float(j); const auto h = [&](int x, int z) { return dessus[g][size_t(z * EX + x)]; };
    const float h00 = h(i, j), h10 = h(i + 1, j), h01 = h(i, j + 1), h11 = h(i + 1, j + 1); if (h00 <= 0 || h10 <= 0 || h01 <= 0 || h11 <= 0) return q; const float y = (h00 * (1 - a) + h10 * a) * (1 - b) + (h01 * (1 - a) + h11 * a) * b, dx = ((h10 - h00) * (1 - b) + (h11 - h01) * b) / EPAS * (l.x < 0 ? -1.f : 1.f), dz = ((h01 - h00) * (1 - a) + (h11 - h10) * a) / EPAS;
    const float bas_ = y - l.y; const Point N = Point{-dx, 1, -dz} * (1 / std::sqrt(1 + dx * dx + dz * dz)); const float d = bas_ * N.y + marge; if ((d <= 0 && !coller) || bas_ > 0.09f || bas_ < -0.12f) return q; const Point p = N * d; return q + R[POITRINE].tourne(p) * (1 - w) + (w > 0 ? K.tourne(p) : p) * w; }   // d : enfoncement mesuré perpendiculairement au tissu
  float haut() const { return bas + float(n - 1) * PAS; }
  Tranche tranche(float y) const { const float u = std::clamp((y - bas) / PAS, 0.f, float(n - 1)); const int k = std::min(int(u), n - 2); const float w = u - float(k); const Tranche &a = t[size_t(k)], &b = t[size_t(k + 1)]; return {a.z + (b.z - a.z) * w, a.ax + (b.ax - a.ax) * w, a.az + (b.az - a.az) * w}; }
  int osTorse(float y) const { return y >= pivot[POITRINE].y ? POITRINE : y >= pivot[VENTRE].y ? VENTRE : BASSIN_; }
  // Profondeur dans le torse, m (≤ 0 : dehors) et où en sortir.
  float torse(const Reperes& R, Point q, float marge, Point* sortie = nullptr) const {
    for (int os : {POITRINE, VENTRE, BASSIN_}) { const Repere& r = R[size_t(os)]; if (!r.vrai()) continue; const Point l = r.dans(q); if (osTorse(std::clamp(l.y, bas, haut())) != os || l.y < bas || l.y > haut() + marge) continue;
      const Tranche s = tranche(l.y); const float ax = s.ax + marge, az = s.az + marge, x = l.x / ax, z = (l.z - s.z) / az, k = std::sqrt(x * x + z * z); if (k >= 1) return 0; const float plein = std::min(1.f, (haut() + marge - l.y) / 0.03f), d = (1 - k) * std::min(ax, az) * plein;   // le haut s'arrondit vers le cou
      if (sortie) { const Point c{0, l.y, s.z}, bord = k > 0.05f ? c + (l - c) * (1 / k) : Point{0, l.y, s.z + az}; *sortie = r.vers(l + (bord - l) * plein); } return d; }
    return 0; }
  Point repousser(const Reperes& R, Point q, float marge, unsigned parties) const {
    if (!fait()) return q; if (parties & EPAULES) q = epaule(R, q, marge, false); if (parties & TORSE) { Point s; if (torse(R, q, marge, &s) > 0) q = s; }
    if (parties & TETE && R[CRANE].vrai()) { const Point l = R[CRANE].dans(q) - tete, d{teteDemi.x + marge, teteDemi.y + marge, teteDemi.z + marge}; const float k = std::sqrt(l.x * l.x / (d.x * d.x) + l.y * l.y / (d.y * d.y) + l.z * l.z / (d.z * d.z)); if (k < 1 && k > 1e-3f) q = R[CRANE].vers(tete + l * (1 / k)); }
    const auto capsule = [&](size_t a, size_t b) { if (rayon[a] <= 0 || !R[a].vrai()) return; const Point l = R[a].dans(q), A = pivot[a], ab = pivot[b] - A; const float u = std::clamp(dot(l - A, ab) / std::max(1e-6f, dot(ab, ab)), 0.f, 1.f); const Point c = A + ab * u, d = l - c; const float n1 = norme(d), r = rayon[a] + marge; if (n1 < r && n1 > 1e-4f) q = R[a].vers(c + d * (r / n1)); };
    if (parties & COU_) capsule(COU, CRANE); if (parties & BRAS_GAUCHE) { capsule(BRAS_G_, AVANT_BRAS_G); capsule(AVANT_BRAS_G, MAIN_G); } if (parties & BRAS_DROIT) { capsule(BRAS_D_, AVANT_BRAS_D); capsule(AVANT_BRAS_D, MAIN_D); } if (parties & CUISSES) { capsule(CUISSE_G, TIBIA_G); capsule(CUISSE_D, TIBIA_D); }
    return q; }
};
struct Modele; Gabarit mesurerGabarit(const Modele& m);
Reperes reperes(const Modele& m, const Monde& w);                             // depuis une pose
Reperes reperes(const float* matrices);                                       // depuis les matrices envoyées au rendu (3 × 4 par lignes)
}  // namespace wr::anim

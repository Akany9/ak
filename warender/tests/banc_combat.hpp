// Petit monde de banc pour wr_combat : boîtes, abris, navigation A*, balles. Il tient la place de Jolt et du jeu ; rien ici ne va dans le produit.
#pragma once
#include <wr/wr_combat.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <queue>

namespace banc {
using namespace wr::ai;
struct Boite { float x0, z0, x1, z1, h; };
struct Hasard { uint32_t a; float operator()() { a ^= a << 13; a ^= a >> 17; a ^= a << 5; return float(a >> 8) / 16777216.f; } };

class Ville : public Terrain {
 public:
  static constexpr float G = 2; float demi; int n; std::vector<Boite> B; std::vector<std::vector<int>> cases; std::vector<char> plein; std::vector<Abri> A; std::vector<std::vector<int>> casesA; mutable double tempsNav = 0; bool minces = false;   // minces : murs plus fins qu'une case, à vérifier à chaque pas
  explicit Ville(float d) : demi(d), n(int(2 * d / G)), cases(size_t(n) * size_t(n)), plein(size_t(n) * size_t(n), 0), casesA(size_t(n / 8 + 1) * size_t(n / 8 + 1)) {}
  int ix(float v) const { return std::clamp(int((v + demi) / G), 0, n - 1); }
  Point centre(int i, int j) const { return {(float(i) + 0.5f) * G - demi, 0, (float(j) + 0.5f) * G - demi}; }
  void boite(Boite b) { B.push_back(b); }
  void finir() {
    for (size_t k = 0; k < B.size(); ++k) { const Boite& b = B[k]; for (int i = ix(b.x0); i <= ix(b.x1); ++i) for (int j = ix(b.z0); j <= ix(b.z1); ++j) { cases[size_t(i * n + j)].push_back(int(k)); const Point c = centre(i, j);
          if (c.x > b.x0 - 0.8f && c.x < b.x1 + 0.8f && c.z > b.z0 - 0.8f && c.z < b.z1 + 0.8f) plein[size_t(i * n + j)] = 1; }
      const float e = 0.7f;
      if (b.h < 1.5f) { const bool lx = b.x1 - b.x0 > b.z1 - b.z0; const float lon = lx ? b.x1 - b.x0 : b.z1 - b.z0; const int nb = std::max(1, int(lon / 1.8f)); for (int q = 0; q < nb; ++q) for (float t : {lon * 0.5f + (float(q) - float(nb - 1) * 0.5f) * 1.8f}) for (int s : {-1, 1}) { const Point p = lx ? Point{b.x0 + t, 0, s < 0 ? b.z0 - e : b.z1 + e} : Point{s < 0 ? b.x0 - e : b.x1 + e, 0, b.z0 + t}; A.push_back({p, p}); } }
      else for (int sx : {-1, 1}) for (int sz : {-1, 1}) { const float x = sx < 0 ? b.x0 : b.x1, z = sz < 0 ? b.z0 : b.z1; A.push_back({{x + float(sx) * e, 0, z - float(sz) * 0.6f}, {x + float(sx) * e, 0, z + float(sz) * 0.6f}}); A.push_back({{x - float(sx) * 0.6f, 0, z + float(sz) * e}, {x + float(sx) * 0.6f, 0, z + float(sz) * e}}); } }
    std::vector<Abri> ok; for (const Abri& a : A) { bool bon = std::fabs(a.pos.x) < demi - 2 && std::fabs(a.pos.z) < demi - 2; for (const Boite& b : B) for (Point p : {a.pos, a.tir}) bon &= !(p.x > b.x0 - 0.3f && p.x < b.x1 + 0.3f && p.z > b.z0 - 0.3f && p.z < b.z1 + 0.3f); if (bon) ok.push_back(a); } A = ok;
    for (size_t k = 0; k < A.size(); ++k) casesA[size_t(ix(A[k].pos.x) / 8 * (n / 8 + 1) + ix(A[k].pos.z) / 8)].push_back(int(k));
  }
  bool vue(Point a, Point b) const override {
    const float dx = b.x - a.x, dz = b.z - a.z, dy = b.y - a.y; const int i0 = ix(std::min(a.x, b.x)), i1 = ix(std::max(a.x, b.x));
    for (int i = i0; i <= i1; ++i) { float t0 = 0, t1 = 1; if (std::fabs(dx) > 1e-4f) { const float u = (float(i) * G - demi - a.x) / dx, v = (float(i + 1) * G - demi - a.x) / dx; t0 = std::max(0.f, std::min(u, v)); t1 = std::min(1.f, std::max(u, v)); } if (t0 > t1) continue;
      const int j0 = ix(a.z + dz * (dz > 0 ? t0 : t1)), j1 = ix(a.z + dz * (dz > 0 ? t1 : t0));
      for (int j = j0; j <= j1; ++j) for (int k : cases[size_t(i * n + j)]) { const Boite& q = B[size_t(k)]; float u0 = 0, u1 = 1; const auto axe = [&](float o, float d, float lo, float hi) { if (std::fabs(d) < 1e-6f) { if (o < lo || o > hi) u0 = 2; return; } float u = (lo - o) / d, v = (hi - o) / d; if (u > v) std::swap(u, v); u0 = std::max(u0, u); u1 = std::min(u1, v); };
          axe(a.x, dx, q.x0, q.x1); axe(a.z, dz, q.z0, q.z1); axe(a.y, dy, 0, q.h); if (u0 <= u1) return false; } }
    return true; }
  void abris(Point c, float r, std::vector<Abri>& o) const override { for (int i = ix(c.x - r) / 8; i <= ix(c.x + r) / 8; ++i) for (int j = ix(c.z - r) / 8; j <= ix(c.z + r) / 8; ++j) for (int k : casesA[size_t(i * (n / 8 + 1) + j)]) { const Point d = A[size_t(k)].pos - c; if (d.x * d.x + d.z * d.z < r * r) o.push_back(A[size_t(k)]); } }
  bool passe(Point a, Point b) const { const Point d = unite(b - a), l{d.z * 0.3f, 0, -d.x * 0.3f}; for (float q : {-1.f, 0.f, 1.f}) { const Point u = a + l * q, w = b + l * q; if (!vue({u.x, 0.5f, u.z}, {w.x, 0.5f, w.z})) return false; } return true; }
  bool libre(Point a, Point b) const { if (minces && !passe(a, b)) return false; const float l = norme(b - a); const int m = int(l) + 1; for (int k = 0; k <= m; ++k) { const Point p = a + (b - a) * (float(k) / float(m)); if (plein[size_t(ix(p.x) * n + ix(p.z))]) return false; } return true; }
  int voisinLibre(Point p) const {                                      // case libre la plus proche du point, sans traverser de mur : du bon côté de l'abri
    const int c = ix(p.x) * n + ix(p.z); if (!plein[size_t(c)]) return c; int r = -1; float br = 1e9f; const Point o{p.x, 0.5f, p.z};
    for (int i = -4; i <= 4; ++i) for (int j = -4; j <= 4; ++j) { const int x = c / n + i, z = c % n + j; if (x < 0 || z < 0 || x >= n || z >= n || plein[size_t(x * n + z)]) continue; const Point q = centre(x, z); const float d = norme(q - Point{p.x, 0, p.z}) + (vue(o, {q.x, 0.5f, q.z}) ? 0.f : 100.f); if (d < br) { br = d; r = x * n + z; } }
    return r; }
  bool chemin(Point a, Point b, std::vector<Point>& r) const override {
    const auto t0 = std::chrono::steady_clock::now(); struct Fin { std::chrono::steady_clock::time_point t; double& s; ~Fin() { s += std::chrono::duration<double>(std::chrono::steady_clock::now() - t).count(); } } fin{t0, tempsNav};
    r.clear(); b.x = std::clamp(b.x, -demi + 2, demi - 2); b.z = std::clamp(b.z, -demi + 2, demi - 2); if (libre(a, b)) { r.push_back(b); return true; }
    const int s = voisinLibre(a), d = voisinLibre(b); if (s < 0 || d < 0) return false;
    static thread_local std::vector<float> g; static thread_local std::vector<int> pr; g.assign(size_t(n) * size_t(n), 1e9f); pr.assign(size_t(n) * size_t(n), -1); std::priority_queue<std::pair<float, int>, std::vector<std::pair<float, int>>, std::greater<>> q; const Point D = centre(d / n, d % n);
    g[size_t(s)] = 0; q.push({0, s});
    while (!q.empty()) { const int c = q.top().second; q.pop(); if (c == d) break; const int x = c / n, z = c % n; for (int i = -1; i <= 1; ++i) for (int j = -1; j <= 1; ++j) { const int u = x + i, v = z + j; if ((!i && !j) || u < 0 || v < 0 || u >= n || v >= n || plein[size_t(u * n + v)] || (i && j && (plein[size_t(x * n + v)] || plein[size_t(u * n + z)])) || (minces && !passe(centre(x, z), centre(u, v)))) continue;
          const float w = g[size_t(c)] + (i && j ? 1.414f : 1.f) * G; if (w < g[size_t(u * n + v)]) { g[size_t(u * n + v)] = w; pr[size_t(u * n + v)] = c; q.push({w + norme(centre(u, v) - D), u * n + v}); } } }
    if (pr[size_t(d)] < 0 && d != s) return false; std::vector<Point> br; for (int c = d; c >= 0; c = pr[size_t(c)]) br.push_back(centre(c / n, c % n)); std::reverse(br.begin(), br.end());
    Point o = a; for (size_t k = 1; k < br.size(); ++k) if (!libre(o, br[k])) { r.push_back(br[k - 1]); o = br[k - 1]; } r.push_back(br.back()); if (!plein[size_t(ix(b.x) * n + ix(b.z))] || norme(b - br.back()) < 3) r.push_back(b); return true; }
  static Ville hasard(float demi, uint32_t graine, float densite) {     // symétrique par rapport au centre : aucun camp avantagé
    Ville v(demi); Hasard h{graine}; const int m = int(demi * demi * 4 * densite / 2);
    for (int k = 0; k < m; ++k) { const bool haut = h() < 0.35f; const float x = (h() * 2 - 1) * (demi - 14), z = h() * (demi - 30), l = haut ? 5 + 7 * h() : (h() < 0.5f ? 4 + 4 * h() : 0.5f), p = haut ? 5 + 7 * h() : (l > 1 ? 0.5f : 4 + 4 * h());
      const Boite b{x - l / 2, z - p / 2, x + l / 2, z + p / 2, haut ? 6.f : 1.1f}; bool bon = z - p / 2 > 1; for (const Boite& q : v.B) bon &= b.x1 + 3 < q.x0 || b.x0 - 3 > q.x1 || b.z1 + 3 < q.z0 || b.z0 - 3 > q.z1; if (bon) { v.boite(b); v.boite({-b.x1, -b.z1, -b.x0, -b.z0, b.h}); } }
    v.finir(); return v; }
  // Bâtiment de deux pièces de 8 m en enfilade, murs de 20 cm, portes de 2 m, une caisse dans chacune. Première porte au sud, face à −z.
  static Ville batiment(float caisse = 0) {
    Ville v(40); const float m = 0.1f, h = 3; v.boite({-4 - m, 0, -4 + m, 16, h}); v.boite({4 - m, 0, 4 + m, 16, h}); v.boite({-4, 16 - m, 4, 16 + m, h}); for (float z : {0.f, 8.f}) { v.boite({-4, z - m, 0, z + m, h}); v.boite({2, z - m, 4, z + m, h}); }
    v.boite({-2.6f + caisse, 4.6f, -1.4f + caisse, 5.4f, 1.1f}); v.boite({-2.6f, 12.6f, -1.4f, 13.4f, 1.1f}); v.minces = true; v.finir(); return v; }
  static std::vector<int> pieces(Combat& c) { std::vector<int> r; for (float z : {0.f, 8.f}) r.push_back(c.piece({{-4, 0, z}, {4, 0, z}, {4, 0, z + 8}, {-4, 0, z + 8}}, {{{1, 0, z}, {0, 0, 1}, 2}})); return r; }
};

struct Partie {                                                       // ce que fait le jeu : bouger, tourner, tirer, toucher
  const Ville& V; Combat C; Hasard h; std::vector<float> cadence, recharge, son; long tirs = 0, touches = 0, amis = 0, sansContact = 0, tirsMouvement = 0; double tempsIA = 0, pire = 0; std::vector<double> durees; double erreurAveugle = 0; long aveugles = 0;
  Partie(const Ville& v, const Reglages& r, uint32_t g) : V(v), C(v, r, g), h{brasser(g * 7919u + 1)} {}
  static Point o(const Soldat& s) { return {s.pos.x, s.pos.y + (s.accroupi ? 0.9f : 1.6f), s.pos.z}; }
  void pas(float dt) {
    cadence.resize(C.S.size(), 0); recharge.resize(C.S.size(), 0); son.resize(C.S.size(), 0);
    const double nav = V.tempsNav; const auto t0 = std::chrono::steady_clock::now(); C.pas(dt); const double d = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() - (V.tempsNav - nav); tempsIA += d; pire = std::max(pire, d); durees.push_back(d);
    for (size_t i = 0; i < C.S.size(); ++i) { Soldat& s = C.S[i]; if (!s.vivant()) continue; const Intention& t = s.intention; s.accroupi = t.accroupi; son[i] -= dt; cadence[i] -= dt;
      Point dir = t.destination - s.pos; dir.y = 0; const float l = norme(dir); const float vis = l > 0.05f ? t.vitesse : 0; s.vitesse += std::clamp(vis - s.vitesse, -8 * dt, 5 * dt); if (l > 0.05f) { Point p = s.pos + dir * (std::min(l, s.vitesse * dt) / l);
        if (V.minces) { const auto bute = [&](Point q) { const Point e = unite(q - s.pos) * 0.15f; Point u = s.pos, w = q + e; u.y = w.y = 0.5f; return norme(q - s.pos) > 1e-6f && !V.vue(u, w); }; if (bute(p)) { const Point x{p.x, 0, s.pos.z}, z{s.pos.x, 0, p.z}; p = !bute(x) ? x : !bute(z) ? z : s.pos; } }   // le corps s'arrête au mur ou glisse le long
        s.pos = p; }
      { Point r = t.regard; const float c = dot(r, s.regard), a = 4.2f * dt; if (c < 1 - a * a / 2) { const float cr = s.regard.z * r.x - s.regard.x * r.z, k = cr >= 0 ? a : -a; r = {s.regard.x * std::cos(k) + s.regard.z * std::sin(k), 0, s.regard.z * std::cos(k) - s.regard.x * std::sin(k)}; } s.regard = unite(r); }
      if (s.vitesse > 3 && son[i] <= 0) { son[i] = 0.5f; C.pasEntendu(int(i)); }
      if (t.recharger) { recharge[i] += dt; if (recharge[i] > 2.5f) { s.munitions = 1; recharge[i] = 0; } } else recharge[i] = 0;
      if (t.tir && cadence[i] <= 0 && s.munitions > 0) tir(int(i)); } }
  void tir(int i) {
    Soldat& s = C.S[size_t(i)]; cadence[size_t(i)] = 0.15f; s.munitions -= 1 / 30.f; ++tirs; if (son[size_t(i)] <= 0) { son[size_t(i)] = 0.5f; C.tirEntendu(i); } const Contact* m = C.menace(i); if (!m) ++sansContact; if (s.vitesse > 3) ++tirsMouvement;
    if (m && !m->visible && m->cible >= 0) { ++aveugles; erreurAveugle += double(norme(C.S[size_t(m->cible)].pos - m->pos)); }
    const Point de{s.pos.x, 1.6f, s.pos.z}; Point d = s.intention.tirSur - s.pos; d.y = 0; const float g = (h() + h() + h() - 1.5f) * 2 * s.intention.dispersion, gv = (h() + h() + h() - 1.5f) * 2 * s.intention.dispersion; d = unite(d); d = unite(d + Point{d.z, 0, -d.x} * g);
    const Point cibleP = s.intention.tirSur; const float dc = std::max(1.f, norme(cibleP - s.pos)), pente = (1.1f - 1.6f) / dc + gv; int touche = -1; float bt = 1e9f; struct Pres { int id; float e; }; std::vector<Pres> pres;
    for (size_t k = 0; k < C.S.size(); ++k) { const Soldat& a = C.S[k]; if (int(k) == i || !a.vivant()) continue; Point v = a.pos - s.pos; v.y = 0; const float t = dot(v, d); if (t < 0.4f || t > 250) continue; const float e = norme(v - d * t); if (e > 3) continue;
      const float y = 1.6f + pente * t, haut = a.accroupi ? 1.1f : 1.8f; if (y > -0.5f && y < 3.5f && a.camp != s.camp && V.vue(de, {a.pos.x, 1.7f, a.pos.z})) pres.push_back({int(k), e});
      if (e < 0.25f && y > 0 && y < haut && t < bt && V.vue(de, {a.pos.x, std::min(y, haut), a.pos.z})) { bt = t; touche = int(k); } }
    for (auto p : pres) C.balleProche(p.id, p.e, s.pos);
    if (touche >= 0) { if (C.S[size_t(touche)].camp == s.camp) ++amis; else ++touches; C.blesse(touche, 0.3f + 0.2f * h(), s.pos); } }
  int vivants(int camp) const { int n = 0; for (const Soldat& s : C.S) n += s.camp == camp && s.vivant(); return n; }
};
}  // namespace banc

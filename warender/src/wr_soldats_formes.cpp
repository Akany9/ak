// Formes construites : mannequin de secours et armes. Dimensions des armes DÉCLARÉES d'après leurs longueurs publiées, silhouettes simplifiées.
#include <wr/wr_soldats.hpp>

#include <algorithm>
#include <cmath>

namespace wr::anim {
static constexpr float PI2 = 6.2831853f;
static int8_t n8(float x) { return int8_t(std::lround(std::clamp(x, -1.f, 1.f) * 127)); }

void Forme::triangle(Point a, Point b, Point c, Point na, Point nb, Point nc) {
  for (const auto& [p, n] : {std::pair{a, na}, std::pair{b, nb}, std::pair{c, nc}}) { SommetPerso s{}; s.p[0] = p.x; s.p[1] = p.y; s.p[2] = p.z; s.n[0] = n8(n.x); s.n[1] = n8(n.y); s.n[2] = n8(n.z); s.uv[0] = uv[0]; s.uv[1] = uv[1];
    s.c[0] = uint8_t(rgb >> 16); s.c[1] = uint8_t(rgb >> 8); s.c[2] = uint8_t(rgb); s.c[3] = teinte; s.os[0] = os; s.poids[0] = 255; m.i.push_back(uint32_t(m.s.size())); m.s.push_back(s); }
}
void Forme::boite(Point c, Point d, Quat q, float biseau) {   // biseau : arêtes verticales coupées
  const float b = std::min(biseau, std::min(d.x, d.z) * 0.9f); std::vector<Point> t = b > 0 ? std::vector<Point>{{d.x, 0, d.z - b}, {d.x - b, 0, d.z}, {-d.x + b, 0, d.z}, {-d.x, 0, d.z - b}, {-d.x, 0, -d.z + b}, {-d.x + b, 0, -d.z}, {d.x - b, 0, -d.z}, {d.x, 0, -d.z + b}}
                                                                                     : std::vector<Point>{{d.x, 0, d.z}, {-d.x, 0, d.z}, {-d.x, 0, -d.z}, {d.x, 0, -d.z}};
  const auto P = [&](Point p, float y) { return c + tourner(q, Point{p.x, y, p.z}); }; const Point h = tourner(q, {0, 1, 0});
  for (size_t i = 0; i < t.size(); ++i) { const Point u = t[i], v = t[(i + 1) % t.size()], n = tourner(q, unite(Point{u.z - v.z, 0, v.x - u.x} * -1.f));
    triangle(P(u, -d.y), P(v, d.y), P(v, -d.y), n, n, n); triangle(P(u, -d.y), P(u, d.y), P(v, d.y), n, n, n);
    if (i >= 1 && i + 1 < t.size()) { triangle(P(t[0], d.y), P(v, d.y), P(u, d.y), h, h, h); const Point g = h * -1.f; triangle(P(t[0], -d.y), P(u, -d.y), P(v, -d.y), g, g, g); } }
}
void Forme::tube(Point a, Point b, float ra, float rb, int k, float aplat) {
  const Point z = unite(b - a), x = unite(croix(std::fabs(z.y) > 0.9f ? Point{0, 0, 1} : Point{0, 1, 0}, z)), y = croix(z, x);
  const auto dir = [&](int i) { const float o = PI2 * float(i) / float(k); return x * std::cos(o) + y * (std::sin(o) * aplat); };
  for (int i = 0; i < k; ++i) { const Point u = dir(i), v = dir(i + 1), A = a + u * ra, B = a + v * ra, C = b + v * rb, D = b + u * rb, nu = unite(u), nv = unite(v);
    triangle(A, B, C, nu, nv, nv); triangle(A, C, D, nu, nv, nu); if (ra > 0) triangle(a, B, A, z * -1.f, z * -1.f, z * -1.f); if (rb > 0) triangle(b, D, C, z, z, z); }
}
void Forme::tour(Point c, const std::vector<std::array<float, 2>>& f, int k, float sx, float sz) {   // profil de haut en bas pour une face extérieure
  for (size_t j = 0; j + 1 < f.size(); ++j) { const float dr = f[j + 1][0] - f[j][0], dy = f[j + 1][1] - f[j][1], l = std::max(1e-5f, std::hypot(dr, dy)), nr = -dy / l, ny = dr / l;
    for (int i = 0; i < k; ++i) { const float o = PI2 * float(i) / float(k), q = PI2 * float(i + 1) / float(k); const auto P = [&](float a, size_t e) { return c + Point{std::cos(a) * f[e][0] * sx, f[e][1], std::sin(a) * f[e][0] * sz}; }; const auto N = [&](float a) { return unite(Point{std::cos(a) * nr / sx, ny, std::sin(a) * nr / sz}); };
      if (f[j][0] > 1e-5f) triangle(P(o, j), P(q, j), P(q, j + 1), N(o), N(q), N(q)); if (f[j + 1][0] > 1e-5f) triangle(P(o, j), P(q, j + 1), P(o, j + 1), N(o), N(q), N(o)); } }
}
void Forme::ajouter(const Maillage& o) { const uint32_t b = uint32_t(m.s.size()); m.s.insert(m.s.end(), o.s.begin(), o.s.end()); for (uint32_t i : o.i) m.i.push_back(b + i); }

Modele mannequin() {   // 1,80 m, membres à l'aplomb ; proportions DÉCLARÉES
  Modele m; m.nom = "mannequin"; const int par[NB_OS] = {-1, 0, 1, 2, 3, 1, 5, 6, 0, 8, 9, 10, 9, 12, 13, 14, 9, 16, 17, 18};
  const Point p[NB_OS] = {{0, 0.96f, 0}, {0, 0.95f, 0}, {0.1f, 0.92f, 0}, {0.1f, 0.5f, 0.01f}, {0.1f, 0.09f, 0}, {-0.1f, 0.92f, 0}, {-0.1f, 0.5f, 0.01f}, {-0.1f, 0.09f, 0}, {0, 1.05f, 0}, {0, 1.25f, 0}, {0, 1.5f, 0}, {0, 1.6f, 0.01f},
                          {0.05f, 1.44f, 0}, {0.19f, 1.44f, 0}, {0.21f, 1.16f, 0}, {0.21f, 0.9f, 0.01f}, {-0.05f, 1.44f, 0}, {-0.19f, 1.44f, 0}, {-0.21f, 1.16f, 0}, {-0.21f, 0.9f, 0.01f}};
  for (size_t i = 0; i < NB_OS; ++i) { m.a.parent[i] = par[i]; m.a.t[i] = i ? p[i] - p[size_t(par[i])] : Point{}; m.repos.p[i] = p[i]; }
  const uint32_t peau = 0xc79f80, cuir = 0x33261c, drap = 0xffffff, bas = 0x6a6455;
  for (int l = 0; l < NB_LOD; ++l) { Forme f; const int k = l == 0 ? 12 : l == 1 ? 8 : 5; const auto os = [&](int b, uint32_t c, uint8_t t = 0) { f.os = uint8_t(b); f.rgb = c; f.teinte = t; };
    os(BASSIN_, bas); f.tube({0, 0.86f, 0}, {0, 1.04f, 0}, 0.155f, 0.15f, k, 0.72f); os(VENTRE, drap, 150); f.tube({0, 0.98f, 0}, {0, 1.24f, 0}, 0.165f, 0.165f, k, 0.72f); os(POITRINE, drap, 150); f.tube({0, 1.2f, 0}, {0, 1.42f, 0}, 0.17f, 0.2f, k, 0.66f); f.tube({0, 1.42f, 0}, {0, 1.5f, 0}, 0.2f, 0.08f, k, 0.66f);
    os(COU, peau); f.tube({0, 1.46f, 0}, {0, 1.6f, 0.01f}, 0.058f, 0.055f, k); os(CRANE, peau); f.tour({0, 1.69f, 0.02f}, {{0.f, 0.125f}, {0.05f, 0.11f}, {0.08f, 0.06f}, {0.085f, 0.f}, {0.072f, -0.06f}, {0.045f, -0.11f}, {0.f, -0.12f}}, k, 0.92f, 1.12f);
    f.rgb = 0xffffff; f.teinte = 190; f.tour({0, 1.73f, 0.01f}, {{0.f, 0.13f}, {0.06f, 0.115f}, {0.1f, 0.07f}, {0.112f, 0.f}, {0.125f, -0.025f}}, k, 0.95f, 1.15f);
    for (int g = 0; g < 2; ++g) { const float s = g ? -1.f : 1.f; const int j = g ? CUISSE_D : CUISSE_G, b = g ? BRAS_D_ : BRAS_G_; const auto P = [&](int i) { return p[i]; };
      os(j, bas); f.tube(P(j) + Point{0, 0.03f, 0}, P(j + 1), 0.088f, 0.062f, k); os(j + 1, cuir); f.tube(P(j + 1) + Point{0, 0.03f, 0}, P(j + 2), 0.064f, 0.05f, k); os(j + 2, cuir); f.boite({s * 0.1f, 0.045f, 0.055f}, {0.045f, 0.045f, 0.135f}, {}, 0.03f);
      os(b, drap, 150); f.tube(P(b) + Point{s * -0.02f, 0.03f, 0}, P(b + 1), 0.062f, 0.046f, k); os(b + 1, drap, 150); f.tube(P(b + 1) + Point{0, 0.02f, 0}, P(b + 2), 0.046f, 0.034f, k); os(b + 2, peau); const Point M = P(b + 2); if (l == 2) f.boite(M + Point{0, -0.05f, 0.01f}, {0.02f, 0.06f, 0.04f}, {}, 0.015f); else { f.boite(M + Point{0, -0.04f, 0.01f}, {0.016f, 0.05f, 0.042f}, {}, 0.012f);
        for (int d = 0; d < 5; ++d) { const Point sens = d ? Point{0, -1, 0} : unite(Point{0, -0.7f, 0.7f}), paume{-s, 0, 0}, p0 = M + (d ? Point{0, -0.09f, 0.062f - 0.021f * float(d)} : Point{0, -0.025f, 0.045f}), p1 = p0 + sens * (d == 4 ? 0.032f : 0.04f), p2 = p1 + sens * 0.032f; const Point plier = unite(croix(sens, d ? paume : paume + Point{0, 0, -0.7f})), opp = d ? Point{} : unite(croix(sens, paume));
          m.doigts[size_t(g * 10 + d * 2)] = {p0, plier, opp}; m.doigts[size_t(g * 10 + d * 2 + 1)] = {p1, plier, {}}; os(osDoigt(g, d, 0), peau); f.tube(p0 - sens * 0.008f, p1, 0.0095f, 0.009f, k / 2 + 1); os(osDoigt(g, d, 1), peau); f.tube(p1, p2, 0.009f, 0.0075f, k / 2 + 1); } } }
    for (SommetPerso& v : f.m.s) if (v.os[0] == AVANT_BRAS_G || v.os[0] == AVANT_BRAS_D) { std::array<float, NB_MATRICES> q{}; q[v.os[0]] = 1; torsader(q, {v.p[0], v.p[1], v.p[2]}, m.repos, v.os[0] == AVANT_BRAS_D); int k = 0, reste = 255; for (size_t b = 0; b < q.size() && k < 2; ++b) if (q[b] > 0) { v.os[k] = uint8_t(b); v.poids[k] = uint8_t(k ? reste : std::lround(q[b] * 255)); reste -= v.poids[k++]; } v.poids[0] = uint8_t(v.poids[0] + (k == 1 ? reste : 0)); }
    m.lod[size_t(l)] = std::move(f.m); }
  m.gabarit = mesurerGabarit(m); return m;
}

Maillage maillageArme(const std::string& id) {
  Forme f; f.os = OS_ARME; const uint32_t bois = 0x5a3a20, acier = 0x2a2c2f, toile = 0x4c5136;
  const auto est = [&](const char* s) { return id.find(s) != std::string::npos; };
  const auto crosse = [&](float recul) { f.rgb = bois; f.tube({0, 0.0f, 0.06f}, {0, -0.03f, -0.08f}, 0.02f, 0.02f, 6); f.boite({0, -0.03f, -0.08f - recul / 2}, {0.019f, 0.045f, recul / 2}, autour({1, 0, 0}, -0.12f), 0.008f); };
  const auto canon = [&](float z0, float z1, float r) { f.rgb = acier; f.tube({0, 0.045f, z0}, {0, 0.045f, z1}, r, r, 8); f.boite({0, 0.045f + r + 0.008f, z1 - 0.02f}, {0.003f, 0.01f, 0.004f}); };
  if (est("panzerfaust") || est("rpg") || est("bazooka")) { const bool b = est("bazooka"); f.rgb = b ? toile : 0x6a6a4c; f.tube({0, 0.07f, b ? -0.7f : -0.45f}, {0, 0.07f, b ? 0.75f : 0.35f}, b ? 0.035f : 0.024f, b ? 0.035f : 0.024f, 12); if (!b) { f.tube({0, 0.07f, 0.35f}, {0, 0.07f, 0.45f}, 0.024f, 0.074f, 12); f.tube({0, 0.07f, 0.45f}, {0, 0.07f, 0.6f}, 0.074f, 0.02f, 12); }
    f.rgb = bois; f.boite({0, -0.01f, 0.01f}, {0.014f, 0.05f, 0.02f}); return f.m; }
  if (est("ppsh") || est("thompson") || est("mp40")) { const bool pp = est("ppsh"), mp = est("mp40");
    if (mp) { f.rgb = acier; f.tube({0, 0.04f, -0.3f}, {0, 0.04f, 0}, 0.008f, 0.008f, 6); f.boite({0, 0.01f, -0.3f}, {0.012f, 0.05f, 0.006f}); f.rgb = 0x1c1b1a; f.boite({0, -0.03f, 0}, {0.013f, 0.05f, 0.018f}); f.boite({0, 0.02f, 0.18f}, {0.018f, 0.02f, 0.13f}); } else crosse(0.24f);
    f.rgb = acier; f.boite({0, 0.045f, 0.13f}, {0.019f, 0.022f, 0.15f}); f.tube({0, 0.045f, 0.28f}, {0, 0.045f, pp ? 0.56f : 0.5f}, pp ? 0.019f : 0.012f, pp ? 0.019f : 0.01f, 8);
    if (pp) f.tube({-0.022f, -0.04f, 0.2f}, {0.022f, -0.04f, 0.2f}, 0.07f, 0.07f, 14); else f.boite({0, -0.09f, 0.22f}, {0.01f, 0.1f, 0.017f}); if (est("thompson")) { f.rgb = bois; f.boite({0, 0.015f, 0.36f}, {0.017f, 0.02f, 0.08f}); } return f.m; }
  if (est("mg42") || est("dp28") || est("bar_") || est("pkm") || est("m60")) { const bool mg = est("mg42"), dp = est("dp28"); crosse(0.28f); f.rgb = acier; f.boite({0, 0.045f, 0.15f}, {0.026f, 0.03f, 0.19f}); if (mg) f.boite({0, 0.045f, 0.55f}, {0.022f, 0.022f, 0.24f}); canon(0.3f, dp ? 0.9f : 0.88f, mg ? 0.012f : 0.014f);
    if (dp) f.tube({0, 0.085f, 0.2f}, {0, 0.11f, 0.2f}, 0.13f, 0.12f, 18); else if (mg) f.tube({0.03f, 0.03f, 0.16f}, {0.1f, 0.03f, 0.16f}, 0.05f, 0.05f, 12); else { f.boite({0, -0.05f, 0.16f}, {0.012f, 0.07f, 0.03f}); f.rgb = bois; f.boite({0, 0.03f, 0.42f}, {0.02f, 0.022f, 0.1f}); }
    f.rgb = acier; for (float s : {-1.f, 1.f}) f.tube({0, 0.03f, 0.74f}, {s * 0.03f, 0.0f, 0.46f}, 0.006f, 0.006f, 5); return f.m; }
  if (est("tt33") || est("m1911") || est("beretta") || est("p38") || est("makarov")) { f.rgb = 0x1c1b1a; f.boite({0, -0.03f, 0}, {0.014f, 0.05f, 0.02f}, autour({1, 0, 0}, 0.2f)); f.rgb = acier; f.boite({0, 0.035f, 0.07f}, {0.012f, 0.014f, 0.095f}, {}, 0.003f); f.tube({0, 0.035f, 0.16f}, {0, 0.035f, 0.175f}, 0.006f, 0.006f, 6); f.boite({0, 0.008f, 0.045f}, {0.004f, 0.012f, 0.025f}); return f.m; }
  // fusils et carabine : Mosin 1,23 m, Kar98k 1,11 m, Garand 1,10 m, carabine M1 0,90 m
  const float l = est("mosin") ? 1.23f : est("carbine") ? 0.9f : 1.1f, bout = l - 0.38f; crosse(0.3f); f.rgb = bois; f.boite({0, 0.022f, 0.02f + (bout - 0.14f) / 2}, {0.019f, 0.02f, (bout - 0.14f) / 2}, {}, 0.006f);
  f.rgb = acier; f.boite({0, 0.048f, 0.1f}, {0.014f, 0.016f, 0.11f}); canon(0.18f, bout, 0.0095f); if (est("mosin") || est("kar98")) { f.tube({0, 0.05f, 0.03f}, {-0.05f, 0.03f, 0.03f}, 0.005f, 0.005f, 5); f.tube({-0.05f, 0.03f, 0.03f}, {-0.062f, 0.026f, 0.03f}, 0.011f, 0.011f, 6); }
  f.boite({0, -0.012f, 0.13f}, {0.011f, est("carbine") ? 0.05f : 0.022f, 0.035f}); return f.m;
}
}  // namespace wr::anim

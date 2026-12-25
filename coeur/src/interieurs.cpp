// Bâtiments ouverts : des étages en salles rectangulaires, portes et fenêtres, même plan à chacun, reliés par un escalier droit. Choix et
// plan tirés d'un hachage de la position : le tirage de la ville n'est pas touché, et le plan est le même partout.
// Dimensions DÉCLARÉES : 3 m par étage, murs 0,4 m, portes 1,6 × 2,2 m (1,4 m entre salles), fenêtres 1,2 m de 1 à 2 m du sol ; volées de 4,2 à 4,8 m
// de long, 1,2 m de large, 14 marches de 21 cm, garde-corps d'un mètre. Au-delà de cinq étages, le haut reste plein.
#include <algorithm>
#include <cmath>
#include "g1/monde.hpp"

namespace g1 {
namespace {
constexpr float PLAFOND = 3, EP = 0.2f, SALLE = 9, COTE_MIN = 7, COTE_MAX = 40, HAUTEUR_MIN = 4, VOLEE_L = 1.2f, DALLE = 0.2f; constexpr int ETAGES_MAX = 5, MARCHES = 14, RAMPES = 7;   // EP : demi-épaisseur d'un mur
uint32_t hache(double x, double z, uint32_t k) { uint32_t v = uint32_t(int64_t(std::floor(x * 4))) * 73856093u ^ uint32_t(int64_t(std::floor(z * 4))) * 19349663u ^ k * 83492791u; v ^= v >> 13; v *= 0x5bd1e995u; return v ^ v >> 15; }
float part(uint32_t v) { return float(v & 0xffffu) / 65536.f; }
struct Trou { float u, demi, bas, haut; };
void mur(Interieur& r, bool selonX, float fixe, float u0, float u1, std::vector<Trou> t, float y) {
  const float pied = y > 0 ? 0.f : -1.f;
  const auto pan = [&](float a, float b, float bas, float haut) { if (b - a > 0.01f && haut - bas > 0.01f) r.murs.push_back(selonX ? Pan{(a + b) / 2, fixe, (b - a) / 2, EP, y + bas, y + haut} : Pan{fixe, (a + b) / 2, EP, (b - a) / 2, y + bas, y + haut}); };
  std::sort(t.begin(), t.end(), [](const Trou& a, const Trou& b) { return a.u < b.u; }); float u = u0;
  for (const Trou& q : t) { pan(u, q.u - q.demi, pied, PLAFOND); pan(q.u - q.demi, q.u + q.demi, pied, q.bas); pan(q.u - q.demi, q.u + q.demi, q.haut, PLAFOND); u = q.u + q.demi; }
  pan(u, u1, pied, PLAFOND);
}
// Planchers percés de la trémie, marches et garde-corps. s : le long de la montée ; l : depuis le mur.
void escalier(Interieur& r, float L, float P) {
  const Escalier& e = r.esc; const auto bloc = [&](float s0, float s1, float l0, float l1, float y0, float y1, bool sol) { const float ax = e.x + e.ux * s0 + e.wx * l0, az = e.z + e.uz * s0 + e.wz * l0, bx = e.x + e.ux * s1 + e.wx * l1, bz = e.z + e.uz * s1 + e.wz * l1; r.murs.push_back({(ax + bx) / 2, (az + bz) / 2, std::fabs(bx - ax) / 2, std::fabs(bz - az) / 2, y0, y1, sol}); };
  const float bx = e.x + e.ux * e.course + e.wx * VOLEE_L, bz = e.z + e.uz * e.course + e.wz * VOLEE_L, x0 = std::min(e.x, bx), x1 = std::max(e.x, bx), z0 = std::min(e.z, bz), z1 = std::max(e.z, bz), X = L / 2 - EP, Z = P / 2 - EP;
  for (int n = 1; n < r.niveaux; ++n) { const float y = PLAFOND * float(n); const auto dalle = [&](float a, float b, float c, float d) { if (b - a > 0.01f && d - c > 0.01f) r.murs.push_back({(a + b) / 2, (c + d) / 2, (b - a) / 2, (d - c) / 2, y - DALLE, y, true}); };
    dalle(-X, x0, -Z, Z); dalle(x1, X, -Z, Z); dalle(x0, x1, -Z, z0); dalle(x0, x1, z1, Z); bloc(0, e.course, VOLEE_L, VOLEE_L + 0.08f, y, y + 1, false); if (n == r.niveaux - 1) bloc(-0.08f, 0, 0, VOLEE_L, y, y + 1, false); }
  for (int n = 0; n + 1 < r.niveaux; ++n) { const float y = PLAFOND * float(n);
    for (int k = 0; k < MARCHES; ++k) { const float h = y + PLAFOND * float(k + 1) / float(MARCHES); bloc(e.course * float(k) / MARCHES, e.course * float(k + 1) / MARCHES, 0, VOLEE_L, n ? h - 0.35f : -0.5f, h, true); }
    for (int k = 0; k < RAMPES; ++k) { const float h = y + PLAFOND * float(k) / RAMPES; bloc(e.course * float(k) / RAMPES, e.course * float(k + 1) / RAMPES, VOLEE_L, VOLEE_L + 0.08f, n ? h - 0.2f : 0.f, h + 1.2f, false); } }
  bloc(e.course, e.course + 0.08f, 0, VOLEE_L, 0, PLAFOND - DALLE, false);                          // le dessous de la première volée est clos
}
}  // namespace

void Monde::amenager() {
  interieurs.clear(); portes.clear();
  for (size_t si = 0; si < structures.size(); ++si) {
    Structure& s = structures[si]; s.interieur = -1; const float L = s.c.l, P = s.c.p; if (s.c.role == Role::Pont || s.etat == 2 || s.c.h < HAUTEUR_MIN || std::min(L, P) < COTE_MIN || std::max(L, P) > COTE_MAX || part(hache(s.c.x, s.c.z, 1)) >= s.c.interieur) continue;
    double bas = 1e30, haut = -1e30; for (int i = 0; i <= 4; ++i) for (int j = 0; j <= 4; ++j) { const double lx = (i / 4.0 - 0.5) * L, lz = (j / 4.0 - 0.5) * P, c = dcos(s.c.lacet), n = dsin(s.c.lacet), y = hauteur(s.c.x + lx * c + lz * n, s.c.z - lx * n + lz * c); bas = std::min(bas, y); haut = std::max(haut, y); }
    if (haut - bas > 0.4 || std::fabs(s.y - bas) > 0.4) continue;                                         // le sol est celui du terrain : il doit être plat
    Interieur r; r.structure = int(si); r.plafond = PLAFOND; const int nx = std::clamp(int(L / SALLE), 1, 3), nz = std::clamp(int(P / SALLE), 1, 3), N = nx * nz; const float dx = (L - 2 * EP) / nx, dz = (P - 2 * EP) / nz, x0 = -L / 2 + EP, z0 = -P / 2 + EP;
    const auto rang = [&](int i, int j) { return j * nx + ((j & 1) ? nx - 1 - i : i); };                       // en lacet : chaque salle donne sur la suivante
    r.salles.resize(size_t(N)); for (int j = 0; j < nz; ++j) for (int i = 0; i < nx; ++i) { const float a = x0 + dx * i + EP, b = x0 + dx * (i + 1) - EP, c = z0 + dz * j + EP, d = z0 + dz * (j + 1) - EP; r.salles[size_t(rang(i, j))] = {(a + b) / 2, (c + d) / 2, (b - a) / 2, (d - c) / 2, 0, PLAFOND}; }
    const auto ouvrir = [&](bool selonX, float fixe, float centre, float demi, float sens, int a, int b) { const float u = centre + demi * 0.5f * (part(hache(s.c.x, s.c.z, 10 + uint32_t(r.portes.size()))) * 2 - 1), l = a < 0 ? 1.6f : 1.4f; r.portes.push_back(selonX ? Passage{u, fixe, 0, sens, l, a, b} : Passage{fixe, u, sens, 0, l, a, b}); return Trou{u, l / 2, -1, 2.2f}; };
    // façades : 0 −z, 1 +z, 2 −x, 3 +x ; dégagée si l'on tient à deux devant (les bâtiments voisins ne sont parfois qu'à un mètre)
    struct Facade { int cote, k, salle; bool degagee; }; std::vector<Facade> F; for (int c = 0; c < 4; ++c) for (int k = 0; k < (c < 2 ? nx : nz); ++k) { const int i = c < 2 ? k : c == 2 ? 0 : nx - 1, j = c >= 2 ? k : c == 0 ? 0 : nz - 1; F.push_back({c, k, rang(i, j), false}); bool libre = true; const float w = c < 2 ? dx : dz;
      for (float e : {1.1f, 3.f}) for (float q : {0.f, 0.25f, -0.25f}) { const float lx = c < 2 ? x0 + dx * (k + 0.5f) + q * w : (c == 2 ? -L / 2 - e : L / 2 + e), lz = c < 2 ? (c == 0 ? -P / 2 - e : P / 2 + e) : z0 + dz * (k + 0.5f) + q * w; double x, z; versMonde(s, lx, lz, x, z); const int ce = celluleIndex(x, z); libre &= ce >= 0 && cellules[size_t(ce)].biome != Biome::Eau && std::fabs(hauteur(x, z) - s.y) < 0.8;
        for (size_t o = 0; o < structures.size() && libre; ++o) { if (o == si || structures[o].c.role == Role::Pont) continue; double u, v; versLocal(structures[o], x, z, u, v); libre = std::fabs(u) > structures[o].c.l * 0.5 + 0.8 || std::fabs(v) > structures[o].c.p * 0.5 + 0.8; } }
      F.back().degagee = libre; }
    int p1 = -1, p2 = -1; r.niveaux = std::clamp(int((s.c.h + 0.01f) / PLAFOND), 1, ETAGES_MAX); for (int k = 0; k < int(F.size()); ++k) if (F[size_t(k)].degagee && (p1 < 0 || F[size_t(k)].salle < F[size_t(p1)].salle)) p1 = k; if (p1 < 0) continue;                                                // enclavé : reste plein
    for (int k = 0; k < int(F.size()); ++k) if (F[size_t(k)].degagee && F[size_t(k)].cote != F[size_t(p1)].cote && (p2 < 0 || F[size_t(k)].salle > F[size_t(p2)].salle)) p2 = k;
    // l'escalier : contre un mur sans porte, au fond de préférence (loin de l'entrée), sans boucher de fenêtre si possible
    int mursEsc = -1; if (r.niveaux > 1) { int note = 1 << 20; for (int j = 0; j < nz; ++j) for (int i = 0; i < nx; ++i) for (int c = 0; c < 4; ++c) { const int a = i + (c == 2 ? -1 : c == 3 ? 1 : 0), b = j + (c == 0 ? -1 : c == 1 ? 1 : 0); const bool dehors = a < 0 || b < 0 || a >= nx || b >= nz; int n = (N - 1 - rang(i, j)) * 4 + (hache(s.c.x, s.c.z, 70 + uint32_t(c)) & 1);
        if (dehors) { bool porte = false; for (int p : {p1, p2}) porte |= p >= 0 && F[size_t(p)].cote == c && F[size_t(p)].k == (c < 2 ? i : j); if (porte) continue; n += 2; } else if (std::abs(rang(a, b) - rang(i, j)) == 1) continue;
        const Pan& q = r.salles[size_t(rang(i, j))]; const float lg = 2 * (c < 2 ? q.hx : q.hz); if (n >= note || lg < 6.19f) continue; note = n; mursEsc = rang(i, j) * 4 + c; const float sens = hache(s.c.x, s.c.z, 75) & 1 ? 1.f : -1.f, m = (c & 1) ? 1.f : -1.f; Escalier& e = r.esc; e.salle = rang(i, j); e.course = std::clamp(lg - 2, 4.2f, 4.8f);
        if (c < 2) e = {e.salle, q.x - sens * e.course / 2, q.z + m * q.hz, sens, 0, 0, -m, e.course}; else e = {e.salle, q.x + m * q.hx, q.z - sens * e.course / 2, 0, sens, -m, 0, e.course}; }
      if (mursEsc < 0) r.niveaux = 1; }
    r.plafond = PLAFOND * float(r.niveaux); r.salles.reserve(size_t(N * r.niveaux)); for (int e = 1; e < r.niveaux; ++e) for (int k = 0; k < N; ++k) { Pan q = r.salles[size_t(k)]; q.y0 += PLAFOND * float(e); q.y1 += PLAFOND * float(e); r.salles.push_back(q); }
    for (int e = 0; e < r.niveaux; ++e) { const float y = PLAFOND * float(e); const auto numeroter = [&](Passage& p) { p.y = y; p.a += p.a >= 0 ? e * N : 0; p.b += e * N; };
    const auto facade = [&](int cote, int k, float fixe, float centre, float demi, std::vector<Trou>& t) { int n = -1; for (int q = 0; q < int(F.size()); ++q) if (F[size_t(q)].cote == cote && F[size_t(q)].k == k) n = q; const Facade& f = F[size_t(n)]; const float sens = (cote & 1) ? -1.f : 1.f; if (!f.degagee || mursEsc == f.salle * 4 + cote) return;
      if (!e && (n == p1 || n == p2)) t.push_back(ouvrir(cote < 2, fixe, centre, demi, sens, -1, f.salle)); else { t.push_back({centre, 0.6f, 1, 2}); r.fenetres.push_back(cote < 2 ? Passage{centre, fixe, 0, sens, 1.2f, -1, f.salle} : Passage{fixe, centre, sens, 0, 1.2f, -1, f.salle}); numeroter(r.fenetres.back()); } };
    for (int j = 0; j <= nz; ++j) { std::vector<Trou> t; const float z = z0 + dz * j; for (int i = 0; i < nx; ++i) { const float u = x0 + dx * (i + 0.5f), demi = dx / 2 - 1.5f;                       // murs selon x
        if (j == 0 || j == nz) facade(j ? 1 : 0, i, z, u, demi, t);
        else { const int a = rang(i, j - 1), b = rang(i, j); if (b == a + 1) { t.push_back(ouvrir(true, z, u, demi, 1, a, b)); numeroter(r.portes.back()); } } }
      mur(r, true, z, -L / 2, L / 2, t, y); }
    for (int i = 0; i <= nx; ++i) for (int j = 0; j < nz; ++j) { std::vector<Trou> t; const float x = x0 + dx * i, u = z0 + dz * (j + 0.5f), demi = dz / 2 - 1.5f;                                                                          // murs selon z
      if (i == 0 || i == nx) facade(i ? 3 : 2, j, x, u, demi, t);
      else { const int a = rang(i - 1, j), b = rang(i, j); if (std::abs(a - b) == 1) { t.push_back(ouvrir(false, x, u, demi, b > a ? 1.f : -1.f, std::min(a, b), std::max(a, b))); numeroter(r.portes.back()); } }
      mur(r, false, x, z0 + dz * j + EP, z0 + dz * (j + 1) - EP, t, y); } }
    if (r.niveaux > 1) escalier(r, L, P);
    s.interieur = int(interieurs.size()); for (size_t k = 0; k < r.portes.size(); ++k) { Porte q; q.interieur = s.interieur; q.passage = int(k); versMonde(s, r.portes[k].x, r.portes[k].z, q.wx, q.wz); portes.push_back(q); } interieurs.push_back(std::move(r));
  }
}
Pan Interieur::libre(int k) const {   // la salle, moins la bande que prennent l'escalier et sa trémie
  Pan p = salles[size_t(k)]; if (!monte(k)) return p; const float b = VOLEE_L + 0.1f; if (esc.wx != 0) { p.hx -= b / 2; p.x += esc.wx * b / 2; } else { p.hz -= b / 2; p.z += esc.wz * b / 2; } return p;
}
int Monde::volee(const Interieur& r, const Structure& s, double x, double z, double y, double* le) {
  if (r.niveaux < 2) return -1; double lx, lz; versLocal(s, x, z, lx, lz); const Escalier& e = r.esc; const double u = (lx - e.x) * e.ux + (lz - e.z) * e.uz, l = (lx - e.x) * e.wx + (lz - e.z) * e.wz; if (u < 0 || u > e.course || l < -0.01 || l > VOLEE_L + 0.01) return -1;
  const double h = PLAFOND * u / e.course; const int k = std::clamp(int(std::floor((y - s.y - h) / PLAFOND + 0.5)), 0, r.niveaux - 2); if (le) *le = s.y + PLAFOND * k + h; return k;
}
int Monde::marchesDe(double x, double z, double y, float* o) const {   // la volée qu'il monte, ou dont il touche un bout : giron, hauteur d'une marche, distance depuis la première, hauteur au-dessus du palier du bas, sens de la montée
  for (const Interieur& r : interieurs) { if (r.niveaux < 2) continue; const Structure& s = structures[size_t(r.structure)]; const double q = (s.c.l + s.c.p) * 0.5 + 1; if (s.etat == 2 || std::fabs(x - s.c.x) > q || std::fabs(z - s.c.z) > q) continue;
    double lx, lz; versLocal(s, x, z, lx, lz); const Escalier& e = r.esc; const double u = (lx - e.x) * e.ux + (lz - e.z) * e.uz, l = (lx - e.x) * e.wx + (lz - e.z) * e.wz; if (u < -1 || u > e.course + 1 || l < -0.05 || l > VOLEE_L + 0.05) continue;
    const double h = PLAFOND * std::clamp(u / e.course, 0.0, 1.0); const int k = int(std::floor((y - s.y - h) / PLAFOND + 0.5)); if (k < 0 || k > r.niveaux - 2) continue; double ax, az, bx, bz; versMonde(s, 0, 0, ax, az); versMonde(s, e.ux, e.uz, bx, bz);
    o[0] = e.course / MARCHES; o[1] = PLAFOND / MARCHES; o[2] = float(u); o[3] = float(y - s.y - PLAFOND * k); o[4] = float(bx - ax); o[5] = float(bz - az); return MARCHES; }
  return 0;
}
double Monde::sol(double x, double z, double y) const {
  const double h = hauteur(x, z); int k = 0; const Interieur* r = interieurDe(x, z, k, y); if (!r || r->niveaux < 2) return h; const Structure& s = structures[size_t(r->structure)]; double le; if (const int v = volee(*r, s, x, z, y, &le); v >= 0) { const double t = v ? 1 : (le - s.y) / PLAFOND; return le + (h - s.y) * (1 - t); }
  const int e = k / r->parNiveau(); return e ? s.y + PLAFOND * e : h;
}
float Monde::etage(double x, double z, double y) const { int k = 0; const Interieur* r = interieurDe(x, z, k, y); if (!r || r->niveaux < 2 || y > structures[size_t(r->structure)].y + r->plafond + 1) return 0; const double d = sol(x, z, y) - hauteur(x, z); return d < 0.3 ? 0.f : float(d); }
const Interieur* Monde::interieurDe(double x, double z, int& salle, double y) const {   // salle la plus proche si le point est dans l'épaisseur d'un mur
  for (const Interieur& r : interieurs) { const Structure& s = structures[size_t(r.structure)]; if (s.etat == 2) continue; const double q = (s.c.l + s.c.p) * 0.5; if (std::fabs(x - s.c.x) > q || std::fabs(z - s.c.z) > q) continue;
    double lx, lz; versLocal(s, x, z, lx, lz); if (std::fabs(lx) > s.c.l * 0.5 || std::fabs(lz) > s.c.p * 0.5) continue;
    double bd = 1e30; const int N = r.parNiveau(), e = y < -1e8 ? 0 : std::clamp(int(std::floor((y - s.y + 0.6) / PLAFOND)), 0, r.niveaux - 1); for (size_t k = size_t(e * N); k < size_t(e * N + N); ++k) { const Pan& p = r.salles[k]; const double d = std::max(0.0, std::fabs(lx - p.x) - p.hx) + std::max(0.0, std::fabs(lz - p.z) - p.hz); if (d < bd) { bd = d; salle = int(k); } } return &r; }
  return nullptr;
}
void Monde::versLocal(const Structure& s, double x, double z, double& lx, double& lz) { const double c = dcos(double(s.c.lacet)), n = dsin(double(s.c.lacet)); lx = (x - s.c.x) * c - (z - s.c.z) * n; lz = (x - s.c.x) * n + (z - s.c.z) * c; }
void Monde::versMonde(const Structure& s, double lx, double lz, double& x, double& z) { const double c = dcos(double(s.c.lacet)), n = dsin(double(s.c.lacet)); x = s.c.x + lx * c + lz * n; z = s.c.z - lx * n + lz * c; }
Boite Monde::boitePan(const Structure& s, const Pan& p) const { Boite b; double x, z; versMonde(s, p.x, p.z, x, z); b.cx = float(x); b.cz = float(z); b.cy = float(s.y + (p.y0 + p.y1) * 0.5); b.hx = p.hx; b.hy = (p.y1 - p.y0) * 0.5f; b.hz = p.hz; b.lacet = s.c.lacet; b.groupe = s.interieur; b.active = s.etat != 2; return b; }
int Monde::structureDe(int boite) const { return boite < int(structures.size()) ? boite : proprietaires[size_t(boite) - structures.size()]; }
}  // namespace g1

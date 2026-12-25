// Navigation à pied des unités détaillées : grille de 2 m autour des bâtiments, de l'eau, des pentes et des ponts, puis graphe
// routier pour les longues distances. Coûts entiers et file ordonnée sans ex æquo : même itinéraire partout.
#include <algorithm>
#include <array>
#include <cmath>
#include <queue>
#include "g1/ia_escouade.hpp"
#include "g1/monde.hpp"
#include <wr/anim_scheduler.hpp>

namespace g1 {
using wr::ai::Abri; using wr::ai::Point;
namespace {
constexpr float DETOUR = 8;                    // m, DÉCLARÉ : ce que coûte de passer par une fenêtre plutôt que par une porte
constexpr double MARGE = 0.65, PENTE = 0.9;   // m entre l'axe du corps et un mur (0,35 de corps + 0,3) ; montée admise, sous la limite de 1 du déplacement
struct Local { double x, z; };
Local dans(const Structure& s, double x, double z) { double c = dcos(double(s.c.lacet)), n = dsin(double(s.c.lacet)); return {(x - s.c.x) * c - (z - s.c.z) * n, (x - s.c.x) * n + (z - s.c.z) * c}; }
Local dehors(const Structure& s, double x, double z) { double c = dcos(double(s.c.lacet)), n = dsin(double(s.c.lacet)); return {s.c.x + x * c + z * n, s.c.z - x * n + z * c}; }
bool gene(const Structure& s) { return s.c.role != Role::Pont && !(s.etat == 2 && s.c.h * 0.3 < 1.2); }   // même règle que le déplacement
}  // namespace

int Navigation::ix(double v) const { return std::clamp(int(std::floor((v + moitie_) / PAS)), 0, n_ - 1); }

void Navigation::actualiser() {
  int debout = 0; for (auto& s : m_.structures) debout += s.etat != 2;
  if (n_ && revision_ == m_.revisionTerrain && debout_ == debout && nb_ == m_.structures.size()) return;
  revision_ = m_.revisionTerrain; debout_ = debout; ++version_; moitie_ = m_.taille * 0.5; const int n = int(m_.taille / PAS);
  if (n != n_) { n_ = n; nt_ = (n + COTE - 1) / COTE; ns_ = int(m_.taille / SECTEUR) + 1; tuiles_.assign(size_t(nt_) * nt_, {}); cout_.assign(size_t(n) * n, 0); pere_.assign(size_t(n) * n, -1); vu_.assign(size_t(n) * n, 0); tour_ = 0; nb_ = size_t(-1); }
  if (nb_ == m_.structures.size()) return;
  nb_ = m_.structures.size(); secteurs_.assign(size_t(ns_) * ns_, {}); angles_.assign(nb_, {});
  for (size_t k = 0; k < nb_; ++k) { const Structure& s = m_.structures[k]; double r = dhypot(s.c.l, s.c.p) * 0.5 + 2; auto q = [&](double v) { return std::clamp(int(std::floor((v + moitie_) / SECTEUR)), 0, ns_ - 1); };
    for (int j = q(s.c.z - r); j <= q(s.c.z + r); ++j) for (int i = q(s.c.x - r); i <= q(s.c.x + r); ++i) secteurs_[size_t(j) * ns_ + i].push_back(int(k)); }
}

float Navigation::sol(double x, double z) const {
  double y = m_.hauteur(x, z); if (!ns_) return float(y); auto q = [&](double v) { return std::clamp(int(std::floor((v + moitie_) / SECTEUR)), 0, ns_ - 1); };
  for (int k : secteurs_[size_t(q(z)) * ns_ + q(x)]) { const Structure& s = m_.structures[size_t(k)]; if (s.c.role != Role::Pont || s.etat == 2) continue; Local l = dans(s, x, z); if (std::fabs(l.x) < s.c.l * 0.5 && std::fabs(l.z) < s.c.p * 0.5) y = std::max(y, s.y + s.c.h); }
  return float(y);
}
bool Navigation::degage(double x, double z) const {   // ni mur ni eau à cet endroit précis
  auto q = [&](double v) { return std::clamp(int(std::floor((v + moitie_) / SECTEUR)), 0, ns_ - 1); }; bool pont = false;
  for (int k : secteurs_[size_t(q(z)) * ns_ + q(x)]) { const Structure& s = m_.structures[size_t(k)]; Local l = dans(s, x, z); const double ax = std::fabs(l.x), az = std::fabs(l.z);
    if (s.c.role == Role::Pont) pont |= s.etat != 2 && ax < s.c.l * 0.5 - 0.5 && az < s.c.p * 0.5; else if (gene(s) && ax < s.c.l * 0.5 + 0.4 && az < s.c.p * 0.5 + 0.4) return false; }
  int c = m_.celluleIndex(x, z); return pont || (c >= 0 && m_.cellules[size_t(c)].biome != Biome::Eau);
}
void Navigation::remplir(int ti, int tj) const {
  Tuile& t = tuiles_[size_t(tj) * nt_ + ti]; t.version = version_; t.c.assign(size_t(COTE) * COTE, {}); auto q = [&](double v) { return std::clamp(int(std::floor((v + moitie_) / SECTEUR)), 0, ns_ - 1); };
  for (int j = 0; j < COTE; ++j) for (int i = 0; i < COTE; ++i) {
    const int gi = ti * COTE + i, gj = tj * COTE + j; if (gi >= n_ || gj >= n_) continue; const double x = centre(gi), z = centre(gj); Case& c = t.c[size_t(j) * COTE + i]; double y = m_.hauteur(x, z); bool pont = false, mur = std::fabs(x) > moitie_ - 3 || std::fabs(z) > moitie_ - 3;
    for (int k : secteurs_[size_t(q(z)) * ns_ + q(x)]) { const Structure& s = m_.structures[size_t(k)]; Local l = dans(s, x, z); const double ax = std::fabs(l.x), az = std::fabs(l.z);
      if (s.c.role == Role::Pont) { if (s.etat != 2 && ax < s.c.l * 0.5 && az < s.c.p * 0.5) { y = std::max(y, s.y + s.c.h); pont |= ax < s.c.l * 0.5 - 0.5; } } else if (gene(s) && ax < s.c.l * 0.5 + MARGE && az < s.c.p * 0.5 + MARGE) mur = true; }
    const int ce = m_.celluleIndex(x, z); c.y = float(y); c.plein = mur || (!pont && (ce < 0 || m_.cellules[size_t(ce)].biome == Biome::Eau)); }
}
const Navigation::Case& Navigation::lire(int i, int j) const {
  const Tuile& t = tuiles_[size_t(j / COTE) * nt_ + i / COTE]; if (t.version != version_) remplir(i / COTE, j / COTE); return t.c[size_t(j % COTE) * COTE + i % COTE];
}
bool Navigation::libre(double x, double z) const { return !lire(ix(x), ix(z)).plein; }
bool Navigation::passe(int i, int j, int u, int v) const { const Case &a = lire(i, j), &b = lire(u, v); return !b.plein && b.y - a.y <= PENTE * PAS * (i != u && j != v ? 1.4142 : 1.0); }
bool Navigation::direct(double ax, double az, double bx, double bz) const {
  const double d = dhypot(bx - ax, bz - az); const int k = int(d) + 1; int i = ix(ax), j = ix(az); if (lire(i, j).plein) return false;
  for (int q = 1; q <= k; ++q) { const double t = double(q) / k; const int u = ix(ax + (bx - ax) * t), v = ix(az + (bz - az) * t); if (u == i && v == j) continue; if (!passe(i, j, u, v) || (u != i && v != j && (lire(u, j).plein || lire(i, v).plein))) return false; i = u; j = v; }
  return true;
}
int Navigation::voisinLibre(double x, double z) const {   // case libre la plus proche, de préférence du même côté du mur
  const int i0 = ix(x), j0 = ix(z); if (!lire(i0, j0).plein) return j0 * n_ + i0; int r = -1; double br = 1e9; const float y = sol(x, z) + 0.5f;
  for (int dj = -4; dj <= 4; ++dj) for (int di = -4; di <= 4; ++di) { const int i = i0 + di, j = j0 + dj; if (i < 0 || j < 0 || i >= n_ || j >= n_ || lire(i, j).plein) continue; const double dx = centre(i) - x, dz = centre(j) - z, d = dhypot(dx, dz); if (d >= br) continue;
    float t; int b; const bool mur = d > 1e-3 && m_.physique->raycast(float(x), y, float(z), float(dx), lire(i, j).y + 0.5f - y, float(dz), float(d), t, b) && b >= 0; const double q = d + (mur ? 100 : 0); if (q < br) { br = q; r = j * n_ + i; } }
  return r;
}
bool Navigation::local(Point a, Point b, std::vector<Point>& r) const {
  if (direct(a.x, a.z, b.x, b.z)) { r.push_back({b.x, 0, b.z}); return true; }
  const int s = voisinLibre(a.x, a.z), d = voisinLibre(b.x, b.z); if (s < 0 || d < 0) return false; const int si = s % n_, sj = s / n_, di = d % n_, dj = d / n_;
  const int i0 = std::max(0, std::min(si, di) - 40), i1 = std::min(n_ - 1, std::max(si, di) + 40), j0 = std::max(0, std::min(sj, dj) - 40), j1 = std::min(n_ - 1, std::max(sj, dj) + 40); if ((i1 - i0) > 200 || (j1 - j0) > 200) return false;
  auto h = [&](int i, int j) { const int x = std::abs(i - di), z = std::abs(j - dj); return 10 * std::max(x, z) + 4 * std::min(x, z); };
  using N = std::pair<int, int>; std::priority_queue<N, std::vector<N>, std::greater<N>> q; ++tour_; vu_[size_t(s)] = tour_; cout_[size_t(s)] = 0; pere_[size_t(s)] = -1; q.push({h(si, sj), s}); bool ok = false;
  while (!q.empty()) { const auto [f, c] = q.top(); q.pop(); const int i = c % n_, j = c / n_; if (f > cout_[size_t(c)] + h(i, j)) continue; if (c == d) { ok = true; break; }
    for (int v = j - 1; v <= j + 1; ++v) for (int u = i - 1; u <= i + 1; ++u) { if ((u == i && v == j) || u < i0 || u > i1 || v < j0 || v > j1 || !passe(i, j, u, v)) continue; const bool diag = u != i && v != j; if (diag && (lire(u, j).plein || lire(i, v).plein)) continue;
      const int k = v * n_ + u, w = cout_[size_t(c)] + (diag ? 14 : 10); if (vu_[size_t(k)] == tour_ && w >= cout_[size_t(k)]) continue; vu_[size_t(k)] = tour_; cout_[size_t(k)] = w; pere_[size_t(k)] = c; q.push({w + h(u, v), k}); } }
  if (!ok) return false; std::vector<Point> p; for (int c = d; c >= 0; c = pere_[size_t(c)]) p.push_back({float(centre(c % n_)), 0, float(centre(c / n_))}); std::reverse(p.begin(), p.end());
  Point o = p[0]; if (wr::anim::norme(o - Point{a.x, 0, a.z}) > 1.5f) r.push_back(o); for (size_t k = 1; k < p.size(); ++k) if (!direct(o.x, o.z, p[k].x, p[k].z)) { o = p[k - 1]; r.push_back(o); }
  if (r.empty() || wr::anim::norme(r.back() - p.back()) > 0.1f) r.push_back(p.back()); if (degage(b.x, b.z) && wr::anim::norme(Point{b.x, 0, b.z} - p.back()) < 3) r.push_back({b.x, 0, b.z}); return true;
}
bool Navigation::dansSalle(const Monde& m, Point& p) {
  int k = 0; const double sol = m.hauteur(p.x, p.z); const Interieur* r = m.interieurDe(p.x, p.z, k, sol + p.y); if (!r) return false; const Structure& s = m.structures[size_t(r->structure)]; const Pan q = r->libre(k); double lx, lz, x, z; Monde::versLocal(s, p.x, p.z, lx, lz);
  Monde::versMonde(s, std::clamp(lx, double(q.x - q.hx + 0.45f), double(q.x + q.hx - 0.45f)), std::clamp(lz, double(q.z - q.hz + 0.45f), double(q.z + q.hz - 0.45f)), x, z); p = {float(x), q.y0, float(z)}; return true;
}
// À l'intérieur, les salles sont convexes et se suivent : on va tout droit d'une porte à la suivante, en contournant la cage d'escalier. Dehors, la grille.
bool Navigation::chemin(Point a, Point b, std::vector<Point>& r) const {
  int sa = -1, sb = -1; const double ya = m_.hauteur(a.x, a.z) + a.y; const Interieur *ia = m_.interieurDe(a.x, a.z, sa, ya), *ib = m_.interieurDe(b.x, b.z, sb, m_.hauteur(b.x, b.z) + b.y); if (!ia && !ib) return parDehors(a, b, r); if (ib) dansSalle(m_, b);
  // l'escalier, en trois points : avant la première marche, dessus, après la dernière. u : le long de la montée ; l : depuis le mur
  const auto place = [&](const Interieur& q, float u, float l, float y) { const Escalier& e = q.esc; double x, z; Monde::versMonde(m_.structures[size_t(q.structure)], e.x + e.ux * u + e.wx * l, e.z + e.uz * u + e.wz * l, x, z); return Point{float(x), y, float(z)}; };
  const auto ou = [&](const Interieur& q, Point p) { const Escalier& e = q.esc; double x, z; Monde::versLocal(m_.structures[size_t(q.structure)], p.x, p.z, x, z); return Local{(x - e.x) * e.ux + (z - e.z) * e.uz, (x - e.x) * e.wx + (z - e.z) * e.wz}; };
  const auto volee = [&](const Interieur& q, int k, bool monte, std::vector<Point>& v) { const float y = 3.f * float(k), c = q.esc.course; const std::array<Point, 4> P{place(q, -0.6f, 0.6f, y), place(q, 0.6f, 0.6f, y + 1.8f / c), place(q, c - 0.6f, 0.6f, y + 3 - 1.8f / c), place(q, c + 0.6f, 0.6f, y + 3)}; for (int i = 0; i < 4; ++i) v.push_back(P[size_t(monte ? i : 3 - i)]); };
  const auto degager = [&](const Interieur* q, Point o, std::vector<Point>& v) { if (!q || q->niveaux < 2) return; std::vector<Point> n; const float c = q->esc.course; const double yo = m_.hauteur(o.x, o.z) + o.y; const Structure& s = m_.structures[size_t(q->structure)]; int k = 0; bool dedans = m_.interieurDe(o.x, o.z, k, yo) == q; if (dedans && Monde::volee(*q, s, o.x, o.z, yo) < 0) o.y = std::round(o.y / 3) * 3;   // d'un bout de l'escalier à l'autre, ou de la salle vers un palier : par le côté libre
    for (const Point& p : v) { int kp = 0; const bool la = m_.interieurDe(p.x, p.z, kp, m_.hauteur(p.x, p.z) + p.y) == q; if (dedans && la && std::fabs(p.y - o.y) < 0.2f && q->monte(k) && k == kp) { const Local A = ou(*q, o), B = ou(*q, p); const bool pa = A.z < 1.65 && A.x > -1.8 && A.x < c + 1.8, pb = B.z < 1.65 && B.x > -1.8 && B.x < c + 1.8, ba = A.x < c / 2, bb = B.x < c / 2; if ((pa || pb) && !(pa && pb && ba == bb)) { if (pa) n.push_back(place(*q, ba ? -0.6f : c + 0.6f, 2.1f, p.y)); if (pb) n.push_back(place(*q, bb ? -0.6f : c + 0.6f, 2.1f, p.y)); } }
      n.push_back(p); o = p; k = kp; dedans = la; } v.swap(n); };
  const auto franchir = [&](const Interieur& q, const Passage& p, bool entre, std::vector<Point>& v, double recul = 1.1) { const Structure& s = m_.structures[size_t(q.structure)]; for (float t : {-1.f, 1.f}) { const double e = (entre ? t : -t) * recul; double x, z; Monde::versMonde(s, p.x + p.dx * e, p.z + p.dz * e, x, z); v.push_back({float(x), p.y, float(z)}); } };
  const auto palier = [&](const Interieur& q, int de, int vers, std::vector<Point>& v) { for (int k = de; k != vers; k += vers > de ? 1 : -1) for (const Passage& p : q.portes) if (p.a >= 0 && p.a == std::min(k, vers > de ? k : k - 1) && p.b == p.a + 1) { franchir(q, p, vers > de, v); break; } };
  const auto suite = [&](const Interieur& q, int de, int vers, std::vector<Point>& v) { const int N = q.parNiveau(), a0 = de / N, b0 = vers / N; if (a0 == b0) return palier(q, de, vers, v); palier(q, de, a0 * N + q.esc.salle, v); for (int k = a0; k != b0; k += b0 > a0 ? 1 : -1) volee(q, b0 > a0 ? k : k - 1, b0 > a0, v); palier(q, b0 * N + q.esc.salle, vers, v); };
  if (ia) if (const int k = Monde::volee(*ia, m_.structures[size_t(ia->structure)], a.x, a.z, ya); k >= 0) {   // il part du milieu d'une volée : par le haut ou par le bas, selon où il va
    const int N = ia->parNiveau(); const bool haut = ib == ia && sb / N > k; const float c = ia->esc.course, y = 3.f * float(k + haut); const Point p = place(*ia, haut ? c + 0.6f : -0.6f, 0.6f, y); std::vector<Point> v; if (!chemin(p, b, v)) return false; r.assign(1, p); r.insert(r.end(), v.begin(), v.end()); return true; }
  const auto longueur = [](Point o, const std::vector<Point>& v) { float l = 0; for (Point p : v) { l += wr::anim::norme(p - Point{o.x, 0, o.z}); o = p; } return l; };
  r.clear(); if (ia && ia == ib) { suite(*ia, sa, sb, r); r.push_back(b); degager(ia, a, r); return true; }
  struct Bout { std::vector<Point> v; float l; }; const auto portes = [&](const Interieur* q, Point ici, int salle, bool entre, Point autre) { std::vector<Bout> w; if (!q) { w.push_back({{}, 0}); return w; }
    for (const Passage& p : q->portes) if (p.a < 0) { Bout o; if (entre) { franchir(*q, p, true, o.v); suite(*q, p.b, salle, o.v); o.v.push_back(ici); degager(q, o.v[0], o.v); o.l = longueur(o.v[0], o.v) + wr::anim::norme(o.v[0] - Point{autre.x, 0, autre.z}); } else { suite(*q, salle, p.b, o.v); franchir(*q, p, false, o.v); degager(q, ici, o.v); o.l = longueur(ici, o.v) + wr::anim::norme(o.v.back() - Point{autre.x, 0, autre.z}); } w.push_back(std::move(o)); }
    for (const Passage& p : q->fenetres) { if (p.y > 0) continue; Bout o; const double recul = wr::anim::VAULT_BEFORE_M; if (entre) { franchir(*q, p, true, o.v, recul); suite(*q, p.b, salle, o.v); o.v.push_back(ici); degager(q, o.v[0], o.v); o.l = longueur(o.v[0], o.v) + wr::anim::norme(o.v[0] - Point{autre.x, 0, autre.z}); } else { suite(*q, salle, p.b, o.v); franchir(*q, p, false, o.v, recul); degager(q, ici, o.v); o.l = longueur(ici, o.v) + wr::anim::norme(o.v.back() - Point{autre.x, 0, autre.z}); }
      o.l += DETOUR; w.push_back(std::move(o)); }                                            // par la fenêtre : seulement si la porte fait faire un vrai détour
    std::stable_sort(w.begin(), w.end(), [](const Bout& x, const Bout& y) { return x.l < y.l; }); return w; };
  std::vector<Point> milieu; for (const Bout& s : portes(ia, a, sa, false, b)) for (const Bout& e : portes(ib, b, sb, true, a)) { const Point de = s.v.empty() ? a : s.v.back(), vers = e.v.empty() ? b : e.v[0]; if (!parDehors(de, vers, milieu)) continue;
    r = s.v; r.insert(r.end(), milieu.begin(), milieu.end()); r.insert(r.end(), e.v.begin(), e.v.end()); return true; }
  return false;
}
bool Navigation::parDehors(Point a, Point b, std::vector<Point>& r) const {
  r.clear(); const float lim = float(moitie_) - 4; b.x = std::clamp(b.x, -lim, lim); b.z = std::clamp(b.z, -lim, lim); const double d = dhypot(b.x - a.x, b.z - a.z);
  if (d < 200 && local(a, b, r)) return true; if (d < 40) return false;
  r.clear(); const int u = m_.noeudProche(a.x, a.z), v = m_.noeudProche(b.x, b.z); const std::vector<int> c = m_.chemin(u, v); if (c.empty()) return false;   // graphe routier : seuls les ponts intacts passent
  auto P = [&](int k) { return Point{float(m_.noeuds[size_t(k)].x), 0, float(m_.noeuds[size_t(k)].z)}; }; size_t k = 0; while (k + 1 < c.size() && k < 4 && direct(a.x, a.z, P(c[k + 1]).x, P(c[k + 1]).z)) ++k;
  Point o = a; for (; k < c.size(); ++k) { if (!local(o, P(c[k]), r)) r.push_back(P(c[k])); o = P(c[k]); } return local(o, b, r);
}
void Navigation::abris(Point c, float rayon, std::vector<Abri>& r) const {
  auto q = [&](double v) { return std::clamp(int(std::floor((v + moitie_) / SECTEUR)), 0, ns_ - 1); }; std::vector<int> faits;
  for (int j = q(c.z - rayon); j <= q(c.z + rayon); ++j) for (int i = q(c.x - rayon); i <= q(c.x + rayon); ++i) for (int k : secteurs_[size_t(j) * ns_ + i]) if (std::find(faits.begin(), faits.end(), k) == faits.end()) faits.push_back(k);
  for (int k : faits) { const Structure& s = m_.structures[size_t(k)]; Angles& g = angles_[size_t(k)];
    if (g.version != version_) { g.version = version_; g.a.clear();
      if (s.interieur >= 0 && s.etat != 2) for (const Passage& f : m_.interieurs[size_t(s.interieur)].fenetres) for (float c : {-1.f, 1.f}) { const double u = f.largeur * 0.5 + 0.6; const Local p = dehors(s, f.x + f.dx * 0.7 + f.dz * c * u, f.z + f.dz * 0.7 + f.dx * c * u), t = dehors(s, f.x + f.dx * 0.7, f.z + f.dz * 0.7), o = dehors(s, f.x, f.z); float q; int bt; if (m_.physique->raycast(float(t.x), float(s.y + f.y + 1.6), float(t.z), float(o.x - t.x), 0, float(o.z - t.z), 16, q, bt)) continue; if (c > 0) { const Local a = dehors(s, f.x + f.dx * 0.55, f.z + f.dz * 0.55); g.a.push_back({{float(a.x), f.y, float(a.z)}, {float(a.x), f.y, float(a.z)}}); } g.a.push_back({{float(p.x), f.y, float(p.z)}, {float(t.x), f.y, float(t.z)}}); }   // accroupi sous l'appui, il n'a qu'à se lever ; ou à côté d'une fenêtre, et devant pour tirer
      const double hx = s.c.l * 0.5, hz = s.c.p * 0.5, e = 0.75;
      if (gene(s)) for (int sx : {-1, 1}) for (int sz : {-1, 1}) for (int f : {0, 1}) {   // accroupi un pas derrière l'angle ; pour tirer, un pas de côté
        const Local p = f ? dehors(s, sx * (hx + e), sz * (hz - 0.6)) : dehors(s, sx * (hx - 0.6), sz * (hz + e)), t = f ? dehors(s, sx * (hx + e), sz * (hz + 0.6)) : dehors(s, sx * (hx + 0.6), sz * (hz + e));
        if (std::fabs(p.x) < moitie_ - 4 && std::fabs(p.z) < moitie_ - 4 && degage(p.x, p.z) && degage(t.x, t.z)) g.a.push_back({{float(p.x), 0, float(p.z)}, {float(t.x), 0, float(t.z)}}); } }
    for (const Abri& a : g.a) { const float dx = a.pos.x - c.x, dz = a.pos.z - c.z; if (dx * dx + dz * dz < rayon * rayon) r.push_back(a); } }
}
}  // namespace g1

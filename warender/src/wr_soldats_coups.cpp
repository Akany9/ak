// Corps à corps : que le coup touche, et qu'il s'arrête là. Les deux clips d'une paire (Watch Dogs 2) sont justes à quelques centimètres, sur un sol plat et entre deux corps pareils ; le jeu, lui, a des pentes et des corps à lui.
// Au départ, chacun se place en deux pas au lieu de glisser. Autour du contact, la main va à la surface du corps de l'autre : le buste en prend une part, puis la clavicule, le bras fait le reste. Le reste du temps, aucune main n'entre dans l'autre corps.
// Le corps de l'autre est recalculé depuis son clip, au même instant : pas d'image de retard, pas d'ordre entre les deux hommes. Parts et butées DÉCLARÉES.
#include <algorithm>
#include <cmath>
#include <wr/lift_blend.hpp>
#include <wr/melee.hpp>
#include <wr/wr_soldats.hpp>

namespace wr::anim {
void asseoir(const Armature& a, const Modele& m, PoseOs& p);   // wr_soldats.cpp : une pose de clip mise aux mesures d'un corps
void tournerOs(const Armature& a, PoseOs& p, int os, Quat r);   // wr_soldats_vehicules.cpp
namespace {
constexpr float PI = 3.14159265f, PEAU = 0.004f, POIGNET = 0.035f, LOIN = 0.45f;   // m : marge des jointures, du poignet ; au-delà le coup se perd
Quat lacetQ(float a) { return autour({0, 1, 0}, a); }
Point borne(Point v, float n) { const float l = norme(v); return l > n ? v * (n / l) : v; }
Point jointures(const Modele& m, const Monde& w, int g) { const size_t b = g ? MAIN_D : MAIN_G; return w.p[b] + tourner(w.q[b] * inverse(m.repos.q[b]), m.doigts[size_t(g * 10 + 4)].pivot - m.repos.p[b]); }
// le point du corps où va q : le plus proche s'il est dehors ; s'il est dedans, celui par où il est entré en venant d'avant
Point surface(const Gabarit& G, const Reperes& R, Point q, Point avant) {
  constexpr unsigned P = Gabarit::TORSE | Gabarit::TETE | Gabarit::COU_; Point r = G.repousser(R, q, PEAU, P); if (norme(r - q) > 1e-4f) { if (norme(G.repousser(R, avant, PEAU, P) - avant) < 1e-5f) { float a = 0, b = 1; for (int i = 0; i < 9; ++i) { const float x = (a + b) * 0.5f; const Point y = avant + (q - avant) * x; (norme(G.repousser(R, y, PEAU, P) - y) > 1e-5f ? b : a) = x; } r = avant + (q - avant) * a; }
    for (int k = 0; k < 2; ++k) r = G.repousser(R, r, PEAU, P); return r; }
  float a = PEAU, b = LOIN + 0.1f; if (norme(G.repousser(R, q, b, P) - q) < 1e-5f) return q; for (int i = 0; i < 12; ++i) { const float c = (a + b) * 0.5f; (norme(G.repousser(R, q, c, P) - q) > 1e-5f ? b : a) = c; }
  return q - unite(G.repousser(R, q, b + 0.01f, P) - q) * (b - PEAU);
}
// le poignet toucherait avant les jointures : la main glisse le long du corps, jusqu'à l'endroit où les deux portent ; bras : des jointures au poignet
Point glisser(const Gabarit& G, const Reperes& R, Point j, Point bras) {
  constexpr unsigned P = Gabarit::TORSE | Gabarit::TETE | Gabarit::COU_; const Point j0 = j; for (int k = 0; k < 8; ++k) { const Point w = j + bras, q = G.repousser(R, w, POIGNET, P) - w; if (norme(q) < 0.003f) break; j = surface(G, R, j + q, j + q); } return j0 + borne(j - j0, 0.10f);
}
}  // namespace

void Soldat::toucher(const EntreeSoldat& e, const Modele& m, const Mouvements& M, float echelle, PoseOs& p) {
  if (cacPas_ < melee::PLACE_S && !e.mort) {   // ses pieds : l'un quitte le sol, se pose à sa place, puis l'autre ; d'abord celui qui est le plus loin de la sienne
    const Monde w = deployer(m.a, p); Point la[2], va[2]; float l[2]; for (int g = 0; g < 2; ++g) { la[g] = w.p[g ? PIED_D : PIED_G]; va[g] = versCorps(cacPied_[g], echelle) - la[g]; va[g].y = 0; l[g] = norme(va[g]); } const int un = l[1] > l[0];
    for (int g = 0; g < 2; ++g) { const float u = std::clamp(cacPas_ / melee::PLACE_S * 1.8f - (g == un ? 0.f : 0.8f), 0.f, 1.f), k = minimum_jerk(u); if (l[g] < 0.02f || l[g] > 1.2f) continue; const Point but = la[g] + va[g] * (1 - k) + Point{0, 0.09f * std::min(1.f, l[g] / 0.3f) * std::sin(PI * k), 0}; const int h = g ? CUISSE_D : CUISSE_G; const Quat q = w.q[size_t(h + 2)];
      ikDeuxOs(m.a, p, h, h + 1, h + 2, but); p.q[size_t(h + 2)] = normer(inverse(deployer(m.a, p).q[size_t(h + 1)]) * q); } }
  if (cacPas_ <= 0) cacVu_ = false;
  if (!e.cacAutre || !e.cacAutre->gabarit.fait() || !m.aDoigts() || e.cac >= melee::NB_MOVES) return; const Modele& A = *e.cacAutre; const int mien = M.cac[e.cac][e.cacVictime], sien = M.cac[e.cac][!e.cacVictime]; if (mien < 0 || sien < 0) return;
  if (e.cacLibre == 1 || (e.cacLibre && !e.cacCorps)) { cacVu_ = false; return; }   // le coup part dans le vide : la main suit son geste, elle ne cherche personne
  // un instant de la scène : mon corps et le sien, chacun à sa place ; du repère de la scène au sien
  struct Homme { Monde w; Quat q; Point o; }; const auto homme = [&](int c, const Modele& k, float t, float sol) { Homme h; PoseOs s; Position r; const Mouvement& C = M.clips[size_t(c)]; M.lire(c, std::min(t * C.fps, float(C.images - 1)), false, s, &r); asseoir(M.a, k, s); h.w = deployer(k.a, s); h.q = lacetQ(r.cap); h.o = {r.x, sol, r.z}; return h; };
  const auto chez = [](const Homme& h, Point q) { return tourner(inverse(h.q), q - h.o); }; const auto dehors = [](const Homme& h, Point q) { return h.o + tourner(h.q, q); };
  const Quat S = lacetQ(cacSc_[2]), iL = inverse(lacetQ(lacet_ + decal_)); const auto dansScene = [&](Point c) { const Point d = ou_ + murP_ + tourner(inverse(iL), c * echelle) - Point{cacSc_[0], 0, cacSc_[1]}; return tourner(inverse(S), d); }; const auto versMoi = [&](Point d) { return tourner(iL, tourner(S, d)) * (1 / echelle); };
  Point d[2]; float coup[2] = {}; for (const melee::Strike& k : melee::STRIKES[e.cac]) if (k.from >= 0 && k.victim == e.cacVictime && cacT_ > k.from - k.rise && cacT_ < k.to + k.fall) {   // l'écart au contact, connu d'avance : celui qu'ils auraient à plat, plus la différence de hauteur ; la main le rattrape en chemin, sans saccade
      const float poids = minimum_jerk((cacT_ - k.from + k.rise) / k.rise) * (1 - minimum_jerk((cacT_ - k.to) / k.fall)), t = std::clamp(cacT_, k.from, k.to); const Homme moi = homme(mien, m, t, ou_.y);
      if (e.cacLibre) {   // il est libre : la main va à son vrai corps, là où il se tient
        const Reperes R = reperes(e.cacCorps); const Homme arrive = homme(mien, m, std::max(0.f, k.from - 0.08f), ou_.y); const auto monde = [&](Point q) { return Point{cacSc_[0], 0, cacSc_[1]} + tourner(S, q); };
        for (int g = 0; g < 2; ++g) if (g ? k.right : k.left) { const Point j = monde(dehors(moi, jointures(m, moi.w, g))), but = glisser(A.gabarit, R, surface(A.gabarit, R, j, monde(dehors(arrive, jointures(m, arrive.w, g)))), monde(dehors(moi, moi.w.p[g ? MAIN_D : MAIN_G])) - j), v = tourner(inverse(S), but - j); if (norme(v) < LOIN) { d[g] = d[g] + versMoi(v) * poids; coup[g] = std::max(coup[g], poids); } } continue; }
      const Homme lui = homme(sien, A, t, ou_.y); const Reperes R = reperes(A, lui.w); const Homme arrive = homme(mien, m, std::max(0.f, k.from - 0.08f), ou_.y);
      for (int g = 0; g < 2; ++g) if (g ? k.right : k.left) { const Point j = dehors(moi, jointures(m, moi.w, g)), but = glisser(A.gabarit, R, surface(A.gabarit, R, chez(lui, j), chez(lui, dehors(arrive, jointures(m, arrive.w, g)))), chez(lui, dehors(moi, moi.w.p[g ? MAIN_D : MAIN_G])) - chez(lui, j)), v = dehors(lui, but) - j + Point{0, e.cacSol - ou_.y, 0}; if (norme(v) < LOIN) { d[g] = d[g] + versMoi(v) * poids; coup[g] = std::max(coup[g], poids); } } }
  const Point voulu[2] = {d[0], d[1]};
  const Monde w0 = deployer(m.a, p); if (e.cacLibre) cacVu_ = false; const Homme lui = homme(sien, A, cacT_, e.cacSol); const Reperes R = reperes(A, lui.w); constexpr unsigned CORPS = Gabarit::TORSE | Gabarit::TETE | Gabarit::COU_;
  // une main ne traverse pas : elle s'arrête du côté par où elle arrivait, même si l'autre côté du cou est plus près ; frôler n'est pas traverser
  const bool suit = cacPas_ > 0 && cacVu_; if (!e.cacLibre) for (int g = 0; g < 2; ++g) { for (int tour = 0; tour < 2; ++tour) for (const int k : {0, 1}) { const float marge = k ? POIGNET : PEAU; const Point c = (k ? w0.p[g ? MAIN_D : MAIN_G] : jointures(m, w0, g)) + d[g], q = chez(lui, dansScene(c)); Point r = A.gabarit.repousser(R, q, marge, CORPS); if (norme(r - q) < 1e-5f) continue;
      if (const Point z = cacMain_[g][k]; suit && norme(r - q) > marge && norme(A.gabarit.repousser(R, z, marge, CORPS) - z) < 0.02f) { float a = 0, b = 1; for (int i = 0; i < 9; ++i) { const float x = (a + b) * 0.5f; const Point y = z + (q - z) * x; (norme(A.gabarit.repousser(R, y, marge, CORPS) - y) > 1e-5f ? b : a) = x; } const Point entree = A.gabarit.repousser(R, z + (q - z) * b, marge, CORPS); if (norme(r - z) > norme(entree - z) + 0.06f) r = entree; }
      d[g] = d[g] + versMoi(tourner(lui.q, r - q)); }
    if (suit) { const Point j = jointures(m, w0, g), v = d[g] - cacEcart_[g]; const auto bouge = [&](Point k) { return norme(chez(lui, dansScene(j + k)) - cacMain_[g][0]); }; if (bouge(d[g]) > std::max(0.08f, bouge(cacEcart_[g]))) d[g] = cacEcart_[g] + borne(v, 0.08f); }   // arrêtée net sur la peau, elle a le droit ; projetée plus vite que le geste, non
    cacEcart_[g] = d[g]; for (const int k : {0, 1}) cacMain_[g][k] = chez(lui, dansScene((k ? w0.p[g ? MAIN_D : MAIN_G] : jointures(m, w0, g)) + d[g])); } cacVu_ = !e.cacLibre;
  if (norme(d[0]) + norme(d[1]) < 1e-3f) return; for (Point& v : d) v = borne(v, LOIN);
  // du plus gros au plus fin : le buste se tourne et se penche, la clavicule avance, le bras finit ; la tête garde son regard
  const Quat tete = w0.q[CRANE], main[2] = {w0.q[MAIN_G], w0.q[MAIN_D]}; const auto pivoter = [&](int os, Point bras, Point vers, float part, float max) { const float n = dot(bras, bras); if (n < 1e-4f) return; const Point r = borne(croix(bras, vers) * (part / n), max); if (const float a = norme(r); a > 1e-4f) tournerOs(m.a, p, os, autour(unite(r), a)); };
  { const Point tout = d[0] + d[1]; const Point milieu = (w0.p[BRAS_G_] * norme(d[0]) + w0.p[BRAS_D_] * norme(d[1])) * (1 / std::max(1e-4f, norme(d[0]) + norme(d[1]))); pivoter(VENTRE, milieu - w0.p[VENTRE], norme(d[0]) > 1e-3f && norme(d[1]) > 1e-3f ? tout * 0.5f : tout, 0.40f, 0.26f); }
  // bras trop court : le bassin avance, les pieds ne bougent pas
  { Point manque; const Monde w = deployer(m.a, p); for (int g = 0; g < 2; ++g) { if (norme(d[g]) < 1e-3f) continue; const size_t b = g ? BRAS_D_ : BRAS_G_; const Point v = w0.p[b + 2] + d[g] - w.p[b]; const float l = 0.985f * (norme(w0.p[b + 1] - w0.p[b]) + norme(w0.p[b + 2] - w0.p[b + 1])), n = norme(v); if (n > l && n - l > norme(manque)) manque = v * ((n - l) / n); }
    if (norme(manque) > 1e-3f) { const Point avance = borne(manque * 1.15f, 0.22f); p.bassin = p.bassin + avance; for (const int h : {CUISSE_G, CUISSE_D}) { ikDeuxOs(m.a, p, h, h + 1, h + 2, w0.p[size_t(h + 2)]); p.q[size_t(h + 2)] = normer(inverse(deployer(m.a, p).q[size_t(h + 1)]) * w0.q[size_t(h + 2)]); } } }
  for (int g = 0; g < 2; ++g) { if (norme(d[g]) < 1e-3f) continue; const int b = g ? BRAS_D_ : BRAS_G_; Monde w = deployer(m.a, p); const Point but = w0.p[size_t(b + 2)] + d[g]; pivoter(g ? EPAULE_D : EPAULE_G, w.p[size_t(b)] - w.p[size_t(b - 1)], but - w.p[size_t(b + 2)], 0.35f, 0.21f);
    ikDeuxOs(m.a, p, b, b + 1, b + 2, but); w = deployer(m.a, p); Quat h = main[g];
    if (coup[g] > 0) {   // le poignet a touché le premier : il fléchit, et les jointures finissent sur le corps (20° au plus, DÉCLARÉ)
      const Point j0 = jointures(m, w0, g), bras = j0 - w0.p[size_t(b + 2)], vise = j0 + voulu[g] - w.p[size_t(b + 2)], axe = croix(unite(bras), unite(vise)); if (const float n = norme(axe); n > 1e-3f && dot(bras, vise) > 0) h = autour(axe * (1 / n), std::min(std::asin(std::min(1.f, n)), 0.35f) * coup[g]) * h; }
    p.q[size_t(b + 2)] = normer(inverse(w.q[size_t(b + 1)]) * h); }
  { const Monde w = deployer(m.a, p); p.q[CRANE] = normer(inverse(w.q[COU]) * tete); }
}
}  // namespace wr::anim

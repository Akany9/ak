#include "effets.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include "shaders_g1.hpp"

float Effets::hasard() { g_ ^= g_ << 13; g_ ^= g_ >> 17; g_ ^= g_ << 5; return float(g_ >> 8) / 16777216.f; }
Vec Effets::cone(Vec d, float degres) { d = unitaire(d); const Vec a = unitaire(vect(d, std::fabs(d.y) < 0.9f ? Vec{0, 1, 0} : Vec{1, 0, 0})), b = vect(a, d); const float o = 6.2831853f * hasard(), k = std::sqrt(hasard()) * degres * 0.0174533f; return d * std::cos(k) + (a * std::cos(o) + b * std::sin(o)) * std::sin(k); }
Effets::Particule& Effets::naitre(Sorte s, Vec p, Vec v, float taille, float vie, float attente) {
  if (p_.size() >= 6000) p_.erase(p_.begin(), p_.begin() + 600); Particule x{}; x.p = p; x.v = v; x.taille = taille; x.vie = vie; x.t = -attente; x.c[0] = x.c[1] = x.c[2] = x.c[3] = 1; x.angle = 6.2831853f * hasard(); x.sorte = s; x.graine = hasard(); p_.push_back(x); return p_.back();
}
void Effets::init() {
  static const float Q[18] = {-1, -1, 0, 1, -1, 0, 1, 1, 0, -1, -1, 0, 1, 1, 0, -1, 1, 0}; bgfx::VertexLayout l; l.begin().add(bgfx::Attrib::Position, 3, bgfx::AttribType::Float).end(); vb_ = bgfx::createVertexBuffer(bgfx::makeRef(Q, sizeof Q), l); prog_ = g1shaders::programme("vs_particule", "fs_particule");
}
void Effets::shutdown() { if (bgfx::isValid(vb_)) bgfx::destroy(vb_); if (bgfx::isValid(prog_)) bgfx::destroy(prog_); }

void Effets::explosion(Vec o, float rayon) {   // l'effet d'origine vaut pour une grenade (7 m dans armes.json) ; les longueurs suivent le rayon, les durées sa racine
  const float e = std::clamp(rayon / 7.f, 0.5f, 6.f), d = std::sqrt(e); const Vec haut{0, 1, 0}; const auto entre = [&](float a, float b) { return a + (b - a) * hasard(); }; const auto teinte = [](Particule& p, float r, float g, float b, float a) { p.c[0] = r; p.c[1] = g; p.c[2] = b; p.c[3] = a; };
  l_.push_back({o + haut * (0.9f * e), std::min(60.f, 15.f * e), 0, 1, {0.55f, 0.405f, 0.334f}, true});                                                                                              // lumière EXTRAITE de Ghost Recon (e_explosion_high.xml) : 255 188 155, 15 m, 1 s
  for (int i = 0; i < 3; ++i) { Particule& p = naitre(BOUCHE, o + haut * (0.7f * e), {}, 2.1f * e, 0.2f + 0.05f * float(i)); teinte(p, 1, 0.78f, 0.5f, 0.45f); }                                    // ses trois éclats croisés
  { Particule& p = naitre(BOUCHE, o + haut * (0.5f * e), {}, 4.2f * e, 0.12f); teinte(p, 1, 0.85f, 0.55f, 0.9f); }                                                                             // éclair
  { Particule& p = naitre(ONDE, o + haut * (0.6f * e), {}, 1.5f * e, 0.35f * d); p.croit = 20 * e / d; teinte(p, 0.9f, 0.9f, 0.85f, 0.14f); }                                                   // onde
  for (int i = 0; i < 32; ++i) { Particule& p = naitre(FLAMME, o + haut * (0.3f * e), cone(haut, 88) * (9.4f * entre(0.35f, 1) * e / d), 1.4f * e * entre(0.6f, 1), 0.42f * d * entre(0.8f, 1.3f)); p.air = 2.98f / d; p.croit = 1.6f * e / d; p.tourne = entre(-1.5f, 1.5f); }
  for (int i = 0; i < 6; ++i) { Particule& p = naitre(ETINCELLE, o, cone(haut, 60) * (18.7f * e / d), 0.10f * e, 0.2f * d); p.etire = 0.05f; teinte(p, 1, 0.8f, 0.45f, 0.9f); }
  for (int i = 0; i < 26; ++i) { Particule& p = naitre(ETINCELLE, o + haut * 0.2f, cone(haut, 80) * (49 * entre(0.25f, 1) * d), 0.022f, entre(0.3f, 0.9f)); p.air = 4.8f; p.poids = 1; p.etire = 0.02f; teinte(p, 1, 0.72f, 0.35f, 1); }
  const auto terre = [&](int n, float v, float g, float ouv, float t0, float vie, float att) { for (int i = 0; i < n; ++i) { Particule& p = naitre(MOTTE, o, cone(haut, ouv) * (v * entre(0.4f, 1) * d), t0 * entre(0.4f, 1), vie, att * hasard()); p.poids = g; p.air = 0.25f; p.tourne = entre(-9, 9); const float k = entre(0.6f, 1.1f); teinte(p, 0.36f * k, 0.28f * k, 0.20f * k, 1); } };
  terre(30, 14.6f, 1.7f, 38, 0.10f, 2.2f, 0.04f); terre(80, 24.6f * 0.6f, 2, 30, 0.05f, 2, 0.02f);
  for (int i = 0; i < 24; ++i) { Particule& p = naitre(FUMEE, o, cone(haut, 14) * (15 * entre(0.3f, 1) * e / d), 0.7f * e * entre(0.6f, 1), 1.5f * d); p.poids = 0.9f; p.air = 1.2f; p.croit = 0.9f * e / d; p.tourne = entre(-0.8f, 0.8f); teinte(p, 0.42f, 0.34f, 0.26f, 0.75f); }        // gerbe de terre
  for (int i = 0; i < 12; ++i) { Particule& p = naitre(FUMEE, o, cone(haut, 86) * (6 * entre(0.5f, 1) * e / d), 0.8f * e, 2.2f * d); p.air = 1.8f; p.croit = 0.8f * e / d; p.tourne = entre(-0.4f, 0.4f); teinte(p, 0.52f, 0.45f, 0.36f, 0.55f); }                                           // poussière au ras du sol
  for (int i = 0; i < 12; ++i) { Particule& p = naitre(FUMEE, o + haut * (0.5f * e), cone(haut, 49.5f) * (3 * e / d), 1.5f * e * entre(0.7f, 1), 3.4f * d, 0.09f * float(i) / 3); p.air = 0.65f; p.croit = 0.55f * e / d; p.poids = -0.02f; p.tourne = entre(-0.3f, 0.3f); teinte(p, 0.61f, 0.61f, 0.51f, 0.5f); }
  for (int i = 0; i < 9; ++i) { Particule& p = naitre(FUMEE, o + haut * (0.8f * e), cone(haut, 30) * (2.2f * e / d), 1.5f * e * entre(0.7f, 1), 4 * d, 0.1f); p.air = 0.5f; p.croit = 0.6f * e / d; p.poids = -0.138f; p.tourne = entre(-0.3f, 0.3f); teinte(p, 0.17f, 0.16f, 0.15f, 0.55f); }   // fumée noire qui monte
  for (int i = 0; i < 8; ++i) { Particule& p = naitre(FUMEE, o + haut * (0.6f * e), cone(haut, 81) * (3 * e / d), 2.4f * e, 8 * d, 0.3f); p.air = 0.9f; p.croit = 0.25f * e / d; p.poids = -0.01f; p.tourne = entre(-0.15f, 0.15f); teinte(p, 0.55f, 0.54f, 0.50f, 0.22f); }                  // voile qui traîne
}

void Effets::tir(const RenduArmes& A, int arme, const float* m, bool lanceur, bool poing) {
  const RenduArmes::Modele& M = A.modele(arme); const Vec z = unitaire(direction(m, {0, 0, 1})), b = point(m, M.p[RenduArmes::BOUCHE]); const float k = lanceur ? 1.8f : poing ? 0.7f : 1; const auto teinte = [](Particule& p, float r, float g, float bl, float a) { p.c[0] = r; p.c[1] = g; p.c[2] = bl; p.c[3] = a; };
  { Particule& p = naitre(BOUCHE, b + z * 0.05f, z * 1.5f, (0.10f + 0.06f * hasard()) * k * 1.3f, 0.055f); teinte(p, 1, 0.86f, 0.52f, 1); } if (!poing) { Particule& p = naitre(ETINCELLE, b + z * 0.16f, z * 3, 0.055f * k, 0.05f); p.etire = 0.06f; teinte(p, 1, 0.82f, 0.5f, 0.95f); }
  for (int i = 0; i < (poing ? 2 : 4); ++i) { Particule& p = naitre(ETINCELLE, b, cone(z, 3.2f) * (35 * (0.4f + 0.6f * hasard())), 0.006f, 0.11f); p.etire = 0.012f; teinte(p, 1, 0.8f, 0.45f, 0.8f); }
  for (int i = 0; i < 3; ++i) { Particule& p = naitre(FUMEE, b, cone(z, 10) * (11.7f * (0.3f + 0.7f * hasard())), 0.06f * k, 0.3f); p.air = 9; p.croit = 0.7f * k; teinte(p, 0.75f, 0.74f, 0.70f, 0.16f); }
  { Particule& p = naitre(FUMEE, b, cone(z + Vec{0, 0.4f, 0}, 22) * 0.6f, 0.05f * k, 1.0f, 0.05f); p.air = 1.5f; p.croit = 0.16f * k; p.poids = -0.03f; teinte(p, 0.72f, 0.72f, 0.70f, 0.22f); }
  l_.push_back({b, lanceur ? 12.f : poing ? 5.f : 8.f, 0, lanceur ? 0.12f : 0.05f, {1, 0.80f, 0.55f}, false});
  if (lanceur) { const Vec q = longueur(M.p[RenduArmes::TUYERE]) > 1e-4f ? point(m, M.p[RenduArmes::TUYERE]) : b, r = z * -1;   // souffle arrière : flamme, puis nuage de poussière en cône
    for (int i = 0; i < 9; ++i) { Particule& p = naitre(FLAMME, q, cone(r, 9) * (26 * (0.4f + 0.6f * hasard())), 0.22f, 0.13f); p.croit = 2.5f; p.air = 4; }
    for (int i = 0; i < 26; ++i) { const float h = hasard(); Particule& p = naitre(FUMEE, q, cone(r, 16) * (28 * (0.15f + 0.85f * h)), 0.25f, 1.6f + hasard(), 0.02f * h); p.air = 4.2f; p.croit = 0.9f; p.poids = -0.01f; p.tourne = hasard() - 0.5f; teinte(p, 0.70f, 0.66f, 0.58f, 0.42f); } }
  if (M.douille >= 0) { if (d_.size() >= 200) d_.erase(d_.begin()); Douille d{}; d.modele = M.douille; d.attente = M.verrou == 1 ? 0.55f : M.verrou == 2 ? 0.28f : 0.02f; d.p = point(m, M.p[RenduArmes::EJECTION]); const float cote = M.p[RenduArmes::EJECTION].x > 0.004f ? 1.f : -1.f;   // la droite de l'arme est −x
    d.v = direction(m, {cote * (1.6f + 1.2f * hasard()), 1.3f + 0.9f * hasard(), -0.7f + 0.9f * hasard()}); const float a = std::atan2(z.x, z.z) * 0.5f; d.q[1] = std::sin(a); d.q[3] = std::cos(a); for (float& w : d.w) w = (hasard() - 0.5f) * 50; d.chaleur = 1; d_.push_back(d); }
}

void Effets::chargeur(const RenduArmes& A, int arme, const float* m) {
  if (d_.size() >= 200) d_.erase(d_.begin()); Douille d{}; d.modele = arme; d.chargeur = true; d.centre = A.modele(arme).p[RenduArmes::CHARGEUR]; d.p = point(m, d.centre); d.v = {(hasard() - 0.5f) * 0.6f, -0.3f, (hasard() - 0.5f) * 0.6f}; d.chaleur = 0.3f; const Vec z = direction(m, {0, 0, 1}); const float a = std::atan2(z.x, z.z) * 0.5f; d.q[1] = std::sin(a); d.q[3] = std::cos(a); for (float& w : d.w) w = (hasard() - 0.5f) * 7; d_.push_back(d);
}

void Effets::nappe(Vec c, float R, bool feu, float age, float reste, float dt, const std::function<float(float, float)>& sol) {   // feu : particules EXTRAITES de Crysis (vehicle_fx, fire : durée 1,2 s, taille 1,5 m ; fumée noire : 3 s, 5 m), réduites à une flaque
  const auto n = [&](float parSeconde) { const float v = parSeconde * std::min(dt, 0.05f); return int(v) + (hasard() < v - std::floor(v)); }; const auto teinte = [](Particule& p, float r, float g, float b, float a) { p.c[0] = r; p.c[1] = g; p.c[2] = b; p.c[3] = a; };
  const auto lieu = [&](float r) { const float a = 6.2831853f * hasard(), d = r * std::sqrt(hasard()); Vec p{c.x + d * std::cos(a), 0, c.z + d * std::sin(a)}; p.y = sol(p.x, p.z); if (std::fabs(p.y - c.y) > 1.2f) p.y = c.y; return p; };
  if (feu) { const float f = std::min(1.f, std::min(age * 4 + 0.3f, reste / 4)); if (f <= 0) return; const float aire = R * R;
    for (int i = n(14 * aire * f); i > 0; --i) { Particule& p = naitre(FLAMME, lieu(R * 0.95f) + Vec{0, 0.10f, 0}, {(hasard() - 0.5f) * 0.3f, 1.2f + 1.3f * hasard(), (hasard() - 0.5f) * 0.3f}, (0.26f + 0.30f * hasard()) * (0.5f + 0.5f * f), 0.35f + 0.45f * hasard()); p.croit = -0.30f; p.etire = 0.16f; p.tourne = hasard() * 2 - 1; }
    for (int i = n(2.2f * R * f); i > 0; --i) { Particule& p = naitre(FUMEE, lieu(R * 0.6f) + Vec{0, 0.7f, 0}, {0.3f * hasard(), 1.6f + hasard(), 0.2f * hasard()}, 0.5f, 3 + hasard()); p.croit = 0.55f; p.tourne = hasard() - 0.5f; teinte(p, 0.08f, 0.075f, 0.07f, 0.45f); }
    for (int i = n(5 * f); i > 0; --i) { Particule& p = naitre(ETINCELLE, lieu(R) + Vec{0, 0.3f, 0}, {hasard() - 0.5f, 2 + 2 * hasard(), hasard() - 0.5f}, 0.012f, 1); p.etire = 0.02f; p.air = 0.8f; teinte(p, 1, 0.6f, 0.25f, 0.9f); }
    const float v = 0.75f + 0.25f * hasard(); l_.push_back({c + Vec{0, 0.8f, 0}, 5 + 3 * R, 0, 0.02f, {0.9f * f * v, 0.42f * f * v, 0.14f * f * v}, false}); return; }
  if (reste < 5) return;   // le fumigène est vide : ce qui est dans l'air se dissipe
  for (int i = n(age < 4 ? 40.f : 22.f); i > 0; --i) { const float g = std::min(1.f, 0.25f + age / 4), k = 0.72f + 0.12f * hasard(); Particule& p = naitre(FUMEE, lieu(R * 0.65f * g) + Vec{0, 0.4f + hasard() * R * 0.35f * g, 0}, {(hasard() - 0.5f) * 0.7f, 0.25f * hasard(), (hasard() - 0.5f) * 0.7f}, 1.2f + 0.9f * hasard(), 6 + 2 * hasard()); p.croit = 0.28f; p.air = 0.5f; p.tourne = (hasard() - 0.5f) * 0.4f; teinte(p, k, k, k * 0.98f, 0.95f); }
  for (int i = n(age < 12 ? 20.f : 0.f); i > 0; --i) { Particule& p = naitre(FUMEE, c + Vec{0, 0.08f, 0}, cone({0, 1, 0}, 35) * (2.5f + 2 * hasard()), 0.12f, 1.4f); p.croit = 1.1f; p.air = 1.5f; teinte(p, 0.82f, 0.82f, 0.8f, 0.8f); }
}
void Effets::vehicule(Vec c, float fumee, float flammes, float R, float dt) {
  const auto n = [&](float parSeconde) { const float v = parSeconde * std::min(dt, 0.05f); return int(v) + (hasard() < v - std::floor(v)); }; const auto lieu = [&] { return c + Vec{(hasard() - 0.5f) * 2 * R, (hasard() - 0.3f) * 0.3f, (hasard() - 0.5f) * 2 * R}; };
  for (int i = n(30 * flammes); i > 0; --i) { Particule& p = naitre(FLAMME, lieu(), {(hasard() - 0.5f) * 0.4f, 1.3f + 1.6f * hasard(), (hasard() - 0.5f) * 0.4f}, (0.35f + 0.4f * hasard()) * (0.4f + 0.6f * flammes), 0.4f + 0.5f * hasard()); p.croit = -0.30f; p.etire = 0.16f; p.tourne = hasard() * 2 - 1; }
  for (int i = n(flammes > 0 ? 7 * flammes : 9 * fumee); i > 0; --i) { const float g = flammes > 0 ? 0.08f : 0.62f - 0.45f * fumee; Particule& p = naitre(FUMEE, lieu() + Vec{0, 0.3f, 0}, {0.25f * hasard(), 1.1f + hasard(), 0.2f * hasard()}, 0.25f + 0.3f * flammes, 2.6f + 1.5f * hasard()); p.croit = 0.35f + 0.35f * flammes; p.tourne = hasard() - 0.5f; p.c[0] = p.c[1] = p.c[2] = g; p.c[3] = 0.18f + 0.35f * std::max(fumee, flammes); }
  if (flammes > 0) { const float v = (0.75f + 0.25f * hasard()) * flammes; l_.push_back({c + Vec{0, 0.8f, 0}, 9, 0, 0.02f, {0.9f * v, 0.42f * v, 0.14f * v}, false}); }
}
void Effets::reflet(Vec q, float f) { Particule& p = naitre(BOUCHE, q, {}, 0.10f + 0.22f * f, 0.034f); p.angle = 0.4f; p.graine = 0.3f; p.c[0] = 0.85f; p.c[1] = 0.95f; p.c[2] = 1; p.c[3] = std::min(1.f, f); }
void Effets::pas(float dt, const std::function<float(float, float)>& sol, RenduArmes& A, const float* oeil) {
  dt = std::min(dt, 0.05f); for (Lueur& l : l_) l.t += dt; std::erase_if(l_, [](const Lueur& l) { return l.t >= l.vie; }); std::fill(lueur_, lueur_ + 16, 0.f); float f0 = 0, f1 = 0;
  for (const Lueur& l : l_) { const float u = l.t / l.vie, m = !l.explosion ? 2.2f * (1 - u) : u < 0.0555556f ? 3 * u / 0.0555556f : u < 0.69161f ? 3 - (u - 0.0555556f) / 0.6360544f : 2 * (0.993197f - u) / 0.301587f, d = longueur(l.p - Vec{oeil[0], oeil[1], oeil[2]}), f = std::max(0.f, m) * l.portee / (4 + d); int s; if (f > f0) { std::copy(lueur_, lueur_ + 8, lueur_ + 8); f1 = f0; f0 = f; s = 0; } else if (f > f1) { f1 = f; s = 8; } else continue;
    const float v[8] = {l.p.x, l.p.y, l.p.z, l.portee, l.c[0] * m, l.c[1] * m, l.c[2] * m, 0}; std::copy(v, v + 8, lueur_ + s); }
  for (Particule& p : p_) { p.t += dt; if (p.t < 0) continue; p.v = p.v * std::exp(-p.air * dt) + Vec{0, -9.81f * p.poids * dt, 0}; p.p = p.p + p.v * dt; p.taille += p.croit * dt; p.angle += p.tourne * dt; if (p.sorte == MOTTE || (p.sorte == ETINCELLE && p.poids > 0)) if (const float y = sol(p.p.x, p.p.z); p.p.y < y) { p.p.y = y; p.v = {}; p.tourne = 0; if (p.sorte == ETINCELLE) p.t = p.vie; } }
  std::erase_if(p_, [](const Particule& p) { return p.t >= p.vie; });
  for (Douille& d : d_) { if (d.attente > 0) { d.attente -= dt; continue; } d.t += dt; d.chaleur = std::max(0.2f, d.chaleur - dt * 0.15f);
    if (!d.posee) { d.v.y -= 9.81f * dt; d.p = d.p + d.v * dt; const float w[4] = {d.w[0], d.w[1], d.w[2], 0}, *q = d.q, h = dt * 0.5f; float r[4] = {q[0] + h * (w[0] * q[3] + w[1] * q[2] - w[2] * q[1]), q[1] + h * (w[1] * q[3] + w[2] * q[0] - w[0] * q[2]), q[2] + h * (w[2] * q[3] + w[0] * q[1] - w[1] * q[0]), q[3] - h * (w[0] * q[0] + w[1] * q[1] + w[2] * q[2])}; const float l = 1 / std::sqrt(r[0] * r[0] + r[1] * r[1] + r[2] * r[2] + r[3] * r[3]); for (int k = 0; k < 4; ++k) d.q[k] = r[k] * l;
      const float y = sol(d.p.x, d.p.z) + (d.chargeur ? 0.014f : 0.006f); if (d.p.y < y && d.v.y < 0) { d.p.y = y; if (d.v.y > -0.7f) { d.posee = true; const float a = 6.2831853f * hasard(); const float k = d.chargeur && std::fabs(d.centre.x) < 0.02f ? 0.70710678f : 0.f, c = k > 0 ? k : 1.f, sa = std::sin(a * 0.5f), ca = std::cos(a * 0.5f); d.q[0] = sa * k; d.q[1] = sa * c; d.q[2] = ca * k; d.q[3] = ca * c; } else { d.v = {d.v.x * 0.5f, -d.v.y * 0.35f, d.v.z * 0.5f}; for (float& k : d.w) k = (hasard() - 0.5f) * (d.chargeur ? 8.f : 40.f); } } } }   // couchée au sol, puis immobile
  std::erase_if(d_, [](const Douille& d) { return d.t > (d.chargeur ? 30.f : 12.f); });
  for (const Douille& d : d_) if (d.attente <= 0) { const float x = d.q[0], y = d.q[1], z = d.q[2], w = d.q[3], M[12] = {1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w), d.p.x, 2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w), d.p.y, 2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y), d.p.z}; const float l = longueur(d.p - Vec{oeil[0], oeil[1], oeil[2]}); if (d.chargeur) { const Vec c = direction(M, d.centre); float N[12]; std::memcpy(N, M, sizeof N); N[3] -= c.x; N[7] -= c.y; N[11] -= c.z; if (l < 40) A.chargeur(d.modele, N, {1, 0.3f, 0.3f}, l, 0); } else if (l < 25) A.ajouter(d.modele, M, {1, d.chaleur, 0.1f}, l * 6); }
}

void Effets::dessiner(bgfx::ViewId vue, const float* oeil, const std::function<void()>& uniformes) {
  std::vector<std::pair<float, const Particule*>> L; const Vec o{oeil[0], oeil[1], oeil[2]}; for (const Particule& p : p_) if (p.t >= 0) L.push_back({longueur(p.p - o), &p}); if (L.empty()) return; std::sort(L.begin(), L.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
  uint32_t n = std::min<uint32_t>(uint32_t(L.size()), bgfx::getAvailInstanceDataBuffer(uint32_t(L.size()), sizeof(Inst))); if (!n) return; bgfx::InstanceDataBuffer b; bgfx::allocInstanceDataBuffer(&b, n, sizeof(Inst)); Inst* I = reinterpret_cast<Inst*>(b.data);
  for (uint32_t i = 0; i < n; ++i) { const Particule& p = *L[L.size() - n + i].second; const float u = p.t / p.vie, f = p.sorte == FUMEE ? std::min(1.f, u * 8) * (1 - u) * (1 - u * 0.3f) : p.sorte == FLAMME ? 1.f : p.sorte == MOTTE ? std::min(1.f, (1 - u) * 5) : 1 - u; const Vec e = p.etire > 0 ? p.v * p.etire : Vec{};
    I[i] = {{p.p.x, p.p.y, p.p.z, p.taille}, {p.c[0], p.c[1], p.c[2], p.c[3] * f}, {float(p.sorte), u, p.graine, p.angle}, {e.x, e.y, e.z, 0}}; }
  uniformes(); bgfx::setVertexBuffer(0, vb_); bgfx::setInstanceDataBuffer(&b); bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_DEPTH_TEST_LESS | BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_INV_SRC_ALPHA)); bgfx::submit(vue, prog_);
}

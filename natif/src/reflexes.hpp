// reflexes : ce que fait un corps qui tombe tant que ses muscles répondent. Rien d'animé : des forces entre ses propres segments, chaque poussée a sa réaction.
//   debout  : la jambe d'appui porte son poids, le buste cherche la verticale, un pied part se poser là où il tomberait, les bras font balancier, une main va à la blessure
//   en chute: les mains vont devant lui, la tête se retient ; lancé, il se ramasse, genoux et menton vers la poitrine
// Tout s'éteint avec les muscles. Les valeurs suivent sa carrure (wr/body_build.hpp) : un homme lourd ou chargé se rattrape moins bien. Gains DÉCLARÉS.
#pragma once
#include <wr/body_build.hpp>
#include <algorithm>
#include <cmath>

namespace reflexe {
using JPH::Vec3; using JPH::BodyID;
constexpr float PAS_DUREE = 0.30f, PAS_SEUIL = 0.09f, PARE_S = 0.8f, PARE_N = 260; constexpr int PAS_MAX = 6;   // s ; m entre ses pieds et le point où il tomberait ; s, N/m : mains devant lui ; pas de rattrapage
struct Corps {                                                               // ce que les réflexes savent du corps, segments de ragdoll.cpp
  BodyID bassin, buste, tete, cuisse[2], tibia[2], pied[2], bras[2], main[2]; };
struct Etat { wr::body::Build k; bool lutte = false, tombe = false; int pas = 0, vole = -1, blesse = 0, main = -1; float h0 = 0, pasT = 0, phase = 0; Vec3 depart = Vec3::sZero(), plaie = Vec3::sZero(); };   // blesse : 1 tête, 2 torse, 3 bras, 4 jambe gauche, 5 jambe droite ; vole : le pied en l'air ; plaie : dans le repère du buste
inline Vec3 borne(Vec3 f, float n) { const float l = f.Length(); return l > n ? f * (n / l) : f; }

// vif : ce qui reste de force, 1 à 0 ; sol : hauteur du terrain sous lui ; vivant : il se protège
inline void pas(JPH::BodyInterface& bi, const Corps& c, Etat& e, float vif, float age, float dt, float sol, bool vivant) {
  const auto P = [&](BodyID b) { return Vec3(bi.GetCenterOfMassPosition(b)); }; const auto V = [&](BodyID b) { return bi.GetLinearVelocity(b); };
  const auto paire = [&](BodyID a, BodyID b, Vec3 f) { bi.AddForce(a, f); bi.AddForce(b, -f); };
  const Vec3 pb = P(c.bassin), pt = P(c.buste), vb = V(c.bassin), vt = V(c.buste), v = vb * 0.45f + vt * 0.55f; const float force = e.k.control(), kg = e.k.total(), h = pb.GetY() - sol; e.phase += dt;
  const Vec3 dos = (pt - pb).NormalizedOr(Vec3::sAxisY()); Vec3 lat = Vec3(P(c.cuisse[0]) - P(c.cuisse[1])); lat.SetY(0); lat = lat.NormalizedOr(Vec3::sAxisX());   // lat : sa gauche
  if (e.lutte && !e.tombe && (vif < 0.10f || h < 0.62f * e.h0 || dos.GetY() < 0.42f || (age > 0.15f && Vec3(v.GetX(), 0, v.GetZ()).Length() > 2.6f + 0.8f * force) || e.pas > PAS_MAX)) e.tombe = true;
  if (e.lutte && !e.tombe) { const float tient = std::min(1.f, vif * 1.15f) * force;
    const float w = std::sqrt(9.81f / std::max(0.4f, h)); const Vec3 com = pb * 0.45f + pt * 0.55f; const Vec3 chute(com.GetX() + v.GetX() / w, sol, com.GetZ() + v.GetZ() / w);   // le point où il faudrait un pied pour s'arrêter
    const Vec3 f0 = P(c.pied[0]), f1 = P(c.pied[1]); const auto loin = [&](Vec3 p) { return Vec3(chute.GetX() - p.GetX(), 0, chute.GetZ() - p.GetZ()); };
    // un pas : le pied le plus en retard part ; la jambe blessée ne sert pas d'appui, donc c'est elle qui part la première
    if (e.vole < 0) { const Vec3 mi = (f0 + f1) * 0.5f; if (loin(mi).Length() > PAS_SEUIL && age > 0.05f) { if (e.pas >= PAS_MAX) ++e.pas; else { e.vole = e.blesse == 4 && !e.pas ? 0 : e.blesse == 5 && !e.pas ? 1 : loin(f0).LengthSq() > loin(f1).LengthSq() ? 0 : 1; e.depart = P(c.pied[e.vole]); e.pasT = 0; ++e.pas; } } }
    const int appui = e.vole >= 0 ? 1 - e.vole : -1; const auto porte = [&](int j) { return e.blesse == 4 + j ? 0.35f : 1.f; };
    // l'appui : chaque pied au sol pousse le bassin le long de sa jambe. Penché, il pousse de travers, et il tombe comme on tombe
    const float dh = e.h0 * 0.965f - h, haut = std::clamp(kg * 9.81f * 0.88f + 1500 * dh - 170 * vb.GetY(), 0.f, kg * 17.f) * std::min(1.f, tient); const float n = appui >= 0 ? 1.f : 2.f;
    for (int j = 0; j < 2; ++j) if (j != e.vole && P(c.pied[j]).GetY() - sol < 0.22f) { const Vec3 u = (pb - P(c.pied[j])).NormalizedOr(Vec3::sAxisY()); if (u.GetY() < 0.5f) continue; const Vec3 f = u * (haut / n * porte(j) / std::max(0.7f, u.GetY())); bi.AddForce(c.bassin, f * 0.55f); bi.AddForce(c.buste, f * 0.45f); bi.AddForce(c.pied[j], -f); }
    { const Vec3 T = borne(dos.Cross(Vec3::sAxisY()) * (240 * force) - bi.GetAngularVelocity(c.buste) * 16, 170 * force) * std::min(1.f, vif * 1.2f); bi.AddTorque(c.buste, T); if (appui >= 0) bi.AddTorque(c.cuisse[appui], -T); else { bi.AddTorque(c.cuisse[0], T * -0.5f); bi.AddTorque(c.cuisse[1], T * -0.5f); } }   // les hanches redressent le buste
    if (e.vole >= 0) { e.pasT += dt; const float u = std::min(1.f, e.pasT / PAS_DUREE), k = u * u * (3 - 2 * u); const Vec3 but = Vec3(chute.GetX(), sol + 0.07f, chute.GetZ()) + (chute - pb) * Vec3(0.25f, 0, 0.25f) + lat * (e.vole ? -0.09f : 0.09f), vise = e.depart + (but - e.depart) * k + Vec3(0, 0.55f * u * (1 - u), 0);
      const Vec3 f = borne((vise - P(c.pied[e.vole])) * 900 - (V(c.pied[e.vole]) - vb * 0.6f) * 38, 330 * force) * std::min(1.f, vif * 1.3f) * porte(e.vole); paire(c.pied[e.vole], c.bassin, f); if (u >= 1 || (u > 0.7f && P(c.pied[e.vole]).GetY() - sol < 0.09f)) e.vole = -1; } }
  if (!vivant && age > 1.8f && h > 0.34f && vb.Length() < 0.9f) bi.AddForce(c.bassin, lat * ((dos.Dot(lat) > 0 ? 1.f : -1.f) * kg * std::min(8.f, 1.3f + 5 * (age - 1.8f))));   // resté à genoux, plié : plus rien ne l'équilibre, il bascule sur le côté
  // les bras : l'un à la blessure, l'autre fait balancier ; en chute, devant lui
  const Vec3 f(v.GetX(), 0, v.GetZ()); const float va = f.Length(); const Vec3 av = va > 0.05f ? f / va : Vec3::sZero(); const bool debout = e.lutte && !e.tombe; const float pare = vivant ? std::max(0.f, 1 - age / PARE_S) : debout ? 0 : vif * 0.7f;
  for (int g = 0; g < 2; ++g) { const Vec3 cote = lat * (g ? -1.f : 1.f), p = P(c.main[g]); Vec3 F = Vec3::sZero();
    if (g == e.main && (debout || pare < 0.35f) && vif > 0.05f) { const Vec3 but = Vec3(bi.GetWorldTransform(c.buste) * e.plaie); F = borne((but - p) * 420 - (V(c.main[g]) - vt) * 14, 95) * std::min(1.f, vif * 1.4f); }
    else if (debout) { const float tour = e.phase * 9 + (g ? 1.7f : 0); const Vec3 but = pt + cote * 0.52f + Vec3(0, 0.10f + 0.16f * std::sin(tour), 0) - av * (0.20f + 0.12f * std::cos(tour)); F = borne((but - p) * 170 - (V(c.main[g]) - vt) * 9, 60) * std::min(1.f, vif * 1.3f) * std::clamp((va - 0.25f) * 1.6f, 0.f, 1.f); }
    else if (pare > 0 && va > 0.6f) { const Vec3 but = pt + av * 0.48f + cote * 0.20f + Vec3(0, std::max(-0.45f, sol + 0.06f - pt.GetY()), 0); F = borne((but - p) * PARE_N - (V(c.main[g]) - vt) * 9, 90) * pare; }
    paire(c.main[g], c.buste, F * std::min(1.1f, e.k.strength())); }
  if (pare > 0 && va > 0.6f && !debout) paire(c.tete, c.buste, (Vec3(0, 0.5f, 0) - av) * (45 * pare));
  // lancé et tournant : il se ramasse
  if (vivant && !debout && age > 0.12f) if (const float tourne = std::clamp((bi.GetAngularVelocity(c.buste).Length() - 2.5f) / 4, 0.f, 1.f) * std::max(0.f, 1 - age / 1.6f); tourne > 0) { for (int j = 0; j < 2; ++j) paire(c.tibia[j], c.buste, borne((pt - P(c.tibia[j])) * 260, 130) * tourne); paire(c.tete, c.buste, borne((pb - P(c.tete)) * 60, 30) * tourne); }
}
}  // namespace reflexe

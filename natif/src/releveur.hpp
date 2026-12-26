// releveur : un vivant renversé, du corps mou au vrai clip de relèvement. Partagé par l'affichage et le test.
#pragma once
#include <algorithm>
#include <cmath>
#include "ragdoll.hpp"

struct Releveur {
  static constexpr float PAS_MPS = 1.0f, ELAN = 1.2f, PRES = 0.12f, SOUFFLE_S = 0.55f, POSE_M = 0.30f;   // m/s et m/s² : il revient à sa place en marchant ; m : si près, il ne bouge pas exprès ; s : debout, il reprend d'abord son équilibre ; m : bassin plus haut, il n'est pas encore couché. DÉCLARÉS
  uint8_t cote = 0; bool pose = false, arme = true, poing = false, fini = false; float t0 = 0, cap = 0, x = 0, z = 0, rx = 0, rz = 0, v = 0, ax = 0, az = 0, vu = -9, repos = 0;
  static wr::anim::Point rot(float a, wr::anim::Point q) { return {q.x * std::cos(a) + q.z * std::sin(a), 0, q.z * std::cos(a) - q.x * std::sin(a)}; }
  // En l'air seulement : son élan l'amène là où, le clip joué, il sera debout où le cœur l'attend. Au sol, plus rien ne le pousse : il se retient.
  static void guider(uint32_t cle, float t, Ragdolls& R, const wr::anim::Mouvements* M, float taille, const wr::anim::EntreeSoldat& E) {
    namespace g = wr::getup; wr::anim::Point d; if (M) { wr::anim::Point av, ga; R.poitrine(cle, av, ga); if (const auto r = wr::anim::releve(*M, uint8_t(g::side(av.y, ga.y)), E.arme, E.famille == wr::handling::Family::Pistol); r.clip >= 0) d = rot(R.cap(cle) - r.cap, {r.trajet.x * taille, 0, r.trajet.z * taille}); }
    const float u = std::clamp(1 + t / std::max(0.3f, E.projDuree), 0.f, 1.f), k = u * u * (3 - 2 * u); R.guider(cle, E.x - d.x * k, E.z - d.z * k, t < 0 ? 1.f : 0.f); R.retenir(cle, t > 0);
  }
  // t : s depuis l'atterrissage. Son corps roule et s'arrête ; ce qui touche le sol choisit le clip, posé là où sont vraiment son bassin et sa tête, et qui n'en bouge plus : mains, genoux et pieds portent là où ils se posent.
  void pas(uint32_t cle, float t, const Ragdolls& R, const wr::anim::Mouvements& M, float taille, wr::anim::EntreeSoldat& E) {
    namespace g = wr::getup; if (t < vu) *this = {}; vu = t; if (fini) { E.projete = 0; return; } if (!cote) {   // vu : renversé une deuxième fois, tout recommence
      arme = E.arme; poing = E.famille == wr::handling::Family::Pistol;
      if (t <= 0 || !g::ready(t, R.place(cle).y < POSE_M + E.y ? R.lent(cle) : 0.f, g::clip(g::Side::Back, arme, poing))) return; wr::anim::Point av, ga; R.poitrine(cle, av, ga); const g::Side q = g::side(av.y, ga.y); if (wr::anim::releve(M, uint8_t(q), arme, poing).clip < 0) return;
      cote = uint8_t(q); t0 = g::start(t, g::clip(q, arme, poing), float((cle * 2654435761u >> 9) % 101) / 100); }
    const auto r = wr::anim::releve(M, cote, arme, poing); const float T = t - t0;
    if (T < 0 || !pose) { pose = T >= 0; const wr::anim::Point q = R.place(cle), h = rot(cap = R.cap(cle) - r.cap, {r.hanches.x * taille, 0, r.hanches.z * taille}); x = q.x - h.x; z = q.z - h.z; }
    const float c = std::max(0.f, T - g::HOLD_S); E.projete = 0; if (c >= r.fin) { const wr::anim::Point f = rot(cap, {r.trajet.x * taille, 0, r.trajet.z * taille}); fini = true; rx = x + f.x - E.x; rz = z + f.z - E.z; ax = E.x; az = E.z; return; }
    E.sol = cote; E.solT = c; E.arme = arme; E.x = x; E.z = z; E.lacet = cap;
  }
  // Debout. Ce qui le sépare de sa place, il le fait en marchant : départ et arrivée en douceur. Tout près, il attend d'avoir à bouger. Faux : il y est.
  bool rejoindre(float dt, wr::anim::EntreeSoldat& E) {
    if (!fini) return true; if ((repos += dt) < SOUFFLE_S) { ax = E.x; az = E.z; E.x += rx; E.z += rz; return !E.mort; } const float d = std::hypot(rx, rz), va = dt > 1e-4f ? std::hypot(E.x - ax, E.z - az) / dt : 0.f; ax = E.x; az = E.z; if (d > 6 || E.mort) return false;
    const float but = d > PRES || v > 0.05f ? std::min(PAS_MPS, std::sqrt(2 * ELAN * 0.7f * d)) : std::min(PAS_MPS, 0.3f * va); v += std::clamp(but - v, -2 * ELAN * dt, ELAN * dt); const float n = std::min(d, v * dt); if (d < 0.004f) return false; rx -= rx / d * n; rz -= rz / d * n; E.x += rx; E.z += rz; return true;
  }
  float part(float t) const { if (!cote) return 1; const float u = std::clamp((t - t0) / wr::getup::TAKE_S, 0.f, 1.f); return 1 - u * u * u * (u * (6 * u - 15) + 10); }   // ce qui reste du corps mou : son écart à la pose du clip s'éteint, vitesse et accélération nulles aux deux bouts
};

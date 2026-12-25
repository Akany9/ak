// releveur : un vivant renversé, du corps mou au vrai clip de relèvement. Partagé par l'affichage et le test.
#pragma once
#include <algorithm>
#include <cmath>
#include "ragdoll.hpp"

struct Releveur {
  uint8_t cote = 0; bool pose = false, arme = true, poing = false; float t0 = 0, cap = 0, x = 0, z = 0, dx = 0, dz = 0, ox = 0, oz = 0;
  static wr::anim::Point rot(float a, wr::anim::Point q) { return {q.x * std::cos(a) + q.z * std::sin(a), 0, q.z * std::cos(a) - q.x * std::sin(a)}; }
  // t : s depuis l'atterrissage. Son corps roule et s'arrête ; ce qui touche le sol choisit le clip, posé là où sont vraiment son bassin et sa tête. Le trajet du clip compris, il finit debout là où le cœur l'attend.
  void pas(uint32_t cle, float t, const Ragdolls& R, const wr::anim::Mouvements& M, float taille, wr::anim::EntreeSoldat& E) {
    namespace g = wr::getup; if (!cote) { arme = E.arme; poing = E.famille == wr::handling::Family::Pistol;
      if (t <= 0 || !g::ready(t, R.lent(cle), g::clip(g::Side::Back, arme, poing))) return; wr::anim::Point av, ga; R.poitrine(cle, av, ga); const g::Side q = g::side(av.y, ga.y); if (wr::anim::releve(M, uint8_t(q), arme, poing).clip < 0) return;
      cote = uint8_t(q); t0 = g::start(t, g::clip(q, arme, poing), float((cle * 2654435761u >> 9) % 101) / 100); }
    const auto r = wr::anim::releve(M, cote, arme, poing); const float T = t - t0;
    if (T < 0 || !pose) { pose = T >= 0; const wr::anim::Point q = R.place(cle), h = rot(cap = R.cap(cle) - r.cap, r.hanches * taille), f = rot(cap, r.trajet * taille); x = q.x - h.x; z = q.z - h.z; dx = E.x - x - f.x; dz = E.z - z - f.z; if (std::hypot(dx, dz) > 3) dx = dz = 0; ox = E.x; oz = E.z; }
    const float c = std::max(0.f, T - g::HOLD_S), u = std::clamp(c / r.fin, 0.f, 1.f), k = u * u * (3 - 2 * u); E.projete = 0; if (u >= 1) return;
    E.sol = cote; E.solT = c; E.arme = arme; const float ex = E.x - ox, ez = E.z - oz; E.x = x + dx * k + ex; E.z = z + dz * k + ez; E.lacet = cap;
  }
  float part(float t) const { if (!cote) return 1; const float u = std::clamp((t - t0) / wr::getup::TAKE_S, 0.f, 1.f); return 1 - u * u * u * (u * (6 * u - 15) + 10); }   // ce qui reste du corps mou : son écart à la pose du clip s'éteint, vitesse et accélération nulles aux deux bouts
};

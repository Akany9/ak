// Civils : wr::ai::Foule (calme → doute → fuite) branchée sur le Monde. Ils vont d'une façade à une autre dans leur quartier, s'y adossent,
// fuient les tirs et les explosions, et meurent comme tout le monde. Nombre par quartier : "civils" dans le scénario.
#include <algorithm>
#include <cmath>
#include "g1/ia_escouade.hpp"
#include "g1/monde.hpp"

namespace g1 {
using wr::ai::EtatCivil; using wr::ai::Point;

void IaEscouade::peupler() {   // endroits où s'adosser : devant les façades dégagées ; tirage à part, la partie n'en dépend pas
  Rng r(m_.D.scenario.graine * 97 + 13);
  for (const QuartierCfg& q : m_.D.scenario.quartiers) { if (q.civils <= 0) continue; std::vector<int> ici;
    for (const Structure& s : m_.structures) { if (s.c.role == Role::Pont || s.etat == 2 || s.c.x < q.x0 || s.c.x > q.x1 || s.c.z < q.z0 || s.c.z > q.z1) continue;
      for (int c = 0; c < 4; ++c) { const double sx = c == 2 ? -1 : c == 3 ? 1 : 0, sz = c == 0 ? -1 : c == 1 ? 1 : 0, u = (r.unif() - 0.5) * 0.6, lx = c < 2 ? u * s.c.l : sx * (s.c.l * 0.5 + 0.55), lz = c < 2 ? sz * (s.c.p * 0.5 + 0.55) : u * s.c.p; double x, z, cx, cz, dx, dz;
        Monde::versMonde(s, lx, lz, x, z); Monde::versMonde(s, lx + sx * 2.5, lz + sz * 2.5, dx, dz); Monde::versMonde(s, lx + sx, lz + sz, cx, cz); if (!nav.libre(dx, dz)) continue;
        ici.push_back(int(F.P.size())); F.P.push_back({wr::ai::TypePoint::Adosse, {float(x), 0, float(z)}, {float(cx - x), 0, float(cz - z)}, -1}); } }
    for (int n = std::min(q.civils, int(ici.size()) / 2); n > 0; --n) { const size_t k = size_t(r.u32() % uint32_t(ici.size())); wr::ai::PointInteret& p = F.P[size_t(ici[k])]; wr::ai::Civil c; c.pos = c.but = p.pos; c.regard = p.cap; c.etat = EtatCivil::Occupe; c.jusqua = 30 * r.unif(); c.point = ici[k]; p.occupant = int(F.C.size()); ici.erase(ici.begin() + long(k));
      Unite u; u.id = int(F.C.size()); u.faction = -1; u.x = c.pos.x; u.z = c.pos.z; u.y = m_.hauteur(u.x, u.z); u.lacet = float(datan2(c.regard.x, c.regard.z)); F.C.push_back(c); m_.civils.push_back(u); } }
  suiviC_.resize(F.C.size());
}
void IaEscouade::civils(double dt) {
  if (F.C.empty()) return; const Unite& J = m_.unites[size_t(m_.joueur)]; F.camera = {float(J.x), 0, float(J.z)}; int chemins = 0;
  for (size_t k = 0; k < F.C.size(); ++k) { const Unite& u = m_.civils[k]; F.C[k].pos = {float(u.x), 0, float(u.z)}; }
  F.pas(float(dt));
  for (size_t k = 0; k < F.C.size(); ++k) { wr::ai::Civil& c = F.C[k]; Unite& u = m_.civils[k]; if (u.etat == EtatUnite::Mort) { c.vitesse = 0; c.reagitA = 1e9f; if (c.point >= 0) { F.P[size_t(c.point)].occupant = -1; c.point = -1; } c.etat = EtatCivil::Occupe; c.jusqua = 1e9f; if (u.proj.genre == 1 && u.proj.t < u.proj.duree + 0.6f) m_.avancerProjection(u, dt); continue; }
    if (u.renverse > 0) { u.renverse -= float(dt); m_.avancerProjection(u, dt); continue; } u.proj = {};   // renversé ou soufflé : au sol, puis il se relève
    if (dhypot(u.x - J.x, u.z - J.z) > m_.D.reglages.bulleTps) continue;                                                              // hors de la bulle : immobile, on ne le voit pas
    Suivi& v = suiviC_[k]; double bx = c.but.x, bz = c.but.z;
    if (c.etat == EtatCivil::Marche && c.vitesse > 0) { if (dhypot(bx - v.butX, bz - v.butZ) > 1) { if (chemins >= 2) continue; ++chemins; v.butX = bx; v.butZ = bz; v.etape = 0; v.fige = 0; if (!nav.chemin(c.pos, c.but, v.route)) { v.route.clear(); c.vitesse = 0; c.etat = EtatCivil::Occupe; c.jusqua = F.temps + 2; continue; } }
      while (v.etape + 1 < v.route.size() && dhypot(v.route[v.etape].x - u.x, v.route[v.etape].z - u.z) < 0.8) ++v.etape; if (v.etape < v.route.size()) { bx = v.route[v.etape].x; bz = v.route[v.etape].z; } }
    else v.butX = 1e30;
    const double dx = bx - u.x, dz = bz - u.z, d = dhypot(dx, dz), vit = d > 0.05 ? std::min(double(c.vitesse) * (1 - 0.6 * u.jambe), d / dt) : 0; const double px = u.x, pz = u.z; deplacer(m_, u, d > 0.05 ? float(dx / d * vit) : 0.f, d > 0.05 ? float(dz / d * vit) : 0.f, dt);
    if (vit > 0.3 && dhypot(u.x - px, u.z - pz) < 0.2 * vit * dt) { v.fige += float(dt); if (v.fige > 3) { v.fige = 0; v.butX = 1e30; if (c.etat == EtatCivil::Marche) { c.etat = EtatCivil::Occupe; c.vitesse = 0; c.jusqua = F.temps + 1; } } } else v.fige = 0;                 // coincé : il renonce et va ailleurs
    const double ex = vit > 0.3 ? dx : c.regard.x, ez = vit > 0.3 ? dz : c.regard.z; if (ex != 0 || ez != 0) { double a = datan2(ex, ez) - u.lacet; while (a > 3.14159265358979) a -= 6.28318530717959; while (a < -3.14159265358979) a += 6.28318530717959; u.lacet = float(u.lacet + std::clamp(a, -5.0 * dt, 5.0 * dt)); }
    u.couvert = c.etat == EtatCivil::Doute && c.grave; u.chaleur += (0.85f - u.chaleur) * std::min(1.f, 0.2f * float(dt)); }
}
bool IaEscouade::civilDansLaLigne(const Unite& u, double x, double z) const {   // un civil entre le tireur et sa cible : on ne tire pas
  const double dx = x - u.x, dz = z - u.z, l = dhypot(dx, dz); if (l < 1) return false;
  for (const Unite& c : m_.civils) { if (c.etat == EtatUnite::Mort) continue; const double ex = c.x - u.x, ez = c.z - u.z, t = (ex * dx + ez * dz) / l; if (t > 0 && t < l + 2 && std::fabs(ex * dz - ez * dx) / l < 0.6) return true; }
  return false;
}
void Monde::blesserCivil(int id, float degats, int tireur, int faction) {   // DÉCLARÉ : chaque mort coûte 2 points de moral au camp qui l'a tué, et 3 de relation avec chaque autre faction
  Unite& u = civils[size_t(id)]; if (u.etat == EtatUnite::Mort) return; u.pv -= degats; u.jambe = std::min(1.f, u.jambe + 0.4f); if (u.pv > 0) return; u.pv = 0; u.vx = u.vz = 0; u.etat = EtatUnite::Mort; ++civilsTues;
  emettre("{\"type\":\"civil_tue\",\"civil\":" + std::to_string(id) + ",\"par\":" + std::to_string(tireur) + ",\"faction\":" + std::to_string(faction) + "}"); if (faction < 0 || size_t(faction) >= factions.size()) return;
  factions[size_t(faction)].moral = std::max(0.f, factions[size_t(faction)].moral - 0.02f); for (size_t j = 0; j < factions.size(); ++j) if (int(j) != faction) { float& r = relations[j * factions.size() + size_t(faction)]; r = std::max(-100.f, r - 3); }
}
}  // namespace g1

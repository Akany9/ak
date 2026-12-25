// Civils : wr::ai::Foule (quatre niveaux de panique) branchée sur le Monde. Ils suivent les trottoirs, traversent aux croisements, s'arrêtent devant une façade, s'y adossent ou parlent à deux,
// prennent peur d'une arme, d'un tir, d'une voiture ou d'un mort, chacun selon son tempérament, et meurent comme tout le monde. Nombre par quartier : "civils" dans le scénario.
#include <algorithm>
#include <cmath>
#include "g1/ia_escouade.hpp"
#include "g1/monde.hpp"

namespace g1 {
using wr::ai::EtatCivil; using wr::ai::Point;

static constexpr double TROTTOIR = 5.4;   // m de l'axe de la chaussée au milieu du trottoir (DÉCLARÉ ; les voitures roulent à 2,6 m de l'axe)
void IaEscouade::trottoirs() {   // de chaque côté des rues, une file de repères ; aux deux bouts d'une rue on peut traverser
  const auto quartier = [&](double x, double z) { for (const QuartierCfg& q : m_.D.scenario.quartiers) if (q.civils > 0 && x > q.x0 - 25 && x < q.x1 + 25 && z > q.z0 - 25 && z < q.z1 + 25) return true; return false; };
  std::vector<std::pair<int, int>> bouts;   // (nœud de rue, repère)
  const auto lier = [&](int a, int b, bool t) { if (a < 0 || b < 0 || a == b) return; for (int v : F.N[size_t(a)].voisins) if (v == b) return; F.N[size_t(a)].voisins.push_back(b); F.N[size_t(a)].traverse.push_back(t); F.N[size_t(b)].voisins.push_back(a); F.N[size_t(b)].traverse.push_back(t); };
  for (const Arete& e : m_.aretes) { if (e.pont >= 0 || e.longueur < 14) continue; const Noeud &A = m_.noeuds[size_t(e.a)], &B = m_.noeuds[size_t(e.b)]; const double ux = (B.x - A.x) / e.longueur, uz = (B.z - A.z) / e.longueur; const int n = std::max(1, int((e.longueur - 2 * TROTTOIR) / 18)); int bout[2][2] = {{-1, -1}, {-1, -1}};
    for (int c = 0; c < 2; ++c) { int avant = -1; for (int k = 0; k <= n; ++k) { const double t = TROTTOIR + (e.longueur - 2 * TROTTOIR) * k / n, q = c ? TROTTOIR : -TROTTOIR, x = A.x + ux * t - uz * q, z = A.z + uz * t + ux * q; if (!quartier(x, z) || !nav.libre(x, z)) { avant = -1; continue; }
        const int i = int(F.N.size()); F.N.push_back({{float(x), 0, float(z)}, {}, {}}); if (avant >= 0) lier(avant, i, false); avant = i; if (k == 0) bout[0][c] = i; if (k == n) bout[1][c] = i; } }
    for (int k = 0; k < 2; ++k) { lier(bout[k][0], bout[k][1], true); for (int c = 0; c < 2; ++c) if (bout[k][c] >= 0) bouts.push_back({k ? e.b : e.a, bout[k][c]}); } }
  for (size_t i = 0; i < bouts.size(); ++i) for (size_t j = i + 1; j < bouts.size(); ++j) if (bouts[i].first == bouts[j].first) { const Point a = F.N[size_t(bouts[i].second)].pos, b = F.N[size_t(bouts[j].second)].pos; const double d = dhypot(a.x - b.x, a.z - b.z); if (d < TROTTOIR * 2.4) lier(bouts[i].second, bouts[j].second, d > TROTTOIR * 1.2); }
}
void IaEscouade::peupler() {   // endroits où s'adosser : devant les façades dégagées ; tirage à part, la partie n'en dépend pas
  Rng r(m_.D.scenario.graine * 97 + 13);
  for (const QuartierCfg& q : m_.D.scenario.quartiers) { if (q.civils <= 0) continue; std::vector<int> ici;
    for (const Structure& s : m_.structures) { if (s.c.role == Role::Pont || s.etat == 2 || s.c.x < q.x0 || s.c.x > q.x1 || s.c.z < q.z0 || s.c.z > q.z1) continue;
      for (int c = 0; c < 4; ++c) { const double sx = c == 2 ? -1 : c == 3 ? 1 : 0, sz = c == 0 ? -1 : c == 1 ? 1 : 0, u = (r.unif() - 0.5) * 0.6, lx = c < 2 ? u * s.c.l : sx * (s.c.l * 0.5 + 0.55), lz = c < 2 ? sz * (s.c.p * 0.5 + 0.55) : u * s.c.p; double x, z, cx, cz, dx, dz;
        Monde::versMonde(s, lx, lz, x, z); Monde::versMonde(s, lx + sx * 2.5, lz + sz * 2.5, dx, dz); Monde::versMonde(s, lx + sx, lz + sz, cx, cz); if (!nav.libre(dx, dz)) continue;
        ici.push_back(int(F.P.size())); F.P.push_back({wr::ai::TypePoint::Adosse, {float(x), 0, float(z)}, {float(cx - x), 0, float(cz - z)}, -1}); } }
    for (int n = std::min(q.civils, int(ici.size()) / 2); n > 0; --n) { const size_t k = size_t(r.u32() % uint32_t(ici.size())); wr::ai::PointInteret& p = F.P[size_t(ici[k])]; wr::ai::Civil c; c.pos = c.but = p.pos; c.regard = p.cap; c.etat = EtatCivil::Occupe; c.jusqua = 30 * r.unif(); c.point = ici[k]; p.occupant = int(F.C.size()); ici.erase(ici.begin() + long(k));
      Unite u; u.id = int(F.C.size()); u.faction = -1; u.x = c.pos.x; u.z = c.pos.z; u.y = m_.hauteur(u.x, u.z); u.lacet = float(datan2(c.regard.x, c.regard.z)); F.C.push_back(c); m_.civils.push_back(u); } }
  if (F.C.empty()) return; trottoirs(); for (const Structure& s : m_.structures) { if (s.c.role == Role::Pont || s.etat == 2) continue;   // devant les façades : une vitrine à regarder, et de quoi parler à deux
    for (int c = 0; c < 2; ++c) { double x, z, cx, cz; const double sz = c ? 1 : -1; Monde::versMonde(s, s.c.l * 0.22, sz * (s.c.p * 0.5 + 1.1), x, z); if (F.N.empty()) break; double pres = 1e9; for (const auto& n : F.N) pres = std::min(pres, dhypot(n.pos.x - x, n.pos.z - z)); if (pres > 30) continue; Monde::versMonde(s, s.c.l * 0.22, 0, cx, cz); const double d = std::max(0.1, dhypot(cx - x, cz - z));
      if (nav.libre(x, z)) F.P.push_back({wr::ai::TypePoint::Vitrine, {float(x), 0, float(z)}, {float((cx - x) / d), 0, float((cz - z) / d)}, -1});
      Monde::versMonde(s, -s.c.l * 0.22, sz * (s.c.p * 0.5 + 2.2), x, z); Monde::versMonde(s, -s.c.l * 0.22 + 1.15, sz * (s.c.p * 0.5 + 2.2), cx, cz); if (!nav.libre(x, z) || !nav.libre(cx, cz)) continue; const float ux = float((cx - x) / 1.15), uz = float((cz - z) / 1.15); const int i = int(F.P.size());
      F.P.push_back({wr::ai::TypePoint::Discussion, {float(x), 0, float(z)}, {ux, 0, uz}, -1, i + 1}); F.P.push_back({wr::ai::TypePoint::Discussion, {float(cx), 0, float(cz)}, {-ux, 0, -uz}, -1, i}); } }
  for (size_t k = 0; k < F.C.size(); ++k) F.naitre(int(k), wr::ai::brasser(uint32_t(m_.D.scenario.graine) * 2654435761u + uint32_t(k) * 40503u + 7)); for (size_t k = 0; k < F.C.size(); ++k) rolesCivils.assign(k, wr::npc::make(wr::npc::bystander(F.C[k].t.kind, uint32_t(m_.D.scenario.graine) + uint32_t(k) * 31u), 0xff)); suiviC_.resize(F.C.size());
}
void IaEscouade::civils(double dt) {
  if (F.C.empty()) return; const Unite& J = m_.unites[size_t(m_.joueur)]; F.camera = {float(J.x), 0, float(J.z)}; int chemins = 0;
  for (size_t k = 0; k < F.C.size(); ++k) { const Unite& u = m_.civils[k]; F.C[k].pos = {float(u.x), 0, float(u.z)}; }
  F.pluie = (m_.meteo == 1 || m_.meteo == 3) && m_.meteoIntensite > 0.2f; F.menaces.clear(); F.corps.clear();
  const auto pres = [&](const Unite& u) { return dhypot(u.x - J.x, u.z - J.z) < 150; }; for (const Unite& u : m_.unites) { if (u.vehicule >= 0 || !pres(u)) continue; if (u.etat == EtatUnite::Mort) { F.corps.push_back({float(u.x), 0, float(u.z)}); continue; }   // une arme sortie se voit ; à l'épaule ou dans l'étui, elle ne fait peur à personne
    const float v = std::sqrt(u.vx * u.vx + u.vz * u.vz); wr::ai::Menace m{{float(u.x), 0, float(u.z)}, {float(dsin(u.lacet)), 0, float(dcos(u.lacet))}, v}; m.vise = u.humain ? m_.entree.visee && u.arme != nues_ : u.alerte == 2 && u.cible >= 0; m.sortie = m.vise || (!u.humain && u.alerte == 2); if (m.sortie || v > 4) F.menaces.push_back(m); }
  for (const Unite& u : m_.civils) if (u.etat == EtatUnite::Mort && pres(u)) F.corps.push_back({float(u.x), 0, float(u.z)});
  if (m_.ticks % 4 == 0 && m_.parc) for (size_t k = 0; k < F.C.size(); ++k) { const wr::ai::Civil& c = F.C[k]; const Unite& u = m_.civils[k]; if (u.etat == EtatUnite::Mort || u.renverse > 0 || !pres(u)) continue;   // une voiture qui arrive sur lui : il recule, ou il fuit si elle est lancée
    for (const Vehicule& o : m_.parc->V) { const double vv = dhypot(o.v.x, o.v.z), ex = u.x - o.p.x, ez = u.z - o.p.z, d = dhypot(ex, ez); if (vv < 4 || d > 6 + vv * 0.7) continue; const double av = (ex * o.v.x + ez * o.v.z) / vv, cote = std::fabs(ex * o.v.z - ez * o.v.x) / vv; if (av > 0 && av < 3 + vv * 0.6 && cote < 1.5) { F.frayeur(int(k), c.traverse ? 0.46f : vv > 9 ? 0.92f : 0.6f, {float(o.p.x), 0, float(o.p.z)}); break; } } }
  F.pas(float(dt));
  for (size_t k = 0; k < F.C.size(); ++k) { wr::ai::Civil& c = F.C[k]; Unite& u = m_.civils[k]; if (u.etat == EtatUnite::Mort) { c.vitesse = 0; c.reagitA = 1e9f; if (c.point >= 0) { F.P[size_t(c.point)].occupant = -1; c.point = -1; } c.etat = EtatCivil::Mort; if (u.proj.genre == 1 && u.proj.t < u.proj.duree + 0.6f) m_.avancerProjection(u, dt); continue; }
    if (u.renverse > 0) { u.renverse -= float(dt); m_.avancerProjection(u, dt); continue; } u.proj = {};   // renversé ou soufflé : au sol, puis il se relève
    if (c.traverse && c.attendA > 0) { bool passe = F.temps > c.attendA + 9; if (F.temps >= c.attendA && !passe) { passe = true; if (m_.parc) for (const Vehicule& o : m_.parc->V) { const double vv = dhypot(o.v.x, o.v.z), ex = u.x - o.p.x, ez = u.z - o.p.z; if (vv > 1 && dhypot(ex, ez) < 10 + vv * 3 && ex * o.v.x + ez * o.v.z > 0) { passe = false; break; } } } if (passe) c.attendA = 0; }   // au bord du trottoir : il regarde, laisse passer, puis traverse ; au bout de 9 s il se lance
    if (dhypot(u.x - J.x, u.z - J.z) > m_.D.reglages.bulleTps) continue;                                                              // hors de la bulle : immobile, on ne le voit pas
    Suivi& v = suiviC_[k]; double bx = c.but.x, bz = c.but.z;
    if (c.etat == EtatCivil::Marche && c.vitesse > 0) { if (dhypot(bx - v.butX, bz - v.butZ) > 1) { if (chemins >= 2) continue; ++chemins; v.butX = bx; v.butZ = bz; v.etape = 0; v.fige = 0; if (!nav.chemin(c.pos, c.but, v.route)) { v.route.clear(); c.vitesse = 0; c.etat = EtatCivil::Occupe; c.jusqua = F.temps + 2; continue; } }
      while (v.etape + 1 < v.route.size() && dhypot(v.route[v.etape].x - u.x, v.route[v.etape].z - u.z) < 0.8) ++v.etape; if (v.etape < v.route.size()) { bx = v.route[v.etape].x; bz = v.route[v.etape].z; } }
    else v.butX = 1e30;
    const double dx = bx - u.x, dz = bz - u.z, d = dhypot(dx, dz), vit = d > 0.05 && !(c.attendA > 0 && c.etat == EtatCivil::Marche) ? std::min(double(c.vitesse) * wr::ai::gait_scale(wr::ai::injury_state(u.jambe, u.bras, u.pv / 100), u.jambe), d / dt) : 0; const double px = u.x, pz = u.z; deplacer(m_, u, d > 0.05 ? float(dx / d * vit) : 0.f, d > 0.05 ? float(dz / d * vit) : 0.f, dt);
    if (vit > 0.3 && dhypot(u.x - px, u.z - pz) < 0.2 * vit * dt) { v.fige += float(dt); if (v.fige > 3) { v.fige = 0; v.butX = 1e30; if (c.etat == EtatCivil::Marche) { c.etat = EtatCivil::Occupe; c.vitesse = 0; c.jusqua = F.temps + 1; } } } else v.fige = 0;                 // coincé : il renonce et va ailleurs
    const bool face = c.etat == EtatCivil::Recul && F.temps < c.jusqua; const double ex = vit > 0.3 && !face ? dx : c.regard.x, ez = vit > 0.3 && !face ? dz : c.regard.z; if ((ex != 0 || ez != 0) && !(u.couvert && vit <= 0.3)) { double a = datan2(ex, ez) - u.lacet; while (a > 3.14159265358979) a -= 6.28318530717959; while (a < -3.14159265358979) a += 6.28318530717959; u.lacet = float(u.lacet + std::clamp(a, -5.0 * dt, 5.0 * dt)); }
    if (u.couvert) u.elan = 1.8f;   // tassé, il doit d'abord se redresser
    u.couvert = (c.etat == EtatCivil::Fige && !c.mains) || (c.etat == EtatCivil::Cache && c.vitesse <= 0); u.jambe = std::max(std::min(u.jambe, 0.35f), u.jambe - 0.004f * float(dt)); u.chaleur += (0.85f - u.chaleur) * std::min(1.f, 0.2f * float(dt)); }
}
bool IaEscouade::civilDansLaLigne(const Unite& u, double x, double z) const {   // un civil entre le tireur et sa cible : on ne tire pas
  const double dx = x - u.x, dz = z - u.z, l = dhypot(dx, dz); if (l < 1) return false;
  for (const Unite& c : m_.civils) { if (c.etat == EtatUnite::Mort) continue; const double ex = c.x - u.x, ez = c.z - u.z, t = (ex * dx + ez * dz) / l; if (t > 0 && t < l + 2 && std::fabs(ex * dz - ez * dx) / l < 0.6) return true; }
  return false;
}
void Monde::blesserCivil(int id, float degats, int tireur, int faction) {   // DÉCLARÉ : chaque mort coûte 2 points de moral au camp qui l'a tué, et 3 de relation avec chaque autre faction
  Unite& u = civils[size_t(id)]; if (u.etat == EtatUnite::Mort) return; u.pv -= degats; u.jambe = std::min(1.f, u.jambe + 0.4f); if (u.pv > 0) return; u.pv = 0; u.vx = u.vz = 0; u.etat = EtatUnite::Mort; ++civilsTues;
  emettre("{\"type\":\"civil_tue\",\"civil\":" + std::to_string(id) + ",\"role\":\"" + (ia ? std::string(wr::npc::def(ia->rolesCivils.of(size_t(id)).role).name) : std::string("civil")) + "\",\"par\":" + std::to_string(tireur) + ",\"faction\":" + std::to_string(faction) + "}"); if (faction < 0 || size_t(faction) >= factions.size()) return;
  factions[size_t(faction)].moral = std::max(0.f, factions[size_t(faction)].moral - 0.02f); for (size_t j = 0; j < factions.size(); ++j) if (int(j) != faction) { float& r = relations[j * factions.size() + size_t(faction)]; r = std::max(-100.f, r - 3); }
}
}  // namespace g1

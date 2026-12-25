// Un passant qui panique et sait conduire prend une voiture garée tout près, si elle n'est pas du côté du danger : il en fait le tour, monte par la portière du conducteur (les mêmes gestes que les soldats), démarre,
// et à chaque croisement prend la rue qui l'éloigne. Coincé, en feu, ou jeté dehors par un voleur, il finit à pied. Calmé, il roule comme les autres. Distances et seuils DÉCLARÉS.
#include <algorithm>
#include <cmath>
#include "g1/ia_escouade.hpp"
#include "g1/monde.hpp"
#include <wr/vehicle_anim.hpp>

namespace g1 {
using wr::ai::EtatCivil; using wr::ai::Point;
constexpr double RUE_LOIN = 24;   // m : au-delà, la voiture n'est pas garée au bord d'une rue

bool Parc::prenable(const Vehicule& v) const {
  const VehiculeCfg& c = cfg(v); if (v.faction >= 0 || v.civil >= 0 || v.duJoueur || v.vendu || c.genre != Genre::Roues || !carrosserieCivile(c) || v.pilote != Pilote::Aucun || v.equipage > 0 || v.epave || v.chute || v.feu > 0 || v.feuFret.burning || v.moteur < 0.2f || v.essence < 1 || v.attele >= 0 || v.loin || axesDe(v).h.y < 0.9 || pt(v.v, v.v) > 0.1) return false;
  for (int o : v.occupants) if (o >= 0) return false; for (const auto& r : v.roues) if (r.crevee || r.perdue) return false; if (m_.conteneurs && m_.conteneurs->siegePris(v.id, 0)) return false;
  for (const Unite& u : m_.unites) if (u.gv.quoi && u.gv.vehicule == v.id) return false; const int p = porteDuSiege(v, 0); V3 a, b; return p >= 0 && passage(v, 0, a, b);
}
bool Parc::portiere(const Vehicule& v, double x, double z, double& bx, double& bz) const {   // le prochain point où aller pour être à la portière du conducteur, sans traverser la caisse ; vrai : c'est la portière
  V3 s, d; if (!passage(v, 0, s, d)) return false; const VehiculeCfg& c = cfg(v); const Axes A = axesDe(v); const V3 o = origine(v), l = A.versLocal(V3{x, o.y, z} - o); const double cote = d.x > 0 ? 1 : -1, X = c.l * 0.5 + 0.55; V3 q = d; bool la = true;
  if (l.x * cote < c.l * 0.5 + 0.15) { la = false; const double av = c.zAvant + 0.55, ar = c.zArriere - 0.55; const bool devant = std::fabs(av - l.z) + std::fabs(av - d.z) < std::fabs(l.z - ar) + std::fabs(d.z - ar); const double zb = devant ? av : ar; const bool bout = devant ? l.z > av - 0.35 : l.z < ar + 0.35; q = {(bout ? cote : -cote) * X, 0, zb}; }   // du mauvais côté : d'abord le coin, puis l'autre
  const V3 w = o + A.versMonde(q); bx = w.x; bz = w.z; return la;
}
bool Parc::itineraireFuite(const Vehicule& v, double px, double pz, std::vector<int>& chemin) const {   // la rue où il est garé, dans le sens qui l'éloigne, plutôt devant lui
  const V3 a = axesDe(v).a; double mieux = -1e30; for (const Arete& e : m_.aretes) { if (e.coupee || e.longueur < 5) continue; const Noeud &A = m_.noeuds[size_t(e.a)], &B = m_.noeuds[size_t(e.b)]; const double ux = (B.x - A.x) / e.longueur, uz = (B.z - A.z) / e.longueur, t = std::clamp((v.p.x - A.x) * ux + (v.p.z - A.z) * uz, 0.0, double(e.longueur)), d = dhypot(A.x + ux * t - v.p.x, A.z + uz * t - v.p.z); if (d > RUE_LOIN) continue;
    const double lx = v.p.x - px, lz = v.p.z - pz, l = std::max(0.1, dhypot(lx, lz)); for (int s : {1, -1}) { const double note = 1.6 * s * (ux * lx + uz * lz) / l + 0.7 * s * (ux * a.x + uz * a.z) - d * 0.12; if (note > mieux) { mieux = note; chemin = s > 0 ? std::vector<int>{e.a, e.b} : std::vector<int>{e.b, e.a}; } } }
  return mieux > -1e29;
}
bool Parc::murPres(const Vehicule& v, bool devant, double d) const {   // un bâtiment, ou une voiture arrêtée, à moins de d du pare-chocs
  const VehiculeCfg& c = cfg(v); const Axes A = axesDe(v); const V3 o = origine(v); for (int k = -1; k <= 1; ++k) { const V3 q = o + A.versMonde({k * c.l * 0.5, 0.8, devant ? c.zAvant + d : c.zArriere - d}); for (const Structure& s : m_.structures) { if (s.etat == 2 || std::fabs(s.c.x - q.x) > 60 || std::fabs(s.c.z - q.z) > 60) continue; double lx, lz; Monde::versLocal(s, q.x, q.z, lx, lz); if (std::fabs(lx) < s.c.l * 0.5 && std::fabs(lz) < s.c.p * 0.5) return true; }
    for (const Vehicule& w : V) if (w.id != v.id && dhypot(w.p.x - q.x, w.p.z - q.z) < 6 && pt(w.v, w.v) < 1) { const Rect r = rectDe(w); const double ex = q.x - r.x, ez = q.z - r.z; if (std::fabs(ex * r.c - ez * r.s) < r.hx && std::fabs(ex * r.s + ez * r.c) < r.hz) return true; } }
  return false;
}
int Parc::suivantLoin(int n, int avant, double px, double pz) const {   // au croisement, la rue qui éloigne le plus ; jamais demi-tour s'il y a mieux
  int r = -1; double mieux = -1e30; for (const Arete& e : m_.aretes) { if (e.coupee || (e.a != n && e.b != n)) continue; const int o = e.a == n ? e.b : e.a; if (o == avant) continue; const Noeud &N = m_.noeuds[size_t(n)], &O = m_.noeuds[size_t(o)]; const double g = (dhypot(O.x - px, O.z - pz) - dhypot(N.x - px, N.z - pz)) / std::max(1.0, double(e.longueur)); if (g > mieux) { mieux = g; r = o; } } return r < 0 ? avant : r;
}
bool Parc::monterCivil(int k, int id, double px, double pz) {
  Vehicule& v = V[size_t(id)]; Unite& u = m_.civils[size_t(k)]; std::vector<int> rue; if (!prenable(v) || !itineraireFuite(v, px, pz, rue)) return false; const V3 depart = axesDe(v).versLocal(V3{u.x, u.y, u.z} - origine(v));
  v.civil = k; v.peurX = px; v.peurZ = pz; v.coince = 0; u.vehicule = id; u.siege = 0; u.couvert = false; u.vx = u.vz = 0; v.chemin = std::move(rue); v.etape = 1; v.pilote = Pilote::Trafic; v.equipage = 1; v.pvEquipage = u.pv; v.pannique = 25; v.vCible = 9 + 3 * std::fabs(dsin(double(k) * 1.7)); v.freinMain = true; v.dormant = false; v.calme = 0; entree(u, v, 0, depart); evenement(v, "civil_monte"); return true;
}
void Parc::chasserCivil(Vehicule& v, bool parDroite, bool force) {   // il ressort et court ; mort, son corps est posé près de la voiture
  if (v.civil < 0) return; const int k = v.civil; Unite& u = m_.civils[size_t(k)]; v.civil = -1; if (v.pilote == Pilote::Trafic) v.pilote = Pilote::Aucun; v.equipage = 0; v.gaz = v.volant = 0; v.klaxon = false; const double vit = std::sqrt(pt(v.v, v.v)); v.freinMain = vit < 2; if (vit < 1) v.marche = false;
  const bool vif = u.etat != EtatUnite::Mort; const int s = parDroite && v.occupants.size() > 1 && v.occupants[1] < 0 && porteDuSiege(v, 1) >= 0 && cfg(v).sieges.size() > 1 && std::fabs(cfg(v).sieges[1].z - cfg(v).sieges[0].z) < 0.3 ? 1 : 0; V3 a, b; const V3 o = origine(v); const Axes A = axesDe(v); if (!passage(v, s, a, b)) b = {cfg(v).l * 0.5 + 0.65, 0, 0}; const V3 w = o + A.versMonde({b.x, 0, b.z}); const bool dedans = !(u.gv.quoi && u.gv.t < 0);   // encore autour de la voiture : il est déjà dehors
  u.gv = {}; u.vehicule = -1; u.siege = 0; if (dedans) { u.x = w.x; u.z = w.z; } u.y = m_.solRoute(u.x, u.z); u.vx = float(v.v.x * 0.5); u.vz = float(v.v.z * 0.5);
  if (vif && dedans && !force && vit < 2) { sortie(u, v, s); u.gv.siege = s; } else if (dedans) { v.porteSiege = s; v.porteT = 1.2f; }
  if (m_.ia && size_t(k) < m_.ia->F.C.size()) m_.ia->F.descendu(k, {float(v.peurX), 0, float(v.peurZ)}); evenement(v, "civil_descend");
}
void Parc::veillerCivil(Vehicule& v) {   // ce que la caisse a pris, il l'a pris ; mort au volant, la voiture court sur son erre
  if (v.civil < 0) return; Unite& u = m_.civils[size_t(v.civil)]; if (u.etat == EtatUnite::Mort) { if (v.equipage > 0) { v.pilote = Pilote::Aucun; v.equipage = 0; u.gv = {}; v.gaz = v.volant = 0; } v.klaxon = !v.epave && v.essence > 0 && v.id % 3 == 0; return; }
  if (v.pvEquipage < u.pv) m_.blesserCivil(v.civil, u.pv - std::max(0.f, v.pvEquipage), -1, -1); v.pvEquipage = u.pv; if (u.etat == EtatUnite::Mort) { v.pilote = Pilote::Aucun; v.equipage = 0; v.gaz = v.volant = 0; u.gv = {}; return; }
  if (v.epave || v.coince >= 7) { chasserCivil(v, false); return; } if (std::fabs(vitesse(v)) > 5) v.coince = 0; if (v.pannique > 0 && dhypot(v.p.x - v.peurX, v.p.z - v.peurZ) > 160) v.pannique = std::min(v.pannique, 3.0);
}

// Les voitures à portée de ceux qui fuient, avec la place où se tenir devant la portière.
void IaEscouade::voitures() {
  if (!m_.parc || m_.ticks % 4) return; F.voitures.clear(); std::vector<std::pair<double, double>> Q; for (size_t k = 0; k < F.C.size(); ++k) { const auto& c = F.C[k]; if (!c.auVolant && c.conduit && (c.etat == EtatCivil::Fuite || c.etat == EtatCivil::Voiture)) Q.push_back({m_.civils[k].x, m_.civils[k].z}); } if (Q.empty()) return;
  std::vector<int> rue; for (const Vehicule& v : m_.parc->V) { bool pres = false; for (const auto& q : Q) pres |= dhypot(q.first - v.p.x, q.second - v.p.z) < 32; if (!pres || !m_.parc->prenable(v) || !m_.parc->itineraireFuite(v, v.p.x + 1, v.p.z, rue)) continue; V3 a, b; if (!m_.parc->passage(v, 0, a, b)) continue; const V3 w = m_.parc->origine(v) + axesDe(v).versMonde(b); if (!nav.libre(w.x, w.z)) continue; F.voitures.push_back({{float(w.x), 0, float(w.z)}, v.id}); }   // la portière contre un mur : non
}
}  // namespace g1

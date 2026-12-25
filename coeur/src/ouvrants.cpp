// Portières, portes coulissantes, coffres, capots, écoutilles, verrières et rampes : on les ouvre à la main, elles tournent sur leurs vraies charnières, le vent et les chocs s'en mêlent.
#include <algorithm>
#include <cmath>
#include "g1/maths.hpp"
#include "g1/monde.hpp"

namespace g1 {
static double borne01(double x) { return x < 0 ? 0 : x > 1 ? 1 : x; }
static V3 tourner(const V3& r, const V3& k, double a) { const double c = dcos(a), s = dsin(a); const V3 kr = vx(k, r); return r * c + kr * s + k * (pt(k, r) * (1 - c)); }

// point de la poignée, dans le monde, l'ouvrant là où il en est
V3 Parc::poignee(const Vehicule& v, int k) const {
  const Ouvrant& o = cfg(v).ouvrants[size_t(k)]; V3 l = o.poignee; const double u = v.ouverture[size_t(k)];
  if (o.genre == 'r') l = o.p + tourner(l - o.p, o.axe, u * o.course); else if (o.genre == 'g') l = l + o.p * (0.07 * std::min(1.0, u / 0.15)) + o.axe * (o.course * std::max(0.0, u - 0.1) / 0.9);
  return origine(v) + axesDe(v).versMonde(l);
}
// côté habitacle, là où l'on tire la portière à soi : l'accoudoir, plus près de la charnière que la poignée (DÉCLARÉ : 55 % du battant, 8 cm sous la poignée)
V3 Parc::tirant(const Vehicule& v, int k) const {
  const Ouvrant& o = cfg(v).ouvrants[size_t(k)]; if (o.genre != 'r') return poignee(v, k); V3 l = o.p + (o.poignee - o.p) * 0.55; l.y = o.poignee.y - 0.08; l.x -= (o.poignee.x < 0 ? -1 : 1) * 0.07; return origine(v) + axesDe(v).versMonde(o.p + tourner(l - o.p, o.axe, v.ouverture[size_t(k)] * o.course));
}
int Parc::porteDuSiege(const Vehicule& v, int s) const {   // au rang avant, la portière avant de son côté ; derrière, la portière arrière s'il y en a une ; sinon la plus proche
  const VehiculeCfg& c = cfg(v); if (s < 0 || size_t(s) >= c.sieges.size()) return -1; const V3& q = c.sieges[size_t(s)]; const auto la = [&](int i) { return c.ouvrants[size_t(i)].genre != 0; };
  const bool civil = c.genre == Genre::Roues && !blinde(v), avant = civil && std::fabs(q.z - c.sieges[0].z) < 0.3; if (avant && std::fabs(q.x) > 0.15) { const int p = q.x > 0 ? PorteAvG : PorteAvD; if (la(p)) return v.detachees >> p & 1 ? -1 : p; }
  const auto milieu = [&](int i) { const Ouvrant& o = c.ouvrants[size_t(i)]; return o.genre == 'r' ? (o.p + o.poignee) * 0.5 : o.poignee; }; const bool arriere = civil && !avant && ((la(PorteArG) && std::fabs(milieu(PorteArG).x) > 0.3) || (la(PorteArD) && std::fabs(milieu(PorteArD).x) > 0.3));
  for (const bool tout : {false, true}) { int k = -1; double b = arriere && !tout ? 2.2 : 1.7; if (!tout && !arriere) continue;   // on n'enjambe pas le siège du conducteur quand le fourgon a une porte latérale
    for (int i = PorteAvG; i <= PorteArD; ++i) { if (!la(i) || (v.detachees >> i & 1) || (!tout && i < PorteArG)) continue; const V3 m = milieu(i); const double d = std::fabs(m.z - q.z) + (c.genre == Genre::Roues && m.x * q.x < 0 && std::fabs(q.x) > 0.15 ? 1.2 : 0.4 * std::fabs(m.x - q.x)); if (d < b) { b = d; k = i; } }
    if (k >= 0) return k; }
  return -1;
}
// Le chemin du corps, repère du véhicule : dehors, derrière l'arc que balaie le battant ; puis l’ouverture, aux deux tiers côté tranche. Écarts DÉCLARÉS : 48 cm du flanc, 30 cm derrière la tranche.
bool Parc::passage(const Vehicule& v, int s, V3& seuil, V3& dehors) const {
  const VehiculeCfg& c = cfg(v); const int p = c.genre == Genre::Roues && !blinde(v) ? porteDuSiege(v, s) : -1; if (p < 0) return false; const Ouvrant& o = c.ouvrants[size_t(p)]; if (o.genre != 'r' || o.tourelle || std::fabs(o.axe.y) < 0.7) return false;
  const double L = (o.poignee.z - o.p.z) * 1.06, sens = L < 0 ? -1 : 1, cote = o.poignee.x < 0 ? -1 : 1; if (std::fabs(L) < 0.4 || std::fabs(o.poignee.x) < 0.3) return false;
  seuil = {o.poignee.x, 0, o.p.z + L * 0.68}; dehors = {o.poignee.x + cote * 0.48, 0, o.p.z + L + sens * 0.30}; return true;
}
// à pied : l'ouvrant dont la poignée est à portée de main et devant soi ; assis : sa propre portière
int Parc::ouvrantProche(const Unite& u, int* vehicule) const {
  if (u.vehicule >= 0) { if (vehicule) *vehicule = u.vehicule; return porteDuSiege(V[size_t(u.vehicule)], u.siege); }
  int k = -1; double b = 1.25; const double fx = dsin(u.lacet), fz = dcos(u.lacet);
  for (const Vehicule& v : V) { const VehiculeCfg& c = cfg(v); if (v.loin || dhypot(v.p.x - u.x, v.p.z - u.z) > c.L + 2) continue;
    for (int i = 0; i < NB_PIECES; ++i) { if (!c.ouvrants[size_t(i)].genre || (v.detachees >> i & 1)) continue; const V3 h = poignee(v, i); const double dx = h.x - u.x, dz = h.z - u.z, d = dhypot(dx, dz), dy = h.y - u.y; if (dy < -0.3 || dy > 2.9) continue;   // au-dessus : on grimpe sur le marchepied ou la caisse
      const double face = d < 0.3 ? 1 : (dx * fx + dz * fz) / d; if (face < 0.2) continue; const double q = d + (1 - face) * 0.6 + std::max(0.0, dy - 2.0) * 0.3; if (q < b) { b = q; k = i; if (vehicule) *vehicule = v.id; } } }
  return k;
}
bool Parc::ouvrir(int piece) {
  Unite& u = m_.unites[size_t(m_.joueur)]; if (u.etat == EtatUnite::Mort || m_.mode == Mode::Strategique) return false; int kv = -1; int k = ouvrantProche(u, &kv);
  if (piece >= 0 && piece < NB_PIECES && u.vehicule < 0) { const int pres = proche(u, 1.6); if (pres < 0) return false; const Vehicule& w = V[size_t(pres)]; if (!cfg(w).ouvrants[size_t(piece)].genre || (w.detachees >> piece & 1)) return false; const V3 h = poignee(w, piece); if (dhypot(h.x - u.x, h.z - u.z) > 1.6) return !m_.refuserSac("trop loin de la poignée") && false; kv = pres; k = piece; }
  if (k < 0 || kv < 0) return false; Vehicule& v = V[size_t(kv)]; const VehiculeCfg& c = cfg(v); const uint32_t bit = 1u << k; const bool ferme = !(v.ouvertes & bit); const double vit = std::sqrt(pt(v.v, v.v));
  if (v.epave) return false; if (u.vehicule < 0 && vit > 2.5) { m_.refuserSac("il roule encore"); return false; } if (ferme && vit > 12) { m_.refuserSac("le vent la plaque"); return false; }
  if (ferme && u.vehicule < 0 && v.pilote != Pilote::Aucun && v.equipage > 0 && blinde(v)) { m_.refuserSac("verrouillé de l'intérieur"); return false; }
  if (!ferme && (v.faussees & bit)) { m_.refuserSac("la serrure est faussée"); return false; }
  if (u.vehicule < 0) { u.main = {}; u.main.quoi = ferme ? 1 : 2; u.main.k = kv; u.main.piece = k; }   // le bras part, le battant attend la main
  v.ouvertes ^= bit; evenement(v, ferme ? "ouvre" : "ferme", 0, k); if (ferme && k == Capot && c.genre == Genre::Roues && v.feu > 0) { u.pv -= 6; }   // retour de flamme
  return true;
}
// une fois par tic : l'ouvrant suit la main, le vent referme les portières, un coup de frein les rouvre, un capot mal fermé se lève
void Parc::ouvrants(Vehicule& v, double dt) {
  const VehiculeCfg& c = cfg(v); const int siege = v.porteSiege >= 0 && v.porteT > 0.25f ? porteDuSiege(v, v.porteSiege) : -1; bool rien = v.ouvertes == 0 && siege < 0; for (float x : v.ouverture) if (x > 0) rien = false; for (float x : v.poignees) if (x > 0) rien = false; if (rien) return;
  const Axes A = axesDe(v); const double av = pt(v.v, A.a), acc = dt > 0 ? (av - pt(v.vAvant, A.a)) / dt : 0;
  for (int k = 0; k < NB_PIECES; ++k) {
    const Ouvrant& o = c.ouvrants[size_t(k)]; float& x = v.ouverture[size_t(k)]; const uint32_t bit = 1u << k; if (const Unite& J = m_.unites[size_t(m_.joueur)]; J.main.quoi && J.main.piece == k && J.main.k == v.id && J.main.t < priseMain(J.main.quoi)) continue; if (!o.genre || (v.detachees & bit)) { x = 0; v.poignees[size_t(k)] = 0; continue; }
    const bool porte = k >= PorteAvG, lourd = c.genre == Genre::Avion && k == Coffre; double but = (v.ouvertes & bit) || k == siege ? 1 : 0;
    if (but > 0 && k != siege && c.genre == Genre::Roues) {
      if (porte && av > 7) { if (v.faussees & bit) but = 0.12 + 0.08 * dsin(double(m_.ticks) * 0.9 + k); else { v.ouvertes &= ~bit; but = 0; evenement(v, "claque", av, k); } }   // au-delà de 25 km/h, le vent claque la portière ; serrure faussée, elle bat
      else if (porte && acc < -4) but = std::min(1.0, but + 0.2);
      if (k == Capot && av > 22 && x > 0.05f && o.poignee.z > o.p.z) { detacher(v, Capot); casser(v, PareBrise); x = 0; continue; }   // charnière côté pare-brise : le vent l'arrache
      if (k == Capot && av > 9 && (v.faussees & bit)) but = 0.25 + 0.05 * dsin(double(m_.ticks) * 1.7);
    }
    const double duree = lourd ? 4.0 : k == Capot || k == Coffre ? 0.9 : o.genre == 'g' ? 0.8 : c.genre == Genre::Avion ? 1.6 : blinde(v) ? 1.1 : 0.5; const float avant = x; float& main = v.poignees[size_t(k)];
    // la main tire d'abord la poignée ; le battant part, prend de l'élan, freine en bout de course ; à la fermeture il ne ralentit pas : il claque
    if (but > 0 && x < 0.5f) main = std::min(1.f, main + float(dt / 0.1)); else main = std::max(0.f, main - float(dt / 0.25)); if (but > 0 && x == 0 && main < 1.f) continue;
    const double allure = std::min(1.0, 0.3 + 3.0 * std::min(but > double(x) ? double(x) : 1.0, 1.0 - double(x))) * 1.336, pas = dt / duree * allure;
    x = float(borne01(double(x) + std::clamp(but - double(x), -pas, pas))); if (avant > 0 && x == 0) evenement(v, "claque", 0, k);
  }
}
}  // namespace g1

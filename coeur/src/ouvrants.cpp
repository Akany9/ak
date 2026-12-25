// Portières, portes coulissantes, coffres, capots, écoutilles, verrières et rampes : on les ouvre à la main, elles tournent sur leurs vraies charnières, le vent et les chocs s'en mêlent.
#include <algorithm>
#include <cmath>
#include "g1/maths.hpp"
#include "g1/monde.hpp"
#include "g1/ia_escouade.hpp"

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
// la garniture du battant à côté du siège, dans le monde : un point et le sens de l'habitacle ; même épaisseur que le tirant, 7 cm DÉCLARÉ
bool Parc::garniture(const Vehicule& v, int s, V3& p, V3& n) const {
  const int k = porteDuSiege(v, s); if (k < 0) return false; const Ouvrant& o = cfg(v).ouvrants[size_t(k)]; if (o.genre != 'r' || o.tourelle || std::fabs(o.axe.y) < 0.7 || std::fabs(o.poignee.x) < 0.3) return false;
  const double a = v.ouverture[size_t(k)] * o.course, c = o.poignee.x < 0 ? 1 : -1; const Axes A = axesDe(v); p = tirant(v, k); const double x = o.poignee.x - o.p.x, z = o.poignee.z - o.p.z, l = std::max(0.1, dhypot(x, z)), sg = z * c < 0 ? -1 : 1; n = A.versMonde(tourner({z / l * sg, 0, -x / l * sg}, o.axe, a)); return true;   /* perpendiculaire au battant, qui n'est pas tout à fait dans l'axe de la voiture */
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
// Refermer du dehors. Tirer la tranche à soi depuis l'arrière, en se tournant avec elle jusqu'à faire face à la voiture ; ou, les mains prises, contourner le battant, se mettre face à sa tôle et pousser de la semelle.
bool Parc::refermable(const Vehicule& v, int k) const {
  const VehiculeCfg& c = cfg(v); if (k < PorteAvG || k > PorteArD || c.genre != Genre::Roues || blinde(v) || (v.detachees >> k & 1)) return false; const Ouvrant& o = c.ouvrants[size_t(k)];
  return o.genre == 'r' && !o.tourelle && std::fabs(o.axe.y) > 0.7 && std::fabs(o.poignee.z - o.p.z) > 0.4 && std::fabs(o.poignee.x) > 0.3;
}
V3 Parc::tranche(const Vehicule& v, int k, double part, double y) const {   // un point du battant : part de la charnière au bord libre, hauteur sous (ou sur) la poignée
  const Ouvrant& o = cfg(v).ouvrants[size_t(k)]; V3 l = o.p + (o.poignee - o.p) * (1.06 * part); l.y = o.poignee.y + y; l.x += (o.poignee.x < 0 ? -1 : 1) * 0.02; return origine(v) + axesDe(v).versMonde(o.p + tourner(l - o.p, o.axe, v.ouverture[size_t(k)] * o.course));
}
void Parc::fermerDehors(Unite& u, int vehicule, int k) {
  const Vehicule& v = V[size_t(vehicule)]; if (!refermable(v, k) || !(v.ouvertes >> k & 1) || v.epave || v.feu > 0) return; if (u.alerte >= 2 || u.cible >= 0 || (u.humain && (m_.entree.avant != 0 || m_.entree.cote != 0 || m_.entree.tir || m_.entree.visee))) return;   // au combat, ou déjà parti : elle reste ouverte
  u.main = {}; u.main.quoi = m_.mainsPrises(u) || u.alerte == 1 || (u.humain && m_.entree.sprint) ? 4 : 2; u.main.k = vehicule; u.main.piece = k; u.main.suit = true; u.main.cap = u.lacet;
  const Ouvrant& o = cfg(v).ouvrants[size_t(k)]; const Axes A = axesDe(v); const V3 l = A.versLocal(V3{u.x, u.y, u.z} - origine(v)), b = A.versLocal(tranche(v, k, 1, 0) - origine(v)); const double sg = (o.poignee.z < o.p.z ? -1 : 1) * (o.poignee.x < 0 ? -1 : 1), dx = b.x - o.p.x, dz = b.z - o.p.z, n = ((l.x - o.p.x) * dz - (l.z - o.p.z) * dx) * sg / std::max(0.1, dhypot(dx, dz));
  if (u.main.quoi == 2 && n > 0.1) u.main.vantail = 1;   // déjà devant la tôle : il la pousse à plat, sans en faire le tour
}
bool Parc::refermer(Unite& u, double dt) {   // vrai tant que le geste mène le corps
  auto& M = u.main; const auto laisse = [&] { M = {}; return false; }; if (M.k < 0 || size_t(M.k) >= V.size() || u.vehicule >= 0 || u.renverse > 0 || u.saut.t > 0 || u.couche) return laisse(); Vehicule& v = V[size_t(M.k)]; const int k = M.piece; const uint32_t bit = 1u << k;
  if (v.epave || v.feu > 0 || pt(v.v, v.v) > 0.5 || !refermable(v, k) || u.alerte >= 2 || (!u.humain && u.cible >= 0) || (u.humain && (m_.entree.avant != 0 || m_.entree.cote != 0 || m_.entree.tir || m_.entree.visee))) return laisse();
  using namespace wr::veh; const bool pied = M.quoi == 4; const float prise = pied ? KICK_WIND_S + KICK_SWING_S : SHUT_REACH_S, fin = prise + (pied ? KICK_BACK_S : SHUT_HAND_S + SHUT_BACK_S); if (M.t < prise && !(v.ouvertes & bit)) return laisse();
  for (const Unite& o : m_.unites) if (M.t < prise && o.id != u.id && o.gv.quoi && o.gv.vehicule == M.k && !stowing(Move(o.gv.quoi)) && o.gv.siege >= 0 && porteDuSiege(v, o.gv.siege) == k) return laisse();   // un autre passe par là : à lui de la fermer
  const Axes A = axesDe(v); const V3 O = origine(v), l = A.versLocal(V3{u.x, u.y, u.z} - O); const Ouvrant& o = cfg(v).ouvrants[size_t(k)]; const double cote = o.poignee.x < 0 ? -1 : 1, L = std::fabs(o.poignee.z - o.p.z) * 1.06, sens = o.poignee.z < o.p.z ? -1 : 1;
  const V3 b = A.versLocal(tranche(v, k, 1, 0) - O); const double bx = b.x - o.p.x, bz = b.z - o.p.z, bl = std::max(0.1, dhypot(bx, bz)), dx = bx / bl, dz = bz / bl, sg = sens * cote, nx = dz * sg, nz = -dx * sg;   // d : le long du battant ; n : dehors de sa tôle
  double cx, cz, fx, fz; bool detour = false;   // où aller, vers quoi se tourner, repère du véhicule
  const bool pousse = M.vantail == 1; if (pousse) { cx = o.p.x + dx * L * 0.8 + nx * 0.52; cz = o.p.z + dz * L * 0.8 + nz * 0.52; fx = -nx; fz = -nz; }   // il avance avec elle
  else if (!pied) { cx = o.poignee.x + cote * 0.62; cz = o.p.z + sens * (L + 0.15); fx = b.x - l.x; fz = b.z - l.z; }
  else { cx = o.p.x + dx * L * 0.68 + nx * 0.74 + nz * 0.10; cz = o.p.z + dz * L * 0.68 + nz * 0.74 - nx * 0.10;   /* la jambe gauche en face du point visé */ const double ex = l.x - o.p.x, ez = l.z - o.p.z; detour = M.t <= 0 && ex * nx + ez * nz < 0.30; if (detour) { cx = o.p.x + dx * (L + 0.46) + nx * 0.34; cz = o.p.z + dz * (L + 0.46) + nz * 0.34; } fx = -nx; fz = -nz; }
  const double ax = cx - l.x, az = cz - l.z, loin = dhypot(ax, az); const bool enPlace = !detour && loin < (pied ? 0.05 : 0.12); if (pied && (detour ? loin > 0.45 : loin > 1.0)) { fx = ax; fz = az; }   // il marche devant lui, puis finit de côté, déjà tourné vers la tôle
  const V3 F = A.versMonde({fx, 0, fz}); const float veut = float(datan2(F.x, F.z)), ecart = std::remainder(veut - M.cap, 6.2831853f), pas = float(dt) * std::min(3.8f, 1.f + 5.f * std::fabs(ecart)); if (M.t < prise || !pied) M.cap += std::clamp(ecart, -pas, pas); if (!u.humain) u.lacet = M.cap;
  double vit = 0; if (M.t <= prise - 0.05f || (!pied && loin > (pousse ? 0.05 : 0.2))) vit = std::min(pied ? 1.7 : 1.1, detour ? 1.7 : loin * 4); if (pied && M.t > 0) vit = 0; const V3 W = A.versMonde({loin > 0.03 ? ax / loin * vit : 0, 0, loin > 0.03 ? az / loin * vit : 0}); deplacer(m_, u, float(W.x), float(W.z), dt);
  if (M.t <= 0 && (!enPlace || std::fabs(ecart) > (pied ? 0.20f : 0.55f)) && (M.patience += float(dt)) < 3.5f) { if (loin > 3) return laisse(); return true; } if (M.t <= 0 && loin > 0.35) return laisse();
  const float avant = M.t; M.t += float(dt); if (avant < prise && M.t >= prise) { v.ouvertes &= ~(bit & ~v.faussees); M.fait = true; if (pied) evenement(v, "semelle", 0, k); } if (M.t >= fin) return laisse(); return true;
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
  if (!ferme && u.vehicule < 0 && refermable(v, k)) { fermerDehors(u, kv, k); if (u.main.suit) { evenement(v, "ferme", 0, k); return true; } }   // il se place, puis la referme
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
    float menee = 0; for (const Unite& u : m_.unites) if (u.main.suit && u.main.fait && u.main.k == v.id && u.main.piece == k) menee = u.main.quoi == 4 ? 0.34f : wr::veh::SHUT_HAND_S;   // au bout du bras, ou lancée par la semelle
    const double duree = menee > 0 ? menee : lourd ? 4.0 : k == Capot || k == Coffre ? 0.9 : o.genre == 'g' ? 0.8 : c.genre == Genre::Avion ? 1.6 : blinde(v) ? 1.1 : 0.5; const float avant = x; float& main = v.poignees[size_t(k)];
    // la main tire d'abord la poignée ; le battant part, prend de l'élan, freine en bout de course ; à la fermeture il ne ralentit pas : il claque
    if (but > 0 && x < 0.5f) main = std::min(1.f, main + float(dt / 0.1)); else main = std::max(0.f, main - float(dt / 0.25)); if (but > 0 && x == 0 && main < 1.f) continue;
    const double allure = std::min(1.0, 0.3 + 3.0 * std::min(but > double(x) ? double(x) : 1.0, 1.0 - double(x))) * 1.336, pas = dt / duree * allure;
    x = float(borne01(double(x) + std::clamp(but - double(x), -pas, pas))); if (avant > 0 && x == 0) evenement(v, "claque", 0, k);
  }
}
}  // namespace g1

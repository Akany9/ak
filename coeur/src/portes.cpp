// Portes des bâtiments ouverts : deux battants liés, va-et-vient (ils partent du côté opposé à celui qui pousse). On les ouvre et on les
// referme à la main, l'IA comprise ; chargé ou en courant, on pousse de l'épaule. Fermée, une porte arrête les corps et la vue ; une balle la perce.
// DÉCLARÉS : bois de 40 mm, poignée à 1 m, raideurs du battant. Le geste vient d'un vrai clip de Watch Dogs 2 (locomotion/dooropen) pour le buste et le bras, warender pose la main sur le battant.
#include <algorithm>
#include <cmath>
#include "g1/maths.hpp"
#include "g1/monde.hpp"
#include "g1/ia_escouade.hpp"

namespace g1 {
namespace {
constexpr double HAUT = 2.2, EPAIS = 0.02, POIGNEE_Y = 1.0, POIGNEE_BORD = 0.07, BRAS = 0.55, QUART = 1.5707963267948966;
constexpr float PRISE_S = 0.36f, OUVRE_S = 1.13f, FERME_S = 1.77f, FERME_PRISE_S = 0.62f, EPAULE_S = 0.75f, EPAULE_PRISE_S = 0.1f;   // la main (ou l'épaule) arrive ; le geste entier
bool vivant(const Unite& u) { return u.etat != EtatUnite::Mort; }
struct Repere { double e, l; };                                                    // le long du passage, en travers
Repere vers(const Passage& p, double lx, double lz) { const double x = lx - p.x, z = lz - p.z; return {x * p.dx + z * p.dz, x * -p.dz + z * p.dx}; }
bool pris(const Unite& u) { return u.main.quoi || u.gv.quoi || u.cac.geste || u.saut.t > 0 || u.renverse > 0 || u.vehicule >= 0 || u.couche; }
}  // namespace

float dureeMain(int quoi) { return quoi == 2 ? FERME_S : quoi == 3 ? EPAULE_S : OUVRE_S; }
float priseMain(int quoi) { return quoi == 3 ? EPAULE_PRISE_S : quoi == 2 ? FERME_PRISE_S : PRISE_S; }

// battant g (0 : vers +travers, 1 : vers −travers) : gond, sens gond → bord libre
Boite Monde::boiteBattant(const Porte& P, int g) const {
  const Interieur& r = interieurs[size_t(P.interieur)]; const Passage& p = r.portes[size_t(P.passage)]; const Structure& s = structures[size_t(r.structure)]; const double q = g ? -1 : 1, L = p.largeur * 0.5, a = P.x * QUART, tx = -p.dz, tz = p.dx;
  const double dx = -tx * q * dcos(a) + p.dx * dsin(a), dz = -tz * q * dcos(a) + p.dz * dsin(a), cx = p.x + tx * q * L + dx * L * 0.5, cz = p.z + tz * q * L + dz * L * 0.5;
  Boite b; double x, z; versMonde(s, cx, cz, x, z); b.cx = float(x); b.cz = float(z); b.cy = float(s.y + p.y + HAUT * 0.5); b.hx = float(L * 0.5 + 0.002); b.hy = float(HAUT * 0.5 - 0.01); b.hz = float(EPAIS); b.lacet = s.c.lacet + float(datan2(-dz, dx)); b.groupe = P.interieur; b.active = s.etat != 2; return b;
}
void Monde::poignee(const Porte& P, int g, double& x, double& y, double& z) const {
  const Interieur& r = interieurs[size_t(P.interieur)]; const Passage& p = r.portes[size_t(P.passage)]; const Structure& s = structures[size_t(r.structure)]; const double q = g ? -1 : 1, L = p.largeur * 0.5, a = P.x * QUART, tx = -p.dz, tz = p.dx, l = L - POIGNEE_BORD;
  versMonde(s, p.x + tx * q * L + (-tx * q * dcos(a) + p.dx * dsin(a)) * l, p.z + tz * q * L + (-tz * q * dcos(a) + p.dz * dsin(a)) * l, x, z); y = s.y + p.y + POIGNEE_Y;
}
int Monde::porteDeBoite(int boite) const { for (size_t k = 0; k < portes.size(); ++k) if (portes[k].boite >= 0 && (boite == portes[k].boite || boite == portes[k].boite + 1)) return int(k); return -1; }
int Monde::porteProche(const Unite& u) const {                                      // devant lui, à portée de main d'un battant
  int k = -1; double b = 1.7; const double fx = dsin(u.lacet), fz = dcos(u.lacet);
  for (size_t i = 0; i < portes.size(); ++i) { const Structure& s = structures[size_t(interieurs[size_t(portes[i].interieur)].structure)]; if (s.etat == 2 || !memeEtage(portes[i], u.y)) continue; for (int g = 0; g < 2; ++g) { double x, y, z; poignee(portes[i], g, x, y, z); const double dx = x - u.x, dz = z - u.z, d = dhypot(dx, dz); if (d < b && (d < 0.45 || dx * fx + dz * fz > 0.2 * d)) { b = d; k = int(i); } } }
  return k;
}
bool Monde::refermePorte(const Unite& u) const { return u.main.quoi == 2 && u.main.piece < 0 && (!u.humain || (dhypot(entree.avant, entree.cote) < 0.1 && !entree.visee && !entree.tir)); }   // le joueur aussi, tant qu'il laisse faire
void Monde::devantPorte(const Unite& u, float& vx, float& vz) const {               // la main prend la poignée : il arrive en freinant, à longueur de bras, et passe quand le battant s'écarte
  if (u.main.quoi != 1 || u.main.piece >= 0 || u.main.k < 0 || size_t(u.main.k) >= portes.size()) return; const Porte& P = portes[size_t(u.main.k)]; if (std::fabs(P.x) > 0.45f) return; const Interieur& r = interieurs[size_t(P.interieur)]; const Structure& s = structures[size_t(r.structure)]; const Passage& p = r.portes[size_t(P.passage)];
  double lx, lz, ax, az, bx, bz; versLocal(s, u.x, u.z, lx, lz); versMonde(s, 0, 0, ax, az); versMonde(s, p.dx, p.dz, bx, bz); const double cote = vers(p, lx, lz).e < 0 ? 1 : -1, nx = (bx - ax) * cote, nz = (bz - az) * cote, va = vx * nx + vz * nz, libre = std::max(0.0, (std::fabs(vers(p, lx, lz).e) - BRAS) * 5 + 4.5 * std::fabs(P.x)); if (va <= libre) return; vx -= float(nx * (va - libre)); vz -= float(nz * (va - libre));
}
void Monde::saisirPorte(Unite& u, int k, int quoi) {
  Porte& P = portes[size_t(k)]; const Interieur& r = interieurs[size_t(P.interieur)]; double lx, lz; versLocal(structures[size_t(r.structure)], u.x, u.z, lx, lz); const Repere q = vers(r.portes[size_t(P.passage)], lx, lz);
  u.main = {}; u.main.quoi = uint8_t(quoi); u.main.k = k; u.main.cote = q.e < 0 ? -1.f : 1.f; u.main.vantail = 0; const double c = dcos(double(u.lacet)), n = dsin(double(u.lacet)); double m = -1e9; for (int g = 0; g < 2; ++g) { double x, y, z; poignee(P, g, x, y, z); const double gauche = (x - u.x) * c - (z - u.z) * n; if (gauche > m) { m = gauche; u.main.vantail = uint8_t(g); } }   // la main gauche, la droite garde l'arme
}
bool Monde::pousserPorte() {                                                       // le joueur : ouvre, ou referme
  Unite& u = unites[size_t(joueur)]; if (mode == Mode::Strategique || u.etat == EtatUnite::Mort || pris(u)) return false; const int k = porteProche(u); if (k < 0) return false; const Porte& P = portes[size_t(k)];
  saisirPorte(u, k, P.but ? 2 : mainsPrises(u) || dhypot(u.vx, u.vz) > 2.8 ? 3 : 1); return true;   // lancé, il ne s'arrête pas à la poignée : l'épaule
}
// Il vient buter contre un battant fermé, et veut passer : l'IA et les civils l'ouvrent ; le joueur seulement s'il court, de l'épaule.
void Monde::heurterPorte(Unite& u, int k, double cx, double cz) {
  Porte& P = portes[size_t(k)]; if (P.but || pris(u) || !memeEtage(P, u.y)) return; const Interieur& r = interieurs[size_t(P.interieur)]; const Passage& p = r.portes[size_t(P.passage)]; const Structure& s = structures[size_t(r.structure)]; double lx, lz, mx, mz; versLocal(s, u.x, u.z, lx, lz); versLocal(s, u.x + cx, u.z + cz, mx, mz); const Repere a = vers(p, lx, lz), b = vers(p, mx, mz);
  const double v = dhypot(cx, cz), av = (a.e < 0 ? 1 : -1) * (b.e - a.e); if (v < 0.2 || av < 0.5 * v || std::fabs(a.e) > 1.1 || std::fabs(a.l + (b.l - a.l) * std::min(1.0, std::fabs(a.e) / std::max(av, 1e-3))) > p.largeur * 0.5 + 0.25) return; const bool vite = v > 3.8;
  if (u.humain && !(vite && std::fabs(a.e) < 0.55)) return; saisirPorte(u, k, vite || mainsPrises(u) || u.charge >= 0 || (!u.humain && ia && u.alerte >= 2 && ia->enAssaut(u.id)) ? 3 : 1);   // à l'assaut, on n'ouvre pas à la poignée : l'épaule, les deux mains sur l'arme
}
void Monde::tickPortes(double dt) {
  const auto recul = [](const Passage& p, float x) { return 0.45 + 0.75 * p.largeur * 0.5 * std::fabs(x); };   // où se tenir, passé le bout du battant, pour le repousser
  const auto attend = [&](Unite& u) {                                              // l'IA qui referme : le battant ne part que face à lui et à bout de bras
    auto& M = u.main; if (!refermePorte(u) || M.k < 0 || size_t(M.k) >= portes.size()) return false; const float repere = FERME_PRISE_S - 0.42f; if (M.t < repere - 0.001f || M.t >= repere + float(dt) - 0.001f || (M.patience += float(dt)) > 1.6f) return false; const Porte& P = portes[size_t(M.k)]; const Interieur& r = interieurs[size_t(P.interieur)]; const Passage& p = r.portes[size_t(P.passage)]; double lx, lz; versLocal(structures[size_t(r.structure)], u.x, u.z, lx, lz);
    const float cap = float(datan2(P.wx - u.x, P.wz - u.z)); return std::fabs(std::remainder(cap - u.lacet, 6.2831853f)) > 0.9f || std::fabs(vers(p, lx, lz).e) > recul(p, P.x) + 0.3; };
  const auto geste = [&](Unite& u, bool calme) {
    auto& M = u.main; if (!vivant(u)) { M = {}; u.porte = {}; return; }
    if (M.suit) return; if (M.quoi) { const float avant = M.t; if (!attend(u)) M.t += float(dt); const float prise = priseMain(M.quoi); if (M.piece >= 0) { if (M.t >= dureeMain(M.quoi) || u.vehicule >= 0) M = {}; return; }
      if (M.k < 0 || size_t(M.k) >= portes.size() || u.vehicule >= 0 || u.saut.t > 0 || u.cac.geste || u.renverse > 0) { M = {}; return; } Porte& P = portes[size_t(M.k)];
      if (avant < prise && M.t >= prise) { P.but = M.quoi == 2 ? 0.f : -M.cote; P.force = M.quoi == 3 ? 2.2f : 1.f; emettre(std::string("{\"type\":\"porte\",\"nature\":\"") + (M.quoi == 2 ? "ferme" : M.quoi == 3 ? "epaule" : "ouvre") + "\",\"porte\":" + std::to_string(M.k) + "}"); }
      const Interieur& r = interieurs[size_t(P.interieur)]; const Passage& p = r.portes[size_t(P.passage)]; const Structure& s = structures[size_t(r.structure)]; double lx, lz; versLocal(s, u.x, u.z, lx, lz); const Repere q = vers(p, lx, lz);
      if (M.quoi == 2 && u.humain && !refermePorte(u) && M.t < prise) { M = {}; return; }   // il repart : il la laisse ouverte
      if (refermePorte(u)) {   // il se retourne et la repousse, en accompagnant le battant
        double x, z; versMonde(s, p.x, p.z, x, z); const float but = float(datan2(x - u.x, z - u.z)), e = std::remainder(but - u.lacet, 6.2831853f); const double pas = std::min(3.8, 1 + 5 * std::fabs(double(e))) * dt * std::clamp(1 - (dhypot(u.vx, u.vz) - 0.9) / 0.9, 0.0, 1.0); u.lacet += float(std::clamp(double(e), -pas, pas)); const double loin = recul(p, P.x), v = std::clamp((loin - std::fabs(q.e)) * 4, -1.3, 1.3) * (q.e < 0 ? -1 : 1), w = -std::clamp(q.l * 2, -0.6, 0.6); double ax, az, bx, bz; versMonde(s, 0, 0, ax, az); versMonde(s, p.dx * v - p.dz * w, p.dz * v + p.dx * w, bx, bz); M.fait = true; deplacer(*this, u, float(bx - ax), float(bz - az), dt); }
      if (M.t >= dureeMain(M.quoi) || std::fabs(q.e) > 1.9 || std::fabs(q.l) > 1.9) M = {}; return; }
    if (u.vehicule >= 0) { u.porte = {}; return; }
    int k = u.porte.k; Repere q{}; const auto place = [&](int i) { const Porte& P = portes[size_t(i)]; const Interieur& r = interieurs[size_t(P.interieur)]; double lx, lz; versLocal(structures[size_t(r.structure)], u.x, u.z, lx, lz); q = vers(r.portes[size_t(P.passage)], lx, lz); return std::fabs(q.e) < 1.6 && std::fabs(q.l) < 1.2 && memeEtage(P, u.y); };
    if (k >= 0 && (size_t(k) >= portes.size() || !place(k))) u.porte = {}, k = -1;
    if (k < 0) { for (size_t i = 0; i < portes.size(); ++i) if (std::fabs(portes[i].wx - u.x) < 1.8 && std::fabs(portes[i].wz - u.z) < 1.8 && place(int(i))) { u.porte.k = int(i); u.porte.cote = q.e < 0 ? -1.f : 1.f; break; } return; }
    // franchie, au calme, et personne derrière lui : il la referme
    Porte& P = portes[size_t(k)]; if (u.humain || !calme || P.but == 0 || std::fabs(P.x) < 0.9f || q.e * u.porte.cote > 0 || std::fabs(q.e) < 1.15 || u.charge >= 0 || pris(u) || mainsPrises(u) || u.recharge > 0) return;
    for (const Unite& o : unites) if (&o != &u && vivant(o) && o.vehicule < 0 && std::fabs(o.x - P.wx) < 5 && std::fabs(o.z - P.wz) < 5 && memeEtage(P, o.y)) { double lx, lz; const Interieur& r = interieurs[size_t(P.interieur)]; versLocal(structures[size_t(r.structure)], o.x, o.z, lx, lz); const Repere w = vers(r.portes[size_t(P.passage)], lx, lz); if (w.e * q.e < 0.9 * std::fabs(q.e) && std::fabs(w.l) < 4) { return; } }
    u.porte = {}; saisirPorte(u, k, 2);
  };
  for (Unite& u : unites) if (!u.macro) geste(u, u.alerte == 0 && !(ia && ia->enAssaut(u.id))); else u.main = {}; for (Unite& u : civils) if (u.vehicule < 0) geste(u, true); else u.main = {};
  for (Porte& P : portes) {
    if (P.x == P.but && P.v == 0) continue; const Interieur& r = interieurs[size_t(P.interieur)]; if (structures[size_t(r.structure)].etat == 2) continue; float but = P.but;
    if (but == 0) { const Passage& p = r.portes[size_t(P.passage)]; const auto gene = [&](const Unite& u) { if (!vivant(u) || u.vehicule >= 0 || std::fabs(u.x - P.wx) > 1.5 || std::fabs(u.z - P.wz) > 1.5 || !memeEtage(P, u.y)) return false; double lx, lz; versLocal(structures[size_t(r.structure)], u.x, u.z, lx, lz); const Repere q = vers(p, lx, lz); return std::fabs(q.l) < p.largeur * 0.5 + 0.1 && (std::fabs(q.e) < 0.4 || (q.e * P.x > 0 && std::fabs(q.e) < 0.3 + p.largeur * 0.5 * dsin(double(std::fabs(P.x)) * QUART) && std::fabs(q.l) > 0.35)); };
      bool g = false; for (const Unite& u : unites) g |= gene(u); for (const Unite& u : civils) g |= gene(u); if (g) but = P.x; }              // quelqu'un dans l'embrasure : le battant s'arrête contre lui
    const float w = (P.but ? 5.2f : 6.f) * P.force; P.v += (w * w * (but - P.x) - 1.75f * w * P.v) * float(dt); if (but == P.x && P.but == 0) P.v = 0; const float avant = P.x; P.x += P.v * float(dt);   // elle part, prend de l'élan, freine en bout de course
    if (std::fabs(P.x) > 1) { P.x = P.x < 0 ? -1.f : 1.f; P.v *= -0.15f; } if (P.but == 0 && (std::fabs(P.x) < 0.012f || P.x * avant < 0)) { P.x = P.v = 0; emettre("{\"type\":\"porte\",\"nature\":\"claque\",\"porte\":" + std::to_string(&P - portes.data()) + "}"); } if (P.but != 0 && std::fabs(P.but - P.x) < 0.003f && std::fabs(P.v) < 0.05f) { P.x = P.but; P.v = 0; }
    if (physique && P.boite >= 0) for (int g = 0; g < 2; ++g) physique->maj_boite(P.boite + g, boites[size_t(P.boite + g)] = boiteBattant(P, g));
  }
}
}  // namespace g1

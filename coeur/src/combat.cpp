// Module 4.7 — Monde 3D jouable : combat tactique (TPS). Déplacement avec inertie, lancers de rayon (terrain, structures
// orientées, unités en capsules, convois), balistique à sous-pas de 1/120 s (gravité + traînée), pénétration des
// matériaux, blessures localisées (jambes → boiterie, bras → précision et rechargement), usure et enrayement des armes,
// suppression, IA d'escouade (patrouille, engagement, couverture, repli), destruction par seuil (structures
// « pré-fracturées » : intacte → endommagée → fracturée) reliée au modèle de données (ponts → graphe, usines → économie).
#include <array>
#include <wr/fallen.hpp>
#include <wr/body_build.hpp>
#include <wr/getup.hpp>
#include <wr/melee.hpp>
#include <algorithm>
#include <cmath>
#include "g1/balistique.hpp"
#include "g1/ia_escouade.hpp"
#include "g1/monde.hpp"
#include "g1/vehicules.hpp"
#include "g1/divisions.hpp"
#include "g1/strategie.hpp"
#include <wr/anim_scheduler.hpp>

namespace g1 {

constexpr double RAYON_CORPS = 0.35, TAILLE_DEBOUT = 1.8, TAILLE_ACCROUPI = 1.2;
constexpr float MOA = 0.000290888f;

static double ang(double a) { while (a > 3.14159265358979) a -= 6.28318530717959; while (a < -3.14159265358979) a += 6.28318530717959; return a; }
static bool vivant(const Unite& u) { return u.etat != EtatUnite::Mort; }

int Monde::creerUnite(int faction, double x, double z, int arme, bool humain) {
  Unite u; u.id = int(unites.size()); u.faction = faction; u.x = x; u.z = z; u.y = hauteur(x, z); u.arme = arme; u.humain = humain;
  const Arme& a = D.armes[size_t(arme) % D.armes.size()]; u.munitions = a.chargeur; u.reserve = a.chargeur * 4; if (armeGrenade(u) >= 0) u.grenades = std::max(0, factions.empty() ? 0 : factions[size_t(faction)].c.grenades);
  u.objX = x; u.objZ = z; u.percevoir = rng.unif() * D.reglages.delaiPerception; u.etat = humain ? EtatUnite::Joueur : EtatUnite::Patrouille;
  unites.push_back(u); return u.id;
}

// --------------------------------------------------------------------------------------------- lancers de rayon
static bool rayonOBB(const Structure& s, double ox, double oy, double oz, double dx, double dy, double dz, double& t, double& sortie) {
  double c = dcos(s.c.lacet), sn = dsin(s.c.lacet);
  double lx = (ox - s.c.x) * c - (oz - s.c.z) * sn, lz = (ox - s.c.x) * sn + (oz - s.c.z) * c, ly = oy - (s.y - 1.0);
  double ldx = dx * c - dz * sn, ldz = dx * sn + dz * c, ldy = dy;
  double hgt = s.etat == 2 ? s.c.h * 0.3 + 1.0 : s.c.h + 1.0;   // fracturée : tas de gravats
  double mn[3] = {-s.c.l * 0.5, 0, -s.c.p * 0.5}, mx[3] = {s.c.l * 0.5, hgt, s.c.p * 0.5}, o[3] = {lx, ly, lz}, d[3] = {ldx, ldy, ldz};
  double t0 = -1e30, t1 = 1e30;
  for (int k = 0; k < 3; ++k) {
    if (std::fabs(d[k]) < 1e-12) { if (o[k] < mn[k] || o[k] > mx[k]) return false; continue; }
    double a = (mn[k] - o[k]) / d[k], b = (mx[k] - o[k]) / d[k]; if (a > b) std::swap(a, b);
    t0 = std::max(t0, a); t1 = std::min(t1, b); if (t0 > t1) return false;
  }
  if (t1 < 0) return false; t = std::max(0.0, t0); sortie = t1; return true;
}

bool Monde::pointVise(double& x, double& z) const {
  const float l = entree.lacetCam, t = entree.tangageCam; const double c = dcos(t), dx = dsin(l) * c, dy = dsin(t), dz = dcos(l) * c; float d; int boite; if (!physique || !physique->raycast(float(entree.camX), float(entree.camY), float(entree.camZ), float(dx), float(dy), float(dz), 600, d, boite)) return false;
  const double k = boite >= 0 ? std::max(0.0, d - 1.5) : double(d); x = entree.camX + dx * k; z = entree.camZ + dz * k; return true;
}
bool Monde::ordonner(int escouade, int type, bool discret, bool avecPoint, double x, double z) {
  std::string refus = "l'IA simple n'exécute pas d'ordres"; const wr::ai::Point p{float(x), 0, float(z)};
  if (type == 9 && ia) {   // pont provisoire : l'escouade rejoint la rive la plus proche d'elle et le construit
    for (auto& v : ia->escouades()) if (v.id == escouade) { StructureCfg c; const double lx = v.pos.x, lz = v.pos.z, px = avecPoint ? x : lx, pz = avecPoint ? z : lz; const int f = unites[size_t(v.unite)].faction; if (!strat->site(px, pz, lx, lz, c, refus)) break;
        if (!v.commandable) { refus = "cette escouade ne répond pas à vos ordres"; break; } const Provisoire* w = strat->pontProvisoire(f, px, pz, lx, lz, refus); if (!w) break;
        const wr::ai::Point ou{float(w->x), 0, float(w->z)}; if (ia->ordre(escouade, 1, discret, &ou, refus)) { if (divisions) divisions->annulerGroupe(escouade); return true; } break; } else refus = "cette escouade ne répond pas à vos ordres";
  } else if (ia && ia->ordre(escouade, type, discret, avecPoint ? &p : nullptr, refus)) { if (divisions) divisions->annulerGroupe(escouade); return true; }
  emettre("{\"type\":\"refus\",\"raison\":\"" + refus + "\"}"); return false;
}
bool Monde::lancer(double ox, double oy, double oz, double dx, double dy, double dz, double maxT, int ignorer, Touche& res) const {
  double L = std::sqrt(dx * dx + dy * dy + dz * dz); if (L < 1e-9) return false; dx /= L; dy /= L; dz /= L;
  double best = maxT; bool touche = false; res = Touche{};
  // terrain et bâtiments : délégués à l'adaptateur physique (IPhysicsWorld : r88 par défaut, Jolt, Havok)
  { float d; int bt; if (physique && physique->raycast(float(ox), float(oy), float(oz), float(dx), float(dy), float(dz), float(best), d, bt)) {
      best = d; touche = true; res = Touche{}; if (bt >= 0) { res.structure = structureDe(bt); res.boite = bt; } else res.terrain = true; } }
  for (size_t i = 0; i < unites.size(); ++i) {   // capsule verticale ≈ cylindre (rayon 0,35 m)
    const Unite& u = unites[i]; if (int(i) == ignorer || !vivant(u) || (u.vehicule >= 0 && parc->cfg(parc->V[size_t(u.vehicule)]).genre != Genre::DeuxRoues && parc->cfg(parc->V[size_t(u.vehicule)]).genre != Genre::Affut)) continue;
    if (u.couche && u.pose > 0.5f) {   // à plat ventre : trois rondelles basses, de la tête aux pieds
      for (int q = 0; q < 3; ++q) { const double ux = u.x - dsin(u.lacet) * (0.6 * q - 0.3) - ox, uz = u.z - dcos(u.lacet) * (0.6 * q - 0.3) - oz, a = dx * dx + dz * dz; if (a < 1e-12) break; const double b = -2 * (ux * dx + uz * dz), c = ux * ux + uz * uz - 0.3 * 0.3, disc = b * b - 4 * a * c; if (disc < 0) continue;
        const double t = (-b - std::sqrt(disc)) / (2 * a), y = oy + dy * t - u.y; if (t < 0 || t >= best || y < 0 || y > 0.45) continue; best = t; touche = true; res = Touche{}; res.unite = int(i); res.partie = q == 0 ? (y > 0.2 ? 1 : 3) : q == 1 ? 2 : 4; }
      continue; }
    double ux = u.x - ox, uz = u.z - oz, a = dx * dx + dz * dz; if (a < 1e-12) continue;
    double b = -2 * (ux * dx + uz * dz), c = ux * ux + uz * uz - RAYON_CORPS * RAYON_CORPS, disc = b * b - 4 * a * c; if (disc < 0) continue;
    double t = (-b - std::sqrt(disc)) / (2 * a); if (t < 0 || t >= best) continue;
    double y = oy + dy * t - u.y, haut = hauteurCorps(u); if (y < 0 || y > haut) continue;
    best = t; touche = true; res = Touche{}; res.unite = int(i);
    double lat = std::fabs((ox + dx * t - u.x) * dcos(u.lacet) - (oz + dz * t - u.z) * dsin(u.lacet));
    res.partie = y > haut * 0.86 ? 1 : y > haut * 0.53 ? (lat > 0.22 ? 3 : 2) : 4;
  }
  for (size_t i = 0; i < civils.size(); ++i) { const Unite& u = civils[i]; if (!vivant(u) || u.vehicule >= 0) continue;   // au volant : c'est la caisse qu'on touche d'abord
    const double ux = u.x - ox, uz = u.z - oz, a = dx * dx + dz * dz; if (a < 1e-12) continue; const double b = -2 * (ux * dx + uz * dz), c = ux * ux + uz * uz - RAYON_CORPS * RAYON_CORPS, disc = b * b - 4 * a * c; if (disc < 0) continue;
    const double t = (-b - std::sqrt(disc)) / (2 * a), y = oy + dy * t - u.y; if (t < 0 || t >= best || y < 0 || y > (u.couvert ? TAILLE_ACCROUPI : TAILLE_DEBOUT)) continue; best = t; touche = true; res = Touche{}; res.civil = int(i); }
  for (size_t i = 0; i < convois.size(); ++i) {
    const Convoi& v = convois[i]; if (v.etat == 2) continue; Structure s; s.c.x = v.x; s.c.z = v.z; s.c.l = 2.5f; s.c.p = 7.f; s.c.h = 2.f; s.c.lacet = v.lacet; s.y = solRoute(v.x, v.z) + 1;
    double t, sortie; if (rayonOBB(s, ox, oy, oz, dx, dy, dz, t, sortie) && t < best) { best = t; touche = true; res = Touche{}; res.convoi = int(i); }
  }
  if (parc) for (const Vehicule& v : parc->V) { double t; if (v.id != sansVehicule && parc->rayon(v, {ox, oy, oz}, {dx, dy, dz}, best, t) && t < best) { best = t; touche = true; res = Touche{}; res.vehicule = v.id; } }
  if (double t; parc && parc->rayonDebris({ox, oy, oz}, {dx, dy, dz}, best, t)) { best = t; touche = true; res = Touche{}; }
  if (!touche) return false;
  res.t = best; res.x = ox + dx * best; res.y = oy + dy * best; res.z = oz + dz * best; return true;
}

// --------------------------------------------------------------------------------------------- destruction
void Monde::degatsStructure(int si, float degats, int faction, double, double) {
  Structure& s = structures[si]; const Materiau& m = D.materiaux[size_t(s.c.materiau) % D.materiaux.size()];
  if (s.etat == 2) { if (s.c.role == Role::Pont) s.pv = std::max(0.f, s.pv - degats / std::max(0.1f, m.resistance)); return; }   // un pont en chantier : les travaux reculent
  s.pv -= degats / std::max(0.1f, m.resistance);
  if (s.etat == 0 && s.pv < s.pvMax * 0.6f) { s.etat = 1; emettre("{\"type\":\"structure\",\"id\":" + std::to_string(si) + ",\"etat\":1}"); }
  if (s.pv > 0) return;
  s.etat = 2; s.pv = 0; s.chaleur = 1;   // bascule vers le maillage pré-fracturé ; incendie (signature thermique)
  if (physique) { physique->maj_boite(si, boites[size_t(si)] = boiteDe(s)); if (s.interieur >= 0) for (size_t k = structures.size(); k < boites.size(); ++k) if (proprietaires[k - structures.size()] == si) { boites[k].active = false; physique->maj_boite(int(k), boites[k]); } }
  if (s.interieur >= 0) for (auto& u : unites) { double lx, lz; versLocal(s, u.x, u.z, lx, lz); if (!vivant(u) || std::fabs(lx) > s.c.l * 0.5 || std::fabs(lz) > s.c.p * 0.5) continue;   // enseveli
    const float avant = u.pv; u.pv = 0; u.vx = u.vz = 0; u.etat = EtatUnite::Mort; emettre("{\"type\":\"mort\",\"unite\":" + std::to_string(u.id) + ",\"par\":-1}"); if (u.humain) ralentir("joueur abattu"); if (ia) ia->blesse(u, avant, -1); }
  emettre("{\"type\":\"structure\",\"id\":" + std::to_string(si) + ",\"etat\":2,\"role\":" + std::to_string(int(s.c.role)) + ",\"par\":" + std::to_string(faction) + "}");
  for (double x = s.c.x - s.c.l * 0.5; x <= s.c.x + s.c.l * 0.5; x += cell)   // valeur foncière et capacité effondrées
    for (double z = s.c.z - s.c.p * 0.5; z <= s.c.z + s.c.p * 0.5; z += cell) {
      int ci = celluleIndex(x, z); if (ci >= 0) { cellules[ci].usure = std::min(1.f, cellules[ci].usure + 0.5f); cellules[ci].densite *= 0.5f; uint8_t* p = &splat[size_t(ci) * 4]; p[1] = uint8_t(std::min(255, p[1] + 128)); }
    }
  if (s.c.role == Role::Pont && s.arete >= 0) {
    for (auto& e : aretes) if (e.pont == si) e.coupee = true; emettre("{\"type\":\"pont_coupe\",\"structure\":" + std::to_string(si) + "}"); ralentir("pont détruit");
    for (auto& f : factions) f.moral -= 0.02f;
  }
  if (s.c.faction >= 0) factions[s.c.faction].nbStructures--;
  for (float& q : s.stock) q = 0;   // ce qu'il contenait est perdu
  if (strat) strat->detruite(si);
  if ((s.c.role == Role::Residentiel || s.c.role == Role::Hopital) && faction >= 0 && faction != s.c.faction) { if (strat && strat->enFrappe) strat->civilesDetruites = si; else crimeDeGuerre(faction, si); }   // une frappe : un seul crime, jugé après l'impact
  if (!strat || !strat->enFrappe) services();
}

void Monde::rouvrirPont(int si) {   // assez solide pour rouler dessus : graphe routier, obstacles et navigation suivent
  Structure& s = structures[size_t(si)]; s.etat = 1; s.chaleur = 0.25f; for (auto& e : aretes) if (e.pont == si) e.coupee = false;
  if (physique) physique->maj_boite(si, boites[size_t(si)] = boiteDe(s)); if (s.c.faction >= 0) factions[size_t(s.c.faction)].nbStructures++;
  emettre("{\"type\":\"structure\",\"id\":" + std::to_string(si) + ",\"etat\":1}"); if (strat) strat->marquer();
}

// Charge connue en kg de TNT : souffle (Kingery-Bulmash) et éclats (Mott, Gurney) comptés à part. Un mur arrête les éclats et la moitié du souffle ; un homme couché n'offre qu'un dixième de sa surface.
float Monde::souffleSurHomme(const Unite& u, double x, double y, double z, const Arme& a) {
  const bool bas = u.couche && u.pose > 0.5f; const double h = bas ? 0.25 : u.couvert ? 0.6 : 1.0, d = std::sqrt((u.x - x) * (u.x - x) + (u.y + h - y) * (u.y + h - y) + (u.z - z) * (u.z - z)); if (d > std::max({a.souffleM * 1.5f, a.eclatsM50 * 3.5f, 3.f})) return -1; bool abri = false;
  if (physique && d > 0.4) { const float dx = float(u.x - x), dy = float(u.y + h - y - 0.4), dz = float(u.z - z), l = std::sqrt(dx * dx + dy * dy + dz * dz); float r; int b; if (l > 0.1f) abri = physique->raycast(float(x), float(y + 0.4), float(z), dx / l, dy / l, dz / l, l - 0.2f, r, b); }
  abriSouffle_ = abri; double mal = 0; const double P = surpression(d, a.tntKg) * (abri ? 0.5 : 1); if (P > 60) mal += (P - 60) * 0.32;                               // poumon : seuil vers 100 kPa, presque toujours mortel vers 400
  if (!abri) { double n = eclatsRecus(a, d, bas ? 0.1 : u.couvert ? 0.25 : 0.5), s = 1; const double fin = dexp(-std::min(n, 40.0)); int k = 0; while (n > 0 && k < 6 && (s *= std::max(1e-9f, rng.unif())) > fin) ++k; for (int i = 0; i < k; ++i) mal += (25 + 75 * std::min(1.6, std::sqrt(energieEclat(a, d, rng.unif()) / 1500))) * (0.6 + 0.6 * rng.unif()); }
  return float(mal);
}
// La quantité de mouvement d'une balle, m · v, est petite (5,6 N·s pour une 7,62 × 39) : un homme touché tombe surtout parce que ses muscles lâchent. ×14 pour qu'on lise d'où vient le coup (DÉCLARÉ)
static double elanBalle(const Arme& a, const Projectile& p) { return std::min(160.0, a.masseG * 1e-3 * std::sqrt(p.vx * p.vx + p.vy * p.vy + p.vz * p.vz) * 14); }
// Corps lancé. Vitesse : impulsion du souffle × surface / masse ; impulsion en m^(2/3)/R (forme de Held ; coefficient DÉCLARÉ, 200 Pa·s doublés par la réflexion, 0,6 m² de face, 85 kg équipé). Sous 2,6 m/s il chancelle, sous 0,8 rien.
// Une balle qui ne tue pas peut faucher : le seuil suit le poids, l'endroit touché et sa course (wr::body::knockdown). Il part avec son élan, poussé par le coup.
bool Monde::faucher(Unite& u, int partie, double dx, double dy, double dz, double elan) {
  if (!vivant(u) || u.renverse > 0 || u.vehicule >= 0 || u.couche || u.couvert || u.macro || u.cac.geste) return false; const wr::body::Build b = wr::body::typical(uint32_t(u.id), 6); const double v = dhypot(u.vx, u.vz), l = std::sqrt(dx * dx + dy * dy + dz * dz); if (l < 1e-6 || elan < wr::body::knockdown(b, partie, float(v))) return false;
  double x = u.vx * 0.85 + dx / l * elan / b.total() * 1.6, z = u.vz * 0.85 + dz / l * elan / b.total() * 1.6; const double n = dhypot(x, z); if (n < 0.1) return false; const double k = std::max(1.0, 2.7 / n); projeter(u, x * k, 1.2, z * k); return u.renverse > 0;
}
constexpr double RELEVE_S = double(wr::getup::DOWN_S);                         // au sol, puis debout : il roule, il est sonné, puis le vrai clip (3,5 s au plus)
void Monde::projeter(Unite& u, double vx, double vy, double vz) {
  if (u.vehicule >= 0 || u.macro || u.saut.t > 0 || (u.cac.geste && vivant(u))) return; const double h = std::min(11.0, dhypot(vx, vz)), v = dhypot(h, vy); if (v < 0.8 || (u.proj.genre == 1 && u.proj.t < u.proj.duree && u.proj.v > h)) return; u.cac = {}; auto& p = u.proj; p = {}; p.cap = float(datan2(vx, vz));
  if (v < 2.6) { if (vivant(u) && !u.couche) { p.genre = 2; p.duree = 1.3f; p.v = float(h); u.renverse = std::max(u.renverse, 1.1f); } return; }
  p.genre = 1; vy = std::clamp(vy, 1.2, 6.5); p.haut = float(vy * vy / 19.62); p.duree = float(std::clamp(2 * vy / 9.81 + 0.22, 0.55, 1.5)); p.v = float(h); if (vivant(u)) u.renverse = p.duree + float(RELEVE_S); u.couche = false; u.pose = 0; u.gv = {}; u.lancer = std::min(u.lancer, 0.f);
}
void Monde::souffler(Unite& u, double x, double y, double z, double tnt) {
  const double corps = u.couche && u.pose > 0.5f ? 0.15 : u.couvert ? 0.55 : 1.0, dx = u.x - x, dy = u.y + 1 - y, dz = u.z - z, d = std::max(0.8, std::sqrt(dx * dx + dy * dy + dz * dz)), h = std::max(0.05, dhypot(dx, dz)); if (tnt <= 0 || d > 60) return;
  const double v = 200 * 2 * dcbrt(tnt * tnt) / d * 0.6 / 85 * corps, pente = std::clamp(0.45 + 0.4 * std::max(0.0, dy) / d, 0.45, 0.85); projeter(u, dx / h * v * 0.85, v * pente, dz / h * v * 0.85);
}
void Monde::avancerProjection(Unite& u, double dt) {
  auto& p = u.proj; if (!p.genre) return; p.t += float(dt); if (p.genre == 2 && vivant(u)) { const float v = p.v * std::max(0.f, 1 - p.t / 0.7f); u.vx = float(dsin(p.cap)) * v; u.vz = float(dcos(p.cap)) * v; if (v > 0.05f) deplacer(*this, u, u.vx, u.vz, dt); else u.vx = u.vz = 0; }   /* bousculé : deux ou trois pas pour se rattraper */
  if (p.genre == 1 && u.vehicule < 0) { const float v = p.t < p.duree ? p.v : p.v * 0.35f * std::max(0.f, 1 - (p.t - p.duree) / 0.35f); u.vx = float(dsin(p.cap)) * v; u.vz = float(dcos(p.cap)) * v; if (v > 0.01f) deplacer(*this, u, u.vx, u.vz, dt); else u.vx = u.vz = 0; }   // il roule encore un peu à l'atterrissage
  if (vivant(u) && p.t > (p.genre == 2 ? p.duree : p.duree + float(RELEVE_S))) p = {};
}
void Monde::explosion(double x, double y, double z, const Arme& a, int faction, int tireur) {
  int surface = 0; { const double sol = hauteur(x, z), dessus = y - sol; if (sol < D.scenario.niveauEau && y < D.scenario.niveauEau + 1.5) surface = 3; else { if (parc) for (const Vehicule& v : parc->V) { const V3 e = v.p - V3{x, y, z}; const double q = parc->cfg(v).L * 0.5 + 0.6; if (pt(e, e) < q * q) { surface = 2; break; } }   // 0 terre, 1 béton, 2 tôle, 3 eau, 4 en l'air : l'affichage choisit l'effet
      if (!surface && physique) for (int k = 0; k < 4 && !surface; ++k) { static const float C[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}}; float r; int b = -1; if (physique->raycast(float(x), float(y + 0.3), float(z), C[k][0], 0, C[k][1], 0.9f, r, b) && b >= 0) surface = 1; } if (!surface && dessus > 2.5) surface = 4; } }
  emettre("{\"type\":\"explosion\",\"arme\":\"" + a.id + "\",\"surface\":" + std::to_string(surface) + ",\"x\":" + std::to_string(x - origineX) + ",\"y\":" + std::to_string(y) + ",\"z\":" + std::to_string(z - origineZ) + ",\"r\":" + std::to_string(a.rayonExplosion) + ",\"tnt\":" + std::to_string(a.tntKg) + ",\"effet\":" + std::to_string(int(a.effet)) + ",\"sol\":" + std::to_string(y - hauteur(x, z)) + "}");
  if (parc) parc->souffle({x, y, z}, a, faction, tireur);
  for (auto& u : unites) {
    if (!vivant(u) || (u.vehicule >= 0 && parc->blinde(parc->V[size_t(u.vehicule)]))) continue; double d = std::sqrt((u.x - x) * (u.x - x) + (u.y + 1 - y) * (u.y + 1 - y) + (u.z - z) * (u.z - z));
    if (a.tntKg > 0) { const float mal = souffleSurHomme(u, x, y, z, a); if (mal < 0) continue; const float avant = u.pv; u.suppression = std::min(1.f, u.suppression + 0.8f); if (ia) ia->souffle(u); coupRecu(u, 3, 2, x, y, z, u.x - x, u.y + 1.1 - y, u.z - z, 25 + mal * 0.8); if (mal > 0) { u.pv -= mal; u.jambe = std::min(1.f, u.jambe + mal * 0.004f); if (u.pv <= 0 && u.etat != EtatUnite::Mort) { u.etat = EtatUnite::Mort; emettre("{\"type\":\"mort\",\"unite\":" + std::to_string(u.id) + ",\"par\":" + std::to_string(tireur) + "}"); if (u.humain) ralentir("joueur abattu"); } if (ia) ia->blesse(u, avant, tireur); } if (!abriSouffle_) souffler(u, x, y, z, a.tntKg); continue; }
    if (d > a.rayonExplosion * 2) continue;
    const float avant = u.pv; u.suppression = std::min(1.f, u.suppression + 0.8f); if (ia) ia->souffle(u);
    if (d < a.rayonExplosion && a.delai > 0 && physique) {   // éclats : un mur arrête tout
      const float dx = float(u.x - x), dy = float(u.y + (u.couvert ? 0.6 : 1.1) - y - 0.3), dz = float(u.z - z); float r; int b; const float l = std::sqrt(dx * dx + dy * dy + dz * dz); if (l > 0.1f && physique->raycast(float(x), float(y + 0.3), float(z), dx, dy, dz, l, r, b)) continue; }
    if (d < a.rayonExplosion) {
      float k = float(1 - d / a.rayonExplosion); coupRecu(u, 3, 2, x, y, z, u.x - x, u.y + 1.1 - y, u.z - z, 40 + 110 * k); u.pv -= a.degats * k * k; u.jambe = std::min(1.f, u.jambe + 0.5f * k);
      if (u.pv <= 0 && u.etat != EtatUnite::Mort) { u.etat = EtatUnite::Mort; emettre("{\"type\":\"mort\",\"unite\":" + std::to_string(u.id) + ",\"par\":" + std::to_string(tireur) + "}"); }
      if (ia) ia->blesse(u, avant, tireur);
    }
  }
  if (ia) ia->bruit(x, z, true);
  if (strat) strat->bombarde(x, z, a.rayonExplosion);
  for (size_t i = 0; i < civils.size(); ++i) { const Unite& u = civils[i]; if (u.vehicule >= 0) continue; const double d = dhypot(dhypot(u.x - x, u.z - z), u.y + 1 - y); if (vivant(u) && a.tntKg > 0) { const float mal = souffleSurHomme(u, x, y, z, a); if (mal >= 0) coupRecu(civils[i], 3, 2, x, y, z, u.x - x, u.y + 1.1 - y, u.z - z, 25 + mal * 0.8); if (mal > 0) blesserCivil(int(i), mal, tireur, faction); if (mal >= 0 && !abriSouffle_) souffler(civils[i], x, y, z, a.tntKg); continue; } if (!vivant(u) || d >= a.rayonExplosion) continue; const float dx = float(u.x - x), dy = float(u.y + 0.8 - y), dz = float(u.z - z); float r; int b; const float l = std::sqrt(dx * dx + dy * dy + dz * dz);
    if (a.delai > 0 && l > 0.1f && physique && physique->raycast(float(x), float(y + 0.3), float(z), dx, dy, dz, l, r, b)) continue; const float k = float(1 - d / a.rayonExplosion); coupRecu(civils[i], 3, 2, x, y, z, u.x - x, u.y + 1.1 - y, u.z - z, 40 + 110 * k); blesserCivil(int(i), a.degats * k * k, tireur, faction); }
  if (a.impulsion > 0) for (size_t i = 0; i < structures.size(); ++i) {
    const Structure& s = structures[i]; double d = std::max(0.0, dhypot(s.c.x - x, s.c.z - z) - std::max(s.c.l, s.c.p) * 0.5);
    const double R = a.tntKg > 0 ? a.souffleM * 0.9 : a.rayonExplosion; if (d < R) degatsStructure(int(i), a.impulsion * float(1 - d / R), faction, x, z);
  }
  for (auto& v : convois) {
    if (v.etat == 2) continue; double d = dhypot(v.x - x, v.z - z);
    const double R = a.tntKg > 0 ? a.souffleM : a.rayonExplosion * 1.5; if (d < R) { v.pv -= a.impulsion * (a.tntKg > 0 ? 0.3f : 0.05f) * float(1 - d / R); if (v.pv <= 0 && v.etat != 2) { v.etat = 2; if (parc) { parc->convoiPerdu(v); parc->epaveConvoi(v); } if (divisions) divisions->convoiPerdu(v); emettre("{\"type\":\"convoi_detruit\",\"faction\":" + std::to_string(v.faction) + ",\"par\":" + std::to_string(faction) + "}"); ralentir("convoi détruit"); } }
  }
}

// --------------------------------------------------------------------------------------------- tir et projectiles
float Monde::dispersion(const Unite& u) const {
  const Arme& a = D.armes[size_t(u.arme) % D.armes.size()]; const float v2 = u.vx * u.vx + u.vz * u.vz;
  return a.dispersionMoa * MOA * (1 + 1.5f * u.bras + 2.f * u.suppression + std::min(2.f, v2 * 0.2f) + (u.humain && entree.visee ? -0.5f : 0.f) + (meteo == 1 || meteo == 3 ? 0.5f * meteoIntensite : 0.f)) * (u.couche && u.pose > 0.9f && v2 < 0.04f ? 0.6f : 1.f);   // couché, immobile : les coudes au sol
}
float Monde::chute(const Arme& a, float m) const {   // même équation que les projectiles, tir à plat : de combien il faut lever le canon
  if (m <= 0 || a.v0 <= 0) return 0; double x = 0, y = 0, vx = a.v0, vy = 0; const double h = 1.0 / 400; for (int k = 0; k < 4000 && x < m && vx > 1; ++k) { const double v = std::sqrt(vx * vx + vy * vy); vx -= a.traineeK * v * vx * h; vy -= (a.traineeK * v * vy + D.reglages.gravite) * h; x += vx * h; y += vy * h; } return float(-y / std::max(1.0, x));
}
void Monde::tirer(Unite& u, float lacet, float tangage) {
  const Arme& a = D.armes[size_t(u.arme) % D.armes.size()];
  if (u.recharge > 0 || u.cadence > 0 || mainsPrises(u) || (u.main.quoi && u.main.quoi != 3 && (u.main.suit || u.main.t < 0.8f))) return;   // une main sur le battant : il ne tire pas
  if (u.enraye) return;
  int accroche = -1; if (a.antiaerien) { accroche = u.humain ? (autodirecteur.t >= 0.8f ? autodirecteur.cible : -1) : parc ? parc->accrocher({u.x, u.y + hauteurCanon(u), u.z}, {dsin(lacet) * dcos(tangage), dsin(tangage), dcos(lacet) * dcos(tangage)}, a.portee, 0.95) : -1; if (accroche < 0) { if (u.humain && ticks % 40 == 0) emettre("{\"type\":\"inventaire\",\"nature\":\"refus\",\"raison\":\"aucune cible aérienne : l'autodirecteur n'accroche rien\"}"); return; } }
  if (u.munitions <= 0) { if (u.reserve > 0) u.recharge = rechargeDe(u); return; }
  u.cadence = 60.f / a.cadenceRpm; u.munitions--; u.usure = std::min(1.f, u.usure + a.usureParTir);
  if (rng.unif() < a.enrayementBase + u.usure * u.usure * 0.05f) {   // dégradation mécanique : enrayement
    u.enraye = true; if (u.humain) emettre("{\"type\":\"enrayement\",\"usure\":" + std::to_string(u.usure) + "}"); return;
  }
  const float disp = dispersion(u);
  u.chaleur = std::min(1.f, u.chaleur + 0.03f);   // canon chaud
  lacet += rng.gauss() * disp; tangage += rng.gauss() * disp;
  if (a.unique) u.reserve = 0; if (a.souffle > 0) jetArriere(u, a, lacet);
  const auto partir = [&](const Projectile& p) { for (auto& q : projectiles) if (!q.actif) { q = p; return; } if (projectiles.size() < 1024) projectiles.push_back(p); };
  Projectile p{}; p.x = u.x + dsin(u.lacet) * 0.3; p.y = u.y + hauteurCanon(u); p.z = u.z + dcos(u.lacet) * 0.3;
  double c = dcos(tangage); p.vx = a.v0 * dsin(lacet) * c; p.vy = a.v0 * dsin(tangage); p.vz = a.v0 * dcos(lacet) * c;
  p.penetration = a.penetrationMm; p.degats = a.degats * (1 + 0.05f * u.amel.damage_lvl); p.vie = 4; p.tireur = u.id; p.faction = u.faction; p.arme = u.arme; p.actif = true; p.cible = accroche; if (accroche >= 0) p.vie = 14; if (ia) ia->tir(u); if (parc) parc->coupDeFeu(u.x, u.z, 120);
  partir(p);
  for (int k = 1; k < a.plombs; ++k) { const double l2 = lacet + rng.gauss() * a.dispersionMoa * MOA, t2 = tangage + rng.gauss() * a.dispersionMoa * MOA; const double c2 = dcos(t2); p.vx = a.v0 * dsin(l2) * c2; p.vy = a.v0 * dsin(t2); p.vz = a.v0 * dcos(l2) * c2; partir(p); }   // chevrotine
}
// Lance-roquettes : le jet part derrière le tireur en cône de 30° ; dans une pièce fermée, il revient sur lui. DÉCLARÉ : 60 points à la tuyère, rien au bout.
bool Monde::amiDerriere(const Unite& u, float souffle, double lacet) const {
  for (const Unite& o : unites) { if (o.id == u.id || o.faction != u.faction || !vivant(o)) continue; const double dx = o.x - u.x, dz = o.z - u.z, d = dhypot(dx, dz); if (d < souffle && std::fabs(o.y - u.y) < 2 && -(dsin(lacet) * dx + dcos(lacet) * dz) > d * 0.8) return true; } return false;
}
// Le coup, gardé avec son point de contact. Le corps est déjà en train de tomber : il ne reçoit plus rien.
void Monde::coupRecu(Unite& u, int nature, int partie, double x, double y, double z, double dx, double dy, double dz, double force) const {
  if (!vivant(u)) return; const double l = std::sqrt(dx * dx + dy * dy + dz * dz); if (l < 1e-6) return; auto& c = u.coup; c.nature = uint8_t(nature); c.partie = uint8_t(partie); c.dx = float(dx / l); c.dy = float(dy / l); c.dz = float(dz / l);
  c.x = float(std::clamp(x - u.x, -0.6, 0.6)); c.y = float(std::clamp(y - u.y, 0.0, 1.9)); c.z = float(std::clamp(z - u.z, -0.6, 0.6)); if (nature >= 3) { c.x = -0.2f * c.dx; c.y = nature == 4 ? c.y : 1.1f; c.z = -0.2f * c.dz; } c.force = float(force); c.tick = int64_t(ticks);
}
// Qui tombe comme un corps mou : un mort près du joueur, à pied, à qui l'étranglement n'a pas déjà donné sa chute. Décidé ici pour que l'affichage et le cœur parlent du même corps.
void Monde::jugerMorts() {
  const Unite& J = unites[size_t(joueur)]; for (auto* T : {&unites, &civils}) for (Unite& u : *T) { if (vivant(u)) { if (u.coup.juge) u.coup = {}; continue; } if (u.coup.juge) continue; auto& c = u.coup; if (int64_t(ticks) - c.tick > 3) { c = {}; c.nature = 5; } c.juge = true; c.mou = !u.macro && u.vehicule < 0 && u.saut.t <= 0 && !u.cac.geste && std::fabs(u.x - J.x) < 70 && std::fabs(u.z - J.z) < 70; }
}
void Monde::jetArriere(Unite& u, const Arme& a, float lacet) {
  const float ax = float(-dsin(lacet)), az = float(-dcos(lacet)); float r = a.souffle; int b; const bool mur = physique && physique->raycast(float(u.x), float(u.y + 1.4), float(u.z), ax, 0, az, a.souffle, r, b);
  const auto frapper = [&](Unite& o, float k) { const float avant = o.pv; coupRecu(o, 3, 2, u.x, u.y + 1.3, u.z, o.x - u.x, 0.1, o.z - u.z, 30 + 80 * k); o.pv -= 60 * k; o.suppression = std::min(1.f, o.suppression + 0.5f + 0.5f * k); if (o.pv <= 0 && vivant(o)) { o.etat = EtatUnite::Mort; emettre("{\"type\":\"mort\",\"unite\":" + std::to_string(o.id) + ",\"par\":" + std::to_string(u.id) + "}"); } if (ia) { ia->souffle(o); ia->blesse(o, avant, u.id); } };
  for (Unite& o : unites) { if (o.id == u.id || !vivant(o) || std::fabs(o.y - u.y) > 2) continue; const double dx = o.x - u.x, dz = o.z - u.z, d = dhypot(dx, dz); if (d < 0.1 || d > a.souffle || (mur && d > r) || ax * dx + az * dz < d * 0.866) continue; frapper(o, float(1 - d / a.souffle)); }
  if (mur && r < 3) { frapper(u, 0.5f * (1 - r / 3)); if (u.humain) emettre("{\"type\":\"jet_arriere\",\"distance\":" + std::to_string(r) + "}"); }   // mur trop proche derrière lui
}

// --------------------------------------------------------------------------------------------- grenades
int Monde::armeGrenade(const Unite& u) const { if (size_t(u.faction) >= D.factions.size() || D.factions[size_t(u.faction)].grenade.empty()) return -1; return D.arme(D.factions[size_t(u.faction)].grenade); }
bool Monde::armerGrenade(Unite& u, double x, double z) {
  if (mainsPrises(u) || u.lancer != 0 || u.recharge > 0) return false; u.engin = -1; if (u.humain && sac.engin) { u.engin = D.arme(sac.engin == 1 ? "molotov" : "fumigene"); if (!wr::inv::count(sac.l, sac.engin == 1 ? wr::inv::ItemKind::Molotov : wr::inv::ItemKind::SmokeGrenade)) return refuserSac("vous n'en avez plus"); } else if (u.grenades <= 0 || armeGrenade(u) < 0) return false; u.lancer = D.reglages.grenadeGeste; u.lancerX = x; u.lancerZ = z; return true;
}
void Monde::lancerGrenade(Unite& u) {   // cloche à 45°, à la vitesse qu'il faut pour tomber sur le point, bornée par ce que le bras peut donner
  const int arme = u.engin >= 0 ? u.engin : armeGrenade(u); if (arme < 0 || (u.engin < 0 && u.grenades <= 0)) return; const Arme& a = D.armes[size_t(arme)]; if (u.engin < 0) --u.grenades; else if (!wr::inv::take(sac.l, a.feu > 0 ? wr::inv::ItemKind::Molotov : wr::inv::ItemKind::SmokeGrenade)) return;
  const double dx = u.lancerX - u.x, dz = u.lancerZ - u.z, d = std::max(1.0, dhypot(dx, dz)), haut = u.y + (u.couvert ? 1.2 : 1.8), dy = sol(u.lancerX, u.lancerZ, u.y) - haut, g = D.reglages.gravite, eL = rng.gauss() * 0.03, eV = 1 + rng.gauss() * 0.04;
  const double v = std::min(double(a.v0), std::sqrt(g * d * d / std::max(1.0, d - dy)) * eV) * 0.70710678118655, c = datan2(dx, dz) + eL;
  Projectile p{}; p.x = u.x + dsin(c) * 0.4; p.y = haut; p.z = u.z + dcos(c) * 0.4; p.vx = v * dsin(c); p.vy = v; p.vz = v * dcos(c); p.vie = a.delai > 0 ? a.delai : 6; p.tireur = u.id; p.faction = u.faction; p.arme = arme; p.actif = true;
  emettre("{\"type\":\"grenade\",\"unite\":" + std::to_string(u.id) + "}");
  for (auto& q : projectiles) if (!q.actif) { q = p; return; }
  if (projectiles.size() < 1024) projectiles.push_back(p);
}
void Monde::tickGrenade(Projectile& p, double h) {   // rebonds amortis, puis arrêt ; éclate au bout du délai, où qu'elle soit
  const Arme& a = D.armes[size_t(p.arme) % D.armes.size()]; p.vie -= float(h); if (p.vie <= 0) { p.actif = false; if (a.fumee > 0) poserNappe(p.x, p.y, p.z, a, p.faction, p.tireur); else explosion(p.x, p.y, p.z, a, p.faction, p.tireur); return; }
  double v = std::sqrt(p.vx * p.vx + p.vy * p.vy + p.vz * p.vz); if (p.signale == 2) return;                                          // à l'arrêt
  p.vx -= p.vx * a.traineeK * v * h; p.vz -= p.vz * a.traineeK * v * h; p.vy -= (D.reglages.gravite + p.vy * a.traineeK * v) * h; const double dx = p.vx * h, dy = p.vy * h, dz = p.vz * h, L = std::sqrt(dx * dx + dy * dy + dz * dz); if (L < 1e-9) return;
  Touche T; if (!lancer(p.x, p.y, p.z, dx, dy, dz, L, p.tireur, T)) { p.x += dx; p.y += dy; p.z += dz; return; }
  double nx = 0, ny = 1, nz = 0;
  if (T.structure >= 0) { const Boite& b = boites[size_t(T.boite)]; const double s = dsin(b.lacet), c = dcos(b.lacet), rx = T.x - b.cx, rz = T.z - b.cz, lx = rx * c - rz * s, lz = rx * s + rz * c, ex = std::fabs(lx) - b.hx, ez = std::fabs(lz) - b.hz, ey = T.y - b.cy - b.hy;
    if (ey < std::max(ex, ez)) { ny = 0; const double qx = ex > ez ? (lx > 0 ? 1 : -1) : 0, qz = ex > ez ? 0 : (lz > 0 ? 1 : -1); nx = qx * c + qz * s; nz = -qx * s + qz * c; } }
  else if (T.terrain) { nx = hauteur(T.x - 0.5, T.z) - hauteur(T.x + 0.5, T.z); nz = hauteur(T.x, T.z - 0.5) - hauteur(T.x, T.z + 0.5); const double l = std::sqrt(nx * nx + 1 + nz * nz); nx /= l; ny = 1 / l; nz /= l; }
  else { ny = 0; nx = -dx / L; nz = -dz / L; const double l = dhypot(nx, nz); if (l > 1e-6) { nx /= l; nz /= l; } }                    // un homme : elle retombe à ses pieds
  const double vn = p.vx * nx + p.vy * ny + p.vz * nz; if (vn < 0) { const double tx = p.vx - vn * nx, ty = p.vy - vn * ny, tz = p.vz - vn * nz; p.vx = tx * 0.55 - vn * nx * 0.3; p.vy = ty * 0.55 - vn * ny * 0.3; p.vz = tz * 0.55 - vn * nz * 0.3; }
  p.x = T.x + nx * 0.05; p.y = T.y + ny * 0.05; p.z = T.z + nz * 0.05; v = std::sqrt(p.vx * p.vx + p.vy * p.vy + p.vz * p.vz); const bool sol = ny > 0.5, arret = sol && v < 0.8;
  if (sol && (p.signale == 0 || arret)) { p.signale = arret ? 2 : 1; if (ia) ia->grenade(p.x, p.z, a.rayonExplosion, p.vie); }
}

void Monde::tickProjectiles(double dt) {
  const double g = D.reglages.gravite;
  for (double t = 0; t < dt - 1e-9; t += SOUS_PAS_BALISTIQUE) {
    double h = std::min(SOUS_PAS_BALISTIQUE, dt - t);
    for (auto& p : projectiles) {
      if (!p.actif) continue; const Arme& a = D.armes[size_t(p.arme) % D.armes.size()];
      if (a.delai > 0) { tickGrenade(p, h); continue; } p.age += float(h);
      if (a.guidage == 2 && p.vehicule >= 0 && size_t(p.vehicule) < parc->V.size()) {   // radioguidé : le tireur garde le réticule sur la cible, le missile rejoint la ligne de visée
        const Vehicule& c = parc->V[size_t(p.vehicule)]; const V3 L = c.visePoint - c.p, q = V3{p.x, p.y, p.z} - c.p; const double l = std::sqrt(pt(L, L)), v0 = std::sqrt(p.vx * p.vx + p.vy * p.vy + p.vz * p.vz); if (l > 1 && v0 > 20 && !c.epave) { const V3 u = L * (1 / l); const double s = pt(q, u); V3 e = c.p + u * std::min(l, s + std::max(40.0, v0 * 0.5)) - V3{p.x, p.y, p.z}; const double le = std::sqrt(pt(e, e)); const V3 d{p.vx / v0, p.vy / v0, p.vz / v0}; if (le > 1 && pt(e, d) > 0) { V3 n = e * (1 / le) - d; const double ln = std::sqrt(pt(n, n)), q2 = std::min(ln, a.virageG * g / v0 * h * 4); if (ln > 1e-9) n = d + n * (q2 / ln); const double lf = std::sqrt(pt(n, n)); p.vx = n.x / lf * v0; p.vy = n.y / lf * v0 + g * h; p.vz = n.z / lf * v0; } } }
      if (p.cible >= 0 && size_t(p.cible) < parc->V.size()) {   // missile : il tourne vers le point futur, 0,2 rad/s au plus (environ 9 g), et vole à vitesse constante
        const Vehicule& c = parc->V[size_t(p.cible)]; const double v0 = std::sqrt(p.vx * p.vx + p.vy * p.vy + p.vz * p.vz); V3 e = c.p - V3{p.x, p.y, p.z}; const double l = std::sqrt(pt(e, e)); if (l < 3.5 || (l < 12 && pt(e, {p.vx, p.vy, p.vz}) < 0)) { explosion(p.x, p.y, p.z, a, p.faction, p.tireur); if (l < 6) { Touche T; T.x = c.p.x; T.y = c.p.y; T.z = c.p.z; T.vehicule = p.cible; parc->impact(p.cible, p, T); } p.actif = false; continue; }
        e += c.v * (l / v0); const double le = std::sqrt(pt(e, e)), cosa = std::clamp((e.x * p.vx + e.y * p.vy + e.z * p.vz) / (le * v0), -1.0, 1.0); if (cosa > 0.3) { const V3 d{p.vx / v0, p.vy / v0, p.vz / v0}; V3 n = e * (1 / le) - d; const double ln = std::sqrt(pt(n, n)), q = std::min(ln, (a.virageG > 0 ? a.virageG * g / std::max(120.0, v0) : 0.2) * h); if (ln > 1e-9) n = d + n * (q / ln); const double lf = std::sqrt(pt(n, n)); p.vx = n.x / lf * v0; p.vy = n.y / lf * v0; p.vz = n.z / lf * v0; } else p.cible = -1; p.vy += a.pousseeS > 0 && p.age < a.pousseeS * 0.25 ? 0 : g * h; if (a.effet != Effet::Missile) { p.vx += p.vx * a.traineeK * v0 * h; p.vy += p.vy * a.traineeK * v0 * h; p.vz += p.vz * a.traineeK * v0 * h; } }
      avancerBalle(a, p.age - h, h, g, p.vx, p.vy, p.vz); double v = std::sqrt(p.vx * p.vx + p.vy * p.vy + p.vz * p.vz);
      double dx = p.vx * h, dy = p.vy * h, dz = p.vz * h, L = std::sqrt(dx * dx + dy * dy + dz * dz);
      p.vie -= float(h); if (p.vie <= 0 && a.explosif && a.dureeS > 0) explosion(p.x, p.y, p.z, a, p.faction, p.tireur); if (p.vie <= 0 || std::fabs(p.x) > taille || std::fabs(p.z) > taille) { p.actif = false; continue; }
      Touche T; int ignorer = p.tireur; sansVehicule = p.vehicule >= 0 ? p.vehicule : p.tireur >= 0 && size_t(p.tireur) < unites.size() ? unites[size_t(p.tireur)].vehicule : -1; struct Rendre { int& s; ~Rendre() { s = -1; } } rendre{sansVehicule};
      if (!lancer(p.x, p.y, p.z, dx, dy, dz, L, ignorer, T)) {
        if (ia) for (auto& u : unites) {   // au plus près de l'homme pendant ce sous-pas : une seule alerte par balle
          if (!vivant(u) || u.faction == p.faction || std::fabs(u.x - p.x) > L + 3 || std::fabs(u.z - p.z) > L + 3) continue; double rx = u.x - p.x, ry = u.y + 1 - p.y, rz = u.z - p.z, t1 = (rx * dx + ry * dy + rz * dz) / (L * L); if (t1 <= 0 || t1 > 1) continue;
          rx -= dx * t1; ry -= dy * t1; rz -= dz * t1; double e = std::sqrt(rx * rx + ry * ry + rz * rz); if (e < 3) ia->balle(u, e, p.tireur);
        } else for (auto& u : unites)   // passage proche : suppression (≤ 2 m)
          if (vivant(u) && u.faction != p.faction && std::fabs(u.x - p.x) < 2 && std::fabs(u.z - p.z) < 2 && std::fabs(u.y + 1 - p.y) < 2) u.suppression = std::min(1.f, u.suppression + 0.15f);
        p.x += dx; p.y += dy; p.z += dz; continue;
      }
      double ratio = std::min(1.0, v / a.v0); sansVehicule = -1; if (a.bombe || a.pousseeS > 0) ratio = 1;
      if (a.armementS > 0 && p.age < a.armementS) { emettre("{\"type\":\"rate\",\"x\":" + std::to_string(T.x - origineX) + ",\"y\":" + std::to_string(T.y) + ",\"z\":" + std::to_string(T.z - origineZ) + "}"); p.actif = false; continue; }   // larguée trop bas : la fusée n'a pas eu le temps de s'armer
      if (a.effet == Effet::Fumigene) { poserNappe(T.x, T.y, T.z, a, p.faction, p.tireur); p.actif = false; continue; }
      if (a.effet == Effet::APHE && T.vehicule < 0) { Arme b = a; b.explosif = true; explosion(T.x, T.y, T.z, b, p.faction, p.tireur); p.actif = false; continue; }
      if (a.feu > 0) { if (T.vehicule >= 0) { Vehicule& c = parc->V[size_t(T.vehicule)]; c.caisse -= 0.1f; if (!parc->blinde(c)) parc->enflammer(c); } poserNappe(T.x, T.y, T.z, a, p.faction, p.tireur); p.actif = false; continue; }
      if (T.vehicule >= 0) { parc->impact(T.vehicule, p, T); if (a.explosif) explosion(T.x - dx / L * 0.2, T.y - dy / L * 0.2, T.z - dz / L * 0.2, a, p.faction, p.tireur); p.actif = false; continue; }
      if (a.explosif) { explosion(T.x, T.y, T.z, a, p.faction, p.tireur); p.actif = false; continue; }
      if (T.unite >= 0) {
        Unite& u = unites[T.unite]; float mult[5] = {1, 3.f, 1.f, 0.55f, 0.6f}; float dmg = p.degats * float(ratio * ratio) * mult[T.partie];
        const float avant = u.pv; u.pv -= dmg; u.suppression = 1; coupRecu(u, 1, T.partie, T.x, T.y, T.z, dx, dy, dz, elanBalle(a, p));
        if (T.partie == 3) u.bras = std::min(1.f, u.bras + 0.35f); if (T.partie == 4) u.jambe = std::min(1.f, u.jambe + 0.4f);
        emettre("{\"type\":\"touche\",\"unite\":" + std::to_string(T.unite) + ",\"partie\":" + std::to_string(T.partie) + ",\"par\":" + std::to_string(p.tireur) + "}");
        if (u.pv <= 0 && vivant(u)) {
          u.etat = EtatUnite::Mort; u.vx = u.vz = 0; emettre("{\"type\":\"mort\",\"unite\":" + std::to_string(T.unite) + ",\"par\":" + std::to_string(p.tireur) + "}");
          if (u.humain) ralentir("joueur abattu");
        }
        else faucher(u, T.partie, dx, dy, dz, elanBalle(a, p));
        if (ia) ia->blesse(u, avant, p.tireur);
        if (p.tireur == joueur && statut != Statut::Commandant) suspicion = 1;   // tirer sur quelqu'un démasque l'agent
        p.actif = false; continue;
      }
      if (T.civil >= 0) { { const double h = T.y - civils[size_t(T.civil)].y; coupRecu(civils[size_t(T.civil)], 1, h > 1.5 ? 1 : h > 0.95 ? 2 : 4, T.x, T.y, T.z, dx, dy, dz, elanBalle(a, p)); } blesserCivil(T.civil, p.degats * float(ratio), p.tireur, p.faction); if (p.tireur == joueur && statut != Statut::Commandant) suspicion = 1; p.actif = false; continue; }
      if (T.convoi >= 0) { Convoi& c = convois[T.convoi]; c.pv -= p.degats * 0.2f; if (c.pv <= 0 && c.etat != 2) { c.etat = 2; if (parc) { parc->convoiPerdu(c); if (D.armes[size_t(p.arme) % D.armes.size()].explosif) parc->epaveConvoi(c); else parc->saisirConvoi(c); } if (divisions) divisions->convoiPerdu(c); emettre("{\"type\":\"convoi_detruit\",\"faction\":" + std::to_string(c.faction) + ",\"par\":" + std::to_string(p.faction) + "}"); ralentir("convoi détruit"); } p.actif = false; continue; }
      if (T.boite >= 0 && porteDeBoite(T.boite) >= 0) {   // battant de bois tendre de 40 mm, compté comme 3 mm d'acier (DÉCLARÉ) : il arrête les éclats, à peine l'arme de poing
        const double perte = 3; const float perf = p.penetration * float(ratio); emettre("{\"type\":\"impact\",\"x\":" + std::to_string(T.x - origineX) + ",\"y\":" + std::to_string(T.y) + ",\"z\":" + std::to_string(T.z - origineZ) + ",\"m\":3}");
        if (perf <= perte) { p.actif = false; continue; } const double k = std::max(0.5, 1 - 0.5 * perte / perf); p.penetration -= float(perte); p.vx *= k; p.vy *= k; p.vz *= k; p.degats *= float(k); p.x = T.x + dx / L * 0.06; p.y = T.y + dy / L * 0.06; p.z = T.z + dz / L * 0.06; continue;
      }
      if (T.structure >= 0) {   // pénétration : épaisseur × résistance du matériau contre le pouvoir perforant restant
        Structure& s = structures[T.structure]; const Materiau& m = D.materiaux[size_t(s.c.materiau) % D.materiaux.size()];
        float perf = p.penetration * float(ratio); degatsStructure(T.structure, p.degats * 0.02f, p.faction, T.x, T.z);
        if (s.etat == 1 && perf > m.epaisseurMm * m.resistance * 0.5f) {   // mur déjà percé : traversée partielle
          p.penetration -= m.epaisseurMm * m.resistance * 0.5f; p.vx *= 0.5; p.vy *= 0.5; p.vz *= 0.5; p.degats *= 0.6f;
          p.x = T.x + dx / L * 0.6; p.y = T.y + dy / L * 0.6; p.z = T.z + dz / L * 0.6; continue;
        }
        if (perf > m.epaisseurMm * m.resistance) { p.penetration -= m.epaisseurMm * m.resistance; p.vx *= 0.6; p.vy *= 0.6; p.vz *= 0.6; p.x = T.x + dx / L * 0.6; p.y = T.y + dy / L * 0.6; p.z = T.z + dz / L * 0.6; continue; }
        emettre("{\"type\":\"impact\",\"x\":" + std::to_string(T.x - origineX) + ",\"y\":" + std::to_string(T.y) + ",\"z\":" + std::to_string(T.z - origineZ) + ",\"m\":" + std::to_string(s.c.materiau) + "}");
        p.actif = false; continue;
      }
      p.actif = false;   // terrain
    }
  }
}

// --------------------------------------------------------------------------------------------- déplacement
// Dans un escalier, le garde-corps et le mur le tiennent : il ne peut sortir que par les deux bouts.
static bool dansEscalier(const Monde& m, const Unite& u, double& nx, double& nz) {
  for (const Interieur& r : m.interieurs) { if (r.niveaux < 2) continue; const Structure& s = m.structures[size_t(r.structure)]; const double q = (s.c.l + s.c.p) * 0.5 + 1; if (s.etat == 2 || std::fabs(u.x - s.c.x) > q || std::fabs(u.z - s.c.z) > q) continue; const bool avant = Monde::volee(r, s, u.x, u.z, u.y) >= 0; if (!avant && Monde::volee(r, s, nx, nz, u.y) < 0) continue;
    const Escalier& e = r.esc; double lx, lz; Monde::versLocal(s, nx, nz, lx, lz); const double t = (lx - e.x) * e.ux + (lz - e.z) * e.uz, l = (lx - e.x) * e.wx + (lz - e.z) * e.wz, c = std::clamp(l, 0.4, 0.8); lx = e.x + e.ux * t + e.wx * c; lz = e.z + e.uz * t + e.wz * c; Monde::versMonde(s, lx, lz, nx, nz); return true; }
  return false;
}
static void caler(Monde& m, Unite& u, double nx, double nz, bool marches, bool surPont, double sol, float cibleVx, float cibleVz);
// Ce qu'un corps peut prendre comme élan, m/s² : MESURÉ dans les clips de départ (au pas 2,4 ; en course 3,2 ; à toutes jambes 5,4 ; un civil affolé 3,7 ; en se relevant 2,8 ; s'il doit d'abord se retourner, 1,4 à 2,3 en moyenne). Il pousse moins fort vers là où il ne regarde pas. Freiner ou changer d'appui reste à la valeur de reglages.json.
static float elanDe(const Monde& m, const Unite& u, float tx, float tz) {
  const float cible = std::hypot(tx, tz), v = std::hypot(u.vx, u.vz); if (u.humain || u.macro || cible < 0.05f || v >= cible || u.vx * tx + u.vz * tz < 0) return m.D.reglages.accel;
  const float brut = cible < 1.6f ? 2.4f : cible < 3.2f ? 2.4f + (cible - 1.6f) * 0.75f : std::min(5.4f, 3.6f + (cible - 3.2f) * 1.6f), face = float(dsin(u.lacet) * tx + dcos(u.lacet) * tz) / cible; return std::min(u.elan > 0 ? 2.8f : u.faction < 0 ? 3.7f : 9.f, brut) * (0.4f + 0.6f * std::clamp(face, 0.f, 1.f));
}
void deplacer(Monde& m, Unite& u, float cibleVx, float cibleVz, double dt) {
  if (m.refermePorte(u)) { if (!u.main.fait) return; u.main.fait = false; }   // il referme une porte : c'est ce geste qui le déplace
  if (wr::getup::prone_moving(u.couche, u.pose)) { cibleVx = cibleVz = 0; if (u.pose > 0) u.vx = u.vz = 0; }   // il se couche ou se relève : pas un pas
  if (u.saut.t > 0 || u.cac.geste) return;                                              // en plein franchissement : c'est lui qui avance le corps
  { double x = u.x, z = u.z; if (const float v = std::hypot(cibleVx, cibleVz); v > 0.8f && dansEscalier(m, u, x, z)) { const float k = (v > m.D.reglages.course * 1.1f ? 2.0f : v > m.D.reglages.marche * 1.2f ? 1.6f : 0.8f) / v; if (k < 1) { cibleVx *= k; cibleVz *= k; } } }   // une marche à la fois au pas, deux en courant : 0,8, 1,6 et, à toutes jambes, 2,0 m/s à l'horizontale (DÉCLARÉ)
  if (const float v = std::hypot(cibleVx, cibleVz); v > wr::fallen::OVER_MPS && !u.macro && m.surGisant(u)) { const float k = wr::fallen::OVER_MPS / v; cibleVx *= k; cibleVz *= k; }   // un corps sous ses pas : il raccourcit la foulée et passe par-dessus
  m.devantPorte(u, cibleVx, cibleVz);
  float ax = cibleVx - u.vx, az = cibleVz - u.vz, a = std::sqrt(ax * ax + az * az), maxA = elanDe(m, u, cibleVx, cibleVz) * float(dt); u.elan = std::max(0.f, u.elan - float(dt));
  if (a > maxA) { ax *= maxA / a; az *= maxA / a; }
  u.vx += ax; u.vz += az; double nx = u.x + u.vx * dt, nz = u.z + u.vz * dt;
  const bool marches = dansEscalier(m, u, nx, nz); double sol = m.sol(nx, nz, u.y); bool surPont = false;
  for (auto& s : m.structures) {   // tablier de pont intact : marchable
    if (s.c.role != Role::Pont || s.etat == 2) continue;
    double c = dcos(s.c.lacet), sn = dsin(s.c.lacet), lx = (nx - s.c.x) * c - (nz - s.c.z) * sn, lz = (nx - s.c.x) * sn + (nz - s.c.z) * c;
    if (std::fabs(lx) < s.c.l * 0.5 && std::fabs(lz) < s.c.p * 0.5) { surPont = true; sol = std::max(sol, s.y + s.c.h); }
  }
  if (!surPont && (sol - u.y) / std::max(1e-3, dhypot(nx - u.x, nz - u.z)) > 1.0) { u.vx *= 0.2f; u.vz *= 0.2f; return; }   // trop raide
  int ci = m.celluleIndex(nx, nz);
  if (!surPont && ci >= 0 && m.cellules[ci].biome == Biome::Eau) { u.vx *= 0.2f; u.vz *= 0.2f; return; }   // eau profonde
  caler(m, u, nx, nz, marches, surPont, sol, cibleVx, cibleVz);
}
// Sa place, une fois repoussé des murs, des battants, des engins : ce qui déplace un homme passe par là
static void caler(Monde& m, Unite& u, double nx, double nz, bool marches, bool surPont, double sol, float cibleVx, float cibleVz) {
  if (!marches) for (auto& r : m.interieurs) {   // étages praticables : murs, appuis de fenêtre et garde-corps, au niveau de ses pieds
    const Structure& s = m.structures[size_t(r.structure)]; const double q = (s.c.l + s.c.p) * 0.5 + 1; if (s.etat == 2 || std::fabs(nx - s.c.x) > q || std::fabs(nz - s.c.z) > q) continue;
    const float haut = r.niveaux > 1 ? std::max(0.f, float(u.y - s.y)) : 0.f; double lx, lz; Monde::versLocal(s, nx, nz, lx, lz); if (std::fabs(lx) > s.c.l * 0.5 + 1 || std::fabs(lz) > s.c.p * 0.5 + 1) continue; bool bouge = false;
    for (int tour = 0; tour < 2; ++tour) for (const Pan& p : r.murs) { if (p.sol || p.y0 > 1.8f + haut || p.y1 < 0.3f + haut) continue; const double hx = p.hx + RAYON_CORPS, hz = p.hz + RAYON_CORPS, ex = lx - p.x, ez = lz - p.z; if (std::fabs(ex) >= hx || std::fabs(ez) >= hz) continue;
      if (hx - std::fabs(ex) < hz - std::fabs(ez)) lx = p.x + (ex < 0 ? -hx : hx); else lz = p.z + (ez < 0 ? -hz : hz); bouge = true; }
    for (size_t k = 0; k < m.portes.size(); ++k) { Porte& P = m.portes[k]; if (P.interieur != s.interieur || std::fabs(P.x) > 0.6f || std::fabs(P.wx - nx) > 2 || std::fabs(P.wz - nz) > 2 || !m.memeEtage(P, u.y)) continue; if (cibleVx * cibleVx + cibleVz * cibleVz > 0.04f) m.heurterPorte(u, int(k), cibleVx, cibleVz);   // battants fermés ou presque : ils arrêtent
      const Passage& p = r.portes[size_t(P.passage)]; const double ex = lx - p.x, ez = lz - p.z, e = ex * p.dx + ez * p.dz, l = -ex * p.dz + ez * p.dx, h = RAYON_CORPS + 0.02; if (std::fabs(e) >= h || std::fabs(l) >= p.largeur * 0.5) continue; double cx, cz; Monde::versLocal(s, u.x, u.z, cx, cz); const double c = ((cx - p.x) * p.dx + (cz - p.z) * p.dz) < 0 ? -h : h; lx += p.dx * (c - e); lz += p.dz * (c - e); bouge = true; }
    if (bouge) Monde::versMonde(s, lx, lz, nx, nz);
  }
  for (auto& s : m.structures) {   // repousse hors des bâtiments (cercle contre boîte orientée)
    if (s.c.role == Role::Pont || (s.etat == 2 && s.c.h * 0.3 < 1.2) || (s.etat != 2 && s.interieur >= 0)) continue;
    double r = dhypot(s.c.l, s.c.p) * 0.5 + 1; if (std::fabs(nx - s.c.x) > r || std::fabs(nz - s.c.z) > r) continue;
    double c = dcos(s.c.lacet), sn = dsin(s.c.lacet), lx = (nx - s.c.x) * c - (nz - s.c.z) * sn, lz = (nx - s.c.x) * sn + (nz - s.c.z) * c;
    double hx = s.c.l * 0.5 + RAYON_CORPS, hz = s.c.p * 0.5 + RAYON_CORPS;
    if (std::fabs(lx) < hx && std::fabs(lz) < hz) {
      if (hx - std::fabs(lx) < hz - std::fabs(lz)) lx = lx < 0 ? -hx : hx; else lz = lz < 0 ? -hz : hz;
      nx = s.c.x + lx * c + lz * sn; nz = s.c.z - lx * sn + lz * c;
    }
  }
  if (m.parc) m.parc->repousser(nx, nz, u.y, RAYON_CORPS); if (m.conteneurs) m.conteneurs->repousser(nx, nz, u.y, RAYON_CORPS);
  double lim = m.taille * 0.5 - 2; u.x = std::clamp(nx, -lim, lim); u.z = std::clamp(nz, -lim, lim); u.y = surPont ? sol : m.sol(u.x, u.z, u.y);
}

// Se coucher, se relever : le corps bascule autour de ses appuis, donc sa place avance pendant qu'il descend et revient quand il se lève ; ni pas ni demi-tour pendant ce temps.
void Monde::tickPose(Unite& u, double dt) {
  namespace g = wr::getup; if (u.couche && u.pose <= 0 && dhypot(u.vx, u.vz) > double(g::PRONE_START_MPS)) return; const float avant = u.pose; u.pose = u.couche ? std::min(1.f, u.pose + float(dt) / g::PRONE_DOWN_S) : std::max(0.f, u.pose - float(dt) / g::PRONE_UP_S);
  if (avant == u.pose) return; if (avant <= 0 || avant >= 1) u.poseCap = u.lacet; if (u.vehicule >= 0) return; const double d = double(g::prone_travel(u.pose) - g::prone_travel(avant)); if (std::fabs(d) < 1e-6) return;
  const double nx = u.x + dsin(u.poseCap) * d, nz = u.z + dcos(u.poseCap) * d, y = sol(nx, nz, u.y); if (std::fabs(y - u.y) > 0.25) return; const int c = celluleIndex(nx, nz); if (c >= 0 && cellules[size_t(c)].biome == Biome::Eau) return; caler(*this, u, nx, nz, false, false, y, 0, 0);
}

static const Structure* obstacle(const Monde& m, double x, double z) {
  for (auto& s : m.structures) {
    if (s.c.role == Role::Pont || (s.etat == 2 && s.c.h * 0.3 < 1.2)) continue;
    double r = dhypot(s.c.l, s.c.p) * 0.5 + 1; if (std::fabs(x - s.c.x) > r || std::fabs(z - s.c.z) > r) continue;
    double c = dcos(s.c.lacet), sn = dsin(s.c.lacet), lx = (x - s.c.x) * c - (z - s.c.z) * sn, lz = (x - s.c.x) * sn + (z - s.c.z) * c;
    if (std::fabs(lx) < s.c.l * 0.5 + RAYON_CORPS + 0.3 && std::fabs(lz) < s.c.p * 0.5 + RAYON_CORPS + 0.3) return &s;
  }
  return nullptr;
}

static void allerVers(Monde& m, Unite& u, double tx, double tz, float vitesse, double dt) {
  double dx = tx - u.x, dz = tz - u.z, d = dhypot(dx, dz);
  if (d < 1.0) { deplacer(m, u, 0, 0, dt); return; }
  dx /= d; dz /= d;
  // évitement : si un bâtiment barre le chemin à 2,5 m, on contourne par le côté opposé à son centre
  if (const Structure* s = obstacle(m, u.x + dx * 2.5, u.z + dz * 2.5); s && d > 2.5) {
    double cote = (s->c.x - u.x) * dz - (s->c.z - u.z) * dx; double sgn = cote > 0 ? -1 : 1;
    for (int k = 1; k <= 4; ++k) {
      double a = sgn * k * 0.45, ca = dcos(a), sa = dsin(a), nx = dx * ca - dz * sa, nz = dx * sa + dz * ca;
      if (!obstacle(m, u.x + nx * 2.5, u.z + nz * 2.5)) { dx = nx; dz = nz; break; }
    }
  }
  float v = vitesse * (1 - 0.6f * u.jambe) * float(std::min(1.0, d / 3.0));
  deplacer(m, u, float(dx) * v, float(dz) * v, dt); dx *= d; dz *= d;
  u.lacet = float(u.lacet + ang(datan2(dx, dz) - u.lacet) * std::min(1.0, dt * 6));
}

// --------------------------------------------------------------------------------------------- franchissement
// Seul obstacle bas du jeu : l'appui des fenêtres ouvertes (1 m, ouverture de 1 à 2 m). Le corps suit une ligne droite, deux vitesses de part et d'autre de l'appui (clips MESURÉS).
static const wr::anim::VaultTiming& rythme(const Unite& u) { return u.saut.course ? wr::anim::VAULT_RUN : wr::anim::VAULT_STAND; }
static wr::anim::ActiveClipState enCours(const Unite& u) {
  using wr::anim::AnimPriority; if (!vivant(u)) return {0, AnimPriority::Terminal, 0, 1}; if (u.saut.t > 0) return {1, AnimPriority::Contextual, u.saut.t, rythme(u).cancel_from}; if (u.lancer > 0) return {2, AnimPriority::Contextual, 0, 1};   // bras armé : la grenade part d'abord
  return {0, u.recharge > 0 ? AnimPriority::UpperLayer : AnimPriority::Locomotion, 0, 1};
}
bool Monde::mainsPrises(const Unite& u) const { wr::anim::AnimRequest r; r.priority = wr::anim::AnimPriority::UpperLayer; return u.cac.geste || u.charge >= 0 || (u.humain && conteneurs && conteneurs->porte >= 0) || (u.saut.t > 0 && !wr::anim::can_preempt(enCours(u), r)); }
// Muret : tout ce qui arrête une balle à mi-corps et laisse voir par-dessus : appui de fenêtre, ruine basse, caisse. Hauteurs DÉCLARÉES d'après la pose du clip (la tête à 0,85 m).
bool Monde::muretPres(double x, double z, double y, float portee, double& nx, double& nz) const {
  if (!physique) return false; float best = portee, d; int b; double cap = 0; bool vu = false; const auto touche = [&](double a, double h, float l) { return physique->raycast(float(x), float(y + h), float(z), float(dsin(a)), 0, float(dcos(a)), l, d, b); };
  for (int k = 0; k < 16; ++k) { const double a = k * 0.39269908169872; if (touche(a, 0.85, best) && d < best) { best = d; cap = a; vu = true; } } if (!vu) return false;
  const double c0 = cap; for (int k = -4; k <= 4; ++k) if (touche(c0 + k * 0.05, 0.85, best) && d < best) { best = d; cap = c0 + k * 0.05; }   // la face, pas son coin
  if (!touche(cap, 0.45, best + 0.15f) || touche(cap, 1.45, best + 0.6f)) return false; const double lx = dcos(cap), lz = -dsin(cap);
  for (int s : {-1, 1}) if (!physique->raycast(float(x + lx * 0.35 * s), float(y + 0.85), float(z + lz * 0.35 * s), float(dsin(cap)), 0, float(dcos(cap)), best + 0.2f, d, b)) return false;   // assez large pour ses épaules
  nx = -dsin(cap); nz = -dcos(cap); return true;
}
bool Monde::abriter(Unite& u, double dt) {
  double nx, nz; if (!muretPres(u.x, u.z, u.y, 1.0f, nx, nz)) { u.muret = 0; return false; } const float mur = float(datan2(nx, nz)); float d; int b;
  if (!u.muret) u.muret = std::fabs(ang(mur - 1.5707963 - u.lacet)) <= std::fabs(ang(mur + 1.5707963 - u.lacet)) ? 1 : 2; u.mur = mur; u.couvert = true; u.adosse = false;   // il se tourne du côté le plus proche, puis s'y tient
  const double e = physique->raycast(float(u.x), float(u.y + 0.85), float(u.z), float(-nx), 0, float(-nz), 1.2f, d, b) ? d - 0.4 : 0, v = std::clamp(e / std::max(1e-4, dt) * 0.4, -0.9, 0.9); deplacer(*this, u, std::fabs(e) > 0.02 ? float(-nx * v) : 0.f, std::fabs(e) > 0.02 ? float(-nz * v) : 0.f, dt); return true;
}
bool Monde::franchir(Unite& u, double dx, double dz) {
  using namespace wr::anim; AnimRequest demande; demande.state = Stance::Vault; demande.source = ClipSource::WD2; demande.priority = AnimPriority::Contextual;
  if (u.jambe > 0.5f || u.couche || u.pose > 0.1f || u.saut.t > 0 || u.cac.geste || !can_preempt(enCours(u), demande)) return false; const double L = dhypot(dx, dz); if (L < 1e-6) return false; dx /= L; dz /= L;
  for (const Interieur& r : interieurs) { const Structure& s = structures[size_t(r.structure)]; const double q = (s.c.l + s.c.p) * 0.5 + 2; if (s.etat == 2 || std::fabs(u.x - s.c.x) > q || std::fabs(u.z - s.c.z) > q) continue;
    double lx, lz, ox, oz; versLocal(s, u.x, u.z, lx, lz); versLocal(s, s.c.x + dx, s.c.z + dz, ox, oz);
    for (const Passage& f : r.fenetres) { if (f.y > 0 || u.y > s.y + 1.5) continue; /* à l'étage, on ne saute pas */ const double d = (lx - f.x) * f.dx + (lz - f.z) * f.dz, c = std::fabs((lx - f.x) * f.dz - (lz - f.z) * f.dx), sens = d > 0 ? -1 : 1, a = std::fabs(d);   // d : à l'intérieur si positif
      if (a < 0.5 || a > VAULT_BEFORE_M + 0.15 || c > 0.35 || (ox * f.dx + oz * f.dz) * sens < 0.8) continue; Unite::Saut j; versMonde(s, f.x, f.z, j.x, j.z); versMonde(s, f.x + f.dx * sens * VAULT_AFTER_M, f.z + f.dz * sens * VAULT_AFTER_M, j.bx, j.bz);
      if (std::fabs(hauteur(j.bx, j.bz) - u.y) > 0.8) return false; for (const Unite& o : unites) if (o.id != u.id && vivant(o) && ((o.saut.t > 0 && dhypot(o.saut.x - j.x, o.saut.z - j.z) < 1.5) || dhypot(o.x - j.bx, o.z - j.bz) < 0.7)) return false;   // un à la fois, et personne à la réception
      j.ax = u.x; j.az = u.z; j.avant = float(a); j.course = std::sqrt(u.vx * u.vx + u.vz * u.vz) > 2; j.t = 1e-3f; u.saut = j; u.recharge = 0; u.couvert = u.adosse = false; u.muret = 0; ++sauts; return true; } }   // un rechargement commencé est perdu
  return false;
}
void Monde::avancerSaut(Unite& u, double dt) {
  Unite::Saut& j = u.saut; const wr::anim::VaultTiming& R = rythme(u); j.t += float(dt) / R.duration_s; const bool fini = j.t >= 1; const double t = std::min(1.f, j.t), k = t < R.over ? t / R.over : (t - R.over) / (1 - R.over); const double x0 = t < R.over ? j.ax : j.x, z0 = t < R.over ? j.az : j.z, x1 = t < R.over ? j.x : j.bx, z1 = t < R.over ? j.z : j.bz;
  u.x = x0 + (x1 - x0) * k; u.z = z0 + (z1 - z0) * k; u.y = hauteur(j.ax, j.az) + (hauteur(j.bx, j.bz) - hauteur(j.ax, j.az)) * t; const double dx = j.bx - j.ax, dz = j.bz - j.az, L = std::max(0.1, dhypot(dx, dz)), v = L / R.duration_s; u.vx = float(dx / L * v); u.vz = float(dz / L * v); if (!u.humain) u.lacet = float(datan2(dx, dz)); if (fini) j = {};
}

// --------------------------------------------------------------------------------------------- joueur
void Monde::tickJoueur(Unite& u, double dt) {
  const Reglages& R = D.reglages; const Entree& e = entree;
  u.couche = e.couche && u.saut.t <= 0 && !u.cac.geste; float vit = u.couche || u.pose > 0.3f ? 0.7f : e.sprint && !e.visee ? R.sprint : e.visee || e.accroupi ? R.marche : R.course;
  if (e.accroupi && !u.couche) vit *= 0.6f; vit *= (1 - 0.6f * u.jambe) * allure();   // boiterie, poids, faim, geste en cours
  double s = dsin(e.lacetCam), c = dcos(e.lacetCam);
  double mx = s * e.avant - c * e.cote, mz = c * e.avant + s * e.cote, L = dhypot(mx, mz); if (L > 1) { mx /= L; mz /= L; }
  if (e.visee && parc && D.armes[size_t(u.arme) % D.armes.size()].antiaerien) { const int k = parc->accrocher({e.camX, e.camY, e.camZ}, {dsin(e.lacetCam) * dcos(e.tangageCam), dsin(e.tangageCam), dcos(e.lacetCam) * dcos(e.tangageCam)}, D.armes[size_t(u.arme) % D.armes.size()].portee, 0.99); if (k >= 0 && k == autodirecteur.cible) { const bool avant = autodirecteur.t >= 0.8f; autodirecteur.t += float(dt); if (!avant && autodirecteur.t >= 0.8f) emettre("{\"type\":\"vehicule\",\"nature\":\"accroche\",\"nom\":\"" + parc->nom(parc->V[size_t(k)]) + "\"}"); } else autodirecteur = {k, 0}; } else autodirecteur = {};
  if (e.franchir) franchir(u, L > 0.1 ? mx : s, L > 0.1 ? mz : c);
  const bool auVehicule = conteneurs && conteneurs->approcher(u, dt), cache = !auVehicule && e.accroupi && !u.couche && !e.visee && !e.tir && L < 0.1 && u.lancer <= 0 && u.saut.t <= 0 && !u.cac.geste && sac.t <= 0 && !mainsPrises(u);
  if (!cache) u.muret = 0; if (!cache || !abriter(u, dt)) { if (!auVehicule) deplacer(*this, u, float(mx * vit), float(mz * vit), dt); } u.couvert = e.accroupi || u.couche;   // accroupi et immobile contre un muret : il s'y colle ; il vise, tire ou bouge : il en sort
  int prise = -1; const bool ramasse = conteneurs && conteneurs->geste(u, prise) > 0, charge = conteneurs && conteneurs->porte >= 0;   // face à la caisse qu'il ramasse ; ensuite, elle suit son regard
  if (auVehicule) {} else if (ramasse || charge) { double cap = e.lacetCam; if (ramasse) { const Conteneur& q = conteneurs->C[size_t(prise)]; cap = dhypot(q.x - u.x, q.z - u.z) > 0.2 ? datan2(q.x - u.x, q.z - u.z) : u.lacet; } u.lacet = float(u.lacet + ang(cap - u.lacet) * std::min(1.0, dt * 10)); }
  else if (e.visee || e.tir) u.lacet = e.lacetCam;
  else if (L > 0.1) u.lacet = float(u.lacet + ang(datan2(mx, mz) - u.lacet) * std::min(1.0, dt * 10));
  u.tangage = e.tangageCam;
  if (e.recharger && sac.t <= 0 && !mainsPrises(u) && u.recharge <= 0 && (u.munitions < chargeurDe(u) || u.enraye) && u.reserve > 0) u.recharge = rechargeDe(u);
  if (e.grenade && u.lancer == 0 && sac.t <= 0) {   // là où regarde la caméra, à portée de bras
    double x = 0, z = 0; if (!pointVise(x, z)) { x = u.x + dsin(e.lacetCam) * 40; z = u.z + dcos(e.lacetCam) * 40; } if (armerGrenade(u, x, z) && statut != Statut::Commandant) suspicion = 1; }
  if (e.tir && u.lancer <= 0 && sac.t <= 0 && libreDevant(u) < (D.armes[size_t(u.arme) % D.armes.size()].poing ? 0.55f : 0.85f)) { if (ticks % 20 == 0) refuserSac("pas la place de lever l'arme"); }   // le canon toucherait le mur ou la porte : l'arme reste baissée (longueurs DÉCLARÉES)
  else if (e.tir && u.lancer <= 0 && sac.t <= 0) {   // visée TPS : le rayon de la caméra donne le point visé, l'arme tire de l'épaule vers ce point
    double dx = dsin(e.lacetCam) * dcos(e.tangageCam), dy = dsin(e.tangageCam), dz = dcos(e.lacetCam) * dcos(e.tangageCam);
    Touche T; double portee = D.armes[size_t(u.arme) % D.armes.size()].portee;
    double px = e.camX + dx * portee, py = e.camY + dy * portee, pz = e.camZ + dz * portee;
    if (lancer(e.camX, e.camY, e.camZ, dx, dy, dz, portee, u.id, T)) { px = T.x; py = T.y; pz = T.z; }
    double ox = u.x, oy = u.y + hauteurCanon(u), oz = u.z, vx = px - ox, vy = py - oy, vz = pz - oz;
    tirer(u, float(datan2(vx, vz)), float(datan2(vy, dhypot(vx, vz))) + (hausse > 0 ? chute(D.armes[size_t(u.arme) % D.armes.size()], hausse) : 0.f));
    if (statut != Statut::Commandant) suspicion = std::min(1.f, suspicion + 0.5f);   // un coup de feu attire l'attention
  }
  if (statut != Statut::Commandant && suspicion < 1) {   // jauge de suspicion de l'Agent / du Voyageur
    bool expose = false;
    for (auto& o : unites) if (vivant(o) && o.faction != u.faction && !o.humain && dhypot(o.x - u.x, o.z - u.z) < 40) { expose = true; break; }
    float k = expose && (e.visee || e.sprint) ? R.suspicionMontee : expose ? R.suspicionMontee * 0.2f : -R.suspicionDescente;
    suspicion = std::clamp(suspicion + k * float(dt), 0.f, 1.f);
    if (suspicion >= 1) { emettre("{\"type\":\"identite_revelee\"}"); ralentir("identité révélée"); }
  }
}

// --------------------------------------------------------------------------------------------- IA d'escouade
static bool hostile(const Monde& m, const Unite& a, const Unite& b) {
  if (a.faction == b.faction || !vivant(b)) return false;
  if (b.humain && m.statut != Statut::Commandant && m.suspicion < 1) return false;   // couverture de l'agent intacte
  if (b.humain && m.suspicion >= 1) return true;
  return m.guerre[size_t(a.faction) * m.factions.size() + b.faction] != 0;
}

bool Monde::hostiles(const Unite& a, const Unite& b) const { return hostile(*this, a, b); }
double Monde::porteeVue() const {
  const Reglages& R = D.reglages; bool nuit = heure - 24 * std::floor(heure / 24) < 5.5 || heure - 24 * std::floor(heure / 24) > 20.5; double portee = nuit ? R.perceptionNuit : R.perception;
  if (meteo == 2 || meteo == 3) portee *= 1 - 0.6 * meteoIntensite; else if (meteo == 1 || meteo == 4) portee *= 1 - 0.3 * meteoIntensite;   // météo scriptée
  return portee;
}
void Monde::ravitailler(Unite& u) {   // aux avant-postes amis (stocks physiques, alimentés par les convois)
  const Reglages& R = D.reglages; const Arme& a = D.armes[size_t(u.arme) % D.armes.size()];
  const bool grenades = armeGrenade(u) >= 0 && u.grenades < factions[size_t(u.faction)].c.grenades && ticks % 20 == 0;
  if (grenades) for (auto& s : structures) if ((s.c.role == Role::AvantPoste || s.c.role == Role::QG || s.c.role == Role::Depot) && s.c.faction == u.faction && s.etat != 2 && dhypot(s.c.x - u.x, s.c.z - u.z) < std::max(double(R.ravitaillementRayon), std::max(s.c.l, s.c.p) * 0.5 + 10)) { u.grenades = factions[size_t(u.faction)].c.grenades; break; }
  if (ticks % 20 == 0 && !u.humain && (u.poche.pansements < 2 || (u.poche.arme >= 0 && u.poche.reserve < D.armes[size_t(u.poche.arme)].chargeur * 2)))   // pansements et cartouches de l'autre arme
    for (auto& s : structures) if ((s.c.role == Role::AvantPoste || s.c.role == Role::QG || s.c.role == Role::Depot) && s.c.faction == u.faction && s.etat != 2 && dhypot(s.c.x - u.x, s.c.z - u.z) < std::max(double(R.ravitaillementRayon), std::max(s.c.l, s.c.p) * 0.5 + 10)) {
      u.poche.pansements = 2; if (u.poche.arme >= 0) { const int pris = std::clamp(int(s.stock[Munitions]), 0, std::max(0, D.armes[size_t(u.poche.arme)].chargeur * 2 - u.poche.reserve)); u.poche.reserve += pris; s.stock[Munitions] -= float(pris); } break; }
  if (u.reserve < a.chargeur * 2)
    for (auto& s : structures)
      if ((s.c.role == Role::AvantPoste || s.c.role == Role::QG || s.c.role == Role::Depot) && s.c.faction == u.faction && s.stock[Munitions] > 0 && dhypot(s.c.x - u.x, s.c.z - u.z) < std::max(double(R.ravitaillementRayon), std::max(s.c.l, s.c.p) * 0.5 + 10)) {
        const int plein = a.chargeur * std::max(1, int(std::lround(4 * (divisions ? std::min(1.f, 0.25f + 1.5f * divisions->ravitaillement(u)) : 1.f)))), pris = std::max(0, std::min(int(s.stock[Munitions]), plein - u.reserve)); u.reserve += pris; s.stock[Munitions] -= float(pris); break;
      }
}

void Monde::tickIA(Unite& u, double dt) {
  const Reglages& R = D.reglages; const Arme& a = D.armes[size_t(u.arme) % D.armes.size()];
  u.suppression = std::max(0.f, u.suppression - 0.25f * float(dt));
  u.percevoir -= float(dt);
  if (u.percevoir <= 0) {   // perception échelonnée : champ de vision, portée jour/nuit, ligne de vue réelle
    u.percevoir = R.delaiPerception; double portee = porteeVue();
    double best = portee; int cible = -1;
    for (auto& o : unites) {
      if (!hostile(*this, u, o)) continue; double dx = o.x - u.x, dz = o.z - u.z, d = dhypot(dx, dz); if (d > best) continue;
      if (std::fabs(ang(datan2(dx, dz) - u.lacet)) > R.champVision * 0.5 && u.cible != o.id && d > 12) continue;
      Touche T; double ey = u.y + 1.6, ty = o.y + (o.couvert ? 1.0 : 1.4);
      if (lancer(u.x, ey, u.z, dx, ty - ey, dz, std::sqrt(d * d + (ty - ey) * (ty - ey)), u.id, T) && T.unite != o.id) continue;
      best = d; cible = o.id;
    }
    u.cible = cible;
  }
  ravitailler(u);
  if (u.munitions == 0 && u.reserve > 0 && u.recharge <= 0) u.recharge = a.rechargement * (1 + u.bras);
  if (u.enraye && u.recharge <= 0) u.recharge = a.rechargement * 1.5f;

  if (u.pv < 30 || (u.munitions == 0 && u.reserve == 0)) u.etat = EtatUnite::Repli;
  else if (u.cible >= 0 && u.suppression > R.suppressionSeuil && u.etat != EtatUnite::Couverture) {
    u.etat = EtatUnite::Couverture; const Unite& t = unites[u.cible]; double best = 45; u.abriX = u.x; u.abriZ = u.z;
    for (auto& s : structures) {   // abri : côté opposé à la menace du bâtiment le plus proche
      if (s.etat == 2) continue; double d = dhypot(s.c.x - u.x, s.c.z - u.z); if (d > best) continue;
      double mx = s.c.x - t.x, mz = s.c.z - t.z, ml = std::max(1e-3, dhypot(mx, mz)), r = std::max(s.c.l, s.c.p) * 0.5 + 1.2;
      best = d; u.abriX = s.c.x + mx / ml * r; u.abriZ = s.c.z + mz / ml * r;
    }
  } else if (u.cible >= 0 && u.etat != EtatUnite::Couverture) u.etat = EtatUnite::Engagement;
  else if (u.cible < 0) u.etat = EtatUnite::Patrouille;
  if (u.etat == EtatUnite::Couverture && u.suppression < 0.2f) u.etat = u.cible >= 0 ? EtatUnite::Engagement : EtatUnite::Patrouille;

  auto viser = [&](const Unite& t) {
    double dx = t.x - u.x, dz = t.z - u.z, d = dhypot(dx, dz), dy = (t.y + (t.couvert ? 1.0 : 1.3)) - (u.y + 1.45);
    float err = 0.004f + 0.02f * u.suppression + float(d) * 0.00002f;
    u.lacet = float(datan2(dx, dz)); u.tangage = float(datan2(dy, d) + 0.5 * R.gravite * d / (a.v0 * a.v0));   // chute de la balle compensée
    if (std::fmod(temps * 1.7 + u.id * 0.37, 1.0) < 0.55) { float eL = rng.gauss() * err, eT = rng.gauss() * err; tirer(u, u.lacet + eL, u.tangage + eT); }   // rafales (tirages séquencés : l'ordre d'évaluation des arguments n'est pas spécifié en C++)
  };
  switch (u.etat) {
    case EtatUnite::Patrouille: {
      int esc = u.escouade >= 0 ? u.escouade : u.id; double ox = dsin(esc * 2.4 + u.id) * 6, oz = dcos(esc * 2.4 + u.id) * 6;
      double tx = u.objX + ox, tz = u.objZ + oz;
      if (dhypot(tx - u.x, tz - u.z) > 150) {   // longue distance : itinéraire routier (ponts, rues), recalculé si l'objectif change
        if (u.routeX != u.objX || u.routeZ != u.objZ || (u.routeEtape >= int(u.route.size()) && !u.route.empty())) {
          u.route = chemin(noeudProche(u.x, u.z), noeudProche(u.objX, u.objZ)); u.routeEtape = 0; u.routeX = u.objX; u.routeZ = u.objZ;
        }
        while (u.routeEtape < int(u.route.size()) && dhypot(noeuds[u.route[u.routeEtape]].x - u.x, noeuds[u.route[u.routeEtape]].z - u.z) < 4) ++u.routeEtape;
        if (u.routeEtape < int(u.route.size())) { tx = noeuds[u.route[u.routeEtape]].x + ox * 0.3; tz = noeuds[u.route[u.routeEtape]].z + oz * 0.3; }
      }
      allerVers(*this, u, tx, tz, R.course * 0.7f, dt); u.couvert = false;
      if (dhypot(tx - u.x, tz - u.z) < 1.5) u.lacet = float(u.lacet + ang(u.garde - u.lacet) * std::min(1.0, dt * 3));   // en position : face à la menace
      break;
    }
    case EtatUnite::Engagement: {
      const Unite& t = unites[u.cible]; double d = dhypot(t.x - u.x, t.z - u.z);
      if (d > a.portee * 0.7) allerVers(*this, u, t.x, t.z, R.course, dt); else deplacer(*this, u, 0, 0, dt);
      bool defend = dhypot(u.objX - u.x, u.objZ - u.z) < 20;   // en position défensive : tir accroupi
      u.couvert = d < a.portee * 0.7 && (u.pv < 70 || defend); viser(t); break;
    }
    case EtatUnite::Couverture: {
      allerVers(*this, u, u.abriX, u.abriZ, R.sprint, dt); bool arrive = dhypot(u.abriX - u.x, u.abriZ - u.z) < 1.5; u.couvert = arrive;
      if (arrive && u.cible >= 0 && u.suppression < 0.5f) viser(unites[u.cible]); break;
    }
    case EtatUnite::Repli: {
      double best = 1e30, tx = u.objX, tz = u.objZ;
      for (auto& s : structures) if ((s.c.role == Role::AvantPoste || s.c.role == Role::QG) && s.c.faction == u.faction) { double d = dhypot(s.c.x - u.x, s.c.z - u.z); if (d < best) { best = d; tx = s.c.x; tz = s.c.z + s.c.p * 0.5 + 3; } }
      allerVers(*this, u, tx, tz, R.sprint, dt); u.couvert = false;
      if (best < R.ravitaillementRayon && u.reserve > 0) { u.pv = std::min(100.f, u.pv + 2 * float(dt)); if (u.pv > 60) u.etat = EtatUnite::Patrouille; }
      break;
    }
    default: break;
  }
}

// SimLOD (document d'architecture r88, chantier 2) : hors de la bulle TPS, une unité n'a ni lancer de rayon, ni
// collision avec les bâtiments, ni projectile : déplacement 2D le long du graphe routier et combat par attrition
// (tirage déterministe), jusqu'à ce qu'elle entre dans la bulle où elle retrouve la simulation 3D complète.
void Monde::tickMacro(Unite& u, double dt) {
  const Reglages& R = D.reglages; const Arme& a = D.armes[size_t(u.arme) % D.armes.size()];
  u.suppression = std::max(0.f, u.suppression - 0.25f * float(dt)); u.couvert = false;
  double tx = u.objX, tz = u.objZ;
  if (dhypot(tx - u.x, tz - u.z) > 150) {
    if (u.routeX != u.objX || u.routeZ != u.objZ) { u.route = chemin(noeudProche(u.x, u.z), noeudProche(u.objX, u.objZ)); u.routeEtape = 0; u.routeX = u.objX; u.routeZ = u.objZ; }
    while (u.routeEtape < int(u.route.size()) && dhypot(noeuds[u.route[u.routeEtape]].x - u.x, noeuds[u.route[u.routeEtape]].z - u.z) < 4) ++u.routeEtape;
    if (u.routeEtape < int(u.route.size())) { tx = noeuds[u.route[u.routeEtape]].x; tz = noeuds[u.route[u.routeEtape]].z; }
  }
  double dx = tx - u.x, dz = tz - u.z, d = dhypot(dx, dz);
  if (d > 1.5) { double v = R.course * 0.7 * (1 - 0.6 * u.jambe) * dt; u.x += dx / d * std::min(v, d); u.z += dz / d * std::min(v, d); u.lacet = float(datan2(dx, dz)); }
  u.vx = u.vz = 0; u.y = sol(u.x, u.z, u.y);
  if ((u.macroTir -= float(dt)) > 0) return;
  u.macroTir = 1.f; feuMacro(u);   // une résolution par seconde
}
bool Monde::feuMacro(Unite& u) {   // une salve d'attrition contre l'ennemi le plus proche ; sert aussi aux divisions au contact en vue stratégique
  const Arme& a = D.armes[size_t(u.arme) % D.armes.size()]; Unite* cible = nullptr; double best = std::min<double>(a.portee, 150);
  for (auto& o : unites) {
    if (o.faction == u.faction || !vivant(o) || o.humain || !guerre[size_t(u.faction) * factions.size() + o.faction]) continue;
    double k = dhypot(o.x - u.x, o.z - u.z); if (k < best) { best = k; cible = &o; }
  }
  if (!cible || u.munitions <= 0) { if (u.munitions <= 0 && u.reserve > 0) { int p = std::min(u.reserve, a.chargeur); u.munitions += p; u.reserve -= p; } return cible && u.munitions > 0; }
  u.munitions = std::max(0, u.munitions - std::max(1, int(a.cadenceRpm / 120))); u.chaleur = std::min(1.f, u.chaleur + 0.05f);
  float p = 0.12f * float(1 - best / 200.0) * (1 - 0.5f * u.suppression) * (cible->couvert ? 0.5f : 1.f);
  cible->suppression = std::min(1.f, cible->suppression + 0.2f);
  if (rng.unif() < p) {
    const float avant = cible->pv; cible->pv -= a.degats * 0.6f;
    if (cible->pv <= 0) { cible->etat = EtatUnite::Mort; emettre("{\"type\":\"mort\",\"unite\":" + std::to_string(cible->id) + ",\"par\":" + std::to_string(u.id) + ",\"simlod\":true}"); }
    if (ia) ia->blesse(*cible, avant, u.id);
  }
  return true;
}

// Où gît un mort : tête, hanches, pieds (x, z), hauteur du sol ; faux tant qu'il vole, ou s'il est à bord. Le même tirage que l'affichage, donc la même chute.
bool Monde::gisant(const Unite& u, double* o) const {
  if (vivant(u) || u.macro || u.vehicule >= 0 || (u.proj.genre == 1 && u.proj.t < u.proj.duree)) return false; const bool civil = !civils.empty() && &u >= civils.data() && &u < civils.data() + civils.size(); if (u.cac.geste && (!u.cac.victime || size_t(u.cac.geste) >= std::size(wr::fallen::MELEE))) return false;
  if (u.coup.mou) { const auto& c = u.coup; const double l = dhypot(double(c.dx), double(c.dz)), s = l > 0.1 ? c.dx / l : dsin(u.lacet), k = l > 0.1 ? c.dz / l : dcos(u.lacet); const auto L = wr::fallen::limp(c.nature, c.partie, s * dsin(u.lacet) + k * dcos(u.lacet) > 0); int i = 0; for (const float q : {L.head, L.hips, L.feet}) { o[i++] = u.x + s * q; o[i++] = u.z + k * q; } o[6] = u.y; return true; }   // corps mou : l'affichage le laisse tomber de là
  const wr::fallen::Pose& P = u.cac.geste ? wr::fallen::MELEE[u.cac.geste] : wr::fallen::FALLS[wr::fallen::fall(wr::fallen::seed(civil ? 0x40000000u + uint32_t(&u - civils.data()) : uint32_t(u.id)), u.couvert && !civil)]; const double s = dsin(u.lacet), c = dcos(u.lacet); int k = 0; for (const auto& q : {P.head, P.hips, P.feet}) { o[k++] = u.x + q.x * c + q.z * s; o[k++] = u.z - q.x * s + q.z * c; } o[6] = u.y; return true;
}
bool Monde::surGisant(const Unite& u) const {   // dans le quart de seconde qui vient, ou sous lui
  for (const auto* T : {&unites, &civils}) for (const Unite& o : *T) { if (vivant(o) || std::fabs(o.x - u.x) > 5 || std::fabs(o.z - u.z) > 5 || std::fabs(o.y - u.y) > 0.8) continue; double g[7], nx, nz; if (!gisant(o, g)) continue; for (const double t : {0.0, 0.12, 0.25}) if (ecartGisant(g, u.x + u.vx * t, u.z + u.vz * t, nx, nz) < wr::fallen::RADIUS + 0.10) return true; } return false;
}
double Monde::ecartGisant(const double* g, double x, double z, double& nx, double& nz) {   // distance à l'axe du corps, et par où s'en éloigner
  double best = 1e9; nx = 1; nz = 0; for (int s = 0; s < 4; s += 2) { const double ax = g[s], az = g[s + 1], bx = g[s + 2] - ax, bz = g[s + 3] - az, l = bx * bx + bz * bz, t = l > 1e-9 ? std::clamp(((x - ax) * bx + (z - az) * bz) / l, 0.0, 1.0) : 0, dx = x - ax - bx * t, dz = z - az - bz * t, d = dhypot(dx, dz); if (d >= best) continue; best = d; if (d > 1e-6) { nx = dx / d; nz = dz / d; } else { const double n = std::sqrt(std::max(l, 1e-9)); nx = bz / n; nz = -bx / n; } } return best;
}

// Deux hommes ne se traversent pas. Chacun cède la moitié du chevauchement, vite mais sans saut ; celui qui marche contourne, celui qui est debout sans rien faire s'écarte d'un pas ; un homme occupé (couvert, porte, corps à corps, couché) ne bouge pas, l'autre fait tout le chemin.
// Distances DÉCLARÉES : 0,50 m d'axe en axe, un torse de 0,30 m d'épaisseur et ce qu'il porte ; 1,8 m/s au plus ; ils se voient venir à 3,5 m et 0,7 s, un ennemi au dernier moment, et visent 0,62 m.
void Monde::separer(double dt) {
  constexpr double D = 0.50, V = 1.8, VOIT = 3.5, PASSE = 0.62; std::vector<int> L; for (const Unite& u : unites) if (vivant(u) && !u.macro && u.vehicule < 0 && !u.gv.quoi && u.saut.t <= 0 && u.renverse <= 0) L.push_back(u.id);
  std::sort(L.begin(), L.end(), [&](int a, int b) { const double x = unites[size_t(a)].x, y = unites[size_t(b)].x; return x != y ? x < y : a < b; }); std::vector<std::pair<double, double>> P(L.size()), A(L.size()); std::vector<uint8_t> touche(L.size()); bool un = false;
  const auto tient = [&](const Unite& u) { return u.cac.geste || u.adosse || u.muret || u.couche || u.pose > 0.3f || u.main.quoi != 0 || u.main.suit; };
  for (size_t i = 0; i < L.size(); ++i) for (size_t j = i + 1; j < L.size(); ++j) { Unite &a = unites[size_t(L[i])], &b = unites[size_t(L[j])]; double dx = b.x - a.x, dz = b.z - a.z; if (dx >= VOIT) break; if (std::fabs(b.y - a.y) > 1.2 || (a.cac.geste && a.cac.autre == b.id)) continue; double d = dhypot(dx, dz); if (d >= D) {   // pas encore au contact, mais ils vont se rentrer dedans : chacun se décale avant, d'autant plus qu'il reste peu de temps ; le joueur, lui, garde sa trajectoire
      const double wx = b.vx - a.vx, wz = b.vz - a.vz, ww = wx * wx + wz * wz; if (d >= VOIT || ww < 1) continue; const double tc = -(dx * wx + dz * wz) / ww; if (tc <= 0 || tc > (hostiles(a, b) ? 0.25 : 0.7)) continue; double nx = dx + wx * tc, nz = dz + wz * tc; const double l = dhypot(nx, nz); if (l >= PASSE) continue;
      if (l > 0.08) { nx /= l; nz /= l; } else { const double w = dhypot(wx, wz); nx = -wz / w; nz = wx / w; } const bool fa = tient(a) || a.humain, fb = tient(b) || b.humain; if (fa && fb) continue; const double e = std::min(1.5, (PASSE - l) / std::max(tc, 0.05)) * dt, ka = fa ? 0 : fb ? 1 : 0.5; A[i].first -= nx * e * ka; A[i].second -= nz * e * ka; A[j].first += nx * e * (1 - ka); A[j].second += nz * e * (1 - ka); un = true; continue; }
    touche[i] = touche[j] = 1;
    if (d < 1e-3) { const double w = double(a.id + b.id) * 2.4; dx = dcos(w); dz = dsin(w); d = 1e-3; } else { dx /= d; dz /= d; } const bool fa = tient(a), fb = tient(b); if (fa && fb) continue; const double e = D - d; double ka = fa ? 0 : fb ? 1 : 0.5;
    if (!fa && !fb) { const bool ma = a.vx * a.vx + a.vz * a.vz > 0.1f, mb = b.vx * b.vx + b.vz * b.vz > 0.1f; if (ma != mb) ka = ma ? 0.6 : 0.4; } P[i].first -= dx * e * ka; P[i].second -= dz * e * ka; P[j].first += dx * e * (1 - ka); P[j].second += dz * e * (1 - ka); un = true;
    const auto devie = [&](Unite& u, double nx, double nz, std::pair<double, double>& p) { const double v = u.vx * nx + u.vz * nz; if (v <= 0) return; double tx = -nz, tz = nx; const double cote = u.vx * tx + u.vz * tz; if (cote < -0.2 * v) { tx = -tx; tz = -tz; }   // de face, chacun prend sur le même côté de sa marche : ils se croisent
      const double g = v * 0.8; u.vx += float(tx * g - nx * v); u.vz += float(tz * g - nz * v); p.first += tx * g * dt; p.second += tz * g * dt; };
    if (!fa) devie(a, dx, dz, P[i]); if (!fb) devie(b, -dx, -dz, P[j]); }   // l'élan de l'un vers l'autre passe de côté : il contourne
  // les morts : il les voit venir et passe à côté si le détour est court ; sinon il les enjambe (deplacer le ralentit). Personne ne s'arrête dessus
  std::vector<std::array<double, 7>> G; for (const auto* T : {&unites, &civils}) for (const Unite& u : *T) if (std::array<double, 7> g; gisant(u, g.data())) G.push_back(g); std::sort(G.begin(), G.end());   // par x croissant
  if (!G.empty()) for (size_t i = 0; i < L.size(); ++i) { Unite& u = unites[size_t(L[i])]; if (touche[i] || tient(u) || u.poche.t > 0) continue; const double v = dhypot(u.vx, u.vz), vue = 1.2 + v * wr::fallen::LOOK_S;
      for (auto g = std::lower_bound(G.begin(), G.end(), std::array<double, 7>{u.x - vue - 2.5}); g != G.end() && (*g)[0] < u.x + vue + 2.5; ++g) { const double* q = g->data(); if (std::fabs(q[6] - u.y) > 0.8) continue;
        if (v < 0.4) { double nx, nz; const double d = ecartGisant(q, u.x, u.z, nx, nz); if (d < 0.36) { const double e = std::min(0.8 * dt, 0.38 - d); A[i].first += nx * e; A[i].second += nz * e; un = true; } continue; }   // debout dessus : il en descend
        if (u.humain) continue; const double cx = u.vx / v, cz = u.vz / v; double g0 = 1e9, g1 = -1e9, pres = 1e9; for (int k = 0; k <= 8; ++k) { const int s = k < 4 ? 0 : 2; const double w = k < 4 ? k / 4.0 : (k - 4) / 4.0, px = q[s] + (q[s + 2] - q[s]) * w - u.x, pz = q[s + 1] + (q[s + 3] - q[s + 1]) * w - u.z, av = px * cx + pz * cz; if (av < -0.1 || av > vue) continue; const double cote = px * cz - pz * cx; g0 = std::min(g0, cote); g1 = std::max(g1, cote); pres = std::min(pres, av); }
        if (pres > 1e8) continue; const double droite = g1 + wr::fallen::CLEAR, gauche = g0 - wr::fallen::CLEAR; if (droite <= 0 || gauche >= 0) continue; const double pas = droite < -gauche ? droite : gauche; if (std::fabs(pas) > wr::fallen::AROUND) continue;   // trop large : il passera par-dessus
        const double e = std::clamp(pas / std::max(0.25, pres / v), -1.6, 1.6) * dt; A[i].first += cz * e; A[i].second -= cx * e; un = true; } }
  if (un) for (size_t i = 0; i < L.size(); ++i) { auto [x, z] = touche[i] ? P[i] : A[i]; const double l = dhypot(x, z);   // au contact, il ne pense qu'à s'écarter
    if (l < 1e-4) continue; if (l > V * dt) { x *= V * dt / l; z *= V * dt / l; } Unite& u = unites[size_t(L[i])]; const double nx = u.x + x, nz = u.z + z; const int c = celluleIndex(nx, nz); double s = sol(nx, nz, u.y); int pont = 0;   // pont : 1 il y reste, 2 il en tomberait
    for (const auto& t : structures) if (t.c.role == Role::Pont && t.etat != 2) { const double k = dcos(t.c.lacet), n = dsin(t.c.lacet); const auto dessus = [&](double px, double pz) { const double lx = (px - t.c.x) * k - (pz - t.c.z) * n, lz = (px - t.c.x) * n + (pz - t.c.z) * k; return std::fabs(lx) < t.c.l * 0.5 && std::fabs(lz) < t.c.p * 0.5; }; const double tablier = t.y + t.c.h; if (dessus(u.x, u.z) && u.y > tablier - 0.5) { if (dessus(nx, nz)) { pont = 1; s = std::max(s, tablier); } else if (!pont) pont = 2; } }
    if ((pont == 2 && std::fabs(s - u.y) > 0.4) || (pont != 1 && (std::fabs(s - u.y) > 0.4 || (c >= 0 && cellules[size_t(c)].biome == Biome::Eau)))) continue;
    double mx = nx, mz = nz; const bool marches = dansEscalier(*this, u, mx, mz); caler(*this, u, mx, mz, marches, pont == 1, s, 0, 0); }
}

void Monde::tickCombat(double dt) {
  for (auto& f : factions) f.unitesVivantes = 0;
  if (ia) ia->avant(dt);
  const Unite& J = unites[joueur]; nbDetaillees = nbMacro = 0;
  for (auto& u : unites) {
    if (!vivant(u) && u.cac.geste) { if (!u.cac.victime || u.cac.geste != uint8_t(wr::melee::Move::Choke)) u.cac = {}; else if (u.cac.t < wr::melee::timing(wr::melee::Move(u.cac.geste)).duration()) avancerCac(u, dt); }   // il finit de tomber
    if (!vivant(u)) { if (u.proj.genre == 1 && u.proj.t < u.proj.duree + 0.6f) avancerProjection(u, dt); u.chaleur = std::max(0.3f, u.chaleur - 0.002f * float(dt)); continue; }   // le corps refroidit
    factions[u.faction].unitesVivantes++;
    u.chaleur += (0.85f - u.chaleur) * std::min(1.f, 0.2f * float(dt));
    bool macro = !u.humain && (ia ? !ia->detaillee(u) : dhypot(u.x - J.x, u.z - J.z) > D.reglages.bulleTps);
    if (macro) {
      if (!u.macro) { u.macro = true; u.cible = -1; u.poche.t = 0; u.poche.geste = 0; u.cac = {}; if (u.poche.enPoing && u.poche.munitions + u.poche.reserve > 0) echangerArme(u); } if (u.saut.t > 0) { u.x = u.saut.bx; u.z = u.saut.bz; u.saut = {}; }
      ++nbMacro; u.cadence = std::max(0.f, u.cadence - float(dt)); tickMacro(u, dt); continue;
    }
    if (u.macro) { u.macro = false; u.routeX = 1e30; }   // entrée dans la bulle : réinstanciation 3D complète
    ++nbDetaillees;
    tickPose(u, dt);
    u.cadence = std::max(0.f, u.cadence - float(dt));
    if (u.lancer > 0) { u.lancer -= float(dt); if (u.lancer <= 0) { lancerGrenade(u); u.lancer = -1; } } else if (u.lancer < 0) u.lancer = std::min(0.f, u.lancer + float(dt));
    if (u.recharge > 0) { u.recharge -= float(dt); if (u.recharge <= 0) { int pris = std::max(0, std::min(u.reserve, chargeurDe(u) - u.munitions)); u.munitions += pris; u.reserve -= pris; u.enraye = false; u.recharge = 0; } }
    u.cacRepos = std::max(0.f, u.cacRepos - float(dt));
    if (u.humain) { const bool appui = entree.cac && !cacTenu; cacTenu = entree.cac; if (appui && !parerCac(u) && !(!u.cac.geste && attaquerCac(u)) && !u.cac.geste) emettre("{\"type\":\"cac\",\"nature\":\"rien\"}");
      const auto& T = wr::melee::timing(wr::melee::Move(u.cac.geste)); if (u.cac.geste && !u.cac.victime && u.cac.t >= T.seconds(T.cancel) && (entree.avant != 0 || entree.cote != 0 || entree.tir)) u.cac = {}; }   // le geste fini, bouger ou tirer le coupe
    else if (u.cac.geste && !u.cac.victime) { const auto& T = wr::melee::timing(wr::melee::Move(u.cac.geste)); if (u.cac.t >= T.seconds(T.cancel)) u.cac = {}; }
    if (u.cac.geste) { avancerCac(u, dt); if (u.humain) { u.cible = -1; } else u.etat = EtatUnite::Engagement; continue; }
    if (u.esquive > 0) { u.esquive -= float(dt); u.vx = float(dsin(u.esquiveCap)) * wr::melee::DODGE_MS; u.vz = float(dcos(u.esquiveCap)) * wr::melee::DODGE_MS; deplacer(*this, u, u.vx, u.vz, dt); continue; }   // un pas en arrière, hors de portée
    u.radio = std::max(0.f, u.radio - float(dt)); if (u.saut.t > 0) { avancerSaut(u, dt); if (mainsPrises(u) && !u.humain) continue; }
    if (u.vehicule >= 0) { if (u.humain) tickSac(dt); parc->aBord(u, dt); continue; }
    if (u.gv.quoi && wr::veh::leaving(wr::veh::Move(u.gv.quoi)) && u.gv.t < wr::veh::seated_s(wr::veh::Move(u.gv.quoi)) + 0.2f) { u.vx = u.vz = 0; if (u.humain) tickSac(dt); continue; }   // il sort : la portière, puis les pieds au sol
    if (u.renverse > 0) { u.renverse -= float(dt); u.recharge = 0; if (u.proj.genre) avancerProjection(u, dt); else deplacer(*this, u, 0, 0, dt * 0.5); continue; }   // il finit sa chute, puis se relève
    u.proj = {}; if (u.main.suit && parc->refermer(u, dt)) { if (u.humain) tickSac(dt); continue; }   // il referme sa portière
    if (u.humain) { tickSac(dt); tickJoueur(u, dt); } else if (ia) ia->agir(u, dt); else tickIA(u, dt);
    if (u.pose > 0 && wr::getup::prone_moving(u.couche, u.pose)) u.lacet = u.poseCap;   // il ne pivote pas sur la main qui le porte
  }
  jugerMorts(); separer(dt); if (!portes.empty() || J.main.quoi) tickPortes(dt);
  for (auto& s : structures) s.chaleur += (0.25f - s.chaleur) * std::min(1.f, 0.002f * float(dt));   // incendies qui s'éteignent
  tickProjectiles(dt); tickNappes(dt); if (parc) parc->tick(dt); if (conteneurs) conteneurs->tick(dt);
}

}  // namespace g1

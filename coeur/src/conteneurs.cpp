// Conteneurs militaires : où ils sont, ce qu'ils renferment, ce qu'on en fait. Durées, seuils de poids et chances DÉCLARÉS.
#include <algorithm>
#include <cmath>
#include "g1/ia_escouade.hpp"
#include "g1/monde.hpp"
#include "g1/strategie.hpp"

namespace g1 {
using namespace wr::inv;
namespace {
constexpr double PORTEE = 1.25, ECART = 0.04; constexpr float PORTABLE_KG = 45, OUVRE_S = 0.8f, OUVRE_COFFRE_S = 1.6f, FORCE_S = 5, TREUIL_S = 8, REFERME_S = 1.2f; constexpr size_t NB_MAX = 72, PLANQUES_MAX = 5; constexpr float PLANQUE = 0.12f, PLEINE = 0.85f;
uint32_t hache(double x, double z, uint32_t k) { uint32_t v = uint32_t(int64_t(std::floor(x * 4))) * 73856093u ^ uint32_t(int64_t(std::floor(z * 4))) * 19349663u ^ (k + 101) * 83492791u; v ^= v >> 13; v *= 0x5bd1e995u; return v ^ v >> 15; }   // hors du tirage de la partie : les conteneurs ne changent pas le reste
float part(uint32_t v) { return float(v & 0xffffu) / 65536.f; }
ItemKind objetDe(const std::string& e) {
  static const struct { const char* n; ItemKind k; } T[] = {{"AmmoBox", ItemKind::AmmoBox}, {"MedBandage", ItemKind::MedBandage}, {"MedKit", ItemKind::MedKit}, {"RationPack", ItemKind::RationPack}, {"WeaponPart", ItemKind::WeaponPart}, {"Cloth", ItemKind::Cloth}, {"Powder", ItemKind::Powder}, {"SmokeGrenade", ItemKind::SmokeGrenade}, {"AmmoBox762x39", ItemKind::AmmoBox762x39}, {"AmmoBox9x19", ItemKind::AmmoBox9x19}};
  for (auto& t : T) if (e == t.n) return t.k; return ItemKind::Empty;
}
const char* roleDe(Role r) { return r == Role::QG ? "qg" : r == Role::Caserne ? "caserne" : r == Role::Depot ? "depot" : r == Role::AvantPoste ? "avant_poste" : ""; }
bool ouverte(const VehiculeCfg& c) { return c.categorie.find("Truck") != std::string::npos || c.categorie.find("Pickup") != std::string::npos || c.categorie == "Technical" || c.categorie == "MilitaryUtility" || c.genre == Genre::Remorque; }   // benne ou plateau
}  // namespace
int CatalogueConteneurs::objet(const std::string& id) const { for (size_t i = 0; i < objets.size(); ++i) if (objets[i].id == id) return int(i); return -1; }
int CatalogueConteneurs::cfg(const std::string& id) const { for (size_t i = 0; i < cfgs.size(); ++i) if (cfgs[i].id == id) return int(i); return -1; }

Conteneurs::Conteneurs(Monde& m) : m_(m) { peupler(); }
const ConteneurCfg& Conteneurs::cfg(const Conteneur& c) const { return m_.D.conteneurs.cfgs[size_t(c.cfg)]; }
float Conteneurs::masse(const Conteneur& c) const { float k = cfg(c).masse; for (const Case& q : c.cases) if (q.genre == 1) { const float p = m_.D.armes[size_t(q.quoi)].poidsKg; k += p > 0 ? p : 4.2f; } else if (q.genre == 2) k += m_.D.conteneurs.objets[size_t(q.quoi)].kg * float(m_.D.conteneurs.objets[size_t(q.quoi)].pile.empty() ? 1 : q.n); return k; }
bool Conteneurs::visible(const Conteneur& c) const { return c.ou != Lieu::Perdu && (cfg(c).archetype == Archetype::OpenShelfOrRack || c.ouverture > 0.05f); }
V3 Conteneurs::ancre(const Conteneur& c, int k) const { const AncreCfg& a = cfg(c).ancres[size_t(k)]; const double s = dsin(c.lacet), q = dcos(c.lacet); return {c.x + a.p.x * q + a.p.z * s, c.y + a.p.y, c.z - a.p.x * s + a.p.z * q}; }
void Conteneurs::evenement(const Conteneur& c, const char* n, const std::string& o) { m_.emettre(std::string("{\"type\":\"conteneur\",\"nature\":\"") + n + "\",\"nom\":\"" + cfg(c).nom + "\",\"id\":" + std::to_string(c.id) + (o.empty() ? "" : ",\"objet\":\"" + o + "\"") + "}"); }

// ---- contenu et emplacement
std::string Conteneurs::campDe(int f) const {
  if (f < 0) return "defaut"; const std::string& a = m_.factions[size_t(f)].c.arme; for (auto& [camp, l] : m_.D.conteneurs.camps) if (std::find(l.begin(), l.end(), a) != l.end()) return camp; return "defaut";
}
void Conteneurs::garnir(Conteneur& c, const std::string& camp, uint32_t graine) {
  const auto& K = m_.D.conteneurs; const auto g = K.garnitures.find(cfg(c).id); if (g == K.garnitures.end()) return; auto l = g->second.find(camp); if (l == g->second.end()) l = g->second.find("defaut"); if (l == g->second.end()) return;
  for (size_t k = 0; k < l->second.size() && k < cfg(c).ancres.size() && k < size_t(NB_CASES); ++k) {
    std::string id = l->second[k]; const uint32_t r = hache(c.x, c.z, graine + uint32_t(k) * 7 + 3); if (id.empty() || (k && part(r) > PLEINE)) continue;   // la première place n'est jamais vide
    if (id[0] == '@') { if (c.faction < 0) continue; const FactionCfg& f = m_.factions[size_t(c.faction)].c; id = id == "@poing" ? f.poing : f.arme; if (id.empty()) continue; }
    Case& q = c.cases[k]; if (const int o = K.objet(id); o >= 0) { const ObjetCfg& b = K.objets[size_t(o)]; q.genre = 2; q.quoi = o; q.plein = b.n; q.n = b.pile.empty() ? b.n : std::max(1, int(std::lround(double(b.n) * (0.35 + 0.65 * part(r >> 9 ^ r))))); continue; }
    const int a = m_.D.arme(id); if (m_.D.armes[size_t(a)].id != id) continue; const Arme& w = m_.D.armes[size_t(a)]; const AncreCfg& n = cfg(c).ancres[k]; const bool prete = n.chargeur || w.poing || n.genre == "precieux" || n.genre == "divers";
    q.genre = 1; q.quoi = a; q.n = q.plein = 1; q.munitions = prete ? w.chargeur : 0; q.reserve = w.explosif ? 0 : w.chargeur * (prete ? 1 : 2);   // en caisse : non chargée, deux chargeurs à côté ; au râtelier : prête
  }
}
int Conteneurs::creer(int k, double x, double z, float lacet, int faction, const std::string& camp, double y) {
  if (k < 0 || size_t(k) >= m_.D.conteneurs.cfgs.size()) return -1; Conteneur c; c.cfg = k; c.id = int(C.size()); c.faction = c.origine = faction; c.x = x; c.z = z; c.y = m_.sol(x, z, y); c.lacet = lacet; int s = 0; if (const Interieur* r = m_.interieurDe(x, z, s, y)) { c.dedans = true; c.structure = r->structure; } garnir(c, camp.empty() ? campDe(faction) : camp, 0); C.push_back(c); return c.id;
}
// Le long d'un mur de `s` : dans ses salles si l'on peut y entrer, contre sa façade sinon ; jamais devant une porte.
void Conteneurs::mur(int si) {
  const Structure& s = m_.structures[size_t(si)]; const auto& K = m_.D.conteneurs; const Interieur* r = s.interieur >= 0 ? &m_.interieurs[size_t(s.interieur)] : nullptr; const bool planque = s.c.role == Role::Residentiel; auto L = K.lieux.find(s.c.butin && planque ? "maison" : planque ? "planque" : roleDe(s.c.role)); if (L == K.lieux.end()) return;
  std::string camp = campDe(s.c.faction); int f = s.c.faction; if (planque && f < 0) camp = hache(s.c.x, s.c.z, 91) & 1 ? "est" : "ouest"; int mis = 0;
  for (size_t n = 0; n < L->second.size() && C.size() < NB_MAX; ++n) {
    const int k = K.cfg(L->second[n]); if (k < 0) continue; const ConteneurCfg& c = K.cfgs[size_t(k)]; const auto g = K.garnitures.find(c.id); if (g == K.garnitures.end() || (!g->second.count(camp) && !g->second.count("defaut"))) continue;   // pas de RPG-7 chez l'Ouest
    if (planque && !s.c.butin && mis >= 2) break; if (planque && !s.c.butin && part(hache(s.c.x, s.c.z, uint32_t(40 + n))) > 0.6f) continue; bool pose = false;
    for (uint32_t e = 0; e < 48 && !pose; ++e) { const uint32_t h = hache(s.c.x, s.c.z, uint32_t(n * 64 + e)); const int cote = int(h & 3); const float u = part(h >> 7) * 2 - 1; double lx, lz; float la; Pan p{0, 0, s.c.l * 0.5f, s.c.p * 0.5f, 0, 0}; int sl = 0; if (r) { sl = int((h >> 3) % r->salles.size()); p = r->salles[size_t(sl)]; } const double yp = p.y0;
      const double sens = r ? -1 : 1, recul = c.l * 0.5 + (r ? ECART : 0.15), demi = (cote < 2 ? p.hx : p.hz) - c.L * 0.5 - 0.1; if (demi < 0) continue;   // cote : 0 −z, 1 +z, 2 −x, 3 +x ; dedans on regarde la salle, dehors on lui tourne le dos
      const double bord = (cote < 2 ? p.hz : p.hx) + sens * recul, w = cote & 1 ? 1 : -1; lx = p.x + (cote < 2 ? u * demi : w * bord); lz = p.z + (cote < 2 ? w * bord : u * demi); const double nx = cote < 2 ? 0 : w * sens, nz = cote < 2 ? w * sens : 0; la = float(datan2(nx, nz));
      bool libre = true; if (r) { if (r->monte(sl)) { const Pan q = r->libre(sl); libre = std::fabs(lx - q.x) < q.hx - 0.1 && std::fabs(lz - q.z) < q.hz - 0.1; const Escalier& e = r->esc; for (float u : {-0.6f, e.course + 0.6f}) libre &= dhypot(e.x + e.ux * u + e.wx * 1.9 - lx, e.z + e.uz * u + e.wz * 1.9 - lz) > c.L * 0.5 + 1; }   /* rien devant l'escalier */ for (const Passage& q : r->portes) if (q.y == p.y0) libre &= dhypot(q.x - lx, q.z - lz) > c.L * 0.5 + q.largeur * 0.5 + 0.55; if (c.h > 0.6) for (const Passage& q : r->fenetres) if (q.y == p.y0) libre &= dhypot(q.x - lx, q.z - lz) > c.L * 0.5 + q.largeur * 0.5; }
      double x, z; Monde::versMonde(s, lx, lz, x, z); for (const Conteneur& o : C) { const ConteneurCfg& oc = cfg(o); if (std::fabs(o.y - s.y - yp) < 1.5 && dhypot(o.x - x, o.z - z) < (oc.L + c.L) * 0.5 + 0.15) libre = false; } if (!libre) continue;
      if (!r) { double ax, az; Monde::versMonde(s, lx + nx * 1.1, lz + nz * 1.1, ax, az); if (std::fabs(m_.hauteur(ax, az) - m_.hauteur(x, z)) > 0.35 || std::fabs(m_.hauteur(x, z) - s.y) > 0.6 || m_.hauteur(x, z) < m_.D.scenario.niveauEau + 0.2) continue;
        for (size_t o = 0; o < m_.structures.size() && libre; ++o) { const Structure& t = m_.structures[o]; if (int(o) == si || t.c.role == Role::Pont || t.etat == 2) continue; for (int b = 0; b < 2; ++b) { double qx, qz; Monde::versLocal(t, b ? ax : x, b ? az : z, qx, qz); if (std::fabs(qx) < t.c.l * 0.5 + 0.5 && std::fabs(qz) < t.c.p * 0.5 + 0.5) libre = false; } } if (!libre) continue; }
      const int id = creer(k, x, z, s.c.lacet + la, f, camp, yp > 0 ? s.y + yp : -1e9); C[size_t(id)].structure = si; C[size_t(id)].dedans = r != nullptr; pose = true; ++mis; }
  }
}
void Conteneurs::peupler() {
  if (m_.D.conteneurs.cfgs.empty()) return; const std::string& e = m_.D.scenario.epoque; int annee = 0; for (size_t i = 0; i + 4 <= e.size(); ++i) if (std::all_of(e.begin() + long(i), e.begin() + long(i) + 4, [](char c) { return c >= '0' && c <= '9'; })) annee = std::max(annee, std::stoi(e.substr(i, 4))); if (annee < m_.D.conteneurs.depuis) return;   // rien avant leur époque
  for (size_t s = 0; s < m_.structures.size(); ++s) if (m_.structures[s].etat < 2 && m_.structures[s].c.faction >= 0 && *roleDe(m_.structures[s].c.role)) mur(int(s));
  for (size_t s = 0; s < m_.structures.size(); ++s) if (m_.structures[s].c.butin && m_.structures[s].c.role == Role::Residentiel && m_.structures[s].interieur >= 0 && m_.structures[s].c.faction < 0) mur(int(s));   // maison qui vaut le détour
  size_t planques = 0; for (size_t s = 0; s < m_.structures.size() && planques < PLANQUES_MAX; ++s) { const Structure& t = m_.structures[s]; if (t.c.role == Role::Residentiel && !t.c.butin && t.interieur >= 0 && part(hache(t.c.x, t.c.z, 90)) < PLANQUE) { const size_t n = C.size(); mur(int(s)); planques += C.size() > n; } }
}

// ---- chaque tick : couvercles, conteneur porté, conteneurs en route
void Conteneurs::tick(double dt) {
  if (C.empty()) return; const Unite& u = m_.unites[size_t(m_.joueur)]; if (porte >= 0 && (!Monde::vivantU(u) || u.vehicule >= 0 || u.couche)) lacher();
  const bool sol = m_.ticks % 20 == 0; for (Unite& q : m_.unites) if (q.charge >= 0 && (!Monde::vivantU(q) || q.macro || q.vehicule >= 0 || q.cac.geste || q.renverse > 0)) tomber(q);   // porteur tué, bousculé, ou trop loin du joueur pour être suivi en détail
  for (Conteneur& c : C) { if (c.ou == Lieu::Perdu) continue; const float v = float(dt) / (cfg(c).archetype == Archetype::SafeVault ? OUVRE_COFFRE_S : OUVRE_S); c.ouverture = c.ouvert ? std::min(1.f, c.ouverture + v) : std::max(0.f, c.ouverture - v);
    if (c.ou == Lieu::Sol) { if (sol) { c.y = m_.sol(c.x, c.z, c.y); if (c.structure >= 0 && !c.joueur && !c.vole && m_.structures[size_t(c.structure)].c.faction >= 0) c.faction = m_.structures[size_t(c.structure)].c.faction; if (c.dedans && c.structure >= 0 && m_.structures[size_t(c.structure)].etat == 2) c.ou = Lieu::Perdu; } }   // un bâtiment pris l'est avec ses caisses ; détruit, il les ensevelit
    else if (c.ou == Lieu::Porte) { const Unite& p = c.porteur >= 0 ? m_.unites[size_t(c.porteur)] : u; const double d = cfg(c).l * 0.5 + 0.28; c.x = p.x + dsin(p.lacet) * d; c.z = p.z + dcos(p.lacet) * d; c.y = p.y + std::max(0.15, 0.95 - cfg(c).h * 0.6); c.lacet = p.lacet + (c.envers ? 0.f : 3.14159265f); }
    else if (size_t(c.vehicule) >= m_.parc->V.size() || m_.parc->V[size_t(c.vehicule)].epave) c.ou = Lieu::Perdu; else { V3 p; placer(c, p, c.lacet); c.x = p.x; c.y = p.y; c.z = p.z; } }
}
void Conteneurs::lacher() { if (porte < 0) return; const Unite& u = m_.unites[size_t(m_.joueur)]; Conteneur& c = C[size_t(porte)]; porte = -1; c.ou = Lieu::Sol; double x, z; if (!deposable(u, c, x, z)) { x = u.x; z = u.z; } c.x = x; c.z = z; c.y = m_.sol(x, z, u.y); int s = 0; const Interieur* r = m_.interieurDe(x, z, s); c.dedans = r; c.structure = r ? r->structure : -1; evenement(c, "lache"); }
void Conteneurs::repousser(double& x, double& z, double y, double rayon) const {
  for (const Conteneur& c : C) { if (c.ou != Lieu::Sol || std::fabs(c.x - x) > 1.6 || std::fabs(c.z - z) > 1.6 || std::fabs(c.y - y) > 1.2) continue; const ConteneurCfg& f = cfg(c); if (f.h < 0.27) continue;   // une boîte de munitions s'enjambe
    const double s = dsin(c.lacet), q = dcos(c.lacet), hx = f.L * 0.5 + rayon, hz = f.l * 0.5 + rayon; double lx = (x - c.x) * q - (z - c.z) * s, lz = (x - c.x) * s + (z - c.z) * q; if (std::fabs(lx) >= hx || std::fabs(lz) >= hz) continue;
    if (hz - lz < std::min(hx - std::fabs(lx), 0.45)) lz = hz; else if (hx - std::fabs(lx) < hz + lz) lx = lx < 0 ? -hx : hx; else lz = c.dedans ? hz : -hz;   // vers l'avant de préférence : derrière, il y a souvent un mur
    x = c.x + lx * q + lz * s; z = c.z - lx * s + lz * q; }
}

// ---- véhicules
// Les conteneurs se rangent en lignes, de la cabine vers l'arrière, en travers s'ils tiennent. `plus` : un de plus à essayer ; `cherche` : celui dont on veut la place (−1 : `plus`), dans le repère du véhicule.
bool Conteneurs::rangees(const Vehicule& v, const Conteneur* plus, int cherche, V3* ou, float* lacet, const char** refus) const {
  const VehiculeCfg& c = m_.parc->cfg(v); const bool benne = ouverte(c); const auto dire = [&](const char* r) { if (refus) *refus = r; return false; };
  if (c.genre == Genre::DeuxRoues || c.genre == Genre::Affut || v.rangement.max_cargo_kg <= 0) return dire("rien ne s'y charge");
  double z1 = c.zAvant; for (const V3& s : c.sieges) { z1 = std::min(z1, s.z); if (benne) break; } z1 -= benne ? 0.7 : 0.45; if (c.sieges.empty()) z1 = c.zAvant - 0.2; const double z0 = c.zArriere + 0.08; z1 = std::max(z1, z0 + 0.75); const double larg = c.l - 0.24, haut = benne ? 3 : c.h > 1.7 ? 1.2 : 0.55;
  double sol = benne && c.sieges.size() > 2 ? c.sieges[2].y - 0.42 : benne ? std::max(0.55, c.garde + 0.35) : c.garde + 0.36; for (const Soute& s : c.soutes) if (!s.fixe && s.acces.z < 0 && !s.ancres.empty()) { sol = 9; for (const Ancre& a : s.ancres) sol = std::min(sol, a.p.y - 0.01); break; }   // plancher MESURÉ sur le modèle (outils/blender/coffres.py) ; sinon DÉDUIT
  double z = z1, x = -larg / 2, fond = 0; const auto met = [&](const Conteneur& k, V3& p, float& la) { const ConteneurCfg& f = cfg(k); const bool travers = f.L <= larg; const double a = travers ? f.L : f.l, b = travers ? f.l : f.L; if (a > larg) return dire("trop large"); if (f.h > haut) return dire("trop haut pour ce coffre"); if (x + a > larg / 2 + 1e-6) { z -= fond + 0.03; x = -larg / 2; fond = 0; }
    if (z - b < z0) return dire("plus de place dans ce coffre"); p = {x + a / 2, sol, z - b / 2}; la = travers ? 3.14159265f : -1.5707963f; x += a + 0.03; fond = std::max(fond, b); return true; };
  for (const Conteneur& k : C) if (k.ou == Lieu::Coffre && k.vehicule == v.id) { V3 p; float la; if (!met(k, p, la)) p = {0, sol, z0 + 0.4}, la = 0; if (k.id == cherche) { *ou = p; *lacet = la; return true; } }
  if (!plus) return false; if (v.rangement.current_cargo_kg + masse(*plus) > v.rangement.max_cargo_kg) return dire("trop lourd pour ce véhicule"); V3 p; float la; if (!met(*plus, p, la)) return false; if (ou) *ou = p; if (lacet) *lacet = la; return true;
}
bool Conteneurs::siegePris(int v, int s) const { for (const Conteneur& c : C) if (c.ou == Lieu::Siege && c.vehicule == v && (c.sieges >> s & 1)) return true; return false; }
uint32_t Conteneurs::banquette(const Vehicule& v, const Conteneur& c, const Unite& u, const char** refus) const {   // un siège passager pour les petits, toute la banquette arrière pour les longs ; jamais la place du conducteur
  const VehiculeCfg& f = m_.parc->cfg(v); const ConteneurCfg& k = cfg(c); const bool benne = ouverte(f); if (f.genre == Genre::DeuxRoues || f.genre == Genre::Affut || f.sieges.size() < 2) { *refus = "pas de siège passager"; return 0; } if (k.h > 0.8 || k.l > 0.75) { *refus = "trop gros pour un siège"; return 0; }
  const auto libre = [&](size_t s) { return s > 0 && s < f.sieges.size() && s < v.occupants.size() && v.occupants[s] < 0 && !(s < 4 && v.rangement.seat_weapons[s].weapon_id >= 0) && !siegePris(v.id, int(s)); }; uint32_t mieux = 0; double bd = 1e30;
  for (size_t s = 1; s < f.sieges.size() && s < 32; ++s) { if (benne && std::fabs(f.sieges[s].z - f.sieges[0].z) > 0.4) continue; uint32_t bits = 1u << s; bool ok = libre(s); if (k.L > 0.62) { if (std::fabs(f.sieges[s].z - f.sieges[0].z) < 0.3 || k.L > f.l - 0.2) continue; for (size_t t = 1; t < f.sieges.size() && t < 32; ++t) if (std::fabs(f.sieges[t].z - f.sieges[s].z) < 0.15) { bits |= 1u << t; ok = ok && libre(t); } if (!(bits & (bits - 1))) continue; }
    if (!ok) continue; const V3 p = m_.parc->siege(v, int(s)); const double d = dhypot(p.x - u.x, p.z - u.z); if (d < bd) { bd = d; mieux = bits; } }
  if (!mieux) *refus = k.L > 0.62 ? "il faut une banquette arrière libre" : "aucun siège libre"; return mieux;
}
void Conteneurs::placer(const Conteneur& c, V3& p, float& lacet) const {
  const Vehicule& v = m_.parc->V[size_t(c.vehicule)]; const Axes A = axesDe(v); V3 l; float la = 0; if (c.ou == Lieu::Coffre) rangees(v, nullptr, c.id, &l, &la, nullptr);
  else { int n = 0; const auto& S = m_.parc->cfg(v).sieges; for (size_t s = 0; s < S.size() && s < 32; ++s) if (c.sieges >> s & 1) { l += S[s]; ++n; } l = l * (1.0 / std::max(1, n)); l.y -= 0.12; la = 0; }
  p = m_.parc->origine(v) + A.versMonde(l); lacet = float(datan2(A.a.x, A.a.z)) + la;
}
// Où se fait le geste de charger ou de décharger : la caisse passe par le bord du coffre, de la benne ou de la portière, en face de sa place.
bool Conteneurs::depot(const Unite& u, Depot& d) const {
  float s = 0; int i = -1; const float g = geste(u, i, &s); if (g == 0 || !m_.parc) return false; const Conteneur& c = C[size_t(i)]; const bool sort = g > 0; int k = -1, genre = 0;
  if (sort) { if (c.ou != Lieu::Coffre && c.ou != Lieu::Siege) return false; k = c.vehicule; genre = c.ou == Lieu::Coffre ? 1 : 2; }
  else if (u.humain) { const int op = m_.sac.quoi & 15; if (op != Charger && op != Asseoir) return false; k = m_.parc->proche(u, 3.5); genre = op == Charger ? 1 : 2; } else { k = affaires[size_t(u.id)].vehicule; genre = 1; }
  if (k < 0 || size_t(k) >= m_.parc->V.size() || m_.parc->V[size_t(k)].epave) return false; const Vehicule& v = m_.parc->V[size_t(k)]; const VehiculeCfg& f = m_.parc->cfg(v); const Axes A = axesDe(v); const V3 o = m_.parc->origine(v); const double prof = cfg(c).l; V3 l, p;
  if (genre == 1) { float la = 0; if (!rangees(v, sort ? nullptr : &c, sort ? c.id : -1, &l, &la, nullptr)) return false; const double x = std::clamp(l.x, -f.l * 0.5 + 0.3, f.l * 0.5 - 0.3); p = {x, 0, f.zArriere - 0.5}; l = {x, l.y, std::min(l.z, f.zArriere + 0.1 + prof * 0.5)}; d.cap = float(datan2(A.a.x, A.a.z)); }
  else { const char* r = ""; const uint32_t b = sort ? c.sieges : banquette(v, c, u, &r); if (!b) return false; int n = 0; for (size_t q = 0; q < f.sieges.size() && q < 32; ++q) if (b >> q & 1) { l += f.sieges[q]; ++n; } l = l * (1.0 / std::max(1, n)); const double cote = A.versLocal(V3{u.x, u.y, u.z} - o).x < 0 ? -1 : 1; p = {cote * (f.l * 0.5 + 0.5), 0, l.z}; l = {cote * std::max(std::fabs(l.x), f.l * 0.5 - 0.1 - prof * 0.5), l.y - 0.12, l.z}; d.cap = float(datan2(-cote * A.g.x, -cote * A.g.z)); }
  d.genre = genre; d.bord = o + A.versMonde(l); d.poste = o + A.versMonde(p); return true;
}
float Conteneurs::appreter(const Unite& u, const Conteneur& c) {
  if (size_t(u.id) >= apprets.size()) apprets.resize(size_t(u.id) + 1); Appret& a = apprets[size_t(u.id)]; a = {0, u.x, u.z, u.lacet, c.ou == Lieu::Sol}; const Arme& w = m_.D.armes[size_t(u.arme) % m_.D.armes.size()];
  if (w.id != "mains_nues") { const bool vite = u.humain && !w.poing && (m_.sac.l.weapons[size_t(m_.sac.main)].attachments.flags & 8); a.t = 0.85f * m_.dureeChange(u, u.arme, w.poing ? wr::anim::HOLSTER_S : wr::anim::SLING_S) * (vite ? 0.75f : 1.f); }   // la fin du geste, main gauche qui redescend, se fond dans le suivant
  if (!a.sol) return a.t;
  const double s = dsin(c.lacet), q = dcos(c.lacet), d = cfg(c).l * 0.5 + PRISE_M, pres = (u.x - c.x) * s + (u.z - c.z) * q < 0 ? -1 : 1; a.cap = float(datan2(c.x - u.x, c.z - u.z));   // devant une de ses grandes faces, la plus proche où l'on tient et où l'on peut aller
  const auto libre = [&](double x, double z, double x1, double z1, double plus) { const double n = dhypot(x1 - x, z1 - z); float t; int b; return n < 0.02 || !m_.physique || !m_.physique->raycast(float(x), float(c.y + 0.5), float(z), float((x1 - x) / n), 0, float((z1 - z) / n), float(n + plus), t, b); };
  for (double e : {pres, -pres}) { const double x = c.x + s * d * e, z = c.z + q * d * e; if (std::fabs(m_.sol(x, z, c.y) - c.y) > 0.3 || !libre(c.x, c.z, x, z, 0.25) || !libre(u.x, u.z, x, z, 0)) continue; a.x = x; a.z = z; a.cap = float(datan2(-s * e, -q * e)); break; }
  return a.t = std::min(2.5f, std::max(a.t, float(0.3 + 1.2 * dhypot(a.x - u.x, a.z - u.z) + 0.25 * std::fabs(std::remainder(double(a.cap - u.lacet), 6.283185307179586)))));
}
bool Conteneurs::approcher(Unite& u, double dt) {
  int i = -1; float duree = 0; if (const float g = geste(u, i, &duree); g > 0 && i >= 0 && C[size_t(i)].ou == Lieu::Sol && size_t(u.id) < apprets.size() && apprets[size_t(u.id)].sol) {   // ce qui reste du chemin se parcourt en cloche : il part doucement, il arrive doucement
    const Appret& a = apprets[size_t(u.id)]; const float t = u.humain ? m_.sac.duree - m_.sac.t : affaires[size_t(u.id)].t, s0 = a.t > 0 ? wr::anim::minimum_jerk(t / a.t) : 1.f, s1 = a.t > 0 ? wr::anim::minimum_jerk((t + float(dt)) / a.t) : 1.f; const double k = s0 < 0.999f ? double((s1 - s0) / (1 - s0)) : 1, x = a.x - u.x, z = a.z - u.z, n = dhypot(x, z), v = g > APPRET || n < 0.01 ? 0 : std::min(2.2, n * k / dt) / n;
    deplacer(m_, u, float(x * v), float(z * v), dt); u.lacet = float(u.lacet + std::remainder(a.cap - u.lacet, 6.2831853f) * k); u.tangage = 0; return true; }
  Depot d; if (!depot(u, d)) return false; const double x = d.poste.x - u.x, z = d.poste.z - u.z, n = dhypot(x, z), v = n < 0.03 ? 0 : std::min(1.3, n * 5) / n; deplacer(m_, u, float(x * v), float(z * v), dt);
  u.lacet = float(u.lacet + std::remainder(d.cap - u.lacet, 6.2831853f) * std::min(1.0, dt * 7)); u.tangage = 0; return true;
}
bool Conteneurs::derriere(const Vehicule& v, const Unite& u) const { const VehiculeCfg& c = m_.parc->cfg(v); const V3 l = axesDe(v).versLocal(V3{u.x, u.y, u.z} - v.p); return l.z < c.zArriere + 0.6; }
void Conteneurs::perdus(int v) { for (Conteneur& c : C) if (c.vehicule == v && (c.ou == Lieu::Coffre || c.ou == Lieu::Siege)) c.ou = Lieu::Perdu; }
bool Conteneurs::fouille(int v, bool vue) const {
  for (const Conteneur& c : C) { if (c.vehicule != v || (c.ou != Lieu::Coffre && c.ou != Lieu::Siege) || (vue && (c.ou != Lieu::Siege || !visible(c)))) continue;
    for (const Case& q : c.cases) if (q.genre == 1) return true; else if (q.genre == 2) { const std::string& e = m_.D.conteneurs.objets[size_t(q.quoi)].effet; if (e == "grenade" || e == "roquette" || e == "Powder" || e == "SmokeGrenade" || e.rfind("AmmoBox", 0) == 0) return true; } }
  return false;
}

// ---- gestes du joueur
bool Conteneurs::atteignable(const Conteneur& c, const Unite& u) const {
  if (c.ou != Lieu::Sol || std::fabs(c.y - u.y) > 1.2 || std::fabs(c.x - u.x) > 3 || std::fabs(c.z - u.z) > 3) return false; const ConteneurCfg& f = cfg(c); const double s = dsin(c.lacet), q = dcos(c.lacet), lx = (u.x - c.x) * q - (u.z - c.z) * s, lz = (u.x - c.x) * s + (u.z - c.z) * q;
  if (dhypot(std::max(0.0, std::fabs(lx) - f.L * 0.5), std::max(0.0, std::fabs(lz) - f.l * 0.5)) > PORTEE) return false; int a = -1, b = -1; const Interieur *i = m_.interieurDe(u.x, u.z, a, u.y), *j = m_.interieurDe(c.x, c.z, b, c.y); return i == j && a == b;   // pas à travers un mur
}
int Conteneurs::vise(const Unite& u, int* uneCase) const {
  if (uneCase) *uneCase = -1; const auto& e = m_.entree; const V3 o{e.camX, e.camY, e.camZ}, d{dsin(e.lacetCam) * dcos(e.tangageCam), dsin(e.tangageCam), dcos(e.lacetCam) * dcos(e.tangageCam)}; const auto ecart = [&](const V3& p) { const V3 q = p - o; const double t = pt(q, d); const V3 r = q - d * t; return std::sqrt(pt(r, r)) + (t < 0 ? 5 : 0); };
  int k = -1; double bd = 1e30; for (const Conteneur& c : C) if (atteignable(c, u)) { const double b = dhypot(c.x - u.x, c.z - u.z) + 0.8 * ecart({c.x, c.y + cfg(c).h * 0.6, c.z}); if (b < bd) { bd = b; k = c.id; } } if (k < 0 || !uneCase) return k;
  const Conteneur& c = C[size_t(k)]; if (!visible(c) || (cfg(c).archetype != Archetype::OpenShelfOrRack && c.ouverture < 0.6f)) return k; bd = 1e30; for (size_t i = 0; i < cfg(c).ancres.size() && i < size_t(NB_CASES); ++i) if (c.cases[i].genre) { const double b = ecart(ancre(c, int(i))); if (b < bd) { bd = b; *uneCase = int(i); } } return k;
}
bool Conteneurs::tache(int op, int c, int k, float duree) { return m_.commencerTache(5, op + 16 * (k + 8 * c), duree); }
void Conteneurs::surprendre(const Conteneur& c) {   // agent sous couverture qui fouille chez les autres, sous les yeux d'un garde
  const Unite& u = m_.unites[size_t(m_.joueur)]; if (m_.statut == Statut::Commandant || c.faction < 0 || c.faction == u.faction || m_.suspicion >= 1) return; for (const Unite& g : m_.unites) if (Monde::vivantU(g) && !g.humain && g.faction == c.faction && dhypot(g.x - u.x, g.z - u.z) < 20) { m_.suspicion = std::min(0.99f, m_.suspicion + 0.3f); return; }
}
bool Conteneurs::ouvrir() {
  Unite& u = m_.unites[size_t(m_.joueur)]; if (m_.mode == Mode::Strategique || porte >= 0 || u.vehicule >= 0 || !m_.mainsLibres(u)) return false; const int k = vise(u, nullptr); if (k < 0) return false; Conteneur& c = C[size_t(k)]; const Archetype a = cfg(c).archetype; if (a == Archetype::OpenShelfOrRack) return false;
  if (a == Archetype::SafeVault && !c.ouvert && !c.force) { if (c.faction >= 0 && (c.faction == u.faction || (m_.strat && m_.strat->allies(u.faction, c.faction)))) c.force = true; else { surprendre(c); return tache(Forcer, k, 0, FORCE_S); } }
  c.ouvert = !c.ouvert; if (c.ouvert) surprendre(c); evenement(c, c.ouvert ? "ouvre" : "ferme"); return true;
}
bool Conteneurs::prendre() {
  Unite& u = m_.unites[size_t(m_.joueur)]; if (m_.mode == Mode::Strategique || porte >= 0 || u.vehicule >= 0 || !m_.mainsLibres(u)) return false; int q = -1; const int k = vise(u, &q); if (k < 0 || q < 0) return false; const Conteneur& c = C[size_t(k)];
  if (c.cases[size_t(q)].genre == 2) { const std::string& e = m_.D.conteneurs.objets[size_t(c.cases[size_t(q)].quoi)].effet; if (e == "decor" || e == "objet") return m_.refuserSac("rien d'utile là"); } return tache(Prendre, k, q, c.cases[size_t(q)].genre == 1 && cfg(c).archetype != Archetype::OpenShelfOrRack ? 1.2f : 0.7f);
}
int Conteneurs::place(const Conteneur& c, const Arme& a) const {   // une ancre libre faite pour cette arme
  const auto va = [&](const std::string& g) { return a.poing ? g == "arme de poing" || g == "divers" || g == "precieux" : a.id.rfind("rpg", 0) == 0 ? g == "lanceur" : g == "arme longue"; };
  for (size_t i = 0; i < cfg(c).ancres.size() && i < size_t(NB_CASES); ++i) if (!c.cases[i].genre && va(cfg(c).ancres[i].genre)) return int(i); return -1;
}
bool Conteneurs::deposer() {
  Unite& u = m_.unites[size_t(m_.joueur)]; if (m_.mode == Mode::Strategique || porte >= 0 || u.vehicule >= 0 || !m_.mainsLibres(u)) return false; const int k = vise(u, nullptr); if (k < 0) return false; const Conteneur& c = C[size_t(k)]; const Arme& a = m_.D.armes[size_t(u.arme) % m_.D.armes.size()]; if (a.id == "mains_nues") return m_.refuserSac("rien en main"); { int n = 0; for (int e = 0; e < 3; ++e) n += e != m_.sac.main && m_.sac.l.weapons[size_t(e)].weapon_id >= 0; if (!n && m_.D.armes[size_t(m_.D.arme("mains_nues"))].id != "mains_nues") return m_.refuserSac("gardez au moins une arme"); } if (cfg(c).archetype != Archetype::OpenShelfOrRack && c.ouverture < 0.6f) return m_.refuserSac("ouvrez-le d'abord");
  if (const int i = place(c, a); i >= 0) return tache(Deposer, k, i, 0.9f); return m_.refuserSac("pas de place pour cette arme");
}
bool Conteneurs::deposable(const Unite& u, const Conteneur& c, double& x, double& z) const {   // devant soi, sans traverser un mur
  const double d = cfg(c).l * 0.5 + POSE_M, s = dsin(u.lacet), q = dcos(u.lacet), bout = d + cfg(c).l * 0.5; x = u.x + s * d; z = u.z + q * d; float t; int b; for (double e : {-0.4, 0.0, 0.4}) { const double w = e * cfg(c).L; if (m_.physique && m_.physique->raycast(float(u.x + q * w), float(u.y + 0.35), float(u.z - s * w), float(s), 0, float(q), float(bout), t, b)) return false; }
  if (std::fabs(m_.sol(x, z, u.y) - u.y) > 0.6 || m_.sol(x, z, u.y) < m_.D.scenario.niveauEau) return false; for (const Conteneur& o : C) if (o.id != c.id && o.ou == Lieu::Sol && std::fabs(o.y - u.y) < 1 && dhypot(o.x - x, o.z - z) < (cfg(o).l + cfg(c).l) * 0.5) return false; return true;
}
bool Conteneurs::porter() {
  Unite& u = m_.unites[size_t(m_.joueur)]; if (m_.mode == Mode::Strategique || u.vehicule >= 0 || !Monde::vivantU(u) || m_.sac.t > 0) return false; const int kv = m_.parc ? m_.parc->proche(u, 1.7) : -1; Vehicule* v = kv >= 0 && !m_.parc->V[size_t(kv)].epave ? &m_.parc->V[size_t(kv)] : nullptr; const char* r = "pas la place ici";
  const auto roule = [&] { return dhypot(v->v.x, v->v.z) > 0.6; }; const auto coffre = [&] { v->ouvertes |= 1u << Coffre; v->porteT = 3; v->coffreT = 0; }; const auto portiere = [&](uint32_t bits, float s) { int k = 0; while (k < 31 && !(bits >> k & 1)) ++k; v->porteSiege = k; v->porteT = s + 0.4f; };
  if (porte >= 0) { const int k = porte; const Conteneur& c = C[size_t(k)]; if (!v) { double x, z; if (!deposable(u, c, x, z)) return m_.refuserSac(r); return tache(Poser, k, 0, dureePose(masse(c))); } if (roule()) return m_.refuserSac("il roule encore");
    if (derriere(*v, u)) { if (!rangees(*v, &c, -1, nullptr, nullptr, &r)) return m_.refuserSac(r); coffre(); return tache(Charger, k, 0, dureeCharge(masse(c))); } const uint32_t b = banquette(*v, c, u, &r); if (!b) return m_.refuserSac(r); portiere(b, dureeCharge(masse(c))); return tache(Asseoir, k, 0, dureeCharge(masse(c))); }
  if (!m_.mainsLibres(u)) return false; const int k = vise(u, nullptr);
  if (k >= 0) { Conteneur& c = C[size_t(k)]; const float kg = masse(c); if (kg <= PORTABLE_KG && cfg(c).h < 1) { surprendre(c); return tache(Soulever, k, 0, appreter(u, c) + dureePrise(kg)); }
    if (!v) { int proche = m_.parc ? m_.parc->proche(u, 3.5) : -1; if (proche >= 0 && !m_.parc->V[size_t(proche)].epave) v = &m_.parc->V[size_t(proche)]; } if (!v) return m_.refuserSac(cfg(c).h < 1 && cfg(c).masse < PORTABLE_KG ? "trop lourd : videz-le, ou approchez un véhicule" : "trop lourd : approchez un véhicule"); if (roule()) return m_.refuserSac("il roule encore");   // un coffre-fort se fait glisser jusqu'au plateau
    if (!rangees(*v, &c, -1, nullptr, nullptr, &r)) return m_.refuserSac(r); surprendre(c); coffre(); return tache(Charger, k, 1, TREUIL_S); }
  if (!v || roule()) return false; int pris = -1; const bool ar = derriere(*v, u); double bd = 1e30; for (const Conteneur& c : C) if (c.vehicule == v->id && c.ou == (ar ? Lieu::Coffre : Lieu::Siege)) { const double d = ar ? -double(c.id) * 1e-6 + dhypot(c.x - u.x, c.z - u.z) : dhypot(c.x - u.x, c.z - u.z); if (d < bd) { bd = d; pris = c.id; } }
  if (pris < 0) return false; const float kg = masse(C[size_t(pris)]); if (ar) coffre(); else portiere(C[size_t(pris)].sieges, dureeCharge(kg)); return tache(Decharger, pris, 0, kg > PORTABLE_KG || cfg(C[size_t(pris)]).h >= 1 ? TREUIL_S : appreter(u, C[size_t(pris)]) + dureeCharge(kg));
}
void Conteneurs::finir(int q) {
  const int op = q & 15, k = q >> 4 & 7, i = q >> 7; if (i < 0 || size_t(i) >= C.size()) return; Conteneur& c = C[size_t(i)]; Case& s = c.cases[size_t(std::min(k, NB_CASES - 1))]; Unite& u = m_.unites[size_t(m_.joueur)]; auto& S = m_.sac; const auto& K = m_.D.conteneurs; const int mains = m_.D.arme("mains_nues");
  const int kv = m_.parc ? m_.parc->proche(u, 3.5) : -1; Vehicule* v = kv >= 0 && !m_.parc->V[size_t(kv)].epave ? &m_.parc->V[size_t(kv)] : nullptr; const char* r = "le véhicule est reparti"; const auto auSol = [&](double x, double z) { c.ou = Lieu::Sol; c.vehicule = -1; c.sieges = 0; c.x = x; c.z = z; c.y = m_.sol(x, z, u.y); int a = 0; const Interieur* I = m_.interieurDe(x, z, a); c.dedans = I; c.structure = I ? I->structure : -1; };
  if (op == Forcer) { c.force = c.ouvert = true; evenement(c, "force"); return; }
  if (op == Soulever) { if (c.ou != Lieu::Sol) return; c.ouvert = false; c.envers = dcos(c.lacet - u.lacet) > 0; c.ou = Lieu::Porte; c.porteur = c.structure = -1; c.joueur = true; c.vole = c.pille = false; c.faction = u.faction; porte = i; m_.peser(); evenement(c, "porte"); return; }
  if (op == Poser) { double x, z; if (porte != i) return; if (!deposable(u, c, x, z)) { m_.refuserSac("pas la place ici"); return; } porte = -1; auSol(x, z); evenement(c, "pose"); return; }
  if (op == Charger || op == Asseoir) { if (c.ou != Lieu::Sol && porte != i) return; c.joueur = true; c.vole = c.pille = false; c.faction = u.faction;   // un voleur a pu passer avant
    if (!v) { m_.refuserSac(r); return; } if (op == Charger) { v->coffreT = REFERME_S; if (!rangees(*v, &c, -1, nullptr, nullptr, &r)) { m_.refuserSac(r); return; } v->rangement.current_cargo_kg += masse(c); c.ou = Lieu::Coffre; } else { const uint32_t b = banquette(*v, c, u, &r); if (!b) { m_.refuserSac(r); return; } c.ou = Lieu::Siege; c.sieges = b; }
    c.ouvert = false; c.vehicule = v->id; c.structure = -1; c.dedans = false; if (porte == i) porte = -1; evenement(c, op == Charger ? "charge" : "siege"); return; }
  if (op == Decharger) { if (!v || c.vehicule != v->id) { m_.refuserSac(r); return; } if (c.ou == Lieu::Coffre) { v->rangement.current_cargo_kg = std::max(0.f, v->rangement.current_cargo_kg - masse(c)); v->coffreT = REFERME_S; } c.vehicule = -1; c.sieges = 0;
    if (masse(c) <= PORTABLE_KG && cfg(c).h < 1) { c.ou = Lieu::Porte; c.envers = false; porte = i; } else { const Axes A = axesDe(*v); const V3 p = m_.parc->origine(*v) + A.a * (m_.parc->cfg(*v).zArriere - cfg(c).l * 0.5 - 0.35); auSol(p.x, p.z); c.lacet = float(datan2(-A.a.x, -A.a.z)); } evenement(c, "decharge"); return; }
  if (c.ou != Lieu::Sol) return; m_.ranger();
  if (op == Deposer) {
    WeaponRigSlot& w = S.l.weapons[size_t(S.main)]; if (s.genre || w.weapon_id < 0) return; s = {1, w.weapon_id, 1, 1, w.ammo_in_mag, S.reserve[size_t(S.main)], 1 - w.condition, S.amel[size_t(S.main)]}; w.weapon_id = -1; w.ammo_in_mag = 0; w.condition = 1; S.reserve[size_t(S.main)] = 0; S.enraye[size_t(S.main)] = false; S.amel[size_t(S.main)] = {}; evenement(c, "depose", m_.D.armes[size_t(s.quoi)].nom);
    int autre = -1; for (int e : {0, 1, 2}) if (S.l.weapons[size_t(e)].weapon_id >= 0) { autre = e; break; } if (autre >= 0) m_.sortir(autre); else { u.arme = mains; u.munitions = u.reserve = 0; u.enraye = false; u.usure = 0; u.amel = {}; } m_.peser(); return; }
  if (op != Prendre || !s.genre) return; surprendre(c);
  std::string nom; const int r2 = recevoir(s, c.origine, nom, true); if (r2) evenement(c, r2 == 3 ? "cartouches" : r2 == 2 ? "echange" : "prend", nom);
}
// Une case passe dans le sac du joueur. 0 : refusé, 1 : pris, 2 : échangé, 3 : cartouches seules. echanger : sans place libre, il laisse l'arme qu'il tient.
int Conteneurs::recevoir(Case& s, int source, std::string& nom, bool echanger) {
  Unite& u = m_.unites[size_t(m_.joueur)]; auto& S = m_.sac; const auto& K = m_.D.conteneurs;
  if (s.genre == 1) {
    const Arme& a = m_.D.armes[size_t(s.quoi)]; for (int e = 0; e < 3; ++e) if (S.l.weapons[size_t(e)].weapon_id == s.quoi) { if (s.munitions + s.reserve <= 0) { m_.refuserSac("vous avez déjà cette arme"); return 0; } S.reserve[size_t(e)] += s.munitions + s.reserve; if (e == S.main) u.reserve = S.reserve[size_t(e)]; s.munitions = s.reserve = 0; nom = a.nom; return 3; }   // la même : ses cartouches seulement
    const int e = a.poing ? 2 : S.l.weapons[0].weapon_id < 0 ? 0 : S.l.weapons[1].weapon_id < 0 ? 1 : S.main == 2 ? 1 : S.main; WeaponRigSlot& w = S.l.weapons[size_t(e)]; const bool echange = w.weapon_id >= 0; if (echange && !echanger) { m_.refuserSac("plus de place pour cette arme"); return 0; } const Case neuve = s;
    if (echange) s = {1, w.weapon_id, 1, 1, w.ammo_in_mag, S.reserve[size_t(e)], 1 - w.condition, S.amel[size_t(e)]}; else s = {}; w.weapon_id = neuve.quoi; w.ammo_in_mag = uint16_t(neuve.munitions); w.condition = 1 - neuve.usure; w.attachments = {}; S.reserve[size_t(e)] = neuve.reserve; S.enraye[size_t(e)] = false; S.amel[size_t(e)] = neuve.amel;
    if (e == S.main || m_.D.armes[size_t(u.arme)].id == "mains_nues") m_.sortir(e); m_.peser(); nom = a.nom; return echange ? 2 : 1; }
  const ObjetCfg& o = K.objets[size_t(s.quoi)]; const std::string& e = o.effet; int pris = 0;
  if (const ItemKind g = objetDe(e); g != ItemKind::Empty) { pris = store(S.l, g, o.pile.empty() ? s.n : 1); if (!pris) { m_.refuserSac("plus de place"); return 0; } }
  else if (e == "grenade") { if (u.grenades >= 6) { m_.refuserSac("assez de grenades"); return 0; } ++u.grenades; pris = s.n; }
  else if (e == "roquette") { int l = -1; for (int w = 0; w < 2; ++w) if (S.l.weapons[size_t(w)].weapon_id >= 0 && m_.D.armes[size_t(S.l.weapons[size_t(w)].weapon_id)].id == "rpg7") l = w; if (l < 0) { m_.refuserSac("il faut le lanceur"); return 0; } if (S.reserve[size_t(l)] >= 4) { m_.refuserSac("assez de roquettes"); return 0; } ++S.reserve[size_t(l)]; if (l == S.main) u.reserve = S.reserve[size_t(l)]; pris = s.n; }
  else if (e == "argent") { if (!m_.parc) return 0; m_.parc->bourse += s.n; pris = s.n; }
  else if (e == "renseignement") { devoiler(source); pris = s.n; }   // ses positions apparaissent sur la carte
  if (pris) { nom = o.nom; s.n -= pris; if (s.n <= 0) s = {}; } return pris > 0;
}
void Conteneurs::devoiler(int f) { for (const Structure& t : m_.structures) { if (t.c.faction != f || t.etat == 2 || !*roleDe(t.c.role)) continue; for (int a = 0; a < m_.n; ++a) for (int b = 0; b < m_.n; ++b) { const double x = -m_.taille * 0.5 + (b + 0.5) * m_.cell - t.c.x, z = -m_.taille * 0.5 + (a + 0.5) * m_.cell - t.c.z; if (x * x + z * z < 150.0 * 150) m_.connaissance[size_t(a) * size_t(m_.n) + size_t(b)] = 0; } } }
}  // namespace g1

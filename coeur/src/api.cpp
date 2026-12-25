// Interface C : recopie l'état du Monde dans des tableaux plats de float (relatifs à l'origine flottante) que l'hôte lit
// par pointeur — lecture directe côté bgfx.
#include "g1/api.h"
#include <nlohmann/json.hpp>
#include <wr/crafting.hpp>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <memory>
#include "g1/divisions.hpp"
#include "g1/ia_escouade.hpp"
#include "g1/monde.hpp"
#include "g1/strategie.hpp"

using namespace g1;
namespace {
Donnees g_d; std::unique_ptr<Monde> g_m; std::string g_err, g_warn, g_ev, g_tmp;
std::vector<float> b_unites, b_struct, b_murs, b_civils, b_proj, b_conv, b_routes, b_fac, b_rel, b_cell, b_heat, b_tuiles, b_etat(G1_TAILLE_ETAT), b_strates, b_decrets, b_esc, b_vise(3), b_sect, b_pist, b_zones, b_ponts, b_strat(7), b_div, b_iti, b_veh, b_cont, b_vdef, b_vroues, b_vfiche; std::string g_catalogue, g_marchandises, g_radios, g_conteneurs;
bool pret() { return g_m != nullptr; }
std::string echapper(const std::string& s) { std::string r; for (char c : s) { if (c == '"' || c == '\\') r += '\\'; r += c; } return r; }
}

extern "C" {
void* g1_alloc(int n) { return std::malloc(size_t(std::max(1, n))); }
void g1_free(void* p) { std::free(p); }

void g1_tenue_vehicule(const char* id, const char* json) { if (id && json) g1::fichesTenue()[id] = json; }
void g1_catalogue_vehicules(const char* json) { g_catalogue = json ? json : ""; }
void g1_catalogue_marchandises(const char* json) { g_marchandises = json ? json : ""; }
void g1_catalogue_radios(const char* json) { g_radios = json ? json : ""; }
void g1_catalogue_conteneurs(const char* json) { g_conteneurs = json ? json : ""; }
int g1_load(const char* mat, const char* armes, const char* scen, const char* reg) {
  g_m.reset();
  if (!chargerDonnees(g_d, mat, armes, scen, reg, g_err, g_catalogue.empty() ? nullptr : g_catalogue.c_str(), g_marchandises.empty() ? nullptr : g_marchandises.c_str(), g_radios.empty() ? nullptr : g_radios.c_str(), g_conteneurs.empty() ? nullptr : g_conteneurs.c_str())) return 0;
  g_m = std::make_unique<Monde>(g_d);
  g_warn = "["; for (size_t i = 0; i < g_d.avertissements.size(); ++i) g_warn += (i ? ",\"" : "\"") + echapper(g_d.avertissements[i]) + "\""; g_warn += "]";
  return 1;
}
const char* g1_error(void) { return g_err.c_str(); }
int g1_script(const char* src, const char* nom) { if (!pret()) return 0; return g_m->chargerScript(src ? src : "", nom ? nom : "scenario.lua", g_err) ? 1 : 0; }
const char* g1_script_nom(void) { return pret() ? g_m->D.scenario.script.c_str() : ""; }
const char* g1_narratif(void) { return pret() ? g_m->narratif.c_str() : ""; }
const char* g1_warnings(void) { return g_warn.c_str(); }
void g1_step(float dt) { if (pret()) g_m->avancer(dt); }
void g1_tick(void) { if (pret()) g_m->tick(); }
int g1_ticks(void) { return pret() ? int(g_m->ticks) : 0; }
float g1_avance(void) { return pret() ? float(std::clamp(g_m->accum / TICK, 0.0, 1.0)) : 0; }
void g1_input(float avant, float cote, float lacet, float tangage, float cx, float cy, float cz, unsigned b) {
  if (!pret()) return; auto& e = g_m->entree;
  e.avant = std::clamp(avant, -1.f, 1.f); e.cote = std::clamp(cote, -1.f, 1.f); e.lacetCam = lacet; e.tangageCam = std::clamp(tangage, -1.4f, 1.4f);
  e.camX = cx + g_m->origineX; e.camY = cy; e.camZ = cz + g_m->origineZ;
  e.sprint = b & 1; e.accroupi = b & 2; e.tir = b & 4; e.visee = b & 8; e.recharger = b & 16; e.grenade = b & 32; e.franchir = b & 64; e.cac = b & 128; e.couche = b & 256; e.frein = b & 512; e.klaxon = b & 1024;
}
void g1_mode(int m) { if (pret()) g_m->definirEchelle(Mode(std::clamp(m, 0, 2))); }
int g1_decret(int f, int d, int a) { return pret() && g_m->decreter(f, d, a != 0); }
void g1_budget(int f, int p, float v) { if (pret()) g_m->definirBudget(f, p, v); }
int g1_terraformer(int o, float x, float z, float r, float f, int dev) { return pret() && g_m->terraformer(o, x + g_m->origineX, z + g_m->origineZ, r, f, dev != 0); }
void g1_reponse_diplomatique(int a, int b, int accord, const char* t) { if (pret()) g_m->reponseDiplomatique(a, b, accord, t ? t : ""); }
int g1_heightmap16(const void* px, int n, float a, float b) { return pret() && g_m->chargerHeightmap16(static_cast<const uint16_t*>(px), n, a, b); }

int g1_terrain_n(void) { return pret() ? g_m->n : 0; }
float g1_terrain_cellule(void) { return pret() ? float(g_m->cell) : 0; }
float g1_terrain_taille(void) { return pret() ? float(g_m->taille) : 0; }
float g1_niveau_eau(void) { return pret() ? g_m->D.scenario.niveauEau : -1; }
int g1_terrain_revision(void) { return pret() ? g_m->revisionTerrain : 0; }
const float* g1_terrain_hauteurs(void) { return pret() ? g_m->h.data() : nullptr; }
const unsigned char* g1_splatmap(void) { return pret() ? g_m->splat.data() : nullptr; }
const float* g1_cellules(void) {
  if (!pret()) return nullptr; b_cell.resize(g_m->cellules.size() * 4);
  for (size_t i = 0; i < g_m->cellules.size(); ++i) { const Cellule& c = g_m->cellules[i]; float* o = &b_cell[i * 4]; o[0] = float(c.biome); o[1] = float(c.zone); o[2] = c.proprio; o[3] = c.ressource; }
  return b_cell.data();
}
const float* g1_heatmap(int t) {
  if (!pret()) return nullptr; const auto& C = g_m->cellules; b_heat.resize(C.size()); float mx = 1e-6f;
  for (size_t i = 0; i < C.size(); ++i) {
    const Cellule& c = C[i]; float v = 0;
    switch (t) { case HPib: v = c.pib; break; case HChomage: v = c.chomage; break; case HPollution: v = c.pollution; break; case HDensite: v = c.densite; break;
      case HRessource: v = c.ressource; break; case HControle: v = c.proprio == g_m->D.scenario.factionJoueur ? 1.f : c.proprio < 0 ? 0.5f : 0.f; break;
      case HIncertitude: v = std::min(1.f, g_m->connaissance[i] / 24.f); break;
      case HMoral: v = g_m->strat->secteurs[g_m->strat->carte[i]].s.morale; break; case HRavitaillement: v = g_m->strat->secteurs[g_m->strat->carte[i]].s.supply_level; break; default: break; }
    b_heat[i] = v; if (t != HControle && t != HIncertitude && t != HChomage && t != HMoral && t != HRavitaillement) mx = std::max(mx, v);
  }
  if (t != HControle && t != HIncertitude && t != HChomage && t != HMoral && t != HRavitaillement) for (auto& v : b_heat) v /= mx;
  return b_heat.data();
}

int g1_structures_count(void) { return pret() ? int(g_m->structures.size()) : 0; }
const float* g1_structures(void) {
  if (!pret()) return nullptr; const auto& S = g_m->structures; b_struct.resize(S.size() * G1_STRIDE_STRUCTURE);
  for (size_t i = 0; i < S.size(); ++i) {
    const Structure& s = S[i]; float* o = &b_struct[i * G1_STRIDE_STRUCTURE];
    o[0] = float(s.c.x - g_m->origineX); o[1] = float(s.y); o[2] = float(s.c.z - g_m->origineZ); o[3] = s.c.l; o[4] = s.c.h; o[5] = s.c.p; o[6] = s.c.lacet;
    o[7] = s.etat; o[8] = float(s.c.role); o[9] = s.pvMax > 0 ? s.pv / s.pvMax : 0; o[10] = float(s.c.faction); o[11] = float(s.c.materiau); o[12] = s.chaleur; o[13] = s.interieur >= 0 && s.etat != 2 ? g_m->interieurs[size_t(s.interieur)].plafond : 0;
    if (s.provisoire && s.etat == 2) { const float f = s.pv / s.pvMax, d = (1 - f) * s.c.p * 0.5f; o[0] -= float(dsin(s.c.lacet)) * d; o[2] -= float(dcos(s.c.lacet)) * d; o[5] = s.c.p * f; o[7] = 0; }   // en chantier : le tablier avance depuis la rive ; retiré : longueur nulle
  }
  return b_struct.data();
}
int g1_civils_count(void) { return pret() ? int(g_m->civils.size()) : 0; }
static void lance(const Unite& u, float* o) { o[0] = u.proj.genre; o[1] = u.proj.t; o[2] = u.proj.duree; o[3] = u.proj.haut; o[4] = u.proj.cap; }
static void coupDe(const Unite& u, float* o) { const auto& c = u.coup; const bool dit = c.mou || (u.etat != EtatUnite::Mort && int64_t(g_m->ticks) - c.tick < 4); o[0] = dit ? c.nature : 0.f; o[1] = c.partie; o[2] = c.x; o[3] = c.y; o[4] = c.z; o[5] = c.dx; o[6] = c.dy; o[7] = c.dz; o[8] = u.proj.genre == 1 ? u.proj.v : c.force; }
const float* g1_civils(void) {
  if (!pret() || !g_m->ia) return nullptr; b_civils.resize(g_m->civils.size() * G1_STRIDE_CIVIL);
  for (size_t i = 0; i < g_m->civils.size(); ++i) { const Unite& u = g_m->civils[i]; float* o = &b_civils[i * G1_STRIDE_CIVIL]; o[0] = float(u.x - g_m->origineX); o[1] = float(u.y); o[2] = float(u.z - g_m->origineZ); o[3] = u.lacet; o[4] = std::sqrt(u.vx * u.vx + u.vz * u.vz); o[5] = u.etat == EtatUnite::Mort ? 4.f : float(g_m->ia->F.C[i].etat); o[6] = u.chaleur; lance(u, o + 7); coupDe(u, o + 12); const auto& c = g_m->ia->F.C[i]; o[21] = float(c.mains); o[22] = u.jambe; o[23] = c.panique; }
  return b_civils.data();
}
int g1_armes_sol_count(void) { return pret() ? int(g_m->armesSol.size()) : 0; }
const float* g1_armes_sol(void) {
  static std::vector<float> B; if (!pret()) return nullptr; B.resize(g_m->armesSol.size() * G1_STRIDE_ARME_SOL); for (size_t i = 0; i < g_m->armesSol.size(); ++i) { const ArmeSol& a = g_m->armesSol[i]; float* o = &B[i * G1_STRIDE_ARME_SOL]; o[0] = float(a.id); o[1] = float(a.x - g_m->origineX); o[2] = float(a.y); o[3] = float(a.z - g_m->origineZ); o[4] = a.cap; o[5] = float(a.arme); o[6] = std::clamp(float(a.munitions) / float(std::max(1, g_m->D.armes[size_t(a.arme)].chargeur)), 0.f, 1.f); o[7] = float(a.qui); o[8] = float(double(g_m->ticks - a.tick) * TICK); o[9] = a.usure; o[10] = g_m->poidsArme(a.arme); }
  return B.data();
}
int g1_murs_count(void) { return pret() ? int(g_m->proprietaires.size()) : 0; }
const float* g1_murs(void) {   // bâtiment détruit : dimensions nulles
  if (!pret()) return nullptr; const size_t n = g_m->structures.size(), N = g_m->proprietaires.size(); b_murs.resize(N * G1_STRIDE_MUR);
  size_t j = 0, kp = 0; for (const Interieur& r : g_m->interieurs) { for (const Pan& p : r.murs) if (j < N) { b_murs[j * G1_STRIDE_MUR + 9] = p.sol ? 1.f : std::min(p.hx, p.hz) < 0.1f ? 2.f : 0.f; b_murs[j++ * G1_STRIDE_MUR + 10] = p.y0; }
    for (; kp < g_m->portes.size() && &g_m->interieurs[size_t(g_m->portes[kp].interieur)] == &r; ++kp) for (int g = 0; g < 2 && j < N; ++g) { b_murs[j * G1_STRIDE_MUR + 9] = 0; b_murs[j++ * G1_STRIDE_MUR + 10] = r.portes[size_t(g_m->portes[kp].passage)].y; } }
  for (size_t i = 0; i < N; ++i) { const Boite& b = g_m->boites[n + i]; float* o = &b_murs[i * G1_STRIDE_MUR]; const int s = g_m->proprietaires[i]; const float k = b.active ? 2.f : 0.f; o[0] = float(b.cx - g_m->origineX); o[1] = b.cy; o[2] = float(b.cz - g_m->origineZ); o[3] = b.hx * k; o[4] = b.hy * k; o[5] = b.hz * k; o[6] = b.lacet; o[7] = float(g_m->structures[size_t(s)].c.materiau); o[8] = float(s); }
  for (const Porte& p : g_m->portes) if (p.boite >= 0) for (int g = 0; g < 2; ++g) b_murs[(size_t(p.boite + g) - n) * G1_STRIDE_MUR + 7] = -1;
  return b_murs.data();
}
int g1_marches(float x, float y, float z, float* o) { return pret() ? g_m->marchesDe(x + g_m->origineX, z + g_m->origineZ, y, o) : 0; }
int g1_cac_autre(int i) { return pret() && i >= 0 && size_t(i) < g_m->unites.size() && g_m->unites[size_t(i)].cac.geste ? g_m->unites[size_t(i)].cac.autre : -1; }
float g1_canon_libre(int i) { return pret() && i >= 0 && size_t(i) < g_m->unites.size() ? g_m->libreDevant(g_m->unites[size_t(i)]) : 2.6f; }
float g1_libre(float x0, float y0, float z0, float x1, float y1, float z1) {
  if (!pret() || !g_m->physique) return 1; const float dx = x1 - x0, dy = y1 - y0, dz = z1 - z0, l = std::sqrt(dx * dx + dy * dy + dz * dz); float d; int b; if (l < 1e-4f) return 1;
  return g_m->physique->raycast(float(x0 + g_m->origineX), y0, float(z0 + g_m->origineZ), dx, dy, dz, l, d, b) ? d / l : 1.f;
}
static int portee(const Monde::Sac& s) { if (s.t > 0 && !s.objet && !s.tache && s.arme >= 0) return s.l.weapons[size_t(s.arme)].weapon_id; for (int k : {0, 1, 2}) if (k != s.main && s.l.weapons[size_t(k)].weapon_id >= 0) return s.l.weapons[size_t(k)].weapon_id; return -1; }   // celle qu'il va prendre, sinon la première qu'il ne tient pas
static void surBattant(const Unite& u, float* o) {   // 12 colonnes : voir G1_STRIDE_UNITE
  std::fill(o, o + 12, 0.f); o[3] = float(u.x - g_m->origineX); o[4] = float(u.y + 1); o[5] = float(u.z - g_m->origineZ); o[8] = o[10] = 1; const auto& M = u.main;
  using wr::veh::Move; if (const Move m = Move(u.gv.quoi); !u.macro && u.gv.t > -0.7f && ((m >= Move::EnterLeft && m <= Move::BreakLeft)) && size_t(u.gv.vehicule) < g_m->parc->V.size()) {   // il monte ou descend : la main du côté de la portière l'ouvre, puis la referme de l'intérieur (ou du dehors)
    const Parc& P = *g_m->parc; const Vehicule& v = P.V[size_t(u.gv.vehicule)]; const int p = P.porteDuSiege(v, u.gv.siege); if (p < 0) return; const float t = u.gv.t, h = wr::veh::door_s(m), a = wr::veh::seated_s(m), f = wr::veh::close_s(m), q = v.ouverture[size_t(p)]; const bool sort = wr::veh::leaving(m), ferme = t > (h + a) * 0.5f; if (sort && ferme && P.refermable(v, p)) return; const float reste = (ferme ? f : h) - t; if (reste > 0.6f) return;
    const V3 z = ferme != sort ? P.tirant(v, p) : P.poignee(v, p); const Axes A = axesDe(v); const V3 l = A.versLocal(z - P.origine(v)); const V3 n = A.g * ((ferme != sort) == (l.x > 0) ? 1 : -1), d = ferme != sort ? V3{0, 1, 0} + A.a * 0.5 : A.a;
    o[0] = ferme ? 5.f : 4.f; o[1] = std::max(0.f, reste); o[2] = ferme ? reste > 0 || q > 0.08f : reste > 0 || q < (sort ? 0.45f : 0.75f); o[3] = float(z.x - g_m->origineX); o[4] = float(z.y); o[5] = float(z.z - g_m->origineZ); o[6] = float(n.x); o[7] = float(n.y); o[8] = float(n.z); o[9] = float(d.x); o[10] = float(d.y); o[11] = float(d.z); return; }
  if (!M.quoi || u.macro || (M.quoi == 2 && M.piece < 0 && M.t < priseMain(2) - 0.40f)) return;   // il se retourne d'abord
  if (M.suit) { const auto& P = *g_m->parc; if (size_t(M.k) >= P.V.size()) return; const Vehicule& v = P.V[size_t(M.k)]; using namespace wr::veh; const bool pied = M.quoi == 4; const float q = v.ouverture[size_t(M.piece)], prise = pied ? KICK_WIND_S + KICK_SWING_S : SHUT_REACH_S; if (M.t <= 0) return; const V3 a = P.tranche(v, M.piece, pied ? 0.68 : M.vantail ? 0.8 : 0.98, pied ? -0.32 : M.vantail ? 0.16 : 0.06), b = P.tranche(v, M.piece, 0.2, 0); V3 D{a.x - b.x, 0, a.z - b.z}; D = D * (1 / std::max(0.05, dhypot(D.x, D.z)));
    const V3 l = axesDe(v).versLocal(a - P.origine(v)); const Ouvrant& w = P.cfg(v).ouvrants[size_t(M.piece)]; const double sg = (w.poignee.z < w.p.z ? -1 : 1) * (l.x < 0 ? -1 : 1); const V3 N{-D.z * sg, 0, D.x * sg};   // vers la fermeture
    const float R[12] = {pied ? 6.f : 2.f, std::max(0.f, prise - M.t), float(M.t < prise || (q > 0.03f && M.t < prise + (pied ? 0.24f : 1.2f))), float(a.x - g_m->origineX), float(a.y), float(a.z - g_m->origineZ), float(N.x), 0, float(N.z), pied || M.vantail ? 0.f : float(-D.x * 0.35), 1, pied || M.vantail ? 0.f : float(-D.z * 0.35)}; std::copy(R, R + 12, o); return; }
  double x, y, z; V3 n, d; bool tient = M.t < priseMain(M.quoi);
  if (M.piece >= 0) { const auto& P = *g_m->parc; if (size_t(M.k) >= P.V.size()) return; const Vehicule& v = P.V[size_t(M.k)]; const V3 h = P.poignee(v, M.piece); const Axes A = axesDe(v); const V3 l = A.versLocal(V3{u.x, u.y, u.z} - P.origine(v)); x = h.x; y = h.y; z = h.z; const float q = v.ouverture[size_t(M.piece)]; tient |= M.quoi == 2 ? q > 0.05f : q < 0.8f && M.t < 0.9f;
    if (M.piece >= PorteAvG) { n = A.g * (l.x < 0 ? 1 : -1); d = M.quoi == 2 ? V3{0, 1, 0} + A.a * 0.3 : A.a; } else { n = V3{0, M.quoi == 2 ? -1. : 1., 0}; const double L = std::max(0.1, dhypot(h.x - u.x, h.z - u.z)); d = V3{(h.x - u.x) / L, 0, (h.z - u.z) / L}; } }   // portière : crochetée par la poignée, refermée à plat ; capot, coffre : par-dessous, puis par-dessus
  else { const Porte& P = g_m->portes[size_t(M.k)]; g_m->poignee(P, M.vantail, x, y, z); const Boite& b = g_m->boites[size_t(P.boite + M.vantail)]; const double c = dcos(double(b.lacet)), s = dsin(double(b.lacet)); n = V3{s, 0, c}; if (n.x * (x - u.x) + n.z * (z - u.z) < 0) n = n * -1; d = V3{0, 1, 0}; tient |= M.quoi == 2 ? std::fabs(P.x) > 0.12f : M.quoi == 3 ? M.t < 0.45f : std::fabs(P.x) < 0.55f && M.t < 0.9f; }
  o[0] = float(M.quoi); o[1] = std::max(0.f, priseMain(M.quoi) - M.t); o[2] = tient; o[3] = float(x - g_m->origineX); o[4] = float(y); o[5] = float(z - g_m->origineZ); o[6] = float(n.x); o[7] = float(n.y); o[8] = float(n.z); o[9] = float(d.x); o[10] = float(d.y); o[11] = float(d.z);
}
int g1_unites_count(void) { return pret() ? int(g_m->unites.size()) : 0; }
const float* g1_unites(void) {
  if (!pret()) return nullptr; const auto& U = g_m->unites; b_unites.resize(U.size() * G1_STRIDE_UNITE);
  for (size_t i = 0; i < U.size(); ++i) {
    const Unite& u = U[i]; float* o = &b_unites[i * G1_STRIDE_UNITE];
    o[0] = float(u.x - g_m->origineX); o[1] = float(u.y); o[2] = float(u.z - g_m->origineZ); o[3] = u.lacet; o[4] = u.tangage; o[5] = std::sqrt(u.vx * u.vx + u.vz * u.vz);
    o[6] = u.pv; o[7] = float(u.faction); o[8] = float(u.etat); o[9] = float(u.arme); o[10] = float(u.munitions); o[11] = u.jambe; o[12] = u.bras; o[13] = u.humain; o[14] = u.couvert; o[15] = float(u.id); o[16] = u.macro; o[17] = u.chaleur; o[18] = u.recharge; o[19] = std::max(0.f, u.lancer); o[20] = std::max(u.stress, std::min(1.f, u.suppression)); o[21] = u.alerte; o[22] = u.macro ? 0.f : u.adosse ? 1.f : u.muret ? 1.f + float(u.muret) : 0.f; o[23] = u.mur;
    o[24] = u.saut.t; o[25] = float(datan2(u.saut.bx - u.saut.ax, u.saut.bz - u.saut.az)); o[26] = u.saut.avant; o[27] = u.saut.course; o[28] = u.radio > 0;
    o[31] = u.cac.t < 0 ? 0.f : float(u.cac.geste + (u.cac.victime ? 8 : 0)); o[32] = u.cac.t; o[33] = float(u.cac.x - g_m->origineX); o[34] = float(u.cac.z - g_m->origineZ); o[35] = u.cac.cap;
    o[36] = u.macro ? 0.f : u.humain ? (g_m->sac.t > 0 && !g_m->sac.objet && !g_m->sac.tache ? g_m->sac.t : 0.f) : u.poche.geste == 2 ? std::max(0.f, u.poche.t) : 0.f; o[37] = u.enraye || u.munitions <= 0; o[38] = u.usure; o[39] = float(u.humain ? portee(g_m->sac) : u.poche.arme); o[40] = u.pose; o[41] = float(u.vehicule); o[42] = float(u.siege); o[43] = u.humain && g_m->sac.t > 0 && g_m->sac.tache; o[44] = u.monte; o[45] = std::max(0.f, u.renverse); o[46] = u.vehicule >= 0 ? float(g_m->parc->cfg(g_m->parc->V[size_t(u.vehicule)]).genre) : -1; o[47] = float((u.humain ? g_m->conteneurs->porte : u.charge) + 1); { int k = -1; float s = 0; o[50] = g_m->conteneurs->geste(u, k, &s); o[51] = float(k + 1); o[52] = s; Depot d; if (o[50] != 0 && g_m->conteneurs->depot(u, d)) { o[53] = float(d.genre); o[54] = float(d.bord.x - g_m->origineX); o[55] = float(d.bord.y); o[56] = float(d.bord.z - g_m->origineZ); o[57] = d.cap; } else o[53] = o[54] = o[55] = o[56] = o[57] = 0; } { const float c = float(std::max(1, g_m->chargeurDe(u))); o[48] = std::clamp(float(u.munitions) / c, 0.f, 1.f); o[49] = std::clamp(float(u.munitions + u.reserve) / c, 0.f, 1.f); }
    o[58] = g_m->poidsArme(u.arme); o[59] = o[39] >= 0 ? g_m->poidsArme(int(o[39])) : 0.f; o[60] = 0; if (u.humain) for (const auto& w : g_m->sac.l.weapons) if (w.weapon_id >= 0 && w.weapon_id == int(o[39])) o[60] = (w.attachments.flags & 8) != 0;   // bretelle à dégrafage rapide
    o[66] = u.macro || u.humain ? 0.f : u.poche.lache && u.poche.geste == 2 && u.poche.t > 0 ? 3.f : float(u.port); lance(u, o + 61); surBattant(u, o + 67); o[79] = u.macro || !u.adosse ? 0.f : float(u.coin); o[80] = u.macro || !u.adosse ? 0.f : u.guet; coupDe(u, o + 81); o[90] = !u.cac.geste || u.cac.victime || !u.cac.libre ? 0.f : u.cac.touche ? 2.f : 1.f; const auto& S = g_m->sac; const int obj = u.humain && S.t > 0 ? S.objet : 0; o[29] = g_m->D.armes[size_t(u.arme) % g_m->D.armes.size()].poing; o[30] = u.humain ? (obj == 2 || obj == 3 ? 1.f : obj == 4 ? 2.f : S.t > 0 && S.tache ? 1.f : S.t > 0 ? 3.f : 0.f) : u.poche.t > 0 && !u.macro ? (u.poche.geste == 1 ? 1.f : float(u.poche.geste + 1)) : 0.f;
  }
  return b_unites.data();
}
int g1_escouades_count(void) { return pret() && g_m->ia ? int(g_m->ia->escouades().size()) : 0; }
const float* g1_escouades(void) {
  b_esc.clear(); if (!pret() || !g_m->ia) return nullptr; const Monde& m = *g_m; const Unite& J = m.unites[size_t(m.joueur)];
  for (const auto& e : m.ia->escouades()) { const float o[G1_STRIDE_ESCOUADE] = {float(e.id), float(e.pos.x - m.origineX), e.pos.y, float(e.pos.z - m.origineZ), float(e.unite), float(e.type), float(e.etat), float(e.cible.x - m.origineX), float(e.cible.z - m.origineZ), float(e.vivants), float(e.effectif), e.moral,
      float(e.contact), float(e.commandable), float(e.detaillee), float(e.discrete), float(dhypot(e.pos.x - J.x, e.pos.z - J.z)), float(m.unites[size_t(e.unite)].arme)}; b_esc.insert(b_esc.end(), o, o + G1_STRIDE_ESCOUADE); }
  return b_esc.data();
}
int g1_ordre(int e, int o, int discret, int point, float x, float z) { return pret() && g_m->ordonner(e, o, discret != 0, point != 0, x + g_m->origineX, z + g_m->origineZ); }
const float* g1_point_vise(void) { double x = 0, z = 0; const bool ok = pret() && g_m->pointVise(x, z); b_vise[0] = ok ? float(x - g_m->origineX) : 0; b_vise[1] = ok ? float(z - g_m->origineZ) : 0; b_vise[2] = ok; return b_vise.data(); }
int g1_projectiles_count(void) { if (!pret()) return 0; int k = 0; for (auto& p : g_m->projectiles) k += p.actif; return k; }
const float* g1_projectiles(void) {
  if (!pret()) return nullptr; b_proj.clear();
  for (auto& p : g_m->projectiles) if (p.actif) { float o[G1_STRIDE_PROJECTILE] = {float(p.x - g_m->origineX), float(p.y), float(p.z - g_m->origineZ), float(p.vx), float(p.vy), float(p.vz), g_m->D.armes[size_t(p.arme) % g_m->D.armes.size()].delai > 0 ? 2.f : float(g_m->D.armes[size_t(p.arme) % g_m->D.armes.size()].explosif), float(p.arme), float(g_m->D.armes[size_t(p.arme) % g_m->D.armes.size()].munition), p.age}; b_proj.insert(b_proj.end(), o, o + G1_STRIDE_PROJECTILE); }
  return b_proj.data();
}
int g1_convois_count(void) { return pret() ? int(g_m->convois.size()) : 0; }
const float* g1_convois(void) {
  if (!pret()) return nullptr; b_conv.clear();
  for (auto& c : g_m->convois) { float o[8] = {float(c.x - g_m->origineX), float(g_m->solRoute(c.x, c.z)), float(c.z - g_m->origineZ), c.lacet, float(c.faction), float(c.bien), c.quantite, float(c.etat)}; b_conv.insert(b_conv.end(), o, o + 8); }
  return b_conv.data();
}
int g1_routes_count(void) { return pret() ? int(g_m->aretes.size()) : 0; }
const float* g1_routes(void) {
  if (!pret()) return nullptr; b_routes.clear();
  for (auto& e : g_m->aretes) { const Noeud &a = g_m->noeuds[e.a], &b = g_m->noeuds[e.b]; float o[5] = {float(a.x - g_m->origineX), float(a.z - g_m->origineZ), float(b.x - g_m->origineX), float(b.z - g_m->origineZ), float(e.coupee)}; b_routes.insert(b_routes.end(), o, o + 5); }
  return b_routes.data();
}
int g1_factions_count(void) { return pret() ? int(g_m->factions.size()) : 0; }
const float* g1_factions(void) {
  if (!pret()) return nullptr; const auto& F = g_m->factions; b_fac.assign(F.size() * G1_STRIDE_FACTION, 0.f);
  for (size_t i = 0; i < F.size(); ++i) {
    const Faction& f = F[i]; float* o = &b_fac[i * G1_STRIDE_FACTION];
    float v[G1_STRIDE_FACTION] = {float(f.tresor), float(f.dette), float(f.masse), f.inflation, f.taux, f.prixIndice, f.moral, f.stabilite, f.risque, float(f.pib), float(f.recettes), float(f.depenses),
                                  f.sanctions, float(f.fmi), float(f.unitesVivantes), f.effectifs, f.stock[0], f.stock[1], f.stock[2], f.stock[3], f.stock[4], f.stock[5], float(f.c.couleur), float(f.nbStructures)};
    std::memcpy(o, v, sizeof v);
  }
  return b_fac.data();
}
const char* g1_faction_nom(int i) { return pret() && i >= 0 && i < int(g_m->factions.size()) ? g_m->factions[i].c.nom.c_str() : ""; }
void g1_hausse(float m) { if (pret()) g_m->hausse = m > 0 && m < 5000 ? m : 0; }
float g1_chute(int a, float m) { return pret() && a >= 0 && size_t(a) < g_m->D.armes.size() ? g_m->chute(g_m->D.armes[size_t(a)], m) : 0; }
float g1_impulsion(int a) { return pret() && a >= 0 && size_t(a) < g_m->D.armes.size() ? g_m->D.armes[size_t(a)].masseG * 1e-3f * g_m->D.armes[size_t(a)].v0 * float(g_m->D.armes[size_t(a)].plombs) : 0; }
float g1_dispersion(void) { return pret() ? g_m->dispersion(g_m->unites[size_t(g_m->joueur)]) : 0; }
int g1_armes_count(void) { return pret() ? int(g_m->D.armes.size()) : 0; }
const char* g1_arme_nom(int i) { return pret() && i >= 0 && i < int(g_m->D.armes.size()) ? g_m->D.armes[size_t(i)].nom.c_str() : ""; }
const float* g1_inventaire(void) {
  static float o[G1_INVENTAIRE]; if (!pret()) return o; const Monde& m = *g_m; const auto& S = m.sac; const Unite& u = m.unites[size_t(m.joueur)]; using wr::inv::ItemKind; using wr::inv::count;
  for (int k = 0; k < 4; ++k) { const auto& w = S.l.weapons[size_t(k)]; const bool main = k == S.main; float* q = o + k * 5; q[0] = float(main ? u.arme : w.weapon_id); q[1] = float(main ? u.munitions : int(w.ammo_in_mag)); q[2] = float(main ? u.reserve : S.reserve[size_t(k)]); q[3] = main ? 1 - u.usure : w.condition; q[4] = (w.attachments.flags & 8) ? 1.f : 0.f; }
  o[20] = float(S.main); o[21] = float(count(S.l, ItemKind::AmmoBox)); o[22] = float(count(S.l, ItemKind::MedBandage)); o[23] = float(count(S.l, ItemKind::MedKit)); o[24] = float(count(S.l, ItemKind::RationPack)); o[25] = S.l.hunger_ration; o[26] = S.l.total_weight; o[27] = S.t > 0 ? float(S.objet) : 0.f; o[28] = S.t > 0 ? float(S.arme) : -1.f; o[29] = S.t > 0 && S.duree > 0 ? 1 - S.t / S.duree : 0.f; o[30] = m.allure(); o[31] = float(S.engin);
  for (int k = 0; k < 9; ++k) o[32 + k] = float(count(S.l, ItemKind(int(ItemKind::Cloth) + k))); o[41] = float(count(S.l, ItemKind::WeaponPart)); o[42] = S.t > 0 ? float(S.tache) : 0.f; o[43] = float(S.quoi); o[44] = u.amel.capacity_lvl; o[45] = u.amel.recoil_lvl; o[46] = u.amel.reload_lvl; o[47] = u.amel.damage_lvl; o[48] = m.presAtelier(u);
  int bits = 0; for (int r = 0; r < int(wr::inv::RECIPES.size()); ++r) bits |= int(wr::inv::can_craft(S.l, r) == wr::inv::CraftRefusal::None) << r; o[49] = float(bits); o[50] = float(m.chargeurDe(u)); o[51] = u.couche; return o;
}
int g1_fabriquer(int r) { return pret() && g_m->fabriquer(r) ? 1 : 0; }
int g1_ameliorer(int q) { return pret() && g_m->ameliorer(q) ? 1 : 0; }
int g1_engin(int e) { return pret() && g_m->choisirEngin(e) ? 1 : 0; }
static std::vector<float> b_nappes;
int g1_nappes_count(void) { return pret() ? int(g_m->nappes.size()) : 0; }
const float* g1_nappes(void) { b_nappes.clear(); if (pret()) for (const Nappe& q : g_m->nappes) { const float o[G1_STRIDE_NAPPE] = {float(q.x - g_m->origineX), float(q.y), float(q.z - g_m->origineZ), q.rayon, float(q.feu), q.t, q.duree - q.t}; b_nappes.insert(b_nappes.end(), o, o + G1_STRIDE_NAPPE); } return b_nappes.data(); }
int g1_utiliser(int k) { return pret() && g_m->utiliser(k) ? 1 : 0; }
int g1_changer_arme(int s) { return pret() && g_m->changerArme(s) ? 1 : 0; }
int g1_corps_a_corps(void) { if (!pret()) return 0; const Unite& u = g_m->unites[size_t(g_m->joueur)]; if (u.cac.geste) return u.cac.victime && u.cac.geste <= 2 ? 6 : 0; if (const int k = g_m->menaceCac(u); k >= 0) return g_m->unites[size_t(k)].cac.geste <= 2 ? 6 : 0; int g = 0; g_m->cacCible(u, g); return g; }
int g1_ramasser(void) { return pret() && g_m->ramasser() ? 1 : 0; }
int g1_arme_chargeur(int i) { return pret() && i >= 0 && i < int(g_m->D.armes.size()) ? int(g_m->D.armes[size_t(i)].chargeur) : 0; }
const char* g1_arme_id(int i) { return pret() && i >= 0 && i < int(g_m->D.armes.size()) ? g_m->D.armes[size_t(i)].id.c_str() : ""; }
const char* g1_faction_id(int i) { return pret() && i >= 0 && i < int(g_m->factions.size()) ? g_m->factions[i].c.id.c_str() : ""; }
const float* g1_relations(void) {
  if (!pret()) return nullptr; size_t N = g_m->factions.size(); b_rel.resize(N * N * 2);
  for (size_t i = 0; i < N * N; ++i) { b_rel[i] = g_m->relations[i]; b_rel[N * N + i] = g_m->guerre[i]; }
  return b_rel.data();
}
int g1_secteurs_count(void) { return pret() ? int(g_m->strat->secteurs.size()) : 0; }
const float* g1_secteurs(void) {
  if (!pret()) return nullptr; b_sect.clear();
  for (auto& q : g_m->strat->secteurs) { const auto& s = q.s; const float o[G1_STRIDE_SECTEUR] = {float(q.x - g_m->origineX), float(q.z - g_m->origineZ), s.owner_faction == wr::strat::NO_OWNER ? -1.f : float(s.owner_faction), float(s.infra_mask), s.morale, s.supply_level, s.damage_ratio, float(s.is_contested), float(s.insurgency_risk), float(q.relie), float(q.source), float(q.amis), float(q.hostiles), q.ancre >= 0 ? g_m->strat->production(g_m->structures[size_t(q.ancre)]) : 0.f}; b_sect.insert(b_sect.end(), o, o + G1_STRIDE_SECTEUR); }
  return b_sect.data();
}
float g1_loyaute(int f) { return pret() && f >= 0 && size_t(f) < g_m->strat->hierarchie.clans.size() ? g_m->strat->hierarchie.clans[size_t(f)].loyalty : 0.f; }
const unsigned char* g1_secteurs_carte(void) { return pret() ? g_m->strat->carte.data() : nullptr; }
static const std::vector<Piste>& pistesJoueur() { return g_m->strat->pistes[size_t(g_m->D.scenario.factionJoueur)]; }
int g1_pistes_count(void) { return pret() ? int(pistesJoueur().size()) : 0; }
const float* g1_pistes(void) {
  if (!pret()) return nullptr; b_pist.clear(); for (auto& p : pistesJoueur()) { const float o[G1_STRIDE_PISTE] = {float(p.x - g_m->origineX), float(p.z - g_m->origineZ), p.rayon, float(int(p.etat)), float(p.faction), float(p.nb), p.age, float(p.id)}; b_pist.insert(b_pist.end(), o, o + G1_STRIDE_PISTE); }
  return b_pist.data();
}
int g1_zones_count(void) { return pret() ? int(g_m->strat->frappes.size() + g_m->strat->retombees.size()) : 0; }
const float* g1_zones(void) {
  if (!pret()) return nullptr; b_zones.clear(); const auto mettre = [&](double x, double z, float r, float n, float t) { const float o[G1_STRIDE_ZONE] = {float(x - g_m->origineX), float(z - g_m->origineZ), r, n, t}; b_zones.insert(b_zones.end(), o, o + G1_STRIDE_ZONE); };
  for (auto& f : g_m->strat->frappes) mettre(f.x, f.z, f.type == wr::strat::StrikeKind::Artillery ? 40.f : f.type == wr::strat::StrikeKind::CruiseMissile ? 35.f : 220.f, float(int(f.type)), float((double(f.arrivee) - double(g_m->ticks)) * TICK)); for (auto& r : g_m->strat->retombees) mettre(r.x, r.z, r.rayon, 3, r.heures);
  return b_zones.data();
}
const float* g1_strategie(void) {
  if (!pret()) return b_strat.data(); const Strategie& s = *g_m->strat; b_strat[0] = s.tension; b_strat[1] = s.moralMondial(); for (int k = 0; k < 3; ++k) b_strat[size_t(2 + k)] = float(s.arsenal[size_t(g_m->D.scenario.factionJoueur)][size_t(k)]); b_strat[5] = float(s.patrouilles()); b_strat[6] = float(s.coutUs); return b_strat.data();
}
const unsigned char* g1_traites(void) { return pret() ? g_m->strat->traites.data() : nullptr; }
static int refuser(const std::string& r) { g_m->emettre("{\"type\":\"refus\",\"raison\":\"" + echapper(r) + "\"}"); return 0; }
int g1_traite(int f, int type, int actif) {
  if (!pret()) return 0; std::string r; if (g_m->statut != Statut::Commandant) return refuser("traités réservés au Commandant"); return type > 0 && type < 8 && g_m->strat->traiter(g_m->D.scenario.factionJoueur, f, uint8_t(type), actif != 0, r) ? 1 : refuser(r);
}
int g1_frappe(int type, float x, float z) {
  if (!pret()) return 0; std::string r; if (g_m->statut != Statut::Commandant) return refuser("frappes réservées au Commandant"); if (type < 0 || type > 2) return 0; if (type == 0 && !g_m->divisions->acquise(g_m->D.scenario.factionJoueur, x + g_m->origineX, z + g_m->origineZ)) return refuser("cible non repérée : il faut un éclaireur, un écho radar ou un bâtiment connu"); return g_m->strat->frapper(g_m->D.scenario.factionJoueur, wr::strat::StrikeKind(type), x + g_m->origineX, z + g_m->origineZ, false, r) ? 1 : refuser(r);
}
int g1_ponts_count(void) { return pret() ? int(g_m->strat->ponts.size() + g_m->strat->provisoires.size()) : 0; }
const float* g1_ponts(void) {
  if (!pret()) return nullptr; b_ponts.clear(); const auto& R = g_m->D.reglages.strategie;
  for (auto& c : g_m->strat->ponts) { const Structure& s = g_m->structures[size_t(c.structure)]; const float q = s.pv / s.pvMax, o[G1_STRIDE_PONT] = {float(s.c.x - g_m->origineX), float(s.c.z - g_m->origineZ), float(s.etat), q, float(c.faction), float(int(c.arret)), s.etat == 2 ? std::max(0.f, 1 - q / 0.6f) * R.pontHeures * s.c.p / 100 : 0.f, float(c.interdit), 0.f}; b_ponts.insert(b_ponts.end(), o, o + G1_STRIDE_PONT); }
  for (auto& c : g_m->strat->provisoires) { const Structure& s = g_m->structures[size_t(c.structure)]; const float q = s.pv / s.pvMax, k = std::min(1.f, float(c.hommes) / 4), o[G1_STRIDE_PONT] = {float(s.c.x - g_m->origineX), float(s.c.z - g_m->origineZ), float(s.etat), q, float(c.faction), s.etat == 2 && k <= 0 ? 5.f : 0.f, s.etat == 2 ? (1 - q) * R.provisoireMinutes / 60 / std::max(0.25f, k) : 0.f, 0.f, 1.f}; b_ponts.insert(b_ponts.end(), o, o + G1_STRIDE_PONT); }
  return b_ponts.data();
}
int g1_reparation(int k, int oui) {
  if (!pret() || k < 0 || k >= int(g_m->strat->ponts.size())) return 0; if (g_m->statut != Statut::Commandant) return refuser("ponts : réservé au Commandant"); g_m->strat->ponts[size_t(k)].interdit = !oui; return 1;
}
const float* g1_strates(int f) {
  if (!pret() || f < 0 || f >= int(g_m->factions.size())) return nullptr; b_strates.resize(36);
  for (int c = 0; c < 3; ++c) for (int o = 0; o < 4; ++o) { const Groupe& g = g_m->factions[f].strates[c][o]; float* p = &b_strates[(c * 4 + o) * 3]; p[0] = g.pop; p[1] = g.satisfaction; p[2] = g.radicalisation; }
  return b_strates.data();
}
const float* g1_decrets(int f) {
  if (!pret() || f < 0 || f >= int(g_m->factions.size())) return nullptr; b_decrets.resize(NB_DECRETS + NB_POSTES);
  for (int d = 0; d < NB_DECRETS; ++d) b_decrets[d] = g_m->factions[f].decrets[d];
  for (int p = 0; p < NB_POSTES; ++p) b_decrets[NB_DECRETS + p] = g_m->factions[f].c.budget[p];
  return b_decrets.data();
}
int g1_tuiles_count(void) { return pret() ? int(g_m->tuilesActives.size()) : 0; }
const float* g1_tuiles(void) {
  if (!pret()) return nullptr; b_tuiles.clear(); const double C = g_m->D.reglages.chunk; int nt = int(std::ceil(g_m->taille / C));
  for (int t : g_m->tuilesActives) { b_tuiles.push_back(float(-g_m->taille * 0.5 + (t % nt + 0.5) * C - g_m->origineX)); b_tuiles.push_back(float(-g_m->taille * 0.5 + (t / nt + 0.5) * C - g_m->origineZ)); }
  return b_tuiles.data();
}
const float* g1_etat(void) {
  if (!pret()) return nullptr; const Monde& m = *g_m; const Unite& u = m.unites[m.joueur]; float* o = b_etat.data();
  o[0] = float(m.heure); o[1] = float(m.temps); o[2] = float(int(m.mode)); o[3] = float(m.echelle); o[4] = float(m.acte); o[5] = float(int(m.statut)); o[6] = m.suspicion; o[7] = float(m.joueur);
  o[8] = float(m.origineX); o[9] = float(m.origineZ); o[10] = float(u.munitions); o[11] = float(u.reserve); o[12] = u.recharge; o[13] = u.enraye; o[14] = u.pv; o[15] = u.usure;
  o[16] = float(m.D.scenario.factionJoueur); o[17] = float(m.tuilesActives.size());
  for (int b = 0; b < NB_BIENS; ++b) { o[18 + b] = m.prix[b]; o[24 + b] = m.prixNoir[b]; }
  o[30] = float(m.ticks & 0xffffff); o[31] = float(m.revisionTerrain); o[32] = float(m.meteo); o[33] = m.meteoIntensite;
  o[34] = float(m.nbDetaillees); o[35] = float(m.nbMacro); o[36] = m.D.reglages.chunk; o[37] = m.D.reglages.rayonAction; o[38] = float(u.grenades); o[39] = std::max(0.f, u.lancer);
  return o;
}
const char* g1_events(void) { if (!pret()) return "[]"; g_ev = g_m->evenements(); return g_ev.c_str(); }
int g1_divisions_count(void) { g1_divisions(); return int(b_div.size()) / G1_STRIDE_DIVISION; }
const float* g1_divisions(void) {
  b_div.clear(); if (!pret()) return b_div.data(); const int fj = g_m->D.scenario.factionJoueur;
  for (auto& v : g_m->divisions->liste) { const auto& d = v.d; if (!g_m->strat->allies(fj, d.faction)) continue; const float o[G1_STRIDE_DIVISION] = {float(d.id), float(v.x - g_m->origineX), float(v.z - g_m->origineZ), float(d.branch), float(d.faction), float(v.etat), float(v.effectif), d.speed_mps, d.radar_sig, d.supply_ratio, d.fuel_ratio, d.ammo_ratio, d.morale, float(v.groupe), float(v.trace.size()), float(d.gps_route.size()), g_m->divisions->duree(v), !d.gps_route.empty() && d.gps_route.front().attack_move ? 1.f : 0.f}; b_div.insert(b_div.end(), o, o + G1_STRIDE_DIVISION); }
  return b_div.data();
}
const float* g1_itineraire(int id, int* n) {
  b_iti.clear(); if (n) *n = 0; if (!pret()) return b_iti.data(); for (auto& v : g_m->divisions->liste) if (int(v.d.id) == id && g_m->strat->allies(g_m->D.scenario.factionJoueur, v.d.faction)) for (size_t k = v.suivant; k < v.trace.size(); ++k) { const auto& p = v.trace[k]; const float o[4] = {float(p.x - g_m->origineX), float(p.z - g_m->origineZ), p.duree, p.etape ? 1.f : 0.f}; b_iti.insert(b_iti.end(), o, o + 4); }
  if (n) *n = int(b_iti.size() / 4); return b_iti.data();
}
int g1_deplacer(int id, float x, float z, int ajouter, int attaque) { if (!pret()) return 0; std::string r; return id > 0 && g_m->divisions->deplacer(uint32_t(id), x + g_m->origineX, z + g_m->origineZ, ajouter != 0, attaque != 0, r) ? 1 : refuser(r.empty() ? "division inconnue" : r.c_str()); }
void g1_annuler_itineraire(int id) { if (pret() && id > 0) g_m->divisions->annuler(uint32_t(id)); }
int g1_vehicules_modeles(void) { return int(g_d.vehicules.size()); }
const char* g1_vehicule_modele_id(int i) { return i >= 0 && size_t(i) < g_d.vehicules.size() ? g_d.vehicules[size_t(i)].id.c_str() : ""; }
const char* g1_vehicule_modele_nom(int i) { return i >= 0 && size_t(i) < g_d.vehicules.size() ? g_d.vehicules[size_t(i)].nom.c_str() : ""; }
const float* g1_vehicule_fiche(int i) {
  if (i < 0 || size_t(i) >= g_d.vehicules.size()) return nullptr; const VehiculeCfg& c = g_d.vehicules[size_t(i)]; b_vfiche.assign(G1_VEHICULE_FICHE, 0.f); const float o[] = {float(c.genre), float(c.L), float(c.l), float(c.h), float(c.zAvant), float(c.voie), float(c.rayon), float(c.vmax * 3.6), float(c.trMax), float(c.reservoir), float(c.essieux.size()), float(c.hcg), float(c.course), float(c.masse), float(c.diesel), float(c.moteurArriere), float(c.tole), float(c.sieges.size()), float(c.kw), float(c.garde)}; std::copy(o, o + 20, b_vfiche.begin());
  for (size_t k = 0; k < c.essieux.size() && k < 8; ++k) b_vfiche[20 + k] = float(c.essieux[k]); for (size_t k = 0; k < c.sieges.size() && k < 24; ++k) { b_vfiche[28 + k * 3] = float(c.sieges[k].x); b_vfiche[29 + k * 3] = float(c.sieges[k].y); b_vfiche[30 + k * 3] = float(c.sieges[k].z); } return b_vfiche.data();
}
int g1_vehicules_count(void) { return pret() ? int(g_m->parc->V.size()) : 0; }
const float* g1_vehicules(void) {
  if (!pret()) return nullptr; const auto& P = *g_m->parc; b_veh.assign(P.V.size() * G1_STRIDE_VEHICULE, 0.f);
  for (size_t i = 0; i < P.V.size(); ++i) { const Vehicule& v = P.V[i]; const V3 p = P.origine(v); float* o = &b_veh[i * G1_STRIDE_VEHICULE]; const bool t = !v.tubes.empty(); const auto& T = t ? v.tubes[size_t(v.tube)] : Vehicule::Tube{};
    const float q[] = {float(v.cfg), float(p.x - g_m->origineX), float(p.y), float(p.z - g_m->origineZ), float(v.q[0]), float(v.q[1]), float(v.q[2]), float(v.q[3]), float(P.vitesse(v)), v.tr, float(v.rapport), v.puissance, float(v.marche), v.essence, v.temperature, v.moteur, v.caisse, v.feu, float(v.epave), v.salete, float(v.couleur >> 16 & 255) / 255, float(v.couleur >> 8 & 255) / 255, float(v.couleur & 255) / 255, float(v.detachees), float(v.ouvertes), float(v.vitres), float(v.porteSiege), v.porteT, v.azimut, v.site, v.recul, t ? float(T.arme) : -1, float(T.munitions), v.braquage, float(v.klaxon) + 2 * float(v.phares) + 4 * float(v.freinMain) + 8 * float(v.gaz < -0.05f), v.fuite, float(v.faction), float(v.occupants[0]), float(v.v.x), float(v.v.y), float(v.v.z), float(v.deforme), float(v.attele), float(v.pilote), float(v.loin), v.bruitMoteur, float(v.id), float(v.equipage), float(v.km), v.angleVolant, v.radioMarche ? float(v.radioCanal + 1) : 0.f, v.radioVolume, v.aiguilles[0], v.aiguilles[1], v.aiguilles[2], v.aiguilles[3], float(v.reserve)}; std::copy(q, q + sizeof q / sizeof *q, o); }
  return b_veh.data();
}
const float* g1_vehicule_roues(int i) { if (!pret() || i < 0 || size_t(i) >= g_m->parc->V.size()) return nullptr; const Vehicule& v = g_m->parc->V[size_t(i)]; b_vroues.assign(16 * 4, 0.f); for (size_t k = 0; k < v.roues.size() && k < 16; ++k) { const auto& r = v.roues[k]; float* o = &b_vroues[k * 4]; o[0] = r.comp; o[1] = r.angle - 6.2831853f * std::floor(r.angle / 6.2831853f); o[2] = r.glisse; o[3] = float(r.crevee) + 2 * float(r.perdue) + 4 * float(r.sol); } return b_vroues.data(); }
const float* g1_vehicule_deformation(int i) { if (!pret() || i < 0 || size_t(i) >= g_m->parc->V.size()) return nullptr; const Vehicule& v = g_m->parc->V[size_t(i)]; b_vdef.resize(NOEUDS_DEF * 3); for (int k = 0; k < NOEUDS_DEF; ++k) { b_vdef[size_t(k * 3)] = float(v.def[size_t(k)].x); b_vdef[size_t(k * 3 + 1)] = float(v.def[size_t(k)].y); b_vdef[size_t(k * 3 + 2)] = float(v.def[size_t(k)].z); } return b_vdef.data(); }
const float* g1_vehicule_eclats(int k) { static float o[NB_ECLATS * 6]; if (k < 0 || size_t(k) >= g_d.vehicules.size()) return nullptr; for (int i = 0; i < NB_ECLATS; ++i) { const auto b = Parc::boiteEclat(g_d.vehicules[size_t(k)], i); std::copy(b.begin(), b.end(), o + i * 6); } return o; }
const float* g1_vehicule_degats(int i) {
  static float o[G1_DEGATS]; std::fill(std::begin(o), std::end(o), 0.f); if (!pret() || i < 0 || size_t(i) >= g_m->parc->V.size()) return nullptr; const Vehicule& v = g_m->parc->V[size_t(i)]; { const auto b = g_m->parc->boiteDe(v, M_RESTE); std::copy(b.begin(), b.end(), o + 240); o[246] = float(v.arrachees); } const auto& F = v.feuFret; const auto& R = g_m->parc->reseau(v.cfg);
  o[0] = F.scorch_01; o[1] = F.burning ? F.intensity_01 : 0; o[2] = F.burning ? F.cook_off_s : 0; o[3] = float(v.felees & ~v.vitres); o[4] = v.epave || v.feu > 0 ? 1 : std::clamp((0.6f - v.moteur) / 0.6f, 0.f, 1.f); const size_t n = v.panneaux.decal_count(); o[5] = float(n); o[6] = float(v.panneaux.shots);
  for (int k = 0; k < NOEUDS_DEF; ++k) { const V3 &d = v.def[size_t(k)], &r = R.r[size_t(k)]; const auto& c = g_m->parc->cfg(v); const double e = std::sqrt(pt(d, d)), g = r.z / (r.z > 0 ? c.zAvant : -c.zArriere), l = std::fabs(r.x) / (c.l * 0.5); const int z = g > 0.75 ? (r.z > 0 ? 0 : 1) : r.y > c.h * 0.8 ? 4 : r.y < c.h * 0.25 ? 5 : l > 0.6 ? (r.x > 0 ? 2 : 3) : -1; if (z >= 0) o[8 + z] = std::max(o[8 + z], e > 0.20 ? 2.f : e > 0.04 ? 1.f : 0.f); }
  for (size_t k = 0; k < n; ++k) { const auto& d = v.panneaux.decals[k]; float* q = o + 16 + k * 7; std::copy(d.p, d.p + 3, q); std::copy(d.n, d.n + 3, q + 3); q[6] = d.radius; } return o;
}
int g1_munitions_count(void) { return int(g_d.munitions.size()); }
const char* g1_munition_modele(int i) { return i >= 0 && size_t(i) < g_d.munitions.size() ? g_d.munitions[size_t(i)].modele.c_str() : ""; }
const char* g1_munition_nom(int i) { return i >= 0 && size_t(i) < g_d.munitions.size() ? g_d.munitions[size_t(i)].nom.c_str() : ""; }
const float* g1_munition_fiche(int i) { static float o[10]; for (const Arme& a : g_d.armes) if (a.munition == i && i >= 0) { const float q[] = {a.calibreMm, float(a.masseG * 0.001), a.tntKg, float(a.effet), float(a.traceur), float(a.bombe), a.pousseeS, float(a.guidage), a.freinT > 0 ? 1.f : 0.f, float(a.portee)}; std::copy(q, q + 10, o); return o; } return nullptr; }
const float* g1_vehicule_emports(int i) {
  static float o[1 + 16 * 7]; if (!pret() || i < 0 || size_t(i) >= g_m->parc->V.size()) return nullptr; const Vehicule& v = g_m->parc->V[size_t(i)]; const auto& E = g_m->parc->cfg(v).emports; const size_t n = std::min<size_t>(16, std::min(E.size(), v.emports.size())); o[0] = float(n);
  for (size_t k = 0; k < n; ++k) { const float q[] = {float(g_d.armes[size_t(E[k].arme)].munition), float(E[k].lanceur), float(v.emports[k]), float(E[k].n), float(E[k].p.x), float(E[k].p.y), float(E[k].p.z)}; std::copy(q, q + 7, o + 1 + k * 7); } return o;
}
const float* g1_vehicule_viseur(void) {
  static float o[24]; if (!pret()) return nullptr; const Unite& u = g_m->unites[size_t(g_m->joueur)]; if (u.vehicule < 0) return nullptr; auto& P = *g_m->parc; const Vehicule& v = P.V[size_t(u.vehicule)]; if (v.tubes.empty()) return nullptr; std::fill(o, o + 24, 0.f); const auto& t = v.tubes[size_t(v.tube)]; const Arme& a = g_d.armes[size_t(t.arme)];
  V3 p, d; double s = 0; o[0] = P.impactPrevu(v, p, &s); o[1] = float(p.x - g_m->origineX); o[2] = float(p.y); o[3] = float(p.z - g_m->origineZ); o[4] = float(s); o[5] = a.bombe; o[6] = a.guidage == 1 ? P.accrochage : -1; if (a.guidage == 1 && P.accrochee >= 0 && size_t(P.accrochee) < P.V.size()) { const V3& c = P.V[size_t(P.accrochee)].p; o[7] = float(c.x - g_m->origineX); o[8] = float(c.y); o[9] = float(c.z - g_m->origineZ); }
  P.bouche(v, v.azimut, v.site, d); const float q[] = {v.charge_g, v.incidence, v.tremblote, float(std::sqrt(pt(v.v, v.v))), float(v.p.y - P.cfg(v).hcg - g_m->hauteur(v.p.x, v.p.z)), float(P.masseTotale(v)), float(v.tube), float(v.tubes.size()), float(t.munitions), float(P.coups(v, v.tube)), t.recharge, float(d.x), float(d.y), float(d.z)}; std::copy(q, q + 14, o + 10); return o;
}
const char* g1_vehicule_arme_dite(int i) {   // « Canon D-10T de 100 mm, perforant : BR-412D »
  static std::string s; s.clear(); if (!pret() || i < 0 || size_t(i) >= g_m->parc->V.size()) return ""; const Vehicule& v = g_m->parc->V[size_t(i)]; if (v.tubes.empty()) return ""; const auto& t = v.tubes[size_t(v.tube)]; const Arme &b = g_d.armes[size_t(t.base)], &a = g_d.armes[size_t(t.arme)]; const std::string m = a.munition >= 0 ? g_d.munitions[size_t(a.munition)].nom : a.nom;
  s = t.points.empty() ? b.nom + (t.stocks.size() > 1 ? " · " + b.charges[size_t(t.charge)].nom : "") + " · " + m : m; return s.c_str();
}
int g1_vehicule_charge(int sens) { return pret() && g_m->parc->changerCharge(sens < 0 ? -1 : 1); }
int g1_convoi_modele(int i) { return pret() && i >= 0 && size_t(i) < g_m->convois.size() ? g_m->parc->modeleConvoi(g_m->convois[size_t(i)]) : -1; }
const float* g1_debris(void) {
  static float o[Parc::NB_DEBRIS * G1_DEBRIS]; std::fill(std::begin(o), std::end(o), 0.f); if (!pret()) return nullptr; for (size_t k = 0; k < Parc::NB_DEBRIS; ++k) { const auto& d = g_m->parc->debris[k]; float* q = o + k * G1_DEBRIS; q[0] = -1; if (!d.actif) continue; const float t[] = {float(d.vehicule), float(d.piece), d.age, float(d.p.x - g_m->origineX), float(d.p.y), float(d.p.z - g_m->origineZ), float(d.q[0]), float(d.q[1]), float(d.q[2]), float(d.q[3]), float(d.centre.x), float(d.centre.y), float(d.centre.z), d.boite[0], d.boite[1], d.boite[2], d.boite[3], d.boite[4], d.boite[5], float(std::sqrt(pt(d.v, d.v))), float(d.v.x), float(d.v.y), float(d.v.z), float(d.w.x), float(d.w.y), float(d.w.z), float(d.numero % 1000000), 0.f}; std::copy(std::begin(t), std::end(t), q); } return o;
}
const float* g1_vehicule_trains(int i) {
  static float o[16 * 8]; if (!pret() || i < 0 || size_t(i) >= g_m->parc->V.size()) return nullptr; std::fill(o, o + 128, 0.f); const Vehicule& v = g_m->parc->V[size_t(i)]; const VehiculeCfg& c = g_m->parc->cfg(v); const int pe = c.genre == Genre::DeuxRoues ? 1 : 2; const double s0 = c.course * 0.45;
  for (size_t k = 0; k < v.roues.size() && k < 16; ++k) { const auto& r = v.roues[k]; const size_t e = k / size_t(pe); if (e >= c.essieux.size()) break; const Train& t = c.trains[e ? 1 : 0]; const double x = pe == 1 ? 0 : c.xRoue(int(k)), cote = x > 0 ? 1 : -1, d = r.comp - s0; const bool rigide = t.type <= Suspension::Helicoidal && pe == 2; const double autre = rigide && (k ^ 1) < v.roues.size() ? v.roues[k ^ 1].comp : r.comp; const float q[] = {float(x + r.dx), float(c.rayon + d), float(c.essieux[e] + r.dz), r.pince, float((pe == 1 ? 0 : rigide ? (r.comp - autre) * cote / std::max(0.4, c.voie) : cote * t.carrossage * d) + r.carrossage), float(r.comp / std::max(0.01, c.course)), r.charge, float(t.type)}; std::copy(q, q + 8, o + k * 8); } return o;
}
const float* g1_vehicule_rangement(int i) { static float o[34]; if (!pret() || i < 0 || size_t(i) >= g_m->parc->V.size()) return nullptr; const auto& r = g_m->parc->V[size_t(i)].rangement; o[0] = r.seat_slots_total; o[1] = r.max_cargo_kg; o[2] = r.current_cargo_kg; for (size_t k = 0; k < 4; ++k) { o[3 + k * 3] = float(r.seat_weapons[k].weapon_id); o[4 + k * 3] = r.seat_weapons[k].ammo; o[5 + k * 3] = r.seat_weapons[k].occupied_by_pax; o[15 + k * 3] = float(r.trunk_weapons[k].weapon_id); o[16 + k * 3] = r.trunk_weapons[k].ammo; o[17 + k * 3] = r.trunk_weapons[k].weight_kg; } return o; }
int g1_vehicule_radio(int action) { return pret() && g_m->parc->radio(action); }
const char* g1_radio_nom(int k) { return k >= 0 && k < NB_CANAUX ? g_d.canaux[size_t(k)].nom.c_str() : ""; }
float g1_radio_mhz(int k) { return k >= 0 && k < NB_CANAUX ? float(g_d.canaux[size_t(k)].mhz) : 0; }
int g1_radio_pistes(int k) { return k >= 0 && k < NB_CANAUX ? int(g_d.canaux[size_t(k)].pistes.size()) : 0; }
const char* g1_radio_piste(int k, int i) { return i >= 0 && i < g1_radio_pistes(k) ? g_d.canaux[size_t(k)].pistes[size_t(i)].c_str() : ""; }
int g1_marchandises(void) { return int(g_d.marchandises.size()); }
const char* g1_marchandise_nom(int id) { for (auto& m : g_d.marchandises) if (int(m.def.id) == id) return m.nom.c_str(); return ""; }
const float* g1_vehicule_cargaison(int i) { static float o[20]; if (!pret() || i < 0 || size_t(i) >= g_m->parc->V.size()) return nullptr; const Vehicule& v = g_m->parc->V[size_t(i)]; o[0] = v.fret.total_weight_kg; o[1] = float(g_m->parc->cfg(v).coffre); double val = 0; for (size_t k = 0; k < 8; ++k) { o[4 + k * 2] = float(v.fret.lots[k].id); o[5 + k * 2] = v.fret.lots[k].quantity; val += g_m->parc->prix(v.fret.lots[k].id, v.p.x, v.p.z) * v.fret.lots[k].quantity; } o[2] = float(val); o[3] = v.bidon; return o; }
float g1_marchandise_prix(int id) { if (!pret() || id < 1 || id > 12) return 0; const Unite& u = g_m->unites[size_t(g_m->joueur)]; return float(g_m->parc->prix(wr::econ::CommodityId(id), u.x, u.z)); }
int g1_cargaison(int quoi, int id, int n) { return pret() && quoi >= 0 && quoi <= int(Negoce::Jeter) && g_m->parc->negocier(Negoce(quoi), id, n); }
int g1_cargaison_soudoyer(void) { return pret() && g_m->parc->soudoyer(); }
float g1_bourse(void) { return pret() ? float(g_m->parc->bourse) : 0; }
int g1_vehicule_proche(void) { return pret() && g_m->unites[size_t(g_m->joueur)].vehicule < 0 ? g_m->parc->proche(g_m->unites[size_t(g_m->joueur)], 1.6) : -1; }
int g1_vehicule_interagir(void) { return pret() && g_m->parc->interagir(); }
int g1_vehicule_siege(int sens) { return pret() && g_m->parc->changerSiege(sens); }
int g1_vehicule_arme(void) { return pret() && g_m->parc->changerTube(); }
const float* g1_vehicule_ouvrants(int i) { static float o[8 * G1_OUVRANT]; if (!pret() || i < 0 || size_t(i) >= g_m->parc->V.size()) return nullptr; const Vehicule& v = g_m->parc->V[size_t(i)]; const auto& O = g_m->parc->cfg(v).ouvrants; for (size_t k = 0; k < 8; ++k) { const Ouvrant& t = O[k]; const float q[G1_OUVRANT] = {t.genre == 'r' ? 1.f : t.genre == 'g' ? 2.f : 0.f, float(t.p.x), float(t.p.y), float(t.p.z), float(t.axe.x), float(t.axe.y), float(t.axe.z), t.course, float(t.poignee.x), float(t.poignee.y), float(t.poignee.z), float(t.tourelle), v.ouverture[k]}; std::copy(q, q + G1_OUVRANT, o + k * G1_OUVRANT); } return o; }
int g1_porte(void) { return pret() && g_m->pousserPorte(); }
int g1_porte_proche(void) { if (!pret()) return -1; const Unite& u = g_m->unites[size_t(g_m->joueur)]; const int k = u.vehicule >= 0 ? -1 : g_m->porteProche(u); return k < 0 ? -1 : g_m->portes[size_t(k)].but != 0; }
int g1_vehicule_ouvrir(int piece) { return pret() && g_m->parc->ouvrir(piece); }
int g1_vehicule_ouvrant_proche(void) { if (!pret()) return -1; int v = -1; const int k = g_m->parc->ouvrantProche(g_m->unites[size_t(g_m->joueur)], &v); return k < 0 || v < 0 ? -1 : v * 8 + k; }
static const Vehicule* vehiculeApi(int i) { return pret() && i >= 0 && size_t(i) < g_m->parc->V.size() ? &g_m->parc->V[size_t(i)] : nullptr; }
const float* g1_vehicule_commandes(int i) { static float o[G1_BOUTONS * G1_COMMANDE]; static_assert(G1_BOUTONS == NB_BOUTONS); const Vehicule* v = vehiculeApi(i); if (!v) return nullptr; const auto& C = g_m->parc->cfg(*v).commandes; for (size_t k = 0; k < G1_BOUTONS; ++k) { const Commande& t = C[k]; const float q[G1_COMMANDE] = {t.genre == 'r' ? 1.f : t.genre == 'g' ? 2.f : 0.f, float(t.p.x), float(t.p.y), float(t.p.z), float(t.axe.x), float(t.axe.y), float(t.axe.z), t.course, float(t.centre.x), float(t.centre.y), float(t.centre.z), float(t.porteuse), v->boutons[k]}; std::copy(q, q + G1_COMMANDE, o + k * G1_COMMANDE); } return o; }
int g1_vehicule_bouton(int b, int sens) { return pret() && g_m->parc->actionner(b, sens); }
int g1_vehicule_bouton_vise(float ox, float oy, float oz, float dx, float dy, float dz) { return pret() ? g_m->parc->boutonVise({double(ox) + g_m->origineX, oy, double(oz) + g_m->origineZ}, {dx, dy, dz}) : -1; }
const float* g1_vehicule_habitacle(int i) { static float o[19]; const Vehicule* v = vehiculeApi(i); if (!v) return nullptr; const bool d = v->actifs >> Detresse & 1; const float t = v->essuieT; const float q[] = {v->glaces[0], v->glaces[1], v->glaces[2], v->glaces[3], float(v->clignoAllume && (d || v->cligno < 0)), float(v->clignoAllume && (d || v->cligno > 0)), t < 0.5f ? t * 2 : 2 - t * 2, float(v->actifs >> FeuxRoute & 1), float(v->actifs >> Degivrage & 1), float(v->actifs >> Brouillard & 1), float(v->actifs >> Ventilateur & 1)}; std::copy(q, q + 11, o); std::copy(v->poignees.begin(), v->poignees.end(), o + 11); return o; }
int g1_vehicule_peindre(int v, int c1, int c2) { return pret() && g_m->parc->peindre(v, uint32_t(c1), c2); }
int g1_vehicule_decalquer(int v, const char* json) {
  if (!pret() || !json) return -1; const auto j = nlohmann::json::parse(json, nullptr, false); if (j.is_discarded() || !j.is_object()) return -1; Decalque d; const auto vec = [&](const char* k, V3& x) { const auto i = j.find(k); if (i == j.end() || !i->is_array() || i->size() != 3) return false; for (const auto& e : *i) if (!e.is_number()) return false; x = {(*i)[0].get<double>(), (*i)[1].get<double>(), (*i)[2].get<double>()}; return true; };
  const auto nb = [&](const char* k, float& x) { const auto i = j.find(k); if (i != j.end() && i->is_number()) x = i->get<float>(); }; const auto st = [&](const char* k, std::string& x) { const auto i = j.find(k); if (i != j.end() && i->is_string()) x = i->get<std::string>(); };
  st("image", d.image); st("piece", d.piece); if (!vec("p", d.p) || !vec("n", d.n)) return -1; vec("haut", d.haut); if (const auto i = j.find("taille"); i != j.end() && i->is_array() && i->size() == 2 && (*i)[0].is_number() && (*i)[1].is_number()) { d.largeur = (*i)[0].get<float>(); d.hauteur = (*i)[1].get<float>(); } nb("opacite", d.opacite); nb("usure", d.usure); d.opacite = std::clamp(d.opacite, 0.f, 1.f); d.usure = std::clamp(d.usure, 0.f, 1.f); if (const auto i = j.find("miroir"); i != j.end() && i->is_boolean()) d.miroir = i->get<bool>();
  return g_m->parc->decalquer(v, d);
}
int g1_vehicule_decalque_effacer(int v, int k) { return pret() && g_m->parc->effacerDecalque(v, k); }
const char* g1_vehicule_decalque(int i, int k) { static std::string s; const Vehicule* v = vehiculeApi(i); if (!v || k < 0 || size_t(k) >= v->decalques.size()) return ""; const Decalque& d = v->decalques[size_t(k)]; nlohmann::json j; j["image"] = d.image; j["piece"] = d.piece; j["p"] = {d.p.x, d.p.y, d.p.z}; j["n"] = {d.n.x, d.n.y, d.n.z}; j["haut"] = {d.haut.x, d.haut.y, d.haut.z}; j["taille"] = {d.largeur, d.hauteur}; j["opacite"] = d.opacite; j["usure"] = d.usure; j["miroir"] = d.miroir; s = j.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace); return s.c_str(); }
const float* g1_vehicule_apparence(int i) { static float o[18]; const Vehicule* v = vehiculeApi(i); if (!v) return nullptr; const auto r = [](uint32_t c, int d) { return float(c >> d & 255) / 255; }; const Peinture& p = v->peinture; const float q[] = {float(v->apparence), r(v->couleur, 16), r(v->couleur, 8), r(v->couleur, 0), v->couleur2Mise ? r(v->couleur2, 16) : -1, v->couleur2Mise ? r(v->couleur2, 8) : -1, v->couleur2Mise ? r(v->couleur2, 0) : -1, p.rugosite, p.rugositeVernis, p.reflectance, p.reflectanceVernis, p.vernis, p.metal, p.paillettes, v->verre.rugosite, v->verre.reflectance, v->verre.poussiere, float(v->decalques.size())}; std::copy(q, q + 18, o); return o; }
int g1_vehicule_ranger(int e, int nature, int place, int deposer) { return pret() && g_m->parc->ranger(e, nature, place, deposer != 0); }
static std::vector<Parc::ArmeRangee> b_rangees; static std::vector<float> b_range, b_gestes;
int g1_armes_rangees_count(void) { if (!pret()) return 0; g_m->parc->armesRangees(b_rangees); return int(b_rangees.size()); }
const float* g1_armes_rangees(void) {
  b_range.resize(b_rangees.size() * G1_STRIDE_RANGEE + 1); for (size_t i = 0; i < b_rangees.size(); ++i) { const auto& r = b_rangees[i]; const float q[G1_STRIDE_RANGEE] = {float(r.v), float(r.nature), float(r.place), float(r.arme), float(r.munitions), r.etat, float(r.p.x - g_m->origineX), float(r.p.y), float(r.p.z - g_m->origineZ), float(r.canon.x), float(r.canon.y), float(r.canon.z), float(r.haut.x), float(r.haut.y), float(r.haut.z), float(r.visible) + 2 * float(r.noircie)}; std::copy(q, q + G1_STRIDE_RANGEE, &b_range[i * G1_STRIDE_RANGEE]); } return b_range.data();
}
const float* g1_vehicule_soutes(int i) {
  static float o[25]; const Vehicule* v = vehiculeApi(i); if (!v) return nullptr; const auto& S = g_m->parc->cfg(*v).soutes; std::fill(o, o + 25, 0.f); o[0] = float(S.size()); for (size_t k = 0; k < S.size() && k < 2; ++k) { const Soute& s = S[k]; const float q[12] = {float(s.type), float(s.fixe), float(s.expose), s.angle, float(g_m->parc->souteVisible(*v, int(k))), float(s.ancres.size()), float(s.acces.x), float(s.acces.y), float(s.acces.z), float(s.feu.x), float(s.feu.y), float(s.feu.z)}; std::copy(q, q + 12, o + 1 + k * 12); } return o;
}
static const float* gestesDe(const std::vector<Unite>& U, std::vector<float>& b_gestes) {
  b_gestes.assign(U.size() * G1_STRIDE_GESTE + 1, 0.f); Parc& P = *g_m->parc;
  for (size_t i = 0; i < U.size(); ++i) { const Unite& u = U[i]; const int k = u.gv.quoi ? u.gv.vehicule : u.vehicule; float* o = &b_gestes[i * G1_STRIDE_GESTE]; o[12] = -1; if (u.main.suit) { o[43] = 1; o[44] = u.main.cap; } if (k < 0 || size_t(k) >= P.V.size()) continue; const Vehicule& v = P.V[size_t(k)]; const Axes A = axesDe(v); const V3 s = P.siege(v, u.gv.quoi && u.gv.siege >= 0 ? u.gv.siege : u.siege);
    const float q[16] = {float(u.gv.quoi), u.gv.t, float(P.posture(u)), v.angleVolant, float(s.x - g_m->origineX), float(s.y), float(s.z - g_m->origineZ), float(datan2(A.a.x, A.a.z)), float(u.gv.dx), float(u.gv.dy), float(u.gv.dz), u.gv.lacet, float(k), 0, 0, 0}; std::copy(q, q + 16, o); const auto& W = P.cfg(v).prise; const int sg = u.gv.quoi && u.gv.siege >= 0 ? u.gv.siege : u.siege; if (sg == 0 && W[6] > 0) { const V3 c = P.origine(v) + A.versMonde({W[0], W[1], W[2]}), n = A.versMonde({W[3], W[4], W[5]}); o[16] = float(c.x - g_m->origineX); o[17] = float(c.y); o[18] = float(c.z - g_m->origineZ); o[19] = float(n.x); o[20] = float(n.y); o[21] = float(n.z); o[22] = W[6]; o[24] = W[7]; o[25] = W[8]; if (const auto& G = P.cfg(v).guidon; W[3] == 0 && W[4] == 0 && G[7] != 0) {   // les poignées tournent avec la fourche
        const V3 piv{G[3], G[4], G[5]}, x{G[6], G[7], G[8]}; const double t = -v.braquage, ct = dcos(t), st = dsin(t); const auto tourne = [&](const V3& p) { return p * ct + V3{x.y * p.z - x.z * p.y, x.z * p.x - x.x * p.z, x.x * p.y - x.y * p.x} * st + x * ((x.x * p.x + x.y * p.y + x.z * p.z) * (1 - ct)); };
        for (int k = 0; k < 2; ++k) { const double s2 = k ? -1 : 1; const V3 q2 = P.origine(v) + A.versMonde(piv + tourne(V3{W[0] * s2, W[1], W[2]} - piv)), d2 = A.versMonde(tourne({G[0] * s2, G[1], G[2]})); float* z = o + (k ? 26 : 16); z[0] = float(q2.x - g_m->origineX); z[1] = float(q2.y); z[2] = float(q2.z - g_m->origineZ); z = o + (k ? 32 : 29); z[0] = float(d2.x); z[1] = float(d2.y); z[2] = float(d2.z); } } } o[23] = float(P.cfg(v).genre);
    if (V3 a, n; P.garniture(v, sg, a, n)) { o[45] = 1; o[46] = float(a.x - g_m->origineX); o[47] = float(a.y); o[48] = float(a.z - g_m->origineZ); o[49] = float(n.x); o[50] = float(n.y); o[51] = float(n.z); } surBattant(u, o + 52);
    if (V3 a, b; u.gv.quoi && P.passage(v, u.gv.siege, a, b)) { const V3 W1 = P.origine(v) + A.versMonde(a), W2 = P.origine(v) + A.versMonde(b); if (!wr::veh::leaving(wr::veh::Move(u.gv.quoi)) || dhypot(u.x - W2.x, u.z - W2.z) < 0.8) { o[36] = 1; o[37] = float(W1.x - g_m->origineX); o[38] = float(W1.y); o[39] = float(W1.z - g_m->origineZ); o[40] = float(W2.x - g_m->origineX); o[41] = float(W2.y); o[42] = float(W2.z - g_m->origineZ); } }
    if (wr::veh::stowing(wr::veh::Move(u.gv.quoi))) { const Soute* S = P.soute(v, u.gv.soute); V3 c = S && size_t(u.gv.place) < S->ancres.size() ? P.origine(v) + A.versMonde(S->ancres[size_t(u.gv.place)].p) : s; if (S && S->piece >= 0 && u.gv.t < wr::veh::handle_s(wr::veh::Move::Stow)) c = P.poignee(v, S->piece); o[13] = float(c.x - g_m->origineX); o[14] = float(c.y); o[15] = float(c.z - g_m->origineZ); } }
  return b_gestes.data();
}
const float* g1_unites_gestes(void) { return pret() ? gestesDe(g_m->unites, b_gestes) : nullptr; }
const float* g1_civils_gestes(void) { static std::vector<float> b; return pret() ? gestesDe(g_m->civils, b) : nullptr; }
int g1_vehicule_soute_proche(int* q) { int s = 0; const int k = pret() ? g_m->parc->souteProche(s) : -1; if (q) *q = s; return k; }
int g1_vehicule_echange(int deposer) { return pret() && g_m->parc->echange(deposer != 0); }
double g1_vehicule_valeur(int i) { const Vehicule* v = vehiculeApi(i); return v ? g_m->parc->valeur(*v) : 0; }
int g1_vehicule_vendre(void) { return pret() && g_m->parc->vendreVehicule(); }
int g1_vehicule_acheter(const char* id) { return pret() && id && g_m->parc->acheterVehicule(id); }
int g1_vehicule_personnaliser(int quoi, int valeur, const char* t) { return pret() && g_m->parc->personnaliser(quoi, valeur, t ? t : ""); }
const char* g1_vehicule_plaque(int i) { const Vehicule* v = vehiculeApi(i); return v ? v->plaque.c_str() : ""; }
int g1_vehicule_phares(void) { if (!pret()) return 0; const int k = g_m->unites[size_t(g_m->joueur)].vehicule; if (k < 0) return 0; bool& p = g_m->parc->V[size_t(k)].phares; p = !p; return p; }
int g1_vehicule_atteler(void) { if (!pret()) return 0; const int k = g_m->unites[size_t(g_m->joueur)].vehicule; return k >= 0 && g_m->parc->atteler(k); }
int g1_vehicule_creer(const char* id, float x, float z, float lacet) { return pret() ? g_m->parc->creer(std::string(id ? id : ""), x + g_m->origineX, z + g_m->origineZ, lacet, g_m->D.scenario.factionJoueur) : -1; }
void g1_vehicule_essai(int i, int quoi, float force) { if (!pret() || i < 0 || size_t(i) >= g_m->parc->V.size()) return; auto& P = *g_m->parc; Vehicule& v = P.V[size_t(i)]; if (quoi == 0) P.exploser(v); else if (quoi == 11) P.eclater(v); else if (quoi == 1) P.enflammer(v); else if (quoi == 10) { v.gaz = force; v.marche = true; } else if (quoi == 2) P.choc(v, {0.3, 0.6, P.cfg(v).zAvant}, {0, 0, -1}, force); else if (quoi == 3) P.choc(v, {P.cfg(v).l * 0.5, 0.7, 0.2}, {-1, 0, 0}, force); else if (quoi == 4 && force >= 0 && force < 8 && P.cfg(v).ouvrants[size_t(force)].genre) v.ouvertes |= 1u << int(force); else if (quoi == 8) { if (!v.tubes.empty()) { v.tube = std::clamp(int(force), 0, int(v.tubes.size()) - 1); P.tirerTube(v, -1, false); } } else if (quoi == 9) { v.azimut = force; } else if (quoi == 5) v.phares = true; else if (quoi == 7) { const auto& c = P.cfg(v); v.p.y = g_m->hauteur(v.p.x, v.p.z) + force; v.tr = float(c.trMax); v.marche = true; v.freinMain = false; v.gaz = 0.7f; v.viseAz = datan2(axesDe(v).a.x, axesDe(v).a.z); if (c.genre == Genre::Avion) v.v = axesDe(v).a * 170; } else if (quoi == 6 && force >= 0 && force < 8) P.casser(v, int(force)); }
int g1_autodirecteur(void) { return pret() && g_m->autodirecteur.cible >= 0 ? (g_m->autodirecteur.t >= 0.8f ? 2 : 1) : 0; }
int g1_conteneur_modeles(void) { return int(g_d.conteneurs.cfgs.size()); }
static const ConteneurCfg* modeleC(int i) { return i >= 0 && size_t(i) < g_d.conteneurs.cfgs.size() ? &g_d.conteneurs.cfgs[size_t(i)] : nullptr; }
const char* g1_conteneur_modele_id(int i) { const auto* c = modeleC(i); return c ? c->id.c_str() : ""; }
const char* g1_conteneur_modele_nom(int i) { const auto* c = modeleC(i); return c ? c->nom.c_str() : ""; }
const float* g1_conteneur_fiche(int i) {
  static float o[G1_CONTENEUR_FICHE]; const auto* c = modeleC(i); if (!c) return nullptr; std::fill(std::begin(o), std::end(o), 0.f); const float t[] = {float(c->archetype), float(c->L), float(c->h), float(c->l), c->masse, float(c->charniere.x), float(c->charniere.y), float(c->charniere.z), float(c->axe.x), float(c->axe.y), float(c->axe.z), c->course, float(c->plateau.x), float(c->plateau.y), float(c->plateau.z), float(c->ancres.size())}; std::copy(std::begin(t), std::end(t), o);
  for (size_t k = 0; k < c->ancres.size(); ++k) { const AncreCfg& a = c->ancres[k]; const float q[G1_ANCRE] = {float(a.p.x), float(a.p.y), float(a.p.z), float(a.avant.x), float(a.avant.y), float(a.avant.z), float(a.haut.x), float(a.haut.y), float(a.haut.z), float(a.appui[0]), float(a.appui[1]), float(a.appui[2]), a.plateau ? 1.f : 0.f}; std::copy(std::begin(q), std::end(q), o + 16 + k * G1_ANCRE); } return o;
}
int g1_conteneur_objets(void) { return int(g_d.conteneurs.objets.size()); }
static const ObjetCfg* objetC(int i) { return i >= 0 && size_t(i) < g_d.conteneurs.objets.size() ? &g_d.conteneurs.objets[size_t(i)] : nullptr; }
const char* g1_conteneur_objet_id(int i) { const auto* o = objetC(i); return o ? (o->pile.empty() ? o->id.c_str() : o->pile.c_str()) : ""; }
const char* g1_conteneur_objet_nom(int i) { const auto* o = objetC(i); return o ? o->nom.c_str() : ""; }
int g1_conteneur_objet_pile(int i) { const auto* o = objetC(i); return o && !o->pile.empty(); }
int g1_conteneurs_count(void) { return pret() ? int(g_m->conteneurs->C.size()) : 0; }
const float* g1_conteneurs(void) {
  if (!pret()) return nullptr; const auto& P = *g_m->conteneurs; b_cont.assign(P.C.size() * G1_STRIDE_CONTENEUR + 1, 0.f);
  for (size_t i = 0; i < P.C.size(); ++i) { const Conteneur& c = P.C[i]; float* o = &b_cont[i * G1_STRIDE_CONTENEUR]; const float t[] = {float(c.cfg), float(c.x - g_m->origineX), float(c.y), float(c.z - g_m->origineZ), c.lacet, c.ouverture, float(int(c.ou)), float(c.vehicule), float(c.faction), P.masse(c), P.visible(c) ? 1.f : 0.f, c.ouvert ? 1.f : 0.f}; std::copy(std::begin(t), std::end(t), o);
    for (int k = 0; k < NB_CASES; ++k) { const Case& q = c.cases[size_t(k)]; float* e = o + 12 + k * 5; e[0] = float(q.genre); e[1] = float(q.quoi); e[2] = float(q.n); e[3] = float(q.plein); e[4] = float(q.munitions); } } return b_cont.data();
}
int g1_conteneur_proche(int* place) { if (place) *place = -1; if (!pret() || g_m->conteneurs->C.empty() || g_m->mode == Mode::Strategique) return -1; const Unite& u = g_m->unites[size_t(g_m->joueur)]; return u.vehicule >= 0 || g_m->conteneurs->porte >= 0 || u.etat == EtatUnite::Mort ? -1 : g_m->conteneurs->vise(u, place); }
int g1_conteneur_porte(void) { return pret() ? g_m->conteneurs->porte : -1; }
int g1_conteneur_ouvrir(void) { return pret() && g_m->conteneurs->ouvrir(); }
int g1_conteneur_prendre(void) { return pret() && g_m->conteneurs->prendre(); }
int g1_conteneur_deposer(void) { return pret() && g_m->conteneurs->deposer(); }
int g1_conteneur_porter(void) { return pret() && g_m->conteneurs->porter(); }
int g1_conteneur_creer(const char* id, const char* camp, float x, float z, float lacet) { return pret() && id && camp ? g_m->conteneurs->creer(g_m->D.conteneurs.cfg(id), x + g_m->origineX, z + g_m->origineZ, lacet, g_m->D.scenario.factionJoueur, camp) : -1; }
void g1_conteneur_etat(int i, int ouvert) { if (!pret() || i < 0 || size_t(i) >= g_m->conteneurs->C.size()) return; Conteneur& c = g_m->conteneurs->C[size_t(i)]; c.ouvert = ouvert != 0; c.force = true; }
unsigned g1_hash(void) {   // FNV-1a sur les grandeurs principales (arrondies au mm / centime pour rester portable)
  if (!pret()) return 0; uint32_t h = 2166136261u; auto mix = [&](int64_t v) { for (int k = 0; k < 8; ++k) { h ^= uint8_t(v >> (8 * k)); h *= 16777619u; } };
  for (auto& u : g_m->unites) { mix(std::llround(u.x * 1000)); mix(std::llround(u.z * 1000)); mix(std::llround(u.pv * 100)); mix(int(u.etat)); mix(u.cac.geste * 4096 + std::llround(u.cac.t * 100)); mix(u.arme * 64 + u.poche.pansements * 8 + u.poche.geste); mix(std::llround(u.pose * 100) * 1024 + u.amel.packed()); }
  for (auto& a : g_m->armesSol) { mix(std::llround(a.x * 1000)); mix(std::llround(a.z * 1000)); mix(a.arme * 4096 + a.munitions); }
  for (auto& q : g_m->nappes) { mix(std::llround(q.x * 1000)); mix(std::llround(q.t * 1000)); }
  for (auto& d : g_m->divisions->liste) { mix(int(d.etat)); mix(std::llround(d.d.supply_ratio * 1000)); mix(int64_t(d.trace.size())); }
  for (auto& u : g_m->civils) { mix(std::llround(u.x * 1000)); mix(std::llround(u.z * 1000)); mix(std::llround(u.pv * 100)); }
  for (auto& f : g_m->factions) { mix(std::llround(f.tresor)); mix(std::llround(f.stabilite * 1e4)); }
  for (auto& s : g_m->structures) mix(std::llround(s.pv * 10));
  for (auto& q : g_m->strat->secteurs) { mix(std::llround(q.s.morale * 1e4)); mix(std::llround(q.s.supply_level * 1e4)); } mix(std::llround(g_m->strat->tension * 100)); for (auto& p : g_m->strat->pistes) mix(int64_t(p.size())); for (uint8_t t : g_m->strat->traites) mix(t); for (auto& c : g_m->strat->hierarchie.clans) mix(std::llround(c.loyalty * 1e4));
  for (auto& c : g_m->convois) { mix(std::llround(c.x * 1000)); mix(std::llround(c.z * 1000)); mix(c.etat); }
  for (auto& v : g_m->parc->V) { mix(std::llround(v.p.x * 1000)); mix(std::llround(v.p.y * 1000)); mix(std::llround(v.p.z * 1000)); mix(std::llround(v.q[2] * 1e5)); mix(std::llround(v.caisse * 1e4)); mix(std::llround(v.essence * 100)); mix(v.vitres * 65536 + v.detachees); }
  { const auto& S = g_m->sac; mix(S.main); mix(std::llround(S.t * 1000)); mix(std::llround(S.l.hunger_ration * 1e4)); for (auto& i : S.l.items) mix(int64_t(i.kind) * 256 + i.quantity); }
  for (auto& c : g_m->conteneurs->C) { mix(std::llround(c.x * 1000)); mix(std::llround(c.z * 1000)); mix(std::llround(c.ouverture * 1000) * 16 + int(c.ou)); for (auto& q : c.cases) mix(((int64_t(q.quoi) * 8 + q.genre) * 100000 + q.n) * 4096 + q.munitions + q.reserve); if (c.porteur >= 0) mix(c.porteur); }
  for (auto& b : g_m->conteneurs->butins) mix(b.unite * 16 + int64_t(b.cases.size()));
  mix(int64_t(g_m->ticks)); return h;
}
}  // extern "C"

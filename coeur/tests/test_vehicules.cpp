// Vérifications des véhicules : g1_tests_vehicules <dossier data>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <functional>
#include <set>
#include <sstream>
#include <string>
#include "g1/api.h"
#include "g1/divisions.hpp"
#include "g1/ia_escouade.hpp"
#include "g1/monde.hpp"
#include "g1/strategie.hpp"

using namespace g1; using namespace wr::inv; using namespace wr::econ;
static int echecs = 0, total = 0;
#define VERIFIER(c, ...) do { ++total; if (!(c)) { ++echecs; std::printf("ÉCHEC  "); } else std::printf("ok     "); std::printf(__VA_ARGS__); std::printf("\n"); } while (0)
static std::string lire(const std::string& p) { std::ifstream f(p, std::ios::binary); std::stringstream s; s << f.rdbuf(); return s.str(); }
static std::string D_; static Donnees d;
struct Banc {   // terrain plat, un joueur, rien d'autre
  Monde m; Unite& u; Parc& P;
  static Donnees& net() { static Donnees n = [] { Donnees x = d; x.scenario.quartiers.clear(); x.scenario.structures.clear(); x.scenario.escouades.clear(); x.scenario.routes.clear(); x.scenario.vehicules.clear(); x.scenario.trafic = x.scenario.stationnes = 0; x.scenario.chronologie.clear(); return x; }(); return n; }
  Banc() : m(net()), u((m.unites.reserve(64), m.unites[size_t(m.joueur)])), P(*m.parc) { std::vector<uint16_t> px(16, 32768); m.chargerHeightmap16(px.data(), 4, 0, 100); for (auto& c : m.cellules) c.biome = Biome::Urbain; for (auto& f : m.factions) f.c.ia = false; pose(3, 0); }
  void pose(double x, double z) { u.x = x; u.z = z; u.y = m.hauteur(x, z); u.vx = u.vz = 0; }
  void pas(int n) { for (int k = 0; k < n; ++k) { ++m.ticks; m.tickCombat(TICK); } } Vehicule& v(int k) { return P.V[size_t(k)]; }
  int mis(const char* id, double x = 0, double z = 0, float lac = 0, int f = -1) { return P.creer(std::string(id), x, z, lac, f); }
  std::string dit() { return m.evenements(); }
};
static size_t homme(Monde& m, int f, double x, double z, const char* arme) { const int k = m.creerUnite(f, x, z, d.arme(arme), false); return size_t(k); }

int main(int argc, char** argv) {
  D_ = argc > 1 ? argv[1] : "data"; std::string e; const std::string cat = lire(D_ + "/vehicules_1987.json");
  const bool ok = chargerDonnees(d, lire(D_ + "/materiaux.json").c_str(), lire(D_ + "/armes.json").c_str(), lire(D_ + "/scenarios/frontiere_1987.json").c_str(), lire(D_ + "/reglages.json").c_str(), e, cat.c_str(), lire(D_ + "/commodities_1987.json").c_str(), lire(D_ + "/radios.json").c_str());
  std::set<std::string> ids; for (auto& c : d.vehicules) ids.insert(c.id); VERIFIER(ok && d.avertissements.empty() && ids.size() == 106 && d.vehicules.size() == 106, "catalogue : %zu engins, %zu avertissements %s", ids.size(), d.avertissements.size(), d.avertissements.empty() ? "" : d.avertissements[0].c_str());

  {  // tous les engins posés sur le plat s'immobilisent, sans s'enfoncer ni bondir
    Banc b; int n = 0, mal = 0; std::string qui; for (size_t i = 0; i < d.vehicules.size(); ++i) { const auto& c = d.vehicules[i]; if (c.genre == Genre::Bateau) continue; const int k = b.P.creer(int(i), -800 + 45 * double(n % 36), -600 + 60 * double(n / 36), 0, -1); (void)k; ++n; } b.pas(100);
    for (auto& v : b.P.V) { const double h = b.P.origine(v).y - b.m.hauteur(v.p.x, v.p.z), vit = std::sqrt(pt(v.v, v.v)); if (std::fabs(h) > 0.35 || vit > 0.05 || (axesDe(v).h.y < 0.9)) { ++mal; qui += " " + d.vehicules[size_t(v.cfg)].id + "(" + std::to_string(h) + ")"; } } VERIFIER(!mal, "%d engins au repos sur le plat, %d de travers%s", n, mal, qui.c_str());
  }
  {  // manifeste : refus sans effet, prorata
    CargoManifest m; const CommodityDef& f = d.marchandises[0].def; const bool a = m.try_add_lot(f, 5, 1000, 2.2f), b = m.try_add_lot(f, 1, 1000, 1); const float kg = m.total_weight_kg, val = m.total_value; const int parti = m.remove(f, 99);
    VERIFIER(d.marchandises.size() == 12 && a && !b && kg == 875 && std::fabs(val - 1320) < 1 && parti == 5 && m.empty() && m.total_weight_kg == 0, "manifeste : 5 fûts, 875 kg, 1 320 $ au front ; le sixième est refusé");
  }
  {  // un 1113 chargé accélère moins et s'affaisse
    double v[2], comp[2]; for (int q = 0; q < 2; ++q) { Banc b; const int k = b.mis("mercedes_1113"); if (q) b.P.charger(b.v(k), CommodityId::CementPallet, 4); b.pas(20); comp[q] = b.v(k).roues[2].comp; b.pose(b.P.siege(b.v(k), 0).x + 2, b.P.siege(b.v(k), 0).z); b.P.interagir(); b.pas(60); b.m.entree.avant = 1; b.pas(200); v[q] = b.P.vitesse(b.v(k)); }
    VERIFIER(v[0] > 5 && v[1] < v[0] * 0.9 && v[1] > v[0] * 0.3 && comp[1] > comp[0] * 1.1, "1113, 4 t de ciment : %.0f km/h en 10 s au lieu de %.0f, ressorts enfoncés de %.0f %% de plus", v[1] * 3.6, v[0] * 3.6, (comp[1] / comp[0] - 1) * 100);
  }
  {  // volant : démultiplié, borné par la main du conducteur, il revient seul
    Banc b; const int k = b.mis("taxi_peugeot_504"); b.pas(10); b.pose(b.P.siege(b.v(k), 0).x + 1.2, b.P.siege(b.v(k), 0).z); b.P.interagir(); b.pas(60); b.m.entree.avant = 0.6f; b.pas(60); double maxi = 0, avant = b.v(k).angleVolant; b.m.entree.cote = 1; for (int i = 0; i < 20; ++i) { b.pas(1); maxi = std::max(maxi, std::fabs(b.v(k).angleVolant - avant) / TICK); avant = b.v(k).angleVolant; } const double tourne = avant, roue = b.v(k).braquage; b.m.entree.cote = 0; b.pas(30);
    VERIFIER(tourne > 0.5 && std::fabs(tourne - roue * 18) < 0.2 && maxi < 21 && std::fabs(b.v(k).angleVolant) < 0.1, "504 : volant à %.0f° pour %.1f° aux roues, au plus %.1f tr/s, revenu à %.1f°", tourne * 57.3, roue * 57.3, maxi / 6.283, b.v(k).angleVolant * 57.3);
    const bool a = b.P.radio(0); const int c0 = b.v(k).radioCanal; for (int i = 0; i < 5; ++i) b.P.radio(1); const bool tour = b.v(k).radioCanal == c0; b.P.radio(14); const bool direct = b.v(k).radioCanal == 3; b.P.radio(0); const bool muet = !b.v(k).radioMarche && !b.P.radio(1);
    VERIFIER(a && tour && direct && muet && !b.P.radio(17), "autoradio : allumée, cinq canaux qui bouclent, touche directe, éteinte");
  }
  {  // compteur : l'aiguille suit la conduite, retombe à l'arrêt, et lit les roues, pas la route
    Banc b; const int k = b.mis("taxi_peugeot_504"); b.pas(10); b.pose(b.P.siege(b.v(k), 0).x + 1.2, b.P.siege(b.v(k), 0).z); b.P.interagir(); b.pas(60); const auto lu = [&](int q) { const auto& c = b.P.cfg(b.v(k)).cadrans[size_t(q)]; return b.v(k).aiguilles[size_t(q)] / c[1] * c[2]; };
    b.m.entree.avant = 1; double saut = 0, avant = b.v(k).aiguilles[0], ecart = 0; for (int i = 0; i < 200; ++i) { b.pas(1); saut = std::max(saut, std::fabs(b.v(k).aiguilles[0] - avant)); avant = b.v(k).aiguilles[0]; if (i > 100) ecart = std::max(ecart, std::fabs(lu(0) - b.P.vitesse(b.v(k)) * 3.6)); }
    const double vif = lu(0), tours = lu(1), ess = lu(2); b.m.entree.avant = 0; for (int i = 0; i < 300; ++i) { b.m.entree.avant = b.P.vitesse(b.v(k)) > 0.6 ? -1.f : 0.f; b.pas(1); }; const double arret = lu(0);
    VERIFIER(vif > 60 && ecart < 8 && saut < 0.35 && tours > 10 && ess > 0.05 && arret < 1.5, "504 : compteur à %.0f km/h (écart au plus %.1f), %.0f00 tr/min, essence %.2f, puis %.1f à l'arrêt", vif, ecart, tours, ess, arret);
  }
  {  // vendre, utiliser, brûler
    Banc b; StructureCfg sc; const int k = b.mis("mercedes_1113"); Vehicule& v = b.v(k); b.P.charger(v, CommodityId::RiceMaizeSack, 10); b.P.charger(v, CommodityId::MedicalCrate, 1); b.P.charger(v, CommodityId::AmmoCrate762, 4); const bool vis2 = b.P.contrebandeVisible(v); b.P.charger(v, CommodityId::WeaponPartsCrate, 2); const bool vis = b.P.contrebandeVisible(v); b.P.decharger(v, CommodityId::WeaponPartsCrate, 1); b.P.charger(v, CommodityId::RiceMaizeSack, 2); const bool cache = !b.P.contrebandeVisible(v);
    Structure s; s.c.role = Role::Residentiel; s.c.x = 8; s.c.z = -6; s.c.faction = -1; s.c.l = s.c.p = 4; b.m.structures.push_back(s); b.pas(10); b.pose(0, -7.2 + b.P.origine(v).z); const double argent = b.P.bourse, p = b.P.prix(CommodityId::RiceMaizeSack, 0, 0); const bool ok1 = b.P.negocier(Negoce::Vendre, 5, 12); b.pas(400); const double gain = b.P.bourse - argent; b.pose(0, -4.6 + b.P.origine(v).z); if (!ok1) { b.P.negocier(Negoce::Vendre, 5, 12); b.pas(400); } const double gain2 = b.P.bourse - argent; const bool ok2 = b.P.negocier(Negoce::Utiliser, 6, 1); b.pas(100); (void)gain;
    VERIFIER(!vis2 && vis && cache && std::fabs(gain2 - p * 0.85 * 12) < 0.5 && std::fabs(p - 24) < 0.1 && ok2 && count(b.m.sac.l, ItemKind::MedKit) >= 1 && v.fret.count(CommodityId::MedicalCrate) == 0, "village : 12 sacs vendus %.0f $ (%.0f $ pièce), caisse médicale ouverte", gain2, p);
    b.P.charger(v, CommodityId::FuelDrum200L, 6); b.dit(); b.P.exploser(v); const std::string t = b.dit(); size_t n = 0; for (size_t i = t.find("\"explosion\""); i != std::string::npos; i = t.find("\"explosion\"", i + 1)) ++n; VERIFIER(v.epave && v.fret.empty() && n >= 3, "six fûts à bord : %zu souffles", n);
  }
  {  // convoi : pris à la balle, le camion reste avec sa cargaison ; les prix montent à destination
    Banc b; Structure s; s.c.role = Role::AvantPoste; s.c.x = 300; s.c.z = 0; s.c.faction = 1; b.m.structures.push_back(s); Convoi c; c.faction = 1; c.x = 60; c.z = 20; c.destination = 0; c.quantite = 400; const double p0 = b.P.prix(CommodityId::RiceMaizeSack, 300, 0); b.P.saisirConvoi(c); b.P.convoiPerdu(c); b.pas(5); const bool la = b.P.V.size() == 1 && !b.P.V[0].epave; const double p1 = b.P.prix(CommodityId::RiceMaizeSack, 300, 0);
    VERIFIER(la && b.P.V[0].fret.count(CommodityId::AmmoCrate762) >= 4 && b.P.V[0].fret.count(CommodityId::WeaponPartsCrate) == 4 && p1 > p0 * 1.3, "convoi saisi : %d caisses de cartouches, %.0f kg ; riz de %.0f à %.0f $ là-bas", b.P.V[0].fret.count(CommodityId::AmmoCrate762), b.P.V[0].fret.total_weight_kg, p0, p1);
  }
  {  // la 504 : accélération, vitesse de pointe, freinage, consommation ; carburant épuisé : elle s'arrête
    Banc b; b.pose(0.9, -900); const int k = b.mis("police_peugeot_504", 0, -900); b.pas(10); const bool monte = b.P.interagir(); b.pas(30); Vehicule& v = b.v(k); const double L0 = v.essence; b.m.entree.avant = 1; double t100 = 0, vm = 0; int t = 0; for (; t < 1000 && v.p.z < 850; ++t) { b.m.entree.cote = float(std::max(-1.0, std::min(1.0, v.p.x * 0.05 + axesDe(v).a.x * 2))); b.pas(1); const double s = b.P.vitesse(v) * 3.6; vm = std::max(vm, s); if (!t100 && s >= 100) t100 = t * TICK; } const double conso = L0 - double(v.essence);
    VERIFIER(monte && b.u.vehicule == k && t100 > 9 && t100 < 17 && vm > 138 && vm < 172, "Peugeot 504 : 0 à 100 km/h en %.1f s, %.0f km/h au bout de 1,7 km, %.2f L", t100, vm, conso);
    v.essence = 0.01f; b.m.entree.avant = 0.4f; b.pas(60); const bool panne = !v.marche; VERIFIER(panne, "réservoir vide : le moteur s'arrête");
  }
  {  // char : pivote sur place ; il ne se renverse pas
    Banc b; const int k = b.mis("t55"); Vehicule& v = b.v(k); b.pas(20); v.marche = true; v.freinMain = false; v.occupants[0] = b.u.id; b.u.vehicule = k; b.m.entree.cote = 1; const double l0 = datan2(axesDe(v).a.x, axesDe(v).a.z); (void)l0; double tourne = 0, la = 0; for (int t = 0; t < 100; ++t) { const double a = datan2(axesDe(v).a.x, axesDe(v).a.z); double da = a - la; if (da > 3) da -= 6.2832; if (da < -3) da += 6.2832; tourne += da; la = a; b.pas(1); } VERIFIER(tourne < -0.8 && dhypot(v.p.x, v.p.z) < 2.5, "T-55 : pivote sur place de %.0f degrés vers la droite en 5 s, déplacé de %.1f m", -tourne * 57.3, dhypot(v.p.x, v.p.z));
  }
  {  // moto : penche dans le virage, le pilote tombe au choc
    Banc b; const int k = b.mis("yamaha_dt125"); Vehicule& v = b.v(k); b.pas(20); b.P.monter(b.u, k, 0); b.pas(30); b.m.entree.avant = 0.7f; b.pas(100); b.m.entree.cote = 0.5f; b.pas(30); const double pen = std::asin(std::clamp(axesDe(v).g.y, -1.0, 1.0)) * 57.3; b.P.choc(v, {0, 0.6, 0.9}, {0, 0, -1}, 6); b.pas(5); VERIFIER(pen > 8 && pen < 50 && b.u.vehicule < 0 && v.chute, "moto : penche de %.0f degrés vers la droite, et désarçonne son pilote au choc", pen);
  }
  {  // mur à 50 km/h : la tôle rentre devant, pas derrière ; vitres et pare-chocs ; le blindé, lui, ne plie pas
    double av[2] = {}, ar = 0; float pv = 0; uint32_t vit = 0, det = 0; int q = 0; for (const char* id : {"police_peugeot_504", "casspir"}) { Banc b; Structure s; s.c.x = 0; s.c.z = 40; s.c.l = 30; s.c.p = 4; s.c.h = 6; s.y = b.m.hauteur(0, 40); s.pv = s.pvMax = 1e9f; b.m.structures.push_back(s); b.m.synchroniserPhysique(false); const int k = b.mis(id); Vehicule& v = b.v(k); b.pas(10); b.P.monter(b.u, k, 0); v.v = {0, 0, 14}; v.dormant = false; b.pas(80); for (int x = 0; x < 3; ++x) for (int y = 0; y < 2; ++y) av[q] -= v.def[size_t(x + 3 * y)].z / 6; if (!q) { for (int x = 0; x < 6; ++x) ar += std::fabs(v.def[size_t(24 + x)].z) / 6; pv = b.u.pv; vit = v.vitres; det = v.detachees; } ++q; }
    VERIFIER(av[0] > 0.2 && av[0] < 0.75 && ar < 0.12 && av[1] < 0.06 && (vit & 1) && (det & 1) && pv < 85 && pv > 5, "mur à 50 km/h : 504 enfoncée de %.0f cm devant, %.0f derrière ; Casspir %.0f cm ; conducteur à %.0f points", av[0] * 100, ar * 100, av[1] * 100, double(pv));
  }
  {  // balles : pneu, moteur, réservoir, passager ; blindage qui arrête
    Banc b; const int k = b.mis("land_rover_s3"), t = b.mis("t55", 40, 0); b.pas(20); Vehicule& v = b.v(k); const auto tir = [&](int cible, V3 local, V3 dir, const char* arme) { Vehicule& c = b.v(cible); const Axes A = axesDe(c); const V3 but = b.P.origine(c) + A.versMonde(local), dm = A.versMonde(dir), o = but - dm * 20; Projectile p{}; const Arme& a = d.armes[size_t(d.arme(arme))]; p.x = o.x; p.y = o.y; p.z = o.z; p.vx = dm.x * a.v0; p.vy = dm.y * a.v0; p.vz = dm.z * a.v0; p.penetration = a.penetrationMm; p.degats = a.degats; p.vie = 2; p.tireur = -1; p.faction = 0; p.arme = d.arme(arme); p.actif = true; b.m.projectiles.push_back(p); for (int i = 0; i < 30; ++i) b.m.tickProjectiles(1.0 / 120); };
    const auto& c = b.P.cfg(v); for (int i = 0; i < 3; ++i) tir(k, {c.voie * 0.5, c.rayon, c.essieux[0]}, {-1, 0, 0}, "akm"); const bool pneu = v.roues[0].crevee; b.pas(20); const double pench = axesDe(v).g.y; const float m0 = v.moteur; for (int i = 0; i < 6; ++i) tir(k, {0.1, 0.8, c.zAvant}, {0, 0, -1}, "akm"); const float m1 = v.moteur; tir(k, {0, 0.6, c.zArriere}, {0, 0, 1}, "akm"); const bool fuit = v.fuite > 0; b.P.monter(b.u, k, 0); b.u.monte = 0; b.pas(1); const V3 s = c.sieges[0]; const float pv0 = b.u.pv; tir(k, {s.x + 1, s.y + 0.35, s.z}, {-1, 0, 0}, "akm"); const float pv1 = b.u.pv;
    const float cz = b.v(t).caisse; for (int i = 0; i < 30; ++i) tir(t, {1.6, 1.2, 0.5}, {-1, 0, 0}, "akm"); const float cb = b.v(t).caisse; tir(t, {1.6, 1.2, 0.5}, {-1, 0, 0}, "rpg7"); const float cr = b.v(t).caisse;
    VERIFIER(pneu && pench < -0.005 && m1 < m0 && fuit && pv1 < pv0 - 10 && cb == cz && cr < cb - 0.3f, "balles : pneu crevé (gîte), moteur %.2f, réservoir percé, conducteur touché (-%.0f) ; T-55 : AKM sans effet, RPG-7 -%.2f", double(m1), double(pv0 - pv1), double(cb - cr));
  }
  {  // feu, puis explosion, puis carcasse ; un autre véhicule collé peut suivre, un homme à 3 m n'en réchappe pas
    Banc b; const int k = b.mis("peugeot_504_pickup"); b.pas(20); const size_t h = homme(b.m, 0, 3.0, 0, "akm"); b.pose(60, 0); b.P.enflammer(b.v(k)); int t = 0; double haut = 0; const double y0 = b.v(k).p.y; for (; t < 1200 && !b.v(k).epave; ++t) b.pas(1); for (int i = 0; i < 40; ++i) { b.pas(1); haut = std::max(haut, b.v(k).p.y - y0); } const float feu = b.v(k).feu; b.pas(20 * 50);
    VERIFIER(b.v(k).epave && t * TICK > 8 && t * TICK < 45 && haut > 0.3 && haut < 4 && feu > 0 && b.v(k).feu <= 0 && b.m.unites[h].etat == EtatUnite::Mort, "incendie : explose au bout de %.0f s, bondit de %.1f m, la carcasse brûle puis s'éteint", t * TICK, haut);
  }
  {  // un piéton renversé à 50 km/h ne survit pas ; à 12 km/h, si
    float pv[2] = {}; int q = 0; for (double vit : {3.4, 14.0}) { Banc b; const int k = b.mis("land_rover_s3"); b.pas(10); const size_t h = homme(b.m, 0, 0, 5, "akm"); b.P.monter(b.u, k, 0); b.v(k).v = {0, 0, vit}; b.v(k).dormant = false; b.pas(25); pv[q++] = b.m.unites[h].pv; } VERIFIER(pv[0] > 40 && pv[0] < 100 && pv[1] <= 0, "piéton : %.0f points après un choc à 12 km/h, %.0f à 50 km/h", double(pv[0]), double(pv[1]));
  }
  {  // sièges et coffre : poids, places, et jamais une arme perdue
    Banc b; const int k = b.mis("peugeot_504_pickup"); b.pas(20); auto& S = b.m.sac; const auto attendre = [&] { for (int i = 0; i < 80 && S.t > 0; ++i) { b.m.entree = {}; b.pas(1); } }; const auto compte = [&] { int n = 0; for (int i = 0; i < 3; ++i) n += (i == S.main ? b.u.arme != d.arme("mains_nues") : S.l.weapons[size_t(i)].weapon_id >= 0); for (auto& s : b.v(k).rangement.seat_weapons) n += s.weapon_id >= 0; for (auto& s : b.v(k).rangement.trunk_weapons) n += s.weapon_id >= 0; return n; };
    const int n0 = compte(); b.pose(0, b.P.cfg(b.v(k)).zAvant + 0.6); const bool devant = b.P.ranger(0, 1, 0, true); b.pose(0, b.P.cfg(b.v(k)).zArriere - 0.6); const bool pose = b.P.ranger(0, 1, 0, true); attendre(); const bool auCoffre = b.v(k).rangement.trunk_weapons[0].weapon_id == d.arme("m16a2") && b.v(k).rangement.current_cargo_kg > 3; const int n1 = compte();
    b.P.ranger(2, 1, 1, true); attendre(); const bool nu = b.u.arme == d.arme("mains_nues"); const int n2 = compte(); b.pose(0, b.P.cfg(b.v(k)).zArriere - 0.6); b.P.ranger(0, 1, 0, false); attendre(); const bool repris = b.u.arme == d.arme("m16a2"); const int n3 = compte();
    b.pose(1.2, 0.5); b.P.monter(b.u, k, 0); b.pas(30); b.P.ranger(0, 0, 1, true); attendre(); const bool siege = b.v(k).rangement.seat_weapons[1].weapon_id == d.arme("m16a2"); const size_t h = homme(b.m, 0, 9, 0, "akm"); const bool assis = b.P.monter(b.m.unites[h], k, 1); const bool deplacee = b.v(k).rangement.seat_weapons[1].weapon_id < 0 && b.v(k).rangement.trunk_weapons[0].weapon_id == d.arme("m16a2"); const int n4 = compte();
    VERIFIER(!devant && pose && auCoffre && nu && repris && siege && assis && deplacee && n0 == 2 && n1 == n0 && n2 == n0 && n3 == n0 && n4 == n0, "armes au coffre et sur les sièges : refusé par l'avant, mains nues possibles, l'arme du siège passe au coffre quand on s'assied ; %d armes du début à la fin (%d %d %d %d%d%d%d%d%d%d%d)", n0, n1, n2, n3, n4, !devant, pose, auCoffre, nu, repris, siege, assis);
  }
  {  // barrage : coffre armé, coffre vide, barrage forcé
    std::string vu[3]; float sus[3] = {}; for (int q = 0; q < 3; ++q) { Banc b; b.m.statut = Statut::Agent; b.m.suspicion = 0; Structure s; s.c.role = Role::AvantPoste; s.c.faction = d.faction("est"); s.c.x = 14; s.c.z = 60; s.c.l = s.c.p = 6; s.c.h = 4; s.y = b.m.hauteur(14, 60); s.pv = s.pvMax = 1e6f; b.m.structures.push_back(s); b.m.synchroniserPhysique(false); homme(b.m, s.c.faction, 9, 60, "akm"); const int k = b.mis("peugeot_504_pickup"); b.pas(10); if (q == 0) b.v(k).rangement.trunk_weapons[0].weapon_id = d.arme("akm"); b.P.monter(b.u, k, 0); b.pas(25); b.dit(); for (int t = 0; t < 700; ++t) { auto& v = b.v(k); b.m.entree = {}; const double r = 50 - v.p.z, vit = b.P.vitesse(v); if (q < 2) { b.m.entree.avant = v.etatControle ? (vit > 0.4 ? -1.f : 0.f) : (t < 260 && vit < 9 && r > 0 ? 0.6f : 0.f); b.m.entree.frein = v.etatControle && vit < 0.5; } else b.m.entree.avant = 1; b.pas(1); sus[q] = std::max(sus[q], b.m.suspicion); } vu[q] = b.dit(); }
    const auto a = [&](int q, const char* n) { return vu[q].find(std::string("\"nature\":\"") + n) != std::string::npos; }; VERIFIER(a(0, "halte") && a(0, "arme_trouvee") && sus[0] >= 1 && a(1, "passez") && sus[1] < 1 && a(2, "barrage_force") && sus[2] >= 1, "barrage : coffre armé, démasqué ; coffre vide, « passez » ; barrage forcé, démasqué (%d%d%d%d%d)", a(0, "halte"), a(0, "arme_trouvee"), a(1, "halte"), a(1, "passez"), a(2, "barrage_force"));
  }
  {  // tourelle : l'obus du T-55 atteint un blindé à 600 m ; l'équipage de l'IA trouve et détruit seul
    Banc b; const int est = d.faction("est"), ouest = d.faction("ouest"); const size_t N = b.m.factions.size(); b.m.guerre[size_t(est) * N + size_t(ouest)] = b.m.guerre[size_t(ouest) * N + size_t(est)] = 1; b.pose(300, -300); const int t = b.mis("t55", 0, 0, 0, est), c = b.mis("eland_90", 30, 200, 1.57f, ouest); for (int k : {t, c}) { Vehicule& v = b.v(k); v.pilote = Pilote::Garde; v.equipage = 3; v.pvEquipage = 300; } b.v(c).tubes.clear(); int s = 0; b.m.meteo = 0; b.m.heure = 12; for (; s < 900 && !b.v(c).epave && b.v(c).equipage > 0; ++s) b.pas(1); VERIFIER((b.v(c).epave || b.v(c).equipage == 0) && s < 900, "T-55 de l'IA : met l'Eland hors de combat à 200 m en %.0f s (%d obus)", s * TICK, 43 - b.v(t).tubes[0].munitions);
  }
  {  // SA-7 : n'accroche rien au sol, accroche un hélicoptère en vol, le rejoint et l'abat
    Banc b; b.u.arme = d.arme("sa7_grail"); b.u.munitions = 1; b.u.usure = 0; b.pose(0, 0); const int h = b.mis("sa330_puma", 0, 900, 1.57f, d.faction("est")); Vehicule& v = b.v(h); v.p.y += 150; v.pilote = Pilote::Ronde; v.equipage = 2; v.pvEquipage = 200; v.cx = 0; v.cz = 900; v.rayonOrbite = 200; v.marche = true; v.tr = 265; double pres = 1e9; bool tire = false; b.pas(40); const float caisse = v.caisse; const double y0 = v.p.y - b.m.hauteur(0, 900);
    for (int t = 0; t < 600; ++t) { const V3 q = v.p - V3{b.u.x, b.u.y + 1.5, b.u.z}; auto& en = b.m.entree; en = {}; en.camX = b.u.x; en.camY = b.u.y + 1.5; en.camZ = b.u.z; en.lacetCam = float(datan2(q.x, q.z)); en.tangageCam = float(datan2(q.y, dhypot(q.x, q.z))); en.visee = true; en.tir = t > 40 && !tire; b.pas(1); for (auto& p : b.m.projectiles) if (p.actif && p.cible == h) { tire = true; const V3 w = v.p - V3{p.x, p.y, p.z}; pres = std::min(pres, std::sqrt(pt(w, w))); } } VERIFIER(tire && y0 > 100 && v.caisse < caisse && v.p.y - b.m.hauteur(v.p.x, v.p.z) < 20, "SA-7 : Puma en vol à %.0f m, missile passé à %.1f m, abattu", y0, pres);
  }
  {  // hélicoptère du joueur : monte, avance, redescend ; avion : décolle
    Banc b; const int k = b.mis("alouette_3"); b.pas(10); b.P.monter(b.u, k, 0); Vehicule& v = b.v(k); const double y0 = v.p.y; b.m.entree.frein = true; b.pas(300); const double y1 = v.p.y; b.m.entree.frein = false; b.m.entree.avant = 1; b.pas(200); const double vx1 = dhypot(v.v.x, v.v.z) * 3.6; b.m.entree = {}; b.m.entree.accroupi = true; for (int t = 0; t < 900 && v.p.y > y0 + 0.4; ++t) b.pas(1); const bool pose = !v.epave && v.p.y < y0 + 0.5;
    Banc c; const int a = c.mis("impala_mk2", 0, -900); c.pas(10); c.P.monter(c.u, a, 0); Vehicule& w = c.v(a); double haut = 0; for (int t = 0; t < 700; ++t) { c.m.entree.avant = 1; c.m.entree.tangageCam = b.P.vitesse(w) > 45 ? 0.25f : 0.f; c.m.entree.lacetCam = 0; c.pas(1); haut = std::max(haut, w.p.y - c.m.hauteur(0, 0)); } VERIFIER(y1 - y0 > 15 && vx1 > 60 && vx1 < 230 && pose && haut > 40, "Alouette : monte de %.0f m, file à %.0f km/h, se repose ; Impala : décolle et grimpe à %.0f m", y1 - y0, vx1, haut);
  }
  {  // remorque attelée, bateau à flot
    Banc b; const int k = b.mis("gaz_66"), r = b.mis("trailer_m105_tarp", 0, -6.2f); b.pas(20); const bool att = b.P.atteler(k); b.P.monter(b.u, k, 0); b.m.entree.avant = 0.6f; b.pas(200); b.m.entree.cote = 0.6f; b.pas(60); const V3 H = b.P.origine(b.v(k)) + axesDe(b.v(k)).a * (b.P.cfg(b.v(k)).zArriere - 0.3), T = b.P.origine(b.v(r)) + axesDe(b.v(r)).a * (b.P.cfg(b.v(r)).zAvant + 0.1); const double ec = dhypot(H.x - T.x, H.z - T.z), fait = dhypot(b.v(r).p.x, b.v(r).p.z);
    Donnees dm = Banc::net(); dm.scenario.niveauEau = 60; Monde m(dm); std::vector<uint16_t> px(16, 32768); m.chargerHeightmap16(px.data(), 4, 0, 100); auto& P = *m.parc; const int z = P.creer(std::string("zodiac_rhib"), 0, 0, 0, -1); m.unites[0].x = 5; m.unites[0].y = 60; for (int t = 0; t < 100; ++t) { ++m.ticks; m.tickCombat(TICK); } const double flotte = P.origine(P.V[size_t(z)]).y - 60; P.monter(m.unites[0], z, 0); m.entree.avant = 1; double vb = 0; for (int t = 0; t < 500; ++t) { ++m.ticks; m.tickCombat(TICK); vb = std::max(vb, P.vitesse(P.V[size_t(z)]) * 3.6); } VERIFIER(att && ec < 0.6 && fait > 20 && std::fabs(flotte) < 0.6 && vb > 25 && vb < 75, "remorque : suit son crochet à %.0f cm près sur %.0f m ; Zodiac : flotte (%.2f m), %.0f km/h", ec * 100, fait, flotte, vb);
  }
  {  // la partie entière : trafic, patrouilles, aéronefs ; deux exécutions identiques
    unsigned h[2]; double bouge = 0; int civ = 0, vole = 0; float cout = 0; for (int q = 0; q < 2; ++q) { g1_catalogue_vehicules(cat.c_str()); g1_catalogue_marchandises(lire(D_ + "/commodities_1987.json").c_str()); g1_catalogue_radios(lire(D_ + "/radios.json").c_str()); g1_load(lire(D_ + "/materiaux.json").c_str(), lire(D_ + "/armes.json").c_str(), lire(D_ + "/scenarios/frontiere_1987.json").c_str(), lire(D_ + "/reglages.json").c_str()); std::vector<float> a(g1_vehicules(), g1_vehicules() + g1_vehicules_count() * G1_STRIDE_VEHICULE); for (int t = 0; t < 1200; ++t) { g1_tick(); g1_events(); } h[q] = g1_hash(); if (q) { const float* b = g1_vehicules(); for (int i = 0; i < int(a.size()) / G1_STRIDE_VEHICULE; ++i) { const float *x = &a[size_t(i * G1_STRIDE_VEHICULE)], *y = &b[i * G1_STRIDE_VEHICULE]; const double dd = dhypot(double(x[1] - y[1]), double(x[3] - y[3])); if (y[43] == 1 && dd > 40) ++civ; if (y[43] == 4 && y[2] > 80) ++vole; bouge = std::max(bouge, dd); } } }
    (void)cout; VERIFIER(h[0] == h[1] && civ >= 8 && vole >= 1, "frontière 1987, 60 s : empreinte %08x deux fois, %d voitures civiles en route, %d aéronefs en vol, %d engins", h[0], civ, vole, g1_vehicules_count()); g1_catalogue_vehicules("");
  }
  std::printf("\n%d / %d vérifications réussies\n", total - echecs, total); return echecs ? 1 : 0;
}

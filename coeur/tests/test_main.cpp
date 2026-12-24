// Vérifications automatiques du cœur (même esprit que gameplay_cpp/tests de r88) : g1_tests <dossier data>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <set>
#include <string>
#include "g1/api.h"
#include "g1/ia_escouade.hpp"
#include "g1/monde.hpp"
#include <wr/crafting.hpp>
#include "g1/strategie.hpp"
#include <wr/melee.hpp>
#include <memory>

using namespace g1;
static bool vivantU(const Unite& u) { return u.etat != EtatUnite::Mort; }
static int echecs = 0, total = 0;
#define VERIFIER(c, ...) do { ++total; if (!(c)) { ++echecs; std::printf("ÉCHEC  "); } else std::printf("ok     "); std::printf(__VA_ARGS__); std::printf("\n"); } while (0)

static std::string lire(const std::string& p) { std::ifstream f(p, std::ios::binary); std::stringstream s; s << f.rdbuf(); return s.str(); }
static std::string D_;
static bool charger(Donnees& d, const std::string& sc) {
  std::string e; bool ok = chargerDonnees(d, lire(D_ + "/materiaux.json").c_str(), lire(D_ + "/armes.json").c_str(), lire(D_ + "/scenarios/" + sc).c_str(), lire(D_ + "/reglages.json").c_str(), e);
  if (!ok) std::printf("chargement %s : %s\n", sc.c_str(), e.c_str());
  return ok;
}
static unsigned partie(const std::string& sc, int ticks) {
  g1_load(lire(D_ + "/materiaux.json").c_str(), lire(D_ + "/armes.json").c_str(), lire(D_ + "/scenarios/" + sc).c_str(), lire(D_ + "/reglages.json").c_str());
  g1_script(lire(D_ + "/scripts/" + g1_script_nom()).c_str(), g1_script_nom());
  for (int i = 0; i < ticks; ++i) { g1_tick(); g1_events(); }
  return g1_hash();
}

int main(int argc, char** argv) {
  D_ = argc > 1 ? argv[1] : "data";
  for (const char* sc : {"berlin_1945.json", "cuba_1958.json"}) {
    Donnees d; bool ok = charger(d, sc);
    VERIFIER(ok && d.avertissements.empty(), "%s : chargé sans champ absent (%zu avertissements)", sc, d.avertissements.size());
  }
  Donnees d; charger(d, "berlin_1945.json");

  {  // terrain : la hauteur interpolée coïncide avec les sommets ; heightmap 16 bits
    Monde m(d); const int w = m.n + 1; double x = -m.taille * 0.5 + 10 * m.cell, z = -m.taille * 0.5 + 7 * m.cell;
    VERIFIER(std::fabs(m.hauteur(x, z) - m.h[7 * w + 10]) < 1e-4, "hauteur au sommet (10,7) = %.3f m", m.hauteur(x, z));
    std::vector<uint16_t> px(64 * 64, 32768); m.chargerHeightmap16(px.data(), 64, 0, 100);
    VERIFIER(std::fabs(m.hauteur(12, -40) - 50.0) < 0.01, "MNT 16 bits uniforme 32768 sur [0, 100] m → %.2f m", m.hauteur(12, -40));
  }
  {  // balistique : chute d'une balle de fusil tirée à l'horizontale sur 300 m (gravité + traînée)
    Monde m(d); m.unites.clear(); m.projectiles.clear(); m.structures.clear();
    std::vector<uint16_t> px(16, 0); m.chargerHeightmap16(px.data(), 4, 0, 0);
    int a = d.arme("mosin_9130"); Projectile p{}; p.x = 0; p.y = 100; p.z = -500; p.vz = d.armes[a].v0; p.arme = a; p.vie = 3; p.actif = true; p.tireur = -1; p.penetration = 25; p.degats = 85;
    m.projectiles.push_back(p); double t = 0; while (m.projectiles[0].actif && m.projectiles[0].z < -200) { m.tickProjectiles(SOUS_PAS_BALISTIQUE); t += SOUS_PAS_BALISTIQUE; }
    double chute = 100 - m.projectiles[0].y, vRest = m.projectiles[0].vz;
    VERIFIER(chute > 0.5 && chute < 1.5 && vRest < 865 && vRest > 400, "Mosin à 300 m : chute %.2f m en %.3f s, vitesse restante %.0f m/s", chute, t, vRest);
  }
  {  // pénétration : bois traversé, brique arrêtée
    for (const char* mat : {"bois", "brique"}) {
      Monde m(d); m.unites.clear(); m.structures.clear(); int mi = 0; for (size_t i = 0; i < d.materiaux.size(); ++i) if (d.materiaux[i].nom == mat) mi = int(i);
      Structure s; s.c.x = 0; s.c.z = 0; s.c.l = 6; s.c.p = 0.3f; s.c.h = 6; s.c.materiau = mi; s.y = m.hauteur(0, 0); s.pv = s.pvMax = 1e9f; m.structures.push_back(s); m.synchroniserPhysique(false);
      int a = d.arme("kar98k"); Projectile p{}; p.x = 0; p.y = s.y + 1.5; p.z = -20; p.vz = d.armes[a].v0; p.arme = a; p.vie = 1; p.actif = true; p.tireur = -1; p.penetration = d.armes[a].penetrationMm; p.degats = 85;
      m.projectiles.push_back(p); for (int k = 0; k < 12; ++k) m.tickProjectiles(SOUS_PAS_BALISTIQUE);
      bool traverse = m.projectiles[0].z > 1;
      VERIFIER(traverse == (std::string(mat) == "bois"), "Kar98k contre %s : %s", mat, traverse ? "traversé" : "arrêté");
    }
  }
  {  // pont détruit → arêtes coupées → chemin plus long ou absent
    Monde m(d); int pont = -1; for (size_t i = 0; i < m.structures.size(); ++i) if (m.structures[i].c.role == Role::Pont && m.structures[i].c.x == 0) pont = int(i);
    int a = m.noeudProche(0, -300), b = m.noeudProche(0, 300); auto avant = m.chemin(a, b);
    auto longueur = [&](const std::vector<int>& c) { double L = 0; for (size_t i = 1; i < c.size(); ++i) L += std::hypot(m.noeuds[c[i]].x - m.noeuds[c[i - 1]].x, m.noeuds[c[i]].z - m.noeuds[c[i - 1]].z); return L; };
    m.degatsStructure(pont, 1e9f, 0, 0, 0); auto apres = m.chemin(a, b);
    VERIFIER(pont >= 0 && m.structures[pont].etat == 2 && !avant.empty() && !apres.empty() && longueur(apres) > longueur(avant) + 500,
             "pont central détruit : itinéraire %.0f m → %.0f m (détour par un autre pont)", longueur(avant), longueur(apres));
  }
  {  // terraformation : refusée au Voyageur/Agent, payante et destructrice de ressources pour le Commandant
    Monde m(d); bool refus = !m.terraformer(1, 300, -900, 20, 3, false);
    m.statut = Statut::Commandant; int ci = m.celluleIndex(300, -900); m.cellules[ci].ressource = 1000; m.cellules[ci].verrou = 0;
    double t0 = m.factions[0].tresor; bool ok = m.terraformer(1, 300, -900, 20, 3, false);
    VERIFIER(refus && ok && m.factions[0].tresor < t0 - 1e5 && m.cellules[ci].ressource < 1000, "terraformation : refus Agent, coût %.0f, ressource %.0f t → %.0f t",
             t0 - m.factions[0].tresor, 1000.0, m.cellules[ci].ressource);
    m.cellules[ci].verrou = 1; VERIFIER(!m.terraformer(0, 300, -900, 20, 3, false) && m.terraformer(0, 300, -900, 20, 3, true), "zone verrouillée : refus en jeu, permis en mode développement");
  }
  {  // décrets : refus hors Commandant ; travail forcé → sanctions ; conscription → adultes seulement
    Monde m(d); VERIFIER(!m.decreter(0, Conscription, true), "décret refusé à l'Agent");
    m.statut = Statut::Commandant; m.decreter(0, TravailForce, true); VERIFIER(m.factions[0].sanctions >= 1, "travail forcé → embargo ONU (sanctions %.1f)", m.factions[0].sanctions);
    m.decreter(0, Conscription, true); float pop0 = 0; for (auto& c : m.factions[0].strates) for (auto& g : c) pop0 += g.pop;
    for (int h = 0; h < 48; ++h) m.tickSociete(); float pop1 = 0; for (auto& c : m.factions[0].strates) for (auto& g : c) pop1 += g.pop;
    VERIFIER(m.factions[0].effectifs > 0 && pop1 < pop0 && AGE_MIN_RECRUTEMENT >= 18, "conscription : %.0f conscrits adultes prélevés sur %.0f adultes", m.factions[0].effectifs, pop0);
  }
  {  // crime de guerre : hôpital non militarisé détruit délibérément → sanctions + mandat d'arrêt
    Monde m(d); int h = -1; for (size_t i = 0; i < m.structures.size(); ++i) if (m.structures[i].c.role == Role::Hopital && m.structures[i].c.faction == 1) h = int(i);
    m.evenements(); m.degatsStructure(h, 1e9f, 0, 0, 0); std::string e = m.evenements();
    VERIFIER(m.factions[0].sanctions >= 1 && e.find("crime_de_guerre") != std::string::npos, "hôpital détruit par l'Armée rouge → crime de guerre, sanctions %.1f", m.factions[0].sanctions);
  }
  {  // origine flottante : recentrage au-delà de 1 000 m, positions exportées petites
    Monde m(d); m.taille = 1e5; m.unites[m.joueur].x = m.origineX + 1500; m.tickOrigine(); double dx = m.unites[m.joueur].x - m.origineX;
    VERIFIER(std::fabs(dx) <= TUILE * 0.5 + 1, "origine flottante : joueur à %.0f m de la nouvelle origine", dx);
  }
  {  // logistique : un convoi part du QG et livre un avant-poste
    Monde m(d); int ap = -1; for (size_t i = 0; i < m.structures.size(); ++i) if (m.structures[i].c.role == Role::AvantPoste && m.structures[i].c.faction == 0) { ap = int(i); break; }
    m.structures[ap].stock[Munitions] = 0; m.definirEchelle(Mode::Strategique); float s0 = 0; bool parti = false, arrive = false;
    for (int t = 0; t < 20 * 60 && !arrive; ++t) { m.tick(); std::string e = m.evenements(); parti |= e.find("convoi_part") != std::string::npos; arrive |= e.find("convoi_arrive") != std::string::npos; if (e.find("ralenti") != std::string::npos) m.definirEchelle(Mode::Strategique); }
    VERIFIER(parti && arrive && m.structures[ap].stock[Munitions] > s0, "convoi QG → avant-poste : livré (%.0f)", m.structures[ap].stock[Munitions]);
  }
  {  // 10 minutes de combat : pas de NaN, des morts, des tirs
    g1_load(lire(D_ + "/materiaux.json").c_str(), lire(D_ + "/armes.json").c_str(), lire(D_ + "/scenarios/berlin_1945.json").c_str(), lire(D_ + "/reglages.json").c_str());
    int morts = 0, touches = 0; bool nan = false;
    for (int t = 0; t < 20 * 600; ++t) {
      g1_tick(); std::string e = g1_events(); for (size_t p = 0; (p = e.find("\"mort\"", p)) != std::string::npos; ++p) if (e.substr(p, e.find('}', p) - p).find("simlod") == std::string::npos) ++morts;   // hors bulle : attrition, sans impact
       for (size_t p = 0; (p = e.find("\"touche\"", p)) != std::string::npos; ++p) ++touches;
      if (t % 200 == 0) { const float* U = g1_unites(); for (int i = 0; i < g1_unites_count() * G1_STRIDE_UNITE; ++i) nan |= !std::isfinite(U[i]); }
    }
    VERIFIER(!nan && morts > 0 && touches > morts, "10 min de combat à Berlin : %d touches, %d morts, aucun NaN", touches, morts);
  }
  {  // déterminisme : même graine → même empreinte
    unsigned a = partie("berlin_1945.json", 2400), b = partie("berlin_1945.json", 2400), c = partie("cuba_1958.json", 1200), e = partie("cuba_1958.json", 1200);
    VERIFIER(a == b && c == e, "déterminisme : Berlin %08x = %08x, Cuba %08x = %08x", a, b, c, e);
  }
  {  // scripts Lua (sol2) : chargement, hooks, machine à états narrative, erreurs rattrapées
    Monde m(d); std::string err; bool ok = m.chargerScript(lire(D_ + "/scripts/berlin_1945.lua"), "berlin_1945.lua", err);
    size_t u0 = m.unites.size(); std::string e = m.evenements();
    VERIFIER(ok && m.narratif == "arrivee" && m.meteo == 3 && m.unites.size() == u0 && e.find("script_charge") != std::string::npos,
             "script Berlin : on_scenario_init exécuté (état « %s », météo %d, %zu unités)", m.narratif.c_str(), m.meteo, m.unites.size());
    Monde m2(d); bool ok2 = m2.chargerScript("function on_hour(h) error('volontaire') end", "erreur.lua", err);
    for (int t = 0; t < 40; ++t) { m2.definirEchelle(Mode::Strategique); m2.tick(); } std::string e2 = m2.evenements();
    VERIFIER(ok2 && e2.find("erreur_script") != std::string::npos, "erreur Lua dans on_hour : rattrapée, la simulation continue");
    Monde m3(d); bool refus = !m3.chargerScript("ceci n'est pas du Lua", "x.lua", err);
    VERIFIER(refus && !err.empty(), "script invalide refusé au chargement : %s", err.substr(0, 60).c_str());
    Monde m4(d); m4.chargerScript("function on_event(t, j) if t == 'pont_coupe' then r88.set_state('pont') end end", "e.lua", err);
    int pont = -1; for (size_t i = 0; i < m4.structures.size(); ++i) if (m4.structures[i].c.role == Role::Pont) pont = int(i);
    m4.degatsStructure(pont, 1e9f, 0, 0, 0); m4.tick(); VERIFIER(m4.narratif == "pont", "on_event : transition narrative sur « pont_coupe »");
  }
  {  // Zero AI Content : négociation par Utility AI, déterministe, sans modèle génératif
    Monde m(d); m.factions[1].moral = 0.1f; m.factions[1].stabilite = 0.1f; float u = 0;
    u = utiliteArmistice(m, 0, 1);
    m.evenements(); m.negocier(0, 1, 0.4f); std::string e = m.evenements();
    VERIFIER(u > 0.25f && e.find("\"traite\"") != std::string::npos && e.find("\"accord\":true") != std::string::npos, "armistice : utilité %.2f pour une faction démoralisée → accepté", u);
    Monde m2(d); m2.evenements(); m2.negocier(1, 0, 0.4f); std::string e2 = m2.evenements();
    VERIFIER(e2.find("\"negociation\"") != std::string::npos, "armistice adressé au joueur : décision laissée au joueur (événement « negociation »)");
  }
  {  // wr_combat branché sur le Monde
    VERIFIER(d.reglages.ia == "wr" && [&] { Monde m(d); return m.ia && m.evenements().find("avertissement") == std::string::npos; }(), "IA : wr_combat, réglages acceptés");
    { Donnees k = d; k.reglages.combat = "{\"combat\":{\"courage\":1}}"; Monde m(k); VERIFIER(m.ia && m.evenements().find("courage") != std::string::npos, "réglage de combat inconnu : signalé, valeurs par défaut gardées"); }
    { Donnees k = d; k.reglages.ia = "simple"; Monde m(k); for (int t = 0; t < 40; ++t) m.tick(); VERIFIER(!m.ia, "« simple » : l'ancienne IA reste disponible"); }
    { Monde m(d); m.ia->nav.actualiser(); std::vector<wr::ai::Point> r; bool a = m.ia->nav.chemin({0, 0, -90}, {0, 0, 95}, r); float cote = 0; for (auto& p : r) cote = std::max(cote, std::fabs(p.x)); int pont = -1; for (size_t i = 0; i < m.structures.size(); ++i) if (m.structures[i].c.role == Role::Pont && m.structures[i].c.x == 0) pont = int(i);
      m.degatsStructure(pont, 1e9f, 0, 0, 0); m.ia->nav.actualiser(); bool b = m.ia->nav.chemin({0, 0, -90}, {0, 0, 95}, r); float cote2 = 0; for (auto& p : r) cote2 = std::max(cote2, std::fabs(p.x)); VERIFIER(a && b && cote < 60 && cote2 > 500, "à pied : par le pont (écart %.0f m) ; pont détruit, par le suivant (%.0f m)", cote, cote2); }
    { Monde m(d); m.ia->nav.actualiser(); std::vector<wr::ai::Abri> A; m.ia->abris({0, 0, 200}, 150, A); int bons = 0; for (auto& q : A) { bool ok = false; for (int k = 0; k < 16; ++k) { const wr::ai::Point c{float(q.tir.x + dsin(k * 0.3927) * 15), 1.6f, float(q.tir.z + dcos(k * 0.3927) * 15)}; ok |= !m.ia->vue({q.pos.x, 0.9f, q.pos.z}, c) && m.ia->vue({q.tir.x, 1.6f, q.tir.z}, c); } bons += ok; }
      VERIFIER(A.size() > 40 && size_t(bons) == A.size(), "abris : %d angles de bâtiments sur %zu cachent l'homme accroupi et le laissent tirer d'un pas de côté", bons, A.size()); }
    for (int demasque = 0; demasque < 2; ++demasque) { Monde m(d); Unite& j = m.unites[size_t(m.joueur)]; const Unite& g = m.unites[21]; j.x = g.x; j.z = g.z - 25; j.y = m.ia->nav.sol(j.x, j.z); m.suspicion = demasque ? 1.f : 0.f; bool vise = false; for (int t = 0; t < 20 * 8; ++t) { m.tick(); if (!demasque) m.suspicion = 0; for (auto& u : m.unites) vise |= u.cible == m.joueur && u.faction == 1; }
      if (demasque) VERIFIER(vise && j.pv < 100, "agent démasqué à 25 m : engagé"); else VERIFIER(!vise && j.pv == 100, "agent sous couverture à 25 m : personne ne le prend pour cible"); }
    { Monde m(d); bool entier = true; for (int t = 0; t < 20 * 200; ++t) { m.tick(); for (auto& e : m.ia->C.E) { int s = 0, n = 0; for (int k : e.membres) if (m.unites[size_t(k)].etat != EtatUnite::Mort) { ++n; s += m.unites[size_t(k)].macro; } entier &= s == 0 || s == n; } } VERIFIER(entier && m.nbMacro > 0, "SimLOD : une escouade est détaillée ou en sommeil tout entière"); }
    { Donnees k = d; k.reglages.bulleTps = 5000; Monde m(k); int mur = 0, eau = 0, morts[3] = {}; double reste = 1e9; const double dep = m.unites[0].z; for (int t = 0; t < 20 * 240; ++t) { m.tick(); if (t % 5) continue; for (auto& u : m.unites) { if (u.etat == EtatUnite::Mort) continue; if (u.y < m.D.scenario.niveauEau - 1 && u.y < m.ia->nav.sol(u.x, u.z) - 0.5) ++eau; for (auto& s : m.structures) if (s.c.role != Role::Pont && s.etat != 2 && s.interieur < 0 && std::fabs(u.x - s.c.x) < std::min(s.c.l, s.c.p) * 0.35 && std::fabs(u.z - s.c.z) < std::min(s.c.l, s.c.p) * 0.35) ++mur; } }
      for (auto& u : m.unites) if (u.etat == EtatUnite::Mort) ++morts[u.faction]; else if (u.faction == 0) reste = std::min(reste, 100 - u.z); VERIFIER(!mur && !eau && morts[0] > 0 && morts[1] > 0 && reste < 60 && dep < -300, "assaut des ponts, tous détaillés : %d et %d morts, têtes de pont à %.0f m de l'objectif, personne dans un mur ni dans l'eau", morts[0], morts[1], reste);
      VERIFIER(m.ia->bloques < 100, "itinéraires : %ld blocages en 4 min pour 57 hommes", m.ia->bloques); }
    { Donnees k = d; k.reglages.bulleTps = 5000; Monde m(k); m.guerre.assign(m.guerre.size(), 0); int garde = -1; for (auto& u : m.unites) if (u.escouade == 9) { garde = u.id; break; } std::vector<int> passe(4, 0); for (int t = 0; t < 20 * 420; ++t) { m.tick(); const Unite& u = m.unites[size_t(garde)]; const auto& r = d.scenario.escouades[9].ronde; for (size_t q = 0; q < 4; ++q) passe[q] |= dhypot(u.x - r[q][0], u.z - r[q][1]) < 3; }
      VERIFIER(passe[0] && passe[1] && passe[2] && passe[3], "ronde du scénario : les quatre coins du quartier général visités"); }
    { Donnees k = d; k.reglages.bulleTps = 5000; Monde m(k); m.guerre.assign(m.guerre.size(), 0); Unite& u = m.unites[17]; u.munitions = u.reserve = 0; for (int t = 0; t < 20 * 90; ++t) m.tick(); VERIFIER(u.munitions > 0 && u.reserve > 0, "sans cartouches : ravitaillé à l'avant-poste (%d + %d)", u.munitions, u.reserve); }
    { Monde m(d); for (int t = 0; t < 20; ++t) m.tick(); const size_t n = m.unites.size(), e = m.ia->C.E.size(); for (int q = 0; q < 4; ++q) { int u = m.creerUnite(0, 60 + q * 2, -260, 0, false); m.unites[size_t(u)].escouade = 1000; m.unites[size_t(u)].objZ = -200; } for (int t = 0; t < 20 * 40; ++t) m.tick(); VERIFIER(m.ia->C.S.size() == n + 4 && m.ia->C.E.size() == e + 1 && m.unites[n].z > -225, "renforts : une escouade de plus, en route vers son objectif (z = %.0f)", m.unites[n].z); }
  }
  {  // ordres du joueur aux escouades
    using wr::ai::TypeOrdre; using EO = IaEscouade::EtatOrdre; const auto voir = [](Monde& m, int id) { for (auto& e : m.ia->escouades()) if (e.id == id) return e; return IaEscouade::VueEscouade{}; };
    const auto pres = [](Monde& m, const IaEscouade::VueEscouade& e, double d) { Unite& j = m.unites[size_t(m.joueur)]; j.x = e.pos.x + d; j.z = e.pos.z; j.y = m.ia->nav.sol(j.x, j.z); };
    { Monde m(d); for (int t = 0; t < 40; ++t) m.tick(); const auto E = m.ia->escouades(); bool siens = E.size() == 4; for (auto& e : E) siens &= m.unites[size_t(e.unite)].faction == 0 && !e.commandable; VERIFIER(siens, "ordres : %zu escouades de la faction du joueur, aucune à portée de voix de l'agent", E.size());
      m.evenements(); const bool loin = m.ordonner(E[3].id, 1, false, false, 0, 0); std::string ev = m.evenements(); pres(m, E[3], 20); const bool la = m.ordonner(E[3].id, 1, false, false, 0, 0); m.statut = Statut::Voyageur; const bool voy = m.ordonner(E[3].id, 1, false, false, 0, 0); m.statut = Statut::Commandant; const bool cmd = m.ordonner(E[0].id, 1, false, false, 0, 0); int ennemie = -1; for (size_t k = 0; k < m.ia->C.E.size(); ++k) if (m.ia->C.E[k].camp == 1) ennemie = int(k);
      VERIFIER(!loin && ev.find("portée de voix") != std::string::npos && la && !voy && cmd && !m.ordonner(ennemie, 1, false, false, 0, 0) && !m.ordonner(E[0].id, 5, false, false, 0, 0) && !m.ordonner(E[0].id, 7, false, false, 0, 0) && !m.ordonner(99, 1, false, false, 0, 0), "ordres : l'agent à portée de voix, le Commandant par radio, le Voyageur jamais ; ennemis et ordres incomplets refusés"); }
    { Donnees k = d; k.reglages.bulleTps = 5000; Monde m(k); m.guerre.assign(m.guerre.size(), 0); m.statut = Statut::Commandant; for (int t = 0; t < 40; ++t) m.tick(); const int id = m.ia->escouades()[3].id; const auto dep = voir(m, id); const double avX = m.unites[size_t(dep.unite)].objX, avZ = m.unites[size_t(dep.unite)].objZ;
      const bool ok = m.ordonner(id, 5, false, true, 60, -230); const EO e0 = voir(m, id).etat; int recu = -1; std::string ev; for (int t = 0; t < 20 * 60; ++t) { m.tick(); if (recu < 0 && voir(m, id).etat == EO::EnCours) recu = t; ev += m.evenements(); } const auto v = voir(m, id);
      VERIFIER(ok && e0 == EO::Transmis && recu >= 5 && recu <= 18 && v.etat == EO::EnPlace && dhypot(v.pos.x - 60, v.pos.z + 230) < 17 && ev.find("en_place") != std::string::npos, "« avancer » : reçu par radio après %.2f s, exécuté, en place à %.0f m du point", recu / 20.0, dhypot(v.pos.x - 60, v.pos.z + 230));
      for (int t = 0; t < 20 * 40; ++t) m.tick(); const auto w = voir(m, id); VERIFIER(w.type == 5 && dhypot(w.pos.x - 60, w.pos.z + 230) < 17, "l'ordre du joueur tient face à l'objectif de l'état-major");
      m.ordonner(id, 0, false, false, 0, 0); for (int t = 0; t < 20 * 90; ++t) m.tick(); const auto r = voir(m, id); VERIFIER(r.type == 0 && r.etat == EO::Aucun && m.unites[size_t(r.unite)].objX == avX && dhypot(r.pos.x - avX, r.pos.z - avZ) < 17, "« reprendre » : retour à l'objectif de l'état-major (à %.0f m)", dhypot(r.pos.x - avX, r.pos.z - avZ)); }
    { Donnees k = d; k.reglages.bulleTps = 5000; Monde m(k); m.guerre.assign(m.guerre.size(), 0); for (int t = 0; t < 40; ++t) m.tick(); const int id = m.ia->escouades()[3].id; pres(m, voir(m, id), 6); m.tick(); const bool ok = m.ordonner(id, 8, false, false, 0, 0); m.tick(); m.tick(); const bool voix = voir(m, id).etat != EO::Transmis; std::string ev; double pire = 0;
      const double z0 = m.unites[size_t(m.joueur)].z; m.entree.avant = 1; m.entree.lacetCam = 3.14159f; for (int t = 0; t < 20 * 30; ++t) { m.tick(); ev += m.evenements(); if (t > 200) { const auto v = voir(m, id); const Unite& j = m.unites[size_t(m.joueur)]; pire = std::max(pire, dhypot(v.pos.x - j.x, v.pos.z - j.z)); } } int n = 0; for (size_t p = 0; (p = ev.find("\"recu\"", p)) != std::string::npos; ++p) ++n;
      VERIFIER(ok && voix && pire < 30 && n == 1 && std::fabs(m.unites[size_t(m.joueur)].z - z0) > 40, "« suivre » : ordre donné de vive voix, l'escouade reste à moins de %.0f m du joueur en marche, une seule annonce (%d)", pire, n); }
    { int cote[2] = {}; bool fixe = true; for (int s = 0; s < 2; ++s) { Donnees k = d; k.reglages.bulleTps = 5000; Monde m(k); m.guerre.assign(m.guerre.size(), 0); m.statut = Statut::Commandant; for (int t = 0; t < 40; ++t) m.tick(); const int id = m.ia->escouades()[3].id; const auto a = voir(m, id); const double cx = a.pos.x, cz = a.pos.z - 90; m.ordonner(id, 3 + s, false, true, cx, cz); double mx = 0; for (int t = 0; t < 20 * 18; ++t) { m.tick(); for (int q : m.ia->C.E[size_t(id)].membres) { const double e = m.unites[size_t(q)].x - cx; if (std::fabs(e) > std::fabs(mx)) mx = e; } } cote[s] = int(mx);
        Monde f(k); f.guerre.assign(f.guerre.size(), 0); f.statut = Statut::Commandant; for (int t = 0; t < 40; ++t) f.tick(); f.ordonner(id, 2, false, true, cx, cz); for (int t = 0; t < 20 * 15; ++t) f.tick(); const auto v = voir(f, id); fixe &= v.etat == EO::EnPlace && dhypot(v.pos.x - a.pos.x, v.pos.z - a.pos.z) < 30; }
      VERIFIER(cote[0] * cote[1] < 0 && std::abs(cote[0]) > 15 && std::abs(cote[1]) > 15 && fixe, "« déborder » : par la gauche %d m, par la droite %d m d'un point désigné ; « fixer » : l'escouade reste en place", cote[0], cote[1]); }
    { Monde m(d); m.statut = Statut::Commandant; for (int t = 0; t < 40; ++t) m.tick(); int dort = -1; for (auto& e : m.ia->escouades()) if (!e.detaillee) dort = e.id; const auto a = voir(m, dort); m.ordonner(dort, 5, false, true, a.pos.x, a.pos.z - 60); for (int t = 0; t < 20 * 60; ++t) m.tick(); const auto v = voir(m, dort); VERIFIER(dort >= 0 && v.etat == EO::EnPlace, "escouade en sommeil (SimLOD) : l'ordre est exécuté aussi"); }
    { Monde m(d); m.statut = Statut::Commandant; for (int t = 0; t < 40; ++t) m.tick(); const auto a = voir(m, m.ia->escouades()[3].id); m.ordonner(a.id, 1, false, false, 0, 0); for (int q : m.ia->C.E[size_t(a.id)].membres) if (q == a.unite) { m.unites[size_t(q)].pv = 0; m.unites[size_t(q)].etat = EtatUnite::Mort; } std::string ev; for (int t = 0; t < 60; ++t) { m.tick(); ev += m.evenements(); } VERIFIER(ev.find("sans_reponse") != std::string::npos && voir(m, a.id).etat == EO::SansReponse && voir(m, a.id).type == 0, "chef tué avant d'entendre l'ordre : signalé sans réponse"); }
    { Monde m(d); m.entree.camX = 0; m.entree.camZ = -250; m.entree.camY = m.hauteur(0, -250) + 30; m.entree.tangageCam = -0.5f; double x = 0, z = 0; const bool sol = m.pointVise(x, z); const double e = std::fabs(m.hauteur(0, -250) + 30 - (dsin(0.5) / dcos(0.5)) * (z + 250) - m.hauteur(x, z)); m.entree.tangageCam = 1; VERIFIER(sol && z > -240 && e < 2.5 && !m.pointVise(x, z), "point désigné par la caméra : au sol à %.0f m ; rien vers le ciel", z + 250); }
  }
  {  // grenades
    { Monde m(d); m.guerre.assign(m.guerre.size(), 0); for (int t = 0; t < 5; ++t) m.tick(); Unite& j = m.unites[size_t(m.joueur)]; const int avant = j.grenades; const double tx = j.x + 6, tz = j.z + 18; m.evenements(); const bool ok = m.armerGrenade(j, tx, tz); const bool deux = m.armerGrenade(j, tx, tz); int parti = -1, eclat = -1; std::string ev; double px = 0, pz = 0, vmax = 0;
      for (int t = 0; t < 120 && eclat < 0; ++t) { m.tick(); ev = m.evenements(); if (parti < 0 && ev.find("\"grenade\"") != std::string::npos) parti = t; for (auto& p : m.projectiles) if (p.actif && p.signale == 2) { px = p.x; pz = p.z; vmax = std::max(vmax, std::fabs(p.y - m.hauteur(p.x, p.z))); } if (ev.find("explosion") != std::string::npos) eclat = t; }
      VERIFIER(ok && !deux && avant == 2 && j.grenades == 1 && parti >= 15 && parti <= 17 && std::abs(eclat - parti - 74) <= 2 && dhypot(px - tx, pz - tz) < 6 && vmax < 0.3, "grenade : lâchée à %.2f s, arrêtée au sol à %.1f m du point visé, éclate %.2f s plus tard", parti / 20.0, dhypot(px - tx, pz - tz), (eclat - parti) / 20.0); }
    { Monde m(d); int mur = -1; for (size_t i = 0; i < m.structures.size(); ++i) { const auto& s = m.structures[i]; if (s.c.role != Role::Pont && s.etat == 0 && s.c.h > 6 && s.c.lacet == 0) { mur = int(i); break; } } const Structure s = m.structures[size_t(mur)]; const double z = s.c.z + s.c.p * 0.5; Unite& u = m.unites[0]; u.x = s.c.x; u.z = z + 1.2; u.y = m.hauteur(u.x, u.z);
      const float pvM = m.structures[size_t(mur)].pv; Projectile p{}; p.x = s.c.x + 3; p.z = z + 6; p.y = m.hauteur(p.x, p.z) + 2; p.vz = -9; p.vie = 3.7f; p.tireur = 20; p.faction = 1; p.arme = m.armeGrenade(m.unites[20]); p.actif = true; m.projectiles.push_back(p); double zMin = 1e9; for (int t = 0; t < 72; ++t) { m.tickProjectiles(0.05); zMin = std::min(zMin, m.projectiles[0].z); } const double fin = m.projectiles[0].z;
      VERIFIER(zMin > z - 0.2 && zMin < z + 0.3 && fin > z + 0.2 && m.structures[size_t(mur)].pv == pvM, "grenade contre un mur : elle rebondit de %.1f m et ne traverse pas", fin - z);
      Unite& dv = m.unites[1]; dv.x = s.c.x; dv.z = s.c.z - s.c.p * 0.5 - 1; dv.y = m.hauteur(dv.x, dv.z); u.pv = dv.pv = 100; Arme a = m.D.armes[size_t(p.arme)]; a.rayonExplosion = 200; m.explosion(s.c.x, m.hauteur(s.c.x, z + 3), z + 3, a, 1, 20); VERIFIER(u.pv < 50 && dv.pv == 100, "éclats : l'homme à découvert touché, celui derrière le bâtiment épargné"); }
    { int fuient = 0, touches = 0, temoins = 0; for (int essai = 0; essai < 2; ++essai) { Donnees k = d; k.reglages.bulleTps = 5000; Monde m(k); m.guerre.assign(m.guerre.size(), 0); for (int t = 0; t < 40; ++t) m.tick(); int esc = -1; for (auto& e : m.ia->escouades()) if (e.id == 3) esc = e.unite; const Unite c = m.unites[size_t(esc)]; Projectile p{}; p.x = c.x + 1; p.z = c.z + 2; p.y = m.hauteur(p.x, p.z) + 1.5; p.vie = 3.7f; p.tireur = 20; p.faction = 1; p.arme = m.armeGrenade(m.unites[0]); p.actif = true; m.projectiles.push_back(p);
        for (int t = 0; t < 100; ++t) { if (essai) for (auto& s : m.ia->C.S) s.fuirA = 1e9f; m.tick(); if (!essai) { int n = 0; for (auto& s : m.ia->C.S) n += s.intention.geste == wr::ai::Geste::Fuir; fuient = std::max(fuient, n); } } for (int q : m.ia->C.E[3].membres) (essai ? temoins : touches) += m.unites[size_t(q)].pv < 100; }
      VERIFIER(fuient >= 3 && touches < temoins, "grenade au milieu d'une escouade : %d hommes fuient, %d blessés contre %d s'ils restaient", fuient, touches, temoins); }
    {  // équipement des soldats de l'IA : décision seule, puis chaque geste joué dans le monde
      using namespace wr::inv; const auto K = [](auto f) { KitView v; v.mag = 5; v.reserve = 30; v.other_mag = 8; v.bandages = 2; f(v); return decide_kit(v); };
      VERIFIER(K([](KitView&) {}) == KitAction::None && K([](KitView& v) { v.mag = 0; v.enemy_visible = true; v.enemy_m = 8; v.reload_s = 3; }) == KitAction::DrawSidearm && K([](KitView& v) { v.mag = 0; v.enemy_visible = true; v.enemy_m = 60; v.reload_s = 3; }) == KitAction::None && K([](KitView& v) { v.mag = v.reserve = 0; v.enemy_visible = true; v.enemy_m = 60; }) == KitAction::DrawSidearm
        && K([](KitView& v) { v.sidearm_out = true; }) == KitAction::BackToLong && K([](KitView& v) { v.sidearm_out = v.enemy_visible = true; }) == KitAction::None && K([](KitView& v) { v.health = 0.4f; }) == KitAction::Bandage && K([](KitView& v) { v.health = 0.4f; v.enemy_visible = true; }) == KitAction::None && K([](KitView& v) { v.health = 0.4f; v.in_fight = true; }) == KitAction::None && K([](KitView& v) { v.health = 0.4f; v.in_fight = v.covered = true; }) == KitAction::Bandage && K([](KitView& v) { v.health = 0.4f; v.bandages = 0; }) == KitAction::None, "équipement : la décision suit la situation");
      int dotes = 0, chefs = 0; { Monde m(d); std::set<int> vues; for (auto& u : m.unites) if (u.escouade >= 0) { dotes += u.poche.arme >= 0; if (vues.insert(u.escouade).second) chefs += u.poche.arme >= 0 || m.D.armes[size_t(u.arme)].poing; } VERIFIER(chefs == int(vues.size()) && dotes < int(m.unites.size()) / 2, "arme de poing : %d chefs sur %zu, %d hommes sur %zu", chefs, vues.size(), dotes, m.unites.size()); }
      // un homme à l'écart de l'avant-poste, sans ennemi ; f prépare, g dit quand s'arrêter ; rend la durée en s, -1 si rien n'arrive
      const auto jouer = [&](auto prepare, auto fini, double duree) { Donnees proche = d; proche.reglages.bulleTps = 5000; Monde m(proche); m.guerre.assign(m.guerre.size(), 0); for (int t = 0; t < 20; ++t) m.tick(); int k = -1; for (auto& u : m.unites) if (k < 0 && !u.humain && u.escouade >= 0 && u.poche.arme >= 0) k = u.id; Unite& u = m.unites[size_t(k)]; prepare(m, u); for (int t = 0; t < int(duree * 20); ++t) { m.tick(); if (fini(m, m.unites[size_t(k)])) return (t + 1) / 20.0; } return -1.0; };
      const double panse = jouer([](Monde&, Unite& u) { u.pv = 50; u.jambe = 0.4f; }, [](Monde& m, Unite& u) { return m.gestes.pansements == 1 && u.pv >= 74 && u.jambe < 0.01f; }, 20);
      const double coupe = jouer([](Monde&, Unite& u) { u.pv = 50; }, [n = 0](Monde& m, Unite& u) mutable { if (u.poche.geste == 1 && ++n == 10) u.pv -= 5; return n >= 10 && u.poche.t <= 0 && m.gestes.pansements == 0 && u.poche.pansements == 2; }, 20);
      VERIFIER(panse >= use_time(ItemKind::MedBandage) - 0.1 && panse < 15 && coupe > 0 && coupe < 2, "pansement : fini en %.1f s, abandonné sans être perdu si l'homme est touché (%.2f s)", panse, coupe);
      int longue = -1; const double range = jouer([&](Monde& m, Unite& u) { longue = u.arme; m.echangerArme(u); }, [&](Monde&, Unite& u) { return u.arme == longue && !u.poche.enPoing; }, 10); VERIFIER(range > 0 && range < 5, "sans menace : il reprend son arme longue en %.1f s", range);
      const double degaine = jouer([](Monde& m, Unite& u) { u.munitions = u.reserve = 0; m.structures.clear(); }, [](Monde& m, Unite& u) { return u.poche.enPoing && m.D.armes[size_t(u.arme)].poing && u.munitions > 0 && m.gestes.degaines == 1; }, 10); VERIFIER(degaine > 0 && degaine < 5, "arme longue vide : il dégaine en %.1f s", degaine);
      const double fouille = jouer([](Monde& m, Unite& u) { u.munitions = u.reserve = u.poche.munitions = u.poche.reserve = 0; for (auto& x : m.unites) if (x.escouade == u.escouade && x.id != u.id && x.poche.arme < 0) { x.pv = 0; x.etat = EtatUnite::Mort; x.x = u.x + 6; x.z = u.z; x.y = m.hauteur(x.x, x.z); x.munitions = 5; x.reserve = 20; break; } }, [](Monde& m, Unite& u) { return m.gestes.fouilles == 1 && u.munitions + u.reserve > 0; }, 40); VERIFIER(fouille > 0, "à sec : il va prendre les cartouches d'un mort en %.1f s", fouille);
    }
    {  // corps à corps
      using namespace wr::melee; const auto V = [](float d, float a, float v, bool su, float pv) { View w; w.distance = d; w.attacker_cos = a; w.victim_cos = v; w.victim_aware = su; w.victim_health = pv; return w; };
      VERIFIER(choose(V(1.5f, 1, 1, true, 1)) == Move::FrontCombo && choose(V(1.5f, 1, 1, true, 0.4f)) == Move::FrontQuick && choose(V(1.5f, 1, -1, true, 1)) == Move::BackStrike && choose(V(2.2f, 1, -1, false, 1)) == Move::Choke && choose(V(2.2f, 1, 1, true, 1)) == Move::None && choose(V(1, 0, 1, true, 1)) == Move::None
        && parry_chance(V(1, 1, -1, true, 1), 0, false) == 0 && parry_chance(V(1, 1, 1, true, 1), 0, true) < parry_chance(V(1, 1, 1, true, 1), 0, false) && ai_wants(V(1.8f, 1, 1, true, 1), false) && !ai_wants(V(1.8f, 1, 1, true, 1), true) && ai_wants(V(2, 1, -1, false, 1), true), "corps à corps : le geste suit la distance, l'angle et ce que la victime sait");
      Donnees k = d; k.reglages.bulleTps = 5000;
      // deux ennemis seuls à `ecart` m l'un de l'autre, en terrain dégagé ; dos : la victime tourne le dos ; joueur : 0 aucun, 1 victime
      struct Scene { std::unique_ptr<Monde> m; int a = -1, v = -1; }; const auto scene = [&](double ecart, bool dos, bool joueur) { Scene s; s.m = std::make_unique<Monde>(k); Monde& m = *s.m; m.guerre.assign(m.guerre.size(), 0); m.statut = Statut::Commandant; for (int t = 0; t < 5; ++t) m.tick(); Unite& J = m.unites[size_t(m.joueur)]; s.v = joueur ? m.joueur : -1;
        for (auto& u : m.unites) { if (s.v < 0 && !u.humain && u.faction == J.faction) s.v = u.id; if (s.a < 0 && u.faction != J.faction && !(m.strat && m.strat->allies(u.faction, J.faction))) s.a = u.id; }
        for (int e = 0; e < 400; ++e) { const double x = J.x + (e % 20 - 10) * 6, z = J.z + (e / 20 - 10) * 6; Unite &a = m.unites[size_t(s.a)], &v = m.unites[size_t(s.v)]; const double ax = a.x, az = a.z, vx = v.x, vz = v.z; a.x = v.x = x; a.z = z; v.z = z + ecart; a.y = m.hauteur(x, z); v.y = m.hauteur(x, v.z); a.lacet = 0; v.lacet = dos ? 0.f : 3.14159f; a.vx = a.vz = v.vx = v.vz = 0; Boite b;
          bool seul = true; for (auto& o : m.unites) seul &= o.id == s.a || o.id == s.v || dhypot(o.x - x, o.z - z) > 12; int g = 0; if (seul && m.cacCible(a, g) == s.v && m.demarrerCac(a, v, g)) { a.cac = v.cac = {}; a.x = v.x = x; a.z = z; v.z = z + ecart; a.lacet = 0; v.lacet = dos ? 0.f : 3.14159f; return s; } a.x = ax; a.z = az; v.x = vx; v.z = vz; }
        s.a = -1; return s; };
      { Scene s = scene(1.5, false, false); bool ok = s.a >= 0; float pv1 = -1; double mort = -1, saut = 0, sep = 9; if (ok) { Monde& m = *s.m; Unite &a = m.unites[size_t(s.a)], &v = m.unites[size_t(s.v)]; ok = m.demarrerCac(a, v, int(Move::FrontCombo)); const int cartouches = a.munitions; for (int t = 0; t < 120; ++t) { const double x = a.x, z = a.z; m.tick(); saut = std::max(saut, dhypot(a.x - x, a.z - z)); if (vivantU(a) && vivantU(v)) sep = std::min(sep, dhypot(a.x - v.x, a.z - v.z)); if (v.pv < 100 && pv1 < 0) pv1 = v.pv; if (!vivantU(v) && mort < 0) mort = (t + 1) / 20.0; }
          ok = ok && a.pv == 100 && a.munitions == cartouches && !a.cac.geste && v.cac.geste == 1 && dhypot(a.x - v.x, a.z - v.z) > 1; } VERIFIER(ok && pv1 > 50 && pv1 < 65 && std::fabs(mort - TIMINGS[1].seconds(TIMINGS[1].hit1)) < 0.11 && saut < 0.35 && sep > 0.4, "coups de face : %.0f points après le premier, à terre en %.2f s, corps à %.2f m au plus près", pv1, mort, sep); }
      { Scene s = scene(2.0, true, false); bool ok = s.a >= 0; int alertes = 0; double t0 = -1; if (ok) { Monde& m = *s.m; Unite &a = m.unites[size_t(s.a)], &v = m.unites[size_t(s.v)]; for (auto& c : m.ia->C.S[size_t(s.v)].contacts) c = {}; int g = 0; ok = m.cacCible(a, g) == s.v && g == int(Move::Choke) && m.attaquerCac(a); for (int t = 0; t < 110; ++t) { m.tick(); if (!vivantU(v) && t0 < 0) t0 = (t + 1) / 20.0; for (auto& u : m.unites) alertes += u.faction == v.faction && u.id != v.id && vivantU(u) && u.alerte == 2; } ok = ok && m.cacs.etouffes == 1 && !vivantU(v); }
        VERIFIER(ok && alertes == 0 && t0 > 4 && t0 < 4.6, "étranglement par derrière : %.2f s, aucun camarade alerté (%d)", t0, alertes); }
      const auto contre = [&](double quand, float& pv, long& parades) { Scene s = scene(1.5, false, true); if (s.a < 0) return false; Monde& m = *s.m; Unite &a = m.unites[size_t(s.a)], &j = m.unites[size_t(s.v)]; if (!m.demarrerCac(a, j, int(Move::FrontCombo))) return false; for (int t = 0; t < 100; ++t) { m.entree.cac = quand >= 0 && t == int(quand * 20); m.tick(); } pv = j.pv; parades = m.cacs.parades; return true; };
      float pvA = -1, pvB = -1, pvC = -1; long nA = 0, nB = 0, nC = 0; const bool jA = contre(0.3, pvA, nA), jB = contre(-1, pvB, nB), jC = contre(2.9, pvC, nC); VERIFIER(jA && jB && jC && pvA == 100 && nA == 1 && pvB <= 0 && nB == 0 && pvC > 50 && pvC < 70 && nC == 1, "joueur attaqué : X avant le premier coup %.0f points, avant le second %.0f, sans réagir %.0f", pvA, pvC, pvB);
      { Scene s = scene(2.0, true, false); bool ok = s.a >= 0; if (ok) { Monde& m = *s.m; Unite &a = m.unites[size_t(s.a)], &v = m.unites[size_t(s.v)]; ok = m.demarrerCac(a, v, int(Move::Choke)); for (int t = 0; t < 40; ++t) m.tick(); ok = ok && v.cac.geste && vivantU(v); a.pv = 0; a.etat = EtatUnite::Mort; for (int t = 0; t < 3; ++t) m.tick(); ok = ok && vivantU(v) && !v.cac.geste && !a.cac.geste; } VERIFIER(ok, "étrangleur abattu : sa victime se dégage"); }
      { int dos = 0, vide = 0; for (int q = 0; q < 2; ++q) { Scene s = scene(q ? 2.0 : 2.2, !q, false); if (s.a < 0) break; Monde& m = *s.m; Unite &a = m.unites[size_t(s.a)], &v = m.unites[size_t(s.v)]; m.guerre.assign(m.guerre.size(), 1); for (auto& u : m.unites) if (u.id != s.a && u.id != s.v && !u.humain) { u.pv = 0; u.etat = EtatUnite::Mort; } a.z = v.z - (q ? 3.5 : 6); if (q) { a.munitions = 0; a.poche = {}; a.poche.munitions = a.poche.reserve = 0; v.munitions = 0; v.reserve = 0; v.poche.munitions = v.poche.reserve = 0; } for (auto& c : m.ia->C.S[size_t(s.v)].contacts) c = {}; m.ia->C.signaler(s.a, s.v, {float(v.x), 0, float(v.z)}); m.ia->C.S[size_t(s.a)].alerte = wr::ai::Alerte::Combat;
          const float lv = v.lacet; for (int t = 0; t < 100 && !m.cacs.attaques; ++t) { if (!q && vivantU(v)) { v.lacet = lv; v.vx = v.vz = 0; } m.tick(); } (q ? vide : dos) = int(q ? m.cacs.attaques : m.cacs.etouffes); } VERIFIER(dos == 1 && vide == 1, "l'IA va au contact : dans le dos d'un homme distrait (%d), arme vide sur un ennemi proche (%d)", dos, vide); }
      { Monde m(k); int refus = 0, essais = 0; for (const auto& s : m.structures) { if (s.c.role == Role::Pont || s.etat || s.c.lacet != 0 || s.interieur >= 0 || essais >= 5) continue; Unite &a = m.unites[0], &v = m.unites[1]; a.x = v.x = s.c.x; a.z = s.c.z + s.c.p * 0.5 + 1.6; v.z = s.c.z + s.c.p * 0.5 + 0.3; a.y = m.hauteur(a.x, a.z); v.y = m.hauteur(v.x, v.z); ++essais; refus += !m.demarrerCac(a, v, int(Move::FrontCombo)); a.cac = v.cac = {}; } VERIFIER(essais > 0 && refus == essais, "dos au mur : pas de place pour tomber, le geste est refusé (%d sur %d)", refus, essais); }
    }
    { int lancees = 0, siens = 0, ennemis = 0, combats = 0; for (int g = 0; g < 24; ++g) { Donnees k = d; k.scenario.graine += g; Monde m(k); m.statut = Statut::Voyageur; std::vector<int> B; for (size_t i = 0; i < m.structures.size(); ++i) { const auto& s = m.structures[i]; if (s.c.role != Role::Pont && s.etat == 0 && s.c.l < 30 && s.c.p < 30 && s.c.z < -150 && s.c.z > -400) B.push_back(int(i)); } if (B.empty()) break;   // deux escouades de part et d'autre d'un bâtiment, à 25 m environ
        const auto& s = m.structures[size_t(B[size_t(g * 7) % B.size()])]; int n[2] = {}; double cz = 0; for (auto& u : m.unites) if (u.escouade == 0 || u.escouade == 6) { const int c = u.escouade == 6; wr::ai::Point p{float(s.c.x + (n[c]++ - 2) * 3), 0, float(s.c.z + (c ? 1 : -1) * (s.c.p * 0.5 + 5))}; u.x = p.x; u.z = p.z; u.y = m.hauteur(u.x, u.z); u.objX = s.c.x; u.objZ = s.c.z + (c ? -1 : 1) * (s.c.p * 0.5 + 6); cz = s.c.z; } Unite& j = m.unites[size_t(m.joueur)]; j.x = s.c.x + 60; j.z = cz; ++combats;
        std::vector<float> pv; for (int t = 0; t < 20 * 120; ++t) { pv.clear(); for (auto& u : m.unites) pv.push_back(u.pv); std::vector<std::pair<bool, int>> av; for (auto& p : m.projectiles) av.push_back({p.actif && m.D.armes[size_t(p.arme)].delai > 0, p.faction}); m.tick(); const std::string ev = m.evenements(); for (size_t p = 0; (p = ev.find("\"grenade\"", p)) != std::string::npos; ++p) ++lancees;
          for (size_t q = 0; q < av.size(); ++q) if (av[q].first && !m.projectiles[q].actif) for (auto& u : m.unites) if (size_t(u.id) < pv.size() && pv[size_t(u.id)] > 0 && u.pv < pv[size_t(u.id)] - 5 && dhypot(u.x - m.projectiles[q].x, u.z - m.projectiles[q].z) < 7) ++(u.faction == av[q].second ? siens : ennemis); } }
      VERIFIER(lancees * 2 >= combats && combats == 24 && siens * 4 <= lancees, "combat rapproché : l'IA lance %d grenades en %d combats de 2 min, %d ennemis et %d camarades touchés", lancees, combats, ennemis, siens); }
  }
  {  // rez-de-chaussée ouverts
    Monde m(d); size_t pans = 0; bool suite = true; for (auto& r : m.interieurs) { pans += r.murs.size(); int dehors = 0, dedans = 0; for (auto& p : r.portes) (p.a < 0 ? dehors : dedans)++; suite &= dehors >= 1 && dehors <= 2 && dedans == int(r.salles.size()) - 1; }
    VERIFIER(m.interieurs.size() > 10 && suite, "%zu bâtiments ouverts sur %zu, %zu pans de mur : une ou deux portes sur la rue, chaque salle donne sur la suivante", m.interieurs.size(), m.structures.size(), pans);
    int ok = 0, n = 0, long_ = 0; double pire = 0; for (size_t k = 0; k < m.interieurs.size(); ++k) { const auto& r = m.interieurs[k]; const Structure& s = m.structures[size_t(r.structure)]; Unite& u = m.unites[size_t(m.joueur)]; u.x = s.c.x; u.z = s.c.z - s.c.p * 0.5 - 5; if (!m.ia->nav.libre(u.x, u.z)) continue; u.y = m.hauteur(u.x, u.z); u.vx = u.vz = 0; ++n;
      const Pan& c = r.salles.back(); double x, z; Monde::versMonde(s, c.x, c.z, x, z); std::vector<wr::ai::Point> v; bool va = m.ia->nav.chemin({float(u.x), 0, float(u.z)}, {float(x), 0, float(z)}, v); size_t e = 0; int t = 0; for (; va && e < v.size() && t < 2400; ++t) { double dx = v[e].x - u.x, dz = v[e].z - u.z, q = dhypot(dx, dz); if (q < 0.8) { ++e; continue; } deplacer(m, u, float(dx / q * 3.6), float(dz / q * 3.6), 0.05); }
      int sa = -1; const bool la = va && e == v.size() && m.interieurDe(u.x, u.z, sa) == &r && sa == int(r.salles.size()) - 1; ok += la; long_ = std::max(long_, t); pire = std::max(pire, dhypot(u.x - x, u.z - z)); }
    VERIFIER(n > 10 && ok == n, "%d bâtiments sur %d parcourus à pied de la rue à la dernière salle, %.0f s au plus", ok, n, long_ / 20.0);
    { Donnees k = d; k.scenario.escouades.clear(); Monde f(k); Unite& u = f.unites[size_t(f.joueur)]; int faits = 0, n = 0, lineaire = 0, tirs = 0, parFenetre = 0; bool dedans = true; double duree = 0; const auto place = [&](const Interieur& r, const Passage& w, double e, double c) { double x, z; Monde::versMonde(f.structures[size_t(r.structure)], w.x + w.dx * e + w.dz * c, w.z + w.dz * e + w.dx * c, x, z); u.x = x; u.z = z; u.y = f.hauteur(x, z); u.vx = u.vz = 0; };
      for (auto& r : f.interieurs) for (auto& w : r.fenetres) for (double sens : {1.0, -1.0}) { if (n >= 60) break; double x, z, a, b; const Structure& s = f.structures[size_t(r.structure)]; place(r, w, 1.3 * sens, 0.1); a = u.x; b = u.z; Monde::versMonde(s, w.x - w.dx * 3 * sens, w.z - w.dz * 3 * sens, x, z); ++n; if (!f.franchir(u, x - a, z - b)) continue; u.recharge = 0; u.munitions = 5; int t = 0; double px = u.x, pz = u.z; bool saute = false;
        for (; t < 60 && u.saut.t > 0; ++t) { if (u.saut.t < 0.8f) { const int av = u.munitions; f.tirer(u, 0, 0); tirs += u.munitions != av; } f.avancerSaut(u, TICK); saute |= dhypot(u.x - px, u.z - pz) > 0.35; px = u.x; pz = u.z; } int sa = 0; const bool la = f.interieurDe(u.x, u.z, sa) == &r; dedans &= la == (sens < 0); ++faits; lineaire += !saute; duree = std::max(duree, t * TICK); }
      VERIFIER(n > 20 && faits == n && dedans && lineaire == n && !tirs && duree < 1.4, "franchissement : %d fenêtres sur %d, dans les deux sens, %.2f s au plus, sans à-coup ni tir en l'air", faits, n, duree);
      const Interieur& r = f.interieurs[0]; const Passage& w = r.fenetres[0]; const Structure& s = f.structures[size_t(r.structure)]; double x, z; Monde::versMonde(s, w.x - w.dx * 4, w.z - w.dz * 4, x, z); place(r, w, 1.3, 0); const auto essai = [&] { const bool o = f.franchir(u, x - u.x, z - u.z); u.saut = {}; return o; };
      u.recharge = 1; const bool coupe = essai() && u.recharge == 0; u.jambe = 0.8f; const bool blesse = essai(); u.jambe = 0; u.lancer = 0.5f; const bool lance = essai(); u.lancer = 0; place(r, w, 1.3, 0.8); const bool cote = essai(); place(r, w, 2.5, 0); const bool loin = essai(); place(r, w, 1.3, 0); const bool dos = f.franchir(u, u.x - x, u.z - z); const int q = f.creerUnite(u.faction, 0, 0, 0, false); double bx, bz; Monde::versMonde(s, w.x - w.dx * 1.56, w.z - w.dz * 1.56, bx, bz); f.unites[size_t(q)].x = bx; f.unites[size_t(q)].z = bz; const bool gene = f.franchir(f.unites[size_t(f.joueur)], x - f.unites[size_t(f.joueur)].x, z - f.unites[size_t(f.joueur)].z);
      VERIFIER(coupe && !blesse && !lance && !cote && !loin && !dos && !gene, "franchissement : coupe un rechargement ; refusé jambe touchée, grenade en main, de côté, de loin, de dos ou si quelqu'un est derrière");
      for (auto& i : f.interieurs) for (auto& v : i.fenetres) { double ax, az, cx, cz; const Structure& t = f.structures[size_t(i.structure)]; Monde::versMonde(t, v.x + v.dx * 2, v.z + v.dz * 2, ax, az); Monde::versMonde(t, v.x - v.dx * 2, v.z - v.dz * 2, cx, cz); std::vector<wr::ai::Point> c; f.ia->nav.actualiser(); if (!f.ia->nav.chemin({float(ax), 0, float(az)}, {float(cx), 0, float(cz)}, c)) continue; float l = 0; wr::ai::Point o{float(ax), 0, float(az)}; for (auto p : c) { l += wr::anim::norme(p - o); o = p; } parFenetre += l < 7; }
      VERIFIER(parFenetre > 10, "itinéraire : %d fenêtres prises au plus court quand la porte est loin", parFenetre); }
    const auto& r = m.interieurs[0]; const Structure s = m.structures[size_t(r.structure)]; double px, pz, dx, dz; const Passage* p = nullptr; for (auto& q : r.portes) if (q.a < 0) { p = &q; break; } Monde::versMonde(s, p->x - p->dx * 3, p->z - p->dz * 3, px, pz); Monde::versMonde(s, p->x + p->dx * 2, p->z + p->dz * 2, dx, dz); const wr::ai::Point a{float(px), 1.5f, float(pz)}, b{float(dx), 1.5f, float(dz)}, h{float(px), 2.6f, float(pz)}, g{float(dx), 2.6f, float(dz)};
    VERIFIER(m.ia->vue(a, b) && !m.ia->vue(h, g), "on voit par la porte, pas par le linteau");
    Unite& u = m.unites[size_t(m.joueur)]; u.x = dx; u.z = dz; u.pv = 100; u.etat = EtatUnite::Joueur; const int sid = r.structure; m.degatsStructure(sid, 1e9f, 0, 0, 0); VERIFIER(u.etat == EtatUnite::Mort && m.ia->vue({float(px), s.c.h * 0.3f + 1.5f, float(pz)}, {float(dx), s.c.h * 0.3f + 1.5f, float(dz)}) && !m.ia->vue({float(px), 0.5f, float(pz)}, {float(dx), 0.5f, float(dz)}), "effondrement : les occupants meurent, il reste des gravats");
  }
  {  // ordre de nettoyer un bâtiment où deux ennemis se cachent
    int gagnes = 0, claires = 0, tues = 0, pertes = 0, essais = 0; float duree = 0; std::string res; for (int g = 0; g < 18; ++g) { Donnees k = d; k.scenario.graine = uint64_t(1945 + g / 6); k.scenario.escouades.resize(1); k.scenario.escouades[0].nb = 6; k.reglages.strategie.etatMajorDelai = 0;   // les deux ennemis restent cachés où on les met
      k.scenario.escouades[0].ronde.clear(); k.scenario.chronologie.clear(); k.scenario.factionJoueur = k.scenario.escouades[0].faction; Monde m(k); m.statut = Statut::Commandant; const size_t bi = size_t(g % 6 * 5 + 2) % m.interieurs.size(); const Interieur& r = m.interieurs[bi]; const Structure& s = m.structures[size_t(r.structure)]; ++essais;
      Unite& j = m.unites[size_t(m.joueur)]; j.x = s.c.x - 14; j.z = s.c.z - s.c.p * 0.5 - 9; j.faction = m.D.scenario.factionJoueur; int n = 0; for (auto& u : m.unites) if (!u.humain) { u.x = s.c.x - 5 + (n % 3) * 2.5; u.z = s.c.z - s.c.p * 0.5 - 6 + (n / 3) * 2; u.objX = u.x; u.objZ = u.z; ++n; }
      std::vector<int> E; const int fe = 1 - m.D.scenario.factionJoueur; for (int q = 0; q < 2; ++q) { const Pan& c = r.salles[size_t(q ? r.salles.size() - 1 : r.salles.size() / 2)]; double x, z; Monde::versMonde(s, c.x + c.hx - 1, c.z + c.hz - 1, x, z); E.push_back(m.creerUnite(fe, x, z, 1, false)); m.unites.back().garde = float(q); } m.guerre.assign(m.guerre.size(), 1);
      for (int t = 0; t < 5; ++t) m.tick(); std::string refus; const auto L = m.ia->escouades(); if (L.empty()) continue; const wr::ai::Point ou{float(s.c.x), 0, float(s.c.z)}; if (!m.ia->ordre(L[0].id, 7, false, &ou, refus)) { res += refus; continue; }
      bool fini = false; int t = 0; for (; t < 20 * 240 && !fini; ++t) { m.tick(); const std::string ev = m.evenements(); if (ev.find("nettoye") != std::string::npos) { fini = true; ++claires; } else if (ev.find("incomplet") != std::string::npos || m.ia->escouades().empty()) fini = true; } int v = 0; for (int q : E) v += m.unites[size_t(q)].etat == EtatUnite::Mort; tues += v; for (int q = 0; q < n; ++q) pertes += m.unites[size_t(q)].etat == EtatUnite::Mort; gagnes += v == 2; duree = std::max(duree, t / 20.f); }
    // MESURÉ sur 240 essais : 75 à 79 % de bâtiments vidés, avant comme après le franchissement des fenêtres ; seuil à deux écarts types
    VERIFIER(gagnes >= 10 && claires >= 12, "nettoyage : %d bâtiments sur %d vidés de leurs occupants, %d entièrement vus, %d ennemis tués, %d pertes, %.0f s au plus %s", gagnes, essais, claires, tues, pertes, duree, res.c_str());
  }
  {  // relève, bataillons, civils : quartier_1945.json
    Donnees q; const std::string D(argc > 1 ? argv[1] : "data"); std::string err; const bool lu = chargerDonnees(q, lire(D + "/materiaux.json").c_str(), lire(D + "/armes.json").c_str(), lire(D + "/scenarios/quartier_1945.json").c_str(), lire(D + "/reglages.json").c_str(), err); VERIFIER(lu && q.avertissements.empty(), "quartier_1945.json : chargé sans avertissement %s", err.c_str());
    { Donnees k = q; k.reglages.bulleTps = 5000; Monde m(k); m.statut = Statut::Commandant; const size_t nb = m.ia->C.B.size(); std::set<int> types; int tues = 0, mur = 0; double avance = 1e9; const double d0 = 420 - 112; const auto civ0 = m.civils; double bouge = 0; for (int t = 0; t < 20 * 480; ++t) { m.tick(); m.evenements(); for (int e : m.ia->C.B[0].escouades) types.insert(int(m.ia->C.E[size_t(e)].effectif));
        if (t % 20 == 0) for (auto& u : m.civils) if (u.etat != EtatUnite::Mort) for (auto& s : m.structures) { double lx, lz; Monde::versLocal(s, u.x, u.z, lx, lz); mur += s.etat != 2 && s.interieur < 0 && std::fabs(lx) < s.c.l * 0.5 - 0.1 && std::fabs(lz) < s.c.p * 0.5 - 0.1; } }
      for (auto& u : m.unites) if (u.faction == 0 && !u.humain) avance = std::min(avance, dhypot(u.x - 288, u.z - 420)); int morts[2] = {}; for (auto& u : m.unites) if (u.etat == EtatUnite::Mort) ++morts[u.faction]; tues = m.civilsTues; for (size_t i = 0; i < m.civils.size(); ++i) bouge += dhypot(m.civils[i].x - civ0[i].x, m.civils[i].z - civ0[i].z); 
      VERIFIER(nb == 2 && types.size() >= 3 && avance < d0 / 2 && morts[0] && morts[1], "deux bataillons : %zu ordres différents donnés, l'attaque arrive à %.0f m de l'objectif, %d et %d morts en 8 min", types.size(), avance, morts[0], morts[1]);
      VERIFIER(m.civils.size() == 40 && bouge > 200 && !mur && tues < 20, "civils : %zu, déplacés de %.0f m en moyenne, %d tués, aucun dans un mur", m.civils.size(), bouge / double(m.civils.size()), tues); }
    { Donnees k = q; k.reglages.bulleTps = 5000; k.scenario.escouades = {q.scenario.escouades.back()}; Monde m(k); int releves = 0; std::set<int> gardes; bool vide = false; for (int t = 0; t < 20 * 900; ++t) { m.tick(); const std::string ev = m.evenements(); releves += ev.find("\"releve\"") != std::string::npos; const auto& r = m.ia->C.rondes[0]; vide |= r.hommes.empty(); for (int h : r.hommes) gardes.insert(h); }
      VERIFIER(releves >= 3 && gardes.size() >= 4 && !vide, "relève toutes les 3 min : %d en 15 min, %zu hommes différents ont monté la garde, jamais de poste vide", releves, gardes.size()); }
    { Donnees k = q; k.scenario.escouades.clear(); Monde m(k); Unite& j = m.unites[size_t(m.joueur)]; int occupes = 0, changes = 0; std::vector<int> pt; for (auto& c : m.ia->F.C) pt.push_back(c.point); for (int t = 0; t < 20 * 60; ++t) m.tick(); for (size_t i = 0; i < pt.size(); ++i) { changes += m.ia->F.C[i].point != pt[i]; occupes += m.ia->F.C[i].etat == wr::ai::EtatCivil::Fuite; } VERIFIER(changes > 20 && !occupes, "sans combat : %d civils sur %zu ont changé de place en 1 min, aucun ne fuit", changes, pt.size());
      Unite& c = m.civils[0]; j.x = c.x + 3; j.z = c.z + 3; m.ia->tir(j); int fuient = 0; for (int t = 0; t < 40; ++t) { m.tick(); } for (auto& z : m.ia->F.C) fuient += z.etat == wr::ai::EtatCivil::Fuite; const float moral = m.factions[0].moral; m.blesserCivil(1, 500, m.joueur, 0); VERIFIER(fuient > 5 && m.civils[1].etat == EtatUnite::Mort && m.factions[0].moral < moral && m.evenements().find("civil_tue") != std::string::npos, "un coup de feu : %d civils fuient ; un civil tué coûte du moral", fuient);
 }
    { Monde m(q); m.statut = Statut::Commandant; for (int t = 0; t < 60; ++t) m.tick(); const auto L = m.ia->escouades(); std::string refus; const int b0 = m.ia->C.E[1].bataillon; const wr::ai::Point p{L[0].pos.x, 0, L[0].pos.z}; const bool ok = m.ia->ordre(L[0].id, 1, false, &p, refus); int rompu = 0; for (int t = 0; t < 20 * 20; ++t) { m.tick(); rompu += m.ia->escouades()[0].etat == IaEscouade::EtatOrdre::Rompu; } const int pris = m.ia->C.B[0].escouades[0], apres = m.ia->C.E[size_t(pris)].bataillon; m.ia->ordre(L[0].id, 0, false, nullptr, refus); (void)b0;
      VERIFIER(ok && !rompu && apres == -1 && m.ia->C.E[size_t(pris)].bataillon == 0, "escouade prise en main par le joueur : elle quitte son bataillon, et le rejoint quand il la rend"); }
  }
  {  // SimLOD : hors de la bulle TPS, simulation 2D ; dans la bulle, simulation 3D complète
    Monde m(d); m.tick();
    VERIFIER(m.nbMacro > 0 && m.nbDetaillees > 0, "SimLOD : %d unités détaillées dans la bulle de %.0f m, %d en simulation vectorielle", m.nbDetaillees, d.reglages.bulleTps, m.nbMacro);
  }
  {  // IPhysicsWorld : l'adaptateur r88 répond comme l'ancien lancer de rayon ; Jolt (si compilé) concorde avec lui
    Monde m(d); int hits = 0, dTerr = 0, accord = 0, comp = 0; double ecartMax = 0; Rng r(7);
    auto jolt = []() { std::string av; auto p = creerPhysique("jolt", av); return std::make_pair(std::move(p), av.empty()); }();
    if (jolt.second) { jolt.first->set_heightfield(m.h.data(), m.n + 1, m.n + 1, float(m.cell)); std::vector<Boite> b; for (auto& s : m.structures) b.push_back(m.boiteDe(s)); jolt.first->set_boites(b); }
    for (int k = 0; k < 400; ++k) {
      float ox = r.sym() * 900, oz = r.sym() * 900, oy = float(m.hauteur(ox, oz)) + 1.5f + r.unif() * 30, a = r.unif() * 6.2832f, e = -0.05f - r.unif() * 0.3f;
      float dx = std::cos(a) * std::cos(e), dy = std::sin(e), dz = std::sin(a) * std::cos(e), d1, d2; int b1, b2;
      bool t1 = m.physique->raycast(ox, oy, oz, dx, dy, dz, 3000, d1, b1); hits += t1; dTerr += t1 && b1 < 0;
      if (jolt.second) { bool t2 = jolt.first->raycast(ox, oy, oz, dx, dy, dz, 3000, d2, b2); if (t1 != t2) ++comp; else if (t1 && t2) { ++comp; ecartMax = std::max(ecartMax, double(std::fabs(d1 - d2))); accord += std::fabs(d1 - d2) < 0.05f && b1 == b2; } }
    }
    VERIFIER(hits > 300 && dTerr > 0 && hits - dTerr > 0, "physique « %s » : %d rayons sur 400 touchent (%d terrain, %d bâtiments)", m.physique->nom(), hits, dTerr, hits - dTerr);
    if (jolt.second) VERIFIER(accord * 100 >= comp * 97, "Jolt contre r88 : %d / %d impacts identiques à 5 cm près (écart max %.3f m)", accord, comp, ecartMax);
    else std::printf("—      Jolt non compilé dans cette cible (option CMake G1_JOLT)\n");
  }
  {  // affichage : l'arme qu'on range est annoncée, puis l'autre est en main ; chargeur vide signalé
    g1_load(lire(D_ + "/materiaux.json").c_str(), lire(D_ + "/armes.json").c_str(), lire(D_ + "/scenarios/frontiere_1987.json").c_str(), lire(D_ + "/reglages.json").c_str()); g1_mode(0); for (int t = 0; t < 5; ++t) g1_tick();
    const auto J = [](int k) { return g1_unites()[int(g1_etat()[7]) * G1_STRIDE_UNITE + k]; }; const float arme = J(9), avant = J(36); const int ok = g1_changer_arme(2); g1_tick(); const float pendant = J(36), encore = J(9); for (int t = 0; t < 20; ++t) g1_tick();
    VERIFIER(ok && avant == 0 && pendant > 0.3f && encore == arme && J(9) != arme && J(36) == 0 && J(37) == 0, "changement d'arme visible : %.2f s restantes, puis l'autre arme", double(pendant));
  }
  {  // changer d'arme : la même règle pour tous, selon les circonstances et le poids
    { Monde m(d); Unite u; u.arme = m.D.arme("ak74"); u.humain = true; const int pkm = m.D.arme("pkm"), poing = m.D.arme("tt33"); const auto T = [&](int a) { return m.dureeChange(u, a, 1.f); }; const float base = T(u.arme), lourd = T(pkm), leger = T(poing); u.suppression = 1; const float feu = T(u.arme); u.suppression = 0; u.pose = 1; const float couche = T(u.arme); u.pose = 0; u.vx = 4; const float court = T(u.arme); u.vx = 0; u.humain = false; const float calme = T(u.arme); u.alerte = 2; const float combat = T(u.arme);
      VERIFIER(std::fabs(base - 1) < 1e-4f && std::fabs(leger - 1) < 1e-4f && feu < base && base < court && court < couche && lourd > 1.15f && calme > combat && std::fabs(combat - base) < 1e-4f, "changer d'arme : feu %.2f, debout %.2f, en courant %.2f, couché %.2f, lourde %.2f, au calme %.2f", double(feu), double(base), double(court), double(couche), double(lourd), double(calme)); } }
  {  // lanceurs : souffle arrière, ami derrière, tube jeté, missile sans cible, chevrotine, encombrement
    const auto scene = [&](const char* arme, auto&& corps) { Monde m(d); m.unites.resize(1); m.projectiles.clear(); m.structures.clear(); m.synchroniserPhysique(false); std::vector<uint16_t> px(16, 0); m.chargerHeightmap16(px.data(), 4, 0, 0); m.joueur = 0; Unite& u = m.unites[0]; u.x = u.z = 0; u.y = m.hauteur(0, 0); u.arme = d.arme(arme); u.munitions = 6; u.reserve = 9; u.enraye = false; u.usure = 0; u.pv = 100; u.humain = true; corps(m); };
    const auto homme = [](Monde& m, double x, double z) { Unite o = m.unites[0]; o.id = 90 + int(m.unites.size()); o.humain = false; o.x = x; o.z = z; o.y = m.hauteur(x, z); m.unites.push_back(o); };
    float derriere = 0, devant = 0, cote = 0; bool vu = false, libre = true; int reste = -1, partis = -1, plombs = 0; scene("rpg7", [&](Monde& m) { homme(m, 0, -4); homme(m, 0, 4); homme(m, 5, 0); vu = m.amiDerriere(m.unites[0], d.armes[size_t(d.arme("rpg7"))].souffle, 0); libre = !m.amiDerriere(m.unites[0], d.armes[size_t(d.arme("rpg7"))].souffle, 1.5708); m.tirer(m.unites[0], 0, 0); derriere = 100 - m.unites[1].pv; devant = 100 - m.unites[2].pv; cote = 100 - m.unites[3].pv; });
    VERIFIER(derriere > 10 && devant == 0 && cote == 0 && vu && libre, "RPG-7 : le souffle arrière blesse l'homme à 4 m derrière (%.0f), ni devant ni de côté ; l'IA voit l'ami derrière", double(derriere));
    scene("m72_law", [&](Monde& m) { m.tirer(m.unites[0], 0, 0); reste = m.unites[0].reserve; }); scene("sa7_grail", [&](Monde& m) { m.tirer(m.unites[0], 0, 0); partis = 0; for (auto& p : m.projectiles) partis += p.actif; }); scene("remington_870", [&](Monde& m) { m.tirer(m.unites[0], 0, 0); for (auto& p : m.projectiles) plombs += p.actif; });
    VERIFIER(reste == 0 && partis == 0 && plombs == d.armes[size_t(d.arme("remington_870"))].plombs && plombs >= 8, "M72 : tube jeté après un coup ; SA-7 : ne part pas sans avion ; fusil à pompe : %d plombs", plombs);
  }
  {  // atelier : fabriquer, améliorer, feu, fumée, bruit, à plat ventre
    using wr::inv::ItemKind; using wr::inv::count; using wr::inv::store;
    const auto plat = [&](auto&& corps) { Monde m(d); m.unites.resize(1); m.projectiles.clear(); m.structures.clear(); m.synchroniserPhysique(false); std::vector<uint16_t> px(16, 0); m.chargerHeightmap16(px.data(), 4, 0, 0); m.joueur = 0; m.mode = Mode::Tactique; Unite& u = m.unites[0]; u.x = u.z = 0; u.y = m.hauteur(0, 0); u.pv = 100; u.lacet = 0; u.humain = true; m.sac.l.items = {}; corps(m, m.unites[0]); };
    const auto autre = [](Monde& m, double x, double z) { Unite o = m.unites[0]; o.id = int(m.unites.size()); o.humain = false; o.x = x; o.z = z; o.y = m.hauteur(x, z); m.unites.push_back(o); return m.unites.size() - 1; };
    int recettes = 0; bool debout = true, interrompu = false; plat([&](Monde& m, Unite& u) { auto& l = m.sac.l; u.couvert = true;
      for (int r = 0; r < 7; ++r) { l.items = {}; for (auto& q : wr::inv::RECIPES[size_t(r)].needs) if (q.n) store(l, q.kind, q.n); const bool parti = m.fabriquer(r); for (int k = 0; k < 400 && m.sac.t > 0; ++k) m.tickSac(0.05); bool reste = false; for (auto& q : wr::inv::RECIPES[size_t(r)].needs) reste |= q.n && count(l, q.kind) > 0; recettes += parti && !reste && count(l, wr::inv::RECIPES[size_t(r)].out) == 1; }
      l.items = {}; debout = m.fabriquer(0); store(l, ItemKind::Cloth, 1); store(l, ItemKind::Alcohol, 2); u.couvert = false; debout |= m.fabriquer(2); u.couvert = true; m.fabriquer(2); m.tickSac(0.05); u.pv -= 5; m.tickSac(0.05); interrompu = m.sac.t <= 0 && count(l, ItemKind::Alcohol) == 2 && !count(l, ItemKind::Molotov); });
    VERIFIER(recettes == 7 && !debout && interrompu, "atelier : %d recettes sur 7 ; refusé debout ou sans ingrédients ; touché, on s'arrête sans rien perdre", recettes);
    int loin = 1, cap = 0, prix = 0; float deg = 0, rech = 0; plat([&](Monde& m, Unite& u) { const int a = d.arme("akm"); u.arme = a; m.ranger(); auto& l = m.sac.l; store(l, ItemKind::WeaponPart, 99); u.couvert = true; loin = m.ameliorer(0); Structure q; q.c.role = Role::Depot; q.c.faction = u.faction; q.c.x = 5; q.c.z = 0; m.structures.push_back(q);
      for (int n = 0; n < 2; ++n) { m.ameliorer(0); for (int k = 0; k < 400 && m.sac.t > 0; ++k) m.tickSac(0.05); } prix = 99 - count(l, ItemKind::WeaponPart); cap = m.chargeurDe(u); u.amel.damage_lvl = 3; u.amel.reload_lvl = 3; rech = m.rechargeDe(u) / d.armes[size_t(a)].rechargement; u.munitions = 5; m.structures.clear(); m.tirer(u, 0, 0); for (auto& p : m.projectiles) if (p.actif) deg = p.degats / d.armes[size_t(a)].degats; });
    VERIFIER(!loin && cap == 36 && prix == 45 && std::fabs(deg - 1.15f) < 1e-3f && std::fabs(rech - 0.76f) < 1e-3f, "améliorations : à l'atelier seulement ; AKM palier 2 : %d coups pour %d pièces ; dégâts x %.2f, recharge x %.2f", cap, prix, double(deg), double(rech));
    float brule = 0, sauf = 0; int moins = 0, nappe = 0; plat([&](Monde& m, Unite& u) { m.ia.reset(); store(m.sac.l, ItemKind::Molotov, 1); m.choisirEngin(1); u.recharge = 0; const bool ok = m.armerGrenade(u, 0, 14); m.lancerGrenade(u); double fx = 0, fz = 0; const size_t a = autre(m, 0, 500), b = autre(m, 0, 520); for (int k = 0; k < 20 * 6; ++k) { m.tickProjectiles(0.05); if (!m.nappes.empty() && !nappe) { nappe = 1; fx = m.nappes[0].x; fz = m.nappes[0].z; m.unites[a].x = fx + 1; m.unites[a].z = fz; m.unites[a].y = m.nappes[0].y; m.unites[b].x = fx + 5; m.unites[b].z = fz; } m.tickNappes(0.05); if (nappe && brule == 0 && m.nappes[0].t > 1.6f) { brule = 100 - m.unites[a].pv; sauf = 100 - m.unites[b].pv; } } moins = ok && !count(m.sac.l, ItemKind::Molotov); });
    VERIFIER(nappe && moins && brule >= 40 && brule <= 50 && sauf == 0, "Molotov : nappe de feu, %.0f points en 1,6 s à 1 m, %.0f à 5 m", double(brule), double(sauf));
    bool avant = true, pendant = false, dessus = true, apres = true; plat([&](Monde& m, Unite&) { m.ia.reset(); const Arme& f = d.armes[size_t(d.arme("fumigene"))]; const double y = m.hauteur(0, 20); avant = m.enfume(0, y + 1.6, 0, 0, y + 1.6, 40); m.poserNappe(0, y, 20, f, 0, 0); for (int k = 0; k < 20 * 6; ++k) m.tickNappes(0.05); pendant = m.enfume(0, y + 1.6, 0, 0, y + 1.6, 40); dessus = m.enfume(0, y + 9, 0, 0, y + 9, 40); for (int k = 0; k < 20 * 40; ++k) m.tickNappes(0.05); apres = m.enfume(0, y + 1.6, 0, 0, y + 1.6, 40) || !m.nappes.empty(); });
    VERIFIER(!avant && pendant && !dessus && !apres, "fumigène : coupe la vue au bout de 6 s, pas au-dessus du nuage, dissipé après 35 s");
    bool haut = true, bas = false, deboutTouche = false; plat([&](Monde& m, Unite&) { const size_t a = autre(m, 0, 30); Unite& o = m.unites[a]; const double y = m.hauteur(0, 30); Touche t; deboutTouche = m.lancer(0, y + 0.9, 0, 0, 0, 1, 60, 0, t) && t.unite == int(a); o.couche = true; for (int k = 0; k < 20; ++k) m.tickPose(o, 0.05); haut = m.lancer(0, y + 0.9, 0, 0, 0, 1, 60, 0, t) && t.unite == int(a); bas = m.lancer(0, y + 0.3, 0, 0, 0, 1, 60, 0, t) && t.unite == int(a); });
    VERIFIER(deboutTouche && !haut && bas, "à plat ventre : la balle à 0,9 m passe au-dessus, celle à 0,3 m touche");
    const auto bruit = [&](const char* i) { return d.armes[size_t(d.arme(i))].bruit; }; VERIFIER(bruit("skorpion_vz61") > 0 && bruit("skorpion_vz61") < bruit("akm") && bruit("akm") < bruit("svd_dragunov"), "bruit : Skorpion %.0f m, AKM %.0f m, SVD %.0f m", double(bruit("skorpion_vz61")), double(bruit("akm")), double(bruit("svd_dragunov")));
  }
  {  // hausse de la lunette : réglée à 600 m, la balle passe au point visé à 600 m
    double ecart[2] = {}; for (int h = 0; h < 2; ++h) { Monde m(d); m.unites.clear(); m.projectiles.clear(); m.structures.clear(); std::vector<uint16_t> px(16, 0); m.chargerHeightmap16(px.data(), 4, 0, 0); const int a = d.arme("svd_dragunov"); const Arme& A = d.armes[size_t(a)]; const double t = h ? m.chute(A, 600) : 0, c = std::sqrt(1 - t * t); Projectile p{}; p.y = 200; p.z = -300; p.vz = A.v0 * c; p.vy = A.v0 * t; p.arme = a; p.vie = 5; p.actif = true; p.tireur = -1; m.projectiles.push_back(p);
      double y0 = 200, z0 = -300; while (m.projectiles[0].actif && m.projectiles[0].z < 300) { y0 = m.projectiles[0].y; z0 = m.projectiles[0].z; m.tickProjectiles(SOUS_PAS_BALISTIQUE); } const Projectile& q = m.projectiles[0]; ecart[h] = y0 + (q.y - y0) * (300 - z0) / std::max(1e-6, q.z - z0) - 200; }
    VERIFIER(ecart[0] < -2 && std::fabs(ecart[1]) < 0.08, "SVD à 600 m : %.2f m sans hausse, %.3f m avec le tambour à 600", ecart[0], ecart[1]);
  }
  {  // stratégique : 30 jours, économie finie, acte avancé
    g1_load(lire(D_ + "/materiaux.json").c_str(), lire(D_ + "/armes.json").c_str(), lire(D_ + "/scenarios/cuba_1958.json").c_str(), lire(D_ + "/reglages.json").c_str());
    g1_mode(2); while (g1_etat()[1] < 30 * 24 * 3600.f) { g1_tick(); if (std::string(g1_events()).find("ralenti") != std::string::npos) g1_mode(2); }
    const float* F = g1_factions(); bool fini = true; for (int i = 0; i < g1_factions_count() * G1_STRIDE_FACTION; ++i) fini &= std::isfinite(F[i]);
    VERIFIER(fini, "Cuba, 30 jours en vue stratégique : grandeurs économiques finies (inflation régime %.1f %%)", F[3] * 100);
  }
  std::printf("\n%d / %d vérifications réussies\n", total - echecs, total);
  return echecs ? 1 : 0;
}

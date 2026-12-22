// Vérifications de la couche stratégique : chaque effet est provoqué par une action du monde (bâtiment détruit, frappe, présence), puis lu
// dans un autre module (convois, production, moral des soldats, relations). g1_tests_strategie <dossier data>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include "g1/api.h"
#include "g1/ia_escouade.hpp"
#include "g1/monde.hpp"
#include "g1/strategie.hpp"

using namespace g1; using wr::strat::DetectionState; using wr::strat::StrikeKind;
static int echecs = 0, total = 0;
#define VERIFIER(c, ...) do { ++total; if (!(c)) { ++echecs; std::printf("ÉCHEC  "); } else std::printf("ok     "); std::printf(__VA_ARGS__); std::printf("\n"); } while (0)
static std::string lire(const std::string& p) { std::ifstream f(p, std::ios::binary); std::stringstream s; s << f.rdbuf(); return s.str(); }
static int compter(const std::string& e, const char* t) { int n = 0; const std::string k = std::string("\"type\":\"") + t + "\""; for (size_t p = 0; (p = e.find(k, p)) != std::string::npos; ++p) ++n; return n; }
static std::string avancer(Monde& m, int n) { std::string e; for (int t = 0; t < n; ++t) { m.tick(); e += m.evenements(); } return e; }
static int structure(const Monde& m, Role r, int f, double x = 1e9, double z = 1e9) { int b = -1; double bd = 1e30; for (size_t i = 0; i < m.structures.size(); ++i) { const auto& c = m.structures[i].c; if (c.role != r || (f >= -1 && c.faction != f)) continue; const double d = x > 1e8 ? 0 : dhypot(c.x - x, c.z - z); if (d < bd) { bd = d; b = int(i); } } return b; }

int main(int argc, char** argv) {
  const std::string D = argc > 1 ? argv[1] : "data"; std::string err; const auto charger = [&](Donnees& d, const char* s) { return chargerDonnees(d, lire(D + "/materiaux.json").c_str(), lire(D + "/armes.json").c_str(), lire(D + "/scenarios/" + s).c_str(), lire(D + "/reglages.json").c_str(), err) && d.avertissements.empty(); };
  Donnees d, b; const bool l1 = charger(d, "frontiere_1987.json"), l2 = charger(b, "berlin_1945.json"); VERIFIER(l1 && l2, "scénarios chargés sans avertissement %s", err.c_str()); for (auto& a : d.avertissements) std::printf("  %s\n", a.c_str());
  Donnees vide = d; vide.scenario.escouades.clear();                  // personne sur le terrain : on isole la couche
  const int OUEST = d.faction("ouest"), GARDE = d.faction("garde_nord"), EST = d.faction("est"), NEUTRE = d.faction("neutre");
  {  // découpage
    Monde m(d); const Strategie& s = *m.strat; int n = 0, bon = 0; for (auto& q : s.secteurs) { n += q.cellules; bon += s.secteurDe(q.x, q.z) == int(&q - s.secteurs.data()); }
    VERIFIER(n == m.n * m.n && bon == int(s.secteurs.size()) && bon >= 8, "%d secteurs : toute la carte est couverte, chacun contient son point fort", bon);
    const auto* q = s.secteur(m.structures[size_t(structure(m, Role::Aerodrome, OUEST))].c.x, -900); VERIFIER(q && wr::strat::has(q->s.infra_mask, wr::strat::InfraFlags::Airfield) && q->s.owner_faction == OUEST && q->s.supply_level > 0.9f && q->s.morale > 0.7f, "infrastructures et propriétaire lus sur les bâtiments");
  }
  for (const char* n : {"berlin_1945.json", "cuba_1958.json", "frontiere_1987.json"}) {   // un secteur coupé avant le premier coup de feu : route oubliée au scénario
    Donnees k; charger(k, n); Monde m(k); int coupes = 0; for (auto& q : m.strat->secteurs) if (!q.relie) { ++coupes; std::printf("  coupé : (%.0f, %.0f)\n", q.x, q.z); } VERIFIER(!coupes, "%s : au départ, chaque secteur est relié à son arrière", n);
  }
  {  // un pont détruit coupe vraiment : les routes, le secteur et les convois
    Monde m(b); const int W = b.faction("wehrmacht"), R = b.faction("armee_rouge"); const int ap = structure(m, Role::AvantPoste, W, 22, 110); m.structures[size_t(ap)].c.faction = R;   // tête de pont rouge au nord de la Spree
    m.unites.clear(); m.ia.reset(); m.joueur = m.creerUnite(R, 0, -900, 0, true); avancer(m, 100); const Secteur& q = *m.strat->secteur(22, 110); const bool relie = q.relie; const float av = q.s.supply_level, mo = q.s.morale;
    for (int i = 0; i < int(m.structures.size()); ++i) if (m.structures[size_t(i)].c.role == Role::Pont) m.degatsStructure(i, 1e9f, W, 0, 0); const std::string e = avancer(m, 2);
    VERIFIER(relie && !q.relie && q.s.supply_level < av - 0.5f && q.s.morale < mo && compter(e, "secteur_coupe") == 1, "ponts détruits : le secteur de la tête de pont est coupé (ravitaillement %.2f puis %.2f)", av, q.s.supply_level);
    m.structures[size_t(ap)].stock[Munitions] = 0; m.definirEchelle(Mode::Strategique); std::string f; for (int t = 0; t < 400; ++t) { if (m.mode != Mode::Strategique) m.definirEchelle(Mode::Strategique); f += avancer(m, 1); }
    VERIFIER(m.structures[size_t(ap)].stock[Munitions] <= 0 && f.find("\"convoi_part\",\"faction\":" + std::to_string(R) + ",\"destination\":" + std::to_string(ap)) == std::string::npos, "20 h plus tard : aucun convoi n'a pu l'atteindre, moral du secteur %.2f", q.s.morale);
  }
  {  // un dépôt détruit perd son stock, le secteur sa production
    Monde m(vide); avancer(m, 1); const int k = structure(m, Role::Depot, EST); Structure& s = m.structures[size_t(k)]; const Secteur& q = *m.strat->secteur(s.c.x, s.c.z); const float av = q.s.supply_level, pr = m.strat->production(s); const float st = s.stock[Munitions];
    m.degatsStructure(k, 1e9f, OUEST, 0, 0); const std::string e = avancer(m, 1); VERIFIER(st > 0 && s.stock[Munitions] <= 0 && q.s.supply_level < av && m.strat->production(s) < pr && !wr::strat::has(q.s.infra_mask, wr::strat::InfraFlags::SupplyDepot) && compter(e, "depot_detruit") == 1, "dépôt détruit : %.0f cartouches perdues, ravitaillement %.2f puis %.2f, production %.2f puis %.2f", st, av, q.s.supply_level, pr, m.strat->production(s));
  }
  {  // moral bas : usines ralenties, garnison plus fragile, insurrection
    float bien[2]; for (int c = 0; c < 2; ++c) { Monde m(vide); for (auto& q : m.strat->secteurs) if (c) q.s.morale = 0.1f; const float v = m.factions[size_t(EST)].stock[Munitions]; m.tickEconomie(); bien[c] = m.factions[size_t(EST)].stock[Munitions] - v; } VERIFIER(bien[0] > 0 && bien[1] < bien[0] * 0.7f, "moral effondré : %.0f munitions produites par heure au lieu de %.0f", bien[1], bien[0]);
    int tient[2] = {}; double recul[2] = {}; for (int c = 0; c < 2; ++c) for (int g = 0; g < 4; ++g) { Donnees k = d; k.scenario.graine = uint64_t(50 + g); k.reglages.bulleTps = 5000; for (auto& f : k.factions) f.frappes = {}; k.reglages.strategie.hausse = k.reglages.strategie.baisse = 0; Monde m(k); if (c) for (auto& q : m.strat->secteurs) if (q.s.owner_faction == EST) q.s.morale = 0.05f;
      std::vector<int> E; int replis = 0; avancer(m, 20); for (auto& s : m.ia->C.S) if (s.camp == EST) { tient[c] += s.moral > 0.5f; } for (size_t i = 0; i < m.unites.size(); ++i) if (m.unites[i].faction == EST) E.push_back(int(i)); std::vector<char> parti(m.unites.size(), 0); for (int t = 0; t < 100; ++t) { if (t % 10 == 0) for (int i : E) m.ia->C.balleProche(i, 0.3f, {float(m.unites[size_t(i)].x), 0, float(m.unites[size_t(i)].z - 40)}); avancer(m, 1); for (int i : E) parti[size_t(i)] |= m.ia->C.S[size_t(i)].intention.geste == wr::ai::Geste::Decrocher; } for (char q : parti) replis += q; recul[c] += replis; }
    VERIFIER(tient[0] > 60 && tient[1] == 0 && recul[1] > recul[0], "garnison sous le même feu : %.0f décrochages à moral local normal, %.0f à moral local ruiné", recul[0], recul[1]);
    Monde m(vide); m.definirEchelle(Mode::Strategique); std::string e; for (int t = 0; t < 1200; ++t) { m.mode = Mode::Strategique; m.echelle = 3600; for (auto& q : m.strat->secteurs) if (q.s.owner_faction == EST) q.s.morale = 0.0f; e += avancer(m, 1); } int mi = 0; for (auto& u : m.unites) mi += u.faction == d.faction("milice"); VERIFIER(compter(e, "insurrection") > 0 && mi >= 4, "secteurs de l'Est à moral nul : %d insurrections en 60 h, %d insurgés", compter(e, "insurrection"), mi);
    Monde p(vide); for (int t = 0; t < 1200; ++t) { p.mode = Mode::Strategique; p.echelle = 3600; e = avancer(p, 1); } bool stable = true; float bas = 1; for (auto& q : p.strat->secteurs) { stable &= q.s.morale > 0.6f && !q.s.insurgency_risk; bas = std::min(bas, q.s.morale); } VERIFIER(stable, "sans guerre sur place, 60 h : tous les secteurs restent stables (moral le plus bas %.2f)", bas);
  }
  {  // radar : un point inconnu, puis identifié à vue, puis suivi, puis oublié
    Monde m(vide); m.ia.reset(); m.unites.clear(); m.joueur = m.creerUnite(OUEST, 0, -700, 0, true); std::vector<int> E; for (int k = 0; k < 6; ++k) E.push_back(m.creerUnite(EST, -100 + k * 4, -150, 0, false)); for (int u : E) { m.unites[size_t(u)].objX = m.unites[size_t(u)].x; m.unites[size_t(u)].objZ = m.unites[size_t(u)].z; }
    m.definirEchelle(Mode::Strategique); m.echelle = 1; avancer(m, 40); const auto& P = m.strat->pistes[size_t(OUEST)]; const Piste* p = nullptr; for (auto& q : P) if (dhypot(q.x + 90, q.z + 150) < 60) p = &q; const int id = p ? p->id : -1;
    // à plus de 180 m de tout homme de l'Ouest et de ses alliés
    VERIFIER(p && p->etat == DetectionState::RadarBlip && p->faction == -1 && p->nb == 0 && p->rayon > 20, "radar : un seul écho pour six hommes, ni camp ni effectif");
    bool fuite = false; for (auto& q : m.strat->pistes[size_t(NEUTRE)]) fuite |= dhypot(q.x + 90, q.z + 150) < 60; bool allie = false; for (auto& q : m.strat->pistes[size_t(GARDE)]) allie |= q.id > 0 && dhypot(q.x + 90, q.z + 150) < 60; VERIFIER(!fuite && allie, "le radar de l'Ouest renseigne son allié, pas le neutre");
    const int o = m.creerUnite(OUEST, -90, -230, 0, false); m.unites[size_t(o)].macro = true; for (int u : E) m.unites[size_t(u)].macro = true; avancer(m, 40); p = nullptr; for (auto& q : P) if (dhypot(q.x + 90, q.z + 150) < 60) p = &q; VERIFIER(p && p->etat == DetectionState::Identified && p->faction == EST && p->nb == 6 && p->id == id, "éclaireur à 80 m : même piste, camp et effectif connus (%d)", p ? p->nb : 0);
    m.unites[size_t(o)].x = 0; m.unites[size_t(o)].z = -900; avancer(m, 40); p = nullptr; for (auto& q : P) if (q.id == id) p = &q; VERIFIER(p && p->etat == DetectionState::Identified && p->age <= 0, "éclaireur parti : la piste reste identifiée tant que le radar la suit");
    for (auto& s : m.structures) if ((s.c.role == Role::Radar) && s.c.faction == OUEST) m.degatsStructure(int(&s - m.structures.data()), 1e9f, EST, 0, 0); avancer(m, 400); float r = 0; for (auto& q : P) if (q.id == id) r = q.rayon; avancer(m, 1200); bool reste = false; for (auto& q : P) reste |= q.id == id; VERIFIER(r > 30 && !reste, "radar détruit : croyance de plus en plus vague (%.0f m à 20 s), oubliée en 80 s", r);
  }
  {  // un écho près d'une escouade : elle va voir, sans savoir qui
    Donnees k = d; for (auto& f : k.factions) f.frappes = {}; k.scenario.escouades = {d.scenario.escouades[0]}; Monde m(k); avancer(m, 20); const Unite& u = m.unites[0]; const bool ok = m.ia->renseigner(OUEST, u.x + 90, u.z, 35, 150); int doute = 0, tireurs = 0; for (int t = 0; t < 200; ++t) { avancer(m, 1); for (auto& s : m.ia->C.S) { doute += s.alerte == wr::ai::Alerte::Doute; tireurs += s.intention.tir; } } bool sur = false; for (auto& c : m.ia->C.S[0].contacts) sur |= c.confirme; VERIFIER(ok && doute > 0 && !tireurs && !sur, "écho transmis par radio : l'escouade doute et cherche, aucun tir");
  }
  {  // escalade
    Monde m(vide); std::string r, e; m.statut = Statut::Commandant; const Secteur& q = *m.strat->secteur(-300, 900); const float mo = q.s.morale, mond = m.strat->moralMondial(); const int aero = structure(m, Role::Aerodrome, EST); const bool a = m.strat->frapper(OUEST, StrikeKind::CruiseMissile, -300, 900, false, r); e = avancer(m, 402);
    VERIFIER(a && m.structures[size_t(aero)].etat == 2 && q.s.morale < mo - 0.1f && m.strat->moralMondial() < mond && m.strat->tension >= 11 && m.relations[size_t(NEUTRE) * m.factions.size() + size_t(OUEST)] < 10, "missile : aérodrome détruit, moral du secteur %.2f puis %.2f, tension %.0f, le neutre s'éloigne", mo, q.s.morale, m.strat->tension);
    VERIFIER(e.find("\"faction\":" + std::to_string(EST) + ",\"secteur\"") != std::string::npos && e.find("\"represailles\":true") != std::string::npos && !m.strat->frappes.empty(), "l'Est riposte ; sans aérodrome, seulement à l'artillerie (nature %d)", m.strat->frappes.empty() ? -1 : int(m.strat->frappes[0].type)); const bool deux = m.strat->frapper(OUEST, StrikeKind::CruiseMissile, 0, 800, false, r); VERIFIER(!deux && !r.empty(), "arsenal fini : « %s »", r.c_str());
    Monde c(vide); c.statut = Statut::Commandant; const float monde = c.strat->moralMondial(); const int cible = c.creerUnite(EST, 90, 700, 0, false); c.unites[size_t(cible)].objX = 90; c.unites[size_t(cible)].objZ = 700; const bool n = c.strat->frapper(OUEST, StrikeKind::CBRN, 40, 800, false, r); e = avancer(c, 802); const float tens = c.strat->tension; const size_t nf = c.factions.size(); e += avancer(c, 1600);
    VERIFIER(n && tens >= 44 && c.strat->moralMondial() < monde - 0.2f && !c.strat->allies(GARDE, OUEST) && c.strat->a(NEUTRE, OUEST, wr::strat::Embargo) && c.factions[size_t(OUEST)].sanctions > 0.9f && c.strat->embargo(OUEST) > 0.9f, "CBRN : tension %.0f, moral mondial %.2f puis %.2f, alliance rompue, embargo général", tens, monde, c.strat->moralMondial()); VERIFIER(c.unites[size_t(cible)].etat == EtatUnite::Mort && e.find("\"faction\":" + std::to_string(EST)) != std::string::npos && c.relations[size_t(NEUTRE) * nf + size_t(OUEST)] < -30, "retombées mortelles à 110 m du point d'impact, représailles lancées");  // les retombées tuent en une minute environ à mi-rayon
    Monde h(b); VERIFIER(!h.strat->frapper(0, StrikeKind::CBRN, 0, 400, false, r) && !h.strat->frapper(0, StrikeKind::Artillery, 0, 400, false, r), "Berlin 1945 : aucun arsenal au scénario, aucune frappe possible");
  }
  {  // coalitions
    Monde m(vide); m.statut = Statut::Commandant; std::string r; const size_t nf = m.factions.size(); VERIFIER(!m.strat->traiter(OUEST, EST, wr::strat::Alliance, true, r) && !m.strat->traiter(OUEST, NEUTRE, wr::strat::Alliance, true, r) && m.strat->traiter(OUEST, NEUTRE, wr::strat::Transit, true, r), "traités : ni avec l'ennemi, ni alliance à relation faible ; droit de passage accordé"); m.strat->fixer(OUEST, NEUTRE, wr::strat::Transit, false);
    const int u = m.creerUnite(OUEST, 860, -300, 0, false); m.unites[size_t(u)].objX = 860; m.unites[size_t(u)].objZ = -300; const float rel = m.relations[size_t(NEUTRE) * nf + size_t(OUEST)]; std::string e = avancer(m, 20 * 20); const bool somme = compter(e, "neutralite") == 1; e += avancer(m, 20 * 15); const bool rupture = compter(e, "neutralite") == 2 && m.relations[size_t(NEUTRE) * nf + size_t(OUEST)] < rel - 15; e += avancer(m, 20 * 200);
    VERIFIER(somme && rupture && m.guerre[size_t(NEUTRE) * nf + size_t(OUEST)], "neutralité violée : sommation, rupture à 30 s, guerre ensuite"); Monde p(vide); p.strat->fixer(OUEST, NEUTRE, wr::strat::Transit, true); const int v = p.creerUnite(OUEST, 860, -300, 0, false); p.unites[size_t(v)].objX = 860; p.unites[size_t(v)].objZ = -300; e = avancer(p, 20 * 60); VERIFIER(!compter(e, "neutralite"), "avec droit de passage : aucun incident");
    Monde k(vide); k.factions[size_t(OUEST)].stock[Biens] = 1000; Monde z(vide); z.factions[size_t(OUEST)].stock[Biens] = 1000; for (size_t f = 0; f < nf; ++f) z.strat->fixer(int(f), OUEST, wr::strat::Embargo, true); k.tickEconomie(); z.tickEconomie(); VERIFIER(k.factions[size_t(OUEST)].recettes - z.factions[size_t(OUEST)].recettes > 39000, "embargo général : recettes horaires %.0f au lieu de %.0f", z.factions[size_t(OUEST)].recettes, k.factions[size_t(OUEST)].recettes);
    Donnees a = d; for (auto& f : a.factions) f.frappes = {}; a.scenario.escouades = {d.scenario.escouades[3], d.scenario.escouades[4]}; EscouadeCfg en = d.scenario.escouades[7]; en.x = en.objX = -300; en.z = en.objZ = -330; a.scenario.escouades.push_back(en); Monde q(a); e = avancer(q, 60); VERIFIER(e.find("\"patrouille\"") != std::string::npos && q.strat->patrouilles() > 0, "secteur de l'Ouest attaqué : la Garde du Nord y envoie une escouade et l'annonce par radio");
  }
  {  // API, seulement au Commandant ; coût ; déterminisme
    const auto charge = [&](const char* sc) { return g1_load(lire(D + "/materiaux.json").c_str(), lire(D + "/armes.json").c_str(), lire(D + "/scenarios/" + sc).c_str(), lire(D + "/reglages.json").c_str()); };
    charge("berlin_1945.json"); const int refus = g1_frappe(0, 0, 0) + g1_traite(1, 4, 1); const std::string ev = g1_events(); VERIFIER(!refus && compter(ev, "refus") == 2, "l'Agent n'a ni frappe ni traité");
    unsigned h[2]; float pire = 0; for (int k = 0; k < 2; ++k) { charge("frontiere_1987.json"); g1_frappe(0, 40, 130); for (int t = 0; t < 2400; ++t) { g1_tick(); g1_events(); if (t > 200) pire = std::max(pire, g1_strategie()[6]); } h[k] = g1_hash(); } const float* H = g1_heatmap(7); float mn = 1, mx = 0; for (int i = 0; i < g1_terrain_n() * g1_terrain_n(); ++i) { mn = std::min(mn, H[i]); mx = std::max(mx, H[i]); }
    VERIFIER(h[0] == h[1] && g1_secteurs_count() >= 8 && g1_pistes_count() > 0 && mn >= 0 && mx <= 1 && mx > mn, "deux parties identiques (%08x), %d secteurs, %d pistes", h[0], g1_secteurs_count(), g1_pistes_count()); std::printf("—      coût de la couche : %.0f µs au pire passage, à 0,5 Hz\n", pire);
  }
  std::printf("\n%d / %d vérifications stratégiques réussies\n", total - echecs, total); return echecs ? 1 : 0;
}

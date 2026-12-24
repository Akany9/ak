// Phase de chargement : SEUL fichier qui analyse du JSON (nlohmann/json, sans exceptions). Les textes sont lus une fois,
// recopiés dans des structures C++ (core.hpp), puis plus jamais relus pendant la partie. Un champ absent est signalé dans
// les avertissements et remplacé par la valeur de repli déclarée dans core.hpp — même règle que pg_load() dans r88.
#include <nlohmann/json.hpp>
#include "g1/monde.hpp"

namespace g1 {
using J = nlohmann::json;

namespace {
struct Lecteur {
  std::vector<std::string>& av; std::string ctx;
  template <class T> void num(const J& o, const char* k, T& v) {
    auto it = o.find(k);
    if (it == o.end() || !it->is_number()) { av.push_back(ctx + "." + k + " absent : repli " + std::to_string(double(v))); return; }
    v = it->template get<T>();
  }
  template <class T> void opt(const J& o, const char* k, T& v) { auto it = o.find(k); if (it != o.end() && it->is_number()) v = it->template get<T>(); }
  void str(const J& o, const char* k, std::string& v) { auto it = o.find(k); if (it != o.end() && it->is_string()) v = it->get<std::string>(); }
  void boolean(const J& o, const char* k, bool& v) { auto it = o.find(k); if (it != o.end() && it->is_boolean()) v = it->get<bool>(); }
  template <size_t N> bool vec(const J& o, const char* k, double (&v)[N]) {
    auto it = o.find(k); if (it == o.end() || !it->is_array() || it->size() < N) return false;
    for (size_t i = 0; i < N; ++i) { if (!(*it)[i].is_number()) return false; v[i] = (*it)[i].get<double>(); }
    return true;
  }
};
J analyser(const char* txt, const char* nom, std::string& erreur) {
  J j = J::parse(txt ? txt : "", nullptr, false, true);   // pas d'exception, commentaires autorisés
  if (j.is_discarded() || !j.is_object()) erreur = std::string(nom) + " : JSON invalide";
  return j;
}
uint32_t couleur(const J& o) {
  auto it = o.find("couleur"); if (it == o.end() || !it->is_string()) return 0xffffff;
  std::string s = it->get<std::string>(); if (!s.empty() && s[0] == '#') s.erase(0, 1);
  return uint32_t(std::strtoul(s.c_str(), nullptr, 16));
}
template <class E> E enumParNom(const J& o, const char* k, std::initializer_list<const char*> noms, E repli) {
  auto it = o.find(k); if (it == o.end() || !it->is_string()) return repli;
  int i = 0; for (auto n : noms) { if (*it == n) return E(i); ++i; }
  return repli;
}
const std::initializer_list<const char*> ZONES = {"aucune", "residentiel_faible", "residentiel_moyen", "residentiel_dense", "bidonville",
                                                  "commercial", "industriel", "ressource", "militaire", "agricole"};
const std::initializer_list<const char*> ROLES = {"residentiel", "hopital", "usine", "pont", "qg", "avant_poste", "mine", "radio", "banque", "ruine", "stade", "depot", "caserne", "aerodrome", "base_navale", "radar"};
Arme lireArme(Lecteur& L, const J& a) {
    Arme x; L.ctx = "armes"; L.str(a, "id", x.id); L.str(a, "nom", x.nom); L.ctx += "." + x.id;
    L.num(a, "v0", x.v0); L.num(a, "masse_g", x.masseG); L.num(a, "trainee_k", x.traineeK); L.num(a, "cadence_rpm", x.cadenceRpm);
    L.num(a, "dispersion_moa", x.dispersionMoa); L.num(a, "degats", x.degats); L.num(a, "penetration_mm", x.penetrationMm); L.num(a, "portee", x.portee);
    L.num(a, "chargeur", x.chargeur); L.num(a, "rechargement", x.rechargement); L.num(a, "usure_par_tir", x.usureParTir); L.num(a, "enrayement_base", x.enrayementBase);
    L.boolean(a, "explosif", x.explosif); L.boolean(a, "poing", x.poing); L.opt(a, "rayon_explosion", x.rayonExplosion); L.opt(a, "impulsion", x.impulsion); L.opt(a, "delai", x.delai); L.opt(a, "souffle", x.souffle); L.opt(a, "poids_kg", x.poidsKg); L.boolean(a, "unique", x.unique); L.boolean(a, "antiaerien", x.antiaerien); L.opt(a, "plombs", x.plombs); L.str(a, "calibre", x.calibre); L.opt(a, "bruit", x.bruit); L.opt(a, "feu", x.feu); L.opt(a, "fumee", x.fumee); L.opt(a, "nappe", x.nappe);
    return x;
}
}  // namespace

int Donnees::arme(const std::string& id) const { for (size_t i = 0; i < armes.size(); ++i) if (armes[i].id == id) return int(i); return 0; }
int Donnees::faction(const std::string& id) const {
  for (size_t i = 0; i < factions.size(); ++i) if (factions[i].id == id) return int(i);
  return -1;
}

bool chargerDonnees(Donnees& d, const char* tMat, const char* tArmes, const char* tScen, const char* tReg, std::string& erreur, const char* tVeh, const char* tMar, const char* tRad, const char* tCon) {
  d = Donnees{}; erreur.clear();
  J jm = analyser(tMat, "materiaux.json", erreur), ja = analyser(tArmes, "armes.json", erreur),
    js = analyser(tScen, "scenario", erreur), jr = analyser(tReg, "reglages.json", erreur);
  if (!erreur.empty()) return false;
  Lecteur L{d.avertissements, ""};

  for (auto& m : jm["materiaux"]) {
    Materiau x; L.ctx = "materiaux"; L.str(m, "nom", x.nom); L.num(m, "epaisseur_mm", x.epaisseurMm); L.num(m, "resistance", x.resistance); L.num(m, "pv_par_m3", x.pvParM3);
    d.materiaux.push_back(x);
  }
  if (d.materiaux.empty()) d.materiaux.push_back(Materiau{"defaut"});
  auto mat = [&](const J& o) { auto it = o.find("materiau"); if (it != o.end() && it->is_string()) for (size_t i = 0; i < d.materiaux.size(); ++i) if (d.materiaux[i].nom == it->get<std::string>()) return int(i); return 0; };

  for (auto& a : ja["armes"]) d.armes.push_back(lireArme(L, a));
  if (d.armes.empty()) { erreur = "armes.json : aucune arme"; return false; }

  ScenarioCfg& s = d.scenario; L.ctx = "scenario";
  L.str(js, "id", s.id); L.str(js, "nom", s.nom); L.str(js, "epoque", s.epoque); L.str(js, "script", s.script); L.opt(js, "graine", s.graine); L.opt(js, "heure_depart", s.heureDepart);
  if (auto w = js.find("monde"); w != js.end() && w->is_object()) {
    L.ctx = "scenario.monde"; L.num(*w, "taille", s.taille); L.num(*w, "cellule", s.cellule); L.num(*w, "alt_min", s.altMin); L.num(*w, "alt_max", s.altMax);
    L.num(*w, "rugosite", s.rugosite); L.opt(*w, "niveau_eau", s.niveauEau);
  } else d.avertissements.push_back("scenario.monde absent : monde par défaut");
  for (auto& a : js["aplanir"]) if (a.is_array() && a.size() >= 5) s.aplanir.push_back({a[0].get<double>(), a[1].get<double>(), a[2].get<double>(), a[3].get<double>(), a[4].get<double>()});

  for (auto& f : js["factions"]) {
    FactionCfg x; L.ctx = "factions"; L.str(f, "id", x.id); L.str(f, "nom", x.nom); L.str(f, "type", x.type); L.ctx += "." + x.id; x.couleur = couleur(f);
    L.num(f, "tresor", x.tresor); L.opt(f, "dette", x.dette); L.num(f, "masse_monetaire", x.masseMonetaire); L.num(f, "impot", x.impot);
    if (auto b = f.find("budget"); b != f.end() && b->is_object()) {
      const char* postes[NB_POSTES] = {"education", "defense", "sante", "infrastructures", "dette"};
      for (int p = 0; p < NB_POSTES; ++p) L.opt(*b, postes[p], x.budget[p]);
    }
    L.str(f, "doctrine", x.doctrine); L.num(f, "agressivite", x.agressivite); L.num(f, "prudence", x.prudence); L.num(f, "corruption", x.corruption);
    L.num(f, "moral", x.moral); L.num(f, "stabilite", x.stabilite); L.boolean(f, "ia", x.ia); L.opt(f, "grenades", x.grenades); L.str(f, "arme", x.arme); L.str(f, "poing", x.poing); L.str(f, "doctrine_strategique", x.doctrineStrategique); if (double v[3]; L.vec(f, "frappes", v)) for (int k = 0; k < 3; ++k) x.frappes[size_t(k)] = std::max(0, int(v[k])); if (f.contains("grenade")) { L.str(f, "grenade", x.grenade); if (!x.grenade.empty() && (d.arme(x.grenade) == 0 || d.armes[size_t(d.arme(x.grenade))].delai <= 0)) { d.avertissements.push_back("factions." + x.id + ".grenade : arme à délai inconnue"); x.grenade.clear(); } }
    d.factions.push_back(x);
  }
  if (d.factions.empty()) { erreur = "scenario : aucune faction"; return false; }
  if (d.factions.size() > size_t(MAX_FACTIONS)) { erreur = "scenario : plus de 8 factions"; return false; }
  auto fac = [&](const J& o) { auto it = o.find("faction"); return (it != o.end() && it->is_string()) ? d.faction(*it) : -1; };

  for (auto& q : js["quartiers"]) {
    QuartierCfg x{}; double r[4]; if (!L.vec(q, "rect", r)) continue;
    x.x0 = r[0]; x.z0 = r[1]; x.x1 = r[2]; x.z1 = r[3]; x.zone = enumParNom(q, "zone", ZONES, Zone::ResidentielMoyen);
    L.opt(q, "densite", x.densite); double hh[2] = {x.hauteurMin, x.hauteurMax}; if (L.vec(q, "hauteur", hh)) { x.hauteurMin = float(hh[0]); x.hauteurMax = float(hh[1]); }
    x.materiau = mat(q); L.opt(q, "ruine", x.ruine); L.opt(q, "interieurs", x.interieur); L.opt(q, "civils", x.civils); x.faction = fac(q); s.quartiers.push_back(x);
  }
  for (auto& o : js["structures"]) {
    StructureCfg x; double p[2], dim[3]; if (!L.vec(o, "pos", p)) continue;
    x.role = enumParNom(o, "role", ROLES, Role::Residentiel); x.x = p[0]; x.z = p[1];
    if (L.vec(o, "dim", dim)) { x.l = float(dim[0]); x.h = float(dim[1]); x.p = float(dim[2]); }
    L.opt(o, "lacet", x.lacet); L.opt(o, "interieur", x.interieur); x.materiau = mat(o); x.faction = fac(o); s.structures.push_back(x);
  }
  for (auto& r : js["routes"]) if (r.is_array() && r.size() >= 4) s.routes.push_back({r[0].get<double>(), r[1].get<double>(), r[2].get<double>(), r[3].get<double>()});
  for (auto& e : js["escouades"]) {
    EscouadeCfg x; double p[2], o[2]; if (!L.vec(e, "pos", p)) continue; x.x = p[0]; x.z = p[1]; x.objX = p[0]; x.objZ = p[1];
    if (L.vec(e, "objectif", o)) { x.objX = o[0]; x.objZ = o[1]; }
    x.faction = std::max(0, fac(e)); L.opt(e, "nb", x.nb); L.opt(e, "releve", x.releve); if (e.contains("bataillon")) L.str(e, "bataillon", x.bataillon); L.str(e, "arme", x.arme); if (auto r = e.find("ronde"); r != e.end() && r->is_array()) for (auto& q : *r) if (q.is_array() && q.size() == 2 && q[0].is_number() && q[1].is_number()) x.ronde.push_back({q[0].get<double>(), q[1].get<double>()}); s.escouades.push_back(x);
  }
  for (auto& r : js["relations"]) {   // [faction a, faction b, valeur −100..100, "guerre" | "paix"]
    if (!r.is_array() || r.size() < 3 || !r[0].is_string() || !r[1].is_string() || !r[2].is_number()) continue;
    int a = d.faction(r[0]), b = d.faction(r[1]); if (a < 0 || b < 0) continue;
    s.relations.push_back({a, b, r[2].get<float>(), r.size() > 3 && r[3] == "guerre"});
  }
  for (auto& r : js["traites"]) {   // [faction a, faction b, "alliance" | "passage" | "embargo"] ; embargo : de a contre b
    if (!r.is_array() || r.size() < 3 || !r[0].is_string() || !r[1].is_string() || !r[2].is_string()) continue; const int a = d.faction(r[0]), b = d.faction(r[1]); const std::string t = r[2].get<std::string>();
    const uint8_t type = t == "alliance" ? 1 : t == "passage" ? 2 : t == "embargo" ? 4 : 0; if (a >= 0 && b >= 0 && a != b && type) s.traites.push_back({a, b, type}); else d.avertissements.push_back("scenario.traites : entrée ignorée");
  }
  for (auto& e : js["chronologie"]) {
    EvenementCfg x; L.opt(e, "heure", x.heure); L.str(e, "type", x.type); L.str(e, "cible", x.cible); L.opt(e, "valeur", x.valeur); L.str(e, "texte", x.texte);
    s.chronologie.push_back(x);
  }
  if (auto j = js.find("joueur"); j != js.end() && j->is_object()) {
    s.factionJoueur = std::max(0, fac(*j)); s.statut = enumParNom(*j, "statut", {"voyageur", "agent", "commandant"}, Statut::Voyageur);
    double p[2]; if (L.vec(*j, "pos", p)) { s.joueurX = p[0]; s.joueurZ = p[1]; }
    L.str(*j, "arme", s.armeJoueur); L.str(*j, "poing", s.poingJoueur);
  }
  if (auto a = js.find("actes"); a != js.end() && a->is_object()) L.opt(*a, "capital_acte_II", s.capitalActeII);

  if (tMar && *tMar) {   // marchandises de 1987
    static const char* RANG[] = {"fuel_drum_200l", "coffee_cocoa_sack", "timber_logs", "copper_ingot_crate", "rice_maize_sack", "medical_crate", "cement_pallet", "corrugated_iron", "ammo_crate_762", "weapon_parts_crate", "explosives_box", "rough_diamonds_case"}; J jm2 = analyser(tMar, "commodities_1987.json", erreur); if (!erreur.empty()) return false;
    for (auto& o : jm2["commodities"]) { Marchandise q; L.ctx = "commodities"; L.str(o, "id", q.id); L.ctx += "." + q.id; for (int k = 0; k < 12; ++k) if (q.id == RANG[k]) q.def.id = wr::econ::CommodityId(k + 1); if (q.def.id == wr::econ::CommodityId::None) { d.avertissements.push_back(L.ctx + " : marchandise inconnue"); continue; }
      L.str(o, "name", q.nom); L.str(o, "gameplay_use", q.usage); L.str(o, "visual_mesh", q.visuel); L.opt(o, "unit_weight_kg", q.def.unit_weight_kg); L.opt(o, "base_value_1987", q.def.base_value_1987); L.boolean(o, "flammable", q.def.flammable); L.boolean(o, "contraband", q.def.contraband);
      if (auto g = o.find("demand_multipliers"); g != o.end() && g->is_object()) { L.opt(*g, "port", q.def.demand[0]); L.opt(*g, "mining", q.def.demand[1]); L.opt(*g, "rural", q.def.demand[2]); L.opt(*g, "frontline", q.def.demand[3]); } if (!(q.def.unit_weight_kg > 0) || !(q.def.base_value_1987 > 0)) { d.avertissements.push_back(L.ctx + " : poids ou prix nul"); continue; } d.marchandises.push_back(q); }
    std::sort(d.marchandises.begin(), d.marchandises.end(), [](const Marchandise& a, const Marchandise& b) { return a.def.id < b.def.id; });
  }
  for (int k = 0; k < NB_CANAUX; ++k) { d.canaux[size_t(k)].id = "canal_" + std::to_string(k + 1); d.canaux[size_t(k)].nom = "Canal " + std::to_string(k + 1); d.canaux[size_t(k)].mhz = 88.5 + 4.375 * k; }
  if (tRad && *tRad) { J jr2 = analyser(tRad, "radios.json", erreur); if (!erreur.empty()) return false; int k = 0; for (auto& o : jr2["canaux"]) { if (k >= NB_CANAUX) break; CanalRadio& q = d.canaux[size_t(k++)]; L.ctx = "radios"; L.str(o, "id", q.id); L.str(o, "nom", q.nom); L.opt(o, "mhz", q.mhz); if (auto p = o.find("pistes"); p != o.end() && p->is_array()) for (auto& t : *p) if (t.is_string()) q.pistes.push_back(t.get<std::string>()); } }

  if (tVeh && *tVeh) {   // engins, et leurs armes de bord, rangées après celles des soldats
    J jv = analyser(tVeh, "vehicules.json", erreur); if (!erreur.empty()) return false; for (auto& a : jv["armes"]) d.armes.push_back(lireArme(L, a));
    for (auto& o : jv["vehicules"]) {
      VehiculeCfg c; L.ctx = "vehicules"; L.str(o, "id", c.id); L.str(o, "nom", c.nom); L.ctx += "." + c.id; L.str(o, "categorie", c.categorie); L.str(o, "branche", c.branche); L.str(o, "carburant", c.carburant); L.str(o, "source", c.source); c.genre = enumParNom(o, "genre", {"roues", "chenilles", "deux_roues", "bateau", "avion", "helico", "remorque", "affut"}, Genre::Roues);
      double dim[3] = {c.L, c.l, c.h}; L.vec(o, "dim", dim); c.L = dim[0]; c.l = dim[1]; c.h = dim[2]; L.num(o, "masse", c.masse); L.boolean(o, "autoradio", c.autoradio); if (o.contains("cadrans")) for (int k = 0; k < 4; ++k) { double q[3] = {c.cadrans[size_t(k)][0], c.cadrans[size_t(k)][1], c.cadrans[size_t(k)][2]}; static const char* const NOMS[] = {"vitesse", "tours", "essence", "eau"}; if (o["cadrans"].contains(NOMS[k])) L.vec(o["cadrans"], NOMS[k], q); if (q[2] > 0) c.cadrans[size_t(k)] = {q[0], q[1], q[2]}; } L.num(o, "avant", c.avant); L.num(o, "voie", c.voie); L.opt(o, "voie_av", c.voieAv); L.num(o, "rayon", c.rayon); L.num(o, "kw", c.kw); L.num(o, "tr_max", c.trMax); L.num(o, "vmax", c.vmax); c.vmax /= 3.6; L.num(o, "reservoir", c.reservoir); L.num(o, "coffre_kg", c.coffre); L.opt(o, "radar", c.radar); L.opt(o, "rarete", c.rarete); L.opt(o, "valeur_1987", c.valeur1987); if (auto q = o.find("suspension"); q != o.end() && q->is_array() && q->size() == 2) for (size_t t = 0; t < 2; ++t) if ((*q)[t].is_string()) { static const char* const N[] = {"lames", "helicoidal", "mcpherson", "triangles", "semi_tires", "oscillants", "bras_tires"}; const std::string w = (*q)[t].get<std::string>(); for (size_t n = 0; n < 7; ++n) if (w == N[n]) c.trains[t].type = Suspension(n); } if (o.contains("rarete") && o["rarete"].is_string()) { const std::string q = o["rarete"].get<std::string>(); c.cote = q == "VeryCommon" ? 0.9f : q == "Uncommon" ? 1.15f : q == "Rare" ? 1.35f : q == "VeryRare" ? 1.7f : 1.f; } L.num(o, "passagers", c.places); int eq = 0; L.opt(o, "equipage", eq); c.places += eq;
      std::string mo; L.str(o, "motrices", mo); if (!mo.empty()) c.motrices = mo[0]; double bl[3] = {0, 0, 0}; L.vec(o, "blindage", bl); for (int k = 0; k < 3; ++k) c.blindage[size_t(k)] = float(bl[k]);
      for (auto& e : o["essieux"]) if (e.is_number()) c.essieux.push_back(e.get<double>()); for (auto& e : o["sieges"]) if (e.is_array() && e.size() == 3) c.sieges.push_back({e[0].get<double>(), e[1].get<double>(), e[2].get<double>()});
      for (auto& e : o["armes"]) if (e.is_string()) { const int a = d.arme(e.get<std::string>()); if (d.armes[size_t(a)].id == e.get<std::string>()) c.armes.push_back(a); else d.avertissements.push_back(L.ctx + " : arme inconnue " + e.get<std::string>()); }
      if (o.contains("ouvrants")) { static const char* const NOMS[] = {"", "", "capot", "coffre", "porte_avg", "porte_avd", "porte_arg", "porte_ard"}; for (int k = 2; k < 8; ++k) if (o["ouvrants"].contains(NOMS[k])) { const auto& q = o["ouvrants"][NOMS[k]]; if (!q.is_array() || q.size() != 6 || !q[0].is_string() || q[1].size() != 3 || q[2].size() != 3 || q[4].size() != 3) { d.avertissements.push_back(L.ctx + " : ouvrant illisible " + NOMS[k]); continue; } const auto vec = [&](size_t j) { return V3{q[j][0].get<double>(), q[j][1].get<double>(), q[j][2].get<double>()}; }; Ouvrant& t = c.ouvrants[size_t(k)]; t.genre = q[0].get<std::string>() == "g" ? 'g' : 'r'; t.p = vec(1); t.axe = vec(2); t.course = q[3].get<float>(); t.poignee = vec(4); t.tourelle = q[5].get<int>() != 0; } }
      if (o.contains("commandes") && o["commandes"].is_object()) {
        static const char* const NOMS[NB_BOUTONS] = {"cle", "feux", "route", "cligno", "essuie", "lave", "starter", "allume", "detresse", "lunette", "brouillard", "ventilateur", "vitesse", "frein", "glace_avg", "glace_avd", "glace_arg", "glace_ard", "tire_avg", "tire_avd", "tire_arg", "tire_ard", "poig_avg", "poig_avd", "poig_arg", "poig_ard"}; static const char* const PORTES[] = {"porte_avg", "porte_avd", "porte_arg", "porte_ard"};
        for (int k = 0; k < NB_BOUTONS; ++k) if (o["commandes"].contains(NOMS[k])) { const auto& q = o["commandes"][NOMS[k]]; if (!q.is_array() || q.size() != 6 || !q[0].is_string() || q[1].size() != 3 || q[2].size() != 3 || !q[3].is_number() || q[4].size() != 3 || !q[5].is_string()) { d.avertissements.push_back(L.ctx + " : commande illisible " + NOMS[k]); continue; }
          const auto vec = [&](size_t j) { return V3{q[j][0].get<double>(), q[j][1].get<double>(), q[j][2].get<double>()}; }; Commande& t = c.commandes[size_t(k)]; t.genre = q[0].get<std::string>() == "g" ? 'g' : 'r'; t.p = vec(1); t.axe = vec(2); t.course = q[3].get<float>(); t.centre = vec(4); for (int p = 0; p < 4; ++p) if (q[5].get<std::string>() == PORTES[p]) t.porteuse = PorteAvG + p; } }
      { static const char* const MIL[] = {"TroopTruck", "MilitaryUtility", "MLRS", "APC", "IFV", "MRAP", "ArmoredCar", "Tank", "SPAAG", "Howitzer", "AntiAir", "Mortar", "Buggy", "Technical", "Corvette", "MissileBoat", "FastBoat", "LandingCraft"}; bool civil = c.genre != Genre::Avion && c.genre != Genre::Helico && c.id != "trailer_m105_tarp" && c.id != "ural_sidecar"; for (const char* m : MIL) if (c.categorie == m) civil = c.id == "buggy_vw_sand" || c.id == "quad_honda_trx350";
        if (jv.contains("apparences")) { const auto& a = jv["apparences"][civil ? "civil" : "militaire"]; if (a.is_object()) { L.opt(a, "rugosite", c.peinture.rugosite); L.opt(a, "rugosite_vernis", c.peinture.rugositeVernis); L.opt(a, "reflectance", c.peinture.reflectance); L.opt(a, "reflectance_vernis", c.peinture.reflectanceVernis); L.opt(a, "vernis", c.peinture.vernis); L.opt(a, "metal", c.peinture.metal); L.opt(a, "paillettes", c.peinture.paillettes); L.opt(a, "verre_rugosite", c.verre.rugosite); L.opt(a, "verre_reflectance", c.verre.reflectance); L.opt(a, "verre_poussiere", c.verre.poussiere); } } }
      if (o.contains("coffres") && o["coffres"].is_array()) for (const auto& q : o["coffres"]) {   // outils/blender/coffres.py
        Soute t; std::string a; L.str(q, "archetype", a); for (size_t k = 1; k < wr::inv::TRUNK_NAMES.size(); ++k) if (a == wr::inv::TRUNK_NAMES[k]) t.type = wr::inv::TrunkArchetype(k); L.boolean(q, "is_fixed", t.fixe); L.boolean(q, "exposed_to_gunfire", t.expose); L.num(q, "open_angle_deg", t.angle); float lg = 9; L.opt(q, "longueur_max", lg); t.petit = wr::inv::trunk_small(t.type) || lg < 0.85f; double p[3]; if (L.vec(q, "interact_trunk", p)) t.acces = {p[0], p[1], p[2]}; if (L.vec(q, "fx_cargo_fire", p)) t.feu = {p[0], p[1], p[2]};
        if (q.contains("anchors") && q["anchors"].is_object()) for (const auto& [n, w] : q["anchors"].items()) if (w.is_array() && w.size() == 4 && t.ancres.size() < 4) t.ancres.push_back({{w[0].get<double>(), w[1].get<double>(), w[2].get<double>()}, w[3].get<float>()});
        if (t.type == wr::inv::TrunkArchetype::None || t.ancres.empty() || t.fixe != wr::inv::trunk_fixed(t.type)) { d.avertissements.push_back(L.ctx + " : coffre illisible " + a); continue; } if (c.soutes.size() < 2) c.soutes.push_back(t); }
      if (o.contains("volant") && o["volant"].is_array() && o["volant"].size() == 9) for (size_t k = 0; k < 9; ++k) c.prise[k] = o["volant"][k].get<float>();
      if (o.contains("guidon") && o["guidon"].is_array() && o["guidon"].size() == 9) for (size_t k = 0; k < 9; ++k) c.guidon[k] = o["guidon"][k].get<float>();
      deduire(c); d.vehicules.push_back(c);
    }
    L.opt(js, "trafic", s.trafic); L.opt(js, "stationnes", s.stationnes);
    for (auto& e : js["vehicules"]) { VehiculeScenario x; double p[2]; if (!L.vec(e, "pos", p)) continue; L.str(e, "id", x.id); x.x = p[0]; x.z = p[1]; L.opt(e, "lacet", x.lacet); x.faction = fac(e); L.str(e, "pilote", x.pilote); L.str(e, "attele", x.attele); if (L.vec(e, "vers", p)) { x.versX = p[0]; x.versZ = p[1]; x.vers = true; } if (e.contains("couleur")) x.couleur = couleur(e); s.vehicules.push_back(x); }
  }

  if (tCon && *tCon) {   // caisses, coffres et râteliers
    J jc = analyser(tCon, "conteneurs_1987.json", erreur); if (!erreur.empty()) return false; CatalogueConteneurs& K = d.conteneurs; L.ctx = "conteneurs"; L.opt(jc, "depuis", K.depuis); const auto vec = [&](const J& o, const char* k, V3& v) { double p[3] = {v.x, v.y, v.z}; const bool ok = L.vec(o, k, p); v = {p[0], p[1], p[2]}; return ok; };
    for (auto& o : jc["conteneurs"]) { ConteneurCfg c; L.str(o, "id", c.id); L.ctx = "conteneurs." + c.id; L.str(o, "nom", c.nom); c.archetype = enumParNom(o, "archetype", {"TopLidChest", "HingedDoorSingle", "OpenShelfOrRack", "SafeVault"}, Archetype::TopLidChest); double dim[3] = {c.L, c.h, c.l}; L.vec(o, "dim", dim); c.L = dim[0]; c.h = dim[1]; c.l = dim[2]; L.num(o, "masse", c.masse); vec(o, "plateau", c.plateau);
      if (auto q = o.find("charniere"); q != o.end() && q->is_object()) { vec(*q, "p", c.charniere); vec(*q, "axe", c.axe); L.opt(*q, "course", c.course); }
      if (auto q = o.find("ancres"); q != o.end() && q->is_array()) for (auto& e : *q) { if (c.ancres.size() >= size_t(NB_CASES)) break; AncreCfg a; double ap[3] = {0, 0, 0}; if (!vec(e, "p", a.p) || !vec(e, "avant", a.avant) || !vec(e, "haut", a.haut)) { d.avertissements.push_back(L.ctx + " : ancre incomplète"); continue; } L.vec(e, "appui", ap); for (size_t k = 0; k < 3; ++k) a.appui[k] = int(ap[k]); L.str(e, "genre", a.genre); L.boolean(e, "plateau", a.plateau); L.boolean(e, "chargeur", a.chargeur); c.ancres.push_back(a); }
      if (c.id.empty() || c.ancres.empty() || !(c.L > 0 && c.h > 0 && c.l > 0 && c.masse > 0)) { d.avertissements.push_back(L.ctx + " : conteneur ignoré"); continue; } K.cfgs.push_back(c); }
    for (auto& o : jc["objets"]) { ObjetCfg b; L.ctx = "conteneurs.objets"; L.str(o, "id", b.id); L.str(o, "nom", b.nom); L.str(o, "effet", b.effet); L.str(o, "pile", b.pile); L.opt(o, "n", b.n); L.opt(o, "kg", b.kg); if (!b.id.empty() && b.n > 0) K.objets.push_back(b); }
    const auto liste = [](const J& q) { std::vector<std::string> r; if (q.is_array()) for (auto& e : q) if (e.is_string()) r.push_back(e.get<std::string>()); return r; };
    for (auto& [id, q] : jc["garnitures"].items()) if (q.is_object()) for (auto& [camp, l] : q.items()) { auto& g = K.garnitures[id][camp] = liste(l); for (auto& e : g) if (!e.empty() && e[0] != '@' && K.objet(e) < 0 && d.armes[size_t(d.arme(e))].id != e) { d.avertissements.push_back("conteneurs." + id + " : contenu inconnu " + e); e.clear(); } }
    for (auto& [r, l] : jc["lieux"].items()) { K.lieux[r] = liste(l); for (auto& e : K.lieux[r]) if (K.cfg(e) < 0) d.avertissements.push_back("conteneurs.lieux." + r + " : inconnu " + e); } for (auto& [c, l] : jc["camps"].items()) K.camps[c] = liste(l);
  }

  Reglages& g = d.reglages; L.ctx = "reglages";
  L.num(jr, "marche", g.marche); L.num(jr, "course", g.course); L.num(jr, "sprint", g.sprint); L.num(jr, "accel", g.accel); L.num(jr, "gravite", g.gravite);
  L.num(jr, "perception", g.perception); L.num(jr, "perception_nuit", g.perceptionNuit); L.num(jr, "champ_vision", g.champVision); L.num(jr, "delai_perception", g.delaiPerception);
  L.num(jr, "suppression_seuil", g.suppressionSeuil); L.num(jr, "capture_rayon", g.captureRayon); L.num(jr, "capture_temps", g.captureTemps);
  L.num(jr, "ravitaillement_rayon", g.ravitaillementRayon); L.num(jr, "convoi_vitesse", g.convoiVitesse); L.num(jr, "convoi_charge", g.convoiCharge);
  L.num(jr, "inflation_inertie", g.inflationInertie); L.num(jr, "fmi_seuil", g.fmiSeuil); L.num(jr, "fmi_pret", g.fmiPret);
  L.str(jr, "physique", g.physique); L.str(jr, "ia", g.ia); if (auto c = jr.find("combat"); c != jr.end()) { J b; b["combat"] = *c; g.combat = b.dump(); }
  if (auto t = jr.find("strategie"); t != jr.end() && t->is_object()) { L.ctx = "reglages.strategie"; ReglagesStrategie& q = g.strategie;
    const struct { const char* nom; float* v; } CHAMPS[] = {{"ravitaillement", &q.ravitaillement}, {"degats", &q.degats}, {"presence", &q.presence}, {"hausse", &q.hausse}, {"baisse", &q.baisse}, {"insurrection", &q.insurrection}, {"production_pleine", &q.productionPleine},
      {"garnison_min", &q.garnisonMin}, {"garnison_pleine", &q.garnisonPleine}, {"choc_obus", &q.chocObus}, {"choc_logement", &q.chocLogement}, {"choc_infra", &q.chocInfra}, {"moral_capture", &q.moralCapture}, {"stock_plein", &q.stockPlein}, {"radar", &q.radar}, {"radio", &q.radio},
      {"signature_pieton", &q.signaturePieton}, {"signature_convoi", &q.signatureConvoi}, {"vue_convoi", &q.vueConvoi}, {"erreur_radar", &q.erreurRadar}, {"piste_duree", &q.pisteDuree}, {"alerte_alliee", &q.alerteAlliee}, {"tension_guerre", &q.tensionGuerre}, {"tension_baisse", &q.tensionBaisse},
      {"tension_missile", &q.tensionMissile}, {"tension_cbrn", &q.tensionCbrn}, {"retombee_heures", &q.retombeeHeures}, {"retombee_rayon", &q.retombeeRayon}, {"retombee_degats", &q.retombeeDegats}, {"violation_delai", &q.violationDelai}, {"patrouille_rayon", &q.patrouilleRayon}, {"caserne", &q.caserne}, {"pont_heures", &q.pontHeures}, {"pont_biens", &q.pontBiens}, {"pont_securite", &q.pontSecurite}, {"provisoire_minutes", &q.provisoireMinutes}, {"provisoire_biens", &q.provisoireBiens}, {"provisoire_max", &q.provisoireMax}, {"provisoire_nombre", &q.provisoireNombre}, {"etat_major_delai", &q.etatMajorDelai}, {"etat_major_heures", &q.etatMajorHeures}};
    for (auto& c : CHAMPS) L.num(*t, c.nom, *c.v);
    if (auto l = t->find("doctrines"); l != t->end() && l->is_array()) for (auto& o : *l) { DoctrineCfg x; L.str(o, "id", x.id); L.num(o, "production", x.production); L.num(o, "radar", x.radar); L.num(o, "resistance", x.resistance); L.num(o, "dispersion", x.dispersion); q.doctrines.push_back(x); }
    for (auto& f : d.factions) { bool ok = f.doctrineStrategique.empty(); for (auto& x : q.doctrines) ok |= x.id == f.doctrineStrategique; if (!ok) d.avertissements.push_back("factions." + f.id + ".doctrine_strategique inconnue : " + f.doctrineStrategique); }
    L.ctx = "reglages"; } else d.avertissements.push_back("reglages.strategie absent : valeurs de repli");
  L.num(jr, "bulle_tps", g.bulleTps); L.opt(jr, "grenade_geste", g.grenadeGeste); L.num(jr, "chunk", g.chunk); L.num(jr, "rayon_action", g.rayonAction);
  L.num(jr, "suspicion_montee", g.suspicionMontee); L.num(jr, "suspicion_descente", g.suspicionDescente); L.num(jr, "sanctions_duree", g.sanctionsDuree);
  return true;
}

}  // namespace g1

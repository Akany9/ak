// Seul fichier de wr_anim qui analyse du JSON. Compilé sans exceptions : chaque type est vérifié avant lecture.
#include <wr/wr_pose.hpp>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <unordered_set>

namespace wr::anim {
using json = nlohmann::json;
namespace {
constexpr const char* FORMAT = "wr_anim.clips/1";
constexpr const char* SOURCES[] = {"PES", "MGS2", "WD2"};
constexpr const char* COUCHES[] = {"locomotion", "tactique", "contextuelle"};
constexpr const char* ORIGINES[] = {"ABSENT", "EXTRAIT", "MESURE", "DECLARE"};
constexpr const char* PARTIES[] = {"jambes", "bassin", "torse", "bras_g", "bras_d", "tete"};
constexpr const char* BOUCLES[5] = {"idle", "run_1_1", "run_2_2", "run_3_3", "run_4_4"};
constexpr int LOCO_DEBUT = 2179, LOCO_FIN = 2542;   // première ligne de jockey … dernière ligne de la table

template <size_t N> int rang(const char* const (&noms)[N], const json& j) {
  if (j.is_string()) for (size_t i = 0; i < N; ++i) if (j.get_ref<const std::string&>() == noms[i]) return int(i);
  return -1;
}
bool entier(const json& o, const char* k, int& v) { const auto it = o.find(k); if (it == o.end()) return true; if (!it->is_number_integer()) return false; v = it->get<int>(); return true; }
bool reel(const json& o, const char* k, float& v) { const auto it = o.find(k); if (it == o.end()) return true; if (!it->is_number()) return false; v = it->get<float>(); return std::isfinite(v); }
bool booleen(const json& o, const char* k, bool& v) { const auto it = o.find(k); if (it == o.end()) return true; if (!it->is_boolean()) return false; v = it->get<bool>(); return true; }
bool texte(const json& o, const char* k, std::string& v) { const auto it = o.find(k); if (it == o.end()) return true; if (!it->is_string()) return false; v = it->get<std::string>(); return true; }
bool origine(const json& o, Origine& v) { const auto it = o.find("origine"); if (it == o.end()) return false; const int r = rang(ORIGINES, *it); if (r < 0) return false; v = Origine(r); return true; }
bool triplet(const json& j, int (&v)[3]) { if (!j.is_array() || j.size() != 3) return false; for (size_t i = 0; i < 3; ++i) { if (!j[i].is_number_integer()) return false; v[i] = j[i].get<int>(); } return true; }

bool lireClip(const json& j, Clip& c) {
  if (!j.is_object() || !j.contains("source") || !j.contains("couche") || !j.contains("masque") || !j["masque"].is_array()) return false;
  const int s = rang(SOURCES, j["source"]), k = rang(COUCHES, j["couche"]); if (s < 0 || k < 0) return false;
  c.source = Source(s); c.couche = Couche(k); c.masque = 0;
  for (const json& p : j["masque"]) { const int r = rang(PARTIES, p); if (r < 0) return false; c.masque = uint8_t(c.masque | (1 << r)); }
  if (!texte(j, "nom", c.nom) || !texte(j, "famille", c.famille) || !entier(j, "images", c.images) || !reel(j, "fps", c.fps) || !booleen(j, "boucle", c.boucle) || !booleen(j, "miroir", c.miroir)) return false;
  if (!entier(j, "periode", c.periode) || !entier(j, "allure_entree", c.allureEntree) || !entier(j, "allure_sortie", c.allureSortie)) return false;
  c.sortie = c.images - 1;
  if (const auto r = j.find("root_motion"); r != j.end()) if (!r->is_object() || !reel(*r, "dx", c.racine.dx) || !reel(*r, "dz", c.racine.dz) || !reel(*r, "lacet", c.racine.lacet) || !reel(*r, "vitesse", c.racine.vitesse)) return false;
  if (const auto f = j.find("cancel_window"); f != j.end()) if (!f->is_object() || !entier(*f, "ouverture", c.cancel.ouverture) || !entier(*f, "fermeture", c.cancel.fermeture) || !origine(*f, c.cancel.origine)) return false;
  if (const auto f = j.find("sortie"); f != j.end()) if (!f->is_object() || !entier(*f, "image", c.sortie) || !origine(*f, c.sortieOrigine)) return false;
  if (const auto f = j.find("foot_lock"); f != j.end()) {
    if (!f->is_object() || !origine(*f, c.appuisOrigine) || !f->contains("fenetres") || !(*f)["fenetres"].is_array()) return false;
    for (const json& w : (*f)["fenetres"]) { int v[3]; if (!triplet(w, v)) return false; c.appuis.push_back({v[0], v[1], v[2]}); }
  }
  return true;
}
}  // namespace

bool chargerPES(Banque& b, const std::string& txt, bool toutLeJeu, std::string& err) {
  const json J = json::parse(txt, nullptr, false);
  if (!J.is_object() || !J.contains("clips") || !J["clips"].is_array() || !J.contains("animetable") || !J["animetable"].is_object()) { err = "clips_jeu.json : sections « clips » et « animetable » attendues"; return false; }
  const json &C = J["clips"], &T = J["animetable"];
  if (!T.contains("noms") || !T.contains("lignes") || !T.contains("ancrages") || !T["noms"].is_array() || !T["lignes"].is_array() || !T["ancrages"].is_object()) { err = "animetable : « noms », « lignes » et « ancrages » attendus"; return false; }
  float fps = 30; if (!reel(J, "fps", fps)) { err = "fps illisible"; return false; }
  // cellule : ± (rang dans noms + 1). Le signe porte le miroir (bit 12 = 4096 du .bin d'origine), 0 = vide.
  const json &N = T["noms"], &L = T["lignes"]; std::unordered_set<std::string> gardes;
  const auto nomCellule = [&](const json& x) -> std::string {
    if (!x.is_number_integer()) return {};
    const int v = x.get<int>(); const size_t i = size_t(std::abs(v)); if (v == 0 || i > N.size() || !N[i - 1].is_string()) return {};
    return N[i - 1].get<std::string>() + (v < 0 ? "~m" : ""); };
  const size_t debut = toutLeJeu ? 0 : size_t(LOCO_DEBUT), fin = std::min(L.size(), size_t(LOCO_FIN) + 1);
  for (size_t l = debut; l < fin; ++l) { if (!L[l].is_array() || L[l].size() != 18) { err = "animetable : ligne " + std::to_string(l) + " sans 18 colonnes"; return false; }
    for (const json& x : L[l]) if (std::string n = nomCellule(x); !n.empty()) gardes.insert(std::move(n)); }
  for (const char* n : BOUCLES) gardes.insert(n);

  Banque r;
  for (const json& j : C) {
    Clip c; if (!j.is_object() || !texte(j, "name", c.nom)) { err = "clip sans nom"; return false; }
    if (!toutLeJeu && !gardes.count(c.nom)) continue;
    int blend = 0; if (!entier(j, "frames", c.images) || !entier(j, "blend", blend) || (j.contains("gameSpeed") && !j["gameSpeed"].is_null() && !reel(j, "gameSpeed", c.racine.vitesse)) || c.images < 1) { err = c.nom + " : champ illisible"; return false; }
    c.fps = fps; c.miroir = c.nom.size() > 2 && c.nom.compare(c.nom.size() - 2, 2, "~m") == 0;
    if (const auto g = j.find("gram"); g != j.end() && g->is_object()) { const auto lire = [&](const char* k, int& v) { if (g->contains(k) && (*g)[k].is_number_integer()) v = (*g)[k].get<int>(); };
      lire("vIn", c.allureEntree); lire("vOut", c.allureSortie); if (g->contains("famille") && (*g)["famille"].is_string()) c.famille = (*g)["famille"].get<std::string>(); }
    if (const auto R = j.find("root"); R != j.end() && R->is_array() && R->size() == size_t(c.images) * 3) { const size_t z = R->size() - 3; const auto n = [&](size_t i) { return (*R)[i].is_number() ? (*R)[i].get<float>() : 0.f; };
      c.racine.dx = n(z) - n(0); c.racine.dz = n(z + 1) - n(1); c.racine.lacet = n(z + 2) - n(2); }
    // cancel_data : liste d'images. gameplay_cpp coupe à partir de la première ; sans liste, à partir de blend_start (Motion::cancellable).
    int ouv = blend; const auto k = j.find("cancel");
    if (k != j.end() && k->is_array() && !k->empty() && (*k)[0].is_number_integer()) ouv = (*k)[0].get<int>();
    else { for (const char* n : BOUCLES) c.boucle |= c.nom == n; c.boucle |= c.allureEntree > 0 && c.allureEntree == c.allureSortie; }   // une boucle de déplacement n'a pas d'image d'annulation
    if (c.boucle && c.images > 1) c.periode = c.images - 1;
    c.cancel = {ouv, c.images - 1, Origine::Extrait}; c.sortie = blend; c.sortieOrigine = Origine::Extrait;
    const std::string base = c.miroir ? c.nom.substr(0, c.nom.size() - 2) : c.nom;
    if (const auto a = T["ancrages"].find(base); a != T["ancrages"].end() && a->is_array()) for (const json& w : *a) { int v[3]; if (!triplet(w, v)) { err = c.nom + " : ancrage illisible"; return false; }
      c.appuis.push_back({v[0], v[1], c.miroir ? 1 - v[2] : v[2]}); c.appuisOrigine = Origine::Extrait; }
    if (std::string e = valider(c); !e.empty()) { err = c.nom + " : " + e; return false; }
    if (r.ajouter(std::move(c)) < 0) { err = "clip en double"; return false; }
  }
  for (size_t l = debut; l < fin; ++l) { std::array<int, 18> a; for (size_t k = 0; k < 18; ++k) { const std::string n = nomCellule(L[l][k]); a[k] = n.empty() ? -1 : r.trouver(n); } r.table[int(l)] = a; }
  for (size_t v = 0; v < 5; ++v) if ((r.boucles[v] = r.trouver(BOUCLES[v])) < 0) { err = std::string("boucle absente : ") + BOUCLES[v]; return false; }
  b = std::move(r); return true;
}

bool chargerUnifie(Banque& b, const std::string& txt, std::string& err) {
  const json J = json::parse(txt, nullptr, false);
  if (!J.is_object() || J.value("format", json()) != FORMAT || !J.contains("clips") || !J["clips"].is_array()) { err = std::string("format attendu : ") + FORMAT; return false; }
  Banque r = b;
  for (const json& j : J["clips"]) { Clip c; const bool ok = lireClip(j, c); const std::string n = c.nom.empty() ? "clip " + std::to_string(r.clips.size() - b.clips.size()) : c.nom;
    if (!ok) { err = n + " : champ absent ou de mauvais type"; return false; }
    if (std::string e = valider(c); !e.empty()) { err = n + " : " + e; return false; }
    if (r.ajouter(std::move(c)) < 0) { err = n + " : nom en double"; return false; } }
  const auto clip = [&](const json& x, int& i) { if (x.is_null()) { i = -1; return true; } if (!x.is_string()) return false; i = r.trouver(x.get<std::string>()); return i >= 0; };
  if (const auto t = J.find("table"); t != J.end()) { if (!t->is_array()) { err = "table illisible"; return false; }
    for (const json& l : *t) { int no = -1; std::array<int, 18> a; bool ok = l.is_object() && entier(l, "ligne", no) && no >= 0 && l.contains("colonnes") && l["colonnes"].is_array() && l["colonnes"].size() == 18;
      for (size_t k = 0; ok && k < 18; ++k) ok = clip(l["colonnes"][k], a[k]);
      if (!ok) { err = "table : ligne " + std::to_string(no) + " illisible"; return false; } r.table[no] = a; } }
  if (const auto t = J.find("boucles"); t != J.end()) { bool ok = t->is_array() && t->size() == 5; for (size_t k = 0; ok && k < 5; ++k) ok = clip((*t)[k], r.boucles[k]); if (!ok) { err = "boucles illisibles"; return false; } }
  b = std::move(r); return true;
}

std::string ecrireUnifie(const Banque& b) {
  using oj = nlohmann::ordered_json; oj J; J["format"] = FORMAT; oj C = oj::array();
  for (const Clip& c : b.clips) { oj j; j["nom"] = c.nom; j["famille"] = c.famille; j["source"] = SOURCES[size_t(c.source)]; j["couche"] = COUCHES[size_t(c.couche)];
    oj m = oj::array(); for (int i = 0; i < 6; ++i) if (c.masque >> i & 1) m.push_back(PARTIES[i]); j["masque"] = m;
    j["images"] = c.images; j["fps"] = c.fps; j["boucle"] = c.boucle; if (c.periode > 0) j["periode"] = c.periode; j["miroir"] = c.miroir; j["allure_entree"] = c.allureEntree; j["allure_sortie"] = c.allureSortie;
    j["root_motion"] = {{"dx", c.racine.dx}, {"dz", c.racine.dz}, {"lacet", c.racine.lacet}, {"vitesse", c.racine.vitesse}};
    if (c.cancel.ouverture >= 0) j["cancel_window"] = {{"ouverture", c.cancel.ouverture}, {"fermeture", c.cancel.fermeture}, {"origine", ORIGINES[size_t(c.cancel.origine)]}};
    j["sortie"] = {{"image", c.sortie}, {"origine", ORIGINES[size_t(c.sortieOrigine)]}};
    oj a = oj::array(); for (const Appui& w : c.appuis) a.push_back({w.debut, w.fin, w.pied}); j["foot_lock"] = {{"origine", ORIGINES[size_t(c.appuisOrigine)]}, {"fenetres", a}};
    C.push_back(std::move(j)); }
  J["clips"] = std::move(C); const auto nom = [&](int i) { return i < 0 ? oj() : oj(b.clips[size_t(i)].nom); };
  std::vector<int> nos; for (const auto& [n, l] : b.table) nos.push_back(n); std::sort(nos.begin(), nos.end());
  oj T = oj::array(); for (int n : nos) { oj l = oj::array(); for (int i : b.table.at(n)) l.push_back(nom(i)); oj o; o["ligne"] = n; o["colonnes"] = std::move(l); T.push_back(std::move(o)); } J["table"] = std::move(T);
  oj B = oj::array(); for (int i : b.boucles) B.push_back(nom(i)); J["boucles"] = std::move(B);
  return J.dump(1);
}

static bool lireFondus(const json& L, std::vector<RegleFondu>& r, std::string& err) {
  if (!L.is_array()) { err = "fondus : liste attendue"; return false; }
  std::vector<RegleFondu> v;
  for (const json& j : L) { RegleFondu f; std::string courbe = "lineaire"; const std::string n = "fondus : règle " + std::to_string(v.size()) + " : ";
    if (!j.is_object() || !texte(j, "de", f.de) || !texte(j, "vers", f.vers) || !texte(j, "courbe", courbe) || !booleen(j, "pied", f.pied) || !reel(j, "duree", f.duree)) { err = n + "champ de mauvais type"; return false; }
    for (const auto& [k, x] : j.items()) if (k[0] != '_' && k != "de" && k != "vers" && k != "courbe" && k != "pied" && k != "duree") { err = n + "champ inconnu " + k; return false; }
    const auto ok = [](const std::string& s) { return s == "*" || s == "rien" || s == "locomotion" || s == "tactique" || s == "contextuelle" || (s.starts_with("famille:") && s.size() > 8); };
    if (!ok(f.de) || !ok(f.vers)) { err = n + "sélecteur inconnu"; return false; }
    if ((courbe != "lisse" && courbe != "lineaire") || (j.contains("duree") && (f.duree < 0 || f.duree > 2))) { err = n + "courbe ou durée invalide"; return false; }
    f.lisse = courbe == "lisse"; v.push_back(std::move(f)); }
  r = std::move(v); return true;
}

bool chargerReglagesBuste(ReglagesBuste& r, const std::string& txt, std::string& err) {
  const json J = json::parse(txt, nullptr, false); if (!J.is_object() || !J.contains("buste") || !J["buste"].is_object()) { err = "section « buste » absente"; return false; }
  const json& A = J["buste"]; ReglagesBuste v = r;
  const std::pair<const char*, float*> champs[] = {{"part", &v.part}, {"max", &v.max}, {"temps", &v.temps}, {"souffle_angle", &v.souffleAngle}, {"souffle_epaules", &v.souffleEpaules}, {"souffle_periode", &v.soufflePeriode}};
  for (const auto& [k, x] : A.items()) { if (k[0] == '_') continue; bool connu = false; for (const auto& c : champs) connu |= k == c.first; if (!connu) { err = "champ inconnu : " + k; return false; } }
  for (const auto& [k, p] : champs) if (!reel(A, k, *p) || *p < 0) { err = std::string(k) + " : nombre positif attendu"; return false; }
  if (v.max > 45 || v.temps < 0.01f || v.soufflePeriode < 0.5f) { err = "buste : max ≤ 45, temps ≥ 0,01 et souffle_periode ≥ 0,5 attendus"; return false; }
  r = v; return true;
}

bool chargerReglagesPied(ReglagesPied& r, const std::string& txt, std::string& err) {
  const json J = json::parse(txt, nullptr, false); if (!J.is_object() || !J.contains("pied") || !J["pied"].is_object()) { err = "section « pied » absente"; return false; }
  const json& A = J["pied"]; ReglagesPied v = r; const std::pair<const char*, float*> champs[] = {{"fondu", &v.fondu}, {"virage_debut", &v.virageDebut}, {"virage_fin", &v.virageFin}, {"saut", &v.saut}, {"bassin_min", &v.bassinMin}, {"abaisse_max", &v.abaisseMax}};
  for (const auto& [k, x] : A.items()) { if (k[0] == '_') continue; bool connu = false; for (const auto& c : champs) connu |= k == c.first; if (!connu) { err = "champ inconnu : " + k; return false; } }
  for (const auto& [k, p] : champs) if (!reel(A, k, *p) || *p < 0) { err = std::string(k) + " : nombre positif attendu"; return false; }
  r = v; return true;
}

bool lireArmature(Armature& a, std::span<const uint8_t> b, std::string& err) {
  static constexpr const char* NOMS[NB_OS] = {"sk_root_hip", "dsk_hip", "sk_thigh_l", "sk_leg_l", "sk_foot_l", "sk_thigh_r", "sk_leg_r", "sk_foot_r", "sk_belly", "sk_chest",
    "sk_neck", "sk_head", "sk_shoulder_l", "sk_upperarm_l", "sk_forearm_l", "sk_hand_l", "sk_shoulder_r", "sk_upperarm_r", "sk_forearm_r", "sk_hand_r"};
  uint32_t n = 0; if (b.size() >= 20) std::memcpy(&n, b.data() + 12, 4);
  if (b.size() < 20 || std::memcmp(b.data(), "glTF", 4) != 0 || n > b.size() - 20) { err = "squelette : .glb attendu"; return false; }
  const json J = json::parse(b.data() + 20, b.data() + 20 + n, nullptr, false); if (!J.is_object() || !J.contains("nodes") || !J["nodes"].is_array()) { err = "squelette : « nodes » attendu"; return false; }
  const json& N = J["nodes"]; std::vector<int> par(N.size(), -1), rangs(N.size(), -1); Armature r; std::array<int, NB_OS> noeud; noeud.fill(-1);
  const auto lire = [](const json& o, const char* k, auto& v) { const auto i = o.find(k); if (i == o.end()) return true; if (!i->is_array() || i->size() != v.size()) return false; for (size_t c = 0; c < v.size(); ++c) { if (!(*i)[c].is_number()) return false; v[c] = (*i)[c].template get<float>(); } return true; };
  for (size_t i = 0; i < N.size(); ++i) { if (!N[i].is_object()) { err = "squelette : nœud illisible"; return false; }
    if (const auto c = N[i].find("children"); c != N[i].end() && c->is_array()) for (const json& e : *c) if (e.is_number_unsigned() && e.get<size_t>() < N.size()) par[e.get<size_t>()] = int(i);
    if (const int k = rang(NOMS, N[i].value("name", json())); k >= 0) { noeud[size_t(k)] = int(i); rangs[i] = k; std::array<float, 3> t{}; std::array<float, 4> q{0, 0, 0, 1}; if (!lire(N[i], "translation", t) || !lire(N[i], "rotation", q)) { err = "squelette : os illisible"; return false; }
      r.t[size_t(k)] = {t[0], t[1], t[2]}; r.repos[size_t(k)] = normer({q[0], q[1], q[2], q[3]}); } }
  for (size_t k = 0; k < NB_OS; ++k) { if (noeud[k] < 0) { err = std::string("squelette : os absent : ") + NOMS[k]; return false; }
    const int p = par[size_t(noeud[k])]; r.parent[k] = p < 0 ? -1 : rangs[size_t(p)]; if (k ? r.parent[k] < 0 || r.parent[k] >= int(k) : r.parent[k] >= 0) { err = std::string("squelette : parent inattendu : ") + NOMS[k]; return false; } }
  a = r; return true;
}

bool chargerFranchissements(std::vector<Franchissement>& f, const Banque& b, const std::string& txt, std::string& err) {
  const json J = json::parse(txt, nullptr, false);
  if (!J.is_object() || J.value("format", json()) != "wr_wd2.catalogue/1" || !J.contains("franchissements") || !J["franchissements"].is_array()) { err = "format attendu : wr_wd2.catalogue/1"; return false; }
  std::vector<Franchissement> v;
  for (const json& j : J["franchissements"]) { Franchissement x;
    if (!j.is_object() || !texte(j, "nom", x.nom) || x.nom.empty() || !texte(j, "variante", x.variante) || !entier(j, "allure_entree", x.allureEntree) || !entier(j, "allure_sortie", x.allureSortie) || !entier(j, "obstacle_cm", x.obstacleCm) || !entier(j, "descente_cm", x.descenteCm)
        || x.allureEntree < 0 || x.allureEntree > 4 || x.allureSortie < 0 || x.allureSortie > 4 || x.obstacleCm < 0 || x.descenteCm < 0) { err = "franchissement " + std::to_string(v.size()) + " illisible"; return false; }
    std::string clip = x.nom; if (j.contains("clip") && (!texte(j, "clip", clip) || clip.empty())) { err = x.nom + " : « clip » illisible"; return false; }
    x.clip = b.trouver(clip); v.push_back(std::move(x)); }
  f = std::move(v); return true;
}

bool chargerDeclares(Declares& d, const std::string& txt, std::string& err) {
  const json J = json::parse(txt, nullptr, false); if (!J.is_object() || !J.contains("anim") || !J["anim"].is_object()) { err = "section « anim » absente"; return false; }
  const json& A = J["anim"]; Declares r = d;
  const std::pair<const char*, float*> champs[] = {{"fondu_entree", &r.fonduEntree}, {"fondu_sortie", &r.fonduSortie}, {"fondu_sortie_min", &r.fonduSortieMin}, {"fondu_sortie_max", &r.fonduSortieMax}, {"fondu_boucle", &r.fonduBoucle},
    {"fondu_transition", &r.fonduTransition}, {"cadence_min", &r.cadenceMin}, {"cadence_max", &r.cadenceMax}, {"virage_angle_min", &r.virageAngleMin}, {"pivot_angle_min", &r.pivotAngleMin}, {"appui_hauteur", &r.appuiHauteur}, {"appui_vitesse", &r.appuiVitesse}};
  for (const auto& [k, v] : A.items()) { if (k[0] == '_') continue; bool connu = k == "appui_images_min" || k == "fondus"; for (const auto& c : champs) connu |= k == c.first; if (!connu) { err = "champ inconnu : " + k; return false; } }
  for (const auto& [k, p] : champs) if (!reel(A, k, *p) || *p < 0) { err = std::string(k) + " : nombre positif attendu"; return false; }
  if (!entier(A, "appui_images_min", r.appuiImagesMin) || r.appuiImagesMin < 1) { err = "appui_images_min : entier ≥ 1 attendu"; return false; }
  if (const auto f = A.find("fondus"); f != A.end() && !lireFondus(*f, r.fondus, err)) return false;
  if (r.cadenceMin <= 0 || r.cadenceMin > 1 || r.cadenceMax < 1) { err = "cadence_min ≤ 1 ≤ cadence_max attendu"; return false; }
  if (r.fonduSortieMin > r.fonduSortieMax) { err = "fondu_sortie_min > fondu_sortie_max"; return false; }
  d = r; return true;
}
}  // namespace wr::anim

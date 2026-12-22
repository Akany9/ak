// Données fabriquées : aucun fichier de jeu n'est nécessaire.
#include <wr/wr_ai.hpp>
#include <wr/wr_anim.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <limits>
#include <sstream>

using namespace wr;
static int total = 0, echecs = 0;
#define VERIFIER(c, m) do { ++total; const bool ok_ = (c); echecs += !ok_; std::printf("%s %s\n", ok_ ? "ok   " : "ÉCHEC", m); } while (0)
constexpr float DT = 1 / 60.f;

static const char* PES = R"({"animetable":{"noms":["depart_000","depart_090","virage_090","arret","pivot_090"],"lignes":[],"ancrages":{"run_3_3":[[2,8,0],[12,18,1]],"depart_090":[[0,5,0]]}},"fps":30,"clips":[
{"name":"idle","frames":40,"blend":39,"cancel":[],"gameSpeed":null,"gram":{"famille":"idle"}},
{"name":"run_1_1","frames":21,"blend":20,"cancel":[],"gameSpeed":1.1,"gram":{"famille":"run","vIn":1,"vOut":1}},
{"name":"run_2_2","frames":23,"blend":22,"cancel":[],"gameSpeed":2.9,"gram":{"famille":"run","vIn":2,"vOut":2}},
{"name":"run_3_3","frames":22,"blend":21,"cancel":[],"gameSpeed":3.8,"gram":{"famille":"run","vIn":3,"vOut":3}},
{"name":"run_4_4","frames":15,"blend":14,"cancel":[],"gameSpeed":6.9,"gram":{"famille":"run","vIn":4,"vOut":4}},
{"name":"depart_000","frames":40,"blend":28,"cancel":[7,18],"gram":{"famille":"idle","vIn":0,"vOut":3}},
{"name":"depart_090","frames":40,"blend":28,"cancel":[8],"gram":{"famille":"idle","vIn":0,"vOut":3}},
{"name":"depart_090~m","frames":40,"blend":28,"cancel":[8],"gram":{"famille":"idle","vIn":0,"vOut":3}},
{"name":"virage_090","frames":39,"blend":23,"cancel":[7,15],"gram":{"famille":"run","vIn":3,"vOut":3}},
{"name":"pivot_090","frames":28,"blend":14,"cancel":[5],"gram":{"famille":"idle"}},
{"name":"arret","frames":30,"blend":20,"cancel":[],"gram":{"famille":"run","vIn":3,"vOut":0}}]})";
static const char* ACTIONS = R"({"format":"wr_anim.clips/1","clips":[
{"nom":"mgs2_visee","source":"MGS2","couche":"tactique","masque":["torse","bras_g","bras_d","tete"],"images":30,"boucle":true},
{"nom":"mgs2_recharge","source":"MGS2","couche":"tactique","masque":["torse","bras_g","bras_d"],"images":60,"cancel_window":{"ouverture":40,"fermeture":59,"origine":"DECLARE"},"sortie":{"image":50,"origine":"DECLARE"}},
{"nom":"mgs2_couverture","source":"MGS2","couche":"tactique","masque":["jambes","bassin","torse","bras_g","bras_d","tete"],"images":30,"boucle":true},
{"nom":"wd2_vault","source":"WD2","couche":"contextuelle","masque":["jambes","bassin","torse","bras_g","bras_d","tete"],"images":45,"allure_sortie":3,"cancel_window":{"ouverture":30,"fermeture":44,"origine":"DECLARE"},"sortie":{"image":36,"origine":"DECLARE"}},
{"nom":"wd2_sans_fenetre","source":"WD2","couche":"contextuelle","masque":["jambes","bassin","torse","bras_g","bras_d","tete"],"images":20}]})";

static std::string pes() {   // table aux numéros de lignes réels
  std::string l; const auto ligne = [](std::initializer_list<std::pair<int, int>> v) { int c[18] = {}; for (auto& [k, x] : v) c[k] = x; std::string s = "["; for (int i = 0; i < 18; ++i) s += (i ? "," : "") + std::to_string(c[i]); return s + "]"; };
  for (int i = 0; i <= 2542; ++i) { if (i) l += ","; l += i == 2235 ? ligne({{8, 1}, {9, 1}, {13, 2}, {4, -2}}) : i == 2212 ? ligne({{13, 5}}) : i == 2325 ? ligne({{13, 3}}) : i == 2267 ? ligne({{8, 4}, {9, 4}}) : ligne({}); }
  std::string s = PES; s.replace(s.find("\"lignes\":[]"), 11, "\"lignes\":[" + l + "]"); return s;
}

static void testAnim(const std::string& declares) {
  using namespace wr::anim; std::string e; Banque B; Declares D;
  VERIFIER(chargerPES(B, pes(), false, e) && B.clips.size() == 11, "PES : clips et table lus");
  VERIFIER(chargerUnifie(B, ACTIONS, e), "MGS2 / WD2 : clips au schéma unifié ajoutés"); if (!e.empty()) std::printf("      %s\n", e.c_str());
  const auto id = [&](const char* n) { return B.trouver(n); }; const auto nom = [&](const Voie& v) { return v.cur.clip < 0 ? std::string() : B.clips[size_t(v.cur.clip)].nom; };
  VERIFIER(B.cellule(2235, 80) == id("depart_090") && B.cellule(2235, -80) == id("depart_090~m") && B.cellule(2235, 5) == id("depart_000"), "Animetable : colonne la plus proche, angles négatifs (droite, −x) en miroir");
  VERIFIER(B.cellule(2325, 5) < 0 && B.cellule(2325, 90) == id("virage_090") && B.cellule(9999, 0) < 0, "Animetable : colonne 0° vide et ligne absente → aucun clip");
  VERIFIER(B.clips[size_t(id("depart_090~m"))].ancre(1, 3) && !B.clips[size_t(id("depart_090~m"))].ancre(0, 3), "PivotInfo : le miroir échange les pieds");
  VERIFIER(B.clips[size_t(id("virage_090"))].cancel.ouverture == 7 && B.clips[size_t(id("arret"))].cancel.ouverture == 20, "cancel : première image, sinon blend_start");
  { Banque R; const std::string s = ecrireUnifie(B); VERIFIER(chargerUnifie(R, s, e) && ecrireUnifie(R) == s, "écriture puis relecture identiques"); }
  { const size_t n = B.clips.size(); std::string s = ACTIONS; s.replace(s.find("\"fermeture\":44"), 14, "\"fermeture\":45"); size_t p; while ((p = s.find("mgs2_")) != std::string::npos) s.replace(p, 5, "x_"); while ((p = s.find("wd2_")) != std::string::npos) s.replace(p, 4, "y_");
    VERIFIER(!chargerUnifie(B, s, e) && e.find("fenêtre") != std::string::npos && B.clips.size() == n, "fenêtre hors du clip refusée, banque intacte"); }
  for (const char* s : {"", "[]", "{}", R"({"format":"wr_anim.clips/1","clips":[3]})", R"({"format":"wr_anim.clips/1","clips":[{"nom":4,"source":"PES","couche":"tactique","masque":[]}]})"}) { Banque R; VERIFIER(!chargerUnifie(R, s, e) && !chargerPES(R, s, false, e), "JSON invalide refusé sans arrêt du programme"); }

  const Commande course{3.8f, 0}, stop{0, 0};
  { Graphe g(B, D); g.tick(DT, {3.8f, 85}); VERIFIER(nom(g.corps()) == "depart_090", "arrêt → course à 85° : départ orienté");
    for (int i = 0; i < 90; ++i) g.tick(DT, course); VERIFIER(nom(g.corps()) == "run_3_3", "fin du départ : boucle de course");
    bool g0 = false, d0 = false, deux = false; for (int i = 0; i < 60; ++i) { g.tick(DT, course); g0 |= g.piedAncre(0); d0 |= g.piedAncre(1); deux |= g.piedAncre(0) && g.piedAncre(1); } VERIFIER(g0 && d0 && !deux, "appuis alternés pendant la course");
    // haut MGS2 + bas PES
    const float image = g.corps().cur.image; VERIFIER(g.demander(id("mgs2_visee")) == Reponse::Accepte && nom(g.corps()) == "run_3_3" && g.corps().cur.image == image, "visée : les jambes gardent leur boucle et leur image");
    for (int i = 0; i < 30; ++i) g.tick(DT, course); VERIFIER(g.poidsHaut() == 1.f, "visée tenue à plein poids"); g.relacherHaut(); for (int i = 0; i < 30; ++i) g.tick(DT, course); VERIFIER(g.poidsHaut() == 0.f, "visée relâchée : calque éteint");
    // vault
    g.demander(id("mgs2_visee")); g.tick(DT, course); VERIFIER(g.demander(id("wd2_vault")) == Reponse::Accepte && nom(g.corps()) == "wd2_vault" && g.haut().cur.clip < 0, "vault : coupe la course à n'importe quelle image et éteint la visée");
    g.tick(DT, course); VERIFIER(g.demander(id("wd2_sans_fenetre")) == Reponse::FenetreFermee && g.demander(id("mgs2_visee")) == Reponse::FenetreFermee, "vault hors fenêtre : rien ne le coupe");
    int n = 0; while (g.enAction() && n < 200) { g.tick(DT, course); ++n; }
    VERIFIER(nom(g.corps()) == "run_3_3" && std::fabs(float(n + 1) * DT * 30 - 36) < 1.01f, "vault : rend la main à son image de sortie (36)");
    VERIFIER(g.corps().duree >= 0.12f && g.corps().duree <= 0.18f, "fondu de sortie entre 0,12 et 0,18 s"); }
  { Graphe g(B, D); for (int i = 0; i < 90; ++i) g.tick(DT, course); g.demander(id("wd2_vault")); int n = 0; while (g.enAction() && n++ < 200) g.tick(DT, {3.8f, 90}); VERIFIER(nom(g.corps()) == "virage_090", "sortie du vault à 90° : cellule de virage"); }
  { Graphe g(B, D); for (int i = 0; i < 90; ++i) g.tick(DT, course); g.demander(id("wd2_vault")); for (int i = 0; i < 62; ++i) g.tick(DT, course); VERIFIER(g.demander(id("wd2_sans_fenetre")) == Reponse::Accepte, "fenêtre ouverte : l'action suivante passe");
    bool jamais = true; for (int i = 0; i < 30; ++i) { g.tick(DT, course); jamais &= g.demander(id("wd2_vault")) == Reponse::FenetreFermee; } VERIFIER(jamais && nom(g.corps()) == "wd2_sans_fenetre", "clip sans fenêtre : ininterruptible jusqu'à sa sortie"); }
  { const int v = id("wd2_vault"), c = id("mgs2_couverture"); const int ab[] = {c, v}, ba[] = {v, c}; Graphe g(B, D), h(B, D); const auto r = g.arbitrer(ab), s = h.arbitrer(ba);
    VERIFIER(r[1] == Reponse::Accepte && r[0] == Reponse::VoieOccupee && s[0] == Reponse::Accepte && s[1] == Reponse::VoieOccupee, "demandes simultanées : contextuelle avant tactique, quel que soit l'ordre"); }
  { Graphe g(B, D); g.demander(id("mgs2_couverture")); for (int i = 0; i < 300; ++i) g.tick(DT, course); VERIFIER(nom(g.corps()) == "mgs2_couverture", "couverture : tenue malgré la commande de course"); VERIFIER(g.demander(id("mgs2_recharge")) == Reponse::Accepte && nom(g.corps()) == "mgs2_couverture", "recharge du haut par-dessus la couverture");
    g.tick(DT, stop); VERIFIER(g.demander(id("wd2_vault")) == Reponse::FenetreFermee, "recharge hors fenêtre : protège aussi le corps"); g.relacherCorps(); g.tick(DT, stop); VERIFIER(!g.enAction(), "couverture relâchée"); }
  { Graphe g(B, D); g.tick(DT, {0, 40}); const bool reste = nom(g.corps()) == "idle"; g.tick(DT, {0, 90}); const bool pivote = nom(g.corps()) == "pivot_090"; for (int i = 0; i < 40; ++i) g.tick(DT, stop); VERIFIER(reste && pivote && nom(g.corps()) == "idle", "à l'arrêt : pivot sur place au-delà de 60°, puis retour à la pose"); }
  { Graphe g(B, D); VERIFIER(g.demander(-1) == Reponse::Invalide && g.demander(9999) == Reponse::Invalide && g.demander(id("run_3_3")) == Reponse::Invalide, "demande inconnue ou de locomotion refusée"); }
  { Banque vide; Graphe g(vide, D); g.tick(DT, course); VERIFIER(g.corps().cur.clip < 0 && !g.piedAncre(0), "banque vide : aucun accès hors borne"); }

  VERIFIER(chargerDeclares(D, declares, e), "wr_declares.json : section anim lue");
  { Graphe g(B, D); std::string s = R"({"anim":{"fondu_entree":0.3}})"; chargerDeclares(D, s, e); g.demander(id("wd2_vault")); VERIFIER(g.corps().duree == 0.3f, "réglage à chaud : pris en compte sans recréer le graphe");
    VERIFIER(!chargerDeclares(D, R"({"anim":{"fondu_entree":0.2,"fondu_sorti":0.2}})", e) && D.fonduEntree == 0.3f, "champ inconnu : fichier refusé, valeurs conservées"); }

  std::vector<Point> G, R; for (int i = 0; i < 40; ++i) { const int k = i % 20; const bool pose = k < 10; const float t = float(i / 20) * 1.2f; G.push_back({0, pose ? 0.08f : 0.2f, pose ? t : t + float(k - 9) * 0.12f}); R.push_back({0.2f, 0.3f, float(i) * 0.06f}); }
  const auto a = detecterAppuis(G, R, 30, Declares{}); VERIFIER(a.size() == 2 && a[0].pied == 0 && a[0].debut == 0 && a[0].fin >= 8 && a[1].debut >= 19 && a[1].debut <= 21, "appuis détectés : deux poses du pied gauche, aucun appui en l'air");
}

static void testFondus(const std::string& declares) {
  using namespace wr::anim; std::string e; Banque B; Declares D; chargerPES(B, pes(), false, e); chargerUnifie(B, ACTIONS, e); const auto id = [&](const char* n) { return B.trouver(n); };
  { Clip c; c.nom = "vault_pied"; c.famille = "vault"; c.source = Source::WD2; c.couche = Couche::Contextuelle; c.images = 30; c.sortie = 24; c.allureSortie = 3; c.appuis = {{20, 29, 1}}; B.ajouter(c); }
  const Commande course{3.8f, 0}; const auto sortir = [&](Graphe& g) { for (int i = 0; i < 90; ++i) g.tick(DT, course); g.demander(id("vault_pied")); int n = 0; while (g.enAction() && n++ < 200) g.tick(DT, course); return g.corps().cur; };
  { Graphe g(B, D); const Lecture l = sortir(g); VERIFIER(l.clip == id("run_3_3") && l.image == 0, "sans règle : la boucle reprend à l'image 0"); }
  VERIFIER(chargerDeclares(D, declares, e) && D.fondus.size() == 4, "wr_declares.json : règles de fondu lues");
  { Graphe g(B, D); const Lecture l = sortir(g); VERIFIER(l.clip == id("run_3_3") && l.image == 12 && g.piedAncre(1), "sortie du vault sur le pied droit : la course reprend sur l'appui droit (image 12)"); VERIFIER(g.corps().lisse && g.corps().duree >= 0.12f && g.corps().duree <= 0.18f, "sortie d'action : fondu lissé, durée bornée");
    bool monte = true, borne = true, un = true; float avant = 0; VERIFIER(g.poidsBoucles() < 0.1f, "début de fondu : le buste procédural est presque éteint"); for (int i = 0; i < 12; ++i) { g.tick(DT, course); const float w = g.corps().poids(); monte &= w >= avant; borne &= w >= 0 && w <= 1; un &= std::fabs(g.poidsBoucles() - w) < 1e-6f; avant = w; }
    VERIFIER(monte && borne && avant == 1.f && un, "fondu lissé : croissant de 0 à 1, comme la part des boucles"); }
  { Voie v; v.duree = 1; v.lisse = true; v.ecoule = 0.1f; const float a = v.poids(); v.ecoule = 0.9f; VERIFIER(std::fabs(a - 0.028f) < 1e-4f && std::fabs(v.poids() - 0.972f) < 1e-4f, "courbe lisse : départ et arrivée progressifs"); }
  { const size_t n = D.fondus.size(); bool refus = true; for (const char* s : {R"({"anim":{"fondus":3}})", R"({"anim":{"fondus":[{"de":"course"}]}})", R"({"anim":{"fondus":[{"courbe":"molle"}]}})", R"({"anim":{"fondus":[{"duree":-1}]}})", R"({"anim":{"fondus":[{"dure":1}]}})"}) refus &= !chargerDeclares(D, s, e) && D.fondus.size() == n; VERIFIER(refus, "règle de fondu invalide : fichier refusé, règles conservées"); }
  VERIFIER(chargerDeclares(D, R"({"anim":{"fondus":[{"vers":"famille:vault","duree":0.05},{"duree":0.4}]}})", e), "règle par famille lue"); { Graphe g(B, D); g.demander(id("vault_pied")); const float a = g.corps().duree; Graphe h(B, D); h.demander(id("mgs2_visee")); VERIFIER(a == 0.05f && h.haut().duree == 0.4f, "première règle qui convient : 0,05 s pour la famille vault, 0,4 s sinon"); }
}

static void testBuste(const std::string& declares) {
  using namespace wr::anim; std::string e; ReglagesBuste R; VERIFIER(chargerReglagesBuste(R, declares, e), "wr_declares.json : section buste lue"); VERIFIER(!chargerReglagesBuste(R, R"({"buste":{"temps":0}})", e) && !chargerReglagesBuste(R, R"({"buste":{"par":1}})", e) && R.temps > 0, "buste : réglage invalide refusé");
  const auto jouer = [&](EntreeBuste x, float dt, float duree) { Buste b; for (int i = 0; i < int(std::lround(duree / dt)); ++i) b.tick(dt, x, R); return b; };
  EntreeBuste v; v.vitesse = 4; v.lacetVitesse = 1.2f; const float attendu = std::atan(4.8f / 9.81f) * R.part; const Buste g = jouer(v, DT, 2); VERIFIER(std::fabs(g.roulis() - attendu) < 1e-4f && g.tangage() == 0, "virage à gauche : penche à gauche, à la part voulue de l'angle d'équilibre");
  v.lacetVitesse = -1.2f; VERIFIER(std::fabs(jouer(v, DT, 2).roulis() + attendu) < 1e-4f, "virage à droite : symétrique"); VERIFIER(std::fabs(jouer(v, 1 / 30.f, 0.2f).roulis() - jouer(v, 1 / 240.f, 0.2f).roulis()) < 1e-5f, "même réponse à 30 et à 240 images par seconde");
  { Buste b; float avant = 0; bool monte = true; for (int i = 0; i < 240; ++i) { b.tick(DT, v, R); monte &= b.roulis() <= avant + 1e-6f && b.roulis() >= -attendu - 1e-5f; avant = b.roulis(); } VERIFIER(monte, "aucun dépassement"); }
  { EntreeBuste x = v; x.dosage = 0; VERIFIER(jouer(x, DT, 1).roulis() == 0, "clip de virage (dosage 0) : aucune inclinaison ajoutée"); x = {}; x.acceleration = 5; VERIFIER(jouer(x, DT, 1).tangage() > 0.02f, "accélération : buste vers l'avant"); x.visee = 1; VERIFIER(jouer(x, DT, 1).tangage() == 0, "arme tenue : pas de tangage, la visée ne pique pas"); }
  { EntreeBuste x; x.vitesse = 7; x.lacetVitesse = 50; VERIFIER(jouer(x, DT, 2).roulis() <= R.max * 3.1416f / 180 + 1e-5f, "virage extrême : angle borné"); x.vitesse = std::numeric_limits<float>::quiet_NaN(); x.souffle = 1; VERIFIER(std::isfinite(jouer(x, DT, 1).roulis()), "mesure NaN : angle fini"); }
  std::array<Point, 15> P; for (size_t i = 0; i < 15; ++i) P[i] = {float(i % 3) * 0.1f, 1 + float(i) * 0.05f, float(i % 4) * 0.05f}; auto Q = P; g.appliquer(Q);
  const auto dist = [](Point a, Point b) { return std::hypot(a.x - b.x, a.y - b.y, a.z - b.z); }; bool jambes = true, longueurs = true; for (size_t i : {0, 3, 4, 5, 6, 7, 8}) jambes &= dist(P[i], Q[i]) == 0; const int os[][2] = {{0, 1}, {1, 2}, {1, 9}, {9, 10}, {10, 11}, {1, 12}, {12, 13}, {13, 14}}; for (const auto& o : os) longueurs &= std::fabs(dist(P[size_t(o[0])], P[size_t(o[1])]) - dist(Q[size_t(o[0])], Q[size_t(o[1])])) < 1e-5f;
  VERIFIER(jambes && longueurs && Q[2].x > P[2].x, "pose : jambes et bassin intacts, longueurs gardées, tête du côté du virage");
}

static void testFranchir() {
  using namespace wr::anim; std::string e; Banque B; { Clip c; c.nom = "jog100"; c.couche = Couche::Contextuelle; c.images = 30; c.sortie = 29; B.ajouter(c); } std::vector<Franchissement> F;
  const std::string J = R"({"format":"wr_wd2.catalogue/1","franchissements":[
{"nom":"figure100","allure_entree":4,"allure_sortie":4,"obstacle_cm":100,"variante":"handstand"},{"nom":"sprint200","allure_entree":4,"allure_sortie":4,"obstacle_cm":200},{"nom":"sprint100","allure_entree":4,"allure_sortie":4,"obstacle_cm":100},{"nom":"sprint200arret","allure_entree":4,"allure_sortie":0,"obstacle_cm":200},
{"nom":"jog100","allure_entree":3,"allure_sortie":3,"obstacle_cm":100},{"nom":"idle100","obstacle_cm":100},{"nom":"sprint100bas","allure_entree":4,"allure_sortie":4,"obstacle_cm":100,"descente_cm":300}]})";
  VERIFIER(chargerFranchissements(F, B, J, e) && F.size() == 7 && F[4].clip == 0 && F[1].clip == -1, "catalogue WD2 : clip présent relié, clip manquant à −1"); VERIFIER(!chargerFranchissements(F, B, R"({"format":"wr_wd2.catalogue/1","franchissements":[{"nom":"x","allure_entree":9}]})", e) && F.size() == 7, "catalogue invalide refusé, précédent conservé");
  const auto c = [&](Obstacle o, bool j = false) { const int i = choisirFranchissement(F, o, j); return i < 0 ? std::string() : F[size_t(i)].nom; };
  VERIFIER(c({0.8f, 0, 4, false}) == "sprint100" && c({1.5f, 0, 4, false}) == "sprint200" && c({2.5f, 0, 4, false}).empty(), "longueur : le plus court qui suffit, rien au-delà de 2 m"); VERIFIER(c({0.8f, 0, 4, true}) == "sprint200arret", "s'arrêter derrière l'obstacle"); VERIFIER(c({0.8f, 3, 4, false}) == "sprint100bas" && c({0.8f, 9, 4, false}).empty(), "vide derrière : descente de 3 m, refus à 9 m");
  VERIFIER(c({0.8f, 0, 0, false}) == "idle100" && c({0.8f, 0, 2, false}) == "jog100", "allure : arrêt, puis la plus proche"); VERIFIER(c({0.8f, 0, 4, false}, true) == "jog100" && c({1.5f, 0, 4, false}, true).empty(), "clips jouables seulement : repli sur le jog, sinon aucun");
}

static void testIA(const std::string& declares) {
  using namespace wr::ai; Poids P; std::string e; VERIFIER(chargerPoids(P, declares, e), "wr_declares.json : section ia lue");
  const auto premier = [&](const Situation& s) { const Scores r = evaluer(s, P); return Action(std::max_element(r.begin(), r.end()) - r.begin()); };
  Situation sousFeu; sousFeu.ligneDeMire = 0.8f; sousFeu.exposition = 0.9f; sousFeu.suppression = 0.7f; sousFeu.sante = 0.6f; sousFeu.distance = 40; sousFeu.distanceAbri = 4; sousFeu.qualiteAbri = 0.9f; sousFeu.cheminFlanc = 0.8f;
  VERIFIER(premier(sousFeu) == Action::Couvrir, "exposé sous le feu, abri à 4 m : Couvrir");
  Situation sansAbri = sousFeu; sansAbri.distanceAbri = 1e9f; VERIFIER(evaluer(sansAbri, P)[0] == 0 && premier(sansAbri) != Action::Couvrir, "même situation sans abri : jamais Couvrir");
  Situation flanc; flanc.ligneDeMire = 0.3f; flanc.exposition = 0.1f; flanc.distance = 30; flanc.cheminFlanc = 0.9f; flanc.allieFixe = true; flanc.distanceAllie = 15; VERIFIER(premier(flanc) == Action::Flanquer, "cible fixée par un allié, chemin caché : Flanquer");
  Situation tir; tir.ligneDeMire = 1; tir.exposition = 0.3f; tir.distance = 30; tir.allieBouge = true; tir.distanceAbri = 10; tir.qualiteAbri = 0.5f; VERIFIER(premier(tir) == Action::Supprimer, "ligne de mire et allié en mouvement : Supprimer");
  tir.munitions = 0; VERIFIER(evaluer(tir, P)[2] == 0, "chargeur vide : Supprimer vaut 0");
  Situation loin; loin.distance = 150; loin.distanceAllie = 5; VERIFIER(premier(loin) == Action::Avancer, "cible lointaine et hors de vue : Avancer");
  bool borne = true; for (int i = 0; i < 20000; ++i) { uint32_t x = uint32_t(i) * 2654435761u; const auto f = [&] { x = x * 1664525u + 1013904223u; return float(x >> 8) / 16777216.f * 3 - 1; }; Situation s{f(), f(), f(), f(), f(), f() * 100, f() * 50, f(), f(), f(), f() * 50, i % 2 == 0, i % 3 == 0}; for (float v : evaluer(s, P)) borne &= v >= 0 && v <= 1; }
  VERIFIER(borne, "20 000 situations, valeurs hors bornes comprises : scores entre 0 et 1");
  Situation nan; nan.ligneDeMire = nan.exposition = nan.distance = nan.distanceAbri = std::numeric_limits<float>::quiet_NaN(); bool fini = true; for (float v : evaluer(nan, P)) fini &= std::isfinite(v); VERIFIER(fini, "mesure NaN : scores finis");

  Situation commun; commun.ligneDeMire = 0.7f; commun.exposition = 0.2f; commun.distance = 35; commun.cheminFlanc = 0.9f; commun.distanceAllie = 6; commun.distanceAbri = 6; commun.qualiteAbri = 0.8f;
  std::array<Agent, 4> E; for (Agent& a : E) a.s = commun; int changements = 0; std::array<Action, 4> avant{}; for (int t = 0; t < 200; ++t) { for (size_t i = 0; i < 4; ++i) avant[i] = E[i].action; deciderEscouade(E, 0.1f, P); if (t > 50) for (size_t i = 0; i < 4; ++i) changements += avant[i] != E[i].action; }
  int fl = 0, su = 0; for (const Agent& a : E) { fl += a.action == Action::Flanquer; su += a.action == Action::Supprimer; } std::printf("      escouade : %d flanquent, %d suppriment\n", fl, su);
  VERIFIER(fl == 1 && su >= 1, "quatre agents identiques : un flanque, un autre au moins le couvre"); VERIFIER(changements == 0, "situation constante : aucun changement de rôle après 5 s");
  E[3].s = sousFeu; deciderEscouade(E, 0.1f, P); VERIFIER(E[3].action == Action::Couvrir, "tir de suppression subi : couverture sans attendre la fin de l'engagement");
  { std::array<Agent, 1> z; z[0].s.ligneDeMire = 1; z[0].s.munitions = 0; z[0].s.distance = 5; deciderEscouade(z, 0.1f, P); VERIFIER(z[0].action == Action::Aucune, "tous les scores nuls : Aucune"); }
  VERIFIER(!chargerPoids(P, R"({"ia":{"fragilite":2}})", e) && P.fragilite == 0.6f, "part supérieure à 1 refusée");
  std::array<Agent, 64> M; for (Agent& a : M) a.s = commun; const auto t0 = std::chrono::steady_clock::now(); for (int i = 0; i < 2000; ++i) for (size_t k = 0; k < 64; k += 4) deciderEscouade(std::span(M).subspan(k, 4), DT, P);
  std::printf("      64 agents (16 escouades) : %.4f ms par passe\n", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / 2000);
}

int main(int argc, char** argv) {
  std::ifstream f(argc > 1 ? argv[1] : "data/wr_declares.json"); std::stringstream s; s << f.rdbuf();
  testAnim(s.str()); testFondus(s.str()); testBuste(s.str()); testFranchir(); testIA(s.str()); std::printf("\n%d / %d vérifications réussies\n", total - echecs, total); return echecs ? 1 : 0;
}

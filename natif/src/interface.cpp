#include <map>
#include "interface.hpp"
#include <g1/api.h>
#include <wr/crafting.hpp>
#include <wr/weapon_upgrades.hpp>
#include <imgui.h>
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>

const char* const ORDRES[10] = {"objectif de l'état-major", "tenir", "fixer par le feu", "déborder par la gauche", "déborder par la droite", "avancer", "se replier", "nettoyer", "me suivre", "pont provisoire"};

using nlohmann::json;
static std::string texteDe(const json& e, const char* k) { const auto i = e.find(k); return i == e.end() ? "" : i->is_string() ? i->get<std::string>() : i->dump(); }
static double nombre(const json& e, const char* k, double d = 0) { const auto i = e.find(k); return i == e.end() ? d : i->is_number() ? i->get<double>() : i->is_boolean() ? double(i->get<bool>()) : d; }
static std::string faction(const json& e, const char* k) { const int f = int(nombre(e, k, -1)); return f >= 0 && f < g1_factions_count() ? g1_faction_nom(f) : "?"; }
static std::string escouade(int id) {   // même numéro que dans le panneau « Escouades »
  const float* q = g1_escouades(); for (int k = 0; k < g1_escouades_count(); ++k) if (int(q[k * G1_STRIDE_ESCOUADE]) == id) return "Escouade " + std::to_string(k + 1);
  return "";
}

static const char* const AMELIORATIONS[4] = {"chargeur", "recul", "rechargement", "dégâts"};
static const char* nomObjet(wr::inv::ItemKind k) { using K = wr::inv::ItemKind; switch (k) { case K::MedBandage: return "bandage"; case K::WeaponPart: return "pièce d'arme"; case K::Cloth: return "tissu"; case K::Alcohol: return "alcool"; case K::SmokeMix: return "mélange fumigène"; case K::Powder: return "poudre et étuis"; case K::Food: return "vivres"; default: return "?"; } }
// Atelier : un panneau à onglets, en temps réel ; ce qui manque est en rouge
static int quantite(const float* I, wr::inv::ItemKind k) { using K = wr::inv::ItemKind; return k == K::MedBandage ? int(I[22]) : k == K::WeaponPart ? int(I[41]) : k >= K::Cloth && k <= K::AmmoBox9x19 ? int(I[32 + int(k) - int(K::Cloth)]) : 0; }
bool ongletAtelier = false;
static void onglets(const float* I) {
  const ImVec4 rouge{0.93f, 0.32f, 0.26f, 1}, gris{0.72f, 0.74f, 0.76f, 1};
  if (ImGui::BeginTabItem("Atelier", nullptr, ongletAtelier ? ImGuiTabItemFlags_SetSelected : 0)) { for (int r = 0; r < int(wr::inv::RECIPES.size()); ++r) { const auto& q = wr::inv::RECIPES[size_t(r)]; ImGui::PushID(r); const bool possible = int(I[49]) >> r & 1; ImGui::BeginDisabled(!possible || I[42] > 0 || I[51] > 0); if (ImGui::SmallButton("fabriquer")) g1_fabriquer(r); ImGui::EndDisabled(); ImGui::SameLine(); ImGui::Text("%s x%d", q.name.data(), quantite(I, q.out)); ImGui::SameLine(270);
      bool un = false; for (const auto& i : q.needs) if (i.n) { if (un) ImGui::SameLine(); un = true; const int a = quantite(I, i.kind); ImGui::TextColored(a < i.n ? rouge : gris, "%d/%d %s", a, int(i.n), nomObjet(i.kind)); } ImGui::PopID(); }
    if (I[42] == 1) { char t[64]; std::snprintf(t, sizeof t, "%s...", wr::inv::RECIPES[size_t(std::clamp(int(I[43]), 0, 6))].name.data()); ImGui::ProgressBar(I[29], {-1, 0}, t); } else ImGui::TextDisabled("accroupi (C), en temps réel : tirer, se lever ou être touché interrompt"); ImGui::EndTabItem(); }
  if (ImGui::BeginTabItem("Améliorations")) { ImGui::Text("%s : %d pièces d'arme", g1_arme_nom(int(I[int(I[20]) * 5])), int(I[41])); for (int q = 0; q < 4; ++q) { ImGui::PushID(q); const int n = int(I[44 + q]), prix = wr::inv::upgrade_part_cost(n); ImGui::Text("%s", AMELIORATIONS[q]); ImGui::SameLine(110); ImGui::Text("%s", n == 0 ? "- - -" : n == 1 ? "# - -" : n == 2 ? "# # -" : "# # #"); ImGui::SameLine(170); if (n < 3) { ImGui::BeginDisabled(I[48] <= 0 || I[41] < float(prix) || I[42] > 0); if (ImGui::SmallButton("améliorer")) g1_ameliorer(q); ImGui::EndDisabled(); ImGui::SameLine(); ImGui::TextColored(I[41] < float(prix) ? rouge : gris, "%d pièces", prix); } else ImGui::TextDisabled("au maximum"); ImGui::PopID(); }
    { const float us = g1_unites() ? g1_etat()[15] : 0; const int p = 1 + int(us * 6); ImGui::Text("état"); ImGui::SameLine(110); ImGui::Text("%d %%", int(100 - us * 100)); ImGui::SameLine(170); ImGui::BeginDisabled(I[48] <= 0 || us < 0.05f || I[41] < float(p) || I[42] > 0); if (ImGui::SmallButton("remettre en état")) g1_ameliorer(4); ImGui::EndDisabled(); ImGui::SameLine(); ImGui::TextColored(I[41] < float(p) ? rouge : gris, "%d pièces", p); }
    if (I[42] == 2) ImGui::ProgressBar(I[29], {-1, 0}, "au travail..."); else ImGui::TextDisabled("%s", I[48] > 0 ? "atelier à portée" : "il faut un QG, un avant-poste, un dépôt ou une caserne ami"); ImGui::EndTabItem(); }
}
// Garage : le véhicule à portée ou celui où l'on est ; valeur, vente, atelier, achat
static void garage() {
  if (!ImGui::BeginTabItem("Garage")) return; const float* g = g1_unites_gestes(); int k = g ? int(g[int(g1_etat()[7]) * G1_STRIDE_GESTE + 12]) : -1; if (k < 0) k = g1_vehicule_proche(); ImGui::Text("bourse : %.0f F", g1_bourse());
  if (k < 0) ImGui::TextDisabled("aucun véhicule à portée"); else {
    static float C[2][3] = {{0.8f, 0.8f, 0.78f}, {0.2f, 0.2f, 0.2f}}; static int fini = 3; static char plaque[11] = "", texte[25] = ""; const auto rgb = [](const float* c) { return int(c[0] * 255 + 0.5f) << 16 | int(c[1] * 255 + 0.5f) << 8 | int(c[2] * 255 + 0.5f); };
    ImGui::Text("%s, plaque %s : %.0f F", g1_vehicule_modele_nom(int(g1_vehicules()[k * G1_STRIDE_VEHICULE])), g1_vehicule_plaque(k), g1_vehicule_valeur(k)); ImGui::SameLine(); if (ImGui::SmallButton("vendre")) g1_vehicule_vendre();
    for (int i = 0; i < 2; ++i) { ImGui::PushID(i); ImGui::ColorEdit3(i ? "seconde teinte" : "teinte", C[i], ImGuiColorEditFlags_NoInputs); ImGui::SameLine(170); if (ImGui::SmallButton("peindre")) g1_vehicule_personnaliser(i, rgb(C[i]), nullptr); ImGui::PopID(); }
    ImGui::SetNextItemWidth(130); ImGui::Combo("finition", &fini, "d'usine\0mate\0satinée\0vernie\0métallisée\0nacrée\0"); ImGui::SameLine(); if (ImGui::SmallButton("appliquer")) g1_vehicule_personnaliser(2, fini, nullptr);
    ImGui::SetNextItemWidth(130); ImGui::InputText("plaque", plaque, sizeof plaque); ImGui::SameLine(); if (ImGui::SmallButton("poser")) g1_vehicule_personnaliser(3, 0, plaque); ImGui::SetNextItemWidth(130); ImGui::InputText("inscription", texte, sizeof texte); ImGui::SameLine(); if (ImGui::SmallButton("écrire")) g1_vehicule_personnaliser(4, 0, texte);
    if (ImGui::Button("blindage de fortune")) g1_vehicule_personnaliser(5, 0, nullptr); ImGui::SameLine(); if (ImGui::Button("moteur réglé")) g1_vehicule_personnaliser(6, 0, nullptr); }
  static int m = 0; const int n = g1_vehicules_modeles(); if (n > 0) { m = std::clamp(m, 0, n - 1); ImGui::SetNextItemWidth(200); if (ImGui::BeginCombo("##achat", g1_vehicule_modele_nom(m))) { for (int i = 0; i < n; ++i) { ImGui::PushID(i); if (ImGui::Selectable(g1_vehicule_modele_nom(i), i == m)) m = i; ImGui::PopID(); } ImGui::EndCombo(); } ImGui::SameLine(); if (ImGui::Button("acheter")) g1_vehicule_acheter(g1_vehicule_modele_id(m)); }
  ImGui::EndTabItem();
}
// Menu en croix (wr/quick_cross_menu.hpp) : discret en bas à droite au-dessus des munitions, plein quand il est ouvert. Et le sac, à la demande.
void dessinerCroix(const wr::ui::QuickCrossState& s, float x, float y) {
  const float* I = g1_inventaire(); ImDrawList* L = ImGui::GetForegroundDrawList(); const bool o = s.is_open; const float c = o ? 34.f : 15.f, pas = c * 2 + 4; const auto teinte = [&](int a) { return IM_COL32(235, 235, 225, o ? a : a / 3); };
  const auto cartouche = [&](float cx, float cy, const char* t, const char* sous, bool choisi, bool tenu, bool vide) { L->AddRectFilled({cx - c, cy - c}, {cx + c, cy + c}, choisi && o ? IM_COL32(120, 105, 50, 215) : IM_COL32(16, 18, 20, o ? 190 : 90), 4); L->AddRect({cx - c, cy - c}, {cx + c, cy + c}, tenu ? IM_COL32(255, 225, 120, o ? 255 : 120) : teinte(120), 4, 0, choisi && o ? 2.5f : 1.f);
    if (!o) return; const ImVec2 d = ImGui::CalcTextSize(t); L->PushClipRect({cx - c + 2, cy - c}, {cx + c - 2, cy + c}, true); L->AddText({std::max(cx - c + 3, cx - d.x / 2), cy - 14}, teinte(vide ? 110 : 255), t); const ImVec2 e = ImGui::CalcTextSize(sous); L->AddText({cx - e.x / 2, cy + 4}, teinte(vide ? 110 : 210), sous); L->PopClipRect(); };
  char a[32], b[32]; for (int k = 0; k < 3; ++k) { const float* q = I + k * 5; const bool vide = q[0] < 0; std::snprintf(a, sizeof a, "%s", vide ? "vide" : g1_arme_nom(int(q[0]))); std::snprintf(b, sizeof b, vide ? "" : "%d/%d", int(q[1]), int(q[2])); static const float DX[3] = {-1, 1, 2}; cartouche(x + DX[k] * pas, y, a, b, s.active_axis == wr::ui::CrossAxis::HorizontalWeapons && s.selected_weapon == k, int(I[20]) == k, vide); }
  const int soins = int(I[22] + I[23]); const int eng = std::clamp(int(I[31]), 0, 2); static const char* ENG[3] = {"grenade", "Molotov", "fumigène"}; const char* N[4] = {"soin", "ration", ENG[eng], "radio"}; const int Q[4] = {soins, int(I[24]), eng == 1 ? int(I[37]) : eng == 2 ? int(I[38]) : int(g1_etat()[38]), -1}; static const float DY[4] = {-2, -1, 1, 2};
  for (int k = 0; k < 4; ++k) { std::snprintf(b, sizeof b, Q[k] < 0 ? "" : "x%d", Q[k]); cartouche(x, y + DY[k] * pas, N[k], b, s.active_axis == wr::ui::CrossAxis::VerticalItems && s.selected_item == k, false, Q[k] == 0); }
  if (I[29] > 0) { L->PathArcTo({x, y}, c * 0.8f, -1.5708f, -1.5708f + 6.2832f * I[29], 32); L->PathStroke(IM_COL32(255, 225, 120, 255), 0, 4); }
}
void dessinerSac(bool* ouvert) {
  const float* I = g1_inventaire(); ImGui::SetNextWindowPos({12, 140}, ImGuiCond_FirstUseEver); if (!ImGui::Begin("Équipement (I)", ouvert, ImGuiWindowFlags_AlwaysAutoResize)) { ImGui::End(); return; }
  if (ImGui::BeginTabBar("sac")) {
    if (ImGui::BeginTabItem("Armes et sangles")) { static const char* OU[3] = {"longue A", "longue B", "poing"}; for (int k = 0; k < 3; ++k) { const float* q = I + k * 5; ImGui::PushID(k); if (q[0] < 0) ImGui::TextDisabled("%s : vide", OU[k]); else { ImGui::Text("%s : %s, %d / %d, état %.0f %%", OU[k], g1_arme_nom(int(q[0])), int(q[1]), int(q[2]), q[3] * 100); ImGui::SameLine(); if (int(I[20]) == k) ImGui::TextDisabled("en main"); else if (ImGui::SmallButton("sortir")) g1_changer_arme(k); } ImGui::PopID(); } ImGui::TextDisabled("E : ramasser l'arme d'un mort"); ImGui::EndTabItem(); }
    if (ImGui::BeginTabItem("Sac")) { static const struct { int k; const char *nom, *ou; } O[6] = {{14, "Cartouches 7,62 x 39", "sacoche, ralentit"}, {15, "Cartouches 9 x 19", "sacoche, ralentit"}, {2, "Bandage", "poche, en marchant"}, {3, "Trousse de soins", "sac à dos, accroupi"}, {4, "Ration", "sacoche, ralentit"}, {1, "Caisse de cartouches", "sacoche, ralentit"}}; for (auto& q : O) { ImGui::PushID(q.k); const int n = int(q.k == 14 ? I[39] : q.k == 15 ? I[40] : I[20 + q.k]); ImGui::Text("%s x%d", q.nom, n); ImGui::SameLine(190); ImGui::TextDisabled("%s", q.ou); ImGui::SameLine(360); ImGui::BeginDisabled(n == 0); if (ImGui::SmallButton("utiliser")) g1_utiliser(q.k); ImGui::EndDisabled(); ImGui::PopID(); }
      char t[64]; std::snprintf(t, sizeof t, "faim : rassasié à %.0f %%", I[25] * 100); ImGui::ProgressBar(I[25], {-1, 0}, t); ImGui::Text("poids %.1f kg, allure %.0f %%", I[26], I[30] * 100); ImGui::EndTabItem(); }
    onglets(I); garage(); ImGui::EndTabBar(); }
  ImGui::End();
}

std::string nomSecteur(int i) {   // par sa place sur la carte : aucun nom de lieu inventé
  if (i < 0 || i >= g1_secteurs_count()) return "?"; const float *q = g1_secteurs() + i * G1_STRIDE_SECTEUR, *E = g1_etat(), x = q[0] + E[8], z = q[1] + E[9], c = g1_terrain_taille() * 0.12f; std::string r = z < -c ? "nord" : z > c ? "sud" : ""; const char* o = x < -c ? "ouest" : x > c ? "est" : "";
  if (*o) r += (r.empty() ? "" : "-") + std::string(o); return std::to_string(i + 1) + " " + (r.empty() ? "centre" : r);
}
std::string etatPont(int i) {
  const float* q = g1_ponts() + i * G1_STRIDE_PONT; const int f = int(q[4]), j = int(g1_etat()[16]); const bool nous = f == j || (f >= 0 && (g1_traites()[j * g1_factions_count() + f] & 1)); char t[96]; if (q[8] > 0) { if (q[2] < 2) return "provisoire, ouvert"; if (!nous) return "provisoire, en chantier"; if (q[5] > 0) std::snprintf(t, sizeof t, "provisoire, %.0f %%, personne au travail", q[3] * 100); else std::snprintf(t, sizeof t, "provisoire, %.0f %%, encore %.0f min", q[3] * 100, std::ceil(q[6] * 60)); return t; }
  const char* e = q[2] >= 2 ? "coupé" : q[2] >= 1 ? "abîmé" : "intact"; if (q[2] < 1) return e;
  static const char* ARRET[5] = {"", "pas de rive ravitaillée", "ennemi trop proche", "pas de matériel", "réparation interdite"};
  if (nous && q[2] >= 2) std::snprintf(t, sizeof t, "coupé, travaux : %.0f %%, encore %.0f h", q[3] / 0.6f * 100, q[6]); else if (nous) std::snprintf(t, sizeof t, "abîmé, travaux : %.0f %%", q[3] * 100); else if (f < 0 && q[5] > 0) std::snprintf(t, sizeof t, "%s, %s", e, ARRET[std::clamp(int(q[5]), 0, 4)]); else return e;   // travaux adverses : inconnus
  return t;
}
std::string infrastructures(int b) { static const struct { int bit; const char* nom; } N[] = {{1, "caserne"}, {2, "usine"}, {4, "aérodrome"}, {8, "dépôt"}, {16, "radar"}, {32, "port"}}; std::string r; for (auto& n : N) if (b & n.bit) r += (r.empty() ? "" : ", ") + std::string(n.nom); return r.empty() ? "aucune" : r; }

static std::string phrase(const std::string& t, const json& e, bool& grave) {
  static const char* ROLES[16] = {"Résidentiel", "Hôpital", "Usine", "Pont", "QG", "Avant-poste", "Mine", "Radio", "Banque", "Ruine", "Stade", "Dépôt", "Caserne", "Aérodrome", "Base navale", "Radar"};
  static const char* ACTES[6] = {"", "I", "II", "III", "IV", "V"};
  if (t == "capture") return std::string(ROLES[std::clamp(int(nombre(e, "role")), 0, 15)]) + " : prise par " + faction(e, "par");
  if (t == "equipee" || t == "traque" || t == "port") {   // seulement ce que fait son propre camp : l'ennemi ne s'annonce pas
    const int k = int(nombre(e, "unite", -1)), n = g1_unites_count(); if (k < 0 || k >= n || int(g1_unites()[k * G1_STRIDE_UNITE + 7]) != int(g1_etat()[16])) return "";
    static const std::map<std::string, const char*> P = {{"equipee/coup", "Une escouade part pour un coup de main"}, {"equipee/trajet", "Une escouade prend la route"}, {"equipee/arrivee", "L'escouade descend de voiture"}, {"equipee/retour", "L'escouade rentre avec ce qu'elle a pris"}, {"equipee/rentree", "L'escouade est de retour"}, {"traque/debut", "Un homme part éliminer une sentinelle"}, {"traque/faite", "Sentinelle éliminée en silence"}, {"traque/abandon", "La sentinelle se méfie : il renonce"}, {"port/coffre", "Un homme range son arme au coffre"}, {"port/reprend_coffre", "Un homme reprend son arme au coffre"}, {"port/caisse", "Un homme cache son arme dans une caisse"}, {"port/reprend_caisse", "Un homme reprend son arme dans la caisse"}};
    const auto i = P.find(t + "/" + texteDe(e, "nature")); return i == P.end() ? "" : i->second; }
  if (t == "pont_coupe") return "Pont détruit : itinéraires recalculés";
  if (t == "convoi_detruit") return "Convoi détruit : " + faction(e, "faction");
  if (t == "convoi_bloque") return "Convoi bloqué (" + faction(e, "faction") + ") : il attend qu'une route se rouvre";
  if (t == "convoi_repart") return "Convoi reparti (" + faction(e, "faction") + ")";
  if (t == "convoi_deroute") return "Convoi dérouté (" + faction(e, "faction") + ") : sa destination est perdue";
  if (t == "pont_repare") return "Pont rouvert par " + faction(e, "par");
  if (t == "etat_major") { const std::string n = texteDe(e, "nature"), qui = "État-major (" + faction(e, "de") + ") : ", ou = "secteur " + nomSecteur(int(nombre(e, "secteur"))), nb = std::to_string(int(nombre(e, "nb"))) + " hommes";
    return qui + (n == "attaque" ? "ordre général d'attaque" : n == "defense" ? "ordre général de défense" : n == "offensive" ? "offensive vers le " + ou + ", " + nb : n == "assaut" ? "assaut sur le " + ou + ", " + nb : n == "renfort" ? "renfort envoyé au " + ou + ", " + nb : "repli, " + nb + " restants"); }
  if (t == "feu") return "Nappe de feu"; if (t == "fumee") return "Fumigène : la vue est coupée";
  if (t == "cac") { const std::string n = texteDe(e, "nature"); grave = n == "subi"; return n == "subi" ? "Corps à corps ! X juste avant le coup pour repousser" : n == "pare" ? "Attaque repoussée" : n == "repousse" ? "Il vous a repoussé" : ""; }
  if (t == "jet_arriere") return "Jet arrière renvoyé par le mur : blessé";
  if (t == "inventaire") { const std::string n = texteDe(e, "nature"), a = nombre(e, "arme", -1) >= 0 ? g1_arme_nom(int(nombre(e, "arme"))) : "";
    return n == "refus" ? "Impossible : " + texteDe(e, "raison") : n == "interrompu" ? "Geste interrompu" : n == "ramasse" ? "Arme ramassée : " + a : n == "cartouches" ? "Cartouches récupérées : " + a : n == "bandage" ? "Bandage posé" : n == "trousse" ? "Blessures soignées" : n == "ration" ? "Ration mangée" : n == "munitions" ? "Caisse de cartouches ouverte" : n == "fabrique" ? "Fabriqué : " + std::string(wr::inv::RECIPES[size_t(std::clamp(int(nombre(e, "recette")), 0, 6))].name) : n == "poches" ? "Poches fouillées : " + std::to_string(int(nombre(e, "nb"))) + " objet(s)" : n == "amelioration" ? std::string("Arme améliorée : ") + AMELIORATIONS[std::clamp(int(nombre(e, "quoi")), 0, 3)] + ", palier " + std::to_string(int(nombre(e, "palier"))) : "Dépôt : sac complété"; }
  if (t == "clan") { const std::string q = faction(e, "faction"); return texteDe(e, "nature") == "bascule" ? "Clan au bord de la rupture : " + q : "QG perdu par " + q + " : ses troupes voisines vacillent"; }
  if (t == "division") { const std::string s = texteDe(e, "etat"); if (s == "prive") return "Ravitaillement perdu : " + texteDe(e, "nb") + " division(s) privée(s)"; const std::string q = int(nombre(e, "branche")) == 0 ? "Infanterie " + std::to_string(int(nombre(e, "escouade")) + 1) : "Division";
    return q + " : " + (s == "arrivee" ? "arrivée à destination" : s == "contact" ? "ennemi au contact" : s == "bloque" ? "plus de passage, en attente" : "reprend sa marche"); }
  if (t == "provisoire") { const std::string s = texteDe(e, "etat"); const int p = int(nombre(e, "par", -1)), j = int(g1_etat()[16]); const bool nous = p == j || (p >= 0 && (g1_traites()[j * g1_factions_count() + p] & 1));
    if (s == "demonte") return "Pont provisoire démonté : l'ancien pont a rouvert"; if (s == "detruit") return "Pont provisoire détruit"; if (!nous) return ""; return s == "debut" ? "Pont provisoire commencé par " + faction(e, "par") + " (" + texteDe(e, "longueur") + " m)" : s == "arret" ? "Pont provisoire : plus personne au travail" : "Pont provisoire ouvert par " + faction(e, "par"); }
  if (t == "pont_chantier") { const int p = int(nombre(e, "par", -1)), j = int(g1_etat()[16]); return p == j || (p >= 0 && (g1_traites()[j * g1_factions_count() + p] & 1)) ? "Réparation d'un pont par " + faction(e, "par") : ""; }   // un chantier adverse ne s'annonce pas
  if (t == "convoi_arrive") return "Convoi livré (" + texteDe(e, "quantite") + ")";
  if (t == "crime_de_guerre") { grave = true; return "CRIME DE GUERRE, " + faction(e, "faction") + " : sanctions internationales" + (nombre(e, "mandat_arret") > 0 ? ", mandat d'arrêt contre vous" : ""); }
  if (t == "guerre") { grave = true; return faction(e, "agresseur") + " déclare la guerre à " + faction(e, "cible"); }
  if (t == "insurrection") { grave = true; return "Insurrection sur le territoire de " + faction(e, "faction"); }
  // couche stratégique
  static const char* FRAPPES[3] = {"Artillerie", "Missile de croisière", "Frappe CBRN"}; const int nat = std::clamp(int(nombre(e, "nature")), 0, 2); const auto secteur = [&] { return nomSecteur(int(nombre(e, "secteur", -1))); };
  if (t == "secteur_pris") return "Secteur " + secteur() + " : pris par " + faction(e, "par");
  if (t == "secteur_coupe") { grave = int(nombre(e, "faction", -1)) == int(g1_etat()[16]); return "Secteur " + secteur() + " (" + faction(e, "faction") + ") : ravitaillement coupé"; }
  if (t == "secteur_relie") return "Secteur " + secteur() + " (" + faction(e, "faction") + ") : ravitaillement rétabli";
  if (t == "secteur_instable") return "Secteur " + secteur() + " (" + faction(e, "faction") + ") : au bord de l'insurrection";
  if (t == "depot_detruit") return "Dépôt détruit, stock perdu : " + faction(e, "faction");
  if (t == "frappe") { grave = nat > 0; return std::string(FRAPPES[nat]) + (nombre(e, "represailles") > 0 ? ", en représailles" : "") + " : " + faction(e, "faction") + (texteDe(e, "etat") == "tir" ? " tire vers le secteur " : " touche le secteur ") + secteur(); }
  if (t == "riposte_possible") return "Réponse à votre appréciation contre " + faction(e, "contre");
  if (t == "neutralite") { grave = true; return faction(e, "chez") + (texteDe(e, "nature") == "sommation" ? " : sommation, ses frontières sont violées par " : " : relations dégradées, neutralité violée par ") + faction(e, "par"); }
  if (t == "coalition") { const int n = int(nombre(e, "nature")); return faction(e, "de") + " et " + faction(e, "vers") + " : " + (n == 1 ? "alliance" : n == 2 ? "droit de passage" : "embargo") + (nombre(e, "actif") > 0 ? "" : ", fin"); }
  if (t == "radio") { const std::string n = texteDe(e, "nature"), q = faction(e, "de"); const float *E = g1_etat(), *J = g1_unites() + int(E[7]) * G1_STRIDE_UNITE; const float dx = float(nombre(e, "x")) - J[0], dz = float(nombre(e, "z")) - J[2]; static const char* CAP[8] = {"nord", "nord-est", "est", "sud-est", "sud", "sud-ouest", "ouest", "nord-ouest"};
    const std::string ou = "à " + std::to_string(int(std::hypot(dx, dz) / 10) * 10) + " m au " + CAP[(int(std::floor(std::atan2(dx, -dz) / 0.785398f + 0.5f)) + 8) % 8]; return n == "patrouille" ? "Radio, " + q + " : patrouille en route vers le secteur " + secteur() : n == "contact" ? "Radio, " + q + " : ennemi en vue, " + ou : "Radio : écho non identifié " + ou; }
  if (t == "fmi") return "FMI : prêt d'urgence à " + faction(e, "faction") + " contre rigueur budgétaire";
  if (t == "sanctions") return "Embargo ONU contre " + faction(e, "faction") + " (" + texteDe(e, "raison") + ")";
  if (t == "acte") return std::string("Acte ") + ACTES[std::clamp(int(nombre(e, "acte")), 0, 5)];
  if (t == "statut") return "Vous êtes désormais Commandant : commande stratégique débloquée";
  if (t == "identite_revelee") { grave = true; return "Identité révélée !"; }
  if (t == "enrayement") return "Arme enrayée : R pour dégager";
  if (t == "ralenti") return "Retour au temps réel : " + texteDe(e, "raison");
  if (t == "vehicule") { static const char* PIECE[8] = {"", "", "capot", "coffre", "porte avant gauche", "porte avant droite", "porte arrière gauche", "porte arrière droite"}; const std::string n = texteDe(e, "nature"); const int q = int(nombre(e, "quoi", -1)); if ((n == "ouvre" || n == "ferme") && q >= 2 && q < 8) return texteDe(e, "nom") + " : " + PIECE[q] + (n == "ouvre" ? " : ouverture" : " : fermeture"); const std::string a = q >= 0 ? g1_arme_nom(q) : "", prix = std::to_string(int(nombre(e, "v"))) + " F"; if (n == "vendu") return "Vendu : " + texteDe(e, "nom") + ", " + prix; if (n == "achete") return "Acheté : " + texteDe(e, "nom") + ", " + prix; if (n == "atelier") return "Atelier : fait, " + prix; if (n == "arme_touchee") return "Une arme exposée est touchée : " + a; if (n == "arme_vue") return "Barrage : une arme est visible"; return ""; }
  if (t == "conteneur") { const std::string n = texteDe(e, "nature"), c = texteDe(e, "nom"), o = texteDe(e, "objet"); return n == "prend" ? "Pris : " + o : n == "echange" ? "Arme échangée : " + o : n == "cartouches" ? "Cartouches récupérées : " + o : n == "depose" ? "Déposé (" + c + ") : " + o : n == "force" ? "Serrure ouverte : " + c : n == "charge" ? "Chargé au coffre : " + c : n == "siege" ? "Posé sur un siège : " + c : n == "decharge" ? "Déchargé : " + c : n == "lache" ? "Lâché : " + c : n == "vol" ? "On vous vole : " + c : n == "pille" ? "On vide votre conteneur : " + c : n == "rapporte" ? "Rapporté par les vôtres : " + c : n == "repris" ? "Repris au voleur : " + o : ""; }
  if (t == "refus") return "Refusé : " + texteDe(e, "raison");
  if (t == "traite") return std::string(nombre(e, "accord") > 0 ? "Traité signé : " : "Traité rejeté : ") + texteDe(e, "texte");
  if (t == "terraformation") return "Terrassement de " + texteDe(e, "volume_m3") + " m³, coût " + texteDe(e, "cout") + ", " + texteDe(e, "ressources_detruites_t") + " t de ressources détruites";
  if (t == "renforts") return "Renforts pour " + faction(e, "faction");
  if (t == "temoin") return "Un passant a prévenu une patrouille : " + faction(e, "faction");
  if (t == "civil_tue") { const std::string r = texteDe(e, "role"); return r.empty() || r == "civil" ? "Un civil a été tué" : "Un civil a été tué (" + r + ")"; }
  if (t == "releve") return "Relève de la garde";
  if (t == "ordre") { const std::string q = escouade(int(nombre(e, "escouade", -1))), s = texteDe(e, "etat"); if (q.empty()) return "";
    return q + " : " + (s == "recu" ? std::string("reçu, ") + ORDRES[std::clamp(int(nombre(e, "ordre")), 0, 8)] : s == "en_place" ? "en place" : s == "nettoye" ? "bâtiment nettoyé" : s == "incomplet" ? "bâtiment parcouru, des recoins restent à voir"
      : s == "rompu" ? "ordre rompu, elle décroche ou s'arrête" : s == "sans_reponse" ? "ne répond pas" : s); }
  if (t == "chronologie" || t == "script") return texteDe(e, "texte");
  if (t == "narratif") return "Récit : " + texteDe(e, "de") + " > " + texteDe(e, "vers");
  if (t == "erreur_script") return "Erreur de script (" + texteDe(e, "ou") + ") : " + texteDe(e, "message");
  if (t == "meteo") { const std::string m = texteDe(e, "meteo"); return "Météo : " + (m == "rain_fog" ? "pluie et brouillard" : m); }
  if (t == "mort" && int(nombre(e, "unite", -1)) == int(g1_etat()[7])) { grave = true; return "Vous êtes à terre."; }
  return "";
}

void dessinerArmement(const float* vp, float l, float h) {
  const float* g = g1_unites_gestes(); const int k = g ? int(g[int(g1_etat()[7]) * G1_STRIDE_GESTE + 12]) : -1; if (k < 0) return; const float* O = g1_vehicule_viseur(); if (!O) return; float q[24]; std::memcpy(q, O, sizeof q);
  const float* v = g1_vehicules() + k * G1_STRIDE_VEHICULE; const float* F = g1_vehicule_fiche(int(v[0])); const int genre = int(F[0]); const bool vole = genre == 4 || genre == 5; auto* D = ImGui::GetForegroundDrawList(); const ImU32 vert = IM_COL32(120, 255, 140, 230), jaune = IM_COL32(255, 210, 70, 240), rouge = IM_COL32(255, 80, 60, 240), noir = IM_COL32(0, 0, 0, 150);
  const auto ecran = [&](const float* p, ImVec2& s) { const float in[4] = {p[0], p[1], p[2], 1}; float o[4] = {}; for (int j = 0; j < 4; ++j) for (int i = 0; i < 4; ++i) o[j] += in[i] * vp[i * 4 + j]; if (o[3] <= 0.1f) return false; s = {(o[0] / o[3] * 0.5f + 0.5f) * l, (0.5f - o[1] / o[3] * 0.5f) * h}; return s.x > -50 && s.x < l + 50 && s.y > -50 && s.y < h + 50; };
  ImVec2 s; if (q[0] > 0 && ecran(q + 1, s)) {   // réticule d'impact ; bombe : la ligne de chute descend jusqu'à lui
    if (q[5] > 0) { const float av[3] = {v[1] + v[38] * 1.5f, v[2] + v[39] * 1.5f, v[3] + v[40] * 1.5f}; ImVec2 a; if (ecran(av, a)) { D->AddLine(a, s, noir, 3.5f); D->AddLine(a, s, vert, 1.5f); } D->AddCircle(s, 17, noir, 32, 4); D->AddCircle(s, 17, vert, 32, 2); D->AddCircleFilled(s, 2.5f, vert); char t[24]; std::snprintf(t, sizeof t, "%.1f s", q[4]); D->AddText({s.x + 22, s.y - 8}, vert, t); }
    else { const float r = 11; for (int i = 0; i < 4; ++i) { const float x = i == 0 ? 1.f : i == 1 ? -1.f : 0.f, y = i == 2 ? 1.f : i == 3 ? -1.f : 0.f; D->AddLine({s.x + x * 5, s.y + y * 5}, {s.x + x * r, s.y + y * r}, noir, 4); D->AddLine({s.x + x * 5, s.y + y * 5}, {s.x + x * r, s.y + y * r}, vert, 1.8f); } } }
  if (q[6] >= 0) { ImVec2 c; const bool pret = q[6] >= 0.8f; if (q[6] > 0 && ecran(q + 7, c)) { const float r = 34 - 14 * std::min(1.f, q[6]); D->AddRect({c.x - r, c.y - r}, {c.x + r, c.y + r}, pret ? rouge : jaune, 0, 0, 2); D->AddText({c.x + r + 5, c.y - 8}, pret ? rouge : jaune, pret ? "ACCROCHÉ" : "recherche"); } else D->AddCircle({l * 0.5f, h * 0.5f}, h * 0.16f, IM_COL32(120, 255, 140, 90), 48, 1.2f); }
  char t[256]; float y = h - 236; const auto ligne = [&](const char* x, ImU32 c, float taille) { const ImVec2 z = ImGui::GetFont()->CalcTextSizeA(taille, 1e9f, 0, x); D->AddRectFilled({l * 0.5f - z.x * 0.5f - 8, y - 2}, {l * 0.5f + z.x * 0.5f + 8, y + z.y + 2}, IM_COL32(0, 0, 0, 110), 3); D->AddText(nullptr, taille, {l * 0.5f - z.x * 0.5f, y}, c, x); y += z.y + 6; };
  ligne(g1_vehicule_arme_dite(k), IM_COL32(240, 240, 225, 240), 18); const int de = int(q[18]), tout = int(q[19]);
  if (q[20] > 0.05f) std::snprintf(t, sizeof t, "chargement %.1f s  ·  %d / %d", q[20], de, tout); else if (de != tout) std::snprintf(t, sizeof t, "%d de cette sorte, %d en tout", de, tout); else std::snprintf(t, sizeof t, "%d", tout); ligne(t, tout == 0 ? rouge : q[20] > 0.05f ? jaune : vert, 18);
  std::snprintf(t, sizeof t, "P : arme suivante (%d/%d)%s", int(q[16]) + 1, int(q[17]), vole ? "" : "  ·  R : munition suivante"); ligne(t, IM_COL32(200, 200, 190, 190), 14);
  if (vole) { std::snprintf(t, sizeof t, "%.0f km/h", q[13] * 3.6f); D->AddText(nullptr, 20, {l * 0.5f - 250, h * 0.5f - 10}, vert, t); std::snprintf(t, sizeof t, "%.0f m", q[14]); D->AddText(nullptr, 20, {l * 0.5f + 190, h * 0.5f - 10}, q[14] < 40 ? jaune : vert, t); std::snprintf(t, sizeof t, "%.1f g", q[10]); D->AddText(nullptr, 16, {l * 0.5f - 250, h * 0.5f + 14}, vert, t); if (q[12] > 0.3f) D->AddText(nullptr, 20, {l * 0.5f - 45, h * 0.32f}, rouge, "DÉCROCHAGE"); }
}
std::vector<Evenement> evenements(const std::string& txt) {
  std::vector<Evenement> r; const json J = json::parse(txt, nullptr, false); if (!J.is_array()) return r;
  for (const json& e : J) { if (!e.is_object()) continue; Evenement v; v.type = texteDe(e, "type"); v.texte = v.type == "negociation" ? texteDe(e, "texte") : phrase(v.type, e, v.grave);
    if (v.type == "negociation") { v.de = int(nombre(e, "de", -1)); v.vers = int(nombre(e, "vers", -1)); v.utilite = float(nombre(e, "utilite")); }
    v.unite = int(nombre(e, "unite", -1)); if (v.type == "port" || v.type == "traque" || v.type == "equipee") v.nature = texteDe(e, "nature"); v.x = float(nombre(e, "x")); v.y = float(nombre(e, "y")); v.z = float(nombre(e, "z")); v.r = float(nombre(e, "r")); if (v.type == "explosion") { v.tnt = float(nombre(e, "tnt", -1)); v.sol = float(nombre(e, "sol")); v.effet = int(nombre(e, "effet")); v.surface = int(nombre(e, "surface")); v.arme = texteDe(e, "arme"); } if (v.type == "vehicule") { v.nature = texteDe(e, "nature"); v.nom = texteDe(e, "nom"); v.id = int(nombre(e, "id", -1)); } if (v.type == "tir_vehicule") { v.id = int(nombre(e, "id", -1)); v.genre = int(nombre(e, "genre")); v.cal = float(nombre(e, "cal")); static const char* K[6] = {"dx", "dy", "dz", "lx", "ly", "lz"}; for (int k = 0; k < 6; ++k) (k < 3 ? v.d[k] : v.l[k - 3]) = float(nombre(e, K[k])); } r.push_back(std::move(v)); }
  return r;
}

void MiniCarte::liberer() { if (bgfx::isValid(t_)) bgfx::destroy(t_); t_ = BGFX_INVALID_HANDLE; }
void MiniCarte::maj() {
  if (g1_terrain_revision() == revision_ && bgfx::isValid(t_)) return;
  revision_ = g1_terrain_revision(); const int n = g1_terrain_n(), w = n + 1; const float *H = g1_terrain_hauteurs(), *C = g1_cellules();
  static const float PAL[7][3] = {{110, 133, 72}, {52, 88, 46}, {118, 113, 102}, {204, 189, 140}, {46, 77, 97}, {140, 134, 126}, {77, 92, 61}};   // biomes
  const bgfx::Memory* m = bgfx::alloc(uint32_t(n * n * 4));
  for (int j = 0; j < n; ++j) for (int i = 0; i < n; ++i) { const float h = H[j * w + i], om = std::clamp(1 + (2 * h - H[j * w + i + 1] - H[(j + 1) * w + i]) * 0.15f, 0.55f, 1.3f); const float* c = PAL[std::clamp(int(C[(j * n + i) * 4]), 0, 6)];
    uint8_t* o = m->data + (j * n + i) * 4; for (int k = 0; k < 3; ++k) o[k] = uint8_t(std::min(255.f, c[k] * om)); o[3] = 255; }
  if (n != n_) liberer(); n_ = n;
  if (!bgfx::isValid(t_)) t_ = bgfx::createTexture2D(uint16_t(n), uint16_t(n), false, 1, bgfx::TextureFormat::RGBA8, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
  bgfx::updateTexture2D(t_, 0, 0, 0, 0, uint16_t(n), uint16_t(n), m);
}
void MiniCarte::dessiner(float cx, float cy, float rayon, const float* J, float lacet) const {
  if (!bgfx::isValid(t_)) return;
  const float PORTEE = 300, ech = rayon / PORTEE, s = std::sin(lacet), c = std::cos(lacet), *E = g1_etat(), T = g1_terrain_taille(), PI2 = 6.2831853f;
  // avant de la vue (sin, cos) vers le haut de l'écran ; sa droite est (−cos, sin)
  const auto ecran = [&](float dx, float dz) { return ImVec2(cx + (-c * dx + s * dz) * ech, cy - (s * dx + c * dz) * ech); };
  ImDrawList* L = ImGui::GetBackgroundDrawList(); const int N = 48; L->PushTexture(ImTextureID(t_.idx)); L->PrimReserve(N * 3, N + 1);
  const auto uv = [&](float dx, float dz) { return ImVec2((J[0] + dx + E[8]) / T + 0.5f, (J[2] + dz + E[9]) / T + 0.5f); }; const unsigned base = L->_VtxCurrentIdx;
  L->PrimWriteVtx({cx, cy}, uv(0, 0), IM_COL32(255, 255, 255, 225));
  for (int k = 0; k < N; ++k) { const float a = PI2 * float(k) / N, dx = std::cos(a) * PORTEE, dz = std::sin(a) * PORTEE; L->PrimWriteVtx(ecran(dx, dz), uv(dx, dz), IM_COL32(255, 255, 255, 225)); }
  for (int k = 0; k < N; ++k) { L->PrimWriteIdx(ImDrawIdx(base)); L->PrimWriteIdx(ImDrawIdx(base + 1 + unsigned(k))); L->PrimWriteIdx(ImDrawIdx(base + 1 + unsigned((k + 1) % N))); }
  L->PopTexture();
  const float* F = g1_factions(); const auto teinte = [&](int f) { const uint32_t v = f >= 0 && f < g1_factions_count() ? uint32_t(F[f * G1_STRIDE_FACTION + 22]) : 0x999999u; return IM_COL32((v >> 16) & 255, (v >> 8) & 255, v & 255, 255); };
  const float* S = g1_structures();
  for (int i = 0; i < g1_structures_count(); ++i) { const float* q = S + i * G1_STRIDE_STRUCTURE; const float dx = q[0] - J[0], dz = q[2] - J[2], d = std::hypot(q[3], q[5]) / 2; if (std::hypot(dx, dz) + d > PORTEE) continue;
    const float a = std::cos(q[6]), b = std::sin(q[6]), l = q[3] / 2, p = q[5] / 2; ImVec2 P[4]; const float X[4] = {-l, l, l, -l}, Z[4] = {-p, -p, p, p}; for (int k = 0; k < 4; ++k) P[k] = ecran(dx + X[k] * a + Z[k] * b, dz - X[k] * b + Z[k] * a);
    const int role = int(q[8]); L->AddQuadFilled(P[0], P[1], P[2], P[3], q[7] == 2 ? IM_COL32(58, 53, 50, 255) : role == 4 || role == 5 ? teinte(int(q[10])) : IM_COL32(216, 208, 196, 255)); }
  const float* U = g1_unites(); const int moi = int(E[7]), fj = int(E[16]), nf = g1_factions_count(); const unsigned char* Tr = g1_traites();
  for (int i = 0; i < g1_unites_count(); ++i) { const float* u = U + i * G1_STRIDE_UNITE; if (i == moi || u[8] == 4) continue; const float dx = u[0] - J[0], dz = u[2] - J[2]; if (dx * dx + dz * dz > PORTEE * PORTEE) continue; const int f = int(u[7]);
    if (f == fj || (Tr[fj * nf + f] & 1)) L->AddCircleFilled(ecran(dx, dz), 3, f == fj ? IM_COL32(93, 173, 226, 255) : teinte(f)); }
  const float* P = g1_pistes(); for (int i = 0; i < g1_pistes_count(); ++i) { const float* p = P + i * G1_STRIDE_PISTE; const float dx = p[0] - J[0], dz = p[1] - J[2]; if (std::hypot(dx, dz) > PORTEE) continue; const ImVec2 q = ecran(dx, dz); const int a = int(255 * std::max(0.25f, 1 - p[6] / 60));   // contacts : ce que l'on croit, pas ce qui est
    if (p[3] < 2) { L->AddCircle(q, std::max(4.f, p[2] * ech), IM_COL32(242, 194, 48, a), 20, 1.5f); L->AddText({q.x - 3, q.y - 7}, IM_COL32(242, 194, 48, a), "?"); }
    else { const ImU32 c = (teinte(int(p[4])) & 0x00ffffffu) | (ImU32(a) << 24); L->AddCircleFilled(q, 3.5f, c); if (p[6] > 0) L->AddCircle(q, std::max(4.f, p[2] * ech), c, 20, 1); } }
  L->AddCircle({cx, cy}, rayon, IM_COL32(20, 24, 28, 230), 64, 3); const ImVec2 nord = ecran(0, -PORTEE); L->AddText({nord.x - 4, nord.y - 7}, IM_COL32(255, 255, 255, 255), "N");
  L->AddTriangleFilled({cx, cy - 8}, {cx + 5, cy + 6}, {cx - 5, cy + 6}, IM_COL32(242, 194, 48, 255));
}

std::string nomDivision(const float* d) { static const char* const B[7] = {"infanterie", "mécanisée", "chars", "aviation", "marine", "artillerie", "convoi"}; const int b = std::clamp(int(d[3]), 0, 6); return std::string(B[b]) + (d[13] >= 0 ? " " + std::to_string(int(d[13]) + 1) : b == 6 ? " " + std::to_string(int(d[0])) : ""); }
std::string etatDivision(const float* d) {
  char t[160]; const int b = int(d[3]); if (b == 5) { std::snprintf(t, sizeof t, "%.0f tirs, munitions %.0f %%", d[6], d[11] * 100); return t; }
  static const char* const E[4] = {"à l'arrêt", "en marche", "au contact", "bloquée"}; std::string r = E[std::clamp(int(d[5]), 0, 3)]; if (b == 6 && int(d[5]) == 3) r = "bloqué"; if (d[14] > 1) { if (d[16] < 5400) std::snprintf(t, sizeof t, ", encore %.0f min", std::ceil(d[16] / 60)); else std::snprintf(t, sizeof t, ", encore %.1f h", d[16] / 3600); r += t; }
  if (b == 0) { std::snprintf(t, sizeof t, " · ravit. %.0f %% · munitions %.0f %% · moral %.0f %%", d[9] * 100, d[11] * 100, d[12] * 100); r += t; } return r;
}
int Theatre::divisionSous(float x, float y) const { int r = 0; float best = 18; for (const Pion& p : pions_) { const float d = std::hypot(p.x - x, p.y - y); if (d < best) { best = d; r = p.id; } } return r; }
void Theatre::dessiner(const float* m, float W, float H, float (*sol)(float, float, const void*), const void* ctx) {
  const float *E = g1_etat(), T = g1_terrain_taille(), cell = g1_terrain_cellule(); const int n = g1_terrain_n(), nf = g1_factions_count(), fj = int(E[16]); const unsigned char* C = g1_secteurs_carte(); ImDrawList* L = ImGui::GetBackgroundDrawList(); if (!C) return;
  const auto ecran = [&](float x, float z, ImVec2& r) { const float y = sol(x, z, ctx) + 2, w = x * m[3] + y * m[7] + z * m[11] + m[15]; if (w <= 0.01f) return false; r = {((x * m[0] + y * m[4] + z * m[8] + m[12]) / w * 0.5f + 0.5f) * W, (0.5f - (x * m[1] + y * m[5] + z * m[9] + m[13]) / w * 0.5f) * H}; return r.x > -200 && r.y > -200 && r.x < W + 200 && r.y < H + 200; };
  if (carte_ != C) { carte_ = C; bords_.clear(); const auto ajouter = [&](int i0, int j0, int i1, int j1) { for (int v : {i0, j0, i1, j1}) bords_.push_back(float(v) * cell - T / 2); };
    for (int j = 0; j < n; ++j) for (int i = 0; i < n; ++i) { if (i + 1 < n && C[j * n + i] != C[j * n + i + 1]) ajouter(i + 1, j, i + 1, j + 1); if (j + 1 < n && C[j * n + i] != C[(j + 1) * n + i]) ajouter(i, j + 1, i + 1, j + 1); } }
  for (size_t k = 0; k + 3 < bords_.size(); k += 4) { ImVec2 a, b; if (ecran(bords_[k] - E[8], bords_[k + 1] - E[9], a) && ecran(bords_[k + 2] - E[8], bords_[k + 3] - E[9], b)) L->AddLine(a, b, IM_COL32(245, 240, 225, 150), 1.5f); }
  const float* F = g1_factions(); const auto teinte = [&](int f, int a) { const uint32_t v = f >= 0 && f < nf ? uint32_t(F[f * G1_STRIDE_FACTION + 22]) : 0x999999u; return IM_COL32((v >> 16) & 255, (v >> 8) & 255, v & 255, a); };
  const auto cercle = [&](float x, float z, float r, ImU32 c, float ep) { ImVec2 P[33]; int k = 0; for (int i = 0; i <= 32; ++i) if (ecran(x + r * std::cos(float(i) * 0.19635f), z + r * std::sin(float(i) * 0.19635f), P[k])) ++k; if (k > 1) L->AddPolyline(P, k, c, 0, ep); };
  const float* Z = g1_zones(); for (int i = 0; i < g1_zones_count(); ++i) { const float* z = Z + i * G1_STRIDE_ZONE; cercle(z[0], z[1], z[2], z[3] >= 3 ? IM_COL32(170, 220, 60, 230) : IM_COL32(235, 70, 50, 240), 2.5f); ImVec2 p; if (ecran(z[0], z[1], p)) { char t[64]; std::snprintf(t, sizeof t, z[3] >= 3 ? "retombées, %.0f h" : "impact dans %.0f s", z[4]); L->AddText({p.x + 6, p.y - 7}, IM_COL32(255, 255, 255, 255), t); } }
  const float* P = g1_pistes(); for (int i = 0; i < g1_pistes_count(); ++i) { const float* q = P + i * G1_STRIDE_PISTE; const int a = int(255 * std::max(0.3f, 1 - q[6] / 60)); ImVec2 p; if (!ecran(q[0], q[1], p)) continue; const bool vu = q[3] >= 2; const ImU32 c = vu ? teinte(int(q[4]), a) : IM_COL32(242, 194, 48, a);
    if (!vu || q[6] > 0) cercle(q[0], q[1], q[2], c, 1.5f); L->AddQuadFilled({p.x, p.y - 8}, {p.x + 8, p.y}, {p.x, p.y + 8}, {p.x - 8, p.y}, c); L->AddQuad({p.x, p.y - 8}, {p.x + 8, p.y}, {p.x, p.y + 8}, {p.x - 8, p.y}, IM_COL32(15, 15, 15, a)); const std::string t = vu ? std::to_string(int(q[5])) : "?"; L->AddText({p.x - 3.5f * float(t.size()), p.y - 7}, IM_COL32(15, 15, 15, a), t.c_str()); }
  const float* B = g1_ponts(); for (int i = 0; i < g1_ponts_count(); ++i) { const float* q = B + i * G1_STRIDE_PONT; ImVec2 p; if (q[2] < 2 || !ecran(q[0], q[1], p)) continue;   // pont coupé : croix rouge, et l'avancement
    for (float s : {-1.f, 1.f}) L->AddLine({p.x - 9, p.y - 9 * s}, {p.x + 9, p.y + 9 * s}, IM_COL32(235, 70, 50, 255), 3); const std::string t = etatPont(i); L->AddText({p.x + 13, p.y - 7 + (q[8] > 0 ? 14.f : 0.f)}, IM_COL32(255, 255, 255, 255), t.c_str()); }
  // divisions : tracé avec ses étapes, puis le pion (croix : infanterie ; point : artillerie ; barre : ravitaillement)
  pions_.clear(); const int nd = g1_divisions_count(); const std::vector<float> D(g1_divisions(), g1_divisions() + size_t(nd) * G1_STRIDE_DIVISION);
  for (int i = 0; i < nd; ++i) { const float* q = &D[size_t(i) * G1_STRIDE_DIVISION]; const bool vu = int(q[0]) == choix; if (int(q[4]) != fj) continue; int n = 0; const float* I = g1_itineraire(int(q[0]), &n); if (!vu && (int(q[3]) != 0 || !n)) continue; ImVec2 a, b; bool ok = ecran(q[1], q[2], a); const ImU32 c = q[5] >= 3 ? IM_COL32(235, 70, 50, 230) : q[17] > 0 ? IM_COL32(255, 150, 60, 230) : IM_COL32(255, 235, 120, vu ? 240 : 130);
    float duree = 0; for (int k = 0; k < n; ++k) { duree += I[k * 4 + 2]; const bool o2 = ecran(I[k * 4], I[k * 4 + 1], b); if (ok && o2) L->AddLine(a, b, c, vu ? 3.f : 1.5f); if (o2 && I[k * 4 + 3] > 0) L->AddCircleFilled(b, vu ? 5.f : 3.f, c); a = b; ok = o2; }
    if (vu && n && ok) { char t[40]; if (q[16] < 5400) std::snprintf(t, sizeof t, "%.0f min", std::ceil(q[16] / 60)); else std::snprintf(t, sizeof t, "%.1f h", q[16] / 3600); L->AddText({a.x + 9, a.y - 7}, IM_COL32(255, 255, 255, 255), t); } }
  for (int i = 0; i < nd; ++i) { const float* q = &D[size_t(i) * G1_STRIDE_DIVISION]; ImVec2 p; if (!ecran(q[1], q[2], p)) continue; if (int(q[3]) == 5) p.y -= 24; const float w = 12, h = 8; const ImU32 noir = IM_COL32(15, 15, 15, 255); L->AddRectFilled({p.x - w, p.y - h}, {p.x + w, p.y + h}, teinte(int(q[4]), 235)); L->AddRect({p.x - w, p.y - h}, {p.x + w, p.y + h}, int(q[0]) == choix ? IM_COL32(255, 235, 120, 255) : noir, 0, 0, int(q[0]) == choix ? 3.f : 1.5f);
    if (int(q[3]) == 0) { L->AddLine({p.x - w, p.y - h}, {p.x + w, p.y + h}, noir, 1.5f); L->AddLine({p.x - w, p.y + h}, {p.x + w, p.y - h}, noir, 1.5f); } else if (int(q[3]) == 5) L->AddCircleFilled(p, 3.5f, noir); else L->AddLine({p.x - w, p.y + 4}, {p.x + w, p.y + 4}, noir, 2);
    if (int(q[4]) == fj) pions_.push_back({int(q[0]), p.x, p.y}); }
  const float* S = g1_secteurs(); const unsigned char* Tr = g1_traites();
  for (int i = 0; i < g1_secteurs_count(); ++i) { const float* q = S + i * G1_STRIDE_SECTEUR; ImVec2 p; if (!ecran(q[0], q[1], p)) continue; const int f = int(q[2]); const bool nous = f == fj || (f >= 0 && (Tr[fj * nf + f] & 1)); char t[96];
    if (nous) std::snprintf(t, sizeof t, "%d : moral %.0f %%, ravit. %.0f %%", i + 1, q[4] * 100, q[5] * 100); else std::snprintf(t, sizeof t, "%d : moral %.0f %%", i + 1, q[4] * 100);   // le ravitaillement adverse n'est pas connu
    const ImVec2 d = ImGui::CalcTextSize(t); const float x = p.x - d.x / 2, y = p.y + 14; L->AddRectFilled({x - 5, y - 3}, {x + d.x + 5, y + d.y + 5}, IM_COL32(18, 20, 24, 205), 3); L->AddRectFilled({x - 5, y + d.y + 2}, {x - 5 + (d.x + 10) * q[4], y + d.y + 5}, teinte(f, 255)); const bool alerte = q[8] > 0 || (nous && q[9] <= 0); L->AddText({x, y}, alerte ? IM_COL32(255, 120, 90, 255) : q[7] > 0 ? IM_COL32(255, 215, 90, 255) : IM_COL32(240, 240, 240, 255), t); }
}

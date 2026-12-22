#include "interface.hpp"
#include <g1/api.h>
#include <imgui.h>
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>

const char* const ORDRES[9] = {"objectif de l'état-major", "tenir", "fixer par le feu", "déborder par la gauche", "déborder par la droite", "avancer", "se replier", "nettoyer", "me suivre"};

using nlohmann::json;
static std::string texteDe(const json& e, const char* k) { const auto i = e.find(k); return i == e.end() ? "" : i->is_string() ? i->get<std::string>() : i->dump(); }
static double nombre(const json& e, const char* k, double d = 0) { const auto i = e.find(k); return i == e.end() ? d : i->is_number() ? i->get<double>() : i->is_boolean() ? double(i->get<bool>()) : d; }
static std::string faction(const json& e, const char* k) { const int f = int(nombre(e, k, -1)); return f >= 0 && f < g1_factions_count() ? g1_faction_nom(f) : "?"; }
static std::string escouade(int id) {   // même numéro que dans le panneau « Escouades »
  const float* q = g1_escouades(); for (int k = 0; k < g1_escouades_count(); ++k) if (int(q[k * G1_STRIDE_ESCOUADE]) == id) return "Escouade " + std::to_string(k + 1);
  return "";
}

static std::string phrase(const std::string& t, const json& e, bool& grave) {
  static const char* ROLES[11] = {"Résidentiel", "Hôpital", "Usine", "Pont", "QG", "Avant-poste", "Mine", "Radio", "Banque", "Ruine", "Stade"};
  static const char* ACTES[6] = {"", "I", "II", "III", "IV", "V"};
  if (t == "capture") return std::string(ROLES[std::clamp(int(nombre(e, "role")), 0, 10)]) + " : prise par " + faction(e, "par");
  if (t == "pont_coupe") return "Pont détruit : itinéraires recalculés";
  if (t == "convoi_detruit") return "Convoi détruit : " + faction(e, "faction");
  if (t == "convoi_bloque") return "Convoi bloqué : plus aucun itinéraire";
  if (t == "convoi_arrive") return "Convoi livré (" + texteDe(e, "quantite") + ")";
  if (t == "crime_de_guerre") { grave = true; return "CRIME DE GUERRE, " + faction(e, "faction") + " : sanctions internationales" + (nombre(e, "mandat_arret") > 0 ? ", mandat d'arrêt contre vous" : ""); }
  if (t == "guerre") { grave = true; return faction(e, "agresseur") + " déclare la guerre à " + faction(e, "cible"); }
  if (t == "insurrection") { grave = true; return "Insurrection sur le territoire de " + faction(e, "faction"); }
  if (t == "fmi") return "FMI : prêt d'urgence à " + faction(e, "faction") + " contre rigueur budgétaire";
  if (t == "sanctions") return "Embargo ONU contre " + faction(e, "faction") + " (" + texteDe(e, "raison") + ")";
  if (t == "acte") return std::string("Acte ") + ACTES[std::clamp(int(nombre(e, "acte")), 0, 5)];
  if (t == "statut") return "Vous êtes désormais Commandant : commande stratégique débloquée";
  if (t == "identite_revelee") { grave = true; return "Identité révélée !"; }
  if (t == "enrayement") return "Arme enrayée : R pour dégager";
  if (t == "ralenti") return "Retour au temps réel : " + texteDe(e, "raison");
  if (t == "refus") return "Refusé : " + texteDe(e, "raison");
  if (t == "traite") return std::string(nombre(e, "accord") > 0 ? "Traité signé : " : "Traité rejeté : ") + texteDe(e, "texte");
  if (t == "terraformation") return "Terrassement de " + texteDe(e, "volume_m3") + " m³, coût " + texteDe(e, "cout") + ", " + texteDe(e, "ressources_detruites_t") + " t de ressources détruites";
  if (t == "renforts") return "Renforts pour " + faction(e, "faction");
  if (t == "civil_tue") return "Un civil a été tué";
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

std::vector<Evenement> evenements(const std::string& txt) {
  std::vector<Evenement> r; const json J = json::parse(txt, nullptr, false); if (!J.is_array()) return r;
  for (const json& e : J) { if (!e.is_object()) continue; Evenement v; v.type = texteDe(e, "type"); v.texte = v.type == "negociation" ? texteDe(e, "texte") : phrase(v.type, e, v.grave);
    if (v.type == "negociation") { v.de = int(nombre(e, "de", -1)); v.vers = int(nombre(e, "vers", -1)); v.utilite = float(nombre(e, "utilite")); }
    v.x = float(nombre(e, "x")); v.y = float(nombre(e, "y")); v.z = float(nombre(e, "z")); v.r = float(nombre(e, "r")); r.push_back(std::move(v)); }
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
  const float* U = g1_unites(); const int moi = int(E[7]), fj = int(E[16]), n = g1_terrain_n(); const float* inc = g1_heatmap(6), cell = g1_terrain_cellule();
  for (int i = 0; i < g1_unites_count(); ++i) { const float* u = U + i * G1_STRIDE_UNITE; if (i == moi || u[8] == 4) continue; const float dx = u[0] - J[0], dz = u[2] - J[2]; if (dx * dx + dz * dz > PORTEE * PORTEE) continue; const int f = int(u[7]);
    if (f != fj) { const int ci = int((u[0] + E[8] + T / 2) / cell), cj = int((u[2] + E[9] + T / 2) / cell); if (ci < 0 || cj < 0 || ci >= n || cj >= n || inc[cj * n + ci] >= 0.01f) continue; }   // un ennemi non repéré n'est pas montré
    L->AddCircleFilled(ecran(dx, dz), 3, f == fj ? IM_COL32(93, 173, 226, 255) : teinte(f)); }
  L->AddCircle({cx, cy}, rayon, IM_COL32(20, 24, 28, 230), 64, 3); const ImVec2 nord = ecran(0, -PORTEE); L->AddText({nord.x - 4, nord.y - 7}, IM_COL32(255, 255, 255, 255), "N");
  L->AddTriangleFilled({cx, cy - 8}, {cx + 5, cy + 6}, {cx - 5, cy + 6}, IM_COL32(242, 194, 48, 255));
}

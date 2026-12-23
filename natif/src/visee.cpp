#include "visee.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <g1/api.h>
#include <imgui.h>

// Grossissement et champ : valeurs publiées pour PSO-1 (4 ×, 6°) ; les autres DÉCLARÉES d'après l'usage public, faute de notice officielle retrouvée.
static const Lunette LUNETTES[] = {
  {"opt_pso1", "PSO-1", 4, 6, 1, {100, 200, 300, 400, 500, 600, 700, 800, 1000, 0}, "champ et graduations publiés"},
  {"opt_pgo7", "PGO-7V", 2.7f, 13, 0, {0}, "DÉCLARÉ"}, {"opt_suit", "SUIT L2A1 Trilux", 4, 8, 2, {300, 500, 0}, "DÉCLARÉ"}, {"opt_hensoldt", "Hensoldt ZF 4 x 24", 4, 6, 2, {100, 200, 300, 400, 500, 600, 0}, "DÉCLARÉ"},
  {"opt_chasse4x", "Lunette de chasse 4 x 32", 4, 6.5f, 0, {100, 200, 300, 0}, "DÉCLARÉ"}, {"opt_zf39", "ZF39", 4, 6, 1, {100, 200, 300, 400, 500, 600, 700, 800, 0}, "DÉCLARÉ"}};
const Lunette* lunetteDe(const std::string& m) { for (const Lunette& l : LUNETTES) if (m == l.modele) return &l; return nullptr; }
std::vector<std::string> lunettesPour(const std::string& a) {
  if (a == "svd_dragunov" || a == "akm" || a == "pkm") return {"opt_pso1"}; if (a == "rpg7") return {"opt_pgo7"}; if (a == "r1_fal") return {"opt_suit", "opt_hensoldt"}; if (a == "hk_g3a3") return {"opt_hensoldt"};
  if (a == "sks_45" || a == "hunting_bolt_308" || a == "lee_enfield_no4") return {"opt_chasse4x"}; if (a == "kar98k") return {"opt_zf39"}; return {};
}
static constexpr float RAYON = 0.88f, RAD = 0.0174533f;                      // rayon de l'image, en demi-hauteurs d'écran

void Visee::changerLunette(RenduArmes& A, int m) {   // aucune → première admise → suivante → aucune
  if (m < 0) return; const std::string& a = A.modele(m).id; const auto L = lunettesPour(a); if (L.empty()) return; int& k = monte_[a]; k = (k + 1) % int(L.size() + 1); const int o = k ? A.trouver(L[size_t(k - 1)]) : -1; A.monter(m, o); lunette = o >= 0 ? lunetteDe(A.modele(o).id) : nullptr; hausse = 0;
}
void Visee::cran(int s) { if (!lunette) return; int n = 0; while (n < 10 && lunette->hausses[size_t(n)] > 0) ++n; if (n) hausse = std::clamp(hausse + s, 0, n - 1); }
float Visee::metres() const { return lunette ? lunette->hausses[size_t(hausse)] : zeroSimple_; }
float Visee::champVertical(float base) const {
  const float s = ads * ads * (3 - 2 * ads); if (!lunette) return base + ((premiere ? 48.f : 45.f) - base) * s; if (premiere) return ads > 0.8f ? 2 * std::atan(std::tan(lunette->champ * 0.5f * RAD) / RAYON) / RAD : base + (50 - base) * s;   // l'image ronde montre tout le champ de la lunette
  const float but = 2 * std::atan(std::tan(45 * 0.5f * RAD) / std::sqrt(lunette->grossissement)) / RAD; return base + (but - base) * s;                                             // par-dessus l'épaule : la moitié du chemin, en puissance
}

void Visee::maj(float dt, float temps, RenduArmes& A, int m, int arme, bool vise, bool retenir, float vitesse, float stress, float blessure, bool accroupi, bool poing, int tirs, float impulsion) {
  dt = std::min(dt, 0.1f); t_ = temps; active = vise && m >= 0; const std::string id = m >= 0 ? A.modele(m).id : "";
  if (id != arme_) { arme_ = id; hausse = 0; ads = 0; if (m >= 0 && !monte_.count(id)) { const auto L = lunettesPour(id); const int o = A.modele(m).optique; monte_[id] = o >= 0 && !L.empty() ? 1 : 0; } lunette = m >= 0 && A.modele(m).optique >= 0 ? lunetteDe(A.modele(A.modele(m).optique).id) : nullptr; }
  zeroSimple_ = poing ? 25.f : impulsion > 40 ? 0.f : 100.f; const float duree = lunette ? 0.34f : poing ? 0.18f : 0.24f; ads = std::clamp(ads + (active ? dt : -dt * 1.4f) / duree, 0.f, 1.f);
  // souffle : retenu 5 s au plus, l'arme se calme ; à bout, elle bouge davantage. DÉCLARÉ
  souffleRetenu = retenir && active && souffle > 0.02f && ads > 0.6f; souffle = std::clamp(souffle + (souffleRetenu ? -dt / 5 : dt / 4), 0.f, 1.f); vit_ += (vitesse - vit_) * (1 - std::exp(-dt * 6));
  const float but = active ? (accroupi ? 0.9f : 2.2f) * (poing ? 1.8f : 1.f) * (1 + 1.6f * stress + 1.5f * blessure + 1.2f * std::min(3.f, vit_)) * (souffleRetenu ? 0.15f : 1 + 0.8f * (1 - souffle)) : 0.f; amp_ += (but - amp_) * (1 - std::exp(-dt * 5));   // millièmes
  sx_ = (std::sin(t_ * 0.9f) + 0.45f * std::sin(t_ * 2.13f + 1) + 0.12f * std::sin(t_ * 8.7f)) * 0.7f; sy_ = (std::sin(t_ * 1.7f + 0.5f) + 0.35f * std::sin(t_ * 3.1f) + 0.12f * std::sin(t_ * 9.3f + 2)) * 0.7f;
  if (tirs > 0) { const float k = std::clamp(impulsion / 8.f, 0.15f, 1.8f) * (accroupi ? 0.7f : 1.f) * std::min(1.6f, 0.7f + 0.3f * float(tirs)); kickV_ += 0.24f * k; kx_ += (std::fmod(t_ * 7919.f, 2.f) - 1) * 0.0035f * k; recul = 1; }   // impulsion : kg·m/s de la balle
  for (int n = std::max(1, int(std::ceil(dt / 0.008f))), i = 0; i < n; ++i) { kickV_ += (-kick_ * 170 - kickV_ * 21) * dt / float(n); kick_ += kickV_ * dt / float(n); }   // ressort amorti, stable à toute cadence
  kx_ *= std::exp(-dt * 6); recul *= std::exp(-dt * 14); dLacet = (sx_ * amp_) * 1e-3f + kx_; dTangage = (sy_ * amp_) * 1e-3f + kick_;
}

void Visee::parametres(float* v, float aspect, float eb) const {
  const bool l = dansLunette(); v[0] = l ? std::clamp((ads - 0.8f) / 0.2f, 0.02f, 1.f) : 0; v[1] = RAYON; v[2] = aspect; v[3] = ads; v[4] = std::clamp(sx_ * amp_ * 0.012f + kx_ * 6, -0.3f, 0.3f); v[5] = std::clamp(sy_ * amp_ * 0.012f - kick_ * 5 - recul * 0.12f, -0.5f, 0.3f); v[6] = lunette ? float(lunette->verres) : 0; v[7] = l ? eb : 0;
}

void Visee::dessiner(float W, float H, float fov, int arme, bool explosif, float disp) const {
  ImDrawList* D = ImGui::GetBackgroundDrawList(); const float cx = W * 0.5f, cy = H * 0.5f, mil = H * 0.5f / std::tan(fov * 0.5f * RAD) * 1e-3f, R = H * 0.5f * RAYON; const bool dans = dansLunette();
  if (!lunette || (!dans && ads < 0.35f) || (premiere && !dans)) {   // croix dont l'écart est la dispersion vraie du prochain coup ; disparaît quand l'œil est au cran de mire
    if (premiere && ads > 0.5f) return; const float g = std::clamp(disp * 2 * 1e3f * mil, 3.f, H * 0.12f) + 2, l = 7; const ImU32 c = IM_COL32(255, 255, 255, 210), n = IM_COL32(0, 0, 0, 130);
    const auto t = [&](float x0, float y0, float x1, float y1) { D->AddLine({cx + x0, cy + y0}, {cx + x1, cy + y1}, n, 3.5f); D->AddLine({cx + x0, cy + y0}, {cx + x1, cy + y1}, c, 1.5f); }; t(-g - l, 0, -g, 0); t(g, 0, g + l, 0); t(0, g, 0, g + l); if (!explosif) t(0, -g - l, 0, -g); D->AddCircleFilled({cx, cy}, 1.5f, c); return; }
  // réticules gravés, en millièmes (1 m à 1000 m) ; par-dessus l'épaule : les mêmes, estompés, sans l'œilleton
  const float a = dans ? std::clamp((ads - 0.85f) / 0.15f, 0.f, 1.f) : 0.75f * std::clamp((ads - 0.35f) / 0.4f, 0.f, 1.f), e = dans ? 1.4f : 1.2f; const ImU32 noir = dans ? IM_COL32(12, 12, 14, int(235 * a)) : IM_COL32(20, 20, 22, int(220 * a)); const std::string m = lunette->modele;
  const auto T = [&](float x0, float y0, float x1, float y1, float ep = 0) { D->AddLine({cx + x0 * mil, cy - y0 * mil}, {cx + x1 * mil, cy - y1 * mil}, noir, ep > 0 ? ep : e); };   // y vers le haut, millièmes
  const auto chiffre = [&](float x, float y, const char* s, float h = 13) { const ImVec2 q = ImGui::GetFont()->CalcTextSizeA(h, 1e9f, 0, s); D->AddText(ImGui::GetFont(), h, {cx + x * mil - q.x * 0.5f, cy - y * mil - q.y * 0.5f}, noir, s); };
  const auto chevron = [&](float y, float t) { T(-t, y - t * 1.5f, 0, y, e * 1.5f); T(0, y, t, y - t * 1.5f, e * 1.5f); }; const float champ = lunette->champ * 0.5f * 17.4533f, bord = dans ? champ : champ * 0.6f;   // demi-champ en millièmes
  if (m == "opt_pso1") {
    chevron(0, 1.4f); const float z = g1_chute(arme, 1000); for (int k = 0; k < 3; ++k) chevron(-(g1_chute(arme, 1100.f + 100 * float(k)) - z) * 1e3f, 1.0f);   // tambour à 1000 : 1100, 1200, 1300 m, à la balistique du jeu
    for (int k = 2; k <= 10; ++k) for (int s : {-1, 1}) { const float h = k % 5 ? 0.9f : 2.0f; T(float(k * s), -h, float(k * s), 0); } for (int s : {-1, 1}) { T(float(s) * 1.9f, 0, float(s) * 10, 0); chiffre(float(s) * 10, 1.6f, "10"); }
    const float x0 = -24, x1 = -8, y0 = -24; T(x0, y0, x1, y0); float px = 0, py = 0; for (int k = 0; k <= 16; ++k) { const float d = 200 + 50 * float(k), x = x0 + (x1 - x0) * (d - 200) / 800, y = y0 + 1700 / d; if (k) T(px, py, x, y); px = x; py = y; if (k % 4 == 0) { T(x, y, x, y + 0.7f); char s[4]; std::snprintf(s, sizeof s, "%d", int(d / 100)); chiffre(x, y + 2.0f, s, 12); } } chiffre((x0 + x1) * 0.5f, y0 - 1.4f, "1,7", 12);   // télémètre : un homme debout entre les deux lignes
  } else if (m == "opt_pgo7") {
    T(0, 0, 0, -g1_chute(arme, 260) * 1e3f); T(-3, 0, 3, 0); T(0, 0, 0, 3); for (int d = 50; d <= 250; d += 50) { const float y = -g1_chute(arme, float(d)) * 1e3f; if (-y > bord * 0.93f) break; const float l = d % 100 ? 6.f : 30.f; T(-l, y, l, y); if (d % 100 == 0) { char s[4]; std::snprintf(s, sizeof s, "%d", d / 100); chiffre(-l - 5, y, s, 15); } for (int k = 10; k <= 30 && d % 100 == 0; k += 10) for (int s : {-1, 1}) T(float(k * s), y - 2, float(k * s), y + 2); }   // repères de distance à la balistique du jeu : hausse nulle, on place la ligne sur le but
    const float x0 = -70, x1 = -20, y0 = -88; T(x0, y0, x1, y0); float px = 0, py = 0; for (int k = 0; k <= 8; ++k) { const float d = 100 + 50 * float(k), x = x0 + (x1 - x0) * float(k) / 8, y = y0 + 2700 / d; if (k) T(px, py, x, y); px = x; py = y; if (k % 2 == 0) { char s[4]; std::snprintf(s, sizeof s, "%d", int(d / 100)); chiffre(x, y + 4, s, 12); } } chiffre((x0 + x1) * 0.5f, y0 - 4, "2,7", 12);   // télémètre : char de 2,7 m
  } else if (m == "opt_suit") {   // aiguille renversée, pointe éclairée au tritium
    const float l = 1.6f, h = bord; D->AddTriangleFilled({cx - l * mil, cy - h * mil}, {cx + l * mil, cy - h * mil}, {cx, cy}, noir); D->AddTriangleFilled({cx - l * 0.11f * mil, cy - h * 0.11f * mil}, {cx + l * 0.11f * mil, cy - h * 0.11f * mil}, {cx, cy}, IM_COL32(255, 60, 40, int(255 * a)));
  } else if (m == "opt_hensoldt") {
    T(-bord, 0, -0.4f, 0); T(0.4f, 0, bord, 0); T(0, -bord, 0, -0.4f); T(0, 0.4f, 0, bord * 0.35f); for (int k = 1; k <= 25; ++k) for (int s : {-1, 1}) { const float t = k % 5 ? 0.35f : 0.9f; T(float(s * k), -t, float(s * k), t); if (s < 0) T(-t, float(-k), t, float(-k)); }
  } else {   // ZF39 : trois barres et une pointe ; chasse : croisillon à branches épaisses
    const bool zf = m == "opt_zf39"; const float g = zf ? 3.5f : 8.f, ep = (zf ? 1.7f : 1.0f) * mil; T(-bord, 0, -g, 0, ep); T(g, 0, bord, 0, ep); if (zf) { T(0, -bord, 0, -3, ep); D->AddTriangleFilled({cx - ep * 0.5f, cy + 3 * mil}, {cx + ep * 0.5f, cy + 3 * mil}, {cx, cy}, noir); } else { T(0, -bord, 0, -g, ep); T(0, g, 0, bord, ep); T(-g, 0, g, 0); T(0, -g, 0, g); } }
  char s[96]; if (metres() > 0) std::snprintf(s, sizeof s, "%s   hausse %.0f m   (molette)", lunette->nom, metres()); else std::snprintf(s, sizeof s, "%s   placer le repère de distance sur le but", lunette->nom);
  const ImVec2 q = ImGui::CalcTextSize(s); const float y = dans ? cy + R + 8 : H * 0.90f; D->AddText({cx - q.x * 0.5f, std::min(y, H - 40)}, IM_COL32(220, 220, 210, 200), s); const float l = 120; D->AddRectFilled({cx - l * 0.5f, std::min(y, H - 40) + 20}, {cx - l * 0.5f + l * souffle, std::min(y, H - 40) + 23}, souffleRetenu ? IM_COL32(120, 190, 255, 220) : IM_COL32(200, 200, 200, 110));
}

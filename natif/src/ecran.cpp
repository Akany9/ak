#include "ecran.hpp"
#include <algorithm>
#include <cmath>
#include <initializer_list>

static float interp(float t, float a, float b, float d) { const float u = std::clamp(t / d, 0.f, 1.f); return a + (b - a) * u * u * (3 - 2 * u); }   // mêmes bornes et durées que l'Interpol:Float du jeu, mais en S : l'écran ne change pas d'un coup
static float vague(float t, float f, float g) { return std::sin(t * f * 6.2832f + g) * 0.6f + std::sin(t * f * 10.3f + g * 2.7f) * 0.4f; }

static constexpr float DEG = 0.0174533f, UNITE_EXPLOSION = 2.2f * DEG, UNITE_ARME = 9 * DEG;   // DÉCLARÉ : angle d'une amplitude de 1 (le fichier ne donne pas l'unité)
void Ecran::secousse(float d, float debut, float duree, const float* a, float f, float R, float chute) {   // rien au-delà de la portée ; chute 0 : pleine jusqu'au bord
  if (d >= R || duree <= 0) return; const float k = UNITE_EXPLOSION * std::pow(1 - d / R, std::max(0.f, chute)); graine_ = std::fmod(graine_ + 3.7f, 40.f); coups_.push_back({-debut, duree, {a[0] * k, a[1] * k, a[2] * k}, f, graine_}); if (coups_.size() > 24) coups_.erase(coups_.begin());
}
void Ecran::eclat(float d, float face, float debut, float duree, const float* c, float force, float R, const float* courbe, bool file) {
  const float k = R <= 0 ? std::max(0.f, 1 - d / 40) : std::max(0.f, 1 - d / R) * std::clamp(0.35f + 0.65f * face, 0.f, 1.f); if (k < 0.01f) return; float m = 1e-3f; for (int i = 0; i < 13; ++i) m = std::max(m, courbe[i]); Eclat e{-debut, duree, {c[0], c[1], c[2]}, k * std::min(1.f, 0.33f * force), {}, file}; for (int i = 0; i < 13; ++i) e.courbe[i] = std::max(0.f, courbe[i] / m); eclats_.push_back(e); if (eclats_.size() > 12) eclats_.erase(eclats_.begin());
}
void Ecran::tir(wr::handling::Family f, const std::string& id) {   // EXTRAIT : amplitude, fréquence, durée du mode de tir principal
  const auto un = [&](std::initializer_list<const char*> L) { for (const char* q : L) if (id.find(q) != std::string::npos) return true; return false; }; using F = wr::handling::Family; struct S { float a, f, t; };
  const S s = f == F::Launcher ? S{0.1f, 1, 0.55f} : f == F::Pistol ? S{0.02f, 25, 0.2f} : un({"spas", "remington", "ithaca", "mossberg", "pompe", "browning_auto"}) ? S{0.03f, 2.5f, 0.5f} : un({"mosin", "svd", "kar98", "l42", "dragunov", "enfield"}) ? S{0.1f, 6, 0.5f} : un({"pkm", "m60", "mg", "dp28", "rpk", "rpd", "fn_mag", "minimi", "bar_"}) ? S{0.01f, 1, 0.35f} : S{0.02f, 25, 0.2f};   // rpg_primary, assault_rifle, shotgun_secondary, sniper_rifle, machinegun
  const float k = s.a * UNITE_ARME; graine_ = std::fmod(graine_ + 3.7f, 40.f); coups_.push_back({0, s.t, {k, k, k}, s.f, graine_}); if (coups_.size() > 24) coups_.erase(coups_.begin());
}
void Ecran::maj(float dt, float temps, float pv, float vitesse, bool premiere, float lacet, float tangage, float fov, float ads) {
  dt = std::min(dt, 0.1f); temps_ = temps; for (float& t : t_) t += dt;
  if (pv_ >= 0 && pv < pv_ - 0.5f) { t_[BLESSURE] = 0; k_[BLESSURE] = std::clamp((pv_ - pv) / 40, 0.25f, 1.f); } if (pv <= 0 && pv_ > 0) { t_[MORT] = 0; k_[MORT] = 1; } if (pv > 0) k_[MORT] = 0; pv_ = pv;
  // filé : ce que la caméra a tourné, en fraction d'écran, à obturation 1/50 s (caméscope) ou 1/100 s
  if (neuf_) { lacet_ = lacet; tang_ = tangage; neuf_ = false; } float dl = std::remainder(lacet - lacet_, 6.2831853f), dt2 = tangage - tang_; lacet_ = lacet; tang_ = tangage; const float ob = style == CAMESCOPE ? 0.02f : 0.01f, h = std::max(0.05f, fov * 0.0174533f), g = dt > 1e-4f && style != NET ? ob / dt / h : 0; fx_ = std::clamp(dl * g * 0.6f, -0.05f, 0.05f); fy_ = std::clamp(dt2 * g, -0.05f, 0.05f);
  sprint_ += (std::clamp((vitesse - 4.2f) / 2, 0.f, 1.f) - sprint_) * (1 - std::exp(-dt * 4));
  float a = 0, b = 0, c = 0, y = 0;
  for (Coup& k : coups_) { k.t += dt; if (k.t < 0 || k.t > k.duree) continue; const float e = 1 - k.t / k.duree; const auto onde = [&](float p) { return k.f < 3 ? std::sin(6.2832f * k.f * k.t) * std::cos(k.phase * 1.7f + p) : vague(k.t, k.f, k.phase + p); }; b += k.a[0] * e * (k.f < 3 ? std::fabs(onde(0)) + 0.4f * std::sin(6.2832f * k.f * k.t) : onde(0)); a += k.a[1] * e * onde(1.9f); c += k.a[2] * e * onde(4.1f); y += 0.6f * k.a[0] * e * onde(2.6f); }   // basse fréquence : une seule poussée ; haute : un tremblement
  std::erase_if(coups_, [](const Coup& k) { return k.t > k.duree; }); lueur_ = file_ = 0; for (Eclat& e : eclats_) { e.t += dt; if (e.t < 0) continue; const float u = std::min(1.f, e.t / e.duree) * 12; const int i = std::min(11, int(u)); const float v = e.k * (e.courbe[i] + (e.courbe[i + 1] - e.courbe[i]) * (u - float(i))) * (e.duree > 0 && e.t > e.duree * 0.8f ? std::max(0.f, (e.duree - e.t) / (e.duree * 0.2f)) : 1.f); if (e.c[0] > 0.9f && v > lueur_) { lueur_ = v; vert_ = e.c[1]; } if (e.file) file_ = std::max(file_, v); } std::erase_if(eclats_, [](const Eclat& e) { return e.t > e.duree; });
  // pas : la caméra portée sur le corps cogne à chaque appui ; l'œil, lui, compense presque tout
  pas_ += dt * std::min(vitesse, 7.f) / 0.78f; const float m = std::min(1.f, vitesse / 5) * (1 - 0.8f * ads), por = premiere ? (style == CAMESCOPE ? 1.f : 0.35f) : style == CAMESCOPE ? 0.5f : 0.f, appui = std::pow(std::fabs(std::sin(pas_ * 3.14159f)), 0.6f);
  y += (appui - 0.6f) * 0.045f * m * por; c += std::sin(pas_ * 3.14159f) * 1.3f * DEG * m * por; a += std::sin(pas_ * 3.14159f) * 0.5f * DEG * m * por; b += (appui - 0.6f) * 0.7f * DEG * m * por;
  if (style == CAMESCOPE) { a += vague(temps, 0.35f, 1) * 0.22f * DEG * (1 - ads); b += vague(temps, 0.45f, 3) * 0.18f * DEG * (1 - ads); c += vague(temps, 0.23f, 5) * 0.5f * DEG * (1 - ads); }
  dLacet = a; dTangage = b; roulis = c; dy = y;
}
void Ecran::parametres(float* v, const float* s) const {
  const float tb = t_[BLESSURE], kb = k_[BLESSURE], tm = t_[MORT], mort = k_[MORT]; float lum = 1, sat = 1, rad = tb < 6 ? interp(tb, 1, 0, 6) * kb * 0.8f : 0, rouge = tb < 4 ? interp(tb, 0.5f, 0, 4) * kb : 0;
  if (mort > 0) { rad = std::max(rad, interp(tm, 0, 1, 4)); sat = interp(tm, 1, 0.05f, 4); if (tm > 2) { rouge = std::max(rouge, interp(tm - 2, 0, 0.7f, 8)); lum *= interp(tm - 2, 1, 0.35f, 5); } }
  const float r[20] = {float(style), temps_, 0, 0, std::min(1.f, rad + file_ * 0.45f + (style ? sprint_ * 0.30f : 0)), 0, 0, rouge, fx_, fy_, sat, lum, s[0], s[1], s[2], lueur_ * 0.5f, tb < 6 && rad > 0 ? 0.6f : 1.f, graine_, lueur_, vert_}; std::copy(r, r + 20, v);
}

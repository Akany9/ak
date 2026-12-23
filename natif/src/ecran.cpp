#include "ecran.hpp"
#include <algorithm>
#include <cmath>
#include <initializer_list>

static float interp(float t, float a, float b, float d) { return t < 0 || t > d ? (t > d ? b : a) : a + (b - a) * t / d; }   // Interpol:Float du jeu : linéaire
static float vague(float t, float f, float g) { return std::sin(t * f * 6.2832f + g) * 0.6f + std::sin(t * f * 10.3f + g * 2.7f) * 0.4f; }

void Ecran::explosion(float d, float r) {   // les effets d'origine valent pour un homme dans le rayon ; au-delà ils s'éteignent avec la distance
  const float k = std::clamp(1.6f - 0.6f * d / std::max(1.f, r), 0.f, 1.f), loin = std::clamp(1 - d / (r * 14), 0.f, 1.f); const float f = std::max(k, loin * loin * 0.18f); if (f > 0.01f && f >= k_[CHOC] * std::max(0.f, 1 - t_[CHOC] / 0.8f)) { t_[CHOC] = 0; k_[CHOC] = f; }
  if (k > 0.45f) { t_[TERRE] = 0; k_[TERRE] = std::min(1.f, k * 1.2f); graine_ = std::fmod(graine_ + 3.7f, 40.f); } eclat_ = std::max(eclat_, f);
}
void Ecran::maj(float dt, float temps, float pv, float vitesse, bool premiere, float lacet, float tangage, float fov, float ads) {
  dt = std::min(dt, 0.1f); temps_ = temps; for (float& t : t_) t += dt;
  if (pv_ >= 0 && pv < pv_ - 0.5f) { t_[BLESSURE] = 0; k_[BLESSURE] = std::clamp((pv_ - pv) / 40, 0.25f, 1.f); } if (pv <= 0 && pv_ > 0) { t_[MORT] = 0; k_[MORT] = 1; } if (pv > 0) k_[MORT] = 0; pv_ = pv; eclat_ *= std::exp(-dt * 7);
  // filé : ce que la caméra a tourné, en fraction d'écran, à obturation 1/50 s (caméscope) ou 1/100 s
  if (neuf_) { lacet_ = lacet; tang_ = tangage; neuf_ = false; } float dl = std::remainder(lacet - lacet_, 6.2831853f), dt2 = tangage - tang_; lacet_ = lacet; tang_ = tangage; const float ob = style == CAMESCOPE ? 0.02f : 0.01f, h = std::max(0.05f, fov * 0.0174533f), g = dt > 1e-4f && style != NET ? ob / dt / h : 0; fx_ = std::clamp(dl * g * 0.6f, -0.05f, 0.05f); fy_ = std::clamp(dt2 * g, -0.05f, 0.05f);
  sprint_ += (std::clamp((vitesse - 4.2f) / 2, 0.f, 1.f) - sprint_) * (1 - std::exp(-dt * 4));
  float a = 0, b = 0, c = 0, y = 0; const float DEG = 0.0174533f;
  if (t_[CHOC] < 0.8f) { const float k = k_[CHOC] * (1 - t_[CHOC] / 0.8f); a += 3 * DEG * k * vague(t_[CHOC], 10, 0.3f); b += 3 * DEG * k * vague(t_[CHOC], 10, 1.9f); c += 3 * DEG * k * vague(t_[CHOC], 10, 4.1f); y += 0.10f * k * vague(t_[CHOC], 10, 2.6f); }   // ViewShake 3°, 10 Hz, 0,8 s ; décalage ramené de 0,3 à 0,1 m : l'œil traverserait le sol
  if (t_[TERRE] < 1.3f) { const float k = k_[TERRE] * (1 - t_[TERRE] / 1.3f); a += 2 * DEG * k * vague(t_[TERRE], 20, 5); b += 2 * DEG * k * vague(t_[TERRE], 20, 0.8f); }
  if (t_[ROQUETTE] < 0.5f) { const float k = 1 - t_[ROQUETTE] / 0.5f; b += 1.2f * DEG * k * vague(t_[ROQUETTE], 14, 0); c += 0.8f * DEG * k * vague(t_[ROQUETTE], 14, 2); }
  // pas : la caméra portée sur le corps cogne à chaque appui ; l'œil, lui, compense presque tout
  pas_ += dt * std::min(vitesse, 7.f) / 0.78f; const float m = std::min(1.f, vitesse / 5) * (1 - 0.8f * ads), por = premiere ? (style == CAMESCOPE ? 1.f : 0.35f) : style == CAMESCOPE ? 0.5f : 0.f, appui = std::pow(std::fabs(std::sin(pas_ * 3.14159f)), 0.6f);
  y += (appui - 0.6f) * 0.045f * m * por; c += std::sin(pas_ * 3.14159f) * 1.3f * DEG * m * por; a += std::sin(pas_ * 3.14159f) * 0.5f * DEG * m * por; b += (appui - 0.6f) * 0.7f * DEG * m * por;
  if (style == CAMESCOPE) { a += vague(temps, 0.35f, 1) * 0.22f * DEG * (1 - ads); b += vague(temps, 0.45f, 3) * 0.18f * DEG * (1 - ads); c += vague(temps, 0.23f, 5) * 0.5f * DEG * (1 - ads); }
  dLacet = a; dTangage = b; roulis = c; dy = y;
}
void Ecran::parametres(float* v, const float* s) const {
  const float tc = t_[CHOC], kc = k_[CHOC], tt = t_[TERRE], kt = k_[TERRE], tb = t_[BLESSURE], kb = k_[BLESSURE], tm = t_[MORT], mort = k_[MORT];
  float f = 0; if (tc < 4) f = interp(tc, 0.5f, 0, 4) * kc; if (t_[ROQUETTE] < 1.6f) f = std::max(f, interp(t_[ROQUETTE], 0.25f, 0, 1.6f)); const float net = tc > 1.9f && tc < 3.0f ? (interp(tc - 1.9f, 3, 1, 1.1f) - 1) * kc * 0.6f : 0;
  float noir = tc < 0.1f ? std::min(1.f, tc / 0.02f) : 1 - interp(tc - 0.1f, 0, 1, 0.6f); noir *= std::max(0.f, kc - 0.5f) * 2 * 0.85f; float lum = tt < 0.5f ? 1 - (1 - interp(tt, 0.2f, 1, 0.5f)) * kt * 0.8f : 1, sat = 1, rad = tb < 6 ? interp(tb, 1, 0, 6) * kb * 0.8f : 0, rouge = tb < 4 ? interp(tb, 0.5f, 0, 4) * kb : 0;
  const float terre = tt < 3.2f ? kt * std::min(1.f, tt / 0.05f) : tt < 6.2f ? kt * (1 - (tt - 3.2f) / 3) : 0; if (mort > 0) { rad = std::max(rad, interp(tm, 0, 1, 4)); sat = interp(tm, 1, 0.05f, 4); if (tm > 2) { rouge = std::max(rouge, interp(tm - 2, 0, 0.7f, 8)); lum *= interp(tm - 2, 1, 0.35f, 5); } }
  const float r[20] = {float(style), temps_, f, net, std::min(1.f, rad + (style ? sprint_ * 0.30f : 0)), std::clamp(noir, 0.f, 1.f), terre, rouge, fx_, fy_, sat, lum, s[0], s[1], s[2], eclat_, tb < 6 && rad > 0 ? 0.6f : 1.f, graine_, 0, 0}; std::copy(r, r + 20, v);
}

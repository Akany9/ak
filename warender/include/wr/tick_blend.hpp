// tick_blend : le jeu avance par pas fixes (20 par seconde), l'écran en montre 60 ou plus. L'état affiché va de l'avant-dernier pas au dernier par une courbe qui entre à la vitesse où la précédente est sortie : ni saut, ni à-coup, un pas de retard. En ligne droite, la vitesse cassait vingt fois par seconde.
#pragma once
#include <cmath>
#include <span>
#include <vector>

namespace wr::anim {
// Du pas a au pas b, en venant de p : part à la vitesse a − p, arrive à b − a. Un arrêt sec (mur) ne dépasse pas : au-delà de `doux`, la vitesse d'entrée est ramenée dans le sens du trajet.
[[nodiscard]] inline float courbePas(float p, float a, float b, float t, float doux = 0.06f) noexcept {
  const float d = b - a; float m = a - p; if (std::fabs(m - d) > doux) m = m * d <= 0 ? 0.f : std::fabs(m) > 3 * std::fabs(d) ? 3 * d : m; const float u = t * t * (3 - 2 * t), r = 1 - t; return a + d * u + m * (t * r * r) - d * (t * t * r);
}
// Rejoint x en 1/taux seconde, x allant de x0 à x1 pendant l'image : solution exacte, le retard ne dépend plus de la durée de l'image. Avec la seule position d'arrivée, une image longue rattrapait plus qu'une courte et le corps tremblait.
[[nodiscard]] inline float suivre(float y, float x0, float x1, float dt, float taux) noexcept { if (dt <= 1e-5f) return y; const float r = (x1 - x0) / (dt * taux); return x1 - r + (y - x0 + r) * std::exp(-dt * taux); }
// Une place suivie à part (véhicule, débris), sur l'horloge du cœur : ce qu'on voit ne dépend que de l'instant montré, pas du nombre ni de la durée des images. Jusqu'à 8 grandeurs ; `quat` : rang d'un quaternion, −1 : aucun.
struct CourbePas {
  float brut[8] = {}, vue[8] = {};
  void poser(const float* x, int n, int tick) noexcept { for (int k = 0; k < n; ++k) p_[k] = a_[k] = b_[k] = vue[k] = brut[k] = x[k]; tick_ = tick; ecart_ = avant_ = 1; }
  const float* voir(const float* x, int n, int tick, float part, int quat = -1, float doux = 0.25f) noexcept {
    if (tick_ < 0 || tick < tick_) poser(x, n, tick);
    if (tick != tick_) { float s = 0; if (quat >= 0) for (int k = quat; k < quat + 4; ++k) s += b_[k] * x[k];
      for (int k = 0; k < n; ++k) { p_[k] = a_[k]; a_[k] = b_[k]; brut[k] = x[k]; b_[k] = quat >= 0 && k >= quat && k < quat + 4 && s < 0 ? -x[k] : x[k]; } avant_ = ecart_; ecart_ = std::fmin(8.f, float(tick - tick_)); tick_ = tick; }
    part = std::fmax(0.f, (ecart_ - 1 + std::fmin(1.f, std::fmax(0.f, part))) / ecart_); const float rythme = ecart_ / avant_; for (int k = 0; k < n; ++k) vue[k] = courbePas(a_[k] - (a_[k] - p_[k]) * rythme, a_[k], b_[k], part, doux);
    if (quat >= 0) { float l = 0; for (int k = quat; k < quat + 4; ++k) l += vue[k] * vue[k]; l = 1 / std::sqrt(std::fmax(1e-9f, l)); for (int k = quat; k < quat + 4; ++k) vue[k] *= l; } return vue;
  }
 private:
  float p_[8] = {}, a_[8] = {}, b_[8] = {}; int tick_ = -1; float ecart_ = 1, avant_ = 1;
};
// La durée d'une image, mesurée, tremble de quelques millisecondes alors que l'écran les montre à intervalle régulier : la moyenne en régime établi, la durée vraie dès qu'une image saute. Rien n'est perdu : l'écart est rendu peu à peu. Le quart, le dixième : DÉCLARÉ.
class Cadence {
 public:
  float image(float dt) noexcept {
    if (moyenne_ <= 0 || std::fabs(dt - moyenne_) > 0.25f * moyenne_) { if (moyenne_ <= 0 || ++hors_ >= 3) { moyenne_ = dt; hors_ = 0; } const float r = std::fmax(0.f, dt + dette_); dette_ += dt - r; return r; }
    hors_ = 0; moyenne_ += (dt - moyenne_) * 0.1f; dette_ += dt - moyenne_; const float rend = dette_ * 0.1f; dette_ -= rend; return moyenne_ + rend;
  }
 private:
  float moyenne_ = 0, dette_ = 0; int hors_ = 0;
};
class TickBlend {
 public:
  // lignes : n lignes de `large` flottants. droites : positions et grandeurs continues ; angles : rad ; colonneId < 0 : la ligne fait foi ; comptes : temps restants et avancements, qui repartent d'un coup. saut : au-delà, m, il a été déplacé, pas marché.
  const float* voir(const float* lignes, int n, int large, int colonneId, int tick, float part, std::span<const int> droites, std::span<const int> angles, std::span<const int> comptes, float saut = 3) {
    if (!lignes || n <= 0) { *this = {}; return lignes; } const size_t t = size_t(n) * size_t(large); part = std::fmin(1.f, std::fmax(0.f, part));
    if (tick != tick_ || b_.size() != t) { if (tick_ < 0 || b_.empty()) { a_.assign(lignes, lignes + t); p_ = a_; } else { p_.swap(a_); a_.swap(b_); } b_.assign(lignes, lignes + t); avant_ = ecart_; ecart_ = tick_ < 0 || tick < tick_ ? 1.f : std::fmin(8.f, float(tick - tick_)); tick_ = tick; }
    part = std::fmax(0.f, (ecart_ - 1 + part) / ecart_); const float rythme = ecart_ / avant_;   // l'écran a sauté des pas (moins de 20 images par seconde) : a est plus vieux, il reste d'autant moins de chemin à montrer
    vue_.assign(lignes, lignes + t);                                          // tout le reste : l'état du moment
    for (int i = 0; i < n; ++i) { const size_t o = size_t(i) * size_t(large); if (o + size_t(large) > a_.size() || (colonneId >= 0 && a_[o + size_t(colonneId)] != lignes[o + size_t(colonneId)])) continue;   // arrivé ou déplacé dans la liste : montré tel quel
      const float *a = &a_[o], *b = &b_[o]; float* v = &vue_[o]; if (std::hypot(a[0] - b[0], a[1] - b[1], a[2] - b[2]) > saut) continue;
      const bool suivi = o + size_t(large) <= p_.size() && (colonneId < 0 || p_[o + size_t(colonneId)] == a[colonneId]) && std::hypot(p_[o] - a[0], p_[o + 1] - a[1], p_[o + 2] - a[2]) <= saut;
      for (int k : droites) v[k] = courbePas(suivi ? a[k] - (a[k] - p_[o + size_t(k)]) * rythme : a[k] * 2 - b[k], a[k], b[k], part);
      for (int k : angles) { const float d = std::remainder(b[k] - a[k], 6.2831853f), m = suivi ? std::remainder(a[k] - p_[o + size_t(k)], 6.2831853f) * rythme : d; v[k] = b[k] - d + courbePas(-m, 0, d, part, 0.35f); }
      for (int k : comptes) if (std::fabs(b[k] - a[k]) < 0.3f) v[k] = a[k] + (b[k] - a[k]) * part; }
    return vue_.data();
  }
 private:
  std::vector<float> p_, a_, b_, vue_;
  int tick_ = -1; float ecart_ = 1, avant_ = 1;
};
}  // namespace wr::anim

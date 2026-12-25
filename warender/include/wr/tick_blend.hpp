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

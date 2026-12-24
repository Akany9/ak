// tick_blend : le jeu avance par pas fixes (20 par seconde), l'écran en montre 60 ou plus. L'état affiché va de l'avant-dernier pas au dernier, en ligne droite : ni saut, ni à-coup, un pas de retard.
#pragma once
#include <cmath>
#include <span>
#include <vector>

namespace wr::anim {
class TickBlend {
 public:
  // lignes : n lignes de `large` flottants. droites : positions et grandeurs continues ; angles : rad ; colonneId < 0 : la ligne fait foi ; comptes : temps restants et avancements, qui repartent d'un coup. saut : au-delà, m, il a été déplacé, pas marché.
  const float* voir(const float* lignes, int n, int large, int colonneId, int tick, float part, std::span<const int> droites, std::span<const int> angles, std::span<const int> comptes, float saut = 3) {
    if (!lignes || n <= 0) { *this = {}; return lignes; } const size_t t = size_t(n) * size_t(large); part = std::fmin(1.f, std::fmax(0.f, part));
    if (tick != tick_ || b_.size() != t) { if (tick_ < 0 || b_.empty()) a_.assign(lignes, lignes + t); else a_.swap(b_); b_.assign(lignes, lignes + t); tick_ = tick; }
    vue_.assign(lignes, lignes + t);                                          // tout le reste : l'état du moment
    for (int i = 0; i < n; ++i) { const size_t o = size_t(i) * size_t(large); if (o + size_t(large) > a_.size() || (colonneId >= 0 && a_[o + size_t(colonneId)] != lignes[o + size_t(colonneId)])) continue;   // arrivé ou déplacé dans la liste : montré tel quel
      const float *a = &a_[o], *b = &b_[o]; float* v = &vue_[o]; if (std::hypot(a[0] - b[0], a[1] - b[1], a[2] - b[2]) > saut) continue;
      for (int k : droites) v[k] = a[k] + (b[k] - a[k]) * part; for (int k : angles) v[k] = b[k] - std::remainder(b[k] - a[k], 6.2831853f) * (1 - part);
      for (int k : comptes) if (std::fabs(b[k] - a[k]) < 0.3f) v[k] = a[k] + (b[k] - a[k]) * part; }
    return vue_.data();
  }
 private:
  std::vector<float> a_, b_, vue_; int tick_ = -1;
};
}  // namespace wr::anim

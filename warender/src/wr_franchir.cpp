#include <wr/wr_anim.hpp>

#include <cmath>
#include <cstdlib>

namespace wr::anim {
int choisirFranchissement(std::span<const Franchissement> F, const Obstacle& o, bool jouables) {
  constexpr int DESCENTE_MIN = 150;                                        // cm, DÉCLARÉ : en dessous, la réception ordinaire suffit
  if (!std::isfinite(o.longueur) || !std::isfinite(o.descente) || o.longueur < 0) return -1;
  const float l = o.longueur * 100, d = o.descente * 100; int best = -1; float cout = 1e9f;
  for (size_t i = 0; i < F.size(); ++i) { const Franchissement& f = F[i];
    if (!f.variante.empty() || (jouables && f.clip < 0) || float(f.obstacleCm) < l - 1) continue;
    if ((d >= DESCENTE_MIN) != (f.descenteCm > 0) || (f.descenteCm > 0 && std::fabs(float(f.descenteCm) - d) > 100)) continue;   // un clip de 3 m couvre 2 à 4 m
    if ((o.allure == 0) != (f.allureEntree == 0)) continue;                // pas d'élan depuis l'arrêt, pas d'arrêt avant l'obstacle
    const float c = float(std::abs(f.allureEntree - o.allure)) * 1000 + (f.allureEntree > 0 && (f.allureSortie == 0) != o.arret ? 500.f : 0.f) + float(f.obstacleCm) - l;
    if (c < cout) { cout = c; best = int(i); } }
  return best;
}
}  // namespace wr::anim

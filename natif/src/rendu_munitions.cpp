#include "rendu_munitions.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include "g1/api.h"

static constexpr float VU_EMPORT = 260, VU_VOL = 900;       // m, DÉCLARÉ
void RenduMunitions::init(const std::string& assets) {
  modeles.init(assets, "munitions/munitions.wrar"); fiches_.resize(size_t(g1_munitions_count()));
  for (size_t i = 0; i < fiches_.size(); ++i) { fiches_[i].modele = modeles.trouver(g1_munition_modele(int(i))); if (const float* f = g1_munition_fiche(int(i))) std::memcpy(fiches_[i].f, f, sizeof fiches_[i].f); }
  static const char* P[3] = {"panier_ub16", "panier_ub32", "panier_matra"}; for (int k = 0; k < 3; ++k) paniers_[k] = modeles.trouver(P[k]);
}
static void repere(float* m, Vec z, Vec p, float roulis = 0) {   // matrice 3 × 4 : nez selon z
  z = unitaire(z); const Vec x0 = unitaire(vect(std::fabs(z.y) < 0.99f ? Vec{0, 1, 0} : Vec{1, 0, 0}, z)), y0 = vect(z, x0); const float c = std::cos(roulis), s = std::sin(roulis); const Vec x = x0 * c + y0 * s, y = y0 * c - x0 * s;
  const float q[12] = {x.x, y.x, z.x, p.x, x.y, y.y, z.y, p.y, x.z, y.z, z.z, p.z}; std::memcpy(m, q, sizeof q);
}
void RenduMunitions::ajouter(const RenduVehicules& V, Effets& effets, const float* oeil, float dt, int planche, const float* vue, const std::function<bool(float, float, float, float)>& visible) {
  modeles.debut(); poses = enVol = 0; if (!modeles.pret()) return; const Vec o{oeil[0], oeil[1], oeil[2]};
  for (int i = 0; i < V.nombre(); ++i) {   // sous les ailes
    const float *v = V.ligne(i), *E = g1_vehicule_emports(i); if (!E || E[0] < 1 || v[18] > 0 || !visible(v[1], v[2], v[3], 9)) continue; const float d = longueur(Vec{v[1], v[2], v[3]} - o); if (d > VU_EMPORT) continue;
    const float w = v[4], x = v[5], y = v[6], z = v[7]; float M[12] = {1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w), v[1], 2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w), v[2], 2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y), v[3]};
    const AspectArme a{1, 0.25f, 0.25f + 0.35f * v[19]}; const auto pose = [&](int modele, int partie, Vec p) { float N[12]; std::memcpy(N, M, sizeof N); const Vec q = point(M, p); N[3] = q.x; N[7] = q.y; N[11] = q.z; modeles.morceau(modele, partie, N, a, d * 0.45f); ++poses; };
    for (int k = 0; k < int(E[0]); ++k) { const float* e = E + 1 + k * 7; if (size_t(e[0]) >= fiches_.size()) continue; const Fiche& F = fiches_[size_t(e[0])]; const int sorte = int(e[1]); const Vec p{e[4], e[5], e[6]}; const float r = F.f[0] * 0.0005f, c = p.x < 0 ? -1.f : 1.f;
      if (sorte >= 4) { const int m = paniers_[std::min(2, sorte - 4)]; if (m < 0) continue; static const float R[3] = {0.186f, 0.267f, 0.226f}; const Vec q = p - Vec{0, R[std::min(2, sorte - 4)] + 0.01f, 0}; pose(m, 0, q); if (e[2] > 0) pose(m, 1, q); }
      else if (F.modele < 0) continue;
      else if (sorte == 2) { for (int j = 0; j < std::min(2, int(e[2])); ++j) pose(F.modele, 0, p + Vec{j ? -0.20f - r * 0.4f : 0.20f + r * 0.4f, -r - 0.05f, 0}); }
      else if (e[2] > 0) pose(F.modele, 0, sorte == 3 ? p + Vec{c * (r + 0.02f), 0, 0} : p - Vec{0, r + (sorte == 0 ? 0.035f : 0.015f), 0}); }
  }
  const float* P = g1_projectiles(); const int n = g1_projectiles_count(); float s = float(n); for (int i = 0; i < n; ++i) s += P[i * G1_STRIDE_PROJECTILE] * float(i % 7 + 1) + P[i * G1_STRIDE_PROJECTILE + 9]; retard_ = s != somme_ ? 0.f : std::min(0.05f, retard_ + dt); somme_ = s;
  for (int i = 0; i < n; ++i) {   // en vol
    const float* p = P + i * G1_STRIDE_PROJECTILE; if (p[8] < 0 || size_t(p[8]) >= fiches_.size()) continue; const Fiche& F = fiches_[size_t(p[8])]; const Vec u{p[3], p[4], p[5]}, q = Vec{p[0], p[1], p[2]} + u * (retard_ - 0.05f); const float age = p[9] + retard_, d = longueur(q - o);
    if (F.f[6] > 0 && age < F.f[6] && d < VU_VOL * 2) effets.moteur(2ull << 40 | uint64_t(i), q, u, F.f[0] * 0.001f, F.f[5] > 0 || F.f[7] > 0); if (F.modele < 0 || d > VU_VOL || F.f[0] < 14 || !visible(q.x, q.y, q.z, 2)) continue;
    float M[12]; const bool ailes = F.f[3] == 6 || F.f[6] > 0; repere(M, u, q, F.f[5] > 0 || F.f[7] > 0 ? 0 : age * (ailes ? 25.f : 90.f)); const AspectArme a{1, F.f[6] > 0 && age < F.f[6] ? 0.8f : 0.45f, 0.2f}; modeles.morceau(F.modele, 0, M, a, d * 0.45f); modeles.morceau(F.modele, 2, M, a, d * 0.45f); ++enVol;   // rayures ou ailettes : il tourne ; pièce 2 : ailettes ouvertes
  }
  if (planche > 0) {   // contrôle visuel : douze modèles par page, chacun ramené à la même longueur, de trois quarts
    const Vec X{vue[0], vue[4], vue[8]}, Y{vue[1], vue[5], vue[9]}, Z{-vue[2], -vue[6], -vue[10]};
    for (int k = 0, i = (planche - 1) * 12; k < 12 && i < modeles.nombre(); ++k, ++i) { const auto& m = modeles.modele(i); float a = 1e9f, b = -1e9f; for (int j = 0; j < 2; ++j) if (m.lod[j][0].ni) { a = std::min(a, m.bas[j].z); b = std::max(b, m.haut[j].z); } const float t = 0.74f / std::max(0.01f, b - a); const Vec c = o + Z * 2.4f + X * ((float(k % 3) - 1) * 0.92f) + Y * ((1.5f - float(k / 3)) * 0.42f);
      const Vec z = unitaire(X + Z * -0.35f), y = unitaire(Y + Z * -0.35f - z * scal(Y + Z * -0.35f, z)), x = vect(y, z), q = c - z * ((a + b) * 0.5f * t); const float M[12] = {x.x * t, y.x * t, z.x * t, q.x, x.y * t, y.y * t, z.y * t, q.y, x.z * t, y.z * t, z.z * t, q.z}; for (int j = 0; j < 3; ++j) if (j < 2 || !m.lod[1][0].ni) modeles.morceau(i, j, M, {1, 0.3f, 0.3f}, 1); } }
}

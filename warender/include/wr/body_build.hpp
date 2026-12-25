// body_build : la carrure d'un corps. De sa taille et de son IMC viennent son poids, sa graisse, ses muscles, et la façon dont il encaisse un choc.
// La taille et le tour de taille sont MESURÉS sur le maillage ; l'habit en est retiré. Graisse : formule de Deurenberg (1991), adulte. Le reste est DÉCLARÉ.
#pragma once
#include <algorithm>
#include <cstdint>

namespace wr::body {
constexpr float REF_KG = 72.f, CLOTH_M = 0.028f, AGE = 26.f;                 // kg : l'homme pour qui les couples musculaires sont donnés ; m : épaisseur d'habit et de ceinturon ; ans
struct Build { float height = 1.75f, bmi = 23.5f, mass = 72.f, gear = 0.f, fat = 0.19f;   // m ; kg/m² ; kg ; kg portés sur le dos ; part de graisse
  [[nodiscard]] constexpr float total() const noexcept { return mass + gear; }
  [[nodiscard]] constexpr float lean() const noexcept { return mass * (1.f - fat); }                                        // kg
  [[nodiscard]] constexpr float strength() const noexcept { return lean() / (REF_KG * 0.81f); }                              // couples musculaires, 1 : l'homme de référence
  [[nodiscard]] constexpr float control() const noexcept { return std::clamp(strength() * REF_KG / total(), 0.55f, 1.25f); }   // ce qu'il se retient : ses muscles pour le poids à retenir. Un homme lourd ou chargé se rattrape moins bien
  [[nodiscard]] constexpr float inertia() const noexcept { return total() / REF_KG; }
  // part de la masse d'un segment : au-delà de 22 d'IMC le poids en plus se met au tronc ; le paquetage sur le buste
  [[nodiscard]] constexpr float segment(float share, bool trunk, bool chest) const noexcept { constexpr float TRUNK = 0.497f; const float extra = std::max(0.f, bmi - 22.f) / bmi * 0.7f, body = mass * (1.f - extra) * share + (trunk ? mass * extra * share / TRUNK : 0.f); return body + (chest ? gear : 0.f); }
};
[[nodiscard]] constexpr Build make(float height, float bmi, float gear = 0.f) noexcept { Build b; b.height = std::clamp(height, 1.4f, 2.1f); b.bmi = std::clamp(bmi, 17.f, 36.f); b.mass = b.bmi * b.height * b.height; b.gear = std::clamp(gear, 0.f, 40.f); b.fat = std::clamp((1.2f * b.bmi + 0.23f * AGE - 16.2f) / 100.f, 0.06f, 0.40f); return b; }
// IMC d'après le tour de taille (droite DÉCLARÉE : 81 cm pour 22, 103 cm pour 30) ; seed : ±1,5, propre à chacun
[[nodiscard]] constexpr float bmi_from_waist(float half_width, float half_depth, uint32_t seed) noexcept { const float a = std::max(0.08f, half_width - CLOTH_M), b = std::max(0.06f, half_depth - CLOTH_M), waist = 100.f * 3.14159265f * (a + b) * 1.01f; return (waist - 20.5f) / 2.75f + (float((seed * 2654435761u >> 8) % 301u) / 100.f - 1.5f); }
// Sans maillage (cœur, tests) : la carrure de chacun d'après son numéro, 1,80 m, IMC 20,5 à 26,5
[[nodiscard]] constexpr Build typical(uint32_t id, float gear = 0.f) noexcept { return make(1.8f, 20.5f + 6.f * float((id * 2654435761u >> 9) % 101u) / 100.f, gear); }
// Ce qu'un coup doit apporter de quantité de mouvement (N·s) pour mettre à terre : le poids, et l'endroit. 1 tête, 2 torse, 3 bras, 4 jambe
[[nodiscard]] constexpr float knockdown(const Build& b, int part, float speed) noexcept { const float zone = part == 1 ? 0.6f : part == 4 ? 0.72f : part == 3 ? 1.6f : 1.f; return b.total() * 1.6f * zone * std::clamp(1.f - speed * 0.09f, 0.55f, 1.f); }   // courir déséquilibre
static_assert(make(1.8f, 22.f).mass > 71.f && make(1.8f, 22.f).mass < 72.f && make(1.75f, 30.f).fat > make(1.75f, 20.f).fat);
static_assert(make(1.75f, 32.f).control() < make(1.75f, 23.f).control() && make(1.75f, 23.f, 25.f).control() < make(1.75f, 23.f).control());
static_assert(knockdown(make(1.75f, 32.f), 2, 0) > knockdown(make(1.75f, 20.f), 2, 0) && knockdown(make(1.75f, 23.f), 4, 0) < knockdown(make(1.75f, 23.f), 2, 0));
}  // namespace wr::body

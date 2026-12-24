#include "rendu_conteneurs.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include "g1/api.h"

static constexpr float VU_M = 220, CONTENU_M = 45;   // distances d'affichage DÉCLARÉES
static void fois(float* r, const float* a, const float* b) { float o[12]; for (int i = 0; i < 3; ++i) for (int j = 0; j < 4; ++j) o[i * 4 + j] = a[i * 4] * b[j] + a[i * 4 + 1] * b[4 + j] + a[i * 4 + 2] * b[8 + j] + (j == 3 ? a[i * 4 + 3] : 0); std::memcpy(r, o, sizeof o); }

void RenduConteneurs::init(const std::string& assets) { modeles.init(assets, "conteneurs/conteneurs.wrar"); for (int i = 0; i < g1_conteneur_modeles(); ++i) cfg_.push_back(modeles.trouver(g1_conteneur_modele_id(i))); }
void RenduConteneurs::ajouter(RenduPersos& persos, const float* oeil, float dt, const std::function<bool(float, float, float, float)>& visible) {
  modeles.debut(); dessines = contenus = 0; if (!modeles.pret()) return; RenduArmes& armes = persos.armes;
  if (!objetsPrets_) { objetsPrets_ = true; for (int i = 0; i < g1_conteneur_objets(); ++i) { Contenu c; const std::string id = g1_conteneur_objet_id(i); if (g1_conteneur_objet_pile(i)) { c.tas[0] = modeles.trouver(id + "_low"); c.tas[1] = modeles.trouver(id + "_half"); c.tas[2] = modeles.trouver(id + "_full"); c.modele = c.tas[2]; } else if ((c.modele = modeles.trouver(id)) < 0) { c.arme = true; c.partie = id == "roquette" ? 1 : 0; c.modele = armes.trouver(id == "roquette" ? "rpg7" : id); } objets_.push_back(c); } }
  const float* C = g1_conteneurs(); const int n = g1_conteneurs_count(); if (suivi_.size() != size_t(n)) suivi_.assign(size_t(n), {}); ++image_;
  for (int i = 0; i < n; ++i) {
    const float* c = C + i * G1_STRIDE_CONTENEUR; if (c[6] == 4 || size_t(c[0]) >= cfg_.size() || cfg_[size_t(c[0])] < 0) continue; const float d = std::hypot(c[1] - oeil[0], c[2] - oeil[1], c[3] - oeil[2]); if (d > VU_M) continue; const float* f = g1_conteneur_fiche(int(c[0])); if (!f || !visible(c[1], c[2], c[3], 0.6f * (f[1] + f[2] + f[3]))) continue;
    // portée : là où l'image montre les bras du porteur, pas là où la simulation le place
    float lieu[4] = {c[1], c[2], c[3], c[4]}; if (const auto t = persos.caisses.find(i); t != persos.caisses.end()) { const auto& m = t->second; lieu[0] = m[3]; lieu[1] = m[7]; lieu[2] = m[11]; lieu[3] = std::atan2(m[2], m[10]); }
    Suivi& v = suivi_[size_t(i)]; if (v.image != image_ - 1) v.t = 1; else if (const bool b = persos.caisses.count(i); v.bras != b || (!b && v.ou != int(c[6]))) { std::copy(v.p, v.p + 4, v.de); v.t = 0; v.pousse = v.bras && !b && c[6] >= 2 && c[6] <= 3; } v.ou = int(c[6]); v.bras = persos.caisses.count(i); v.image = image_;
    if (v.t < 1) { v.t = std::min(1.f, v.t + dt / (v.pousse ? 0.55f : 0.3f)); const float r = 1 - v.t, e = v.pousse ? 1 - r * r * r : v.t * v.t * (3 - 2 * v.t),   // poussée dans un véhicule : elle part vite et freine
      tour = std::remainder(lieu[3] - v.de[3], 6.2831853f); for (int a = 0; a < 3; ++a) lieu[a] = v.de[a] + (lieu[a] - v.de[a]) * e; lieu[3] = v.de[3] + tour * e; } std::copy(lieu, lieu + 4, v.p);
    const float s = std::sin(lieu[3]), k = std::cos(lieu[3]), M[12] = {k, 0, s, lieu[0], 0, 1, 0, lieu[1], -s, 0, k, lieu[2]}; const bool porte = v.bras; const AspectArme A{1, 0.25f, 0.45f, porte}; const int m = cfg_[size_t(c[0])]; ++dessines; modeles.morceau(m, 0, M, A, d);
    const float o = c[5] * c[5] * (3 - 2 * c[5]), a = f[11] * o, q = std::cos(a), w = std::sin(a), t = 1 - q; const Vec u{f[8], f[9], f[10]}, p{f[5], f[6], f[7]}; float R[12] = {t * u.x * u.x + q, t * u.x * u.y - w * u.z, t * u.x * u.z + w * u.y, 0, t * u.x * u.y + w * u.z, t * u.y * u.y + q, t * u.y * u.z - w * u.x, 0, t * u.x * u.z - w * u.y, t * u.y * u.z + w * u.x, t * u.z * u.z + q, 0};
    const Vec e = p - direction(R, p); R[3] = e.x; R[7] = e.y; R[11] = e.z; float X[12]; fois(X, M, R); modeles.morceau(m, 1, X, A, d);
    const float l = std::clamp((o - 0.4f) / 0.6f, 0.f, 1.f), L[12] = {1, 0, 0, f[12] * l, 0, 1, 0, f[13] * l, 0, 0, 1, f[14] * l}; float P[12]; fois(P, M, L); modeles.morceau(m, 2, P, A, d);
    if (c[10] < 0.5f || d > CONTENU_M) continue;                               // fermé ou trop loin : rien dedans n'est envoyé
    for (int j = 0; j < int(f[15]) && j < 6; ++j) { const float *z = c + 12 + j * 5, *b = f + 16 + j * G1_ANCRE; if (z[0] < 0.5f) continue; Vec av{b[3], b[4], b[5]}, ha{b[6], b[7], b[8]}; float ap[3] = {b[9], b[10], b[11]}; const RenduArmes* D = &armes; int mo = -1, partie = 0; bool chargee = z[4] > 0;
      if (z[0] == 1) mo = persos.modeleArme(int(z[1])); else { if (size_t(z[1]) >= objets_.size()) continue; const Contenu& O = objets_[size_t(z[1])]; const float r = z[3] > 0 ? z[2] / z[3] : 1; mo = O.tas[2] >= 0 ? O.tas[r > 0.66f ? 2 : r >= 0.33f ? 1 : 0] : O.modele; partie = O.partie; if (!O.arme) D = &modeles; if (O.partie == 0 && std::fabs(av.y) < 1e-3f && std::fabs(ha.y) < 1e-3f) { av = {0, 0, 1}; ha = {0, 1, 0}; ap[0] = 0; ap[1] = -1; ap[2] = 0; } }   // un objet se pose debout là où une arme se couche
      if (mo < 0) continue; const RenduArmes::Modele& G = D->modele(mo); Vec lo = G.bas[partie], hi = G.haut[partie]; if (z[0] == 1 && (chargee || G.fixe) && G.lod[1][0].ni) { lo = {std::min(lo.x, G.bas[1].x), std::min(lo.y, G.bas[1].y), std::min(lo.z, G.bas[1].z)}; hi = {std::max(hi.x, G.haut[1].x), std::max(hi.y, G.haut[1].y), std::max(hi.z, G.haut[1].z)}; }
      const auto au = [](float g, float x, float y) { return g < -0.5f ? x : g > 0.5f ? y : (x + y) * 0.5f; }; const Vec g{au(ap[0], lo.x, hi.x), ap[1] > 1.5f ? G.p[RenduArmes::BOUCHE].y : au(ap[1], lo.y, hi.y), au(ap[2], lo.z, hi.z)}, x = vect(ha, av), r = Vec{b[0], b[1], b[2]} - (x * g.x + ha * g.y + av * g.z); const float T[12] = {x.x, ha.x, av.x, r.x, x.y, ha.y, av.y, r.y, x.z, ha.z, av.z, r.z};
      float W[12]; fois(W, b[12] > 0 ? P : M, T); ++contenus; const AspectArme B{1, 0.25f, 0.3f, porte && D != &armes}; if (z[0] == 1) armes.ajouter(mo, W, B, d, {chargee ? 0 : 1, 0, nullptr, 1}); else if (D == &armes) armes.morceau(mo, partie, W, B, d); else modeles.morceau(mo, partie, W, B, d); }
  }
}
// Une arme rangée est couchée sur le flanc, à la place mesurée sur le modèle du véhicule : le point donné est dessous, le canon et le viseur donnent l'orientation.
void RenduConteneurs::coffres(RenduPersos& persos, const float* oeil, const std::function<bool(float, float, float, float)>& visible) {
  rangees = 0; if (!persos.armes.pret()) return; const int n = g1_armes_rangees_count(); const float* A = g1_armes_rangees();
  for (int i = 0; i < n; ++i) { const float* a = A + i * G1_STRIDE_RANGEE; if (a[15] < 0.5f) continue; const float d = std::hypot(a[6] - oeil[0], a[7] - oeil[1], a[8] - oeil[2]); if (d > CONTENU_M * 2 || !visible(a[6], a[7], a[8], 0.8f)) continue; const int mo = persos.modeleArme(int(a[3])); if (mo < 0) continue;
    const RenduArmes::Modele& G = persos.armes.modele(mo); Vec lo = G.bas[0], hi = G.haut[0]; const bool chargee = a[4] > 0; if ((chargee || G.fixe) && G.lod[1][0].ni) { lo = {std::min(lo.x, G.bas[1].x), std::min(lo.y, G.bas[1].y), std::min(lo.z, G.bas[1].z)}; hi = {std::max(hi.x, G.haut[1].x), std::max(hi.y, G.haut[1].y), std::max(hi.z, G.haut[1].z)}; }
    const Vec av{a[9], a[10], a[11]}, ha{a[12], a[13], a[14]}, x = vect(ha, av), g{x.y > 0 ? lo.x : hi.x, (lo.y + hi.y) * 0.5f, (lo.z + hi.z) * 0.5f}, r = Vec{a[6], a[7], a[8]} - (x * g.x + ha * g.y + av * g.z); const float T[12] = {x.x, ha.x, av.x, r.x, x.y, ha.y, av.y, r.y, x.z, ha.z, av.z, r.z}; const AspectArme B{1, 0.25f, std::clamp(1 - a[5], 0.2f, 1.f)}; persos.armes.ajouter(mo, T, B, d, {chargee ? 0 : 1, 0, nullptr, 1}); ++rangees; }
}

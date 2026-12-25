#include "rendu_monde.hpp"
#include <g1/api.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <bx/math.h>
#include "shaders_g1.hpp"

namespace {
const uint32_t ROLE_COULEUR[16] = {0xb9a68f, 0xe8e2d8, 0x8d8a84, 0x9b9488, 0x6f7a5a, 0x7d7356, 0x6b6157, 0xa0a4a8, 0xc8b88a, 0x77706a, 0xb0b0a0, 0x7a6f52, 0x66704e, 0x8c9298, 0x5f7486, 0xb3b9be};
const float MAT_TEINTE[6][3] = {{1.0f, 0.82f, 0.72f}, {0.92f, 0.92f, 0.9f}, {0.95f, 0.92f, 0.85f}, {0.8f, 0.62f, 0.42f}, {0.7f, 0.72f, 0.75f}, {1.0f, 0.9f, 0.75f}};
constexpr int CHUNK = 32;   // cellules par côté de chunk de rendu (document r88, § 7)

struct Inst { float m[16]; float c[4]; };
// matrice (colonnes) = T · Ry(lacet) · Rx(tangage) · S, convention (lacet 0 : +z)
void trs(float* m, float x, float y, float z, float lacet, float tangage, float sx, float sy, float sz) {
  float cy = std::cos(lacet), sy_ = std::sin(lacet), cx = std::cos(tangage), sx_ = std::sin(tangage);
  float X[3] = {cy, 0, -sy_}, Y[3] = {sy_ * sx_, cx, cy * sx_}, Z[3] = {sy_ * cx, -sx_, cy * cx};
  for (int k = 0; k < 3; ++k) { m[k] = X[k] * sx; m[4 + k] = Y[k] * sy; m[8 + k] = Z[k] * sz; }
  m[3] = m[7] = m[11] = 0; m[12] = x; m[13] = y; m[14] = z; m[15] = 1;
}
void couleur(float* c, uint32_t rgb, float k = 1, float a = 1) { c[0] = ((rgb >> 16) & 255) / 255.f * k; c[1] = ((rgb >> 8) & 255) / 255.f * k; c[2] = (rgb & 255) / 255.f * k; c[3] = a; }
void temperature(float* c, float t) { c[0] = c[1] = c[2] = t; c[3] = 1; }
struct PN { float x, y, z, nx, ny, nz; };
void boite(std::vector<PN>& v, float w, float h, float d, float ox, float oy, float oz) {   // 12 triangles, normales par face
  float x0 = ox - w / 2, x1 = ox + w / 2, y0 = oy - h / 2, y1 = oy + h / 2, z0 = oz - d / 2, z1 = oz + d / 2;
  float P[8][3] = {{x0, y0, z0}, {x1, y0, z0}, {x1, y1, z0}, {x0, y1, z0}, {x0, y0, z1}, {x1, y0, z1}, {x1, y1, z1}, {x0, y1, z1}};
  const int f[36] = {0, 2, 1, 0, 3, 2, 4, 5, 6, 4, 6, 7, 0, 4, 7, 0, 7, 3, 1, 2, 6, 1, 6, 5, 3, 7, 6, 3, 6, 2, 0, 1, 5, 0, 5, 4};
  const float N[6][3] = {{0, 0, -1}, {0, 0, 1}, {-1, 0, 0}, {1, 0, 0}, {0, 1, 0}, {0, -1, 0}};
  for (int k = 0; k < 36; ++k) v.push_back({P[f[k]][0], P[f[k]][1], P[f[k]][2], N[k / 6][0], N[k / 6][1], N[k / 6][2]});
}
void boule(std::vector<PN>& v, int n) {   // rayon 1
  const auto p = [&](int i, int j) { const float a = 3.14159265f * float(j) / float(n), b = 6.2831853f * float(i) / float(2 * n); const float x = std::sin(a) * std::cos(b), y = std::cos(a), z = std::sin(a) * std::sin(b); return PN{x, y, z, x, y, z}; };
  for (int j = 0; j < n; ++j) for (int i = 0; i < 2 * n; ++i) for (const PN& q : {p(i, j), p(i + 1, j), p(i + 1, j + 1), p(i, j), p(i + 1, j + 1), p(i, j + 1)}) v.push_back(q);
}
void anneau(std::vector<PN>& v, float r0, float r1) {   // à plat, vu du dessus
  for (int i = 0; i < 32; ++i) { const auto p = [&](int k, float r) { const float a = 6.2831853f * float(k) / 32; return PN{std::cos(a) * r, 0, std::sin(a) * r, 0, 1, 0}; }; for (const PN& q : {p(i, r0), p(i, r1), p(i + 1, r1), p(i, r0), p(i + 1, r1), p(i + 1, r0)}) v.push_back(q); }
}
float bruitV(int x, int y, uint32_t g) { uint32_t h = uint32_t(x) * 374761393u + uint32_t(y) * 668265263u + g * 2246822519u; h = (h ^ (h >> 13)) * 1274126177u; return float((h ^ (h >> 16)) & 0xffff) / 65535.f; }
// couche de splatting procédurale (pas de texture externe) : couleur de base modulée par deux octaves de bruit
bgfx::TextureHandle couche(uint32_t graine, const float base[3], const float var[3], bool stries) {
  const int T = 128; const bgfx::Memory* m = bgfx::alloc(T * T * 4);
  for (int y = 0; y < T; ++y)
    for (int x = 0; x < T; ++x) {
      float a = bruitV(x / 8, y / 8, graine) * 0.6f + bruitV(x, y, graine + 1) * 0.4f; if (stries) a = 0.5f * a + 0.5f * (0.5f + 0.5f * std::sin(y * 0.35f + a * 4));
      for (int k = 0; k < 3; ++k) m->data[(y * T + x) * 4 + k] = uint8_t(std::clamp(base[k] + var[k] * (a - 0.5f), 0.f, 1.f) * 255);
      m->data[(y * T + x) * 4 + 3] = 255;
    }
  return bgfx::createTexture2D(T, T, false, 1, bgfx::TextureFormat::RGBA8, 0, m);   // échantillonneur : répétition (tuilage)
}
}  // namespace

const float* RenduMonde::unitesVues() {   // entre deux pas du cœur ; plusieurs fois par image, le même résultat
  static constexpr int DROITES[] = {0, 1, 2, 4, 20, 40, 70, 71, 72, 73, 74, 75, 76, 77, 78}, ANGLES[] = {3}, COMPTES[] = {18, 24, 32, 36, 50, 62};   // colonnes de g1_unites : place, tangage, stress, couché ; cap ; rechargement, saut, corps à corps, changement d'arme, caisse levée
  return unites_.voir(g1_unites(), g1_unites_count(), G1_STRIDE_UNITE, 15, g1_ticks(), g1_avance(), DROITES, ANGLES, COMPTES);
}
void RenduMonde::devancer(float dt, float p[3]) {   // le calcul même du corps (Soldat::pasUn) ; quand un geste le mène autrement (corps à corps, saut, portière), sa dernière vitesse
  const float *S = g1_etat(), *u = unitesVues() + int(S[7]) * G1_STRIDE_UNITE; Devance& D = devance_; const double o[3] = {S[8], 0, S[9]}, o0[3] = {D.ox, 0, D.oz}; float w[3], c[3], ecart = 0, v = 0; for (int i = 0; i < 3; ++i) { const float bouge = D.n ? float(o0[i] - o[i]) : 0; w[i] = joueur[i] + bouge; c[i] = D.cible[i] + bouge; D.vu[i] += bouge; ecart = std::max(ecart, std::fabs(D.dit[i] + bouge - w[i])); }   // l'origine du monde a pu bouger
  if (D.n < 2) { for (int i = 0; i < 3; ++i) p[i] = D.n ? w[i] : u[i]; } else if (std::hypot(u[0] - w[0], u[2] - w[2]) > 2.5f && ecart < 0.02f) { for (int i = 0; i < 3; ++i) p[i] = u[i]; }   // déplacé d'un coup
  else if (ecart < 0.02f) { for (int i = 0; i < 3; ++i) p[i] = wr::anim::suivre(w[i], c[i], u[i], dt, persos.reglages.lissage); }
  else { for (int i = 0; i < 3; ++i) v = std::max(v, std::fabs(w[i] - D.vu[i]) / std::max(1e-3f, D.dt)); for (int i = 0; i < 3; ++i) p[i] = w[i] + (v < 20 ? (w[i] - D.vu[i]) / std::max(1e-3f, D.dt) * dt : 0.f); }
  for (int i = 0; i < 3; ++i) { D.vu[i] = w[i]; D.cible[i] = u[i]; D.dit[i] = D.n < 1 ? p[i] : wr::anim::suivre(w[i], c[i], u[i], dt, persos.reglages.lissage); } D.dt = dt; D.ox = o[0]; D.oz = o[2]; D.n = std::min(2, D.n + 1);
}
void RenduMonde::init(const std::string& assets, const std::string& catalogueVehicules) {
  persos.init(assets); { const uint64_t f = BGFX_TEXTURE_RT | BGFX_SAMPLER_COMPARE_LEQUAL | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP; tOmbre_ = bgfx::createTexture2D(OMBRE * 2, OMBRE, false, 1, bgfx::TextureFormat::D16, f); tSansOmbre_ = bgfx::createTexture2D(1, 1, false, 1, bgfx::TextureFormat::D16, f); fbOmbre_ = bgfx::createFrameBuffer(1, &tOmbre_, true); sOmbres_ = bgfx::createUniform("s_ombres", bgfx::UniformType::Sampler); uOmbre_ = bgfx::createUniform("u_ombre", bgfx::UniformType::Mat4, 2); uOmbreP_ = bgfx::createUniform("u_ombreP", bgfx::UniformType::Vec4); }
  conteneurs.init(assets); vehicules.init(assets, catalogueVehicules); munitions.init(assets); effets.init(assets);
  lTerrain_.begin().add(bgfx::Attrib::Position, 3, bgfx::AttribType::Float).add(bgfx::Attrib::Color1, 4, bgfx::AttribType::Uint8, true).end();
  lPos_.begin().add(bgfx::Attrib::Position, 3, bgfx::AttribType::Float).add(bgfx::Attrib::Normal, 3, bgfx::AttribType::Float).end();
  lCouleur_.begin().add(bgfx::Attrib::Position, 3, bgfx::AttribType::Float).add(bgfx::Attrib::Color0, 4, bgfx::AttribType::Uint8, true).end();
  lEcran_.begin().add(bgfx::Attrib::Position, 3, bgfx::AttribType::Float).add(bgfx::Attrib::TexCoord0, 2, bgfx::AttribType::Float).end();
  pTerrain_ = g1shaders::programme("vs_terrain", "fs_terrain"); pInstance_ = g1shaders::programme("vs_instance", "fs_instance");
  pCouleur_ = g1shaders::programme("vs_couleur", "fs_couleur");  
  pThermique_ = g1shaders::programme("vs_ecran", "fs_thermal"); pCopie_ = g1shaders::programme("vs_ecran", "fs_copie"); pVisee_ = g1shaders::programme("vs_ecran", "fs_visee"); pHalo_ = g1shaders::programme("vs_ecran", "fs_halo"); pImage_ = g1shaders::programme("vs_ecran", "fs_assemblage"); pRotor_ = g1shaders::programme("vs_rotor", "fs_rotor");
  sScene_ = bgfx::createUniform("s_scene", bgfx::UniformType::Sampler); sOnde_ = bgfx::createUniform("s_onde", bgfx::UniformType::Sampler); sHalo_ = bgfx::createUniform("s_halo", bgfx::UniformType::Sampler); uHalo_ = bgfx::createUniform("u_halo", bgfx::UniformType::Vec4); uImage_ = bgfx::createUniform("u_image", bgfx::UniformType::Vec4, 4); uMobile_ = bgfx::createUniform("u_mobile", bgfx::UniformType::Vec4, 120); uRayons_ = bgfx::createUniform("u_rayons", bgfx::UniformType::Mat4); uVpPrec_ = bgfx::createUniform("u_vpPrec", bgfx::UniformType::Mat4);
  { static const float Q[18] = {-1, -1, 0, 1, -1, 0, 1, 1, 0, -1, -1, 0, 1, 1, 0, -1, 1, 0}; bgfx::VertexLayout l; l.begin().add(bgfx::Attrib::Position, 3, bgfx::AttribType::Float).end(); vbQuad_ = bgfx::createVertexBuffer(bgfx::makeRef(Q, sizeof Q), l); } for (int k = 0; k < NIVEAUX; ++k) { tHalo_[k] = BGFX_INVALID_HANDLE; fbHalo_[k] = BGFX_INVALID_HANDLE; }
  uVisee_ = bgfx::createUniform("u_visee", bgfx::UniformType::Vec4, 7); uLueur_ = bgfx::createUniform("u_lueur", bgfx::UniformType::Vec4, 4); uPhares_ = bgfx::createUniform("u_phares", bgfx::UniformType::Vec4, 8);
  std::vector<PN> b; boite(b, 1, 1, 1, 0, 0.5f, 0);
  vbBoite_ = bgfx::createVertexBuffer(bgfx::copy(b.data(), uint32_t(b.size() * sizeof(PN))), lPos_);
  { std::vector<PN> v;  anneau(v, 1.2f, 1.6f); vbAnneau_ = bgfx::createVertexBuffer(bgfx::copy(v.data(), uint32_t(v.size() * sizeof(PN))), lPos_); }
  auto U = [](const char* n) { return bgfx::createUniform(n, bgfx::UniformType::Vec4); };
  auto S = [](const char* n) { return bgfx::createUniform(n, bgfx::UniformType::Sampler); };
  uMonde_ = U("u_monde"); uSoleil_ = U("u_soleil"); uCouleurSoleil_ = U("u_couleurSoleil"); uCiel_ = U("u_ciel"); uSol_ = U("u_sol"); uBrouillard_ = U("u_brouillard");
  uOeil_ = U("u_oeil"); uParams_ = U("u_params"); uMode_ = U("u_mode"); uContour_ = U("u_outline_params"); uThermique_ = U("u_thermalTimeParams");
  sChaleur_ = S("s_chaleur"); sInc_ = S("s_incertitude"); sCouches_[0] = S("s_layerGrass"); sCouches_[1] = S("s_layerDirt"); sCouches_[2] = S("s_layerRock"); sCouches_[3] = S("s_layerSnow");
  sGBuffer_ = S("s_gBufferThermal"); sBruit_ = S("s_noiseTex");
  const float herbe[3] = {0.40f, 0.50f, 0.27f}, vh[3] = {0.12f, 0.14f, 0.08f}, terre[3] = {0.47f, 0.40f, 0.31f}, vt[3] = {0.12f, 0.1f, 0.08f},
              roche[3] = {0.47f, 0.46f, 0.44f}, vr[3] = {0.18f, 0.18f, 0.17f}, neige[3] = {0.90f, 0.92f, 0.96f}, vn[3] = {0.06f, 0.06f, 0.05f};
  tCouches_[0] = couche(11, herbe, vh, false); tCouches_[1] = couche(23, terre, vt, false); tCouches_[2] = couche(37, roche, vr, true); tCouches_[3] = couche(41, neige, vn, false);
  { const bgfx::Memory* m = bgfx::alloc(64 * 64); for (int i = 0; i < 64 * 64; ++i) m->data[i] = uint8_t(bruitV(i % 64, i / 64, 97) * 255);
    tBruit_ = bgfx::createTexture2D(64, 64, false, 1, bgfx::TextureFormat::R8, 0, m); }
  majTerrain();
}

void RenduMonde::shutdown() {
  persos.shutdown(); conteneurs.modeles.shutdown(); munitions.modeles.shutdown(); vehicules.shutdown(); bgfx::destroy(fbOmbre_); bgfx::destroy(tSansOmbre_); bgfx::destroy(sOmbres_); bgfx::destroy(uOmbre_); bgfx::destroy(uOmbreP_); effets.shutdown();
  for (auto& c : chunks_) if (bgfx::isValid(c.vb)) bgfx::destroy(c.vb);
  for (auto h : {uMonde_, uSoleil_, uCouleurSoleil_, uCiel_, uSol_, uBrouillard_, uOeil_, uParams_, uMode_, uContour_, uThermique_, sChaleur_, sInc_, sCouches_[0], sCouches_[1], sCouches_[2], sCouches_[3], sGBuffer_, sBruit_}) bgfx::destroy(h);
  for (auto t : tCouches_) bgfx::destroy(t);
  bgfx::destroy(tBruit_); bgfx::destroy(vbBoite_); bgfx::destroy(vbAnneau_);
  for (auto p : {pTerrain_, pInstance_, pCouleur_, pThermique_, pCopie_, pVisee_}) bgfx::destroy(p); bgfx::destroy(uVisee_); bgfx::destroy(uLueur_); bgfx::destroy(uPhares_);
  if (bgfx::isValid(tChaleur_)) { bgfx::destroy(tChaleur_); bgfx::destroy(tInc_); }
  liberer(); for (auto q : {pHalo_, pImage_, pRotor_}) bgfx::destroy(q); for (auto q : {sScene_, sOnde_, sHalo_, uHalo_, uImage_, uMobile_, uRayons_, uVpPrec_}) bgfx::destroy(q); bgfx::destroy(vbQuad_);
}
void RenduMonde::liberer() { for (auto* q : {&fb_, &fbFx_, &fbOnde_, &fbImage_}) { if (bgfx::isValid(*q)) bgfx::destroy(*q); *q = BGFX_INVALID_HANDLE; } for (auto& q : fbHalo_) { if (bgfx::isValid(q)) bgfx::destroy(q); q = BGFX_INVALID_HANDLE; } }

void RenduMonde::construireChunk(Chunk& c, bool creer) {   // triangulation identique à Monde::hauteur : (a, d, b) et (a, c, d)
  struct V { float x, y, z; uint8_t w[4]; }; std::vector<V> v; v.reserve(size_t(c.i1 - c.i0) * (c.j1 - c.j0) * 6); const int w = n_ + 1;
  auto X = [&](int i) { return -taille_ / 2 + i * cell_; };
  for (int j = c.j0; j < c.j1; ++j)
    for (int i = c.i0; i < c.i1; ++i) {
      const uint8_t* s = &splat_[(size_t(j) * n_ + i) * 4];
      const int A[2] = {i, j}, B[2] = {i + 1, j}, C[2] = {i, j + 1}, D[2] = {i + 1, j + 1};
      for (const int* p : {A, D, B, A, C, D}) v.push_back({X(p[0]), h_[p[1] * w + p[0]], X(p[1]), {s[0], s[1], s[2], s[3]}});
    }
  c.n = uint32_t(v.size());
  if (creer) c.vb = bgfx::createDynamicVertexBuffer(c.n, lTerrain_);
  bgfx::update(c.vb, 0, bgfx::copy(v.data(), uint32_t(v.size() * sizeof(V))));
}

void RenduMonde::majTerrain() {
  if (g1_terrain_revision() == revision_) return;
  const bool premier = revision_ < 0; revision_ = g1_terrain_revision();
  n_ = g1_terrain_n(); cell_ = g1_terrain_cellule(); taille_ = g1_terrain_taille(); eau_ = g1_niveau_eau(); const int w = n_ + 1;
  std::vector<float> h(g1_terrain_hauteurs(), g1_terrain_hauteurs() + size_t(w) * w); std::vector<uint8_t> s(g1_splatmap(), g1_splatmap() + size_t(n_) * n_ * 4);
  if (premier) {
    const int nc = (n_ + CHUNK - 1) / CHUNK;
    for (int cj = 0; cj < nc; ++cj)
      for (int ci = 0; ci < nc; ++ci) {
        Chunk c; c.i0 = ci * CHUNK; c.j0 = cj * CHUNK; c.i1 = std::min(n_, c.i0 + CHUNK); c.j1 = std::min(n_, c.j0 + CHUNK);
        c.cx = -taille_ / 2 + (c.i0 + c.i1) * 0.5f * cell_; c.cz = -taille_ / 2 + (c.j0 + c.j1) * 0.5f * cell_; c.rayon = CHUNK * cell_ * 0.7072f;
        chunks_.push_back(c);
      }
    h_.swap(h); splat_.swap(s); for (auto& c : chunks_) construireChunk(c, true); chunksMisAJour = int(chunks_.size());
    tChaleur_ = bgfx::createTexture2D(uint16_t(n_), uint16_t(n_), false, 1, bgfx::TextureFormat::R8, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
    tInc_ = bgfx::createTexture2D(uint16_t(n_), uint16_t(n_), false, 1, bgfx::TextureFormat::R8, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
    return;
  }
  // pinceau de terraformation : seuls les chunks dont un sommet ou un poids de splat a changé sont renvoyés au GPU
  chunksMisAJour = 0;
  for (auto& c : chunks_) {
    bool change = false;
    for (int j = c.j0; j <= c.j1 && !change; ++j) for (int i = c.i0; i <= c.i1 && !change; ++i) change = h[size_t(j) * w + i] != h_[size_t(j) * w + i];
    for (int j = c.j0; j < c.j1 && !change; ++j) change = std::memcmp(&s[(size_t(j) * n_ + c.i0) * 4], &splat_[(size_t(j) * n_ + c.i0) * 4], size_t(c.i1 - c.i0) * 4) != 0;
    if (change) { for (int j = c.j0; j <= c.j1; ++j) for (int i = c.i0; i <= c.i1; ++i) h_[size_t(j) * w + i] = h[size_t(j) * w + i];
                  for (int j = c.j0; j < c.j1; ++j) std::memcpy(&splat_[(size_t(j) * n_ + c.i0) * 4], &s[(size_t(j) * n_ + c.i0) * 4], size_t(c.i1 - c.i0) * 4);
                  construireChunk(c, false); ++chunksMisAJour; }
  }
}

void RenduMonde::majTextures(int heatmap, bool incertitude) {
  auto envoyer = [&](bgfx::TextureHandle t, const float* v) {
    const bgfx::Memory* m = bgfx::alloc(uint32_t(n_ * n_)); for (int i = 0; i < n_ * n_; ++i) m->data[i] = uint8_t(std::clamp(v[i], 0.f, 1.f) * 255);
    bgfx::updateTexture2D(t, 0, 0, 0, 0, uint16_t(n_), uint16_t(n_), m);
  };
  if (heatmap >= 0) envoyer(tChaleur_, g1_heatmap(heatmap));
  if (incertitude) { const float* v = g1_heatmap(6); inc_.assign(v, v + size_t(n_) * n_); envoyer(tInc_, v); }
}

float RenduMonde::hauteur(float x, float z) const {
  const float* E = g1_etat(); const int w = n_ + 1;
  float fx = (x + E[8] + taille_ / 2) / cell_, fz = (z + E[9] + taille_ / 2) / cell_;
  fx = std::clamp(fx, 0.f, n_ - 1e-4f); fz = std::clamp(fz, 0.f, n_ - 1e-4f); int i = int(fx), j = int(fz); float u = fx - i, v = fz - j;
  float a = h_[j * w + i], b = h_[j * w + i + 1], c = h_[(j + 1) * w + i], d = h_[(j + 1) * w + i + 1];
  return u > v ? a + (b - a) * u + (d - b) * v : a + (d - c) * u + (c - a) * v;
}

void RenduMonde::uniformes(const float eye[3], const Eclairage& E, float mode) {
  bgfx::setTexture(7, sOmbres_, passeOmbre_ ? tSansOmbre_ : tOmbre_); { const float eteint[4] = {}; bgfx::setUniform(uOmbre_, ombre_, 2); bgfx::setUniform(uOmbreP_, passeOmbre_ ? eteint : ombreP_); }
  bgfx::setUniform(uLueur_, effets.lueurs(), 4); bgfx::setUniform(uPhares_, vehicules.phares(), 8);
  const float* S = g1_etat(); float monde[4] = {taille_, S[8], S[9], 0}, oeil[4] = {eye[0], eye[1], eye[2], 0}, m[4] = {mode, grille ? 1.f : 0.f, hauteur(-S[8], -S[9]), 0};
  bgfx::setUniform(uMonde_, monde); bgfx::setUniform(uOeil_, oeil); bgfx::setUniform(uSoleil_, E.soleil); bgfx::setUniform(uCouleurSoleil_, E.couleurSoleil);
  bgfx::setUniform(uCiel_, E.ciel); bgfx::setUniform(uSol_, E.sol); bgfx::setUniform(uBrouillard_, E.brouillard); bgfx::setUniform(uParams_, E.params); bgfx::setUniform(uMode_, m);
}

void RenduMonde::cible(int w, int h) {
  if (bgfx::isValid(fb_) && fbW_ == w && fbH_ == h) return;
  liberer(); const uint64_t bord = BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP, rt = BGFX_TEXTURE_RT_MSAA_X4 | bord; const auto F = bgfx::TextureFormat::RGBA16F;   // au-delà de 1 : flammes, éclairs et reflets vifs, que le halo étale
  fbCouleur_ = bgfx::createTexture2D(uint16_t(w), uint16_t(h), false, 1, F, rt);
  bgfx::TextureHandle prof = bgfx::createTexture2D(uint16_t(w), uint16_t(h), false, 1, bgfx::TextureFormat::D24S8, BGFX_TEXTURE_RT_WRITE_ONLY | BGFX_TEXTURE_RT_MSAA_X4);
  bgfx::TextureHandle att[2] = {fbCouleur_, prof}; fb_ = bgfx::createFrameBuffer(2, att, true); fbW_ = w; fbH_ = h; precedent_ = false;
  const auto cibleSimple = [&](bgfx::TextureHandle& t, bgfx::FrameBufferHandle& f, int k, bgfx::TextureFormat::Enum fmt) { t = bgfx::createTexture2D(uint16_t(std::max(1, w >> k)), uint16_t(std::max(1, h >> k)), false, 1, fmt, BGFX_TEXTURE_RT | bord); f = bgfx::createFrameBuffer(1, &t, true); };
  cibleSimple(tFx_, fbFx_, 0, F); cibleSimple(tOnde_, fbOnde_, 1, F); cibleSimple(tImage_, fbImage_, 0, bgfx::TextureFormat::RGBA8); for (int k = 0; k < NIVEAUX; ++k) cibleSimple(tHalo_[k], fbHalo_[k], k + 1, F);
}

void RenduMonde::ombres(const OptionsRendu& o, const Eclairage& E) {   // le soleil vu en projection parallèle, calé au texel près pour que les bords ne grouillent pas
  const float R[2] = {13, 75}; const bx::Vec3 s = bx::normalize(bx::Vec3{E.soleil[0], E.soleil[1], E.soleil[2]}); const float av[3] = {-o.view[2], -o.view[6], -o.view[10]}; const bool actif = !o.flir && !o.toutesTuiles && s.y > 0.05f; ombreP_[0] = R[0]; ombreP_[1] = R[1]; ombreP_[2] = 1.f / OMBRE; ombreP_[3] = actif ? 1.f : 0.f; if (!actif) return; const bgfx::Caps* C = bgfx::getCaps();
  for (int i = 0; i < 2; ++i) {
    const float k = R[i] * 0.80f; bx::Vec3 c{o.eye[0] + av[0] * k, o.eye[1] + av[1] * k, o.eye[2] + av[2] * k}, x = bx::normalize(bx::cross({0, 1, 0.01f}, s)), y = bx::cross(s, x); const float pas = 2 * R[i] / OMBRE; const auto cale = [&](bx::Vec3 a) { const float d = bx::dot(c, a); c = bx::add(c, bx::mul(a, std::round(d / pas) * pas - d)); }; cale(x); cale(y);
    float V[16], P[16], VP[16]; bx::mtxLookAt(V, bx::add(c, bx::mul(s, 160)), c, y, bx::Handedness::Right); bx::mtxOrtho(P, -R[i], R[i], -R[i], R[i], 0, 320, 0, C->homogeneousDepth, bx::Handedness::Right); bx::mtxMul(VP, V, P); const float sy = C->originBottomLeft ? 0.5f : -0.5f, sz = C->homogeneousDepth ? 0.5f : 1.f, T[16] = {0.5f, 0, 0, 0, 0, sy, 0, 0, 0, 0, sz, 0, 0.5f, 0.5f, C->homogeneousDepth ? 0.5f : 0.f, 1}; bx::mtxMul(ombre_ + 16 * i, VP, T);
    const bgfx::ViewId v = bgfx::ViewId(VUE_OMBRE + i); bgfx::setViewName(v, i ? "ombres au loin" : "ombres proches"); bgfx::setViewFrameBuffer(v, fbOmbre_); bgfx::setViewRect(v, uint16_t(i * OMBRE), 0, OMBRE, OMBRE); bgfx::setViewTransform(v, V, P); bgfx::setViewClear(v, BGFX_CLEAR_DEPTH, 0, 1.0f, 0); bgfx::touch(v); }
}

void RenduMonde::tirVehicule(int id, int genre, float cal, const float* l, const float* d) {
  for (int i = 0; i < vehicules.nombre(); ++i) if (const float* v = vehicules.ligne(i); int(v[46]) == id) { const float w = v[4], x = v[5], y = v[6], z = v[7], M[12] = {1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w), v[1], 2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w), v[2], 2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y), v[3]};
    const Vec p = point(M, {l[0], l[1], l[2]}), u{v[38], v[39], v[40]}, e{d[0], d[1], d[2]}; if (genre == 1) { const float* F = g1_vehicule_fiche(int(v[0])); effets.depart(p, e, u, cal, F[0] == 4 || F[0] == 5); } else if (genre == 0) { const float* F = g1_vehicule_fiche(int(v[0])); effets.canon(p, e, u, cal, p.y - hauteur(p.x, p.z), F[0] == 4 || F[0] == 5); } return; }
}
void RenduMonde::dessiner(const OptionsRendu& o, const Eclairage& E) {
  const float* S = g1_etat(); const float ox = S[8], oz = S[9]; const float th = o.flir ? 1.f : 0.f;
  effets.origine(ox, oz); cible(o.largeur, o.hauteur);
  uint32_t fond = o.flir ? 0x10101000 : (uint32_t(E.brouillard[0] * 255) << 24) | (uint32_t(E.brouillard[1] * 255) << 16) | (uint32_t(E.brouillard[2] * 255) << 8);   // alpha 0 : à l'infini
  for (bgfx::ViewId v : {VUE_SCENE, VUE_CONTOUR}) { bgfx::setViewFrameBuffer(v, fb_); bgfx::setViewRect(v, 0, 0, uint16_t(o.largeur), uint16_t(o.hauteur)); bgfx::setViewTransform(v, o.view, o.proj); }
  bgfx::setViewClear(VUE_SCENE, BGFX_CLEAR_COLOR | BGFX_CLEAR_DEPTH | BGFX_CLEAR_STENCIL, fond, 1.0f, 0); bgfx::setViewClear(VUE_CONTOUR, BGFX_CLEAR_NONE);
  bgfx::setViewName(VUE_SCENE, "scene"); bgfx::setViewName(VUE_CONTOUR, "contours"); bgfx::touch(VUE_SCENE); bgfx::touch(VUE_CONTOUR);
  float vp[16]; bx::mtxMul(vp, o.view, o.proj); culler_.extract_planes(vp);
  const uint64_t opaque = BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_LESS | BGFX_STATE_MSAA;

  // ---- véhicules : posés avant tout le reste, leurs phares éclairent le sol
  const float* Pi = g1_pistes(); const int nPi = g1_pistes_count(), camp = int(g1_etat()[16]); const unsigned char* Tr = g1_traites();   // vue carte : un ennemi n'y paraît que là où un contact identifié le place (en vue tactique, c'est l'œil du joueur qui juge)
  const auto cache = [&](int f, float x, float z) { if (!o.toutesTuiles || f == camp || (f >= 0 && (Tr[camp * g1_factions_count() + f] & 1))) return false; for (int k = 0; k < nPi; ++k) { const float* q = Pi + k * G1_STRIDE_PISTE; if (q[3] >= 2 && q[6] <= 0 && int(q[4]) == f && std::hypot(q[0] - x, q[1] - z) < 60) return false; } return true; };
  { const float* g = g1_unites_gestes(); const RenduVehicules::Vue v{o.eye, o.temps, o.dt, o.echelleUnites, g ? int(g[int(S[7]) * G1_STRIDE_GESTE + 12]) : -1, o.toutesTuiles, [&](float x, float y, float z, float r) { return culler_.test_aabb({{x - r, y - r, z - r}, {x + r, y + r, z + r}}); }, cache, [&](float x, float z) { return hauteur(x, z); }}; vehicules.disques.clear(); vehicules.mobiles.clear(); vehicules.ajouter(v, effets);
    const float* Cv = g1_convois(); for (int i = 0; i < g1_convois_count(); ++i) { const float* c = Cv + i * G1_STRIDE_CONVOI; if (c[7] >= 1 || cache(int(c[4]), c[0], c[2])) continue; vehicules.camion(i, g1_convoi_modele(i), c, false, v); } }

  vehicules.envoyerEtat(); ombres(o, E);

  // ---- terrain : chunks dans le rayon d'action (streaming) et dans le frustum
  float modele[16]; trs(modele, -ox, 0, -oz, 0, 0, 1, 1, 1); const float rayon = S[37] > 0 ? S[37] : 900; chunksVisibles = 0;
  for (auto& c : chunks_) {
    float lx = c.cx - ox, lz = c.cz - oz;
    if (!o.toutesTuiles && std::hypot(lx - joueur[0], lz - joueur[2]) > rayon + c.rayon) continue;
    AABB box{{lx - c.rayon, -100.f, lz - c.rayon}, {lx + c.rayon, 3000.f, lz + c.rayon}}; if (!culler_.test_aabb(box)) continue;
    ++chunksVisibles; uniformes(o.eye, E, th);
    bgfx::setTexture(0, sChaleur_, tChaleur_); bgfx::setTexture(1, sInc_, tInc_); for (int k = 0; k < 4; ++k) bgfx::setTexture(uint8_t(2 + k), sCouches_[k], tCouches_[k]);
    bgfx::setTransform(modele); bgfx::setVertexBuffer(0, c.vb); bgfx::setState(opaque); bgfx::submit(VUE_SCENE, pTerrain_);
  }
  auto soumettre = [&](bgfx::ViewId vue, bgfx::ProgramHandle prog, const std::vector<Inst>& v, bgfx::VertexBufferHandle vb, uint64_t etat, uint32_t stencil = BGFX_STENCIL_NONE) {
    if (v.empty()) return; uint32_t n = uint32_t(v.size()); if (bgfx::getAvailInstanceDataBuffer(n, sizeof(Inst)) < n) return;
    bgfx::InstanceDataBuffer idb; bgfx::allocInstanceDataBuffer(&idb, n, sizeof(Inst)); std::memcpy(idb.data, v.data(), n * sizeof(Inst));
    uniformes(o.eye, E, th); bgfx::setVertexBuffer(0, vb); bgfx::setInstanceDataBuffer(&idb); bgfx::setState(etat); bgfx::setStencil(stencil); bgfx::submit(vue, prog);
  };
  // ---- bâtiments : un nœud du SceneGraph par structure (poignées générationnelles), AABB monde, frustum culling
  const float* St = g1_structures(); const int nS = g1_structures_count();
  if (int(noeudsBatiments_.size()) != nS) { scene_.clear(); noeudsBatiments_.clear(); for (int i = 0; i < nS; ++i) { Handle h = scene_.create_node(); scene_.get(h)->user = uint32_t(i); noeudsBatiments_.push_back(h); } }
  std::vector<Inst> bat; batimentsVisibles = batimentsCulles = 0;
  for (int i = 0; i < nS; ++i) {
    const float* s = St + i * G1_STRIDE_STRUCTURE; int etat = int(s[7]), role = int(s[8]), mat = std::clamp(int(s[11]), 0, 5); bool pont = role == 3;
    if (s[5] <= 0.05f) continue;   // pont provisoire retiré
    float h = etat == 2 ? std::max(0.6f, s[4] * 0.3f) : s[4]; SceneNode* nd = scene_.get(noeudsBatiments_[i]);
    const float bas = pont ? 0.f : s[13] > 0 ? -s[13] : 1.f; trs(nd->transform, s[0], s[1] - bas, s[2], s[6], 0, s[3], std::max(h + bas, 0.25f), s[5]); if (coupe > 0 && s[13] > 0) continue;   // bâtiment ouvert : ce qui est au-dessus des étages praticables, dont les murs suivent
    float r = std::hypot(s[3], s[5]) * 0.5f; nd->world_bounds = {{s[0] - r, s[1] - 1, s[2] - r}, {s[0] + r, s[1] + h, s[2] + r}};
    if (!culler_.test_aabb(nd->world_bounds)) { ++batimentsCulles; continue; }
    ++batimentsVisibles; Inst in; std::memcpy(in.m, nd->transform, sizeof in.m);
    if (o.flir) temperature(in.c, s[12]);
    else {
      couleur(in.c, ROLE_COULEUR[std::clamp(role, 0, 15)]); for (int k = 0; k < 3; ++k) in.c[k] *= MAT_TEINTE[mat][k];
      if (etat == 1) for (int k = 0; k < 3; ++k) in.c[k] *= 0.72f;
      if (etat == 2) { in.c[0] = 0.35f; in.c[1] = 0.32f; in.c[2] = 0.3f; }
    }
    bat.push_back(in);
    if (grille && !o.flir && !pont && etat != 2 && s[4] > 4.5f && s[3] > 6 && s[5] > 6) {   // terrain d'essai : bandeaux d'étage et fenêtres, pour lire un immeuble ou une maison
      const float ca = std::cos(s[6]), sa = std::sin(s[6]); const auto boite = [&](float lx, float ly, float lz, float l, float hh, float p, float r1, float g1, float b1) { Inst q; trs(q.m, s[0] + lx * ca + lz * sa, s[1] + ly, s[2] - lx * sa + lz * ca, s[6], 0, l, hh, p); q.c[0] = r1; q.c[1] = g1; q.c[2] = b1; q.c[3] = 0.9995f; bat.push_back(q); };
      for (int e = std::max(1, int(s[13] / 3 + 0.1f)); float(e) * 3 < h - 0.5f; ++e) { boite(0, float(e) * 3 - 0.06f, 0, s[3] + 0.16f, 0.14f, s[5] + 0.16f, 0.55f, 0.53f, 0.50f); const float y = float(e) * 3 + 0.95f; if (y + 1.3f > h) continue;
        for (int c = 0; c < 2; ++c) { const float lo = c ? s[5] : s[3], ep = c ? s[3] : s[5]; const int n = std::max(1, int(lo / 3)); for (int k = 0; k < n; ++k) { const float t = (float(k) + 0.5f) * lo / float(n) - lo * 0.5f; for (int m = -1; m <= 1; m += 2) { const float w = float(m) * ep * 0.5f; if (c) boite(w, y, t, 0.06f, 1.3f, 1.2f, 0.07f, 0.10f, 0.14f); else boite(t, y, w, 1.2f, 1.3f, 0.06f, 0.07f, 0.10f, 0.14f); } } } }
      boite(0, h, 0, s[3] + 0.3f, 0.25f, s[5] + 0.3f, 0.45f, 0.43f, 0.41f); }
  }
  static constexpr int CENTRE[] = {0, 1, 2}, CAP[] = {6}; const int nM = g1_murs_count(); const float* Mu = murs_.voir(g1_murs(), nM, G1_STRIDE_MUR, -1, g1_ticks(), g1_avance(), CENTRE, CAP, {});   // les battants tournent entre deux pas du cœur
  for (int i = 0; i < nM; ++i) { const float *m = Mu + i * G1_STRIDE_MUR, *s = St + int(m[8]) * G1_STRIDE_STRUCTURE; if (m[3] <= 0 || (coupe > 0 && m[10] > coupe - 0.3f)) continue; const float r = std::hypot(m[3], m[5]) * 0.5f; if (m[9] > 0.5f && std::hypot(m[0] - o.eye[0], m[2] - o.eye[2]) > 120 + r) continue; /* marches et garde-corps ne se voient plus */ if (!culler_.test_aabb({{m[0] - r, m[1] - m[4] / 2, m[2] - r}, {m[0] + r, m[1] + m[4] / 2, m[2] + r}})) continue;
    if (m[7] < 0) {   // battant de porte : planche peinte, traverses, béquille des deux côtés (DÉCLARÉ)
      const float ca = std::cos(m[6]), sa = std::sin(m[6]); const auto boite = [&](float lx, float ly, float lz, float l, float hh, float p, float r1, float g1, float b1, float luisant) { Inst q; trs(q.m, m[0] + lx * ca + lz * sa, m[1] - m[4] / 2 + ly, m[2] - lx * sa + lz * ca, m[6], 0, l, hh, p); if (o.flir) temperature(q.c, 0.22f); else { q.c[0] = r1; q.c[1] = g1; q.c[2] = b1; q.c[3] = luisant; } bat.push_back(q); };
      const float w = m[3], h = m[4], e = m[5], b = w / 2 - 0.07f; boite(0, 0, 0, w, h, e, 0.25f, 0.33f, 0.29f, 0.6f); for (int c = -1; c <= 1; c += 2) { const float z = float(c) * (e / 2 + 0.006f); for (float y : {0.12f, 1.02f, h - 0.24f}) boite(0, y, z, w - 0.04f, 0.12f, 0.012f, 0.20f, 0.27f, 0.24f, 0.6f);
        boite(b, 0.92f, z, 0.04f, 0.18f, 0.016f, 0.42f, 0.40f, 0.36f, 0.25f); boite(b, 0.99f, float(c) * (e / 2 + 0.03f), 0.02f, 0.02f, 0.05f, 0.5f, 0.48f, 0.43f, 0.2f); boite(b - 0.05f, 0.99f, float(c) * (e / 2 + 0.055f), 0.12f, 0.02f, 0.018f, 0.5f, 0.48f, 0.43f, 0.2f); }
      continue; }
    Inst in; trs(in.m, m[0], m[1] - m[4] / 2, m[2], m[6], 0, m[3], m[4], m[5]); if (o.flir) temperature(in.c, s[12]); else { couleur(in.c, ROLE_COULEUR[std::clamp(int(s[8]), 0, 15)]); for (int k = 0; k < 3; ++k) in.c[k] *= MAT_TEINTE[std::clamp(int(m[7]), 0, 5)][k] * (int(s[7]) == 1 ? 0.72f : 1.f) * (m[9] == 1 ? 0.8f : 1.f); if (grille && m[9] == 2) { in.c[0] = 0.55f; in.c[1] = 0.33f; in.c[2] = 0.12f; in.c[3] = 0.9995f; } } bat.push_back(in); }
  soumettre(VUE_SCENE, pInstance_, bat, vbBoite_, opaque | BGFX_STATE_CULL_CW);
  // ---- personnages : passe normale (écrit stencil = 1), puis contours à travers les murs pour l'escouade et les ennemis repérés
  static constexpr int ANGLES[] = {3}, PASSANT[] = {0, 1, 2}, LANCE[] = {8};
  const float *F = g1_factions(), *Ge = g1_unites_gestes(); const int nU = g1_unites_count(); const float* U = unitesVues(); const int j = int(S[7]), fj = int(S[16]); const float eu = o.echelleUnites; persos.debut();
  { // les corps mous : le monde qui les entoure, et le temps qui passe
    if (g1_ticks() < ticksVus_) persos.ragdolls.vider(); ticksVus_ = g1_ticks(); std::vector<Ragdolls::Vehicule> V; for (int i = 0; i < vehicules.nombre(); ++i) if (const float* v = vehicules.ligne(i); std::hypot(v[1] - o.eye[0], v[3] - o.eye[2]) < 80) { const float* F = g1_vehicule_fiche(int(v[0])); const wr::anim::Quat q{v[5], v[6], v[7], v[4]}; const float L = F[1], l = F[2], h = F[3], z = F[4] - L * 0.5f, bas = std::max(0.15f, F[19]), ceint = h > 2.2f ? h : h * 0.6f; const auto B = [&](float y0, float y1, float dz, float dx, float dl) { const wr::anim::Point c = tourner(q, {0, (y0 + y1) * 0.5f, dz}); return Ragdolls::Boite{{v[1] + c.x, v[2] + c.y, v[3] + c.z}, {dx, (y1 - y0) * 0.5f, dl}, q}; }; V.push_back({int(v[46]), B(bas, ceint, z, l * 0.5f, L * 0.5f), B(ceint, h, z - L * 0.04f, l * 0.42f, L * 0.26f), h > 2.2f}); }
    persos.ragdolls.sol = [this](float x, float z) { return hauteur(x, z); };
    persos.ragdolls.decor = [St, Mu, nM](float x, float, float z, float r, std::vector<Ragdolls::Boite>& D) { const auto ajoute = [&](const float* b, float y, float lacet) { if (b[3] <= 0 || std::hypot(b[0] - x, b[2] - z) > r + std::hypot(b[3], b[5]) * 0.5f) return; D.push_back({{b[0], y, b[2]}, {b[3] * 0.5f, b[4] * 0.5f, b[5] * 0.5f}, wr::anim::autour({0, 1, 0}, lacet)}); };
      for (int i = 0; i < g1_structures_count(); ++i) { const float* s = St + i * G1_STRIDE_STRUCTURE; if (s[7] != 2 && s[13] <= 0 && int(s[8]) != 3 /* pont */) ajoute(s, s[1] + s[4] * 0.5f, s[6]); } for (int i = 0; i < nM; ++i) ajoute(Mu + i * G1_STRIDE_MUR, Mu[i * G1_STRIDE_MUR + 1], Mu[i * G1_STRIDE_MUR + 6]);
      const float* C = g1_conteneurs(); for (int i = 0; i < g1_conteneurs_count(); ++i) { const float* c = C + i * G1_STRIDE_CONTENEUR; const float* q = c[6] == 0 ? g1_conteneur_fiche(int(c[0])) : nullptr; if (!q) continue; const float b[6] = {c[1], 0, c[3], q[1], q[2], q[3]}; ajoute(b, c[2] + q[2] * 0.5f, c[4]); } };
    persos.ragdolls.debut(o.dt, S[8], S[9], V); }
  const auto lancer = [](Perso& p, const float* q) { p.e.projete = uint8_t(q[0]); p.e.projT = q[1]; p.e.projDuree = q[2]; p.e.projHaut = q[3]; p.e.projCap = q[4]; };
  const auto place = [&](Perso& p) { if (const int k = persos.modeleArme(p.arme); k >= 0) p.e.bout = persos.armes.modele(k).p[RenduArmes::BOUCHE].z; if (float m[6]; !p.e.vehPosture && !p.e.mort) if (const int n = g1_marches(p.e.x, p.e.y, p.e.z, m)) p.e.marches = {n, m[0], m[1], m[2], m[3], {m[4], 0, m[5]}};   // un escalier : ses pieds en connaissent les marches
    constexpr float D = 0.3f; const float h = hauteur(p.e.x, p.e.z); if (std::fabs(p.e.y - h) < 0.05f && p.e.vehPosture == 0) p.e.pente = {std::clamp((hauteur(p.e.x + D, p.e.z) - hauteur(p.e.x - D, p.e.z)) / (2 * D), -1.f, 1.f), 0, std::clamp((hauteur(p.e.x, p.e.z + D) - hauteur(p.e.x, p.e.z - D)) / (2 * D), -1.f, 1.f)};   // sous ses pieds ; à plat sur un plancher ou à bord
    p.visible = culler_.test_aabb({{p.e.x - 2.2f * eu, p.e.y - 1, p.e.z - 2.2f * eu}, {p.e.x + 2.2f * eu, p.e.y + 2.2f * eu, p.e.z + 2.2f * eu}}); p.distance = std::hypot(p.e.x - o.eye[0], p.e.y - o.eye[1], p.e.z - o.eye[2]) / eu; };
  const auto auVehicule = [&](Perso& p, const float* g) { if (g[12] < 0 || (p.e.mort && g[0] != 0)) return; const bool tue = p.e.mort; p.e.mort = false;   // autour d'un véhicule : portière, siège, volant, coffre
    const wr::veh::Move q = wr::veh::Move(int(g[0])); p.e.vehGeste = uint8_t(g[0]); p.e.vehT = g[1]; p.e.vehPosture = uint8_t(g[2]); p.e.siege = {g[4], g[5], g[6]}; p.e.vehCap = g[7]; p.e.vehMain = {g[13], g[14], g[15]}; p.e.parPortiere = g[36] > 0; p.e.seuil = {g[37], g[38], g[39]}; p.e.seuilDehors = {g[40], g[41], g[42]}; p.e.volantAngle = g[3]; p.e.volant = {g[16], g[17], g[18]}; p.e.volantAxe = {g[19], g[20], g[21]}; p.e.volantR = g[22]; p.e.volantTube = g[24]; p.e.volantPrise = g[25]; p.e.poigneeD = {g[26], g[27], g[28]}; p.e.poigneeSens = {wr::anim::Point{g[29], g[30], g[31]}, wr::anim::Point{g[32], g[33], g[34]}}; p.e.accroupi = false; p.e.garniture = g[45] > 0; p.e.garnitureOu = {g[46], g[47], g[48]}; p.e.garnitureN = {g[49], g[50], g[51]};
    if (p.e.civil && g[52] >= 4) { p.e.battant = uint8_t(g[52]); p.e.battantPrise = g[53]; p.e.battantMain = g[54] > 0; p.e.battantOu = {g[55], g[56], g[57]}; p.e.battantN = {g[58], g[59], g[60]}; p.e.battantD = {g[61], g[62], g[63]}; }   // la main à la portière
    if (const int k = int(g[12]); k < vehicules.nombre()) {   // tout ce qui est donné dans le monde suit la place affichée du véhicule, lissée entre deux pas du cœur
      using wr::anim::Quat; using wr::anim::Point; const float *a = g1_vehicules() + k * G1_STRIDE_VEHICULE, *b = vehicules.ligne(k); const Quat qa{a[5], a[6], a[7], a[4]}, qb{b[5], b[6], b[7], b[4]}, d = qb * inverse(qa); const Point pa{a[1], a[2], a[3]}, pb{b[1], b[2], b[3]};
      for (Point* z : {&p.e.siege, &p.e.volant, &p.e.poigneeD, &p.e.vehMain, &p.e.garnitureOu}) *z = pb + tourner(d, *z - pa); for (Point* z : {&p.e.volantAxe, &p.e.garnitureN, &p.e.poigneeSens[0], &p.e.poigneeSens[1]}) *z = tourner(d, *z);
      if (!wr::veh::stowing(q)) { const Point l = tourner(inverse(qb), p.e.siege - pb); const float haut = vehicules.plafond(int(a[0]), {l.x, l.y + 0.55f, l.z + 0.02f}); if (haut < l.y + 1.3f) { p.e.siege.y -= std::clamp(l.y + 0.87f - haut, 0.f, 0.07f); p.e.plafond = pb.y + haut; } }   // toit mesuré au-dessus de son siège : il s'enfonce dans le coussin, puis courbe le dos
      const Point av = tourner(qb, {0, 0, 1}); p.e.vehCap = std::atan2(av.x, av.z); p.e.volantAngle = b[49]; const Quat inc = qb * wr::anim::autour({0, 1, 0}, -p.e.vehCap); p.penche[0] = inc.w; p.penche[1] = inc.x; p.penche[2] = inc.y; p.penche[3] = inc.z; }
    const bool assis = p.e.vehPosture && (!p.e.vehGeste || (g[1] >= 0 && !wr::veh::leaving(q) && !wr::veh::stowing(q) && g[1] > wr::veh::seated_s(q))); p.assis = assis; const bool passager = p.e.vehPosture == uint8_t(wr::veh::Seat::Passenger); if (assis && !passager && p.e.vehGeste) p.dos = -1; else if (assis && !passager) { p.e.arme = false; p.arme = p.e.armeId = -1; p.dos = -1; }
    if (tue) { p.e.vehPosture = uint8_t(wr::veh::Seat::Passenger); p.e.plafond = std::min(p.e.plafond, p.e.siege.y + 0.62f); p.e.emoi = 0; p.e.vise = false; } };   // tué à sa place : les mains tombent du volant, il s'affaisse en avant, assis
  { const float* A = g1_armes_sol(); for (int i = 0, n = g1_armes_sol_count(); i < n; ++i) { const float* a = A + i * G1_STRIDE_ARME_SOL; const float d = std::hypot(a[1] - o.eye[0], a[2] - o.eye[1], a[3] - o.eye[2]) / eu; if (d < 120) persos.armeAuSol(a, o.dt, d); } }
  // un passager la garde debout entre les genoux ; le conducteur l'a posée à côté de lui
  for (int i = 0; i < nU; ++i) {
    const float* u = U + i * G1_STRIDE_UNITE; const int f = int(u[7]), id = int(u[15]), etat = int(u[8]); if (i != j && cache(f, u[0], u[2])) continue; const bool faction = f >= 0 && f < g1_factions_count(); Perso p; const std::vector<int>& M = persos.deFaction(faction ? g1_faction_id(f) : ""); p.modele = M[size_t(id) % M.size()]; p.arme = int(u[9]);
    p.e.x = u[0]; p.e.y = u[1]; p.e.z = u[2]; p.e.lacet = u[3]; p.e.tangage = u[4]; p.e.pv = u[6]; p.e.boite = u[11]; p.e.mort = etat == 4; lancer(p, u + 61); p.e.accroupi = u[14] == 1; p.e.vise = etat == 1 || etat == 2 || etat == 5; p.e.recharge = u[18]; p.e.lancer = u[19]; p.e.stress = u[20]; p.e.alerte = wr::anim::Alertness(int(u[21])); p.e.adosse = u[22] == 1; p.e.coin = int8_t(std::lround(u[79])); p.e.guet = u[80]; p.e.battant = uint8_t(u[67]); p.e.battantPrise = u[68]; p.e.battantMain = u[69] > 0; p.e.battantOu = {u[70], u[71], u[72]}; p.e.battantN = {u[73], u[74], u[75]}; p.e.battantD = {u[76], u[77], u[78]}; if (p.e.battant) p.e.vise = false; p.e.muret = uint8_t(u[22] > 1 ? u[22] - 1 : 0); p.e.mur = u[23]; p.e.saut = u[24]; p.e.sautCap = u[25]; p.e.sautAvant = u[26]; p.e.sautCourse = u[27] > 0; p.e.radio = u[28] > 0; p.e.poing = u[29] > 0 || persos.famille(int(u[9])) == wr::handling::Family::Pistol; p.e.cac = uint8_t(int(u[31]) & 7); p.e.cacVictime = u[31] >= 8; p.e.cacT = u[32]; p.e.cacX = u[33]; p.e.cacZ = u[34]; p.e.cacCap = u[35]; if (const int q = p.e.cac ? g1_cac_autre(id) : -1; q >= 0 && q < nU) { const float* w = U + q * G1_STRIDE_UNITE; const int g = int(w[7]); const std::vector<int>& X = persos.deFaction(g >= 0 && g < g1_factions_count() ? g1_faction_id(g) : ""); p.e.cacAutre = persos.modele(X[size_t(w[15]) % X.size()]); p.e.cacSol = w[1]; p.e.cacLibre = uint8_t(u[90]); p.cacCle = q; } std::memcpy(p.coup, u + 81, sizeof p.coup); p.e.armeId = p.arme; p.e.famille = persos.famille(p.arme); p.e.change = u[36]; p.e.vide = u[37] > 0; p.e.armeKg = u[58]; p.e.dosKg = u[59]; p.e.bretelleRapide = u[60] > 0; p.balles = u[48]; p.ballesApres = u[49]; p.usure = std::max(0.15f, u[38]); p.dos = u[39] >= 0 ? int(u[39]) : -1; if (u[66] == 1) { p.dos = p.arme; p.e.arme = p.e.vise = false; p.e.dosKg = p.e.armeKg; } else if (u[66] == 2) { p.e.arme = p.e.vise = false; p.arme = p.e.armeId = -1; } else if (u[66] == 3) { p.dos = p.arme; p.e.dosKg = p.e.armeKg; p.e.arme = p.e.vise = p.e.poing = false; p.arme = p.e.armeId = -1; }   /* à la bretelle ; cachée ; l'arme longue vient de tomber, celle de poing est encore à l'étui */ const int kc = int(u[47] > 0 ? u[47] : u[51]) - 1; if (kc >= 0) { p.e.leve = u[50]; if (u[50] != 0) p.e.accroupi = false; p.dos = p.arme; p.e.arme = p.e.vise = false; p.e.dosKg = p.e.armeKg; p.caisse = kc; if (const float* q = p.caisse < g1_conteneurs_count() ? g1_conteneur_fiche(int(g1_conteneurs()[p.caisse * G1_STRIDE_CONTENEUR])) : nullptr) { const float* c = g1_conteneurs() + p.caisse * G1_STRIDE_CONTENEUR; p.e.caisse = {q[1], q[2], q[3]}; p.e.caisseKg = c[9]; p.e.leveS = u[52]; p.e.leveVehicule = u[53] > 0; p.e.leveOu = {u[54], u[55], u[56]}; p.e.caisseLoin = std::hypot(c[1] - u[0], c[3] - u[2]) - q[3] * 0.5f; p.e.caisseCap = c[4]; if (u[50] != 0 && u[53] == 0) { p.e.caissePosee = true; const float d = q[3] * 0.5f + 0.4f; p.e.caisseOu = u[50] > 0 ? wr::anim::Point{c[1], c[2], c[3]} : wr::anim::Point{u[0] + std::sin(u[3]) * d, u[1], u[2] + std::cos(u[3]) * d}; } } }   // une caisse dans les bras : l'arme passe au dos
   
    if (const float* g = Ge ? Ge + i * G1_STRIDE_GESTE : nullptr; g && g[43] > 0) { p.e.lacet = g[44]; p.e.vise = false; }   // le corps suit la portière qu'il referme, la caméra reste libre
    if (Ge) auVehicule(p, Ge + i * G1_STRIDE_GESTE);
    { Coup& c = coups_[id]; p.e.tirs = c.arme == p.arme && c.munitions > int(u[10]) ? std::min(6, c.munitions - int(u[10])) : 0; c = {p.arme, int(u[10])}; } p.e.soin = u[30] == 1 || u[30] == 4 ? 1 : u[30] == 2 ? 2 : 0; if (p.caisse >= 0) p.e.soin = 0; p.e.couche = p.e.mort ? 0.f : u[40]; if (p.e.couche > 0.3f) { p.e.vise = true; p.e.accroupi = false; } place(p);
    float c[4]; couleur(c, faction ? uint32_t(F[f * G1_STRIDE_FACTION + 22]) : 0x9a9a9a); std::memcpy(p.teinte, c, sizeof p.teinte); p.chaleur = u[17]; if (p.e.mort) p.clarte = 0.6f;
    if (o.contours && !p.e.mort && i != j && !inc_.empty()) {   // escouade du joueur (bleu) ; ennemi repéré = cellule confirmée par le brouillard d'information (rouge)
      const int ci = int((u[0] + ox + taille_ / 2) / cell_), cj = int((u[2] + oz + taille_ / 2) / cell_); const bool repere = ci >= 0 && cj >= 0 && ci < n_ && cj < n_ && inc_[size_t(cj) * n_ + ci] < 0.01f; if (f == fj) p.contour = 0x4aa3ff; else if (repere) p.contour = 0xff4a3a; }
    if (i == j) { tirsJoueur = p.e.tirs; armeJoueur = persos.modeleArme(p.arme); if (o.premiere && !p.e.mort) { p.premiere = true; p.distance = 0.5f; if (const float* f = persos.vue.avant; (p.e.leveVehicule ? std::fabs(p.e.leve) : p.e.leve) < 0.25f && !p.e.adosse && p.e.saut <= 0 && !p.e.cac && std::hypot(f[0], f[2]) > 0.05f) p.e.lacet = std::atan2(f[0], f[2]), p.e.regard = true;   // par ses yeux, le corps est toujours sous le regard : sinon on voit l'intérieur de son épaule
      if (!p.e.recharge && p.e.arme) p.e.vise = true; p.visible = !o.lunette; } }
    if (p.e.arme && !p.e.mort && !p.e.vehPosture && p.distance < 60) p.e.libre = g1_canon_libre(id);   // son canon n'entre ni dans un mur ni dans une porte
    const wr::anim::Soldat& s = persos.ajouter(uint32_t(id), p, o.dt, eu); if (i == j) persos.suivi = &s;
    if (i != j && !p.e.mort && persos.armeVue && p.distance > 25 && persos.modeleArme(p.arme) >= 0 && persos.armes.modele(persos.modeleArme(p.arme)).optique >= 0) { const Vec q = point(persos.armeM, persos.armes.modele(persos.modeleArme(p.arme)).p[RenduArmes::LUNETTE] + Vec{0, 0.04f, 0.18f}), v = unitaire(Vec{o.eye[0], o.eye[1], o.eye[2]} - q), z = unitaire(direction(persos.armeM, {0, 0, 1})); const float r = (scal(v, z) - 0.985f) / 0.015f; if (r > 0) effets.reflet(q, r * std::min(3.f, p.distance / 60)); }   // une lunette pointée sur vous luit
    if (p.e.tirs && !p.e.mort && persos.armeVue && p.distance < 200 && eu < 1.01f) effets.tir(persos.armes, persos.modeleArme(p.arme), persos.armeM, p.e.famille == wr::handling::Family::Launcher && persos.armes.modele(persos.modeleArme(p.arme)).id != "m79", p.e.famille == wr::handling::Family::Pistol);
    if (i == j) { joueur[0] = s.position().x; joueur[1] = s.position().y; joueur[2] = s.position().z; joueur[3] = s.lacet(); }
  }
  const int nCi = g1_civils_count(); const float* Ci = passants_.voir(g1_civils(), nCi, G1_STRIDE_CIVIL, -1, g1_ticks(), g1_avance(), PASSANT, ANGLES, LANCE);
  const float* GeC = g1_civils_gestes();
  for (int i = 0; i < nCi; ++i) { const float* c = Ci + i * G1_STRIDE_CIVIL; Perso p; p.modele = persos.civils()[size_t(i) % persos.civils().size()]; p.e.x = c[0]; p.e.y = c[1]; p.e.z = c[2]; p.e.lacet = c[3]; p.e.arme = false; p.e.civil = true; p.e.mort = c[5] == 4; lancer(p, c + 7); std::memcpy(p.coup, c + 12, sizeof p.coup); { static constexpr uint8_t EMOI[] = {0, 0, 1, 5, 0, 2, 4, 4, 0, 5}; p.e.emoi = c[21] > 0.5f ? 3 : c[5] == 8 && c[4] < 0.3f ? 1 : EMOI[std::clamp(int(c[5]), 0, 9)]; } p.e.boite = c[22]; p.e.peur = p.e.emoi == 4 && c[4] < 0.3f; if (p.e.emoi == 4 && !p.e.peur) p.e.emoi = 5; p.e.accroupi = p.e.emoi == 4 && c[4] < 0.3f; if (p.e.emoi >= 3) { p.e.alerte = wr::anim::Alertness::Combat; p.e.stress = 0.8f; } p.chaleur = c[6]; if (p.e.mort) p.clarte = 0.6f;
    static const float HABITS[4][3] = {{0.42f, 0.35f, 0.28f}, {0.29f, 0.35f, 0.42f}, {0.48f, 0.42f, 0.35f}, {0.35f, 0.29f, 0.35f}}; std::memcpy(p.teinte, HABITS[i & 3], sizeof p.teinte); if (GeC) { auVehicule(p, GeC + i * G1_STRIDE_GESTE); if (p.assis || (p.e.vehGeste && p.e.vehT >= 0)) p.e.emoi = 0; }   // les mains à la portière et au volant, plus sur la tête
     place(p); persos.ajouter(0x40000000u + uint32_t(i), p, o.dt, eu); }
  if (o.projetes) for (int i = 0; i < 24; ++i) {   // contrôle visuel : un corps projeté vers l'avant, l'arrière, la gauche (une rangée chacun), à huit instants ; la dernière colonne reste au sol, mort
    static const float T[8] = {0.12f, 0.45f, 0.8f, 1.15f, 1.6f, 2.4f, 3.1f, 1.9f}; Perso p; const float a = joueur[3], g = (float(i % 8) - 3.5f) * 1.7f, d = 7 + float(i / 8) * 3.2f; p.modele = (i % 8 + i / 8 * 3) % persos.nombre(); p.arme = i / 8; p.e.arme = true; p.e.x = joueur[0] + std::sin(a) * d - std::cos(a) * g; p.e.z = joueur[2] + std::cos(a) * d + std::sin(a) * g; p.e.y = hauteur(p.e.x, p.e.z);
    p.e.lacet = a + 1.5708f; p.e.projete = 1; p.e.projDuree = 1.1f; p.e.projHaut = 1.2f; p.e.projT = T[i % 8]; p.e.projCap = p.e.lacet + (i / 8 == 0 ? 0.f : i / 8 == 1 ? 3.14159f : 1.5708f); p.e.mort = i % 8 == 7; p.e.armeId = p.arme; p.e.famille = persos.famille(p.arme); place(p); persos.ajouter(0x6c000000u + uint32_t(i), p, o.dt, 1); }
  if (o.vitrine) for (int i = 0; i < 12; ++i) {   // contrôle visuel : chaque modèle, une situation par place ; les rangs qui marchent tournent en rond
    Perso p; const float a = joueur[3], g = float(i % 6) * 1.3f - 3.2f, d = i < 6 ? 3.f : 6.f, t = o.temps; p.modele = i % persos.nombre(); p.arme = i % std::max(1, g1_armes_count()); p.e.arme = i < 8; const bool marche = i == 1 || i == 2 || i == 7 || i == 9; const float r = marche ? 0.9f + (i == 2 ? 1.2f : 0.f) : 0, w = marche ? (i == 2 ? 2.4f : 1.5f) : 0;
    p.e.x = joueur[0] + std::sin(a) * d + std::cos(a) * g + std::sin(w * t) * r; p.e.z = joueur[2] + std::cos(a) * d - std::sin(a) * g + std::cos(w * t) * r; p.e.y = hauteur(p.e.x, p.e.z); p.e.lacet = marche ? w * t + 1.5708f : a + 3.14159f; p.e.vise = i == 0 || i == 3 || i == 4 || i == 5; p.e.accroupi = i == 3; p.e.recharge = i == 4 ? 3 - std::fmod(t, 3.f) : 0; p.e.lancer = i == 5 && std::fmod(t, 4.f) < 1.5f ? 1.f : 0.f; p.e.mort = i == 6; p.e.peur = i == 10; if (i == 4) p.arme = int(t / 3) % std::max(1, g1_armes_count()); p.e.armeId = p.arme; p.e.famille = persos.famille(p.arme); p.e.poing = p.e.famille == wr::handling::Family::Pistol; p.e.vide = int(t / 3) & 1;   // la quatrième place recharge chaque arme à son tour
    p.balles = p.e.vide ? 0.f : 0.3f;
    if (i == 0) { p.e.adosse = true; p.e.vise = false; p.e.mur = p.e.lacet; } if (i == 7) { p.e.vise = true; p.e.lacet = a + 3.14159f; }   // dos à un mur ; tourne en rond sans quitter sa cible des yeux
    if (i == 1) { const float u = std::fmod(t, 3.f) / wr::anim::VAULT_STAND.duration_s, x = u < 1 ? (u < wr::anim::VAULT_STAND.over ? -wr::anim::VAULT_BEFORE_M * (1 - u / wr::anim::VAULT_STAND.over) : wr::anim::VAULT_AFTER_M * (u - wr::anim::VAULT_STAND.over) / (1 - wr::anim::VAULT_STAND.over)) : 0;   // enjambe un appui, vu de profil, puis attend dessus
      p.e.x = joueur[0] + std::sin(a) * d + std::cos(a) * (g + x); p.e.z = joueur[2] + std::cos(a) * d - std::sin(a) * (g + x); p.e.y = hauteur(p.e.x, p.e.z); p.e.lacet = p.e.sautCap = a + 1.5708f; p.e.saut = u < 1 ? std::max(1e-3f, u) : 0; }
    p.teinte[1] = p.teinte[2] = 0.2f; p.usure = 0.4f; if (i == 2 || i == 8 || i == 9 || i == 11) p.dos = (i * 7 + 27) % std::max(1, g1_armes_count()); if ((i == 3 || i == 7) && !p.e.recharge) { const int a0 = int(t / 4) * 5 + i; p.arme = p.e.armeId = a0 % std::max(1, g1_armes_count()); p.e.famille = persos.famille(p.arme); p.e.poing = p.e.famille == wr::handling::Family::Pistol; p.e.tirs = std::fmod(t, 1.4f) < o.dt; }
    place(p); persos.ajouter(0x60000000u + uint32_t(i), p, o.dt, 1); if (p.e.tirs && persos.armeVue) effets.tir(persos.armes, persos.modeleArme(p.arme), persos.armeM, p.e.famille == wr::handling::Family::Launcher, p.e.poing); }
  if (o.vitrine && std::fmod(o.temps, 6.f) < o.dt) { const float a = joueur[3], x = joueur[0] + std::sin(a) * 16, z = joueur[2] + std::cos(a) * 16; effets.explosion({x, hauteur(x, z), z}, 0, 7, 0, 0, ""); }
  if (o.vitrine) for (int i = 0; i < 10; ++i) {   // corps à corps : les cinq paires, en boucle
    const int g = i / 2 + 1; const bool v = i & 1; const wr::melee::Timing& T = wr::melee::TIMINGS[g]; const float a = joueur[3], c = a + 1.5708f, lat = float(g) * 3.6f - 11.5f, d = 9.5f, t = std::fmod(o.temps, 8.f), D = T.duration(); const auto q = wr::melee::path(wr::melee::Move(g), v, std::min(t, D)); Perso p; p.modele = (v ? 3 : 0) % persos.nombre(); p.arme = v ? 1 : 0;
    p.e.cacX = joueur[0] + std::sin(a) * d + std::cos(a) * lat; p.e.cacZ = joueur[2] + std::cos(a) * d - std::sin(a) * lat; p.e.cacCap = c; p.e.x = p.e.cacX + q.x * std::cos(c) + q.z * std::sin(c); p.e.z = p.e.cacZ - q.x * std::sin(c) + q.z * std::cos(c); p.e.y = hauteur(p.e.x, p.e.z); p.e.lacet = c + (v && T.face_to_face ? 3.14159f : 0.f);
    if (t < D || (v && T.lethal)) { p.e.cac = uint8_t(g); p.e.cacVictime = v; p.e.cacT = std::min(t, D); p.e.cacAutre = persos.modele((v ? 0 : 3) % persos.nombre()); p.e.cacSol = p.e.y; } p.e.mort = v && T.lethal && t >= T.seconds(T.final_hit()); p.teinte[v ? 2 : 0] = 0.6f; place(p); persos.ajouter(0x68000000u + uint32_t(i), p, o.dt, 1); }
  if (o.chargeurs && persos.armes.pret()) { std::vector<int> G; for (int i = 0; i < persos.armes.nombre(); ++i) if (persos.armes.modele(i).cartouche >= 0) G.push_back(i);   // contrôle visuel : chaque chargeur, à part de son arme, plein, à moitié, presque vide ; bouche tournée vers l'œil, quinze armes par page
    const float a = std::atan2(-o.view[2], -o.view[10]), sa = std::sin(a), ca = std::cos(a); for (size_t i = 0, j = size_t(o.chargeurs - 1) * 15; i < 15 && j < G.size(); ++i, ++j) for (int k = 0; k < 3; ++k) { const RenduArmes::Modele& m = persos.armes.modele(G[j]); const float g = (float(i % 5) - 2.f) * 0.5f + float(k - 1) * 0.14f, h = 0.36f - float(i / 5) * 0.4f, d = 1.5f, s = m.id == "bren_mk2" ? -1.f : 1.f, ct = std::cos(0.9f), st = std::sin(0.9f);
      const Vec X{ca, 0, -sa}, av{-sa, 0, -ca}, Y = Vec{av.x * st, ct, av.z * st} * s, Z = vect(X * -1, Y) * 1.f, x = vect(Y, Z), c = m.p[RenduArmes::CHARGEUR]; Vec q{o.eye[0] + sa * d + ca * g, o.eye[1] + h, o.eye[2] + ca * d - sa * g}; q = q - x * c.x - Y * c.y - Z * c.z; const float M[12] = {x.x, Y.x, Z.x, q.x, x.y, Y.y, Z.y, q.y, x.z, Y.z, Z.z, q.z}; persos.armes.chargeur(G[j], M, {1, 0.3f, 0.3f}, 1, k == 0 ? 1.f : k == 1 ? 0.5f : 0.1f); } }
  if (o.armurerie && persos.armes.pret()) { const int n = persos.armes.nombre(), L = 8; const float a = joueur[3];   // contrôle visuel : tous les modèles accrochés devant le joueur, de profil
    for (int i = 0; i < n; ++i) { const RenduArmes::Modele& m = persos.armes.modele(i); const float g = (float(i % L) - 3.5f) * 1.05f, h = 0.35f + float(i / L) * 0.42f, d = 6.5f, k = m.taille < 0.45f ? std::min(8.f, 0.4f / m.taille) : 1.f, sa = std::sin(a), ca = std::cos(a), M[12] = {k * sa, 0, k * ca, joueur[0] + sa * d + ca * g, 0, k, 0, hauteur(joueur[0], joueur[2]) + h, k * ca, 0, -k * sa, joueur[2] + ca * d - sa * g}; persos.armes.ajouter(i, M, {1, 0.3f, 0.5f}, 1); } }
  if (!o.toutesTuiles) { const auto vu = [&](float x, float y, float z, float r) { return culler_.test_aabb({{x - r, y - r, z - r}, {x + r, y + 2 * r, z + r}}); }; conteneurs.ajouter(persos, o.eye, o.dt, vu); conteneurs.coffres(persos, o.eye, vu); munitions.ajouter(vehicules, effets, o.eye, o.dt, o.munitions, o.view, vu); } else munitions.modeles.debut();
  // grenades en vol : le modèle, qui tourne sur lui-même
  { const float* P = g1_projectiles(); for (int i = 0; i < g1_projectiles_count(); ++i) { const float* p = P + i * G1_STRIDE_PROJECTILE; const int m = p[6] > 0 ? persos.modeleArme(int(p[7])) : -1; if (m < 0) continue; const bool main = p[6] > 1.5f; const float v = std::sqrt(p[3] * p[3] + p[4] * p[4] + p[5] * p[5]); if (!main) continue; const float t = v > 0.6f ? o.temps * 9 : 1.2f, c = std::cos(t), s = std::sin(t), l = std::atan2(p[3], p[5]), cl = std::cos(l), sl = std::sin(l), M[12] = {cl, sl * s, sl * c, p[0], 0, c, -s, p[1] + 0.03f, -sl, cl * s, cl * c, p[2]}; persos.armes.ajouter(m, M, {1, 0.3f, 0.3f}, std::hypot(p[0] - o.eye[0], p[1] - o.eye[1], p[2] - o.eye[2])); } }
  if (o.nappe) { const float a = joueur[3], x = joueur[0] + std::sin(a) * 9 - std::cos(a) * 1.5f, z = joueur[2] + std::cos(a) * 9 + std::sin(a) * 1.5f; effets.nappe({x, hauteur(x, z), z}, o.nappe == 1 ? 3.f : 7.f, o.nappe == 1, 3 + o.temps, 20); }   // contrôle visuel
  { const float* Q = g1_nappes(); for (int i = 0; i < g1_nappes_count(); ++i) { const float* q = Q + i * G1_STRIDE_NAPPE; effets.nappe({q[0], q[1], q[2]}, q[3], q[4] > 0, q[5], q[6]); } }
  for (const auto& c : persos.chutes) effets.chargeur(persos.armes, c.arme, c.m);
  effets.pas(o.dt, [&](float x, float z) { return hauteur(x, z); }, persos.armes, o.eye);
  persos.envoyer(); const auto u1 = [&] { uniformes(o.eye, E, th); float p[4] = {2.5f, 0, 0, 0}; bgfx::setUniform(uContour_, p); };
  const uint32_t stencilEcrit = BGFX_STENCIL_TEST_ALWAYS | BGFX_STENCIL_FUNC_REF(1) | BGFX_STENCIL_FUNC_RMASK(0xff) | BGFX_STENCIL_OP_FAIL_S_KEEP | BGFX_STENCIL_OP_FAIL_Z_KEEP | BGFX_STENCIL_OP_PASS_Z_REPLACE;
  if (ombreP_[3] > 0) { passeOmbre_ = true; for (int i = 0; i < 2; ++i) { const bgfx::ViewId v = bgfx::ViewId(VUE_OMBRE + i); vehicules.dessinerOmbres(v, u1); persos.dessiner(v, BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_LESS, BGFX_STENCIL_NONE, u1); if (!i) { conteneurs.modeles.dessiner(v, BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_LESS, BGFX_STENCIL_NONE, u1, BGFX_STENCIL_NONE); munitions.modeles.dessiner(v, BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_LESS, BGFX_STENCIL_NONE, u1, BGFX_STENCIL_NONE); } } passeOmbre_ = false; }
  vehicules.dessiner(VUE_SCENE, opaque, u1); persos.dessiner(VUE_SCENE, opaque, stencilEcrit, u1); conteneurs.modeles.dessiner(VUE_SCENE, opaque, BGFX_STENCIL_NONE, u1, stencilEcrit); munitions.modeles.dessiner(VUE_SCENE, opaque, BGFX_STENCIL_NONE, u1, BGFX_STENCIL_NONE);
  const uint32_t stencilContour = BGFX_STENCIL_TEST_NOTEQUAL | BGFX_STENCIL_FUNC_REF(1) | BGFX_STENCIL_FUNC_RMASK(0xff) | BGFX_STENCIL_OP_FAIL_S_KEEP | BGFX_STENCIL_OP_FAIL_Z_KEEP | BGFX_STENCIL_OP_PASS_Z_KEEP;
  if (!o.flir) persos.contours(VUE_CONTOUR, BGFX_STATE_WRITE_RGB | BGFX_STATE_DEPTH_TEST_GREATER | BGFX_STATE_BLEND_ALPHA, stencilContour, u1);
  // ---- camions
  std::vector<Inst> cam; const float* Cv = g1_convois(); const int nC = g1_convois_count();
  for (int i = 0; i < nC; ++i) {
    const float* c = Cv + i * G1_STRIDE_CONVOI; if (c[7] == 1 || cache(int(c[4]), c[0], c[2]) || (vehicules.pret() && g1_convoi_modele(i) >= 0)) continue; Inst in; trs(in.m, c[0], c[1], c[2], c[3], 0, 2.4f, 2.2f, 6.5f);
    int f = int(c[4]); if (o.flir) temperature(in.c, c[7] == 2 ? 1.f : 0.75f); else couleur(in.c, c[7] == 2 ? 0x262220 : uint32_t(F[f * G1_STRIDE_FACTION + 22])); cam.push_back(in);
  }
  soumettre(VUE_SCENE, pInstance_, cam, vbBoite_, opaque | BGFX_STATE_CULL_CW);
  // ---- lignes : routes drapées et traceurs des projectiles
  struct LV { float x, y, z; uint32_t abgr; }; std::vector<LV> L; const float* R = g1_routes(); const int nR = g1_routes_count();
  if (!o.flir) for (int i = 0; i < nR; ++i) {
    const float* r = R + i * G1_STRIDE_ROUTE; uint32_t c = r[4] ? 0xff3030c0 : 0x80c0d0d8;
    L.push_back({r[0], hauteur(r[0], r[1]) + 0.25f, r[1], c}); L.push_back({r[2], hauteur(r[2], r[3]) + 0.25f, r[3], c});
  }
  const float* P = g1_projectiles(); const int nP = g1_projectiles_count();
  for (int i = 0; i < nP; ++i) {
    const float* p = P + i * G1_STRIDE_PROJECTILE; if (p[8] >= 0 && !munitions.traceuse(int(p[8]))) continue; float v = std::max(1.f, std::sqrt(p[3] * p[3] + p[4] * p[4] + p[5] * p[5])), l = p[6] > 1.5f ? 0.15f : std::min(12.f, v * 0.02f);
    L.push_back({p[0], p[1], p[2], o.flir ? 0xffffffffu : 0xff7ad2ffu}); L.push_back({p[0] - p[3] / v * l, p[1] - p[4] / v * l, p[2] - p[5] / v * l, o.flir ? 0x80ffffffu : 0x407ad2ffu});
  }
  if (!L.empty() && bgfx::getAvailTransientVertexBuffer(uint32_t(L.size()), lCouleur_) >= L.size()) {
    bgfx::TransientVertexBuffer tvb; bgfx::allocTransientVertexBuffer(&tvb, uint32_t(L.size()), lCouleur_); std::memcpy(tvb.data, L.data(), L.size() * sizeof(LV));
    float id[16]; trs(id, 0, 0, 0, 0, 0, 1, 1, 1); bgfx::setTransform(id); bgfx::setVertexBuffer(0, &tvb);
    bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_DEPTH_TEST_LESS | BGFX_STATE_PT_LINES | BGFX_STATE_BLEND_ALPHA); bgfx::submit(VUE_SCENE, pCouleur_);
  }
  // ---- eau (dernière : transparente ; froide en thermique)
  if (eau_ > -1) {
    std::vector<Inst> e(1); trs(e[0].m, -ox, eau_ - 0.05f, -oz, 0, 0, taille_, 0.05f, taille_); if (o.flir) temperature(e[0].c, 0.05f); else couleur(e[0].c, 0x2a5a6e, 1, 0.82f);
    soumettre(VUE_SCENE, pInstance_, e, vbBoite_, BGFX_STATE_WRITE_RGB | BGFX_STATE_DEPTH_TEST_LESS | BGFX_STATE_BLEND_ALPHA | BGFX_STATE_CULL_CW);
  }
  vehicules.dessinerVitres(VUE_SCENE, u1);
  // ---- repères : endroit de l'ordre de chaque escouade (jaune : celle choisie, rouge : ordre rompu ou sans réponse), escouade choisie ; éclairs d'explosion
  const uint64_t voile = BGFX_STATE_WRITE_RGB | BGFX_STATE_DEPTH_TEST_LESS | BGFX_STATE_BLEND_ALPHA; std::vector<Inst> an, fl;
  if (!o.flir) { const float* q = g1_escouades(); const float e = o.echelleUnites;
    for (int i = 0; i < g1_escouades_count(); ++i, q += G1_STRIDE_ESCOUADE) { const bool choisie = int(q[0]) == o.escouade; Inst in;
      if (q[5] > 0) { trs(in.m, q[7], hauteur(q[7], q[8]) + 0.15f, q[8], 0, 0, e, 1, e); couleur(in.c, q[6] >= 4 ? 0xe2463b : choisie ? 0xf2c230 : 0x5dade2, 1, 0.85f); an.push_back(in); }
      if (choisie) { trs(in.m, q[1], q[2] + 2.4f * e, q[3], 0.785f, 0, 0.22f * e, 0.22f * e, 0.22f * e); couleur(in.c, 0xf2c230); fl.push_back(in); } } }
  soumettre(VUE_SCENE, pInstance_, an, vbAnneau_, voile); soumettre(VUE_SCENE, pInstance_, fl, vbBoite_, opaque | BGFX_STATE_CULL_CW); image(o, E);
  // ---- post-traitement vers l'écran : copie, ou vision thermique FLIR
  bgfx::setViewName(VUE_POST, "post"); bgfx::setViewRect(VUE_POST, 0, 0, uint16_t(o.largeur), uint16_t(o.hauteur)); bgfx::setViewTransform(VUE_POST, nullptr, nullptr);
  bgfx::setViewClear(VUE_POST, BGFX_CLEAR_NONE); bgfx::touch(VUE_POST);
  float tp[4] = {o.temps, 3.0f, 0, 0}; bgfx::setUniform(uThermique_, tp); bgfx::setUniform(uVisee_, o.visee, 7); bgfx::setTexture(0, sGBuffer_, o.flir ? tFx_ : tImage_); bgfx::setTexture(1, sBruit_, tBruit_);
  triangle(VUE_POST, o.flir ? pThermique_ : o.visee[2] > 0 || o.visee[3] > 0.001f ? pVisee_ : pCopie_, BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A);
}
void RenduMonde::triangle(bgfx::ViewId vue, bgfx::ProgramHandle p, uint64_t etat) {   // plein écran
  if (bgfx::getAvailTransientVertexBuffer(3, lEcran_) != 3) return; const bool bas = bgfx::getCaps()->originBottomLeft; struct E5 { float x, y, z, u, v; }; const E5 tri[3] = {{-1, -1, 0, 0, bas ? 0.f : 1.f}, {3, -1, 0, 2, bas ? 0.f : 1.f}, {-1, 3, 0, 0, bas ? 2.f : -1.f}};
  bgfx::TransientVertexBuffer tvb; bgfx::allocTransientVertexBuffer(&tvb, 3, lEcran_); std::memcpy(tvb.data, tri, sizeof tri); bgfx::setVertexBuffer(0, &tvb); bgfx::setState(etat); bgfx::submit(vue, p);
}
void RenduMonde::epave(Vec p, int id) {
  for (int i = 0; i < vehicules.nombre(); ++i) if (const float* v = vehicules.ligne(i); int(v[46]) == id) { const float* F = g1_vehicule_fiche(int(v[0])); effets.epave(p, F[0] == 1 && F[13] > 20000 ? "char" : g1_vehicule_modele_id(int(v[0])), int(F[0]), F[13]); return; }
  effets.lancer("voiture", p, {0, 1, 0}, {}, 1);
}
void RenduMonde::image(const OptionsRendu& o, const Eclairage& E) {   // scène lissée → rotors et particules → réfractions → halo → assemblage avec flou de mouvement
  const int W = o.largeur, H = o.hauteur; const float th = o.flir ? 1.f : 0.f; const bool bas = bgfx::getCaps()->originBottomLeft; const auto vue = [&](bgfx::ViewId v, bgfx::FrameBufferHandle f, int k, const char* nom) { bgfx::setViewName(v, nom); bgfx::setViewFrameBuffer(v, f); bgfx::setViewRect(v, 0, 0, uint16_t(std::max(1, W >> k)), uint16_t(std::max(1, H >> k))); bgfx::setViewMode(v, bgfx::ViewMode::Sequential); };
  vue(VUE_FX, fbFx_, 0, "effets"); bgfx::setViewClear(VUE_FX, BGFX_CLEAR_NONE); bgfx::setViewTransform(VUE_FX, o.view, o.proj); vue(VUE_ONDE, fbOnde_, 1, "refractions"); bgfx::setViewClear(VUE_ONDE, uint16_t(BGFX_CLEAR_COLOR), 0u, 1.f, uint8_t(0)); bgfx::setViewTransform(VUE_ONDE, o.view, o.proj); bgfx::touch(VUE_ONDE);
  bgfx::setTexture(0, sGBuffer_, fbCouleur_); triangle(VUE_FX, pCopie_, BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A);
  float u[16] = {0, o.halo, 0, o.temps, o.dt, 0, 0, bas ? 1.f : -1.f}; const auto commun = [&] { uniformes(o.eye, E, th); bgfx::setTexture(0, sScene_, fbCouleur_); bgfx::setUniform(uImage_, u, 4); };
  if (const uint32_t n = uint32_t(vehicules.disques.size()); n && bgfx::getAvailInstanceDataBuffer(n, sizeof(RenduVehicules::Disque)) >= n) { auto& D = vehicules.disques; std::sort(D.begin(), D.end(), [&](const auto& a, const auto& b) { return std::hypot(a.a[0] - o.eye[0], a.a[1] - o.eye[1], a.a[2] - o.eye[2]) > std::hypot(b.a[0] - o.eye[0], b.a[1] - o.eye[1], b.a[2] - o.eye[2]); }); bgfx::InstanceDataBuffer b; bgfx::allocInstanceDataBuffer(&b, n, sizeof(RenduVehicules::Disque)); std::memcpy(b.data, D.data(), n * sizeof(RenduVehicules::Disque)); commun(); bgfx::setVertexBuffer(0, vbQuad_); bgfx::setInstanceDataBuffer(&b); bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_INV_SRC_ALPHA)); bgfx::submit(VUE_FX, pRotor_); }
  effets.pose = o.dt > 1e-4f ? o.flouMouvement : 0; if (o.particules) effets.dessiner(VUE_FX, VUE_ONDE, o.eye, o.view, commun); if (o.flir) return;
  // halo : seuil juste au-dessus du blanc, cinq réductions, quatre remontées ajoutées
  for (int k = 0; k < NIVEAUX; ++k) { const bgfx::ViewId v = bgfx::ViewId(VUE_HALO + k); vue(v, fbHalo_[k], k + 1, "halo"); bgfx::setViewClear(v, BGFX_CLEAR_NONE); bgfx::setViewTransform(v, nullptr, nullptr); const float q[4] = {k ? 1.f : 0.f, 1.f / float(std::max(1, W >> k)), 1.f / float(std::max(1, H >> k)), 1.0f}; bgfx::setUniform(uHalo_, q); bgfx::setTexture(0, sScene_, k ? tHalo_[k - 1] : tFx_); triangle(v, pHalo_, BGFX_STATE_WRITE_RGB); }
  for (int k = NIVEAUX - 2; k >= 0; --k) { const bgfx::ViewId v = bgfx::ViewId(VUE_HALO + NIVEAUX + NIVEAUX - 2 - k); vue(v, fbHalo_[k], k + 1, "halo"); bgfx::setViewClear(v, BGFX_CLEAR_NONE); bgfx::setViewTransform(v, nullptr, nullptr); const float q[4] = {2, 1.f / float(std::max(1, W >> (k + 2))), 1.f / float(std::max(1, H >> (k + 2))), 0}; bgfx::setUniform(uHalo_, q); bgfx::setTexture(0, sScene_, tHalo_[k + 1]); triangle(v, pHalo_, BGFX_STATE_WRITE_RGB | BGFX_STATE_BLEND_ADD); }
  // assemblage. Le flou vaut le trajet pendant la pose, quelle que soit la cadence d'affichage
  float vp[16], inv[16]; bx::mtxMul(vp, o.view, o.proj); bx::mtxInverse(inv, vp); const float *S = g1_etat(), dx = S[8] - originePrec_[0], dz = S[9] - originePrec_[1], saut = std::hypot(o.eye[0] + dx - oeilPrec_[0], o.eye[1] - oeilPrec_[1], o.eye[2] + dz - oeilPrec_[2]); const bool flou = precedent_ && o.dt > 1e-4f && saut < 400 * o.dt + 0.5f && !o.toutesTuiles;
  u[0] = flou ? std::min(1.f, o.flouMouvement / o.dt) : 0; u[2] = effets.ondes ? 1.f : 0.f; u[5] = o.premiere ? 1.4f : 0.3f; u[8] = dx; u[9] = dz;
  auto& M = vehicules.mobiles; std::sort(M.begin(), M.end(), [](const auto& a, const auto& b) { return a.d < b.d; }); if (M.size() > 19) M.resize(19);
  { auto& B = persos.membres; const size_t place = std::min<size_t>(10, 19 - M.size()); std::sort(B.begin(), B.end(), [](const auto& a, const auto& b) { return a.vite / (a.d + 1) > b.vite / (b.d + 1); }); if (B.size() > place) B.resize(place);   // les plus visibles d'abord
    for (const auto& b : B) { RenduVehicules::Mobile q{}; const Vec l = b.b - b.a, y = unitaire(l), x = unitaire(vect(std::fabs(y.y) < 0.9f ? Vec{0, 1, 0} : Vec{1, 0, 0}, y)), z = vect(x, y), m = (b.a + b.b) * 0.5f; const Vec e[3] = {x * (1 / b.r), y * (1 / (longueur(l) * 0.5f + b.r * 0.5f)), z * (1 / b.r)}; for (int a = 0; a < 3; ++a) { q.m[a * 4] = e[a].x; q.m[a * 4 + 1] = e[a].y; q.m[a * 4 + 2] = e[a].z; q.m[a * 4 + 3] = -scal(e[a], m); }
      q.v[0] = b.v.x; q.v[1] = b.v.y; q.v[2] = b.v.z; q.w[0] = b.w.x; q.w[1] = b.w.y; q.w[2] = b.w.z; q.c[0] = b.c.x; q.c[1] = b.c.y; q.c[2] = b.c.z; q.c[3] = b.r * 0.7f; q.d = std::sqrt((b.c.x - o.eye[0]) * (b.c.x - o.eye[0]) + (b.c.y - o.eye[1]) * (b.c.y - o.eye[1]) + (b.c.z - o.eye[2]) * (b.c.z - o.eye[2])); M.push_back(q); } }
  float mob[480] = {}; const int nm = std::min<int>(19, int(M.size())); u[6] = float(nm);
  for (int i = 0; i < nm; ++i) { const auto& q = M[size_t(i)]; float* m = mob + i * 24; std::memcpy(m, q.m, 48); std::memcpy(m + 12, q.v, 32); m[15] = m[19] = 0; if (q.c[3] <= 0) continue; const float *c = q.c, *w = q.w, vc[3] = {q.v[0] + w[1] * c[2] - w[2] * c[1], q.v[1] + w[2] * c[0] - w[0] * c[2], q.v[2] + w[0] * c[1] - w[1] * c[0]};
    const auto ecran = [&](const float* P, float x, float y, float z, float* r) { r[2] = P[3] * x + P[7] * y + P[11] * z + P[15]; const float k = 0.5f / std::max(0.05f, r[2]); r[0] = (P[0] * x + P[4] * y + P[8] * z + P[12]) * k + 0.5f; r[1] = (P[1] * x + P[5] * y + P[9] * z + P[13]) * k * (bas ? 1.f : -1.f) + 0.5f; };
    float a[3], b[3]; ecran(vp, c[0], c[1], c[2], a); ecran(vpPrec_, c[0] - vc[0] * o.dt + dx, c[1] - vc[1] * o.dt, c[2] - vc[2] * o.dt + dz, b); if (a[2] < 0.3f || b[2] < 0.3f) continue; m[15] = a[0] - b[0]; m[19] = a[1] - b[1]; m[20] = a[0]; m[21] = a[1]; m[22] = q.c[3] * std::fabs(o.proj[5]) * 0.5f / a[2]; m[23] = q.d; }
  if (!o.premiere && o.dt > 1e-4f) { const float *j = joueur, v[3] = {(j[0] + S[8] - joueurPrec_[0]) / o.dt, (j[1] - joueurPrec_[1]) / o.dt, (j[2] + S[9] - joueurPrec_[2]) / o.dt}; if (std::hypot(v[0], v[1], v[2]) < 15) { float* m = mob + nm * 24; const float r = 1 / 0.75f; m[0] = r; m[3] = -j[0] * r; m[5] = 1; m[7] = -(j[1] + 1); m[10] = r; m[11] = -j[2] * r; std::memcpy(m + 12, v, 12); u[6] = float(nm + 1); } } joueurPrec_[0] = joueur[0] + S[8]; joueurPrec_[1] = joueur[1]; joueurPrec_[2] = joueur[2] + S[9];   // le joueur suivi par la caméra reste net
  vue(VUE_IMAGE, fbImage_, 0, "assemblage"); bgfx::setViewClear(VUE_IMAGE, BGFX_CLEAR_NONE); bgfx::setViewTransform(VUE_IMAGE, nullptr, nullptr); uniformes(o.eye, E, th); bgfx::setUniform(uImage_, u, 4); bgfx::setUniform(uMobile_, mob, 120); bgfx::setUniform(uRayons_, inv); bgfx::setUniform(uVpPrec_, vpPrec_); bgfx::setTexture(0, sScene_, tFx_); bgfx::setTexture(1, sOnde_, tOnde_); bgfx::setTexture(2, sHalo_, tHalo_[0]); triangle(VUE_IMAGE, pImage_, BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A);
  std::memcpy(vpPrec_, vp, sizeof vp); std::memcpy(oeilPrec_, o.eye, sizeof oeilPrec_); originePrec_[0] = S[8]; originePrec_[1] = S[9]; precedent_ = true;
}

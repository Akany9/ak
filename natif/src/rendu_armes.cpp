#include "rendu_armes.hpp"
#include <wr/wr_soldats.hpp>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <bx/math.h>
#include "shaders_g1.hpp"
namespace fs = std::filesystem;
float longueur(Vec a) { return std::sqrt(scal(a, a)); }
Vec unitaire(Vec a) { const float l = longueur(a); return l > 1e-9f ? a * (1 / l) : Vec{0, 1, 0}; }
static constexpr int TOILE = 7, CUIR = 8;                                    // rangs dans MATIERES (outils/blender/formes.py)

static const char* douilleDe(const std::string& s) {   // calibre, DÉCLARÉ ; revolver, fusil à canon basculant, lanceurs : rien n'est éjecté
  const auto est = [&](std::initializer_list<const char*> l) { for (const char* x : l) if (s.find(x) != std::string::npos) return true; return false; };
  if (est({"webley", "double_", "sawed", "m79", "rpg", "panzerfaust", "bazooka", "law", "gustaf", "sa7", "grenade", "opt_", "douille"})) return "";
  if (est({"remington_870"})) return "douille_12";
  if (est({"makarov", "tt33", "browning_hp", "star_bm", "m1911", "p38", "beretta", "uzi", "mat_49", "sten", "fbp", "mp40", "ppsh", "thompson", "skorpion"})) return "douille_9x19";
  if (est({"ak74", "m16", "galil"})) return "douille_545x39";
  return est({"akm", "type_56", "vz_58", "sks", "rpd", "carbine"}) ? "douille_762x39" : "douille_762x51";
}

void RenduArmes::init(const std::string& assets, const char* fichier) {
  const fs::path f = fs::path(assets) / fichier; if (assets.empty() || !fs::exists(f)) { std::printf("armes : modèles simples (assets/%s absent)\n", fichier); return; }
  std::ifstream e(f, std::ios::binary); const std::vector<uint8_t> o(std::istreambuf_iterator<char>(e), {}); size_t c = 0; bool bon = true;
  const auto lire = [&](void* d, size_t n) { if (!bon || n > o.size() - c) { bon = false; std::memset(d, 0, n); return; } std::memcpy(d, o.data() + c, n); c += n; };
  uint32_t t[7]; lire(t, sizeof t); const uint32_t cote = t[2], couches = t[3], bc1 = t[4], bc5 = t[5], armes = t[6]; if (!bon || std::memcmp(t, "WRAR", 4) || t[1] < 1 || t[1] > 2 || couches < 3 || couches > 64 || cote > 4096 || armes > 4096) { std::fprintf(stderr, "%s illisible\n", fichier); return; }
  std::vector<float> g(couches); lire(g.data(), couches * 4); for (float x : g) { const int k = std::clamp(int(x * 0.5f), 0, 15); genres_.push_back(uint8_t(k * 16 + int(std::clamp(x - 2.f * float(k), 0.f, 1.f) * 15 + 0.5f))); }
  const size_t tex = c; if (size_t(bc1) + bc5 + bc5 / 2 > o.size() - c) { std::fprintf(stderr, "%s tronqué\n", fichier); genres_.clear(); return; } c += size_t(bc1) + bc5 + bc5 / 2;
  std::vector<Som> S; std::vector<uint32_t> I; std::vector<Modele> L; std::vector<std::array<std::string, 2>> noms;
  for (uint32_t a = 0; a < armes && bon; ++a) {
    Modele m; char id[25] = {}; float x[2]; uint32_t y[2]; lire(id, 24); lire(x, 8); lire(y, 8); m.id = id; m.taille = x[0]; m.course = x[1]; m.verrou = int(y[0]); lire(m.p, sizeof m.p); noms.push_back({});
    if (t[1] >= 2) { char c0[25] = {}, c1[25] = {}; uint32_t z[2]; lire(c0, 24); lire(c1, 24); lire(z, 8); if (z[0] > 256) { bon = false; break; } noms.back() = {c0, c1}; m.fixe = z[1] & 1; m.ouvert = z[1] & 2; m.places.resize(z[0]); static_assert(sizeof(Place) == 16); lire(m.places.data(), z[0] * sizeof(Place)); }   // cartouche, lame-chargeur, puis les places, du fond vers la bouche
    for (int p = 0; p < 3; ++p) if (y[1] >> p & 1) for (int l = 0; l < 3 && bon; ++l) {
      uint32_t n[2]; lire(n, 8); if (n[0] > 65535 || n[1] > 1u << 22) { bon = false; break; } const uint32_t base = uint32_t(S.size()); m.lod[p][l] = {uint32_t(I.size()), n[1]};
      struct { int16_t p[3]; int8_t n[2]; uint16_t uv[2]; uint8_t a[4]; } b; static_assert(sizeof b == 16);
      for (uint32_t k = 0; k < n[0] && bon; ++k) { lire(&b, 16); Som s{}; for (int q = 0; q < 3; ++q) s.p[q] = float(b.p[q]) / 32767 * m.taille; float u = float(b.n[0]) / 127, v = float(b.n[1]) / 127; const float w = 1 - std::fabs(u) - std::fabs(v); if (w < 0) { const float u0 = u; u = (1 - std::fabs(v)) * (u0 >= 0 ? 1.f : -1.f); v = (1 - std::fabs(u0)) * (v >= 0 ? 1.f : -1.f); }
        const Vec d = unitaire({u, v, w}); s.n[0] = int8_t(std::lround(d.x * 127)); s.n[1] = int8_t(std::lround(d.y * 127)); s.n[2] = int8_t(std::lround(d.z * 127)); s.uv[0] = b.uv[0]; s.uv[1] = b.uv[1]; s.a[0] = b.a[0]; s.a[1] = b.a[1]; s.a[2] = b.a[2]; s.a[3] = genres_[std::min<size_t>(b.a[2], couches - 1)]; S.push_back(s); if (l == 0) { Vec &lo = m.bas[p], &hi = m.haut[p]; const Vec q{s.p[0], s.p[1], s.p[2]}; if (!k) lo = hi = q; lo = {std::min(lo.x, q.x), std::min(lo.y, q.y), std::min(lo.z, q.z)}; hi = {std::max(hi.x, q.x), std::max(hi.y, q.y), std::max(hi.z, q.z)}; } }
      std::vector<uint16_t> i(n[1]); lire(i.data(), size_t(n[1]) * 2); if (n[1] & 1) { uint16_t z; lire(&z, 2); } for (uint16_t k : i) { if (k >= n[0]) { bon = false; break; } I.push_back(base + k); } }
    if (const auto& c0 = m.lod[0][0]; c0.ni) { const float zb = m.p[BOUCHE].z; const auto haut = [&](float a0, float a1) { Vec r{0, -1, 0}; for (int g = 0; g < 3; ++g) if (const auto& c0 = m.lod[g][0]; g != 1 || m.p[CHARGEUR].z == 0) for (uint32_t k = c0.i0; k < c0.i0 + c0.ni; ++k) { const float* q = S[I[k]].p; if (std::fabs(q[0]) < 0.0125f && q[2] >= a0 && q[2] <= a1 && q[1] > r.y) r = {0, q[1], q[2]}; } return r; };
      m.guidon = haut(zb * 0.6f, zb + 0.02f); m.cran = haut(-0.09f, zb * 0.42f); if (m.guidon.y > 0 && (m.cran.y < 0 || std::fabs(m.guidon.y - m.cran.y) > 0.07f * (m.guidon.z - m.cran.z))) m.cran = {0, m.guidon.y - 0.003f, std::min(m.cran.y < 0 ? 0.02f : m.cran.z, m.guidon.z - 0.10f)};   // hausse rabattue ou à l'écart de l'axe : ligne parallèle au canon
      if (m.cran.y < 0 || m.guidon.y < 0) m.cran = m.guidon = {}; if (std::getenv("G1_MIRE")) std::printf("mire %-20s bouche %.3f  cran y %.4f z %.3f  guidon y %.4f z %.3f  optique %d\n", m.id.c_str(), zb, m.cran.y, m.cran.z, m.guidon.y, m.guidon.z, m.optique); }
    if (m.verrou == 3 && !m.lod[2][0].ni && m.lod[1][0].ni) for (int l = 0; l < 3; ++l) {   // revolver à brisure : canon et pont du dessus basculent avec le barillet ; ils n'avaient pas de pièce à eux
      auto& c0 = m.lod[0][l]; const float z1 = m.haut[1].z, y1 = m.haut[1].y; const auto mobile = [&](const uint32_t* t) { Vec q; for (int k = 0; k < 3; ++k) { const float* p = S[t[k]].p; q = q + Vec{p[0], p[1], p[2]} * (1.f / 3); } return (q.z > z1 && q.y > m.bas[1].y + 0.004f) || (q.y > y1 && q.z > m.bas[1].z - 0.012f); };
      std::vector<uint32_t> fixe, bouge; for (uint32_t k = c0.i0; k + 2 < c0.i0 + c0.ni; k += 3) { auto& v = mobile(&I[k]) ? bouge : fixe; v.insert(v.end(), I.begin() + k, I.begin() + k + 3); } std::copy(fixe.begin(), fixe.end(), I.begin() + c0.i0); std::copy(bouge.begin(), bouge.end(), I.begin() + c0.i0 + uint32_t(fixe.size())); m.lod[2][l] = {c0.i0 + uint32_t(fixe.size()), uint32_t(bouge.size())}; c0.ni = uint32_t(fixe.size()); }
    for (int p = 0; p < 3; ++p) if (const auto& c0 = m.lod[p][0]; c0.ni) for (uint32_t k = c0.i0; k < c0.i0 + c0.ni; ++k) { const float* q = S[I[k]].p; m.tri[p].push_back({q[0], q[1], q[2]}); }   // gardés en mémoire centrale : les prises de main se mesurent dessus
    L.push_back(std::move(m)); }
  if (!bon || S.empty()) { std::fprintf(stderr, "%s tronqué ou incohérent\n", fichier); genres_.clear(); return; }
  modeles_ = std::move(L);
  for (size_t i = 0; i < modeles_.size(); ++i) { modeles_[i].cartouche = trouver(noms[i][0]); modeles_[i].lame = trouver(noms[i][1]); }
  for (Modele& m : modeles_) if (const auto g = wr::anim::magasin_de(m.id); g != wr::anim::Magasin::Amovible && m.cartouche >= 0 && !m.places.empty()) {   // rechargement geste par geste : cotes MESURÉES sur les modèles
    const auto pt = [](Vec v) { return wr::anim::Point{v.x, v.y, v.z}; }; m.charge = wr::anim::chargement(g, pt(m.p[LEVIER]), pt(m.p[CHARGEUR]), m.p[EJECTION].y, m.course, m.verrou == 1, m.lame >= 0 ? pt(m.places[0].p) : wr::anim::Point{}, m.lame >= 0 ? modeles_[size_t(m.lame)].haut[0].y : 0, modeles_[size_t(m.cartouche)].haut[0].z);
    auto& C = m.charge; const Modele& k = modeles_[size_t(m.cartouche)]; const int l0 = m.lame >= 0 ? 1 : 0, nb = int(m.places.size()) - l0; C.munition = pt((k.haut[0] - k.bas[0]) * 0.5f); C.nPlaces = std::min(nb, int(C.place.size())); for (int i = 0; i < C.nPlaces; ++i) C.place[size_t(i)] = wr::anim::logement(C.type, C.puits, pt(m.places[size_t(i + l0)].p), C.demi, i, nb) + pt((k.haut[0] + k.bas[0]) * 0.5f);
    if (l0) { const Modele& L = modeles_[size_t(m.lame)]; Vec a = L.bas[0] + m.places[0].p, b = L.haut[0] + m.places[0].p; for (int i = 0; i < std::min(C.lame, C.nPlaces); ++i) { const auto& c = C.place[size_t(i)]; a = {std::min(a.x, c.x - C.munition.x), std::min(a.y, c.y - C.munition.y), std::min(a.z, c.z - C.munition.z)}; b = {std::max(b.x, c.x + C.munition.x), std::max(b.y, c.y + C.munition.y), std::max(b.z, c.z + C.munition.z)}; } C.lameC = pt((a + b) * 0.5f); C.lameDemi = pt((b - a) * 0.5f); } }
  for (Modele& m : modeles_) { m.douille = trouver(douilleDe(m.id)); m.optique = trouver(m.id == "svd_dragunov" ? "opt_pso1" : m.id == "rpg7" ? "opt_pgo7" : m.id == "hunting_bolt_308" ? "opt_chasse4x" : ""); m.cuir = m.id == "kar98k" || m.id == "gewehr_98" || m.id == "mg42" || m.id == "mp40" || m.id == "hunting_bolt_308" || m.id == "smle_mk3"; }
  using A = bgfx::Attrib; using T = bgfx::AttribType; l_.begin().add(A::Position, 3, T::Float).add(A::Normal, 4, T::Int8, true).add(A::TexCoord0, 2, T::Half).add(A::Color0, 4, T::Uint8, true).end(); static_assert(sizeof(Som) == 24);
  vb_ = bgfx::createVertexBuffer(bgfx::copy(S.data(), uint32_t(S.size() * sizeof(Som))), l_); ib_ = bgfx::createIndexBuffer(bgfx::copy(I.data(), uint32_t(I.size() * 4)), BGFX_BUFFER_INDEX32);
  const bgfx::TextureFormat::Enum F[3] = {bgfx::TextureFormat::BC1, bgfx::TextureFormat::BC5, bgfx::TextureFormat::BC4}; const uint32_t n[3] = {bc1, bc5, bc5 / 2}; const char* N[3] = {"s_armeCouleur", "s_armeNormale", "s_armeRugosite"}; size_t d = tex;
  for (int k = 0; k < 3; ++k) { t_[k] = bgfx::createTexture2D(uint16_t(cote), uint16_t(cote), true, uint16_t(couches), F[k], BGFX_SAMPLER_MIN_ANISOTROPIC | BGFX_SAMPLER_MAG_ANISOTROPIC, bgfx::copy(o.data() + d, n[k])); d += n[k]; s_[k] = bgfx::createUniform(N[k], bgfx::UniformType::Sampler); }
  u_ = bgfx::createUniform("u_arme", bgfx::UniformType::Vec4); prog_ = g1shaders::programme("vs_arme", "fs_arme"); std::printf("%s : %zu modèles, %zu triangles, %u matières\n", fichier, modeles_.size(), I.size() / 3, couches);
}
void RenduArmes::shutdown() { const auto d = [](auto h) { if (bgfx::isValid(h)) bgfx::destroy(h); }; d(vb_); d(ib_); for (auto h : t_) d(h); for (auto h : s_) d(h); d(u_); d(prog_); }
int RenduArmes::trouver(const std::string& id) const { if (id.empty()) return -1; for (size_t i = 0; i < modeles_.size(); ++i) if (modeles_[i].id == id) return int(i); return -1; }
Vec RenduArmes::oculaire(int o) const {   // axe et bord arrière : cotes des recettes (outils/blender/arsenal.py), en m
  const std::string& s = modele(o).id; return s == "opt_pso1" ? Vec{0, 0.046f, -0.188f} : s == "opt_pgo7" ? Vec{0, 0.048f, -0.084f} : s == "opt_suit" ? Vec{0, 0.044f, -0.094f} : Vec{0, 0.034f, s == "opt_chasse4x" ? -0.145f : s == "opt_hensoldt" ? -0.141f : -0.135f};
}
void RenduArmes::debut() { for (auto& l : lots_) l.second.clear(); rubanS_.clear(); rubanI_.clear(); ++image_; if (image_ % 256 == 0) std::erase_if(sangles_, [&](const auto& s) { return s.second.image + 256 < image_; }); }

static constexpr int PORTE = 1 << 20;
void RenduArmes::piece(int arme, int partie, const float* m, const AspectArme& a, int niveau) {
  if (!modeles_[size_t(arme)].lod[partie][niveau].ni) return; Inst i; std::memcpy(i.m, m, sizeof i.m); i.c[0] = a.clarte; i.c[1] = a.chaleur; i.c[2] = a.usure; i.c[3] = 0; lots_[(a.porte ? PORTE : 0) + arme * 9 + partie * 3 + niveau].push_back(i);
}
static void basculer(const float* m, wr::anim::Point c, float angle, float* r) {
  const float k = std::cos(angle), s = std::sin(angle); const Vec x = direction(m, {1, 0, 0}), y = direction(m, {0, k, s}), z = direction(m, {0, -s, k}), o = point(m, {c.x, c.y - (k * c.y - s * c.z), c.z - (s * c.y + k * c.z)}); const float R[12] = {x.x, y.x, z.x, o.x, x.y, y.y, z.y, o.y, x.z, y.z, z.z, o.z}; std::memcpy(r, R, sizeof R);
}
void RenduArmes::ajouter(int arme, const float* m, const AspectArme& a, float distance, const TenueArme& t) {
  if (arme < 0 || arme >= nombre()) return; const Modele& M = modeles_[size_t(arme)]; const int l = distance < 12 ? 0 : distance < 40 ? 1 : 2;   // paliers DÉCLARÉS, m
  const bool main = t.chargeur == 2 && t.chargeurM; piece(arme, 0, m, a, l);
  if (t.bascule > 0) { float b[12]; basculer(m, M.charge.charniere, t.bascule, b); piece(arme, 1, b, a, l); piece(arme, 2, b, a, l); return; }   // ouverte : canons et barillet tournent autour de leur axe
  if (M.fixe || (t.chargeur != 1 && !main)) piece(arme, 1, m, a, l); if (main) chargeur(arme, t.chargeurM, a, distance, t.balles); else if (M.ouvert && t.chargeur != 1) garnir(arme, m, a, distance, t.balles);
  float c[12]; std::memcpy(c, m, sizeof c); const Vec r = direction(m, {0, 0, -M.course * t.culasse}); c[3] += r.x; c[7] += r.y; c[11] += r.z; piece(arme, 2, c, a, l);
  if (M.optique >= 0 && l < 2) { float o[12]; std::memcpy(o, m, sizeof o); const Vec p = point(m, M.p[LUNETTE]); o[3] = p.x; o[7] = p.y; o[11] = p.z; piece(M.optique, 0, o, a, l); }
}

void RenduArmes::chargeur(int arme, const float* m, const AspectArme& a, float distance, float balles) {
  if (arme < 0 || arme >= nombre()) return; if (!modeles_[size_t(arme)].fixe) piece(arme, 1, m, a, distance < 12 ? 0 : distance < 40 ? 1 : 2); garnir(arme, m, a, distance, balles);
}
void RenduArmes::garnir(int arme, const float* m, const AspectArme& a, float distance, float balles) {   // plein : les balles affleurent à la bouche ; presque vide : il n'en reste qu'au fond
  const Modele& M = modeles_[size_t(arme)]; if (distance > 12 || M.cartouche < 0) return; constexpr int VUES = 12;   // sous les douze du dessus, rien ne se voit (DÉCLARÉ)
  const int l0 = M.lame >= 0 ? 1 : 0, n = int(M.places.size()) - l0, reste = balles <= 0 ? 0 : std::clamp(int(std::ceil(balles * float(n) - 1e-3f)), 1, n); const AspectArme A{a.clarte, a.chaleur, 0.1f};
  if (l0) poser(M.lame, M.places[0], m, A, distance); for (int i = std::max(0, reste - VUES); i < reste; ++i) poser(M.cartouche, M.places[size_t(i + l0)], m, A, distance);
}
void RenduArmes::poser(int modele, const Place& p, const float* m, const AspectArme& a, float distance) {
  const float c = std::cos(p.tangage), s = std::sin(p.tangage); const Vec x = direction(m, {1, 0, 0}), y = direction(m, {0, c, -s}), z = direction(m, {0, s, c}), o = point(m, p.p); const float R[12] = {x.x, y.x, z.x, o.x, x.y, y.y, z.y, o.y, x.z, y.z, z.z, o.z}; piece(modele, 0, R, a, distance < 3 ? 0 : 1);
}
void RenduArmes::cartouches(int arme, const float* m, const AspectArme& a, float distance, wr::anim::Objet quoi, int n, int rang, float pousse, float cache) {
  if (arme < 0 || arme >= nombre() || quoi == wr::anim::Objet::Rien || distance > 15) return; const Modele& M = modeles_[size_t(arme)]; if (M.cartouche < 0) return; const int l0 = M.lame >= 0 ? 1 : 0, nb = int(M.places.size()) - l0; const AspectArme A{a.clarte, a.chaleur, 0.1f, a.porte}; using wr::anim::Point;
  if (quoi == wr::anim::Objet::Lame && l0) poser(M.lame, M.places[0], m, A, distance);
  for (int i = 0; i < n; ++i) { Place p = M.places[size_t(std::clamp(i + rang, 0, nb - 1) + l0)]; if (p.p.y - pousse < cache) continue; const Point q = wr::anim::logement(M.charge.type, M.charge.puits, {p.p.x, p.p.y, p.p.z}, M.charge.demi, i + rang, nb); p.p = {q.x, q.y - pousse, q.z}; const bool etui = quoi == wr::anim::Objet::Etuis && M.douille >= 0; poser(etui ? M.douille : M.cartouche, p, m, A, distance); }
}

void RenduArmes::sangle(uint32_t cle, int arme, const float* m, const float* torse, float dos, float tient, const float* main, float dt, const AspectArme& a, const std::function<Vec(Vec, bool)>& repousse, float bascule) {
  if (arme < 0 || arme >= nombre()) return; const Modele& M = modeles_[size_t(arme)]; if (longueur(M.p[ANNEAU_AV]) < 1e-4f || longueur(M.p[ANNEAU_AR]) < 1e-4f) return;
  constexpr int N = 14; float ouvert[12]; if (bascule > 0) basculer(m, M.charge.charniere, bascule, ouvert); const Vec A = point(bascule > 0 ? ouvert : m, M.p[ANNEAU_AV]), B = point(m, M.p[ANNEAU_AR]); Sangle& s = sangles_[cle]; if (s.arme != arme) if (const auto it = sangles_.find(cle ^ 1); it != sangles_.end() && it->second.arme == arme) std::swap(s, it->second);   // des mains au dos, ou l'inverse : c'est la même bretelle
  const bool neuf = s.arme != arme || s.image + 1 != image_ || longueur(s.p[0] - A) > 1.2f;
  // au dos : de l'anneau avant, par-dessus l'épaule gauche, en travers de la poitrine, sous le bras droit, à l'anneau arrière (repère du torse ; points DÉCLARÉS)
  const Vec H = main ? point(main, {0, 0, 0}) : A; const auto vers = [&](Vec p, Vec q, float k) { return p + (q - p) * k; };   // la main gauche qui la passe par-dessus la tête
  std::array<Vec, N> G{}; float tour = 0; if (dos > 0) { const Vec C[7] = {A, vers(point(torse, {0.105f, 0.215f, -0.075f}), H + unitaire(A - H) * 0.05f, tient), vers(point(torse, {0.095f, 0.20f, 0.055f}), H + unitaire(B - H) * 0.05f, tient), point(torse, {0.035f, 0.06f, 0.155f}), point(torse, {-0.095f, -0.13f, 0.145f}), point(torse, {-0.195f, -0.23f, -0.01f}), B}; float L[7] = {}; for (int i = 1; i < 7; ++i) L[i] = L[i - 1] + longueur(C[i] - C[i - 1]);
    for (int i = 0; i < N; ++i) { const float d = L[6] * float(i) / float(N - 1); int k = 0; while (k < 5 && L[k + 1] < d) ++k; const float u = std::clamp((d - L[k]) / std::max(1e-5f, L[k + 1] - L[k]), 0.f, 1.f); const Vec &p1 = C[k], &p2 = C[k + 1], p0 = k ? C[k - 1] : p1 * 2 - p2, p3 = k < 5 ? C[k + 2] : p2 * 2 - p1;   // Catmull-Rom
      G[size_t(i)] = (p1 * 2 + (p2 - p0) * u + (p0 * 2 - p1 * 5 + p2 * 4 - p3) * (u * u) + (p1 * 3 - p0 - p2 * 3 + p3) * (u * u * u)) * 0.5f; } }
  const auto paume = [&](int i) { return direction(main, {0, float(i > 5 ? -1 : 1), 0}); }; const Vec avant = direction(torse, {0, 0, 1});   // elle sort du poing par ses deux côtés
  if (dos > 0 && tient > 0) { const float k = std::clamp((dos - 0.45f) / 0.35f, 0.f, 1.f) * tient; for (int i = 1; i < N - 1; ++i) if (i != 5) { const float u = i < 5 ? float(i) / 5 : float(N - 1 - i) / float(N - 6); G[size_t(i)] = G[size_t(i)] + avant * ((i < 5 ? -0.20f : 0.12f) * 4 * u * (1 - u) * k); } }   // au-dessus de la tête, la boucle s'ouvre : un brin derrière la nuque, l'autre devant ; la tête passe au milieu
  if (dos > 0) for (int i = 1; i < N - 1; ++i) G[size_t(i)] = repousse(G[size_t(i)], tient < 0.3f);   // en place, elle repose sur l'épaule : ni dedans, ni au-dessus
  if (neuf) { s.arme = arme; const float ab = longueur(B - A); for (int i = 0; i < N; ++i) { const float u = float(i) / float(N - 1); s.p[size_t(i)] = dos > 0.5f ? G[size_t(i)] : A + (B - A) * u + Vec{0, -0.9f * ab * u * (1 - u), 0}; } s.q = s.p; }
  s.image = image_; if (dos > 0) for (int i = 1; i < N; ++i) tour += longueur(G[size_t(i)] - G[size_t(i - 1)]); { const float pend = longueur(B - A) * 1.16f + 0.05f; s.repos = std::max(pend + (tour - pend) * dos, tient * (longueur(H - A) + longueur(B - H))) / float(N - 1); }
  dt = std::min(dt, 0.05f); const int pas = std::max(1, int(std::ceil(dt / 0.012f))); const float h = dt / float(pas); const Vec Y = unitaire(direction(torse, {0, 1, 0})), O = point(torse, {0, 0, 0});
  if (h > 1e-5f) for (int e = 0; e < pas; ++e) {
    for (int i = 1; i < N - 1; ++i) { Vec &p = s.p[size_t(i)], &q = s.q[size_t(i)]; const Vec v = (p - q) * std::exp(-h * (2.2f + 6.8f * dos)); q = p; p = p + v + Vec{0, -9.81f * h * h, 0}; if (dos > 0) p = p + (G[size_t(i)] - p) * (1 - std::exp(-h * 22 * dos)); }   // au dos, le corps l'entraîne : elle retarde un peu, puis revient
    for (int k = 0; k < 10; ++k) { s.p[0] = A; s.p[N - 1] = B; if (tient > 0) s.p[5] = vers(s.p[5], H, tient); for (int i = 1; i < N; ++i) { Vec &p = s.p[size_t(i - 1)], &q = s.p[size_t(i)]; const Vec d = q - p; const float l = longueur(d); if (l < 1e-6f || l <= s.repos) continue; const float wa = i == 1 ? 0.f : i == N - 1 ? 1.f : 0.5f, f = (l - s.repos) / l; p = p + d * (f * wa); q = q - d * (f * (1 - wa)); } }
    const auto pousser = [&](int i, Vec d) { const float l = longueur(d); if (l < 1e-6f) return; Vec &p = s.p[size_t(i)], &q = s.q[size_t(i)]; const Vec u = d * (1 / l); Vec v = p - q; v = v - u * std::min(scal(v, u), 0.f); p = p + d; q = p - v * 0.8f; };   // elle glisse sur le corps en frottant
    for (int i = 1; i < N - 1; ++i) if (tient < 0.5f || i != 5) pousser(i, repousse(s.p[size_t(i)], false) - s.p[size_t(i)]); for (int i = 1; i < N - 2; ++i) { const Vec c = (s.p[size_t(i)] + s.p[size_t(i + 1)]) * 0.5f, d = repousse(c, false) - c; if (tient < 0.5f || i != 5) pousser(i, d); if (tient < 0.5f || i != 4) pousser(i + 1, d); } if (tient > 0) s.p[5] = vers(s.p[5], H, tient); }   // enveloppe MESURÉE du corps, aux points et entre eux
  constexpr float L2 = wr::anim::SANGLE_L * 0.5f, E2 = wr::anim::SANGLE_E * 0.5f;   // un ruban à deux faces ; dans la main, il se met à plat contre la paume
  constexpr int F = 4, R = (N - 1) * F + 1; std::array<Vec, R> Q; { std::array<Vec, N> T; for (int i = 0; i < N; ++i) T[size_t(i)] = (s.p[size_t(std::min(i + 1, N - 1))] - s.p[size_t(std::max(i - 1, 0))]) * (i && i < N - 1 ? 0.5f : 1.f);
    for (int i = 0; i + 1 < N; ++i) { const Vec &a0 = s.p[size_t(i)], &b0 = s.p[size_t(i + 1)]; const float l = longueur(b0 - a0); Vec ta = T[size_t(i)], tb = T[size_t(i + 1)]; if (main && tient > 0) { if (i == 5) ta = vers(ta, paume(6) * l, tient); if (i == 4) tb = vers(tb, paume(4) * -l, tient); }   // droite dans la paume, elle ne se plie qu'en sortant des doigts
      for (int k = 0; k < F; ++k) { const float u2 = float(k) / F, q = u2 * u2, c = q * u2; Q[size_t(i * F + k)] = a0 * (2 * c - 3 * q + 1) + ta * (c - 2 * q + u2) + b0 * (3 * q - 2 * c) + tb * (c - q); } } Q[size_t(R - 1)] = s.p[size_t(N - 1)]; }
  if (dos > 0.05f) for (int i = 1; i < R - 1; ++i) if (tient < 0.5f || std::abs(i - 5 * F) > F) Q[size_t(i)] = repousse(Q[size_t(i)], false);
  const uint16_t base = uint16_t(rubanS_.size()); if (rubanS_.size() + size_t(R) * 4 > 60000) return; const uint8_t mat = uint8_t(M.cuir ? CUIR : TOILE); float u = 0; const float tuile = M.cuir ? 0.16f : 0.06f; Vec w0{};
  for (int i = 0; i < R; ++i) { const Vec t = unitaire(Q[size_t(std::min(i + 1, R - 1))] - Q[size_t(std::max(i - 1, 0))]); Vec d = Q[size_t(i)] - O; d = d - Y * scal(d, Y); Vec w = unitaire(vect(t, unitaire(d))); if (tient > 0 && main && std::abs(i - 5 * F) <= 2 * F) { const Vec x = direction(main, {1, 0, 0}); const float k = tient * std::clamp(2 - float(std::abs(i - 5 * F)) / F, 0.f, 1.f); w = unitaire(w + (x * (scal(x, w) < 0 ? -1.f : 1.f) - w) * k); }
    if (i) { if (scal(w, w0) < 0) w = w * -1; w = unitaire(w0 * 0.4f + w * 0.6f); u += longueur(Q[size_t(i)] - Q[size_t(i - 1)]) / tuile; } w0 = w; const Vec n = unitaire(vect(w, t));   // le ruban se vrille peu à peu
    for (int f = 0; f < 2; ++f) for (int c = 0; c < 2; ++c) { const Vec k = f ? n * -1 : n, p = Q[size_t(i)] + w * (c ? L2 : -L2) + k * E2; Som o{}; o.p[0] = p.x; o.p[1] = p.y; o.p[2] = p.z; o.n[0] = int8_t(k.x * 127); o.n[1] = int8_t(k.y * 127); o.n[2] = int8_t(k.z * 127); o.uv[0] = bx::halfFromFloat(u); o.uv[1] = bx::halfFromFloat(c ? 2 * L2 / tuile : 0.f); o.a[0] = 230; o.a[1] = 60; o.a[2] = mat; o.a[3] = genres_[mat]; rubanS_.push_back(o); } }
  for (int i = 0; i + 1 < R; ++i) for (int f = 0; f < 2; ++f) { const uint16_t v = uint16_t(base + i * 4 + f * 2); for (int k : {0, 1, 4, 1, 5, 4}) rubanI_.push_back(uint16_t(v + k)); } (void)a;
}

void RenduArmes::dessiner(bgfx::ViewId vue, uint64_t etat, uint32_t stencil, const std::function<void()>& uniformes, uint32_t stencilPorte) {
  if (!pret()) return; triangles = 0; const float u[4] = {float(genres_.size() - 2), float(genres_.size() - 1), 0, 0};
  uint32_t tampon = stencil; const auto poser = [&](const Inst* v, uint32_t n) { bgfx::InstanceDataBuffer b; bgfx::allocInstanceDataBuffer(&b, n, sizeof(Inst)); std::memcpy(b.data, v, n * sizeof(Inst)); uniformes(); bgfx::setUniform(u_, u); for (int k = 0; k < 3; ++k) bgfx::setTexture(uint8_t(k), s_[k], t_[k]); bgfx::setInstanceDataBuffer(&b); bgfx::setState(etat); bgfx::setStencil(tampon); bgfx::submit(vue, prog_); };
  for (const auto& [cle, v] : lots_) { const int k = cle % PORTE; tampon = cle >= PORTE && stencilPorte ? stencilPorte : stencil; const uint32_t n = uint32_t(v.size()); if (!n || bgfx::getAvailInstanceDataBuffer(n, sizeof(Inst)) < n) continue; const auto& l = modeles_[size_t(k / 9)].lod[k / 3 % 3][k % 3]; bgfx::setVertexBuffer(0, vb_); bgfx::setIndexBuffer(ib_, l.i0, l.ni); triangles += int(l.ni / 3 * n); poser(v.data(), n); }
  tampon = stencil; const uint32_t ns = uint32_t(rubanS_.size()), ni = uint32_t(rubanI_.size()); if (ns && bgfx::getAvailTransientVertexBuffer(ns, l_) >= ns && bgfx::getAvailTransientIndexBuffer(ni) >= ni && bgfx::getAvailInstanceDataBuffer(1, sizeof(Inst)) >= 1) {
    bgfx::TransientVertexBuffer tv; bgfx::TransientIndexBuffer ti; bgfx::allocTransientVertexBuffer(&tv, ns, l_); bgfx::allocTransientIndexBuffer(&ti, ni); std::memcpy(tv.data, rubanS_.data(), ns * sizeof(Som)); std::memcpy(ti.data, rubanI_.data(), ni * 2); bgfx::setVertexBuffer(0, &tv); bgfx::setIndexBuffer(&ti); const Inst i{{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0}, {1, 0.35f, 0.4f, 0}}; poser(&i, 1); }
}

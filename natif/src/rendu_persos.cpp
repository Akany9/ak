#include "rendu_persos.hpp"
#include <g1/api.h>
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <nlohmann/json.hpp>
#include "shaders_g1.hpp"
using namespace wr::anim; namespace fs = std::filesystem;

static std::vector<uint8_t> lire(const fs::path& p) { std::ifstream f(p, std::ios::binary); return std::vector<uint8_t>(std::istreambuf_iterator<char>(f), {}); }
static bgfx::TextureHandle uni(uint32_t abgr) { return bgfx::createTexture2D(1, 1, false, 1, bgfx::TextureFormat::RGBA8, 0, bgfx::copy(&abgr, 4)); }

RenduPersos::Lod RenduPersos::charger(const Maillage& m) { return {bgfx::createVertexBuffer(bgfx::copy(m.s.data(), uint32_t(m.s.size() * sizeof(SommetPerso))), l_), bgfx::createIndexBuffer(bgfx::copy(m.i.data(), uint32_t(m.i.size() * 4)), BGFX_BUFFER_INDEX32)}; }

void RenduPersos::init(const std::string& assets) {
  static_assert(sizeof(SommetPerso) == 36); using A = bgfx::Attrib; using T = bgfx::AttribType;
  l_.begin().add(A::Position, 3, T::Float).add(A::Normal, 4, T::Int8, true).add(A::TexCoord0, 2, T::Float).add(A::Color0, 4, T::Uint8, true).add(A::Indices, 4, T::Uint8, true).add(A::Weight, 4, T::Uint8, true).end();
  pPerso_ = g1shaders::programme("vs_perso", "fs_perso"); pContour_ = g1shaders::programme("vs_perso_contour", "fs_outline"); blanc_ = uni(0xffffffff); plat_ = uni(0xff808080);
  sOs_ = bgfx::createUniform("s_os", bgfx::UniformType::Sampler); sCouleur_ = bgfx::createUniform("s_couleur", bgfx::UniformType::Sampler); sNormale_ = bgfx::createUniform("s_normale", bgfx::UniformType::Sampler);
  tOs_ = bgfx::createTexture2D(LARGEUR, LIGNES, false, 1, bgfx::TextureFormat::RGBA32F, BGFX_SAMPLER_POINT | BGFX_SAMPLER_UVW_CLAMP); matrices_.resize(size_t(LARGEUR) * LIGNES * 4);
  std::string err; const fs::path D = fs::path(assets) / "personnages"; std::map<std::string, int> rang; nlohmann::json J = nlohmann::json::object();
  if (!assets.empty() && fs::exists(D / "mouvements.wrmv")) { if (lireMouvements(mouvements_, lire(D / "mouvements.wrmv"), err)) animes_ = true; else std::fprintf(stderr, "%s\n", err.c_str()); }
  if (animes_) { const auto o = lire(fs::path(assets) / "soldats.json"); J = nlohmann::json::parse(o.begin(), o.end(), nullptr, false); if (J.is_discarded() || !J.contains("modeles")) { std::fprintf(stderr, "soldats.json illisible\n"); J = nlohmann::json::object(); }
    else for (const auto& r : J["modeles"]) { const std::string n = r.value("nom", ""); Modele m; const fs::path f = D / (n + ".wrpm"); if (!fs::exists(f)) { std::fprintf(stderr, "personnage absent : %s\n", n.c_str()); continue; } if (!lireModele(m, lire(f), err)) { std::fprintf(stderr, "%s : %s\n", n.c_str(), err.c_str()); continue; } rang[n] = int(modeles_.size()); modeles_.push_back(std::move(m)); } }
  complets = !modeles_.empty(); if (!complets) { animes_ = false; modeles_.push_back(mannequin()); }
  const auto liste = [&](const nlohmann::json& l) { std::vector<int> v; if (l.is_array()) for (const auto& n : l) if (n.is_string() && rang.count(n.get<std::string>())) v.push_back(rang[n.get<std::string>()]); if (v.empty()) v.push_back(0); return v; };
  if (J.contains("factions")) for (const auto& [k, l] : J["factions"].items()) factions_[k] = liste(l); defaut_ = liste(J.value("defaut", nlohmann::json())); civils_ = liste(J.value("civils", nlohmann::json()));
  for (Modele& m : modeles_) { Gpu g; for (int i = 0; i < NB_LOD; ++i) g.lod[i] = charger(m.lod[size_t(i)]); if (m.taille && !m.couleur.empty()) { const uint16_t t = uint16_t(m.taille); g.couleur = bgfx::createTexture2D(t, t, true, 1, bgfx::TextureFormat::BC1, BGFX_SAMPLER_MIN_ANISOTROPIC, bgfx::copy(m.couleur.data(), uint32_t(m.couleur.size()))); g.normale = bgfx::createTexture2D(t, t, true, 1, bgfx::TextureFormat::BC5, BGFX_SAMPLER_MIN_ANISOTROPIC, bgfx::copy(m.normale.data(), uint32_t(m.normale.size()))); }
    gpu_.push_back(g); m.lod = {}; m.couleur = {}; m.normale = {}; }   // la carte graphique a tout : la mémoire centrale est rendue
  for (int i = 0; i < g1_armes_count(); ++i) { armes_.push_back(charger(maillageArme(g1_arme_id(i)))); familles_.push_back(wr::handling::family_of(g1_arme_id(i))); }
  std::printf("personnages : %zu modèles, %s\n", modeles_.size(), animes_ ? "mouvements chargés" : "allure procédurale (assets/personnages absent)");
}
void RenduPersos::shutdown() {
  const auto d = [](auto h) { if (bgfx::isValid(h)) bgfx::destroy(h); }; for (Gpu& g : gpu_) { for (Lod& l : g.lod) { d(l.vb); d(l.ib); } d(g.couleur); d(g.normale); } for (Lod& l : armes_) { d(l.vb); d(l.ib); }
  d(tOs_); d(blanc_); d(plat_); d(sOs_); d(sCouleur_); d(sNormale_); d(pPerso_); d(pContour_);
}
const std::vector<int>& RenduPersos::deFaction(const std::string& id) const { const auto i = factions_.find(id); return i == factions_.end() ? defaut_ : i->second; }

const Soldat& RenduPersos::ajouter(uint32_t cle, const Perso& p, float dt, float echelle) {
  const auto t0 = std::chrono::steady_clock::now(); if (!n_) ms = 0; Soldat& s = soldats_.try_emplace(cle, cle * 2654435761u >> 7).first->second; const bool place = n_ < CAPACITE; float vide[NB_MATRICES * 12]; float* o = place ? &matrices_[size_t(n_ / PAR_LIGNE) * LARGEUR * 4 + size_t(n_ % PAR_LIGNE) * NB_MATRICES * 12] : vide;
  s.pas(dt, p.e, modeles_[size_t(p.modele)], animes_ ? &mouvements_ : nullptr, echelle, o, reglages);
  if (place && p.visible) { Inst i{{float(n_ % PAR_LIGNE) * NB_MATRICES * 3, float(n_ / PAR_LIGNE), p.clarte, p.chaleur}, {p.teinte[0], p.teinte[1], p.teinte[2], 1}}; const int l = p.distance < 14 ? 0 : p.distance < 45 ? 1 : 2;   // paliers DÉCLARÉS, m
    lots_[p.modele * 4 + l].push_back(i); const bool arme = p.arme >= 0 && size_t(p.arme) < armes_.size() && p.distance < 250; if (arme) lots_[(1 << 20) + p.arme].push_back(i);
    if (p.contour) { for (int k = 0; k < 3; ++k) i.c[k] = float(p.contour >> (16 - 8 * k) & 255) / 255; i.c[3] = 0.75f; contours_[p.modele * 4 + std::max(1, l)].push_back(i); if (arme) contours_[(1 << 20) + p.arme].push_back(i); }
    ++n_; }
  ms += std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - t0).count(); return s;
}
void RenduPersos::envoyer() { dessines = n_; if (n_) { const uint16_t h = uint16_t((n_ + PAR_LIGNE - 1) / PAR_LIGNE); bgfx::updateTexture2D(tOs_, 0, 0, 0, 0, LARGEUR, h, bgfx::copy(matrices_.data(), uint32_t(LARGEUR) * h * 16)); } }
void RenduPersos::lots(bgfx::ViewId vue, uint64_t etat, uint32_t stencil, const std::function<void()>& u, const std::map<int, std::vector<Inst>>& L, bgfx::ProgramHandle p) {
  for (const auto& [k, v] : L) { const uint32_t n = uint32_t(v.size()); if (!n || bgfx::getAvailInstanceDataBuffer(n, sizeof(Inst)) < n) continue; const bool arme = k >= 1 << 20; const Lod& l = arme ? armes_[size_t(k - (1 << 20))] : gpu_[size_t(k / 4)].lod[k % 4];
    bgfx::InstanceDataBuffer b; bgfx::allocInstanceDataBuffer(&b, n, sizeof(Inst)); std::memcpy(b.data, v.data(), n * sizeof(Inst)); u();
    const bool tex = !arme && bgfx::isValid(gpu_[size_t(k / 4)].couleur); bgfx::setTexture(0, sOs_, tOs_); bgfx::setTexture(1, sCouleur_, tex ? gpu_[size_t(k / 4)].couleur : blanc_); bgfx::setTexture(2, sNormale_, tex ? gpu_[size_t(k / 4)].normale : plat_);
    bgfx::setVertexBuffer(0, l.vb); bgfx::setIndexBuffer(l.ib); bgfx::setInstanceDataBuffer(&b); bgfx::setState(etat); bgfx::setStencil(stencil); bgfx::submit(vue, p); }
}
void RenduPersos::dessiner(bgfx::ViewId v, uint64_t e, uint32_t s, const std::function<void()>& u) { lots(v, e, s, u, lots_, pPerso_); }
void RenduPersos::contours(bgfx::ViewId v, uint64_t e, uint32_t s, const std::function<void()>& u) { lots(v, e, s, u, contours_, pContour_); }

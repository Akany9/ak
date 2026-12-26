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

RenduPersos::Gpu RenduPersos::monter(Modele& m) {
  Gpu g; for (int i = 0; i < NB_LOD; ++i) g.lod[i] = charger(m.lod[size_t(i)]); if (m.taille && !m.couleur.empty()) { const uint16_t t = uint16_t(m.taille); g.couleur = bgfx::createTexture2D(t, t, true, 1, bgfx::TextureFormat::BC1, BGFX_SAMPLER_MIN_ANISOTROPIC, bgfx::copy(m.couleur.data(), uint32_t(m.couleur.size()))); g.normale = bgfx::createTexture2D(t, t, true, 1, bgfx::TextureFormat::BC5, BGFX_SAMPLER_MIN_ANISOTROPIC, bgfx::copy(m.normale.data(), uint32_t(m.normale.size()))); }
  return g;
}
void RenduPersos::lireOrigines() {   // au premier besoin seulement : 98 Mo
  origineLue_ = true; gpuO_.resize(modeles_.size()); std::string err; for (size_t k = 0; k < noms_.size() && k < modeles_.size(); ++k) { const fs::path f = fs::path(dossier_) / "origine" / (noms_[k] + ".wrpm"); Modele m; if (fs::exists(f) && lireModele(m, lire(f), err)) gpuO_[k] = monter(m); }
  std::printf("tenues d'origine : %d modèles sur %zu\n", origines(), modeles_.size()); if (!origines()) std::fprintf(stderr, "assets/personnages/origine absent : voir outils/creer_soldats.sh\n");
}
int RenduPersos::origines() const { int n = 0; for (const Gpu& g : gpuO_) n += bgfx::isValid(g.lod[0].vb); return n; }

void RenduPersos::init(const std::string& assets) {
  static_assert(sizeof(SommetPerso) == 36); using A = bgfx::Attrib; using T = bgfx::AttribType;
  l_.begin().add(A::Position, 3, T::Float).add(A::Normal, 4, T::Int8, true).add(A::TexCoord0, 2, T::Float).add(A::Color0, 4, T::Uint8, true).add(A::Indices, 4, T::Uint8, true).add(A::Weight, 4, T::Uint8, true).end();
  pPerso_ = g1shaders::programme("vs_perso", "fs_perso"); pContour_ = g1shaders::programme("vs_perso_contour", "fs_outline"); blanc_ = uni(0xffffffff); plat_ = uni(0xff808080);
  sOs_ = bgfx::createUniform("s_os", bgfx::UniformType::Sampler); sCouleur_ = bgfx::createUniform("s_couleur", bgfx::UniformType::Sampler); sNormale_ = bgfx::createUniform("s_normale", bgfx::UniformType::Sampler);
  tOs_ = bgfx::createTexture2D(LARGEUR, LIGNES, false, 1, bgfx::TextureFormat::RGBA32F, BGFX_SAMPLER_POINT | BGFX_SAMPLER_UVW_CLAMP); matrices_.resize(size_t(LARGEUR) * LIGNES * 4);
  std::string err; const fs::path D = fs::path(assets) / "personnages"; std::map<std::string, int> rang; nlohmann::json J = nlohmann::json::object();
  if (!assets.empty() && fs::exists(D / "mouvements.wrmv")) { if (lireMouvements(mouvements_, lire(D / "mouvements.wrmv"), err)) animes_ = true; else std::fprintf(stderr, "%s\n", err.c_str()); }
  if (animes_) { const auto o = lire(fs::path(assets) / "soldats.json"); J = nlohmann::json::parse(o.begin(), o.end(), nullptr, false); if (J.is_discarded() || !J.contains("modeles")) { std::fprintf(stderr, "soldats.json illisible\n"); J = nlohmann::json::object(); }
    else for (const auto& r : J["modeles"]) { const std::string n = r.value("nom", ""); Modele m; const fs::path f = D / (n + ".wrpm"); if (!fs::exists(f)) { std::fprintf(stderr, "personnage absent : %s\n", n.c_str()); continue; } if (!lireModele(m, lire(f), err)) { std::fprintf(stderr, "%s : %s\n", n.c_str(), err.c_str()); continue; } rang[n] = int(modeles_.size()); modeles_.push_back(std::move(m)); noms_.push_back(n); } } dossier_ = D.string();
  complets = !modeles_.empty(); if (!complets) { animes_ = false; modeles_.push_back(mannequin()); }
  const auto liste = [&](const nlohmann::json& l) { std::vector<int> v; if (l.is_array()) for (const auto& n : l) if (n.is_string() && rang.count(n.get<std::string>())) v.push_back(rang[n.get<std::string>()]); if (v.empty()) v.push_back(0); return v; };
  if (J.contains("factions")) for (const auto& [k, l] : J["factions"].items()) factions_[k] = liste(l); defaut_ = liste(J.value("defaut", nlohmann::json())); civils_ = liste(J.value("civils", nlohmann::json()));
  for (Modele& m : modeles_) { Gpu g = monter(m);
    m.couleur = {}; m.normale = {}; if (animes_ && m.aDoigts()) { corps_.push_back(m); for (int i = 1; i < NB_LOD; ++i) corps_.back().lod[size_t(i)] = {}; } else corps_.push_back({}); gpu_.push_back(g); m.lod = {}; }   // corps_ : le maillage fin, pour mesurer les prises ; la carte graphique a tout : la mémoire centrale est rendue
  armes.init(assets); for (int i = 0; i < g1_armes_count(); ++i) { modeleArme_.push_back(armes.trouver(g1_arme_id(i))); armes_.push_back(charger(maillageArme(g1_arme_id(i)))); familles_.push_back(wr::handling::family_of(g1_arme_id(i))); }
  std::printf("personnages : %zu modèles, %s\n", modeles_.size(), animes_ ? "mouvements chargés" : "allure procédurale (assets/personnages absent)");
}
void RenduPersos::mesurer() {
  std::map<int, FormeArme> formes; std::map<int, std::array<MesuresMain, 2>> mains; const auto triangles = [](std::vector<FormeArme::Triangle>& r, const std::vector<Vec>& v) { for (size_t i = 0; i + 2 < v.size(); i += 3) r.push_back({Point{v[i].x, v[i].y, v[i].z}, Point{v[i + 1].x, v[i + 1].y, v[i + 1].z}, Point{v[i + 2].x, v[i + 2].y, v[i + 2].z}}); };
  for (;;) { std::pair<int, int> c; { std::unique_lock g(verrou_); occupe_ = false; reveil_.wait(g, [&] { return fin_ || !demandes_.empty(); }); if (fin_) return; c = demandes_.front(); demandes_.pop_front(); occupe_ = true; }
    const RenduArmes::Modele& w = armes.modele(c.second); const Modele& m = corps_[size_t(c.first)]; auto f = formes.find(c.second); if (f == formes.end()) { if (formes.size() >= 8) formes.erase(formes.begin()); f = formes.try_emplace(c.second).first; std::vector<FormeArme::Triangle> t, ch; triangles(t, w.tri[0]); triangles(t, w.tri[2]); triangles(ch, w.tri[1]); f->second.mesurer(t, ch, wr::handling::family_of(w.id) == wr::handling::Family::Launcher); }
    auto h = mains.find(c.first); if (h == mains.end()) h = mains.emplace(c.first, std::array<MesuresMain, 2>{mesurerMain(m, 0), mesurerMain(m, 1)}).first;
    auto p = std::make_unique<PriseArme>(prendre(f->second, m, h->second, mouvements_.tenue)); accorder(*p, w.charge, m); p->mire = w.optique >= 0 ? w.p[RenduArmes::LUNETTE].y + armes.oculaire(w.optique).y : w.guidon.y > 0 ? (w.guidon.y + w.cran.y) * 0.5f : 0.f;
    std::lock_guard g(verrou_); pretes_.push_back({c, std::move(p)}); }
}
void RenduPersos::recevoir() { std::lock_guard g(verrou_); for (auto& [c, p] : pretes_) prises_[c] = std::move(p); pretes_.clear(); }
const PriseArme* RenduPersos::prise(int modele, int arme) {
  if (!animes_ || arme < 0 || modele < 0 || size_t(modele) >= corps_.size() || corps_[size_t(modele)].lod[0].s.empty()) return nullptr; const std::pair<int, int> c{modele, arme}; if (auto i = prises_.find(c); i != prises_.end()) return i->second->fait ? i->second.get() : nullptr;
  if (vues_.insert(c).second) { { std::lock_guard g(verrou_); demandes_.push_back(c); } if (!fil_.joinable()) fil_ = std::thread([this] { mesurer(); }); reveil_.notify_one(); } return nullptr;
}
void RenduPersos::shutdown() {
  if (fil_.joinable()) { { std::lock_guard g(verrou_); fin_ = true; } reveil_.notify_one(); fil_.join(); }
  armes.shutdown();
  const auto d = [](auto h) { if (bgfx::isValid(h)) bgfx::destroy(h); }; for (auto* q : {&gpu_, &gpuO_}) for (Gpu& g : *q) { for (Lod& l : g.lod) { d(l.vb); d(l.ib); } d(g.couleur); d(g.normale); } for (Lod& l : armes_) { d(l.vb); d(l.ib); }
  d(tOs_); d(blanc_); d(plat_); d(sOs_); d(sCouleur_); d(sNormale_); d(pPerso_); d(pContour_);
}
const std::vector<int>& RenduPersos::deFaction(const std::string& id) const { const auto i = factions_.find(id); return i == factions_.end() ? defaut_ : i->second; }

static constexpr float PROCHE_M = 25;                         // bretelles simulées en deçà
// Avant-bras avec la main, jambe avec le pied : ce qui va nettement plus vite que le bassin laisse une traînée. La marche du corps entier, elle, garde toute sa vitesse
void RenduPersos::elan(uint32_t cle, const Perso& p, const float* o, float dt) {
  constexpr float LOIN = 18, SEUIL = 2.2f, SAUT = 25; if (flouMembres <= 0 || p.premiere || !p.visible || p.distance > LOIN || dt < 1e-4f || p.modele < 0) return;   // m, m/s : DÉCLARÉS
  static constexpr int OS[4][2] = {{AVANT_BRAS_G, MAIN_G}, {AVANT_BRAS_D, MAIN_D}, {TIBIA_G, PIED_G}, {TIBIA_D, PIED_D}}; const auto& R = modeles_[size_t(p.modele)].repos; const auto pt = [&](int os, wr::anim::Point q) { return point(o + size_t(os) * 12, {q.x, q.y, q.z}); };
  Elan& E = elans_[cle]; Vec q[10]; for (int i = 0; i < 4; ++i) { const auto a = R.p[OS[i][0]], b = R.p[OS[i][1]]; q[i * 2] = pt(OS[i][0], a); q[i * 2 + 1] = pt(OS[i][1], b + (b - a) * (i < 2 ? 0.45f : 0.2f)); } { const auto b = R.p[BASSIN_]; q[8] = pt(BASSIN_, b); }
  if (E.image + 1 == image_) { const Vec vb = (q[8] - E.p[8]) * (1 / dt); for (int i = 0; i < 4; ++i) { const Vec a = q[i * 2], b = q[i * 2 + 1]; const Vec ra = (a - E.p[i * 2]) * (1 / dt) - vb, rb = (b - E.p[i * 2 + 1]) * (1 / dt) - vb; const float vite = longueur(rb); if (vite < SEUIL || vite > SAUT) continue;
      const float k = flouMembres * std::min(1.f, (vite - SEUIL) / 1.5f); const Vec va = vb + ra * k, vc = vb + rb * k, l = b - a, w = vect(l, vc - va) * (1 / std::max(1e-4f, scal(l, l))); membres.push_back({a, b, b, vc - vect(w, b), w, i < 2 ? 0.10f : 0.13f, p.distance, vite}); } }
  for (int i = 0; i < 9; ++i) E.p[i] = q[i]; E.image = image_;
}

namespace lever = wr::getup;                                                   // quand un vivant renversé reprend la main, et avec quel clip
// Sa carrure : la taille de son squelette, l'IMC de son tour de taille, et ce qu'il porte sur le dos.
wr::body::Build RenduPersos::carrure(uint32_t cle, const Perso& p) const {
  const wr::anim::Modele& m = modeles_[size_t(p.modele)]; float l = 9, d = 0; if (m.gabarit.fait()) for (float y = m.repos.p[BASSIN_].y; y < m.repos.p[POITRINE].y; y += 0.02f) { const auto t = m.gabarit.tranche(y); if (d <= 0 || t.ax + t.az < l + d) { l = t.ax; d = t.az; } }
  return wr::body::make(m.repos.p[CRANE].y + 0.12f, d > 0 ? wr::body::bmi_from_waist(l, d, cle) : 23.f, p.dos >= 0 ? 4.f : 0.f);
}
void RenduPersos::former(int ma) { if (ma < 0 || ragdolls.formeArme(ma)) return; std::vector<Point> T; for (const auto& t : armes.modele(ma).tri) for (const Vec& v : t) T.push_back({v.x, v.y, v.z}); ragdolls.formerArme(ma, T); }
// Une arme par terre, lâchée par un vivant. Sa bretelle suit, et s'étale au sol
void RenduPersos::armeAuSol(const float* a, float dt, float distance) {
  const int ma = modeleArme(int(a[5])); if (ma < 0 || distance > 120) return; former(ma); const uint32_t id = uint32_t(a[0]), homme = uint32_t(a[7]), cle = 0x80000000u | id * 2; float m[12]; const bool fraiche = a[8] < 0.4f; if (!ragdolls.armeLibre(id, {ma, a[10]}, homme, {a[1], a[2], a[3]}, a[4], fraiche, m)) return; if (fraiche) armes.leguer(homme * 2, cle);
  const AspectArme A{1, 0.3f, std::max(0.15f, a[9])}; armes.ajouter(ma, m, A, distance, {0, 0, nullptr, a[6]}); const float bas = a[2] + 0.006f, torse[12] = {1, 0, 0, m[3], 0, 1, 0, m[7] - 0.3f, 0, 0, 1, m[11]}; if (distance < PROCHE_M) armes.sangle(cle, ma, m, torse, 0, 0, nullptr, dt, A, [bas](Vec q, bool) { q.y = std::max(q.y, bas); return q; });
}
// Le corps qui tombe : un mort, là où son dernier coup l'envoie ; un vivant renversé, le temps de rouler. Les autres sont suivis : c'est de leur pose et de leur élan qu'ils tomberont.
void RenduPersos::corpsMou(uint32_t cle, const Perso& p, Soldat& s, float* o, float dt) {
  const wr::anim::Modele& m = modeles_[size_t(p.modele)]; const float* c = p.coup; const int nature = int(c[0]), partie = int(c[1]); const bool lance = p.e.projete == 1 && p.e.projT < p.e.projDuree + lever::DOWN_S - 0.2f; bool actif = ragdolls.actif(cle);
  if (!actif && !(p.e.mort ? nature > 0 : lance && p.e.projT < 0.35f)) { if (!p.e.mort && p.distance < 90) ragdolls.suivre(cle, m, o, dt); return; }
  if (!actif) { if (!ragdolls.pret(cle)) return; Ragdolls::Coup k; k.ou = {p.e.x + c[2], p.e.y + c[3], p.e.z + c[4]}; k.sens = {c[5], c[6], c[7]};
    if (lance) { const float v = c[8]; k.vitesse[0] = std::sin(p.e.projCap) * v; k.vitesse[1] = std::sqrt(19.62f * std::max(0.f, p.e.projHaut)); k.vitesse[2] = std::cos(p.e.projCap) * v; k.haut = nature == 4 ? c[3] : 0; } else k.impulsion = c[8];
    const float sien = 0.75f + 0.6f * float((cle * 2654435761u >> 9) % 101) / 100, tonus = nature == 1 ? (partie == 1 ? 0.f : partie == 2 ? 0.95f * sien : 1.2f * sien) : nature == 2 ? 0.15f : nature == 5 ? 0.8f : p.e.mort ? 0.12f : 0.8f; const int ma = p.e.arme && p.e.mort ? modeleArme(p.arme) : -1; former(ma); if (!(actif = ragdolls.lacher(cle, m, k, tonus, !p.e.mort, carrure(cle, p), {ma, p.e.armeKg}))) return; }   // une balle dans la tête coupe tout ; dans le corps, il lutte encore un instant, chacun le sien
  if (p.e.mort) ragdolls.mourir(cle); if (lance) Releveur::guider(cle, p.e.projT - p.e.projDuree, ragdolls, animes_ ? &mouvements_ : nullptr, m.echelle, p.e); float part = 1; if (const auto L = lances_.find(cle); !p.e.mort && L != lances_.end()) part = L->second.part(p.e.projT - p.e.projDuree); if (part <= 0 && !ragdolls.tourne(cle)) { if (!p.e.mort) ragdolls.suivre(cle, m, o, dt); return; }
  // ce qu'il porte suit la partie du corps qui le tient
  constexpr int B[2] = {POITRINE, MAIN_G}; float avant[2][12]; for (int i = 0; i < 2; ++i) std::memcpy(avant[i], o + size_t(B[i]) * 12, 48); if (!ragdolls.ecrire(cle, m, o, part)) return; Soldat::Pieces& P = s.pieces();
  const auto porter = [&](int i, float* q) { const float *n = o + size_t(B[i]) * 12, *a = avant[i]; float l[12], r[12]; for (int x = 0; x < 3; ++x) for (int y = 0; y < 4; ++y) l[x * 4 + y] = a[x] * q[y] + a[4 + x] * q[4 + y] + a[8 + x] * q[8 + y] - (y == 3 ? a[x] * a[3] + a[4 + x] * a[7] + a[8 + x] * a[11] : 0); for (int x = 0; x < 3; ++x) for (int y = 0; y < 4; ++y) r[x * 4 + y] = n[x * 4] * l[y] + n[x * 4 + 1] * l[4 + y] + n[x * 4 + 2] * l[8 + y] + (y == 3 ? n[x * 4 + 3] : 0); std::memcpy(q, r, 48); };
  porter(0, P.dosM); porter(0, P.torse); for (float* q : {P.mainM, P.objetM, P.chargeurM}) porter(1, q);
}

const Soldat& RenduPersos::ajouter(uint32_t cle, const Perso& p, float dt, float echelle) {
  const auto t0 = std::chrono::steady_clock::now(); if (!n_) ms = 0; Soldat& s = soldats_.try_emplace(cle, cle * 2654435761u >> 7).first->second; const bool place = n_ < CAPACITE; float vide[NB_MATRICES * 12]; float* o = place ? &matrices_[size_t(n_ / PAR_LIGNE) * LARGEUR * 4 + size_t(n_ % PAR_LIGNE) * NB_MATRICES * 12] : vide;
  const int ma = modeleArme(p.arme), md = modeleArme(p.dos); wr::anim::EntreeSoldat E = p.e; const auto pt = [](Vec v) { return wr::anim::Point{v.x, v.y, v.z}; };
  if (ma >= 0) { const RenduArmes::Modele& w = armes.modele(ma); E.verrou = uint8_t(w.verrou); E.course = w.course; E.puits = pt(w.p[RenduArmes::CHARGEUR]); E.levier = pt(w.p[RenduArmes::LEVIER]); E.prise = p.e.arme || p.dos == p.arme ? prise(p.modele, ma) : nullptr; E.charge = w.charge; const int plein = g1_arme_chargeur(p.arme); E.charge.reste = int(std::lround(p.balles * float(plein))); E.charge.apres = int(std::lround(p.ballesApres * float(plein))); E.charge.vide = E.charge.reste == 0; }
  if (md >= 0) { E.dosPrise = prise(p.modele, md); E.dosId = p.dos; E.dosPoing = famille(p.dos) == wr::handling::Family::Pistol; E.dosRaideur = famille(p.dos) == wr::handling::Family::Launcher ? 38.f : 65.f; }   // tube lourd : ballant plus lent
  wr::anim::Quat inc; if (auto it = incline_.find(cle); p.assis || it != incline_.end()) {   // il penche avec la caisse, autour du siège : la pose est calculée droite, puis inclinée
    float& w = it == incline_.end() ? incline_[cle] : it->second; w += ((p.assis ? 1.f : 0.f) - w) * (1 - std::exp(-dt * 7)); if (p.assis && w > 0.995f) w = 1; if (!E.vehPosture && !E.vehGeste) incline_.erase(cle); else { inc = wr::anim::slerp({}, {p.penche[1], p.penche[2], p.penche[3], p.penche[0]}, w); const wr::anim::Quat r = wr::anim::inverse(inc); for (wr::anim::Point* q : {&E.volant, &E.poigneeD, &E.vehMain}) *q = E.siege + tourner(r, *q - E.siege); for (wr::anim::Point* q : {&E.volantAxe, &E.poigneeSens[0], &E.poigneeSens[1]}) *q = tourner(r, *q); } }
  std::array<wr::anim::Membre, 4 * wr::anim::MEMBRES_GISANT> aTerre; if (!p.e.mort && p.distance < 40 && echelle < 1.01f) for (auto it = gisants_.begin(); it != gisants_.end();) {   // les corps à terre à sa portée, vus à cette image ou à la précédente
    if (it->second.image + 1 < image_) { it = gisants_.erase(it); continue; } const wr::anim::Point c = it->second.m[0].a; if (it->first != cle && std::fabs(c.x - E.x) < 2.6f && std::fabs(c.z - E.z) < 2.6f && std::fabs(c.y - E.y) < 0.8f && E.nGisants + wr::anim::MEMBRES_GISANT <= int(aTerre.size())) { std::copy(it->second.m.begin(), it->second.m.end(), aTerre.begin() + E.nGisants); E.nGisants += wr::anim::MEMBRES_GISANT; } ++it; }
  if (E.nGisants) E.gisants = aTerre.data();
  // renversé et vivant : releveur.hpp
  if (const float* c = p.coup; !p.e.mort && c[0] >= 1 && c[0] <= 3 && p.e.projete != 1) { E.touche = uint8_t(c[1]); E.toucheOu = {c[2], c[3], c[4]}; E.toucheSens = {c[5], c[6], c[7]}; E.toucheN = c[8]; E.masse = carrure(cle, p).total(); }
  if (!p.e.mort && ragdolls.actif(cle)) { if (p.e.projete != 1) { ragdolls.rendre(cle); if (const auto L = lances_.find(cle); L != lances_.end() && !L->second.fini) lances_.erase(L); } else if (animes_) lances_[cle].pas(cle, p.e.projT - p.e.projDuree, ragdolls, mouvements_, modeles_[size_t(p.modele)].echelle, E); }
  if (const auto L = lances_.find(cle); L != lances_.end() && L->second.fini && !L->second.rejoindre(dt, E)) lances_.erase(L);
  std::array<float, NB_MATRICES * 12> autre; if (p.cacCle >= 0 && E.cacLibre && ragdolls.image(uint32_t(p.cacCle), autre.data())) E.cacCorps = autre.data();
  s.pas(dt, E, modeles_[size_t(p.modele)], animes_ ? &mouvements_ : nullptr, echelle, o, reglages);
  if (!p.premiere && !p.assis && echelle < 1.01f) corpsMou(cle, p, s, o, dt);
  if (p.e.mort && p.distance < 60 && echelle < 1.01f && !p.assis) { Gisant g; g.image = image_; Soldat::membres(modeles_[size_t(p.modele)], o, g.m.data()); if (std::max(g.m[0].b.y, g.m[1].b.y) - p.e.y < 0.6f) gisants_[cle] = g; }
  if (p.premiere) { const auto q = s.penche(); penche[0] = q.x; penche[1] = q.y; penche[2] = q.z; }
  if (std::fabs(inc.w) < 0.99999f) { const wr::anim::Point c0 = tourner(inc, {1, 0, 0}), c1 = tourner(inc, {0, 1, 0}), c2 = tourner(inc, {0, 0, 1}), tr = E.siege - tourner(inc, E.siege); const float T[12] = {c0.x, c1.x, c2.x, tr.x, c0.y, c1.y, c2.y, tr.y, c0.z, c1.z, c2.z, tr.z}; const auto porter = [&](float* m) { float r[12]; for (int l = 0; l < 3; ++l) for (int c = 0; c < 4; ++c) r[l * 4 + c] = T[l * 4] * m[c] + T[l * 4 + 1] * m[4 + c] + T[l * 4 + 2] * m[8 + c] + (c == 3 ? T[l * 4 + 3] : 0); std::memcpy(m, r, sizeof r); };
    for (int b = 0; b < NB_MATRICES; ++b) porter(o + b * 12); wr::anim::Soldat::Pieces& P = s.pieces(); porter(P.chargeurM); porter(P.dosM); porter(P.caisseM); porter(P.torse); porter(P.mainM); porter(P.objetM); }
  if (p.premiere && p.assis && !p.e.arme) {   // à bord, ses mains tiennent les commandes : le corps ne bouge pas, c'est l'œil qui va à la tête
    const Point t0 = modeles_[size_t(p.modele)].repos.p[CRANE]; const Vec tete = point(o + size_t(CRANE) * 12, {t0.x, t0.y + 0.08f, t0.z + 0.02f}); const float d[3] = {tete.x - E.siege.x, tete.y - E.siege.y, tete.z - E.siege.z}; for (int i = 0; i < 3; ++i) oeilBord[i] += (d[i] - oeilBord[i]) * (1 - std::exp(-dt * 6)); for (int b : {CRANE, COU}) { float* c = o + size_t(b) * 12; std::memset(c, 0, 12 * 4); c[3] = tete.x - vue.avant[0] * 0.35f; c[7] = tete.y - (b == COU ? 0.3f : 0.1f); c[11] = tete.z - vue.avant[2] * 0.35f; }
  } else if (p.premiere) {   // l'œil prend la place de la tête ; en visant, tout le corps suit l'arme jusqu'à ce que sa ligne de mire passe par l'œil
    float* A = o + OS_ARME * 12; const float* C = o + size_t(CRANE) * 12; const Point t0 = modeles_[size_t(p.modele)].repos.p[CRANE]; const Vec tete = point(C, {t0.x, t0.y + 0.08f, t0.z + 0.02f}), oeil{vue.oeil[0], vue.oeil[1], vue.oeil[2]}, f = unitaire({vue.avant[0], vue.avant[1], vue.avant[2]}), dr = unitaire(vect({0, 1, 0}, f)), ht = vect(f, dr);
    Vec a{0, 0.06f, 0}, d{0, 0, 1}; float recul = 0.24f; if (ma >= 0) { const RenduArmes::Modele& w = armes.modele(ma); if (w.optique >= 0) { a = w.p[RenduArmes::LUNETTE] + armes.oculaire(w.optique); recul = 0.06f; } else if (w.guidon.z > w.cran.z + 0.03f) { a = w.cran; d = unitaire(w.guidon - w.cran); a.y += p.e.famille == wr::handling::Family::Pistol ? 0.0025f : 0.0045f; recul = p.e.famille == wr::handling::Family::Pistol ? 0.42f : std::clamp(w.cran.z + 0.21f, 0.07f, 0.45f); } }
    const Vec x{1, 0, 0}, y = unitaire(vect(d, x)); const auto col = [](const float* m, int k) { return Vec{m[k], m[4 + k], m[8 + k]}; }; Vec R[3], W[3] = {col(A, 0), col(A, 1), col(A, 2)}; const Vec dep = oeil - tete; const float k = p.e.arme ? vue.visee * vue.visee * (3 - 2 * vue.visee) : 0;
    // repère voulu de l'arme : d → avant, y → haut ; W = [x y z] de l'arme. Colonnes voulues = image des axes de l'arme
    const auto image = [&](Vec v) { return dr * scal(v, x) + ht * scal(v, y) + f * scal(v, d); }; const Vec E[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}; for (int c = 0; c < 3; ++c) R[c] = W[c] * (1 - k) + image(E[c]) * k; R[2] = unitaire(R[2]); R[0] = unitaire(vect(R[1], R[2])); R[1] = vect(R[2], R[0]);
    for (Vec& r : R) r = unitaire(r + vect({0, 1, 0}, r) * vue.retard[0] + vect(dr, r) * vue.retard[1]);   // l'arme traîne derrière le regard
    const Vec p0 = Vec{A[3], A[7], A[11]} + dep, p1 = oeil + f * recul - (R[0] * a.x + R[1] * a.y + R[2] * a.z), pf = p0 * (1 - k) + p1 * k - f * (0.03f * vue.recul);
    float T[12]; const Vec po{A[3], A[7], A[11]}; for (int c = 0; c < 3; ++c) { const Vec w{W[0].x * (c == 0) + W[0].y * (c == 1) + W[0].z * (c == 2), W[1].x * (c == 0) + W[1].y * (c == 1) + W[1].z * (c == 2), W[2].x * (c == 0) + W[2].y * (c == 1) + W[2].z * (c == 2)}, q = R[0] * w.x + R[1] * w.y + R[2] * w.z; T[c] = q.x; T[4 + c] = q.y; T[8 + c] = q.z; }   // T = R · Wᵀ
    const Vec tr = pf - direction(T, po); T[3] = tr.x; T[7] = tr.y; T[11] = tr.z; const auto porter = [&](float* m) { float r[12]; for (int l = 0; l < 3; ++l) for (int c = 0; c < 4; ++c) r[l * 4 + c] = T[l * 4] * m[c] + T[l * 4 + 1] * m[4 + c] + T[l * 4 + 2] * m[8 + c] + (c == 3 ? T[l * 4 + 3] : 0); std::memcpy(m, r, sizeof r); };
    for (int b = 0; b < NB_MATRICES; ++b) porter(o + b * 12); wr::anim::Soldat::Pieces& P = s.pieces(); porter(P.chargeurM); porter(P.dosM); porter(P.caisseM); porter(P.torse); porter(P.mainM); porter(P.objetM);
    const auto effacer = [&](int b, float bas = 0.30f) { float* c = o + b * 12; std::memset(c, 0, 12 * 4); c[3] = oeil.x - f.x * 0.35f; c[7] = oeil.y - bas; c[11] = oeil.z - f.z * 0.35f; }; effacer(COU); if (k > 0.05f || p.e.famille == wr::handling::Family::Pistol) for (int b : {BASSIN_, HANCHE, CUISSE_G, TIBIA_G, PIED_G, CUISSE_D, TIBIA_D, PIED_D, VENTRE, POITRINE, EPAULE_G, EPAULE_D, BRAS_G_, BRAS_D_}) effacer(b, 0.9f);   // en visant : les avant-bras, les mains et l'arme seulement
    float* c = o + size_t(CRANE) * 12; std::memset(c, 0, 12 * 4); c[3] = oeil.x - f.x * 0.35f; c[7] = oeil.y - 0.1f; c[11] = oeil.z - f.z * 0.35f; }   // la tête ne se voit pas elle-même
  if (echelle < 1.01f) elan(cle, p, o, dt);
  if (p.caisse >= 0 && s.pieces().caisse) std::memcpy(caisses[p.caisse].data(), s.pieces().caisseM, sizeof(float) * 12);
  if (place && p.visible) { Inst i{{float(n_ % PAR_LIGNE) * NB_MATRICES * 3, float(n_ / PAR_LIGNE), p.clarte, p.chaleur}, {p.teinte[0], p.teinte[1], p.teinte[2], 1}}; const int l = p.premiere || p.distance < 14 ? 0 : p.distance < 45 ? 1 : 2;   // paliers DÉCLARÉS, m
    lots_[p.modele * 4 + l].push_back(i); const bool arme = p.arme >= 0 && p.e.arme && size_t(p.arme) < armes_.size() && p.distance < 250; armeVue = false; const Reperes ou = p.distance < PROCHE_M ? reperes(o) : Reperes{}; const Gabarit& G = modeles_[size_t(p.modele)].gabarit; const float terre = p.e.y + 0.006f; const auto corps = [&](Vec q, bool coller) { wr::anim::Point r{q.x, q.y, q.z}; for (int i = 0; i < 2 && coller; ++i) r = G.epaule(ou, r, 0.003f, true); r = G.epaule(ou, r, 0.003f, false); r = G.repousser(ou, r, 0.006f, Gabarit::TOUT & ~Gabarit::EPAULES); if (p.e.mort) r.y = std::max(r.y, terre); return Vec{r.x, r.y, r.z}; };
    if (arme && ma >= 0) { std::memcpy(armeM, o + wr::anim::OS_ARME * 12, sizeof armeM); armeVue = true; const auto& P = s.pieces(); const AspectArme A{p.clarte, p.chaleur * 0.8f, p.usure}; const bool lanceur = p.e.famille == wr::handling::Family::Launcher, proche = p.distance < PROCHE_M && echelle < 1.01f && !(p.premiere && vue.visee > 0.05f);
      armes.ajouter(ma, armeM, A, p.distance, {armes.modele(ma).fixe && !P.neuf ? 0 : P.chargeur ? P.chargeur : lanceur && p.e.vide ? 1 : 0, P.culasse, P.chargeurM, P.neuf ? p.ballesApres : p.balles, P.bascule}); if (P.objet != Objet::Rien) armes.cartouches(ma, P.objetM, A, p.distance, P.objet, P.nObjet, P.rang, P.pousse, P.cache);
      Tenu& T = tenus_[cle]; if (P.chargeur == 1 && !P.neuf && T.etat != 1 && T.arme == ma && p.e.vide && !lanceur && !armes.modele(ma).fixe && p.distance < 40 && echelle < 1.01f) { Chute c{ma, {}}; std::memcpy(c.m, T.m, sizeof c.m); chutes.push_back(c); }   // chargeur vide : la main le lâche ; entamé : il retourne à la poche
      T.etat = P.chargeur; T.arme = ma; std::memcpy(T.m, P.chargeur == 2 ? P.chargeurM : armeM, sizeof T.m); if (proche) armes.sangle(cle * 2, ma, armeM, P.torse, P.passe[0], P.tient[0], P.mainM, dt, A, corps, P.bascule); }
    else if (arme) lots_[(1 << 20) + p.arme].push_back(i);
    if (const auto& P = s.pieces(); P.dos && md >= 0 && p.distance < 250) { const AspectArme A{p.clarte, p.chaleur * 0.8f, p.usure}; armes.ajouter(md, P.dosM, A, p.distance, {}); if (!E.dosPoing && p.distance < PROCHE_M && echelle < 1.01f && !(p.premiere && vue.visee > 0.05f)) armes.sangle(cle * 2 + 1, md, P.dosM, P.torse, P.passe[1], P.tient[1], P.mainM, dt, A, corps); }
    if (p.contour) { for (int k = 0; k < 3; ++k) i.c[k] = float(p.contour >> (16 - 8 * k) & 255) / 255; i.c[3] = 0.75f; contours_[p.modele * 4 + std::max(1, l)].push_back(i); if (arme && ma < 0) contours_[(1 << 20) + p.arme].push_back(i); }
    ++n_; }
  ms += std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - t0).count(); return s;
}
void RenduPersos::envoyer() { dessines = n_; if (n_) { const uint16_t h = uint16_t((n_ + PAR_LIGNE - 1) / PAR_LIGNE); bgfx::updateTexture2D(tOs_, 0, 0, 0, 0, LARGEUR, h, bgfx::copy(matrices_.data(), uint32_t(LARGEUR) * h * 16)); } }
void RenduPersos::lots(bgfx::ViewId vue, uint64_t etat, uint32_t stencil, const std::function<void()>& u, const std::map<int, std::vector<Inst>>& L, bgfx::ProgramHandle p) {
  for (const auto& [k, v] : L) { const uint32_t n = uint32_t(v.size()); if (!n || bgfx::getAvailInstanceDataBuffer(n, sizeof(Inst)) < n) continue; const bool arme = k >= 1 << 20; const Lod& l = arme ? armes_[size_t(k - (1 << 20))] : corps(k / 4).lod[k % 4];
    bgfx::InstanceDataBuffer b; bgfx::allocInstanceDataBuffer(&b, n, sizeof(Inst)); std::memcpy(b.data, v.data(), n * sizeof(Inst)); u();
    const bool tex = !arme && bgfx::isValid(corps(k / 4).couleur); bgfx::setTexture(0, sOs_, tOs_); bgfx::setTexture(1, sCouleur_, tex ? corps(k / 4).couleur : blanc_); bgfx::setTexture(2, sNormale_, tex ? corps(k / 4).normale : plat_);
    bgfx::setVertexBuffer(0, l.vb); bgfx::setIndexBuffer(l.ib); bgfx::setInstanceDataBuffer(&b); bgfx::setState(etat); bgfx::setStencil(stencil); bgfx::submit(vue, p); }
}
void RenduPersos::dessiner(bgfx::ViewId v, uint64_t e, uint32_t s, const std::function<void()>& u) { lots(v, e, s, u, lots_, pPerso_); armes.dessiner(v, e, s, u); }
void RenduPersos::contours(bgfx::ViewId v, uint64_t e, uint32_t s, const std::function<void()>& u) { lots(v, e, s, u, contours_, pContour_); }

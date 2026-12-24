#include "effets.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <fstream>
#include <initializer_list>
#include "shaders_g1.hpp"

float Effets::hasard() { g_ ^= g_ << 13; g_ ^= g_ >> 17; g_ ^= g_ << 5; return float(g_ >> 8) / 16777216.f; }
float Effets::autour(const Emetteur& e, int q, float x) { const float h = e.c[q + 1].lire(x); return e.c[q].lire(x) + (h != 0 ? h * s1() : 0.f); }
static Vec tourner(Vec v, Vec axe, float a) { const float c = std::cos(a), s = std::sin(a); return v * c + vect(axe, v) * s + axe * (scal(axe, v) * (1 - c)); }

void Effets::init(const std::string& assets) {
  static const float Q[18] = {-1, -1, 0, 1, -1, 0, 1, 1, 0, -1, -1, 0, 1, 1, 0, -1, 1, 0}; bgfx::VertexLayout l; l.begin().add(bgfx::Attrib::Position, 3, bgfx::AttribType::Float).end(); vb_ = bgfx::createVertexBuffer(bgfx::makeRef(Q, sizeof Q), l); prog_ = g1shaders::programme("vs_particule", "fs_particule"); progOnde_ = g1shaders::programme("vs_particule", "fs_onde");
  sAtlas_ = bgfx::createUniform("s_atlas", bgfx::UniformType::Sampler); uRampe_ = bgfx::createUniform("u_rampe", bgfx::UniformType::Vec4, 32); uAtlas_ = bgfx::createUniform("u_atlas", bgfx::UniformType::Vec4);
  std::ifstream f(assets + "/effets/effets.wref"); std::string m; int version = 0; if (!(f >> m >> version) || m != "WREF" || version != 3) { std::printf("effets : assets/effets/effets.wref absent ou ancien (outils/effets_jc4.py) — ni explosions ni flammes\n"); return; }
  { int n = 0; f >> m >> n >> cote_[0] >> cote_[1]; if (m != "I" || n < 0 || n > 4096) return; images_.resize(size_t(n)); for (Image& i : images_) { f >> i.x >> i.y >> i.w >> i.h >> i.cols >> i.rangs; i.cols = std::max(1, i.cols); i.rangs = std::max(1, i.rangs); } f >> m >> n; for (int i = 0; i < n * 32; ++i) { float c[3]; f >> c[0] >> c[1] >> c[2]; if (i < 32) std::copy(c, c + 3, rampe_[i]); } }
  { std::ifstream g(assets + "/effets/effets.dds", std::ios::binary); const std::vector<char> b((std::istreambuf_iterator<char>(g)), {}); if (b.size() > 148) atlas_ = bgfx::createTexture(bgfx::copy(b.data(), uint32_t(b.size())), BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP, 0); if (!bgfx::isValid(atlas_)) return; }
  std::string nom; int n = 0, ns = 0, nx = 0, nl = 0, total = 0; Recette r; while (f >> m >> nom >> r.tnt >> r.axe >> n >> ns >> nx >> nl) { if (m != "E" || n < 0 || n > 200 || ns < 0 || ns > 20 || nx < 0 || nx > 20 || nl < 0 || nl > 20) break; r.e.clear(); r.s.clear(); r.x.clear(); r.l.clear();
    for (int i = 0; i < n && f; ++i) { Emetteur e{}; f >> e.parent >> e.drapeaux >> e.face >> e.melange >> e.forme >> e.image >> e.i0 >> e.i1 >> e.fin >> e.reprise >> e.debut >> e.duree >> e.maxi >> e.rampe; for (Courbe& c : e.c) { int k = 0; f >> k; if (k < 1 || k > 16) { f.setstate(std::ios::failbit); k = 1; } c.n = uint8_t(k); for (int j = 0; j < k; ++j) f >> c.v[j]; }
      for (float& v : e.k) f >> v; int k = 0; f >> k; for (int j = 0; j < k && f; ++j) { float q[6]; for (float& v : q) f >> v; e.retour.push_back({int(q[0]), int(q[1]), q[2], q[3], q[4], q[5]}); }
      if (e.image < 0 || e.image >= int(images_.size())) { e.image = -1; e.drapeaux |= MUET; } if (e.parent >= i || e.parent < -1) e.parent = -1; e.maxi = std::clamp(e.maxi, 1, 400);
      // une fois : jamais moins d'une particule, ni plus que la place réservée par le jeu (MaxParticles vivantes à la fois)
      float debit = 0; for (int j = 0; j < 16; ++j) debit += e.c[DEBIT].lire((float(j) + 0.5f) / 16) / 16; e.total = std::min(std::max(1.f, std::round(debit * e.duree)), float(e.maxi) * std::max(1.f, e.duree / std::max(0.05f, e.c[VIE].v[0]))); r.e.push_back(std::move(e)); if (r.e.back().parent >= 0) r.e[size_t(r.e.back().parent)].enfants.push_back(i); ++total; }
    for (int i = 0; i < ns; ++i) { Secousse s{}; f >> s.debut >> s.duree >> s.amp[0] >> s.amp[1] >> s.amp[2] >> s.frequence >> s.rayon >> s.chute; r.s.push_back(s); }
    for (int i = 0; i < nx; ++i) { Ecran x{}; float a, b; f >> x.debut >> x.duree >> x.c[0] >> x.c[1] >> x.c[2] >> x.force >> a >> b >> x.portee; for (float& v : x.courbe) f >> v; x.file = a * b > 0; r.x.push_back(x); }
    for (int i = 0; i < nl; ++i) { Lumiere q{}; f >> q.debut >> q.vie >> q.rayon >> q.c[0] >> q.c[1] >> q.c[2] >> q.force; for (float& v : q.courbe) f >> v; r.l.push_back(q); }
    if (!f) break; recettes_[nom] = r; }
  std::printf("effets : %d recettes, %d émetteurs, %d images\n", int(recettes_.size()), total, int(images_.size()));
}
void Effets::shutdown() { if (bgfx::isValid(vb_)) bgfx::destroy(vb_); if (bgfx::isValid(prog_)) bgfx::destroy(prog_); if (bgfx::isValid(progOnde_)) bgfx::destroy(progOnde_); if (bgfx::isValid(atlas_)) bgfx::destroy(atlas_); for (bgfx::UniformHandle u : {sAtlas_, uRampe_, uAtlas_}) if (bgfx::isValid(u)) bgfx::destroy(u); }
const Effets::Recette* Effets::recette(const std::string& nom) const { const auto i = recettes_.find(nom); return i == recettes_.end() ? nullptr : &i->second; }

// ---- repère d'un effet : y en haut, avant vers −z. MESURÉ sur les feux de bouche (lacet 3π/2 = −z) et les tuyères (lacet π/2 = +z)
Effets::Actif Effets::actif(const Recette& r, int e, Vec p, Vec u, Vec d, float s, float force, bool enLAir) const {
  Actif a{}; a.r = &r; a.e = e; a.p = p; a.u = u; a.s = s; a.force = force; a.gaz = 1; a.enLAir = enLAir; a.t = -r.e[size_t(e)].debut; a.reste = 0.999f; a.vie = 1e9f; d = unitaire(d); const Vec haut{0, 1, 0};
  if (r.axe == 0) { a.Y = d; a.X = unitaire(vect(a.Y, std::fabs(d.z) < 0.9f ? Vec{0, 0, 1} : Vec{1, 0, 0})); a.Z = vect(a.X, a.Y); } else { a.Z = d * (r.axe == 1 ? -1.f : 1.f); a.X = unitaire(vect(std::fabs(d.y) < 0.98f ? haut : Vec{1, 0, 0}, a.Z)); a.Y = vect(a.Z, a.X); } return a;
}
void Effets::lancer(const std::string& nom, Vec p, Vec d, Vec u, float s, bool enLAir) {
  const Recette* r = recette(nom); if (!r) return; for (size_t i = 0; i < r->e.size(); ++i) if (r->e[i].parent < 0) actifs_.push_back(actif(*r, int(i), p, u, d, s, 1, enLAir));
  for (Secousse c : r->s) { c.p = p; c.rayon *= std::max(1.f, s); secousses.push_back(c); } for (Ecran x : r->x) { x.p = p; x.portee *= std::max(1.f, s); ecrans.push_back(x); }
  for (const Lumiere& q : r->l) { const float k = std::min(1.4f, 0.45f * std::cbrt(q.force)); l_.push_back({p + Vec{0, r->axe ? 0.f : 0.8f * s, 0}, std::min(90.f, q.rayon * s), -q.debut, std::max(0.03f, q.vie), {k * q.c[0], k * q.c[1], k * q.c[2]}, q.courbe}); }
}
void Effets::origine(float x, float z) {
  const Vec d{origine_[0] - x, 0, origine_[1] - z}; origine_[0] = x; origine_[1] = z; if (!originePosee_) { originePosee_ = true; return; } if (d.x == 0 && d.z == 0) return;
  for (Particule& p : p_) p.p = p.p + d; for (Actif& a : actifs_) a.p = a.p + d; for (Lueur& l : l_) l.p = l.p + d; for (auto& [c, t] : tenus_) { t.p = t.p + d; for (Actif& a : t.a) a.p = a.p + d; }
}
void Effets::tenir(uint64_t cle, const std::string& nom, Vec p, Vec d, Vec u, float s, float force, float gaz) {
  const Recette* r = recette(nom); if (!r) return; Tenu& t = tenus_[cle]; if (t.nom != nom) { t.a.clear(); t.nom = nom; t.local = false; for (size_t i = 0; i < r->e.size(); ++i) if (r->e[i].parent < 0) { t.a.push_back(actif(*r, int(i), p, u, d, s, force, false)); t.a.back().cle = cle; t.local |= (r->e[i].drapeaux & LOCAL) != 0; } t.p = p; }
  if (t.a.empty()) return; if (t.local) { const Vec q = p - t.p; for (Particule& k : p_) if (k.cle == cle) k.p = k.p + q; }   // simulé dans le repère de l'effet : la flamme suit la tuyère dessinée, à l'image près
  t.p = p; t.vu = true; const Actif b = actif(*r, 0, p, u, d, s, force, false); for (Actif& a : t.a) { a.p = p; a.u = u; a.X = b.X; a.Y = b.Y; a.Z = b.Z; a.s = s; a.force = force; a.gaz = gaz; }
}
void Effets::emettre(const Actif& a, float x, float recul, const std::function<float(float, float)>& sol) {
  const Emetteur& e = a.r->e[size_t(a.e)]; if (p_.size() >= 9000) return; const auto monde = [&](Vec q) { return a.X * q.x + a.Y * q.y + a.Z * q.z; }; Vec n{0, 1, 0}, o{};
  if (e.forme == 2) o = {(e.c[RAYON].lire(x) + e.c[RAYONH].lire(x)) * 0.5f * s1(), (e.c[HAUT].lire(x) + e.c[HAUTH].lire(x)) * 0.5f * s1(), (e.c[SITE].lire(x) + e.c[SITEH].lire(x)) * 0.5f * s1()};
  else { const float y = autour(e, LACET, x), h = e.forme == 0 ? autour(e, SITE, x) : 0.f, R = autour(e, RAYON, x); n = {std::cos(y) * std::cos(h), std::sin(h), std::sin(y) * std::cos(h)}; o = n * R; if (e.forme == 1) o.y = autour(e, HAUT, x); }
  float kTaille = 1, kVie = 1, kVitesse = 1, kOpac = 1; for (const Retour& r : e.retour) { const float k = r.de(r.source ? a.gaz : longueur(a.u)); (r.quoi == 1 ? kTaille : r.quoi == 2 ? kVie : r.quoi == 3 ? kVitesse : r.quoi == 4 ? kOpac : tremble_) *= k; } tremble_ = 1;
  Particule p{}; p.e = &e; p.s = a.s; p.enLAir = a.enLAir; p.p = a.p + monde(o + Vec{e.c[PX].lire(x), e.c[PY].lire(x), e.c[PZ].lire(x)}) * a.s; p.v = monde(n * autour(e, VN, x) + Vec{autour(e, VX, x), autour(e, VY, x), autour(e, VZ, x)}) * (a.s * kVitesse) + a.v * e.c[HERITE].lire(x); p.vie = autour(e, VIE, x) * kVie; if (p.vie < 0.012f) p.vie = 0.034f;   // plus bref qu'une image : montré une image
  p.taille = autour(e, TAILLE, x) * a.s * kTaille; p.opac = std::clamp(autour(e, OPAC, x), 0.f, 1.f) * kOpac * (e.drapeaux & BOUCLE ? std::min(1.f, 0.35f + 0.65f * a.force) : 1.f); const float b = autour(e, ECLAT, x); for (int k = 0; k < 3; ++k) p.c[k] = std::max(0.f, e.k[CR + k] * b); p.angle = autour(e, ANGLE, x); p.rot = autour(e, ROT, x); p.graine = hasard(); p.i0 = float(e.i0 + int(hasard() * float(std::max(0, e.i1 - e.i0) + 1))); if (p.taille <= 0 || p.opac <= 0) return;
  p.dir = longueur(p.v) > 0.01f ? unitaire(p.v) : a.Y; if (e.face >= AXE_X) { Vec X = e.face == AXE_X ? Vec{0, 0, 1} : Vec{1, 0, 0}, Y = e.face == AXE_Y ? Vec{0, 0, 1} : Vec{0, 1, 0}; const float r[3] = {e.k[AX] + e.k[AXH] * s1(), e.k[AY] + e.k[AYH] * s1(), e.k[AZ] + e.k[AZH] * s1()}; const Vec U[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}; for (int k = 0; k < 3; ++k) if (r[k] != 0) { X = tourner(X, U[k], r[k]); Y = tourner(Y, U[k], r[k]); } p.X = monde(X); p.Y = monde(Y); }
  if (e.drapeaux & LOCAL && a.cle) p.cle = a.cle; else if (e.c[HERITE].v[0] != 0 && !a.v.x && !a.v.y && !a.v.z) p.v = p.v + a.u * e.c[HERITE].lire(x); if (!p.cle) p.p = p.p - a.u * recul;
  if (!a.enLAir && !(e.drapeaux & REFRACTION) && a.r->axe == 0 && p.p.y < a.p.y + 30) p.p.y = std::max(p.p.y, sol(p.p.x, p.p.z) + (p.taille > 0.8f ? std::min(0.12f * p.taille, 0.5f) : 0.02f));
  p.p = p.p + p.v * recul; p.t = recul;   // née entre deux images : elle a déjà fait ce bout de chemin
  for (int k : e.enfants) { Actif c = actif(*a.r, k, p.p, {}, {0, 1, 0}, a.s, a.force, a.enLAir); c.X = a.X; c.Y = a.Y; c.Z = a.Z; c.v = p.v; c.vie = p.vie; c.air = e.c[PAIR].lire(0.3f); c.g = e.c[PPOIDS].lire(0.3f); neufs_.push_back(c); }   // traînée : un émetteur porté par la particule
  if (!(e.drapeaux & MUET)) p_.push_back(p);
}
bool Effets::avancer(Actif& a, float dt, const std::function<float(float, float)>& sol) {   // faux : il a fini
  const Emetteur& e = a.r->e[size_t(a.e)]; const bool tenu = a.cle != 0, porte = e.parent >= 0; const float t0 = a.t; a.t += dt; if (porte) { a.v = a.v * std::exp(-a.air * dt) + Vec{0, a.g * dt, 0}; a.p = a.p + a.v * dt; a.vie -= dt; if (a.vie <= 0) return false; if (!a.enLAir) if (const float y = sol(a.p.x, a.p.z); a.p.y < y) { a.p.y = y; a.v = {a.v.x * 0.5f, std::fabs(a.v.y) * 0.3f, a.v.z * 0.5f}; } }
  if (a.t <= 0) return true; const bool boucle = (tenu || porte) && e.drapeaux & BOUCLE; if (!boucle && (t0 >= e.duree || a.emis >= e.total) && (t0 > 0 || a.emis > 0)) return tenu; const float d = std::max(e.duree, 1e-3f), h = boucle ? std::min(dt, a.t) : std::min(a.t, d) - std::max(t0, 0.f), x = boucle ? std::fmod(a.t, d) / d : std::clamp((std::max(t0, 0.f) + h * 0.5f) / d, 0.f, 1.f);
  float debit = std::max(0.f, autour(e, DEBIT, x)); for (const Retour& r : e.retour) if (r.quoi == 0 || r.quoi == 6) { const float k = r.de(r.source ? a.gaz : longueur(a.u)); debit = r.quoi ? debit * k : k; } const float loin = longueur(a.p - oeil_), detail = loin < 120 ? 1.f : loin < 350 ? 0.65f : 0.35f;
  if (boucle) debit = std::min(debit, float(e.maxi) / std::max(0.05f, e.c[VIE].lire(x))) * std::min(1.f, a.force) * detail; a.reste += debit * h; int n = int(a.reste); if (!boucle) n = std::min(n, int(e.total - a.emis)); n = std::min(n, 120); a.reste -= std::floor(a.reste);
  const float garde = !boucle && e.total > 4 ? detail : 1.f; for (int i = 0; i < n; ++i) if (garde >= 1 || hasard() < garde) emettre(a, x, std::min(dt, h) * (float(i) + hasard()) / float(n), sol); a.emis += float(n); return true;
}

// ---- quelle recette pour quelle munition
void Effets::explosion(Vec o, float tnt, float rayon, int effet, int surface, const std::string& arme) {
  static const char* S[] = {"_sol", "_beton", "_metal", "_eau", "_sol"}; const Vec haut{0, 1, 0}; const auto contient = [&](const char* q) { return arme.find(q) != std::string::npos; };
  if (effet == 12) { lancer("impact_sec", o, haut, {}, 1); return; } if (tnt <= 0) tnt = 0.1f * std::pow(std::max(rayon, 1.f) / 7, 3.f);   // arme à main sans masse connue : son rayon la donne (7 m pour 0,1 kg, Hopkinson-Cranz)
  std::string n; const bool air = surface == AIR, creuse = effet == 6 || effet == 11 || contient("rpg") || contient("law") || contient("panzer") || contient("bazooka") || contient("roquette") || contient("s5") || contient("s8") || contient("sneb");
  if (contient("claymore") || contient("mon50") || contient("mon_50")) n = "claymore"; else if (contient("c4") || contient("semtex") || contient("charge")) n = "c4"; else if (contient("mine") && !air) n = "mine_sol";
  else if (air) n = tnt < 0.05f ? "grenade_air" : tnt < 20 ? "flak_air" : "missile"; else if (tnt >= 20 && surface == EAU) n = "bombe_eau"; else if (tnt >= 90) n = "bombe_lourde"; else if (tnt >= 25) n = "bombe_moyenne"; else if (tnt >= 9) n = surface == EAU ? "missile_eau" : "missile";
  else if (creuse && tnt >= 0.09f) n = std::string("roquette") + S[surface]; else if (tnt >= 0.6f) n = surface == EAU ? "roquette_eau" : std::string("obus") + S[surface]; else n = std::string("grenade") + S[surface];
  const Recette* r = recette(n); lancer(n, o, haut, {}, std::clamp(std::cbrt(tnt / std::max(0.01f, r ? r->tnt : 1.f)), 0.4f, 2.5f), air);
}
void Effets::epave(Vec o, const std::string& nom, int genre, float masse) {
  const char* n = genre == 5 ? "helicoptere" : genre == 4 ? "avion" : genre == 3 ? "bateau" : nom == "char" ? "char" : masse > 6000 ? "camion" : "voiture"; lancer(n, o, {0, 1, 0}, {}, std::clamp(std::cbrt(masse / (genre == 4 || genre == 5 ? 9000.f : genre == 3 ? 20000.f : nom == "char" ? 40000.f : masse > 6000 ? 9000.f : 1500.f)), 0.6f, 1.6f));
}
void Effets::rate(Vec p, float cal) { lancer("impact_sec", p, {0, 1, 0}, {}, std::clamp(cal / 150, 0.4f, 1.5f)); }
void Effets::canon(Vec b, Vec z, Vec u, float cal, float sol, bool aeronef) {
  const bool haut = sol > 4; if (cal >= 57) lancer("canon", b, z, u, std::clamp(cal / 120, 0.5f, 1.25f), haut); else if (cal >= 20) lancer("canon_auto", b, z, u, cal / 25, haut); else lancer(aeronef ? "mitrailleuse_heli" : cal > 10 ? "mitrailleuse_lourde" : "coaxiale", b, z, u, 1, haut);
}
void Effets::depart(Vec b, Vec z, Vec u, float cal, bool aeronef) { lancer(aeronef ? "depart_helico" : "depart_missile", b, z, u, std::clamp(cal / 130, 0.5f, 1.3f), aeronef); }
void Effets::moteur(uint64_t cle, Vec p, Vec v, float cal, bool guide) { const Vec z = unitaire(v); tenir(cle, guide ? "sillage_missile" : "sillage_roquette", p - z * (cal * 9), z * -1, v, std::clamp(cal / 0.10f, 0.6f, 1.6f)); }

void Effets::tir(const RenduArmes& A, int arme, const float* m, bool lanceur, bool poing) {
  const RenduArmes::Modele& M = A.modele(arme); const Vec z = unitaire(direction(m, {0, 0, 1})), b = point(m, M.p[RenduArmes::BOUCHE]); const auto un = [&](std::initializer_list<const char*> L) { for (const char* q : L) if (M.id.find(q) != std::string::npos) return true; return false; };
  lancer(lanceur ? "depart_epaule" : poing ? "pistolet" : un({"m79", "gp25", "m203"}) ? "lance_grenade" : un({"spas", "remington", "ithaca", "mossberg", "pompe", "browning_auto"}) ? "pompe" : un({"mosin", "svd", "kar98", "l42", "dragunov", "enfield"}) ? "precision" : un({"pkm", "m60", "mg", "dp28", "rpk", "rpd", "fn_mag", "minimi", "bar_"}) ? "mitrailleuse" : un({"ppsh", "mp40", "mp5", "thompson", "uzi", "sterling", "sa_25", "skorpion"}) ? "mitraillette" : "fusil", b, z, {}, 1);
  if (lanceur) if (const Vec q = longueur(M.p[RenduArmes::TUYERE]) > 1e-4f ? point(m, M.p[RenduArmes::TUYERE]) : b; true) lancer("depart_epaule", q, z * -1, {}, 0.8f);   // souffle à la tuyère
  if (M.douille >= 0) { if (d_.size() >= 200) d_.erase(d_.begin()); Douille d{}; d.modele = M.douille; d.attente = M.verrou == 1 ? 0.55f : M.verrou == 2 ? 0.28f : 0.02f; d.p = point(m, M.p[RenduArmes::EJECTION]); const float cote = M.p[RenduArmes::EJECTION].x > 0.004f ? 1.f : -1.f;   // la droite de l'arme est −x
    d.v = direction(m, {cote * (1.6f + 1.2f * hasard()), 1.3f + 0.9f * hasard(), -0.7f + 0.9f * hasard()}); const float a = std::atan2(z.x, z.z) * 0.5f; d.q[1] = std::sin(a); d.q[3] = std::cos(a); for (float& w : d.w) w = (hasard() - 0.5f) * 50; d.chaleur = 1; d_.push_back(d); }
}

void Effets::chargeur(const RenduArmes& A, int arme, const float* m) {
  if (d_.size() >= 200) d_.erase(d_.begin()); Douille d{}; d.modele = arme; d.chargeur = true; d.centre = A.modele(arme).p[RenduArmes::CHARGEUR]; d.p = point(m, d.centre); d.v = {(hasard() - 0.5f) * 0.6f, -0.3f, (hasard() - 0.5f) * 0.6f}; d.chaleur = 0.3f; const Vec z = direction(m, {0, 0, 1}); const float a = std::atan2(z.x, z.z) * 0.5f; d.q[1] = std::sin(a); d.q[3] = std::cos(a); for (float& w : d.w) w = (hasard() - 0.5f) * 7; d_.push_back(d);
}

void Effets::nappe(Vec c, float R, bool feu, float age, float reste) {
  const uint64_t cle = 3ull << 40 | uint64_t(uint32_t(std::lround((c.x + origine_[0]) * 4)) & 0xfffff) << 20 | uint64_t(uint32_t(std::lround((c.z + origine_[1]) * 4)) & 0xfffff); const float f = std::min(1.f, std::min(age * 4 + 0.3f, reste / 4)); if (f <= 0) return;
  if (!feu) { tenir(cle, "fumigene", c, {0, 1, 0}, {}, std::max(0.6f, R / 3.5f), f); return; }
  tenir(cle, "feu_sol", c, {0, 1, 0}, {}, R / 2.2f, f); tremble_ = 1; const float v = 0.75f + 0.25f * hasard(); l_.push_back({c + Vec{0, 0.8f, 0}, 5 + 3 * R, 0, 0.02f, {0.9f * f * v, 0.42f * f * v, 0.14f * f * v}, nullptr});
}
void Effets::vehicule(uint64_t cle, Vec c, Vec u, float fumee, float flammes, float R) {
  if (flammes > 0) { tenir(cle, flammes > 0.6f ? "feu_grand" : flammes > 0.35f ? "feu_moyen" : "moteur_feu", c, {0, 1, 0}, u, flammes > 0.6f ? std::clamp(R * 0.45f, 0.3f, 1.2f) : std::clamp(R * 0.6f, 0.35f, 1.4f), std::min(1.f, 0.4f + flammes)); const float v = (0.75f + 0.25f * hasard()) * flammes; l_.push_back({c + Vec{0, 0.8f, 0}, 9, 0, 0.02f, {0.9f * v, 0.42f * v, 0.14f * v}, nullptr}); }
  else tenir(cle, fumee > 0.5f ? "moteur_noir" : "moteur_blanc", c, {0, 1, 0}, u, std::clamp(R * 0.8f, 0.4f, 1.2f), 0.3f + 0.7f * fumee);
}
void Effets::reflet(Vec q, float f) { const Recette* r = recette("reacteur"); if (!r) return; for (const Emetteur& e : r->e) if (e.face == AXE_Z) { Particule p{}; p.e = &e; p.p = q; p.vie = 0.034f; p.t = 0.017f; p.taille = 0.3f + 0.7f * f; p.opac = std::min(1.f, f); p.c[0] = 0.85f; p.c[1] = 0.95f; p.c[2] = 1; p.s = 1; p.enLAir = true; const Vec d = unitaire(oeil_ - q); p.X = unitaire(vect({0, 1, 0}, d)); p.Y = vect(d, p.X); p_.push_back(p); return; } }   // halo du jeu, tourné vers l'œil
void Effets::pas(float dt, const std::function<float(float, float)>& sol, RenduArmes& A, const float* oeil) {
  dt = std::min(dt, 0.05f); tremble_ = 1; oeil_ = {oeil[0], oeil[1], oeil[2]};
  for (Particule& p : p_) { const Emetteur& e = *p.e; p.t += dt; const float x = std::min(1.f, p.t / p.vie); p.v = p.v * std::exp(-std::max(0.f, e.c[PAIR].lire(x)) * dt) + Vec{0, e.c[PPOIDS].lire(x) * p.s * dt, 0}; p.p = p.p + p.v * dt; p.angle += p.rot * dt; if (e.drapeaux & CHOC && !p.enLAir && p.v.y < 0) if (const float y = sol(p.p.x, p.p.z) + 0.02f; p.p.y < y) { p.p.y = y; const float k = e.k[REBOND]; p.v = {p.v.x * (0.4f + 0.4f * k), -p.v.y * k, p.v.z * (0.4f + 0.4f * k)}; if (p.v.y < 0.4f) p.v = {}; p.rot *= 0.5f; } }
  std::erase_if(p_, [](const Particule& p) { return p.t >= p.vie; });
  std::erase_if(tenus_, [](const auto& t) { return !t.second.vu; }); for (auto& [cle, t] : tenus_) { t.vu = false; for (Actif& a : t.a) avancer(a, dt, sol); } for (size_t i = 0; i < actifs_.size();) if (avancer(actifs_[i], dt, sol)) ++i; else { actifs_[i] = actifs_.back(); actifs_.pop_back(); } if (actifs_.size() + neufs_.size() < 4000) actifs_.insert(actifs_.end(), neufs_.begin(), neufs_.end()); neufs_.clear();   // les naissances après le vieillissement : un feu de bouche de 0,05 s se voit au moins une image
  for (Lueur& l : l_) l.t += dt; std::erase_if(l_, [](const Lueur& l) { return l.t >= l.vie; }); std::fill(lueur_, lueur_ + 16, 0.f); float f0 = 0, f1 = 0;
  for (const Lueur& l : l_) { if (l.t < 0) continue; const float u = l.t / l.vie, x = u * 12, m = !l.courbe ? 2.2f * (1 - u) : 2.4f * std::max(0.f, l.courbe[int(x)] + (l.courbe[std::min(12, int(x) + 1)] - l.courbe[int(x)]) * (x - std::floor(x))), d = longueur(l.p - oeil_), f = m * l.portee / (4 + d); int s; if (f > f0) { std::copy(lueur_, lueur_ + 8, lueur_ + 8); f1 = f0; f0 = f; s = 0; } else if (f > f1) { f1 = f; s = 8; } else continue;
    const float v[8] = {l.p.x, l.p.y, l.p.z, l.portee, l.c[0] * m, l.c[1] * m, l.c[2] * m, 0}; std::copy(v, v + 8, lueur_ + s); }
  for (Douille& d : d_) { if (d.attente > 0) { d.attente -= dt; continue; } d.t += dt; d.chaleur = std::max(0.2f, d.chaleur - dt * 0.15f);
    if (!d.posee) { d.v.y -= 9.81f * dt; d.p = d.p + d.v * dt; const float w[4] = {d.w[0], d.w[1], d.w[2], 0}, *q = d.q, h = dt * 0.5f; float r[4] = {q[0] + h * (w[0] * q[3] + w[1] * q[2] - w[2] * q[1]), q[1] + h * (w[1] * q[3] + w[2] * q[0] - w[0] * q[2]), q[2] + h * (w[2] * q[3] + w[0] * q[1] - w[1] * q[0]), q[3] - h * (w[0] * q[0] + w[1] * q[1] + w[2] * q[2])}; const float l = 1 / std::sqrt(r[0] * r[0] + r[1] * r[1] + r[2] * r[2] + r[3] * r[3]); for (int k = 0; k < 4; ++k) d.q[k] = r[k] * l;
      const float y = sol(d.p.x, d.p.z) + (d.chargeur ? 0.014f : 0.006f); if (d.p.y < y && d.v.y < 0) { d.p.y = y; if (d.v.y > -0.7f) { d.posee = true; const float a = 6.2831853f * hasard(); const float k = d.chargeur && std::fabs(d.centre.x) < 0.02f ? 0.70710678f : 0.f, c = k > 0 ? k : 1.f, sa = std::sin(a * 0.5f), ca = std::cos(a * 0.5f); d.q[0] = sa * k; d.q[1] = sa * c; d.q[2] = ca * k; d.q[3] = ca * c; } else { d.v = {d.v.x * 0.5f, -d.v.y * 0.35f, d.v.z * 0.5f}; for (float& k : d.w) k = (hasard() - 0.5f) * (d.chargeur ? 8.f : 40.f); } } } }   // couchée au sol, puis immobile
  std::erase_if(d_, [](const Douille& d) { return d.t > (d.chargeur ? 30.f : 12.f); });
  for (const Douille& d : d_) if (d.attente <= 0) { const float x = d.q[0], y = d.q[1], z = d.q[2], w = d.q[3], M[12] = {1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w), d.p.x, 2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w), d.p.y, 2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y), d.p.z}; const float l = longueur(d.p - Vec{oeil[0], oeil[1], oeil[2]}); if (d.chargeur) { const Vec c = direction(M, d.centre); float N[12]; std::memcpy(N, M, sizeof N); N[3] -= c.x; N[7] -= c.y; N[11] -= c.z; if (l < 40) A.chargeur(d.modele, N, {1, 0.3f, 0.3f}, l, 0); } else if (l < 25) A.ajouter(d.modele, M, {1, d.chaleur, 0.1f}, l * 6); }
}

void Effets::dessiner(bgfx::ViewId vue, bgfx::ViewId vueOnde, const float* oeil, const float* V, const std::function<void()>& uniformes) {
  std::vector<std::pair<float, const Particule*>> L, O; const Vec o{oeil[0], oeil[1], oeil[2]}, D{V[0], V[4], V[8]}, H{V[1], V[5], V[9]}; for (const Particule& p : p_) (p.e->drapeaux & REFRACTION ? O : L).push_back({longueur(p.p - o), &p}); std::sort(L.begin(), L.end(), [](const auto& a, const auto& b) { return a.first > b.first; }); ondes = !O.empty(); if (!bgfx::isValid(atlas_)) return;
  const auto passe = [&](std::vector<std::pair<float, const Particule*>>& P, bgfx::ViewId v, bgfx::ProgramHandle prog, uint64_t etat) {
    if (P.empty()) return; const uint32_t n = std::min<uint32_t>(uint32_t(P.size()), bgfx::getAvailInstanceDataBuffer(uint32_t(P.size()), sizeof(Inst))); if (!n) return; bgfx::InstanceDataBuffer b; bgfx::allocInstanceDataBuffer(&b, n, sizeof(Inst)); Inst* I = reinterpret_cast<Inst*>(b.data);
    for (uint32_t i = 0; i < n; ++i) { const auto& [dist, pp] = P[P.size() - n + i]; const Particule& p = *pp; const Emetteur& e = *p.e; const float u = std::min(1.f, p.t / p.vie); const auto c = [&](int q) { return e.c[q].lire(u); }; const float vit = longueur(p.v), taille = std::max(0.f, p.taille * c(PTAILLE)) * 0.5f, hx = taille * c(SX), hy = taille * c(SY) * (1 + std::fabs(c(ETIRE)) * vit); const Vec q = unitaire(o - p.p); Vec X = D, Y = H;
      if (e.face >= AXE_X) { X = p.X; Y = p.Y; } else if (e.face != CAMERA || e.drapeaux & VERS_VITESSE) { const Vec t = e.drapeaux & VERS_VITESSE || vit < 0.05f ? p.dir : unitaire(p.v); if (e.face == VITESSE_MONDE) { const Vec w = vect(t, q); if (longueur(w) > 0.02f) { Y = t; X = unitaire(w); } } else { const float a = scal(t, D), h = scal(t, H), l = std::hypot(a, h); if (l > 0.03f) { Y = D * (a / l) + H * (h / l); X = D * (h / l) - H * (a / l); } } }   // vitesse dans le monde : le carré contient la trajectoire ; vue ou écran : il fait face et pointe vers elle
      if (p.angle != 0) { const float k = std::cos(p.angle), s = std::sin(p.angle); const Vec X0 = X; X = X * k + Y * s; Y = Y * k - X0 * s; } const Vec m = p.p + X * (2 * hx * c(OX)) + Y * (2 * hy * c(OY)); X = X * hx; Y = Y * hy; float net = 1;
      if (pose > 0 && taille < 0.35f && !(e.drapeaux & REFRACTION) && std::fabs(c(ETIRE)) * vit < 0.5f) { const Vec t = p.v - q * scal(p.v, q); const float l = longueur(t) * pose * 0.5f, r = std::max(1e-4f, std::max(hx, hy)); if (l > r * 0.35f) { const Vec dir = unitaire(t); Y = dir * (r + l); X = unitaire(vect(dir, q)) * std::min(hx, hy); net = std::sqrt(r / (r + l)); } }   // éclat ou motte lancé : sa pose s'étale sur son trajet, plus pâle d'autant
      const float f = std::clamp((dist - e.k[PRES]) * e.k[PRESF], 0.f, 1.f) * std::clamp(1 - (dist - e.k[LOIN]) * e.k[LOINF], 0.f, 1.f), ci = std::max(0.f, c(PI_)), al = std::clamp(p.opac * c(POPAC), 0.f, 1.f) * f * net;
      const Image& g = images_[size_t(e.image)]; const float dx = std::floor(g.w / float(g.cols)), dy = std::floor(g.h / float(g.rangs)); const int cases = g.cols * g.rangs; const float vues = float(std::max(0, e.fin - int(p.i0))); float y = 0;   // cadence : intégrée sur la vie de la particule
      if (vues > 0) { if (e.drapeaux & IPS_VIE) y = u * vues * std::max(1.f, c(IPS)); else { float s = 0; for (int k = 0; k < 4; ++k) s += e.c[IPS].lire(u * (float(k) + 0.5f) / 4); y = s * 0.25f * p.t; } } float i0 = p.i0 + std::floor(y); const float fondu = y - std::floor(y);
      const auto borne = [&](float k) { if (k > float(e.fin)) { if (e.reprise >= e.fin) return float(e.fin); const float t = float(e.fin - e.reprise + 1); k = float(e.reprise) + std::fmod(k - float(e.fin) - 1, t); } return k; }; const float i1 = borne(i0 + 1); i0 = borne(i0); const auto coin = [&](float k, float* r) { const int j = int(k) % cases; r[0] = g.x + float(j % g.cols) * dx; r[1] = g.y + float(j / g.cols) * dy; };
      const bool onde = e.drapeaux & REFRACTION, rampe = e.drapeaux & EMISSIF && e.rampe >= 0, emi = rampe || e.drapeaux & DEA;   // sans rampe propre : la chaleur suit la part additive (DÉDUIT)
      Inst& s = I[i]; const float r = std::max(0.f, ci); s.a[0] = m.x; s.a[1] = m.y; s.a[2] = m.z; s.a[3] = onde ? c(REFR) : rampe ? c(EMIS) : emi ? c(AJOUT) : e.k[HDR];
      for (int k = 0; k < 3; ++k) s.b[k] = p.c[k] * std::max(0.f, c(PR + k)) * r; s.b[3] = al; s.c[0] = X.x; s.c[1] = X.y; s.c[2] = X.z; s.c[3] = std::floor((e.drapeaux & FONDU ? fondu : 0.f) * 255) + 256 * std::floor(std::clamp(e.melange & 1 ? std::max(0.f, c(AJOUT)) : c(AJOUT), 0.f, 1.f) * 255) + 65536 * float(emi ? 1 : 0); s.d[0] = Y.x; s.d[1] = Y.y; s.d[2] = Y.z; s.d[3] = dx * 4096 + dy; coin(i0, s.e); coin(i1, s.e + 2); }
    uniformes(); bgfx::setUniform(uRampe_, rampe_, 32); const float t[4] = {1 / cote_[0], 1 / cote_[1], 0, 0}; bgfx::setUniform(uAtlas_, t); bgfx::setTexture(1, sAtlas_, atlas_); bgfx::setVertexBuffer(0, vb_); bgfx::setInstanceDataBuffer(&b); bgfx::setState(etat); bgfx::submit(v, prog); };
  passe(L, vue, prog_, BGFX_STATE_WRITE_RGB | BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_INV_SRC_ALPHA)); passe(O, vueOnde, progOnde_, BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_BLEND_ADD);
}

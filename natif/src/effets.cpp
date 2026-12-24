#include "effets.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <fstream>
#include <initializer_list>
#include "shaders_g1.hpp"

float Effets::hasard() { g_ ^= g_ << 13; g_ ^= g_ >> 17; g_ ^= g_ << 5; return float(g_ >> 8) / 16777216.f; }
Vec Effets::cone(Vec d, float degres) { d = unitaire(d); const Vec a = unitaire(vect(d, std::fabs(d.y) < 0.9f ? Vec{0, 1, 0} : Vec{1, 0, 0})), b = vect(a, d); const float o = 6.2831853f * hasard(), k = std::sqrt(hasard()) * degres * 0.0174533f; return d * std::cos(k) + (a * std::cos(o) + b * std::sin(o)) * std::sin(k); }
Effets::Particule& Effets::naitre(Sorte s, Vec p, Vec v, float taille, float vie, float attente) {
  if (p_.size() >= 6000) p_.erase(p_.begin(), p_.begin() + 600); Particule x{}; x.p = p; x.v = v; x.taille = taille; x.vie = vie; x.t = -attente; x.c[0] = x.c[1] = x.c[2] = x.c[3] = 1; x.angle = 6.2831853f * hasard(); x.sorte = s; x.graine = hasard(); p_.push_back(x); return p_.back();
}
template <int N> void Effets::Courbe<N>::lire(float x, float* o) const {   // sans clef : 1 ; entre deux clefs, raccord adouci comme les splines de CryEngine
  if (!n) { for (int k = 0; k < N; ++k) o[k] = 1; return; } int i = 0; while (i < n && t[i] <= x) ++i; if (i == 0 || i == n) { const float* q = v[i ? n - 1 : 0]; for (int k = 0; k < N; ++k) o[k] = q[k]; return; }
  float f = (x - t[i - 1]) / std::max(1e-5f, t[i] - t[i - 1]); f = f * f * (3 - 2 * f); for (int k = 0; k < N; ++k) o[k] = v[i - 1][k] + (v[i][k] - v[i - 1][k]) * f;
}
void Effets::init(const std::string& assets) {
  static const float Q[18] = {-1, -1, 0, 1, -1, 0, 1, 1, 0, -1, -1, 0, 1, 1, 0, -1, 1, 0}; bgfx::VertexLayout l; l.begin().add(bgfx::Attrib::Position, 3, bgfx::AttribType::Float).end(); vb_ = bgfx::createVertexBuffer(bgfx::makeRef(Q, sizeof Q), l); prog_ = g1shaders::programme("vs_particule", "fs_particule"); progOnde_ = g1shaders::programme("vs_particule", "fs_onde"); sAtlas_ = bgfx::createUniform("s_atlas", bgfx::UniformType::Sampler);
  std::ifstream f(assets + "/effets/effets.wref"); std::string m; int version = 0; if (!(f >> m >> version) || m != "WREF" || version != 2) { std::printf("effets : assets/effets/effets.wref absent (outils/effets_crysis.py) — ni explosions ni flammes\n"); return; }
  const auto courbe = [&](auto& c, int N) { f >> c.n; if (c.n < 0 || c.n > 8) { f.setstate(std::ios::failbit); c.n = 0; } for (int i = 0; i < c.n; ++i) { f >> c.t[i]; for (int k = 0; k < N; ++k) f >> c.v[i][k]; } };
  { int ni = 0; f >> m >> ni >> cote_; if (m != "I" || ni < 0 || ni > 4096) return; images_.resize(size_t(ni)); for (Image& i : images_) f >> i.x >> i.y >> i.w >> i.h; }
  { std::ifstream g(assets + "/effets/effets.dds", std::ios::binary); const std::vector<char> b((std::istreambuf_iterator<char>(g)), {}); if (b.size() > 128) atlas_ = bgfx::createTexture(bgfx::copy(b.data(), uint32_t(b.size())), BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP, 0); if (!bgfx::isValid(atlas_)) { images_.clear(); const uint32_t vide = 0; atlas_ = bgfx::createTexture2D(1, 1, false, 1, bgfx::TextureFormat::RGBA8, 0, bgfx::copy(&vide, 4)); } }
  std::string nom; int n = 0, total = 0; while (f >> m >> nom) { Recette r; if (m != "E" || !(f >> r.tnt >> n) || n < 0 || n > 200) break;
    for (int i = 0; i < n && f; ++i) { Emetteur e{}; f >> e.parent >> e.drapeaux >> e.sorte >> e.flou; for (Valeur& v : e.q) { f >> v.base >> v.hasard; courbe(v.emetteur, 1); courbe(v.age, 1); } f >> e.c[0] >> e.c[1] >> e.c[2] >> e.cHasard; courbe(e.cEmetteur, 3); courbe(e.cAge, 3); f >> e.azimut; for (float& x : e.pos) f >> x; for (float& x : e.alea) f >> x; f >> e.posAlea >> e.herite >> e.emission >> e.hdr >> e.lumiere >> e.portee >> e.queue >> e.tourne >> e.image >> e.cols >> e.rangs >> e.premiere >> e.variantes >> e.vues >> e.cadence >> e.boucle >> e.diffus >> e.melange; if (e.image >= int(images_.size()) || (e.image >= 0 && images_[size_t(e.image)].w < 1)) e.image = -1; e.cols = std::max(1.f, e.cols); e.rangs = std::max(1.f, e.rangs);
      if (e.flou > 0) e.sorte = REFRACTION; if (e.parent >= i || e.parent < -1) e.parent = -1; r.e.push_back(e); if (e.parent >= 0) r.e[size_t(e.parent)].enfants.push_back(i); ++total; }
    if (!f) break; recettes_[nom] = std::move(r); }
  const auto prendre = [&](int k, const char* r, int sorte) { aMain_[k] = {}; aMain_[k].image = -1; if (const Recette* q = recette(r)) for (const Emetteur& e : q->e) if (e.sorte == sorte && e.image >= 0) { aMain_[k] = e; break; } }; prendre(0, "feu_sol", FLAMME); prendre(1, "fumigene", FUMEE); prendre(2, "feu_sol", ETINCELLE);   // flaque de Molotov et fumigène : leurs images
  std::printf("effets : %d recettes, %d émetteurs, %d images\n", int(recettes_.size()), total, int(images_.size()));
}
void Effets::shutdown() { if (bgfx::isValid(vb_)) bgfx::destroy(vb_); if (bgfx::isValid(prog_)) bgfx::destroy(prog_); if (bgfx::isValid(progOnde_)) bgfx::destroy(progOnde_); if (bgfx::isValid(atlas_)) bgfx::destroy(atlas_); if (bgfx::isValid(sAtlas_)) bgfx::destroy(sAtlas_); }
const Effets::Recette* Effets::recette(const std::string& nom) const { const auto i = recettes_.find(nom); return i == recettes_.end() ? nullptr : &i->second; }
float Effets::tirage(const Valeur& v, float x) { float k; v.emetteur.lire(x, &k); return v.base * (1 - v.hasard * hasard()) * k; }

// ---- règles d'émission : un émetteur « seconde génération » naît sur chaque particule de son parent et la suit ; les autres partent du même point que lui
void Effets::amorcer(std::vector<Actif>& L, const Recette& r, int i, Vec p, Vec v, Vec u, Vec d, float air, float g, float vie, float s, float force, bool enLAir) {
  const Emetteur& e = r.e[size_t(i)]; if (enLAir && (e.drapeaux & TERRE) && (e.drapeaux & (VERTICAL | HEURTE) || e.sorte == GERBE || e.sorte == MOTTE)) return;
  Actif a{&r, i, p, v, u, d, air, g, 0, 0, 0, s, force, enLAir}; a.t = -std::max(0.f, tirage(e.q[DELAI], 0)); const float em = tirage(e.q[EMISSION], 0); a.duree = !(e.drapeaux & CONTINU) ? 0 : em > 0 ? std::min(em, vie) : vie; L.push_back(a);
  const bool vide = e.drapeaux & MUET && e.q[NOMBRE].base <= 0;   // racine sans particule (tous les départs de coup) : ses enfants partent d'elle-même
  for (int k : e.enfants) if (!(r.e[size_t(k)].drapeaux & AU_CHOC) && (vide || !(r.e[size_t(k)].drapeaux & SECONDE))) amorcer(L, r, k, p, v, u, d, air, g, vide && vie < 1e6f ? 0.12f : vie, s, force, enLAir);
}
void Effets::lancer(const std::string& nom, Vec p, Vec d, Vec u, float s, bool enLAir) { if (const Recette* r = recette(nom)) for (size_t i = 0; i < r->e.size(); ++i) if (r->e[i].parent < 0) amorcer(actifs_, *r, int(i), p, u, u, unitaire(d), 0, 0, std::max(r->e[i].q[VIE].base, 0.05f), s, 1, enLAir); }
void Effets::origine(float x, float z) {
  const Vec d{origine_[0] - x, 0, origine_[1] - z}; origine_[0] = x; origine_[1] = z; if (!originePosee_) { originePosee_ = true; return; } if (d.x == 0 && d.z == 0) return;
  for (Particule& p : p_) p.p = p.p + d; for (Actif& a : actifs_) a.p = a.p + d; for (Lueur& l : l_) l.p = l.p + d; for (auto& [c, t] : tenus_) { t.p = t.p + d; for (Actif& a : t.a) a.p = a.p + d; }
}
void Effets::tenir(uint64_t cle, const std::string& nom, Vec p, Vec d, Vec u, float s, float force) {
  Tenu& t = tenus_[cle]; if (t.nom != nom) { t.a.clear(); t.nom = nom; if (const Recette* r = recette(nom)) for (size_t i = 0; i < r->e.size(); ++i) if (r->e[i].parent < 0) amorcer(t.a, *r, int(i), p, u, u, unitaire(d), 0, 0, 1e9f, s, force, false); }
  if (t.a.empty()) return; if (!t.vu && t.a[0].cle != cle) { t.suit = false; for (Actif& a : t.a) { a.cle = cle; t.suit |= (a.r->e[size_t(a.e)].drapeaux & SUIT) != 0; } } else if (t.suit) { const Vec q = p - t.p; for (Particule& k : p_) if (k.cle == cle) k.p = k.p + q; }   // flamme accrochée : elle suit la tuyère dessinée, à l'image près
  t.p = p; t.vu = true; d = unitaire(d); for (Actif& a : t.a) { a.p = p; a.u = a.v = u; a.d = d; a.s = s; a.force = force; }
}
void Effets::emettre(const Actif& a, const std::function<float(float, float)>& sol, float recul) {
  const Emetteur& e = a.r->e[size_t(a.e)]; if (p_.size() >= 9000) return; const float x = a.duree > 0 && a.duree < 1e6f ? std::min(1.f, a.t / a.duree) : 0, pi = 0.0174533f; const Vec haut{0, 1, 0}, y = e.drapeaux & VERTICAL ? haut : a.d, xx = unitaire(vect(std::fabs(y.y) < 0.98f ? haut : Vec{0, 0, 1}, y)) * -1, z = vect(xx, y);
  const auto s1 = [&] { return hasard() * 2 - 1; }; const float f = tirage(e.q[FOYER], x) * pi, az = (e.azimut + (e.q[FOYER].hasard > 0 ? 360 * hasard() : 0)) * pi; const Vec axe = unitaire(y * std::cos(f) + (xx * std::sin(az) + z * std::cos(az)) * std::sin(f)); const float o = 6.2831853f * hasard(), c = tirage(e.q[CONE], x) * pi; const Vec b1 = unitaire(vect(axe, std::fabs(axe.y) < 0.9f ? haut : Vec{1, 0, 0})), b2 = vect(b1, axe), dir = axe * std::cos(c) + (b1 * std::cos(o) + b2 * std::sin(o)) * std::sin(c);
  Particule p{}; p.e = &e; p.sorte = e.sorte; p.p = a.p - a.v * recul + (xx * (e.pos[0] + e.alea[0] * s1()) + y * (e.pos[1] + e.alea[1] * s1()) + z * (e.pos[2] + e.alea[2] * s1())) * a.s; if (e.posAlea > 0) p.p = p.p + Vec{s1(), s1(), s1()} * (e.posAlea * a.s * 0.6f);
  p.v = dir * (tirage(e.q[VITESSE], x) * a.s) + (e.drapeaux & SUIT ? Vec{} : a.u * e.herite); p.u = e.drapeaux & SUIT ? a.u : Vec{}; p.vie = std::max(0.02f, tirage(e.q[VIE], x)); p.t = recul; p.air = tirage(e.q[AIR_], x); p.poids = tirage(e.q[PESANTEUR], x); p.taille = tirage(e.q[TAILLE], x) * a.s; p.etire = e.queue > 0 ? e.queue : std::max(0.f, tirage(e.q[ETIRE], x)); float col[3]; e.cEmetteur.lire(x, col); const float kc = 1 - e.cHasard * hasard(); for (int k = 0; k < 3; ++k) p.c[k] = e.c[k] * col[k] * kc; p.c[3] = std::clamp(tirage(e.q[ALPHA], x), 0.f, 1.f) * a.force; p.angle = 6.2831853f * hasard(); p.tourne = e.tourne * pi * s1(); p.graine = hasard();
  if (!a.enLAir && e.sorte != REFRACTION && p.p.y < a.p.y + 30) p.p.y = std::max(p.p.y, sol(p.p.x, p.p.z) + (e.sorte == FUMEE || e.sorte == FLAMME ? std::min(0.25f * p.taille, 0.6f) : 0.02f)); if (e.drapeaux & FACE_VITESSE) p.angle = -1;   // à plat sur le sol
  if (e.lumiere > 0) l_.push_back({p.p + haut * (0.8f * a.s), std::min(90.f, std::max(2.f, e.portee) * a.s), 0, p.vie, {std::min(1.f, 0.25f * e.lumiere) * 0.95f, std::min(1.f, 0.25f * e.lumiere) * 0.62f, std::min(1.f, 0.25f * e.lumiere) * 0.33f}, false});
  for (int k : e.enfants) if (const Emetteur& n = a.r->e[size_t(k)]; (n.drapeaux & (SECONDE | AU_CHOC)) == SECONDE) amorcer(neufs_, *a.r, k, p.p, p.v + p.u, p.v + p.u, longueur(p.v) > 0.05f ? unitaire(p.v) : a.d, p.air, p.poids, p.vie, a.s, a.force, a.enLAir);
  if (e.drapeaux & SUIT && a.cle) { p.cle = a.cle; p.p = p.p + a.v * recul; p.u = {}; }
  p.p = p.p + (p.v + p.u) * recul;   // née entre deux images : elle a déjà fait ce bout de chemin
  if (e.sorte == TUYERE) p.v = dir * std::max(0.05f, longueur(p.v));   // garde au moins sa direction
  if (!(e.drapeaux & MUET)) p_.push_back(p);
}
bool Effets::avancer(Actif& a, float dt, bool sansFin, const std::function<float(float, float)>& sol) {   // faux : il a fini
  const Emetteur& e = a.r->e[size_t(a.e)]; const float loin = longueur(a.p - oeil_), detail = loin < 120 ? 1.f : loin < 350 ? 0.65f : 0.35f; a.t += dt; if (e.drapeaux & SECONDE || !sansFin) { a.v = a.v * std::exp(-a.air * dt) + Vec{0, -9.81f * a.g * dt, 0}; if (!sansFin) a.p = a.p + a.v * dt; } if (a.t < 0) return true;
  if (!(e.drapeaux & CONTINU)) { if (sansFin && a.reste > 0) return true; float n = tirage(e.q[NOMBRE], 0); n = n < 3 ? n : std::max(3.f, n * detail); const int k = int(n) + (hasard() < n - std::floor(n)); for (int i = 0; i < k; ++i) emettre(a, sol, 0); a.reste = 1; return sansFin; }
  if (a.t - dt > a.duree) return false; const float x = a.duree > 0 && a.duree < 1e6f ? std::min(1.f, a.t / a.duree) : 0; a.reste += tirage(e.q[NOMBRE], x) * detail / std::max(0.03f, e.q[VIE].base) * dt * a.force; const int n = std::min(60, int(a.reste)); a.reste -= float(int(a.reste)); for (int i = 0; i < n; ++i) emettre(a, sol, dt * (float(i) + hasard()) / float(n)); return true;
}

// ---- quelle recette pour quelle munition
void Effets::explosion(Vec o, float tnt, float rayon, int effet, int surface, const std::string& arme) {
  static const char* S[] = {"_sol", "_beton", "_metal", "_eau", "_sol"}; const Vec haut{0, 1, 0}; const auto contient = [&](const char* q) { return arme.find(q) != std::string::npos; };
  if (effet == 12) { lancer("fumigene", o, haut, {}, 1); return; } if (tnt <= 0) tnt = 0.1f * std::pow(std::max(rayon, 1.f) / 7, 3.f);   // arme à main sans masse connue : son rayon la donne (7 m pour 0,1 kg, Hopkinson-Cranz)
  std::string n; const bool air = surface == AIR, creuse = effet == 6 || effet == 11 || contient("rpg") || contient("law") || contient("panzer") || contient("bazooka") || contient("roquette") || contient("s5") || contient("s8") || contient("sneb");
  if (contient("claymore") || contient("mon50") || contient("mon_50")) n = "claymore"; else if (contient("c4") || contient("semtex") || contient("charge")) n = "c4"; else if (contient("mine") && !air) n = "mine_sol";
  else if (air) n = tnt < 0.05f ? "grenade_air" : "flak_air"; else if (effet == 10 || (effet != 0 && tnt < 0.09f)) n = surface == EAU ? "grenade_eau" : std::string("obus30") + S[surface]; else if (creuse) n = std::string("roquette") + S[surface];
  else if (tnt >= 150) n = "bombe_lourde"; else if (tnt >= 20) n = "bombe_moyenne"; else if (tnt >= 0.6f) n = surface == EAU ? "roquette_eau" : surface == METAL ? "roquette_metal" : surface == BETON ? "roquette_beton" : tnt >= 3.5f ? "obus_sol" : "mortier_sol"; else n = std::string("grenade") + S[surface];
  const Recette* r = recette(n); const float s = std::clamp(std::cbrt(tnt / std::max(0.01f, r ? r->tnt : 1.f)), 0.4f, 2.5f); lancer(n, o, haut, {}, s, air); if (n == "obus_sol") lancer("mine_sol", o, haut, {}, std::clamp(std::cbrt(tnt / 5), 0.6f, 2.f));   // l'obus de port de Crysis n'a que l'éclair et la fumée : la terre soulevée vient de sa mine enterrée
  if (tnt >= 0.6f && r) {   // onde de choc vue par réfraction : celle de rocket.soil, posée sur les recettes qui n'en ont pas
    bool onde = false; for (const Emetteur& e : r->e) onde |= e.sorte == REFRACTION; if (const Recette* q = recette("roquette_sol"); q && !onde) for (size_t i = 0; i < q->e.size(); ++i) if (q->e[i].sorte == REFRACTION && !(q->e[i].drapeaux & SECONDE)) actifs_.push_back({q, int(i), o + haut, {}, {}, haut, 0, 0, 0, 0, 0, std::cbrt(tnt / 2.5f), 1, air}); }
}
void Effets::epave(Vec o, const std::string& nom, int genre, float masse) {
  const char* n = genre == 5 ? "helicoptere" : genre == 4 ? "avion" : genre == 3 ? "bateau" : nom == "char" ? "char" : masse > 6000 ? "camion" : masse > 1700 ? "jeep" : "voiture"; lancer(n, o, {0, 1, 0}, {}, std::clamp(std::cbrt(masse / (genre == 4 || genre == 5 ? 9000.f : genre == 3 ? 20000.f : nom == "char" ? 40000.f : masse > 6000 ? 9000.f : masse > 1700 ? 2300.f : 1200.f)), 0.6f, 1.6f));
}
void Effets::rate(Vec p, float cal) { lancer("impact_sec", p, {0, 1, 0}, {}, std::clamp(cal / 1000, 0.08f, 0.35f)); }
void Effets::canon(Vec b, Vec z, Vec u, float cal, float sol, bool aeronef) {
  const bool haut = sol > 4; if (cal >= 57) lancer("canon", b, z, u, std::clamp(cal / 120, 0.5f, 1.25f), haut); else if (cal > 25) lancer("canon_30", b, z, u, cal / 30, haut); else if (cal >= 20) lancer("canon_auto", b, z, u, cal / 25, haut); else lancer(aeronef ? "mitrailleuse_heli" : cal > 10 ? "mitrailleuse_lourde" : "coaxiale", b, z, u, 1, haut);
}
void Effets::depart(Vec b, Vec z, Vec u, float cal, bool filoguide) { lancer(filoguide ? "depart_filoguide" : cal > 100 ? "depart_missile" : "depart_roquette", b, z, u, std::clamp(cal / 130, 0.5f, 1.3f)); }
void Effets::moteur(uint64_t cle, Vec p, Vec v, float cal, bool guide) { const Vec z = unitaire(v); tenir(cle, guide ? "sillage_missile" : cal > 0.1f ? "sillage_epaule" : "sillage_roquette", p - z * (cal * 9), z, v, std::clamp(cal / 0.10f, 0.5f, 1.4f)); }

void Effets::tir(const RenduArmes& A, int arme, const float* m, bool lanceur, bool poing) {
  const RenduArmes::Modele& M = A.modele(arme); const Vec z = unitaire(direction(m, {0, 0, 1})), b = point(m, M.p[RenduArmes::BOUCHE]); const auto un = [&](std::initializer_list<const char*> L) { for (const char* q : L) if (M.id.find(q) != std::string::npos) return true; return false; };
  lancer(lanceur ? "depart_epaule" : poing ? "pistolet" : un({"m79", "gp25", "m203"}) ? "lance_grenade" : un({"spas", "remington", "ithaca", "mossberg", "pompe", "browning_auto"}) ? "pompe" : un({"mosin", "svd", "kar98", "l42", "dragunov", "enfield"}) ? "precision" : un({"pkm", "m60", "mg", "dp28", "rpk", "rpd", "fn_mag", "minimi", "bar_"}) ? "mitrailleuse" : un({"ppsh", "mp40", "mp5", "thompson", "uzi", "sterling", "sa_25", "skorpion"}) ? "mitraillette" : "fusil", b, z, {}, 1);
  l_.push_back({b, lanceur ? 12.f : poing ? 5.f : 8.f, 0, lanceur ? 0.12f : 0.05f, {1, 0.80f, 0.55f}, false}); if (lanceur) { const Vec q = longueur(M.p[RenduArmes::TUYERE]) > 1e-4f ? point(m, M.p[RenduArmes::TUYERE]) : b; lancer("depart_filoguide", q, z, {}, 0.6f); }   // souffle à la tuyère
  if (M.douille >= 0) { if (d_.size() >= 200) d_.erase(d_.begin()); Douille d{}; d.modele = M.douille; d.attente = M.verrou == 1 ? 0.55f : M.verrou == 2 ? 0.28f : 0.02f; d.p = point(m, M.p[RenduArmes::EJECTION]); const float cote = M.p[RenduArmes::EJECTION].x > 0.004f ? 1.f : -1.f;   // la droite de l'arme est −x
    d.v = direction(m, {cote * (1.6f + 1.2f * hasard()), 1.3f + 0.9f * hasard(), -0.7f + 0.9f * hasard()}); const float a = std::atan2(z.x, z.z) * 0.5f; d.q[1] = std::sin(a); d.q[3] = std::cos(a); for (float& w : d.w) w = (hasard() - 0.5f) * 50; d.chaleur = 1; d_.push_back(d); }
}

void Effets::chargeur(const RenduArmes& A, int arme, const float* m) {
  if (d_.size() >= 200) d_.erase(d_.begin()); Douille d{}; d.modele = arme; d.chargeur = true; d.centre = A.modele(arme).p[RenduArmes::CHARGEUR]; d.p = point(m, d.centre); d.v = {(hasard() - 0.5f) * 0.6f, -0.3f, (hasard() - 0.5f) * 0.6f}; d.chaleur = 0.3f; const Vec z = direction(m, {0, 0, 1}); const float a = std::atan2(z.x, z.z) * 0.5f; d.q[1] = std::sin(a); d.q[3] = std::cos(a); for (float& w : d.w) w = (hasard() - 0.5f) * 7; d_.push_back(d);
}

void Effets::nappe(Vec c, float R, bool feu, float age, float reste, float dt, const std::function<float(float, float)>& sol) {   // feu : particules EXTRAITES de Crysis (vehicle_fx, fire : durée 1,2 s, taille 1,5 m ; fumée noire : 3 s, 5 m), réduites à une flaque
  const auto n = [&](float parSeconde) { const float v = parSeconde * std::min(dt, 0.05f); return int(v) + (hasard() < v - std::floor(v)); }; const auto teinte = [](Particule& p, float r, float g, float b, float a) { p.c[0] = r; p.c[1] = g; p.c[2] = b; p.c[3] = a; };
  const auto lieu = [&](float r) { const float a = 6.2831853f * hasard(), d = r * std::sqrt(hasard()); Vec p{c.x + d * std::cos(a), 0, c.z + d * std::sin(a)}; p.y = sol(p.x, p.z); if (std::fabs(p.y - c.y) > 1.2f) p.y = c.y; return p; };
  if (feu) { const float f = std::min(1.f, std::min(age * 4 + 0.3f, reste / 4)); if (f <= 0) return; const float aire = R * R;
    for (int i = n(14 * aire * f); i > 0; --i) { Particule& p = naitre(FLAMME, lieu(R * 0.95f) + Vec{0, 0.10f, 0}, {(hasard() - 0.5f) * 0.3f, 1.2f + 1.3f * hasard(), (hasard() - 0.5f) * 0.3f}, (0.26f + 0.30f * hasard()) * (0.5f + 0.5f * f), 0.35f + 0.45f * hasard()); p.croit = -0.30f; p.etire = 0.16f; p.tourne = hasard() * 2 - 1; }
    for (int i = n(2.2f * R * f); i > 0; --i) { Particule& p = naitre(FUMEE, lieu(R * 0.6f) + Vec{0, 0.7f, 0}, {0.3f * hasard(), 1.6f + hasard(), 0.2f * hasard()}, 0.5f, 3 + hasard()); p.croit = 0.55f; p.tourne = hasard() - 0.5f; teinte(p, 0.08f, 0.075f, 0.07f, 0.45f); }
    for (int i = n(5 * f); i > 0; --i) { Particule& p = naitre(ETINCELLE, lieu(R) + Vec{0, 0.3f, 0}, {hasard() - 0.5f, 2 + 2 * hasard(), hasard() - 0.5f}, 0.012f, 1); p.etire = 0.02f; p.air = 0.8f; teinte(p, 1, 0.6f, 0.25f, 0.9f); }
    const float v = 0.75f + 0.25f * hasard(); l_.push_back({c + Vec{0, 0.8f, 0}, 5 + 3 * R, 0, 0.02f, {0.9f * f * v, 0.42f * f * v, 0.14f * f * v}, false}); return; }
  if (reste < 5) return;   // le fumigène est vide : ce qui est dans l'air se dissipe
  for (int i = n(age < 4 ? 40.f : 22.f); i > 0; --i) { const float g = std::min(1.f, 0.25f + age / 4), k = 0.72f + 0.12f * hasard(); Particule& p = naitre(FUMEE, lieu(R * 0.65f * g) + Vec{0, 0.4f + hasard() * R * 0.35f * g, 0}, {(hasard() - 0.5f) * 0.7f, 0.25f * hasard(), (hasard() - 0.5f) * 0.7f}, 1.2f + 0.9f * hasard(), 6 + 2 * hasard()); p.croit = 0.28f; p.air = 0.5f; p.tourne = (hasard() - 0.5f) * 0.4f; teinte(p, k, k, k * 0.98f, 0.95f); }
  for (int i = n(age < 12 ? 20.f : 0.f); i > 0; --i) { Particule& p = naitre(FUMEE, c + Vec{0, 0.08f, 0}, cone({0, 1, 0}, 35) * (2.5f + 2 * hasard()), 0.12f, 1.4f); p.croit = 1.1f; p.air = 1.5f; teinte(p, 0.82f, 0.82f, 0.8f, 0.8f); }
}
void Effets::vehicule(uint64_t cle, Vec c, Vec u, float fumee, float flammes, float R, float dt) {
  if (flammes > 0) { tenir(cle, flammes > 0.6f ? "feu_grand" : flammes > 0.35f ? "feu_moyen" : "moteur_feu", c, {0, 1, 0}, u, std::clamp(R * 0.7f, 0.35f, 1.5f), std::min(1.f, 0.4f + flammes)); const float v = (0.75f + 0.25f * hasard()) * flammes; l_.push_back({c + Vec{0, 0.8f, 0}, 9, 0, 0.02f, {0.9f * v, 0.42f * v, 0.14f * v}, false}); }
  else tenir(cle, fumee > 0.5f ? "moteur_noir" : "moteur_blanc", c, {0, 1, 0}, u, std::clamp(R * 0.8f, 0.4f, 1.2f), 0.3f + 0.7f * fumee); (void)dt;
}
void Effets::reflet(Vec q, float f) { Particule& p = naitre(BOUCHE, q, {}, 0.10f + 0.22f * f, 0.034f); p.angle = 0.4f; p.graine = 0.3f; p.c[0] = 0.85f; p.c[1] = 0.95f; p.c[2] = 1; p.c[3] = std::min(1.f, f); }
void Effets::pas(float dt, const std::function<float(float, float)>& sol, RenduArmes& A, const float* oeil) {
  dt = std::min(dt, 0.05f); oeil_ = {oeil[0], oeil[1], oeil[2]}; std::erase_if(tenus_, [](const auto& t) { return !t.second.vu; }); for (auto& [cle, t] : tenus_) { t.vu = false; for (Actif& a : t.a) avancer(a, dt, true, sol); } for (size_t i = 0; i < actifs_.size();) if (avancer(actifs_[i], dt, false, sol)) ++i; else { actifs_[i] = actifs_.back(); actifs_.pop_back(); } if (actifs_.size() + neufs_.size() < 4000) actifs_.insert(actifs_.end(), neufs_.begin(), neufs_.end()); neufs_.clear();
  for (Lueur& l : l_) l.t += dt; std::erase_if(l_, [](const Lueur& l) { return l.t >= l.vie; }); std::fill(lueur_, lueur_ + 16, 0.f); float f0 = 0, f1 = 0;
  for (const Lueur& l : l_) { const float u = l.t / l.vie, m = !l.explosion ? 2.2f * (1 - u) : u < 0.0555556f ? 3 * u / 0.0555556f : u < 0.69161f ? 3 - (u - 0.0555556f) / 0.6360544f : 2 * (0.993197f - u) / 0.301587f, d = longueur(l.p - Vec{oeil[0], oeil[1], oeil[2]}), f = std::max(0.f, m) * l.portee / (4 + d); int s; if (f > f0) { std::copy(lueur_, lueur_ + 8, lueur_ + 8); f1 = f0; f0 = f; s = 0; } else if (f > f1) { f1 = f; s = 8; } else continue;
    const float v[8] = {l.p.x, l.p.y, l.p.z, l.portee, l.c[0] * m, l.c[1] * m, l.c[2] * m, 0}; std::copy(v, v + 8, lueur_ + s); }
  for (Particule& p : p_) { p.t += dt; if (p.t < 0) continue; p.v = p.v * std::exp(-p.air * dt) + Vec{0, -9.81f * p.poids * dt, 0}; p.p = p.p + (p.v + p.u) * dt; p.taille += p.croit * dt; p.angle += p.tourne * dt; if (p.sorte == MOTTE || (p.sorte == ETINCELLE && p.poids > 0) || (p.e && (p.e->drapeaux & HEURTE))) if (const float y = sol(p.p.x, p.p.z); p.p.y < y) { p.p.y = y; p.v = {}; p.tourne = 0; if (p.sorte == ETINCELLE) p.t = p.vie; } }
  std::erase_if(p_, [](const Particule& p) { return p.t >= p.vie; });
  for (Douille& d : d_) { if (d.attente > 0) { d.attente -= dt; continue; } d.t += dt; d.chaleur = std::max(0.2f, d.chaleur - dt * 0.15f);
    if (!d.posee) { d.v.y -= 9.81f * dt; d.p = d.p + d.v * dt; const float w[4] = {d.w[0], d.w[1], d.w[2], 0}, *q = d.q, h = dt * 0.5f; float r[4] = {q[0] + h * (w[0] * q[3] + w[1] * q[2] - w[2] * q[1]), q[1] + h * (w[1] * q[3] + w[2] * q[0] - w[0] * q[2]), q[2] + h * (w[2] * q[3] + w[0] * q[1] - w[1] * q[0]), q[3] - h * (w[0] * q[0] + w[1] * q[1] + w[2] * q[2])}; const float l = 1 / std::sqrt(r[0] * r[0] + r[1] * r[1] + r[2] * r[2] + r[3] * r[3]); for (int k = 0; k < 4; ++k) d.q[k] = r[k] * l;
      const float y = sol(d.p.x, d.p.z) + (d.chargeur ? 0.014f : 0.006f); if (d.p.y < y && d.v.y < 0) { d.p.y = y; if (d.v.y > -0.7f) { d.posee = true; const float a = 6.2831853f * hasard(); const float k = d.chargeur && std::fabs(d.centre.x) < 0.02f ? 0.70710678f : 0.f, c = k > 0 ? k : 1.f, sa = std::sin(a * 0.5f), ca = std::cos(a * 0.5f); d.q[0] = sa * k; d.q[1] = sa * c; d.q[2] = ca * k; d.q[3] = ca * c; } else { d.v = {d.v.x * 0.5f, -d.v.y * 0.35f, d.v.z * 0.5f}; for (float& k : d.w) k = (hasard() - 0.5f) * (d.chargeur ? 8.f : 40.f); } } } }   // couchée au sol, puis immobile
  std::erase_if(d_, [](const Douille& d) { return d.t > (d.chargeur ? 30.f : 12.f); });
  for (const Douille& d : d_) if (d.attente <= 0) { const float x = d.q[0], y = d.q[1], z = d.q[2], w = d.q[3], M[12] = {1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w), d.p.x, 2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w), d.p.y, 2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y), d.p.z}; const float l = longueur(d.p - Vec{oeil[0], oeil[1], oeil[2]}); if (d.chargeur) { const Vec c = direction(M, d.centre); float N[12]; std::memcpy(N, M, sizeof N); N[3] -= c.x; N[7] -= c.y; N[11] -= c.z; if (l < 40) A.chargeur(d.modele, N, {1, 0.3f, 0.3f}, l, 0); } else if (l < 25) A.ajouter(d.modele, M, {1, d.chaleur, 0.1f}, l * 6); }
}

void Effets::dessiner(bgfx::ViewId vue, bgfx::ViewId vueOnde, const float* oeil, const std::function<void()>& uniformes) {
  std::vector<std::pair<float, const Particule*>> L, O; const Vec o{oeil[0], oeil[1], oeil[2]}; for (const Particule& p : p_) if (p.t >= 0) (p.sorte == REFRACTION ? O : L).push_back({longueur(p.p - o), &p}); std::sort(L.begin(), L.end(), [](const auto& a, const auto& b) { return a.first > b.first; }); ondes = !O.empty();
  const auto passe = [&](std::vector<std::pair<float, const Particule*>>& V, bgfx::ViewId v, bgfx::ProgramHandle prog, uint64_t etat) {
    if (V.empty()) return; uint32_t n = std::min<uint32_t>(uint32_t(V.size()), bgfx::getAvailInstanceDataBuffer(uint32_t(V.size()), sizeof(Inst))); if (!n) return; bgfx::InstanceDataBuffer b; bgfx::allocInstanceDataBuffer(&b, n, sizeof(Inst)); Inst* I = reinterpret_cast<Inst*>(b.data);
    for (uint32_t i = 0; i < n; ++i) { const Particule& p = *V[V.size() - n + i].second; const float u = std::min(1.f, p.t / p.vie); float f, taille = p.taille, k = 1, c[3] = {1, 1, 1}, emi = p.sorte == FLAMME ? 1.f : 0.f, add = 0;
      if (!p.e) f = p.sorte == FUMEE ? std::min(1.f, u * 8) * (1 - u) * (1 - u * 0.3f) : p.sorte == FLAMME ? 1.f : p.sorte == MOTTE ? std::min(1.f, (1 - u) * 5) : 1 - u;
      else { const Emetteur& e = *p.e; e.q[ALPHA].age.lire(u, &f); float t; e.q[TAILLE].age.lire(u, &t); taille *= t; e.q[ETIRE].age.lire(u, &k); e.cAge.lire(u, c); emi = e.emission * std::max(1.f, e.hdr * 0.5f); add = e.drapeaux & ADDITIF ? 1.f : 0.f; if (e.drapeaux & TOLE) add = -1; if (p.sorte == REFRACTION) emi = e.flou; }
      Vec e = p.etire > 0 ? (p.v + p.u) * (p.etire * k) : Vec{}, m0 = p.p; if (p.sorte == TUYERE) { const Vec s = unitaire(p.v); e = s * (taille * 5); m0 = p.p + s * (taille * 6 - longueur(p.v) * p.t); }   // flamme de tuyère : accrochée à la lèvre, six fois plus longue que large, quelle que soit la vitesse de l'avion
      I[i] = {{m0.x, m0.y, m0.z, taille}, {p.c[0] * c[0], p.c[1] * c[1], p.c[2] * c[2], p.c[3] * std::max(0.f, f)}, {float(p.sorte) + (p.angle < 0 && p.sorte == ONDE ? 0.25f : 0.f), u, p.graine, p.angle}, {e.x, e.y, e.z, std::min(24.f, std::floor(emi * 4 + 0.5f)) + (add > 0 ? 100.f : add < 0 ? 200.f : 0.f)}}; if (p.sorte == REFRACTION) { I[i].d[3] = p.e->flou; continue; }
      const Emetteur* q = p.e ? p.e : p.sorte <= ETINCELLE ? &aMain_[p.sorte] : nullptr; I[i].e[0] = I[i].e[1] = I[i].e[2] = I[i].e[3] = 0; if (!q || q->image < 0) continue;   // sans image : dessin calculé
      const Image& m = images_[size_t(q->image)]; const float dx = m.w / q->cols, dy = m.h / q->rangs, variante = std::floor(p.graine * 0.9999f * q->variantes), x = q->vues <= 1 ? 0 : q->cadence > 0 ? p.t * q->cadence : u * (q->vues - 1); float a = std::floor(x), b1 = a + 1; if (q->boucle > 0) { a = std::fmod(a, q->vues); b1 = std::fmod(b1, q->vues); } a = std::min(a, q->vues - 1); b1 = std::min(b1, q->vues - 1);
      const auto coin = [&](float n0, float& X, float& Y) { const float n = q->premiere + variante * q->vues + n0; X = m.x + std::fmod(n, q->cols) * dx; Y = m.y + std::fmod(std::floor(n / q->cols), q->rangs) * dy; }; float x0, y0, x1, y1; coin(a, x0, y0); coin(b1, x1, y1);
      I[i].c[0] = 8.f + (p.angle < 0 && p.sorte == ONDE ? 0.25f : 0.f); I[i].c[1] = x - std::floor(x); I[i].c[2] = std::floor(x1) * 4096 + std::floor(y1); I[i].e[0] = x0 + 0.5f; I[i].e[1] = y0 + 0.5f; I[i].e[2] = dx - 1; I[i].e[3] = dy - 1;
      const float mel = p.e ? q->melange : p.sorte == FUMEE ? 0.f : 1.f; const bool vive = p.e && p.sorte == FLAMME && mel < 0.5f; if (vive) emi = std::max(emi, 1.8f);   // une flamme éclaire, elle n'est pas éclairée
      I[i].d[3] = mel * 1000 + std::floor(std::clamp(vive ? 0.f : p.e ? q->diffus : p.sorte == FUMEE ? 1.f : 0.f, 0.f, 1.f) * 9 + 0.5f) * 100 + std::min(99.f, std::floor((p.e ? emi : p.sorte == FUMEE ? 0.f : 1.5f) * 4 + 0.5f)); }
    uniformes(); if (bgfx::isValid(atlas_)) bgfx::setTexture(1, sAtlas_, atlas_); bgfx::setVertexBuffer(0, vb_); bgfx::setInstanceDataBuffer(&b); bgfx::setState(etat); bgfx::submit(v, prog); };
  passe(L, vue, prog_, BGFX_STATE_WRITE_RGB | BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_INV_SRC_ALPHA)); passe(O, vueOnde, progOnde_, BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_BLEND_ADD);
}

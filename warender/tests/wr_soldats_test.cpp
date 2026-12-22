// wr_soldats sans aucun fichier d'asset : mannequin, armes, allure procédurale, lecture des formats. Avec un argument (assets/personnages) : contrôle aussi les vrais mouvements.
#include <wr/wr_soldats.hpp>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
using namespace wr::anim;
static int rates = 0, faits = 0;
static void verifier(bool ok, const std::string& n) { ++faits; if (!ok) { ++rates; std::printf("RATÉ : %s\n", n.c_str()); } }
struct Bilan { bool fini = true; float bas = 1e9f, haut = -1e9f, glisse = 0, saut = 0; int poses = 0; };
// Joue `duree` s ; mesure en coordonnées monde les chevilles, la glisse du pied posé, le plus grand saut de main d'une image à l'autre.
template <class F> static Bilan jouer(const Modele& m, const Mouvements* M, float duree, F f) {
  Soldat s(7); Bilan b; float o[NB_MATRICES * 12]; Point avant[2], main; const float dt = 1 / 60.f; const int n = int(duree / dt); std::vector<float> w_;
  for (int i = 0; i < n; ++i) { EntreeSoldat e; f(float(i) * dt, e); s.pas(dt, e, m, M, 1, o); for (float x : o) b.fini &= std::isfinite(x);
    const auto monde = [&](int os) { const float* q = o + os * 12; const Point p = m.repos.p[size_t(os)]; return Point{q[0] * p.x + q[1] * p.y + q[2] * p.z + q[3], q[4] * p.x + q[5] * p.y + q[6] * p.z + q[7], q[8] * p.x + q[9] * p.y + q[10] * p.z + q[11]}; };
    const Point g = monde(PIED_G), d = monde(PIED_D), h = monde(MAIN_D), t = monde(CRANE); if (i > n / 3) { const float sol = m.cheville + 0.05f + (M ? 0.f : 0.1f); float w = 1e9f; if (g.y < sol) w = std::hypot(g.x - avant[0].x, g.z - avant[0].z); if (d.y < sol) w = std::min(w, std::hypot(d.x - avant[1].x, d.z - avant[1].z)); if (w < 1e8f) { w_.push_back(w / dt); ++b.poses; }   // pied d'appui : le plus lent de ceux qui touchent
      b.bas = std::min({b.bas, g.y, d.y}); b.haut = std::max(b.haut, t.y); b.saut = std::max(b.saut, norme(h - main)); }
    avant[0] = g; avant[1] = d; main = h; }
  std::sort(w_.begin(), w_.end()); b.glisse = w_.empty() ? 0 : w_[w_.size() * 3 / 10]; return b;   // 3e décile : en course, le pied qui atterrit rase aussi le sol
}
static void suite(const Modele& m, const Mouvements* M, const std::string& n) {
  const auto droit = [](float v) { return [v](float t, EntreeSoldat& e) { e.z = v * t; e.vise = true; }; };
  Bilan b = jouer(m, M, 3, droit(0)); verifier(b.fini && b.haut > 1.3f && b.bas > 0.02f && b.bas < 0.16f, n + " : debout, pieds au sol"); verifier(b.saut < 0.02f, n + " : visée stable");
  for (float v : {1.5f, 2.f, 2.5f, 3.95f, 4.5f, 5.38f}) { b = jouer(m, M, 5, droit(v)); std::printf("  %-10s %.1f m/s : pied posé %.2f m/s, cheville au plus bas %.3f m, main %.3f m par image\n", n.c_str(), double(v), double(b.glisse), double(b.bas), double(b.saut)); verifier(b.fini && b.glisse < 0.35f * v && b.bas > 0 && b.saut < 0.25f, n + " : marche sans patiner à " + std::to_string(v)); }
  b = jouer(m, M, 5, [](float t, EntreeSoldat& e) { e.z = -1.5f * t; e.vise = true; }); verifier(b.fini && b.glisse < 0.6f, n + " : recul"); b = jouer(m, M, 5, [](float t, EntreeSoldat& e) { e.x = 1.5f * t; e.vise = true; }); verifier(b.fini && b.bas > 0, n + " : pas de côté");
  b = jouer(m, M, 3, [](float, EntreeSoldat& e) { e.accroupi = e.vise = true; }); const float acc = b.haut; verifier(b.fini && acc < 1.45f && b.bas > 0, n + " : accroupi"); b = jouer(m, M, 5, [](float t, EntreeSoldat& e) { e.mort = t > 1; e.pv = t > 1 ? 0.f : 100.f; e.y = 5; }); verifier(b.fini && b.saut < 0.5f, n + " : mort continue");
  b = jouer(m, M, 6, [](float t, EntreeSoldat& e) { e.vise = true; e.recharge = t < 3 ? 3 - t : 0; e.lancer = t > 4 && t < 5 ? 5 - t : 0; e.tangage = 0.5f * std::sin(t); }); verifier(b.fini && b.haut > 1.3f && b.saut < 0.2f, n + " : recharge et grenade, buste droit");
  Soldat s(3); float o[NB_MATRICES * 12]; EntreeSoldat e; e.mort = true; for (int i = 0; i < 240; ++i) s.pas(1 / 60.f, e, m, M, 1, o); verifier(s.monde().p[CRANE].y < 0.6f, n + " : mort au sol"); Soldat c(1); e = {}; c.pas(NAN, e, m, M, 1, o); for (int i = 0; i < 3; ++i) c.pas(0, e, m, M, 1, o); e.x = 900; c.pas(0.016f, e, m, M, 1, o); verifier(std::fabs(c.position().x - 900) < 0.1f, n + " : téléportation suivie sans glisser");
}
static std::vector<uint8_t> lire(const std::string& p) { std::ifstream f(p, std::ios::binary); return std::vector<uint8_t>(std::istreambuf_iterator<char>(f), {}); }
int main(int argc, char** argv) {
  const Modele m = mannequin(); verifier(m.lod[0].i.size() > m.lod[1].i.size() && m.lod[1].i.size() > m.lod[2].i.size() && !m.lod[2].i.empty(), "mannequin : trois niveaux"); suite(m, nullptr, "mannequin");
  for (const char* a : {"mosin_9130", "ppsh41", "dp28", "kar98k", "mp40", "mg42", "panzerfaust", "m1_garand", "thompson", "bar_m1918", "m1_carbine", "bazooka_m9", "inconnue"}) { const Maillage x = maillageArme(a); bool ok = !x.i.empty(); for (const auto& s : x.s) ok &= s.os[0] == OS_ARME && std::fabs(s.p[0]) < 0.3f && std::fabs(s.p[2]) < 1.2f; verifier(ok, std::string("arme : ") + a); }
  std::string e; const std::vector<uint8_t> o = ecrireModele(m); Modele r; verifier(lireModele(r, o, e) && ecrireModele(r) == o, "modèle : aller-retour"); bool sain = true; for (size_t n = 0; n < o.size(); n += 97) { Modele x; sain &= !lireModele(x, std::vector<uint8_t>(o.begin(), o.begin() + long(n)), e); std::vector<uint8_t> f = o; f[n] ^= 0x5a; lireModele(x, f, e); } verifier(sain, "modèle coupé : refusé sans plantage");
  Mouvements v; v.a = m.a; Mouvement c; c.nom = "essai"; c.images = 2; c.d.assign(2 * MOTS_MOUVEMENT, 0); v.clips.push_back(c); verifier(!lireMouvements(v, ecrireMouvements(v), e) && e.find("absent") != std::string::npos, "mouvements incomplets : refusés avec le nom du clip"); verifier(!lireMouvements(v, {}, e), "mouvements vides : refusés");
  if (argc > 1) { const std::string D = argv[1]; Mouvements M; verifier(lireMouvements(M, lire(D + "/mouvements.wrmv"), e), "mouvements : " + e); for (const auto& f : std::filesystem::directory_iterator(D)) if (f.path().extension() == ".wrpm") { Modele p; const bool ok = lireModele(p, lire(f.path().string()), e); verifier(ok, f.path().string() + " : " + e); if (ok) suite(p, &M, p.nom); } }
  std::printf("%d contrôles, %d ratés\n", faits, rates); return rates != 0;
}

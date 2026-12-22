// Lecteurs MGS2 et WD2 sur des fichiers fabriqués : aucun fichier de jeu n'est nécessaire.
#include <wr/wr_mgs2.hpp>
#include <wr/wr_wd2.hpp>

#include <cmath>
#include <cstdio>
#include <cstring>

using namespace wr; using V = std::vector<uint8_t>;
static int total = 0, echecs = 0;
#define VERIFIER(c, m) do { ++total; const bool ok_ = (c); echecs += !ok_; std::printf("%s %s\n", ok_ ? "ok   " : "ÉCHEC", m); } while (0)
template <class T> static void mets(V& b, size_t p, T v) { if (b.size() < p + sizeof v) b.resize(p + sizeof v); std::memcpy(&b[p], &v, sizeof v); }
static bool pres(float a, float b, float e = 2e-3f) { return std::fabs(a - b) < e; }

static uint16_t demi(float v) { if (v == 0) return 0; int e; const float m = std::frexp(std::fabs(v), &e); return uint16_t((v < 0 ? 0x8000 : 0) | (e + 14) << 10 | (int(std::lround(m * 2048)) - 1024)); }
static void cle(V& b, int d, const float (&q)[4], bool racine) {
  b.push_back(uint8_t(d)); if (racine) { for (int k = 0; k < 2; ++k) for (int i = 0; i < 3; ++i) { const uint16_t h = demi(k ? (i == 2 ? q[3] : 0) : q[i]); b.push_back(uint8_t(h)); b.push_back(uint8_t(h >> 8)); } return; }
  uint64_t v = 0; for (int i = 0; i < 4; ++i) v |= uint64_t(uint32_t(std::lround(q[i] * 2047)) & 0xFFF) << (12 * i);
  for (int k = 0; k < 2; ++k) for (int i = 0; i < 6; ++i) b.push_back(uint8_t(v >> (8 * i)));
}
// Un mouvement de 11 images : la racine avance en z, l'os 13 (cuisse droite) tourne de 90° autour de x, le reste est immobile.
static V mar() {
  V d(128); const float un[4] = {0, 0, 0, 1}, quart[4] = {std::sqrt(0.5f), 0, 0, std::sqrt(0.5f)}, r0[4] = {0, 8.625f, 0, 0.5f}, r1[4] = {0, 8.625f, 5, 0.5f};
  d.resize(134); cle(d, 1, r0, true); cle(d, 10, r1, true); uint32_t piste[21]; d.resize((d.size() + 1) & ~size_t(1));
  for (int k = 0; k < 21; ++k) { piste[k] = uint32_t((d.size() - 128) / 2); cle(d, 1, un, false); cle(d, 10, k == 13 ? quart : un, false); }
  const uint32_t h[11] = {0, 0x10036, 5, 11, 128, 0, 21, 0, 0, 0, 0}; for (size_t i = 0; i < 11; ++i) mets(d, 4 * i, h[i]); for (size_t i = 0; i < 21; ++i) mets(d, 44 + 4 * i, piste[i]);
  V b; for (char c : {'M', 'A', 'R', 'a'}) b.push_back(uint8_t(c)); mets(b, 4, 21u); mets(b, 8, 1u); mets(b, 12, 24u); mets(b, 16, 0u); mets(b, 20, uint32_t(d.size())); b.insert(b.end(), d.begin(), d.end()); return b;
}
static V kmy() {   // proportions rondes, même arbre que MGS2
  const int par[21] = {-1, 0, 1, 2, 3, 4, 5, 2, 7, 8, 9, 2, 11, 0, 13, 14, 15, 0, 17, 18, 19};
  const float o[21][3] = {{0, 0, 0}, {0, 30, 0}, {0, 150, 0}, {-30, 180, 0}, {-130, 0, 0}, {0, -290, 0}, {0, -240, 0}, {30, 180, 0}, {130, 0, 0}, {0, -290, 0}, {0, -240, 0}, {0, 240, 0}, {0, 100, 0}, {-110, -90, 0}, {0, -440, 0}, {0, -430, 0}, {0, -140, 90}, {110, -90, 0}, {0, -440, 0}, {0, -430, 0}, {0, -140, 90}};
  V b(64); mets(b, 8, 21u); for (size_t i = 0; i < 21; ++i) { b.resize(64 * (i + 2)); for (size_t k = 0; k < 3; ++k) mets(b, 64 + 64 * i + 32 + 4 * k, o[i][k]); mets(b, 64 + 64 * i + 44, par[i]); } return b;
}
static V dar(const std::vector<std::pair<std::string, V>>& F) {
  V b; mets(b, 0, uint32_t(F.size())); for (const auto& [n, d] : F) { for (char c : n) b.push_back(uint8_t(c)); b.push_back(0); while (b.size() & 3) b.push_back(0); mets(b, b.size(), uint32_t(d.size())); while (b.size() & 15) b.push_back(0); b.insert(b.end(), d.begin(), d.end()); b.push_back(0); } return b;
}
static V disque(const V& f) {   // racine au secteur 18, dossier A au 19, fichier au 20
  V b(20 * 2048); std::memcpy(&b[16 * 2048 + 1], "CD001", 5); mets(b, 16 * 2048 + 158, 18u); mets(b, 16 * 2048 + 166, 2048u);
  const auto ent = [&](size_t p, const char* n, uint32_t s, uint32_t t) { const size_t l = std::strlen(n); b[p] = uint8_t((33 + l + 1) & ~size_t(1)); mets(b, p + 2, s); mets(b, p + 10, t); b[p + 32] = uint8_t(l); std::memcpy(&b[p + 33], n, l); };
  ent(18 * 2048, "A", 19, 2048); ent(19 * 2048, "X.DAR;1", 20, uint32_t(f.size())); b.insert(b.end(), f.begin(), f.end()); return b;
}

static void testMGS2() {
  using namespace wr::mgs2; std::string e; const V M = mar(), K = kmy(), D = dar({{"un.var", V(5, 7)}, {"os.kmy", K}, {"m.mar", M}}), I = disque(D); V lu;
  const Lecteur L = [&](uint64_t p, void* d, size_t n) { if (p + n > I.size()) return false; std::memcpy(d, &I[size_t(p)], n); return true; };
  VERIFIER(lireFichierDisque(L, "A/X.DAR", lu, e) && lu == D, "image ISO : fichier retrouvé par son chemin"); VERIFIER(!lireFichierDisque(L, "A/Y.DAR", lu, e), "image ISO : fichier absent signalé");
  Octets k, m; VERIFIER(trouverDar(D, "os.kmy", k, e) && V(k.begin(), k.end()) == K && trouverDar(D, "m.mar", m, e) && V(m.begin(), m.end()) == M, ".dar : fichiers rendus à l'octet près");
  Squelette s; std::vector<Mouvement> R; VERIFIER(lireSquelette(K, s, e) && s.parent[13] == 0 && pres(s.decalage[14].y, -0.44f), ".kmy : parents et décalages"); VERIFIER(lireMar(M, R, e) && R.size() == 1 && R[0].images == 11 && R[0].boucle, ".mar : en-tête et boucle");
  const Pose a = evaluer(s, R[0], 1), z = evaluer(s, R[0], 11), c = evaluer(s, R[0], 6);
  VERIFIER(pres(a.racine.y, 1.104f) && pres(z.racine.z, 0.64f) && pres(c.racine.z, 0.32f), "racine : unité de 128 mm, Hermite sur vitesse constante"); VERIFIER(pres(a.os[14].y, a.os[13].y - 0.44f), "pose de départ droite");
  VERIFIER(pres(z.os[14].y, z.os[13].y) && pres(z.os[14].z, z.os[13].z - 0.44f), "quart de tour autour de x : cuisse vers l'arrière"); VERIFIER(pres(c.os[14].y - c.os[13].y, -0.44f * std::sqrt(0.5f), 0.02f), "mi-course proche de 45°");
  const Cible C; const PoseCible p = recaler(s, a, C, false); const auto dist = [](anim::Point u, anim::Point v) { return std::hypot(u.x - v.x, u.y - v.y, u.z - v.z); };
  VERIFIER(p.os[3].x > 0 && p.os[6].x < 0 && p.os[9].x > 0 && p.os[12].x < 0, "gauche en +x sur le squelette cible");
  VERIFIER(pres(dist(p.os[3], p.os[4]), C.cuisse) && pres(dist(p.os[4], p.os[5]), C.tibia) && pres(dist(p.os[12], p.os[13]), C.bras) && pres(dist(p.os[13], p.os[14]), C.avantBras), "longueurs des os cibles respectées"); VERIFIER(p.os[0].x == 0 && p.os[0].z == 0, "bassin sur place");
  V t = M; t.resize(t.size() - 20); VERIFIER(!lireMar(t, R, e) && R.size() == 1, ".mar tronqué refusé, résultat précédent intact"); bool sain = true; for (size_t n = 0; n < D.size(); n += 7) { Octets o; std::vector<Mouvement> r; sain &= !trouverDar(Octets(D).first(n), "m.mar", o, e); lireMar(Octets(M).first(std::min(n, M.size())), r, e); } VERIFIER(sain, "archives coupées à toute longueur : refus sans plantage");
}

static void testWD2() {
  using namespace wr::wd2; std::string e; VERIFIER(hacher("animations/watcherrobot/D00-000-00_idle_wrobot.mab") == hacher("animations\\watcherrobot\\d00-000-00_idle_wrobot.mab"), "nom : casse et barres indifférentes");
  VERIFIER(hacher("") == 0xabf29ce484222325ull, "nom vide : base FNV et préfixe");
  V o; const V simple = {9, 0x32, 'a', 'b', 'c', 3, 0, 0x20, 'x', 'y'};   // 3 lettres, copie de 6 à −3, fin de 2 lettres
  VERIFIER(decompresser(simple, 11, o) && std::string(o.begin(), o.end()) == "abcabcabcxy", "LZ4LW : littéraux, copie, fin à jeton"); const V brut = {11, 0x32, 'a', 'b', 'c', 3, 0, 'x', 'y'}; VERIFIER(decompresser(brut, 11, o) && std::string(o.begin(), o.end()) == "abcabcabcxy", "LZ4LW : fin brute");
  V loin = {0, 0xF0}; const size_t N = 70000; for (size_t r = N - 15;; r -= 255) { if (r < 255) { loin.push_back(uint8_t(r)); break; } loin.push_back(255); } for (size_t i = 0; i < N; ++i) loin.push_back(uint8_t(i * 31 >> 3)); loin.insert(loin.end(), {0x60, 0xE1, 1}); loin.insert(loin.end(), {0x10, 'z'});   // décalage 0xE160 + 2^13 = 65888
  VERIFIER(decompresser(loin, N + 5, o) && o[N] == uint8_t((N - 65888) * 31 >> 3) && o.back() == 'z', "LZ4LW : décalage de plus de 64 Ko sur trois octets"); VERIFIER(!decompresser(simple, 15, o) && !decompresser(simple, 10, o), "taille finale inexacte refusée");
  bool sain = true; for (size_t n = 0; n < simple.size(); ++n) sain &= !decompresser(std::span(simple).first(n), 11, o) || o.size() == 11; VERIFIER(sain, "flux coupé : refus sans plantage");
  V f(28); std::memcpy(f.data(), "5TAF", 4); mets(f, 4, 11u); mets(f, 24, 1u); const uint64_t h = hacher("a\\b.mab"); mets(f, 28, h); mets(f, 36, uint32_t(2u << 30 | 77)); mets(f, 40, 0x40000001u); mets(f, 44, uint32_t(500 << 2 | 2)); std::vector<Entree> E;
  VERIFIER(lireFat(f, E, e) && trouver(E, h) && E[0].position == 0x100000006ull && E[0].stocke == 77 && E[0].taille == 500 && E[0].compresse && !trouver(E, h + 1), ".fat : position au-delà de 4 Go, tailles, recherche"); f.resize(40); VERIFIER(!lireFat(f, E, e), ".fat tronqué refusé");
}
static void testMab() {
  using namespace wr::wd2; std::string e; EnteteMab m; V b(128); mets(b, 0, 0x46AFu); mets(b, 40, 3.5f); mets(b, 44, 30.f); VERIFIER(lireEnteteMab(b, m, e) && m.images == 106 && m.fps == 30, ".mab : durée, cadence et nombre d'images"); mets(b, 40, 3.51f); VERIFIER(!lireEnteteMab(b, m, e) && !lireEnteteMab(V(40), m, e), ".mab : durée non entière en images ou fichier court refusés");
  NomFranchissement n; VERIFIER(lireNomFranchissement("a\\a00-000-00_vaultover-sprint-200cm-long-to-idle-vaultover_male_000f_norm_nowep.mab", n) && n.entree == "sprint" && n.sortie == "idle" && n.obstacleCm == 200 && !n.descenteCm && n.variante.empty(), "nom : sprint, 200 cm, arrêt derrière");
  VERIFIER(lireNomFranchissement("a00-000-00_vaultover-100cm-jog-300cm-climbdown_male_000f_norm_nowep.mab", n) && n.obstacleCm == 100 && n.descenteCm == 300 && n.sortie == "jog", "nom : descente de 300 cm"); VERIFIER(lireNomFranchissement("b07-008-06_vaultover-sprint-200cm-long-handstand_male_000f_norm_nowep.mab", n) && n.variante == "handstand", "nom : figure reconnue");
  VERIFIER(!lireNomFranchissement("a00-000-00_walk_male_000f_norm_nowep.mab", n) && !lireNomFranchissement("vaultover", n) && !lireNomFranchissement("", n) && !lireNomFranchissement("b00-000-00_vaultover-kong_mplyr_000f_norm_nowep.mab", n), "autres noms, ou sans dimension : ignorés");
}
int main() { testMGS2(); testWD2(); testMab(); std::printf("\n%d / %d vérifications réussies\n", total - echecs, total); return echecs ? 1 : 0; }

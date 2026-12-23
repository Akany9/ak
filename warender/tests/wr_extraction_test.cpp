// Lecteurs MGS2, WD2 et GRAW 2 sur des fichiers fabriqués : aucun fichier de jeu n'est nécessaire.
#include <wr/weapon_handling.hpp>
#include <wr/wr_graw.hpp>
#include <wr/wr_mgs2.hpp>
#include <wr/wr_wd2.hpp>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <iterator>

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
  VERIFIER(decompresser(loin, N + 5, o) && o[N] == uint8_t((N - 65888) * 31 >> 3) && o.back() == 'z', "LZ4LW : décalage de plus de 64 Ko sur trois octets"); VERIFIER(!decompresser(simple, 15, o), "taille finale jamais atteinte : refusé");
  const V place = {11, 0x62, 'a', 'b', 'c', 'd', 'e', 'f', 6, 0, 'x', 'y', 'z'};   // 6 lettres, copie de 6, puis 3 octets restent à écrire et 3 à lire
  VERIFIER(decompresser(place, 15, o) && std::string(o.begin(), o.end()) == "abcdefabcdefxyz", "LZ4LW : la sortie rattrape l'entrée, reste brut"); const V milieu = {7, 0x60, 'a', 'b', 'c', 'd', 'e', 'f', 'g'};
  VERIFIER(decompresser(milieu, 7, o) && std::string(o.begin(), o.end()) == "abcdefg", "LZ4LW : rattrapée au milieu d'un jeton, après ses littéraux");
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

// Un squelette d'homme et un .mab fabriqués : la racine avance de 2 m, la cuisse gauche tourne de 90°, le bassin monte de 10 cm.
struct Ecrit { V b; size_t i = 0; void bits(uint32_t v, int n) { for (int k = 0; k < n; ++k, ++i) { if (i % 8 == 0) b.push_back(0); b.back() = uint8_t(b.back() | (v >> k & 1) << (i & 7)); } } };
struct NoeudTest { const char* nom; int parent; float t[3]; };
static const NoeudTest HOMME[] = {{"homme", -1, {0, 0, 0}}, {"Pelvis", 0, {0, 0, 1}}, {"L Thigh", 1, {-0.1f, 0, 0}}, {"L Calf", 2, {0, 0, -0.45f}}, {"L Foot", 3, {0, 0, -0.45f}}, {"R Thigh", 1, {0.1f, 0, 0}}, {"R Calf", 5, {0, 0, -0.45f}}, {"R Foot", 6, {0, 0, -0.45f}},
  {"Spine", 1, {0, 0, 0.1f}}, {"Spine2", 8, {0, 0, 0.2f}}, {"Neck", 9, {0, 0, 0.25f}}, {"Head", 10, {0, 0, 0.1f}}, {"L Clavicle", 9, {-0.05f, 0, 0.2f}}, {"L UpperArm", 12, {-0.15f, 0, 0}}, {"L Forearm", 13, {-0.28f, 0, 0}}, {"L Hand", 14, {-0.27f, 0, 0}},
  {"R Clavicle", 9, {0.05f, 0, 0.2f}}, {"R UpperArm", 16, {0.15f, 0, 0}}, {"R Forearm", 17, {0.28f, 0, 0}}, {"R Hand", 18, {0.27f, 0, 0}}};
static V xbg() {
  V b(20); std::memcpy(b.data(), "MOEG", 4); mets(b, 16, uint32_t(std::size(HOMME))); uint16_t rang = 0;
  for (const NoeudTest& n : HOMME) { const size_t p = b.size(), l = std::strlen(n.nom) + 1; b.resize(p + 56 + ((l + 3) & ~size_t(3))); mets(b, p, 100u); for (size_t k = 0; k < 3; ++k) { mets(b, p + 4 + 4 * k, n.t[k]); mets(b, p + 16 + 4 * k, 1.f); } mets(b, p + 40, 1.f);
    mets(b, p + 44, uint16_t(n.parent < 0 ? 0xffff : n.parent)); mets(b, p + 46, ++rang); mets(b, p + 48, wd2::crc32(n.nom)); mets(b, p + 52, uint32_t(l)); std::memcpy(&b[p + 56], n.nom, l); }
  return b;
}
static uint32_t c16(float v) { return uint32_t(std::lround(v * 32767) + 32768); }
static V mab() {   // 11 images, 3 clés (0, 4, 10) ; os : bassin (translation animée), cuisse gauche (rotation animée sur 8 bits), « L Calf » constant
  V b(0x78); mets(b, 0, 0x46AFu); mets(b, 40, 10 / 30.f); mets(b, 44, 30.f); const uint16_t n[8] = {3, 1, 2, 2, 0, 1, 1, 2}; for (size_t i = 0; i < 8; ++i) mets(b, 0x30 + 2 * i, n[i]);
  uint32_t o[14] = {}; for (const char* s : {"Pelvis", "L Thigh", "L Calf"}) mets(b, b.size(), wd2::crc32(s)); for (int f : {0x70, 0x17, 0x30}) b.push_back(uint8_t(f));
  const auto debut = [&](size_t k) { while (b.size() & 3) b.push_back(0); o[k] = uint32_t(b.size() - 16); }; const auto flux = [&](const Ecrit& e) { mets(b, b.size(), 8u); mets(b, b.size(), uint32_t(8 + e.b.size())); b.insert(b.end(), e.b.begin(), e.b.end()); };
  debut(1); for (int t : {0, 4, 10}) mets(b, b.size(), uint16_t(t)); debut(2); mets(b, b.size(), uint32_t(6554) << 8 | 16); mets(b, b.size(), uint32_t(3604) << 8 | 10);   // 2 m ; 1,1 m
  const float r = std::sqrt(0.5f); { Ecrit e; e.bits(7 | 2 << 4, 6); e.bits(c16(0), 16); e.bits(c16(r), 16); e.bits(c16(0), 16); debut(3); flux(e); }   // debout, face à +z ; z omis
  { Ecrit e; e.bits(3, 3); e.bits(c16(0), 16); e.bits(c16(0), 16); e.bits(128 << 8 | 127, 16); e.bits(0, 16); e.bits(65279, 16); debut(4); flux(e); }                    // deux clés seulement : arrêt à l'image 4
  debut(5); for (int k = 0; k < 2; ++k) for (uint16_t x : {uint16_t(0xBFFF), uint16_t(0xBFFF), uint16_t(0x3FFF)}) mets(b, b.size(), x);                                   // identités
  { Ecrit e; e.bits(6 | 3 << 4, 6); e.bits(91 << 8 | 127, 16); for (uint32_t v : {0u, 0u, 253u}) e.bits(v, 8); e.bits(c16(0), 16); e.bits(c16(0), 16); debut(7); flux(e); }   // x de 0 à 0,708 : quart de tour
  { Ecrit e; e.bits(3, 3); e.bits(c16(0), 16); e.bits(c16(0), 16); e.bits(12 << 8 | 243, 16); for (uint32_t v : {0u, 0u, 990u}) e.bits(v, 10); debut(8); flux(e); }        // z de 1,005 à 1,105 m
  o[12] = 2; for (size_t i = 0; i < 14; ++i) mets(b, 0x40 + 4 * i, o[i]); return b;
}
static void testMouvement() {
  using namespace wr::wd2; std::string e; VERIFIER(crc32("Pelvis") == 0xB021FD58u, "os : empreinte = CRC32 du nom"); std::vector<Noeud> s; const V X = xbg(); VERIFIER(lireSquelette(X, s, e) && s.size() == std::size(HOMME) && s[4].nom == "L Foot" && s[4].parent == 3 && pres(s[4].t.z, -0.45f), ".xbg : noms, parents, décalages");
  V faux = X; faux[20 + 56] ^= 1; std::vector<Noeud> vide; VERIFIER(!lireSquelette(faux, vide, e) && vide.empty() && !lireSquelette(V(X.begin(), X.end() - 40), vide, e), ".xbg : nom altéré ou fichier coupé refusé");
  Mab m; const V B = mab(); VERIFIER(lireMab(B, m, e) && m.cles == std::vector<int>({0, 4, 10}) && m.os.size() == 3 && m.os[1].q.size() == 3 && m.os[0].t.size() == 3 && m.os[2].q.size() == 1, ".mab : clés, pistes animées et constantes"); if (m.cles.empty()) return;
  const PoseMab a = evaluer(s, m, 0), c = evaluer(s, m, 2), z = evaluer(s, m, 10);
  VERIFIER(pres(a.racine.z, 0) && pres(c.racine.z, 1) && pres(evaluer(s, m, 4).racine.z, 2) && pres(z.racine.z, 2), ".mab : racine linéaire entre deux clés, puis tenue sur sa dernière valeur");
  VERIFIER(pres(a.p[1].y, 1.005f, 5e-3f) && pres(z.p[1].y, 1.105f, 5e-3f), ".mab : translation du bassin en mètres"); VERIFIER(pres(a.p[3].y, a.p[2].y - 0.45f) && pres(z.p[3].y, z.p[2].y, 0.01f) && pres(std::fabs(z.p[3].z - z.p[2].z), 0.45f, 0.01f), ".mab : quart de tour de la cuisse");
  { Mab couche = m; const Quat q = wr::anim::autour({1, 0, 0}, 1.5707963f); for (Quat& x : couche.racineQ) x = q * x; for (Point& x : couche.racine) x = tourner(q, x); redresser(couche); const PoseMab d = evaluer(s, couche, 2); bool egal = true; for (size_t i = 0; i < d.p.size(); ++i) egal &= norme(d.p[i] - c.p[i]) < 1e-3f; VERIFIER(egal, ".mab : scène au haut en +z ramenée debout"); }
  V t = B; mets(t, 0x30, uint16_t(4)); VERIFIER(!lireMab(t, m, e) && m.os.size() == 3, ".mab incohérent refusé, résultat précédent intact"); bool sain = true; for (size_t n = 0; n < B.size(); ++n) { Mab u; sain &= !lireMab(std::span(B).first(n), u, e) || n + 4 > B.size(); } for (size_t n = 0; n < B.size(); ++n) { V u = B; u[n] ^= 0x5A; Mab w; lireMab(u, w, e); } VERIFIER(sain, ".mab coupé ou altéré à tout octet : refus sans plantage");
  // Recalage : même arbre que TYRANNY, membres plus courts, bras en croix.
  using namespace wr::anim; Armature A; A.parent = {-1, 0, 1, 2, 3, 1, 5, 6, 0, 8, 9, 10, 9, 12, 13, 14, 9, 16, 17, 18};
  A.t = {Point{}, {0, -0.12f, 0}, {0.09f, -0.02f, 0}, {0, -0.42f, 0}, {0, -0.42f, 0}, {-0.09f, -0.02f, 0}, {0, -0.42f, 0}, {0, -0.42f, 0}, {}, {0, 0.17f, 0}, {0, 0.27f, 0}, {0, 0.1f, 0}, {0.1f, 0.2f, 0}, {0.1f, 0, 0}, {0.29f, 0, 0}, {0.21f, 0, 0}, {-0.1f, 0.2f, 0}, {-0.1f, 0, 0}, {-0.29f, 0, 0}, {-0.21f, 0, 0}};
  Recalage r; VERIFIER(preparer(s, A, 0.085f, r, e) && pres(r.jambes, 0.84f / 0.9f), "recalage : os trouvés par leur nom, rapport des jambes"); std::vector<Noeud> sans = s; sans[11].nom = "Tete"; VERIFIER(!preparer(sans, A, 0.085f, r, e), "recalage : os manquant signalé");
  const PoseRecalee p = recaler(r, A, a), q = recaler(r, A, z); const auto M = deployer(A, p.pose), N = deployer(A, q.pose);
  VERIFIER(pres(p.lacet, 0) && M.p[CUISSE_G].x > 0.08f && M.p[MAIN_G].x > 0.5f && M.p[CRANE].y > M.p[COU].y, "recalage : face à +z, gauche en +x, tête en haut"); VERIFIER(p.pose.bassin.x == 0 && p.pose.bassin.z == 0 && pres(q.racine.z - p.racine.z, 2, 0.01f), "recalage : bassin sur place, déplacement à part");
  VERIFIER(p.manque[1] < 2e-3f && pres(M.p[PIED_D].x, a.p[7].x - p.racine.x, 3e-3f), "recalage : cheville là où la source la pose"); VERIFIER(N.p[TIBIA_G].z > 0.35f || N.p[TIBIA_G].z < -0.35f, "recalage : la cuisse suit la source");
}
// ---- Ghost Recon 2 : une archive et un clip d'une seconde où l'arme monte d'un quart de tour pendant que la main gauche descend de 30 cm
static void nomme(V& b, const char* s) { while (*s) b.push_back(uint8_t(*s++)); b.push_back(0); }
static V diesel() {
  V o; uint32_t nb = 0; const auto bloc = [&](uint32_t type, uint32_t ref, const V& b) { for (uint32_t v : {type, ref, uint32_t(b.size())}) mets(o, o.size(), v); o.insert(o.end(), b.begin(), b.end()); ++nb; };
  { V b; nomme(b, "anim"); mets(b, b.size(), 0u); mets(b, b.size(), 1.f); bloc(0x5dc011b8, 1, b); }
  { V b(13); mets(b, 13, 2u); const float r = std::sqrt(0.5f); for (float v : {0.f, 0.f, 0.f, 0.f, 1.f, 1.f, r, 0.f, 0.f, r}) mets(b, b.size(), v); bloc(0x648a206c, 50, b); }   // autour de +x (droite) : le canon, +y, va vers +z, le haut
  { V b(13); mets(b, 13, 2u); for (float v : {0.f, -5.f, 60.f, 140.f, 1.f, -5.f, 60.f, 110.f}) mets(b, b.size(), v); bloc(0x26a5128c, 51, b); }
  struct Os { const char* n; float x, y, z; uint32_t piste; }; uint32_t ref = 100;
  for (const Os& s : {Os{"Spine1", 0, 0, 100, 0}, {"Spine2", 0, 0, 120, 0}, {"Neck", 0, 0, 145, 0}, {"Head", 0, 0, 160, 0}, {"right_weapon_align", 10, 30, 140, 50}, {"RightHand", 10, 22, 135, 0}, {"LeftHand", -5, 60, 140, 51}, {"LeftHandMiddle1", 0, 8, 0, 0}, {"LeftHandIndex1", -3, 8, 0, 0}, {"LeftHandPinky1", 3, 8, 0, 0}}) {
    V b; nomme(b, s.n); mets(b, b.size(), uint32_t(s.piste ? 1 : 0)); if (s.piste) { mets(b, b.size(), s.piste); mets(b, b.size(), uint64_t(0)); } b.resize(b.size() + 64); for (float v : {1.f, 0.f, 0.f, 0.f, 0.f, 1.f, 0.f, 0.f, 0.f, 0.f, 1.f, 0.f, s.x, s.y, s.z, 1.f}) mets(b, b.size(), v); b.resize(b.size() + 13); mets(b, b.size(), ref >= 107 ? 106u : 0u); bloc(0x0ffcd100, ref++, b); }
  V e; mets(e, 0, nb); e.insert(e.end(), o.begin(), o.end()); return e;
}
static void testGraw() {
  using namespace wr::graw; std::string e; V a(16); for (int k = 0; k < 2; ++k) { a.push_back(1); a.push_back(1); nomme(a, k ? "anims" : "data"); }
  for (int k = 0; k < 2; ++k) { a.push_back(2); mets(a, a.size(), uint64_t(1) << (k ? 33 : 8)); mets(a, a.size(), uint32_t(77 + k)); a.push_back(1); nomme(a, k ? "b.diesel" : "a.diesel"); a.push_back(3); } a.push_back(0); mets(a, 8, uint32_t(a.size()));
  std::vector<Entree> I; VERIFIER(tailleIndex(a) >= a.size() && lireIndex(a, I, e) && I.size() == 2 && I[0].chemin == "data/anims/a.diesel" && I[1].chemin == "data/b.diesel" && I[1].position == uint64_t(1) << 33 && I[1].taille == 78, ".bundle : dossiers emboîtés, position au-delà de 4 Go");
  bool sain = true; for (size_t n = 0; n + 1 < a.size(); ++n) { std::vector<Entree> x; sain &= !lireIndex(std::span(a).first(n), x, e) && x.empty(); } VERIFIER(sain, ".bundle coupé : refusé");
  const V D = diesel(); Scene s; VERIFIER(lireDiesel(D, s, e) && s.n.size() == 10 && s.images() == 31 && s.n[size_t(s.trouver("LeftHandMiddle1"))].parent == s.trouver("LeftHand"), ".diesel : nœuds, parents, durée"); if (s.n.empty()) return;
  const Pose p = evaluer(s, 0.5f); const size_t G = size_t(s.trouver("LeftHand")); VERIFIER(pres(p.p[G].x, 0.05f) && pres(p.p[G].y, 1.25f) && pres(p.p[G].z, 0.6f), ".diesel : gauche +x, haut +y, avant +z, en mètres ; clé interpolée");
  Maniement m; m.nom = "essai"; VERIFIER(extraire(s, false, m, e) && m.images.size() == 31, "maniement : une image par trentième"); if (m.images.empty()) return; const Image &x = m.images.front(), &z = m.images.back(); const Point c = wr::anim::tourner(x.arme, {0, 0, 1}), h = wr::anim::tourner(z.arme, {0, 0, 1});
  VERIFIER(pres(c.z, 1) && pres(h.y, 1), "maniement : canon devant soi, puis en l'air"); VERIFIER(pres(x.mainG.x, 0.15f) && pres(x.mainG.z, 0.3f) && pres(z.mainG.y, -0.3f) && pres(z.mainG.z, -0.3f) && pres(x.doigts.z, 1), "maniement : main gauche suivie dans le repère de l'arme"); VERIFIER(pres(m.poignet.z, -0.08f) && pres(m.poignet.y, -0.05f) && pres(z.poignetD.x, 0), "maniement : poignet droit à la poignée");
  VERIFIER(std::fabs(x.paume.y) > 0.99f, "maniement : la paume regarde de travers aux doigts"); const auto o = ecrire({m, m}); std::vector<Maniement> L; VERIFIER(lire(o, L, e) && L.size() == 2 && ecrire(L) == o, "GRWM : aller-retour");
  sain = true; for (size_t n = 0; n < o.size(); n += 7) { std::vector<Maniement> y; sain &= !lire(std::span(o).first(n), y, e); } for (size_t n = 0; n < D.size(); ++n) { Scene y; if (lireDiesel(std::span(D).first(n), y, e)) sain = false; V f = D; f[n] ^= 0x5a; Scene w; if (lireDiesel(f, w, e)) { evaluer(w, 0.3f); } } VERIFIER(sain, ".diesel et GRWM abîmés : refusés sans plantage");
  using namespace wr::handling; bool ordre = true; for (const auto& f : CLIPS) for (const auto& k : f) if (!k.name.empty()) ordre &= k.t.take < 0 || (k.t.take < k.t.insert && k.t.insert < k.t.frames && (k.t.chamber < 0 || (k.t.insert < k.t.chamber && k.t.chamber < k.t.frames)));
  VERIFIER(ordre && family_of("mp40") == Family::Smg && family_of("ak74") == Family::RockIn && family_of("m16a2") == Family::Rifle && family_of("beretta_m9") == Family::Pistol && family_of("rpg7") == Family::Launcher && family_of("m60") == Family::MachineGun, "maniement : prendre, enfoncer, armer, dans cet ordre ; familles d'armes");
}
int main() { testMGS2(); testWD2(); testMab(); testMouvement(); testGraw(); std::printf("\n%d / %d vérifications réussies\n", total - echecs, total); return echecs ? 1 : 0; }

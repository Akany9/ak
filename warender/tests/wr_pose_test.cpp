// Chaîne graphe → pose sur un squelette et des clips fabriqués : aucun fichier de jeu n'est nécessaire.
#include <wr/wr_pose.hpp>

#include <cstdio>
#include <cstring>
#include <fstream>
#include <functional>
#include <limits>
#include <sstream>

using namespace wr::anim; using V = std::vector<uint8_t>;
static int total = 0, echecs = 0;
#define VERIFIER(c, m) do { ++total; const bool ok_ = (c); echecs += !ok_; std::printf("%s %s\n", ok_ ? "ok   " : "ÉCHEC", m); } while (0)
constexpr float DT = 1 / 60.f;
template <class T> static void mets(V& b, size_t p, T v) { if (b.size() < p + sizeof v) b.resize(p + sizeof v); std::memcpy(&b[p], &v, sizeof v); }
static float ecart(Point a, Point b) { return norme(a - b); }

static V glb(bool complet = true) {   // proportions rondes, repos droit, sans rotation
  struct N { const char* n; float x, y, z; const char* e; };
  const N L[] = {{"racine", 0, 0, 0, "1"}, {"sk_root_hip", 0, 1, 0, "2,9"}, {"dsk_hip", 0, 0, 0, "3,6"}, {"sk_thigh_l", 0.09f, -0.1f, 0, "4"}, {"sk_leg_l", 0, -0.42f, 0.02f, "5"}, {"sk_foot_l", 0, -0.42f, -0.02f, ""}, {"sk_thigh_r", -0.09f, -0.1f, 0, "7"}, {"sk_leg_r", 0, -0.42f, 0.02f, "8"}, {"sk_foot_r", 0, -0.42f, -0.02f, ""},
    {"sk_belly", 0, 0, 0, "10"}, {"sk_chest", 0, 0.17f, 0, "11,13,17"}, {"sk_neck", 0, 0.27f, 0, "12"}, {"sk_head", 0, 0.11f, 0, ""}, {"sk_shoulder_l", 0.1f, 0.2f, 0, "14"}, {"sk_upperarm_l", 0.09f, 0, 0, "15"}, {"sk_forearm_l", 0, -0.29f, 0, "16"}, {"sk_hand_l", 0, -0.21f, 0.02f, ""},
    {"sk_shoulder_r", -0.1f, 0.2f, 0, "18"}, {"sk_upperarm_r", -0.09f, 0, 0, "19"}, {"sk_forearm_r", 0, -0.29f, 0, "20"}, {complet ? "sk_hand_r" : "autre", 0, -0.21f, 0.02f, ""}};
  std::string j = "{\"nodes\":["; for (const N& n : L) { char t[200]; std::snprintf(t, sizeof t, "%s{\"name\":\"%s\",\"translation\":[%g,%g,%g]%s%s%s}", j.back() == '[' ? "" : ",", n.n, double(n.x), double(n.y), double(n.z), *n.e ? ",\"children\":[" : "", n.e, *n.e ? "]" : ""); j += t; } j += "]}";
  V b(20); std::memcpy(b.data(), "glTF", 4); mets(b, 12, uint32_t(j.size())); b.insert(b.end(), j.begin(), j.end()); return b;
}
struct Clip2 { std::string nom; int images; std::function<PoseOs(float)> f; };   // f : phase 0..1
static V pgan(std::vector<Clip2> L) {
  V b(20 + 72 * L.size()); std::memcpy(b.data(), "PGAN", 4); mets(b, 4, 2u); mets(b, 8, uint32_t(L.size())); mets(b, 12, 20u); mets(b, 16, 1000u); uint32_t at = 0;
  for (size_t i = 0; i < L.size(); ++i) { std::memcpy(&b[20 + 72 * i], L[i].nom.data(), L[i].nom.size()); mets(b, 84 + 72 * i, uint32_t(L[i].images)); mets(b, 88 + 72 * i, at); at += uint32_t(L[i].images) * 83;
    for (int k = 0; k < L[i].images; ++k) { const PoseOs p = L[i].f(float(k) / float(std::max(1, L[i].images - 1))); for (const Quat& q : p.q) for (float v : {q.x, q.y, q.z, q.w}) mets(b, b.size(), int16_t(std::lround(v * 32767))); for (float v : {p.bassin.x, p.bassin.y, p.bassin.z}) mets(b, b.size(), int16_t(std::lround(v * 1000))); } }
  return b;
}

int main(int argc, char** argv) {
  std::ifstream fd(argc > 1 ? argv[1] : "data/wr_declares.json"); std::stringstream sd; sd << fd.rdbuf(); const std::string declares = sd.str(); std::string e;
  VERIFIER(ecart(tourner(arc({0, 1, 0}, {0, -1, 0}), {0, 1, 0}), {0, -1, 0}) < 1e-5f && ecart(tourner(arc({1, 2, 3}, {-2, 0, 1}), unite({1, 2, 3})), unite({-2, 0, 1})) < 1e-5f, "arc : amène une direction sur une autre, opposées comprises"); VERIFIER(tourner(autour({0, 1, 0}, 0.5f), {0, 0, 1}).x > 0, "cap positif : vers la gauche (+x)");
  Armature A; VERIFIER(lireArmature(A, glb(), e) && A.parent[POITRINE] == VENTRE && A.parent[CUISSE_D] == HANCHE, "squelette.glb : 20 os et parents"); { Armature x = A; VERIFIER(!lireArmature(x, glb(false), e) && !lireArmature(x, V(10), e) && x.parent[MAIN_D] == A.parent[MAIN_D], "squelette incomplet ou tronqué refusé"); }
  const PoseOs droit = [] { PoseOs p; p.bassin = {0, 1, 0}; return p; }();
  { PoseOs p = droit; const Monde m = deployer(A, p); const float r = ikDeuxOs(A, p, CUISSE_G, TIBIA_G, PIED_G, {0.15f, 0.2f, 0.25f}); const Monde n = deployer(A, p); VERIFIER(r < 1e-4f && ecart(n.p[PIED_G], {0.15f, 0.2f, 0.25f}) < 1e-3f && std::fabs(ecart(n.p[CUISSE_G], n.p[TIBIA_G]) - ecart(m.p[CUISSE_G], m.p[TIBIA_G])) < 1e-4f, "IK : cheville au but, longueurs gardées");
    VERIFIER(n.p[TIBIA_G].z > 0.1f && std::fabs(std::fabs(n.q[PIED_G].w) - 1) < 1e-4f && ecart(n.p[PIED_D], m.p[PIED_D]) < 1e-6f, "IK : genou vers l'avant, pied à plat, autre jambe intacte"); PoseOs q = droit; VERIFIER(ikDeuxOs(A, q, CUISSE_G, TIBIA_G, PIED_G, {0, -3, 0}) > 2 && std::isfinite(q.q[CUISSE_G].w), "IK : but hors de portée signalé, pose finie"); }

  // foulée : les cuisses oscillent en opposition ; bassin constant
  const auto marche = [&](float amp) { return [=](float t) { PoseOs p = droit; const float a = amp * std::cos(t * 6.2831853f); p.q[CUISSE_G] = autour({1, 0, 0}, -a); p.q[CUISSE_D] = autour({1, 0, 0}, a); p.bassin.y = 0.98f; return p; }; };
  const auto fixe = [&](Quat bras, float haut) { return [=](float) { PoseOs p = droit; p.q[BRAS_G_] = p.q[BRAS_D_] = bras; p.bassin.y = haut; return p; }; };
  Banque B; const auto clip = [&](const char* n, int im, bool bo, Couche c, uint8_t m) { Clip k; k.nom = n; k.images = im; k.boucle = bo; k.sortie = im - 1; k.couche = c; k.masque = m; return k; };
  B.boucles[0] = B.ajouter(clip("idle", 11, true, Couche::Locomotion, CORPS)); const char* R[] = {"run1", "run2", "run3", "run4"}; const int im[] = {21, 23, 25, 15}; for (int i = 0; i < 4; ++i) { Clip k = clip(R[i], im[i], true, Couche::Locomotion, CORPS); k.periode = im[i] - 1; k.appuis = {{0, 6, 0}, {im[i] / 2, im[i] / 2 + 6, 1}}; B.boucles[size_t(i + 1)] = B.ajouter(k); }
  const int visee = B.ajouter(clip("visee", 10, true, Couche::Tactique, HAUT)), mur = B.ajouter(clip("mur", 10, true, Couche::Tactique, CORPS));
  Poses P; const V fichier = pgan({{"idle", 11, fixe({}, 1)}, {"run1", 21, marche(0.2f)}, {"run2", 23, marche(0.35f)}, {"run3", 25, marche(0.45f)}, {"run4", 15, marche(0.6f)}, {"visee", 10, fixe(autour({1, 0, 0}, -1.4f), 1)}, {"mur", 10, fixe(autour({0, 0, 1}, 1), 0.9f)}});
  VERIFIER(P.charger(fichier, e) && P.nombre() == 7, "PGAN : clips lus"); VERIFIER(!P.charger(fichier, e) && P.nombre() == 7, "PGAN : nom en double refusé"); { V t = fichier; t.resize(t.size() - 10); Poses q; VERIFIER(!q.charger(t, e) && !q.charger(V(12), e) && q.nombre() == 0, "PGAN tronqué refusé"); }
  { PoseOs a, b; VERIFIER(P.lire("run1", 2.5f, true, a) && !P.lire("absent", 0, true, b) && !P.lire("run1", std::numeric_limits<float>::quiet_NaN(), true, b), "lecture entre deux images ; clip absent et image NaN refusés"); P.lire("run1", 2, true, a); P.lire("run1", 1e9f, false, b); VERIFIER(std::isfinite(b.q[0].w), "image au-delà de la fin : bornée"); }

  Declares D; ReglagesPied rp; VERIFIER(chargerDeclares(D, declares, e) && chargerReglagesPied(rp, declares, e) && !chargerReglagesPied(rp, R"({"pied":{"fondue":1}})", e), "wr_declares.json : section pied lue, champ inconnu refusé");
  { Graphe g(B, D); for (int i = 0; i < 60; ++i) g.tick(DT, {3.3f, 0}); const Lecture& l = g.corps().cur; VERIFIER(l.clip == B.boucles[2] && l.mix == B.boucles[3] && std::fabs(l.poidsMix - (3.3f - D.allures[2]) / (D.allures[3] - D.allures[2])) < 1e-3f, "vitesse entre deux allures : les deux boucles se mélangent");
    int tours = 0; float avant = l.image, max = 0; for (int i = 0; i < 600; ++i) { g.tick(DT, {D.allures[2], 0}); const float x = g.corps().cur.image; tours += x < avant; avant = x; max = std::max(max, x); } VERIFIER(max < 22 && tours >= 13 && tours <= 14, "boucle dont la dernière image répète la première : période de 22 images, pas 23"); }
  { Graphe g(B, D); for (int i = 0; i < 60; ++i) g.tick(DT, {D.allures[4] * 1.1f, 0}); const float c = g.corps().cur.cadence; Graphe h(B, D); for (int i = 0; i < 60; ++i) h.tick(DT, {D.allures[4] * 3, 0}); VERIFIER(std::fabs(c - 1.1f) < 1e-3f && h.corps().cur.cadence == D.cadenceMax, "plus vite que le sprint : cadence augmentée, puis bornée"); }

  const auto glisse = [&](bool verrou, float v, float tour) { Graphe g(B, D); Animateur a(A, B, P); a.verrou = verrou; Position ou; float pire = 0; Point deb[2]; bool tenu[2] = {}; for (int i = 0; i < 400; ++i) { g.tick(DT, {v, 0}); ou.cap += tour * DT; ou.x += std::sin(ou.cap) * v * DT; ou.z += std::cos(ou.cap) * v * DT; a.pas(DT, g, ou, nullptr, rp); const auto p = a.points();
      for (int j = 0; j < 2; ++j) { const Point q = p[size_t(j ? 8 : 5)]; if (g.piedAncre(j) && i > 60) { if (!tenu[j]) deb[j] = q; tenu[j] = true; pire = std::max(pire, std::hypot(q.x - deb[j].x, q.z - deb[j].z)); } else tenu[j] = false; } } return pire; };
  { const float sans = glisse(false, 1.4f, 0), avec = glisse(true, 1.4f, 0), courbe = glisse(true, 1.4f, 1); std::printf("      glissement : %.0f mm sans verrou, %.1f mm avec, %.1f mm en courbe\n", double(sans) * 1000, double(avec) * 1000, double(courbe) * 1000); VERIFIER(sans > 0.03f && avec < 0.002f && courbe < 0.002f, "pied posé immobile avec le verrou, en ligne droite et en courbe"); }
  { Graphe g(B, D); Animateur a(A, B, P); for (int i = 0; i < 60; ++i) { g.tick(DT, {1.1f, 0}); a.pas(DT, g, {0, float(i) * 0.018f, 0}, nullptr, rp); } g.tick(DT, {1.1f, 0}); a.pas(DT, g, {50, 50, 0}, nullptr, rp); const auto p = a.points(); VERIFIER(std::fabs(p[5].x - 50) < 0.5f && std::fabs(p[8].z - 50) < 1, "téléportation : les pieds suivent"); }

  { Graphe g(B, D); Animateur a(A, B, P); Buste bu; for (int i = 0; i < 60; ++i) g.tick(DT, {1.1f, 0}); g.demander(visee); for (int i = 0; i < 30; ++i) { g.tick(DT, {1.1f, 0}); a.pas(DT, g, {}, nullptr, rp); } const Monde m = deployer(A, a.pose()); VERIFIER(m.p[MAIN_D].z > 0.35f && std::fabs(dot(m.p[PIED_G] - m.p[PIED_D], {0, 0, 1})) > 0.01f, "visée en marchant : bras tendus, jambes en marche");
    ReglagesBuste rb; for (int i = 0; i < 60; ++i) bu.tick(DT, {4, 1.5f}, rb); a.pas(DT, g, {}, &bu, rp); const Monde n = deployer(A, a.pose()); VERIFIER(n.p[CRANE].x > m.p[CRANE].x + 0.05f && std::fabs(n.p[BASSIN_].x) < 1e-6f, "buste penché à gauche : la tête suit, pas le bassin"); }
  const auto saut = [&](bool l) { Graphe g(B, D); Animateur a(A, B, P); a.lissage = l; const auto pas = [&] { g.tick(DT, {0, 0}); a.pas(DT, g, {}, nullptr, rp); return a.points(); }; for (int i = 0; i < 20; ++i) pas(); g.demander(mur); std::array<Point, 15> p{}; for (int i = 0; i < 2; ++i) p = pas(); g.relacherCorps(); const auto q = pas(); float m = ecart(p[14], q[14]); for (int i = 0; i < 40; ++i) p = pas(); return std::pair(m, ecart(p[14], {-0.19f, 1 + 0.17f + 0.2f - 0.5f, 0.02f})); };
  { const auto [s, fs] = saut(false); const auto [l, fl] = saut(true); std::printf("      fondu interrompu : saut de %.0f mm sans lissage, %.0f mm avec\n", double(s) * 1000, double(l) * 1000); VERIFIER(s > 0.15f && l < 0.03f, "fondu interrompu : plus d'à-coup"); VERIFIER(fl < 2e-3f && fs < 2e-3f, "écart entièrement résorbé : pose finale exacte"); }
  { Banque v; Graphe g(v, D); Animateur a(A, v, P); g.tick(DT, {1, 0}); VERIFIER(!a.pas(DT, g, {}, nullptr, rp) && !a.pas(0, g, {}, nullptr, rp), "pose absente ou durée nulle : signalé"); }
  std::printf("\n%d / %d vérifications réussies\n", total - echecs, total); return echecs ? 1 : 0;
}

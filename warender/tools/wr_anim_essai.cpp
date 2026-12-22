// Mesures de la chaîne graphe → pose sur de vraies données : exactitude des rotations, glissement des pieds posés, à-coups des fondus interrompus.
//   wr_anim_essai <squelette.glb> <clips_jeu.json> <anim_clips.bin> <os_clips.bin> <wr_declares.json> [clips.json anim.bin]
#include <wr/wr_pose.hpp>

#include <nlohmann/json.hpp>

#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>

using namespace wr::anim; using Octets = std::vector<uint8_t>;
static bool lire(const char* p, Octets& b) { std::ifstream f(p, std::ios::binary); if (!f) return false; b.assign(std::istreambuf_iterator<char>(f), {}); return true; }
static float dist(Point a, Point b) { return norme(a - b); }
static float quantile(std::vector<float> v, float q) { if (v.empty()) return 0; const size_t k = size_t(q * float(v.size() - 1)); std::nth_element(v.begin(), v.begin() + std::ptrdiff_t(k), v.end()); return v[k]; }

struct Ctx { Banque B; Declares D; Armature A; Poses P; ReglagesPied R; ReglagesBuste RB; std::map<std::string, std::vector<float>> racine; };

// Un personnage : graphe, déplacement, pose. `vitesse` < 0 : il avance avec la racine des clips ; sinon capsule à vitesse imposée.
struct Essai {
  const Ctx& c; Graphe g; Animateur a; Buste b; Position ou; std::array<Point, 15> prec{}; bool vu = false; float glisse[2] = {-1, -1}; Point debut[2]; int clipPied[2] = {-1, -1};
  std::vector<float> glissements, sauts;
  Essai(const Ctx& x, bool verrou, bool lissage) : c(x), g(x.B, x.D), a(x.A, x.B, x.P) { a.verrou = verrou; a.lissage = lissage; }
  Position trajet(const Lecture& l, float dt) const {
    Position a = piste(l, dt * l.cadence); if (l.mix < 0 || l.poidsMix <= 0) return a;
    const float r = c.B.clips[size_t(l.mix)].tour() / c.B.clips[size_t(l.clip)].tour(), w = l.poidsMix; const Position b = piste({l.mix, l.image * r}, dt * l.cadence * r); return {a.x + (b.x - a.x) * w, a.z + (b.z - a.z) * w, a.cap + (b.cap - a.cap) * w}; }
  Position piste(const Lecture& l, float dt) const {   // déplacement de la racine du clip pendant dt, dans le repère du personnage
    if (l.clip < 0) return {}; const Clip& k = c.B.clips[size_t(l.clip)]; const auto i = c.racine.find(k.nom); if (i == c.racine.end() || k.images < 2) return {};
    const auto& r = i->second; const float f = std::clamp(l.image - dt * k.fps, 0.f, float(k.images) - 1.001f), h = std::min(1.f, dt * k.fps); const size_t n = 3 * size_t(f); const float s = std::sin(-r[n + 2]), o = std::cos(-r[n + 2]), dx = (r[n + 3] - r[n]) * h, dz = (r[n + 4] - r[n + 1]) * h;
    return {dx * o + dz * s, dz * o - dx * s, std::remainder(r[n + 5] - r[n + 2], 6.2831853f) * h}; }
  void pas(float dt, const Commande& k, float vitesse) {
    g.tick(dt, k); const Voie& v = g.corps(); const Position x = trajet(v.cur, dt), y = trajet(v.prec, dt); const float w = v.prec.clip < 0 ? 1.f : v.poids(); Position d{x.x * w + y.x * (1 - w), x.z * w + y.z * (1 - w), x.cap * w + y.cap * (1 - w)};
    if (vitesse >= 0) d = {0, vitesse * dt, d.cap};
    const float s = std::sin(ou.cap), o = std::cos(ou.cap); ou.x += d.x * o + d.z * s; ou.z += d.z * o - d.x * s; ou.cap += d.cap;
    b.tick(dt, {vitesse >= 0 ? vitesse : d.z / dt, d.cap / dt, 0, g.poidsBoucles(), g.poidsHaut(), 0}, c.RB); if (!a.pas(dt, g, ou, &b, c.R)) { std::printf("pose absente\n"); std::exit(1); }
    const auto p = a.points(); const Lecture dom = v.poids() >= 0.5f || v.prec.clip < 0 ? v.cur : v.prec;
    for (int j = 0; j < 2; ++j) { const Point q = p[size_t(j ? 8 : 5)]; if (g.piedAncre(j)) { if (glisse[j] < 0 || clipPied[j] != dom.clip) { if (glisse[j] >= 0) glissements.push_back(glisse[j]); glisse[j] = 0; debut[j] = q; clipPied[j] = dom.clip; } glisse[j] = std::max(glisse[j], std::hypot(q.x - debut[j].x, q.z - debut[j].z)); } else if (glisse[j] >= 0) { glissements.push_back(glisse[j]); glisse[j] = -1; } }
    float m = 0; if (vu) for (size_t i : {1, 2, 11, 14, 5, 8}) m = std::max(m, dist(p[i] - p[0], prec[i] - prec[0])); if (vu) sauts.push_back(m / dt); prec = p; vu = true; }   // vitesse du point le plus rapide, bassin fixe
};

int main(int argc, char** argv) {
  if (argc != 6 && argc != 8) { std::fprintf(stderr, "wr_anim_essai <squelette.glb> <clips_jeu.json> <anim_clips.bin> <os_clips.bin> <wr_declares.json> [clips.json anim.bin]\n"); return 2; }
  Ctx c; std::string e; Octets glb, js, an, os, de, cl, a2; const auto echec = [&](const char* q) { std::fprintf(stderr, "%s : %s\n", q, e.c_str()); return 1; };
  if (!lire(argv[1], glb) || !lire(argv[2], js) || !lire(argv[3], an) || !lire(argv[4], os) || !lire(argv[5], de) || (argc == 8 && (!lire(argv[6], cl) || !lire(argv[7], a2)))) return echec("fichier illisible");
  const std::string J(js.begin(), js.end()), d(de.begin(), de.end()), C(cl.begin(), cl.end());
  if (!lireArmature(c.A, glb, e) || !c.P.charger(std::move(an), e) || !chargerPES(c.B, J, false, e) || !chargerDeclares(c.D, d, e) || !chargerReglagesPied(c.R, d, e) || !chargerReglagesBuste(c.RB, d, e)) return echec("données");
  if (argc == 8 && (!chargerUnifie(c.B, C, e) || !c.P.charger(std::move(a2), e))) return echec(argv[6]);
  for (const std::string* t : {&J, &C}) { if (t->empty()) continue; const auto j = nlohmann::json::parse(*t, nullptr, false); for (const auto& k : j["clips"]) if (k.contains("root")) c.racine[k.contains("nom") ? k["nom"] : k["name"]] = k["root"].get<std::vector<float>>(); }

  { uint32_t n; std::memcpy(&n, &os[8], 4); double somme = 0; float pire = 0; size_t nb = 0, mauvais = 0; std::string ou;   // rotations déployées contre positions d'os_clips.bin
    for (size_t i = 0; i < n; ++i) { const uint8_t* q = &os[20 + 72 * i]; uint32_t f, at; std::memcpy(&f, q + 64, 4); std::memcpy(&at, q + 68, 4); const std::string nom(reinterpret_cast<const char*>(q)); float pc = 0;
      for (uint32_t k = 0; k < f; k += 5) { PoseOs p; if (!c.P.lire(nom, float(k), false, p)) return echec(nom.c_str()); const Monde m = deployer(c.A, p); int16_t v[45]; std::memcpy(v, &os[20 + 72 * size_t(n) + 2 * (size_t(at) + 45 * size_t(k))], 90);
        for (size_t j = 0; j < 15; ++j) { const float x = dist(m.p[size_t(POINT_OS[j])], {v[3 * j] / 1000.f, v[3 * j + 1] / 1000.f, v[3 * j + 2] / 1000.f}); somme += x; ++nb; pc = std::max(pc, x); if (x > pire) { pire = x; ou = nom; } } }
      mauvais += pc > 0.005f; }
    std::printf("rotations contre positions : %u clips, écart moyen %.2f mm, pire %.2f mm (%s), %zu clips au-delà de 5 mm\n", n, somme / double(nb) * 1000, pire * 1000, ou.c_str(), mauvais); }

  constexpr float DT = 1 / 60.f; const auto mesurer = [&](const char* titre, auto&& jeu) { std::printf("%-52s", titre); for (bool v : {false, true}) { Essai x(c, v, true); jeu(x); std::printf("  %s médiane %4.0f, 95 %% %4.0f, pire %4.0f mm (%zu appuis), point le plus rapide %4.1f m/s", v ? "| avec verrou" : "sans", quantile(x.glissements, 0.5f) * 1000, quantile(x.glissements, 0.95f) * 1000, quantile(x.glissements, 1) * 1000, x.glissements.size(), quantile(x.sauts, 1)); } std::printf("\n"); };
  for (float v : {1.1f, 2.0f, 2.94f, 3.3f, 3.76f, 5.0f, 6.94f}) { char t[64]; std::snprintf(t, sizeof t, "ligne droite, capsule à %.2f m/s", v); mesurer(t, [&](Essai& x) { for (int i = 0; i < 1200; ++i) x.pas(DT, {v, 0}, i < 40 ? -1 : v); x.glissements.erase(x.glissements.begin(), x.glissements.begin() + std::ptrdiff_t(std::min<size_t>(4, x.glissements.size()))); }); }
  mesurer("départs, virages, arrêts, racine des clips", [&](Essai& x) { uint32_t h = 7; for (int k = 0; k < 60; ++k) { h = h * 1664525u + 1013904223u; const float v[] = {0, 1.1f, 2.94f, 3.76f, 6.94f}; const float vit = v[(h >> 10) % 5], ang = float(int((h >> 16) % 9) - 4) * 45; x.pas(DT, {vit, ang}, -1); for (int i = 0; i < 70; ++i) x.pas(DT, {vit, 0}, -1); } });

  std::vector<int> actions; for (size_t i = 0; i < c.B.clips.size(); ++i) if (c.B.clips[i].couche != Couche::Locomotion) actions.push_back(int(i));
  if (actions.empty()) return 0;
  for (bool l : {false, true}) { Essai x(c, true, l); std::vector<float> coupes; uint32_t h = 3; int n = 0;   // actions demandées et relâchées pendant les fondus des précédentes
    for (int k = 0; k < 400; ++k) { h = h * 1664525u + 1013904223u; const int avant = x.g.corps().coupes + x.g.haut().coupes; if (h >> 20 & 1) x.g.demander(actions[(h >> 8) % actions.size()]); else { x.g.relacherHaut(); x.g.relacherCorps(); }
      const bool coupe = x.g.corps().coupes + x.g.haut().coupes > avant; for (int i = 0; i < 3 + int(h >> 24 & 7); ++i) { x.pas(DT, {0, 0}, -1); if (i == 0 && coupe) { coupes.push_back(x.sauts.back() * DT); ++n; } } }
    std::printf("fondus interrompus, %s : %d cas, saut en une image médiane %.0f, 95 %% %.0f, pire %.0f mm\n", l ? "avec lissage" : "sans lissage", n, quantile(coupes, 0.5f) * 1000, quantile(coupes, 0.95f) * 1000, quantile(coupes, 1) * 1000); }
}

// g1_cuire_soldats : exports de Warender Studio + clips recalés → personnages du jeu (.wrpm) et mouvements (.wrmv).
//   g1_cuire_soldats --commandes <recettes.json> <donnees>                                  options du Studio, une ligne par modèle
//   g1_cuire_soldats <recettes.json> <donnees> <exports> <squelette.glb> <clips.json> <anim.bin> <sortie> [--pes <clips_jeu.json> <anim_clips.bin>] [--mgs2 <mgs2_clips.json> <mgs2_anim.bin>] [--franchir …] [--cac …] [--vehicules …] [--graw <graw.bin>]
//   … --origine : écrit dans <sortie> les mêmes personnages dans les vêtements du Studio, sans casque ni équipement ni teinte (pas de mouvements)
//   g1_cuire_soldats --passages <mouvements.wrmv> <clips_jeu.json> <anim_clips.bin> : ajoute seulement les départs et les arrêts
//   g1_cuire_soldats --ajouter <mouvements.wrmv> <clips.json> <anim.bin> : ajoute ou remplace les clips sortis de wr_wd2_clips
// Pour chaque modèle : 174 os ramenés à 20 (os_fc_pes.csv, plus proche ancêtre), corps remis dans la pose de repos du squelette des clips,
// doigts articulés (deux phalanges, pliés à l'affichage selon la situation), visage composé (peau, carnation calée au cou, sourcils, barbe, implantation), habits teints, casque et équipement construits, 3 niveaux de détail.
#include <bimg/bimg.h>
#include <bimg/decode.h>
#include <bimg/encode.h>
#include <bx/allocator.h>
#include <bx/error.h>
#include <nlohmann/json.hpp>
#include <wr/wr_graw.hpp>
#include <wr/wr_soldats.hpp>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <sstream>
#include <thread>

using namespace wr::anim; using nlohmann::json; namespace fs = std::filesystem;
using Octets = std::vector<uint8_t>;
static bx::DefaultAllocator s_alloc;
static Octets lire(const fs::path& p) { std::ifstream f(p, std::ios::binary); if (!f) throw std::runtime_error("illisible : " + p.string()); return Octets(std::istreambuf_iterator<char>(f), {}); }
static json lireJson(const fs::path& p) { const Octets o = lire(p); return json::parse(o.begin(), o.end()); }
static void ecrire(const fs::path& p, const Octets& o) { std::ofstream f(p, std::ios::binary); f.write(reinterpret_cast<const char*>(o.data()), std::streamsize(o.size())); if (!f) throw std::runtime_error("écriture impossible : " + p.string()); }

// ------------------------------------------------------------------------------------------------ images
struct Image { int l = 0, h = 0; Octets px; bool ok() const { return l > 0; }
  std::array<float, 4> lit(float u, float v) const {   // bilinéaire, bords tenus
    const float x = std::clamp(u, 0.f, 1.f) * float(l) - 0.5f, y = std::clamp(v, 0.f, 1.f) * float(h) - 0.5f; const int i = int(std::floor(x)), j = int(std::floor(y)); const float a = x - float(i), b = y - float(j); std::array<float, 4> r{};
    for (int q = 0; q < 4; ++q) { const int X = std::clamp(i + (q & 1), 0, l - 1), Y = std::clamp(j + (q >> 1), 0, h - 1); const float w = (q & 1 ? a : 1 - a) * (q >> 1 ? b : 1 - b); const uint8_t* p = &px[size_t(Y * l + X) * 4]; for (size_t k = 0; k < 4; ++k) r[k] += w * float(p[k]) / 255; } return r; } };
static Image image(const fs::path& p) {
  const Octets o = lire(p); bx::Error err; bimg::ImageContainer* c = bimg::imageParse(&s_alloc, o.data(), uint32_t(o.size()), bimg::TextureFormat::Count, &err); if (!c) throw std::runtime_error("image illisible : " + p.string());
  bimg::ImageMip m; if (!bimg::imageGetRawData(*c, 0, 0, c->m_data, c->m_size, m)) throw std::runtime_error("image illisible : " + p.string());
  Image r; r.l = int(m.m_width); r.h = int(m.m_height); r.px.resize(size_t(r.l * r.h) * 4); bimg::imageDecodeToRgba8(&s_alloc, r.px.data(), m.m_data, m.m_width, m.m_height, m.m_width * 4, m.m_format); bimg::imageFree(c); return r;
}
static float lin(float x) { return std::pow(std::max(0.f, x), 2.2f); }
static float srgb(float x) { return std::pow(std::max(0.f, x), 1 / 2.2f); }
using Rgb = std::array<float, 3>;
static Rgb teinte(const std::string& s) { const unsigned v = unsigned(std::stoul(s.substr(1), nullptr, 16)); return {lin(float(v >> 16 & 255) / 255), lin(float(v >> 8 & 255) / 255), lin(float(v & 255) / 255)}; }
static uint32_t rgb8(const std::string& s) { return uint32_t(std::stoul(s.substr(1), nullptr, 16)); }
constexpr int T = 2048;
struct Atlas { Octets c = Octets(size_t(T) * T * 4, 255), n = Octets(size_t(T) * T * 4, 128);
  template <class F> void remplir(int x0, int y0, int l, int h, F f) { for (int y = 0; y < h; ++y) for (int x = 0; x < l; ++x) { Rgb a{1, 1, 1}; float nx = 0, ny = 0; f((float(x) + 0.5f) / float(l), (float(y) + 0.5f) / float(h), a, nx, ny); uint8_t* o = &c[size_t((y0 + y) * T + x0 + x) * 4]; for (size_t k = 0; k < 3; ++k) o[k] = uint8_t(std::lround(std::clamp(srgb(a[k]), 0.f, 1.f) * 255));
      uint8_t* q = &n[size_t((y0 + y) * T + x0 + x) * 4]; q[0] = uint8_t(std::lround(std::clamp(nx * 0.5f + 0.5f, 0.f, 1.f) * 255)); q[1] = uint8_t(std::lround(std::clamp(ny * 0.5f + 0.5f, 0.f, 1.f) * 255)); } } };
static Octets compresser(Octets px, bimg::TextureFormat::Enum f) {   // tous les niveaux jusqu'à 1 × 1
  Octets r; bx::Error e;
  for (int t = T;; t /= 2) { const int b = std::max(4, t); Octets s = px; if (t < 4) { s.resize(size_t(b * b) * 4); for (int y = 0; y < b; ++y) for (int x = 0; x < b; ++x) std::memcpy(&s[size_t(y * b + x) * 4], &px[size_t(std::min(y, t - 1) * t + std::min(x, t - 1)) * 4], 4); }
    Octets o(bimg::imageGetSize(nullptr, uint16_t(b), uint16_t(b), 1, false, false, 1, f)); bimg::imageEncodeFromRgba8(&s_alloc, o.data(), s.data(), uint32_t(b), uint32_t(b), 1, f, bimg::Quality::Fastest, &e); if (!e.isOk()) throw std::runtime_error("compression de texture"); r.insert(r.end(), o.begin(), o.end()); if (t == 1) return r;
    const int d = t / 2; Octets q(size_t(d * d) * 4); for (int y = 0; y < d; ++y) for (int x = 0; x < d; ++x) for (size_t k = 0; k < 4; ++k) { const auto P = [&](int i, int j) { return int(px[size_t(j * t + i) * 4 + k]); }; q[size_t(y * d + x) * 4 + k] = uint8_t((P(2 * x, 2 * y) + P(2 * x + 1, 2 * y) + P(2 * x, 2 * y + 1) + P(2 * x + 1, 2 * y + 1) + 2) / 4); } px = std::move(q); }
}

// ------------------------------------------------------------------------------------------------ glb du Studio
struct Piece { std::string nom; std::vector<Point> p, n; std::vector<std::array<float, 2>> uv; std::vector<std::array<uint16_t, 4>> os; std::vector<std::array<float, 4>> w; std::vector<uint32_t> i; };
struct Corps { std::vector<std::string> os; std::vector<int> parent; std::vector<Point> pos; std::vector<Piece> P; int rang(const std::string& n) const { for (size_t i = 0; i < os.size(); ++i) if (os[i] == n) return int(i); throw std::runtime_error("os absent : " + n); } };
static Corps lireGlb(const fs::path& f) {
  const Octets o = lire(f); uint32_t n = 0; if (o.size() < 28 || std::memcmp(o.data(), "glTF", 4)) throw std::runtime_error("glb attendu : " + f.string()); std::memcpy(&n, &o[12], 4); const json J = json::parse(o.begin() + 20, o.begin() + 20 + n); const uint8_t* B = o.data() + 28 + n;
  const auto acc = [&](int a, auto f2) { const json &A = J["accessors"][size_t(a)], &V = J["bufferViews"][A["bufferView"].get<size_t>()]; const int ct = A["componentType"]; const std::string ty = A["type"]; const size_t nc = ty == "SCALAR" ? 1 : ty == "VEC2" ? 2 : ty == "VEC3" ? 3 : ty == "VEC4" ? 4 : 16, tc = ct == 5126 || ct == 5125 ? 4 : ct == 5123 ? 2 : 1;
    const size_t base = V.value("byteOffset", size_t(0)) + A.value("byteOffset", size_t(0)), pas = V.value("byteStride", nc * tc), N = A["count"]; if (28 + n + base + (N ? (N - 1) * pas + nc * tc : 0) > o.size()) throw std::runtime_error("glb tronqué : " + f.string());
    for (size_t k = 0; k < N; ++k) { double v[16]{}; for (size_t c = 0; c < nc; ++c) { const uint8_t* q = B + base + k * pas + c * tc; if (ct == 5126) { float x; std::memcpy(&x, q, 4); v[c] = x; } else if (ct == 5125) { uint32_t x; std::memcpy(&x, q, 4); v[c] = x; } else if (ct == 5123) { uint16_t x; std::memcpy(&x, q, 2); v[c] = x; } else v[c] = *q; } f2(v); } };
  Corps r; const json& S = J["skins"][0]; std::map<int, int> rang; for (const json& j : S["joints"]) { rang[j.get<int>()] = int(r.os.size()); r.os.push_back(J["nodes"][j.get<size_t>()]["name"]); } r.parent.assign(r.os.size(), -1);
  for (auto [nd, k] : rang) if (J["nodes"][size_t(nd)].contains("children")) for (const json& e : J["nodes"][size_t(nd)]["children"]) if (rang.count(e.get<int>())) r.parent[size_t(rang[e.get<int>()])] = k;
  acc(S["inverseBindMatrices"], [&](const double* m) { double p[3]; for (int k = 0; k < 3; ++k) p[k] = -(m[k * 4] * m[12] + m[k * 4 + 1] * m[13] + m[k * 4 + 2] * m[14]); r.pos.push_back({float(p[0]), float(p[1]), float(p[2])}); });
  for (const json& M : J["meshes"]) for (const json& p : M["primitives"]) { Piece x; x.nom = M.value("name", ""); const json& a = p["attributes"];
    acc(a["POSITION"], [&](const double* v) { x.p.push_back({float(v[0]), float(v[1]), float(v[2])}); }); acc(a["NORMAL"], [&](const double* v) { x.n.push_back({float(v[0]), float(v[1]), float(v[2])}); }); acc(a["TEXCOORD_0"], [&](const double* v) { x.uv.push_back({float(v[0]), float(v[1])}); });
    acc(a["JOINTS_0"], [&](const double* v) { x.os.push_back({uint16_t(v[0]), uint16_t(v[1]), uint16_t(v[2]), uint16_t(v[3])}); }); acc(a["WEIGHTS_0"], [&](const double* v) { x.w.push_back({float(v[0]), float(v[1]), float(v[2]), float(v[3])}); }); acc(p["indices"], [&](const double* v) { x.i.push_back(uint32_t(v[0])); }); r.P.push_back(std::move(x)); }
  return r;
}
static bool debut(const std::string& s, const char* p) { return s.rfind(p, 0) == 0; }

// ------------------------------------------------------------------------------------------------ de 174 os à 20
struct Recalage { std::array<Quat, NB_OS> C; std::array<Point, NB_OS> fc; std::vector<int> vers; Modele m; std::vector<int> phal; };   // phal : phalange de chaque os du Studio, −1 sinon
static Recalage recaler(const Corps& c, const Armature& A, const fs::path& csv) {
  static const char* const FC[NB_OS] = {"Hips", "Hips", "LeftUpLeg", "LeftLeg", "LeftFoot", "RightUpLeg", "RightLeg", "RightFoot", "Spine", "Spine2", "Neck", "Head", "LeftShoulder", "LeftArm", "LeftForeArm", "LeftHand", "RightShoulder", "RightArm", "RightForeArm", "RightHand"};
  static const char* const PES[NB_OS] = {"sk_root_hip", "dsk_hip", "sk_thigh_l", "sk_leg_l", "sk_foot_l", "sk_thigh_r", "sk_leg_r", "sk_foot_r", "sk_belly", "sk_chest", "sk_neck", "sk_head", "sk_shoulder_l", "sk_upperarm_l", "sk_forearm_l", "sk_hand_l", "sk_shoulder_r", "sk_upperarm_r", "sk_forearm_r", "sk_hand_r"};
  Recalage r; std::map<std::string, int> tab; { std::ifstream f(csv); std::string l; while (std::getline(f, l)) { if (l.empty() || l[0] == '#') continue; if (l.back() == '\r') l.pop_back(); const size_t s = l.find(';'); for (int k = 0; k < NB_OS; ++k) if (l.substr(s + 1) == PES[k]) tab[l.substr(0, s)] = k; } if (tab.empty()) throw std::runtime_error("os_fc_pes.csv illisible"); }
  for (size_t j = 0; j < c.os.size(); ++j) { int k = int(j); while (k >= 0 && !tab.count(c.os[size_t(k)])) k = c.parent[size_t(k)]; r.vers.push_back(k < 0 ? 0 : tab[c.os[size_t(k)]]); }
  PoseOs repos; repos.q = A.repos; repos.bassin = A.t[0]; const Monde R = deployer(A, repos); for (size_t b = 0; b < NB_OS; ++b) r.fc[b] = c.pos[size_t(c.rang(FC[b]))];
  static const int ENFANT[NB_OS] = {-1, -1, TIBIA_G, PIED_G, -1, TIBIA_D, PIED_D, -1, -1, -1, -1, -1, BRAS_G_, AVANT_BRAS_G, MAIN_G, -1, BRAS_D_, AVANT_BRAS_D, MAIN_D, -1};
  for (size_t b = 0; b < NB_OS; ++b) if (ENFANT[b] >= 0) { const size_t e = size_t(ENFANT[b]); r.C[b] = arc(r.fc[e] - r.fc[b], R.p[e] - R.p[b]); }   // membres : plus petite rotation vers la pose de repos des clips
  r.C[MAIN_G] = r.C[AVANT_BRAS_G]; r.C[MAIN_D] = r.C[AVANT_BRAS_D];
  Modele& m = r.m; m.a = A; Monde P; P.q = R.q; P.p[0] = r.fc[0]; m.a.t[0] = r.fc[0]; for (size_t b = 1; b < NB_OS; ++b) { const size_t p = size_t(A.parent[b]); const Point d = tourner(r.C[p], r.fc[b] - r.fc[p]); P.p[b] = P.p[p] + d; m.a.t[b] = tourner(inverse(R.q[p]), d); }
  m.repos = P; const auto jambe = [](const Monde& w) { return norme(w.p[TIBIA_G] - w.p[CUISSE_G]) + norme(w.p[PIED_G] - w.p[TIBIA_G]); }; m.echelle = jambe(P) / jambe(R); m.cheville = r.fc[PIED_G].y; m.chevilleRef = R.p[PIED_G].y;
  // doigts : pivots et axes de flexion MESURÉS sur le squelette du corps ; le doigt au repos est déjà un peu plié, il donne le sens
  r.phal.assign(c.os.size(), -1); static const char* const DOIGTS[5] = {"Thumb", "Index", "Middle", "Ring", "Pinky"};
  for (int g = 0; g < 2; ++g) { const std::string s = g ? "RightHand" : "LeftHand"; const size_t b = g ? MAIN_D : MAIN_G; const auto P_ = [&](const std::string& n) { return c.pos[size_t(c.rang(s + n))]; }; const auto auRepos = [&](Point o) { return P.p[b] + tourner(r.C[b], o - r.fc[b]); };
    const Point petit = unite(P_("Pinky1") - P_("Index1")), av = unite(P_("Middle1") - P_("")), bout = unite(P_("Middle2") - P_("Middle1")); const Point axe = petit * (dot(croix(av, bout), petit) >= 0 ? 1.f : -1.f), paume = unite(croix(axe, av));
    const Point po = unite(P_("Thumb2") - P_("Thumb1")), poPlie = unite(croix(po, unite(petit + paume * 0.35f))), poOpp = unite(croix(po, paume));
    for (int d = 0; d < 5; ++d) for (int k = 0; k < 2; ++k) { const std::string n = std::string(DOIGTS[d]) + char('1' + k); const Point dir = unite(P_(std::string(DOIGTS[d]) + "2") - P_(std::string(DOIGTS[d]) + "1")), propre = unite(axe - dir * dot(axe, dir));   // chaque doigt plie dans son plan : l'index écarté ne part pas de travers
      m.doigts[size_t(g * 10 + d * 2 + k)] = {auRepos(P_(n)), tourner(r.C[b], d ? propre : poPlie), d || k ? Point{} : tourner(r.C[b], poOpp)}; r.phal[size_t(c.rang(s + n))] = osDoigt(g, d, k); } }
  return r;
}
struct Zone { float x, y, l, h; uint32_t rgb = 0xffffff; };                    // rectangle d'atlas, en texels
static SommetPerso sommet(const Recalage& r, Point p, Point n, const std::array<uint16_t, 4>& os, const std::array<float, 4>& w) {
  Point q{}, m{}; std::array<float, NB_MATRICES> pb{};
  for (size_t k = 0; k < 4; ++k) { if (w[k] <= 0) continue; const size_t j = os[k], b = size_t(r.vers[j]); q = q + (r.m.repos.p[b] + tourner(r.C[b], p - r.fc[b])) * w[k]; m = m + tourner(r.C[b], n) * w[k]; pb[r.phal[j] < 0 ? b : size_t(r.phal[j])] += w[k]; }
  for (int g = 0; g < 2; ++g) torsader(pb, q, r.m.repos, g);
  SommetPerso s{}; s.p[0] = q.x; s.p[1] = q.y; s.p[2] = q.z; m = unite(m); for (int k = 0; k < 3; ++k) s.n[k] = int8_t(std::lround((k == 0 ? m.x : k == 1 ? m.y : m.z) * 127));
  float tot = 0; std::array<int, 4> qui{}; std::array<float, 4> pw{}; for (size_t k = 0; k < 4; ++k) { const size_t b = size_t(std::max_element(pb.begin(), pb.end()) - pb.begin()); qui[k] = int(b); pw[k] = pb[b]; tot += pb[b]; pb[b] = 0; }
  int reste = 255; for (size_t k = 3; k > 0; --k) { s.poids[k] = uint8_t(std::lround(pw[k] / std::max(1e-6f, tot) * 255)); s.os[k] = uint8_t(qui[k]); reste -= s.poids[k]; } s.poids[0] = uint8_t(reste); s.os[0] = uint8_t(qui[0]); s.c[0] = s.c[1] = s.c[2] = 255; return s;
}

// Regroupement de sommets par cellules : dernier niveau de détail.
static Maillage simplifier(const Maillage& m, float pas) {
  std::map<std::array<int, 4>, uint32_t> g; std::vector<uint32_t> v(m.s.size()); std::vector<std::array<float, 4>> som; Maillage r;
  for (size_t i = 0; i < m.s.size(); ++i) { const SommetPerso& s = m.s[i]; const float p = s.os[0] >= OS_DOIGTS ? pas * 0.5f : s.os[0] == CRANE || s.os[0] == MAIN_G || s.os[0] == MAIN_D ? pas * 0.75f : pas; const std::array<int, 4> k = {int(std::floor(s.p[0] / p)), int(std::floor(s.p[1] / p)), int(std::floor(s.p[2] / p)), int(s.os[0]) * 64 + int(s.uv[0] * 4) + 8 * int(s.uv[1] * 4)};
    const auto [it, neuf] = g.emplace(k, uint32_t(r.s.size())); if (neuf) { r.s.push_back(s); som.push_back({}); } v[i] = it->second; auto& a = som[it->second]; for (size_t c = 0; c < 3; ++c) a[c] += s.p[c]; a[3] += 1; }
  for (size_t i = 0; i < r.s.size(); ++i) for (size_t c = 0; c < 3; ++c) r.s[i].p[c] = som[i][c] / som[i][3];
  for (size_t t = 0; t + 2 < m.i.size(); t += 3) { const uint32_t a = v[m.i[t]], b = v[m.i[t + 1]], c = v[m.i[t + 2]]; if (a != b && b != c && a != c) { r.i.insert(r.i.end(), {a, b, c}); } } return r;
}

// ------------------------------------------------------------------------------------------------ équipement, construit autour du corps debout du Studio
static Maillage equiper(const Corps& c, const json& R, const Recalage& r) {
  Forme f; f.uv[0] = 1900.f / T; f.uv[1] = 1900.f / T; const auto T_ = [&](const char* k) { return R.value(k, std::string()); };
  Point bas{1e9f, 1e9f, 1e9f}, haut{-1e9f, -1e9f, -1e9f}; const float cou = c.pos[size_t(c.rang("Head"))].y; std::vector<const Piece*> tenue; for (const Piece& p : c.P) { if (debut(p.nom, "basehead")) for (Point q : p.p) if (q.y > cou + 0.09f) { bas = {std::min(bas.x, q.x), std::min(bas.y, q.y), std::min(bas.z, q.z)}; haut = {std::max(haut.x, q.x), std::max(haut.y, q.y), std::max(haut.z, q.z)}; } if (p.nom == "vetements") tenue.push_back(&p); }
  const std::string casque = T_("casque"); const uint32_t cc = casque.empty() ? 0 : rgb8(T_("casque_teinte"));
  // Le contour du crâne est pris au-dessus des oreilles : demi-largeur et demi-longueur + 1,5 cm
  float lx = 0, z0 = 1e9f, z1 = -1e9f; for (const Piece& p : c.P) if (debut(p.nom, "basehead")) for (Point q : p.p) if (q.y > haut.y - 0.085f) { lx = std::max(lx, std::fabs(q.x)); z0 = std::min(z0, q.z); z1 = std::max(z1, q.z); }
  const float rx = lx + 0.016f, rz = (z1 - z0) / 2 + 0.018f, S = haut.y; const Point o{0, S, (z0 + z1) / 2}; f.os = CRANE; f.rgb = cc; const auto coque = [&](float sommet, float bord, float evase, float avantH, float nuque, int k) {   // coque dont le bord descend plus ou moins selon l'angle
    const int n = 7; const auto P = [&](int i, int j) { const float a = 6.2831853f * float(i) / float(k), t = float(j) / float(n), av = std::sin(a), cote = std::fabs(std::cos(a)); const float hb = bord + (av > 0 ? avantH * av : nuque * -av), y = sommet - (sommet + hb) * (1 - std::cos(t * 1.5707963f)), q = std::sin(t * 1.5707963f), ev = 1 + evase * std::pow(t, 6.f) * (av > 0 ? 0.8f + 0.2f * cote : 1.f); return o + Point{std::cos(a) * rx * q * ev, y, av * rz * q * ev}; };
    for (int j = 0; j < n; ++j) for (int i = 0; i < k; ++i) { const Point a = P(i, j), b = P(i + 1, j), d = P(i, j + 1), e = P(i + 1, j + 1); const auto N = [&](Point q) { return unite(Point{(q.x - o.x) / rx, (q.y - o.y + 0.08f) / 0.11f, (q.z - o.z) / rz}); }; if (j) f.triangle(a, b, e, N(a), N(b), N(e)); f.triangle(a, e, d, N(a), N(e), N(d)); } };
  if (casque == "ssh40") coque(0.03f, 0.085f, 0.09f, -0.02f, 0.03f, 28); else if (casque == "m1") coque(0.035f, 0.08f, 0.07f, -0.015f, 0.02f, 28);
  else if (casque == "m35") { coque(0.028f, 0.095f, 0.16f, -0.045f, 0.045f, 32); f.boite(o + Point{0, -0.052f, rz * 1.05f}, {rx * 0.62f, 0.004f, 0.022f}, autour({1, 0, 0}, 0.25f), 0.012f); }
  else if (casque == "casquette") { coque(0.012f, 0.05f, 0.02f, -0.005f, 0.f, 24); f.boite(o + Point{0, -0.05f, rz + 0.028f}, {rx * 0.72f, 0.004f, 0.036f}, autour({1, 0, 0}, 0.22f), 0.025f); }
  else if (casque == "beret") { coque(0.008f, 0.035f, 0, -0.005f, 0.f, 24); f.tour(o + Point{0.018f, -0.004f, 0}, {{0.f, 0.028f}, {0.09f, 0.022f}, {0.128f, 0.f}, {0.1f, -0.022f}}, 24); }
  else if (casque == "feutre") { f.tour(o, {{0.f, 0.03f}, {rx * 0.7f, 0.045f}, {rx * 0.95f, 0.02f}, {rx * 1.03f, -0.05f}, {rx * 1.62f, -0.044f}, {rx * 1.6f, -0.05f}, {rx, -0.058f}}, 28, 1, rz / rx); f.rgb = 0x151414; f.tour(o, {{rx * 1.03f, -0.025f}, {rx * 1.05f, -0.048f}}, 28, 1, rz / rx); }
  if (!casque.empty() && casque != "casquette" && casque != "beret" && casque != "feutre") { f.rgb = 0x2a2018; for (float s : {-1.f, 1.f}) f.tube(o + Point{s * rx * 0.97f, -0.075f, 0.01f}, {s * 0.03f, bas.y - 0.045f, 0.07f}, 0.005f, 0.005f, 5); f.boite({0, bas.y - 0.048f, 0.072f}, {0.032f, 0.005f, 0.006f}); }
  // Ceinturon et brelage : contour de la tenue mesuré à la hauteur voulue
  const auto contour = [&](float y, float a, float ep) { const Point d{std::cos(a), 0, std::sin(a)}; float m = 0.1f; for (const Piece* p : tenue) for (Point q : p->p) if (std::fabs(q.y - y) < 0.04f && std::fabs(q.x) < 0.26f && q.x * d.x + q.z * d.z > 0.97f * std::hypot(q.x, q.z)) m = std::max(m, std::hypot(q.x, q.z)); return Point{d.x * (m + ep), y, d.z * (m + ep)}; };
  if (!T_("cuir").empty() && !tenue.empty()) { const uint32_t cuir = rgb8(T_("cuir")); const float y = c.pos[size_t(c.rang("Spine"))].y + 0.005f; const int k = 28; f.os = VENTRE; f.rgb = cuir; std::vector<Point> t; for (int i = 0; i < k; ++i) t.push_back(contour(y, 6.2831853f * float(i) / k, 0.008f));
    for (int i = 0; i < k; ++i) { const Point a = t[size_t(i)], b = t[size_t((i + 1) % k)], h{0, 0.024f, 0}, na = unite({a.x, 0, a.z}), nb = unite({b.x, 0, b.z}); f.triangle(a - h, b + h, b - h, na, nb, nb); f.triangle(a - h, a + h, b + h, na, na, nb); }
    const float av = contour(y, 1.5707963f, 0.012f).z; f.rgb = 0x8a7c55; f.boite({0, y, av}, {0.024f, 0.02f, 0.004f}); f.rgb = cuir; const bool brelage = casque == "m35" || casque == "m1" || casque == "ssh40";
    for (float s : {-1.f, 1.f}) for (int i = 0; i < 2; ++i) { const float a = 1.5707963f - s * (0.42f + 0.42f * float(i)); const Point p = contour(y, a, 0.026f); f.boite(p + Point{0, -0.012f, 0}, {0.032f, 0.042f, 0.018f}, autour({0, 1, 0}, 1.5707963f - a), 0.006f); }
    if (brelage) { f.os = POITRINE; for (float s : {-1.f, 1.f}) { Point p0{}; const float ye = c.pos[size_t(c.rang(s > 0 ? "LeftArm" : "RightArm"))].y; const float x = 0.085f * s; const auto surface = [&](float h, bool dv) { float z = 0; for (const Piece* p : tenue) for (Point q : p->p) if (std::fabs(q.y - h) < 0.03f && std::fabs(q.x - x) < 0.03f) z = dv ? std::max(z, q.z) : std::min(z, q.z); return Point{x, h, z + (dv ? 0.006f : -0.006f)}; };
        float ys = 0; for (const Piece* p : tenue) for (Point q : p->p) if (std::fabs(q.x - x) < 0.02f) ys = std::max(ys, q.y); std::vector<Point> l; for (int i = 0; i <= 5; ++i) l.push_back(surface(y + (ye + 0.0f - y) * float(i) / 5, true)); l.push_back({x, ys + 0.004f, -0.02f}); for (int i = 5; i >= 0; --i) l.push_back(surface(y + (ye - y) * float(i) / 5, false)); (void)p0;
        for (size_t i = 0; i + 1 < l.size(); ++i) { const Point a = l[i], b = l[i + 1], h{0.014f, 0, 0}, n = unite(croix({1, 0, 0}, b - a) * -1.f); f.triangle(a - h, b + h, b - h, n, n, n); f.triangle(a - h, a + h, b + h, n, n, n); } } }
    const std::string sac = T_("sac"); const float dos = -contour(y + 0.28f, -1.5707963f, 0).z; f.rgb = 0x6b6243;
    if (sac == "sidor") { f.os = POITRINE; f.boite({0, y + 0.27f, -dos - 0.075f}, {0.15f, 0.17f, 0.08f}, {}, 0.055f); f.tour({0, y + 0.44f, -dos - 0.07f}, {{0.f, 0.055f}, {0.04f, 0.04f}, {0.09f, 0.f}}, 12, 1.3f, 0.75f); }
    if (sac == "musette") { f.os = VENTRE; const Point p = contour(y, -1.5707963f + 0.55f, 0.05f); f.boite(p + Point{0, -0.07f, 0}, {0.11f, 0.085f, 0.04f}, autour({0, 1, 0}, 0.5f), 0.02f); f.rgb = 0x3d4238; const Point g = contour(y, -1.5707963f - 0.7f, 0.05f); f.tube(g + Point{0, -0.15f, 0}, g + Point{0, 0.01f, 0}, 0.05f, 0.05f, 12, 0.8f); } }
  // Brassard à la couleur du camp, au-dessus du coude gauche : le repère de faction du jeu
  if (!T_("cuir").empty() && !tenue.empty()) { const Point a = c.pos[size_t(c.rang("LeftArm"))], b = c.pos[size_t(c.rang("LeftForeArm"))], d = unite(b - a), m = a + (b - a) * 0.5f; float rmax = 0.045f; for (const Piece* p : tenue) for (size_t i = 0; i < p->p.size(); ++i) { const Point q = p->p[i]; const float h = dot(q - m, d); if (std::fabs(h) < 0.045f && r.vers[p->os[i][0]] == BRAS_G_ && p->w[i][0] > 0.4f) rmax = std::max(rmax, std::min(0.095f, norme(q - m - d * h))); } f.os = BRAS_G_; f.rgb = 0xffffff; f.teinte = 255; f.tube(m - d * 0.04f, m + d * 0.04f, rmax + 0.004f, rmax + 0.004f, 16); f.teinte = 0; }
  // du corps debout du Studio à la pose de repos des clips
  for (SommetPerso& s : f.m.s) { const size_t b = s.os[0]; const Point p = r.m.repos.p[b] + tourner(r.C[b], Point{s.p[0], s.p[1], s.p[2]} - r.fc[b]), n = tourner(r.C[b], Point{float(s.n[0]), float(s.n[1]), float(s.n[2])}); s.p[0] = p.x; s.p[1] = p.y; s.p[2] = p.z; s.n[0] = int8_t(n.x); s.n[1] = int8_t(n.y); s.n[2] = int8_t(n.z); }
  return std::move(f.m);
}

// Le tissu de dessous (tuile 3), et le pantalon sous un manteau (tuile 1), rentrent là où une veste (tuile 0) les couvre : sinon ils la percent.
static void rentrer(Piece& p, int tuiles) {
  const auto t = [&](size_t i) { return std::clamp(int(p.uv[i][0] * float(tuiles)), 0, tuiles - 1); }; const auto cle = [](Point q) { return std::array<int, 3>{int(std::floor(q.x / 0.04f)), int(std::floor(q.y / 0.04f)), int(std::floor(q.z / 0.04f))}; };
  std::map<std::array<int, 3>, std::vector<Point>> g; for (size_t i = 0; i < p.p.size(); ++i) if (t(i) == 0) g[cle(p.p[i])].push_back(p.p[i]);
  // un triangle du dessous entièrement couvert (veste devant chaque sommet, à moins de 9 cm le long de sa normale) est retiré
  std::vector<char> couvert(p.p.size(), 0); for (size_t i = 0; i < p.p.size(); ++i) if (t(i) == 3) { const auto k = cle(p.p[i]); for (int n = 0; n < 343 && !couvert[i]; ++n) { const auto it = g.find({k[0] + n % 7 - 3, k[1] + n / 7 % 7 - 3, k[2] + n / 49 - 3}); if (it != g.end()) for (Point q : it->second) { const Point d = q - p.p[i]; const float h = dot(d, p.n[i]); if (h > -0.012f && h < 0.09f && norme(d - p.n[i] * h) < 0.035f) couvert[i] = 1; } } }
  std::vector<uint32_t> r; for (size_t k = 0; k + 2 < p.i.size(); k += 3) if (!(couvert[p.i[k]] && couvert[p.i[k + 1]] && couvert[p.i[k + 2]])) r.insert(r.end(), {p.i[k], p.i[k + 1], p.i[k + 2]}); p.i = std::move(r);
  for (size_t i = 0; i < p.p.size(); ++i) { if (t(i) != 3 && t(i) != 1) continue; const auto k = cle(p.p[i]); float d = 0.04f; for (int n = 0; n < 27; ++n) { const auto it = g.find({k[0] + n % 3 - 1, k[1] + n / 3 % 3 - 1, k[2] + n / 9 - 1}); if (it != g.end()) for (Point q : it->second) d = std::min(d, norme(q - p.p[i])); }
    p.p[i] = p.p[i] - p.n[i] * (0.016f * std::min(1.f, (0.04f - d) / 0.02f)); }
}

static Modele cuire(const json& R, const fs::path& D, const fs::path& E, const Armature& A) {
  const std::string nom = R["nom"]; const auto T_ = [&](const char* k, const char* d = "") { return R.value(k, std::string(d)); }; Corps corps[2] = {lireGlb(E / (nom + ".lod1.glb")), lireGlb(E / (nom + ".lod2.glb"))};
  Recalage r = recaler(corps[0], A, D / "fc26" / "os_fc_pes.csv"); Modele m = r.m; m.nom = nom;
  const Image pc = image(E / (nom + ".peau_corps.couleur.png")), pn = image(E / (nom + ".peau_corps.normale.png")), vc = image(E / (nom + ".vetements.couleur.png")), vn = image(E / (nom + ".vetements.normale.png")); const int tuiles = std::max(1, vc.l / vc.h);
  if (tuiles > 1) for (Corps& c : corps) for (Piece& p : c.P) if (p.nom == "vetements") rentrer(p, tuiles);
  // ---- atlas
  Atlas a; const Zone TETE_{0, 0, 1024, 1024}, PEAU{1024, 1536, 512, 512}, OEIL{1536, 1536, 256, 256}, TUILE[4] = {{1024, 0, 1024, 1024}, {0, 1024, 1024, 1024}, {1024, 1024, 512, 512}, {1536, 1024, 512, 512}};
  { const fs::path P = D / "createur" / "peau_couches"; const Image base = image(P / ("skin_base_" + std::to_string(R.value("ton", 2)) + "_color.dds")), masque = image(P / "skin_recolor_mask.dds"), nrm = image(P / "skin_none_normal.dds"), var = image(P / "skin_variation_1_color.dds");
    const json rs = lireJson(D / "createur" / "sourcils" / "sourcils_rects.json")["sourcils"][T_("sourcils", "10501")]; const Image so = image(D / "createur" / "sourcils" / rs["texture"].get<std::string>()); const float e = rs.value("espace", 1024.f), sx = rs["x"].get<float>() / e, sy = rs["y_haut"].get<float>() / e, sl = rs["l"].get<float>() / e, sh = rs["h"].get<float>() / e;
    Image ba; float bx0 = 0, by0 = 0, bl = 1, bh = 1; if (!T_("barbe").empty()) { const json J = lireJson(D / "fc26" / "pilosite" / "decalques_rects.json"); for (const auto& [k, v] : J.items()) if (v.is_object() && v.contains(T_("barbe")) && v[T_("barbe")].is_object() && v[T_("barbe")].contains("x")) { const json& q = v[T_("barbe")]; const float s = q.value("espace", 1024.f); bx0 = q["x"].get<float>() / s; by0 = q.value("y_haut", 0.f) / s; bl = q.value("l", 0.f) / s; bh = q.value("h", 0.f) / s; }
      if (bl < 1) ba = image(D / "fc26" / "pilosite" / ("facialhair_" + T_("barbe")) / ("facialhair_" + T_("barbe") + "_color.dds")); else std::fprintf(stderr, "%s : rectangle de la barbe %s absent, ignorée\n", nom.c_str(), T_("barbe").c_str()); }
    Rgb gt{}, gc{}; int nb = 0; const Piece *t = nullptr, *co = nullptr; for (const Piece& p : corps[0].P) { if (debut(p.nom, "basehead")) t = &p; if (p.nom == "peau_corps") co = &p; } if (!t || !co) throw std::runtime_error(nom + " : tête ou corps absent");
    std::map<std::array<int, 3>, size_t> ix; for (size_t i = 0; i < co->p.size(); ++i) ix[{int(std::lround(co->p[i].x * 5e3f)), int(std::lround(co->p[i].y * 5e3f)), int(std::lround(co->p[i].z * 5e3f))}] = i;
    for (size_t i = 0; i < t->p.size(); ++i) { const auto q = ix.find({int(std::lround(t->p[i].x * 5e3f)), int(std::lround(t->p[i].y * 5e3f)), int(std::lround(t->p[i].z * 5e3f))}); if (q == ix.end()) continue; const auto x = base.lit(t->uv[i][0], t->uv[i][1]), y = pc.lit(co->uv[q->second][0], co->uv[q->second][1]); for (size_t k = 0; k < 3; ++k) { gt[k] += lin(x[k]); gc[k] += lin(y[k]); } ++nb; }
    Rgb gain{1, 1, 1}; if (nb > 3) for (size_t k = 0; k < 3; ++k) gain[k] = std::clamp(gc[k] / std::max(1e-4f, gt[k]), 0.4f, 1.8f); const Rgb poil = teinte(T_("cheveux", "#2a1f16"));
    a.remplir(0, 0, 1024, 1024, [&](float u, float v, Rgb& c, float& nx, float& ny) { const auto b = base.lit(u, v), k = masque.lit(u, v), w = var.lit(u, v), n = nrm.lit(u, v); for (size_t i = 0; i < 3; ++i) { c[i] = lin(b[i]) * (1 + (gain[i] - 1) * k[0]); c[i] += (lin(w[i]) - c[i]) * w[3] * 0.35f; }
      const float x = (u - sx) / sl, y = (v - sy) / sh; if (x >= 0 && x <= 1 && y >= 0 && y <= 1) { const float q = so.lit(x, y)[3] * 0.9f; for (size_t i = 0; i < 3; ++i) c[i] += (poil[i] - c[i]) * q; }
      if (ba.ok()) { const float bu = (u - bx0) / bl, bv = (v - by0) / bh; if (bu >= 0 && bu <= 1 && bv >= 0 && bv <= 1) { const auto q = ba.lit(bu, bv); for (size_t i = 0; i < 3; ++i) c[i] += (poil[i] * (0.5f + lin(q[1])) - c[i]) * q[3]; } } nx = n[0] * 2 - 1; ny = n[1] * 2 - 1; });
    a.remplir(1024, 1536, 512, 512, [&](float u, float v, Rgb& c, float& nx, float& ny) { const auto b = pc.lit(u * 0.5f, v), n = pn.lit(u * 0.5f, v); for (size_t i = 0; i < 3; ++i) c[i] = lin(b[i]); nx = n[0] * 2 - 1; ny = n[1] * 2 - 1; });
    const Image oe = image(D / "createur" / "yeux" / "eye_3_1_color.dds"); a.remplir(1536, 1536, 256, 256, [&](float u, float v, Rgb& c, float&, float&) { const auto b = oe.lit(u, v); for (size_t i = 0; i < 3; ++i) c[i] = lin(b[i]) * 0.8f; }); }
  static const char* const CLE[4] = {"veste", "bas", "chaussures", "dessous"};
  for (int t = 0; t < std::min(4, tuiles); ++t) { std::vector<float> L; for (int y = 0; y < vc.h; y += 8) for (int x = 0; x < vc.h; x += 8) { const uint8_t* p = &vc.px[size_t(y * vc.l + t * vc.h + x) * 4]; L.push_back(lin(p[0] / 255.f) * 0.3f + lin(p[1] / 255.f) * 0.59f + lin(p[2] / 255.f) * 0.11f); } std::nth_element(L.begin(), L.begin() + long(L.size() / 2), L.end());
    const float med = std::max(0.004f, L[L.size() / 2]); const Rgb c0 = teinte(T_(CLE[t], "#808080")); const bool dOrigine = !R.contains(CLE[t]);   // sans teinte demandée : la couleur du vêtement tel que le Studio le donne
    const Zone& z = TUILE[t]; const float u0 = float(t) / float(tuiles), du = 1 / float(tuiles), bord = 0.5f / float(vc.l);
    a.remplir(int(z.x), int(z.y), int(z.l), int(z.h), [&](float u, float v, Rgb& c, float& nx, float& ny) { const float x = std::clamp(u0 + u * du, u0 + bord, u0 + du - bord); const auto b = vc.lit(x, v), n = vn.lit(x, v); const float l = (lin(b[0]) * 0.3f + lin(b[1]) * 0.59f + lin(b[2]) * 0.11f + 0.006f) / (med + 0.006f), k = std::clamp(l, 0.45f, 1.5f);   // le relief du tissu est gardé, sa couleur remplacée
        for (size_t i = 0; i < 3; ++i) c[i] = dOrigine ? lin(b[i]) : c0[i] * k; nx = n[0] * 2 - 1; ny = n[1] * 2 - 1; }); }
  // ---- maillages
  const Maillage equip = equiper(corps[0], R, r); const bool cache = !T_("casque").empty(); const std::string jambiere = T_("jambiere"); std::array<float, 3> jb{1, 1, 1}; if (!jambiere.empty()) { const Rgb x = teinte(jambiere), y = teinte(T_("bas", "#808080")); for (size_t i = 0; i < 3; ++i) jb[i] = srgb(std::min(1.f, x[i] / std::max(1e-3f, y[i]))); }
  for (int l = 0; l < 2; ++l) { Maillage& o = m.lod[size_t(l)]; const float sommet_ = [&] { float y = 0; for (const Piece& p : corps[l].P) if (debut(p.nom, "basehead")) for (Point q : p.p) y = std::max(y, q.y); return y; }();
    for (const Piece& p : corps[l].P) { const bool tete = debut(p.nom, "basehead"), peau = p.nom == "peau_corps", oeil = debut(p.nom, "eyes"), hab = p.nom == "vetements", coiffe = debut(p.nom, "calotte"); if (!tete && !peau && !oeil && !hab && !coiffe) continue; const uint32_t poil = rgb8(T_("cheveux", "#2a1f16")), base = uint32_t(o.s.size());
      for (size_t i = 0; i < p.p.size(); ++i) { SommetPerso s = sommet(r, p.p[i], p.n[i], p.os[i], p.w[i]); float u = p.uv[i][0], v = p.uv[i][1]; Zone z = TETE_; if (peau) { z = PEAU; u = std::min(u * 2, 0.999f); } if (oeil) z = OEIL; if (coiffe) { z = {1900, 1900, 0, 0}; s.c[0] = uint8_t(poil >> 16); s.c[1] = uint8_t(poil >> 8); s.c[2] = uint8_t(poil); }
        if (hab) { const int t = std::clamp(int(u * float(tuiles)), 0, std::min(3, tuiles - 1)); u = u * float(tuiles) - float(t); z = TUILE[t]; if (t == 1 && !jambiere.empty() && p.p[i].y < 0.36f) for (size_t k = 0; k < 3; ++k) s.c[k] = uint8_t(std::lround(jb[k] * 255)); }
        s.uv[0] = (z.x + std::clamp(u, 0.001f, 0.999f) * z.l) / T; s.uv[1] = (z.y + std::clamp(v, 0.001f, 0.999f) * z.h) / T; o.s.push_back(s); }
      for (size_t t = 0; t + 2 < p.i.size(); t += 3) { if (coiffe && cache) { bool haut = true; for (size_t k = 0; k < 3; ++k) haut = haut && p.p[p.i[t + k]].y > sommet_ - 0.06f; if (haut) continue; }   // cheveux sous le casque
        if (peau) { bool main = false; for (size_t k = 0; k < 3; ++k) { const uint32_t i = p.i[t + k]; main |= p.uv[i][0] < 0.5f; } if (!main) continue; }
        for (size_t k = 0; k < 3; ++k) o.i.push_back(base + p.i[t + k]); } }
    Forme f; f.m = std::move(o); f.ajouter(equip); o = std::move(f.m); }
  m.lod[2] = simplifier(m.lod[1], 0.07f); m.taille = T; m.couleur = compresser(std::move(a.c), bimg::TextureFormat::BC1); m.normale = compresser(std::move(a.n), bimg::TextureFormat::BC5); return m;
}

// Boucles de déplacement de PES 2019 (vitesse gameSpeed EXTRAITE, phase et foulées MESURÉES) et pose dos au mur de MGS2 : mêmes 20 os.
static void copier(Mouvements& M, const Poses& P, const std::string& de, const std::string& nom, int images, float vitesse, Point sens, const Armature& A) {
  Mouvement m; m.nom = nom; m.images = images; m.fps = 30; m.vitesse = vitesse;
  for (int i = 0; i < images; ++i) { PoseOs p; if (!P.lire(de, float(i), false, p)) throw std::runtime_error("pose absente : " + de); for (const Quat& q : p.q) for (float x : {q.x, q.y, q.z, q.w}) m.d.push_back(int16_t(std::lround(x * 32767))); for (float x : {p.bassin.x, p.bassin.y, p.bassin.z}) m.d.push_back(int16_t(std::lround(x * 1000))); m.d.insert(m.d.end(), 3, int16_t(0)); }
  if (vitesse > 0.3f) mesurerCycles(A, m, sens); M.clips.push_back(std::move(m));
}
static void ajouterPes(Mouvements& M, const Armature& A, const fs::path& clips, const fs::path& anim) {
  static const struct { const char *de, *nom; Point sens; } L[] = {{"run_1_1", "pes_avant_1", {0, 0, 1}}, {"run_2_2", "pes_avant_2", {0, 0, 1}}, {"run_3_3", "pes_avant_3", {0, 0, 1}}, {"run_4_4", "pes_avant_4", {0, 0, 1}}, {"back_1_1_relax", "pes_arriere_1", {0, 0, -1}}, {"back_2_2", "pes_arriere_2", {0, 0, -1}}, {"back_3_3", "pes_arriere_3", {0, 0, -1}},
    {"side_1_1", "pes_cote_g_1", {1, 0, 0}}, {"side_2_2", "pes_cote_g_2", {1, 0, 0}}, {"side_3_3", "pes_cote_g_3", {1, 0, 0}}, {"side_1_1~m", "pes_cote_d_1", {-1, 0, 0}}, {"side_2_2~m", "pes_cote_d_2", {-1, 0, 0}}, {"side_3_3~m", "pes_cote_d_3", {-1, 0, 0}}};
  const json J = lireJson(clips); Poses P; std::string e; if (!P.charger(lire(anim), e)) throw std::runtime_error("PES : " + e); std::map<std::string, const json*> I; for (const json& c : J["clips"]) I[c["name"].get<std::string>()] = &c;
  for (const auto& l : L) { const auto i = I.find(l.de); if (i == I.end()) throw std::runtime_error(std::string("clip PES absent : ") + l.de); const json& c = *i->second; copier(M, P, l.de, l.nom, c["frames"], c["gameSpeed"], l.sens, A); }
}
// Départs (tout droit, ou en se tournant de 45 à 180° : « pivot »), virages et demi-tours lancés (« virage », « volte ») et arrêts de PES 2019, avec leur vrai trajet (racine EXTRAITE) : le jeu les cale sur la distance parcourue. `cycles` y garde l'image de sortie (champ « blend », EXTRAIT). run_3_0 est écarté : il finit à 2,6 m/s.
static void ajouterPassages(Mouvements& M, const fs::path& clips, const fs::path& anim) {
  static const struct { const char *de, *nom; } L[] = {{"walk_0_1", "pes_depart_1"}, {"idle_0_2_run_000", "pes_depart_2"}, {"idle_0_3_run_000", "pes_depart_3"}, {"idle_0_1_walk_045", "pes_pivot_1_045"}, {"idle_0_2_run_045", "pes_pivot_2_045"}, {"idle_0_1_walk_090", "pes_pivot_1_090"}, {"idle_0_2_run_090", "pes_pivot_2_090"}, {"idle_0_1_walk_135", "pes_pivot_1_135"}, {"idle_0_2_run_135", "pes_pivot_2_135"}, {"idle_0_1_walk_180", "pes_pivot_1_180"}, {"idle_0_2_run_180", "pes_pivot_2_180"}, {"run_4_4_180", "pes_volte_1_180"}, {"run_3_3_180_v2", "pes_volte_2_180"}, {"run_4_4_180_v2", "pes_volte_3_180"}, {"run_2_4_180", "pes_volte_4_180"}, {"run_3_3_135", "pes_volte_1_135"}, {"run_4_4_135", "pes_volte_2_135"}, {"run_4_4_090", "pes_virage_1_090"}, {"run_4_4_090_v2", "pes_virage_2_090"}, {"run_3_3_090", "pes_virage_3_090"}, {"run_3_3_090_relax", "pes_virage_4_090"}, {"walk_1_0", "pes_arret_1"}, {"run_2_0", "pes_arret_2"}, {"run_4_0", "pes_arret_4"}, {"back_2_0", "pes_arret_recul"}};
  const json J = lireJson(clips); Poses P; std::string e; if (!P.charger(lire(anim), e)) throw std::runtime_error("PES : " + e); std::map<std::string, const json*> I; for (const json& c : J["clips"]) I[c["name"].get<std::string>()] = &c;
  PoseOs debout; const int calme = M.trouver("wd2_repos_calme"); if (calme < 0) throw std::runtime_error("clip wd2_repos_calme absent"); M.lire(calme, 0, false, debout); const Monde d0 = deployer(M.a, debout); const float sol = std::min(d0.p[PIED_G].y, d0.p[PIED_D].y);
  for (const auto& l : L) for (const char* mir : {"", "~m"}) { const std::string de = std::string(l.de) + mir, nom = std::string(l.nom) + (*mir ? "_m" : ""); const auto i = I.find(de); if (i == I.end()) throw std::runtime_error("clip PES absent : " + de); const json &c = *i->second, &R = c["root"]; const int n = c["frames"]; if (R.size() != size_t(n) * 3) throw std::runtime_error("trajet incomplet : " + de);
    Mouvement m; m.nom = nom; m.images = n; m.fps = 30; m.cycles = std::clamp(c["blend"].get<int>(), 1, n - 1);
    for (int k = 0; k < n; ++k) { PoseOs p; if (!P.lire(de, float(k), false, p)) throw std::runtime_error("pose absente : " + de); const Monde w = deployer(M.a, p); p.bassin.y += std::max(0.f, sol - 0.015f - std::min(w.p[PIED_G].y, w.p[PIED_D].y));   // freinage très fléchi : sur ce squelette la cheville passerait sous le sol
      for (const Quat& q : p.q) for (float x : {q.x, q.y, q.z, q.w}) m.d.push_back(int16_t(std::lround(x * 32767))); for (float x : {p.bassin.x, p.bassin.y, p.bassin.z}) m.d.push_back(int16_t(std::lround(x * 1000))); for (size_t j = 0; j < 3; ++j) m.d.push_back(int16_t(std::lround(R[size_t(k) * 3 + j].get<float>() * 1000))); }
    std::erase_if(M.clips, [&](const Mouvement& x) { return x.nom == nom; }); M.clips.push_back(std::move(m)); }
}
// Dos au mur, glissements et angles de MGS2. Le bassin y tourne dans la pose : son cap passe dans la racine, déroulé (il ne saute pas de 180 à -180°), et la pose reste de face. Le jeu dose alors le demi-tour comme il veut.
static void ajouterMgs2(Mouvements& M, const Armature& A, const fs::path& clips, const fs::path& anim) {
  const json J = lireJson(clips); Poses P; std::string e; if (!P.charger(lire(anim), e)) throw std::runtime_error("MGS2 : " + e); const Monde rep = deployer(A, [&] { PoseOs z; for (size_t i = 0; i < NB_OS; ++i) z.q[i] = A.repos[i]; return z; }());
  for (const json& c : J["clips"]) { const std::string n = c["nom"]; if (n == "mgs2_visee_debout") continue; const bool angle = n.find("_sort_") != std::string::npos || n.find("_rentre_") != std::string::npos; Mouvement m; m.nom = n; m.images = c["images"]; m.fps = 30; m.vitesse = angle ? 0.f : c["root_motion"]["vitesse"].get<float>(); float cap = 0; const json& R = c["root"];
    for (int i = 0; i < m.images; ++i) { PoseOs p; if (!P.lire(n, float(i), false, p)) throw std::runtime_error("pose absente : " + n); if (angle) { const Point f = tourner(p.q[BASSIN_] * inverse(rep.q[BASSIN_]), {0, 0, 1}); const float a = std::atan2(f.x, f.z); cap += std::remainder(a - cap, 6.2831853f); p.q[BASSIN_] = normer(autour({0, 1, 0}, -cap) * p.q[BASSIN_]); }
      for (const Quat& q : p.q) for (float x : {q.x, q.y, q.z, q.w}) m.d.push_back(int16_t(std::lround(x * 32767))); for (float x : {p.bassin.x, p.bassin.y, p.bassin.z}) m.d.push_back(int16_t(std::lround(x * 1000))); for (const float x : {angle ? R[size_t(i) * 3].get<float>() : 0.f, angle ? R[size_t(i) * 3 + 1].get<float>() : 0.f, cap}) m.d.push_back(int16_t(std::lround(x * 1000))); }
    std::erase_if(M.clips, [&](const Mouvement& x) { return x.nom == n; }); M.clips.push_back(std::move(m)); }
}

// Franchissement d'un appui de 1 m (Watch Dogs 2) : la partie utile du clip ; racine en z comptée depuis l'obstacle. Images : voir VAULT_STAND et VAULT_RUN.
static void ajouterSauts(Mouvements& M, const fs::path& clips, const fs::path& anim) {
  static const struct { const char *de, *nom; int a, b; } L[] = {{"wd2_vaultover-idle-100cm-long-vaultover", "wd2_franchir_arret", 50, 88}, {"wd2_vaultover-jog-100cm-long-vaultover", "wd2_franchir_trot", 38, 70}};
  const json J = lireJson(clips); Poses P; std::string e; if (!P.charger(lire(anim), e)) throw std::runtime_error("franchissements : " + e);
  for (const auto& l : L) { const json* c = nullptr; for (const json& q : J["clips"]) if (q["nom"] == l.de) c = &q; if (!c || !c->contains("obstacle")) throw std::runtime_error(std::string("franchissement absent : ") + l.de); const json& R = (*c)["root"]; const float oz = (*c)["obstacle"]["z"]; Mouvement m; m.nom = l.nom; m.images = l.b - l.a + 1; m.fps = 30;
    for (int i = l.a; i <= l.b; ++i) { PoseOs p; if (!P.lire(l.de, float(i), false, p)) throw std::runtime_error(std::string("pose absente : ") + l.de); for (const Quat& q : p.q) for (float x : {q.x, q.y, q.z, q.w}) m.d.push_back(int16_t(std::lround(x * 32767))); for (float x : {p.bassin.x, p.bassin.y, p.bassin.z}) m.d.push_back(int16_t(std::lround(x * 1000))); m.d.push_back(0); m.d.push_back(int16_t(std::lround((R[size_t(i) * 3 + 1].get<float>() - oz) * 1000))); m.d.push_back(0); }
    M.clips.push_back(std::move(m)); }
}

// Corps à corps (Watch Dogs 2) : la partie utile de chaque paire, images de wr::melee::TIMINGS ; racine dans la scène commune, tournée pour que l'attaquant parte vers +z.
static void ajouterCac(Mouvements& M, const fs::path& clips, const fs::path& anim) {
  static const char* const PAIRES[wr::melee::NB_MOVES][2] = {{}, {"wd2_cac_face_a", "wd2_cac_face_v"}, {"wd2_cac_bref_a", "wd2_cac_bref_v"}, {"wd2_cac_dos_a", "wd2_cac_dos_v"}, {"wd2_cac_etrangle_a", "wd2_cac_etrangle_v"}, {"wd2_cac_repousse_a", "wd2_cac_repousse_v"}};
  const json J = lireJson(clips); Poses P; std::string e; if (!P.charger(lire(anim), e)) throw std::runtime_error("corps à corps : " + e);
  for (int g = 1; g < wr::melee::NB_MOVES; ++g) { float tour = 0; for (int v = 0; v < 2; ++v) { const json* c = nullptr; for (const json& q : J["clips"]) if (q["nom"] == PAIRES[g][v]) c = &q; const wr::melee::Timing& T = wr::melee::TIMINGS[g]; if (!c || !c->contains("depart") || (*c)["images"] <= T.last) throw std::runtime_error(std::string("corps à corps absent : ") + PAIRES[g][v]);
    const json &R = (*c)["root"], &D = (*c)["depart"]; const float x0 = D["x"], z0 = D["z"], l0 = D["lacet"]; if (!v) tour = std::fabs(std::remainder(l0, 6.2831853f)) > 1.5f ? 3.14159265f : 0.f; const float s = std::sin(l0), k = std::cos(l0), sens = tour > 0 ? -1.f : 1.f; Mouvement m; m.nom = "wd2_cac_" + std::to_string(g) + (v ? "_v" : "_a"); m.images = T.last - T.first + 1; m.fps = 30;
    for (int i = T.first; i <= T.last; ++i) { PoseOs p; if (!P.lire(PAIRES[g][v], float(i), false, p)) throw std::runtime_error(std::string("pose absente : ") + PAIRES[g][v]); for (const Quat& q : p.q) for (float x : {q.x, q.y, q.z, q.w}) m.d.push_back(int16_t(std::lround(x * 32767))); for (float x : {p.bassin.x, p.bassin.y, p.bassin.z}) m.d.push_back(int16_t(std::lround(x * 1000)));
      const float rx = R[size_t(i) * 3], rz = R[size_t(i) * 3 + 1], rl = R[size_t(i) * 3 + 2]; for (float x : {sens * (x0 + rx * k + rz * s), sens * (z0 - rx * s + rz * k), l0 + rl - tour}) m.d.push_back(int16_t(std::lround(x * 1000))); }
    M.clips.push_back(std::move(m)); } }
}

// Autour des véhicules (Watch Dogs 2) : images utiles de wr::veh::MOVES, racine rapportée aux hanches une fois assis (ou avant de se lever), l'avant du véhicule vers +z ; postures assises en entier.
static void ajouterVehicules(Mouvements& M, const fs::path& clips, const fs::path& anim) {
  const json J = lireJson(clips); Poses P; std::string e; if (!P.charger(lire(anim), e)) throw std::runtime_error("véhicules : " + e);
  const auto un = [&](const char* nom, int i0, int i1, float fps, int ancre, bool sort) {
    const json* c = nullptr; for (const json& q : J["clips"]) if (q["nom"] == nom) c = &q; if (!c || !c->contains("depart")) throw std::runtime_error(std::string("clip de véhicule absent : ") + nom); const json &R = (*c)["root"], &D = (*c)["depart"]; const int n = (*c)["images"]; if (i1 < 0) i1 = std::min(n - 1, 600); if (i1 >= n) throw std::runtime_error(std::string("clip de véhicule trop court : ") + nom);
    const float s = std::sin(float(D["lacet"])), k = std::cos(float(D["lacet"])); const auto lieu = [&](int i) { const float x = R[size_t(i) * 3], z = R[size_t(i) * 3 + 1], l = R[size_t(i) * 3 + 2]; return Position{float(D["x"]) + x * k + z * s, float(D["z"]) - x * s + z * k, float(D["lacet"]) + l}; };
    const Position O = lieu(ancre); const float cap = lieu(sort ? 0 : n - 1).cap, S = std::sin(-cap), C = std::cos(-cap); Mouvement m; m.nom = nom; m.images = i1 - i0 + 1; m.fps = fps; float tour = 0, l0 = 0;
    for (int i = i0; i <= i1; ++i) { PoseOs p; if (!P.lire(nom, float(i), false, p)) throw std::runtime_error(std::string("pose absente : ") + nom); for (const Quat& q : p.q) for (float x : {q.x, q.y, q.z, q.w}) m.d.push_back(int16_t(std::lround(x * 32767))); for (float x : {p.bassin.x, p.bassin.y, p.bassin.z}) m.d.push_back(int16_t(std::lround(x * 1000)));
      const Position q = lieu(i); const float l = std::remainder(q.cap - cap, 6.2831853f); tour += i == i0 ? l : std::remainder(l - l0, 6.2831853f); l0 = l; const float x = q.x - O.x, z = q.z - O.z; for (float v : {x * C + z * S, -x * S + z * C, tour}) m.d.push_back(int16_t(std::lround(v * 1000))); }
    M.clips.push_back(std::move(m)); };
  for (size_t g = 1; g < wr::veh::MOVES.size(); ++g) { const wr::veh::Timing& T = wr::veh::MOVES[g]; if (*T.clip) un(T.clip, int(T.first), int(T.last), T.fps, int(wr::veh::leaving(wr::veh::Move(g)) ? T.first : T.seated), wr::veh::leaving(wr::veh::Move(g))); }
  for (const char* s : wr::veh::SEATS) if (*s) un(s, 0, -1, 30, 0, true);
}

// Corps projetés et bousculés par une explosion (Just Cause 4, par wr_havok_clips) : « vitesse » garde le nombre d'images de vol, « root » la hauteur libre sous le corps.
static void ajouterExplosions(Mouvements& M, const fs::path& clips, const fs::path& anim) {
  const json J = lireJson(clips); Poses P; std::string e; if (!P.charger(lire(anim), e)) throw std::runtime_error("explosions : " + e);
  for (const json& c : J["clips"]) { Mouvement m; m.nom = c["nom"]; m.images = c["images"]; m.fps = c["fps"]; m.vitesse = c["vol"].get<float>(); const json& R = c["root"]; for (int i = 0; i < m.images; ++i) { PoseOs p; if (!P.lire(m.nom, float(i), false, p)) throw std::runtime_error("pose absente : " + m.nom); for (const Quat& q : p.q) for (float x : {q.x, q.y, q.z, q.w}) m.d.push_back(int16_t(std::lround(x * 32767))); for (float x : {p.bassin.x, p.bassin.y, p.bassin.z}) m.d.push_back(int16_t(std::lround(x * 1000))); for (size_t k = 0; k < 3; ++k) m.d.push_back(int16_t(std::lround(R[size_t(i) * 3 + k].get<float>() * 1000))); } M.clips.push_back(std::move(m)); }
}

static void ajouterClips(Mouvements& M, const Armature& A, const json& J, const Poses& P) {
  for (const json& c : J["clips"]) { const std::string n = c["nom"], fam = c["famille"]; if (fam == "vault" || fam == "escalade" || !c.contains("root")) continue; Mouvement m; m.nom = n; m.images = c["images"]; m.fps = c["fps"]; m.vitesse = c["root_motion"]["vitesse"]; const json& R = c["root"];
    for (int i = 0; i < m.images; ++i) { PoseOs p; if (!P.lire(n, float(i), false, p)) throw std::runtime_error("pose absente : " + n); for (const Quat& q : p.q) for (float x : {q.x, q.y, q.z, q.w}) m.d.push_back(int16_t(std::lround(x * 32767))); for (float x : {p.bassin.x, p.bassin.y, p.bassin.z}) m.d.push_back(int16_t(std::lround(x * 1000)));
      for (size_t k = 0; k < 3; ++k) { const float v = R[size_t(i) * 3 + k]; m.d.push_back(int16_t(std::lround(std::clamp(c.value("boucle", false) ? 0.f : v, -32.f, 32.f) * 1000))); } }
    if (c.value("boucle", false) && m.vitesse > 0.3f) mesurerCycles(A, m); std::erase_if(M.clips, [&](const Mouvement& x) { return x.nom == n; }); M.clips.push_back(std::move(m)); }
}
static Mouvements mouvements(const Armature& A, const json& J, const fs::path& anim) {
  Mouvements M; M.a = A; Poses P; std::string e; if (!P.charger(lire(anim), e)) throw std::runtime_error("anim.bin : " + e);
  ajouterClips(M, A, J, P);
  // Tenue de l'arme : image 90 de la visée, tangage nul. Canon vers l'avant, haut vers le haut ; poignée au creux de la main, ligne de tir sous l'œil (décalage DÉCLARÉ) ; la main gauche garde la place du clip.
  const int v = M.trouver("wd2_visee_tangage"); if (v < 0) throw std::runtime_error("clip wd2_visee_tangage absent"); PoseOs p; M.lire(v, 90, false, p); const Monde w = deployer(A, p); const Quat h = inverse(w.q[MAIN_D]); M.tenue.q = h; const Point prise = w.p[MAIN_D] + Point{0.07f, 0.045f, 0.075f}; M.tenue.p = tourner(h, prise - w.p[MAIN_D]); M.tenue.mainGauche = w.p[MAIN_G] - prise; return M;
}

// Maniement (Ghost Recon Advanced Warfighter 2) : la garde du jeu, à laquelle on ajoute les écarts du clip. Le tronc tourne d'autant, le poignet droit parcourt le même chemin, l'arme a la même orientation ;
// la main gauche garde sa place par rapport à l'arme. Les deux squelettes n'ont donc pas à se ressembler.
static void ajouterManiement(Mouvements& M, const Armature& A, const fs::path& f) {
  std::vector<wr::graw::Maniement> L; std::string e; if (!wr::graw::lire(lire(f), L, e)) throw std::runtime_error(e); PoseOs garde; M.lire(M.trouver("wd2_visee_tangage"), 90, false, garde); const Monde g = deployer(A, garde);
  const Quat versMain = inverse(M.tenue.q); const Point prise = tourner(versMain, M.tenue.p); static constexpr size_t TRONC[4] = {VENTRE, POITRINE, COU, CRANE};   // prise : du poignet droit à l'origine de notre arme, dans son repère
  for (const auto& m : L) { Mouvement c; c.nom = m.nom; c.images = int(m.images.size()); c.fps = 30; float pire = 0; const Point axe{0, -m.poignet.y - prise.y, -m.poignet.z - prise.z};   // de l'origine de leur arme à la nôtre, par la place du poignet droit ; en travers, les deux sont sur l'axe du canon
    const Point travers{prise.x + m.poignet.x, 0, 0}, ref = g.p[MAIN_D]; const Quat rep = inverse([&] { PoseOs r; r.q = A.repos; return deployer(A, r).q[POITRINE]; }());
    for (const auto& i : m.images) { PoseOs p = garde; Monde w = g; for (size_t k = 0; k < 4; ++k) w.q[TRONC[k]] = i.tronc[k] * g.q[TRONC[k]]; for (size_t b : TRONC) p.q[b] = normer(inverse(w.q[size_t(A.parent[b])]) * w.q[b]);
      pire = std::max(pire, ikDeuxOs(A, p, BRAS_D_, AVANT_BRAS_D, MAIN_D, g.p[MAIN_D] + i.poignetD)); p.q[MAIN_D] = normer(inverse(deployer(A, p).q[AVANT_BRAS_D]) * i.arme * versMain);
      const float libre = std::clamp((norme(i.prise - m.poignet) - 0.03f) / 0.04f, 0.f, 1.f);   // au-delà de 7 cm : la main droite n'est plus à la poignée
      const Point gauche = ref + i.poignetD + tourner(i.arme, i.mainG - i.prise) + travers; ikDeuxOs(A, p, BRAS_G_, AVANT_BRAS_G, MAIN_G, gauche); const Monde z = deployer(A, p); const Quat B = inverse(z.q[POITRINE] * rep);
      const Point ici = tourner(B, travers - tourner(i.arme, i.prise + axe)); const Quat iciQ = normer(B * i.arme);
      const Point paume = i.mainG - (i.prise - m.poignet) * (1 - libre) + axe + i.doigts * 0.075f + i.paume * 0.03f;   // creux de la main : 7,5 cm devant le poignet, 3 cm vers ce qu'elle tient (DÉCLARÉ, comme poserMain)
      for (const Quat& q : p.q) for (float x : {q.x, q.y, q.z, q.w}) c.d.push_back(int16_t(std::lround(x * 32767)));
      for (float x : {p.bassin.x, p.bassin.y, p.bassin.z, 0.f, 0.f, 0.f}) c.d.push_back(int16_t(std::lround(x * 1000)));
      for (float x : {paume.x, paume.y, paume.z, i.paume.x, i.paume.y, i.paume.z, i.doigts.x, i.doigts.y, i.doigts.z, ici.x, ici.y, ici.z, iciQ.x, iciQ.y, iciQ.z, iciQ.w, libre}) c.main.push_back(int16_t(std::lround(std::clamp(x, -32.f, 32.f) * 1000))); }
    std::printf("  %-26s %3d images, bras droit : il manque %.0f mm au pire\n", c.nom.c_str(), c.images, double(pire) * 1000); M.clips.push_back(std::move(c)); }
}

int main(int n, char** v) try {
  std::vector<std::string> a(v + 1, v + n), pes, mgs2, sauts, cac, engins, boum; std::string graw; bool origine = false; if (const auto i = std::find(a.begin(), a.end(), "--origine"); i != a.end()) { origine = true; a.erase(i); } if (const auto i = std::find(a.begin(), a.end(), "--graw"); i != a.end()) { if (a.end() - i < 2) throw std::runtime_error("--graw : un fichier attendu"); graw = i[1]; a.erase(i, i + 2); }
  for (auto [nom, ou] : {std::pair{"--pes", &pes}, std::pair{"--mgs2", &mgs2}, std::pair{"--franchir", &sauts}, std::pair{"--cac", &cac}, std::pair{"--vehicules", &engins}, std::pair{"--explosions", &boum}}) if (const auto i = std::find(a.begin(), a.end(), nom); i != a.end()) { if (a.end() - i < 3) throw std::runtime_error(std::string(nom) + " : deux fichiers attendus"); ou->assign(i + 1, i + 3); a.erase(i, i + 3); }
  if (a.size() == 3 && a[0] == "--commandes") { const json J = lireJson(a[1]); for (const json& m : J["modeles"]) { std::printf("%s --prereglage %d --ton %d --sourcils %s", m["nom"].get<std::string>().c_str(), m["prereglage"].get<int>(), m["ton"].get<int>(), m["sourcils"].get<std::string>().c_str()); for (const json& h : m["habits"]) std::printf(" --porter %s/fc26/studio_garde_robe/%s.wrgarment", a[2].c_str(), h.get<std::string>().c_str()); std::puts(""); } return 0; }
  if (a.size() == 4 && a[0] == "--passages") { Mouvements M; std::string e; if (!lireMouvements(M, lire(a[1]), e)) throw std::runtime_error(e); ajouterPassages(M, a[2], a[3]); ecrire(a[1], ecrireMouvements(M)); std::printf("mouvements : %zu clips\n", M.clips.size()); return 0; }   // départs et arrêts ajoutés à un mouvements.wrmv déjà fait
  if (a.size() == 4 && a[0] == "--ajouter") { Mouvements M; std::string e; if (!lireMouvements(M, lire(a[1]), e)) throw std::runtime_error(e); Poses P; if (!P.charger(lire(a[3]), e)) throw std::runtime_error("anim.bin : " + e); ajouterClips(M, M.a, lireJson(a[2]), P); ecrire(a[1], ecrireMouvements(M)); std::printf("mouvements : %zu clips\n", M.clips.size()); return 0; }
  if (a.size() != 7) { std::fputs("usage : g1_cuire_soldats [--origine] <recettes.json> <donnees> <exports> <squelette.glb> <clips.json> <anim.bin> <sortie> [--pes <clips_jeu.json> <anim_clips.bin>] [--mgs2 <mgs2_clips.json> <mgs2_anim.bin>] [--franchir <clips.json> <anim.bin>] [--cac <clips.json> <anim.bin>] [--vehicules <clips.json> <anim.bin>] [--explosions <clips.json> <anim.bin>] [--graw <graw.bin>]\n", stderr); return 2; }
  json R = lireJson(a[0]); Armature A; std::string e; const Octets sq = lire(a[3]); if (!lireArmature(A, sq, e)) throw std::runtime_error(e); fs::create_directories(a[6]);
  if (origine) { for (json& m : R["modeles"]) for (const char* k : {"veste", "bas", "chaussures", "dessous", "jambiere", "casque", "casque_teinte", "cuir", "sac"}) m.erase(k); }   // tenues d'origine : les habits du Studio, sans casque, équipement ni teinte
  else {
  Mouvements M = mouvements(A, lireJson(a[4]), a[5]); if (!pes.empty()) { ajouterPes(M, A, pes[0], pes[1]); ajouterPassages(M, pes[0], pes[1]); } if (!mgs2.empty()) ajouterMgs2(M, A, mgs2[0], mgs2[1]); if (!sauts.empty()) ajouterSauts(M, sauts[0], sauts[1]); if (!cac.empty()) ajouterCac(M, cac[0], cac[1]); if (!engins.empty()) ajouterVehicules(M, engins[0], engins[1]); if (!boum.empty()) ajouterExplosions(M, boum[0], boum[1]); if (!graw.empty()) ajouterManiement(M, A, graw); ecrire(fs::path(a[6]) / "mouvements.wrmv", ecrireMouvements(M)); std::printf("mouvements : %zu clips\n", M.clips.size()); for (const Mouvement& c : M.clips) if (c.cycles > 1 || c.phase != 0) std::printf("  %-20s %.2f m/s, %d foulées, phase %.2f\n", c.nom.c_str(), double(c.vitesse), c.cycles, double(c.phase)); }
  const json& L = R["modeles"]; std::atomic<size_t> suivant{0}; std::atomic<int> rates{0}; std::vector<std::thread> th;
  for (unsigned t = 0; t < std::min(4u, std::max(1u, std::thread::hardware_concurrency())); ++t) th.emplace_back([&] { for (size_t i; (i = suivant++) < L.size();) try { const Modele m = cuire(L[i], a[1], a[2], A); ecrire(fs::path(a[6]) / (m.nom + ".wrpm"), ecrireModele(m)); std::printf("%-14s %zu / %zu / %zu triangles, échelle %.3f\n", m.nom.c_str(), m.lod[0].i.size() / 3, m.lod[1].i.size() / 3, m.lod[2].i.size() / 3, double(m.echelle)); } catch (const std::exception& x) { std::fprintf(stderr, "ÉCHEC : %s\n", x.what()); ++rates; } });
  for (auto& t : th) t.join(); return rates ? 1 : 0;
} catch (const std::exception& e) { std::fprintf(stderr, "ÉCHEC : %s\n", e.what()); return 1; }

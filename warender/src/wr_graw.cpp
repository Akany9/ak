#include <wr/wr_graw.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>

namespace wr::graw {
using anim::normer;
namespace {
struct Lit { std::span<const uint8_t> o; size_t p = 0; bool ok = true;
  template <class T> T val() { T v{}; if (o.size() - p < sizeof v) { ok = false; return v; } std::memcpy(&v, o.data() + p, sizeof v); p += sizeof v; return v; }
  std::string nom() { const auto* a = o.data() + p; const auto* z = std::find(a, o.data() + o.size(), uint8_t(0)); if (z == o.data() + o.size()) { ok = false; return {}; } p += size_t(z - a) + 1; return std::string(a, z); } };
bool fini(float x) { return std::isfinite(x) && std::fabs(x) < 1e6f; }
Point repere(Point a) { return {-a.x, a.z, a.y}; }                            // GRAW 2 : droite +x, avant +y, haut +z (MESURÉ : pieds, tête et arme des clips de garde)
Quat repere(Quat q) { return {-q.x, q.z, q.y, q.w}; }
}  // namespace

// .bundle : 16 octets (taille de l'index à +8), puis des codes : 1 dossier, 2 fichier (position u64, taille u32), 3 fin de dossier, 0 fin. Un nom est précédé de l'octet 1.
uint64_t tailleIndex(std::span<const uint8_t> h) { if (h.size() < 16) return 0; uint32_t z; std::memcpy(&z, h.data() + 8, 4); return z < 16 || z > (256u << 20) ? 0 : uint64_t(z) + 64; }
bool lireIndex(std::span<const uint8_t> o, std::vector<Entree>& e, std::string& err) {
  if (!tailleIndex(o)) { err = "bundle : en-tête inattendu"; return false; } Lit l{o, 16}; std::vector<std::string> pile; std::vector<Entree> r;
  const auto nom = [&] { if (l.val<uint8_t>() != 1) l.ok = false; return l.ok ? l.nom() : std::string(); };
  while (l.ok) { const uint8_t c = l.val<uint8_t>(); if (!l.ok || c == 0) break; if (c == 3) { if (!pile.empty()) pile.pop_back(); }
    else if (c == 1) pile.push_back(nom()); else if (c == 2) { Entree x; x.position = l.val<uint64_t>(); x.taille = l.val<uint32_t>(); const std::string n = nom(); for (const auto& d : pile) x.chemin += d + "/"; x.chemin += n; r.push_back(std::move(x)); } else l.ok = false; }
  if (!l.ok || r.empty()) { err = "bundle : index illisible"; return false; } e = std::move(r); return true;
}

// .diesel : une suite de blocs { type, référence, taille } ; nœuds (nom, pistes, matrice de repos, parent) et pistes de rotation ou de position à clés datées.
bool lireDiesel(std::span<const uint8_t> o, Scene& sortie, std::string& err) {
  constexpr uint32_t NOEUD = 0x0ffcd100, ROTATION = 0x648a206c, POSITION = 0x26a5128c, ANIMATION = 0x5dc011b8; Lit l{o}; const auto non = [&](const char* q) { err = std::string("diesel : ") + q; return false; };
  uint32_t nb = l.val<uint32_t>(); if (nb == 0xffffffffu) { l.val<uint32_t>(); nb = l.val<uint32_t>(); } if (!l.ok || nb > 100000) return non("en-tête inattendu");
  Scene s; std::map<uint32_t, int> rangN, rangP; std::map<uint32_t, bool> tourne; struct Brut { uint32_t parent; std::vector<uint32_t> refs; }; std::vector<Brut> B;
  for (uint32_t i = 0; i < nb; ++i) { const uint32_t type = l.val<uint32_t>(), ref = l.val<uint32_t>(), t = l.val<uint32_t>(); if (!l.ok || o.size() - l.p < t) return non("bloc tronqué"); Lit b{o.subspan(l.p, t)}; l.p += t;
    if (type == ANIMATION) { b.nom(); b.val<uint32_t>(); s.duree = b.val<float>(); if (!b.ok || !(s.duree >= 0 && s.duree < 600)) return non("durée"); }
    else if (type == NOEUD) { Noeud n; Brut x; n.nom = b.nom(); const uint32_t k = b.val<uint32_t>(); if (!b.ok || k > 64) return non("nœud"); for (uint32_t j = 0; j < k; ++j) { x.refs.push_back(b.val<uint32_t>()); b.val<uint64_t>(); }
      b.p += 64; float m[16]; if (b.p > b.o.size()) return non("nœud"); for (float& v : m) { v = b.val<float>(); if (!fini(v)) return non("matrice"); } for (int j = 0; j < 13; ++j) b.val<uint8_t>(); x.parent = b.val<uint32_t>(); if (!b.ok || b.p != b.o.size()) return non("nœud");
      // lignes de la matrice : images des axes, puis la position
      const float t0 = m[0] + m[5] + m[10]; Quat q; if (t0 > 0) { const float r = std::sqrt(t0 + 1) * 2; q = {(m[6] - m[9]) / r, (m[8] - m[2]) / r, (m[1] - m[4]) / r, r / 4}; }
      else { const float d[3] = {m[0], m[5], m[10]}; const size_t a = size_t(std::max_element(d, d + 3) - d), c = (a + 1) % 3, e = (a + 2) % 3; const auto R = [&](size_t i2, size_t j2) { return m[j2 * 4 + i2]; }; const float r = std::sqrt(std::max(1e-9f, 1 + R(a, a) - R(c, c) - R(e, e))) * 2; float v[3]; v[a] = r / 4; v[c] = (R(c, a) + R(a, c)) / r; v[e] = (R(e, a) + R(a, e)) / r; q = {v[0], v[1], v[2], (R(e, c) - R(c, e)) / r}; }
      n.q = normer(q); n.t = {m[12], m[13], m[14]}; rangN[ref] = int(s.n.size()); s.n.push_back(std::move(n)); B.push_back(std::move(x)); }
    else if (type == ROTATION || type == POSITION) { const size_t c = type == ROTATION ? 4 : 3; b.p = 13; if (b.p > b.o.size()) return non("piste"); const uint32_t k = b.val<uint32_t>(); if (!b.ok || k < 1 || b.o.size() != 17 + size_t(k) * 4 * (c + 1)) return non("piste"); Piste p;
      for (uint32_t j = 0; j < k; ++j) { p.t.push_back(b.val<float>()); std::array<float, 4> v{}; for (size_t a = 0; a < c; ++a) { v[a] = b.val<float>(); if (!fini(v[a])) return non("clé"); } if (!fini(p.t.back()) || (j && p.t[j] < p.t[j - 1])) return non("clés en désordre"); p.v.push_back(v); }
      rangP[ref] = int(s.p.size()); tourne[ref] = c == 4; s.p.push_back(std::move(p)); } }
  for (size_t i = 0; i < s.n.size(); ++i) { const auto p = rangN.find(B[i].parent); s.n[i].parent = p == rangN.end() ? -1 : p->second; for (uint32_t r : B[i].refs) if (const auto q = rangP.find(r); q != rangP.end()) (tourne[r] ? s.n[i].rotation : s.n[i].position) = q->second; }
  for (size_t i = 0; i < s.n.size(); ++i) { int k = s.n[i].parent; for (size_t g = 0; k >= 0; k = s.n[size_t(k)].parent) if (++g > s.n.size()) return non("arbre en boucle"); }
  if (s.n.empty()) return non("aucun nœud");
  sortie = std::move(s); return true;
}
int Scene::images() const { return int(std::lround(duree * 30)) + 1; }
int Scene::trouver(const std::string& nom) const { for (size_t i = 0; i < n.size(); ++i) if (n[i].nom == nom) return int(i); return -1; }

static std::array<float, 4> valeur(const Piste& p, float t, bool rotation) {
  const size_t b = size_t(std::upper_bound(p.t.begin(), p.t.end(), t) - p.t.begin()); if (b == 0) return p.v.front(); if (b == p.t.size()) return p.v.back(); const auto &x = p.v[b - 1], &y = p.v[b]; const float w = (t - p.t[b - 1]) / std::max(1e-6f, p.t[b] - p.t[b - 1]);
  if (rotation) { const Quat q = anim::slerp(normer({x[0], x[1], x[2], x[3]}), normer({y[0], y[1], y[2], y[3]}), w); return {q.x, q.y, q.z, q.w}; } std::array<float, 4> r{}; for (size_t i = 0; i < 3; ++i) r[i] = x[i] + (y[i] - x[i]) * w; return r;
}
Pose evaluer(const Scene& s, float t) {
  Pose o; o.q.resize(s.n.size()); o.p.resize(s.n.size()); std::vector<char> fait(s.n.size(), 0);
  const auto poser = [&](auto&& moi, size_t i) -> void { if (fait[i]) return; const Noeud& n = s.n[i]; Quat q = n.q; Point p = n.t; if (n.rotation >= 0) { const auto v = valeur(s.p[size_t(n.rotation)], t, true); q = normer({v[0], v[1], v[2], v[3]}); } if (n.position >= 0) { const auto v = valeur(s.p[size_t(n.position)], t, false); p = {v[0], v[1], v[2]}; }
    if (n.parent >= 0) { const size_t k = size_t(n.parent); moi(moi, k); p = o.p[k] + anim::tourner(o.q[k], p); q = o.q[k] * q; } o.q[i] = q; o.p[i] = p; fait[i] = 1; };
  for (size_t i = 0; i < s.n.size(); ++i) poser(poser, i);
  for (size_t i = 0; i < s.n.size(); ++i) { o.q[i] = repere(o.q[i]); o.p[i] = repere(o.p[i]) * 0.01f; }   // les axes locaux des os changent aussi de nom : (−x, z, y)
  return o;
}

bool extraire(const Scene& s, bool fin, Maniement& m, std::string& err) {
  enum { T0, T1, T2, T3, ARME, MD, MG, MAJ, IND, AUR, NB }; static const char* const NOMS[NB] = {"Spine1", "Spine2", "Neck", "Head", "right_weapon_align", "RightHand", "LeftHand", "LeftHandMiddle1", "LeftHandIndex1", "LeftHandPinky1"}; size_t k[NB];
  for (size_t i = 0; i < NB; ++i) { const int r = s.trouver(NOMS[i]); if (r < 0) { err = std::string("diesel : os absent : ") + NOMS[i]; return false; } k[i] = size_t(r); }
  const int n = s.images(); const Pose g = evaluer(s, fin ? s.duree : 0); const Quat ga = g.q[k[ARME]]; Maniement r; r.nom = m.nom; r.poignet = anim::tourner(inverse(ga), g.p[k[MD]] - g.p[k[ARME]]);
  for (int i = 0; i < n; ++i) { const Pose p = evaluer(s, std::min(s.duree, float(i) / 30)); Image x; for (size_t b = 0; b < 4; ++b) x.tronc[b] = normer(p.q[k[b]] * inverse(g.q[k[b]]));
    x.arme = p.q[k[ARME]]; const Quat inv = inverse(x.arme); x.poignetD = p.p[k[MD]] - g.p[k[MD]]; x.prise = anim::tourner(inv, p.p[k[MD]] - p.p[k[ARME]]); x.mainG = anim::tourner(inv, p.p[k[MG]] - p.p[k[ARME]]);
    const Point d = anim::unite(p.p[k[MAJ]] - p.p[k[MG]]), c = p.p[k[AUR]] - p.p[k[IND]]; x.doigts = anim::tourner(inv, d); x.paume = anim::tourner(inv, anim::unite(anim::croix(c, d))); r.images.push_back(x); }
  m = std::move(r); return true;
}

std::vector<uint8_t> ecrire(const std::vector<Maniement>& L) {
  std::vector<uint8_t> o; const auto val = [&](const auto& v) { const auto* p = reinterpret_cast<const uint8_t*>(&v); o.insert(o.end(), p, p + sizeof v); }; val(uint32_t(0x4d575247)); val(uint32_t(1)); val(uint32_t(L.size()));
  static_assert(sizeof(Image) == 35 * sizeof(float)); for (const Maniement& m : L) { val(uint32_t(m.nom.size())); o.insert(o.end(), m.nom.begin(), m.nom.end()); val(m.poignet); val(uint32_t(m.images.size())); for (const Image& i : m.images) val(i); } return o;
}
bool lire(std::span<const uint8_t> o, std::vector<Maniement>& L, std::string& err) {
  Lit l{o}; if (l.val<uint32_t>() != 0x4d575247 || l.val<uint32_t>() != 1) { err = "maniement : « GRWM » version 1 attendu"; return false; } const uint32_t n = l.val<uint32_t>(); std::vector<Maniement> r;
  for (uint32_t i = 0; i < n && l.ok; ++i) { Maniement m; const uint32_t t = l.val<uint32_t>(); if (!l.ok || o.size() - l.p < t) { l.ok = false; break; } m.nom.assign(o.begin() + long(l.p), o.begin() + long(l.p + t)); l.p += t; m.poignet = l.val<Point>(); const uint32_t k = l.val<uint32_t>(); if (!l.ok || k < 1 || (o.size() - l.p) / sizeof(Image) < k) { l.ok = false; break; }
    for (uint32_t j = 0; j < k; ++j) m.images.push_back(l.val<Image>());
    r.push_back(std::move(m)); }
  if (!l.ok || l.p != o.size()) { err = "maniement : fichier tronqué"; return false; } L = std::move(r); return true;
}
}  // namespace wr::graw

#include <wr/wr_mgs2.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace wr::mgs2 {
using namespace wr::anim;
namespace {
template <class T> bool lis(Octets b, size_t p, T& v) { if (p > b.size() || b.size() - p < sizeof(T)) return false; std::memcpy(&v, b.data() + p, sizeof(T)); return true; }

// Quaternion sur 6 octets : quatre entiers signés de 12 bits (x, y, z, w), unité 2047.
Quat quat12(const uint8_t* p) {
  uint64_t v = 0; for (int i = 0; i < 6; ++i) v |= uint64_t(p[i]) << (8 * i);
  const auto c = [&](int k) { const int x = int(v >> (12 * k) & 0xFFF); return float(x > 2047 ? x - 4096 : x) / 2047.f; };
  return {c(0), c(1), c(2), c(3)};
}
float demi(uint16_t h) {
  const int e = h >> 10 & 31, m = h & 1023; const float s = h & 0x8000 ? -1.f : 1.f;
  return s * (e ? std::ldexp(float(1024 + m), e - 25) : std::ldexp(float(m), -24));
}
// Position sur 6 octets : trois demi-flottants, unité 128 mm (MESURÉ : hauteur du bassin contre hauteur des pieds).
Point pos16(const uint8_t* p) { uint16_t v[3]; std::memcpy(v, p, 6); return {demi(v[0]) * 0.128f, demi(v[1]) * 0.128f, demi(v[2]) * 0.128f}; }

constexpr uint64_t SECTEUR = 2048;
bool etendue(const Lecteur& l, uint32_t s, uint32_t n, std::vector<uint8_t>& b) { b.resize(n); return n == 0 || l(uint64_t(s) * SECTEUR, b.data(), n); }
}  // namespace

bool lireFichierDisque(const Lecteur& l, const std::string& chemin, std::vector<uint8_t>& sortie, std::string& err) {
  uint8_t v[2048]; if (!l(16 * SECTEUR, v, sizeof v) || std::memcmp(v + 1, "CD001", 5) != 0) { err = "image ISO 9660 à secteurs de 2048 octets attendue"; return false; }
  uint32_t s = 0, n = 0; lis(Octets(v), 158, s); lis(Octets(v), 166, n);
  std::vector<uint8_t> d; size_t a = 0;
  while (a < chemin.size()) {
    const size_t f = std::min(chemin.find('/', a), chemin.size()); const std::string nom = chemin.substr(a, f - a); a = f + 1; if (nom.empty()) continue;
    if (n > (64u << 20) || !etendue(l, s, n, d)) { err = chemin + " : répertoire illisible"; return false; }
    bool vu = false;
    for (size_t q = 0; q < d.size() && !vu;) {
      const size_t r = d[q]; if (r == 0) { q = (q / SECTEUR + 1) * SECTEUR; continue; }
      if (r < 34 || q + r > d.size() || 33u + d[q + 32] > r) break;
      std::string x(reinterpret_cast<const char*>(&d[q + 33]), d[q + 32]); x = x.substr(0, x.find(';'));
      if (x == nom) { lis(Octets(d), q + 2, s); lis(Octets(d), q + 10, n); vu = true; }
      q += r; }
    if (!vu) { err = chemin + " : absent de l'image"; return false; }
  }
  if (n > (512u << 20) || !etendue(l, s, n, sortie)) { err = chemin + " : lecture impossible"; return false; }
  return true;
}

// .dar : nombre, puis pour chaque fichier nom terminé par 0 (aligné sur 4), taille, données alignées sur 16, un octet nul.
bool trouverDar(Octets b, const std::string& nom, Octets& sortie, std::string& err) {
  uint32_t n = 0; size_t q = 4; if (!lis(b, 0, n)) { err = "archive .dar tronquée"; return false; }
  for (uint32_t i = 0; i < n; ++i) {
    size_t e = q; while (e < b.size() && b[e]) ++e;
    uint32_t t = 0; const size_t p = (e + 4) & ~size_t(3), d = (p + 4 + 15) & ~size_t(15);
    if (e >= b.size() || !lis(b, p, t) || d > b.size() || b.size() - d < t) { err = "archive .dar abîmée"; return false; }
    if (nom.size() == e - q && std::memcmp(nom.data(), b.data() + q, e - q) == 0) { sortie = b.subspan(d, t); return true; }
    q = d + t + 1; }
  err = nom + " : absent de l'archive .dar"; return false;
}

// .kmy : en-tête de 64 octets (nombre d'os en 8), puis 64 octets par os : décalage en 32, parent en 44.
bool lireSquelette(Octets b, Squelette& s, std::string& err) {
  uint32_t n = 0; if (!lis(b, 8, n) || n < OS_MGS2) { err = ".kmy : 21 os attendus"; return false; }
  for (int i = 0; i < OS_MGS2; ++i) { float d[3]; int32_t p = 0; const size_t o = 64 + 64 * size_t(i);
    if (!lis(b, o + 32, d) || !lis(b, o + 44, p) || p >= i || (i == 0) != (p < 0)) { err = ".kmy : os " + std::to_string(i) + " illisible"; return false; }
    s.parent[size_t(i)] = p; s.decalage[size_t(i)] = {d[0] / 1000, d[1] / 1000, d[2] / 1000}; }
  return true;
}

// .mar : « MARa », os, mouvements, taille de la table (en-tête compris), table (position, taille). Mouvement : en-tête de 44 octets, début de
// chaque piste d'os (mots de 16 bits depuis h[4]), puis racine (position de repos + clés) et pistes. Clé : durée (1 octet), valeur (6), contrôle (6).
bool lireMar(Octets b, std::vector<Mouvement>& M, std::string& err) {
  uint32_t t[4]; if (!lis(b, 0, t) || std::memcmp(b.data(), "MARa", 4) != 0 || t[1] != OS_MGS2 || t[2] > 4096 || t[3] < 16 + 8 * t[2]) { err = ".mar : en-tête inattendu"; return false; }
  std::vector<Mouvement> r(t[2]);
  for (size_t i = 0; i < r.size(); ++i) {
    const auto rate = [&](const char* q) { err = ".mar : mouvement " + std::to_string(i) + " : " + q; return false; };
    uint32_t e[2], h[11], piste[OS_MGS2]; Mouvement& m = r[i];
    if (!lis(b, 16 + 8 * i, e) || uint64_t(t[3]) + e[0] + e[1] > b.size()) return rate("hors du fichier");
    const Octets d = b.subspan(size_t(t[3]) + e[0], e[1]);
    if (!lis(d, 0, h) || !lis(d, 44, piste) || h[6] != OS_MGS2 || h[3] < 1 || h[3] > 100000) return rate("en-tête");
    m.images = int(h[3]); m.boucle = h[1] & 0x10000;
    const auto cles = [&](size_t p, auto&& ajoute) { int s = 0; while (s < m.images) { if (p > d.size() || d.size() - p < 13 || d[p] == 0) return false; s += d[p]; ajoute(s, &d[p + 1], &d[p + 7]); p += 13; } return s == m.images; };
    if (!cles(size_t(h[4]) + 6, [&](int s, const uint8_t* a, const uint8_t* c) { m.racine.push_back({s, pos16(a), pos16(c)}); })) return rate("racine");
    for (size_t k = 0; k < OS_MGS2; ++k) if (!cles(size_t(h[4]) + 2 * size_t(piste[k]), [&](int s, const uint8_t* a, const uint8_t* c) { m.rot[k].push_back({s, normer(quat12(a)), normer(quat12(c))}); })) return rate("piste");
  }
  M = std::move(r); return true;
}

Pose evaluer(const Squelette& s, const Mouvement& m, float t) {
  const auto segment = [t](const auto& K, size_t& i, float& u) { i = 0; while (i + 2 < K.size() && float(K[i + 1].t) <= t) ++i;
    u = K.size() < 2 ? 0 : std::clamp((t - float(K[i].t)) / float(K[i + 1].t - K[i].t), 0.f, 1.f); return K.size() < 2 ? i : i + 1; };
  Pose p; size_t i; float u; { const size_t j = segment(m.racine, i, u); const ClePos &a = m.racine[i], &b = m.racine[j]; const float d = float(b.t - a.t), v = u * u, w = v * u;
    p.racine = a.p * (2 * w - 3 * v + 1) + a.tangente * ((w - 2 * v + u) * d) + b.p * (3 * v - 2 * w) + b.tangente * ((w - v) * d); }
  std::array<Quat, OS_MGS2> g;
  for (size_t k = 0; k < OS_MGS2; ++k) { const size_t j = segment(m.rot[k], i, u); const CleRot &a = m.rot[k][i], &b = m.rot[k][j];
    const Quat q = slerp(slerp(a.q, b.q, u), slerp(a.controle, b.controle, u), 2 * u * (1 - u));   // SQUAD
    if (s.parent[k] < 0) { g[k] = q; p.os[k] = p.racine; } else { const size_t r = size_t(s.parent[k]); g[k] = g[r] * q; p.os[k] = p.os[r] + tourner(g[r], s.decalage[k]); } }
  p.q = g; return p;
}

namespace {
// Deux os de a vers but, coude ou genou du côté de `pli` (point source de l'articulation, ramené en a). Rend la distance qui manque pour l'atteindre.
float deuxOs(Point a, Point but, Point pli, float l1, float l2, Point& milieu, Point& fin) {
  const Point v = but - a; const float d0 = norme(v), d = std::clamp(d0, std::fabs(l1 - l2) + 1e-4f, l1 + l2 - 1e-4f); const Point u = unite(v);
  const float x = (l1 * l1 - l2 * l2 + d * d) / (2 * d), h = std::sqrt(std::max(0.f, l1 * l1 - x * x));
  Point n = pli - u * dot(pli, u); n = norme(n) > 1e-4f ? unite(n) : unite(Point{0, 0, 1} - u * u.z);
  milieu = a + u * x + n * h; fin = a + u * d; return std::fabs(d - d0);
}
}  // namespace

// Directions prises sur la source, longueurs sur la cible. Les chevilles sont placées par IK sur la trajectoire source mise à l'échelle des jambes :
// un pied immobile dans la source le reste. mainsJointes : la main gauche garde son écart à la droite (arme tenue à deux mains).
PoseCible recaler(const Squelette& s, const Pose& p, const Cible& c, bool mainsJointes) {
  enum { BASSIN = 0, TORSE = 2, BRAS_D = 4, COUDE_D, MAIN_D, BRAS_G = 8, COUDE_G, MAIN_G, TETE = 12, CUISSE_D, TIBIA_D, PIED_D, CUISSE_G = 17, TIBIA_G, PIED_G };
  const auto& o = p.os; const auto dec = [&](int i) { return s.decalage[size_t(i)]; };
  const float solSrc = -(dec(20).y), jambeSrc = -(dec(CUISSE_G).y + dec(TIBIA_G).y + dec(PIED_G).y), k = (c.bassinHanches * 0.952f + c.cuisse + c.tibia) / jambeSrc;   // 0,952 : inclinaison bassin → hanches de la source
  const auto hauteur = [&](float y) { return y < solSrc ? y * c.chevilleSol / solSrc : c.chevilleSol + (y - solSrc) * k; };
  const Point B{o[BASSIN].x * k, hauteur(o[BASSIN].y), o[BASSIN].z * k};
  PoseCible r; r.racine = {B.x, 0, B.z}; auto& q = r.os; const Point b{0, B.y, 0}; q[0] = b;
  q[1] = b + unite(o[TORSE] - o[BASSIN]) * c.bassinPoitrine;
  q[2] = q[1] + unite(o[TETE] - o[TORSE]) * c.poitrineTete;
  const auto paire = [&](Point base, Point src, Point g, Point d, float demiL, float haut, Point& G, Point& D) { const Point m = base + ((g + d) * 0.5f - src) * haut, l = (g - d) * demiL; G = m + l; D = m - l; };
  // rapports cible / source au repos : les hanches sont rigides, les épaules suivent les clavicules animées
  const Point hg = dec(CUISSE_G), hd = dec(CUISSE_D), eg = dec(7) + dec(BRAS_G), ed = dec(3) + dec(BRAS_D);
  paire(b, o[BASSIN], o[CUISSE_G], o[CUISSE_D], c.demiHanches / norme(hg - hd), c.bassinHanches / norme((hg + hd) * 0.5f), q[3], q[6]);
  paire(q[1], o[TORSE], o[BRAS_G], o[BRAS_D], c.demiEpaules / norme(eg - ed), c.poitrineEpaules / norme((eg + ed) * 0.5f), q[9], q[12]);
  const auto jambe = [&](size_t g, size_t i, int cu, int ti, int pi) { const Point a = o[size_t(pi)], but{(a.x - o[BASSIN].x) * k, hauteur(a.y), (a.z - o[BASSIN].z) * k};
    r.manque[g] = deuxOs(q[i], but, o[size_t(ti)] - o[size_t(cu)], c.cuisse, c.tibia, q[i + 1], q[i + 2]); };
  jambe(0, 3, CUISSE_G, TIBIA_G, PIED_G); jambe(1, 6, CUISSE_D, TIBIA_D, PIED_D);
  const auto bras = [&](size_t i, int e, int co, int ma) { q[i + 1] = q[i] + unite(o[size_t(co)] - o[size_t(e)]) * c.bras; q[i + 2] = q[i + 1] + unite(o[size_t(ma)] - o[size_t(co)]) * c.avantBras; };
  bras(12, BRAS_D, COUDE_D, MAIN_D); bras(9, BRAS_G, COUDE_G, MAIN_G);
  if (mainsJointes) r.manque[2] = deuxOs(q[9], q[14] + (o[MAIN_G] - o[MAIN_D]), o[COUDE_G] - o[BRAS_G], c.bras, c.avantBras, q[10], q[11]);
  return r;
}

PoseOs versRotations(const Armature& a, const Squelette& s, const Pose& p, const PoseCible& c, bool mainsJointes) {
  PoseOs r; r.q = a.repos; r.bassin = {}; const Monde z = deployer(a, r);
  // os cible, os source, et direction (os → enfant) dans les deux squelettes au repos ; enfant −1 : pas de direction, même orientation au repos
  struct Lien { int os, src, enfant, enfantSrc; };
  static constexpr Lien L[] = {{BASSIN_, 0, -1, -1}, {CUISSE_G, 17, TIBIA_G, 18}, {TIBIA_G, 18, PIED_G, 19}, {PIED_G, 19, -1, -1}, {CUISSE_D, 13, TIBIA_D, 14}, {TIBIA_D, 14, PIED_D, 15}, {PIED_D, 15, -1, -1},
    {VENTRE, 1, POITRINE, 2}, {POITRINE, 2, COU, 11}, {COU, 11, CRANE, 12}, {CRANE, 12, -1, -1}, {EPAULE_G, 7, BRAS_G_, 8}, {BRAS_G_, 8, AVANT_BRAS_G, 9}, {AVANT_BRAS_G, 9, MAIN_G, 10}, {MAIN_G, 10, -1, -1},
    {EPAULE_D, 3, BRAS_D_, 4}, {BRAS_D_, 4, AVANT_BRAS_D, 5}, {AVANT_BRAS_D, 5, MAIN_D, 6}, {MAIN_D, 6, -1, -1}};
  std::array<Quat, NB_OS> w = z.q; std::array<Quat, NB_OS> repli{};
  for (const Lien& l : L) { const size_t i = size_t(l.os); Quat au{}; if (l.enfant >= 0) au = arc(z.p[size_t(l.enfant)] - z.p[i], s.decalage[size_t(l.enfantSrc)]); else if (l.os == MAIN_G || l.os == MAIN_D) au = repli[i - 1];   // la main suit l'avant-bras
    repli[i] = au; w[i] = p.q[size_t(l.src)] * au * z.q[i]; }
  w[HANCHE] = w[BASSIN_] * a.repos[HANCHE];
  r.q[0] = w[0]; for (size_t i = 1; i < NB_OS; ++i) r.q[i] = normer(inverse(w[size_t(a.parent[i])]) * w[i]);
  r.bassin = c.os[0]; ikDeuxOs(a, r, CUISSE_G, TIBIA_G, PIED_G, c.os[5]); ikDeuxOs(a, r, CUISSE_D, TIBIA_D, PIED_D, c.os[8]);
  if (mainsJointes) { const Monde m = deployer(a, r); ikDeuxOs(a, r, BRAS_G_, AVANT_BRAS_G, MAIN_G, m.p[MAIN_D] + (p.os[10] - p.os[6])); }
  return r;
}
}  // namespace wr::mgs2

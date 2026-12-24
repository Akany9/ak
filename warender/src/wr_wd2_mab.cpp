#include <wr/wr_wd2.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace wr::wd2 {
using namespace wr::anim;
namespace {
using Octets = std::span<const uint8_t>;
template <class T> bool lis(Octets b, size_t p, T& v) { if (p > b.size() || b.size() - p < sizeof(T)) return false; std::memcpy(&v, b.data() + p, sizeof(T)); return true; }
constexpr float METRE = 3276.7f;                                               // unités des translations animées : dixièmes de millième (32767 = 10 m), MESURÉ sur le bassin au repos

struct Bits {                                                                  // bit de poids faible d'abord
  Octets b; size_t i = 0; bool court = false;
  uint32_t lire(int n) { uint32_t v = 0; if (i + size_t(n) > b.size() * 8) { court = true; return 0; } for (int k = 0; k < n; ++k, ++i) v |= uint32_t(b[i >> 3] >> (i & 7) & 1) << k; return v; }
};
struct Format { bool rotation; int bits; float echelle; };                     // une piste d'un flux

// Un flux est coupé en blocs de `parBloc` clés, précédés de la table de leurs débuts. Dans un bloc, piste après piste :
//   masque des composantes constantes (3 bits) ; rotation : un bit « signes présents » et le rang de la composante omise (2 bits), puis un signe par clé ;
//   composante constante : 16 bits sur −1..1 ; variable : étendue (8 bits, /127,5 au plus fort), minimum (8 bits, /127 − 1), puis une valeur par clé.
bool lireFlux(Octets b, size_t cles, size_t parBloc, const std::vector<Format>& F, std::vector<std::vector<std::array<float, 4>>>& R) {
  R.assign(F.size(), {}); const size_t nb = (cles + parBloc - 1) / parBloc;
  for (size_t k = 0; k < nb; ++k) { uint32_t a, z; if (!lis(b, 4 * k, a) || !lis(b, 4 * k + 4, z) || (k == 0 && a != 4 * (nb + 1)) || a > z || z > b.size()) return false;
    Bits s{b.subspan(a, z - a)}; const size_t n = std::min(parBloc, cles - k * parBloc);
    for (size_t f = 0; f < F.size(); ++f) { const uint32_t tete = s.lire(F[f].rotation ? 6 : 3), signes = F[f].rotation && (tete & 8) ? s.lire(int(n)) : 0; float v[3][32];
      for (int c = 0; c < 3; ++c) { const uint32_t h = s.lire(16); if (tete >> c & 1) { std::fill_n(v[c], n, (float(h) - 32768) / 32767); continue; }
        const float mini = float(h & 255) / 127 - 1, pas = float(h >> 8) / 127.5f / float((uint32_t(1) << F[f].bits) - 1); for (size_t i = 0; i < n; ++i) v[c][i] = mini + pas * float(s.lire(F[f].bits)); }
      if (s.court) return false;
      for (size_t i = 0; i < n; ++i) { std::array<float, 4> q{v[0][i], v[1][i], v[2][i], 0};
        if (F[f].rotation) { const size_t om = tete >> 4 & 3; const float w = std::sqrt(std::max(0.f, 1 - q[0] * q[0] - q[1] * q[1] - q[2] * q[2])); for (size_t j = 3; j > om; --j) q[j] = q[j - 1]; q[om] = signes >> i & 1 ? -w : w; }
        else for (int c = 0; c < 3; ++c) q[size_t(c)] *= F[f].echelle;
        R[f].push_back(q); } }
    if (s.b.size() * 8 - s.i > 8) return false; }                              // le bloc doit être consommé entièrement : un format mal compris ne passe pas
  return true;
}
Quat quat(const std::array<float, 4>& v) { return normer({v[0], v[1], v[2], v[3]}); }
Quat quat15(const uint16_t (&a)[3]) {                                          // rotation constante : trois composantes de 15 bits sur ±√½, rang de l'omise dans les bits hauts
  std::array<float, 4> q{}; float r = 1; for (size_t i = 0; i < 3; ++i) { q[i] = (float(a[i] & 0x7fff) - 16383) / 16383 * 0.70710678f; r -= q[i] * q[i]; }
  const size_t om = size_t(a[0] >> 15 | (a[1] >> 15) << 1); for (size_t j = 3; j > om; --j) q[j] = q[j - 1]; q[om] = std::sqrt(std::max(0.f, r)); return quat(q);
}
}  // namespace

uint32_t crc32(const std::string& nom) { uint32_t c = ~0u; for (char x : nom) { c ^= uint8_t(x); for (int k = 0; k < 8; ++k) c = c >> 1 ^ (0xEDB88320u & (0u - (c & 1))); } return ~c; }

// En-tête de 0x78 octets : nombres d'os, de clés de racine (rotation, translation), de rotations et translations constantes puis animées (0x30, u16) ;
// débuts des sections comptés depuis 0x10 (0x40, u32) ; empreintes d'os ; un drapeau par os (bits 0-3 : largeur − 1, 4-5 et 6-7 : rotation et translation, 1 animée, 3 constante).
bool lireMab(Octets b, Mab& sortie, std::string& err) {
  Mab m; if (!lireEnteteMab(b, m.e, err)) return false;
  const auto rate = [&](const char* q) { err = std::string(".mab : ") + q; return false; };
  uint16_t n[8]; uint32_t o[14]; if (!lis(b, 0x30, n) || !lis(b, 0x40, o)) return rate("en-tête court");
  const size_t os = n[0], kq = n[1], kt = n[2], rc = n[3], tc = n[4], ra = n[5], ta = n[6], cles = size_t(o[12]) + 1;
  if (rc + ra != os || !kq || !kt || cles < 2 || cles > size_t(m.e.images) || kq > cles || kt > cles) return rate("nombres de pistes ou de clés");
  const auto section = [&](size_t i) { const size_t d = o[i] ? size_t(o[i]) + 16 : b.size(); size_t f = b.size(); for (size_t k = 1; k < 11; ++k) if (o[k] && size_t(o[k]) + 16 > d) f = std::min(f, size_t(o[k]) + 16); return d < f ? b.subspan(d, f - d) : Octets{}; };
  const Octets drapeaux = b.size() > 0x78 + 5 * os ? b.subspan(0x78 + 4 * os, os) : Octets{}; if (drapeaux.size() != os) return rate("os");
  for (size_t i = 0; i < cles; ++i) { uint16_t t; if (!lis(section(1), 2 * i, t) || (i ? int(t) <= m.cles.back() : t != 0)) return rate("clés"); m.cles.push_back(t); }
  if (m.cles.back() != m.e.images - 1) return rate("dernière clé");
  std::vector<Format> T; for (size_t i = 0; i <= ta; ++i) { uint32_t x; if (!lis(section(2), 4 * i, x) || (x & 255) < 1 || (x & 255) > 16) return rate("échelles"); T.push_back({false, int(x & 255), float(x >> 8) / METRE}); }   // la première est celle de la racine
  std::vector<std::vector<std::array<float, 4>>> v;
  if (!lireFlux(section(3), kq, 32, {{true, 16, 1}}, v)) return rate("rotation de la racine");
  for (const auto& q : v[0]) m.racineQ.push_back(quat(q));
  if (!lireFlux(section(4), kt, 32, {T[0]}, v)) return rate("déplacement de la racine");
  for (const auto& p : v[0]) m.racine.push_back({p[0], p[1], p[2]});
  std::vector<Format> R; size_t nc = 0, na = 0, vc = 0, va = 0; m.os.resize(os);
  for (size_t i = 0; i < os; ++i) { lis(b, 0x78 + 4 * i, m.os[i].crc); const int r = drapeaux[i] >> 4 & 3, t = drapeaux[i] >> 6; if (r != 1 && r != 3) return rate("drapeau d'os");
    if (r == 1) R.push_back({true, (drapeaux[i] & 15) + 1, 1}); else ++nc; if (t == 3) ++vc; else if (t == 1) ++va; else if (t) return rate("drapeau d'os"); }
  if (nc != rc || R.size() != ra || va != ta || (o[7] && vc != tc)) return rate("drapeaux et nombres de pistes");
  std::vector<std::vector<std::array<float, 4>>> vr, vt;
  if (ra && !lireFlux(section(7), cles, 8, R, vr)) return rate("rotations");
  T.erase(T.begin()); if (ta && !lireFlux(section(8), cles, 8, T, vt)) return rate("translations");
  nc = na = vc = va = 0;
  for (size_t i = 0; i < os; ++i) { const int r = drapeaux[i] >> 4 & 3, t = drapeaux[i] >> 6;
    if (r == 3) { uint16_t a[3]; if (!lis(section(5), 6 * nc++, a)) return rate("rotations constantes"); m.os[i].q = {quat15(a)}; } else { for (const auto& q : vr[na]) m.os[i].q.push_back(quat(q)); ++na; }
    if (t == 3) { int16_t a[3]; if (!lis(section(6), 6 * vc++, a)) return rate("translations constantes"); m.os[i].t = {Point{float(a[0]), float(a[1]), float(a[2])} * (1 / 32767.f)}; }
    else if (t == 1) { for (const auto& p : vt[va]) m.os[i].t.push_back({p[0], p[1], p[2]}); ++va; } }
  redresser(m); sortie = std::move(m); return true;
}

// Bloc des nœuds : nombre, puis par nœud 100 (u32), décalage, échelle, quaternion, parent (u16, 0xffff : racine), rang (u16), CRC32 du nom, longueur, nom. Le début
// n'est pas donné par l'en-tête : on le cherche, et la somme de contrôle de chaque nom confirme la lecture.
bool lireSquelette(Octets b, std::vector<Noeud>& sortie, std::string& err) {
  if (b.size() < 128 || std::memcmp(b.data(), "MOEG", 4) != 0) { err = ".xbg « GEOM » attendu"; return false; }
  for (size_t d = 8; d + 60 < b.size(); d += 4) { uint32_t n, c; uint16_t p; if (!lis(b, d, n) || !lis(b, d + 4, c) || !lis(b, d + 48, p) || n < 2 || n > 1024 || c != 100 || p != 0xffff) continue;
    std::vector<Noeud> s; size_t i = d + 4;
    while (s.size() < n) { float f[10]; uint16_t h[2]; uint32_t e[2]; if (!lis(b, i + 4, f) || !lis(b, i + 44, h) || !lis(b, i + 48, e) || e[1] < 1 || e[1] > 128 || b.size() - i < 56 + e[1]) break;
      Noeud x; x.nom.assign(reinterpret_cast<const char*>(b.data()) + i + 56, e[1] - 1); x.crc = e[0]; x.parent = h[0] == 0xffff ? -1 : int(h[0]); x.t = {f[0], f[1], f[2]}; x.q = normer({f[6], f[7], f[8], f[9]});
      if (x.crc != crc32(x.nom) || x.parent >= int(s.size()) || (x.parent < 0) != s.empty()) break;
      s.push_back(std::move(x)); i += 56 + ((e[1] + 3) & ~3u); }
    if (s.size() == n) { sortie = std::move(s); return true; } }
  err = ".xbg : squelette introuvable"; return false;
}

void redresser(Mab& m) {
  if (m.racineQ.empty() || tourner(m.racineQ[0], {0, 0, 1}).z < 0.7f) return;
  const Quat r = {-0.70710678f, 0, 0, 0.70710678f}; for (Quat& q : m.racineQ) q = r * q; for (Point& p : m.racine) p = tourner(r, p);
}

PoseMab evaluer(const std::vector<Noeud>& s, const Mab& m, float image) {
  const float t = std::clamp(image, 0.f, float(m.cles.back())); size_t i = 0; while (i + 2 < m.cles.size() && float(m.cles[i + 1]) <= t) ++i;
  const float u = std::clamp((t - float(m.cles[i])) / float(m.cles[i + 1] - m.cles[i]), 0.f, 1.f);
  const auto point = [&](const std::vector<Point>& v) { const Point a = v[std::min(i, v.size() - 1)], b = v[std::min(i + 1, v.size() - 1)]; return a * (1 - u) + b * u; };   // piste plus courte que les clés : la dernière valeur tient
  const auto rot = [&](const std::vector<Quat>& v) { return slerp(v[std::min(i, v.size() - 1)], v[std::min(i + 1, v.size() - 1)], u); };
  PoseMab r; r.racine = point(m.racine); r.racineQ = rot(m.racineQ); r.p.resize(s.size()); r.q.resize(s.size());
  for (size_t k = 0; k < s.size(); ++k) { Point d = s[k].t; Quat q = s[k].q; for (const PisteMab& p : m.os) if (p.crc == s[k].crc) { if (!p.q.empty()) q = rot(p.q); if (!p.t.empty()) d = point(p.t); break; }
    if (s[k].parent < 0) { r.p[k] = r.racine; r.q[k] = r.racineQ; } else { const size_t a = size_t(s[k].parent); r.q[k] = r.q[a] * q; r.p[k] = r.p[a] + tourner(r.q[a], d); } }
  return r;
}

static const Quat DEBOUT = {0, 0.70710678f, 0.70710678f, 0};                  // le modèle a le haut en +z et regarde vers +y : l'amène debout, face à +z

bool preparer(const std::vector<Noeud>& s, const Armature& a, float chevilleCible, Recalage& sortie, std::string& err, bool droit) {
  static constexpr const char* NOMS[NB_OS] = {"Pelvis", "Pelvis", "L Thigh", "L Calf", "L Foot", "R Thigh", "R Calf", "R Foot", "Spine", "Spine2", "Neck", "Head", "L Clavicle", "L UpperArm", "L Forearm", "L Hand", "R Clavicle", "R UpperArm", "R Forearm", "R Hand"};
  static constexpr int ENFANT[NB_OS] = {-1, -1, TIBIA_G, PIED_G, -1, TIBIA_D, PIED_D, -1, POITRINE, COU, CRANE, -1, BRAS_G_, AVANT_BRAS_G, MAIN_G, -1, BRAS_D_, AVANT_BRAS_D, MAIN_D, -1};   // os dont la direction doit suivre la source
  Recalage r; std::vector<Point> p(s.size()); std::vector<Quat> q(s.size());
  for (size_t i = 0; i < s.size(); ++i) { if (s[i].parent < 0) { q[i] = DEBOUT * s[i].q; p[i] = tourner(DEBOUT, s[i].t); } else { const size_t k = size_t(s[i].parent); q[i] = q[k] * s[i].q; p[i] = p[k] + tourner(q[k], s[i].t); } }
  for (size_t i = 0; i < NB_OS; ++i) { const auto f = std::find_if(s.begin(), s.end(), [&](const Noeud& n) { return n.nom == NOMS[i]; }); if (f == s.end()) { err = std::string("squelette : os « ") + NOMS[i] + " » absent"; return false; } r.src[i] = int(f - s.begin()); if (i == HANCHE) if (const auto h = std::find_if(s.begin(), s.end(), [](const Noeud& n) { return n.nom == "Hips"; }); h != s.end()) r.src[i] = int(h - s.begin()); }
  PoseOs z; z.q = a.repos; const Monde m = deployer(a, z); const auto src = [&](int i) { return p[size_t(r.src[size_t(i)])]; }; Quat au[NB_OS];
  for (size_t i = 0; i < NB_OS; ++i) { const int e = droit && i >= VENTRE && i <= COU ? -1 : ENFANT[i]; if (e >= 0) au[i] = arc(m.p[size_t(e)] - m.p[i], src(e) - src(int(i))); else if (i == MAIN_G || i == MAIN_D) au[i] = au[i - 1];   // la main suit l'avant-bras ; les pieds, à plat des deux côtés, gardent leur repos
    r.corr[i] = inverse(q[size_t(r.src[i])]) * au[i] * m.q[i]; }
  const float js = norme(src(TIBIA_G) - src(CUISSE_G)) + norme(src(PIED_G) - src(TIBIA_G)), jc = norme(a.t[TIBIA_G]) + norme(a.t[PIED_G]); if (js < 0.1f || jc < 0.1f) { err = "squelette : jambe sans longueur"; return false; }
  r.jambes = jc / js; r.chevilleSrc = src(PIED_G).y; r.chevilleCible = chevilleCible; sortie = r; return true;
}

PoseRecalee recaler(const Recalage& r, const Armature& a, const PoseMab& p) {
  PoseRecalee o; const Point avant = tourner(p.racineQ * inverse(DEBOUT), {0, 0, 1}); o.lacet = std::atan2(avant.x, avant.z); const Quat c = autour({0, 1, 0}, -o.lacet);
  const auto src = [&](int i) { return p.p[size_t(r.src[size_t(i)])]; }; std::array<Quat, NB_OS> w;
  for (size_t i = 0; i < NB_OS; ++i) w[i] = c * p.q[size_t(r.src[i])] * r.corr[i];
  o.pose.q[0] = normer(w[0]); for (size_t i = 1; i < NB_OS; ++i) o.pose.q[i] = normer(inverse(w[size_t(a.parent[i])]) * w[i]);
  const auto hauteur = [&](float y) { return p.racine.y + r.chevilleCible + (y - p.racine.y - r.chevilleSrc) * r.jambes; };   // au-dessus du sol du moment, à l'échelle des jambes
  // Le centre des hanches est commun ; le « bassin » de la cible est 14 cm au-dessus, celui de la source presque à leur niveau.
  const Point hs = (src(CUISSE_G) + src(CUISSE_D)) * 0.5f, hc = tourner(o.pose.q[0], a.t[HANCHE] + tourner(o.pose.q[HANCHE], (a.t[CUISSE_G] + a.t[CUISSE_D]) * 0.5f)), b = hs - tourner(inverse(c), hc);
  o.racine = {b.x, p.racine.y, b.z}; o.pose.bassin = {0, hauteur(hs.y) - hc.y, 0};
  if (r.ik) for (int k = 0; k < 2; ++k) { const int h = k ? CUISSE_D : CUISSE_G; Point but = tourner(c, src(h + 2) - b); but.y = hauteur(src(h + 2).y); o.manque[size_t(k)] = ikDeuxOs(a, o.pose, h, h + 1, h + 2, but); }
  return o;
}
}  // namespace wr::wd2

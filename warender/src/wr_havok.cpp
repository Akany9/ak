#include <wr/wr_havok.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>

namespace wr::havok {
namespace {
using anim::tourner; using anim::normer;
struct Objet { uint32_t type = 0; size_t position = 0; uint32_t nombre = 0; };
struct Fichier {   // arbre de sections (taille gros-boutiste, deux bits hauts réservés) ; un pointeur est un rang dans la table ITEM
  std::span<const uint8_t> b; size_t data = 0, finData = 0; std::vector<Objet> I;
  template <class T> T lit(size_t o) const { if (o + sizeof(T) > b.size()) throw std::runtime_error("fichier tronqué"); T x; std::memcpy(&x, &b[o], sizeof x); return x; }
  const Objet& vers(size_t o) const { const uint64_t k = lit<uint64_t>(o); if (k >= I.size()) throw std::runtime_error("pointeur hors table"); return I[size_t(k)]; }
  std::string texte(const Objet& o) const { std::string s; for (size_t i = o.position; i < b.size() && b[i] && s.size() < 120; ++i) s += char(b[i]); return s; }
  void sections(size_t o, size_t fin) { while (o + 8 <= fin) { const size_t n = (size_t(b[o] & 0x3f) << 24) | (size_t(b[o + 1]) << 16) | (size_t(b[o + 2]) << 8) | b[o + 3]; if (n < 8 || o + n > fin) throw std::runtime_error("section invalide"); const std::string t(reinterpret_cast<const char*>(&b[o + 4]), 4);
      if (t == "TAG0" || t == "INDX") sections(o + 8, o + n); else if (t == "DATA") { data = o + 8; finData = o + n; } else if (t == "ITEM") for (size_t i = o + 8; i + 12 <= o + n; i += 12) I.push_back({lit<uint32_t>(i) & 0xffffff, lit<uint32_t>(i + 4), lit<uint32_t>(i + 8)}); o += n; } }
  explicit Fichier(std::span<const uint8_t> d) : b(d) { if (d.size() < 16 || std::memcmp(&d[4], "TAG0", 4)) throw std::runtime_error("TAG0 attendu"); sections(0, d.size()); for (auto& o : I) o.position += data; if (!data || I.empty()) throw std::runtime_error("sections DATA ou ITEM absentes"); }
};
struct Flux {   // lecture d'un bloc compressé
  const Fichier& f; size_t debut, o; uint8_t u8() { return f.lit<uint8_t>(o++); } uint16_t u16() { const auto x = f.lit<uint16_t>(o); o += 2; return x; } float f32() { const auto x = f.lit<float>(o); o += 4; return x; } void caler(size_t n) { o = debut + (o - debut + n - 1) / n * n; }
  Quat quat(int genre) {   // trois composantes ; la plus grande, omise, se déduit de la norme
    double c[3]; int ou = 0; bool moins = false;
    if (genre == 1) { uint64_t v = 0; for (int k = 0; k < 5; ++k) v |= uint64_t(u8()) << (8 * k); for (int k = 0; k < 3; ++k) c[k] = (double(v >> (12 * k) & 4095) - 2047) * 0.000345436; ou = int(v >> 36 & 3); moins = v >> 38 & 1; }
    else if (genre == 2) { const uint16_t a = u16(), d = u16(), e = u16(); ou = (d >> 14 & 2) | (a >> 15 & 1); moins = e >> 15; const uint16_t w[3] = {a, d, e}; for (int k = 0; k < 3; ++k) c[k] = (double(w[k] & 32767) - 16383) * 0.000043161; }
    else if (genre == 5) { Quat q; q.x = f32(); q.y = f32(); q.z = f32(); q.w = f32(); return q; }
    else throw std::runtime_error("quantification de rotation inconnue : " + std::to_string(genre));
    const double w = std::sqrt(std::max(0.0, 1 - c[0] * c[0] - c[1] * c[1] - c[2] * c[2])) * (moins ? -1 : 1); double r[4]; for (int k = 0, j = 0; k < 4; ++k) r[k] = k == ou ? w : c[j++]; return {float(r[0]), float(r[1]), float(r[2]), float(r[3])}; }
};
struct Courbe { int n = 0, degre = 0; std::vector<uint8_t> noeuds;   // n : dernier point de contrôle
  void lire(Flux& f) { n = f.u16(); degre = f.u8(); if (degre < 1 || degre > 3 || n > 4096) throw std::runtime_error("courbe invalide"); noeuds.resize(size_t(n + degre + 2)); for (auto& k : noeuds) k = f.u8(); }
  int poids(float t, double* w) const { int k = degre; if (t >= float(noeuds[size_t(n) + 1])) k = n; else while (k < n && t >= float(noeuds[size_t(k) + 1])) ++k; w[0] = 1; for (int i = 1; i <= degre; ++i) { double m[5] = {}; for (int j = 0; j < i; ++j) { const double l = noeuds[size_t(k - i + 1 + j)], r = noeuds[size_t(k + 1 + j)], x = r > l ? w[j] / (r - l) : 0; m[j] += (r - t) * x; m[j + 1] += (t - l) * x; } std::copy(m, m + i + 1, w); } return k - degre; }
};
void vecteur(Flux& f, uint8_t types, int genre, float defaut, int images, const auto& pose) {   // position ou échelle : par axe, courbe, constante ou valeur par défaut
  Courbe c; std::vector<float> P[3]; float mi[3] = {}, ma[3] = {}, fixe[3] = {defaut, defaut, defaut}; const bool courbe = types & 0x70; if (courbe) { c.lire(f); f.caler(4); }
  for (int k = 0; k < 3; ++k) if (types >> (4 + k) & 1) { mi[k] = f.f32(); ma[k] = f.f32(); } else if (types >> k & 1) fixe[k] = f.f32();
  if (courbe) { for (int i = 0; i <= c.n; ++i) for (int k = 0; k < 3; ++k) if (types >> (4 + k) & 1) P[k].push_back(mi[k] + (ma[k] - mi[k]) * (genre ? float(f.u16()) / 65535 : float(f.u8()) / 255)); f.caler(4); }
  for (int i = 0; i < images; ++i) { float v[3] = {fixe[0], fixe[1], fixe[2]}; if (courbe) { double w[4]; const int d = c.poids(float(i), w); for (int k = 0; k < 3; ++k) if (!P[k].empty()) { double s = 0; for (int j = 0; j <= c.degre; ++j) s += w[j] * P[k][size_t(d + j)]; v[k] = float(s); } } pose(i, Point{v[0], v[1], v[2]}); }
}
}  // namespace

bool lireSquelette(std::span<const uint8_t> bsk, std::vector<wd2::Noeud>& s, std::string& err) try {
  const Fichier f(bsk);
  for (const Objet& o : f.I) { if (o.nombre != 1 || o.position + 88 > f.finData) continue;   // hkaSkeleton : parents, os et pose de repos ont le même nombre d'éléments
    try { const Objet &P = f.vers(o.position + 32), &B = f.vers(o.position + 48), &R = f.vers(o.position + 64); if (P.nombre < 20 || B.nombre != P.nombre || R.nombre != P.nombre || f.lit<int16_t>(P.position) != -1) continue; std::vector<wd2::Noeud> r(P.nombre);
      for (size_t i = 0; i < r.size(); ++i) { const size_t k = R.position + 48 * i; r[i].nom = f.texte(f.vers(B.position + 16 * i)); r[i].parent = f.lit<int16_t>(P.position + 2 * i); if (r[i].parent >= int(i)) throw std::runtime_error("ordre des os"); r[i].t = {f.lit<float>(k), f.lit<float>(k + 4), f.lit<float>(k + 8)}; r[i].q = {f.lit<float>(k + 16), f.lit<float>(k + 20), f.lit<float>(k + 24), f.lit<float>(k + 28)}; }
      s = std::move(r); return true; } catch (const std::exception&) {} }
  err = "squelette absent"; return false;
} catch (const std::exception& e) { err = e.what(); return false; }

bool lireClip(std::span<const uint8_t> ban, Clip& sortie, std::string& err) try {
  const Fichier f(ban); Clip c; size_t a = 0; int n = 0;
  for (const Objet& o : f.I) if (o.nombre == 1 && o.position + 176 <= f.finData && f.lit<int32_t>(o.position + 24) == 3) { const float d = f.lit<float>(o.position + 28); n = f.lit<int32_t>(o.position + 32); if (d >= 0 && d < 600 && n > 0 && n < 512) { a = o.position; c.duree = d; break; } }
  if (!a) throw std::runtime_error("animation compressée absente"); const int flottants = f.lit<int32_t>(a + 36), blocs = f.lit<int32_t>(a + 68), parBloc = f.lit<int32_t>(a + 72), masques = f.lit<int32_t>(a + 76); c.images = f.lit<int32_t>(a + 64);
  if (c.images < 1 || c.images > 20000 || parBloc < 2 || masques < 4 * n + flottants) throw std::runtime_error("en-tête d'animation"); if (const float p = f.lit<float>(a + 88); p > 1e-4f) c.fps = 1 / p;
  { const Objet& T = f.vers(a + 48); for (uint32_t i = 0; i < T.nombre && int(i) < n; ++i) c.pistes.push_back(f.texte(f.vers(T.position + 24 * i))); if (int(c.pistes.size()) != n) throw std::runtime_error("noms des pistes"); }
  c.q.resize(size_t(c.images) * size_t(n)); c.t.resize(c.q.size()); const Objet &B = f.vers(a + 96), &F = f.vers(a + 112), &D = f.vers(a + 160); if (int(B.nombre) != blocs) throw std::runtime_error("table des blocs");
  for (int b = 0; b < blocs; ++b) { const int i0 = b * (parBloc - 1), ni = std::min(parBloc, c.images - i0); const size_t o = D.position + f.lit<uint32_t>(B.position + 4 * size_t(b)); Flux x{f, o, o + size_t(masques)}; x.caler(4);
    for (int k = 0; k < n; ++k) { const uint8_t *m = &f.b[o + 4 * size_t(k)], q = m[0]; const auto ou = [&](int i) { return size_t(i0 + i) * size_t(n) + size_t(k); };
      vecteur(x, m[1], q & 3, 0, ni, [&](int i, Point p) { c.t[ou(i)] = p; }); x.caler(4);
      const int g = q >> 2 & 15; const size_t cale = g == 2 ? 2 : g == 5 ? 4 : 1;
      if (m[2] & 0xf0) { Courbe s; s.lire(x); x.caler(cale); std::vector<Quat> P; for (int i = 0; i <= s.n; ++i) P.push_back(x.quat(g)); for (int i = 0; i < ni; ++i) { double w[4]; const int d = s.poids(float(i), w); Quat r{0, 0, 0, 0}; for (int j = 0; j <= s.degre; ++j) { const Quat& e = P[size_t(d + j)]; const float v = float(w[j]); r.x += e.x * v; r.y += e.y * v; r.z += e.z * v; r.w += e.w * v; } c.q[ou(i)] = normer(r); } }
      else { Quat r; if (m[2] & 0x0f) { x.caler(cale); r = x.quat(g); } for (int i = 0; i < ni; ++i) c.q[ou(i)] = r; } x.caler(4);
      vecteur(x, m[3], q >> 6 & 3, 1, ni, [](int, Point) {}); x.caler(4); }
    if (int(F.nombre) == blocs && flottants && x.o - o != f.lit<uint32_t>(F.position + 4 * size_t(b))) throw std::runtime_error("bloc mal lu : " + std::to_string(x.o - o) + " au lieu de " + std::to_string(f.lit<uint32_t>(F.position + 4 * size_t(b)))); }   // contrôle : les pistes simples commencent là où finissent les rotations
  c.racine.assign(size_t(c.images), {}); c.lacet.assign(size_t(c.images), 0);
  if (const uint64_t k = f.lit<uint64_t>(a + 40); k && k < f.I.size()) for (size_t d = 0; d < 160; d += 8) { const size_t o = f.I[size_t(k)].position + d; if (o + 8 > f.finData) break; const uint64_t e = f.lit<uint64_t>(o); if (!e || e >= f.I.size() || int(f.I[size_t(e)].nombre) != c.images) continue; for (int i = 0; i < c.images; ++i) { const size_t p = f.I[size_t(e)].position + 16 * size_t(i); c.racine[size_t(i)] = {f.lit<float>(p), f.lit<float>(p + 4), f.lit<float>(p + 8)}; c.lacet[size_t(i)] = f.lit<float>(p + 12); } break; }
  sortie = std::move(c); return true;
} catch (const std::exception& e) { err = e.what(); return false; }

wd2::PoseMab evaluer(const std::vector<wd2::Noeud>& s, const std::vector<const Clip*>& couches, int image) {
  wd2::PoseMab r; r.p.resize(s.size()); r.q.resize(s.size()); const Clip& a = *couches.front(); const size_t j = size_t(std::clamp(image, 0, a.images - 1)); const Quat R = anim::autour({0, 1, 0}, a.lacet[j]); r.racine = a.racine[j]; r.racineQ = R;
  for (size_t i = 0; i < s.size(); ++i) { Quat q = s[i].q; Point t = s[i].t; for (const Clip* c : couches) for (size_t k = 0; k < c->pistes.size(); ++k) if (c->pistes[k] == s[i].nom) { const size_t o = size_t(std::clamp(image, 0, c->images - 1)) * c->pistes.size() + k; q = c->q[o]; t = c->t[o]; }
    if (s[i].parent < 0) { r.q[i] = R * q; r.p[i] = a.racine[j] + tourner(R, t); } else { const size_t p = size_t(s[i].parent); r.q[i] = r.q[p] * q; r.p[i] = r.p[p] + tourner(r.q[p], t); } }
  return r;
}
}  // namespace wr::havok

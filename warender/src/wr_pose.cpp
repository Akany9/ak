#include <wr/wr_pose.hpp>

#include <cstring>

namespace wr::anim {
static constexpr float RAD = 3.14159265f / 180;

Monde deployer(const Armature& a, const PoseOs& p) {
  Monde m; m.q[0] = p.q[0]; m.p[0] = p.bassin;
  for (size_t i = 1; i < NB_OS; ++i) { const size_t r = size_t(a.parent[i]); m.q[i] = m.q[r] * p.q[i]; m.p[i] = m.p[r] + tourner(m.q[r], a.t[i]); }
  return m;
}

PoseOs melanger(const PoseOs& a, const PoseOs& b, float w) {
  if (w <= 0) return a;
  if (w >= 1) return b;
  PoseOs r; for (size_t i = 0; i < NB_OS; ++i) r.q[i] = slerp(a.q[i], b.q[i], w);
  r.bassin = a.bassin * (1 - w) + b.bassin * w; return r;
}

float ikDeuxOs(const Armature& s, PoseOs& p, int ia, int ib, int ic, Point but) {
  const size_t a = size_t(ia), b = size_t(ib), c = size_t(ic); const Monde m = deployer(s, p); const Point A = m.p[a], B = m.p[b], C = m.p[c];
  const float la = norme(B - A), lb = norme(C - B); if (la < 1e-4f || lb < 1e-4f || norme(but - A) < 1e-4f) return norme(but - C);
  const float voulu = norme(but - A), d = std::clamp(voulu, std::sqrt(la * la + lb * lb - 1.813f * la * lb), la + lb - 1e-3f);   // coude et genou plient de 155° au plus
   const Point u = unite(but - A);
  const float x = (la * la - lb * lb + d * d) / (2 * d), h = std::sqrt(std::max(0.f, la * la - x * x));
  const Point v = unite(C - A); Point n = tourner(arc(v, u), (B - A) - v * dot(B - A, v));   // le pli suit le membre : un genou ne s'inverse pas
  if (norme(n) < 1e-4f) n = Point{0, 0, 1} - u * u.z;                          // membre tendu : pli vers l'avant
  const Point B2 = A + u * x + unite(n) * h, C2 = A + u * d; const Quat s1 = arc(B - A, B2 - A), s2 = arc(tourner(s1, C - B), C2 - B2);
  const Quat qa = s1 * m.q[a], qb = s2 * s1 * m.q[b], parent = m.q[size_t(s.parent[a])];
  p.q[a] = normer(inverse(parent) * qa); p.q[b] = normer(inverse(qa) * qb); p.q[c] = normer(inverse(qb) * m.q[c]);
  return std::fabs(voulu - d);
}

// En-tête de 20 octets (« PGAN », 2, clips, 20, 1000), 72 octets par clip (nom[64], images, position en int16), puis par image 20 quaternions
// (int16 / 32767) et la translation du bassin (mm).
static constexpr size_t MOTS = NB_OS * 4 + 3;
bool Poses::charger(std::vector<uint8_t> o, std::string& err) {
  uint32_t h[4]; if (o.size() < 20 || (std::memcpy(h, o.data() + 4, 16), std::memcmp(o.data(), "PGAN", 4) != 0) || h[0] != 2 || h[2] != NB_OS || h[3] != 1000 || (o.size() - 20) / 72 < h[1]) { err = "« PGAN » version 2, 20 os attendu"; return false; }
  const size_t base = 20 + 72 * size_t(h[1]); std::vector<std::pair<std::string, Entree>> v;
  for (size_t i = 0; i < h[1]; ++i) { const uint8_t* e = o.data() + 20 + 72 * i; uint32_t n, p; std::memcpy(&n, e + 64, 4); std::memcpy(&p, e + 68, 4); const char* c = reinterpret_cast<const char*>(e); std::string nom(c, strnlen(c, 64));
    if (n < 1 || uint64_t(base) + 2 * (uint64_t(p) + uint64_t(n) * MOTS) > o.size()) { err = nom + " : hors du fichier"; return false; }
    if (clips_.count(nom)) { err = nom + " : pose déjà chargée"; return false; }
    v.emplace_back(std::move(nom), Entree{fichiers_.size(), base + 2 * size_t(p), int(n)}); }
  for (auto& [n, e] : v) clips_.emplace(std::move(n), e);
  fichiers_.push_back(std::move(o)); return true;
}

bool Poses::lire(const std::string& nom, float image, bool boucle, PoseOs& r) const {
  const auto i = clips_.find(nom); if (i == clips_.end() || !std::isfinite(image)) return false;
  const Entree& e = i->second; const float f = std::clamp(image, 0.f, float(e.images) - (boucle ? 1e-3f : 1.f)); const int a = int(f), b = a + 1 < e.images ? a + 1 : boucle ? 0 : a;
  const auto cle = [&](int k) { int16_t v[MOTS]; std::memcpy(v, fichiers_[e.fichier].data() + e.position + 2 * MOTS * size_t(k), sizeof v); PoseOs p;
    for (size_t j = 0; j < NB_OS; ++j) p.q[j] = normer({float(v[4 * j]), float(v[4 * j + 1]), float(v[4 * j + 2]), float(v[4 * j + 3])});
    p.bassin = {v[80] / 1000.f, v[81] / 1000.f, v[82] / 1000.f}; return p; };
  r = a == b ? cle(a) : melanger(cle(a), cle(b), f - float(a)); return true;
}

bool Animateur::melange(const Graphe& g, PoseOs& r) const {
  const auto lire = [&](const Lecture& l, PoseOs& p) { if (l.clip < 0 || size_t(l.clip) >= B_.clips.size()) return false; const Clip& c = B_.clips[size_t(l.clip)]; PoseOs v; if (!P_.lire(c.nom, l.image, c.boucle, p)) return false;
    if (l.mix >= 0 && l.poidsMix > 0) { const Clip& x = B_.clips[size_t(l.mix)]; if (P_.lire(x.nom, l.image / c.tour() * x.tour(), true, v)) p = melanger(p, v, l.poidsMix); }
    return true; };
  const Voie &c = g.corps(), &h = g.haut(); PoseOs a, b; if (!lire(c.cur, r)) return false;
  if (c.prec.clip >= 0 && lire(c.prec, a)) r = melanger(a, r, c.poids());
  const bool ha = lire(h.prec, a), hb = lire(h.cur, b); if (!ha && !hb) return true;
  // Le ventre porte tout le haut : on garde son orientation dans le repère du personnage, pas du bassin. La visée ne suit donc pas les hanches du coureur.
  const auto calque = [&](const PoseOs& s, uint8_t m) { PoseOs p = r; const auto prendre = [&](int de, int a2) { for (int i = de; i <= a2; ++i) p.q[size_t(i)] = s.q[size_t(i)]; };
    if (m & TORSE) { p.q[VENTRE] = inverse(r.q[BASSIN_]) * s.q[BASSIN_] * s.q[VENTRE]; p.q[POITRINE] = s.q[POITRINE]; } if (m & TETE) prendre(COU, CRANE); if (m & BRAS_G) prendre(EPAULE_G, MAIN_G); if (m & BRAS_D) prendre(EPAULE_D, MAIN_D);
    return p; };
  const float w = h.poids(); const PoseOs base = r;
  const PoseOs pa = ha ? calque(a, B_.clips[size_t(h.prec.clip)].masque) : base, pb = hb ? calque(b, B_.clips[size_t(h.cur.clip)].masque) : base;
  r = melanger(pa, pb, w); return true;
}

// Même règle que Match::verrouillerAppuis (gameplay_cpp) : la cheville reste où elle s'est posée, relâchée en fondu, atténuée en virage rapide.
void Animateur::pieds(float dt, const Graphe& g, const Position& ou, const ReglagesPied& r) {
  const float tour = vu_ ? std::fabs(std::remainder(ou.cap - ou_.cap, 6.2831853f)) / dt / RAD : 0;
  const float att = 1 - std::clamp((tour - r.virageDebut) / std::max(1.f, r.virageFin - r.virageDebut), 0.f, 1.f), pasT = dt / std::max(0.01f, r.fondu); tenue_ += std::clamp(att - tenue_, -pasT, pasT);   // cède et reprend sans à-coup
  const bool libre = !verrou || pose_.bassin.y < r.bassinMin || (vu_ && std::hypot(ou.x - ou_.x, ou.z - ou_.z) > r.saut);
  const Quat cap = autour({0, 1, 0}, ou.cap); const Point o{ou.x, 0, ou.z}; const Monde m = deployer(A_, pose_);
  const float l = norme(A_.t[TIBIA_G]) + norme(A_.t[PIED_G]) - 2e-3f; Point but[2]; bool suivi[2] = {}; float baisse = 0;
  for (int k = 0; k < 2; ++k) { Pied& p = pied_[k]; const int a = k ? CUISSE_D : CUISSE_G; const Point brut = o + tourner(cap, m.p[size_t(a + 2)]); but[k] = m.p[size_t(a + 2)];
    if (libre) { p = {}; continue; }
    const bool pose = g.piedAncre(k); if (pose && !p.tenu) p.monde = brut + (p.monde - brut) * p.poids;   // accroché là où il se trouve : aucun saut
    p.tenu = pose; p.poids = pose ? 1.f : std::max(0.f, p.poids - dt / std::max(0.01f, r.fondu)); const float w = p.poids * tenue_; if (w <= 0) continue;
    but[k] = tourner(inverse(cap), Point{brut.x + (p.monde.x - brut.x) * w, brut.y, brut.z + (p.monde.z - brut.z) * w} - o); suivi[k] = true;
    const Point h = m.p[size_t(a)]; const float dh = std::hypot(but[k].x - h.x, but[k].z - h.z); baisse = std::max(baisse, h.y - but[k].y - std::sqrt(std::max(0.f, l * l - dh * dh))); }
  baisse = std::min(baisse, r.abaisseMax); abaisse_ = libre ? 0 : std::max(baisse, abaisse_ * std::exp(-dt / 0.08f)); if (abaisse_ < 1e-4f) abaisse_ = 0;   // descend avec le besoin, remonte en douceur
  pose_.bassin.y -= abaisse_;
  for (int k = 0; k < 2; ++k) { if (!suivi[k] && abaisse_ <= 0) continue;
    const int a = k ? CUISSE_D : CUISSE_G; Point h = m.p[size_t(a)], q = but[k]; h.y -= abaisse_; const float dy = q.y - h.y, dh = std::hypot(q.x - h.x, q.z - h.z), mx = std::sqrt(std::max(0.f, l * l - dy * dy));
    if (dh > mx && dh > 1e-4f) { q.x = h.x + (q.x - h.x) * mx / dh; q.z = h.z + (q.z - h.z) * mx / dh; }   // toujours trop loin : le pied est tiré, sans quitter sa hauteur
    ikDeuxOs(A_, pose_, a, a + 1, a + 2, q); }
}

bool Animateur::pas(float dt, const Graphe& g, const Position& ou, const Buste* buste, const ReglagesPied& r) {
  PoseOs p; if (!(dt > 0) || !melange(g, p)) return false;
  // Fondu interrompu : l'écart avec la dernière pose est mémorisé puis résorbé, au lieu d'abandonner d'un coup la pose la plus ancienne.
  if (const int c = g.corps().coupes + g.haut().coupes; c != coupes_) { coupes_ = c; if (vu_ && lissage) {
      for (size_t i = 0; i < NB_OS; ++i) ecart_.q[i] = brute_.q[i] * inverse(p.q[i]);
      ecart_.bassin = brute_.bassin - p.bassin; duree_ = reste_ = std::max({0.1f, g.corps().duree - g.corps().ecoule, g.haut().duree - g.haut().ecoule}); } }
  if (reste_ > 0) { const float t = reste_ / duree_, w = t * t * (3 - 2 * t); for (size_t i = 0; i < NB_OS; ++i) p.q[i] = slerp({}, ecart_.q[i], w) * p.q[i];
    p.bassin = p.bassin + ecart_.bassin * w; reste_ -= dt; }
  brute_ = p; pose_ = p;
  if (buste) { const Quat b = pose_.q[BASSIN_]; pose_.q[VENTRE] = normer(inverse(b) * buste->rotation() * b * pose_.q[VENTRE]); }
  pieds(dt, g, ou, r); ou_ = ou; vu_ = true; return true;
}

std::array<Point, 15> Animateur::points() const {
  const Monde m = deployer(A_, pose_); const Quat c = autour({0, 1, 0}, ou_.cap); std::array<Point, 15> r;
  for (size_t i = 0; i < 15; ++i) r[i] = Point{ou_.x, 0, ou_.z} + tourner(c, m.p[size_t(POINT_OS[i])]);
  return r;
}
}  // namespace wr::anim

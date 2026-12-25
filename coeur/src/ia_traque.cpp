// Éliminer une sentinelle au corps à corps : l'escouade décide, un homme part, les autres ne bougent plus.
//   - décision : la sentinelle ne se doute de rien, elle est à portée d'approche, peu de camarades peuvent la voir tomber ; une escouade discrète ou qui cache ses armes y tient plus qu'une autre
//   - approche : il contourne son champ de vision, accroupi, sous 3 m/s, et finit dans le dos ; le geste est celui du jeu (étranglement, corps_a_corps.cpp)
//   - il renonce s'il est reconnu, si le combat éclate ou si c'est trop long. Distances, durées et poids : DÉCLARÉS.
#include <algorithm>
#include <cmath>
#include "g1/ia_escouade.hpp"
#include "g1/maths.hpp"
#include "g1/monde.hpp"
#include "wr/melee.hpp"

namespace g1 {
namespace {
constexpr double LOIN = 90, LOIN_OUVERT = 35, TEMOIN = 25, TOUR = 9, TOUR_DEDANS = 2.5, DERRIERE = 1.3; constexpr float SEUIL = 0.35f, LIMITE_S = 120, REPOS_ECHEC = 12, PLANTE_S = 3, PAS_MS = 1.8f, RATTRAPE_MS = 2.8f;
bool debout(const Unite& u) { return u.etat != EtatUnite::Mort && u.pv > 0; }
double angle(double a) { return std::remainder(a, 6.28318530717959); }
double cosVers(const Unite& o, double x, double z) { const double dx = x - o.x, dz = z - o.z, d = std::max(0.01, dhypot(dx, dz)); return (dsin(o.lacet) * dx + dcos(o.lacet) * dz) / d; }   // 1 : il regarde par là
}
bool IaEscouade::ignore(const Groupe& g, const Unite& o) const { for (int k : g.u) if (debout(m_.unites[size_t(k)]) && sait(o, m_.unites[size_t(k)])) return false; return true; }

void IaEscouade::traquer(int k, double dt) {
  Groupe& g = G[size_t(k)]; g.traqueA -= float(dt); const wr::ai::Escouade& e = C.E[size_t(g.esc)]; if (g.joueur) return;
  const auto dire2 = [&](const Traque& t, const char* n) { m_.emettre("{\"type\":\"traque\",\"nature\":\"" + std::string(n) + "\",\"unite\":" + std::to_string(t.homme) + ",\"cible\":" + std::to_string(t.cible) + "}"); };
  for (Traque& t : g.traques) if (t.homme >= 0) { const Unite &u = m_.unites[size_t(t.homme)], &o = m_.unites[size_t(t.cible)]; t.depuis += float(dt); const bool fini = !debout(o), perdu = !debout(u) || u.vehicule >= 0 || (!u.cac.geste && (sait(o, u) || t.depuis > LIMITE_S || g.parJoueur || !g.detail));
    if (fini || perdu) { dire2(t, fini && debout(u) ? "faite" : "abandon"); g.traqueA = fini ? 1.5f : REPOS_ECHEC; t = {}; } }
  if (g.traqueA > 0 || !g.detail || g.parJoueur || e.moral < 0.5f || e.effectif == wr::ai::TypeOrdre::Repli || g.eq.phase == Equipee::Embarque || g.eq.phase == Equipee::Roule) return;
  int valides = 0, partis = 0; for (int h : g.u) valides += debout(m_.unites[size_t(h)]); for (const Traque& t : g.traques) partis += t.homme >= 0; if (valides < 2 || partis >= (valides >= 5 ? 2 : 1)) return;
  const bool furtif = discrete(k); float mieux = SEUIL; Traque choix; for (int h : g.u) { const Unite& u = m_.unites[size_t(h)]; if (!debout(u) || (h == chef(g) && valides > 2) || u.pv < 60 || u.jambe > 0.3f || u.charge >= 0 || u.vehicule >= 0 || !m_.cacLibre(u) || C.S[size_t(h)].stress > 0.4f) continue; bool pris = false; for (const Traque& t : g.traques) pris |= t.homme == h; if (pris) continue;
    for (const wr::ai::Contact& c : C.S[size_t(h)].contacts) { if (c.cible < 0 || size_t(c.cible) >= m_.unites.size() || !c.confirme || C.temps - c.vuA > 8) continue; const Unite& o = m_.unites[size_t(c.cible)]; if (!debout(o) || o.humain || o.vehicule >= 0 || !m_.hostiles(u, o) || std::fabs(o.y - u.y) > 1 || !m_.cacLibre(o) || !ignore(g, o)) continue; for (const Traque& t : g.traques) pris |= t.cible == o.id; if (pris) { pris = false; continue; }
      const double d = dhypot(o.x - u.x, o.z - u.z), portee = furtif ? LOIN : LOIN_OUVERT; if (d > portee || (d > 6 && cosVers(o, u.x, u.z) > 0.3)) continue; int temoins = 0; for (const Unite& q : m_.unites) if (q.id != o.id && debout(q) && q.faction == o.faction && !q.macro && dhypot(q.x - o.x, q.z - o.z) < TEMOIN && cosVers(q, o.x, o.z) > 0.2 && vue(ici(q) + wr::ai::Point{0, 1.5f, 0}, ici(o) + wr::ai::Point{0, 1.2f, 0})) { bool vise = false; for (const Traque& t : g.traques) vise |= t.cible == q.id; temoins += !vise; }
      const float w = 0.7f - 0.4f * float(d / portee) - 0.3f * float(temoins) + (furtif ? 0.3f : -0.1f) + (u.port == 2 ? 0.2f : 0.f) + (cosVers(o, u.x, u.z) < -0.2 ? 0.1f : 0.f); if (w > mieux) { mieux = w; choix = {h, o.id, 0}; } } }
  if (choix.homme < 0) return; g.traqueA = 0.5f; for (Traque& t : g.traques) if (t.homme < 0) { t = choix; suivi_[size_t(t.homme)].route.clear(); suivi_[size_t(t.homme)].butX = 1e30; dire2(t, "debut"); return; }
}

bool IaEscouade::approcher(Unite& u, Suivi& w, const wr::ai::Soldat& s, double dt) {   // vrai : il est en approche
  const int k = groupeDe(u.id); if (k < 0) return false; Traque* t = nullptr; for (Traque& q : G[size_t(k)].traques) if (q.homme == u.id) t = &q; if (!t || !m_.cacLibre(u) || s.intention.geste == wr::ai::Geste::Fuir) return false; const Unite& o = m_.unites[size_t(t->cible)];
  if (!debout(o)) return false; const double dx = o.x - u.x, dz = o.z - u.z, d = std::max(0.01, dhypot(dx, dz)), face = cosVers(o, u.x, u.z); u.couche = false; u.adosse = false; u.cible = o.id; u.etat = EtatUnite::Patrouille; u.tangage = 0;
  if (d < wr::melee::REACH_BACK_M && face < -0.5) { u.couvert = false; u.lacet = float(u.lacet + std::clamp(angle(datan2(dx, dz) - u.lacet), -ROTATION_MAX * dt, ROTATION_MAX * dt)); if (m_.attaquerCac(u)) return true; }
  if (d > 6 && face > 0.35 && t->fige < 10) { t->fige += float(dt); deplacer(m_, u, 0, 0, dt); u.couvert = true; u.lacet = float(u.lacet + std::clamp(angle(datan2(dx, dz) - u.lacet), -ROTATION_MAX * dt, ROTATION_MAX * dt)); return true; }   // l'autre regarde par ici : il ne bouge plus ; après 10 s, il fait le tour
  if (face < 0) t->fige = 0;
  t->plante = dhypot(u.x - t->x, u.z - t->z) < 0.2 * dt ? t->plante + float(dt) : std::max(0.f, t->plante - 0.25f * float(dt)); if (t->plante > PLANTE_S * 3) t->depuis = LIMITE_S + 1; t->x = u.x; t->z = u.z; int piece; const bool dedans = m_.interieurDe(o.x, o.z, piece, o.y) != nullptr;   // sur place sans raison : il y va droit, puis renonce
  double bx = o.x - dsin(o.lacet) * DERRIERE, bz = o.z - dcos(o.lacet) * DERRIERE; u.couvert = d > 4;   // droit dans son dos
  if (face > -0.35 && d > 3 && t->plante < PLANTE_S) {   // encore sur le côté ou devant : il tourne autour, hors du champ
    const double cote = dcos(o.lacet) * -dx - dsin(o.lacet) * -dz < 0 ? -1 : 1, a = o.lacet + cote * (face > 0.2 ? 1.9 : 2.5), r = std::clamp(d * 0.7, dedans ? TOUR_DEDANS : TOUR, 30.0); wr::ai::Point p{float(o.x + dsin(a) * r), ici(o).y, float(o.z + dcos(a) * r)}; accessible(p); bx = p.x; bz = p.z; }
  const float v = face < -0.35 ? RATTRAPE_MS : PAS_MS; const bool mur = !vue(ici(u) + wr::ai::Point{0, 0.8f, 0}, ici(o) + wr::ai::Point{0, 0.8f, 0});   // une cloison entre eux : par la porte
  if (d > 5 || face > -0.35 || mur) { if (suivre(u, w, bx, bz, v, dt, ici(o).y)) return true; if (dhypot(bx - u.x, bz - u.z) < 1.2) { deplacer(m_, u, 0, 0, dt); return true; } }
  const double ex = bx - u.x, ez = bz - u.z, l = std::max(0.05, dhypot(ex, ez)), q = std::min(double(v), l / dt); deplacer(m_, u, float(ex / l * q), float(ez / l * q), dt); u.lacet = float(u.lacet + std::clamp(angle(datan2(dx, dz) - u.lacet), -ROTATION_MAX * dt, ROTATION_MAX * dt)); return true;
}
}  // namespace g1

// Génie : ponts provisoires. Une escouade pose un pont flottant d'une rive à l'autre en 5 minutes de jeu, sur place et sous le feu s'il le faut.
// Il porte les hommes et les camions, pas les blindés ; il est fragile ; il est démonté quand le pont d'origine rouvre.
#include <algorithm>
#include <cmath>
#include "g1/ia_escouade.hpp"
#include "g1/monde.hpp"
#include "g1/strategie.hpp"

namespace g1 {
namespace {
constexpr float LARGEUR = 4.5f, TABLIER = 0.8f, RIVE = 4;           // m : largeur, épaisseur, appui sur chaque rive (DÉCLARÉS)
bool eau(const Monde& m, double x, double z) { const int c = m.celluleIndex(x, z); return c >= 0 && m.cellules[size_t(c)].biome == Biome::Eau; }
bool dehors(const Monde& m, double x, double z) { return m.celluleIndex(x, z) < 0; }
bool aPied(const Monde& m, double ax, double az, double bx, double bz) { const double L = dhypot(bx - ax, bz - az); const int k = int(L / 6) + 1; for (int i = 0; i <= k; ++i) { const double t = double(i) / k; if (eau(m, ax + (bx - ax) * t, az + (bz - az) * t)) return false; } return true; }
std::string T(double v) { return std::to_string(v); }
std::string T(int v) { return std::to_string(v); }
}  // namespace

bool Strategie::site(double x, double z, double dx, double dz, StructureCfg& c, std::string& refus) const {   // dx, dz : où est l'escouade ; elle part de la rive la plus proche d'elle
  c = {}; c.role = Role::Pont; c.l = LARGEUR; c.h = TABLIER; c.materiau = 0; for (size_t i = 0; i < m_.D.materiaux.size(); ++i) if (m_.D.materiaux[i].nom == "tole") c.materiau = int(i);
  double best = 1e30; const Structure* coupe = nullptr;
  for (auto& s : m_.structures) { if (s.c.role != Role::Pont || s.provisoire) continue; double u, v; Monde::versLocal(s, x, z, u, v); const double d = dhypot(std::max(0.0, std::fabs(u) - s.c.l * 0.5), std::max(0.0, std::fabs(v) - s.c.p * 0.5)); if (d < 40 && d < best) { best = d; coupe = &s; } }
  if (coupe && coupe->etat != 2 && best < 5) { refus = "ce pont est praticable"; return false; }
  if (coupe && coupe->etat == 2) { c.x = coupe->c.x; c.z = coupe->c.z; c.p = coupe->c.p; c.lacet = coupe->c.lacet; }   // dans l'axe du pont coupé : les routes y mènent déjà
  else {
    if (!eau(m_, x, z)) { double bx = x, bz = z; best = 1e30; for (int r = 1; r <= 10; ++r) for (int k = 0; k < 16; ++k) { const double px = x + dsin(k * 0.39269908169872) * r * 4, pz = z + dcos(k * 0.39269908169872) * r * 4; if (eau(m_, px, pz) && r < best) { best = r; bx = px; bz = pz; } } if (best > 1e29) { refus = "pas d'eau à franchir ici"; return false; } x = bx; z = bz; }
    double court = 1e30; for (int k = 0; k < 16; ++k) { const double a = k * 0.19634954084936, sx = dsin(a), sz = dcos(a); double d[2]; bool ok = true;
      for (int s = 0; s < 2; ++s) { const double g = s ? -1 : 1; double t = 2; while (t < 200 && eau(m_, x + sx * t * g, z + sz * t * g)) t += 2; ok &= t < 200 && !dehors(m_, x + sx * (t + RIVE) * g, z + sz * (t + RIVE) * g); d[s] = t + RIVE; }
      if (ok && d[0] + d[1] < court - 1e-6) { court = d[0] + d[1]; const double q = (d[0] - d[1]) * 0.5; c.x = x + sx * q; c.z = z + sz * q; c.p = float(court); c.lacet = float(a); } }
    if (court > 1e29) { refus = "aucune rive accessible"; return false; }
  }
  if (c.p > m_.D.reglages.strategie.provisoireMax) { refus = "trop large pour un pont provisoire"; return false; }
  const double sx = dsin(c.lacet), sz = dcos(c.lacet); if ((dx - c.x) * sx + (dz - c.z) * sz > 0) c.lacet += 3.14159265f;   // la rive de départ est du côté −z du pont
  return true;
}
bool Strategie::payer(int f, double biens) {   // en stock, sinon achetés au prix du marché ; rien sous embargo
  Faction& F = m_.factions[size_t(f)]; const double achat = std::max(0.0, biens - F.stock[Biens]), prix = achat * m_.prix[Biens] * 50; if (achat > 0 && (F.tresor < prix || embargo(f) > 0.5f)) return false;
  F.stock[Biens] = float(std::max(0.0, F.stock[Biens] - biens)); F.tresor -= prix; return true;
}
const Provisoire* Strategie::pontProvisoire(int f, double x, double z, double dx, double dz, std::string& refus) {   // chantier ouvert, ou repris s'il est déjà commencé
  const ReglagesStrategie& R = m_.D.reglages.strategie; StructureCfg c; if (!site(x, z, dx, dz, c, refus)) return nullptr;
  int n = 0; for (auto& p : provisoires) { const Structure& s = m_.structures[size_t(p.structure)]; if (dhypot(s.c.x - c.x, s.c.z - c.z) < 20) { if (s.etat != 2) { refus = "un pont provisoire est déjà en place"; return nullptr; } if (!allies(f, p.faction)) { refus = "un autre camp y construit déjà"; return nullptr; } return &p; } n += p.faction == f; }
  if (n >= int(R.provisoireNombre)) { refus = "tous vos équipages de pont sont déjà employés"; return nullptr; }
  if (!payer(f, R.provisoireBiens)) { refus = "ni biens ni argent pour ce pont"; return nullptr; }
  Structure s; s.c = c; s.provisoire = true; s.etat = 2; const Materiau& M = m_.D.materiaux[size_t(c.materiau)]; s.pvMax = std::max(50.f, c.l * c.h * c.p * 0.15f * M.pvParM3 * M.resistance / 10.f); s.pv = s.pvMax * 0.001f; m_.poser(s);
  m_.structures.push_back(s); m_.synchroniserPhysique(false); Provisoire p; p.structure = int(m_.structures.size()) - 1; p.faction = f; const double sx = dsin(c.lacet), sz = dcos(c.lacet), q = c.p * 0.5 + 6; p.x = c.x - sx * q; p.z = c.z - sz * q; provisoires.push_back(p);
  evenement("\"provisoire\",\"etat\":\"debut\",\"par\":" + T(f) + ",\"longueur\":" + T(int(c.p))); return &provisoires.back();
}
void Strategie::construire(double dt) {   // secondes de jeu ; quatre hommes sur la rive, à l'abri du feu, tiennent le rythme annoncé
  const ReglagesStrategie& R = m_.D.reglages.strategie;
  for (auto& p : provisoires) { Structure& s = m_.structures[size_t(p.structure)]; if (s.etat != 2) continue;
    p.hommes = 0; for (auto& u : m_.unites) p.hommes += vivante(u) && !u.humain && allies(p.faction, u.faction) && u.suppression < 0.5f && dhypot(u.x - p.x, u.z - p.z) < 30; const float k = std::min(1.f, float(p.hommes) / 4);
    if (k > 0) p.arretee = false; else if (!p.arretee) { p.arretee = true; if (s.pv > s.pvMax * 0.01f) evenement("\"provisoire\",\"etat\":\"arret\",\"par\":" + T(p.faction)); }
    s.pv = std::min(s.pvMax, s.pv + s.pvMax * k * float(dt / (std::max(0.1, double(R.provisoireMinutes)) * 60))); if (s.pv >= s.pvMax * 0.9999f) ouvrir(p); }
  std::vector<int> fin;   // le pont d'origine a rouvert : le provisoire est démonté
  for (auto& p : provisoires) { const Structure& s = m_.structures[size_t(p.structure)]; for (auto& c : ponts) { const Structure& o = m_.structures[size_t(c.structure)]; if (o.etat != 2 && dhypot(o.c.x - s.c.x, o.c.z - s.c.z) < 20) { fin.push_back(p.structure); break; } } }
  for (int k : fin) { retirer(k); evenement("\"provisoire\",\"etat\":\"demonte\",\"par\":-1"); }
}
void Strategie::ouvrir(Provisoire& p) {
  Structure& s = m_.structures[size_t(p.structure)]; s.etat = 0; s.pv = s.pvMax; const double sx = dsin(s.c.lacet), sz = dcos(s.c.lacet); int bout[2];
  for (int e = 0; e < 2; ++e) { const double g = (e ? 0.5 : -0.5) * s.c.p, x = s.c.x + sx * g, z = s.c.z + sz * g; int best = -1; double bd = 500;   // chaque bout rejoint la route la plus proche sans traverser l'eau
    for (size_t i = 0; i < m_.noeuds.size(); ++i) { const Noeud& n = m_.noeuds[i]; const double d = dhypot(n.x - x, n.z - z); if (d < bd && !eau(m_, n.x, n.z) && aPied(m_, x, z, n.x, n.z)) { bd = d; best = int(i); } }
    bout[e] = int(m_.noeuds.size()); m_.noeuds.push_back({x, z}); noeudSecteur_.push_back(secteurDe(x, z)); if (best >= 0) m_.aretes.push_back({bout[e], best, bd, false, -1}); }
  s.arete = int(m_.aretes.size()); m_.aretes.push_back({bout[0], bout[1], double(s.c.p), false, p.structure}); if (m_.physique) m_.physique->maj_boite(p.structure, m_.boites[size_t(p.structure)] = m_.boiteDe(s)); aRefaire_ = true;
  evenement("\"provisoire\",\"etat\":\"pret\",\"par\":" + T(p.faction));
}
void Strategie::retirer(int si) {   // démonté ou détruit : plus rien à cet endroit
  Structure& s = m_.structures[size_t(si)]; s.etat = 2; s.pv = 0; for (auto& e : m_.aretes) if (e.pont == si) e.coupee = true;
  if (m_.physique) m_.physique->maj_boite(si, m_.boites[size_t(si)] = m_.boiteDe(s)); provisoires.erase(std::remove_if(provisoires.begin(), provisoires.end(), [&](const Provisoire& p) { return p.structure == si; }), provisoires.end()); aRefaire_ = true;
}
bool Strategie::vivante(const Unite& u) { return u.etat != EtatUnite::Mort; }

void Strategie::sapeurs() {   // états-majors IA : un secteur ami coupé derrière un pont détruit, une escouade libre à moins de 400 m de la rive tenue
  for (size_t f = 0; f < nf; ++f) { if (int(f) == m_.D.scenario.factionJoueur || !m_.factions[f].c.ia) continue; const auto diriger = [&](int e, double x, double z) { for (auto& u : m_.unites) if (u.faction == int(f) && u.escouade == e && !u.humain) { u.objX = x; u.objZ = z; } };
    bool deja = false; for (auto& p : provisoires) if (p.faction == int(f) && p.escouade >= 0) { if (m_.structures[size_t(p.structure)].etat == 2) deja = true; else { diriger(p.escouade, p.avX, p.avZ); p.escouade = -1; } } if (deja) continue;
    bool besoin = false; for (auto& q : secteurs) besoin |= q.s.owner_faction == f && !q.relie; for (auto& c : m_.convois) besoin |= c.faction == int(f) && c.etat == 3; if (!besoin) continue;
    const Unite* best = nullptr; const Chantier* ou = nullptr; double bd = 400;
    for (auto& c : ponts) { const Structure& s = m_.structures[size_t(c.structure)]; if (s.etat != 2) continue; bool rive = false, pris = false; for (int n : c.rives) rive |= desservi_[f * m_.noeuds.size() + size_t(n)] != 0; for (auto& p : provisoires) pris |= dhypot(m_.structures[size_t(p.structure)].c.x - s.c.x, m_.structures[size_t(p.structure)].c.z - s.c.z) < 20; if (!rive || pris) continue;
      for (auto& u : m_.unites) if (vivante(u) && !u.humain && u.faction == int(f) && u.escouade >= 0 && u.suppression < 0.1f) for (double g : {-0.5, 0.5}) { const double x = s.c.x + dsin(s.c.lacet) * s.c.p * g, z = s.c.z + dcos(s.c.lacet) * s.c.p * g, d = dhypot(u.x - x, u.z - z); if (d < bd) { bd = d; best = &u; ou = &c; } } }
    if (!best) continue; const Structure& s = m_.structures[size_t(ou->structure)]; const int e = best->escouade; const double ax = best->objX, az = best->objZ, x = s.c.x, z = s.c.z; std::string refus;
    if (const Provisoire* p = pontProvisoire(int(f), x, z, best->x, best->z, refus)) { Provisoire& q = provisoires[size_t(p - provisoires.data())]; q.escouade = e; q.avX = ax; q.avZ = az; diriger(e, q.x, q.z); } }
}
}  // namespace g1

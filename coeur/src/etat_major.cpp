// États-majors de l'IA : attaquer ou se défendre (wr/strategic_intent.hpp), puis tracer les itinéraires qui vont avec. Une décision par camp toutes les 30 s de jeu réel, ou toutes les 6 h de jeu.
// Chacun décide avec ses propres renseignements (pistes, alliés), et ne commande que les escouades au repos : jamais celles du joueur, ni les rondes, ni les patrouilles alliées, ni les sapeurs.
#include <algorithm>
#include <cmath>
#include "g1/divisions.hpp"
#include "g1/ia_escouade.hpp"
#include "g1/monde.hpp"
#include "g1/strategie.hpp"

namespace g1 {
using namespace wr::strat;
namespace {
constexpr double RASSEMBLEMENT = 260, FLANC = 160, EVITER = 200;   // m, DÉCLARÉS : hors de vue (180 m) de l'objectif ; écart des ailes ; ce qu'on laisse autour d'un ennemi connu
bool stocke(Role r) { return r == Role::QG || r == Role::AvantPoste || r == Role::Depot; }
bool vivant(const Unite& u) { return u.etat != EtatUnite::Mort; }
int nombre(uint8_t m) { int n = 0; for (; m; m &= uint8_t(m - 1)) ++n; return n; }
std::string T(int v) { return std::to_string(v); }
}  // namespace

void Divisions::annoncer(int f, const char* quoi, int secteur, int nb) {   // un état-major ne parle qu'à ses alliés
  const int j = m_.D.scenario.factionJoueur; if (j >= 0 && m_.strat->allies(j, f)) m_.emettre("{\"type\":\"etat_major\",\"nature\":\"" + std::string(quoi) + "\",\"de\":" + T(f) + ",\"secteur\":" + T(secteur) + ",\"nb\":" + T(nb) + "}");
}
float Divisions::ennemisConnus(int f, int k) const {
  const size_t nf = m_.factions.size(); const uint8_t o = m_.strat->secteurs[size_t(k)].s.owner_faction; float n = 0; for (auto& p : m_.strat->pistes[size_t(f)]) if (m_.strat->secteurDe(p.x, p.z) == k && (p.faction < 0 || m_.guerre[size_t(f) * nf + size_t(p.faction)])) n += p.nb > 0 ? float(p.nb) : 4.f;
  return n > 0 ? n : o != NO_OWNER && m_.guerre[size_t(f) * nf + o] ? (m_.strat->secteurs[size_t(k)].ancre >= 0 && m_.structures[size_t(m_.strat->secteurs[size_t(k)].ancre)].c.role == Role::QG ? 8.f : 4.f) : 0.f;
}
bool Divisions::danger(int f, double ax, double az, double bx, double bz, double ox, double oz) const {   // le segment frôle un ennemi connu, ailleurs qu'à l'arrivée
  const size_t nf = m_.factions.size(); const double dx = bx - ax, dz = bz - az, L2 = dx * dx + dz * dz; for (auto& p : m_.strat->pistes[size_t(f)]) { if (p.faction >= 0 && !m_.guerre[size_t(f) * nf + size_t(p.faction)]) continue; if (dhypot(p.x - ox, p.z - oz) < EVITER) continue;
    const double t = L2 > 1e-6 ? std::clamp(((p.x - ax) * dx + (p.z - az) * dz) / L2, 0.0, 1.0) : 0; if (dhypot(ax + dx * t - p.x, az + dz * t - p.z) < EVITER) return true; }
  return false;
}
bool Divisions::libre(const Division& d) const {
  if (d.groupe < 0 || d.d.branch != UnitBranch::Infantry || !d.trace.empty() || !m_.ia->disponible(d.groupe) || m_.ia->auContact(d.groupe)) return false; const int c = chef(d); if (c < 0) return false; const Unite& u = m_.unites[size_t(c)];
  if (dhypot(u.objX - u.x, u.objZ - u.z) > 40 || m_.strat->occupee(u.faction, u.escouade)) return false; for (auto& o : operations) for (uint32_t i : o.divisions) if (i == d.d.id) return false; return true;   // encore en route : elle a déjà quelque chose à faire
}
bool Divisions::lancer(Division& d, const std::vector<GpsWaypoint>& etapes) {
  const auto avant = d.d.gps_route; d.d.gps_route.clear(); for (GpsWaypoint w : etapes) { wr::ai::Point p{w.x, 0, w.z}; const int k = m_.strat->secteurDe(w.x, w.z); if (k < 0 || !m_.ia->praticable(p)) continue; if (const uint8_t o = m_.strat->secteurs[size_t(k)].s.owner_faction; o != NO_OWNER && !m_.strat->peutPasser(int(d.d.faction), o)) continue; w.sector_id = uint32_t(k); w.x = p.x; w.z = p.z; d.d.gps_route.push_back(w); }
  d.prudent = true; if (d.d.gps_route.empty() || !refaire(d)) { d.d.gps_route = avant; if (avant.empty()) { d.trace.clear(); d.etat = Etat::Arret; } return false; } m_.ia->marche(d.groupe); d.contact = false; d.calme = 0; ++ordresIA; suivre(d); return true;
}

void Divisions::decider(int f) {
  Camp& c = camps[size_t(f)]; const size_t nf = m_.factions.size(); auto& Q = m_.strat->secteurs; const auto mien = [&](size_t k) { return int(Q[k].s.owner_faction) == f; }; const auto ennemi = [&](size_t k) { const uint8_t o = Q[k].s.owner_faction; return o != NO_OWNER && m_.guerre[size_t(f) * nf + o]; };
  std::vector<Division*> L; float hommes = 0, sup = 0, mun = 0, moral = 0; for (auto& d : liste) if (int(d.d.faction) == f && d.groupe >= 0) { hommes += float(d.effectif); sup += d.d.supply_ratio * float(d.effectif); mun += d.d.ammo_ratio * float(d.effectif); moral += d.d.morale * float(d.effectif); if (libre(d)) L.push_back(&d); }
  if (hommes <= 0) return; const FactionCfg& F = m_.factions[size_t(f)].c; FrontPicture p; p.men = hommes; p.supply = sup / hommes; p.ammo = mun / hommes; p.morale = moral / hommes; p.aggressiveness = F.agressivite; p.prudence = F.prudence; p.own_sectors = 0; std::vector<float> E(Q.size()); bool guerre = false;
  for (size_t k = 0; k < Q.size(); ++k) { E[k] = ennemisConnus(f, int(k)); p.enemy_known += E[k]; guerre |= ennemi(k); if (mien(k)) { ++p.own_sectors; p.threatened += E[k] > 0; } } p.enemy_known = std::max(p.enemy_known, hommes * 0.5f);   // ne voir personne ne veut pas dire qu'il n'y a personne
  const Posture avant = c.intention.posture; c.tableau = p; c.intention = resolve_posture(p, avant); if (!guerre || m_.strat->hierarchie.rebelling(uint16_t(f))) c.intention.posture = Posture::Defend; if (guerre && (!c.decide || c.intention.posture != avant)) annoncer(f, c.intention.posture == Posture::Attack ? "attaque" : "defense", -1, int(hommes)); c.decide = guerre; if (L.empty()) return;
  const auto dans = [&](const Division& d) { return m_.strat->secteurDe(d.x, d.z); }; const auto prendre = [&](double x, double z, auto&& ok) -> Division* { Division* b = nullptr; double bd = 1e30; for (Division* d : L) if (d && ok(*d)) { const double e = dhypot(d->x - x, d->z - z); if (e < bd) { bd = e; b = d; } } return b; };
  const auto retirer = [&](Division* d) { L.erase(std::find(L.begin(), L.end(), d)); };
  // 1. plus de cartouches : au dépôt ami le plus proche qui en a
  for (size_t i = 0; i < L.size();) { Division* d = L[i]; const Structure* s = nullptr; double bd = 1500; if (d->d.ammo_ratio < 0.35f) for (auto& q : m_.structures) if (q.etat != 2 && stocke(q.c.role) && q.c.faction >= 0 && m_.strat->allies(f, q.c.faction) && q.stock[Munitions] > 200) { const double e = dhypot(q.c.x - d->x, q.c.z - d->z); if (e < bd) { bd = e; s = &q; } }
    if (s && bd > 30 && lancer(*d, {{0, float(s->c.x), float(s->c.z + s->c.p * 0.5 + 6), 0, false}})) L.erase(L.begin() + long(i)); else ++i; }
  // 2. se défendre : un secteur à soi où l'ennemi est vu reçoit l'escouade la plus proche, sauf s'il a déjà assez de monde
  std::vector<float> G(Q.size(), 0.f); for (auto& d : liste) if (d.groupe >= 0 && m_.strat->allies(f, d.d.faction)) { const int k = d.d.gps_route.empty() ? dans(d) : int(d.d.gps_route.back().sector_id); if (k >= 0) G[size_t(k)] += float(d.effectif); }
  const auto poste = [&](size_t k, int rang) { const Secteur& q = Q[k]; const Structure* s = q.ancre >= 0 ? &m_.structures[size_t(q.ancre)] : nullptr; double cx = 0, cz = 0, n = 0; for (int v : m_.strat->voisins[k]) if (ennemi(size_t(v))) { cx += Q[size_t(v)].x; cz += Q[size_t(v)].z; ++n; } double dx = 0, dz = 1; if (n > 0) { dx = cx / n - q.x; dz = cz / n - q.z; const double l = std::max(1.0, dhypot(dx, dz)); dx /= l; dz /= l; }
    const double r = s ? std::max(s->c.l, s->c.p) * 0.5 + 8 : 8, e = (rang % 2 ? 1 : -1) * 14.0 * ((rang + 1) / 2); return GpsWaypoint{uint32_t(k), float(q.x + dx * r - dz * e), float(q.z + dz * r + dx * e), 0, false}; };   // devant le point fort, face à l'ennemi
  for (size_t k = 0; k < Q.size(); ++k) if (mien(k) && E[k] > 0) while (G[k] < E[k] * 1.2f) { Division* d = prendre(Q[k].x, Q[k].z, [&](const Division& v) { const int i = dans(v); return i != int(k) && (i < 0 || !mien(size_t(i)) || E[size_t(i)] <= 0); }); if (!d) break; const int n = d->effectif; retirer(d); GpsWaypoint w = poste(k, int(G[k] / 4)); w.attack_move = true; if (lancer(*d, {w})) { G[k] += float(n); annoncer(f, "renfort", int(k), n); } }
  // 3. couvrir la frontière : un secteur voisin de l'ennemi et vide reçoit une escouade d'un secteur mieux garni
  for (size_t k = 0; k < Q.size(); ++k) { if (!mien(k) || G[k] > 0) continue; bool front = false; for (int v : m_.strat->voisins[k]) front |= ennemi(size_t(v)); if (!front) continue; Division* d = prendre(Q[k].x, Q[k].z, [&](const Division& v) { const int i = dans(v); if (i >= 0 && ennemi(size_t(i))) return false; if (i < 0 || !mien(size_t(i))) return true; bool bord = false; for (int w : m_.strat->voisins[size_t(i)]) bord |= ennemi(size_t(w)); return E[size_t(i)] <= 0 && (!bord || G[size_t(i)] > float(v.effectif)); });
    if (!d) continue; const int i = dans(*d), n = d->effectif; retirer(d); if (lancer(*d, {poste(k, 0)})) { G[k] += float(n); if (i >= 0) G[size_t(i)] -= float(n); } }
  // 4. attaquer ; en défense, seulement pour reprendre ce qu'on a perdu
  for (auto& o : operations) if (o.faction == f) return; const bool attaque = c.intention.posture == Posture::Attack; if (!guerre) return;
  std::vector<std::pair<float, int>> V; std::vector<int> base(Q.size(), -1); for (size_t k = 0; k < Q.size(); ++k) { if (!ennemi(k) || (!attaque && !(c.origine[k] == uint8_t(f)))) continue; double bd = 1e30; for (int v : m_.strat->voisins[k]) { const uint8_t o = Q[size_t(v)].s.owner_faction; if (o != NO_OWNER && !m_.strat->allies(f, o)) continue; const double e = dhypot(Q[size_t(v)].x - Q[k].x, Q[size_t(v)].z - Q[k].z) + (o == NO_OWNER ? 300 : 0); if (e < bd) { bd = e; base[k] = v; } }
    if (base[k] < 0) continue; double pres = 1e30; for (Division* d : L) pres = std::min(pres, dhypot(d->x - Q[k].x, d->z - Q[k].z)); if (pres < 1e29) V.push_back({target_value(nombre(Q[k].s.infra_mask), c.origine[k] == uint8_t(f), E[k], float(pres)), int(k)}); }
  std::sort(V.begin(), V.end(), [](auto& a, auto& b) { return a.first != b.first ? a.first > b.first : a.second < b.second; });
  for (auto [valeur, k] : V) { const Secteur &q = Q[size_t(k)], &b = Q[size_t(base[size_t(k)])]; std::vector<Division*> P; for (Division* d : L) if (d->d.supply_ratio >= 0.3f && d->d.ammo_ratio >= 0.35f && !(dans(*d) >= 0 && mien(size_t(dans(*d))) && E[size_t(dans(*d))] > 0)) P.push_back(d); std::sort(P.begin(), P.end(), [&](Division* x, Division* y) { const double u = dhypot(x->x - q.x, x->z - q.z), v = dhypot(y->x - q.x, y->z - q.z); return u != v ? u < v : x->d.id < y->d.id; });
    float n = 0; size_t nb = 0; while (nb < P.size() && nb < 4 && hommes - n - float(P[nb]->effectif) >= hommes * HOME_RESERVE - 0.01f && !(nb >= 2 && enough_to_assault(n, E[size_t(k)] * 1.3f))) n += float(P[nb++]->effectif); if (!enough_to_assault(n, E[size_t(k)])) continue;
    double dx = b.x - q.x, dz = b.z - q.z; const double l = std::max(1.0, dhypot(dx, dz)), r = std::min(RASSEMBLEMENT, l); dx /= l; dz /= l; Operation o; o.faction = f; o.secteur = k; float duree = 0;
    for (size_t i = 0; i < nb; ++i) { Division& d = *P[i]; if (dhypot(d.x - q.x, d.z - q.z) < RASSEMBLEMENT + 40) { o.divisions.push_back(d.d.id); o.rassemblement.push_back({float(d.x), float(d.z)}); o.hommes += d.effectif; continue; }   // déjà à pied d'œuvre
      const double e = i ? (i % 2 ? 1 : -1) * FLANC * double((i + 1) / 2) : 0; GpsWaypoint w{0, float(q.x + dx * r - dz * e), float(q.z + dz * r + dx * e), 0, false}; const GpsWaypoint droit{0, float(q.x + dx * r), float(q.z + dz * r), 0, false}; if (!lancer(d, {w}) && !lancer(d, {droit})) continue; o.divisions.push_back(d.d.id); o.rassemblement.push_back({d.d.gps_route.empty() ? float(d.x) : d.d.gps_route.back().x, d.d.gps_route.empty() ? float(d.z) : d.d.gps_route.back().z}); o.hommes += d.effectif; duree = std::max(duree, this->duree(d)); }
    if (o.divisions.empty()) continue; o.limite = duree * 1.5 + 60; operations.push_back(o); annoncer(f, "offensive", k, o.hommes); return; }
}

void Divisions::rejoindre() {   // vue stratégique : personne ne marche sans itinéraire ; une escouade qui a un objectif lointain (scénario, renforts) en reçoit un, une fois par objectif
  for (auto& d : liste) { if (d.groupe < 0 || !d.trace.empty() || !m_.ia->disponible(d.groupe)) continue; const int c = chef(d); if (c < 0) continue; const Unite& u = m_.unites[size_t(c)]; if (dhypot(u.objX - u.x, u.objZ - u.z) < 40 || (d.essaiX == u.objX && d.essaiZ == u.objZ)) continue; d.essaiX = u.objX; d.essaiZ = u.objZ; lancer(d, {{0, float(u.objX), float(u.objZ), 0, true}}); return; }   // une par passage
}
void Divisions::conduire(double h) {   // rassemblement → assaut → tenir, ou se replier si la moitié est tombée
  const size_t nf = m_.factions.size(); for (size_t i = 0; i < operations.size();) { Operation& o = operations[i]; o.age += h; std::vector<Division*> D; int n = 0; bool pret = true, fini = true; std::vector<size_t> rang; for (size_t j = 0; j < o.divisions.size(); ++j) if (Division* d = trouver(o.divisions[j]); d && m_.ia->disponible(d->groupe)) { D.push_back(d); rang.push_back(j); n += d->effectif; pret &= d->trace.empty(); fini &= d->trace.empty(); }
    const uint8_t p = m_.strat->secteurs[size_t(o.secteur)].s.owner_faction; const bool prise = p == NO_OWNER || !m_.guerre[size_t(o.faction) * nf + p]; bool clore = D.empty() || prise;
    if (!clore && n * 2 < o.hommes) { for (size_t j = 0; j < D.size(); ++j) if (!lancer(*D[j], {{0, o.rassemblement[rang[j]].first, o.rassemblement[rang[j]].second, 0, true}})) annulerGroupe(D[j]->groupe); annoncer(o.faction, "repli", o.secteur, n); clore = true; camps[size_t(o.faction)].depuis = -4; }
    else if (!clore && !o.assaut && (pret || o.age > o.limite)) { const Secteur& q = m_.strat->secteurs[size_t(o.secteur)]; const double z = q.ancre >= 0 ? q.z + m_.structures[size_t(q.ancre)].c.p * 0.5 + 6 : q.z; bool un = false; for (Division* d : D) un |= lancer(*d, {{0, float(q.x), float(z), 0, true}}); o.assaut = true; o.age = 0; o.limite = 3600; clore = !un; if (un) annoncer(o.faction, "assaut", o.secteur, n); }
    else if (!clore && o.assaut && o.age > (fini ? o.limite : o.limite * 4)) { clore = true; camps[size_t(o.faction)].depuis = -4; }   // sur place sans rien prendre : on redécidera
    if (clore) operations.erase(operations.begin() + long(i)); else ++i; }
}

void Divisions::etatsMajors(double h) {
  if (!m_.ia) return; const size_t nf = m_.factions.size(); if (camps.size() != nf) { camps.assign(nf, {}); for (auto& c : camps) for (auto& q : m_.strat->secteurs) c.origine.push_back(q.s.owner_faction); }
  const ReglagesStrategie& R = m_.D.reglages.strategie; if (R.etatMajorDelai <= 0) return; if (m_.ticks % 40 == 0) conduire(h * 40); if (m_.mode == Mode::Strategique && m_.ticks % 4 == 2) rejoindre(); if (m_.ticks % 20) return;
  const double pas = std::max(20.0 * TICK / R.etatMajorDelai, 20 * h / (3600.0 * R.etatMajorHeures)); for (size_t f = 0; f < nf; ++f) { Camp& c = camps[f]; if (!m_.factions[f].c.ia || (int(f) == m_.D.scenario.factionJoueur && m_.statut == Statut::Commandant)) { if (int(f) == m_.D.scenario.factionJoueur) operations.erase(std::remove_if(operations.begin(), operations.end(), [&](const Operation& o) { return o.faction == int(f); }), operations.end()); continue; }   // le camp du joueur suit son état-major tant qu'il ne le commande pas
    c.depuis = std::min(c.depuis, 1e8) + pas; if (c.depuis < 1 || (m_.ticks / 20) % nf != f) continue; c.depuis = 0; decider(int(f)); }   // un camp par passage : le calcul s'étale
}
}  // namespace g1

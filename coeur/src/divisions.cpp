// Divisions et itinéraires : voir g1/divisions.hpp.
#include "g1/divisions.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <functional>
#include <queue>
#include "g1/ia_escouade.hpp"
#include "g1/monde.hpp"
#include "g1/strategie.hpp"

namespace g1 {
using namespace wr::strat;
namespace {
constexpr double PAS = 140, CONTACT = 150;                          // m : longueur d'un segment au plus ; un ennemi plus proche arrête la marche accélérée
bool vivant(const Unite& u) { return u.etat != EtatUnite::Mort; }
bool stocke(Role r) { return r == Role::QG || r == Role::AvantPoste || r == Role::Depot; }
bool eau(const Monde& m, double x, double z) { const int c = m.celluleIndex(x, z); return c < 0 || m.cellules[size_t(c)].biome == Biome::Eau; }
std::string T(int v) { return std::to_string(v); }
}  // namespace

Divisions::Division* Divisions::trouver(uint32_t id) { for (auto& d : liste) if (d.d.id == id) return &d; return nullptr; }
int Divisions::chef(const Division& d) const { if (d.groupe >= 0 && m_.ia) for (int k : m_.ia->membres(d.groupe)) if (vivant(m_.unites[size_t(k)])) return k; return -1; }
float Divisions::degats(double x, double z) const { const Secteur* q = m_.strat->secteur(x, z); return q ? q->s.damage_ratio : 0.f; }
void Divisions::evenement(const Division& d, const char* e) { if (int(d.d.faction) == m_.D.scenario.factionJoueur) m_.emettre("{\"type\":\"division\",\"etat\":\"" + std::string(e) + "\",\"branche\":" + T(int(d.d.branch)) + ",\"escouade\":" + T(d.groupe) + ",\"id\":" + T(int(d.d.id)) + "}"); }
float Divisions::duree(const Division& d) const {
  float t = 0; for (size_t k = d.suivant; k < d.trace.size(); ++k) { const Point& p = d.trace[k]; float part = 1; if (k == d.suivant && k > 0) { const Point& a = d.trace[k - 1]; const double L = dhypot(p.x - a.x, p.z - a.z); if (L > 0.1) part = float(std::min(1.0, dhypot(p.x - d.x, p.z - d.z) / L)); } t += p.duree * part; } return t;
}

// ---- recensement : une division par escouade, convoi et batterie ; l'identifiant suit l'objet
void Divisions::recenser() {
  for (auto& d : liste) d.vue = false; const auto prendre = [&](UnitBranch b, int f, int groupe, int convoi) -> Division& {
    for (auto& d : liste) if (d.d.branch == b && int(d.d.faction) == f && d.groupe == groupe && d.convoi == convoi) { d.vue = true; return d; }
    Division n; n.d.id = prochain_++; n.d.branch = b; n.d.faction = uint8_t(f); n.d.allowed_domains = domains_of(b); n.groupe = groupe; n.convoi = convoi; n.vue = true; liste.push_back(n); return liste.back(); };
  const float secondes = float(100 * TICK * m_.echelle); const bool lent = m_.ticks % 100 == 0;
  if (m_.ia) m_.ia->inscrire(); if (m_.ia) for (int g = 0; g < m_.ia->nbGroupes(); ++g) { const auto& M = m_.ia->membres(g); int n = 0, c = -1; float jambe = 0, mun = 0, moral = 0; double plein = 0; bool humain = false;
      for (int k : M) { const Unite& u = m_.unites[size_t(k)]; humain |= u.humain; if (!vivant(u)) continue; if (c < 0) c = k; ++n; jambe = std::max(jambe, u.jambe); mun += float(u.munitions + u.reserve); moral += m_.ia->C.S[size_t(k)].moral; plein += m_.D.armes[size_t(u.arme) % m_.D.armes.size()].chargeur * 5; }
      if (c < 0 || humain) continue; const Unite& u = m_.unites[size_t(c)]; const size_t avant = liste.size(); Division& d = prendre(UnitBranch::Infantry, u.faction, g, -1); d.effectif = n; d.x = u.x; d.z = u.z; d.d.speed_mps = m_.D.reglages.course * 0.7f * (1 - 0.6f * jambe); d.d.ammo_ratio = plein > 0 ? std::min(1.f, float(mun / plein)) : 0.f; d.d.morale = moral / float(n); d.d.radar_sig = d.etat == Etat::Marche ? 0.15f : 0.08f;
      if (lent || avant != liste.size()) {   // le ravitaillement du secteur tenu le plus proche, moins ce que coûte la distance ; il ne change pas d'un coup
        const Secteur* q = nullptr; double bd = 1e30; const int ici = m_.strat->secteurDe(d.x, d.z); for (size_t k = 0; k < m_.strat->secteurs.size(); ++k) { const Secteur& s = m_.strat->secteurs[k]; if (s.s.owner_faction == NO_OWNER || !m_.strat->allies(u.faction, s.s.owner_faction)) continue; const double e = int(k) == ici ? 0 : dhypot(s.x - d.x, s.z - d.z); if (e < bd) { bd = e; q = &s; } }
        const float but = !q ? 1.f : std::clamp(q->s.supply_level - float(std::max(0.0, bd - 300) / 2000), 0.f, 1.f); d.d.home_base_id = q && q->ancre >= 0 ? uint32_t(q->ancre) : 0; d.d.supply_ratio += (but - d.d.supply_ratio) * (avant != liste.size() ? 1.f : std::min(1.f, secondes / 600)); } }   // sans arrière au scénario : chacun vit sur son stock
  for (auto& c : m_.convois) { if (c.etat == 1 || c.etat == 2) continue; Division& d = prendre(UnitBranch::LogisticsSupply, c.faction, -1, c.id); d.effectif = 1; d.x = c.x; d.z = c.z; d.d.speed_mps = m_.D.reglages.convoiVitesse; d.d.radar_sig = 0.4f; d.d.ammo_ratio = 1; d.d.morale = 1; d.d.home_base_id = uint32_t(c.origine); d.etat = c.etat == 3 ? Etat::Bloque : Etat::Marche; }
  for (size_t f = 0; f < m_.factions.size(); ++f) { const auto& A = m_.strat->arsenal[f]; if (A[0] <= 0) continue; const Structure* s = nullptr; size_t ou = 0; for (size_t k = 0; k < m_.structures.size(); ++k) { const Structure& q = m_.structures[k]; if (q.etat != 2 && q.c.faction == int(f) && stocke(q.c.role) && (!s || q.stock[Munitions] > s->stock[Munitions])) { s = &q; ou = k; } }
    if (!s) continue; Division& d = prendre(UnitBranch::ArtilleryStrike, int(f), -1, -1); d.effectif = A[0]; d.x = s->c.x; d.z = s->c.z; d.d.speed_mps = 0; d.d.home_base_id = uint32_t(ou); d.d.ammo_ratio = std::min(1.f, s->stock[Munitions] / 1000); d.d.radar_sig = 0.3f; }
  liste.erase(std::remove_if(liste.begin(), liste.end(), [](const Division& d) { return !d.vue; }), liste.end());
}
float Divisions::ravitaillement(const Unite& u) const { if (m_.ia) { const int g = m_.ia->groupeDe(u.id); for (auto& d : liste) if (d.groupe == g && g >= 0) return d.d.supply_ratio; } return 1; }
void Divisions::convoiPerdu(const Convoi& c) {   // ce qui n'arrivera pas manque tout de suite à ceux qui l'attendaient
  if (c.destination < 0 || size_t(c.destination) >= m_.structures.size()) return; const Structure& t = m_.structures[size_t(c.destination)]; int n = 0;
  for (auto& d : liste) if (d.d.branch == UnitBranch::Infantry && m_.strat->allies(c.faction, d.d.faction) && d.d.home_base_id < m_.structures.size()) { const StructureCfg& b = m_.structures[d.d.home_base_id].c; if (dhypot(b.x - t.c.x, b.z - t.c.z) < 100) { d.d.supply_ratio *= 0.6f; ++n; } }
  if (c.faction == m_.D.scenario.factionJoueur && n) m_.emettre("{\"type\":\"division\",\"etat\":\"prive\",\"nb\":" + T(n) + "}");
}
bool Divisions::acquise(int f, double x, double z) const {
  const double vue = m_.porteeVue(); for (auto& u : m_.unites) if (vivant(u) && m_.strat->allies(f, u.faction) && dhypot(u.x - x, u.z - z) < vue) return true;
  for (auto& p : m_.strat->pistes[size_t(f)]) if (p.age < 30 && dhypot(p.x - x, p.z - z) < std::max(80.f, p.rayon)) return true;
  for (auto& s : m_.structures) { if (s.etat == 2) continue; double l, p; Monde::versLocal(s, x, z, l, p); if (std::fabs(l) < s.c.l * 0.5 + 40 && std::fabs(p) < s.c.p * 0.5 + 40 && s.c.role != Role::Residentiel) return true; }
  return false;
}

// ---- réseau : routes et ponts du jeu, plus les passages à travers champs entre carrefours voisins
bool Divisions::degage(double ax, double az, double bx, double bz, bool murs) const {   // ni eau ni bâtiment sur la ligne
  const double L = dhypot(bx - ax, bz - az); const int n = int(L / 6) + 1; for (int i = 0; i <= n; ++i) { const double t = double(i) / n; if (eau(m_, ax + (bx - ax) * t, az + (bz - az) * t)) return false; }
  if (murs) for (auto& s : m_.structures) { if (s.c.role == Role::Pont || s.provisoire || dhypot(s.c.x - (ax + bx) * 0.5, s.c.z - (az + bz) * 0.5) > L * 0.5 + s.c.l + s.c.p) continue; double u0, v0, u1, v1; Monde::versLocal(s, ax, az, u0, v0); Monde::versLocal(s, bx, bz, u1, v1); double t0 = 0, t1 = 1; bool dedans = true;   // segment contre rectangle, 1 m de marge
    for (int k = 0; k < 2 && dedans; ++k) { const double o = k ? v0 : u0, d = k ? v1 - v0 : u1 - u0, h = (k ? s.c.p : s.c.l) * 0.5 + 1; if (std::fabs(d) < 1e-9) { dedans = std::fabs(o) <= h; continue; } double a = (-h - o) / d, b = (h - o) / d; if (a > b) std::swap(a, b); t0 = std::max(t0, a); t1 = std::min(t1, b); dedans = t0 <= t1; }
    if (dedans) return false; }
  return true;
}
void Divisions::corridors() {
  const size_t N = m_.noeuds.size(); if (noeuds_ == N) return; noeuds_ = N; champs_.clear(); std::vector<std::pair<double, int>> v;
  for (size_t i = 0; i < N; ++i) { const Noeud& a = m_.noeuds[i]; v.clear(); for (size_t j = 0; j < N; ++j) if (j != i) { const double d = dhypot(m_.noeuds[j].x - a.x, m_.noeuds[j].z - a.z); if (d > 1 && d < 500) v.push_back({d, int(j)}); }
    std::sort(v.begin(), v.end()); if (v.size() > 6) v.resize(6); for (auto [d, j] : v) { bool deja = false; for (auto& e : m_.aretes) deja |= (e.a == int(i) && e.b == j) || (e.b == int(i) && e.a == j); for (auto& e : champs_) deja |= e.a == j && e.b == int(i);
      if (!deja && degage(a.x, a.z, m_.noeuds[size_t(j)].x, m_.noeuds[size_t(j)].z)) champs_.push_back({int(i), j, float(d), Offroad}); } }
}
bool Divisions::troncon(const Division& d, double ax, double az, double bx, double bz, std::vector<Point>& r) {   // le plus rapide, pas le plus court
  ++calculs; corridors(); const size_t N = m_.noeuds.size(); const UnitBranch b = d.d.branch; const uint8_t ok = d.d.allowed_domains; const int f = d.d.faction, A = int(N), B = int(N) + 1; struct Lien { int v; float t, c; }; std::vector<std::vector<Lien>> adj(N + 2);   // t : s de marche ; c : ce que l'état-major accepte de payer
  const auto ferme = [&](double x, double z) { const Secteur* q = m_.strat->secteur(x, z); const uint8_t p = q ? q->s.owner_faction : NO_OWNER; return p != NO_OWNER && !m_.strat->peutPasser(f, p); };   // ni violation de neutralité par inadvertance
  const auto ou = [&](int i) { return i == A ? std::pair{ax, az} : i == B ? std::pair{bx, bz} : std::pair{m_.noeuds[size_t(i)].x, m_.noeuds[size_t(i)].z}; };
  const auto lier = [&](int i, int j, const CorridorEdge& e, double x, double z) { const float t = travel_time(e, b, d.d.speed_mps, degats(x, z), d.d.supply_ratio); const auto p = ou(i), q = ou(j); const float c = d.prudent && danger(f, p.first, p.second, q.first, q.second, bx, bz) ? t * 4 : t; adj[size_t(i)].push_back({j, t, c}); adj[size_t(j)].push_back({i, t, c}); };
  const auto arete = [&](const CorridorEdge& e) { if (traversable(b, ok, e)) lier(e.a, e.b, e, (m_.noeuds[size_t(e.a)].x + m_.noeuds[size_t(e.b)].x) * 0.5, (m_.noeuds[size_t(e.a)].z + m_.noeuds[size_t(e.b)].z) * 0.5); };
  for (auto& e : m_.aretes) { const bool leger = e.pont >= 0 && m_.structures[size_t(e.pont)].provisoire; arete({e.a, e.b, float(e.longueur), uint8_t(leger ? Road : Road | HeavyBridge), e.pont >= 0, e.coupee}); } if (ok & Offroad) for (auto& e : champs_) arete(e);
  const auto acces = [&](int k, double x, double z) { std::vector<std::pair<double, int>> v; for (size_t i = 0; i < N; ++i) { const double q = dhypot(m_.noeuds[i].x - x, m_.noeuds[i].z - z); if (q < 600) v.push_back({q, int(i)}); } std::sort(v.begin(), v.end()); int n = 0; for (auto [q, i] : v) { if (n >= 6) break; if (degage(x, z, m_.noeuds[size_t(i)].x, m_.noeuds[size_t(i)].z)) { lier(k, i, {k, i, float(q), Offroad}, x, z); ++n; } }
    if (!n) for (auto [q, i] : v) if (degage(x, z, m_.noeuds[size_t(i)].x, m_.noeuds[size_t(i)].z, false)) { lier(k, i, {k, i, float(q), Offroad}, x, z); break; } };   // au pied d'un mur, dans une cour : le carrefour le plus proche ; de près, l'escouade contourne
  acces(A, ax, az); acces(B, bx, bz); if (const double q = dhypot(bx - ax, bz - az); q < 600 && degage(ax, az, bx, bz)) lier(A, B, {A, B, float(q), Offroad}, ax, az);
  std::vector<float> g(N + 2, 1e30f), s(N + 2, 0.f); std::vector<int> pred(N + 2, -1); using E = std::pair<float, int>; std::priority_queue<E, std::vector<E>, std::greater<E>> file; g[size_t(A)] = 0; file.push({0.f, A});
  while (!file.empty()) { const auto [t, u] = file.top(); file.pop(); if (u == B) break; if (t > g[size_t(u)]) continue; for (auto [v, duree, w] : adj[size_t(u)]) { if (v < A && t + w < g[size_t(v)] && ferme(m_.noeuds[size_t(v)].x, m_.noeuds[size_t(v)].z)) continue; if (t + w < g[size_t(v)]) { g[size_t(v)] = t + w; s[size_t(v)] = s[size_t(u)] + duree; pred[size_t(v)] = u; file.push({t + w, v}); } } }
  if (pred[size_t(B)] < 0) return false; std::vector<int> c; for (int v = B; v != A; v = pred[size_t(v)]) c.push_back(v); std::reverse(c.begin(), c.end()); double px = ax, pz = az; float pt = 0;
  for (int v : c) { const double x = v == B ? bx : m_.noeuds[size_t(v)].x, z = v == B ? bz : m_.noeuds[size_t(v)].z; const int n = std::max(1, int(std::ceil(dhypot(x - px, z - pz) / PAS))); const float t = s[size_t(v)] - pt; for (int k = 1; k <= n; ++k) r.push_back({px + (x - px) * k / n, pz + (z - pz) * k / n, t / float(n), v == B && k == n}); px = x; pz = z; pt = s[size_t(v)]; }
  return true;
}

// ---- ordres
bool Divisions::deplacer(uint32_t id, double x, double z, bool ajouter, bool attaque, std::string& refus) {
  Division* p = trouver(id); if (!p || int(p->d.faction) != m_.D.scenario.factionJoueur) { refus = "cette division ne répond pas à vos ordres"; return false; } if (m_.statut != Statut::Commandant) { refus = "itinéraires réservés au Commandant"; return false; }
  Division& d = *p; d.prudent = false; if (d.d.branch == UnitBranch::ArtilleryStrike) { refus = "la batterie tire depuis son dépôt, elle ne se déplace pas"; return false; }
  if (d.d.gps_route.size() >= 16 && ajouter) { refus = "seize étapes au plus"; return false; } const auto avant = d.d.gps_route; const int k = m_.strat->secteurDe(x, z); if (k < 0) { refus = "hors de la carte"; return false; } if (const uint8_t o = m_.strat->secteurs[size_t(k)].s.owner_faction; o != NO_OWNER && !m_.strat->peutPasser(int(d.d.faction), o)) { refus = "pays neutre : demandez d'abord un droit de passage"; return false; }
  if (!ajouter) d.d.gps_route.clear(); d.d.gps_route.push_back({uint32_t(k), float(x), float(z), 0, attaque});
  if (d.convoi >= 0) { bool ok = false; deplacerConvoi(d, refus, ok); if (!ok) d.d.gps_route = avant; return ok; }
  wr::ai::Point but{float(x), 0, float(z)}; if (!m_.ia->praticable(but)) { d.d.gps_route = avant; refus = "endroit inaccessible"; return false; } d.d.gps_route.back().x = but.x; d.d.gps_route.back().z = but.z;
  if (!refaire(d)) { d.d.gps_route = avant; refaire(d); refus = "aucun passage jusque-là : pont coupé, ou pays neutre sans droit de passage"; return false; }
  m_.ia->marche(d.groupe); d.contact = false; d.calme = 0; suivre(d); return true;
}
bool Divisions::refaire(Division& d) {   // depuis sa position, par toutes les étapes qui restent
  std::vector<Point> r; double x = d.x, z = d.z; r.push_back({x, z, 0, false}); for (auto& w : d.d.gps_route) { const size_t n = r.size(); if (!troncon(d, x, z, w.x, w.z, r)) return false; w.eta_s = 0; for (size_t k = n; k < r.size(); ++k) w.eta_s += r[k].duree; x = w.x; z = w.z; }
  d.trace.swap(r); d.suivant = 1; d.etat = d.d.gps_route.empty() ? Etat::Arret : Etat::Marche; if (d.d.gps_route.empty()) d.trace.clear(); return true;
}
void Divisions::deplacerConvoi(Division& d, std::string& refus, bool& ok) {   // il passe par les étapes ; cliquer un dépôt ami en fait sa destination
  Convoi* c = nullptr; for (auto& q : m_.convois) if (q.id == d.convoi && q.etat != 1 && q.etat != 2) c = &q; if (!c) { refus = "ce convoi n'existe plus"; return; }
  int but = c->destination; const GpsWaypoint& w = d.d.gps_route.back(); for (size_t s = 0; s < m_.structures.size(); ++s) { const Structure& t = m_.structures[s]; if (t.etat != 2 && stocke(t.c.role) && t.c.faction >= 0 && m_.strat->allies(c->faction, t.c.faction) && dhypot(t.c.x - w.x, t.c.z - w.z) < 60) but = int(s); }
  std::vector<int> v; if (c->etape > 0 && c->etape < int(c->chemin.size()) && c->etat == 0) v = {c->chemin[size_t(c->etape - 1)], c->chemin[size_t(c->etape)]}; else v = {c->etape > 0 && c->etape <= int(c->chemin.size()) ? c->chemin[size_t(c->etape - 1)] : m_.noeudProche(c->x, c->z)};
  const size_t deb = v.size() - 1; const auto vers = [&](double x, double z) { const std::vector<int> q = m_.chemin(v.back(), m_.noeudProche(x, z), c->faction); if (q.empty()) return false; v.insert(v.end(), q.begin() + 1, q.end()); return true; };
  for (auto& e : d.d.gps_route) if (!vers(e.x, e.z)) { refus = "aucune route sûre jusque-là"; return; } if (!vers(m_.structures[size_t(but)].c.x, m_.structures[size_t(but)].c.z)) { refus = "aucune route sûre jusqu'au dépôt"; return; }
  c->chemin.swap(v); c->etape = int(deb); c->destination = but; c->etat = 0; ok = true;
}
void Divisions::annuler(uint32_t id) { Division* d = trouver(id); if (!d || d->trace.empty() || int(d->d.faction) != m_.D.scenario.factionJoueur) return; d->d.gps_route.clear(); if (d->groupe < 0) return; d->trace.clear(); d->etat = Etat::Arret; ordre(*d, d->x, d->z); }
void Divisions::annulerGroupe(int g) { for (auto& d : liste) if (d.groupe == g && g >= 0) { d.d.gps_route.clear(); d.trace.clear(); d.etat = Etat::Arret; } }
void Divisions::ordre(Division& d, double x, double z) { for (int k : m_.ia->membres(d.groupe)) { Unite& u = m_.unites[size_t(k)]; u.objX = x; u.objZ = z; } }

// ---- marche
bool Divisions::franchi(Division& d) {   // le point visé est atteint ; vrai s'il en reste
  if (d.trace[d.suivant].etape && !d.d.gps_route.empty()) d.d.gps_route.erase(d.d.gps_route.begin()); if (++d.suivant < d.trace.size()) return true;
  const Point p = d.trace.back(); d.trace.clear(); d.suivant = 0; d.etat = Etat::Arret; ordre(d, p.x, p.z); evenement(d, "arrivee"); return false;
}
void Divisions::suivre(Division& d) {   // 0,5 Hz : l'objectif de l'escouade glisse le long du tracé
  if (d.trace.empty()) return; const int c = chef(d); if (c < 0) return; const Unite& u = m_.unites[size_t(c)]; const bool feu = m_.ia->auContact(d.groupe), attaque = !d.d.gps_route.empty() && d.d.gps_route.front().attack_move;
  if (d.etat == Etat::Bloque) return;
  if (feu && !attaque) { d.calme = 0; if (d.etat != Etat::Contact) { d.etat = Etat::Contact; ordre(d, u.x, u.z); evenement(d, "contact"); } return; }   // surpris en marche : on se bat sur place ; un ordre d'attaque, lui, continue
  if (d.etat == Etat::Contact) { if ((d.calme += 2) < 10) return; d.etat = Etat::Marche; evenement(d, "repart"); }
  while (dhypot(d.trace[d.suivant].x - u.x, d.trace[d.suivant].z - u.z) < (d.suivant + 1 == d.trace.size() ? 6 : 14)) if (!franchi(d)) return;
  size_t k = d.suivant; if (!u.macro) while (k + 1 < d.trace.size() && !d.trace[k].etape && dhypot(d.trace[k + 1].x - u.x, d.trace[k + 1].z - u.z) < 120) ++k; ordre(d, d.trace[k].x, d.trace[k].z);   // de près, elle vise plus loin et choisit son chemin ; de loin, elle suit le tracé
}
bool Divisions::engager(const Division& d) {   // vue stratégique : une salve par minute de jeu et par homme, des deux côtés (DÉCLARÉ) ; en tactique, le vrai combat
  const int n = std::max(1, int(TICK * m_.echelle / 60)); bool tir = false; std::vector<int> v; for (auto& u : m_.unites) if (vivant(u) && !u.humain && dhypot(u.x - d.x, u.z - d.z) < CONTACT + 50) v.push_back(u.id); for (int k = 0; k < n; ++k) for (int i : v) if (Unite& u = m_.unites[size_t(i)]; vivant(u)) tir |= m_.feuMacro(u);
  return tir;   // faux : plus une cartouche, ou personne à portée ; la marche reprend
}
bool Divisions::avancer(Division& d, double dt, bool premier) {   // temps compressé : la colonne parcourt le tracé, le chef devant
  const int c = chef(d); if (c < 0) return false; Unite& u = m_.unites[size_t(c)]; if (!u.macro && m_.mode != Mode::Strategique) return false;
  bool proche = false, avecJoueur = false; for (auto& o : m_.unites) if (vivant(o) && m_.guerre[size_t(u.faction) * m_.factions.size() + size_t(o.faction)] && !(o.humain && m_.statut != Statut::Commandant) && dhypot(o.x - u.x, o.z - u.z) < (d.contact ? CONTACT + 50 : CONTACT)) { proche = true; avecJoueur |= o.faction == m_.D.scenario.factionJoueur; }
  if (proche && (!d.contact || m_.mode != Mode::Strategique || (premier && engager(d)))) { if (!d.contact) { d.contact = true; if (int(d.d.faction) == m_.D.scenario.factionJoueur || avecJoueur) m_.ralentir("contact"); evenement(d, "contact"); } return false; } if (!proche) d.contact = false;   // une seule alerte par rencontre : le joueur reste maître du temps
  double x = u.x, z = u.z; while (dt > 0) { const Point &p = d.trace[d.suivant], &a = d.trace[d.suivant - 1]; const double L = dhypot(p.x - a.x, p.z - a.z), v = p.duree > 0.01f ? L / p.duree : 1e9, q = dhypot(p.x - x, p.z - z); const double fait = std::min(q, v * dt); const double dx = q > 1e-6 ? (p.x - x) / q : 0, dz = q > 1e-6 ? (p.z - z) / q : 0;
    double y0 = x + dx * fait, y1 = z + dz * fait; const double derriere = dhypot(y0 - a.x, y1 - a.z); int r = 0; for (int k : m_.ia->membres(d.groupe)) { Unite& o = m_.unites[size_t(k)]; if (!vivant(o)) continue; const double e = std::min(derriere, 2.5 * r++); o.x = y0 - dx * e; o.z = y1 - dz * e; o.y = m_.solRoute(o.x, o.z); if (q > 1e-6) o.lacet = float(datan2(dx, dz)); o.vx = o.vz = 0; }
    x = y0; z = y1; dt -= v > 0 ? fait / v : dt; ordre(d, p.x, p.z); d.x = x; d.z = z; if (q - fait > 0.01) break; if (!franchi(d)) return false; }
  return true;
}
void Divisions::tick() {
  const bool lent = m_.ticks % 40 == 0 || m_.ticks % 100 == 0 || liste.empty(); const auto t0 = std::chrono::steady_clock::now();
  if (lent) { recenser(); long r = long(m_.noeuds.size()) * 1000; for (auto& e : m_.aretes) r += e.coupee ? 1 : 0;
    if (r != reseau_) { const bool premier = reseau_ < 0; reseau_ = r; if (!premier) for (auto& d : liste) if (d.groupe >= 0 && !d.trace.empty()) { const bool avant = d.etat == Etat::Bloque; if (refaire(d)) { if (avant) evenement(d, "repart"); } else { d.etat = Etat::Bloque; if (!avant) { ordre(d, d.x, d.z); evenement(d, "bloque"); } } } }   // le réseau a changé : pont coupé, réparé ou posé
    if (m_.mode == Mode::Strategique && m_.ia) for (auto& d : liste) if (d.groupe >= 0 && d.trace.empty()) for (int k : m_.ia->membres(d.groupe)) if (vivant(m_.unites[size_t(k)])) m_.ravitailler(m_.unites[size_t(k)]);
    for (auto& d : liste) { if (d.groupe >= 0) { suivre(d); continue; } if (d.convoi < 0) continue; d.trace.clear(); d.suivant = 1; for (auto& c : m_.convois) if (c.id == d.convoi) { d.trace.push_back({c.x, c.z, 0, false}); double x = c.x, z = c.z; for (size_t k = size_t(std::max(0, c.etape)); k < c.chemin.size(); ++k) { const Noeud& n = m_.noeuds[size_t(c.chemin[k])]; d.trace.push_back({n.x, n.z, float(dhypot(n.x - x, n.z - z)) / d.d.speed_mps, k + 1 == c.chemin.size()}); x = n.x; z = n.z; } }
      while (!d.d.gps_route.empty() && dhypot(d.d.gps_route.front().x - d.x, d.d.gps_route.front().z - d.z) < 60) d.d.gps_route.erase(d.d.gps_route.begin()); } }
  etatsMajors(TICK * m_.echelle);
  if (m_.mode != Mode::Tactique) for (auto& d : liste) if (d.groupe >= 0 && !d.trace.empty() && d.etat == Etat::Marche) { double reste = TICK * m_.echelle; for (bool premier = true; reste > 0; premier = false, reste -= 30) if (!avancer(d, std::min(30.0, reste), premier)) break; }   // par pas de 30 s de jeu : une colonne ne saute pas par-dessus l'ennemi
  if (lent) coutUs = std::max(coutUs * 0.95, std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count());
}
}  // namespace g1

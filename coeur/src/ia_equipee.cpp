// L'équipée : une escouade au calme prend les véhicules de son camp pour un long trajet, ou pour un coup de main sur des caisses adverses (braquage), et repart avec le butin. Tout est décidé ici ; le scénario ne pose que les lieux, les hommes et les engins.
//   - Embarque : chacun va à sa portière et s'assied ; Roule : le conducteur suit la route ; SurPlace : tous descendent, le combat et le vol suivent leurs règles habituelles (ia_escouade.cpp, ia_conteneurs.cpp) ; puis retour, mêmes étapes
//   - un ennemi vu en chemin : on descend et on se bat ; au retour, on passe
// Et investir() : l'objectif est un bâtiment tenu par l'ennemi, l'escouade s'en approche, puis le fouille salle par salle. Distances, durées et vitesses : DÉCLARÉES.
#include <algorithm>
#include <cmath>
#include "g1/ia_escouade.hpp"
#include "g1/maths.hpp"
#include "g1/monde.hpp"
#include "g1/strategie.hpp"

namespace g1 {
using wr::ai::Point; using wr::ai::TypeOrdre;
namespace {
constexpr double PORTEE_GARAGE = 60, LONG_TRAJET = 180, ROUTE_MAX = 90, COUP_MIN = 90, COUP_MAX = 900, AMAS = 30, GARDES = 45, RONDES = 110; constexpr float MILITAIRE = 0.6f; constexpr float ATTENTE_S = 60, FOUILLE_S = 300, CALME_S = 10, REPOS_S = 90, COUP_S = 150, COUP_PREMIER_S = 12, VITESSE = 13, GUET_S = 45, GUET_M = 34, VITESSE_FUITE = 17; constexpr int ENGINS_MAX = 2, HOMMES_MIN = 3;
bool debout(const Unite& u) { return u.etat != EtatUnite::Mort && u.pv > 0; }
}

bool IaEscouade::resteABord(const Unite& u) const {
  const int k = groupeDe(u.id); if (k < 0 || u.humain) return false; const Equipee& q = G[size_t(k)].eq; return (q.phase == Equipee::Embarque || q.phase == Equipee::Roule) && std::find(q.v.begin(), q.v.end(), u.vehicule) != q.v.end();
}

bool IaEscouade::trajet(const Vehicule& v, double x, double z, double recul, std::vector<V3>& r) const {   // de l'engin à la route la plus proche, par le réseau, jusqu'au point de la route le plus proche du but
  struct Pied { int a = -1; double t = 0, x = 0, z = 0, d = 1e30; }; const auto pied = [&](double px, double pz) { Pied m; for (size_t i = 0; i < m_.aretes.size(); ++i) { const Arete& a = m_.aretes[i]; if (a.coupee) continue; const Noeud &A = m_.noeuds[size_t(a.a)], &B = m_.noeuds[size_t(a.b)]; const double dx = B.x - A.x, dz = B.z - A.z, l2 = std::max(1.0, dx * dx + dz * dz), t = std::clamp(((px - A.x) * dx + (pz - A.z) * dz) / l2, 0.0, 1.0), qx = A.x + dx * t, qz = A.z + dz * t, d = dhypot(px - qx, pz - qz); if (d < m.d) m = {int(i), t, qx, qz, d}; } return m; };
  const Pied S = pied(v.p.x, v.p.z), E = pied(x, z); if (S.a < 0 || E.a < 0 || S.d > ROUTE_MAX || E.d > ROUTE_MAX) return false; r.clear(); r.push_back({S.x, 0, S.z}); if (S.d > 6) r.insert(r.begin(), {v.p.x, 0, v.p.z});
  if (S.a != E.a) { std::vector<int> mieux; double b = 1e30; const Arete &s = m_.aretes[size_t(S.a)], &e = m_.aretes[size_t(E.a)]; for (int i : {s.a, s.b}) for (int j : {e.a, e.b}) { std::vector<int> c = i == j ? std::vector<int>{i} : m_.chemin(i, j, -1); if (c.empty()) continue; double l = dhypot(m_.noeuds[size_t(i)].x - S.x, m_.noeuds[size_t(i)].z - S.z) + dhypot(m_.noeuds[size_t(j)].x - E.x, m_.noeuds[size_t(j)].z - E.z); for (size_t k = 1; k < c.size(); ++k) l += dhypot(m_.noeuds[size_t(c[k])].x - m_.noeuds[size_t(c[k - 1])].x, m_.noeuds[size_t(c[k])].z - m_.noeuds[size_t(c[k - 1])].z); if (l < b) { b = l; mieux = c; } }
    if (mieux.empty()) return false; for (int n : mieux) { const Noeud& q = m_.noeuds[size_t(n)]; if (dhypot(q.x - r.back().x, q.z - r.back().z) > 3) r.push_back({q.x, 0, q.z}); } }
  if (dhypot(E.x - r.back().x, E.z - r.back().z) > 3) r.push_back({E.x, 0, E.z});
  while (recul > 0 && r.size() >= 2) { V3 &a = r[r.size() - 2], &b = r.back(); const double l = dhypot(b.x - a.x, b.z - a.z); if (l > recul + 1) { b = {b.x + (a.x - b.x) * recul / l, 0, b.z + (a.z - b.z) * recul / l}; break; } if (r.size() == 2) break; recul -= l; r.pop_back(); }   // les engins s'arrêtent l'un derrière l'autre
  return r.size() >= 2;
}

bool IaEscouade::partir(Groupe& g, double x, double z, bool raid, bool retour) {   // choisit les engins et les places ; faux : pas de quoi emmener tout le monde
  Parc& P = *m_.parc; Equipee& q = g.eq; std::vector<int> h; const int c = chef(g); if (c < 0) return false; for (int k : g.u) if (debout(m_.unites[size_t(k)])) h.push_back(k); const Unite& C0 = m_.unites[size_t(c)];
  const auto places = [&](const Vehicule& v) { std::vector<int> r; for (size_t s = 0; s < v.occupants.size(); ++s) if (v.occupants[s] < 0 && !(m_.conteneurs && m_.conteneurs->siegePris(v.id, int(s))) && !(s < 4 && v.rangement.seat_weapons[s].weapon_id >= 0)) r.push_back(int(s)); return r; };
  const auto bon = [&](const Vehicule& v) { const VehiculeCfg& f = P.cfg(v); if (v.epave || v.feu > 0 || v.vendu || v.moteur < 0.15f || f.genre != Genre::Roues || f.L > 12 || v.pilote != Pilote::Aucun || v.occupants[0] >= 0 || dhypot(v.v.x, v.v.z) > 0.5) return false; for (const auto& r : v.roues) if (r.crevee || r.perdue) return false; return true; };
  std::vector<std::pair<int, int>> dispo; for (const Vehicule& v : P.V) { if (!bon(v) || dhypot(v.p.x - C0.x, v.p.z - C0.z) > (retour ? 120.0 : PORTEE_GARAGE)) continue; if (retour ? std::find(q.v.begin(), q.v.end(), v.id) == q.v.end() : v.faction != C0.faction) continue; bool pris = false; for (const Groupe& o : G) pris |= &o != &g && o.eq.phase != Equipee::Rien && std::find(o.eq.v.begin(), o.eq.v.end(), v.id) != o.eq.v.end(); if (!pris) dispo.push_back({int(places(v).size()), v.id}); }
  std::sort(dispo.begin(), dispo.end()); std::vector<int> pris; for (const auto& [n, id] : dispo) if (n >= int(h.size())) { pris = {id}; break; }   // un seul s'il suffit, le plus petit
  if (pris.empty()) { std::reverse(dispo.begin(), dispo.end()); int n = 0; for (const auto& [m, id] : dispo) if (int(pris.size()) < ENGINS_MAX && n < int(h.size())) { pris.push_back(id); n += m; } if (pris.empty() || (n < int(h.size()) && !retour)) return false; }
  std::vector<std::vector<V3>> T(pris.size()); for (size_t i = 0; i < pris.size(); ++i) if (!trajet(P.V[size_t(pris[i])], x, z, double(i) * 9, T[i])) return false;
  q.v = pris; q.places.clear(); std::vector<std::vector<int>> L; for (int id : pris) L.push_back(places(P.V[size_t(id)])); size_t e = 0; std::vector<size_t> n(pris.size(), 0);
  for (int k : h) { for (size_t t = 0; t < pris.size() && n[e] >= L[e].size(); ++t) e = (e + 1) % pris.size(); if (n[e] >= L[e].size()) break; q.places.push_back({k, pris[e], L[e][n[e]++]}); e = (e + 1) % pris.size(); }   // chaque engin a d'abord son conducteur
  for (size_t i = 0; i < pris.size(); ++i) { Vehicule& v = P.V[size_t(pris[i])]; v.trajet = T[i]; v.etape = 1; v.repos = v.bloque = 0; }
  if (!retour) { q.bx = P.V[size_t(pris[0])].p.x; q.bz = P.V[size_t(pris[0])].p.z; const Unite& u = m_.unites[size_t(c)]; q.ox = u.objX; q.oz = u.objZ; q.x = x; q.z = z; q.raid = raid; q.partis = int(h.size()); if (raid) for (int k : g.u) { m_.unites[size_t(k)].objX = x; m_.unites[size_t(k)].objZ = z; } }
  q.retour = retour; q.phase = Equipee::Embarque; q.depuis = q.calme = 0;
  m_.emettre("{\"type\":\"equipee\",\"nature\":\"" + std::string(retour ? "retour" : raid ? "coup" : "trajet") + "\",\"faction\":" + std::to_string(C0.faction) + ",\"unite\":" + std::to_string(c) + "}"); return true;
}
void IaEscouade::clore(Groupe& g) {   // chacun redevient un homme à pied ; l'objectif d'avant le coup de main lui est rendu
  Equipee& q = g.eq; for (int id : q.v) { Vehicule& v = m_.parc->V[size_t(id)]; v.trajet.clear(); if (v.occupants.empty() || v.occupants[0] < 0 || !m_.unites[size_t(v.occupants[0])].humain) { v.gaz = v.volant = 0; v.freinMain = true; } }
  if (q.raid) for (int k : g.u) { m_.unites[size_t(k)].objX = q.ox; m_.unites[size_t(k)].objZ = q.oz; } q = {}; q.repos = REPOS_S; g.objX = 1e30;
}

void IaEscouade::deciderEquipee(int k) {
  Groupe& g = G[size_t(k)]; const wr::ai::Escouade& e = C.E[size_t(g.esc)]; const int c = chef(g); if (c < 0 || e.aContact || e.moral < 0.55f || e.effectif == TypeOrdre::Repli) return; const Unite& u = m_.unites[size_t(c)]; int n = 0; for (int h : g.u) { const Unite& o = m_.unites[size_t(h)]; if (!debout(o)) continue; ++n; if (o.vehicule >= 0 || o.charge >= 0 || C.S[size_t(h)].alerte == wr::ai::Alerte::Combat) return; } if (n < HOMMES_MIN) return;
  if (g.inv == 0 && dhypot(u.objX - u.x, u.objZ - u.z) > LONG_TRAJET && partir(g, u.objX, u.objZ, false, false)) return;
  if (!m_.conteneurs || m_.conteneurs->C.empty() || g.bat >= 0 || g.inv) return; Conteneurs& K = *m_.conteneurs; if (coupA_.size() < m_.factions.size()) coupA_.resize(m_.factions.size(), C.temps + COUP_PREMIER_S); if (n < 4 || C.temps < coupA_[size_t(u.faction)]) return; coupA_[size_t(u.faction)] = C.temps + 10;
  double mieux = 0, x = 0, z = 0; bool force = false; for (const Conteneur& a : K.C) {   // le plus beau lot : ce que valent les caisses à portée d'un même arrêt, moins ce qui les garde et la route
    if (a.ou != Lieu::Sol || a.faction == u.faction || (a.faction >= 0 && !m_.guerre[size_t(u.faction) * m_.factions.size() + size_t(a.faction)])) continue; const double d = dhypot(a.x - u.x, a.z - u.z); if (d < COUP_MIN || d > COUP_MAX) continue; double w = 0; double gardes = 0; for (const Conteneur& b : K.C) if (b.ou == Lieu::Sol && b.faction == a.faction && dhypot(b.x - a.x, b.z - a.z) < AMAS) for (const Case& s : b.cases) w += K.valeur(s);
    for (const Unite& o : m_.unites) if (debout(o) && !o.humain && m_.hostiles(u, o)) { const double q = dhypot(o.x - a.x, o.z - a.z); gardes += q < GARDES ? 1 : q < RONDES ? 0.5 : 0; } if (gardes >= n) continue; const double r = 1 - gardes / double(n + 1); w = w * r * r * (a.faction >= 0 ? MILITAIRE : 1) - d * 0.02; if (w > mieux) { mieux = w; x = a.x; z = a.z; force = gardes * 2 >= n; } }   // une maison civile passe avant une caserne, une ronde proche compte pour moitié
  if (mieux > 0 && partir(g, x, z, true, false)) { g.eq.force = force; coupA_[size_t(u.faction)] = C.temps + COUP_S; }                             // force : bien gardé, on garde les fusils avec soi ; sinon ils voyagent au coffre
}
bool IaEscouade::reprendrait(const Groupe& g, double x, double z, double rayon) const {   // reste-t-il ici quelque chose à emporter, et de la place pour le mettre ?
  const Conteneurs& K = *m_.conteneurs; const int f = m_.unites[size_t(g.u[0])].faction; for (const Conteneur& c : K.C) { if (c.ou != Lieu::Sol || c.faction == f || dhypot(c.x - x, c.z - z) > rayon) continue; int w = 0; for (const Case& q : c.cases) w += K.valeur(q); if (w <= 0) continue; if (K.masse(c) > 45) { for (int h : g.u) if (debout(m_.unites[size_t(h)]) && h != chef(g) && K.meilleure(c, h) >= 0) return true; continue; } for (int id : g.eq.v) if (K.tient(m_.parc->V[size_t(id)], c)) return true; } return false;
}

void IaEscouade::equipees(double dt) {
  if (!m_.parc || m_.parc->V.empty() || m_.aretes.empty()) return; Parc& P = *m_.parc;
  for (size_t k = 0; k < G.size(); ++k) { Groupe& g = G[k]; Equipee& q = g.eq; if (g.joueur) continue;
    if (q.phase == Equipee::Rien) { if (!g.detail || g.ronde || g.parJoueur || (q.repos -= float(dt)) > 0) continue; q.repos = 2 + float(k % 5) * 0.2f; deciderEquipee(int(k)); continue; }
    q.depuis += float(dt); int vivants = 0, abord = 0; for (int h : g.u) vivants += debout(m_.unites[size_t(h)]); if (!vivants || g.parJoueur) { clore(g); continue; }   // le joueur a donné un ordre : il passe avant
    std::erase_if(q.places, [&](const std::array<int, 3>& p) { return !debout(m_.unites[size_t(p[0])]); }); for (const auto& p : q.places) { const Unite& u = m_.unites[size_t(p[0])]; abord += u.vehicule == p[1] && u.monte <= 0; }
    const auto conducteur = [&](int id) { const int o = P.V[size_t(id)].occupants[0]; return o >= 0 && debout(m_.unites[size_t(o)]) ? o : -1; }; const auto freiner = [&] { for (int id : q.v) { Vehicule& v = P.V[size_t(id)]; if (conducteur(id) < 0) continue; const double a = P.vitesse(v); v.volant = 0; v.gaz = a > 1.5 ? -1.f : 0.f; v.freinMain = a <= 1.5; } };
    const wr::ai::Escouade& e = C.E[size_t(g.esc)]; if (q.raid && !q.retour) for (int h : g.u) { m_.unites[size_t(h)].objX = q.x; m_.unites[size_t(h)].objZ = q.z; }   // l'état-major ne le rappelle pas en plein coup
    if (q.phase == Equipee::Embarque) {
      if (e.aContact && !q.retour) { clore(g); continue; } for (auto& p : q.places) if (p[2] != 0 && conducteur(p[1]) < 0) { bool quelquun = false; for (const auto& o : q.places) quelquun |= o[1] == p[1] && o[2] == 0; if (!quelquun && m_.unites[size_t(p[0])].vehicule < 0) p[2] = 0; }   // le conducteur est tombé : un autre prend le volant
      if (abord < int(q.places.size()) && q.depuis < ATTENTE_S) continue; bool pret = false; for (int id : q.v) pret |= conducteur(id) >= 0; if (!pret) { if (q.depuis > ATTENTE_S * 2) clore(g); continue; } q.phase = Equipee::Roule; q.depuis = 0; continue; }
    if (q.phase == Equipee::Roule) {
      double reste = 0; bool arrete = true, tous = true, panne = false; for (int id : q.v) { Vehicule& v = P.V[size_t(id)]; const int c = conducteur(id); if (c < 0) { bool vide = true; for (int o : v.occupants) vide &= o < 0; panne |= !vide; continue; } panne |= v.epave || v.feu > 0 || (v.moteur <= 0.02f && dhypot(v.v.x, v.v.z) < 1); const double r = P.rouler(v, q.retour ? VITESSE_FUITE : VITESSE, dt); reste = std::max(reste, r); arrete &= dhypot(v.v.x, v.v.z) < 0.6; tous &= r < 3; }
      const bool menace = !q.retour && [&] { for (const auto& p : q.places) if (const wr::ai::Contact* m = C.menace(p[0]); m && m->visible && m->confirme && m->cible >= 0 && sait(m_.unites[size_t(m->cible)], m_.unites[size_t(p[0])]) && dhypot(m->pos.x - m_.unites[size_t(p[0])].x, m->pos.z - m_.unites[size_t(p[0])].z) < 70) return true; return false; }(); if (menace) q.calme = 1e9f;
      if (q.calme > 1e8f || panne) { freiner(); if (!arrete) continue; tous = true; } if (!(tous && arrete) && q.depuis < 240) continue; freiner();
      m_.emettre("{\"type\":\"equipee\",\"nature\":\"" + std::string(q.retour ? "rentree" : "arrivee") + "\",\"faction\":" + std::to_string(m_.unites[size_t(g.u[0])].faction) + ",\"unite\":" + std::to_string(chef(g)) + "}");
      if (!q.raid || (q.retour && !panne)) { clore(g); continue; } q.phase = Equipee::SurPlace; q.depuis = q.calme = 0; g.objX = 1e30; continue; }
    // sur place : le vol et le combat vont leur train ; on repart quand il n'y a plus rien à prendre, quand c'est trop long, ou quand trop d'hommes sont tombés
    freiner(); bool occupes = false; for (int h : g.u) { const Unite& u = m_.unites[size_t(h)]; if (debout(u)) occupes |= u.charge >= 0 || (m_.conteneurs && size_t(h) < m_.conteneurs->affaires.size() && m_.conteneurs->affaires[size_t(h)].quoi > Affaire::Servir && m_.conteneurs->affaires[size_t(h)].t > 0); }
    const bool perte = vivants * 2 <= q.partis, tard = q.depuis > FOUILLE_S; q.calme = !occupes && (perte || (!e.aContact && !reprendrait(g, q.x, q.z, AMAS + 10))) ? q.calme + float(dt) : 0; if (q.calme < (perte ? 1.f : CALME_S) && !(tard && !occupes)) continue;
    if (!partir(g, q.bx, q.bz, true, true)) clore(g); }                                     // plus d'engin en état : on rentre à pied
}

bool IaEscouade::embarquer(Unite& u, Suivi& w, const wr::ai::Soldat& s, double dt) {   // jusqu'à sa portière, puis à son siège
  Equipee& q = G[size_t(groupeDe(u.id))].eq; if (u.charge >= 0 || u.poche.t > 0 || u.lancer != 0 || s.intention.geste == wr::ai::Geste::Fuir) return false; const auto p = std::find_if(q.places.begin(), q.places.end(), [&](const std::array<int, 3>& o) { return o[0] == u.id; }); if (p == q.places.end()) return false;
  if (const wr::ai::Contact* m = C.menace(u.id); m && m->visible && (!q.retour || dhypot(m->pos.x - u.x, m->pos.z - u.z) < 12)) return false; Parc& P = *m_.parc; Vehicule& v = P.V[size_t((*p)[1])]; if (v.epave || v.feu > 0) return false;
  if (!q.retour && u.cache >= 0) return porter(u, w, s, dt);                                // d'abord reprendre l'arme laissée dans la caisse du camp
  if (q.depuis < ATTENTE_S * 0.8f && ouRanger(u, v, (*p)[2]) == Range::Coffre) if (const Soute* S = P.soute(v, 0)) {   // coup de main discret, longue route au calme : l'arme longue voyage au coffre, il garde son arme de poing
    bool libre = false, attend = false; for (size_t k = 0; k < S->ancres.size(); ++k) libre |= v.rangement.trunk_weapons[k].weapon_id < 0; for (const Unite& o : m_.unites) attend |= o.id != u.id && wr::veh::stowing(wr::veh::Move(o.gv.quoi)) && o.gv.vehicule == v.id;
    if (libre && v.rangement.current_cargo_kg + 6 < v.rangement.max_cargo_kg) { const V3 f = P.origine(v) + axesDe(v).versMonde(S->acces); if (attend && dhypot(f.x - u.x, f.z - u.z) < 2.6) { deplacer(m_, u, 0, 0, dt); return true; } return auCoffre(u, w, v, dt); } }
  const VehiculeCfg& c = P.cfg(v); const Axes A = axesDe(v); const V3 o = P.origine(v), l = A.versLocal(V3{u.x, u.y, u.z} - o), si = c.sieges.empty() ? V3{} : c.sieges[size_t(std::min((*p)[2], int(c.sieges.size()) - 1))]; const double cote = si.x > 0.05 ? 1 : si.x < -0.05 ? -1 : l.x < 0 ? -1 : 1, bord = c.l * 0.5 + 0.7;
  V3 seuil, place{cote * bord, 0, si.z}; P.passage(v, (*p)[2], seuil, place); V3 but = o + A.versMonde(place); if (l.x * cote < c.l * 0.5) { const bool devant = std::fabs(l.z - c.zAvant) < std::fabs(l.z - c.zArriere); const double bout = devant ? c.zAvant + 0.9 : c.zArriere - 0.9; but = std::fabs(l.z - bout) < 1.2 || (devant ? l.z > bout : l.z < bout) ? o + A.versMonde({cote * (bord + 0.3), 0, bout}) : o + A.versMonde({(l.x < 0 ? -1 : 1) * (bord + 0.3), 0, bout}); }   // du mauvais côté : il contourne l'engin
  const double dx = but.x - u.x, dz = but.z - u.z, d = dhypot(dx, dz); u.couvert = u.couche = false; u.adosse = false; u.muret = 0; u.etat = EtatUnite::Patrouille; u.cible = -1; const float vit = q.retour ? 5.2f : 3.4f;
  const V3 porte = o + A.versMonde(place); const bool pret = auPoing(u, dhypot(porte.x - u.x, porte.z - u.z), dt); if (dhypot(porte.x - u.x, porte.z - u.z) < 0.6 || (P.proche(u, 0.6) == v.id && q.depuis > 20)) { if (!pret) { deplacer(m_, u, 0, 0, dt); return true; } if (P.monter(u, v.id, (*p)[2])) w.route.clear(); else q.places.erase(p); return true; }
  if (d > 6 && suivre(u, w, but.x, but.z, vit, dt)) return true; deplacer(m_, u, float(dx / std::max(d, 0.1) * std::min(double(vit), d / dt)), float(dz / std::max(d, 0.1) * std::min(double(vit), d / dt)), dt); u.lacet = float(datan2(dx, dz)); u.tangage = 0; return true;
}

// d'où observer sans être vu : derrière un muret ou un angle, à 28-50 m, accroupi hors de vue de la porte et des quatre coins du bâtiment
Point IaEscouade::posteDeGuet(int interieur, Point porte, Point ici) {
  const Structure& s = m_.structures[size_t(m_.interieurs[size_t(interieur)].structure)]; std::array<Point, 5> O; for (int k = 0; k < 4; ++k) { double x, z; Monde::versMonde(s, (k & 1 ? 1 : -1) * (s.c.l * 0.5 + 5), (k & 2 ? 1 : -1) * (s.c.p * 0.5 + 5), x, z); O[size_t(k)] = {float(x), 1.6f, float(z)}; } O[4] = {porte.x, 1.6f, porte.z};
  Point r = porte; double mieux = 1e9; for (int i = 0; i < 36; ++i) for (double d : {28., 34., 41., 49.}) { const double a = i * 0.17453292519943; Point p{float(s.c.x + dsin(a) * (d + s.c.l * 0.5)), 0, float(s.c.z + dcos(a) * (d + s.c.l * 0.5))}; if (!nav.libre(p.x, p.z)) continue; int vus = 0; const Point tete{p.x, 0.9f, p.z}; for (const Point& o : O) vus += vue(o, tete);
    const double w = vus * 25 + dhypot(p.x - ici.x, p.z - ici.z) * 0.5 + (d - 28) * 0.3; if (w < mieux) { mieux = w; r = p; } } return r;
}

// ---- l'objectif est dans un bâtiment ouvert tenu par l'ennemi
bool IaEscouade::investir(Groupe& g, const Unite& t, double dt) {
  if (g.bat >= 0 || g.eq.phase != Equipee::Rien) return false; const bool change = dhypot(t.objX - g.objX, t.objZ - g.objZ) > 2; const wr::ai::Escouade& e = C.E[size_t(g.esc)]; const Point ici{float(t.x), 0, float(t.z)};
  if (change) { g.inv = 0; const int b = batiment({float(t.objX), 0, float(t.objZ)}, 0.5); if (b < 0) return false; const Structure& s = m_.structures[size_t(m_.interieurs[size_t(b)].structure)]; if (s.c.faction < 0 || s.c.faction == t.faction || !m_.guerre[size_t(t.faction) * m_.factions.size() + size_t(s.c.faction)]) return false; g.invBat = b; g.inv = 1; g.guet = 0; g.guetOk = false; g.objX = t.objX; g.objZ = t.objZ; g.invCalme = 1e9f; }
  if (!g.inv) return false; const wr::ai::Posture p = g.cfg >= 0 && m_.D.scenario.escouades[size_t(g.cfg)].discret ? wr::ai::Posture::Discrete : wr::ai::Posture::Agressive;
  if (g.inv == 3) return true; const bool repris = !e.aContact && e.moral >= 0.45f && e.effectif != TypeOrdre::Repli;
  if (g.inv == 2) { int faites = 0; for (int q : g.ordre.pieces) faites += C.pieces[size_t(q)].etat != wr::ai::EtatPiece::Inconnue; if (faites == int(g.ordre.pieces.size())) { g.inv = 3; wr::ai::Ordre o; o.type = TypeOrdre::Tenir; o.cible = C.pieces[size_t(g.ordre.pieces.back())].centre; g.ordre.pieces.clear(); C.ordonner(g.esc, o, ici); m_.emettre("{\"type\":\"nettoyage\",\"escouade\":" + std::to_string(groupeDe(t.id)) + ",\"etat\":\"fin\"}"); return true; }
    g.invCalme = repris && e.effectif != TypeOrdre::Nettoyer ? g.invCalme + float(dt) : 0.f; if (g.invCalme > 15) { g.inv = 1; g.invCalme = 1e9f; } return true; }
  std::vector<int> S; if (!g.ordre.pieces.empty()) S = g.ordre.pieces; else { S = salles(g.invBat, ici); if (S.empty()) { g.inv = 0; return false; } g.ordre.pieces = S; } const auto& q = C.pieces[size_t(S[0])].portes[0]; const bool furtif = p == wr::ai::Posture::Discrete, guette = furtif && g.guet < GUET_S && !e.aContact; if (guette && !g.guetOk) { g.guetP = posteDeGuet(g.invBat, q.pos, ici); g.guetOk = true; } Point a = guette ? g.guetP : q.pos - q.dedans * 14.f; accessible(a);
  if (furtif && enTraque(groupeDe(t.id))) { g.guet = std::min(g.guet, GUET_S - 8); g.invCalme = 0; return true; }   // un homme est parti sur une sentinelle : on attend
  if (guette && dhypot(a.x - t.x, a.z - t.z) < 6) { if (g.guet <= 0) { wr::ai::Ordre o; o.type = TypeOrdre::Tenir; o.posture = p; o.cible = ici; o.rayon = 6; const double gx = q.pos.x - t.x, gz = q.pos.z - t.z, gd = std::max(1.0, dhypot(gx, gz)); o.cap = {float(gx / gd), 0, float(gz / gd)}; C.ordonner(g.esc, o, ici); } g.guet += float(dt); if (g.guet >= GUET_S) g.invCalme = 1e9f; return true; }   // à l'écart, il observe les rondes avant d'entrer
  if ((!guette && dhypot(a.x - t.x, a.z - t.z) < 9) || dhypot(q.pos.x - t.x, q.pos.z - t.z) < 12) { wr::ai::Ordre o; o.type = TypeOrdre::Nettoyer; o.posture = p; o.pieces = S; o.cible = q.pos; C.ordonner(g.esc, o, ici); g.inv = 2; g.invCalme = 0; m_.emettre("{\"type\":\"nettoyage\",\"escouade\":" + std::to_string(groupeDe(t.id)) + ",\"etat\":\"debut\"}"); return true; }
  g.invCalme = repris ? g.invCalme + float(dt) : 0.f; if (g.invCalme > 20) { g.invCalme = 0; wr::ai::Ordre o; o.type = TypeOrdre::Bonds; o.posture = p; o.cible = a; o.rayon = 6; const double d = std::max(1.0, dhypot(a.x - t.x, a.z - t.z)); o.cap = {float((a.x - t.x) / d), 0, float((a.z - t.z) / d)}; C.ordonner(g.esc, o, {1e6f, 0, 1e6f}); } return true;
}
}  // namespace g1

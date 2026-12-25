// Les soldats qui ont reçu l'ordre de suivre le joueur montent avec lui : chacun pose d'abord son arme de rechange au coffre, fait le tour jusqu'à sa portière et s'assied ; à l'arrêt, il redescend et la reprend.
// Mêmes gestes, mêmes durées et mêmes portières que le joueur (soutes.cpp). Distances : DÉCLARÉES.
#include <algorithm>
#include <cmath>
#include "g1/ia_escouade.hpp"
#include "g1/maths.hpp"
#include "g1/monde.hpp"

namespace g1 {
using wr::veh::Move;
static bool debout(const Unite& u) { return u.etat != EtatUnite::Mort && u.pv > 0; }
static constexpr float DECROCHE_S = 0.9f;   // comme ia_port.cpp
bool IaEscouade::auCoffre(Unite& u, Suivi& w, Vehicule& v, double dt) {   // derrière la voiture, le hayon s'ouvre, l'arme longue y va ou en revient
  Parc& P = *m_.parc; const Soute* S = P.soute(v, 0); if (!S) return false; const V3 o = P.origine(v), a = o + axesDe(v).versMonde(S->acces), l = axesDe(v).versLocal(V3{u.x, u.y, u.z} - o); const VehiculeCfg& c = P.cfg(v); const double d = dhypot(a.x - u.x, a.z - u.z); u.couvert = u.couche = false; u.etat = EtatUnite::Patrouille; u.cible = -1; u.tangage = 0;
  if (d <= 0.7) { u.lacet = float(datan2(o.x - u.x, o.z - u.z)); P.geste(u, int(Move::Stow), v, -1, l, 0, std::max(0, u.depot & 3)); P.ouvrirSoute(v, 0, true); return true; }
  V3 b = a; if (l.z > c.zArriere - 0.2 && std::fabs(S->acces.z - c.zArriere) < 1.5) { const double bord = (l.x < 0 ? -1 : 1) * (c.l * 0.5 + 0.8); b = o + axesDe(v).versMonde(V3{bord, 0, l.z > c.zAvant && std::fabs(l.x) < c.l * 0.5 + 0.4 ? l.z : c.zArriere - 0.7}); }   // il longe la voiture
  const double dx = b.x - u.x, dz = b.z - u.z, e = std::max(0.1, dhypot(dx, dz)); if (e > 6 && suivre(u, w, b.x, b.z, 3.2f, dt)) return true; deplacer(m_, u, float(dx / e * std::min(2.4, e / dt)), float(dz / e * std::min(2.4, e / dt)), dt); u.lacet = float(datan2(dx, dz)); return true;
}
// Où voyagera l'arme longue ? Avec lui si ça peut tirer, au coffre pour un coup discret ou une longue route, sur le siège d'à côté pour un conducteur seul devant. Il compare, comme pour la
// bretelle (ia_port.cpp). Poids DÉCLARÉS.
IaEscouade::Range IaEscouade::ouRanger(const Unite& u, const Vehicule& v, int siege) const {
  const int k = groupeDe(u.id); if (k < 0 || u.depot >= 0 || !cachable(u)) return Range::Garder; const Parc& P = *m_.parc; const Equipee& q = G[size_t(k)].eq; const wr::ai::Contact* m = C.menace(u.id); const bool coup = q.phase == Equipee::Embarque || q.phase == Equipee::Roule;
  const float danger = std::min(1.f, (m && C.temps - m->vuA < 30 ? 0.6f : 0.f) + (C.temps < C.E[size_t(G[size_t(k)].esc)].combatJusqua ? 0.4f : 0.f) + (coup && q.retour ? 0.3f : 0.f)), route = coup ? float(std::min(0.2, dhypot(q.x - v.p.x, q.z - v.p.z) / 3000)) : 0.f;
  const Soute* S = P.soute(v, 0); bool place = false; if (S && !S->fixe && !S->petit && v.rangement.current_cargo_kg + 6 < v.rangement.max_cargo_kg) for (size_t i = 0; i < S->ancres.size() && i < 4; ++i) place |= v.rangement.trunk_weapons[i].weapon_id < 0;
  bool seul = siege == 0 && v.rangement.seat_slots_total > 1 && v.occupants.size() > 1 && v.occupants[1] < 0 && v.rangement.seat_weapons[1].weapon_id < 0 && !(m_.conteneurs && m_.conteneurs->siegePris(v.id, 1)); for (const auto& o : q.places) seul &= !(o[1] == v.id && o[2] == 1);
  const float garder = 0.4f + 0.9f * danger + (siege ? 0.1f : -0.25f), coffre = place && u.vehicule < 0 ? 0.35f + (coup && q.raid && !q.force && !q.retour ? 0.35f : 0.f) + route - 0.8f * danger : -1.f, assise = seul ? 0.45f + 0.8f * danger : -1.f;
  return coffre > garder && coffre > assise ? Range::Coffre : assise > garder ? Range::Siege : Range::Garder;
}
// Assis, une arme en travers du dos est intenable : il la décroche en approchant et la tient d'une main, l'autre ouvrira la portière. Vrai : il peut monter.
bool IaEscouade::auPoing(Unite& u, double reste, double dt) { u.portT = std::max(0.f, u.portT - float(dt)); if (u.port == 1 && reste < 7) { u.port = 0; u.portT = DECROCHE_S; dire(u, "main"); } return u.port != 1 && u.portT <= 0; }
void IaEscouade::armeABord(Unite& u) {   // assis au volant, personne à côté : elle va sur le siège
  if (u.siege || u.depot >= 0 || u.gv.quoi || groupeDe(u.id) < 0) return; Vehicule& v = m_.parc->V[size_t(u.vehicule)]; if (ouRanger(u, v, 0) != Range::Siege) return; rentrer(u); if (m_.parc->rangerIA(u, v, true, 1)) { u.port = 2; dire(u, "siege"); } else reprendreArme(u);
}
void IaEscouade::armeDuSiege(Unite& u) {   // il descend : il la reprend sur le siège
  if (u.depot < 0 || !(u.depot & 4) || u.vehicule != u.depot / 8) return; if (m_.parc->rangerIA(u, m_.parc->V[size_t(u.vehicule)], false)) { if (u.poche.enPoing || u.arme == nues_) reprendreArme(u); u.port = 0; u.portT = 0.4f; dire(u, "reprend_siege"); } else u.depot = -1;
}
bool IaEscouade::vehicules(Unite& u, Suivi& w, const wr::ai::Soldat& s, double dt) {
  if (!m_.parc) return false; Parc& P = *m_.parc; const Unite& J = m_.unites[size_t(m_.joueur)]; auto& G = u.gv;
  if (wr::veh::stowing(Move(G.quoi))) {   // le geste du coffre, jusqu'au bout sauf danger
    Vehicule& v = P.V[size_t(G.vehicule)]; const wr::ai::Contact* m = C.menace(u.id); const bool colle = m && m->visible && dhypot(m->pos.x - u.x, m->pos.z - u.z) < 12;   // comme porter() : on reprend son arme même sous le feu, sauf ennemi à deux pas ; on ne la range jamais en plein combat
    if ((s.alerte == wr::ai::Alerte::Combat && (u.depot < 0 || colle)) || dhypot(v.v.x, v.v.z) > 1) { P.ouvrirSoute(v, 0, false); G = {}; return false; } deplacer(m_, u, 0, 0, dt); if (!G.prise && G.t >= wr::veh::seated_s(Move::Stow)) { G.prise = true; const bool pose = u.depot < 0; if (pose && cachable(u)) { rentrer(u); if (P.rangerIA(u, v, true)) { u.port = 2; dire(u, "coffre"); } else reprendreArme(u); } else if (P.rangerIA(u, v, pose) && !pose && u.poche.enPoing) { reprendreArme(u); u.port = 0; u.portT = 0.4f; dire(u, "reprend_coffre"); } P.ouvrirSoute(v, 0, false); } if (G.t >= G.duree) G = {}; return true; }
  if (const int k = groupeDe(u.id); k >= 0 && this->G[size_t(k)].eq.phase == Equipee::Embarque && u.pv > 0 && embarquer(u, w, s, dt)) return true;
  if (s.alerte == wr::ai::Alerte::Combat || u.pv <= 0 || u.charge >= 0) return false; const int g = groupeDe(u.id); if (g < 0) return false;
  const auto vers = [&](double x, double z) { const double d = dhypot(x - u.x, z - u.z); u.couvert = u.couche = false; u.etat = EtatUnite::Patrouille; u.cible = -1; if (d > 2 && suivre(u, w, x, z, d > 8 ? 4.5f : 2.6f, dt)) return; deplacer(m_, u, float((x - u.x) / std::max(d, 0.1) * 2), float((z - u.z) / std::max(d, 0.1) * 2), dt); u.lacet = float(datan2(x - u.x, z - u.z)); };
  const auto coffre = [&](Vehicule& v) { auCoffre(u, w, v, dt); };
  const bool avec = J.vehicule >= 0 && J.pv > 0;
  if (u.depot >= 0 && (!avec || J.vehicule != u.depot / 8)) {   // descendu : il reprend son arme, si personne ne s'est servi
    Vehicule& v = P.V[size_t(u.depot / 8)]; if (v.epave || v.feu > 0 || dhypot(v.v.x, v.v.z) > 1 || v.rangement.trunk_weapons[size_t(u.depot & 3)].weapon_id < 0 || dhypot(v.p.x - u.x, v.p.z - u.z) > 25) { u.depot = -1; return false; } coffre(v); return true; }
  const auto suivant = [&](int i) { const int h = groupeDe(i); return h >= 0 && this->G[size_t(h)].parJoueur && this->G[size_t(h)].suit; }; if (!avec || !suivant(u.id)) return false; Vehicule& v = P.V[size_t(J.vehicule)]; const VehiculeCfg& c = P.cfg(v); if (v.epave || v.feu > 0 || dhypot(v.v.x, v.v.z) > 1.2 || c.genre == Genre::Avion || dhypot(v.p.x - u.x, v.p.z - u.z) > 45) return false;
  int rang = 0; for (const Unite& o : m_.unites) if (o.id < u.id && o.id != J.id && debout(o) && o.vehicule < 0 && suivant(o.id)) ++rang;   // les places libres, dans l'ordre des hommes ; celle du milieu en dernier : chacun sa portière
  int place = -1; for (int milieu : {0, 1}) for (size_t k = 1; k < v.occupants.size() && place < 0; ++k) { if ((c.genre == Genre::Roues && k < c.sieges.size() && std::fabs(c.sieges[k].x) < 0.15) != (milieu == 1)) continue; if (v.occupants[k] >= 0 || (m_.conteneurs && m_.conteneurs->siegePris(v.id, int(k))) || (k < 4 && v.rangement.seat_weapons[k].weapon_id >= 0)) continue; if (rang-- == 0) place = int(k); } if (place < 0) return false;   // plus de place : il suit à pied
  if (u.depot < 0 && u.poche.arme >= 0 && !u.poche.enPoing && !m_.D.armes[size_t(u.poche.arme) % m_.D.armes.size()].poing) if (const Soute* S = P.soute(v, 0); S && !S->fixe) { bool libre = false, attend = false; for (size_t k = 0; k < S->ancres.size(); ++k) libre |= v.rangement.trunk_weapons[k].weapon_id < 0; for (const Unite& o : m_.unites) if (o.id != u.id && wr::veh::stowing(Move(o.gv.quoi)) && o.gv.vehicule == v.id) attend = true; if (libre && attend) { const V3 q = P.origine(v) + axesDe(v).versMonde(S->acces); if (dhypot(q.x - u.x, q.z - u.z) > 3) vers(q.x, q.z); else deplacer(m_, u, 0, 0, dt); return true; }   // chacun son tour
    if (libre && v.rangement.current_cargo_kg + 6 < v.rangement.max_cargo_kg) { coffre(v); return true; } }
  const bool pret = auPoing(u, dhypot(v.p.x - u.x, v.p.z - u.z) - c.L * 0.5, dt); if (P.proche(u, 1.3) == v.id) { if (!pret) { deplacer(m_, u, 0, 0, dt); return true; } if (P.monter(u, v.id, place)) { w.route.clear(); return true; } return false; } vers(v.p.x, v.p.z); return true;
}
}  // namespace g1

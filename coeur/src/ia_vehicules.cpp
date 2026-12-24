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
bool IaEscouade::vehicules(Unite& u, Suivi& w, const wr::ai::Soldat& s, double dt) {
  if (!m_.parc) return false; Parc& P = *m_.parc; const Unite& J = m_.unites[size_t(m_.joueur)]; auto& G = u.gv;
  if (wr::veh::stowing(Move(G.quoi))) {   // le geste du coffre, jusqu'au bout sauf danger
    Vehicule& v = P.V[size_t(G.vehicule)]; if (s.alerte == wr::ai::Alerte::Combat || dhypot(v.v.x, v.v.z) > 1) { P.ouvrirSoute(v, 0, false); G = {}; return false; } deplacer(m_, u, 0, 0, dt); if (!G.prise && G.t >= wr::veh::seated_s(Move::Stow)) { G.prise = true; P.rangerIA(u, v, u.depot < 0); P.ouvrirSoute(v, 0, false); } if (G.t >= G.duree) G = {}; return true; }
  if (s.alerte == wr::ai::Alerte::Combat || u.pv <= 0 || u.charge >= 0) return false; const int g = groupeDe(u.id); if (g < 0) return false;
  const auto vers = [&](double x, double z) { const double d = dhypot(x - u.x, z - u.z); u.couvert = u.couche = false; u.etat = EtatUnite::Patrouille; u.cible = -1; if (d > 2 && suivre(u, w, x, z, d > 8 ? 4.5f : 2.6f, dt)) return; deplacer(m_, u, float((x - u.x) / std::max(d, 0.1) * 2), float((z - u.z) / std::max(d, 0.1) * 2), dt); u.lacet = float(datan2(x - u.x, z - u.z)); };
  const auto coffre = [&](Vehicule& v) { const V3 a = P.origine(v) + axesDe(v).versMonde(P.soute(v, 0)->acces); if (dhypot(a.x - u.x, a.z - u.z) > 0.7) { vers(a.x, a.z); return; } const V3 o = P.origine(v); u.lacet = float(datan2(o.x - u.x, o.z - u.z)); P.geste(u, int(Move::Stow), v, -1, axesDe(v).versLocal(V3{u.x, u.y, u.z} - o), 0, std::max(0, u.depot & 3)); P.ouvrirSoute(v, 0, true); };
  const bool avec = J.vehicule >= 0 && J.pv > 0;
  if (u.depot >= 0 && (!avec || J.vehicule != u.depot / 8)) {   // descendu : il reprend son arme, si personne ne s'est servi
    Vehicule& v = P.V[size_t(u.depot / 8)]; if (v.epave || v.feu > 0 || dhypot(v.v.x, v.v.z) > 1 || v.rangement.trunk_weapons[size_t(u.depot & 3)].weapon_id < 0 || dhypot(v.p.x - u.x, v.p.z - u.z) > 25) { u.depot = -1; return false; } coffre(v); return true; }
  const auto suivant = [&](int i) { const int h = groupeDe(i); return h >= 0 && this->G[size_t(h)].parJoueur && this->G[size_t(h)].suit; }; if (!avec || !suivant(u.id)) return false; Vehicule& v = P.V[size_t(J.vehicule)]; const VehiculeCfg& c = P.cfg(v); if (v.epave || v.feu > 0 || dhypot(v.v.x, v.v.z) > 1.2 || c.genre == Genre::Avion || dhypot(v.p.x - u.x, v.p.z - u.z) > 45) return false;
  int rang = 0; for (const Unite& o : m_.unites) if (o.id < u.id && o.id != J.id && debout(o) && o.vehicule < 0 && suivant(o.id)) ++rang;   // les places libres, dans l'ordre des hommes
  int place = -1; for (size_t k = 1; k < v.occupants.size() && place < 0; ++k) { if (v.occupants[k] >= 0 || (m_.conteneurs && m_.conteneurs->siegePris(v.id, int(k))) || (k < 4 && v.rangement.seat_weapons[k].weapon_id >= 0)) continue; if (rang-- == 0) place = int(k); } if (place < 0) return false;   // plus de place : il suit à pied
  if (u.depot < 0 && u.poche.arme >= 0 && !u.poche.enPoing && !m_.D.armes[size_t(u.poche.arme) % m_.D.armes.size()].poing) if (const Soute* S = P.soute(v, 0); S && !S->fixe) { bool libre = false, attend = false; for (size_t k = 0; k < S->ancres.size(); ++k) libre |= v.rangement.trunk_weapons[k].weapon_id < 0; for (const Unite& o : m_.unites) if (o.id != u.id && wr::veh::stowing(Move(o.gv.quoi)) && o.gv.vehicule == v.id) attend = true; if (libre && attend) { const V3 q = P.origine(v) + axesDe(v).versMonde(S->acces); if (dhypot(q.x - u.x, q.z - u.z) > 3) vers(q.x, q.z); else deplacer(m_, u, 0, 0, dt); return true; }   // chacun son tour
    if (libre && v.rangement.current_cargo_kg + 6 < v.rangement.max_cargo_kg) { coffre(v); return true; } }
  if (P.proche(u, 1.3) == v.id) { if (P.monter(u, v.id, place)) { w.route.clear(); return true; } return false; } vers(v.p.x, v.p.z); return true;
}
}  // namespace g1

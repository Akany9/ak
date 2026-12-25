// Comment un soldat de l'IA porte son arme longue : en main, à la bretelle dans le dos, ou cachée (au coffre d'une voiture, dans une caisse de son QG) avec seulement une arme de poing sous ses vêtements.
//   - il compare ce que vaut chaque façon : danger proche, ronde, longue marche, poids, chez lui ou non ; une alerte la lui remet en main, le temps du geste
//   - cachée dans une caisse ou au coffre, c'est la vraie arme : un voleur peut la prendre ; il va la rechercher quand il part ou que l'alerte est donnée
//   - arme cachée et au pas, on ne le reconnaît que de près (Soldat::suspect). Seuils, durées et distances : DÉCLARÉS.
#include <algorithm>
#include <cmath>
#include "g1/ia_escouade.hpp"
#include "g1/maths.hpp"
#include "g1/monde.hpp"
#include "wr/vehicle_anim.hpp"

namespace g1 {
namespace {
constexpr double CHEZ_LUI = 40, CAISSE_M = 45, CAISSE_ALERTE = 30, DEPART = 60, HOSTILE = 160, REPREND = 200, REPREND_ALERTE = 60; constexpr float DECROCHE_S = 0.9f, DEGAINE_S = 0.55f, GESTE_S = 2.2f, POSE_S = 25, INERTIE = 0.12f;
bool debout(const Unite& u) { return u.etat != EtatUnite::Mort && u.pv > 0; }
bool base(Role r) { return r == Role::QG || r == Role::AvantPoste || r == Role::Depot || r == Role::Caserne; }
}
void IaEscouade::dire(const Unite& u, const char* quoi) { m_.emettre("{\"type\":\"port\",\"unite\":" + std::to_string(u.id) + ",\"nature\":\"" + quoi + "\"}"); }

bool IaEscouade::cachable(const Unite& u) const {   // une arme longue ; il garde son arme de poing s'il en a une, sinon il reste les mains nues
  const auto poing = [&](int a) { return a >= 0 && m_.D.armes[size_t(a) % m_.D.armes.size()].poing; }; return !u.poche.enPoing && (u.poche.arme < 0 ? nues_ >= 0 : poing(u.poche.arme)) && !poing(u.arme) && u.arme != nues_ && u.recharge <= 0 && !u.enraye;
}
void IaEscouade::rentrer(Unite& u) { auto& P = u.poche; const bool nues = P.arme < 0; if (nues) P.arme = nues_; m_.echangerArme(u); u.depouille = nues; }   // l'arme longue passe dans la poche, d'où on la range ; depouille : rien à prendre sur lui
void IaEscouade::reprendreArme(Unite& u) { m_.echangerArme(u); auto& P = u.poche; if (P.arme == nues_) { P.arme = -1; P.munitions = P.reserve = 0; P.usure = 0; P.enraye = false; P.amel = {}; P.enPoing = false; } u.depouille = false; }

bool IaEscouade::porter(Unite& u, Suivi& w, const wr::ai::Soldat& s, double dt) {   // vrai : il est occupé à la ranger ou à la reprendre
  const int k = groupeDe(u.id); if (k < 0) return false; Groupe& g = G[size_t(k)]; u.portT = std::max(0.f, u.portT - float(dt)); u.portA -= float(dt);
  const wr::ai::Contact* m = C.menace(u.id); const bool urgence = s.alerte != wr::ai::Alerte::Calme || s.stress > 0.2f || (m && C.temps - m->vuA < 30) || C.temps < C.E[size_t(g.esc)].combatJusqua; u.portCalme = urgence ? 0 : u.portCalme + float(dt);
  if (urgence && u.port == 1) { u.port = 0; u.portT = DECROCHE_S; dire(u, "main"); }
  if (urgence && u.port == 2 && u.arme != nues_) { const bool ruse = m && m->visible && m->cible >= 0 && s.alerte != wr::ai::Alerte::Combat && !sait(m_.unites[size_t(m->cible)], u) && dhypot(m->pos.x - u.x, m->pos.z - u.z) > 8; if (!ruse) { u.port = 0; u.portT = DEGAINE_S; dire(u, "poing"); } }   // tant qu'on ne l'a pas reconnu, il ne la montre pas
  if (u.arme != nues_ && u.vehicule < 0 && u.depouille) { u.depouille = false; if (u.cache < 0 && u.depot < 0) u.port = 0; }   // il s'est réarmé autrement
  Conteneurs* K = m_.conteneurs.get(); const bool part = dhypot(u.objX - u.x, u.objZ - u.z) > DEPART || g.parJoueur || (g.eq.phase == Equipee::Embarque && !g.eq.retour);
  // ---- va à la caisse, ou en revient
  const auto a_la_caisse = [&](Conteneur& c, const auto& faire) { double x, z; if (!K->acces(c, x, z)) return false; const float et = c.ou == Lieu::Sol ? m_.etage(c.x, c.z, c.y) : 0.f; const bool ailleurs = std::fabs(et - m_.etage(u.x, u.z, u.y)) > 0.6f; const double d = dhypot(x - u.x, z - u.z); u.couvert = u.couche = false; u.adosse = false; u.cible = -1; u.etat = EtatUnite::Patrouille; u.tangage = 0;
    if ((d > 0.6 || ailleurs) && u.portG <= 0) { if ((u.portL += float(dt)) > 25) return false; if (d < 1.6 && !ailleurs) { deplacer(m_, u, float((x - u.x) / d * 1.2), float((z - u.z) / d * 1.2), dt); u.lacet = float(datan2(x - u.x, z - u.z)); } else suivre(u, w, x, z, urgence ? 5.f : 2.2f, dt, et); return true; }
    deplacer(m_, u, 0, 0, dt); u.lacet = float(datan2(c.x - u.x, c.z - u.z)); u.couvert = K->cfg(c).h < 0.8; c.ouvert = true; if ((u.portG += float(dt)) < GESTE_S) return true; faire(c); if (K->cfg(c).archetype != Archetype::OpenShelfOrRack) c.ouvert = false; u.portG = u.portL = 0; w.route.clear(); return false; };
  if (m_.parc && u.port == 2 && u.depot >= 0 && u.vehicule < 0 && (g.eq.phase == Equipee::Rien || g.eq.phase == Equipee::SurPlace)) {   // descendu : l'arme laissée au coffre d'abord, même sous le feu, sauf ennemi à deux pas
    Vehicule& q = m_.parc->V[size_t(u.depot / 8)]; const double d = dhypot(q.p.x - u.x, q.p.z - u.z); const bool colle = m && m->visible && dhypot(m->pos.x - u.x, m->pos.z - u.z) < 12;
    if (!q.epave && q.feu <= 0 && d < (urgence ? REPREND_ALERTE : REPREND) && !colle) { bool attend = false; const V3 f = m_.parc->origine(q) + axesDe(q).versMonde(m_.parc->soute(q, 0)->acces); for (const Unite& o : m_.unites) attend |= o.id != u.id && debout(o) && wr::veh::stowing(wr::veh::Move(o.gv.quoi)) && o.gv.vehicule == q.id;
      if (attend && dhypot(f.x - u.x, f.z - u.z) < 2.6) { deplacer(m_, u, 0, 0, dt); u.couvert = true; return true; } if (auCoffre(u, w, q, dt)) return true; } }
  if (K && u.cache >= 0) { const int id = u.cache / 8, q = u.cache & 7; if (size_t(id) >= K->C.size()) { u.cache = -1; return false; } Conteneur& c = K->C[size_t(id)]; const bool la = c.ou == Lieu::Sol && c.cases[size_t(q)].genre == 1 && !m_.D.armes[size_t(c.cases[size_t(q)].quoi)].poing;
    if (!la) { u.cache = -1; dire(u, "volee"); return false; } const double d = dhypot(c.x - u.x, c.z - u.z); const bool vu = m && m->visible; if (!(part || (urgence && d < CAISSE_ALERTE)) || vu || u.poche.arme >= 0) { u.portG = u.portL = 0; return false; }
    if (a_la_caisse(c, [&](Conteneur& b) { Case& r = b.cases[size_t(q)]; auto& P = u.poche; P.arme = r.quoi; P.munitions = r.munitions; P.reserve = r.reserve; P.usure = r.usure; P.amel = r.amel; P.enraye = false; r = {}; u.cache = -1; reprendreArme(u); u.port = 0; u.portT = 0.4f; dire(u, "reprend_caisse"); })) return true;
    if (u.cache >= 0 && u.portL > 25) { u.cache = -1; u.portL = 0; } return false; }
  if (K && u.portC >= 0) { Conteneur& c = K->C[size_t(u.portC)]; const int q = c.ou == Lieu::Sol && c.faction == u.faction ? K->place(c, m_.D.armes[size_t(u.arme)]) : -1; if (urgence || part || q < 0 || !cachable(u)) { u.portC = -1; u.portG = u.portL = 0; return false; }
    if (a_la_caisse(c, [&](Conteneur& b) { rentrer(u); auto& P = u.poche; b.cases[size_t(q)] = {1, P.arme, 1, 1, P.munitions, P.reserve, P.usure, P.amel}; P.arme = -1; P.munitions = P.reserve = 0; P.usure = 0; P.amel = {}; u.cache = b.id * 8 + q; u.port = 2; dire(u, "caisse"); })) return true; u.portC = -1; return false; }
  if (urgence || u.portA > 0) return false; u.portA = 2 + float(u.id % 5) * 0.15f;
  // ---- que vaut chaque façon de la porter ?
  bool chez = false, hostile = false; for (const Structure& t : m_.structures) if (base(t.c.role) && t.etat != 2 && t.c.faction >= 0) { const double d = dhypot(t.c.x - u.x, t.c.z - u.z) - std::max(t.c.l, t.c.p) * 0.5; if (t.c.faction == u.faction) chez |= d < CHEZ_LUI; else if (d < HOSTILE) hostile |= m_.guerre[size_t(u.faction) * m_.factions.size() + size_t(t.c.faction)] != 0; }
  const wr::ai::Escouade& e = C.E[size_t(g.esc)]; const bool ronde = s.ronde >= 0, marche = e.ordre.type == wr::ai::TypeOrdre::Bonds, coup = g.eq.phase != Equipee::Rien || g.inv; const Arme& a = m_.D.armes[size_t(u.arme) % m_.D.armes.size()];
  const float danger = std::min(1.f, (hostile ? 0.5f : 0.f) + (marche && !chez ? 0.3f : 0.f) + (coup ? 0.4f : 0.f) + (C.temps < e.combatJusqua ? 0.3f : 0.f) + (u.pv < 60 ? 0.1f : 0.f));
  const float main = 0.3f + 0.9f * danger + (ronde ? 0.3f : 0.f), dos = 0.45f + (chez ? 0.2f : 0.f) + (marche ? 0.15f : 0.f) + std::min(0.15f, m_.poidsArme(u.arme) * 0.02f) - 0.6f * danger;
  if (u.port == 2) { if (u.cache < 0 && u.depot < 0 && u.arme != nues_) u.port = 0; return false; } if (a.poing || a.id == "mains_nues" || u.charge >= 0) return false;
  if (u.port == 0 && dos > main + INERTIE) { u.port = 1; dire(u, "dos"); } else if (u.port == 1 && main > dos + INERTIE) { u.port = 0; u.portT = DECROCHE_S; dire(u, "main"); }
  // au repos chez lui depuis un moment : un homme sur deux laisse la sienne dans une caisse du camp ; le chef et les autres restent armés
  if (K && chez && u.port == 1 && !part && !ronde && !coup && u.portCalme > POSE_S && u.id % 2 && chef(g) != u.id && u.depot < 0 && cachable(u)) { double b = CAISSE_M; for (const Conteneur& c : K->C) { if (c.ou != Lieu::Sol || c.faction != u.faction || c.vole || K->cfg(c).archetype == Archetype::SafeVault || K->place(c, a) < 0) continue; bool pris = false; for (const Unite& o : m_.unites) pris |= o.id != u.id && o.portC == c.id && debout(o); const double d = dhypot(c.x - u.x, c.z - u.z); if (!pris && d < b) { b = d; u.portC = c.id; u.portL = u.portG = 0; } } }
  return false;
}
}  // namespace g1

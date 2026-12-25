// Équipement du joueur (wr/inventory_rig.hpp) : trois armes, des objets, une faim, un poids. L'arme en main reste celle de l'unité ; les autres attendent dans leur sangle avec leurs cartouches.
#include <algorithm>
#include <cmath>
#include "g1/monde.hpp"
#include "g1/strategie.hpp"

namespace g1 {
using namespace wr::inv;
namespace { std::string T(int v) { return std::to_string(v); } }
void Monde::equiper() {   // début de partie
  if (joueur < 0 || size_t(joueur) >= unites.size()) return; Unite& u = unites[size_t(joueur)]; sac = {}; SoldierLoadout& l = sac.l; l.weapons[0] = {u.arme, EquipAnchor::HandRight, uint16_t(u.munitions), 1, {}};
  if (!D.scenario.poingJoueur.empty()) { const int a = D.arme(D.scenario.poingJoueur); l.weapons[2] = {a, EquipAnchor::HolsterRight, uint16_t(D.armes[size_t(a)].chargeur), 1, {}}; sac.reserve[2] = D.armes[size_t(a)].chargeur * 2; }
  peser(); store(l, ItemKind::MedBandage, 3); store(l, ItemKind::MedKit, 1); store(l, ItemKind::RationPack, 2); store(l, ItemKind::AmmoBox, 1); weigh(l);
}
void Monde::peser() { for (size_t k = 0; k < 3; ++k) { const int a = sac.l.weapons[k].weapon_id; sac.l.weapon_kg[k] = a < 0 ? 0.f : D.armes[size_t(a) % D.armes.size()].poidsKg; } weigh(sac.l); }
bool Monde::refuserSac(const char* r) { emettre(std::string("{\"type\":\"inventaire\",\"nature\":\"refus\",\"raison\":\"") + r + "\"}"); return false; }
bool Monde::mainsLibres(const Unite& u) const { return vivantU(u) && !mainsPrises(u) && u.lancer <= 0 && sac.t <= 0; }
bool Monde::utiliser(int quoi) {
  Unite& u = unites[size_t(joueur)]; if (((quoi < int(ItemKind::AmmoBox) || quoi > int(ItemKind::RationPack)) && quoi != int(ItemKind::AmmoBox762x39) && quoi != int(ItemKind::AmmoBox9x19)) || mode == Mode::Strategique) return false; const ItemKind k = ItemKind(quoi); if (!mainsLibres(u)) return false;
  if (!count(sac.l, k)) return refuserSac("vous n'en avez plus"); if ((k == ItemKind::MedBandage || k == ItemKind::MedKit) && u.pv >= 99 && u.jambe <= 0 && u.bras <= 0) return refuserSac("aucune blessure"); if (k == ItemKind::RationPack && sac.l.hunger_ration > 0.9f) return refuserSac("vous n'avez pas faim");
  if (const std::string& c = D.armes[size_t(u.arme) % D.armes.size()].calibre; (k == ItemKind::AmmoBox762x39 && c != "7.62x39") || (k == ItemKind::AmmoBox9x19 && c != "9x19")) return refuserSac("ces cartouches ne vont pas dans cette arme");
  if (access_of(rule_of(k).container).crouched && !u.couvert) return refuserSac("sac à dos : accroupissez-vous"); u.recharge = 0; sac.objet = quoi; sac.arme = -1; sac.tache = 0; sac.t = sac.duree = use_time(k); return true;
}
bool Monde::changerArme(int s) {
  Unite& u = unites[size_t(joueur)]; if (s < 0 || s > 2 || s == sac.main || mode == Mode::Strategique || !mainsLibres(u)) return false; const WeaponRigSlot& w = sac.l.weapons[size_t(s)]; if (w.weapon_id < 0) return refuserSac(s == 2 ? "pas d'arme de poing" : "pas de seconde arme");
  u.recharge = 0; sac.objet = 0; sac.arme = s; sac.tache = 0; sac.t = sac.duree = dureeChange(u, w.weapon_id, draw_time(s == 2 ? EquipAnchor::HolsterRight : EquipAnchor::BackSlingLeft, w.attachments)); return true;   // le rechargement commencé est perdu
}
bool Monde::ramasser() {   // l'arme d'un mort à portée de main : à la place de l'arme longue B, ou de celle en main si on en tient une longue et que B est prise
  Unite& u = unites[size_t(joueur)]; if (mode == Mode::Strategique || !mainsLibres(u)) return false; Unite* m = nullptr; double bd = 2; for (auto& o : unites) if (!vivantU(o) && o.id != u.id && (!o.depouille || !o.fouille || (conteneurs && conteneurs->butinDe(o.id) >= 0))) { const double d = dhypot(o.x - u.x, o.z - u.z); if (d < bd && std::fabs(o.y - u.y) < 1.5) { bd = d; m = &o; } }
  if (ramasserAuSol(m ? std::min(2.0, bd) : 2.0)) return true;   // une arme par terre, plus près que le mort
  if (!m) return refuserSac("rien à ramasser"); if (conteneurs && conteneurs->rendre(m->id)) return true; const bool poches = fouillerPoches(*m); if (m->depouille) return poches; if (m->poche.enPoing) echangerArme(*m); ranger(); const int s = sac.l.weapons[1].weapon_id < 0 ? 1 : sac.main == 2 ? 1 : sac.main; for (int k = 0; k < 2; ++k) if (sac.l.weapons[size_t(k)].weapon_id == m->arme) { sac.reserve[size_t(k)] += m->munitions + m->reserve; if (k == sac.main) u.reserve = sac.reserve[size_t(k)]; m->depouille = true; m->munitions = m->reserve = 0; emettre("{\"type\":\"inventaire\",\"nature\":\"cartouches\",\"arme\":" + T(m->arme) + "}"); return true; }
  const WeaponRigSlot avant = sac.l.weapons[size_t(s)]; const int r = sac.reserve[size_t(s)]; sac.l.weapons[size_t(s)] = {m->arme, EquipAnchor::BackSlingLeft, uint16_t(std::max(0, m->munitions)), 1 - m->usure, {}}; sac.reserve[size_t(s)] = m->reserve; const WeaponUpgradeLevels am = sac.amel[size_t(s)]; sac.amel[size_t(s)] = m->amel; m->amel = am; emettre("{\"type\":\"inventaire\",\"nature\":\"ramasse\",\"arme\":" + T(m->arme) + "}");
  if (avant.weapon_id >= 0) { m->arme = avant.weapon_id; m->munitions = avant.ammo_in_mag; m->reserve = r; m->usure = 1 - avant.condition; } else m->depouille = true; if (s == sac.main || D.armes[size_t(u.arme)].id == "mains_nues") sortir(s); peser(); return true;
}
void Monde::ranger() { const Unite& u = unites[size_t(joueur)]; WeaponRigSlot& w = sac.l.weapons[size_t(sac.main)]; w.weapon_id = D.armes[size_t(u.arme)].id == "mains_nues" ? -1 : u.arme; w.ammo_in_mag = uint16_t(std::max(0, u.munitions)); w.condition = 1 - u.usure; sac.reserve[size_t(sac.main)] = u.reserve; sac.enraye[size_t(sac.main)] = u.enraye; sac.amel[size_t(sac.main)] = u.amel; }
float Monde::poidsArme(int a) const { const Arme& q = D.armes[size_t(a) % D.armes.size()]; return q.poidsKg > 0 ? q.poidsKg : q.poing ? 1.f : wr::handling::usual_weight(wr::handling::family_of(q.id)); }
// Changer d'arme : plus long en courant, accroupi, couché, au calme ou avec une arme lourde ; plus court sous le feu. Même règle pour le joueur et pour l'IA, et pour le geste affiché (wr/sling_blend.hpp).
float Monde::dureeChange(const Unite& u, int vers, float base) const {
  const bool poing = D.armes[size_t(vers) % D.armes.size()].poing; const wr::anim::SlingContext c{std::sqrt(u.vx * u.vx + u.vz * u.vz), std::max(u.stress, std::min(1.f, u.suppression)), u.couvert && u.pose < 0.5f ? 1.f : 0.f, u.pose, u.humain || u.alerte > 0, false}; return base * wr::anim::sling_tempo(c, poing ? 0.f : std::max(poidsArme(vers), poidsArme(u.arme)));
}
void Monde::sortir(int s) { Unite& u = unites[size_t(joueur)]; for (int k = 0; k < 3; ++k) sac.l.weapons[size_t(k)].anchor = k == s ? EquipAnchor::HandRight : k == 2 ? EquipAnchor::HolsterRight : k == 0 ? EquipAnchor::BackSlingRight : EquipAnchor::BackSlingLeft; const WeaponRigSlot& w = sac.l.weapons[size_t(s)]; u.arme = w.weapon_id; u.munitions = w.ammo_in_mag; u.reserve = sac.reserve[size_t(s)]; u.usure = 1 - w.condition; u.enraye = sac.enraye[size_t(s)]; u.amel = sac.amel[size_t(s)]; u.recharge = 0; sac.main = s; }
// ---- soldats de l'IA : même matériel, en plus simple (pas de faim ni de poids)
void Monde::doter(int k, bool chef) {
  Unite& u = unites[size_t(k)]; const std::string& p = factions[size_t(u.faction)].c.poing; const Arme& a = D.armes[size_t(u.arme) % D.armes.size()]; if (p.empty() || a.poing || !(chef || a.explosif || (a.cadenceRpm >= 500 && a.portee >= 600))) return;
  u.poche.arme = D.arme(p); u.poche.munitions = D.armes[size_t(u.poche.arme)].chargeur; u.poche.reserve = u.poche.munitions * 2;
}
void Monde::echangerArme(Unite& u) { auto& q = u.poche; if (q.arme < 0) return; std::swap(u.arme, q.arme); std::swap(u.munitions, q.munitions); std::swap(u.reserve, q.reserve); std::swap(u.usure, q.usure); std::swap(u.enraye, q.enraye); std::swap(u.amel, q.amel); q.enPoing = !q.enPoing; u.recharge = 0; }
void Monde::fouiller(Unite& u, Unite& m) {   // même arme : ses cartouches ; sinon il laisse la sienne, vide, et prend celle du mort
  if (m.poche.enPoing) echangerArme(m); if (u.poche.enPoing) echangerArme(u); if (m.arme == u.arme) { u.reserve += m.munitions + m.reserve; m.munitions = m.reserve = 0; } else { std::swap(u.arme, m.arme); std::swap(u.munitions, m.munitions); std::swap(u.reserve, m.reserve); std::swap(u.usure, m.usure); std::swap(u.enraye, m.enraye); std::swap(u.amel, m.amel); u.recharge = 0; }
  if (m.poche.pansements && u.poche.pansements < 2) { --m.poche.pansements; ++u.poche.pansements; } ++gestes.fouilles;
}
float Monde::allure() const { float v = speed_factor(sac.l.total_weight, sac.l.hunger_ration); if (sac.t > 0 && sac.tache) v = 0; else if (sac.t > 0 && sac.objet) v *= access_of(rule_of(ItemKind(sac.objet)).container).speed; if (conteneurs && conteneurs->porte >= 0) v *= std::max(0.35f, 0.8f - conteneurs->masse(conteneurs->C[size_t(conteneurs->porte)]) * 0.01f); return v; }
void Monde::tickSac(double dt) {   // à chaque tick du combat détaillé
  Unite& u = unites[size_t(joueur)]; SoldierLoadout& l = sac.l; l.health = u.pv / 100; if (!vivantU(u)) { sac.t = 0; return; }
  if (sac.t > 0) { const AccessRule a = sac.tache ? access_of(CarryContainer::Backpack) : access_of(rule_of(ItemKind(sac.objet)).container); const bool saute = u.saut.t > 0, touche = (sac.objet || sac.tache) && a.interruptible && u.pv < sac.pv - 0.5f, leve = ((sac.objet && a.crouched) || sac.tache == 1) && !u.couvert;
    if (saute || touche || leve || entree.tir) { sac.t = 0; sac.tache = 0; if (!saute || sac.objet) emettre("{\"type\":\"inventaire\",\"nature\":\"interrompu\"}"); }   // tirer, sauter, se lever ou être touché : l'objet n'est pas perdu
    else if ((sac.t -= float(dt)) <= 0) { sac.t = 0; if (sac.tache) finirTache(); else if (sac.objet) appliquer(ItemKind(sac.objet)); else if (sac.arme >= 0) { ranger(); sortir(sac.arme); } } }
  sac.pv = u.pv;
}
void Monde::appliquer(ItemKind k) {
  Unite& u = unites[size_t(joueur)]; if (!take(sac.l, k)) return; const char* n = "";
  if (k == ItemKind::MedBandage) { u.pv = std::min(100.f, u.pv + 25); u.jambe = std::max(0.f, u.jambe - 0.5f); u.bras = std::max(0.f, u.bras - 0.5f); n = "bandage"; } else if (k == ItemKind::MedKit) { u.pv = 100; u.jambe = u.bras = 0; n = "trousse"; }
  else if (k == ItemKind::RationPack) { sac.l.hunger_ration = std::min(1.f, sac.l.hunger_ration + 0.6f); n = "ration"; } else if (k == ItemKind::AmmoBox || k == ItemKind::AmmoBox762x39 || k == ItemKind::AmmoBox9x19) { u.reserve += D.armes[size_t(u.arme) % D.armes.size()].chargeur * 2; n = "munitions"; }
  emettre(std::string("{\"type\":\"inventaire\",\"nature\":\"") + n + "\"}");
}
void Monde::vivre(double heures) {   // toutes les échelles de temps : la faim avance ; hors du temps réel, il mange tout seul ce qu'il a
  SoldierLoadout& l = sac.l; l.hunger_ration = std::max(0.f, l.hunger_ration - float(heures / 24)); if (mode != Mode::Tactique && l.hunger_ration < 0.3f && take(l, ItemKind::RationPack)) l.hunger_ration += 0.6f;
  if (ticks % 40 || !strat) return; const Unite& u = unites[size_t(joueur)]; if (!vivantU(u)) return;   // au dépôt ami : rations, soins et caisses, selon ce que les convois ont apporté au secteur
  for (auto& s : structures) { if (s.etat == 2 || (s.c.role != Role::QG && s.c.role != Role::AvantPoste && s.c.role != Role::Depot) || s.c.faction < 0 || !strat->allies(u.faction, s.c.faction) || dhypot(s.c.x - u.x, s.c.z - u.z) > std::max(double(D.reglages.ravitaillementRayon), std::max(s.c.l, s.c.p) * 0.5 + 10)) continue;
    const Secteur* q = strat->secteur(s.c.x, s.c.z); const float r = q ? q->s.supply_level : 1.f; if (r > 0.3f) l.hunger_ration = 1; const auto completer = [&](ItemKind k, float plein) { return store(l, k, std::max(0, int(std::lround(plein * r)) - count(l, k))); }; int n = completer(ItemKind::MedBandage, 3) + completer(ItemKind::RationPack, 3); n += completer(ItemKind::MedKit, 1.4f); completer(ItemKind::Cloth, 3); completer(ItemKind::Alcohol, 3); completer(ItemKind::Powder, 4); completer(ItemKind::SmokeMix, 2); completer(ItemKind::Food, 2); completer(ItemKind::WeaponPart, 20);
    const int c = std::max(0, int(std::lround(2 * r)) - count(l, ItemKind::AmmoBox)), prix = D.armes[size_t(u.arme) % D.armes.size()].chargeur * 2; for (int k = 0; k < c && s.stock[Munitions] >= float(prix); ++k) if (store(l, ItemKind::AmmoBox, 1)) { s.stock[Munitions] -= float(prix); ++n; }
    if (n) emettre("{\"type\":\"inventaire\",\"nature\":\"depot\",\"nb\":" + T(n) + "}"); break; }
}
}  // namespace g1

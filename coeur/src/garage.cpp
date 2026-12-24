// Valeur marchande des véhicules, achat, vente, et personnalisation à l'atelier (à la manière de Watch Dogs 2 : teinte, finition, plaque, inscription ; ici un blindage de fortune et un moteur réglé en plus).
// Valeurs de base (valeur_1987, francs de jeu), coefficients et tarifs : DÉCLARÉS. Aucun tirage : le même véhicule dans le même état vaut toujours le même prix.
#include <algorithm>
#include <cmath>
#include "g1/maths.hpp"
#include "g1/monde.hpp"
#include "g1/strategie.hpp"

namespace g1 {
static constexpr double REPRISE = 0.70, COMMISSION = 1.15, ATELIER = 45;
static bool militaire(const VehiculeCfg& c) { return !c.armes.empty() || !c.tole || c.branche == "Armor" || c.genre == Genre::Affut || c.genre == Genre::Avion; }
double Parc::valeur(const Vehicule& v) const {
  if (v.epave || v.vendu) return 0; const VehiculeCfg& c = cfg(v); double roues = 0; for (const auto& r : v.roues) roues += r.perdue || r.crevee ? 0 : r.pv; roues = v.roues.empty() ? 1 : roues / double(v.roues.size()); int casse = 0; for (int i = 0; i < NB_VITRES; ++i) casse += v.vitres >> i & 1; for (int i = 0; i < NB_PIECES; ++i) casse += 2 * int(v.detachees >> i & 1);
  const double etat = std::clamp(0.45 * std::max(0.f, v.caisse) + 0.35 * std::max(0.f, v.moteur) + 0.20 * roues - 0.02 * casse, 0.1, 1.0);
  int guerres = 0; const Unite& J = m_.unites[size_t(m_.joueur)]; for (size_t f = 0; f < m_.factions.size(); ++f) guerres += m_.guerre[size_t(J.faction) * m_.factions.size() + f] != 0; const double tension = militaire(c) || c.motrices == '4' || c.categorie == "CargoTruck" ? 1 + 0.15 * std::min(4, guerres) : 1;   // la guerre s'arrache les engins tout-terrain et les camions
  double equip = v.radioMarche || c.autoradio ? 60 : 0; for (const auto& t : v.tubes) equip += 1500 + 25.0 * m_.D.armes[size_t(t.arme) % m_.D.armes.size()].penetrationMm; equip += v.kit * 2500;
  return std::floor((c.valeur1987 * etat * c.cote * tension + equip * etat) / 10 + 0.5) * 10;
}
static int comptoir(const Parc& P, const Monde& m, const Unite& u) { int s = -1; P.profil(u.x, u.z, &s); if (s < 0) return -1; const Structure& t = m.structures[size_t(s)]; return t.c.faction < 0 || t.c.faction == u.faction || (m.strat && m.strat->allies(u.faction, t.c.faction)) || t.c.role == Role::Residentiel || t.c.role == Role::Usine ? s : -1; }
bool Parc::vendreVehicule() {
  Unite& u = m_.unites[size_t(m_.joueur)]; if (u.vehicule >= 0) return m_.refuserSac("descendez d'abord"); const int k = proche(u, 2.2); if (k < 0) return m_.refuserSac("aucun véhicule à portée"); Vehicule& v = V[size_t(k)]; const int s = comptoir(*this, m_, u); if (s < 0) return m_.refuserSac("aucun acheteur ici"); if (v.vendu) return m_.refuserSac("il n'est plus à vous"); if (v.epave) return m_.refuserSac("une épave ne se vend pas");
  for (int o : v.occupants) if (o >= 0) return m_.refuserSac("il y a encore quelqu'un à bord"); if (v.pilote != Pilote::Aucun && v.equipage > 0) return m_.refuserSac("il y a encore quelqu'un au volant"); for (const auto* t : {&v.rangement.seat_weapons, &v.rangement.trunk_weapons, &v.rangement.fixed_weapons}) for (const auto& w : *t) if (w.weapon_id >= 0) return m_.refuserSac("il reste une arme à bord"); if (!v.fret.empty()) return m_.refuserSac("videz d'abord le chargement");
  if (militaire(cfg(v)) && m_.structures[size_t(s)].c.faction != u.faction) return m_.refuserSac("personne ne touche à du matériel de guerre ici"); const double p = std::floor(valeur(v) * REPRISE); bourse += p; v.vendu = true; v.faction = m_.structures[size_t(s)].c.faction; v.marche = false; v.freinMain = true; evenement(v, "vendu", p); return true;
}
bool Parc::acheterVehicule(const std::string& id) {
  Unite& u = m_.unites[size_t(m_.joueur)]; const int s = comptoir(*this, m_, u); if (s < 0) return m_.refuserSac("aucun vendeur ici"); int q = -1; for (size_t i = 0; i < m_.D.vehicules.size(); ++i) if (m_.D.vehicules[i].id == id) q = int(i); if (q < 0) return false; const VehiculeCfg& c = m_.D.vehicules[size_t(q)]; if ((militaire(c) && m_.structures[size_t(s)].c.faction != u.faction) || c.genre == Genre::Avion || c.genre == Genre::Bateau || c.genre == Genre::Helico) return m_.refuserSac("introuvable ici");
  const double p = std::floor(c.valeur1987 * c.cote * COMMISSION); if (p > bourse) return m_.refuserSac("pas assez d'argent"); const Structure& t = m_.structures[size_t(s)]; const double x = u.x + dsin(u.lacet) * (c.L * 0.5 + 2.5), z = u.z + dcos(u.lacet) * (c.L * 0.5 + 2.5); (void)t; for (const Vehicule& o : V) if (dhypot(o.p.x - x, o.p.z - z) < (c.L + cfg(o).L) * 0.5 + 0.5) return m_.refuserSac("pas la place de le livrer"); const int k = creer(q, x, z, u.lacet + 1.5707963f, u.faction); if (k < 0) return m_.refuserSac("pas la place de le livrer"); bourse -= p; evenement(V[size_t(k)], "achete", p); return true;
}
int Parc::garage(const Unite& u) const { int k = -1; double b = ATELIER; for (size_t i = 0; i < m_.structures.size(); ++i) { const Structure& t = m_.structures[i]; if (t.etat == 2 || t.c.faction != u.faction || (t.c.role != Role::QG && t.c.role != Role::Caserne && t.c.role != Role::Depot && t.c.role != Role::Usine && t.c.role != Role::AvantPoste)) continue; const double d = dhypot(t.c.x - u.x, t.c.z - u.z); if (d < b) { b = d; k = int(i); } } return k; }
// quoi : 0 teinte, 1 seconde teinte, 2 finition (0 d'usine, 1 mate, 2 satinée, 3 vernie, 4 métallisée, 5 nacrée), 3 plaque, 4 inscription sur les portières, 5 blindage de fortune, 6 moteur réglé
bool Parc::personnaliser(int quoi, int64_t val, const std::string& texte) {
  static constexpr double TARIF[] = {150, 90, 220, 25, 40, 1800, 900}; Unite& u = m_.unites[size_t(m_.joueur)]; if (quoi < 0 || quoi > 6) return false; const int k = u.vehicule >= 0 ? u.vehicule : proche(u, 2.2); if (k < 0) return m_.refuserSac("aucun véhicule à portée"); if (garage(u) < 0) return m_.refuserSac("aucun atelier de votre camp ici"); Vehicule& v = V[size_t(k)]; const VehiculeCfg& c = cfg(v); if (v.epave || v.vendu) return false; if (dhypot(v.v.x, v.v.z) > 0.5) return m_.refuserSac("il roule encore");
  const double p = TARIF[quoi] * (c.L > 5.8 && quoi != 3 ? 1.8 : 1); if (p > bourse) return m_.refuserSac("pas assez d'argent"); const Peinture U = c.peinture;
  if (quoi < 2) { if (val < 0 || val > 0xffffff) return false; if (!peindre(k, quoi ? v.couleur : uint32_t(val), quoi ? val : -1)) return false; }
  else if (quoi == 2) { if (val < 0 || val > 5) return false; Peinture& q = v.peinture; q = U; if (val == 1) { q.rugosite = 0.75f; q.vernis = 0; q.metal = 0; } else if (val == 2) { q.rugosite = 0.42f; q.vernis = 0.08f; } else if (val == 3) { q.rugosite = q.rugositeVernis = 0.05f; q.vernis = 0.5f; } else if (val == 4) { q.rugosite = 0.28f; q.metal = 0.75f; q.paillettes = 0.5f; q.vernis = 0.35f; } else if (val == 5) { q.rugosite = 0.18f; q.metal = 0.35f; q.paillettes = 0.9f; q.vernis = 0.45f; } v.finition = uint8_t(val); ++v.apparence; }
  else if (quoi == 3) { std::string t; for (char a : texte) { if (a >= 'a' && a <= 'z') a = char(a - 32); if ((a >= 'A' && a <= 'Z') || (a >= '0' && a <= '9') || a == ' ' || a == '-') t += a; } if (t.size() < 2 || t.size() > 10) return m_.refuserSac("plaque : 2 à 10 lettres ou chiffres"); v.plaque = t; ++v.apparence; }
  else if (quoi == 4) { if (texte.empty() || texte.size() > 24 || !c.ouvrants[PorteAvG].genre) return m_.refuserSac("rien où l'écrire"); Decalque d; d.image = "texte:" + texte; d.piece = "porte_avg"; const Ouvrant& o = c.ouvrants[PorteAvG]; d.p = {c.l * 0.5, o.p.y - 0.15, (o.p.z + o.poignee.z) * 0.5}; d.n = {1, 0, 0}; d.largeur = 0.62f; d.hauteur = 0.16f; d.miroir = true; if (decalquer(k, d) < 0) return false; }
  else if (quoi == 5) { if (blinde(v)) return m_.refuserSac("il est déjà blindé"); if (v.kit >= 1) return m_.refuserSac("il l'est déjà"); v.kit = 1; }
  else { if (v.moteur <= 0.02f || c.kw <= 0) return m_.refuserSac("il faut d'abord un moteur"); if (v.moteur >= 1.1f) return m_.refuserSac("il l'est déjà"); v.moteur = 1.12f; }
  bourse -= p; evenement(v, "atelier", p, quoi); return true;
}
}  // namespace g1

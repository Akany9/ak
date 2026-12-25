// Atelier de terrain : fabriquer (wr/crafting.hpp), améliorer son arme (wr/weapon_upgrades.hpp), fouiller les morts ; ce que laissent un Molotov et un fumigène ; position couchée.
#include <algorithm>
#include <cmath>
#include <wr/crafting.hpp>
#include "g1/ia_escouade.hpp"
#include "g1/monde.hpp"
#include "g1/strategie.hpp"

namespace g1 {
using namespace wr::inv;
constexpr float COUCHER_S = 0.9f;        // DÉCLARÉ : de debout à plat ventre
constexpr float FEU_PAS = 0.5f;          // EXTRAIT de Crysis : Burn interval

int Monde::chargeurDe(const Unite& u) const { return compute_effective_stats(1, 1, 1, D.armes[size_t(u.arme) % D.armes.size()].chargeur, u.amel).mag_capacity; }
float Monde::rechargeDe(const Unite& u) const { return D.armes[size_t(u.arme) % D.armes.size()].rechargement * (1 - 0.08f * u.amel.reload_lvl) * (1 + u.bras); }

// ---- fabrication et améliorations
bool Monde::commencerTache(int tache, int quoi, float duree) { Unite& u = unites[size_t(joueur)]; u.recharge = 0; sac.objet = 0; sac.arme = -1; sac.tache = tache; sac.quoi = quoi; sac.t = sac.duree = duree; return true; }
bool Monde::fabriquer(int r) {
  Unite& u = unites[size_t(joueur)]; if (mode == Mode::Strategique || !mainsLibres(u)) return false; const CraftRefusal c = can_craft(sac.l, r); if (c == CraftRefusal::Unknown) return false;
  if (c != CraftRefusal::None) return refuserSac(c == CraftRefusal::NoRoom ? "plus de place" : "il manque des ingrédients"); if (!u.couvert) return refuserSac("sac à dos : accroupissez-vous"); return commencerTache(1, r, access_of(CarryContainer::Backpack).reach_s + RECIPES[size_t(r)].craft_s);
}
bool Monde::presAtelier(const Unite& u) const {   // établi : QG, avant-poste, dépôt ou caserne ami, encore debout
  for (const Structure& s : structures) if (s.etat < 2 && s.c.faction >= 0 && (s.c.role == Role::QG || s.c.role == Role::AvantPoste || s.c.role == Role::Depot || s.c.role == Role::Caserne) && (s.c.faction == u.faction || (strat && strat->allies(u.faction, s.c.faction))) && dhypot(s.c.x - u.x, s.c.z - u.z) < std::max(double(D.reglages.ravitaillementRayon), std::max(s.c.l, s.c.p) * 0.5 + 10)) return true;
  return false;
}
bool Monde::ameliorer(int q) {
  Unite& u = unites[size_t(joueur)]; if (mode == Mode::Strategique || q < 0 || q > NB_UPGRADES || !mainsLibres(u)) return false; if (!presAtelier(u)) return refuserSac("il faut un atelier : QG, avant-poste, dépôt ou caserne");
  if (q == NB_UPGRADES) { if (u.usure < 0.05f) return refuserSac("elle n'a rien"); if (count(sac.l, ItemKind::WeaponPart) < piecesReparation(u.usure)) return refuserSac("pas assez de pièces"); return commencerTache(2, q, 6.f + 8.f * u.usure); }   // remettre en état une arme usée ou passée au feu
  const Arme& a = D.armes[size_t(u.arme) % D.armes.size()]; if (a.unique || (q == int(UpgradeKind::Capacity) && a.chargeur <= 1)) return refuserSac("cette arme ne s'améliore pas ainsi"); const int n = level_of(u.amel, UpgradeKind(q)); if (n >= UPGRADE_MAX) return refuserSac("palier maximal"); if (count(sac.l, ItemKind::WeaponPart) < upgrade_part_cost(n)) return refuserSac("pas assez de pièces"); return commencerTache(2, q, 6.f + 2.f * float(n));
}
int Monde::piecesReparation(float usure) { return 1 + int(usure * 6); }   // DÉCLARÉ : de 1 à 7 pièces ; une caisse de pièces d'armes en donne 12
void Monde::finirTache() {
  Unite& u = unites[size_t(joueur)]; const int t = sac.tache, q = sac.quoi; sac.tache = 0; if (t == 3) { if (parc) parc->finirRangement(q); return; } if (t == 4) { if (parc) parc->finirNegoce(); return; } if (t == 5) { if (conteneurs) conteneurs->finir(q); return; } if (t == 1) { if (craft(sac.l, q)) emettre("{\"type\":\"inventaire\",\"nature\":\"fabrique\",\"recette\":" + std::to_string(q) + "}"); return; }
  if (q == NB_UPGRADES) { const int p = piecesReparation(u.usure); if (count(sac.l, ItemKind::WeaponPart) < p) return; for (int k = 0; k < p; ++k) take(sac.l, ItemKind::WeaponPart); u.usure = 0; u.enraye = false; ranger(); emettre("{\"type\":\"inventaire\",\"nature\":\"reparation\",\"pieces\":" + std::to_string(p) + "}"); return; }
  uint8_t& n = level_of(u.amel, UpgradeKind(q)); const int prix = upgrade_part_cost(n); if (n >= UPGRADE_MAX || count(sac.l, ItemKind::WeaponPart) < prix) return; for (int k = 0; k < prix; ++k) take(sac.l, ItemKind::WeaponPart); ++n; sac.amel[size_t(sac.main)] = u.amel;
  emettre("{\"type\":\"inventaire\",\"nature\":\"amelioration\",\"quoi\":" + std::to_string(q) + ",\"palier\":" + std::to_string(int(n)) + "}");
}
bool Monde::choisirEngin(int e) { if (e < 0 || e > 2) return false; sac.engin = e; return true; }
bool Monde::fouillerPoches(Unite& m) {
  if (m.fouille) return false; m.fouille = true; const Loot l = loot_of(m.id); const int n = store(sac.l, ItemKind::Cloth, l.cloth) + store(sac.l, ItemKind::Alcohol, l.alcohol) + store(sac.l, ItemKind::Powder, l.powder) + store(sac.l, ItemKind::SmokeMix, l.mix) + store(sac.l, ItemKind::Food, l.food) + store(sac.l, ItemKind::WeaponPart, l.parts);
  emettre("{\"type\":\"inventaire\",\"nature\":\"poches\",\"nb\":" + std::to_string(n) + "}"); return n > 0;
}

// ---- feu et fumée
void Monde::poserNappe(double x, double y, double z, const Arme& a, int faction, int tireur) {
  Nappe q; q.x = x; q.z = z; q.y = std::max(y - 0.05, double(hauteur(x, z))); q.feu = a.feu > 0; q.rayon = q.feu ? a.feu : a.fumee; q.duree = a.nappe; q.degats = a.degats; q.faction = faction; q.tireur = tireur; if (nappes.size() >= 64) nappes.erase(nappes.begin()); nappes.push_back(q);
  emettre(std::string("{\"type\":\"") + (q.feu ? "feu" : "fumee") + "\",\"x\":" + std::to_string(x - origineX) + ",\"y\":" + std::to_string(q.y) + ",\"z\":" + std::to_string(z - origineZ) + "}"); if (ia) ia->bruit(x, z, q.feu);
}
void Monde::bruler(Unite& u, float d, int tireur) {
  const float avant = u.pv; u.pv -= d; u.suppression = 1; if (u.pv <= 0 && vivantU(u)) { u.pv = 0; u.vx = u.vz = 0; u.etat = EtatUnite::Mort; emettre("{\"type\":\"mort\",\"unite\":" + std::to_string(u.id) + ",\"par\":" + std::to_string(tireur) + "}"); if (u.humain) ralentir("joueur abattu"); }
  if (ia) { ia->souffle(u); ia->blesse(u, avant, tireur); }
}
void Monde::tickNappes(double dt) {
  for (Nappe& q : nappes) { const bool coup = std::floor((q.t + float(dt)) / FEU_PAS) > std::floor(q.t / FEU_PAS), alerte = std::floor(q.t + float(dt)) > std::floor(q.t); q.t += float(dt); if (!q.feu) continue;
    if (alerte && ia) ia->grenade(q.x, q.z, q.rayon + 1, 1.2f);   // personne ne reste au bord du feu
    if (!coup) continue; const float force = q.degats * std::min(1.f, 2 * (1 - q.t / q.duree)); if (force <= 0) continue;
    for (Unite& u : unites) if (vivantU(u) && std::fabs(u.y - q.y) < 1.5 && dhypot(u.x - q.x, u.z - q.z) < q.rayon) bruler(u, force, q.tireur);
    for (size_t i = 0; i < civils.size(); ++i) { const Unite& u = civils[i]; if (vivantU(u) && u.vehicule < 0 && std::fabs(u.y - q.y) < 1.5 && dhypot(u.x - q.x, u.z - q.z) < q.rayon) blesserCivil(int(i), force, q.tireur, q.faction); } }
  nappes.erase(std::remove_if(nappes.begin(), nappes.end(), [](const Nappe& q) { return q.t >= q.duree; }), nappes.end());
}
bool Monde::enfume(double ax, double ay, double az, double bx, double by, double bz) const {   // longueur de la visée dans chaque nuage (demi-boule aplatie), qui gonfle en 4 s et se dissipe à la fin
  double total = 0; const double dx = bx - ax, dy = by - ay, dz = bz - az, L = std::sqrt(dx * dx + dy * dy + dz * dz); if (L < 1e-6) return false;
  for (const Nappe& q : nappes) { if (q.feu) continue; const double r = q.rayon * std::min(1.0, 0.25 + q.t / 4.0) * std::min(1.0, (q.duree - q.t) / 6.0); if (r < 0.5) continue; const double k = 1.6;   // deux fois moins haut que large, ou presque
    const double ox = ax - q.x, oy = (ay - q.y) * k, oz = az - q.z, ey = dy * k, a = dx * dx + ey * ey + dz * dz, b = ox * dx + oy * ey + oz * dz, c = ox * ox + oy * oy + oz * oz - r * r, disc = b * b - a * c; if (disc <= 0) continue;
    const double s = std::sqrt(disc), t0 = std::max(0.0, (-b - s) / a), t1 = std::min(1.0, (-b + s) / a); if (t1 > t0) total += (t1 - t0) * L; if (total > 1.5) return true; }
  return false;
}

// ---- à plat ventre
double Monde::hauteurCorps(const Unite& u) { const double d = u.muret ? 1.0 : u.couvert ? 1.2 : 1.8; return d + (0.45 - d) * u.pose; }
double Monde::hauteurCanon(const Unite& u) { const double d = u.couvert ? 1.05 : 1.45; return d + (0.32 - d) * u.pose; }
float Monde::libreDevant(const Unite& u, float max) const {   // au ras du canon et un peu plus bas : un battant entrouvert compte aussi
  if (!physique) return max; const double c = dcos(u.tangage); const float dx = float(dsin(u.lacet) * c), dy = float(dsin(u.tangage)), dz = float(dcos(u.lacet) * c); float r = max, d; int b;
  for (const float h : {0.f, -0.12f}) if (physique->raycast(float(u.x), float(u.y + hauteurCanon(u)) + h, float(u.z), dx, dy, dz, r, d, b)) r = std::min(r, d); return r;
}
void Monde::tickPose(Unite& u, double dt) { const float d = float(dt) / COUCHER_S; u.pose = u.couche ? std::min(1.f, u.pose + d) : std::max(0.f, u.pose - d); }
}  // namespace g1

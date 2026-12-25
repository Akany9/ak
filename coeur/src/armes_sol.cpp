// Les armes tombées d'une main : le cœur en garde la place, les cartouches et l'usure ; la chute elle-même n'est que de l'affichage (natif/src/ragdoll.cpp).
#include "g1/monde.hpp"
#include "g1/maths.hpp"
#include <algorithm>
#include <cmath>
namespace g1 {
using namespace wr::inv;
constexpr size_t ARMES_SOL_MAX = 128;   // DÉCLARÉ ; au-delà, la plus ancienne disparaît
void Monde::poserArme(const Unite& u, int arme, int munitions, int reserve, float usure, bool enraye, const WeaponUpgradeLevels& amel) {   // devant lui, du côté de la main droite (DÉCLARÉ : 30 cm devant, 20 cm à droite)
  if (arme < 0 || D.armes[size_t(arme) % D.armes.size()].id == "mains_nues") return; if (armesSol.size() >= ARMES_SOL_MAX) armesSol.erase(armesSol.begin());
  const double s = dsin(u.lacet), c = dcos(u.lacet); ArmeSol a; a.id = prochaineArme++; a.qui = u.id; a.arme = arme; a.munitions = std::max(0, munitions); a.reserve = std::max(0, reserve); a.x = u.x + s * 0.30 - c * 0.20; a.z = u.z + c * 0.30 + s * 0.20; a.y = sol(a.x, a.z, u.y + 0.3); if (std::fabs(a.y - u.y) > 0.6) { a.x = u.x; a.z = u.z; a.y = u.y; } a.usure = usure; a.cap = u.lacet; a.enraye = enraye; a.amel = amel; a.tick = ticks; armesSol.push_back(a);
}
// Le bras ne tient plus : l'arme longue tombe avec son chargeur, les autres restent dans ses poches et vont avec elle s'il la reprend. L'arme de poing sort de l'étui
bool Monde::lacherArme(Unite& u) {
  auto& q = u.poche; if (u.humain || u.vehicule >= 0 || q.arme < 0 || q.enPoing || D.armes[size_t(u.arme) % D.armes.size()].poing) return false;
  poserArme(u, u.arme, u.munitions, u.reserve, u.usure, u.enraye, u.amel); u.arme = q.arme; u.munitions = q.munitions; u.reserve = q.reserve; u.usure = q.usure; u.enraye = q.enraye; u.amel = q.amel; u.recharge = 0; q.arme = -1; q.munitions = q.reserve = 0; q.usure = 0; q.enraye = false; q.amel = {}; ++gestes.lachees; return true;
}
ArmeSol* Monde::armeAuSol(int id) { for (ArmeSol& a : armesSol) if (a.id == id) return &a; return nullptr; }
bool Monde::reprendreAuSol(Unite& u, int id) {   // l'arme de poing retourne à l'étui
  ArmeSol* a = armeAuSol(id); auto& q = u.poche; if (!a || q.arme >= 0 || !D.armes[size_t(u.arme) % D.armes.size()].poing) return false;
  q.arme = u.arme; q.munitions = u.munitions; q.reserve = u.reserve; q.usure = u.usure; q.enraye = u.enraye; q.amel = u.amel; q.enPoing = false; u.arme = a->arme; u.munitions = a->munitions; u.reserve = a->reserve; u.usure = a->usure; u.enraye = a->enraye; u.amel = a->amel; u.recharge = 0; armesSol.erase(armesSol.begin() + (a - armesSol.data())); ++gestes.reprises; return true;
}
bool Monde::ramasserAuSol(double portee) {   // le joueur : à la place de l'arme longue B, ou de celle en main si on en tient une longue et que B est prise ; l'ancienne reste par terre
  Unite& u = unites[size_t(joueur)]; ArmeSol* p = nullptr; double bd = portee; for (ArmeSol& a : armesSol) if (std::fabs(a.y - u.y) < 1.5) { const double d = dhypot(a.x - u.x, a.z - u.z); if (d < bd) { bd = d; p = &a; } } if (!p) return false;
  const ArmeSol a = *p; ranger(); const std::string nom = std::to_string(a.arme);
  for (int k = 0; k < 3; ++k) if (sac.l.weapons[size_t(k)].weapon_id == a.arme) { if (a.munitions + a.reserve <= 0) return false; sac.reserve[size_t(k)] += a.munitions + a.reserve; if (k == sac.main) u.reserve = sac.reserve[size_t(k)]; p->munitions = p->reserve = 0; emettre("{\"type\":\"inventaire\",\"nature\":\"cartouches\",\"arme\":" + nom + "}"); return true; }
  const int s = D.armes[size_t(a.arme) % D.armes.size()].poing ? 2 : sac.l.weapons[1].weapon_id < 0 || sac.main == 2 ? 1 : sac.main; const WeaponRigSlot avant = sac.l.weapons[size_t(s)]; const int r = sac.reserve[size_t(s)]; const bool e = sac.enraye[size_t(s)]; const WeaponUpgradeLevels am = sac.amel[size_t(s)];
  armesSol.erase(armesSol.begin() + (p - armesSol.data())); sac.l.weapons[size_t(s)] = {a.arme, s == 2 ? EquipAnchor::HolsterRight : EquipAnchor::BackSlingLeft, uint16_t(a.munitions), 1 - a.usure, {}}; sac.reserve[size_t(s)] = a.reserve; sac.enraye[size_t(s)] = a.enraye; sac.amel[size_t(s)] = a.amel; if (avant.weapon_id >= 0) poserArme(u, avant.weapon_id, avant.ammo_in_mag, r, 1 - avant.condition, e, am);
  emettre("{\"type\":\"inventaire\",\"nature\":\"ramasse\",\"arme\":" + nom + "}"); if (s == sac.main || D.armes[size_t(u.arme)].id == "mains_nues") sortir(s); peser(); return true;
}
}  // namespace g1

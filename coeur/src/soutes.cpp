// Coffres et gestes autour des véhicules, joueur et IA : poser une arme à sa vraie place (elle se voit dès que le coffre s'ouvre), faire le tour jusqu'à la portière, l'ouvrir, s'asseoir, la refermer.
// Ancres : MESURÉES sur les modèles (outils/blender/coffres.py). Temps des gestes : wr/vehicle_anim.hpp. Portées et durées de rangement : DÉCLARÉES.
#include <algorithm>
#include <cmath>
#include "g1/ia_escouade.hpp"
#include "g1/maths.hpp"
#include "g1/monde.hpp"

namespace g1 {
using namespace wr::inv; using wr::veh::Move;
static constexpr double BRAS = 1.7, PAS = 3.2, ECART = 0.55;                   // portée de la main, m ; allure autour du véhicule, m/s ; distance à la tôle
static double borne(double x, double a, double b) { return x < a ? a : x > b ? b : x; }
static float poids(const Monde& m, int a, int e) { const float p = m.D.armes[size_t(a) % m.D.armes.size()].poidsKg; return p > 0 ? p : weapon_weight(e == 2 ? EquipAnchor::HolsterRight : EquipAnchor::BackSlingLeft); }
static double assise(const VehiculeCfg& c, int s, V3& q) { q = c.sieges.empty() ? V3{} : c.sieges[size_t(std::clamp(s, 0, int(c.sieges.size()) - 1))]; return q.x; }

// ---------------------------------------------------------------------------------------------- coffres
const Soute* Parc::soute(const Vehicule& v, int s) const { const auto& S = cfg(v).soutes; return s >= 0 && size_t(s) < S.size() ? &S[size_t(s)] : nullptr; }
bool Parc::soutePortee(const Unite& u, const Vehicule& v, int s) const {   // caisse intérieure : assis, tout près ; les autres : debout, devant l'ouverture ou le long de l'ancre
  const Soute* S = soute(v, s); if (!S) return false; if (S->type == TrunkArchetype::FixedInternalBox) { if (u.vehicule != v.id) return false; V3 q; assise(cfg(v), u.siege, q); const V3 e = S->ancres[0].p - q; return dhypot(e.x, e.z) < 1.6; }
  if (u.vehicule >= 0) return false; const VehiculeCfg& c = cfg(v); const V3 l = axesDe(v).versLocal(V3{u.x, u.y, u.z} - origine(v)); if (dhypot(l.x - S->acces.x, l.z - S->acces.z) < BRAS) return true;
  if (S->piece >= 0) return S->acces.z < 0 ? l.z <= c.zArriere + 0.9 && std::fabs(l.x) < c.l * 0.5 + 0.8 : l.z >= c.zAvant - 0.9 && std::fabs(l.x) < c.l * 0.5 + 0.8;
  for (const Ancre& a : S->ancres) { const double x = std::max(0.0, std::fabs(l.x) - c.l * 0.5), z = l.z - a.p.z; if (dhypot(x, z) < BRAS || (l.z < c.zArriere && a.p.z - c.zArriere < 1.5 && c.zArriere - l.z < 1)) return true; } return blinde(v) && !c.ouvrants[Coffre].genre;
}
void Parc::ouvrirSoute(Vehicule& v, int s, bool ouvre) {
  const Soute* S = soute(v, s); if (!S || S->piece < 0) return; const uint32_t bits = (1u << S->piece) | (cfg(v).battants && S->piece == Coffre ? 1u << PorteArG : 0u); if (ouvre) v.ouvertes |= bits; else v.ouvertes &= ~(bits & ~v.faussees);
}
bool Parc::souteVisible(const Vehicule& v, int s) const {   // ce qu'un œil dehors peut y voir : à l'air libre, par une lunette, ou le coffre ouvert
  const Soute* S = soute(v, s); if (!S) return false; if (v.epave || S->expose || S->type == TrunkArchetype::HatchbackOrSUV || S->type == TrunkArchetype::FixedOpenBed || S->type == TrunkArchetype::FixedInternalBox) return true; if (S->type == TrunkArchetype::FixedSideLocker) return false;
  if (S->piece < 0) return cfg(v).genre == Genre::Helico || cfg(v).genre == Genre::Bateau; return v.ouverture[size_t(S->piece)] > 0.04f || (v.detachees >> S->piece & 1) || (cfg(v).battants && v.ouverture[PorteArG] > 0.04f);
}
void Parc::armesRangees(std::vector<ArmeRangee>& r) const {
  r.clear(); for (const Vehicule& v : V) { if (v.loin) continue; const VehiculeCfg& c = cfg(v); const Axes A = axesDe(v); const V3 o = origine(v);
    for (size_t k = 0; k < v.rangement.seat_slots_total && k < c.sieges.size(); ++k) if (const auto& w = v.rangement.seat_weapons[k]; w.weapon_id >= 0) r.push_back({v.id, 0, int(k), w.weapon_id, w.ammo, w.condition, o + A.versMonde(c.sieges[k] + V3{0, -0.12, 0.10}), A.a, A.g, true, w.fire_damaged});   // sur l'assise, canon vers l'avant
    for (int s = 0; s < 2; ++s) if (const Soute* S = soute(v, s)) { const auto& T = s ? v.rangement.fixed_weapons : v.rangement.trunk_weapons; const bool vu = souteVisible(v, s); for (size_t k = 0; k < S->ancres.size(); ++k) if (T[k].weapon_id >= 0) { const Ancre& a = S->ancres[k]; const double q = dsin(a.lacet), p = dcos(a.lacet); r.push_back({v.id, 1 + s, int(k), T[k].weapon_id, T[k].ammo, T[k].condition, o + A.versMonde(a.p), A.versMonde({q, 0, p}), A.versMonde({p, 0, -q}), vu, T[k].fire_damaged}); } } }
}
bool Parc::armeEnVue(const Vehicule& v) const { for (int s = 0; s < 2; ++s) if (const Soute* S = soute(v, s); S && S->expose) for (size_t k = 0; k < S->ancres.size(); ++k) if ((s ? v.rangement.fixed_weapons : v.rangement.trunk_weapons)[k].weapon_id >= 0) return true; return false; }

// nature : 0 siège (de l'intérieur), 1 coffre principal, 2 rangement fixe. Un coffre fixe n'a rien à ouvrir : l'échange commence aussitôt.
bool Parc::ranger(int e, int nature, int place, bool deposer) {
  Unite& u = m_.unites[size_t(m_.joueur)]; if (e < 0 || e > 2 || nature < 0 || nature > 2 || place < 0 || place > 3 || !m_.mainsLibres(u)) return false; int k = u.vehicule; float duree = 0.9f; const Soute* S = nullptr;
  if (nature == 0) { if (k < 0) return m_.refuserSac("les sièges s'atteignent de l'intérieur"); }
  else {
    if (k < 0) k = proche(u, 1.8); if (k < 0) return m_.refuserSac("aucun coffre à portée"); const Vehicule& v = V[size_t(k)]; S = soute(v, nature - 1); if (!S) return m_.refuserSac("pas de coffre sur ce véhicule"); const bool dedans = S->type == TrunkArchetype::FixedInternalBox;
    if (dedans && u.vehicule < 0) return m_.refuserSac("cette caisse s'atteint de l'intérieur"); if (!dedans && u.vehicule >= 0) return m_.refuserSac("le coffre s'ouvre de l'extérieur"); if (!soutePortee(u, v, nature - 1)) return m_.refuserSac(dedans ? "trop loin de la caisse" : S->fixe ? "approchez-vous du rangement" : S->acces.z < 0 ? "passez derrière le véhicule" : "passez devant : le coffre est sous le capot");
    if (size_t(place) >= S->ancres.size()) return m_.refuserSac("pas d'emplacement ici"); if (S->piece >= 0 && (v.pilote != Pilote::Aucun && v.equipage > 0 && blinde(v))) return m_.refuserSac("verrouillé de l'intérieur"); duree = dedans ? 0.6f : S->fixe ? 1.4f : wr::veh::duration(Move::Stow); }
  Vehicule& v = V[size_t(k)]; if (v.epave && deposer) return m_.refuserSac("c'est une épave"); if (v.feu > 0 || v.feuFret.burning) return m_.refuserSac("ça brûle encore"); m_.ranger(); const int a = m_.sac.l.weapons[size_t(e)].weapon_id; if (deposer ? a < 0 : a >= 0) return m_.refuserSac(deposer ? "cet emplacement est vide" : "cet emplacement est déjà pris");
  if (S && deposer && S->petit && !m_.D.armes[size_t(a) % m_.D.armes.size()].poing) return m_.refuserSac("trop longue pour cette place : une arme de poing seulement");
  if (S) ouvrirSoute(v, nature - 1, true); geste(u, int(S && !(S->type == TrunkArchetype::FixedInternalBox) ? Move::Stow : Move::StowSeat), v, S ? -1 : place, axesDe(v).versLocal(V3{u.x, u.y, u.z} - origine(v)), S ? nature - 1 : -1, place); u.gv.duree = duree;
  if (S && u.vehicule < 0) { const V3 q = origine(v) + axesDe(v).versMonde(S->ancres[size_t(place)].p); u.lacet = float(datan2(q.x - u.x, q.z - u.z)); }
  return m_.commencerTache(3, k * 128 + e * 32 + nature * 8 + place * 2 + (deposer ? 1 : 0), duree);
}
void Parc::finirRangement(int q) {
  Unite& u = m_.unites[size_t(m_.joueur)]; const int k = q / 128, e = q / 32 & 3, nature = q / 8 & 3; if (size_t(k) >= V.size()) return; Vehicule& v = V[size_t(k)]; TransferRequest r; r.soldier_weapon_idx = uint8_t(e); r.target_kind = nature == 0 ? VehicleSlotKind::UnoccupiedSeat : nature == 1 ? VehicleSlotKind::TrunkOrBed : VehicleSlotKind::FixedStorage; r.vehicle_slot_idx = uint8_t(q >> 1 & 3); r.soldier_to_vehicle = q & 1;
  if (nature) ouvrirSoute(v, nature - 1, false); u.gv = {}; if (v.feu > 0 || v.feuFret.burning || (v.epave && r.soldier_to_vehicle)) return; m_.ranger(); const int a = m_.sac.l.weapons[size_t(e)].weapon_id; if (r.soldier_to_vehicle && a >= 0) r.weapon_weight_kg = poids(m_, a, e);
  const TransferResult t = transfer_weapon(m_.sac.l, m_.sac.reserve[size_t(e)], v.rangement, r); static const char* MOT[] = {"", "pas d'emplacement ici", "quelqu'un est assis là", "trop lourd pour ce coffre", "rien à prendre", "la place est prise"}; if (t != TransferResult::Success) { m_.refuserSac(MOT[size_t(t)]); return; } const int mains = m_.D.arme("mains_nues");
  if (r.soldier_to_vehicle) { m_.sac.amel[size_t(e)] = {}; if (e == m_.sac.main) { int autre = -1; for (int s : {0, 1, 2}) if (m_.sac.l.weapons[size_t(s)].weapon_id >= 0) { autre = s; break; } if (autre >= 0) m_.sortir(autre); else { u.arme = mains; u.munitions = u.reserve = 0; u.enraye = false; u.usure = 0; } } } else if (u.arme == mains || e == m_.sac.main) m_.sortir(e);
  m_.peser(); evenement(v, r.soldier_to_vehicle ? "range" : "prend", 0, nature);
}
int Parc::souteProche(int& s) const {   // le rangement sous la main du joueur : le véhicule, et lequel de ses deux rangements
  const Unite& u = m_.unites[size_t(m_.joueur)]; const int k = u.vehicule >= 0 ? u.vehicule : proche(u, 1.8); if (k < 0 || V[size_t(k)].vendu) return -1; double mieux = 1e9; int r = -1; const Vehicule& v = V[size_t(k)]; const V3 l = axesDe(v).versLocal(V3{u.x, u.y, u.z} - origine(v));
  for (int i = 0; i < 2; ++i) if (const Soute* S = soute(v, i); S && soutePortee(u, v, i)) { const double d = dhypot(l.x - S->acces.x, l.z - S->acces.z); if (d < mieux) { mieux = d; s = i; r = k; } } return r;
}
bool Parc::echange(bool deposer) {   // une seule touche : l'arme en main à la première place libre, ou la première arme rangée dans un emplacement vide du sac
  int s = 0; const int k = souteProche(s); if (k < 0) return m_.refuserSac("aucun coffre à portée"); const Vehicule& v = V[size_t(k)]; const Soute& S = *soute(v, s); const auto& T = s ? v.rangement.fixed_weapons : v.rangement.trunk_weapons; int place = -1; for (size_t i = 0; i < S.ancres.size() && place < 0; ++i) if ((T[i].weapon_id < 0) == deposer) place = int(i); if (place < 0) return m_.refuserSac(deposer ? "plus de place ici" : "rien à prendre");
  m_.ranger(); int e = -1; if (deposer) { e = m_.sac.main; if (S.petit) for (int i = 0; i < 3; ++i) if (const int a = m_.sac.l.weapons[size_t(i)].weapon_id; a >= 0 && m_.D.armes[size_t(a) % m_.D.armes.size()].poing) e = i; }
  else { const bool p = m_.D.armes[size_t(T[size_t(place)].weapon_id) % m_.D.armes.size()].poing; for (int i : {2, 0, 1}) if (m_.sac.l.weapons[size_t(i)].weapon_id < 0 && (i == 2) == p) { e = i; break; } if (e < 0) return m_.refuserSac("vos emplacements sont pleins"); }
  return ranger(e, 1 + s, place, deposer);
}
// l'arme d'un soldat de l'IA, au coffre ou sur un siège libre (siege), et retour ; il ne prend jamais que la sienne
bool Parc::rangerIA(Unite& u, Vehicule& v, bool deposer, int siege) {
  auto& P = u.poche; if (v.epave && (deposer || u.depot < 0 || !(u.depot & 4))) return false;
  const auto poser = [&](VehicleWeaponSlot& w, int place, float kg) { w.weapon_id = P.arme; w.ammo = uint16_t(std::max(0, P.munitions)); w.reserve = P.reserve; w.condition = 1 - P.usure; w.weight_kg = kg; P.arme = -1; P.munitions = P.reserve = 0; P.usure = 0; P.enraye = false; P.amel = {}; u.depot = v.id * 8 + place; evenement(v, "range", 0, 1); return true; };
  if (deposer && siege >= 0) { if (siege > 3 || size_t(siege) >= v.rangement.seat_slots_total || P.arme < 0) return false; auto& w = v.rangement.seat_weapons[size_t(siege)]; return w.weapon_id < 0 && !w.occupied_by_pax && poser(w, 4 + siege, poids(m_, P.arme, 1)); }
  if (deposer) { const Soute* S = soute(v, 0); if (!S || S->petit || P.arme < 0) return false; const float kg = poids(m_, P.arme, 1); if (v.rangement.current_cargo_kg + kg > v.rangement.max_cargo_kg) return false;
    for (size_t k = 0; k < S->ancres.size() && k < 4; ++k) if (auto& w = v.rangement.trunk_weapons[k]; w.weapon_id < 0) { v.rangement.current_cargo_kg += kg; return poser(w, int(k), kg); } return false; }
  if (u.depot < 0 || u.depot / 8 != v.id || P.arme >= 0) return false; const bool assise = u.depot & 4; auto& w = (assise ? v.rangement.seat_weapons : v.rangement.trunk_weapons)[size_t(u.depot & 3)]; u.depot = -1; if (w.weapon_id < 0) return false;
  P.arme = w.weapon_id; P.munitions = w.ammo; P.reserve = w.reserve; P.usure = 1 - w.condition; if (!assise) v.rangement.current_cargo_kg = std::max(0.f, v.rangement.current_cargo_kg - w.weight_kg); const bool pris = w.occupied_by_pax; w = {}; w.occupied_by_pax = assise && pris; w.kind = assise ? VehicleSlotKind::UnoccupiedSeat : VehicleSlotKind::TrunkOrBed; evenement(v, "prend", 0, 1); return true;
}
// ce que le véhicule porte et où : fret au coffre, armes, occupants (80 kg sur leur siège)
void Parc::charge(Vehicule& v) const {
  const VehiculeCfg& c = cfg(v); double M = 0; V3 P; const auto met = [&](double m, const V3& p) { M += m; P += p * m; }; const V3 coffre = c.soutes.empty() ? V3{0, c.hcg, c.zArriere * 0.5} : c.soutes[0].feu;
  if (v.fret.total_weight_kg > 0) met(v.fret.total_weight_kg, coffre + V3{0, std::min(0.6, v.fret.total_weight_kg / std::max(1.0, c.coffre) * 0.5), 0}); if (v.rangement.current_cargo_kg > 0) met(v.rangement.current_cargo_kg, coffre); if (c.soutes.size() > 1) for (const auto& w : v.rangement.fixed_weapons) if (w.weapon_id >= 0) met(w.weight_kg, c.soutes[1].feu);
  if (c.genre != Genre::DeuxRoues) for (size_t s = 0; s < v.occupants.size() && s < c.sieges.size(); ++s) if (v.occupants[s] >= 0 && m_.unites[size_t(v.occupants[s])].gv.t >= 0) met(80, {0, c.sieges[s].y, c.sieges[s].z});   // au milieu : sinon un conducteur seul ferait tirer la voiture de son côté ; deux-roues : la fiche compte déjà le pilote
  if (v.kit > 0) met(180 * v.kit, {0, c.hcg, 0}); v.chargeM = M; v.chargeC = M > 0 ? P * (1 / M) : V3{};
}

// ---------------------------------------------------------------------------------------------- gestes
static V3 seuil(const VehiculeCfg& c, int siege, bool gauche) { V3 q; assise(c, siege, q); return {(gauche ? 1 : -1) * (c.l * 0.5 + ECART), 0, q.z - 0.33}; }   // là où commence le clip : 33 cm derrière l'aplomb du siège (MESURÉ)
V3 Parc::contour(const Vehicule& v, const Unite& u, double* total) const {   // du point de départ au seuil, par le plus court des deux tours ; il reste −t × PAS mètres
  const VehiculeCfg& c = cfg(v); const Move m = Move(u.gv.quoi); const bool g = m == Move::EnterLeft || m == Move::BreakLeft || m == Move::MountLeft; const V3 a{u.gv.dx, 0, u.gv.dz}, b = seuil(c, u.gv.siege, g); const double X = c.l * 0.5 + ECART, Z[2] = {c.zAvant + 0.5, c.zArriere - 0.5}, sb = b.x > 0 ? 1 : -1;
  V3 P[4] = {a, b, b, b}; int n = 2; const bool face = a.z > c.zAvant, dos = a.z < c.zArriere; if (a.x * sb < c.l * 0.5) { double mieux = 1e30; for (int k = 0; k < 2; ++k) { if ((face && k) || (dos && !k)) continue; const V3 q0{-sb * X, 0, Z[k]}, q1{sb * X, 0, Z[k]}; const bool deja = k ? dos : face; const double L = (deja ? dhypot(a.x - q1.x, a.z - q1.z) : dhypot(a.x - q0.x, a.z - q0.z) + 2 * X) + dhypot(q1.x - b.x, q1.z - b.z); if (L < mieux) { mieux = L; if (deja) { P[1] = q1; P[2] = b; n = 3; } else { P[1] = q0; P[2] = q1; P[3] = b; n = 4; } } } }
  double L = 0; for (int i = 1; i < n; ++i) L += dhypot(P[i].x - P[i - 1].x, P[i].z - P[i - 1].z); if (total) *total = L; double r = borne(-double(u.gv.t) * PAS, 0, L); V3 q = b; for (int i = n - 1; i > 0; --i) { const double l = dhypot(P[i].x - P[i - 1].x, P[i].z - P[i - 1].z); if (r <= l || i == 1) { q = P[i] + (P[i - 1] - P[i]) * (l > 1e-6 ? std::min(1.0, r / l) : 0); break; } r -= l; }
  const V3 w = origine(v) + axesDe(v).versMonde(q); return {w.x, m_.solRoute(w.x, w.z), w.z};
}
void Parc::geste(Unite& u, int quoi, Vehicule& v, int siege, const V3& d, int s, int place) {
  u.gv = {}; auto& G = u.gv; G.quoi = uint8_t(quoi); G.vehicule = v.id; G.siege = siege; G.soute = s; G.place = place; G.dx = d.x; G.dy = d.y; G.dz = d.z; G.lacet = u.lacet; G.duree = wr::veh::duration(Move(quoi));
  if (Move(quoi) >= Move::EnterLeft && Move(quoi) <= Move::MountRight && !wr::veh::leaving(Move(quoi))) { double L = 0; contour(v, u, &L); if (L > 0.35) G.t = -float(std::min(L / PAS, 6.0)); }
}
void Parc::gestes(double dt) {   // la portière s'ouvre quand la main tient la poignée, et se referme une fois assis ou dehors
  for (auto* T : {&m_.unites, &m_.civils}) for (Unite& u : *T) { const bool civil = T == &m_.civils; auto& G = u.gv; if (!G.quoi) continue; if (u.etat == EtatUnite::Mort || G.vehicule < 0 || size_t(G.vehicule) >= V.size() || V[size_t(G.vehicule)].epave) { G = {}; continue; }
    Vehicule& v = V[size_t(G.vehicule)]; const Move m = Move(G.quoi); const float avant = G.t; G.t += float(dt); if (wr::veh::stowing(m)) { if (u.humain && !(m_.sac.t > 0 && m_.sac.tache == 3)) { ouvrirSoute(v, G.soute, false); G = {}; continue; } if (G.t > G.duree + 0.5f) G = {}; continue; } if (!wr::veh::leaving(m) && u.vehicule != G.vehicule) { G = {}; continue; }
    const bool glisse = m == Move::SlideLeft || m == Move::SlideRight; const int p = glisse || cfg(v).genre == Genre::DeuxRoues ? -1 : porteDuSiege(v, G.siege); const float ouvre = wr::veh::door_s(m), assis = wr::veh::seated_s(m), ferme = wr::veh::close_s(m); const bool aPied = !civil && wr::veh::leaving(m) && refermable(v, p);   /* un passant qui fuit laisse la portière ouverte */ if (aPied && G.t >= G.duree) { const int k = G.vehicule; G = {}; fermerDehors(u, k, p); continue; }
    if (p >= 0) { const uint32_t bit = 1u << p; if (avant < ouvre && G.t >= ouvre && !(v.ouvertes & bit)) { v.ouvertes |= bit; G.prise = true; } if (!aPied && !(civil && wr::veh::leaving(m)) && avant < ferme && G.t >= ferme) { bool autre = false; for (const Unite& o : m_.unites) if (&o != &u && o.gv.quoi && o.gv.vehicule == v.id && !wr::veh::stowing(Move(o.gv.quoi)) && porteDuSiege(v, o.gv.siege) == p && o.gv.t < G.t) autre = true; if (!autre) v.ouvertes &= ~(bit & ~v.faussees); } }
    if (G.t >= G.duree) G = {}; }
}
wr::veh::Seat Parc::posture(const Unite& u) const {
  using wr::veh::Seat; if (u.vehicule < 0 || size_t(u.vehicule) >= V.size() || u.gv.t < 0) return Seat::None; const Vehicule& v = V[size_t(u.vehicule)]; const VehiculeCfg& c = cfg(v); if (c.genre == Genre::DeuxRoues || c.id == "quad_honda_trx350") return Seat::Ride; if (u.siege != 0) return Seat::Passenger; if (c.genre == Genre::Bateau) return Seat::Boat;
  if (vitesse(v) < -0.6 && v.gaz < 0) return Seat::DriveReverse; return c.sieges.empty() || c.sieges[0].y < 0.95 ? Seat::DriveLow : Seat::DriveHigh;
}
}  // namespace g1

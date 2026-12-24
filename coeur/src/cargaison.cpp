// Cargaisons (wr/cargo_manifest.hpp) et autoradio. Une marchandise pèse sur le véhicule, vaut plus ou moins cher selon la province et la pénurie, se vend, s'achète, se consomme, se livre, brûle, et fait tomber une couverture au barrage.
// Prix, poids et demandes : data/commodities_1987.json (DÉCLARÉS). Marges, durées et pots-de-vin : DÉCLARÉS ici.
#include <algorithm>
#include <cmath>
#include "g1/monde.hpp"
#include "g1/strategie.hpp"
#include "g1/vehicules.hpp"

namespace g1 {
using namespace wr::econ; using wr::inv::ItemKind;
static constexpr double COMPTOIR = 45, QUAI = 3.0, MARGE_VENTE = 0.85, MARGE_ACHAT = 1.15; static constexpr float TENSION_MAX = 2.f;
static unsigned melange(unsigned x) { x *= 2654435761u; x ^= x >> 15; x *= 2246822519u; return x ^ x >> 13; }   // chargements sans tirage : le hasard de la partie n'en bouge pas

const CommodityDef* Parc::marchandise(CommodityId id) const { for (const Marchandise& m : m_.D.marchandises) if (m.def.id == id && id != CommodityId::None) return &m.def; return nullptr; }
bool Parc::charger(Vehicule& v, CommodityId id, int n) {
  const CommodityDef* d = marchandise(id); if (!d || n <= 0 || n > 65535 || v.epave) return false; const float libre = float(cfg(v).coffre) - v.rangement.current_cargo_kg;
  if (!v.fret.try_add_lot(*d, uint16_t(n), libre, 1)) return false; v.rangement.max_cargo_kg = std::max(0.f, float(cfg(v).coffre) - v.fret.total_weight_kg); v.dormant = false; return true;
}
int Parc::decharger(Vehicule& v, CommodityId id, int n) {
  const CommodityDef* d = marchandise(id); if (!d || n <= 0) return 0; const int k = v.fret.remove(*d, uint16_t(std::min(n, 65535))); v.rangement.max_cargo_kg = std::max(0.f, float(cfg(v).coffre) - v.fret.total_weight_kg); v.dormant = false; return k;
}
// Ce que portent les civils : une marchandise de plein jour, et une fois sur six un lot caché dessous.
void Parc::garnir(Vehicule& v) {
  const VehiculeCfg& c = cfg(v); if (m_.D.marchandises.empty() || c.genre != Genre::Roues || c.coffre < 350 || c.categorie == "Police" || c.categorie == "Ambulance" || !v.fret.empty()) return; const unsigned h = melange(unsigned(v.id) * 31u + unsigned(v.cfg) + 7u); if (h % 3 == 0) return;
  static const CommodityId K[] = {CommodityId::RiceMaizeSack, CommodityId::CoffeeCocoaSack, CommodityId::CementPallet, CommodityId::CorrugatedIron, CommodityId::CopperIngotCrate, CommodityId::TimberLogs, CommodityId::FuelDrum200L, CommodityId::RiceMaizeSack}; CommodityId id = K[(h >> 4) % 8]; const CommodityDef* d = marchandise(id);
  if (!d || d->unit_weight_kg > c.coffre * 0.7) { id = CommodityId::RiceMaizeSack; d = marchandise(id); } if (!d) return; charger(v, id, std::max(1, int(c.coffre * (0.25 + 0.05 * double(h >> 8 & 7)) / d->unit_weight_kg)));
  if ((h >> 12) % 6 == 0) { static const CommodityId X[] = {CommodityId::AmmoCrate762, CommodityId::WeaponPartsCrate, CommodityId::ExplosivesBox, CommodityId::RoughDiamondsCase}; const CommodityId x = X[(h >> 16) % 4]; charger(v, x, x == CommodityId::RoughDiamondsCase ? 1 : 2); }
}

// ---------------------------------------------------------------------------------------------- prix
Province Parc::profil(double x, double z, int* s) const {
  double best = 1e30; int k = -1; for (size_t i = 0; i < m_.structures.size(); ++i) { const Structure& t = m_.structures[i]; if (t.c.role == Role::Pont || t.c.role == Role::Ruine || t.etat == 2) continue; const double d = dhypot(t.c.x - x, t.c.z - z); if (d < best) { best = d; k = int(i); } }
  if (s) *s = best < COMPTOIR ? k : -1; if (k < 0) return Province::Rural;
  switch (m_.structures[size_t(k)].c.role) { case Role::BaseNavale: return Province::Port; case Role::Mine: case Role::Usine: return Province::Mining; case Role::AvantPoste: case Role::QG: case Role::Caserne: case Role::Radar: case Role::Aerodrome: return Province::Frontline; default: return Province::Rural; }
}
double Parc::prix(CommodityId id, double x, double z) const {
  const CommodityDef* d = marchandise(id); if (!d) return 0; int s = -1; const Province p = profil(x, z, &s); double t = 0; if (s >= 0 && size_t(s) < tension.size()) t = tension[size_t(s)]; return d->base_value_1987 * d->demand[size_t(p)] * (1 + t);
}
void Parc::marche(double h) { tension.resize(m_.structures.size(), 0.f); const float k = float(std::max(0.0, 1 - h / 24)); for (float& t : tension) t *= k; }   // une pénurie se résorbe en un jour environ
void Parc::convoiPerdu(const Convoi& c) { tension.resize(m_.structures.size(), 0.f); if (c.destination >= 0 && size_t(c.destination) < tension.size()) { float& t = tension[size_t(c.destination)]; t = std::min(TENSION_MAX, t + 0.35f); } }

// ---------------------------------------------------------------------------------------------- gestes
static bool achetable(const Structure& s, int faction, const Monde& m) { return s.etat != 2 && s.c.role != Role::Pont && s.c.role != Role::Ruine && (s.c.faction < 0 || s.c.faction == faction || !m.strat || m.strat->allies(faction, s.c.faction) || s.c.role == Role::Residentiel || s.c.role == Role::Usine || s.c.role == Role::Hopital); }
bool Parc::negocier(Negoce quoi, int marche, int n) {   // debout derrière le véhicule ; le geste prend du temps et se lâche si l'on est touché
  Unite& u = m_.unites[size_t(m_.joueur)]; if (n <= 0 || marche < 1 || marche >= int(CommodityId::Count) || !m_.mainsLibres(u)) return false; if (u.vehicule >= 0) return m_.refuserSac("le chargement s'atteint de l'extérieur"); const int k = proche(u, 2.2); if (k < 0) return m_.refuserSac("aucun véhicule à portée"); Vehicule& v = V[size_t(k)]; if (v.epave && quoi == Negoce::Acheter) return m_.refuserSac("c'est une épave"); if (v.feu > 0 || v.feuFret.burning) return m_.refuserSac("ça brûle encore");
  const CommodityId id = CommodityId(marche); const CommodityDef* d = marchandise(id); if (!d) return false; if (v.pilote != Pilote::Aucun && v.equipage > 0) return m_.refuserSac("il y a encore quelqu'un au volant"); const int a = quoi == Negoce::Acheter ? n : v.fret.count(id); if (a <= 0) return m_.refuserSac("rien de tel à bord"); n = std::min(n, a);
  Negociation g; g.quoi = quoi; g.v = k; g.id = id; g.n = n; const V3 o = origine(v); profil(o.x, o.z, &g.structure);
  if (quoi == Negoce::Vendre || quoi == Negoce::Acheter || quoi == Negoce::Livrer) {
    if (g.structure < 0) return m_.refuserSac("aucun comptoir ici"); const Structure& s = m_.structures[size_t(g.structure)];
    if (quoi == Negoce::Livrer ? s.c.faction != u.faction : !achetable(s, u.faction, m_)) return m_.refuserSac(quoi == Negoce::Livrer ? "ce lieu n'est pas à votre camp" : "personne ne traite avec vous ici");
    if (quoi == Negoce::Acheter) { const Province p = profil(o.x, o.z); if (d->contraband ? s.c.faction != u.faction : d->demand[size_t(p)] > 1.2f) return m_.refuserSac("introuvable ici"); const double c = prix(id, o.x, o.z) * MARGE_ACHAT; n = std::min(n, int(bourse / std::max(1.0, c))); if (n <= 0) return m_.refuserSac("pas assez d'argent"); if (v.fret.total_weight_kg + v.rangement.current_cargo_kg + d->unit_weight_kg * float(n) > cfg(v).coffre) return m_.refuserSac("trop lourd pour ce véhicule"); g.n = n; }
  } else if (quoi == Negoce::Transborder) { double best = 9; for (Vehicule& w : V) if (w.id != v.id && !w.epave && (w.pilote == Pilote::Aucun || w.equipage <= 0)) { const double e = dhypot(w.p.x - v.p.x, w.p.z - v.p.z); if (e < best + cfg(w).L * 0.5) { best = e; g.autre = w.id; } } if (g.autre < 0) return m_.refuserSac("aucun autre véhicule à quai"); const Vehicule& w = V[size_t(g.autre)]; g.n = std::min(n, int((cfg(w).coffre - w.fret.total_weight_kg - w.rangement.current_cargo_kg) / std::max(0.1f, d->unit_weight_kg))); if (g.n <= 0) return m_.refuserSac("trop lourd pour ce véhicule"); }
  else if (quoi == Negoce::Utiliser) { g.n = 1; if (id == CommodityId::CoffeeCocoaSack || id == CommodityId::TimberLogs || id == CommodityId::CopperIngotCrate || id == CommodityId::RoughDiamondsCase) return m_.refuserSac("cette marchandise se vend ou se livre"); }
  nego_ = g; v.ouvertes |= 1u << Coffre; v.porteT = 3; return m_.commencerTache(4, 0, std::min(15.f, 1.2f + float(g.n) * std::min(4.f, d->unit_weight_kg / 60.f)));
}
void Parc::finirNegoce() {
  const Negociation g = nego_; nego_ = {}; if (g.v < 0 || size_t(g.v) >= V.size()) return; Vehicule& v = V[size_t(g.v)]; v.ouvertes &= ~(1u << Coffre); if (v.feu > 0 || v.feuFret.burning) return; Unite& u = m_.unites[size_t(m_.joueur)]; const CommodityDef* d = marchandise(g.id); if (!d || dhypot(v.p.x - u.x, v.p.z - u.z) > cfg(v).L + QUAI) return; const V3 o = origine(v);
  static const char* MOT[] = {"vend", "achete", "utilise", "livre", "transborde", "jette"}; const auto dire = [&](int n, double argent) { m_.emettre("{\"type\":\"cargaison\",\"nature\":\"" + std::string(MOT[int(g.quoi)]) + "\",\"marchandise\":" + std::to_string(int(g.id)) + ",\"quantite\":" + std::to_string(n) + ",\"argent\":" + std::to_string(int(argent)) + ",\"id\":" + std::to_string(v.id) + "}"); };
  Structure* s = g.structure >= 0 && size_t(g.structure) < m_.structures.size() && m_.structures[size_t(g.structure)].etat != 2 ? &m_.structures[size_t(g.structure)] : nullptr;
  if (g.quoi == Negoce::Vendre) { if (!s) return; const double p = prix(g.id, o.x, o.z) * MARGE_VENTE; const int n = decharger(v, g.id, g.n); bourse += p * n; if (size_t(g.structure) < tension.size()) tension[size_t(g.structure)] = std::max(0.f, tension[size_t(g.structure)] - 0.01f * float(n)); dire(n, p * n); return; }
  if (g.quoi == Negoce::Acheter) { const double p = prix(g.id, o.x, o.z) * MARGE_ACHAT; if (!s || bourse < p * g.n || !charger(v, g.id, g.n)) return; bourse -= p * g.n; dire(g.n, -p * g.n); return; }
  if (g.quoi == Negoce::Jeter) { dire(decharger(v, g.id, g.n), 0); return; }
  if (g.quoi == Negoce::Transborder) { if (g.autre < 0 || size_t(g.autre) >= V.size()) return; Vehicule& w = V[size_t(g.autre)]; if (w.epave || dhypot(w.p.x - v.p.x, w.p.z - v.p.z) > 16 || !charger(w, g.id, g.n)) return; dire(decharger(v, g.id, g.n), 0); return; }
  if (g.quoi == Negoce::Livrer) {   // la garnison ou le village en profite
    if (!s) return; const int n = decharger(v, g.id, g.n); const int bien = g.id == CommodityId::FuelDrum200L ? Carburant : g.id == CommodityId::RiceMaizeSack ? Nourriture : g.id == CommodityId::AmmoCrate762 || g.id == CommodityId::ExplosivesBox || g.id == CommodityId::WeaponPartsCrate ? Munitions : g.id == CommodityId::CopperIngotCrate ? Minerai : Biens; s->stock[bien] += float(n) * (bien == Munitions ? 40.f : bien == Carburant ? 20.f : 5.f);
    if (size_t(g.structure) < tension.size()) tension[size_t(g.structure)] = std::max(0.f, tension[size_t(g.structure)] - 0.05f * float(n)); if ((bien == Nourriture || g.id == CommodityId::MedicalCrate) && u.faction >= 0) { float& mo = m_.factions[size_t(u.faction)].moral; mo = std::min(1.f, mo + 0.001f * float(n)); } dire(n, 0); return; }
  // utiliser
  bool fait = false; wr::inv::SoldierLoadout& l = m_.sac.l;
  switch (g.id) {
    case CommodityId::FuelDrum200L: { const float plein = float(cfg(v).reservoir); if (v.essence > plein * 0.97f) { m_.refuserSac("le réservoir est plein"); return; } if (v.bidon <= 0) { if (decharger(v, g.id, 1) < 1) return; v.bidon = 200; } const float q = std::min(v.bidon, plein - v.essence); v.essence += q; v.bidon -= q; dire(1, 0); return; }   // un fût entamé reste entamé
    case CommodityId::AmmoCrate762: { const Arme& a = m_.D.armes[size_t(u.arme) % m_.D.armes.size()]; if (a.calibre.rfind("7.62", 0) != 0) { m_.refuserSac("ces cartouches ne vont pas dans cette arme"); return; } u.reserve += 180; m_.sac.reserve[size_t(m_.sac.main)] = u.reserve; fait = true; break; }
    case CommodityId::MedicalCrate: fait = store(l, ItemKind::MedKit, 1) + store(l, ItemKind::MedBandage, 3) > 0; break;
    case CommodityId::WeaponPartsCrate: fait = store(l, ItemKind::WeaponPart, 12) > 0; break;
    case CommodityId::ExplosivesBox: fait = store(l, ItemKind::Powder, 8) > 0; break;
    case CommodityId::RiceMaizeSack: fait = store(l, ItemKind::Food, 4) > 0; break;
    case CommodityId::CementPallet: case CommodityId::CorrugatedIron: { if (!s || s->pv >= s->pvMax) { m_.refuserSac("rien à réparer ici"); return; } s->pv = std::min(s->pvMax, s->pv + s->pvMax * (g.id == CommodityId::CementPallet ? 0.30f : 0.15f)); if (s->pv >= s->pvMax * 0.999f) s->etat = 0; fait = true; break; }
    default: break;
  }
  if (!fait) { m_.refuserSac("plus de place"); return; } m_.peser(); decharger(v, g.id, 1); dire(1, 0);
}

// ---------------------------------------------------------------------------------------------- barrages
bool Parc::contrebandeVisible(const Vehicule& v) const {   // une couche de marchandise légale, trois fois plus lourde, suffit à cacher le reste
  float c = 0, l = 0; for (const CargoLot& k : v.fret.lots) if (const CommodityDef* d = marchandise(k.id)) (d->contraband ? c : l) += d->unit_weight_kg * float(k.quantity); return c > 0 && l < 3 * c;
}
double Parc::potDeVin(const Vehicule& v) const { double p = 40; for (const CargoLot& k : v.fret.lots) if (const CommodityDef* d = marchandise(k.id); d && d->contraband) p += 0.08 * d->base_value_1987 * k.quantity; return p; }
bool Parc::soudoyer() {
  const Unite& u = m_.unites[size_t(m_.joueur)]; if (u.vehicule < 0) return false; Vehicule& v = V[size_t(u.vehicule)]; if (v.controle < 0 || v.etatControle != 2) return false; const double p = potDeVin(v); if (bourse < p) return m_.refuserSac("pas assez d'argent");
  bourse -= p; v.laissez = v.controle; v.controle = -1; v.etatControle = 0; v.ouvertes &= ~(1u << Coffre); evenement(v, "soudoye", p); return true;
}

// ---------------------------------------------------------------------------------------------- convois
void Parc::chargerConvoi(Vehicule& v, const Convoi& c) {
  if (m_.D.marchandises.empty()) return; const auto met = [&](CommodityId id, int n) { while (n > 0 && !charger(v, id, n)) n /= 2; };
  if (c.bien == Carburant || c.bien == Petrole) met(CommodityId::FuelDrum200L, 10); else if (c.bien == Nourriture) met(CommodityId::RiceMaizeSack, 40); else if (c.bien == Minerai) met(CommodityId::CopperIngotCrate, 5); else if (c.bien == Biens) { met(CommodityId::CorrugatedIron, 3); met(CommodityId::CementPallet, 1); } else { met(CommodityId::AmmoCrate762, std::max(4, std::min(40, int(c.quantite / 20)))); met(CommodityId::WeaponPartsCrate, 4); met(CommodityId::MedicalCrate, 4); met(CommodityId::FuelDrum200L, 2); }
}
void Parc::saisirConvoi(const Convoi& c) { const int k = modeleConvoi(c); if (k >= 0) aCreer_.push_back({k, c.x, c.z, c.lacet, c.faction, false, std::make_shared<Convoi>(c)}); }   // équipage abattu à la balle : le camion reste, chargé

// ---------------------------------------------------------------------------------------------- autoradio
bool Parc::radio(int action) {   // 0 : allumer ou éteindre ; 1 et −1 : canal suivant, précédent ; 11 à 15 : touche 1 à 5 ; 2 et −2 : volume
  const Unite& u = m_.unites[size_t(m_.joueur)]; if (u.vehicule < 0) return false; Vehicule& v = V[size_t(u.vehicule)]; if (!cfg(v).autoradio) return m_.refuserSac("pas d'autoradio dans ce véhicule"); if (v.epave || u.monte > 0) return false; const int avant = v.radioCanal;
  if (action == 0) v.radioMarche = !v.radioMarche; else if (action >= 11 && action < 11 + NB_CANAUX) { v.radioCanal = uint8_t(action - 11); v.radioMarche = true; } else if (!v.radioMarche) return false; else if (action == 1 || action == -1) v.radioCanal = uint8_t((avant + action + NB_CANAUX) % NB_CANAUX); else if (action == 2 || action == -2) v.radioVolume = std::clamp(v.radioVolume + (action > 0 ? 0.1f : -0.1f), 0.1f, 1.f); else return false;
  evenement(v, "radio", v.radioVolume, v.radioMarche ? v.radioCanal + 1 : 0); return true;
}
}  // namespace g1

// Couche stratégique : voir g1/strategie.hpp. Tout passe par les objets du monde : un dépôt détruit est un bâtiment détruit, un secteur
// coupé est un graphe routier coupé, une frappe est une suite d'explosions. Les hommes en subissent les effets sans règle à part.
#include "g1/strategie.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include "g1/divisions.hpp"
#include "g1/ia_escouade.hpp"
#include "g1/monde.hpp"

namespace g1 {
using namespace wr::strat;
namespace {
constexpr int CADENCE3 = 40, CADENCE4 = 100;                       // ticks : 0,5 Hz et 0,2 Hz
constexpr double GROUPE = 40, SUIVI = 60;                          // m : des échos plus proches font une seule piste ; une piste se retrouve à cette distance du relevé précédent
constexpr double PORTEE_ARTILLERIE = 1500;                         // m, DÉCLARÉ, à l'échelle de la carte (2 km) : une pièce réelle porte à plus de 15 km
constexpr int VOL[3] = {160, 400, 800};                            // ticks entre l'ordre et l'impact : 8, 20 et 40 s
constexpr float TENSION[3] = {2, 12, 45}, MONDE[3] = {0, 0.04f, 0.25f}, OPINION[3] = {2, 15, 60};   // DÉCLARÉS : tension ajoutée ; moral perdu partout ; relation perdue avec chaque faction
bool vivant(const Unite& u) { return u.etat != EtatUnite::Mort; }
bool pointFort(Role r) { return r == Role::QG || r == Role::AvantPoste; }
bool ancrable(Role r) { return pointFort(r) || r == Role::Mine || r == Role::Radio || r == Role::Depot || r == Role::Caserne || r == Role::Aerodrome || r == Role::BaseNavale || r == Role::Radar; }
bool stocke(Role r) { return r == Role::QG || r == Role::AvantPoste || r == Role::Depot; }
uint8_t infra(Role r) {
  switch (r) { case Role::QG: case Role::AvantPoste: case Role::Depot: return bit(InfraFlags::SupplyDepot); case Role::Caserne: return bit(InfraFlags::Barracks); case Role::Usine: return bit(InfraFlags::ArmorPlant);
    case Role::Aerodrome: return bit(InfraFlags::Airfield); case Role::BaseNavale: return bit(InfraFlags::NavalBase); case Role::Radar: case Role::Radio: return bit(InfraFlags::RadarStation); default: return 0; }
}
int nombre(uint8_t m) { int n = 0; for (; m; m = uint8_t(m & (m - 1))) ++n; return n; }
SectorRules regles(const ReglagesStrategie& q) {
  SectorRules r; r.supply = q.ravitaillement; r.damage = q.degats; r.presence = q.presence; r.rise = q.hausse; r.fall = q.baisse; r.insurgency = q.insurrection; r.full_production = q.productionPleine; r.garrison_min = q.garnisonMin; r.garrison_full = q.garnisonPleine; return r;
}
std::string T(double v) { return std::to_string(v); }
std::string T(int v) { return std::to_string(v); }
}  // namespace

Strategie::Strategie(Monde& m) : nf(m.factions.size()), m_(m) {
  const auto& S = m.structures; const double e2[2] = {100, 250};   // m : deux avant-postes voisins font deux secteurs, une tour radio à côté d'un QG n'en fait pas un de plus
  for (int passe = 0; passe < 2; ++passe) for (size_t i = 0; i < S.size() && secteurs.size() < 250; ++i) {
    if (!ancrable(S[i].c.role) || pointFort(S[i].c.role) != (passe == 0)) continue; bool libre = true; for (auto& q : secteurs) libre &= dhypot(q.x - S[i].c.x, q.z - S[i].c.z) >= e2[passe]; if (!libre) continue;
    Secteur q; q.ancre = int(i); q.x = S[i].c.x; q.z = S[i].c.z; secteurs.push_back(q); }
  if (secteurs.empty()) secteurs.push_back({});
  const int n = m.n; carte.assign(size_t(n) * n, 0);
  for (int j = 0; j < n; ++j) for (int i = 0; i < n; ++i) { const double x = -m.taille * 0.5 + (i + 0.5) * m.cell, z = -m.taille * 0.5 + (j + 0.5) * m.cell; double best = 1e30; int b = 0;
    for (size_t k = 0; k < secteurs.size(); ++k) { const double d = (secteurs[k].x - x) * (secteurs[k].x - x) + (secteurs[k].z - z) * (secteurs[k].z - z); if (d < best) { best = d; b = int(k); } }
    carte[size_t(j) * n + i] = uint8_t(b); ++secteurs[size_t(b)].cellules; }
  for (auto& s : S) { const int k = secteurDe(s.c.x, s.c.z); if (k >= 0 && s.c.role != Role::Pont) secteurs[size_t(k)].pvDepart += s.pv; }
  voisins.resize(secteurs.size()); const auto lier = [&](int a, int b) { if (a == b) return; for (auto [p, q] : {std::pair{a, b}, std::pair{b, a}}) { auto& v = voisins[size_t(p)]; if (std::find(v.begin(), v.end(), q) == v.end()) v.push_back(q); } };
  for (int j = 0; j < n; ++j) for (int i = 0; i < n; ++i) { const int a = carte[size_t(j) * n + i]; if (i + 1 < n) lier(a, carte[size_t(j) * n + i + 1]); if (j + 1 < n) lier(a, carte[size_t(j + 1) * n + i]); } for (auto& v : voisins) std::sort(v.begin(), v.end());
  for (size_t i = 0; i < S.size(); ++i) if (S[i].c.role == Role::Pont) { Chantier c; c.structure = int(i); for (auto& e : m.aretes) if (e.pont == int(i)) { c.rives.push_back(e.a); c.rives.push_back(e.b); } if (!c.rives.empty()) ponts.push_back(c); }
  for (auto& q : m.noeuds) noeudSecteur_.push_back(secteurDe(q.x, q.z));
  pistes.resize(nf); traites.assign(nf * nf, 0); violation_.assign(nf * nf, 0.f); avaitSource_.assign(nf, 0); effectif_.assign(secteurs.size() * nf, 0); tireA_.assign(nf, 0);
  for (auto& f : m.factions) arsenal.push_back(f.c.frappes);
  for (auto& s : S) if (s.c.faction >= 0 && s.etat < 2 && s.c.role == Role::QG) avaitSource_[size_t(s.c.faction)] = 1;
  for (auto& t : m.D.scenario.traites) fixer(t.a, t.b, t.type, true);
  infrastructures(); presence(); ravitaillement();
  const SectorRules R = regles(m.D.reglages.strategie); for (size_t k = 0; k < secteurs.size(); ++k) { StrategicSector& s = secteurs[k].s; s.id = uint32_t(k); if (s.owner_faction != NO_OWNER) s.morale = moraleTarget(s, m.factions[s.owner_faction].moral, 0, R); s.insurgency_risk = s.morale < R.insurgency; }
  batirHierarchie();
}

int Strategie::secteurDe(double x, double z) const { const int c = m_.celluleIndex(x, z); return c < 0 ? -1 : int(carte[size_t(c)]); }
const DoctrineCfg& Strategie::doctrine(int f) const { static const DoctrineCfg AUCUNE; if (f >= 0) for (auto& d : m_.D.reglages.strategie.doctrines) if (d.id == m_.factions[size_t(f)].c.doctrineStrategique) return d; return AUCUNE; }
void Strategie::evenement(const std::string& corps) { m_.emettre("{\"type\":" + corps + "}"); }
float Strategie::production(const Structure& s) const { const Secteur* q = secteur(s.c.x, s.c.z); return (q ? wr::strat::production(q->s, regles(m_.D.reglages.strategie)) : 1.f) * doctrine(s.c.faction).production; }
float Strategie::plafondMoral(const Unite& u) const {   // la garnison d'un secteur ; partout, une division mal ravitaillée décroche plus tôt
  const Secteur* q = secteur(u.x, u.z); return std::min(m_.divisions ? morale_cap(m_.divisions->ravitaillement(u)) : 1.f, q && int(q->s.owner_faction) == u.faction ? garrisonMorale(q->s, regles(m_.D.reglages.strategie)) : 1.f) * (hierarchie.rebelling(uint16_t(u.faction)) ? 0.8f : 1.f);   // un clan qui bascule se bat à contrecœur
}
float Strategie::moralMondial() const { double v = 0, n = 0; for (auto& q : secteurs) if (q.s.owner_faction != NO_OWNER) { v += double(q.s.morale) * q.cellules; n += q.cellules; } return n > 0 ? float(v / n) : 1.f; }

// ---- cadence
void Strategie::tick() {
  const uint64_t t = m_.ticks; for (size_t k = 0; k < frappes.size();) if (frappes[k].arrivee <= t) { const Frappe f = frappes[k]; frappes.erase(frappes.begin() + long(k)); impact(f); } else ++k;
  const bool c3 = t % CADENCE3 == 0, c4 = t % CADENCE4 == 0; if (!c3 && !c4 && !aRefaire_) return;
  const auto t0 = std::chrono::steady_clock::now();                // mesure seulement : rien n'en dépend
  if (aRefaire_) { infrastructures(); ravitaillement(); aRefaire_ = false; }
  if (c3) { construire(CADENCE3 * TICK * m_.echelle); presence(); detecter(); transmettre(); patrouiller(); neutralite(float(CADENCE3 * TICK)); }
  if (c4) { const double h = CADENCE4 * TICK * m_.echelle / 3600; infrastructures(); ravitaillement(); subirRetombees(h); reparer(h); moral(h); suivreHierarchie(h); decider(); sapeurs(); }
  coutUs = std::max(coutUs * 0.95, std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count());
}

// ---- couche 4 : provinces et logistique
void Strategie::infrastructures() {
  std::vector<double> pv(secteurs.size(), 0.0);
  for (auto& q : secteurs) { const int f = q.ancre < 0 ? -1 : m_.structures[size_t(q.ancre)].c.faction; const uint8_t p = f < 0 ? NO_OWNER : uint8_t(f);
    if (q.s.owner_faction != p && m_.ticks > 0) { q.s.morale = std::min(q.s.morale, m_.D.reglages.strategie.moralCapture); if (p != NO_OWNER) evenement("\"secteur_pris\",\"secteur\":" + T(int(&q - secteurs.data())) + ",\"par\":" + T(f)); } q.s.owner_faction = p; q.s.infra_mask = 0; }
  for (auto& s : m_.structures) { const int k = secteurDe(s.c.x, s.c.z); if (k < 0 || s.c.role == Role::Pont) continue; Secteur& q = secteurs[size_t(k)]; pv[size_t(k)] += s.pv; if (s.etat < 2 && s.c.faction == int(q.s.owner_faction)) q.s.infra_mask |= infra(s.c.role); }
  for (size_t k = 0; k < secteurs.size(); ++k) secteurs[k].s.damage_ratio = secteurs[k].pvDepart > 0 ? u01(float(1 - pv[k] / secteurs[k].pvDepart)) : 0.f;
}
bool Strategie::peutPasser(int f, int p) const { return f < 0 || p < 0 || p >= int(nf) || allies(f, p) || m_.guerre[size_t(f) * nf + size_t(p)] || a(p, f, Transit); }
bool Strategie::noeudInterdit(int f, int n) const {
  const int k = size_t(n) < noeudSecteur_.size() ? noeudSecteur_[size_t(n)] : -1; if (k < 0) return false; const uint8_t p = secteurs[size_t(k)].s.owner_faction; if (p == NO_OWNER) return false;
  return m_.guerre[size_t(f) * nf + p] != 0 || !peutPasser(f, p);
}
void Strategie::ravitaillement() {   // de proche en proche sur les routes intactes, depuis le QG, un port ou un aérodrome ; les alliés partagent leurs sources
  const size_t N = m_.noeuds.size(); std::vector<std::vector<int>> adj(N); for (auto& e : m_.aretes) if (!e.coupee) { adj[size_t(e.a)].push_back(e.b); adj[size_t(e.b)].push_back(e.a); }
  std::vector<float> stock(secteurs.size(), -1.f); std::vector<char> avant(secteurs.size());
  for (size_t k = 0; k < secteurs.size(); ++k) { avant[k] = secteurs[k].relie; secteurs[k].relie = secteurs[k].source = false; }
  for (auto& s : m_.structures) if (stocke(s.c.role)) { const int k = secteurDe(s.c.x, s.c.z); if (k >= 0 && s.c.faction == int(secteurs[size_t(k)].s.owner_faction)) stock[size_t(k)] = std::max(stock[size_t(k)], 0.f) + (s.etat < 2 ? s.stock[Munitions] : 0.f); }
  std::vector<char> aSource(nf, 0); desservi_.assign(nf * N, 0);
  for (size_t f = 0; f < nf; ++f) {
    std::vector<char> vu(N, 0); std::vector<int> file;
    for (auto& s : m_.structures) { if (s.etat == 2 || s.c.faction < 0 || !allies(int(f), s.c.faction) || (s.c.role != Role::QG && s.c.role != Role::BaseNavale && s.c.role != Role::Aerodrome)) continue; aSource[f] = 1;
      const int k = secteurDe(s.c.x, s.c.z), n = m_.noeudProche(s.c.x, s.c.z); if (k >= 0 && secteurs[size_t(k)].s.owner_faction == f) secteurs[size_t(k)].source = secteurs[size_t(k)].relie = true; if (n >= 0 && !vu[size_t(n)]) { vu[size_t(n)] = 1; file.push_back(n); } }
    for (size_t i = 0; i < file.size(); ++i) for (int v : adj[size_t(file[i])]) if (!vu[size_t(v)] && !noeudInterdit(int(f), v)) { vu[size_t(v)] = 1; file.push_back(v); }
    std::copy(vu.begin(), vu.end(), desservi_.begin() + long(f * N));
    for (auto& q : secteurs) if (q.s.owner_faction == f) { const int n = m_.noeudProche(q.x, q.z); q.relie |= n >= 0 && vu[size_t(n)]; }
  }
  for (size_t k = 0; k < secteurs.size(); ++k) { Secteur& q = secteurs[k]; const uint8_t p = q.s.owner_faction; if (p == NO_OWNER) { q.relie = true; q.s.supply_level = 1; continue; }
    const float r = stock[k] < 0 ? -1.f : u01(stock[k] / m_.D.reglages.strategie.stockPlein);
    if (!aSource[p] && !avaitSource_[p]) { q.relie = true; q.s.supply_level = r < 0 ? 1.f : r; continue; }   // un combat isolé, sans arrière au scénario : chacun vit sur son stock
    q.s.supply_level = q.relie ? (r < 0 ? 1.f : 0.6f + 0.4f * r) : 0.4f * std::max(0.f, r);
    if (m_.ticks > 0 && bool(avant[k]) != q.relie) evenement(std::string(q.relie ? "\"secteur_relie\"" : "\"secteur_coupe\"") + ",\"secteur\":" + T(int(k)) + ",\"faction\":" + T(int(p))); }
}
void Strategie::reparer(double h) {
  const ReglagesStrategie& R = m_.D.reglages.strategie; const size_t N = m_.noeuds.size(); const int fj = m_.D.scenario.factionJoueur;
  for (auto& c : ponts) {
    Structure& s = m_.structures[size_t(c.structure)]; if (s.etat == 0) { c.faction = -1; c.arret = Arret::Aucun; continue; }
    const auto menace = [&](int f) { for (auto& u : m_.unites) { if (!vivant(u) || !m_.guerre[size_t(f) * nf + size_t(u.faction)]) continue; double l, p; Monde::versLocal(s, u.x, u.z, l, p); if (dhypot(std::max(0.0, std::fabs(l) - s.c.l * 0.5), std::max(0.0, std::fabs(p) - s.c.p * 0.5)) < R.pontSecurite) return true; } return false; };
    const int k = secteurDe(s.c.x, s.c.z), chez = k < 0 || secteurs[size_t(k)].s.owner_faction == NO_OWNER ? -1 : int(secteurs[size_t(k)].s.owner_faction), avant = c.faction; int par = -1; Arret a = Arret::Rive;   // celui qui a commencé, sinon celui du secteur, sinon le premier
    for (int e = -2; e < int(nf) && par < 0; ++e) { const int f = e == -2 ? avant : e == -1 ? chez : e; if (f < 0) continue; bool rive = false; for (int n : c.rives) rive |= desservi_[size_t(f) * N + size_t(n)] != 0; if (!rive) continue;
      if (c.interdit && allies(f, fj)) a = std::max(a, Arret::Interdit); else if (menace(f)) a = std::max(a, Arret::Ennemi); else {
        // 60 % de la solidité en pont_heures ; le matériel suit l'avancement
        const double L = std::max(0.1, double(s.c.p) / 100), part = std::min(0.6 * h / (std::max(0.01, double(R.pontHeures)) * L), 1 - double(s.pv) / s.pvMax);
        if (!payer(f, part * R.pontBiens * L)) { a = std::max(a, Arret::Materiel); continue; }
        par = f; s.pv = std::min(s.pvMax, s.pv + float(part) * s.pvMax); } }
    c.faction = par; c.arret = par < 0 ? a : Arret::Aucun; if (par < 0) continue;
    const std::string id = ",\"structure\":" + T(c.structure) + ",\"par\":" + T(par); if (par != avant) evenement("\"pont_chantier\"" + id);
    if (s.etat == 2 && s.pv >= s.pvMax * 0.6f) { m_.rouvrirPont(c.structure); evenement("\"pont_repare\"" + id); }
    if (s.pv >= s.pvMax * 0.9999f) { s.pv = s.pvMax; s.etat = 0; c.faction = -1; }
  }
}
void Strategie::moral(double h) {
  const SectorRules R = regles(m_.D.reglages.strategie); tension = std::max(0.f, tension - m_.D.reglages.strategie.tensionBaisse * float(h));
  for (size_t k = 0; k < secteurs.size(); ++k) { Secteur& q = secteurs[k]; const uint8_t p = q.s.owner_faction; if (p == NO_OWNER) continue;
    const bool risque = q.s.insurgency_risk; updateMorale(q.s, moraleTarget(q.s, m_.factions[p].moral, q.hostiles ? float(q.hostiles) / float(q.hostiles + q.amis) : 0.f, R), float(h), R);
    if (!q.s.insurgency_risk) continue; if (!risque) evenement("\"secteur_instable\",\"secteur\":" + T(int(k)) + ",\"faction\":" + T(int(p)));
    if (m_.rng.unif() >= (R.insurgency - q.s.morale) * 0.1f * float(h)) continue;   // à moral nul : une chance sur trente par heure
    std::vector<int> z; for (size_t s = 0; s < m_.structures.size(); ++s) { const Structure& t = m_.structures[s]; if (t.c.role == Role::Residentiel && t.c.faction == int(p) && secteurDe(t.c.x, t.c.z) == int(k)) z.push_back(int(s)); } m_.soulever(int(p), z); }
}
void Strategie::detruite(int si) {
  const Structure& s = m_.structures[size_t(si)]; const ReglagesStrategie& q = m_.D.reglages.strategie; const bool grave = infra(s.c.role) || s.c.role == Role::Pont; const SectorRules R = regles(q); aRefaire_ |= grave; const int k = secteurDe(s.c.x, s.c.z);
  if (k >= 0) { Secteur& c = secteurs[size_t(k)]; const int p = c.s.owner_faction == NO_OWNER ? -1 : int(c.s.owner_faction); shock(c.s, (grave ? q.chocInfra : q.chocLogement) / doctrine(p).resistance, R); }
  if (s.provisoire) { evenement("\"provisoire\",\"etat\":\"detruit\",\"par\":-1"); retirer(si); return; }
  if (stocke(s.c.role)) evenement("\"depot_detruit\",\"structure\":" + T(si) + ",\"faction\":" + T(s.c.faction));
}
void Strategie::bombarde(double x, double z, float r) {
  const int k = secteurDe(x, z); if (k < 0) return; StrategicSector& s = secteurs[size_t(k)].s; shock(s, m_.D.reglages.strategie.chocObus * std::min(4.f, r / 5) / doctrine(s.owner_faction == NO_OWNER ? -1 : int(s.owner_faction)).resistance, regles(m_.D.reglages.strategie));
}

// ---- couche 3 : présence, contacts, coalitions sur le terrain
void Strategie::presence() {
  std::fill(effectif_.begin(), effectif_.end(), 0);
  for (auto& u : m_.unites) { if (!vivant(u) || (u.humain && m_.statut != Statut::Commandant && m_.suspicion < 1)) continue; const int k = secteurDe(u.x, u.z); if (k >= 0) ++effectif_[size_t(k) * nf + size_t(u.faction)]; }
  for (size_t k = 0; k < secteurs.size(); ++k) { Secteur& q = secteurs[k]; q.amis = q.hostiles = 0; const uint8_t p = q.s.owner_faction; if (p != NO_OWNER) for (size_t f = 0; f < nf; ++f) { const int n = effectif_[k * nf + f]; if (allies(p, int(f))) q.amis += n; else if (m_.guerre[p * nf + f]) q.hostiles += n; } q.s.is_contested = q.hostiles > 0; }
}
bool Strategie::masque(double x0, double y0, double z0, double x1, double y1, double z1) const {   // relief seulement : un radar de campagne est sur un point haut dégagé (DÉCLARÉ)
  const int n = std::max(1, int(dhypot(x1 - x0, z1 - z0) / 32)); for (int i = 1; i < n; ++i) { const double k = double(i) / n; if (m_.hauteur(x0 + (x1 - x0) * k, z0 + (z1 - z0) * k) > y0 + (y1 - y0) * k) return true; } return false;
}
void Strategie::detecter() {
  const ReglagesStrategie& q = m_.D.reglages.strategie; const auto& U = m_.unites; const double vue = m_.porteeVue(); struct Echo { double x, z; int faction; DetectionState etat; }; struct Antenne { double x, y, z, portee; };
  for (size_t f = 0; f < nf; ++f) {
    std::vector<char> vu(U.size(), 0); std::vector<const Unite*> yeux; std::vector<Antenne> radars;
    for (auto& u : U) if (vivant(u) && allies(int(f), u.faction)) { if (u.macro || !m_.ia || size_t(u.id) >= m_.ia->C.S.size()) { yeux.push_back(&u); if (!m_.ia && u.cible >= 0) vu[size_t(u.cible)] = 1; } else for (auto& c : m_.ia->C.S[size_t(u.id)].contacts) if (c.cible >= 0 && size_t(c.cible) < U.size() && c.visible && c.confirme) vu[size_t(c.cible)] = 1; }
    for (auto& s : m_.structures) if (s.etat < 2 && s.c.faction >= 0 && allies(int(f), s.c.faction) && (s.c.role == Role::Radar || s.c.role == Role::Radio)) radars.push_back({s.c.x, s.y + s.c.h + 2, s.c.z, (s.c.role == Role::Radar ? q.radar : q.radio) * doctrine(s.c.faction).radar});
    const auto radar = [&](double x, double y, double z, const ContactSignature& c, DetectionState& e) { for (auto& r : radars) { const float d = float(dhypot(x - r.x, z - r.z)); if (detect(c, 1e9f, 0, false, d, float(r.portee)) == DetectionState::RadarBlip && !masque(r.x, r.y, r.z, x, y + 1.5, z)) { e = DetectionState::RadarBlip; return; } } };
    std::vector<Echo> E;
    for (auto& u : U) { if (!vivant(u) || allies(int(f), u.faction) || (u.humain && m_.statut != Statut::Commandant && m_.suspicion < 1)) continue;
      ContactSignature c; c.radar_range_km = q.signaturePieton * (u.vx * u.vx + u.vz * u.vz > 0.25f || u.macro ? 1.f : 0.5f); c.visual_range_m = float(vue) * (u.couvert ? 0.5f : 1.f); c.state = vu[size_t(u.id)] ? DetectionState::Identified : DetectionState::Unseen;
      if (c.state == DetectionState::Unseen && u.macro) for (const Unite* y : yeux) if (detect(c, float(dhypot(u.x - y->x, u.z - y->z)), float(vue), true, 1e9f, 0) == DetectionState::Identified) { c.state = DetectionState::Identified; break; }   // SimLOD : à portée, sans lancer de rayon
      if (c.state == DetectionState::Unseen) radar(u.x, u.y, u.z, c, c.state); if (c.state != DetectionState::Unseen) E.push_back({u.x, u.z, u.faction, c.state}); }
    for (auto& v : m_.convois) { if (v.etat == 1 || v.etat == 2 || allies(int(f), v.faction)) continue; ContactSignature c; c.radar_range_km = q.signatureConvoi; c.visual_range_m = float(vue) * q.vueConvoi; c.noise_level = 1; const double y = m_.hauteur(v.x, v.z);
      for (auto& u : U) { if (!vivant(u) || !allies(int(f), u.faction)) continue; const float d = float(dhypot(u.x - v.x, u.z - v.z)); if (d > c.visual_range_m) continue; float t; int b; const float dx = float(v.x - u.x), dy = float(y - u.y), dz = float(v.z - u.z), l = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (u.macro || !m_.physique || l < 1 || !m_.physique->raycast(float(u.x), float(u.y + 1.6), float(u.z), dx, dy, dz, l, t, b)) { c.state = DetectionState::Identified; break; } }
      if (c.state == DetectionState::Unseen) radar(v.x, y, v.z, c, c.state); if (c.state != DetectionState::Unseen) E.push_back({v.x, v.z, v.faction, c.state}); }
    std::vector<Piste> N;                                              // regrouper : au radar, deux camps mêlés ne font qu'un point
    for (auto& e : E) { Piste* p = nullptr; for (auto& g : N) if (g.etat == e.etat && (e.etat == DetectionState::RadarBlip || g.faction == e.faction) && dhypot(g.x / g.nb - e.x, g.z / g.nb - e.z) < GROUPE) { p = &g; break; }
      if (!p) { N.push_back({}); p = &N.back(); p->etat = e.etat; p->faction = e.etat == DetectionState::Identified ? e.faction : -1; } p->x += e.x; p->z += e.z; ++p->nb; }
    std::vector<Piste>& P = pistes[f]; std::vector<char> pris(P.size(), 0);
    for (int passe = 0; passe < 2; ++passe) for (auto& g : N) {        // les contacts vus choisissent leur ancienne piste d'abord
      if ((g.etat == DetectionState::Identified) != (passe == 0)) continue; g.x /= g.nb; g.z /= g.nb; g.rayon = g.etat == DetectionState::Identified ? 2.f : q.erreurRadar; if (g.etat == DetectionState::RadarBlip) g.nb = 0;
      int k = -1; double best = SUIVI; for (size_t i = 0; i < P.size(); ++i) { const double d = dhypot(P[i].x - g.x, P[i].z - g.z) - P[i].rayon * 0.5; if (!pris[i] && d < best && (g.faction < 0 || P[i].faction < 0 || P[i].faction == g.faction)) { best = d; k = int(i); } }
      if (k < 0) { g.id = prochaine_++; continue; } pris[size_t(k)] = 1; g.id = P[size_t(k)].id; g.transmise = P[size_t(k)].transmise;
      if (g.etat == DetectionState::RadarBlip && P[size_t(k)].etat == DetectionState::Identified) { g.etat = DetectionState::Identified; g.faction = P[size_t(k)].faction; g.nb = P[size_t(k)].nb; } }   // vu puis suivi au radar : on sait encore qui c'est
    for (size_t i = 0; i < P.size(); ++i) if (!pris[i] && (P[i].age += float(CADENCE3 * TICK)) <= q.pisteDuree) { P[i].rayon += float(2.5 * CADENCE3 * TICK); N.push_back(P[i]); }   // perdu : on n'en garde qu'une croyance de plus en plus vague
    P.swap(N);
  }
}
void Strategie::transmettre() {
  if (m_.mode == Mode::Strategique) return; const int fj = m_.D.scenario.factionJoueur;
  for (size_t f = 0; f < nf; ++f) for (auto& p : pistes[f]) { if (p.transmise || p.age > 0) continue;
    if (p.etat == DetectionState::RadarBlip) { if (m_.ia && m_.ia->renseigner(int(f), p.x, p.z, p.rayon, m_.D.reglages.strategie.alerteAlliee)) p.transmise = true; if (!p.transmise) continue; if (int(f) == fj && m_.ticks - derniereAlerte_ > 400) { derniereAlerte_ = m_.ticks; evenement("\"radio\",\"nature\":\"echo\",\"de\":" + T(fj) + ",\"x\":" + T(p.x - m_.origineX) + ",\"z\":" + T(p.z - m_.origineZ)); } continue; }
    p.transmise = true; if (int(f) != fj || p.faction < 0 || !m_.guerre[f * nf + size_t(p.faction)] || m_.ticks - derniereAlerte_ < 400) continue;   // un allié voit l'ennemi, pas nous : il prévient
    double nous = 1e30, eux = 1e30; int qui = -1; for (auto& u : m_.unites) if (vivant(u) && allies(fj, u.faction)) { const double d = dhypot(u.x - p.x, u.z - p.z); if (u.faction == fj) nous = std::min(nous, d); else if (d < eux) { eux = d; qui = u.faction; } }
    if (qui >= 0 && eux < 300 && nous > eux + 50) { derniereAlerte_ = m_.ticks; evenement("\"radio\",\"nature\":\"contact\",\"de\":" + T(qui) + ",\"nb\":" + T(p.nb) + ",\"x\":" + T(p.x - m_.origineX) + ",\"z\":" + T(p.z - m_.origineZ)); } }
}
void Strategie::patrouiller() {   // un allié envoie une escouade dans le secteur attaqué ; elle rentre quand c'est fini, ou si l'alliance tombe
  const auto diriger = [&](const Patrouille& p, double x, double z) { for (auto& u : m_.unites) if (u.faction == p.faction && u.escouade == p.escouade && !u.humain) { u.objX = x; u.objZ = z; } };
  for (size_t k = 0; k < patrouilles_.size();) { const Patrouille& p = patrouilles_[k]; const Secteur& q = secteurs[size_t(p.secteur)]; const bool reste = q.s.owner_faction != NO_OWNER && allies(p.faction, q.s.owner_faction) && q.s.is_contested; if (reste) { ++k; continue; } diriger(p, p.avX, p.avZ); patrouilles_.erase(patrouilles_.begin() + long(k)); }
  for (size_t k = 0; k < secteurs.size(); ++k) { const Secteur& q = secteurs[k]; if (!q.s.is_contested || q.s.owner_faction == NO_OWNER) continue; const int p = q.s.owner_faction; bool deja = false; for (auto& r : patrouilles_) deja |= r.secteur == int(k); if (deja) continue;
    const Unite* best = nullptr; double bd = m_.D.reglages.strategie.patrouilleRayon;
    for (auto& u : m_.unites) { if (!vivant(u) || u.humain || u.escouade < 0 || u.faction == p || u.faction == m_.D.scenario.factionJoueur || !allies(p, u.faction) || u.suppression > 0.1f) continue; const double d = dhypot(u.x - q.x, u.z - q.z); if (d >= bd) continue;
      const Secteur* chezLui = secteur(u.x, u.z); bool prise = chezLui && chezLui->s.is_contested; for (auto& r : patrouilles_) prise |= r.faction == u.faction && r.escouade == u.escouade; if (!prise) { bd = d; best = &u; } }
    if (!best) continue; const Patrouille r{best->faction, best->escouade, int(k), best->objX, best->objZ}; patrouilles_.push_back(r); diriger(r, q.x, q.z + 8);
    evenement("\"radio\",\"nature\":\"patrouille\",\"de\":" + T(r.faction) + ",\"secteur\":" + T(int(k)) + ",\"x\":" + T(q.x - m_.origineX) + ",\"z\":" + T(q.z - m_.origineZ)); }
}
void Strategie::neutralite(float dt) {
  if (m_.mode == Mode::Strategique) return;
  for (size_t f = 0; f < nf; ++f) for (size_t p = 0; p < nf; ++p) { if (f == p) continue; int n = 0, ou = -1; if (!peutPasser(int(f), int(p))) for (size_t k = 0; k < secteurs.size(); ++k) if (secteurs[k].s.owner_faction == p && effectif_[k * nf + f]) { n += effectif_[k * nf + f]; ou = int(k); }
    float& v = violation_[f * nf + p]; if (!n) { v = std::max(0.f, v - dt * 0.5f); continue; } const bool premier = v <= 0; v += dt;
    if (premier) evenement("\"neutralite\",\"nature\":\"sommation\",\"par\":" + T(int(f)) + ",\"chez\":" + T(int(p)) + ",\"secteur\":" + T(ou));
    if (v < m_.D.reglages.strategie.violationDelai) continue; v = 0.01f;   // sommation ignorée : la relation se dégrade, l'appui est perdu ; au bout, la guerre
    float& r = m_.relations[p * nf + f]; r = std::max(-100.f, r - 20); tension = std::min(100.f, tension + 2); fixer(int(p), int(f), Alliance | Transit, false); evenement("\"neutralite\",\"nature\":\"rupture\",\"par\":" + T(int(f)) + ",\"chez\":" + T(int(p)) + ",\"secteur\":" + T(ou));
    if (r < -60 && !m_.guerre[p * nf + f]) { m_.guerre[p * nf + f] = m_.guerre[f * nf + p] = 1; evenement("\"guerre\",\"agresseur\":" + T(int(f)) + ",\"cible\":" + T(int(p)) + ",\"rapport\":0"); guerreDeclaree(int(f), int(p)); m_.ralentir("neutralité violée"); } }
}

// ---- coalitions
void Strategie::fixer(int de, int vers, uint8_t t, bool actif) {
  if (de < 0 || vers < 0 || de == vers || size_t(de) >= nf || size_t(vers) >= nf) return; const auto mettre = [&](int p, int q, uint8_t b) { uint8_t& v = traites[size_t(p) * nf + size_t(q)]; v = actif ? uint8_t(v | b) : uint8_t(v & ~b); };
  mettre(de, vers, t); if (t & (Alliance | Transit)) mettre(vers, de, uint8_t(t & (Alliance | Transit))); aRefaire_ = true;
}
bool Strategie::traiter(int de, int vers, uint8_t t, bool actif, std::string& refus) {
  if (de < 0 || vers < 0 || de == vers || size_t(de) >= nf || size_t(vers) >= nf || (t != Alliance && t != Transit && t != Embargo)) { refus = "traité inconnu"; return false; }
  const bool guerre = m_.guerre[size_t(de) * nf + size_t(vers)]; const float r = m_.relations[size_t(vers) * nf + size_t(de)];   // ce que l'autre pense de nous
  if (actif && t != Embargo) { if (guerre) { refus = "vous êtes en guerre"; return false; } if (a(vers, de, Embargo) || a(de, vers, Embargo)) { refus = "un embargo est en place"; return false; }
    if (r < (t == Alliance ? 40.f : 10.f)) { refus = t == Alliance ? "la relation est trop faible pour une alliance (40)" : "la relation est trop faible pour un droit de passage (10)"; return false; } }
  if (a(de, vers, TreatyFlags(t)) == actif) return true; fixer(de, vers, t, actif); if (t == Embargo && actif) { fixer(de, vers, Alliance | Transit, false); m_.relations[size_t(vers) * nf + size_t(de)] = std::max(-100.f, r - 15); } else if (t == Alliance && !actif) m_.relations[size_t(vers) * nf + size_t(de)] = std::max(-100.f, r - 20);
  evenement("\"coalition\",\"nature\":" + T(int(t)) + ",\"de\":" + T(de) + ",\"vers\":" + T(vers) + ",\"actif\":" + (actif ? "true" : "false")); return true;
}
float Strategie::embargo(int f) const { if (nf < 2) return 0; int n = 0; for (size_t p = 0; p < nf; ++p) n += a(int(p), f, Embargo); return float(n) / float(nf - 1); }
void Strategie::guerreDeclaree(int agresseur, int cible) {   // les alliés de la victime la suivent s'ils ont plus d'audace que de prudence ; les autres jugent l'agresseur
  tension = std::min(100.f, tension + m_.D.reglages.strategie.tensionGuerre); fixer(agresseur, cible, Alliance | Transit, false);
  for (size_t p = 0; p < nf; ++p) { if (int(p) == agresseur || int(p) == cible || !allies(int(p), cible)) continue; const Faction& f = m_.factions[p]; float& r = m_.relations[p * nf + size_t(agresseur)]; r = std::max(-100.f, r - 40);
    if (m_.guerre[p * nf + size_t(agresseur)] || allies(int(p), agresseur) || !f.c.ia || int(p) == m_.D.scenario.factionJoueur || f.c.agressivite <= f.c.prudence) continue;
    m_.guerre[p * nf + size_t(agresseur)] = m_.guerre[size_t(agresseur) * nf + p] = 1; evenement("\"guerre\",\"agresseur\":" + T(int(p)) + ",\"cible\":" + T(agresseur) + ",\"rapport\":0,\"alliance\":true"); }
}
void Strategie::diplomatie() {   // une fois par jour de jeu, entre IA : un ennemi commun et une bonne relation font une alliance ; elle tombe quand la relation tombe
  const int fj = m_.D.scenario.factionJoueur; std::string refus;
  for (size_t p = 0; p < nf; ++p) for (size_t q = 0; q < nf; ++q) { if (p == q) continue; const float r = m_.relations[p * nf + q]; const bool guerre = m_.guerre[p * nf + q];
    if (guerre) { fixer(int(p), int(q), Alliance | Transit, false); continue; } if (p < q && a(int(p), int(q), Alliance) && std::min(r, m_.relations[q * nf + p]) < 10) traiter(int(p), int(q), Alliance, false, refus);
    if (int(p) == fj || !m_.factions[p].c.ia) continue; if (!a(int(p), int(q), Embargo) && r < -70) traiter(int(p), int(q), Embargo, true, refus); else if (a(int(p), int(q), Embargo) && r > -30) traiter(int(p), int(q), Embargo, false, refus);
    if (p > q || int(q) == fj || a(int(p), int(q), Alliance) || std::min(r, m_.relations[q * nf + p]) < 60) continue; bool commun = false; for (size_t e = 0; e < nf; ++e) commun |= m_.guerre[p * nf + e] && m_.guerre[q * nf + e]; if (commun) traiter(int(p), int(q), Alliance, true, refus); }
}

// ---- escalade
bool Strategie::frapper(int f, StrikeKind type, double x, double z, bool represailles, std::string& refus) {
  const int t = int(type), k = secteurDe(x, z); if (f < 0 || size_t(f) >= nf || t < 0 || t > 2 || k < 0) { refus = "frappe impossible à cet endroit"; return false; } if (arsenal[size_t(f)][size_t(t)] <= 0) { refus = "aucune munition de ce type"; return false; }
  Structure* source = nullptr; for (auto& s : m_.structures) { if (s.etat == 2 || s.c.faction != f || source) continue; const Secteur* q = secteur(s.c.x, s.c.z);
    if (type == StrikeKind::Artillery ? stocke(s.c.role) && s.stock[Munitions] >= 200 && dhypot(s.c.x - x, s.c.z - z) < PORTEE_ARTILLERIE : (s.c.role == Role::Aerodrome || s.c.role == Role::BaseNavale) && q && q->s.supply_level > 0.2f) source = &s; }
  if (!source) { refus = type == StrikeKind::Artillery ? "aucune batterie approvisionnée à moins de 1,5 km" : "il faut un aérodrome ou une base navale ravitaillés"; return false; }
  if (type == StrikeKind::Artillery) source->stock[Munitions] -= 200; --arsenal[size_t(f)][size_t(t)]; const uint8_t p = secteurs[size_t(k)].s.owner_faction; const int retard = represailles ? 600 : 0; tireA_[size_t(f)] = m_.ticks;
  frappes.push_back({type, f, p == NO_OWNER ? -1 : int(p), x, z, m_.ticks + uint64_t(VOL[t] + retard), represailles, {}}); { TargetedBombardment& b = frappes.back().b; b.source_unit_id = uint32_t(source - m_.structures.data()); b.target_sector = uint32_t(k); b.target_x = float(x); b.target_z = float(z); b.impact_eta_s = float((VOL[t] + retard) * TICK); b.blast_radius_m = t == 0 ? 25.f : t == 1 ? 28.f : 60.f; b.morale_shock = t == 0 ? 0.25f : t == 1 ? 0.35f : 0.6f; } evenement("\"frappe\",\"etat\":\"tir\",\"nature\":" + T(t) + ",\"faction\":" + T(f) + ",\"secteur\":" + T(k) + ",\"represailles\":" + (represailles ? "true" : "false")); return true;
}
void Strategie::impact(const Frappe& f) {
  const int t = int(f.type), k = secteurDe(f.x, f.z); const float ecart = (t == 0 ? 25.f : 6.f) * doctrine(f.faction).dispersion; Arme a; a.explosif = true; a.rayonExplosion = t == 0 ? 9.f : t == 1 ? 28.f : 60.f; a.degats = t == 0 ? 130.f : t == 1 ? 400.f : 800.f; a.impulsion = t == 0 ? 2500.f : t == 1 ? 120000.f : 400000.f;   // DÉCLARÉS
  const float moralAvant = k < 0 ? 0 : secteurs[size_t(k)].s.morale; enFrappe = true; civilesDetruites = -1; for (int n = t == 0 ? 6 : 1; n > 0; --n) { const double x = f.x + m_.rng.gauss() * ecart, z = f.z + m_.rng.gauss() * ecart; m_.explosion(x, m_.hauteur(x, z) + 0.5, z, a, f.faction, -1); } enFrappe = false; m_.services(); if (k >= 0) secteurs[size_t(k)].s.morale = std::min(secteurs[size_t(k)].s.morale, std::max(0.f, moralAvant - f.b.morale_shock)); if (m_.ia) m_.ia->choc(f.x, f.z, f.b.blast_radius_m * 5, 0.7f);
  tension = std::min(100.f, tension + TENSION[t]); const SectorRules R = regles(m_.D.reglages.strategie); for (auto& q : secteurs) if (MONDE[t] > 0) shock(q.s, MONDE[t] / doctrine(q.s.owner_faction == NO_OWNER ? -1 : int(q.s.owner_faction)).resistance, R);
  for (size_t p = 0; p < nf; ++p) if (int(p) != f.faction && !(t == 0 && allies(int(p), f.faction))) { float& r = m_.relations[p * nf + size_t(f.faction)]; r = std::max(-100.f, r - OPINION[t]); }
  evenement("\"frappe\",\"etat\":\"impact\",\"nature\":" + T(t) + ",\"faction\":" + T(f.faction) + ",\"secteur\":" + T(k) + ",\"tension\":" + T(double(tension)) + ",\"x\":" + T(f.x - m_.origineX) + ",\"z\":" + T(f.z - m_.origineZ) + ",\"represailles\":" + (f.represailles ? "true" : "false"));
  if (civilesDetruites >= 0) m_.crimeDeGuerre(f.faction, civilesDetruites);
  if (t == 2) { retombees.push_back({f.x, f.z, m_.D.reglages.strategie.retombeeRayon, m_.D.reglages.strategie.retombeeHeures}); m_.factions[size_t(f.faction)].sanctions = 1; std::string refus;   // les alliances se rompent, le monde ne commerce plus avec lui
    for (size_t p = 0; p < nf; ++p) if (int(p) != f.faction) { if (allies(int(p), f.faction)) traiter(int(p), f.faction, Alliance, false, refus); if (int(p) != m_.D.scenario.factionJoueur) traiter(int(p), f.faction, Embargo, true, refus); } }
  if (t > 0) m_.ralentir(t == 1 ? "missile de croisière" : "frappe CBRN"); aRefaire_ = true;
  const int c = f.cible; if (c < 0 || c == f.faction) return; const size_t C = size_t(c), F = size_t(f.faction);
  if (!m_.guerre[C * nf + F]) { m_.guerre[C * nf + F] = m_.guerre[F * nf + C] = 1; evenement("\"guerre\",\"agresseur\":" + T(f.faction) + ",\"cible\":" + T(c) + ",\"rapport\":0"); guerreDeclaree(f.faction, c); }
  if (c == m_.D.scenario.factionJoueur || !m_.factions[C].c.ia) { if (t > 0 && !f.represailles) evenement("\"riposte_possible\",\"contre\":" + T(f.faction)); return; }
  if (t == 0 && f.represailles) return;   // un échange d'artillerie s'arrête là
  int s = -1, best = -1; for (size_t i = 0; i < secteurs.size(); ++i) if (secteurs[i].s.owner_faction == F && nombre(secteurs[i].s.infra_mask) > best) { best = nombre(secteurs[i].s.infra_mask); s = int(i); }   // représailles : même arme, sinon la plus proche en dessous ; le nœud d'infrastructures adverse
  std::string refus; for (int n = t; n >= 0 && s >= 0; --n) if (frapper(c, StrikeKind(n), secteurs[size_t(s)].x, secteurs[size_t(s)].z, true, refus)) break;
}
void Strategie::subirRetombees(double h) {
  const auto dose = [&](const Unite& u) { float d = 0; for (auto& r : retombees) d = std::max(d, 1 - float(dhypot(u.x - r.x, u.z - r.z)) / r.rayon); return d * m_.D.reglages.strategie.retombeeDegats * float(CADENCE4 * TICK); };
  for (auto& r : retombees) { r.heures -= float(h); const int k = secteurDe(r.x, r.z); if (k >= 0) shock(secteurs[size_t(k)].s, 0.05f * float(std::min(1.0, h)), regles(m_.D.reglages.strategie)); } if (retombees.empty()) return;
  for (auto& u : m_.unites) if (const float d = vivant(u) ? dose(u) : 0; d > 0) { const float avant = u.pv; u.pv -= d; if (u.pv <= 0) { u.pv = 0; u.vx = u.vz = 0; u.etat = EtatUnite::Mort; m_.emettre("{\"type\":\"mort\",\"unite\":" + T(u.id) + ",\"par\":-1}"); if (u.humain) m_.ralentir("joueur abattu"); } if (m_.ia) m_.ia->blesse(u, avant, -1); }
  for (size_t i = 0; i < m_.civils.size(); ++i) if (const float d = vivant(m_.civils[i]) ? dose(m_.civils[i]) : 0; d > 0) m_.blesserCivil(int(i), d, -1, -1);
  retombees.erase(std::remove_if(retombees.begin(), retombees.end(), [](const Retombee& r) { return r.heures <= 0; }), retombees.end());
}
void Strategie::decider() {   // états-majors IA, une décision au plus par minute : l'artillerie sur un groupe repéré, plus haut seulement si la tension y est déjà
  const ReglagesStrategie& q = m_.D.reglages.strategie; std::string refus;
  for (size_t f = 0; f < nf; ++f) { const Faction& F = m_.factions[f]; const auto& A = arsenal[f]; if (!F.c.ia || int(f) == m_.D.scenario.factionJoueur || A[0] + A[1] + A[2] <= 0 || m_.ticks - tireA_[f] < 1200) continue;
    const Piste* p = nullptr; for (auto& c : pistes[f]) if (c.etat == DetectionState::Identified && c.age <= 0 && c.nb >= 4 && c.faction >= 0 && m_.guerre[f * nf + size_t(c.faction)] && (!p || c.nb > p->nb)) { bool proche = false; for (auto& u : m_.unites) proche |= vivant(u) && !m_.guerre[f * nf + size_t(u.faction)] && dhypot(u.x - c.x, u.z - c.z) < 80; if (!proche) p = &c; }
    if (p && A[0] > 0 && m_.rng.unif() < F.c.agressivite * 0.25f) { frapper(int(f), StrikeKind::Artillery, p->x, p->z, false, refus); continue; }
    int s = -1, best = 0; for (size_t i = 0; i < secteurs.size(); ++i) { const uint8_t o = secteurs[i].s.owner_faction; if (o != NO_OWNER && m_.guerre[f * nf + o] && nombre(secteurs[i].s.infra_mask) > best) { best = nombre(secteurs[i].s.infra_mask); s = int(i); } } if (s < 0) continue;
    if (A[2] > 0 && tension >= q.tensionCbrn && F.moral < 0.35f && m_.rng.unif() < F.c.agressivite * 0.02f) frapper(int(f), StrikeKind::CBRN, secteurs[size_t(s)].x, secteurs[size_t(s)].z, false, refus);
    else if (A[1] > 0 && tension >= q.tensionMissile && m_.rng.unif() < F.c.agressivite * 0.05f) frapper(int(f), StrikeKind::CruiseMissile, secteurs[size_t(s)].x, secteurs[size_t(s)].z, false, refus); }
}

}  // namespace g1

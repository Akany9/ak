// Les soldats de l'IA et les conteneurs : ils s'y servent quand il leur manque quelque chose, emportent une caisse entière jusque chez eux, ou n'en prennent que le contenu. Distances, durées et poids DÉCLARÉS.
//   - un geste s'abandonne dès qu'un ennemi est vu ou qu'une balle porte : la caisse tombe où il est, le sac reste sur lui et sur son corps
//   - un camp tente de temps en temps un coup de main : deux hommes d'une escouade au calme vont chercher une caisse adverse peu gardée
//   - un ordre du joueur, une ronde ou le commandement de l'escouade passent avant le vol ; se servir reste permis
#include <algorithm>
#include <cmath>
#include "g1/ia_escouade.hpp"
#include "g1/monde.hpp"
#include "g1/strategie.hpp"

namespace g1 {
using wr::ai::Geste; using wr::ai::Soldat;
namespace {
constexpr double ROTATION = 4.2;          // rad/s, comme ia_escouade.cpp
double angle(double a) { while (a > 3.14159265358979) a -= 6.28318530717959; while (a < -3.14159265358979) a += 6.28318530717959; return a; }
constexpr double RAYON_BESOIN = 30, RAYON_SEC = 60, RAYON_VOL = 90, MAISON = 400, RAYON_VEHICULE = 60, RAYON_RAID = 900, MAISON_RAID = 1200, GARDE = 60, ECART_ROUTE = 90, ECART_BLINDE = 220; constexpr float PORTABLE_KG = 45, SAC_KG = 20, FORCE_S = 5, TROP_LONG = 90, TROP_LONG_PORTE = 600, TROP_LONG_RAID = 900, RAID_S = 150, RAID_PREMIER = 45, RAID_REESSAI = 15; constexpr size_t SAC_CASES = 4; constexpr int VOLEURS = 2, GARDES_MAX = 1, CARTOUCHES_BOITE = 40;
bool debout(const Unite& u) { return u.etat != EtatUnite::Mort && u.pv > 0; }
bool base(Role r) { return r == Role::QG || r == Role::AvantPoste || r == Role::Depot || r == Role::Caserne; }
bool lanceur(const Arme& a) { return a.id.rfind("rpg", 0) == 0; }
}  // namespace

// ---- ce qu'une case vaut pour lui
bool Conteneurs::utile(const Unite& u, const Case& q) const {   // à employer tout de suite
  if (!q.genre) return false; const Arme& a = m_.D.armes[size_t(u.arme) % m_.D.armes.size()]; const bool court = !u.poche.enPoing && u.reserve < a.chargeur * 2, sec = u.munitions + u.reserve <= 0 && (u.poche.arme < 0 || u.poche.munitions + u.poche.reserve <= 0);
  if (q.genre == 1) { if (q.munitions + q.reserve <= 0) return false; return q.quoi == u.arme ? court : sec && !m_.D.armes[size_t(q.quoi)].explosif; }
  const std::string& e = m_.D.conteneurs.objets[size_t(q.quoi)].effet;
  if (e == "AmmoBox") return court && !a.explosif; if (e == "AmmoBox762x39") return court && a.calibre == "7.62x39"; if (e == "AmmoBox9x19") return court && a.calibre == "9x19"; if (e == "roquette") return lanceur(a) && u.reserve < 3;
  if (e == "MedKit") return u.pv < 60 || u.jambe > 0.3f || u.bras > 0.3f; if (e == "MedBandage") return u.poche.pansements < 1; if (e == "grenade") return u.grenades < std::min(1, m_.factions[size_t(u.faction)].c.grenades); return false;
}
void Conteneurs::servir(Unite& u, Case& q) {
  const Arme& a = m_.D.armes[size_t(u.arme) % m_.D.armes.size()]; if (q.genre == 1) {
    if (q.quoi == u.arme) { u.reserve += q.munitions + q.reserve; q.munitions = q.reserve = 0; return; }
    if (u.poche.enPoing) m_.echangerArme(u); const Case neuve = q; q = {1, u.arme, 1, 1, u.munitions, u.reserve, u.usure, u.amel}; u.arme = neuve.quoi; u.munitions = neuve.munitions; u.reserve = neuve.reserve; u.usure = neuve.usure; u.amel = neuve.amel; if (m_.D.armes[size_t(q.quoi) % m_.D.armes.size()].id == "mains_nues") q = {}; u.enraye = false; u.recharge = 0; return; }   // il laisse la sienne, vide, à la place
  const std::string& e = m_.D.conteneurs.objets[size_t(q.quoi)].effet;
  if (e == "MedKit") { u.pv = 100; u.jambe = u.bras = 0; } else if (e == "MedBandage") ++u.poche.pansements; else if (e == "grenade") ++u.grenades; else if (e == "roquette") ++u.reserve; else u.reserve += a.chargeur * 2; if (--q.n <= 0) q = {};
}
int Conteneurs::valeur(const Case& q) const {   // pour un voleur : 0, sans intérêt
  if (!q.genre) return 0; if (q.genre == 1) return m_.D.armes[size_t(q.quoi)].poing ? 5 : 6; const std::string& e = m_.D.conteneurs.objets[size_t(q.quoi)].effet; return e == "argent" ? 9 : e == "renseignement" ? 8 : e == "roquette" ? 7 : e == "grenade" ? 4 : e.rfind("AmmoBox", 0) == 0 ? 3 : e == "decor" || e == "objet" || e == "Cloth" ? 0 : 2;
}
int Conteneurs::butinDe(int unite) const { for (size_t k = 0; k < butins.size(); ++k) if (butins[k].unite == unite) return int(k); return -1; }
float Conteneurs::poids(const Case& q) const { if (!q.genre) return 0; if (q.genre == 1) { const float p = m_.D.armes[size_t(q.quoi)].poidsKg; return p > 0 ? p : 4.2f; } const ObjetCfg& o = m_.D.conteneurs.objets[size_t(q.quoi)]; return o.kg * float(o.pile.empty() ? 1 : q.n); }
int Conteneurs::meilleure(const Conteneur& c, int unite) const {   // la case qui vaut le plus et tient encore dans son sac
  float kg = 0; if (const int b = butinDe(unite); b >= 0) { if (butins[size_t(b)].cases.size() >= SAC_CASES) return -1; for (const Case& q : butins[size_t(b)].cases) kg += poids(q); }
  int r = -1, v = 0; for (int k = 0; k < NB_CASES; ++k) { const Case& q = c.cases[size_t(k)]; const int w = valeur(q); if (w <= v) continue; const bool pile = q.genre == 2 && !m_.D.conteneurs.objets[size_t(q.quoi)].pile.empty(); if (kg + (pile ? m_.D.conteneurs.objets[size_t(q.quoi)].kg : poids(q)) > SAC_KG) continue; v = w; r = k; } return r;
}
void Conteneurs::ensacher(Conteneur& c, int k, const Unite& u) {
  int b = butinDe(u.id); if (b < 0) { b = int(butins.size()); butins.push_back({u.id, c.origine, {}}); } Butin& B = butins[size_t(b)]; float kg = 0; for (const Case& q : B.cases) kg += poids(q); Case& s = c.cases[size_t(k)]; Case p = s;
  if (s.genre == 2 && !m_.D.conteneurs.objets[size_t(s.quoi)].pile.empty()) { p.n = std::clamp(int((SAC_KG - kg) / m_.D.conteneurs.objets[size_t(s.quoi)].kg), 1, s.n); s.n -= p.n; if (s.n <= 0) s = {}; } else s = {}; B.cases.push_back(p); B.source = c.origine;
}
void Conteneurs::livrer(const Unite& u) {   // au camp : dans les conteneurs où il reste une place, sinon aux stocks du bâtiment
  const int b = butinDe(u.id); if (b < 0) return; Structure* s = nullptr; double bd = 60; for (Structure& t : m_.structures) if (base(t.c.role) && t.c.faction == u.faction && t.etat != 2) { const double d = std::max(0.0, dhypot(t.c.x - u.x, t.c.z - u.z) - std::max(t.c.l, t.c.p) * 0.5); if (d < bd) { bd = d; s = &t; } }
  for (const Case& q : butins[size_t(b)].cases) {
    if (q.genre == 2) { const std::string& e = m_.D.conteneurs.objets[size_t(q.quoi)].effet; if (e == "argent") { m_.factions[size_t(u.faction)].tresor += q.n; continue; } if (e == "renseignement") { if (u.faction == m_.D.scenario.factionJoueur) devoiler(butins[size_t(b)].source); continue; } if (e.rfind("AmmoBox", 0) == 0) { if (s) s->stock[Munitions] += float(q.n * CARTOUCHES_BOITE); continue; } }
    bool mis = false; if (q.genre == 1) { const Arme& a = m_.D.armes[size_t(q.quoi)]; for (Conteneur& c : C) { if (mis) break; if (c.ou != Lieu::Sol || c.faction != u.faction || dhypot(c.x - u.x, c.z - u.z) > 60) continue; if (const int k = place(c, a); k >= 0) { c.cases[size_t(k)] = q; mis = true; } } }
    if (!mis && s) s->stock[Munitions] += q.genre == 1 ? float(q.munitions + q.reserve) : 0.f; }
  butins.erase(butins.begin() + b);
}
bool Conteneurs::rendre(int mort) {   // le joueur fouille un voleur abattu : il reprend une chose à la fois
  const int b = butinDe(mort); if (b < 0) return false; auto& L = butins[size_t(b)].cases; const int source = butins[size_t(b)].source; m_.ranger(); for (size_t k = 0; k < L.size(); ++k) { const Case avant = L[k]; std::string nom; const int r = recevoir(L[k], source, nom, false); if (!r) continue;
    if (!L[k].genre || (avant.genre == 1 && L[k].munitions + L[k].reserve <= 0)) L.erase(L.begin() + long(k)); if (L.empty()) butins.erase(butins.begin() + b); m_.emettre("{\"type\":\"conteneur\",\"nature\":\"repris\",\"nom\":\"sac d'un voleur\",\"id\":-1,\"objet\":\"" + nom + "\"}"); return true; }
  return false;
}

// ---- une caisse dans les bras d'un soldat
float Conteneurs::geste(const Unite& u, int& c, float* duree) const {
  float s = 1; if (!duree) duree = &s;
  c = -1; if (u.humain) { const auto& S = m_.sac; const int op = S.quoi & 15, i = S.quoi >> 7; if (S.t <= 0 || S.tache != 5 || S.duree <= 0 || (op != Soulever && op != Poser && op != Charger && op != Asseoir && op != Decharger) || (S.quoi >> 4 & 7) || size_t(i) >= C.size() || masse(C[size_t(i)]) > PORTABLE_KG || cfg(C[size_t(i)]).h >= 1) return 0; c = i;   // au treuil, personne ne la porte
    const bool prend = op == Soulever || op == Decharger; const float a = prend && size_t(u.id) < apprets.size() ? apprets[size_t(u.id)].t : 0.f, t = S.duree - S.t; *duree = S.duree - a; if (t < a) return APPRET; return std::clamp((t - a) / *duree, 0.01f, 1.f) * (prend ? 1.f : -1.f); }
  if (u.macro || size_t(u.id) >= affaires.size()) return 0; const Affaire& T = affaires[size_t(u.id)]; if (T.t <= 0) return 0;
  if (T.quoi == Affaire::Emporter && T.c >= 0 && C[size_t(T.c)].ou != Lieu::Porte && u.charge < 0) { c = T.c; const float kg = masse(C[size_t(c)]); *duree = C[size_t(c)].ou == Lieu::Sol ? dureePrise(kg) : dureeCharge(kg); const float a = size_t(u.id) < apprets.size() ? apprets[size_t(u.id)].t : 0.f; return T.t < a ? APPRET : std::clamp((T.t - a) / *duree, 0.01f, 1.f); }
  if (T.quoi == Affaire::Rapporter && u.charge >= 0) { c = u.charge; const float kg = masse(C[size_t(c)]); *duree = T.vehicule < 0 ? dureePose(kg) : dureeCharge(kg); return -std::clamp(T.t / *duree, 0.01f, 1.f); } return 0;
}
bool Conteneurs::emporter(Unite& u, int k) {
  Conteneur& c = C[size_t(k)]; if ((c.ou != Lieu::Sol && c.ou != Lieu::Coffre && c.ou != Lieu::Siege) || u.charge >= 0 || masse(c) > PORTABLE_KG || cfg(c).h >= 1) return false; const bool vol = c.faction != u.faction; const int fj = m_.D.scenario.factionJoueur;
  if (c.ou == Lieu::Coffre) { Vehicule& v = m_.parc->V[size_t(c.vehicule)]; v.rangement.current_cargo_kg = std::max(0.f, v.rangement.current_cargo_kg - masse(c)); v.coffreT = 1.2f; }
  c.envers = c.ou == Lieu::Sol && dcos(c.lacet - u.lacet) > 0; c.vehicule = -1; c.sieges = 0; c.structure = -1; c.dedans = c.ouvert = false; c.ou = Lieu::Porte; c.porteur = u.id; u.charge = k; if (vol) { c.vole = true; if (c.faction == fj || c.joueur) evenement(c, "vol"); } return true;
}
void Conteneurs::tomber(Unite& u) {   // il la lâche où il est
  if (u.charge < 0) return; Conteneur& c = C[size_t(u.charge)]; u.charge = -1; double x, z; if (!deposable(u, c, x, z)) { x = u.x; z = u.z; } poserA(c, x, z, u.y);
}
void Conteneurs::poserA(Conteneur& c, double x, double z, double y) { c.ou = Lieu::Sol; c.porteur = c.vehicule = -1; c.sieges = 0; c.x = x; c.z = z; c.y = m_.sol(x, z, y); int a = 0; const Interieur* I = m_.interieurDe(x, z, a); c.dedans = I; c.structure = I ? I->structure : -1; }
bool Conteneurs::adopter(Unite& u, int vehicule) {   // arrivé chez lui : posée au sol, ou rangée dans un véhicule de son camp ; elle est désormais aux siens
  if (u.charge < 0) return false; Conteneur& c = C[size_t(u.charge)]; const int k = u.charge;
  if (vehicule >= 0) { Vehicule& v = m_.parc->V[size_t(vehicule)]; if (v.epave || !rangees(v, &c, -1, nullptr, nullptr, nullptr)) return false; v.rangement.current_cargo_kg += masse(c); v.coffreT = 1.2f; c.ou = Lieu::Coffre; c.vehicule = vehicule; c.porteur = -1; u.charge = -1; } else { double x, z; if (!deposable(u, c, x, z)) return false; tomber(u); }
  Conteneur& d = C[size_t(k)]; d.faction = u.faction; d.vole = d.joueur = false; if (u.faction == m_.D.scenario.factionJoueur) evenement(d, "rapporte"); return true;
}
bool Conteneurs::sansGarde(const Vehicule& v) const { if (v.epave || v.feu > 0 || dhypot(v.v.x, v.v.z) > 0.3) return false; for (int o : v.occupants) if (o >= 0) return false; return v.pilote == Pilote::Aucun || v.pvEquipage <= 0; }
bool Conteneurs::acces(const Conteneur& c, double& x, double& z) const {   // devant le couvercle ; derrière le véhicule, ou à côté du siège
  if (c.ou == Lieu::Sol) { const double d = cfg(c).l * 0.5 + 0.55; x = c.x + dsin(c.lacet) * d; z = c.z + dcos(c.lacet) * d; return true; } if (c.ou != Lieu::Coffre && c.ou != Lieu::Siege) return false;
  const Vehicule& v = m_.parc->V[size_t(c.vehicule)]; const Axes A = axesDe(v); const VehiculeCfg& f = m_.parc->cfg(v); const V3 o = m_.parc->origine(v); if (c.ou == Lieu::Coffre) { const V3 p = o + A.a * (f.zArriere - 0.8); x = p.x; z = p.z; return true; }
  const V3 l = A.versLocal(V3{c.x, c.y, c.z} - o), p = o + A.g * ((l.x < 0 ? -1 : 1) * (f.l * 0.5 + 0.7)) + A.a * l.z; x = p.x; z = p.z; return true;
}

// ---- décision
bool IaEscouade::affaire(Unite& u, const Soldat& s, bool sec) {
  Conteneurs& K = *m_.conteneurs; Affaire& T = K.affaires[size_t(u.id)]; const auto pris = [&](int c) { if (T.refus == c && C.temps < T.refusA) return true; for (const Unite& o : m_.unites) if (o.id != u.id && o.faction == u.faction && size_t(o.id) < K.affaires.size() && K.affaires[size_t(o.id)].quoi && K.affaires[size_t(o.id)].c == c && debout(o)) return true; return false; };
  const auto ennemie = [&](const Conteneur& c) { return c.faction != u.faction && (c.faction < 0 || m_.guerre[size_t(u.faction) * m_.factions.size() + size_t(c.faction)]); };
  int mieux = -1; double bd = sec ? RAYON_SEC : RAYON_BESOIN;
  for (const Conteneur& c : K.C) { if (c.ou != Lieu::Sol) continue; const double d = dhypot(c.x - u.x, c.z - u.z); if (d >= bd || (c.faction != u.faction && !ennemie(c) && !(m_.strat && m_.strat->allies(u.faction, c.faction)))) continue; if (K.cfg(c).archetype == Archetype::SafeVault && c.faction != u.faction && !c.force) continue;
    bool bon = false; for (const Case& q : c.cases) bon |= K.utile(u, q); if (bon && !pris(c.id)) { bd = d; mieux = c.id; } }
  if (mieux >= 0) { T = {}; T.quoi = Affaire::Servir; T.c = mieux; T.pv = u.pv; return true; }
  const int g = groupeDe(u.id); if (g < 0 || !disponible(g) || s.alerte != wr::ai::Alerte::Calme || u.pv < 50 || u.jambe > 0.4f || u.enraye || chef(G[size_t(g)]) == u.id || auContact(g)) return false;
  int voleurs = 0, valides = 0; bool enRaid = false; for (int o : G[size_t(g)].u) if (debout(m_.unites[size_t(o)])) { const Affaire& A = K.affaires[size_t(o)]; ++valides; voleurs += A.quoi > Affaire::Servir; enRaid |= A.raid; } const Equipee& Q = G[size_t(g)].eq; const bool coup = Q.raid && Q.phase == Equipee::SurPlace; if (Q.phase == Equipee::Embarque || Q.phase == Equipee::Roule || voleurs >= (coup ? std::max(VOLEURS, valides - 2) : VOLEURS)) return false;   // un coup de main en équipe : tous portent, sauf le chef et un guetteur
  if (K.raidA.size() < m_.factions.size()) for (size_t f = K.raidA.size(); f < m_.factions.size(); ++f) K.raidA.push_back(C.temps + RAID_PREMIER + 30.f * float(f));
  const bool raid = !coup && (enRaid || (!voleurs && valides >= 4 && !sec && u.reserve > 0 && u.pv > 70 && C.temps >= K.raidA[size_t(u.faction)] && C.E[size_t(G[size_t(g)].esc)].moral >= 0.6f));
  double mx = 0, mz = 0; const auto maison = [&](double x, double z) { double b = raid || coup ? MAISON_RAID : MAISON; for (const Structure& t : m_.structures) if (base(t.c.role) && t.c.faction == u.faction && t.etat != 2) { const double d = dhypot(t.c.x - x, t.c.z - z); if (d < b) { b = d; mx = t.c.x; mz = t.c.z + t.c.p * 0.5 + 3; } } return b; };
  const auto gardes = [&](const Conteneur& c) { int n = 0; for (const Unite& o : m_.unites) n += debout(o) && m_.hostiles(u, o) && dhypot(o.x - c.x, o.z - c.z) < GARDE; return n; };
  std::vector<std::pair<double, int>> loin; mieux = -1; bd = RAYON_VOL; for (const Conteneur& c : K.C) { const bool sienne = c.faction == u.faction && c.vole; if (!sienne && !ennemie(c)) continue; if (c.ou != Lieu::Sol) { if ((c.ou != Lieu::Coffre && c.ou != Lieu::Siege) || !K.sansGarde(m_.parc->V[size_t(c.vehicule)])) continue; }
    const double d = dhypot(c.x - u.x, c.z - u.z); const bool pres = d < bd; if ((!pres && (!raid || d < RAYON_VOL || d >= RAYON_RAID)) || pris(c.id) || maison(c.x, c.z) >= (pres && !coup ? MAISON : MAISON_RAID)) continue; int w = 0; for (const Case& q : c.cases) w += K.valeur(q); if (w <= 0) continue; if (coup && K.masse(c) <= PORTABLE_KG) { bool place = false; for (int id : Q.v) place |= K.tient(m_.parc->V[size_t(id)], c); if (!place) continue; }   /* l'engin est plein : on la laisse */ if (pres) { bd = d; mieux = c.id; } else loin.push_back({d, c.id}); }
  bool parti = false; if (mieux < 0 && raid) {   // au loin : une caisse peu gardée, par un chemin que personne ne tient (l'état-major est supposé le savoir)
    std::sort(loin.begin(), loin.end()); int essais = 0; double vx = 1e30, vz = 1e30; std::vector<wr::ai::Point> r; for (const auto& [d, k] : loin) { const Conteneur& c = K.C[size_t(k)]; if (dhypot(c.x - vx, c.z - vz) < 40) continue; if (gardes(c) > GARDES_MAX) continue; if (++essais > 3) break; double x, z; if (!K.acces(c, x, z) || !nav.chemin(ici(u), {float(x), c.ou == Lieu::Sol ? m_.etage(c.x, c.z, c.y) : 0.f, float(z)}, r)) { vx = c.x; vz = c.z; continue; }
      const auto ecart = [&](double ox, double oz) { double ax = u.x, az = u.z, b = 1e30; for (const auto& p : r) { const double dx = p.x - ax, dz = p.z - az, l = std::max(1e-6, dx * dx + dz * dz), t = std::clamp(((ox - ax) * dx + (oz - az) * dz) / l, 0.0, 1.0); b = std::min(b, dhypot(ox - ax - dx * t, oz - az - dz * t)); ax = p.x; az = p.z; } return b; };
      int tenus = 0; for (const Unite& o : m_.unites) tenus += debout(o) && m_.hostiles(u, o) && ecart(o.x, o.z) < ECART_ROUTE;
      for (const Vehicule& o : m_.parc->V) if (!o.epave && !o.tubes.empty() && o.pilote != Pilote::Aucun && o.pvEquipage > 0 && o.faction >= 0 && m_.guerre[size_t(u.faction) * m_.factions.size() + size_t(o.faction)] && ecart(o.p.x, o.p.z) < ECART_BLINDE) tenus = GARDES_MAX + 1;   // une tourelle prend toute la route en enfilade
      if (tenus > GARDES_MAX) { vx = c.x; vz = c.z; continue; } mieux = k; parti = true; break; }
    if (mieux < 0 && !enRaid) K.raidA[size_t(u.faction)] = C.temps + RAID_REESSAI; }
  if (mieux < 0) return false; const Conteneur& c = K.C[size_t(mieux)]; int n = 0; for (const Case& q : c.cases) n += K.valeur(q) > 0; const bool leger = K.masse(c) <= PORTABLE_KG && K.cfg(c).h < 1; if (c.ou != Lieu::Sol && !leger) return false;
  T = {}; T.quoi = leger && (n > 1 || c.ou != Lieu::Sol) ? Affaire::Emporter : Affaire::Vider; T.c = mieux; T.pv = u.pv; T.raid = parti; if (T.raid && !enRaid) K.raidA[size_t(u.faction)] = C.temps + RAID_S; return true;   // presque vide : le contenu suffit ; trop lourde : on la vide, un autre emportera le reste
}

// ---- à chaque tick, avant le reste de sa conduite ; vrai : le geste l'occupe
bool IaEscouade::caisses(Unite& u, Suivi& v, const Soldat& s, double dt) {
  if (!m_.conteneurs || m_.conteneurs->C.empty()) return false; Conteneurs& K = *m_.conteneurs; if (K.affaires.size() < m_.unites.size()) K.affaires.resize(m_.unites.size()); Affaire& T = K.affaires[size_t(u.id)]; T.repos -= float(dt);
  const wr::ai::Contact* m = C.menace(u.id); const bool vu = m && m->visible, danger = vu || (T.quoi && u.pv < T.pv - 0.5f && (!T.raid || u.pv < 60)) || s.intention.geste == Geste::Fuir || u.lancer != 0 || u.recharge > 0 || u.poche.t > 0 || u.cac.geste, sec = u.munitions + u.reserve <= 0 && u.poche.munitions + u.poche.reserve <= 0; T.pv = u.pv;
  const auto finir = [&](float repos, bool refuse = false) { const int c = T.c; const bool raid = T.raid; T = {}; T.raid = raid && repos <= 0; T.pv = u.pv; T.repos = repos; if (refuse) { T.refus = c; T.refusA = C.temps + 60; } v.route.clear(); return false; };
  if (danger || (T.quoi > Affaire::Servir && s.alerte == wr::ai::Alerte::Combat)) { K.tomber(u); return T.quoi ? finir(vu ? 8.f : 2.f) : false; }
  if (T.quoi > Affaire::Servir && !disponible(groupeDe(u.id))) { K.tomber(u); return finir(5); }                                      // le joueur a donné un ordre : il laisse tout
  const bool besoin = !u.poche.enPoing && u.reserve < m_.D.armes[size_t(u.arme) % m_.D.armes.size()].chargeur * 2; if (besoin && !T.besoin && !T.quoi) T.repos = 0; T.besoin = besoin; if (!besoin) T.reserve = false;
  if (!T.quoi) {
    if (T.repos > 0) return false; T.repos = 1.5f + float(u.id % 7) * 0.1f; const bool sac = K.butinDe(u.id) >= 0, coup = enCoup(u.id); if (sac && !coup && s.alerte == wr::ai::Alerte::Calme && disponible(groupeDe(u.id))) { T.quoi = Affaire::Livrer; T.c = -1; } else if (!affaire(u, s, sec)) { T.reserve = false; return false; } else if (sac && coup && T.quoi == Affaire::Vider && T.c >= 0 && K.meilleure(K.C[size_t(T.c)], u.id) < 0) { T = {}; T.pv = u.pv; T.repos = 6; return false; }   /* le sac est plein */ T.besoin = besoin; T.reserve = T.quoi == Affaire::Servir; }
  T.depuis += float(dt); if (T.depuis > (T.raid ? TROP_LONG_RAID : T.quoi >= Affaire::Rapporter ? TROP_LONG_PORTE : TROP_LONG)) { K.tomber(u); return finir(10, true); }
  const auto tourner = [&](double x, double z) { u.lacet = float(u.lacet + std::clamp(angle(datan2(x - u.x, z - u.z) - u.lacet), -ROTATION * dt, ROTATION * dt)); u.tangage = 0; };
  const auto aller = [&](double x, double z, float vit, float etage = 0) { const double d = dhypot(x - u.x, z - u.z); u.couvert = u.couche = false; u.etat = EtatUnite::Patrouille; u.cible = -1;   // la route, puis les derniers pas en ligne droite
    if (d > 2 || std::fabs(m_.etage(u.x, u.z, u.y) - etage) > 0.6f) { const double ox = u.x, oz = u.z; if (suivre(u, v, x, z, vit, dt, etage)) { if (dhypot(u.x - ox, u.z - oz) > 0.25 * vit * dt) { T.bloque = std::max(0.f, T.bloque - 2 * float(dt)); return; }
        T.bloque += float(dt); if (T.bloque > 0.6f) { const double a = u.lacet + (int(T.bloque / 0.9f) & 1 ? 1.5708 : -1.5708); deplacer(m_, u, float(dsin(a) * 1.5), float(dcos(a) * 1.5), dt); } return; } } else { deplacer(m_, u, float((x - u.x) / std::max(d, 0.1) * 1.2), float((z - u.z) / std::max(d, 0.1) * 1.2), dt); tourner(x, z); } T.bloque += float(dt); };

  if (T.quoi == Affaire::Rapporter || T.quoi == Affaire::Livrer) {
    if (T.quoi == Affaire::Rapporter && u.charge < 0) return finir(5); const float f = u.charge >= 0 ? std::max(0.35f, 0.8f - K.masse(K.C[size_t(u.charge)]) * 0.01f) : 0.7f;
    if (!T.but) { T.but = true; double b = 1e30; for (const Structure& t : m_.structures) if (base(t.c.role) && t.c.faction == u.faction && t.etat != 2) { const double d = dhypot(t.c.x - u.x, t.c.z - u.z); if (d < b) { b = d; const double e = u.charge >= 0 ? (u.charge % 5 - 2) * 1.5 : 0; T.x = t.c.x + e; T.z = t.c.z + t.c.p * 0.5 + 3; } } if (b > 1e29) { K.tomber(u); return finir(20, true); }
      T.vehicule = -1; if (u.charge >= 0) for (const Vehicule& q : m_.parc->V) { const double d = dhypot(q.p.x - u.x, q.p.z - u.z); if (q.faction != u.faction || d > (m_.ia->enCoup(u.id) ? 250 : RAYON_VEHICULE) || d + 40 > b || q.epave || dhypot(q.v.x, q.v.z) > 0.3 || !K.tient(q, K.C[size_t(u.charge)])) continue; b = d + 40; T.vehicule = q.id; } }
    if (T.vehicule >= 0) { const Vehicule& q = m_.parc->V[size_t(T.vehicule)]; if (q.epave || dhypot(q.v.x, q.v.z) > 0.3) { T.but = false; return true; } const V3 p = m_.parc->origine(q) + axesDe(q).a * (m_.parc->cfg(q).zArriere - 0.8); T.x = p.x; T.z = p.z; }
    const double d = dhypot(T.x - u.x, T.z - u.z) + m_.etage(u.x, u.z, u.y) * 2; if (d > (T.vehicule >= 0 ? T.t > 0 ? 1.5 : 0.9 : 1.6)) { double bx = T.x, bz = T.z;
      if (T.vehicule >= 0 && d < 15) { const Vehicule& q = m_.parc->V[size_t(T.vehicule)]; const VehiculeCfg& g = m_.parc->cfg(q); const Axes A = axesDe(q); const V3 o = m_.parc->origine(q), l = A.versLocal(V3{u.x, u.y, u.z} - o); if (l.z > g.zArriere - 0.3 && l.z < g.zAvant + 3) { const double cote = (l.x < 0 ? -1 : 1) * (g.l * 0.5 + 0.9); const V3 p = o + A.versMonde(V3{cote, 0, l.z > g.zAvant && std::fabs(l.x) < g.l * 0.5 + 0.5 ? l.z : g.zArriere - 0.9}); bx = p.x; bz = p.z; } }   // il arrive par l'avant : il longe le véhicule jusqu'au coffre
      aller(bx, bz, C.reglages().course * f); if (T.bloque > 6) { if (d < 12 && T.vehicule < 0) T.x = u.x, T.z = u.z; else { K.tomber(u); return finir(10, true); } } return true; }
    if (T.quoi == Affaire::Livrer) { K.livrer(u); return finir(6); }
    if (!K.approcher(u, dt)) deplacer(m_, u, 0, 0, dt); if (T.vehicule >= 0) { Vehicule& q = m_.parc->V[size_t(T.vehicule)]; q.ouvertes |= 1u << Coffre; q.porteT = 3; q.coffreT = 0; if ((T.t += float(dt)) < Conteneurs::dureeCharge(K.masse(K.C[size_t(u.charge)]))) return true; if (!K.adopter(u, T.vehicule)) K.tomber(u); return finir(8); }
    if ((T.t += float(dt)) < Conteneurs::dureePose(K.masse(K.C[size_t(u.charge)]))) return true; if (!K.adopter(u, -1)) { u.lacet = float(u.lacet + 1.2); if (++T.essais > 5) { K.tomber(u); return finir(8); } T.t = 0; return true; } return finir(8); }

  Conteneur& c = K.C[size_t(T.c)]; double x, z; const bool roule = (c.ou == Lieu::Coffre || c.ou == Lieu::Siege) && !K.sansGarde(m_.parc->V[size_t(c.vehicule)]); if (roule || !K.acces(c, x, z)) return finir(3);   // quelqu'un l'a prise avant lui, ou le véhicule est reparti
  const bool la = c.ou == Lieu::Sol ? K.atteignable(c, u) && (dhypot(x - u.x, z - u.z) < 0.5 || T.bloque > 0.6f || T.t > 0 || T.ouvre) : dhypot(x - u.x, z - u.z) < (T.t > 0 ? 1.5 : 1); if (!la) { aller(x, z, T.quoi == Affaire::Servir && sec ? C.reglages().course : C.reglages().tactique, c.ou == Lieu::Sol ? m_.etage(c.x, c.z, c.y) : 0.f); return T.bloque > 5 ? finir(4, true) : true; }
  if (T.quoi == Affaire::Emporter && T.t <= 0) K.appreter(u, c);
  if (T.quoi != Affaire::Emporter || !K.approcher(u, dt)) { deplacer(m_, u, 0, 0, dt); tourner(c.x, c.z); } u.couvert = K.cfg(c).h < 0.8 && c.ou == Lieu::Sol; u.couche = false; u.cible = -1; u.etat = EtatUnite::Patrouille; T.t += float(dt);
  if (T.quoi == Affaire::Emporter) { if (c.ou == Lieu::Coffre) { Vehicule& q = m_.parc->V[size_t(c.vehicule)]; q.ouvertes |= 1u << Coffre; q.porteT = 3; q.coffreT = 0; } else if (c.ou == Lieu::Siege) { Vehicule& q = m_.parc->V[size_t(c.vehicule)]; int s = 0; while (s < 31 && !(c.sieges >> s & 1)) ++s; q.porteSiege = s; q.porteT = 0.6f; } if (T.t < K.apprets[size_t(u.id)].t + (c.ou == Lieu::Sol ? Conteneurs::dureePrise(K.masse(c)) : Conteneurs::dureeCharge(K.masse(c)))) return true; const int k = T.c; if (!K.emporter(u, k)) return finir(5, true); finir(0); T.quoi = Affaire::Rapporter; T.c = k; return true; }
  const Archetype a = K.cfg(c).archetype; if (a != Archetype::OpenShelfOrRack && c.ouverture < 0.6f) { if (a == Archetype::SafeVault && !c.force && c.faction != u.faction && T.t < FORCE_S) return true; c.force = c.force || a == Archetype::SafeVault; c.ouvert = T.ouvre = true; T.duree = T.t + 1; return true; }
  T.ouvre = true; if (T.t < T.duree + (a == Archetype::OpenShelfOrRack ? 0.7f : 1.2f)) return true; T.duree = T.t; int k = -1; const bool servir = T.quoi == Affaire::Servir; if (servir) { for (int q = 0; q < NB_CASES && k < 0; ++q) if (K.utile(u, c.cases[size_t(q)])) k = q; } else k = K.meilleure(c, u.id);
  if (k < 0 || T.essais++ >= 8) { c.ouvert = false; const bool sac = !servir && K.butinDe(u.id) >= 0; if (sac && enCoup(u.id)) return finir(3);   /* en coup de main, le sac rentre avec lui en voiture */ finir(sac ? 0.f : 4.f); if (sac) T.quoi = Affaire::Livrer; return sac; }
  if (c.faction != u.faction && !c.pille && (c.faction == m_.D.scenario.factionJoueur || c.joueur)) { c.pille = true; K.signaler(c); } if (servir) { K.servir(u, c.cases[size_t(k)]); ++K.servis; } else K.ensacher(c, k, u); return true;
}
}  // namespace g1

#include "wr_combat_interne.hpp"

#include <nlohmann/json.hpp>

namespace wr::ai {
namespace {
bool offensif(TypeOrdre t) { return t == TypeOrdre::Nettoyer || t == TypeOrdre::Bonds || t == TypeOrdre::DeborderGauche || t == TypeOrdre::DeborderDroite; }
}  // namespace

bool Combat::vue(Point a, Point b) { ++compteurs.rayons; return T.vue(a, b); }
float Combat::incertitude(const Contact& c) const { return c.visible ? R.incertVue : std::min(R.incertMax, c.rayon0 + R.incertVitesse * std::max(0.f, temps - c.vuA)); }

int Combat::escouade(int camp, const std::vector<Point>& places, Point regard) {
  Escouade e; e.camp = camp; e.vivants = int(places.size());
  for (Point p : places) { Soldat s; s.camp = camp; s.escouade = int(E.size()); s.pos = s.but = s.intention.destination = p; s.regard = s.intention.regard = unite(plat(regard));
    s.alea = brasser(uint32_t(tirage(alea_) * 16777216.f)); s.prochain = temps + 0.1f * tirage(s.alea); s.avant = temps; e.membres.push_back(int(S.size())); S.push_back(s); }
  if (!e.membres.empty()) { e.chef = e.membres[0]; e.menace = e.ordre.cible = S[size_t(e.chef)].pos; }
  e.alea = brasser(uint32_t(tirage(alea_) * 16777216.f)); e.prochain = temps + 0.4f * tirage(e.alea); E.push_back(e); return int(E.size()) - 1;
}
int Combat::bataillon(int camp, const std::vector<int>& esc, Point objectif) {
  Bataillon b; b.camp = camp; b.escouades = esc; b.objectif = objectif; b.rapports.resize(esc.size());
  for (size_t i = 0; i < esc.size(); ++i) { Escouade& e = E[size_t(esc[i])]; e.bataillon = int(B.size()); b.rapports[i].pos = S[size_t(e.chef)].pos; b.rapports[i].vivants = e.vivants; }
  B.push_back(b); return int(B.size()) - 1;
}
void Combat::ordonner(int ie, const Ordre& o, Point commandant) {
  Escouade& e = E[size_t(ie)]; Message m; m.type = TypeMessage::Ordre; m.escouade = ie; m.ordre = o; m.ordre.emisA = temps; m.ordre.accuse = false;
  const bool voix = e.chef >= 0 && dist(S[size_t(e.chef)].pos, commandant) < 15; m.livreA = temps + (voix ? 0.f : (R.radioMin + (R.radioMax - R.radioMin) * tirage(e.alea)) * e.radio); file_.push_back(m); ++compteurs.messages;
}

void Combat::regrouper() {                                       // grille des vivants, refaite 5 fois par seconde
  if (grilleA_ >= 0 && temps - grilleA_ < 0.2f) return;
  grilleA_ = temps; for (auto& [k, v] : grille_) v.clear();
  for (auto& [k, v] : morts_) v.clear();
  for (size_t i = 0; i < S.size(); ++i) if (S[i].actif || !S[i].vivant()) (S[i].vivant() ? grille_ : morts_)[cle(S[i].pos.x, S[i].pos.z, CELL)].push_back(int(i));
}
Contact* Combat::place(Soldat& s, int cible, Point pos) {        // contact existant, sinon la case la moins utile
  Contact* r = nullptr;
  for (Contact& c : s.contacts) if (c.vuA > -1e8f && (cible >= 0 ? c.cible == cible : c.cible < 0 && dist(c.pos, pos) < 25)) return &c;
  const auto valeur = [](const Contact& c) { return c.vuA + (c.confirme ? 1000.f : 0.f); };                                     // un bruit ne chasse pas un ennemi identifié
  for (Contact& c : s.contacts) if (!c.visible && (!r || valeur(c) < valeur(*r))) r = &c;
  if (r) { *r = {}; r->cible = cible; } return r;
}
void Combat::recevoir(int id, const Contact& c, Origine o, float marge) {
  Soldat& s = S[size_t(id)]; Contact* k = place(s, c.cible, c.pos); if (!k || k->visible || k->vuA >= c.vuA) return;   // ses propres yeux d'abord, puis le plus récent
  k->pos = c.pos; k->vitesse = c.vitesse; k->vuA = c.vuA; k->rayon0 = c.rayon0 + marge; k->origine = o; k->confirme = o == Origine::Transmis && c.confirme;
}
void Combat::annoncer(int id, const Contact& c) {
  Soldat& s = S[size_t(id)]; Message m; m.de = id; m.escouade = s.escouade; m.contact = c; m.contact.visible = false; m.contact.rayon0 = incertitude(c);
  m.cri = true; m.livreA = temps + R.criDelai; file_.push_back(m); m.cri = false; m.livreA = temps + R.radioMin + (R.radioMax - R.radioMin) * tirage(s.alea); file_.push_back(m); compteurs.messages += 2;
}
void Combat::livrer(const Message& m) {
  if (m.de >= 0 && !S[size_t(m.de)].vivant()) { ++compteurs.perdus; return; }                    // tué avant d'avoir fini : l'alerte ne passe pas
  if (m.type == TypeMessage::Compte) { Bataillon& b = B[size_t(m.bataillon)]; for (size_t i = 0; i < b.escouades.size(); ++i) if (b.escouades[i] == m.escouade) { b.rapports[i] = m.rapport; b.rapports[i].recuA = temps; } return; }
  if (m.type == TypeMessage::Corps || m.type == TypeMessage::Fouille) { apprendre(m); return; }
  Escouade& e = E[size_t(m.escouade)];
  if (m.type == TypeMessage::Ordre) { if (e.chef >= 0 && S[size_t(e.chef)].vivant()) { e.ordre = m.ordre; e.ordre.accuse = true; e.bondDepuis = temps; e.piece = -1; e.phase = 0; e.phaseA = temps; }  else ++compteurs.perdus; return; }
  if (m.cri && m.contact.confirme && temps - e.criA > R.criPause) { const Soldat& d = S[size_t(m.de)]; e.criA = temps; for (size_t k = 0; k < S.size(); ++k) if (Soldat& v = S[k]; v.present() && v.escouade != m.escouade && relation(d.camp, v.camp) == Relation::Allied && dist(v.pos, d.pos) < R.criVoisin * d.t.senses(0.8f, 1.2f)) { Contact c = m.contact; c.cible = -1; c.confirme = false; recevoir(int(k), c, Origine::Son, 4); ++compteurs.criVoisins; } }   // les escouades amies à portée de voix savent qu'il se passe quelque chose par là, pas qui
  for (int k : e.membres) if (k != m.de && S[size_t(k)].vivant() && (!m.cri || dist(S[size_t(k)].pos, S[size_t(m.de)].pos) < R.cri)) recevoir(k, m.contact, Origine::Transmis, m.cri ? 1.5f : 3.f);
}

void Combat::tirEntendu(int tireur, float portee) {
  const Point p = S[size_t(tireur)].pos; const int camp = S[size_t(tireur)].camp;
  for (size_t i = 0; i < S.size(); ++i) { Soldat& s = S[i]; if (!s.present() || !ennemis(s.camp, camp)) continue; const float d = dist(s.pos, p); if (d > (portee > 0 ? portee : R.ouieTir)) continue;
    bool sait = false; for (const Contact& c : s.contacts) sait |= temps - c.vuA < 1.5f && dist(c.pos, p) < 30; if (sait) continue;     // rien de neuf
    Contact c; c.vuA = temps; c.rayon0 = 2 + d * R.ouieErreur; c.pos = p + Point{tirage(s.alea) - 0.5f, 0, tirage(s.alea) - 0.5f} * (2 * d * R.ouieErreur); recevoir(int(i), c, Origine::Son, 0); }
}
void Combat::pasEntendu(int m) {
  const Point p = S[size_t(m)].pos;
  for (size_t i = 0; i < S.size(); ++i) { Soldat& s = S[i]; if (!s.present() || !ennemis(s.camp, S[size_t(m)].camp)) continue; const float d = dist(s.pos, p); if (d > R.ouiePas) continue;
    Contact c; c.vuA = temps; c.rayon0 = 1 + d * R.ouieErreur; c.pos = p + Point{tirage(s.alea) - 0.5f, 0, tirage(s.alea) - 0.5f} * (2 * d * R.ouieErreur); recevoir(int(i), c, Origine::Son, 0); }
}
void Combat::balleProche(int id, float d, Point origine) {
  Soldat& s = S[size_t(id)]; if (!s.present() || d > R.ballePres) return;
  s.stress = u01(s.stress + R.stressBalle * (1 - d / R.ballePres) * s.t.nerve(1.35f, 0.65f));
  const float l = dist(s.pos, origine), e = l * R.ouieErreur * 2; Contact c; c.vuA = temps; c.rayon0 = 3 + e; c.pos = origine + Point{tirage(s.alea) - 0.5f, 0, tirage(s.alea) - 0.5f} * (2 * e); recevoir(id, c, Origine::Son, 0);
}
void Combat::blesse(int id, float degats, Point origine, bool silencieux) {
  Soldat& s = S[size_t(id)]; if (!s.vivant()) return;
  s.sante -= degats; if (!s.vivant()) { mourir(id, silencieux); return; } s.stress = u01(s.stress + R.stressTouche * s.t.nerve(1.25f, 0.75f)); balleProche(id, 0, origine);
}
void Combat::signaler(int id, int ennemi, Point ou, float rayon) {   // rayon : erreur connue (écho radar), l'indice n'est alors pas confirmé
  Contact c; c.cible = ennemi; c.pos = ou; c.vuA = temps; c.rayon0 = rayon > 0 ? rayon : R.incertVue; c.confirme = rayon <= 0; recevoir(id, c, Origine::Transmis, rayon > 0 ? 0.f : 1.f); }
void Combat::mourir(int id, bool silencieux) {
  Soldat& s = S[size_t(id)]; lacherAbri(s); s.intention.tir = false; s.intention.vitesse = 0; if (s.escouade < 0) return; Escouade& e = E[size_t(s.escouade)];
  if (s.examen >= 0 && !s.transmis) { auto& c = S[size_t(s.examen)].connuDe; c.erase(std::remove(c.begin(), c.end(), s.escouade), c.end()); if (e.corps == s.examen) e.corps = -1; }   // il emporte sa découverte
  s.examen = -1; s.fouille = false;
  for (int k : e.membres) { Soldat& a = S[size_t(k)]; const float d = dist(a.pos, s.pos); if (k == id || !a.vivant() || d >= R.cri) continue;     // seuls ceux qui sont là l'ont vu
    const bool champ = d < R.vuePres || dot(plat(s.pos - a.pos), a.regard) > R.vueCone * d, bruit = !silencieux && d < R.ouiePas;
    if (a.alerte == Alerte::Combat || ((champ || bruit) && vue(oeil(a.pos, a.accroupi), oeil(s.pos, true)))) { a.moral = u01(a.moral - (id == e.chef ? R.moralChef : R.moralAllie) * a.t.nerve(1.3f, 0.7f)); if (!a.joueur) decouvrir(k, id, true); }
    else if (bruit && a.alerte == Alerte::Calme) { Contact c; c.pos = s.pos; c.vuA = temps; c.rayon0 = 2; recevoir(k, c, Origine::Son, 0); } }   // une chute derrière un mur : on ira voir
}

void Combat::percevoir(int id, float dt) {
  Soldat& s = S[size_t(id)]; const Point o = oeil(s.pos, s.accroupi); const bool eveille = s.alerte != Alerte::Calme || temps < s.quiViveJusqua;
  struct C { float d; int id; }; std::array<C, 4> pr; int n = 0;                                 // les plus proches dans le champ de vision
  const float portee = R.vueMax * visibilite; const int k = int(portee / CELL) + 1, cx = int(std::floor(s.pos.x / CELL)), cz = int(std::floor(s.pos.z / CELL));
  for (int i = -k; i <= k; ++i) for (int j = -k; j <= k; ++j) { const auto it = grille_.find((int64_t(cx + i) << 32) ^ (int64_t(cz + j) & 0xffffffff)); if (it == grille_.end()) continue;
    for (int q : it->second) { const Soldat& a = S[size_t(q)]; if (!ennemis(s.camp, a.camp) || !a.present()) continue; const Point v = plat(a.pos - s.pos); const float d2 = dot(v, v); if (d2 > portee * portee) continue;
      const float d = std::sqrt(d2); if (d > R.vuePres && dot(v, s.regard) < R.vueCone * d) continue;
      int p = n < 4 ? n++ : (d < pr[3].d ? 3 : -1); if (p < 0) continue; while (p > 0 && pr[size_t(p - 1)].d > d) { pr[size_t(p)] = pr[size_t(p - 1)]; --p; } pr[size_t(p)] = {d, q}; } }
  std::array<bool, 5> vus{}; s.viseSurLui = false;
  for (int i = 0; i < n; ++i) { const auto [d, q] = pr[size_t(i)]; const Soldat& a = S[size_t(q)]; if (!vue(o, oeil(a.pos, a.accroupi))) continue;
    Contact* c = place(s, q, a.pos); if (!c) continue; const size_t ic = size_t(c - s.contacts.data()); vus[ic] = true; const bool braque = a.intention.viser && d < 40 && dot(a.regard, vers(a.pos, s.pos)) > 0.995f; if (braque) { s.viseSurLui = true; s.stress = u01(s.stress + 0.10f * dt * s.t.nerve(1.5f, 0.5f)); }   // regarder dans un canon
    const bool dos = dot(plat(a.pos - s.pos), s.regard) < -0.3f * d && a.vitesse < 3;                                                              // tout près mais dans le dos, au pas : il le sent venir, en deux secondes debout, cinq accroupi ; au contact, à la course, tout de suite
    const float gain = dos ? (a.couche ? 0.1f : a.accroupi ? 0.2f : 0.5f) : (eveille ? 4.f : 1.6f) * (1.2f - d / portee) * (a.couche ? 0.25f : a.accroupi ? 0.5f : 1.f) * (a.vitesse > 0.5f ? 1.5f : 1.f) * (dot(plat(a.pos - s.pos), s.regard) > R.vueNette * d ? 1.f : R.vuePeriph) * (d < R.vuePres * 2 ? 1.f : a.suspect < 0.1f ? 0.f : a.suspect) + (d < R.vuePres * 2 ? 5.f : 0.f) + (braque && !dos ? 3.f : 0.f);
    if (c->eveil < 1) { c->eveil += gain * dt * s.t.senses(0.75f, 1.25f); if (c->eveil >= 1) c->connuA = temps + (eveille ? R.reactionMin : R.reactionMax) * s.t.reaction * (0.8f + 0.4f * tirage(s.alea)); }
    if (c->vuA > -1e8f && c->visible && dt > 0) c->vitesse = plat(a.pos - c->pos) * (1 / dt);
    c->visible = true; c->vuA = temps; c->pos = a.pos; c->rayon0 = R.incertVue; c->origine = Origine::Vue; }
  for (size_t i = 0; i < s.contacts.size(); ++i) { Contact& c = s.contacts[i]; if (c.vuA < -1e8f) continue;
    if (c.cible >= 0 && !ennemis(s.camp, S[size_t(c.cible)].camp)) { c = {}; continue; }                                            // trêve : ce n'est plus une menace
    if (!vus[i] && c.visible && c.cible >= 0 && !S[size_t(c.cible)].vivant() && vue(o, oeil(c.pos, false))) { c = {}; continue; }   // vu tomber
    if (!vus[i] && c.visible) { c.visible = false; c.eveil = std::min(c.eveil, 0.6f); }
    if (!c.visible && temps - c.vuA > R.oubli) { c = {}; continue; }
    if (c.visible && temps >= c.connuA && !c.confirme) { c.confirme = true; annoncer(id, c); c.connuA = temps; }
    else if (c.visible && c.confirme && temps - c.connuA > 4) { annoncer(id, c); c.connuA = temps; }                             // mise à jour toutes les 4 s
    if (!c.visible && c.vuA < temps - 0.5f && incertitude(c) < 12 && dot(plat(c.pos - s.pos), s.regard) > 0.8f * dist(c.pos, s.pos) && dist(c.pos, s.pos) < 12 && vue(o, oeil(c.pos, false))) c = {}; }   // zone vérifiée, vide
  percevoirCorps(id, dt);
  if (s.entree >= 0) voirPiece(id);
}
void Combat::ressentir(int id, float dt) {
  Soldat& s = S[size_t(id)]; s.stress = u01(s.stress - R.stressBaisse * dt); const Escouade* e = s.escouade >= 0 ? &E[size_t(s.escouade)] : nullptr;
  bool seul = false, chef = false; if (e && e->membres.size() > 1) { seul = true; for (int k : e->membres) if (k != id && S[size_t(k)].vivant() && dist(S[size_t(k)].pos, s.pos) < 30) { seul = false; chef |= k == e->chef; } }
  bool tenaille = false; for (const Contact& a : s.contacts) for (const Contact& b : s.contacts) if (a.confirme && b.confirme && temps - a.vuA < 5 && temps - b.vuA < 5) tenaille |= dot(vers(s.pos, a.pos), vers(s.pos, b.pos)) < -0.3f;
  const bool feu = s.stress > 0.2f; s.moral = u01(s.moral + dt * ((seul && feu ? -R.moralSeul : 0.f) + (tenaille ? -R.moralSeul : 0.f) + (!feu ? R.moralHausse * (chef ? (S[size_t(e->chef)].t.kind == Archetype::Officer ? 4.f : 2.f) : 1.f) : 0.f)));
  bool indice = false, sur = false, recent = false; for (const Contact& c : s.contacts) if (c.vuA > -1e8f) { sur |= c.confirme; recent |= c.confirme && temps - c.vuA < 10; indice |= !c.confirme && (c.eveil > 0.3f || c.origine != Origine::Vue); }
  s.alerte = recent ? Alerte::Combat : sur ? Alerte::Recherche : indice ? Alerte::Doute : Alerte::Calme;
}
const Contact* Combat::menace(int id) const {
  const Soldat& s = S[size_t(id)]; const Contact* r = nullptr; float br = 1e9f;
  for (const Contact& c : s.contacts) if (c.confirme) { const float v = dist(c.pos, s.pos) + (c.visible ? 0.f : 30.f + 3 * (temps - c.vuA)); if (v < br) { br = v; r = &c; } }
  return r;
}

void Combat::lacherAbri(Soldat& s) { if (!s.aAbri) return;
  reserve_.erase(s.cleAbri); s.aAbri = false; }
bool Combat::chercherAbri(int id, Point centre, float rayon, Point m, bool tirer) {
  Soldat& s = S[size_t(id)]; tmpAbris_.clear(); T.abris(centre, rayon, tmpAbris_);
  std::stable_sort(tmpAbris_.begin(), tmpAbris_.end(), [&](const Abri& a, const Abri& b) { return dist(a.pos, s.pos) + dist(a.pos, centre) < dist(b.pos, s.pos) + dist(b.pos, centre); });
  int essais = 0, bons = 0; const Point t = oeil(m, false); const Abri* choix = nullptr; int64_t cc = 0; float bv = -1e9f;
  for (const Abri& a : tmpAbris_) { const int64_t k = cle(a.pos.x, a.pos.z, 1.5f) ^ int64_t(a.pos.y * 0.34f) << 28; const auto it = reserve_.find(k); if ((it != reserve_.end() && it->second != id) || k == s.cleEvitee || dist(a.pos, m) < 6) continue;
    if (++essais > 6 || bons >= 3) break;
    if (vue(oeil(a.pos, true), t)) continue;
    if (tirer && !vue(oeil(a.tir, false), t)) continue;       // protège vraiment, et permet de tirer
    ++bons; if (const float q = valeurAbri(id, a, m, tirer); q > bv) { bv = q; choix = &a; cc = k; } }
  if (!choix) return false; lacherAbri(s); s.aAbri = true; s.abri = *choix; s.cleAbri = cc; s.menaceAbri = m; reserve_[cc] = id; return true;
}
float Combat::valeurAbri(int id, const Abri& a, Point m, bool tir) {   // des trois premiers qui protègent, le meilleur : couvert aussi des autres ennemis connus, pas trop de terrain nu pour y aller, à bonne distance, pas sur un camarade
  const Soldat& s = S[size_t(id)]; const float l = dist(a.pos, s.pos), d = dist(a.pos, m); float v = -l * s.t.care(1.5f, 0.5f) - (d < 12 ? (12 - d) * s.t.drive(2.f, 0.6f) : 0.f); if (tir) v += 2;
  if (l > 3 && vue(oeil((s.pos + a.pos) * 0.5f, true), oeil(m, false))) v -= std::min(10.f, l) * 0.35f;
  int k = 0; for (const Contact& c : s.contacts) if (c.confirme && dist(c.pos, m) > 6 && temps - c.vuA < 12 && ++k <= 2 && vue(oeil(a.pos, true), oeil(c.pos, false))) v -= 9;
  if (s.escouade >= 0) for (int q : E[size_t(s.escouade)].membres) if (q != id && S[size_t(q)].vivant() && dist(S[size_t(q)].pos, a.pos) < 2.5f) v -= 6; return v;
}
// Déplacement : entre la ligne directe et deux détours, l'itinéraire le moins exposé à la menace supposée, pas le plus court.
void Combat::aller(int id, Point but, float vitesse, const Point* menace) {
  but = T.poser(but);   Soldat& s = S[size_t(id)]; Intention& i = s.intention;
  if (dist(but, s.but) > 2 || (s.route.empty() && dist(s.pos, but) > 1)) {
    if (cheminsPas_ >= 8 || temps < s.replanifier) { if (s.route.empty()) { i.vitesse = 0; return; } }                          // au plus 8 calculs par pas ; les autres attendent
    else { s.but = but; s.route.clear(); s.etape = 0; s.replanifier = temps + 0.8f + 0.4f * tirage(s.alea); float meilleur = 1e9f; const Point d = vers(s.pos, but); const float l = dist(s.pos, but);
      for (int v = 0; v < (menace && l > 15 ? 3 : 1); ++v) { tmpRoute_.clear(); ++cheminsPas_; ++compteurs.chemins; std::vector<Point> r;
        if (v) { if (!T.chemin(s.pos, s.pos + d * (l / 2) + gauche(d) * (v == 1 ? l / 2 : -l / 2), r)) continue; } const Point de = r.empty() ? s.pos : r.back(); if (!T.chemin(de, but, tmpRoute_)) continue; r.insert(r.end(), tmpRoute_.begin(), tmpRoute_.end());
        float cout = 0, reste = 0; Point a = s.pos; int rayons = 0; for (Point b : r) { const float q = dist(a, b); cout += q; reste += q; if (menace && reste > 6 && rayons < 10) { ++rayons; if (vue(oeil(b, true), oeil(*menace, false))) cout += 3 * reste; reste = 0; } a = b; }
        if (cout < meilleur) { meilleur = cout; s.route = r; } } } }
  while (s.etape < s.route.size() && dist(s.pos, s.route[s.etape]) < 0.8f) ++s.etape;
  if (s.etape >= s.route.size()) { s.route.clear(); s.etape = 0; i.vitesse = 0; i.destination = s.pos; return; }
  i.destination = s.route[s.etape]; i.vitesse = vitesse;
}
bool Combat::ligneAmie(int id, Point cible) {                     // un allié dans la ligne de feu
  const Soldat& s = S[size_t(id)]; const Point d = vers(s.pos, cible); const float l = dist(s.pos, cible); const int cx = int(std::floor(s.pos.x / CELL)), cz = int(std::floor(s.pos.z / CELL)), k = std::min(4, int(l / CELL) + 1);
  for (int i = -k; i <= k; ++i) for (int j = -k; j <= k; ++j) { const auto it = grille_.find((int64_t(cx + i) << 32) ^ (int64_t(cz + j) & 0xffffffff)); if (it == grille_.end()) continue;
    for (int q : it->second) { const Soldat& a = S[size_t(q)]; if (q == id || ennemis(s.camp, a.camp) || !a.vivant()) continue; const Point v = plat(a.pos - s.pos); const float t = dot(v, d); if (t < 0.3f || t > l) continue;
      const Point e = v - d * t; const float m = R.ligneAllie + t * 0.02f; if (dot(e, e) < m * m) return true; } }
  return false;
}
void Combat::tirer(int id, const Contact& c, float dt) {
  Soldat& s = S[size_t(id)]; Intention& i = s.intention; const Escouade* e = s.escouade >= 0 ? &E[size_t(s.escouade)] : nullptr; const float d = dist(s.pos, c.pos);
  i.viser = true; i.regard = vers(s.pos, c.pos); i.tirSur = c.pos;
  if (!c.visible && (incertitude(c) > 10 || (e && e->ordre.posture == Posture::Discrete))) return;                               // zone trop vague : tirer ne servirait à rien
  if (d > std::min(R.portee, s.portee) || s.munitions <= 0 || dot(s.regard, i.regard) < 0.98f || s.vitesse > R.tactique + 0.3f) return;             // d'abord freiner et tourner les épaules
  if (!c.visible && !vue(oeil(s.pos, false), oeil(c.pos, false))) return;
  if (ligneAmie(id, c.pos)) { ++compteurs.tirsRetenus; s.bloque += dt; return; }
  if (s.mur > 0.8f) { s.bloque += dt; return; }                                                                                  // un mur entre le canon et lui, et aucun pas de côté ne suffit : changer de place
  s.bloque = 0; i.tir = true;
}

void Combat::decider(int id, float dt) {
  Soldat& s = S[size_t(id)]; Intention& i = s.intention; Escouade* e = s.escouade >= 0 ? &E[size_t(s.escouade)] : nullptr; const Contact* m = menace(id); const Point ancien = i.regard;
  i.tir = i.viser = i.recharger = i.accroupi = i.grenade = false; i.vitesse = 0; i.destination = s.pos; i.dispersion = R.dispersion + R.dispMouvement * std::min(1.f, s.vitesse / R.course) + R.dispStress * s.stress;
  s.phaseTir -= dt; if (s.phaseTir <= 0) { s.enRafale = !s.enRafale; const bool appui = e && e->couvre && s.role == Role::Appui; s.phaseTir = (s.enRafale ? R.rafale * (1 - 0.6f * s.stress) * (appui ? 0.6f : 1.f) : R.pause * (1 + s.stress) * (appui ? 0.5f : 1.f) * s.t.drive(1.3f, 0.7f)) * (0.7f + 0.6f * tirage(s.alea)); }
  Point cap = ancien; const Contact* indice = nullptr; for (const Contact& c : s.contacts) if (c.vuA > -1e8f && (c.confirme || c.eveil > 0.3f || c.origine != Origine::Vue) && (!indice || c.vuA > indice->vuA)) indice = &c; /* un vague pressentiment ne le fait pas se retourner : même seuil que l'alerte */  if (m) cap = vers(s.pos, m->pos); else if (indice) cap = vers(s.pos, indice->pos);
  const auto suivreCap = [&] { i.regard = i.vitesse > 0 ? vers(s.pos, i.destination) : cap; };
  const Point danger = m ? m->pos : indice ? indice->pos : s.pos + s.regard * 50; const bool feu = m || (indice && s.stress > 0.05f);
  const auto rejoindre = [&](Point p, float v) { aller(id, p, v, feu ? &danger : nullptr); };
  const bool abriBon = s.aAbri && (dist(s.menaceAbri, danger) < 8 || !vue(oeil(s.abri.pos, true), oeil(danger, false))); if (abriBon) s.menaceAbri = danger; else if (s.aAbri && feu) lacherAbri(s);

  if (fuirExplosif(id)) return;
  if (feu && s.moral < R.rupture * s.t.nerve(1.5f, 0.5f)) {                              // rupture : décrocher à couvert, à l'opposé de la menace, vers le chef s'il est là
    i.geste = Geste::Decrocher; const Point loin = vers(danger, s.pos); Point c = s.pos + loin * 20; if (e && e->chef >= 0 && e->chef != id && dot(vers(s.pos, S[size_t(e->chef)].pos), loin) > 0) c = S[size_t(e->chef)].pos;
    if (!s.aAbri || dist(s.abri.pos, danger) < 25) chercherAbri(id, c, R.abriRayon, danger, false);
    rejoindre(s.aAbri ? s.abri.pos : c, R.course); i.accroupi = i.vitesse == 0; suivreCap(); return; }
  s.cloue = s.stress > std::min(0.95f, (s.cloue ? R.decloue : R.cloue) * s.t.nerve(0.8f, 1.2f));          // deux seuils : pas d'hésitation entre se lever et se coucher
  const bool dansPorte = e && s.entree >= 0 && e->phase == 1 && e->effectif == TypeOrdre::Nettoyer;          // s'arrêter dans une porte tue : on la passe
  if (feu && s.cloue && !dansPorte) {                               // cloué : plus de tir, tête baissée
    i.geste = Geste::Clouer; if (!s.aAbri) chercherAbri(id, s.pos, 10, danger, false); if (s.aAbri && dist(s.pos, s.abri.pos) > 0.8f) rejoindre(s.abri.pos, R.course); i.accroupi = true; suivreCap(); return; }
  if (feu && !dansPorte && s.t.kind != Archetype::Neutral) {     // grièvement touché : il gagne un abri hors de vue et n'en sort plus ; de près, il se défend encore
    const Injury q = s.blessure(); const bool grave = s.sante < 0.35f * s.t.nerve(1.5f, 0.5f) || q == Injury::Crawling || (q == Injury::ArmHit && s.t.bravery < 0.6f); if (grave && !s.repliBlesse) { s.repliBlesse = true; lacherAbri(s); ++compteurs.replis; } if (!grave) s.repliBlesse = false;
    if (s.repliBlesse && !(m && m->visible && dist(s.pos, m->pos) < 14)) { i.geste = Geste::Decrocher; const Point c = s.pos + vers(danger, s.pos) * (q == Injury::Crawling ? 4.f : 12.f); if (!s.aAbri) chercherAbri(id, c, q == Injury::Crawling ? 10.f : R.abriRayon, danger, false); const Point p = s.aAbri ? s.abri.pos : c; if (s.aAbri ? dist(s.pos, p) > 0.8f : vue(oeil(s.pos, true), oeil(danger, false))) rejoindre(p, R.course); i.accroupi = i.vitesse == 0; i.recharger = i.vitesse == 0 && s.munitions < 0.5f; suivreCap(); return; } }
  if (s.munitions < R.rechargeSeuil && !(dansPorte && s.munitions > 0)) {
    i.geste = Geste::Recharger; if (feu && !s.aAbri) chercherAbri(id, s.pos, 12, danger, false); if (s.aAbri && dist(s.pos, s.abri.pos) > 0.8f) rejoindre(s.abri.pos, R.course); i.recharger = i.vitesse == 0; i.accroupi = true; suivreCap(); return; }

  if (m && s.grenades > 0 && !dansPorte && grenader(id, *m)) return;

  if (!m && tacheCorps(id)) return;
  if (e && e->effectif == TypeOrdre::Nettoyer && tachePiece(id, m, dt)) return;
  const bool seul = !e || e->vivants <= 1; const TypeOrdre o = e ? e->effectif : TypeOrdre::Autonome;
  if (!m && indice && o == TypeOrdre::Autonome) {                // un bruit : s'arrêter, regarder ; aller voir seulement après, à pied, arme prête
    if (s.douteDepuis < 0) s.douteDepuis = temps;
    if (s.viseSurLui && s.t.bravery < 0.8f) { i.geste = Geste::Observer; i.viser = true; i.destination = s.pos + vers(danger, s.pos) * 2; i.vitesse = R.marche; i.regard = cap; return; }   // on le vise et il ne sait pas encore qui : il recule sans lâcher des yeux
    i.viser = true; const bool aller2 = temps - s.douteDepuis > R.doute && s.role == Role::Manoeuvre;
    if (aller2 || (seul && temps - s.douteDepuis > R.doute)) { i.geste = Geste::Enqueter; if (dist(s.pos, indice->pos) > 5) rejoindre(indice->pos, dist(s.pos, indice->pos) > 8 && !seul ? R.tactique : R.marche); } else { i.geste = Geste::Observer; i.accroupi = s.stress > 0.1f; }
    i.regard = cap; return; }
  if (!m) s.douteDepuis = -1;
  if (!m && s.fouille) { chercher(id); return; }
  if (!m && o == TypeOrdre::Autonome && rondeSuivie(id)) return;
  const auto combattre = [&](Point centre, float rayon) {        // depuis un abri : se découvrir le temps d'une rafale, puis se rabattre
    if (!s.aAbri || dist(s.abri.pos, centre) > rayon + 4) { lacherAbri(s); if (temps >= s.replanifier || s.route.empty()) chercherAbri(id, centre, rayon, danger, true) || chercherAbri(id, centre, rayon, danger, false); }
    if (s.aAbri && dist(s.pos, s.abri.pos) > 0.8f && dist(s.pos, s.abri.tir) > 0.8f) { i.geste = Geste::Couvrir; rejoindre(s.abri.pos, R.course); suivreCap(); if (m && m->visible && dist(s.pos, m->pos) < 20) { i.vitesse = std::min(i.vitesse, R.tactique); tirer(id, *m, dt); } return; }
    i.geste = Geste::Appuyer; const bool sort = s.enRafale || !s.aAbri; const Point p = s.aAbri ? (sort ? s.abri.tir : s.abri.pos) : s.pos;
    if (dist(s.pos, p) > 0.3f) { i.destination = p; i.vitesse = R.marche; } i.accroupi = !sort; i.regard = cap; if (sort && m) tirer(id, *m, dt);
    if (s.bloque > 0.4f && !s.aAbri) { i.destination = s.pos + gauche(cap) * ((id & 1) ? 2.f : -2.f); i.vitesse = R.marche; if (s.bloque > 1.5f) s.bloque = 0; }          // un allié devant : se décaler
    else if (s.bloque > 1.f) { s.cleEvitee = s.cleAbri; s.bloque = 0; lacherAbri(s); } };                                       // depuis un abri : en prendre un autre

  s.charge = false; if (m && s.t.aggression > 0.8f && s.t.bravery > 0.7f && o != TypeOrdre::Repli && o != TypeOrdre::Tenir && s.sante > 0.6f && s.stress < 0.35f && s.munitions > 0.3f && s.jambe < 0.3f && temps - m->vuA < 6 && (!e || e->chargeur < 0 || e->chargeur == id || !S[size_t(e->chargeur)].charge)) {   // l'agressif : à moins de 35 m, il fonce de côté en tirant ; un seul à la fois, huit secondes au plus
    const float d = dist(s.pos, m->pos); if (temps - s.chargeA > 25 && d < 35 && d > 7) { s.chargeA = temps; ++compteurs.charges; lacherAbri(s); s.route.clear(); } if (temps - s.chargeA < 8 && d > 7) { s.charge = true; if (e) e->chargeur = id; i.geste = Geste::Manoeuvrer; const Point a = vers(m->pos, s.pos); rejoindre(m->pos + unite(a + gauche(a) * ((id & 1) ? 0.6f : -0.6f)) * 6, m->visible ? R.tactique : R.course); suivreCap(); if (m->visible) tirer(id, *m, dt); return; } }
  if (seul) {                                                    // duel, ou dernier survivant : tenir un angle, et changer d'abri si l'adversaire a disparu
    if (!m) { i.geste = Geste::Patrouiller; if (e && e->ordre.type != TypeOrdre::Autonome && dist(s.pos, e->ordre.cible) > 3) rejoindre(e->ordre.cible, R.marche); suivreCap(); return; }
    const float sans = temps - m->vuA; Point centre = s.aAbri ? s.abri.pos : s.pos;
    if (!m->visible && sans > 4 && s.stress < 0.3f && s.sante > 0.5f) {                                                          // contourner la zone supposée, jamais tout droit
      i.geste = Geste::Manoeuvrer; const Point d = vers(m->pos, s.pos); const Point flanc = m->pos + unite(d + gauche(d) * ((id & 1) ? 1.f : -1.f)) * std::max(8.f, 25 - 2 * (sans - 4));
      if (dist(s.but, flanc) > 12 || s.route.empty()) lacherAbri(s);
      rejoindre(dist(s.but, flanc) > 12 ? flanc : s.but, R.tactique); i.viser = true; i.regard = cap; return; }
    combattre(centre, R.abriRayon); return; }

  const Point menaceE = e->menace; const bool contact = e->aContact || m; int rang = 0, n = 0; for (int k : e->membres) if (S[size_t(k)].vivant() && S[size_t(k)].role == s.role) { if (k == id) rang = n; ++n; }
  i.secteur = rang; const float ecart = (float(rang) - float(n - 1) * 0.5f) * 5;                                                   // 5 m entre deux hommes : pas d'entassement
  const Point chef = e->chef >= 0 ? S[size_t(e->chef)].pos : s.pos, axe = contact ? vers(chef, menaceE) : vers(chef, e->ordre.cible), lat = gauche(axe);
  const bool bouge = s.role == Role::Manoeuvre;
  if (m && m->visible && dist(s.pos, m->pos) < 18 && o != TypeOrdre::Repli) { combattre(s.pos, 10); return; }                    // contact à bout portant : tout le reste attend
  if (o == TypeOrdre::Repli) { if (bouge) { i.geste = Geste::Decrocher; Point c = s.pos + vers(danger, s.pos) * R.bond; if (s.aAbri && dist(s.pos, s.abri.pos) < 1 && dist(s.abri.pos, danger) > R.portee) { i.accroupi = true; i.regard = cap; return; }
      if (s.route.empty()) { lacherAbri(s); chercherAbri(id, c, 12, danger, false); s.but = s.aAbri ? s.abri.pos : c; s.but.y += 0; const Point b = s.but; s.but = {1e9f, 0, 0}; rejoindre(b, R.course); } else rejoindre(s.but, R.course); suivreCap(); return; }
    combattre(s.pos, 12); return; }
  if (bouge && s.jambe < 0.5f && (o == TypeOrdre::DeborderGauche || o == TypeOrdre::DeborderDroite || o == TypeOrdre::Autonome) && contact) {
    const Point b = menaceE + lat * (float(e->cote) * R.flanc * s.t.drive(1.3f, 0.7f)) - axe * 8 + axe * ecart * 0.6f; if (dist(s.pos, b) < 8 || (s.aAbri && dist(s.pos, s.abri.pos) < 1.5f && dist(s.abri.pos, b) < 15)) { combattre(b, 14); return; }
    i.geste = Geste::Manoeuvrer; rejoindre(b, R.course * 0.85f); suivreCap(); return; }
  if (contact && id != e->chef && e->chef >= 0 && e->moral < 0.65f && S[size_t(e->chef)].t.kind == Archetype::Officer && S[size_t(e->chef)].vivant() && dist(s.pos, chef) > 14 && o != TypeOrdre::Tenir) { combattre(chef, 12); return; }   // l'escouade flanche : elle se resserre autour de son officier
  if (o == TypeOrdre::Bonds || (o != TypeOrdre::Autonome && !contact)) {
    const Point c = e->ordre.cible; const float reste = dist(chef, c); const Point av = vers(chef, c);
    if (!contact) { if (reste < e->ordre.rayon && dist(s.pos, c) < e->ordre.rayon + 8) { i.geste = Geste::Observer; i.accroupi = true; const Point cg = plat(e->ordre.cap), g = norme(cg) > 0.1f ? unite(cg) : av, r = unite(g + (norme(cg) > 0.1f ? gauche(g) : lat) * (n > 1 ? ecart / (5 * float(n)) * 2 : 0.f)); if (norme(r) > 0.1f) i.regard = r; return; }   // secteurs de garde en éventail
      const Point b = id == e->chef ? c : chef + gauche(av) * (ecart + (bouge ? 3.f : -3.f)) - av * (bouge ? 2.f : 8.f); i.geste = Geste::Patrouiller; if (dist(s.pos, b) > 3) rejoindre(b, dist(s.pos, b) > 12 ? R.course * 0.8f : R.tactique); suivreCap(); return; }
    if (bouge) { const Point b = s.pos + av * R.bond; i.geste = Geste::Manoeuvrer; if (s.aAbri && dist(s.pos, s.abri.pos) < 1) { combattre(s.abri.pos, 6); return; }
      if (!s.aAbri && !chercherAbri(id, b, 12, danger, true)) { rejoindre(s.route.empty() ? b : s.but, R.course); suivreCap(); return; } rejoindre(s.aAbri ? s.abri.pos : b, R.course); suivreCap(); return; } }
  if (!contact) { i.geste = Geste::Patrouiller; if (id != e->chef && e->chef >= 0 && (S[size_t(e->chef)].ronde >= 0 || S[size_t(e->chef)].rentre)) return;                     // le chef fait sa ronde : ceux qui n'en ont pas gardent leur poste
    const Point b = id == e->chef ? e->ordre.cible : chef + gauche(S[size_t(e->chef >= 0 ? e->chef : id)].regard) * ecart; if (dist(s.pos, b) > 4) rejoindre(b, R.marche); suivreCap(); return; }
  combattre(o == TypeOrdre::Tenir ? e->ordre.cible : s.aAbri ? s.abri.pos : s.pos + lat * (ecart * 0.5f), o == TypeOrdre::Tenir ? std::max(8.f, e->ordre.rayon) : R.abriRayon);
}

void Combat::conduire(Escouade& e, int ie) {
  e.vivants = 0; float mo = 0, st = 0; for (int k : e.membres) if (S[size_t(k)].vivant()) { ++e.vivants; mo += S[size_t(k)].moral; st += S[size_t(k)].stress; } if (!e.vivants) { e.chef = -1; return; }
  e.moral = mo / float(e.vivants); e.stress = st / float(e.vivants);
  if (e.chef < 0 || !S[size_t(e.chef)].vivant()) { if (e.sansChefDepuis < 0) e.sansChefDepuis = temps;                             // le temps que quelqu'un prenne la tête, plus d'ordres
    if (temps - e.sansChefDepuis < R.succession) { e.effectif = TypeOrdre::Tenir; e.ordre.cible = S[size_t(*std::find_if(e.membres.begin(), e.membres.end(), [&](int k) { return S[size_t(k)].vivant(); }))].pos; return; }
    for (int k : e.membres) if (S[size_t(k)].vivant()) { e.chef = k; break; }
    e.sansChefDepuis = -1; }
  const Contact* m = menace(e.chef); const Point chef = S[size_t(e.chef)].pos; e.aContact = m && temps - m->vuA < 20; if (e.aContact) { e.menace = m->pos; e.combatJusqua = temps + R.quiVive; }
  e.couvre = false; if (e.aContact) for (int k : e.membres) { const Soldat& q = S[size_t(k)]; e.couvre |= q.vivant() && q.role == Role::Manoeuvre && q.intention.geste == Geste::Manoeuvrer && q.intention.vitesse > 0; } if (e.chargeur >= 0 && !S[size_t(e.chargeur)].vivant()) e.chargeur = -1;
  if (e.aContact && S[size_t(e.chef)].t.kind == Archetype::Officer && temps - e.renfortA > R.renfortPause && (e.stress > 0.3f || e.vivants < int(e.membres.size()))) appeler(e, ie, *m);
  if (e.corps >= 0 && (temps > e.corpsLimite || e.aContact)) { e.corps = -1; e.couvreur = -1; }
  if (e.effectif == TypeOrdre::Nettoyer) conduirePiece(e); else if (e.phase || e.piece >= 0) { e.phase = 0; e.piece = -1; for (int k : e.membres) S[size_t(k)].entree = -1; }
  const float effectif = float(e.vivants) / float(e.membres.size()); TypeOrdre o = e.ordre.type;
  if (e.aContact) { if (e.moral < R.rupture + 0.1f || (effectif < 0.4f && e.moral < 0.6f)) o = TypeOrdre::Repli; else if (offensif(o) && (e.stress > R.cloue * 0.75f || e.moral < 0.45f)) o = TypeOrdre::Tenir; }
  if (o == TypeOrdre::Tenir && offensif(e.ordre.type) && o != e.effectif) e.ordre.cible = chef;                                    // l'attaque est brisée : on tient sur place
  const bool nouveau = o != e.effectif; e.effectif = o;
  if (nouveau || !e.aContact) { e.bondDepuis = temps; if (o == TypeOrdre::DeborderGauche) e.cote = 1; else if (o == TypeOrdre::DeborderDroite) e.cote = -1;
    else if (e.aContact || m) { float abrite[2] = {0, 0}; const Point a = vers(chef, e.menace), l = gauche(a); for (int c = 0; c < 2; ++c) for (float q : {15.f, 25.f, 40.f}) abrite[c] += !vue(oeil(chef + l * (c ? -q : q) + a * (q / 2), true), oeil(e.menace, false)); if (abrite[0] != abrite[1]) e.cote = abrite[0] > abrite[1] ? 1 : -1; } }
  if (o == TypeOrdre::Bonds || o == TypeOrdre::Repli) {                                                                          // les éléments alternent quand celui qui bouge est arrivé, ou après 9 s
    bool arrive = temps - e.bondDepuis > 1.5f; for (int k : e.membres) if (S[size_t(k)].vivant() && S[size_t(k)].role == Role::Manoeuvre && S[size_t(k)].intention.vitesse > 0) arrive = false;
    if (arrive || temps - e.bondDepuis > 9) { e.element ^= 1; e.bondDepuis = temps; for (int k : e.membres) if (!S[size_t(k)].joueur) { S[size_t(k)].route.clear(); if ((((&k - e.membres.data()) / 2) & 1) == e.element) lacherAbri(S[size_t(k)]); } } }
  int r = 0; for (int k : e.membres) { Soldat& s = S[size_t(k)]; if (e.vivants < 4 && !s.vivant()) continue; const int binome = e.vivants < 4 ? r & 1 : (r / 2) & 1; ++r; if (!s.vivant()) continue;   // binômes : un appuie, l'autre manœuvre ; à deux ou trois, un homme chacun
    s.role = o == TypeOrdre::Tenir || o == TypeOrdre::Supprimer ? Role::Appui : binome == e.element ? Role::Manoeuvre : Role::Appui; }
  if (e.bataillon >= 0) { Message c; c.type = TypeMessage::Compte; c.de = e.chef; c.escouade = ie; c.bataillon = e.bataillon; c.rapport = {e.aContact, chef, e.menace, 0, e.moral, e.vivants}; c.livreA = temps + R.radioMin + (R.radioMax - R.radioMin) * tirage(e.alea); file_.push_back(c); ++compteurs.messages; }
}
void Combat::appeler(Escouade& e, int ie, const Contact& c) {     // l'officier demande du renfort à l'escouade amie la plus proche qui n'est pas déjà au feu
  e.renfortA = temps; int r = -1; float br = R.renfortRayon; const Soldat& ch = S[size_t(e.chef)]; for (size_t k = 0; k < E.size(); ++k) { const Escouade& q = E[k]; if (int(k) == ie || q.chef < 0 || q.aContact || !S[size_t(q.chef)].present() || S[size_t(q.chef)].joueur || relation(e.camp, q.camp) != Relation::Allied) continue; const float d = dist(S[size_t(q.chef)].pos, ch.pos); if (d < br) { br = d; r = int(k); } }
  if (r < 0) return; Message m; m.de = -1; m.escouade = r; m.contact = c; m.contact.visible = false; m.contact.rayon0 = incertitude(c); m.livreA = temps + R.radioMin + (R.radioMax - R.radioMin) * tirage(e.alea); file_.push_back(m); ++compteurs.messages; ++compteurs.renforts;
}
void Combat::commander(Bataillon& b, int) {
  Point centre; int n = 0; for (const auto& r : b.rapports) if (temps - r.recuA < 15 && r.vivants) { centre = centre + r.pos; ++n; } if (!n) return; centre = centre * (1 / float(n));
  const Point axe = vers(centre, b.objectif), lat = gauche(axe); std::vector<size_t> ordreL; for (size_t i = 0; i < b.escouades.size(); ++i) if (b.rapports[i].vivants && temps - b.rapports[i].recuA < 15) ordreL.push_back(i);
  std::stable_sort(ordreL.begin(), ordreL.end(), [&](size_t i, size_t j) { return dot(b.rapports[i].pos, lat) < dot(b.rapports[j].pos, lat); });
  int engagees = 0; for (size_t i : ordreL) engagees += b.rapports[i].contact;
  for (size_t r = 0; r < ordreL.size(); ++r) { const size_t i = ordreL[r]; const auto& q = b.rapports[i]; const Escouade& e = E[size_t(b.escouades[i])]; if (e.ordre.type == TypeOrdre::Nettoyer) continue; Ordre o; o.posture = Posture::Defensive; o.rayon = 15; const float couloir = (float(r) - float(ordreL.size() - 1) * 0.5f) * 22;
    if (q.moral < 0.4f || q.vivants * 2 < int(e.membres.size())) { o.type = TypeOrdre::Repli; o.cible = centre - axe * 60; }
    else if (q.contact) { const bool voisin = (r > 0 && b.rapports[ordreL[r - 1]].contact) || (r + 1 < ordreL.size() && b.rapports[ordreL[r + 1]].contact);
      if (voisin && (r & 1)) { o.type = float(r) * 2 >= float(ordreL.size()) ? TypeOrdre::DeborderGauche : TypeOrdre::DeborderDroite; o.posture = Posture::Agressive; } else o.type = voisin ? TypeOrdre::Supprimer : TypeOrdre::Bonds;   // un voisin fixe, l'autre déborde par l'extérieur
      o.cible = q.menace; }
    else if ((r & 3) == 2 && engagees * 3 < int(ordreL.size())) { o.type = TypeOrdre::Tenir; o.cible = centre - axe * 25 + lat * couloir; }                            // une sur quatre en réserve
    else { o.type = TypeOrdre::Bonds; o.cible = b.objectif + lat * couloir; }
    if (o.type != e.ordre.type || dist(o.cible, e.ordre.cible) > 25) ordonner(b.escouades[i], o, centre - axe * 80); }
}

void Combat::pas(float dt) {
  temps += dt; cheminsPas_ = 0; regrouper();
  for (size_t i = 0; i < file_.size();) if (file_[i].livreA <= temps) { const Message m = file_[i]; file_.erase(file_.begin() + long(i)); livrer(m); } else ++i;
  for (size_t i = 0; i < B.size(); ++i) if (B[i].actif && temps >= B[i].prochain) { commander(B[i], int(i)); B[i].prochain = temps + 2; }
  for (size_t i = 0; i < E.size(); ++i) if (temps >= E[i].prochain) { conduire(E[i], int(i)); E[i].prochain = temps + 0.4f; }
  const long r0 = compteurs.rayons; const size_t n = S.size(), debut = reprise_ < n ? reprise_ : 0; reprise_ = 0;   // au-delà du budget de rayons, les suivants attendent le pas d'après, et passent alors les premiers
  for (size_t k = 0; k < n; ++k) { const size_t i = (debut + k) % n; Soldat& s = S[i]; if (!s.present() || temps < s.prochain) continue; if (compteurs.rayons - r0 >= rayonsParPas) { reprise_ = i; break; } const float d = dist(s.pos, camera), h = temps - s.avant; s.avant = temps;
    percevoir(int(i), h); ressentir(int(i), h); if (!s.joueur) decider(int(i), h); s.prochain = temps + (d < R.lodProche ? 0.1f : d < R.lodMoyen ? 0.2f : 0.5f); }
}

anim::Commande versGraphe(const Soldat& s) {
  const Point d = s.intention.vitesse > 0 ? vers(s.pos, s.intention.destination) : s.intention.regard; float a = (std::atan2(d.x, d.z) - std::atan2(s.regard.x, s.regard.z)) * 57.29578f;
  if (a > 180) a -= 360;
  if (a < -180) a += 360;
  return {s.intention.vitesse, a};
}
bool chargerReglages(Reglages& out, const std::string& txt, std::string& err) {
  const auto J = nlohmann::json::parse(txt, nullptr, false); if (!J.is_object() || !J.contains("combat") || !J["combat"].is_object()) { err = "section « combat » absente"; return false; }
  Reglages r = out; const std::pair<const char*, float*> champs[] = {{"vue_max", &r.vueMax}, {"vue_cone", &r.vueCone}, {"vue_pres", &r.vuePres}, {"reaction_min", &r.reactionMin}, {"reaction_max", &r.reactionMax}, {"incert_vue", &r.incertVue}, {"incert_vitesse", &r.incertVitesse},
    {"incert_max", &r.incertMax}, {"oubli", &r.oubli}, {"doute", &r.doute}, {"ouie_tir", &r.ouieTir}, {"ouie_pas", &r.ouiePas}, {"ouie_erreur", &r.ouieErreur}, {"cri", &r.cri}, {"cri_delai", &r.criDelai}, {"radio_min", &r.radioMin}, {"radio_max", &r.radioMax}, {"balle_pres", &r.ballePres},
    {"stress_balle", &r.stressBalle}, {"stress_touche", &r.stressTouche}, {"stress_baisse", &r.stressBaisse}, {"cloue", &r.cloue}, {"decloue", &r.decloue}, {"vue_nette", &r.vueNette}, {"vue_periph", &r.vuePeriph}, {"rupture", &r.rupture}, {"moral_allie", &r.moralAllie}, {"moral_chef", &r.moralChef}, {"moral_seul", &r.moralSeul}, {"moral_hausse", &r.moralHausse},
    {"succession", &r.succession}, {"abri_rayon", &r.abriRayon}, {"bond", &r.bond}, {"flanc", &r.flanc}, {"portee", &r.portee}, {"rafale", &r.rafale}, {"pause", &r.pause}, {"recharge_seuil", &r.rechargeSeuil}, {"marche", &r.marche}, {"course", &r.course}, {"tactique", &r.tactique},
    {"dispersion", &r.dispersion}, {"disp_mouvement", &r.dispMouvement}, {"disp_stress", &r.dispStress}, {"ligne_allie", &r.ligneAllie}, {"lod_proche", &r.lodProche}, {"lod_moyen", &r.lodMoyen},
    {"ronde_ecart", &r.rondeEcart}, {"releve", &r.releve}, {"releve_retard", &r.releveRetard}, {"corps_vue", &r.corpsVue}, {"corps_pres", &r.corpsPres}, {"corps_examen", &r.corpsExamen}, {"corps_regard", &r.corpsRegard}, {"qui_vive", &r.quiVive}, {"fouille_rayon", &r.fouilleRayon},
    {"fouille_duree", &r.fouilleDuree}, {"fouille_regard_min", &r.fouilleRegardMin}, {"fouille_regard_max", &r.fouilleRegardMax}, {"piece_ecart", &r.pieceEcart}, {"piece_attente", &r.pieceAttente}, {"piece_duree", &r.pieceDuree}, {"explosif_marge", &r.explosifMarge}, {"explosif_suite", &r.explosifSuite}, {"grenade_min", &r.grenadeMin}, {"grenade_max", &r.grenadeMax}, {"grenade_pause", &r.grenadePause}, {"cri_voisin", &r.criVoisin}, {"cri_pause", &r.criPause}, {"renfort_rayon", &r.renfortRayon}, {"renfort_pause", &r.renfortPause}};
  for (const auto& [k, v] : J["combat"].items()) { if (k[0] == '_') continue; float* d = nullptr; for (const auto& c : champs) if (k == c.first) d = c.second;
    if (!d) { err = "champ inconnu : " + k; return false; } if (!v.is_number() || !(v.get<float>() >= 0) || !std::isfinite(v.get<float>())) { err = k + " : nombre positif attendu"; return false; } *d = v.get<float>(); }
  if (r.vueMax < 1 || r.vueMax > 400 || r.ballePres <= 0 || r.reactionMin > r.reactionMax || r.radioMin > r.radioMax || r.vueCone > r.vueNette || r.vueNette > 1 || r.cloue > 1 || r.decloue > r.cloue || r.corpsRegard <= 0 || r.fouilleRegardMin > r.fouilleRegardMax || r.rupture > 1) { err = "combat : valeur hors bornes"; return false; }
  out = r; return true;
}

}  // namespace wr::ai

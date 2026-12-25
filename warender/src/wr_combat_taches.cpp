// Rondes et relèves, corps découverts, nettoyage de pièce. D'où viennent les idées (rien n'est copié, les règles sont réécrites) :
//   rondes : MGS2, tables de parcours des .hzx (position, cap, attente, point regardé) ; GRAW 2, stmovelogics (boucle, aller-retour, aller simple) ; la relève est écrite ici
//   corps  : Crysis, CheckDead et PMReusable (le plus proche va voir, regarde de part et d'autre, s'accroupit, confirme, le groupe cherche)
//   pièces : aucun des scripts lus ne le fait ; méthode écrite ici, d'après la géométrie
#include "wr_combat_interne.hpp"

namespace wr::ai {
namespace {
bool dedans(const std::vector<Point>& c, Point p, float marge) {        // contour convexe, dans un sens ou dans l'autre, au même étage
  if (std::fabs(p.y - c[0].y) > 1.2f) return false;
  int sens = 0; for (size_t i = 0; i < c.size(); ++i) { const Point a = c[i], d = vers(a, c[(i + 1) % c.size()]), v = p - a; const float x = d.x * v.z - d.z * v.x; if (std::fabs(x) < marge) return false; const int q = x > 0 ? 1 : -1; if (sens && q != sens) return false; sens = q; }
  return sens != 0; }
Point ras(Point p) { return {p.x, p.y + 0.5f, p.z}; }                    // hauteur d'un homme couché ou accroupi
}  // namespace

bool Combat::poster(int id, Point p, float v) {                         // place exacte : la route, puis les deux derniers mètres en droite ligne
  p = T.poser(p); Soldat& s = S[size_t(id)]; const float d = dist(s.pos, p); if (d <= 0.35f) { s.intention.vitesse = 0; return true; }
  if (d < 2 && vue(ras(s.pos), ras(p))) { s.intention.destination = p; s.intention.vitesse = std::min(v, R.marche); } else aller(id, p, v, nullptr);
  return false; }
int Combat::tete(const std::vector<int>& h) const { for (int k : h) if (S[size_t(k)].vivant()) return k; return -1; }

// ---------------------------------------------------------------- rondes
int Combat::patrouille(const std::vector<int>& hommes, const std::vector<PointRonde>& points, TypeRonde type) {
  if (points.empty()) return -1;
  Ronde r; r.points = points; r.type = type; r.hommes = hommes; for (int k : hommes) { S[size_t(k)].ronde = int(rondes.size()); S[size_t(k)].rentre = false; } rondes.push_back(r); return int(rondes.size()) - 1; }
void Combat::relever(int ir, const std::vector<int>& nouveaux, Point repos) {
  Ronde& r = rondes[size_t(ir)]; r.releve = nouveaux; r.repos = repos; r.absent = r.recherche = false; r.etapeR = 0; r.releveA = r.face = -1; for (int k : nouveaux) { S[size_t(k)].ronde = ir; S[size_t(k)].rentre = false; } }
void Combat::releveSuivie(int id, Ronde& r) {                           // la relève ne sait pas où est la garde : elle va au départ de la ronde et attend de la voir
  Soldat& s = S[size_t(id)]; Intention& i = s.intention; const int n = int(r.points.size());
  const int g = tete(r.hommes); if (g >= 0 && dist(S[size_t(g)].pos, s.pos) < 5 && vue(oeil(s.pos, false), oeil(S[size_t(g)].pos, false))) {
    if (r.face < 0) r.face = temps;
    i.geste = Geste::Relever; i.regard = vers(s.pos, S[size_t(g)].pos); if (dist(S[size_t(g)].pos, s.pos) > 1.8f) { i.destination = S[size_t(g)].pos; i.vitesse = R.marche; }
    if (temps - r.face >= R.releve) { for (int k : r.hommes) { Soldat& a = S[size_t(k)]; a.ronde = -1; a.rentre = true; a.repos = r.repos; } r.hommes = r.releve; r.releve.clear(); r.arriveA = r.face = -1; }
    return; }
  r.face = -1; const auto reprendre = [&] { r.hommes = r.releve; r.releve.clear(); r.arriveA = -1; };
  const Point p = r.points[r.etapeR].pos; i.geste = Geste::Patrouiller;
  if (dist(s.pos, p) > 1) { aller(id, p, R.marche, nullptr); i.regard = i.vitesse > 0 ? vers(s.pos, i.destination) : s.regard; if (r.recherche) { i.viser = true; i.geste = Geste::Enqueter; } return; }
  if (!r.recherche) { if (r.releveA < 0) r.releveA = temps;
    const Point c = r.points[0].cap; i.regard = norme(c) > 0.1f ? unite(plat(c)) : s.regard;
    float tour = 0; for (int k = 0; k < n; ++k) { const PointRonde &a = r.points[size_t(k)], &b = r.points[size_t((k + 1) % n)]; tour += dist(a.pos, b.pos) * (r.type == TypeRonde::AllerRetour ? 2.f : 1.f) / R.marche + a.attente * float(std::max(1, a.regards)) * (r.type == TypeRonde::AllerRetour ? 2.f : 1.f); }
    if (temps - r.releveA < std::max(10.f, tour * R.releveRetard)) return;
    r.recherche = true; r.restants = n; if (Escouade* e = s.escouade >= 0 ? &E[size_t(s.escouade)] : nullptr) for (int k : e->membres) S[size_t(k)].quiViveJusqua = temps + R.quiVive; }   // personne : remonter la ronde à l'envers, l'arme prête
  if (--r.restants < 0) { r.absent = true; r.recherche = false; reprendre(); return; }
  r.etapeR = size_t((int(r.etapeR) + n - 1) % n); }
bool Combat::rondeSuivie(int id) {
  Soldat& s = S[size_t(id)]; Intention& i = s.intention;
  if (s.rentre) { i.geste = Geste::Patrouiller; if (dist(s.pos, s.repos) < 1.5f) { i.regard = s.regard; return true; } aller(id, s.repos, R.marche, nullptr); i.regard = i.vitesse > 0 ? vers(s.pos, i.destination) : s.regard; return true; }
  if (s.ronde < 0) return false;
  Ronde& r = rondes[size_t(s.ronde)]; const bool montante = std::find(r.releve.begin(), r.releve.end(), id) != r.releve.end(); const std::vector<int>& h = montante ? r.releve : r.hommes;
  const int t = tete(h); i.geste = Geste::Patrouiller;
  if (id != t) { int rang = 0; for (int k : h) { if (k == id) break; rang += S[size_t(k)].vivant(); }                                 // en file, en couvrant l'arrière et les côtés à l'arrêt
    const Soldat& a = S[size_t(t)]; const Point dir = montante || a.vitesse > 0.3f ? a.regard : r.dir, p = a.pos - dir * (R.rondeEcart * float(rang)); const float d = dist(s.pos, p);
    if (d > 1.2f) aller(id, vue(ras(a.pos), ras(p)) ? p : a.pos, d > 8 ? R.tactique : R.marche, nullptr);
    i.regard = i.vitesse > 0 ? vers(s.pos, i.destination) : unite(gauche(dir) * ((rang & 1) ? 1.f : -1.f) - dir); if (r.face >= 0) i.regard = vers(s.pos, a.pos); return true; }
  if (montante) { releveSuivie(id, r); return true; }
  if (r.face >= 0 && !r.releve.empty()) { const int q = tete(r.releve); if (q >= 0 && dist(S[size_t(q)].pos, s.pos) < 6) { i.geste = Geste::Relever; i.regard = vers(s.pos, S[size_t(q)].pos); return true; } r.face = -1; }
  const PointRonde& p = r.points[r.etape];
  if (dist(s.pos, p.pos) > 1) { r.arriveA = -1; aller(id, p.pos, R.marche, nullptr); if (i.vitesse > 0) r.dir = vers(s.pos, i.destination); i.regard = r.dir; return true; }
  if (r.arriveA < 0) r.arriveA = temps;                                 // arrivé : face au sens d'arrivée ou au cap prévu, puis de part et d'autre
  const Point cap = norme(p.cap) > 0.1f ? unite(plat(p.cap)) : r.dir; const int nb = std::max(1, p.regards), k = p.attente > 0 ? int((temps - r.arriveA) / p.attente) : nb;
  if (k < nb) { i.regard = k % 3 == 0 ? cap : biais(cap, k % 3 == 1 ? 1.f : -1.f); return true; }
  const int n = int(r.points.size()); i.regard = cap; int e = int(r.etape) + r.sens;
  if (e >= n || e < 0) { if (r.type == TypeRonde::Boucle) e = 0; else if (r.type == TypeRonde::AllerRetour && n > 1) { r.sens = -r.sens; e = int(r.etape) + r.sens; } else return true; }                 // aller simple : il garde le dernier point
  r.etape = size_t(e); r.arriveA = -1; return true; }

// ---------------------------------------------------------------- corps découverts
void Combat::percevoirCorps(int id, float dt) {
  Soldat& s = S[size_t(id)]; if (s.joueur || s.escouade < 0 || s.alerte == Alerte::Combat || s.examen >= 0) return;
  const int cx = int(std::floor(s.pos.x / CELL)), cz = int(std::floor(s.pos.z / CELL)), k = int(R.corpsVue / CELL) + 1; int pres = -1; float bd = R.corpsVue;
  for (int i = -k; i <= k; ++i) for (int j = -k; j <= k; ++j) { const auto it = morts_.find((int64_t(cx + i) << 32) ^ (int64_t(cz + j) & 0xffffffff)); if (it == morts_.end()) continue;
    for (int q : it->second) { const Soldat& a = S[size_t(q)]; if (a.camp != s.camp || a.cache || std::find(a.connuDe.begin(), a.connuDe.end(), s.escouade) != a.connuDe.end()) continue;
      const float d = dist(a.pos, s.pos); if (d >= bd || (d > R.vuePres && dot(plat(a.pos - s.pos), s.regard) < R.vueCone * d) || !vue(oeil(s.pos, s.accroupi), ras(a.pos))) continue; bd = d; pres = q; } }
  if (pres < 0 || pres != s.corpsVu) { s.corpsVu = pres; s.corpsEveil = 0; if (pres < 0) return; }
  const bool net = dot(plat(S[size_t(pres)].pos - s.pos), s.regard) > R.vueNette * bd;
  s.corpsEveil += dt * (1.6f * (1.1f - bd / R.corpsVue) * (net ? 1.f : R.vuePeriph) + (bd < R.vuePres ? 5.f : 0.f)); if (s.corpsEveil >= 1) { s.corpsVu = -1; s.corpsEveil = 0; decouvrir(id, pres, false); } }
void Combat::decouvrir(int id, int c, bool temoin) {
  Soldat &s = S[size_t(id)], &m = S[size_t(c)]; Escouade& e = E[size_t(s.escouade)];
  if (std::find(m.connuDe.begin(), m.connuDe.end(), s.escouade) == m.connuDe.end()) m.connuDe.push_back(s.escouade);
  if (!temoin) s.moral = u01(s.moral - R.moralAllie);
  s.quiViveJusqua = temps + R.quiVive; if (s.alerte == Alerte::Combat || e.aContact || temps < e.combatJusqua || e.corps >= 0 || e.effectif != TypeOrdre::Autonome) return;       // en pleine bataille, un mort n'apprend rien
  s.examen = c; s.examenA = -1; s.transmis = false; s.examenLimite = temps + 15 + dist(s.pos, m.pos); s.corpsSu = c; s.fouille = false; e.corps = c; e.couvreur = -1; e.corpsLimite = s.examenLimite + 10; ++compteurs.corpsTrouves;
  for (Contact& k : s.contacts) if (!k.confirme) k = {};
  Message g; g.type = TypeMessage::Corps; g.de = id; g.escouade = s.escouade; g.corps = c; g.contact.pos = m.pos; g.cri = true; g.livreA = temps + R.criDelai; file_.push_back(g); g.cri = false; g.livreA = temps + R.radioMin + (R.radioMax - R.radioMin) * tirage(s.alea); file_.push_back(g); compteurs.messages += 2; }
void Combat::apprendre(const Message& m) {
  Escouade& e = E[size_t(m.escouade)]; Soldat& de = S[size_t(m.de)]; const Point p = m.contact.pos;
  const auto entend = [&](int k) { return k != m.de && S[size_t(k)].vivant() && (!m.cri || dist(S[size_t(k)].pos, de.pos) < R.cri); };
  if (m.type == TypeMessage::Corps) { de.transmis = true; int c = -1; float bd = 30;
    for (int k : e.membres) if (entend(k)) { Soldat& s = S[size_t(k)]; s.corpsSu = m.corps; s.quiViveJusqua = temps + R.quiVive; if (!s.joueur && dist(s.pos, p) < bd) { bd = dist(s.pos, p); c = k; } }
    if (e.couvreur < 0 && e.corps == m.corps) e.couvreur = c;                 // un seul l'accompagne, le plus proche
    return; }
  for (int k : e.membres) if (entend(k) && !S[size_t(k)].joueur) { S[size_t(k)].fouille = true; S[size_t(k)].fouilleBut = {1e9f, 0, 0}; } }
bool Combat::tacheCorps(int id) {
  Soldat& s = S[size_t(id)]; Intention& i = s.intention; if (s.escouade < 0) return false;
  Escouade& e = E[size_t(s.escouade)];
  if (s.examen >= 0) { const Point c = S[size_t(s.examen)].pos; const float d = dist(s.pos, c); i.geste = Geste::Examiner; i.viser = true;
    if (s.examenA < 0 && d > R.corpsPres && temps < s.examenLimite) { aller(id, c, d > 12 ? R.tactique : R.marche, nullptr); const Point v = i.vitesse > 0 ? vers(s.pos, i.destination) : vers(s.pos, c); i.regard = biais(v, int(temps / R.corpsRegard) & 1 ? 1.f : -1.f); return true; }   // il approche en regardant à gauche et à droite
    if (s.examenA < 0) s.examenA = temps;
    const float t = temps - s.examenA; const Point v = d > 0.1f ? vers(s.pos, c) : s.regard; i.accroupi = true; i.regard = t < R.corpsExamen ? v : gauche(v) * (t < R.corpsExamen + R.corpsRegard ? 1.f : -1.f);
    if (t < R.corpsExamen + 2 * R.corpsRegard) return true;
    s.examen = -1; e.corps = -1; e.couvreur = -1; e.fouilleCentre = c; e.fouilleJusqua = temps + R.fouilleDuree; e.fouilles.clear(); s.fouille = true; s.fouilleBut = {1e9f, 0, 0};                                   // mort confirmée : on cherche qui a fait ça, sans savoir où il est
    Message g; g.type = TypeMessage::Fouille; g.de = id; g.escouade = s.escouade; g.contact.pos = c; g.cri = true; g.livreA = temps + R.criDelai; file_.push_back(g); g.cri = false; g.livreA = temps + R.radioMax; file_.push_back(g); compteurs.messages += 2; return true; }
  if (e.corps < 0 || s.corpsSu != e.corps) return false;
  const Point c = S[size_t(e.corps)].pos; i.viser = true; i.geste = Geste::Observer;                                                   // les autres s'arrêtent, tournés vers l'extérieur
  if (id == e.couvreur && dist(s.pos, c) > 6) { aller(id, c, R.tactique, nullptr); i.regard = i.vitesse > 0 ? vers(s.pos, i.destination) : vers(s.pos, c); return true; }
  i.accroupi = true; i.regard = dist(s.pos, c) > 0.5f ? vers(c, s.pos) : s.regard; return true; }
void Combat::chercher(int id) {                                          // d'une cachette à l'autre autour du corps ; personne ne reprend un endroit déjà vu
  Soldat& s = S[size_t(id)]; Intention& i = s.intention; Escouade& e = E[size_t(s.escouade)]; i.geste = Geste::Fouiller; i.viser = true; i.regard = s.regard;
  if (temps > e.fouilleJusqua) { s.fouille = false; return; }
  if (s.fouilleBut.x > 1e8f) { s.fouilleA = -1; tmpAbris_.clear(); T.abris(e.fouilleCentre, R.fouilleRayon, tmpAbris_); int libres = 0; const Point sens = unite(Point{tirage(s.alea) - 0.5f, 0, tirage(s.alea) - 0.501f}); Point p = e.fouilleCentre + sens * (R.fouilleRayon * (0.3f + 0.7f * tirage(s.alea)));   // deux instructions : l'ordre des tirages ne dépend plus du compilateur
   
    for (const Abri& a : tmpAbris_) if (std::find(e.fouilles.begin(), e.fouilles.end(), cle(a.pos.x, a.pos.z, 5)) == e.fouilles.end() && tirage(s.alea) * float(++libres) < 1) p = a.pos;
    e.fouilles.push_back(cle(p.x, p.z, 5)); s.fouilleBut = p; s.examenLimite = temps + 6 + dist(s.pos, p); s.fouilleAttente = R.fouilleRegardMin + (R.fouilleRegardMax - R.fouilleRegardMin) * tirage(s.alea); }
  if (s.fouilleA < 0 && dist(s.pos, s.fouilleBut) > 1.2f && temps < s.examenLimite) { aller(id, s.fouilleBut, R.marche, nullptr); if (i.vitesse > 0) i.regard = vers(s.pos, i.destination); return; }
  if (s.fouilleA < 0) { s.fouilleA = temps; s.menaceAbri = s.regard; }                                                                // menaceAbri sert ici de cap d'arrivée : aucun abri n'est tenu pendant la fouille
  const float t = (temps - s.fouilleA) / s.fouilleAttente; i.regard = biais(unite(plat(s.menaceAbri)), t < 0.4f ? 1.73f : t < 0.8f ? -1.73f : 0.f); if (t >= 1) s.fouilleBut = {1e9f, 0, 0}; }

// ---------------------------------------------------------------- nettoyage de pièce
int Combat::piece(const std::vector<Point>& contour, const std::vector<Porte>& portes, const std::vector<Porte>& battants) {
  if (contour.size() < 3 || portes.empty()) return -1;
  Piece p; p.contour = contour; p.portes = portes; for (Porte& q : p.portes) q.dedans = unite(plat(q.dedans)); for (Point c : contour) p.centre = p.centre + c * (1 / float(contour.size()));
  float x0 = 1e9f, x1 = -1e9f, z0 = 1e9f, z1 = -1e9f; for (Point c : contour) { x0 = std::min(x0, c.x); x1 = std::max(x1, c.x); z0 = std::min(z0, c.z); z1 = std::max(z1, c.z); }
  const float maille = std::max(0.75f, std::max(x1 - x0, z1 - z0) / 40);
  for (float x = x0 + maille / 2; x < x1; x += maille) for (float z = z0 + maille / 2; z < z1; z += maille) { const Point q{x, contour[0].y, z}; if (!dedans(contour, q, 0.35f)) continue;
    bool libre = false; for (Point d : {Point{0.3f, 0, 0}, Point{-0.3f, 0, 0}, Point{0, 0, 0.3f}, Point{0, 0, -0.3f}}) libre |= T.vue(ras(q), ras(q + d)); for (const Porte& o : battants) { const Point v = plat(q - o.pos); libre &= !(std::fabs(dot(v, o.dedans)) < o.largeur * 0.5f + 0.1f && std::fabs(std::fabs(dot(v, gauche(o.dedans))) - o.largeur * 0.5f) < 0.22f); }
    if (libre) p.recoins.push_back(q); }                     // un point pris dans un meuble, ou là où se rabat un battant de porte, n'est pas à voir
  p.maille = maille; p.vus.assign(p.recoins.size(), 0); p.tenuA.assign(p.recoins.size(), -1e9f); p.reste = int(p.recoins.size()); pieces.push_back(p); return int(pieces.size()) - 1; }
void Combat::nettoyer(int ie, const std::vector<int>& l, Point commandant) {
  if (l.empty()) return;
  Ordre o; o.type = TypeOrdre::Nettoyer; o.posture = Posture::Agressive; o.pieces = l; o.cible = pieces[size_t(l[0])].portes[0].pos; ordonner(ie, o, commandant); }
Point Combat::domination(const Piece& p, const Porte& q, int rang) const {        // en croix : l'homme posté à gauche prend le coin droit. Deux aux coins proches, deux à mi-profondeur le long des murs
  const Point ent = q.escalier ? q.dedans * -1.f : q.dedans, lat = gauche(ent) * ((rang & 1) ? 1.f : -1.f); const auto coin = [&](Point d) { Point r = p.contour[0]; for (Point c : p.contour) if (dot(c, d) > dot(r, d)) r = c; return r; };
  const Point a = coin(lat - ent * 0.35f), b = coin(lat + ent * 0.35f), v = rang < 2 ? a : a + (b - a) * 0.5f; return v + vers(v, p.centre) * std::min(1.4f, dist(v, p.centre)); }
void Combat::voirPiece(int id) {
  const Soldat& s = S[size_t(id)]; const Escouade& e = E[size_t(s.escouade)]; if (e.piece < 0 || e.phase == 0) return;
  Piece& p = pieces[size_t(e.piece)]; const Point o = oeil(s.pos, s.accroupi);
  for (size_t k = 0; k < p.recoins.size(); ++k) { if (p.vus[k] && temps - p.tenuA[k] < 0.25f) continue;                                // un coup d'œil net pour voir un recoin, le coin de l'œil suffit pour le tenir
    const Point v = plat(p.recoins[k] - s.pos); const float d = norme(v); if (d > 20 || (d > 1 && dot(v, s.regard) < (p.vus[k] ? R.vueCone : R.vueNette) * d) || !vue(o, ras(p.recoins[k]))) continue;
    p.tenuA[k] = temps; if (!p.vus[k]) { p.vus[k] = 1; --p.reste; } } }
void Combat::conduirePiece(Escouade& e) {
  const auto dehors = [&] { for (int k : e.membres) S[size_t(k)].entree = -1; e.verificateur = -1; };
  if (e.piece < 0) { for (int k : e.ordre.pieces) if (pieces[size_t(k)].etat == EtatPiece::Inconnue) { e.piece = k; break; }
    if (e.piece < 0) { dehors(); if (!e.ordre.pieces.empty()) e.ordre.cible = pieces[size_t(e.ordre.pieces.back())].centre; e.ordre.type = e.effectif = TypeOrdre::Tenir; return; }                                     // tout est vu : on tient la dernière
    e.phase = 0; e.phaseA = temps; const Piece& p = pieces[size_t(e.piece)]; e.porte = 0; for (size_t k = 1; k < p.portes.size(); ++k) if (dist(p.portes[k].pos, S[size_t(e.chef)].pos) < dist(p.portes[size_t(e.porte)].pos, S[size_t(e.chef)].pos)) e.porte = int(k); dehors(); }
  Piece& p = pieces[size_t(e.piece)]; const Porte& q = p.portes[size_t(e.porte)]; int n = 0, places = 0, pres = 0; for (int k : e.membres) n += S[size_t(k)].vivant() && S[size_t(k)].entree >= 0;
  if (e.phase == 0) {
    if (n < 4) for (int k : e.membres) { Soldat& s = S[size_t(k)]; if (n >= 4) break; if (!s.vivant() || s.joueur || s.entree >= 0) continue; int rang = 0; for (bool pris = true; pris; rang += pris) { pris = false; for (int j : e.membres) pris |= S[size_t(j)].vivant() && S[size_t(j)].entree == rang; } s.entree = rang; ++n; }
    for (int k : e.membres) if (S[size_t(k)].vivant() && S[size_t(k)].entree >= 0) { const Soldat& s = S[size_t(k)]; places += dist(s.pos, q.pos) < 4 && s.intention.vitesse == 0 && s.munitions > 0.5f; pres += dist(s.pos, q.pos) < 5; }
    if (n && (places == n || (pres && temps - e.phaseA > R.pieceAttente + 0.4f * dist(S[size_t(e.chef)].pos, q.pos) && places))) { e.phase = 1; e.phaseA = temps; for (int k : e.membres) if (S[size_t(k)].entree >= 0) { S[size_t(k)].route.clear(); S[size_t(k)].but = {1e9f, 0, 0}; S[size_t(k)].replanifier = 0; } } return; }
  if (!n) { e.phase = 0; e.phaseA = temps; return; }                      // tous tombés : quatre autres reprennent depuis la porte
  std::vector<size_t> repris; const float pas = p.maille * 1.1f;            // un recoin vu, que plus personne ne regarde, voisin d'un recoin inconnu : quelqu'un a pu s'y glisser
  for (size_t k = 0; k < p.recoins.size(); ++k) if (p.vus[k] && temps - p.tenuA[k] > 0.7f) for (size_t j = 0; j < p.recoins.size(); ++j) if (!p.vus[j] && dist(p.recoins[k], p.recoins[j]) < pas) { repris.push_back(k); break; }
  for (size_t k : repris) { p.vus[k] = 0; ++p.reste; }
  bool ennemi = false; for (int k : e.membres) if (S[size_t(k)].vivant()) for (const Contact& c : S[size_t(k)].contacts) ennemi |= c.cible >= 0 && temps - c.vuA < 20 && dedans(p.contour, c.pos, 0);
  if (e.phase == 1) { bool arrives = temps - e.phaseA > R.pieceEcart * float(n); for (int k : e.membres) { const Soldat& s = S[size_t(k)]; if (s.vivant() && s.entree >= 0) arrives &= dedans(p.contour, s.pos, 0) && s.intention.vitesse == 0; } if (arrives || temps - e.phaseA > (q.escalier ? 16.f : 8.f)) { e.phase = 2; e.phaseA = temps; } return; }
  const bool fini = !p.reste && !ennemi, tard = temps - e.phaseA > R.pieceDuree; if (fini || tard) { p.etat = fini ? EtatPiece::Claire : EtatPiece::Incomplete; compteurs.piecesClaires += fini; e.piece = -1; dehors(); return; }
  float bd = 1e9f; int qui = -1; Point ou; for (size_t k = 0; k < p.recoins.size(); ++k) if (!p.vus[k]) for (int j : e.membres) if (S[size_t(j)].vivant() && S[size_t(j)].entree >= 0) { const float d = dist(S[size_t(j)].pos, p.recoins[k]) - (j == e.verificateur ? 2.f : 0.f); if (d < bd) { bd = d; qui = j; ou = p.recoins[k]; } }
  e.verificateur = qui; e.aVerifier = ou; }                                // un seul bouge vers le recoin caché le plus proche, les autres couvrent
bool Combat::tachePiece(int id, const Contact* m, float dt) {
  Soldat& s = S[size_t(id)]; Intention& i = s.intention; const Escouade& e = E[size_t(s.escouade)]; if (e.piece < 0) return false;
  const Piece& p = pieces[size_t(e.piece)]; const Porte& q = p.portes[size_t(e.porte)]; const Point lat = gauche(q.dedans); const bool dansPiece = dedans(p.contour, s.pos, 0);
  i.geste = Geste::Nettoyer; i.viser = true; i.regard = s.regard; if (s.aAbri) lacherAbri(s);
  if (s.entree < 0) { if (m) return false;                                // les autres gardent la porte, dos à la pièce
    int rang = 0; for (int k : e.membres) { if (k == id) break; rang += S[size_t(k)].vivant() && S[size_t(k)].entree < 0; } const float c = (rang & 1) ? 1.f : -1.f;
    const Point g = q.pos - q.dedans * (3 + float(rang / 2) * 2) + lat * (c * (q.largeur / 2 + 2)); i.regard = unite(q.dedans * -1.f + lat * (c * 0.6f)); if (!poster(id, g, R.tactique)) i.regard = i.vitesse > 0 ? vers(s.pos, i.destination) : i.regard; else i.accroupi = true; return true; }
  if (e.phase == 0) { if (m && m->visible) return false;
    const float c = (s.entree & 1) ? -1.f : 1.f; const Point g = q.escalier ? q.pos - q.dedans * 0.8f + vers(q.pos, q.haut) * (0.3f + 0.9f * float(s.entree)) : q.pos - q.dedans * 0.8f + lat * (c * (q.largeur / 2 + 0.5f + float(s.entree / 2) * 1.1f));                                                             // de part et d'autre, jamais dans l'axe
    if (!poster(id, g, dist(s.pos, q.pos) > 15 ? R.course : R.tactique)) { if (i.vitesse > 0) i.regard = vers(s.pos, i.destination); return true; }
    i.recharger = s.munitions <= 0.5f; i.regard = q.escalier ? vers(s.pos, q.haut) : s.entree < 2 ? unite(lat * -c + q.dedans * 0.5f) : unite(lat * c - q.dedans * 0.5f); return true; }
  if (e.phase == 1 && temps - e.phaseA < R.pieceEcart * float(s.entree)) return true;
  const Point d = domination(p, q, s.entree); const bool verifie = e.phase == 2 && id == e.verificateur && !(m && m->visible);
  const bool suit = e.phase == 2 && m && !m->visible && dedans(p.contour, m->pos, 0) && dist(s.pos, m->pos) > 1.5f && s.entree == 0;                                                                          // un ennemi connu, caché dans la pièce : on va le chercher
  const Point but = suit ? m->pos : verifie ? e.aVerifier : e.phase == 1 && !dansPiece ? q.pos + q.dedans * 1.2f : d;
  if (q.escalier && e.phase == 1 && !dansPiece) { aller(id, q.haut, R.tactique, nullptr); i.regard = i.vitesse > 0 ? vers(s.pos, i.destination) : vers(s.pos, q.haut); if (m && m->visible) tirer(id, *m, dt); return true; }   // l'un derrière l'autre dans la volée
  if (suit || verifie || (e.phase == 1 && dist(s.pos, d) > 1.2f)) { if (e.phase == 1 && !dansPiece) { i.destination = dist(plat(s.pos) - q.dedans * dot(plat(s.pos), q.dedans), plat(q.pos) - q.dedans * dot(plat(q.pos), q.dedans)) > q.largeur * 0.3f ? q.pos - q.dedans * 0.6f : but; i.vitesse = R.tactique; } else aller(id, but, e.phase == 1 ? R.tactique : R.marche, nullptr); }
  const float t = temps - std::floor(temps / 3) * 3; const Point centre = dist(s.pos, p.centre) > 0.5f ? vers(s.pos, p.centre) : s.regard;
  i.regard = suit ? vers(s.pos, m->pos) : verifie ? vers(s.pos, e.aVerifier) : i.vitesse > 0 ? vers(s.pos, i.destination) : biais(centre, t < 1 ? 0.f : t < 2 ? 0.8f : -0.8f);
  if (m && m->visible) tirer(id, *m, dt);                                 // il tire sans s'arrêter dans la porte
  return true; }

// ---------------------------------------------------------------- explosifs
void Combat::explosif(Point ou, float rayon, float delai) {
  const float zone = rayon + R.explosifMarge; const Point p{ou.x, ou.y + 0.3f, ou.z}; std::vector<int> voient;
  const auto alerter = [&](int id, float retard) { Soldat& s = S[size_t(id)]; if (s.fuirJusqua > temps && s.explosionA <= temps + delai) return;                       // déjà en train de fuir ce qui éclate avant
    s.explosif = ou; s.explosifRayon = rayon; s.fuirA = temps + retard + R.reactionMin + (R.reactionMax - R.reactionMin) * tirage(s.alea); s.explosionA = temps + delai; s.fuirJusqua = s.explosionA + R.explosifSuite; s.prochain = std::min(s.prochain, s.fuirA); };
  for (size_t i = 0; i < S.size(); ++i) { const Soldat& s = S[i]; const float d = dist(s.pos, ou); if (!s.present() || s.joueur || d > zone * 1.5f) continue;
    if (d < R.vuePres || (dot(vers(s.pos, ou), s.regard) > R.vueCone && vue(oeil(s.pos, s.accroupi), p))) { voient.push_back(int(i)); alerter(int(i), 0); } }
  for (int v : voient) { const Soldat& a = S[size_t(v)]; if (a.escouade < 0) continue; for (int k : E[size_t(a.escouade)].membres) { const Soldat& s = S[size_t(k)]; if (s.present() && !s.joueur && s.fuirJusqua < temps && dist(s.pos, ou) < zone * 1.5f && dist(s.pos, a.pos) < R.cri) alerter(k, R.criDelai); } }
}
bool Combat::fuirExplosif(int id) {                               // un abri atteignable à temps et hors de vue de l'engin, sinon courir à l'opposé
  Soldat& s = S[size_t(id)]; Intention& i = s.intention; if (temps < s.fuirA) return false;
  if (temps >= s.fuirJusqua) { s.fuirA = 1e9f; return false; }
  i.geste = Geste::Fuir; const Point e = s.explosif, loin = dist(s.pos, e) > 0.1f ? vers(e, s.pos) : s.regard; const float zone = s.explosifRayon + R.explosifMarge, d = dist(s.pos, e), reste = s.explosionA - temps;
  const auto cache = [&](Point p) { return !vue(oeil(p, true), {e.x, e.y + 0.3f, e.z}); };
  if (reste <= 0 || d > zone || (d > 2 && s.vitesse < 0.5f && cache(s.pos))) { i.accroupi = true; i.regard = vers(s.pos, e); return true; }                                // assez loin, ou protégé : à terre
  if (!s.aAbri || dist(s.abri.pos, s.pos) > R.course * reste || !cache(s.abri.pos)) { lacherAbri(s); if (chercherAbri(id, s.pos + loin * (zone * 0.5f), zone, {e.x, e.y - 1.3f, e.z}, false) && dist(s.abri.pos, s.pos) > R.course * reste) lacherAbri(s); }
  Point but = s.aAbri ? s.abri.pos : s.pos + loin * (zone - d + 2);
  if (!s.aAbri) for (float g : {0.f, 0.6f, -0.6f, 1.5f, -1.5f}) { const Point p = s.pos + biais(loin, g) * (zone - d + 2); if (vue(oeil(s.pos, true), oeil(p, true))) { but = p; break; } }
  if (dist(but, s.but) > 2) { s.route.clear(); s.replanifier = 0; } aller(id, but, R.course, nullptr); if (i.vitesse == 0) { i.destination = but; i.vitesse = R.course; } i.regard = vers(s.pos, i.destination); return true;
}
bool Combat::grenader(int id, const Contact& c) {                 // sur un ennemi repéré puis perdu derrière un abri : jamais au hasard, jamais près d'un des siens
  Soldat& s = S[size_t(id)]; if (s.escouade < 0) return false; Escouade& e = E[size_t(s.escouade)]; const float d = dist(s.pos, c.pos);
  if (c.visible || !c.confirme || temps - c.vuA < 1.5f || temps - c.vuA > 10 || temps - e.grenadeA < R.grenadePause || d < R.grenadeMin || std::fabs(c.pos.y - s.pos.y) > 1.5f || d > R.grenadeMax || e.ordre.posture == Posture::Discrete) return false;
  for (size_t k = 0; k < S.size(); ++k) { const Soldat& a = S[k]; if (int(k) != id && a.vivant() && !ennemis(s.camp, a.camp) && dist(a.pos, c.pos) < R.grenadeMin) return false; }
  Point haut = (s.pos + c.pos) * 0.5f; haut.y = d * 0.25f + 1.5f; if (!vue(oeil(s.pos, false), haut) || !vue(haut, {c.pos.x, c.pos.y + 1.5f, c.pos.z})) return false;                                                        // la cloche doit passer : flèche d'un quart de la portée à 45°
  e.grenadeA = temps; Intention& i = s.intention; i.geste = Geste::Appuyer; i.grenade = i.viser = true; i.regard = vers(s.pos, c.pos); i.tirSur = c.pos; ++compteurs.grenades; return true;
}
}  // namespace wr::ai

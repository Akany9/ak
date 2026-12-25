// La foule : ce que chaque civil sent, ce qu'il en fait selon son tempérament, et comment la peur passe de l'un à l'autre. Aucune trigonométrie.
#include "wr_combat_interne.hpp"

namespace wr::ai {
float Foule::hasard() { return tirage(alea_); }
void Foule::naitre(int id, uint32_t g) {                          // âge de 18 à 75 ans : l'allure baisse après 45 ; un sur cinq est pressé
  Civil& c = C[size_t(id)]; c.t = personal(civilian(g), g); const float age = 46.5f + 28.5f * grain(g, 21); c.presse = age < 60 && grain(g, 22) > 0.6f; c.allure = (1 - 0.011f * std::max(0.f, age - 45)) * (1 + 0.08f * grain(g, 23)) * (c.presse ? 1.18f : 1.f); c.conduit = grain(g, 24) > -0.1f; }   // un peu plus d'un sur deux sait conduire, DÉCLARÉ
void Foule::liberer(Civil& c) { if (c.point >= 0) P[size_t(c.point)].occupant = -1; c.point = -1; }
void Foule::frayeur(int id, float p, Point source) { Civil& c = C[size_t(id)]; if (c.etat == EtatCivil::Mort || c.auVolant || p <= c.panique) return; c.danger = source; c.recu = std::max(c.recu, p); c.vague = 0; if (c.reagitA > 1e8f) c.reagitA = temps + (R.reactionMin + (R.reactionMax - R.reactionMin) * hasard()) * c.t.reaction; }
void Foule::bruit(Point p, bool tir, float portee) {              // un tir tout près fait paniquer, au loin il inquiète ; un simple bruit ne fait jamais plus que lever la tête, ou reculer s'il est au pied
  const float l = portee > 0 ? portee : tir ? R.ouieTir : R.ouieBruit;
  for (Civil& c : C) { const float d = dist(c.pos, p); if (c.auVolant || d > l || (c.etat == EtatCivil::Fuite && !tir)) continue; const float k = d / l, peur = tir ? (1.25f - 0.75f * k) * c.t.nerve(1.12f, 0.88f) : d < 4 ? 0.5f : 0.42f - 0.15f * k;
    if (tir && d < R.temoinTir) temoigner(c, p);
    if (peur <= c.panique * 0.8f) continue; c.danger = p; c.grave = c.grave || tir; c.recu = std::max(c.recu, u01(peur)); c.vague = 0;
    if (c.reagitA > 1e8f) c.reagitA = temps + (R.reactionMin + (R.reactionMax - R.reactionMin) * hasard()) * c.t.reaction; }
}
void Foule::crier(int id) {                                       // il prend peur : ceux qui sont autour en prennent leur part, une fois ; à chaque bouche la nouvelle s'use
  Civil& c = C[size_t(id)]; if (temps - c.crieA < R.criPause || c.vague > 4) return; c.crieA = temps; ++contagions; const float r = R.contagion + R.contagionTimide * (1 - c.t.bravery); float force = 0.95f; for (int k = 0; k < c.vague; ++k) force *= 0.8f;
  for (size_t j = 0; j < C.size(); ++j) { Civil& o = C[j]; if (int(j) == id || o.etat == EtatCivil::Mort || o.etat == EtatCivil::Fuite || o.etat == EtatCivil::Voiture) continue; const float d = dist(o.pos, c.pos); if (d > r) continue; const float p = u01(std::max(o.panique, o.recu) + force * (1 - 0.6f * d / r) * o.t.nerve(1.3f, 0.7f)); if (p <= std::max(o.panique, o.recu)) continue;
    o.recu = p; o.danger = c.danger; if (o.reagitA > 1e8f) { o.vague = uint8_t(c.vague + 1); o.reagitA = temps + (0.15f + 0.45f * hasard()) * o.t.reaction; } } }
void Foule::sentir(Civil& c, float dt) {                          // ce qu'il voit : une arme sortie, une arme sur lui, quelqu'un qui court, un mort. Il faut que ce soit devant lui, ou tout près
  float veut = 0; Point ou; const auto voit = [&](Point p, float d) { return (d < 4 || dot(vers(c.pos, p), c.regard) > 0.17f) && T.vue(oeil(c.pos, false), oeil(p, false)); };
  for (const Menace& m : menaces) { const float d = dist(m.pos, c.pos); if (d > 25 || d < 0.05f) continue; const float vise = m.vise && dot(m.regard, vers(m.pos, c.pos)) > 0.985f ? c.t.nerve(0.95f, 0.66f) : 0.f, p = std::max({vise, m.sortie ? 0.74f * (1.15f - d / 25) * c.t.nerve(1.15f, 0.8f) : 0.f, m.vitesse > 4 && d < 10 ? 0.30f : 0.f}); if (p > veut && voit(m.pos, d)) { veut = p; ou = m.pos; } }
  if (!c.vuCorps) for (const Point& m : corps) { const float d = dist(m, c.pos); if (d < 14 && 0.85f > veut && voit(m, d)) { veut = c.t.nerve(1.f, 0.62f); ou = m; c.vuCorps = true; } }
  if (veut > 0.6f) temoigner(c, ou);
  if (veut > c.panique) { c.danger = ou; c.panique += (std::min(1.f, veut) - c.panique) * std::min(1.f, dt * 3.5f / c.t.reaction); if (veut > 0.95f || c.vuCorps) c.panique = std::max(c.panique, std::min(veut, 1.f)); c.vague = 0; }
  else if (c.recu <= 0) c.panique = std::max(0.f, c.panique - dt * R.oubli * (dist(c.pos, c.danger) > R.distanceFuite * 0.6f ? 2.f : 1.f) * c.t.nerve(0.8f, 1.6f));
}
void Foule::temoigner(Civil& c, Point ou) { if (c.etat == EtatCivil::Previent && c.parleA > 0) return; if (!c.temoin && temps - c.vuA < 60 && c.vuA > 0 && dist(ou, c.vuOu) < 40) return; c.temoin = true; c.vuOu = ou; c.vuA = temps; }   // la même affaire ne se raconte pas deux fois dans la minute
bool Foule::prevenir(int id) {                                    // il a vu, il est hors de portée et s'est repris : le brave et le prudent vont le dire, le craintif rentre chez lui
  Civil& c = C[size_t(id)]; if (!c.temoin) return false; if (temps - c.vuA > 120 || hasard() > 0.15f + 0.45f * c.t.bravery + 0.35f * c.t.care(0, 1)) { c.temoin = false; return false; }
  int q = -1; float br = R.secoursLoin; for (size_t i = 0; i < secours.size(); ++i) { const Secours& s = secours[i]; if (dist(s.pos, c.vuOu) < R.secoursDanger) continue; const float l = dist(s.pos, c.pos) * (dot(vers(c.pos, s.pos), vers(c.pos, c.vuOu)) > 0.7f ? 1.8f : 1.f); if (l >= br) continue;   // jamais ceux qui y sont déjà, et plutôt ailleurs que du côté du danger
    int deja = 0; for (const Civil& o : C) deja += o.etat == EtatCivil::Previent && o.secours == s.id; if (deja >= 2) continue; br = l; q = int(i); }
  if (q < 0) { c.temoin = false; return false; } liberer(c); c.etat = EtatCivil::Previent; c.secours = secours[size_t(q)].id; c.but = secours[size_t(q)].pos; c.vitesse = R.fuite * 0.68f * std::min(1.f, c.allure); c.parleA = 0; c.traverse = false; c.attendA = 0; c.jusqua = temps + 90; c.regard = vers(c.pos, c.but); return true;
}
bool Foule::versVoiture(int id) {                                 // la plus proche, que personne ne vise, où il sera avant le danger ; jamais en passant devant lui
  Civil& c = C[size_t(id)]; c.voitureA = temps + 1.5f; int q = -1; float br = 1e9f; for (const VoitureLibre& v : voitures) { const float l = dist(c.pos, v.porte), e = dist(v.porte, c.danger); if (l > R.voitureLoin || l > br || e < 8 || e < l * 0.8f + 4 || (l > 4 && dot(vers(c.pos, v.porte), vers(c.pos, c.danger)) > 0.35f)) continue; bool prise = false; for (const Civil& o : C) prise |= o.etat == EtatCivil::Voiture && o.voiture == v.id; if (prise) continue; br = l; q = v.id; c.but = v.porte; }
  if (q < 0) return false; c.etat = EtatCivil::Voiture; c.voiture = q; c.regard = vers(c.pos, c.but); c.jusqua = temps + 12; return true;
}
void Foule::descendu(int id, Point danger) { Civil& c = C[size_t(id)]; if (c.etat == EtatCivil::Mort) return; c.auVolant = false; c.voiture = -1; c.voitureA = temps + 30; c.etat = EtatCivil::Fuite; c.danger = danger; c.grave = true; c.panique = std::max(c.panique, 0.9f); c.vitesse = R.fuite * (0.75f + 0.25f * std::min(1.1f, c.allure)); c.but = c.pos + vers(danger, c.pos) * 12; c.refugeA = temps + 2; c.reagitA = 1e9f; c.recu = 0; c.prochain = temps; c.trottoir = -1; }
void Foule::suite(int id) {                                       // au calme : le prochain bout de trottoir, ou parfois un arrêt
  Civil& c = C[size_t(id)]; const int avant = c.point; const bool sort = c.etat == EtatCivil::Occupe && avant >= 0; liberer(c); c.etat = EtatCivil::Marche; c.vitesse = R.marche * c.allure * (pluie ? 1.25f : 1.f); c.attendA = 0; c.traverse = false;
  const auto prendre = [&](float rayon, bool abri) { int choix = -1; float br = 1e9f; for (size_t i = 0; i < P.size(); ++i) { const PointInteret& p = P[i]; if (p.occupant >= 0 || int(i) == avant || (abri && p.type != TypePoint::Abri && p.type != TypePoint::Adosse) || (!abri && p.type == TypePoint::Abri)) continue; const float l = dist(p.pos, c.pos); if (l > rayon) continue;
      const float d = l * (0.4f + 1.2f * hasard()) * (p.autre >= 0 && P[size_t(p.autre)].occupant >= 0 ? 0.35f : 1.f); if (d < br) { br = d; choix = int(i); } }   // quelqu'un attend en face : on va lui parler
    if (choix < 0) return false; c.point = choix; P[size_t(choix)].occupant = id; c.but = P[size_t(choix)].pos; return true; };
  if (N.empty()) { if (!prendre(1e9f, false)) { c.vitesse = 0; c.jusqua = temps + 2; } return; }
  if (pluie && !c.presse && prendre(45, true)) return;
  if (!sort && !c.presse && hasard() < R.arret + R.arretPlus * c.t.senses(0, 1) && prendre(28, false)) return;
  if (c.trottoir < 0 || dist(N[size_t(c.trottoir)].pos, c.pos) > 6) { int q = -1; float br = 1e9f; for (size_t i = 0; i < N.size(); ++i) if (const float d = dist(N[i].pos, c.pos) * (0.8f + 0.4f * hasard()); d < br) { br = d; q = int(i); } c.trottoir = q; c.precedent = -1; c.but = N[size_t(q)].pos; return; }
  const Trottoir& n = N[size_t(c.trottoir)]; int choix = -1; float best = -1e9f; for (size_t k = 0; k < n.voisins.size(); ++k) { const int v = n.voisins[k]; float s = hasard() + 0.8f * dot(vers(c.pos, N[size_t(v)].pos), c.regard) - (n.traverse[k] ? 0.55f : 0.f) - (v == c.precedent ? 1.6f : 0.f); if (s > best) { best = s; choix = int(k); } }   // tout droit de préférence, il ne traverse pas pour rien
  if (choix < 0) { if (!prendre(1e9f, false)) { c.vitesse = 0; c.jusqua = temps + 2; } return; }
  c.precedent = c.trottoir; c.trottoir = n.voisins[size_t(choix)]; c.but = N[size_t(c.trottoir)].pos; c.regard = vers(c.pos, c.but); if (n.traverse[size_t(choix)]) { c.traverse = true; c.attendA = temps + 0.7f + 1.3f * hasard(); }
}
void Foule::changer(int id) {                                     // sa panique décide de ce qu'il fait ; ce qui est commencé dure un peu
  Civil& c = C[size_t(id)]; if (c.etat == EtatCivil::Voiture) return; const Panic n = panic_level(c.panique, c.t); const float d = dist(c.pos, c.danger); const Point loin = vers(c.danger, c.pos); const auto poser = [&](EtatCivil e, float v, float duree) { liberer(c); c.etat = e; c.vitesse = v; c.jusqua = temps + duree; c.mains = false; c.traverse = false; };
  const float court = R.fuite * (0.75f + 0.25f * std::min(1.1f, c.allure));
  switch (n) {
    case Panic::Panicked: crier(id);
      if (c.etat == EtatCivil::Fuite || c.etat == EtatCivil::Cache || (c.etat == EtatCivil::Fige && temps < c.jusqua) || (c.etat == EtatCivil::Previent && d > 25)) return;
      if (c.etat != EtatCivil::Fige && d < 30 && hasard() < 0.30f * c.t.nerve(1, 0)) { poser(EtatCivil::Fige, 0, 3 + 5 * hasard()); c.regard = loin; return; }   // les jambes coupées : il se recroqueville
      poser(EtatCivil::Fuite, court, 0); c.grave = true; c.refugeA = temps + 1.2f + hasard(); return;
    case Panic::Alarmed: if (c.etat == EtatCivil::Fuite || c.etat == EtatCivil::Cache || (c.etat == EtatCivil::Previent && d > 12)) return; c.grave = false;
      if (c.etat != EtatCivil::Recul && c.etat != EtatCivil::Fige) { bool braque = false; for (const Menace& m : menaces) braque |= m.vise && dist(m.pos, c.pos) < 14 && dot(m.regard, vers(m.pos, c.pos)) > 0.97f; poser(braque ? EtatCivil::Fige : EtatCivil::Recul, braque ? 0 : 1.1f, 2.5f + 2 * hasard()); c.mains = braque || (d < 7 && c.t.bravery < 0.5f); }
      c.regard = vers(c.pos, c.danger); return;
    case Panic::Watchful: if (c.etat == EtatCivil::Marche || c.etat == EtatCivil::Occupe) { poser(EtatCivil::Doute, 0, R.doute * (0.7f + 0.6f * hasard())); } if (c.etat == EtatCivil::Doute) c.regard = vers(c.pos, c.danger); return;
    case Panic::Calm: break; }
}
void Foule::pas(float dt) {
  temps += dt;
  for (size_t k = 0; k < C.size(); ++k) { Civil& c = C[k]; if (c.etat == EtatCivil::Mort || c.auVolant) continue;
    if (temps >= c.reagitA) { c.reagitA = 1e9f; c.panique = std::max(c.panique, c.recu); c.recu = 0; c.prochain = temps; if (panic_level(c.panique, c.t) == Panic::Watchful && c.etat == EtatCivil::Doute) c.jusqua = temps + R.doute; }
    if (temps < c.prochain) continue;
    const float d = dist(c.pos, camera), h = std::min(1.f, temps - c.avant); c.avant = temps; ++evaluations; const bool agite = c.panique > 0.2f || c.etat == EtatCivil::Previent; c.prochain = temps + (d < R.proche ? 0.125f : d < R.moyen ? (agite ? 0.25f : 0.67f) : agite ? 0.67f : 2.f);
    if (d < R.proche || agite) sentir(c, h); changer(int(k)); if (c.etat == EtatCivil::Fuite && c.conduit && temps >= c.voitureA && !voitures.empty() && versVoiture(int(k))) continue;
    switch (c.etat) {
      case EtatCivil::Fuite: { if (dist(c.pos, c.danger) > R.distanceFuite) { c.grave = false; c.etat = EtatCivil::Doute; c.vitesse = 0; c.panique = std::min(c.panique, 0.40f); c.regard = vers(c.pos, c.danger); c.jusqua = temps + R.doute; break; }
        if (temps >= c.refugeA && dist(c.pos, c.danger) > 14 && c.t.care(0, 1) > 0.3f) { c.refugeA = temps + 2; std::vector<Abri> a; T.abris(c.pos + vers(c.danger, c.pos) * 6, R.abriRayon, a); const Abri* m = nullptr; float br = 1e9f; int essais = 0; for (const Abri& q : a) { const float l = dist(q.pos, c.pos); if (l > br || dist(q.pos, c.danger) < 12 || ++essais > 8 || T.vue(oeil(q.pos, true), oeil(c.danger, false))) continue; br = l; m = &q; } if (m) { c.etat = EtatCivil::Cache; c.but = m->pos; c.regard = vers(c.pos, c.but); c.jusqua = temps + 8 + 10 * hasard(); break; } }   // hors de vue du danger, il s'y tasse
        const Point f = vers(c.danger, c.pos), l = gauche(f); Point b = c.pos + f * 12; for (float q : {0.f, 0.6f, -0.6f, 1.5f, -1.5f}) { const Point t = c.pos + unite(f + l * q) * 12; if (T.vue(oeil(c.pos, false), oeil(t, false))) { b = t; break; } } c.but = b; c.regard = vers(c.pos, b); break; }
      case EtatCivil::Cache: if (dist(c.pos, c.but) < 0.7f) { c.vitesse = 0; c.regard = vers(c.pos, c.danger); } if (temps >= c.jusqua && panic_level(c.panique, c.t) != Panic::Panicked) { c.etat = EtatCivil::Doute; c.vitesse = 0; c.jusqua = temps + R.doute; } break;
      case EtatCivil::Recul: c.but = c.pos + vers(c.danger, c.pos) * 3; c.regard = vers(c.pos, c.danger); if (temps >= c.jusqua) { c.vitesse = R.marche * 1.35f; c.mains = false; c.regard = vers(c.danger, c.pos); if (panic_level(c.panique, c.t) < Panic::Alarmed || dist(c.pos, c.danger) > 25) { c.panique = std::min(c.panique, 0.44f); suite(int(k)); } } break;   // quelques pas à reculons, puis il tourne le dos et s'en va
      case EtatCivil::Fige: if (c.mains) c.regard = vers(c.pos, c.danger); if (temps >= c.jusqua && panic_level(c.panique, c.t) < Panic::Alarmed) { c.mains = false; c.etat = EtatCivil::Doute; c.jusqua = temps + R.doute * 0.5f; } break;
      case EtatCivil::Doute: if (temps >= c.jusqua) { if (panic_level(c.panique, c.t) == Panic::Watchful) c.panique = 0.19f; if (!prevenir(int(k))) suite(int(k)); } break;
      case EtatCivil::Previent: { int q = -1; for (size_t i = 0; i < secours.size(); ++i) if (secours[i].id == c.secours) q = int(i);
        if (c.parleA > 0) { if (q >= 0) c.regard = vers(c.pos, secours[size_t(q)].pos); if (temps < c.parleA) break; recits.push_back({int(k), c.secours, c.vuOu, temps - c.vuA, 4 + 0.10f * (temps - c.vuA) + 6 * (1 - c.t.senses(0, 1))}); c.temoin = false; c.vuA = temps; c.parleA = 0; c.panique = std::min(c.panique, 0.19f); suite(int(k)); break; }
        if (q < 0 || temps > c.jusqua) { if (!prevenir(int(k))) suite(int(k)); break; }   // l'homme n'est plus là : il en cherche un autre
        const Point s = secours[size_t(q)].pos; const float l = dist(s, c.pos); if (l < 2.6f) { c.vitesse = 0; c.regard = vers(c.pos, s); c.parleA = temps + R.recit * (0.8f + 0.4f * hasard()); break; }   // il s'arrête à portée de voix, montre d'où il vient et raconte
        if (dist(s, c.but) > 3) c.but = s; c.vitesse = R.fuite * 0.68f * std::min(1.f, c.allure) * (l < 9 ? 0.72f + 0.28f * (l - 2.6f) / 6.4f * (2 - (l - 2.6f) / 6.4f) : 1.f); c.regard = vers(c.pos, c.but); break; }
      case EtatCivil::Occupe: if (temps >= c.jusqua) suite(int(k)); break;
      case EtatCivil::Marche: if (c.vitesse <= 0) { if (temps >= c.jusqua) suite(int(k)); break; }
        if (dist(c.pos, c.but) < (c.point >= 0 ? 0.6f : 1.4f)) { if (c.point < 0) { suite(int(k)); break; } c.etat = EtatCivil::Occupe; c.vitesse = 0; c.regard = P[size_t(c.point)].cap; const int o = P[size_t(c.point)].autre; const bool deux = o >= 0 && P[size_t(o)].occupant >= 0; c.jusqua = temps + (deux ? 15 : 6) + 20 * hasard(); if (deux) { Civil& q = C[size_t(P[size_t(o)].occupant)]; if (q.etat == EtatCivil::Occupe) q.jusqua = std::max(q.jusqua, c.jusqua - 1); } } else c.regard = vers(c.pos, c.but); break;
      case EtatCivil::Voiture: { const VoitureLibre* v = nullptr; for (const VoitureLibre& q : voitures) if (q.id == c.voiture) v = &q; if (!v || temps > c.jusqua || dist(v->porte, c.danger) < 5) { descendu(int(k), c.danger); c.voitureA = temps + 5; break; } c.but = v->porte; c.regard = vers(c.pos, c.but); break; }   // on la lui a prise, ou le danger y est déjà
      case EtatCivil::Mort: break;
    } }
}
}  // namespace wr::ai

// Module 4.11 — Logistique physicalisée et contrôle du territoire. AUCUNE ressource n'est transférée instantanément :
// la production d'une faction arrive à son QG, puis voyage par convoi (graphe routier, A*) jusqu'aux avant-postes.
// Un convoi détruit en vue TPS = les troupes de destination tombent à court de munitions. Un pont coupé force un
// nouveau chemin (plus long) ou bloque le convoi, qui repart dès qu'une route se rouvre. Destination perdue : il livre ailleurs. Capture d'avant-postes, renforts (conscrits adultes), brouillard.
#include <algorithm>
#include <cmath>
#include "g1/ia_escouade.hpp"
#include "g1/monde.hpp"
#include "g1/strategie.hpp"

namespace g1 {

static bool capturable(Role r) { return r == Role::AvantPoste || r == Role::QG || r == Role::Mine || r == Role::Radio || r == Role::Banque || r == Role::Depot || r == Role::Caserne || r == Role::Aerodrome || r == Role::BaseNavale || r == Role::Radar; }

static bool recoit(const Monde& m, const Convoi& c, int s) { const Structure& t = m.structures[size_t(s)]; return t.etat != 2 && t.c.faction >= 0 && (m.strat ? m.strat->allies(c.faction, t.c.faction) : t.c.faction == c.faction); }

// Nouvel itinéraire depuis le dernier carrefour franchi ; destination prise ou détruite : le dépôt ami le plus proche par la route.
static bool reprendre(Monde& m, Convoi& c) {
  const int a = c.etape > 0 && c.etape <= int(c.chemin.size()) ? c.chemin[size_t(c.etape - 1)] : m.noeudProche(c.x, c.z); std::vector<int> v; int but = c.destination;
  const auto vers = [&](int s) { return m.chemin(a, m.noeudProche(m.structures[size_t(s)].c.x, m.structures[size_t(s)].c.z), c.faction); };
  if (recoit(m, c, but)) v = vers(but);
  else { double best = 1e30; for (size_t s = 0; s < m.structures.size(); ++s) { const Structure& t = m.structures[s]; if ((t.c.role != Role::QG && t.c.role != Role::Depot && t.c.role != Role::AvantPoste) || t.c.faction != c.faction || t.etat == 2) continue;
      std::vector<int> w = vers(int(s)); if (w.empty()) continue; double L = 0; for (size_t i = 1; i < w.size(); ++i) L += dhypot(m.noeuds[size_t(w[i])].x - m.noeuds[size_t(w[i - 1])].x, m.noeuds[size_t(w[i])].z - m.noeuds[size_t(w[i - 1])].z); if (L < best) { best = L; v.swap(w); but = int(s); } } }
  const bool bloque = c.etat == 3; const auto dire = [&](const char* t) { m.emettre(std::string("{\"type\":\"") + t + "\",\"faction\":" + std::to_string(c.faction) + ",\"destination\":" + std::to_string(but) + "}"); };
  if (v.empty()) { c.etat = 3; if (!bloque) dire("convoi_bloque"); return false; }
  const bool ailleurs = but != c.destination; c.chemin.swap(v); c.etape = 0; c.etat = 0; c.destination = but; if (ailleurs) dire("convoi_deroute"); else if (bloque) dire("convoi_repart"); return true;
}

void Monde::tickLogistique(double dtJeu) {
  const Reglages& R = D.reglages; const bool essai = ticks % 100 == 0;   // un convoi bloqué retente toutes les 5 s
  for (auto& c : convois) {   // déplacement le long du chemin (vitesse en temps de JEU : les convois filent en vue stratégique)
    if (c.etat == 3 && essai) reprendre(*this, c); if (c.etat == 0 && !recoit(*this, c, c.destination)) reprendre(*this, c); if (c.etat != 0) continue; double reste = R.convoiVitesse * dtJeu;
    while (reste > 0 && c.etape < int(c.chemin.size())) {
      const Noeud& nd = noeuds[c.chemin[c.etape]]; double dx = nd.x - c.x, dz = nd.z - c.z, d = dhypot(dx, dz);
      if (c.etape > 0) {   // l'arête empruntée a-t-elle été coupée (pont détruit) ?
        int a = c.chemin[c.etape - 1], b = c.chemin[c.etape]; bool coupee = false;
        for (auto& e : aretes) if (((e.a == a && e.b == b) || (e.a == b && e.b == a)) && e.coupee) coupee = true;
        if (coupee) {
          if (!reprendre(*this, c)) break;
          continue;
        }
      }
      if (d <= reste) { c.x = nd.x; c.z = nd.z; reste -= d; ++c.etape; }
      else { c.x += dx / d * reste; c.z += dz / d * reste; c.lacet = float(datan2(dx, dz)); reste = 0; }
    }
    if (c.etat == 0 && c.etape >= int(c.chemin.size())) {
      c.etat = 1; structures[c.destination].stock[c.bien] += c.quantite;
      emettre("{\"type\":\"convoi_arrive\",\"faction\":" + std::to_string(c.faction) + ",\"destination\":" + std::to_string(c.destination) + ",\"quantite\":" + std::to_string(int(c.quantite)) + "}");
    }
  }
  if (parc) parc->marche(dtJeu / 3600);
  convois.erase(std::remove_if(convois.begin(), convois.end(), [](const Convoi& c) { return c.etat == 1; }), convois.end());
}

static void expedier(Monde& m) {   // horaire : production → QG ; QG → avant-postes en manque ; renforts
  const Reglages& R = m.D.reglages;
  for (size_t fi = 0; fi < m.factions.size(); ++fi) {
    Faction& f = m.factions[fi]; int qg = -1;
    for (size_t s = 0; s < m.structures.size(); ++s) if (m.structures[s].c.role == Role::QG && m.structures[s].c.faction == int(fi) && m.structures[s].etat < 2) { qg = int(s); break; }
    if (qg < 0) for (size_t s = 0; s < m.structures.size(); ++s) if (m.structures[s].c.role == Role::Depot && m.structures[s].c.faction == int(fi) && m.structures[s].etat < 2) { qg = int(s); break; }   // plus de QG : un dépôt prend le relais
    if (qg < 0) continue;
    Structure& Q = m.structures[qg]; float livre = std::min(f.stock[Munitions], 500.f); Q.stock[Munitions] += livre; f.stock[Munitions] -= livre;
    for (size_t s = 0; s < m.structures.size(); ++s) {
      Structure& A = m.structures[s]; if ((A.c.role != Role::AvantPoste && A.c.role != Role::Depot) || int(s) == qg || A.etat == 2 || A.c.faction != int(fi) || A.stock[Munitions] > 800 || Q.stock[Munitions] < R.convoiCharge) continue;
      bool enRoute = false; for (auto& c : m.convois) if (c.destination == int(s) && c.etat == 0) enRoute = true; if (enRoute) continue;
      Convoi c; c.id = m.prochainConvoi++; c.faction = int(fi); c.origine = qg; c.destination = int(s); c.bien = Munitions; c.quantite = R.convoiCharge;
      c.chemin = m.chemin(m.noeudProche(Q.c.x, Q.c.z), m.noeudProche(A.c.x, A.c.z), int(fi)); if (c.chemin.empty()) continue;
      c.x = m.noeuds[c.chemin[0]].x; c.z = m.noeuds[c.chemin[0]].z; Q.stock[Munitions] -= c.quantite; m.convois.push_back(c);
      m.emettre("{\"type\":\"convoi_part\",\"faction\":" + std::to_string(fi) + ",\"destination\":" + std::to_string(s) + "}");
    }
    if (f.effectifs >= 4) {   // renforts : escouade de conscrits ADULTES envoyée vers l'avant-poste le plus menacé
      f.effectifs -= 4; int but = -1; float pire = 1e9f;
      for (size_t s = 0; s < m.structures.size(); ++s) if (m.structures[s].c.role == Role::AvantPoste && m.structures[s].c.faction == int(fi) && m.structures[s].stock[Munitions] < pire) { pire = m.structures[s].stock[Munitions]; but = int(s); }
      const Structure* D = &Q; double dm = 1e30;   // ils sortent de la caserne la plus proche de ce poste, à défaut du QG
      for (auto& s : m.structures) if (s.c.role == Role::Caserne && s.c.faction == int(fi) && s.etat < 2) { const double e = but < 0 ? 0 : dhypot(s.c.x - m.structures[but].c.x, s.c.z - m.structures[but].c.z); if (e < dm) { dm = e; D = &s; } }
      const int arme = f.c.arme.empty() ? 0 : m.D.arme(f.c.arme);
      const int esc = 1000 + int(fi) + int(m.factions.size()) * int(m.renforts++);   // une escouade à elle, pas un numéro partagé par tous les renforts du camp
      for (int k = 0; k < 4; ++k) {
        int u = m.creerUnite(int(fi), D->c.x + m.rng.sym() * 6, D->c.z + D->c.p * 0.5 + 4 + k, arme, false);
        m.unites[u].escouade = esc; m.doter(u, k == 0); if (but >= 0) { m.unites[u].objX = m.structures[but].c.x; m.unites[u].objZ = m.structures[but].c.z + m.structures[but].c.p * 0.5 + 6; }
      }
      m.emettre("{\"type\":\"renforts\",\"faction\":" + std::to_string(fi) + "}");
    }
  }
}
void expedierHoraire(Monde& m) { expedier(m); }

void Monde::tickCapture(double dt) {
  const Reglages& R = D.reglages;
  for (size_t si = 0; si < structures.size(); ++si) {
    Structure& s = structures[si]; if (!capturable(s.c.role)) continue;
    int present = -1; bool conteste = false;
    for (auto& u : unites) {
      if (u.etat == EtatUnite::Mort || dhypot(u.x - s.c.x, u.z - s.c.z) > R.captureRayon) continue;
      if (u.humain && statut != Statut::Commandant && suspicion < 1) continue;   // l'agent incognito ne capture rien
      if (ia && ia->enCoup(u.id)) continue;                                        // venu voler, pas s'installer
      const int camp = s.c.faction >= 0 && strat && strat->allies(u.faction, s.c.faction) ? s.c.faction : u.faction;   // un allié garde le poste, il ne le prend pas
      if (present < 0) present = camp; else if (present != camp) conteste = true;
    }
    if (present < 0 || conteste || present == s.c.faction) { s.capture = std::max(0.f, s.capture - float(dt)); continue; }
    if (s.captureFaction != present) { s.captureFaction = present; s.capture = 0; }
    s.capture += float(dt);
    if (s.capture >= R.captureTemps) {
      int ancien = s.c.faction; s.c.faction = present; s.capture = 0; if (strat) strat->marquer();
      if (ancien >= 0) factions[ancien].nbStructures--; factions[present].nbStructures++;
      for (int j = 0; j < n; ++j) for (int i = 0; i < n; ++i) {   // le territoire alentour (200 m) change de mains
        double x = -taille * 0.5 + (i + 0.5) * cell, z = -taille * 0.5 + (j + 0.5) * cell;
        if (dhypot(x - s.c.x, z - s.c.z) < 200) cellules[size_t(j) * n + i].proprio = int8_t(present);
      }
      emettre("{\"type\":\"capture\",\"structure\":" + std::to_string(si) + ",\"role\":" + std::to_string(int(s.c.role)) + ",\"de\":" + std::to_string(ancien) + ",\"par\":" + std::to_string(present) + "}");
    }
  }
}

void Monde::tickBrouillard() {   // brouillard d'information diégétique : seules les observations confirmées comptent
  const int fj = D.scenario.factionJoueur; const float dtH = float(10 * TICK * echelle / 3600.0);
  for (auto& k : connaissance) k = std::min(1e9f, k + dtH);
  auto voir = [&](double x, double z, double r, float age) {
    int i0 = std::max(0, int((x - r + taille * 0.5) / cell)), i1 = std::min(n - 1, int((x + r + taille * 0.5) / cell));
    int j0 = std::max(0, int((z - r + taille * 0.5) / cell)), j1 = std::min(n - 1, int((z + r + taille * 0.5) / cell));
    for (int j = j0; j <= j1; ++j) for (int i = i0; i <= i1; ++i) {
      double cx = -taille * 0.5 + (i + 0.5) * cell - x, cz = -taille * 0.5 + (j + 0.5) * cell - z; if (cx * cx + cz * cz <= r * r) { float& k = connaissance[size_t(j) * n + i]; k = std::min(k, age); }
    }
  };
  // à vue : soi et ses alliés ; radio et radar : des échos, donc un secteur connu mais rien d'identifié (les contacts sont dans strategie.cpp)
  for (auto& u : unites) if (u.etat != EtatUnite::Mort && (u.faction == fj || (strat && strat->allies(fj, u.faction)))) voir(u.x, u.z, D.reglages.perception, 0);
  const ReglagesStrategie& q = D.reglages.strategie; for (auto& s : structures) if (s.etat < 2 && (s.c.role == Role::Radio || s.c.role == Role::Radar) && (s.c.faction == fj || (strat && strat->allies(fj, s.c.faction)))) voir(s.c.x, s.c.z, s.c.role == Role::Radar ? q.radar : q.radio, 0.5f);
}

}  // namespace g1

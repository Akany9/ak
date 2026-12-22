// Banc de wr_combat : duels, escouades, bataillons, dans une ville tirée au hasard et symétrique. Mesure le déroulement et le temps de calcul.
//   wr_combat_essai <wr_declares.json> <duel|escouade|bataillon> [parties] [hommes par camp] [durée s]
#include "../tests/banc_combat.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>

int main(int c, char** v) {
  if (c < 3) { std::fprintf(stderr, "usage : wr_combat_essai <wr_declares.json> <duel|escouade|bataillon> [parties] [hommes par camp] [durée]\n"); return 2; }
  using namespace banc; std::ifstream f(v[1]); std::stringstream ss; ss << f.rdbuf(); Reglages R; std::string e; if (!chargerReglages(R, ss.str(), e)) { std::fprintf(stderr, "%s\n", e.c_str()); return 1; }
  const std::string mode = v[2]; const bool bat = mode == "bataillon", duel = mode == "duel"; const int parties = c > 3 ? std::atoi(v[3]) : 1, hommes = c > 4 ? std::atoi(v[4]) : duel ? 1 : 8; const float duree = c > 5 ? float(std::atof(v[5])) : 180;
  int gagne[2] = {0, 0}, nul = 0; double temps = 0, ia = 0, pire = 0; long tirs = 0, touches = 0, amis = 0, sans = 0, pasT = 0, aveugles = 0, rayons = 0, chem = 0, mess = 0, perdus = 0, retenus = 0; double err = 0; long gestes[9] = {}; long pertes[2] = {0, 0}; std::vector<double> D;
  for (int k = 0; k < parties; ++k) { const float demi = bat ? 170 : duel ? 40 : 75; const Ville V = Ville::hasard(demi, uint32_t(k + 1) * 2654435761u, 0.006f); Partie P(V, R, uint32_t(k + 1));
    for (int camp = 0; camp < 2; ++camp) { const float s = camp ? 1.f : -1.f; std::vector<int> esc; for (int h = 0; h < hommes; h += 8) { std::vector<Point> p; const int q = h / 8, parRang = 12; const float cx = (float(q % parRang) - float(std::min(parRang, (hommes + 7) / 8) - 1) / 2) * 24, cz = demi - 10 - float(q / parRang) * 9;
        for (int i = h; i < std::min(hommes, h + 8); ++i) p.push_back({-s * (cx + float((i & 3) * 3) - 4.3f), 0, s * (cz - 0.7f - float((i / 4) & 1) * 3)}); esc.push_back(P.C.escouade(camp, p, {0, 0, -s})); }
      if (bat) P.C.bataillon(camp, esc, {0, 0, -s * (demi - 30.7f)}); else for (int q : esc) { Ordre o; o.type = TypeOrdre::Bonds; o.cible = {0, 0, -s * (demi - 12.7f)}; P.C.ordonner(q, o, {0, 0, s * 500}); } }
    float t = 0; while (t < duree && P.vivants(0) && P.vivants(1)) { P.pas(1 / 60.f); t += 1 / 60.f; if (int(t * 60) % 30 == 0) for (const Soldat& s : P.C.S) if (s.vivant()) ++gestes[int(s.intention.geste)];
      if (bat && std::getenv("WR_SUIVI") && int(t * 60) % 600 == 0) { int n[9] = {}; for (const Soldat& s : P.C.S) if (s.vivant()) ++n[int(s.intention.geste)]; std::printf("  %3.0f s : %d / %d vivants ; patr %d obs %d enq %d couv %d appui %d manoeuvre %d rech %d cloue %d decroche %d\n", double(t), P.vivants(0), P.vivants(1), n[0], n[1], n[2], n[3], n[4], n[5], n[6], n[7], n[8]); } }
    const int a = P.vivants(0), b = P.vivants(1); if (!a != !b) ++gagne[a ? 0 : 1]; else ++nul; pertes[0] += hommes - a; pertes[1] += hommes - b; temps += double(t); ia += P.tempsIA; pire = std::max(pire, P.pire); pasT += long(P.durees.size()); D.insert(D.end(), P.durees.begin(), P.durees.end());
    tirs += P.tirs; touches += P.touches; amis += P.amis; sans += P.sansContact; aveugles += P.aveugles; err += P.erreurAveugle; rayons += P.C.compteurs.rayons; chem += P.C.compteurs.chemins; mess += P.C.compteurs.messages; perdus += P.C.compteurs.perdus; retenus += P.C.compteurs.tirsRetenus; }
  std::sort(D.begin(), D.end()); const char* noms[9] = {"patrouille", "observe", "enquête", "gagne un abri", "appuie", "manœuvre", "recharge", "cloué", "décroche"}; long tot = 0; for (long g : gestes) tot += g;
  std::printf("%s, %d contre %d, %d parties : camp A %d, camp B %d, sans vainqueur %d ; durée moyenne %.0f s ; pertes %ld / %ld\n", mode.c_str(), hommes, hommes, parties, gagne[0], gagne[1], nul, temps / parties, pertes[0], pertes[1]);
  std::printf("tirs %ld, au but %.1f %%, sur un allié %ld, sans contact connu %ld ; retenus pour un allié %ld ; tirs à l'aveugle %ld, erreur moyenne %.1f m\n", tirs, tirs ? 100. * double(touches) / double(tirs) : 0., amis, sans, retenus, aveugles, aveugles ? err / double(aveugles) : 0.);
  for (int g = 0; g < 9; ++g) std::printf("%s %.0f %%%s", noms[g], tot ? 100. * double(gestes[g]) / double(tot) : 0., g < 8 ? ", " : "\n");
  std::printf("messages %ld dont perdus %ld ; par pas : rayons %.0f, chemins %.2f ; IA par pas hors navigation : moyenne %.3f ms, 99 %% %.3f ms, pire %.3f ms\n", mess, perdus, double(rayons) / double(pasT), double(chem) / double(pasT), 1000 * ia / double(pasT), 1000 * D[size_t(0.99 * double(D.size() - 1))], 1000 * pire);
}

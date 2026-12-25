// Les armes qui tombent d'une main : lâchées par un bras blessé, reprises une fois pansé, ramassées par le joueur : g1_tests_armes_sol <dossier data>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include "g1/ia_escouade.hpp"
#include "g1/maths.hpp"
#include "g1/monde.hpp"

using namespace g1;
static int echecs = 0, total = 0;
#define VERIFIER(c, ...) do { ++total; if (!(c)) { ++echecs; std::printf("ÉCHEC  "); } else std::printf("ok     "); std::printf(__VA_ARGS__); std::printf("\n"); } while (0)
static std::string lire(const std::string& p) { std::ifstream f(p, std::ios::binary); std::stringstream s; s << f.rdbuf(); return s.str(); }
int main(int argc, char** argv) {
  const std::string D = argc > 1 ? argv[1] : "data"; std::string err; Donnees d; const auto l = [&](const char* n) { return lire(D + "/" + n); };
  if (!chargerDonnees(d, l("materiaux.json").c_str(), l("armes.json").c_str(), l("scenarios/frontiere_1987.json").c_str(), l("reglages.json").c_str(), err, l("vehicules_1987.json").c_str(), nullptr, nullptr, l("conteneurs_1987.json").c_str())) { std::printf("%s\n", err.c_str()); return 1; }
  // un homme à l'écart de l'avant-poste, sans ennemi ; f prépare, g dit quand s'arrêter ; rend la durée en s, -1 si rien n'arrive
  const auto jouer = [&](auto prepare, auto fini, double duree) { Donnees proche = d; proche.reglages.bulleTps = 5000; Monde m(proche); m.guerre.assign(m.guerre.size(), 0); for (int t = 0; t < 20; ++t) m.tick(); int k = -1; for (auto& u : m.unites) if (k < 0 && !u.humain && u.escouade >= 0 && u.poche.arme >= 0) k = u.id; Unite& u = m.unites[size_t(k)]; prepare(m, u); for (int t = 0; t < int(duree * 20); ++t) { m.tick(); if (fini(m, m.unites[size_t(k)])) return (t + 1) / 20.0; } return -1.0; };
  {  // le bras ne tient plus : l'arme longue tombe, il tire au pistolet ; le bras pansé, plus personne en vue, il va la reprendre avec ses cartouches
    int id = -1, longue2 = -1, mun = 0; double loin = 9; bool auSol = false; const double tombe = jouer([&](Monde& m, Unite& u) { id = u.id; longue2 = u.arme; mun = u.munitions; u.bras = 0.8f; m.ia->C.S[size_t(u.id)].alerte = wr::ai::Alerte::Combat; }, [&](Monde& m, Unite& u) { if (m.armesSol.size() == 1 && !auSol) { const ArmeSol& a = m.armesSol[0]; auSol = a.qui == id && a.arme == longue2 && a.munitions == mun; loin = dhypot(a.x - u.x, a.z - u.z); } return auSol && u.poche.t <= 0 && u.poche.arme < 0 && m.D.armes[size_t(u.arme)].poing && u.munitions > 0 && m.gestes.degaines == 1; }, 10);
    VERIFIER(tombe > 0 && tombe < 3 && loin < 0.6, "bras touché : l'arme longue tombe à %.2f m de lui, l'arme de poing est sortie en %.1f s", loin, tombe);
    int m0 = 0; const double reprise = jouer([&](Monde& m, Unite& u) { longue2 = u.arme; m0 = u.munitions + u.reserve; m.lacherArme(u); u.bras = 0.8f; m.armesSol[0].x += 6; m.armesSol[0].y = m.hauteur(m.armesSol[0].x, m.armesSol[0].z); }, [&](Monde& m, Unite& u) { return m.armesSol.empty() && u.arme == longue2 && u.munitions + u.reserve >= m0 && m.D.armes[size_t(u.poche.arme)].poing && u.bras < 0.5f && m.gestes.reprises == 1; }, 60); VERIFIER(reprise > 0, "bras pansé : il retourne chercher son arme à 6 m et la reprend en %.1f s", reprise);
    Monde m(d); for (int t = 0; t < 5; ++t) m.tick(); Unite& J = m.unites[size_t(m.joueur)]; Unite o = J; o.id = 9999; const int neuve = J.arme ? 0 : 1; m.poserArme(o, neuve, 4, 20, 0.1f, false, {}); const bool pris = m.ramasser(); bool la = false; for (auto& w : m.sac.l.weapons) la |= w.weapon_id == neuve; const bool vide = m.armesSol.empty() || m.armesSol[0].arme != neuve; VERIFIER(pris && la && vide, "le joueur ramasse une arme par terre"); }
  std::printf("%d vérifications, %d échecs\n", total, echecs); return echecs ? 1 : 0;
}

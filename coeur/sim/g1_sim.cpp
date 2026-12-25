// Simulateur sans rendu (« Headless Server Run », § 8 phase 5) : équilibrage massif par simulation accélérée.
//   g1_sim <dossier data> <scenario.json> [heures de jeu = 1] [mode 0|1|2 = 0] [--evenements | --ordres | --pont | --itineraires]
// --ordres : un joueur Commandant qui donne un ordre à chacune de ses escouades toutes les 20 s, puis à partir de 3 min leur fait nettoyer le bâtiment ouvert le plus proche.
// Affiche le bilan par faction, le nombre d'événements par type et la vitesse de simulation.
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>
#include "g1/api.h"

static std::string lire(const std::string& p) { std::ifstream f(p, std::ios::binary); std::stringstream s; s << f.rdbuf(); return s.str(); }

int main(int argc, char** argv) {
  if (argc < 3) { std::fprintf(stderr, "usage : g1_sim <data> <scenario.json> [heures] [mode] [--evenements]\n"); return 2; }
  std::string d = argv[1], sc = argv[2]; if (sc.find('/') == std::string::npos) sc = d + "/scenarios/" + sc;
  double heures = argc > 3 ? std::atof(argv[3]) : 1; int mode = argc > 4 ? std::atoi(argv[4]) : 0; bool ev = argc > 5 && !std::strcmp(argv[5], "--evenements"), ordres = argc > 5 && !std::strcmp(argv[5], "--ordres"), pont = argc > 5 && !std::strcmp(argv[5], "--pont"), itin = argc > 5 && !std::strcmp(argv[5], "--itineraires");
  auto t0 = std::chrono::steady_clock::now();
  { std::error_code ec; for (const auto& f : std::filesystem::directory_iterator(d + "/tenue", ec)) if (f.path().extension() == ".json") g1_tenue_vehicule(f.path().stem().string().c_str(), lire(f.path().string()).c_str()); }
  g1_catalogue_vehicules(lire(d + "/vehicules_1987.json").c_str()); g1_catalogue_marchandises(lire(d + "/commodities_1987.json").c_str()); g1_catalogue_radios(lire(d + "/radios.json").c_str()); g1_catalogue_conteneurs(lire(d + "/conteneurs_1987.json").c_str());
  if (!g1_load(lire(d + "/materiaux.json").c_str(), lire(d + "/armes.json").c_str(), lire(sc).c_str(), lire(d + "/reglages.json").c_str())) { std::fprintf(stderr, "erreur : %s\n", g1_error()); return 1; }
  if (*g1_script_nom() && !g1_script(lire(d + "/scripts/" + g1_script_nom()).c_str(), g1_script_nom())) { std::fprintf(stderr, "script : %s\n", g1_error()); return 1; }
  double tc = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
  std::printf("chargé en %.3f s — avertissements : %s\nterrain %d² cellules de %.0f m, %d structures, %d unités, %d arêtes routières\n", tc, g1_warnings(), g1_terrain_n(),
              g1_terrain_cellule(), g1_structures_count(), g1_unites_count(), g1_routes_count());
  g1_mode(mode); std::map<std::string, int> types; long ticks = 0; t0 = std::chrono::steady_clock::now();
  while (g1_etat()[1] < heures * 3600.0) {
    if (ordres && ticks >= 3600 && ticks % 3000 == 640) { const int n = g1_escouades_count(), ns = g1_structures_count(); const std::vector<float> e(g1_escouades(), g1_escouades() + n * G1_STRIDE_ESCOUADE), s(g1_structures(), g1_structures() + ns * G1_STRIDE_STRUCTURE);
      for (int k = 0; k < n; ++k) { const float* q = &e[size_t(k * G1_STRIDE_ESCOUADE)]; int b = -1; double bd = 1e30; for (int i = 0; i < ns; ++i) { const float* o = &s[size_t(i * G1_STRIDE_STRUCTURE)]; const double dx = double(o[0]) - q[1], dz = double(o[2]) - q[3], v = dx * dx + dz * dz; if (o[13] > 0 && v < bd) { bd = v; b = i; } }
        if (b >= 0) g1_ordre(int(q[0]), 7, 0, 1, s[size_t(b * G1_STRIDE_STRUCTURE)], s[size_t(b * G1_STRIDE_STRUCTURE + 2)]); } }
    if (ordres && ticks < 3600 && ticks % 400 == 40) { static const int SUITE[] = {5, 3, 8, 2, 4, 6, 1, 0}; const int n = g1_escouades_count(); const std::vector<float> e(g1_escouades(), g1_escouades() + n * G1_STRIDE_ESCOUADE);
      for (int k = 0; k < n; ++k) { const float* q = &e[size_t(k * G1_STRIDE_ESCOUADE)]; g1_ordre(int(q[0]), SUITE[(ticks / 400 + k) % 8], k & 1, k % 3 != 2, q[1] + 30, q[3] + 40); } }
    if (pont && ticks == 40 && g1_ponts_count()) { const float* p = g1_ponts() + (g1_ponts_count() - 1) * G1_STRIDE_PONT; g1_frappe(1, p[0], p[1]); }   // le dernier pont est détruit, puis réparé
    if (itin && ticks % 4000 == 80) { const int n = g1_divisions_count(); for (int k = 0; k < n; ++k) { g1_divisions_count(); const float* q = g1_divisions() + k * G1_STRIDE_DIVISION; const int id = int(q[0]); const float x = q[1], z = q[2], s = (ticks / 4000) % 2 ? 1.f : -1.f; g1_deplacer(id, x + 250 * s, z - 60, 0, 0); g1_deplacer(id, x + 350 * s, z + 260 * s, 1, k % 2); } }   // chaque division, deux étapes, plusieurs fois
    if (pont && ticks == 60 && g1_ponts_count()) { const float* p = g1_ponts(); const float x = p[0] + 200, z = p[1]; for (int k = 0; k < g1_escouades_count(); ++k) g1_ordre(int(g1_escouades()[k * G1_STRIDE_ESCOUADE]), 9, 0, 1, x, z); }   // et un pont provisoire, posé par toutes les escouades
    g1_tick(); ++ticks;
    std::string e = g1_events();
    if (e.find("\"ralenti\"") != std::string::npos && mode != 0) g1_mode(mode);   // banc : on garde la compression demandée
    for (size_t p = 0; (p = e.find("\"type\":\"", p)) != std::string::npos;) { p += 8; size_t q = e.find('"', p); std::string t = e.substr(p, q - p); types[t]++;
      if (ev && t != "touche" && t != "impact" && t != "structure" && t != "mort") { size_t a = e.rfind('{', p), b = e.find('}', q); std::printf("  [%7.2f h] %s\n", g1_etat()[1] / 3600, e.substr(a, b - a + 1).c_str()); } }
  }
  double ts = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
  const float* E = g1_etat();
  std::printf("\n%.2f h de jeu en %ld ticks, %.2f s réelles (×%.0f) — acte %d, statut %d, état narratif « %s », empreinte %08x\n", E[1] / 3600, ticks, ts, E[1] / ts, int(E[4]), int(E[5]), g1_narratif(), g1_hash());
  const float* F = g1_factions(); const float* U = g1_unites();
  for (int i = 0; i < g1_factions_count(); ++i) {
    const float* f = F + i * G1_STRIDE_FACTION; int vivants = 0, morts = 0;
    for (int u = 0; u < g1_unites_count(); ++u) if (int(U[u * G1_STRIDE_UNITE + 7]) == i) (U[u * G1_STRIDE_UNITE + 8] == 4 ? morts : vivants)++;
    std::printf("  %-38s trésor %12.0f  inflation %5.1f %%  moral %.2f  stabilité %.2f  risque %.2f  unités %d (+%d morts)  munitions %.0f  sanctions %.2f\n",
                g1_faction_nom(i), f[0], f[3] * 100, f[6], f[7], f[8], vivants, morts, f[18], f[12]);
  }
  std::printf("événements :"); for (auto& [t, n] : types) std::printf(" %s=%d", t.c_str(), n); std::printf("\n");
  return 0;
}

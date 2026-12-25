// « Game 1 » — hôte natif. SDL3 (fenêtre, entrées) + bgfx (rendu) + Dear ImGui (commandement), comme le Hub de r88.
// Toute la simulation est dans le cœur C++ (../coeur, API g1/api.h) : cet hôte ne contient AUCUNE règle de jeu.
//   g1_natif [--chaleur 0-9] [--frappe arme x z] [--pont x z] [--itineraire x z]... [--data <dossier>] [--scenario berlin_1945.json] [--capture f.png] [--images n] [--distance m]
//            [--largeur l] [--hauteur h] [--avance s] [--flir] [--headless <heures>] [--editeur]
// Modes (AppStateManager, document r88 brique 3) : --headless simule sans fenêtre ni contexte graphique et affiche
// l'empreinte d'état ; --editeur active la sculpture du terrain au pinceau (clic gauche monter, droit creuser).
#include <SDL3/SDL.h>
#include <bgfx/bgfx.h>
#include <bx/math.h>
#include <g1/api.h>
#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <deque>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include "imgui_bgfx.hpp"
#include "interface.hpp"
#include "reporter.hpp"
#include "rendu_monde.hpp"
#include "sim/app_state.hpp"
#include "visee.hpp"
#include "ecran.hpp"
#include <nlohmann/json.hpp>

namespace fs = std::filesystem;
static std::string lire(const fs::path& p) { std::ifstream f(p, std::ios::binary); std::stringstream s; s << f.rdbuf(); return s.str(); }

// ------------------------------------------------------------------------------------------------ capture PNG (sans dépendance)
static uint32_t crc32(const uint8_t* d, size_t n, uint32_t c = 0xffffffffu) {
  for (size_t i = 0; i < n; ++i) { c ^= d[i]; for (int k = 0; k < 8; ++k) c = (c >> 1) ^ (0xedb88320u & (0u - (c & 1u))); }
  return c;
}
static void ecrirePNG(const char* chemin, uint32_t w, uint32_t h, uint32_t pitch, const uint8_t* bgra, bool yflip) {
  std::vector<uint8_t> brut; brut.reserve(size_t(h) * (w * 3 + 1));
  for (uint32_t y = 0; y < h; ++y) {
    const uint8_t* l = bgra + size_t(yflip ? h - 1 - y : y) * pitch; brut.push_back(0);
    for (uint32_t x = 0; x < w; ++x) { brut.push_back(l[x * 4 + 2]); brut.push_back(l[x * 4 + 1]); brut.push_back(l[x * 4]); }
  }
  std::vector<uint8_t> z = {0x78, 0x01}; uint32_t a = 1, b = 0;   // zlib, blocs « stockés »
  for (size_t p = 0; p < brut.size(); p += 65535) {
    uint16_t n = uint16_t(std::min<size_t>(65535, brut.size() - p)); z.push_back(p + n >= brut.size()); z.push_back(n & 255); z.push_back(n >> 8);
    z.push_back(~n & 255); z.push_back((~n >> 8) & 255); z.insert(z.end(), brut.begin() + p, brut.begin() + p + n);
  }
  for (uint8_t c : brut) { a = (a + c) % 65521; b = (b + a) % 65521; }
  for (int k = 3; k >= 0; --k) z.push_back(uint8_t(((b << 16) | a) >> (8 * k)));
  FILE* f = std::fopen(chemin, "wb"); if (!f) return;
  auto morceau = [&](const char* t, const std::vector<uint8_t>& d) {
    uint8_t L[4] = {uint8_t(d.size() >> 24), uint8_t(d.size() >> 16), uint8_t(d.size() >> 8), uint8_t(d.size())}; std::fwrite(L, 1, 4, f);
    std::vector<uint8_t> td(t, t + 4); td.insert(td.end(), d.begin(), d.end()); std::fwrite(td.data(), 1, td.size(), f);
    uint32_t c = ~crc32(td.data(), td.size()); uint8_t C[4] = {uint8_t(c >> 24), uint8_t(c >> 16), uint8_t(c >> 8), uint8_t(c)}; std::fwrite(C, 1, 4, f);
  };
  const uint8_t sig[8] = {137, 80, 78, 71, 13, 10, 26, 10}; std::fwrite(sig, 1, 8, f);
  morceau("IHDR", {uint8_t(w >> 24), uint8_t(w >> 16), uint8_t(w >> 8), uint8_t(w), uint8_t(h >> 24), uint8_t(h >> 16), uint8_t(h >> 8), uint8_t(h), 8, 2, 0, 0, 0});
  morceau("IDAT", z); morceau("IEND", {}); std::fclose(f);
}
struct Rappels : bgfx::CallbackI {
  Film* film = nullptr;
  bool capturee = false;
  ~Rappels() override {}
  void fatal(const char* f, uint16_t l, bgfx::Fatal::Enum, const char* s) override { std::fprintf(stderr, "bgfx fatal %s:%d %s\n", f, l, s); std::abort(); }
  void traceVargs(const char*, uint16_t, const char* fmt, va_list a) override { if (std::getenv("G1_TRACE")) std::vfprintf(stderr, fmt, a); }
  void profilerBegin(const char*, uint32_t, const char*, uint16_t) override {}
  void profilerBeginLiteral(const char*, uint32_t, const char*, uint16_t) override {}
  void profilerEnd() override {}
  uint32_t cacheReadSize(uint64_t) override { return 0; }
  bool cacheRead(uint64_t, void*, uint32_t) override { return false; }
  void cacheWrite(uint64_t, const void*, uint32_t) override {}
  void screenShot(const char* p, uint32_t w, uint32_t h, uint32_t pitch, bgfx::TextureFormat::Enum, const void* d, uint32_t, bool yflip) override {
    if (film && !std::strcmp(p, "film")) { film->image(w, h, pitch, static_cast<const uint8_t*>(d), yflip); return; }
    ecrirePNG(p, w, h, pitch, static_cast<const uint8_t*>(d), yflip); capturee = true; std::printf("capture : %s (%u × %u)\n", p, w, h);
  }
  void captureBegin(uint32_t, uint32_t, uint32_t, bgfx::TextureFormat::Enum, bool) override {}
  void captureEnd() override {}
  void captureFrame(const void*, uint32_t) override {}
};

// ------------------------------------------------------------------------------------------------ caméra TPS → carte (port de camera.js)
struct Camera {
  float lacet = 0, tangage = -0.1f, distance = 3.2f, cible = 3.2f, eye[3] = {}, fwd[3] = {}; float ads = 0, dL = 0, dT = 0, yeux = 1.62f; bool premiere = false, accroupi = false; float couche = 0;   // ads : visée, 0 à 1 ; dL, dT : balancement et recul
  int mode() const { return distance > 450 ? 2 : distance > 60 ? 1 : 0; }
  bool bord = false; float siege[3] = {}, haut = 0, recul = 0, lacetEngin = 0;   // à bord : œil au siège, ou caméra reculée de la longueur du véhicule ; elle tourne avec lui
  void aBord(const float* v, const float* s) { if (!v) { bord = false; recul = 0; return; } const float *F = g1_vehicule_fiche(int(v[0])), l = std::atan2(2 * (v[5] * v[7] + v[4] * v[6]), 1 - 2 * (v[5] * v[5] + v[6] * v[6])); if (bord) lacet += std::remainder(l - lacetEngin, 6.2831853f); lacetEngin = l; bord = true; haut = F[3] * 0.85f; recul = F[1] * 0.95f + 1.2f; for (int i = 0; i < 3; ++i) siege[i] = s[i]; }
  void maj(float dt, const float* p, const RenduMonde& R) {
    if (bord && distance < 60) { const float t = std::clamp((distance - 8) / (450.f - 8), 0.f, 1.f), l = lacet + dL, g = tangage + dT, f[3] = {std::sin(l) * std::cos(g), std::sin(g), std::cos(l) * std::cos(g)}; distance += (cible - distance) * (1 - std::exp(-dt * 6)); visee = g; regard = l; std::memcpy(fwd, f, sizeof f); if (premiere) { for (int i = 0; i < 3; ++i) eye[i] = siege[i]; return; }
      const float d = distance + recul, foc[3] = {siege[0], p[1] + haut, siege[2]}; for (int i = 0; i < 3; ++i) eye[i] = foc[i] - f[i] * d; eye[1] = std::max(eye[1] + 0.4f + 2 * t, R.hauteur(eye[0], eye[2]) + 0.5f); const float k = g1_libre(foc[0], foc[1], foc[2], eye[0], eye[1], eye[2]); if (k < 1) for (int i = 0; i < 3; ++i) eye[i] = foc[i] + (eye[i] - foc[i]) * std::max(0.1f, k * 0.9f - 0.02f); return; }
    distance += (cible - distance) * (1 - std::exp(-dt * 6));
    float t = std::clamp((distance - 8) / (450.f - 8), 0.f, 1.f), lacet = this->lacet + dL * (1 - t), tang = (tangage + dT) * (1 - t) - 1.25f * t, d = distance * (1 - 0.45f * ads);
    float f[3] = {std::sin(lacet) * std::cos(tang), std::sin(tang), std::cos(lacet) * std::cos(tang)}, rx = -std::cos(lacet), rz = std::sin(lacet), ep = 0.55f * (1 - t);
    yeux += (((accroupi ? 1.12f : 1.62f) * (1 - couche) + 0.42f * couche) - yeux) * (1 - std::exp(-dt * 9)); if (premiere && mode() == 0) { eye[0] = p[0] + f[0] * 0.10f; eye[1] = p[1] + yeux; eye[2] = p[2] + f[2] * 0.10f; for (int i = 0; i < 3; ++i) eye[i] += R.persos.penche[i]; std::memcpy(fwd, f, sizeof f); visee = tang; regard = lacet; return; }
    regard = lacet; float foc[3] = {p[0], p[1] + (1.55f - 0.95f * couche) * (1 - t), p[2]};
    eye[0] = foc[0] - f[0] * d + rx * ep; eye[1] = foc[1] - f[1] * d + 0.25f * (1 - t); eye[2] = foc[2] - f[2] * d + rz * ep;
    eye[1] = std::max(eye[1], R.hauteur(eye[0], eye[2]) + 0.6f); if (distance < 12) { const float k = g1_libre(foc[0], foc[1], foc[2], eye[0], eye[1], eye[2]); if (k < 1) for (int i = 0; i < 3; ++i) eye[i] = foc[i] + (eye[i] - foc[i]) * std::max(0.f, k * 0.9f - 0.02f); }   // un mur derrière : la caméra se rapproche
    std::memcpy(fwd, f, sizeof f); visee = tang;
  }
  float visee = 0, regard = 0;                              // direction du regard, balancement compris
};

int main(int argc, char** argv) {
  Film film; Reporter reporter; std::string suiviR; bool tenuesOrigine = false; float coupe = 0; bool montrerSac = false, coucheForce = false, accroupiForce = false; std::vector<std::string> engins; std::vector<std::array<float, 2>> essais; bool ouvrirTout = false, monter = false, phares = false, nu = false; float conduire[2] = {}, heureForcee = -1, orbite[5] = {0, 0, 0, 0, 0}; int nappeForce = 0, chargeurs = 0, planche = 0, salve = 0, delai = 14; float tnt = 0; int conteneurs = 0; bool grille = false; std::string data, scenario = "berlin_1945.json", capture; std::vector<std::array<float, 3>> frappes; std::vector<std::array<float, 2>> poses, etapes; std::vector<Evenement> passes; int chaleur = 0, images = 120, W = 1600, H = 900; float distance = 3.2f, avance = 0, lacetArg = -999, heuresHeadless = 1;
  int effetForce = 8, surfaceForcee = 0; bool flouActif = true, sansFlou = false, sansMembres = false, sansHalo = false, sansEffets = false; std::string recette;   // contrôle : --boum avec une munition, une surface ou une recette choisies
  bool flir = false, contours = true, vitrine = false, projetes = false, armurerie = false, sansTable = false, vuePremiere = false, viseForce = false; std::string armeForcee; int styleImage = 1, lunetteForcee = 0;  bool blesser = false; float boum = 0; int tirForce = 0; float tangageArg = -999; std::string assets; AppStateManager& app = AppStateManager::instance();
  fs::path exe = fs::absolute(argc ? argv[0] : ".");
  for (fs::path p : {exe.parent_path() / "data", exe.parent_path() / "../coeur/data", exe.parent_path() / "../../coeur/data", fs::path("coeur/data"), fs::path("../coeur/data")})
    if (data.empty() && fs::exists(p / "armes.json")) data = p.string();
  for (fs::path p : {exe.parent_path() / "assets", fs::path("assets"), fs::path("../assets"), exe.parent_path() / "../assets", exe.parent_path() / "../../assets"}) if (assets.empty() && fs::exists(p / "soldats.json")) assets = p.string();
  for (int i = 1; i < argc; ++i) {
    std::string a = argv[i]; auto suite = [&]() { return i + 1 < argc ? std::string(argv[++i]) : std::string(); };
    if (a == "--film") film.sortie = suite(); else if (a == "--ips") film.ips = std::max(1, std::atoi(suite().c_str())); else if (a == "--duree") film.duree = std::atof(suite().c_str()); else if (a == "--avant") film.avance = std::atof(suite().c_str()); else if (a == "--reporter") { reporter.actif = true; suiviR = suite(); } else if (a == "--tenues-origine") tenuesOrigine = true; else if (a == "--coupe") coupe = float(std::atof(suite().c_str())); else
    if (a == "--projetes") projetes = true; else if (a == "--sans-flou") sansFlou = true; else if (a == "--sans-flou-membres") sansMembres = true; else if (a == "--sans-halo") sansHalo = true; else if (a == "--sans-effets") sansEffets = true; else if (a == "--effet") effetForce = std::atoi(suite().c_str()); else if (a == "--surface") surfaceForcee = std::atoi(suite().c_str()); else if (a == "--recette") recette = suite(); else if (a == "--data") data = suite(); else if (a == "--assets") assets = suite(); else if (a == "--vehicule") engins.push_back(suite()); else if (a == "--essai") { std::array<float, 2> f{}; for (float& v : f) v = float(std::atof(suite().c_str())); essais.push_back(f); } else if (a == "--ouvrir") ouvrirTout = true; else if (a == "--monter") monter = true; else if (a == "--conduire") { for (float& v : conduire) v = float(std::atof(suite().c_str())); } else if (a == "--phares") phares = true; else if (a == "--nu") { nu = true; contours = false; } else if (a == "--heure") heureForcee = float(std::atof(suite().c_str())); else if (a == "--orbite") std::sscanf(suite().c_str(), "%f,%f,%f,%f,%f", orbite, orbite + 1, orbite + 2, orbite + 3, orbite + 4); else if (a == "--vitrine") vitrine = true; else if (a == "--couche") coucheForce = true; else if (a == "--accroupi") accroupiForce = true; else if (a == "--nappe") nappeForce = std::atoi(suite().c_str()); else if (a == "--atelier") { montrerSac = accroupiForce = ongletAtelier = true; } else if (a == "--armurerie") armurerie = true; else if (a == "--conteneurs") conteneurs = std::atoi(suite().c_str()); else if (a == "--chargeurs") chargeurs = std::atoi(suite().c_str()); else if (a == "--munitions") planche = std::atoi(suite().c_str()); else if (a == "--delai") delai = std::atoi(suite().c_str()); else if (a == "--tnt") tnt = float(std::atof(suite().c_str())); else if (a == "--salve") salve = std::atoi(suite().c_str()); else if (a == "--premiere") vuePremiere = true; else if (a == "--image") styleImage = std::clamp(std::atoi(suite().c_str()), 0, 2); else if (a == "--boum") boum = float(std::atof(suite().c_str())); else if (a == "--blesser") blesser = true; else if (a == "--vise") viseForce = true; else if (a == "--arme") armeForcee = suite(); else if (a == "--lunette") lunetteForcee = std::atoi(suite().c_str()); else if (a == "--tirer") tirForce = std::atoi(suite().c_str()); else if (a == "--tangage") tangageArg = float(std::atof(suite().c_str())); else if (a == "--sac") montrerSac = true; else if (a == "--sans-table") sansTable = true; else if (a == "--scenario") scenario = suite(); else if (a == "--capture") capture = suite();
    else if (a == "--images") images = std::atoi(suite().c_str()); else if (a == "--distance") distance = float(std::atof(suite().c_str()));
    else if (a == "--largeur") W = std::atoi(suite().c_str()); else if (a == "--hauteur") H = std::atoi(suite().c_str());
    else if (a == "--avance") avance = float(std::atof(suite().c_str())); else if (a == "--lacet") lacetArg = float(std::atof(suite().c_str()));
    else if (a == "--flir") flir = true; else if (a == "--itineraire") { std::array<float, 2> f{}; for (float& v : f) v = float(std::atof(suite().c_str())); etapes.push_back(f); } else if (a == "--pont") { std::array<float, 2> f{}; for (float& v : f) v = float(std::atof(suite().c_str())); poses.push_back(f); } else if (a == "--frappe") { std::array<float, 3> f{}; for (float& v : f) v = float(std::atof(suite().c_str())); frappes.push_back(f); } else if (a == "--chaleur") chaleur = std::clamp(std::atoi(suite().c_str()), 0, 9); else if (a == "--editeur") app.set_mode(EngineMode::Editor);
    else if (a == "--headless") { app.set_mode(EngineMode::HeadlessSimulation); heuresHeadless = float(std::atof(suite().c_str())); }
  }
  if (scenario.find(".json") == std::string::npos) scenario += ".json";
  fs::path D(data);
  std::string texteScenario = lire(D / "scenarios" / scenario); { auto j = nlohmann::json::parse(texteScenario, nullptr, false); if (!j.is_discarded() && j.contains("base")) { std::string b = j["base"]; if (b.find(".json") == std::string::npos) b += ".json"; auto J0 = nlohmann::json::parse(lire(D / "scenarios" / b), nullptr, false); if (!J0.is_discarded()) { J0.merge_patch(j); texteScenario = J0.dump(); j = J0; } } if (!j.is_discarded()) grille = j.value("grille", false); }   // « base » : un autre scénario dont celui-ci ne remplace que des clés
  if (!armeForcee.empty() || heureForcee >= 0) { auto j = nlohmann::json::parse(texteScenario, nullptr, false); if (!j.is_discarded() && j.contains("joueur")) { if (!armeForcee.empty()) j["joueur"]["arme"] = armeForcee; if (heureForcee >= 0) j["heure_depart"] = heureForcee; texteScenario = j.dump(); } }   // contrôle : arme du joueur
  const std::string catalogueVehicules = lire(D / "vehicules_1987.json"); { std::error_code ec; for (const auto& f : std::filesystem::directory_iterator(D / "tenue", ec)) if (f.path().extension() == ".json") g1_tenue_vehicule(f.path().stem().string().c_str(), lire(f.path()).c_str()); } g1_catalogue_marchandises(lire(D / "commodities_1987.json").c_str()); g1_catalogue_vehicules(catalogueVehicules.c_str()); g1_catalogue_radios(lire(D / "radios.json").c_str());   // avant g1_load : le scénario pose ses véhicules
  g1_catalogue_conteneurs(lire(D / "conteneurs_1987.json").c_str());   // absent : une partie sans caisses
  if (!g1_load(lire(D / "materiaux.json").c_str(), lire(D / "armes.json").c_str(), texteScenario.c_str(), lire(D / "reglages.json").c_str())) {
    std::fprintf(stderr, "cœur : %s (données : %s)\n", g1_error(), data.c_str()); return 1;
  }
  if (*g1_script_nom() && !g1_script(lire(D / "scripts" / g1_script_nom()).c_str(), g1_script_nom())) { std::fprintf(stderr, "script : %s\n", g1_error()); return 1; }
  if (app.is_headless()) {   // 0 coût de rendu : ni SDL, ni bgfx, ni ImGui (serveur, intégration continue, équilibrage)
    g1_mode(2); while (g1_etat()[1] < heuresHeadless * 3600.f) { g1_tick(); if (std::string(g1_events()).find("\"ralenti\"") != std::string::npos) g1_mode(2); }
    std::printf("headless : %.1f h simulées, acte %d, état narratif « %s », empreinte %08x\n", g1_etat()[1] / 3600.f, int(g1_etat()[4]), g1_narratif(), g1_hash());
    return 0;
  }
  for (const auto& f : frappes) g1_frappe(int(f[0]), f[1], f[2]);   // contrôle : arme, x, z
  int suivie = 0; if (!etapes.empty()) g1_tick(); for (const auto& f : etapes) { for (int i = 0; i < g1_divisions_count() && !suivie; ++i) { const float* q = g1_divisions() + i * G1_STRIDE_DIVISION; if (int(q[3]) == 0 && q[4] == g1_etat()[16]) suivie = int(q[0]); } g1_deplacer(suivie, f[0], f[1], &f != etapes.data(), 0); }   // contrôle : itinéraire de la première escouade
  for (const auto& f : poses) { const float* e = g1_escouades(); int k = -1; float bd = 1e30f; for (int i = 0; i < g1_escouades_count(); ++i) { const float* q = e + i * G1_STRIDE_ESCOUADE; const float d = std::hypot(q[1] - f[0], q[3] - f[1]); if (d < bd) { bd = d; k = int(q[0]); } } g1_ordre(k, 9, 0, 1, f[0], f[1]); }   // contrôle : l'escouade la plus proche pose un pont provisoire
  if (conteneurs) {   // contrôle : les huit conteneurs devant le joueur, ouverts ; 1 garnis à l'Est, 2 à l'Ouest ; négatif : fermés
    const float *u = g1_unites() + int(g1_etat()[7]) * G1_STRIDE_UNITE, a = lacetArg > -900 ? lacetArg : u[3], sa = std::sin(a), ca = std::cos(a); static const float P[8][2] = {{1.0f, 2.2f}, {2.0f, 1.7f}, {-0.2f, 1.7f}, {-1.4f, 2.2f}, {0.2f, 2.7f}, {-1.9f, 3.6f}, {-0.7f, 3.8f}, {1.6f, 3.6f}};
    for (int i = 0; i < g1_conteneur_modeles() && i < 8; ++i) { const float g = P[i][0], d = P[i][1]; g1_conteneur_etat(g1_conteneur_creer(g1_conteneur_modele_id(i), std::abs(conteneurs) == 2 ? "ouest" : "est", u[0] + sa * d + ca * g, u[2] + ca * d - sa * g, a + 3.14159265f), conteneurs > 0); }
    for (int i = 0; i < 40; ++i) g1_tick(); }
  if (!engins.empty()) {   // contrôle : véhicules posés devant le joueur, « id » ou « id,avant,côté,lacet » ; essais (0 explose, 1 brûle, 2 choc avant, 3 choc latéral ; force), ouvrants, conduite
    const float *u = g1_unites() + int(g1_etat()[7]) * G1_STRIDE_UNITE, x0 = u[0], z0 = u[2], a = u[3], sa = std::sin(a), ca = std::cos(a); int rang = 0;
    for (const std::string& s : engins) { char id[64] = {}; float av = 7, co = 5.5f * float(rang++), la = 0.6f; std::sscanf(s.c_str(), "%63[^,],%f,%f,%f", id, &av, &co, &la); if (g1_vehicule_creer(id, x0 + sa * av + ca * co, z0 + ca * av - sa * co, a + la) < 0) std::fprintf(stderr, "véhicule inconnu : %s\n", id); }
    for (int i = 0; i < 30; ++i) g1_tick(); const int n = g1_vehicules_count(); for (int i = std::max(0, n - rang); i < n; ++i) for (const auto& q : essais) if (q[0] != 7 && q[0] != 8 && q[0] < 10) g1_vehicule_essai(i, int(q[0]), q[1]);
    if (ouvrirTout) for (int i = std::max(0, n - rang); i < n; ++i) for (int k = 0; k < 8; ++k) g1_vehicule_essai(i, 4, float(k)); if (monter) g1_vehicule_interagir(); for (int i = 0; i < 80; ++i) g1_tick(); if (phares) g1_vehicule_phares(); g1_tick(); }
  for (int i = 0; i < int(avance * 20); ++i) { g1_tick(); for (Evenement& v : evenements(g1_events())) if (!v.texte.empty()) passes.push_back(std::move(v)); }   // avance rapide (captures automatiques)

  if (!SDL_Init(SDL_INIT_VIDEO)) { std::fprintf(stderr, "SDL : %s\n", SDL_GetError()); return 1; }
  SDL_Window* win = SDL_CreateWindow("Game 1 — hôte natif (SDL3 · bgfx · Dear ImGui)", W, H, SDL_WINDOW_RESIZABLE);
  if (!win) { std::fprintf(stderr, "fenêtre : %s\n", SDL_GetError()); return 1; }
  bgfx::Init init; Rappels rappels; rappels.film = &film; init.callback = &rappels; SDL_PropertiesID pr = SDL_GetWindowProperties(win);
#if defined(_WIN32)
  init.swapChain.nwh = SDL_GetPointerProperty(pr, SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr);
#elif defined(__APPLE__)
  init.swapChain.nwh = SDL_GetPointerProperty(pr, SDL_PROP_WINDOW_COCOA_WINDOW_POINTER, nullptr);
#else
  init.swapChain.ndt = SDL_GetPointerProperty(pr, SDL_PROP_WINDOW_X11_DISPLAY_POINTER, nullptr);
  init.swapChain.nwh = (void*)(uintptr_t)SDL_GetNumberProperty(pr, SDL_PROP_WINDOW_X11_WINDOW_NUMBER, 0);
  init.type = bgfx::RendererType::OpenGL;   // comme r88 : OpenGL pour le développement sous Linux
#endif
  int pw, ph; SDL_GetWindowSizeInPixels(win, &pw, &ph); init.swapChain.width = uint32_t(pw); init.swapChain.height = uint32_t(ph); init.swapChain.flags = BGFX_SWAP_CHAIN_NONE; init.reset = BGFX_RESET_VSYNC;   // API bgfx récente : fenêtre = SwapChain
  bgfx::renderFrame();   // mode mono-thread (BGFX_CONFIG_MULTITHREADED=0), comme r88
  if (!bgfx::init(init)) { std::fprintf(stderr, "bgfx : initialisation impossible\n"); return 1; }
  std::printf("bgfx : %s\n", bgfx::getRendererName(bgfx::getRendererType()));

  IMGUI_CHECKVERSION(); ImGui::CreateContext(); ImGuiIO& io = ImGui::GetIO(); io.IniFilename = nullptr; ImGui::StyleColorsDark();
  ImGui::GetStyle().WindowRounding = 6; ImGui_ImplSDL3_InitForOther(win); imgui_bgfx::init();
  RenduMonde rendu; rendu.init(assets, catalogueVehicules); rendu.persos.reglages.circonstances = !sansTable; float msPersos = 0; Camera cam; Visee vz; vz.premiere = vuePremiere; Ecran ecran; ecran.style = styleImage; float retard[2] = {}, regardPrec[2] = {}; cam.distance = cam.cible = distance;
  if (tangageArg > -900) cam.tangage = tangageArg;
  { const float* U = g1_unites(); cam.lacet = lacetArg > -900 ? lacetArg : U[int(g1_etat()[7]) * G1_STRIDE_UNITE + 3]; }

  const char* DECRETS[] = {"État d'urgence", "Couvre-feu", "Conscription", "Nationalisation", "Liberté de la presse", "Planche à billets", "Travail forcé"};
  const char* POSTES[] = {"Éducation", "Défense", "Santé", "Infrastructures", "Dette"};
  const char* HEAT[] = {"aucune", "PIB local", "Chômage", "Pollution", "Densité", "Ressources", "Contrôle", "Incertitude", "Moral des secteurs", "Ravitaillement des secteurs"};
  const char* MODES[] = {"tactique 1:1", "exploration ×10", "stratégique 1 s = 1 h"}; const char* STATUTS[] = {"Voyageur", "Agent", "Commandant"};
  int heat = chaleur, arme = -1, modeDemande = -1, image = 0; bool fin = false, tir = false, viser = false, souris = false; float minuteur = 0; std::deque<std::pair<std::string, bool>> fil; MiniCarte mini; Theatre theatre; theatre.choix = suivie; for (const Evenement& v : passes) { fil.push_front({v.texte, v.grave}); if (fil.size() > 9) fil.pop_back(); }
  rendu.coupe = coupe; rendu.grille = grille; rendu.persos.tenuesOrigine = tenuesOrigine; for (int f = 0; f < g1_factions_count(); ++f) if (suiviR == g1_faction_id(f)) reporter.faction = f;
  const auto enVue = [&](const Evenement& v) {   // ce que l'IA vient de décider mérite un regard
    static const std::map<std::string, std::pair<float, const char*>> T = {{"port/coffre", {62, "range son arme longue au coffre"}}, {"port/reprend_coffre", {62, "reprend son arme au coffre"}}, {"port/caisse", {70, "cache son arme dans une caisse"}}, {"port/reprend_caisse", {62, "reprend son arme dans la caisse"}}, {"port/dos", {16, "passe l'arme à la bretelle"}}, {"port/main", {18, "reprend l'arme en main"}}, {"traque/debut", {75, "part éliminer une sentinelle"}}, {"equipee/coup", {48, "décide un coup de main"}}, {"equipee/retour", {48, "sonne le repli vers les véhicules"}}};
    if (const auto i = T.find(v.type + "/" + v.nature); i != T.end()) reporter.signaler(v.unite, i->second.first, v.type == "traque" ? 60.f : v.nature == "main" || v.nature == "dos" ? 1.5f : 4.f, i->second.second); if (v.type == "traque" && v.nature != "debut") reporter.signaler(v.unite, 30, 3, v.nature == "faite" ? "sentinelle éliminée" : "renonce : il est repéré"); };
  if (film.avance > 0) { g1_mode(0); for (double s = 0; s < film.avance; s += 0.05) { g1_step(0.05f); for (const Evenement& v : evenements(g1_events())) if (s > film.avance - 0.5) enVue(v); } }   // la partie se joue sans image jusqu'au début du film
  wr::anim::Cadence cadence; cam.regard = cam.lacet; cam.visee = cam.tangage; double horloge = 0; uint64_t avant = SDL_GetTicksNS(); const int fj = int(g1_etat()[16]);
  // ordres aux escouades : le cœur juge (statut, portée de voix, accès)
  const char* ETATS[] = {"", " · transmission…", " · en cours", " · en place", " · ROMPU", " · sans réponse"}; int choix = -1; bool discret = false; float carteX = 0, carteZ = 0; bool carteOk = false; wr::ui::QuickCrossState croix; float bordDroit = float(W) - 12; bool sacOuvert = montrerSac, couche = coucheForce; if (montrerSac) { croix.is_open = true; croix.active_axis = wr::ui::CrossAxis::HorizontalWeapons; croix.auto_close_s = 1e9f; }
  const auto choisir = [&](int sens) { const int n = g1_escouades_count(); if (!n) { choix = -1; return; } const float* e = g1_escouades(); int i = -1; for (int k = 0; k < n; ++k) if (int(e[k * G1_STRIDE_ESCOUADE]) == choix) i = k;
    if (sens == 0 && i >= 0) return; if (sens == 0) { float best = 1e30f; for (int k = 0; k < n; ++k) { const float* q = e + k * G1_STRIDE_ESCOUADE; const float d = q[16] + (q[13] > 0 ? 0.f : 1e6f); if (d < best) { best = d; choix = int(q[0]); } } return; }   // au départ : la plus proche qui obéit
    for (int k = 1; k <= n; ++k) { const int j = ((i + sens * k) % n + n) % n; if (e[j * G1_STRIDE_ESCOUADE + 13] > 0) { choix = int(e[j * G1_STRIDE_ESCOUADE]); return; } } };
  const auto ordonner = [&](int o) { choisir(0); if (choix < 0) return; const bool sans = o == 0 || o == 8 || (o == 6 && cam.mode() < 2); float x = carteX, z = carteZ; bool ok = carteOk; if (cam.mode() < 2) { const float* p = g1_point_vise(); x = p[0]; z = p[1]; ok = p[2] > 0; } g1_ordre(choix, o, discret, !sans && ok, x, z); };
  bool panneauFerme = false; struct Demande { int de, vers; std::string texte; float utilite; }; std::vector<Demande> demandes; float pinceau = 0;

  while (!fin) {
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
      ImGui_ImplSDL3_ProcessEvent(&e);
      if (e.type == SDL_EVENT_QUIT) fin = true;
      if (e.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED) { pw = e.window.data1; ph = e.window.data2; bgfx::SwapChain sc = init.swapChain; sc.width = uint32_t(pw); sc.height = uint32_t(ph); bgfx::reset(BGFX_RESET_VSYNC, &sc); }
      if (e.type == SDL_EVENT_MOUSE_MOTION && souris) { const float s = 0.0022f * std::tan(vz.champVertical(65) * 0.0087266f) / std::tan(65 * 0.0087266f); cam.lacet -= e.motion.xrel * s; cam.tangage = std::clamp(cam.tangage - e.motion.yrel * s, -1.2f, 1.0f); }
      if (e.type == SDL_EVENT_MOUSE_WHEEL && !io.WantCaptureMouse && vz.active && vz.lunette) { vz.cran(e.wheel.y > 0 ? 1 : -1); continue; }   // tambour de hausse
      if (e.type == SDL_EVENT_MOUSE_WHEEL && !io.WantCaptureMouse) cam.cible = std::clamp(cam.cible * std::exp(-e.wheel.y * 0.15f), 2.2f, 3000.f);
      if (e.type == SDL_EVENT_KEY_DOWN && e.key.scancode == SDL_SCANCODE_F && !io.WantCaptureKeyboard) flir = !flir;
      if (e.type == SDL_EVENT_KEY_DOWN && e.key.scancode == SDL_SCANCODE_F6) rendu.persos.tenuesOrigine = !rendu.persos.tenuesOrigine;
      if (e.type == SDL_EVENT_KEY_DOWN && e.key.scancode == SDL_SCANCODE_F7) reporter.actif = !reporter.actif;
      if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat && e.key.scancode == SDL_SCANCODE_F9) flouActif = !flouActif;
      if (e.type == SDL_EVENT_KEY_DOWN && e.key.scancode == SDL_SCANCODE_F8) rendu.coupe = rendu.coupe >= 12 ? 0 : rendu.coupe + 3;   // les immeubles en coupe, étage par étage
      if (e.type == SDL_EVENT_KEY_DOWN && e.key.scancode == SDL_SCANCODE_O && !io.WantCaptureKeyboard) contours = !contours;
      if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat && !io.WantCaptureKeyboard) {
        static const int SUITE[] = {1, 5, 3, 4, 2, 6, 8, 7}; const SDL_Scancode s = e.key.scancode; if (s >= SDL_SCANCODE_1 && s <= SDL_SCANCODE_8) ordonner(SUITE[s - SDL_SCANCODE_1]);
        if (s == SDL_SCANCODE_I) sacOuvert = !sacOuvert; if (s == SDL_SCANCODE_Z && cam.mode() == 0) couche = !couche; if (s == SDL_SCANCODE_H) g1_engin((int(g1_inventaire()[31]) + 1) % 3); int casier = -1; const int cont = cam.mode() < 2 ? g1_conteneur_proche(&casier) : -1; if (s == SDL_SCANCODE_E && cam.mode() < 2) { if (cont >= 0 && casier >= 0) g1_conteneur_prendre(); else g1_ramasser(); } if (s == SDL_SCANCODE_U && cam.mode() < 2) { if (cont < 0 || !g1_conteneur_ouvrir()) (void)(g1_porte() || g1_vehicule_ouvrir(-1)); } if (s == SDL_SCANCODE_Y && cam.mode() < 2) g1_conteneur_deposer(); if (s == SDL_SCANCODE_J && cam.mode() < 2) g1_vehicule_echange((e.key.mod & SDL_KMOD_SHIFT) == 0); if (s == SDL_SCANCODE_N && cam.mode() < 2) { if (e.key.mod & SDL_KMOD_SHIFT) g1_vehicule_siege(1); else g1_vehicule_interagir(); } if (s == SDL_SCANCODE_B && cam.mode() < 2) g1_conteneur_porter(); if (s == SDL_SCANCODE_0) ordonner(0); if (s == SDL_SCANCODE_9) ordonner(9); if (s == SDL_SCANCODE_TAB) choisir((e.key.mod & SDL_KMOD_SHIFT) ? -1 : 1); if (s == SDL_SCANCODE_V) discret = !discret; if (s == SDL_SCANCODE_T) vz.premiere = !vz.premiere; if (s == SDL_SCANCODE_K) ecran.style = (ecran.style + 1) % 3; if (s == SDL_SCANCODE_L) vz.changerLunette(rendu.persos.armes, rendu.armeJoueur); if (s == SDL_SCANCODE_P && cam.mode() < 2) g1_vehicule_arme(); }
      if (app.mode() == EngineMode::Editor && cam.mode() == 2 && !io.WantCaptureMouse) {   // éditeur : pinceau de terrain sous la souris
        if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN) pinceau = e.button.button == SDL_BUTTON_LEFT ? 1.f : -1.f;
        if (e.type == SDL_EVENT_MOUSE_BUTTON_UP) pinceau = 0;
        if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN || e.type == SDL_EVENT_MOUSE_BUTTON_UP) continue;
      }
      if (arme >= 0 && e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && !io.WantCaptureMouse && cam.mode() == 2) { if (e.button.button == SDL_BUTTON_LEFT && carteOk) g1_frappe(arme, carteX, carteZ); arme = -1; continue; }   // frappe armée : clic gauche tire, clic droit annule
      if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && !io.WantCaptureMouse && cam.mode() == 2) {   // carte : choisir une division, tracer son itinéraire (Maj : étape suivante, Alt : attaque) ; batterie choisie : tirer
        const SDL_Keymod km = SDL_GetModState(); if (e.button.button == SDL_BUTTON_RIGHT) { if (theatre.choix) g1_annuler_itineraire(theatre.choix); theatre.choix = 0; }
        else if (e.button.button == SDL_BUTTON_LEFT) { const float ed = SDL_GetWindowPixelDensity(win); if (const int d = theatre.divisionSous(e.button.x * ed, e.button.y * ed)) theatre.choix = d; else if (theatre.choix && carteOk) { int b = -1; const int nd = g1_divisions_count(); const float* D = g1_divisions(); for (int i = 0; i < nd; ++i, D += G1_STRIDE_DIVISION) if (int(D[0]) == theatre.choix) b = int(D[3]); if (b == 5) g1_frappe(0, carteX, carteZ); else g1_deplacer(theatre.choix, carteX, carteZ, (km & SDL_KMOD_SHIFT) != 0, (km & SDL_KMOD_ALT) != 0); } } continue; }
      if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && !io.WantCaptureMouse) {
        if (!souris && cam.mode() < 2) { souris = true; SDL_SetWindowRelativeMouseMode(win, true); }
        else { if (e.button.button == SDL_BUTTON_LEFT) tir = true; if (e.button.button == SDL_BUTTON_RIGHT) viser = true; }
      }
      if (e.type == SDL_EVENT_MOUSE_BUTTON_UP) { if (e.button.button == SDL_BUTTON_LEFT) tir = false; if (e.button.button == SDL_BUTTON_RIGHT) viser = false; }
      if (e.type == SDL_EVENT_KEY_DOWN && e.key.scancode == SDL_SCANCODE_ESCAPE) { souris = false; SDL_SetWindowRelativeMouseMode(win, false); }
      if (e.type == SDL_EVENT_KEY_DOWN && e.key.scancode == SDL_SCANCODE_M) cam.cible = cam.mode() == 2 ? 3.2f : 1200.f;
    }
    uint64_t now = SDL_GetTicksNS(); float dt = film.actif() ? 1.f / float(film.ips) : std::min(0.1f, cadence.image(float(now - avant) * 1e-9f)); avant = now; horloge += dt;
    if (cam.mode() != modeDemande) { modeDemande = cam.mode(); g1_mode(modeDemande); if (modeDemande == 2 && souris) { souris = false; SDL_SetWindowRelativeMouseMode(win, false); } }
    const bool* K = SDL_GetKeyboardState(nullptr); const float* J = g1_unites() + int(g1_etat()[7]) * G1_STRIDE_UNITE; const int armeJ = int(J[9]); const std::string idJ = g1_arme_id(armeJ);
    { static bool monte = false; if (!monte && rendu.armeJoueur >= 0) { monte = true; for (int k = 0; k < lunetteForcee; ++k) vz.changerLunette(rendu.persos.armes, rendu.armeJoueur); } }
    vz.maj(dt, float(horloge), rendu.persos.armes, rendu.armeJoueur, armeJ, (viser || viseForce) && cam.mode() == 0 && J[8] != 4 && J[18] <= 0 && J[19] <= 0, K[SDL_SCANCODE_LSHIFT], J[5], J[20], J[12], K[SDL_SCANCODE_C] || J[14] == 1, J[29] > 0, rendu.tirsJoueur, g1_impulsion(armeJ) * (1 - 0.1f * g1_inventaire()[45]) * (J[40] > 0.7f ? 0.55f : 1.f));   // améliorations ; couché, l'arme repose sur les coudes
    g1_hausse(vz.metres());
    float avantAxe = (K[SDL_SCANCODE_W] ? 1.f : 0.f) - (K[SDL_SCANCODE_S] ? 1.f : 0.f), cote = (K[SDL_SCANCODE_D] ? 1.f : 0.f) - (K[SDL_SCANCODE_A] ? 1.f : 0.f);
    if (cam.mode() == 2 || io.WantCaptureKeyboard) avantAxe = cote = 0; if (conduire[0] != 0 || conduire[1] != 0) { avantAxe = conduire[0]; cote = conduire[1]; }
    unsigned b = (K[SDL_SCANCODE_LSHIFT] ? 1u : 0u) | (K[SDL_SCANCODE_C] ? 2u : 0u) | (tir && souris ? 4u : 0u) | (viser ? 8u : 0u) | (K[SDL_SCANCODE_R] ? 16u : 0u) | (K[SDL_SCANCODE_G] && !io.WantCaptureKeyboard ? 32u : 0u) | (K[SDL_SCANCODE_SPACE] && !io.WantCaptureKeyboard ? 64u : 0u) | (K[SDL_SCANCODE_X] && !io.WantCaptureKeyboard && cam.mode() < 2 ? 128u : 0u); if (couche && (K[SDL_SCANCODE_SPACE] || K[SDL_SCANCODE_LSHIFT] || cam.mode() != 0)) couche = false; if (couche) b |= 256u; if (accroupiForce) b |= 2u;   // sauter ou courir relève
    if (cam.mode() < 2 && !io.WantCaptureKeyboard) {   // croix : flèches ; une pression choisit, tenir équipe ou utilise
      using wr::ui::CrossKey; const CrossKey ck = K[SDL_SCANCODE_LEFT] ? CrossKey::Left : K[SDL_SCANCODE_RIGHT] ? CrossKey::Right : K[SDL_SCANCODE_UP] ? CrossKey::Up : K[SDL_SCANCODE_DOWN] ? CrossKey::Down : CrossKey::None; const wr::ui::CrossAction ca = wr::ui::update_cross(croix, ck, dt);
      if (ca.axis == wr::ui::CrossAxis::HorizontalWeapons) g1_changer_arme(ca.index); else if (ca.axis == wr::ui::CrossAxis::VerticalItems) { const float* I = g1_inventaire(); if (ca.index == 0) g1_utiliser(I[23] > 0 && (b & 2u) && (g1_etat()[14] < 60 || I[22] <= 0) ? 3 : 2); else if (ca.index == 1) g1_utiliser(4); else if (ca.index == 2) b |= 32u; else choisir(1); } }   // soin : la trousse accroupi si c'est grave, sinon un bandage ; radio : escouade suivante
    if (tirForce > 0 && image > images - 40 && image % 6 == 0) { b |= 4u; } if (viseForce) b |= 8u; g1_input(avantAxe, cote, cam.regard, cam.visee, cam.eye[0], cam.eye[1], cam.eye[2], b);
    for (const auto& q : essais) for (int i = std::max(0, g1_vehicules_count() - int(engins.size())); i < g1_vehicules_count(); ++i) if (q[0] == 7 ? image == images - 22 : q[0] == 10 ? image >= images - 21 : q[0] == 11 ? image == images - delai : q[0] == 8 && image >= images - delai && image <= images - delai + salve) g1_vehicule_essai(i, int(q[0]), q[1]);   // contrôle : mis en vol, puis il tire
    g1_step(dt);
    // la caméra après le pas : elle et le monde sont du même instant. Avant, elle montrait l'image d'avant : à chaque image plus longue, le corps et les véhicules sautaient à l'écran. Les tirs, eux, partent de la caméra que le joueur a vue.
    cam.ads = vz.ads; cam.dL = vz.dLacet; cam.dT = vz.dTangage; cam.premiere = vz.premiere; { const float* j = g1_unites() + int(g1_etat()[7]) * G1_STRIDE_UNITE; J = j; } cam.accroupi = J[14] == 1; cam.couche = J[40]; { rendu.vehicules.suivre(); const float* g = g1_unites_gestes() + int(g1_etat()[7]) * G1_STRIDE_GESTE; const int v = int(g[12]); float s[3] = {g[4], g[5], g[6]};
      if (v >= 0 && v < rendu.vehicules.nombre()) { using wr::anim::Quat; const float *a = g1_vehicules() + v * G1_STRIDE_VEHICULE, *b = rendu.vehicules.ligne(v); const wr::anim::Point q = tourner(Quat{b[5], b[6], b[7], b[4]} * inverse(Quat{a[5], a[6], a[7], a[4]}), wr::anim::Point{s[0] - a[1], s[1] - a[2], s[2] - a[3]}); for (int i = 0; i < 3; ++i) s[i] = b[1 + i] + (i ? i == 1 ? q.y : q.z : q.x) + rendu.persos.oeilBord[i]; }
      cam.aBord(J[8] != 4 && v >= 0 && v < g1_vehicules_count() && g[1] >= 0 ? rendu.vehicules.ligne(v) : nullptr, s); } { float p[3]; rendu.devancer(dt, p); cam.maj(dt, p, rendu); } if (orbite[2] > 0) {   // contrôle : photo du dernier véhicule : azimut depuis son avant, site, distance, hauteur et avancée du point visé
      const float *v = g1_vehicules() + (g1_vehicules_count() - 1) * G1_STRIDE_VEHICULE, l = std::atan2(2 * (v[5] * v[7] + v[4] * v[6]), 1 - 2 * (v[5] * v[5] + v[6] * v[6])), a = l + orbite[0], s = orbite[1], f[3] = {-std::sin(a) * std::cos(s), -std::sin(s), -std::cos(a) * std::cos(s)}, p[3] = {v[1] + std::sin(l) * orbite[4], v[2] + orbite[3], v[3] + std::cos(l) * orbite[4]}; for (int i = 0; i < 3; ++i) { cam.fwd[i] = f[i]; cam.eye[i] = p[i] - f[i] * orbite[2]; } cam.regard = std::atan2(f[0], f[2]); cam.visee = std::asin(f[1]); }
    if (reporter.actif) { reporter.maj(dt, [](float x, float z, const void* c) { return static_cast<const RenduMonde*>(c)->hauteur(x, z); }, &rendu); if (reporter.sujet() >= 0) { std::memcpy(cam.eye, reporter.eye, sizeof cam.eye); std::memcpy(cam.fwd, reporter.fwd, sizeof cam.fwd); cam.regard = std::atan2(cam.fwd[0], cam.fwd[2]); cam.visee = std::asin(cam.fwd[1]); cam.premiere = false; } }
    Vec epave{1e9f, 0, 0}; for (Evenement& v : evenements(g1_events())) {
      enVue(v);
      if (v.type == "terraformation" || v.type == "terrain") rendu.majTerrain();
      if (v.type == "tir_vehicule") rendu.tirVehicule(v.id, v.genre, v.cal, v.l, v.d);
      if (v.type == "rate") rendu.effets.rate({v.x, v.y, v.z}, 150);   // elle se plante sans exploser : un peu de terre
      if (v.type == "vehicule" && v.nature == "explosion") { epave = {v.x, v.y, v.z}; rendu.epave(epave, v.id); }
      if (v.type == "explosion") { if (v.arme != "explosion_vehicule") rendu.effets.explosion({v.x, v.y, v.z}, v.tnt, v.r, v.effet, v.surface, v.arme); else if (longueur(Vec{v.x, v.y, v.z} - epave) > 0.6f) rendu.effets.lancer("reservoir", {v.x, v.y, v.z}, {0, 1, 0}, {}, 1); }
      if (v.type == "negociation") demandes.push_back({v.de, v.vers, v.texte, v.utilite});   // proposition adressée au joueur (Utility AI du cœur, texte par modèles) : c'est lui qui tranche
      else if (!v.texte.empty()) { fil.push_front({v.texte, v.grave}); if (fil.size() > 9) fil.pop_back(); }
    }
    if ((minuteur -= dt) <= 0) { minuteur = 0.25f; rendu.majTextures(heat - 1, true); }

    // ---------------------------------------------------------------- 3D
    const float* E = g1_etat(); float h = std::fmod(E[0], 24.f) / 24.f, el = std::sin((h - 0.25f) * 6.2831853f), az = h * 6.2831853f, jour = std::max(0.f, el), nuit = grille ? 0.7f : 0.22f;
    float sd[3] = {std::cos(az) * 0.6f, std::max(0.12f, el), std::sin(az) * 0.6f}, sl = std::sqrt(sd[0] * sd[0] + sd[1] * sd[1] + sd[2] * sd[2]);
    float amb = nuit + (1 - nuit) * jour, ks = std::max(0.03f, el) * 1.15f;
    Eclairage L = {{sd[0] / sl, sd[1] / sl, sd[2] / sl, 0}, {1.f * ks, 0.95f * ks, 0.85f * ks, 0}, {0.42f * amb, 0.5f * amb, 0.62f * amb, 0}, {0.22f, 0.2f, 0.18f, 0},
                   {0.62f * amb, 0.68f * amb, 0.74f * amb, 0}, {heat > 0 && cam.distance > 40 ? 0.8f : 0.f, std::min(1.f, cam.distance / 300.f), cam.mode() == 2 ? 0.00012f : 0.0009f, std::min(1.f, cam.distance / 150.f)}};
    uint32_t fond = (uint32_t(L.brouillard[0] * 255) << 24) | (uint32_t(L.brouillard[1] * 255) << 16) | (uint32_t(L.brouillard[2] * 255) << 8) | 0xff;
    (void)fond; OptionsRendu O; if (sansFlou || !flouActif) O.flouMouvement = 0; rendu.persos.flouMembres = sansMembres ? 0 : 0.6f; if (sansHalo) O.halo = 0; O.particules = !sansEffets; bx::Vec3 oeil = {cam.eye[0], cam.eye[1], cam.eye[2]}, vers = {cam.eye[0] + cam.fwd[0], cam.eye[1] + cam.fwd[1], cam.eye[2] + cam.fwd[2]};
    const float fov = cam.mode() == 0 ? ecran.champ(vz.champVertical(65), vz.ads) : 65.f; ecran.maj(dt, float(horloge), blesser && image > images - 12 ? 45.f : g1_etat()[14], g1_unites()[int(E[7]) * G1_STRIDE_UNITE + 5], vz.premiere, cam.lacet, cam.tangage, fov, vz.ads);
    if (boum > 0 && image == images - delai) { const float x = rendu.joueur[0] + std::sin(cam.lacet) * boum, z = rendu.joueur[2] + std::cos(cam.lacet) * boum; const Vec q{x, rendu.hauteur(x, z) + (surfaceForcee == 4 ? 6.f : 0.f), z}; if (!recette.empty()) rendu.effets.lancer(recette, q, {0, 1, 0}, {}, 1); else rendu.effets.explosion(q, tnt, 7, effetForce, surfaceForcee, ""); }   // contrôle
    if (rendu.tirsJoueur) ecran.tir(wr::handling::family_of(idJ), idJ);
    { const Vec oj{rendu.joueur[0], rendu.joueur[1] + 1.5f, rendu.joueur[2]}, rg{std::sin(cam.lacet) * std::cos(cam.tangage), std::sin(cam.tangage), std::cos(cam.lacet) * std::cos(cam.tangage)}; if (cam.mode() == 0) { for (const Effets::Secousse& q : rendu.effets.secousses) ecran.secousse(longueur(q.p - oj), q.debut, q.duree, q.amp, q.frequence, q.rayon, q.chute); for (const Effets::Ecran& q : rendu.effets.ecrans) ecran.eclat(longueur(q.p - oj), scal(unitaire(q.p - oj), rg), q.debut, q.duree, q.c, q.force, q.portee, q.courbe, q.file); } rendu.effets.secousses.clear(); rendu.effets.ecrans.clear(); }   // caméra des effets de l'image précédente
    { const float dl = std::remainder(cam.lacet - regardPrec[0], 6.2831853f), dg = cam.tangage - regardPrec[1]; regardPrec[0] = cam.lacet; regardPrec[1] = cam.tangage; const float lim = ecran.style == Ecran::CAMESCOPE ? 0.10f : 0.05f, c = std::exp(-dt * 8); retard[0] = std::clamp((retard[0] - dl * 0.5f) * c, -lim, lim); retard[1] = std::clamp((retard[1] + dg * 0.5f) * c, -lim, lim); }
    float roulis = 0; if (cam.mode() == 0) { const float k = vz.dansLunette() ? 0.25f : 1.f, cl = cam.regard + ecran.dLacet * k, ct = cam.visee + ecran.dTangage * k; roulis = ecran.roulis * k; oeil.y += ecran.dy; vers = {oeil.x + std::sin(cl) * std::cos(ct), oeil.y + std::sin(ct), oeil.z + std::cos(cl) * std::cos(ct)}; }
    bx::mtxLookAt(O.view, oeil, vers, {std::cos(cam.regard) * std::sin(roulis), std::cos(roulis), -std::sin(cam.regard) * std::sin(roulis)}, bx::Handedness::Right); bx::mtxProj(O.proj, fov, float(pw) / float(std::max(1, ph)), cam.distance > 200 ? 2.f : vz.premiere && cam.mode() == 0 ? 0.05f : 0.1f, 2000.f + cam.distance * 4,
                bgfx::getCaps()->homogeneousDepth, bx::Handedness::Right);
    std::memcpy(O.eye, cam.eye, sizeof O.eye); O.largeur = pw; O.hauteur = ph; O.echelleUnites = std::max(1.f, cam.distance / 60.f); O.toutesTuiles = cam.mode() == 2;
    O.flir = flir; O.contours = contours; O.vitrine = vitrine; O.projetes = projetes; O.nappe = nappeForce; O.armurerie = armurerie; O.chargeurs = chargeurs; O.munitions = planche; O.premiere = vz.premiere && cam.mode() == 0; O.lunette = O.premiere && vz.dansLunette(); if (cam.mode() == 0) { const float s = cam.fwd[0] * L.soleil[0] + cam.fwd[1] * L.soleil[1] + cam.fwd[2] * L.soleil[2]; vz.parametres(O.visee, float(pw) / float(std::max(1, ph)), std::clamp((s - 0.93f) / 0.07f, 0.f, 1.f));
      float vp[16]; bx::mtxMul(vp, O.view, O.proj); const float S[4] = {cam.eye[0] + L.soleil[0] * 900, cam.eye[1] + L.soleil[1] * 900, cam.eye[2] + L.soleil[2] * 900, 1}; float q[4]; bx::vec4MulMtx(q, S, vp); float so[3] = {}; if (q[3] > 0) { so[0] = q[0] / q[3] * float(pw) / float(std::max(1, ph)); so[1] = q[1] / q[3]; so[2] = std::clamp((s - 0.55f) / 0.3f, 0.f, 1.f) * std::min(1.f, ks * 1.6f) * (g1_libre(cam.eye[0], cam.eye[1], cam.eye[2], cam.eye[0] + L.soleil[0] * 300, cam.eye[1] + L.soleil[1] * 300, cam.eye[2] + L.soleil[2] * 300) >= 0.999f ? 1.f : 0.f); } ecran.parametres(O.visee + 8, so); }   // soleil : seulement si rien ne le cache
    { auto& v = rendu.persos.vue; std::memcpy(v.oeil, cam.eye, sizeof v.oeil); std::memcpy(v.avant, cam.fwd, sizeof v.avant); v.visee = vz.ads; v.recul = vz.recul; v.retard[0] = retard[0] * (1 - vz.ads); v.retard[1] = retard[1] * (1 - vz.ads); } O.temps = float(horloge); O.dt = dt; O.escouade = choix;
    carteOk = false; if (pinceau != 0 || cam.mode() == 2) {   // rayon souris → terrain (marche le long du rayon) : endroit d'un ordre sur la carte, ou pinceau gratuit de l'éditeur (mode développement du cœur)
      float mx, my; SDL_GetMouseState(&mx, &my); float vp[16], inv[16]; bx::mtxMul(vp, O.view, O.proj); bx::mtxInverse(inv, vp);
      float nx = mx / float(pw) * 2 - 1, ny = 1 - my / float(ph) * 2; bx::Vec3 a0 = bx::mulH({nx, ny, 0.f}, inv), b2 = bx::mulH({nx, ny, 1.f}, inv), d = bx::normalize(bx::sub(b2, a0));
      for (float t = 0; t < 6000; t += 2) { bx::Vec3 p = bx::mad(d, t, a0); if (p.y < rendu.hauteur(p.x, p.z)) { carteX = p.x; carteZ = p.z; carteOk = true; if (pinceau != 0) g1_terraformer(pinceau > 0 ? 0 : 1, p.x, p.z, 40, 0.6f, 1); break; } }
    }
    rendu.majTerrain(); rendu.dessiner(O, L); msPersos += (rendu.persos.ms - msPersos) * 0.05f;

    // ---------------------------------------------------------------- interface (HUD + commandement)
    ImGui_ImplSDL3_NewFrame(); ImGui::NewFrame();
    ImGui::SetNextWindowPos({12, 12}); ImGui::SetNextWindowBgAlpha(0.6f);
    ImGui::Begin("etat", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoInputs);
    ImGui::Text("Jour %d, %02d h %02d · %s", int(E[0] / 24) + 1, int(E[0]) % 24, int(std::fmod(E[0], 1.f) * 60), MODES[std::clamp(int(E[2]), 0, 2)]);
    ImGui::Text("Acte %d · statut %s · suspicion %.0f %%", int(E[4]), STATUTS[std::clamp(int(E[5]), 0, 2)], E[6] * 100);
    ImGui::Text("origine flottante (%.0f, %.0f) · %d chunks de %.0f m actifs · %s", E[8], E[9], int(E[17]), E[36], bgfx::getRendererName(bgfx::getRendererType()));
    const char* METEO[] = {"clair", "pluie", "brouillard", "pluie et brouillard", "neige"};
    ImGui::Text("état narratif « %s » · météo %s (%.0f %%)", g1_narratif(), METEO[std::clamp(int(E[32]), 0, 4)], E[33] * 100);
    ImGui::Text("SimLOD %d détaillées / %d vectorielles · bâtiments %d affichés, %d éliminés (frustum) · %d chunks dessinés",
                int(E[34]), int(E[35]), rendu.batimentsVisibles, rendu.batimentsCulles, rendu.chunksVisibles);
    ImGui::Text("%s%s%s", flir ? "FLIR (F) · " : "", contours ? "contours (O) · " : "", app.mode() == EngineMode::Editor ? "ÉDITEUR : clic gauche monter, droit creuser (vue carte)" : "");
    ImGui::End();
    ImGui::SetNextWindowPos({bordDroit, float(ph) - 12}, 0, {1, 1}); ImGui::SetNextWindowBgAlpha(0.6f);
    ImGui::Begin("vitals", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoInputs);
    if (const int q = cam.mode() < 2 ? g1_porte_proche() : -1; q >= 0) ImGui::Text("U : %s la porte", q ? "fermer" : "ouvrir"); else if (const int o = cam.mode() < 2 ? g1_vehicule_ouvrant_proche() : -1; o >= 0) if (const float* O8 = g1_vehicule_ouvrants(o / 8)) { static const char* PIECE[8] = {"", "", "le capot", "le coffre", "la porte avant gauche", "la porte avant droite", "la porte arrière gauche", "la porte arrière droite"}; ImGui::Text("U : %s %s", O8[(o % 8) * G1_OUVRANT + 12] > 0.5f ? "fermer" : "ouvrir", PIECE[o % 8]); }
    if (cam.mode() < 2) { const float* g = g1_unites_gestes(); const int mien = g ? int(g[int(g1_etat()[7]) * G1_STRIDE_GESTE + 12]) : -1, pr = g1_vehicule_proche(); if (mien >= 0) ImGui::Text("N : descendre · Maj+N : changer de place"); else if (pr >= 0) ImGui::Text("N : monter (%s)", g1_vehicule_modele_nom(int(g1_vehicules()[pr * G1_STRIDE_VEHICULE]))); }
    if (int q = 0, k = cam.mode() < 2 ? g1_vehicule_soute_proche(&q) : -1; k >= 0) if (const float* O = g1_vehicule_soutes(k)) { static const char* ARCHE[12] = {"", "coffre", "coffre arrière", "benne", "soute", "caisse", "soute blindée", "porte-bagages", "plateau", "coffre latéral", "galerie", "caisse intérieure"}; int pleins = 0; const int n = g1_armes_rangees_count(); const float* A = g1_armes_rangees(); for (int i = 0; i < n; ++i) pleins += int(A[i * G1_STRIDE_RANGEE]) == k && int(A[i * G1_STRIDE_RANGEE + 1]) == q + 1; ImGui::Text("J : poser l'arme en main (%s, %d/%d)%s", ARCHE[std::clamp(int(O[1 + q * 12]), 0, 11)], pleins, int(O[6 + q * 12]), pleins ? " · Maj+J : reprendre" : ""); }
    if (cam.mode() < 2 && g1_conteneurs_count()) { int q = -1; const int k = g1_conteneur_proche(&q), porte = g1_conteneur_porte(); const float* C = g1_conteneurs(); const auto nom = [&](int i) { return g1_conteneur_modele_nom(int(C[i * G1_STRIDE_CONTENEUR])); };   // sous la main
      if (porte >= 0) ImGui::Text("Vous portez : %s · B : poser (ou charger dans un véhicule)", nom(porte));
      else if (k >= 0) { const float* c = C + k * G1_STRIDE_CONTENEUR; const int a = int(g1_conteneur_fiche(int(c[0]))[0]); ImGui::Text("%s, %.0f kg", nom(k), c[9]); if (a != 2) ImGui::Text("U : %s", c[11] > 0 ? "fermer" : a == 3 ? "ouvrir (serrure)" : "ouvrir"); if (q >= 0) { const float* e = c + 12 + q * 5; const char* n = e[0] == 1 ? g1_arme_nom(int(e[1])) : g1_conteneur_objet_nom(int(e[1])); if (e[0] == 2 && g1_conteneur_objet_pile(int(e[1]))) ImGui::Text("E : prendre %s (reste %d)", n, int(e[2])); else ImGui::Text("E : prendre %s", n); } if (a == 2 || c[5] > 0.6f) ImGui::Text("Y : déposer l'arme en main"); if (c[9] <= 45) ImGui::Text("B : porter"); } }
    ImGui::Text("%d / %d · G : %s x%d (H) %s%s", int(E[10]), int(E[11]), std::array{"grenade", "Molotov", "fumigène"}[size_t(std::clamp(int(g1_inventaire()[31]), 0, 2))], g1_inventaire()[31] > 1.5f ? int(g1_inventaire()[38]) : g1_inventaire()[31] > 0.5f ? int(g1_inventaire()[37]) : int(E[38]), g1_inventaire()[51] > 0 ? ("couché (" + std::string(SDL_GetKeyName(SDL_GetKeyFromScancode(SDL_SCANCODE_Z, SDL_KMOD_NONE, false))) + ") ").c_str() : "", E[39] > 0 ? "lancer…" : E[13] ? "ENRAYÉ — R" : E[12] > 0 ? "rechargement…" : ""); ImGui::ProgressBar(std::max(0.f, E[14]) / 100.f, {180, 6}, ""); if (const int g = g1_corps_a_corps()) ImGui::TextColored({1, 0.8f, 0.3f, 1}, "X : %s", g == 6 ? "parer juste avant le coup" : g == 4 ? "étrangler sans bruit" : g == 3 ? "frapper par derrière" : "frapper");
    ImGui::End();
    if (cam.mode() == 2) { float vp[16]; bx::mtxMul(vp, O.view, O.proj); theatre.dessiner(vp, float(pw), float(ph), [](float x, float z, const void* r) { return static_cast<const RenduMonde*>(r)->hauteur(x, z); }, &rendu); } else arme = -1;
    if (cam.mode() == 0) { float vp[16]; bx::mtxMul(vp, O.view, O.proj); dessinerArmement(vp, float(pw), float(ph)); }
    if (ecran.style == Ecran::CAMESCOPE && cam.mode() == 0 && !vz.dansLunette()) { auto* D = ImGui::GetForegroundDrawList(); char l[64]; const int hh = int(std::fmod(E[0], 24.f)), mm = int(std::fmod(E[0] * 60, 60.f)); std::snprintf(l, sizeof l, "J%03d  %02d:%02d", int(E[0] / 24) + 1, hh, mm); D->AddText(nullptr, 24, {float(pw) * 0.5f - 60, 14}, IM_COL32(235, 235, 220, 200), l); if (std::fmod(O.temps, 1.f) < 0.6f) D->AddCircleFilled({float(pw) * 0.5f - 78, 26}, 6, IM_COL32(230, 40, 30, 220)); }   // incrustation de caméscope
    if (sacOuvert) dessinerSac(&sacOuvert); if (cam.mode() < 2) dessinerCroix(croix, bordDroit - (croix.is_open ? 180.f : 85.f), float(ph) - (croix.is_open ? 250.f : 150.f));
    if (cam.mode() < 2) { mini.maj(); mini.dessiner(120, float(ph) - 120, 105, rendu.joueur, cam.lacet); }
    if (cam.mode() == 0) vz.dessiner(float(pw), float(ph), fov, armeJ, wr::handling::family_of(idJ) == wr::handling::Family::Launcher, g1_dispersion()); else if (cam.mode() == 1) ImGui::GetForegroundDrawList()->AddCircle({pw * 0.5f, ph * 0.5f}, 8, IM_COL32(255, 255, 255, 200));
    if (vz.dansLunette() && cam.mode() == 0) ImGui::SetNextWindowCollapsed(true); else if (vz.premiere != panneauFerme) { panneauFerme = vz.premiere; ImGui::SetNextWindowCollapsed(panneauFerme); }   // première personne : l'écran au jeu
    ImGui::SetNextWindowPos({float(pw) - 12, 12}, ImGuiCond_FirstUseEver, {1, 0}); ImGui::SetNextWindowSize({340, 0}, ImGuiCond_FirstUseEver);
    ImGui::Begin("Commandement"); { const ImVec2 p = ImGui::GetWindowPos(), t = ImGui::GetWindowSize(); bordDroit = p.x + t.x > float(pw) - 60 && p.x > float(pw) * 0.4f && p.y + t.y > float(ph) - 420 ? p.x - 12 : float(pw) - 12; }   // munitions et croix à gauche du panneau quand il descend jusqu'à elles
    ImGui::Combo("carte de chaleur", &heat, HEAT, 10);
    if (ImGui::Button("tactique")) cam.cible = 3.2f; ImGui::SameLine(); if (ImGui::Button("exploration")) cam.cible = 200; ImGui::SameLine(); if (ImGui::Button("carte")) cam.cible = 1200;
    if (ImGui::CollapsingHeader("Escouades (Tab)", ImGuiTreeNodeFlags_DefaultOpen)) {
      choisir(0); const int n = g1_escouades_count(); const float* e = g1_escouades();
      for (int k = 0; k < n; ++k) { const float* q = e + k * G1_STRIDE_ESCOUADE; char l[200]; std::snprintf(l, sizeof l, "%d : %d/%d · %.0f m · %s%s%s##e%d", k + 1, int(q[9]), int(q[10]), q[16], ORDRES[std::clamp(int(q[5]), 0, 8)], cam.mode() == 2 && q[6] == 1 ? " · au retour en vue tactique" : ETATS[std::clamp(int(q[6]), 0, 5)], q[12] > 0 ? " · contact" : "", int(q[0]));
        if (q[13] <= 0) ImGui::PushStyleColor(ImGuiCol_Text, {0.55f, 0.58f, 0.62f, 1}); if (ImGui::Selectable(l, int(q[0]) == choix)) choix = int(q[0]); if (q[13] <= 0) ImGui::PopStyleColor(); }
      ImGui::TextDisabled("1 tenir · 2 avancer · 3/4 déborder · 5 fixer\n6 se replier · 7 me suivre · 8 nettoyer\n9 pont provisoire · 0 état-major"); ImGui::Checkbox("tir à vue seulement (V)", &discret);
    }
    if (ImGui::CollapsingHeader("Théâtre", ImGuiTreeNodeFlags_DefaultOpen)) {
      const float* T = g1_strategie(); char l[96]; std::snprintf(l, sizeof l, "tension %.0f / 100", T[0]); ImGui::ProgressBar(T[0] / 100, {-1, 0}, l); std::snprintf(l, sizeof l, "moral mondial %.0f %%", T[1] * 100); ImGui::ProgressBar(T[1], {-1, 0}, l); { const int fj = int(E[16]); const float y = g1_loyaute(fj); std::snprintf(l, sizeof l, "loyauté de votre clan %.0f %%%s", y * 100, y < 0.35f ? " : il bascule" : ""); ImGui::ProgressBar(y, {-1, 0}, l); }
      if (int(E[5]) == 2 && T[2] + T[3] + T[4] > 0) { static const char* N[] = {"artillerie", "missile", "CBRN"};
        for (int k = 0; k < 3; ++k) { if (k) ImGui::SameLine(); std::snprintf(l, sizeof l, "%s (%.0f)", N[k], T[2 + k]); ImGui::BeginDisabled(T[2 + k] <= 0 || cam.mode() != 2); if (ImGui::RadioButton(l, arme == k)) arme = arme == k ? -1 : k; ImGui::EndDisabled(); }
        ImGui::TextDisabled("%s", cam.mode() != 2 ? "frappes : depuis la vue carte" : arme < 0 ? "choisir une arme, puis un point de la carte" : arme == 2 ? "CBRN : ruine la zone, rompt vos alliances, embargo général" : "clic gauche : tirer ; clic droit : annuler"); }
      const int ns = g1_secteurs_count(); const float* S = g1_secteurs(); const unsigned char* Tr = g1_traites(); const int nf = g1_factions_count();
      if (ImGui::BeginTable("s", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY, {0, std::min(180.f, 24.f + 18.f * float(ns))})) { ImGui::TableSetupScrollFreeze(0, 1); ImGui::TableSetupColumn("secteur", 0, 2.2f); ImGui::TableSetupColumn("moral"); ImGui::TableSetupColumn("ravit."); ImGui::TableSetupColumn("état", 0, 1.6f); ImGui::TableHeadersRow(); const float* F = g1_factions();
        for (int k = 0; k < ns; ++k) { const float* q = S + k * G1_STRIDE_SECTEUR; const int f = int(q[2]); const bool nous = f == fj || (f >= 0 && (Tr[fj * nf + f] & 1)); const uint32_t c = f >= 0 ? uint32_t(F[f * G1_STRIDE_FACTION + 22]) : 0x999999u; ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::TextColored({((c >> 16) & 255) / 255.f, ((c >> 8) & 255) / 255.f, (c & 255) / 255.f, 1}, "%s", nomSecteur(k).c_str());
          if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s\ninfrastructures : %s\ndégâts %.0f %%", f >= 0 ? g1_faction_nom(f) : "à personne", infrastructures(int(q[3])).c_str(), q[6] * 100);
          ImGui::TableNextColumn(); ImGui::Text("%.0f %%", q[4] * 100); ImGui::TableNextColumn(); if (nous) ImGui::Text("%.0f %%", q[5] * 100); else ImGui::TextDisabled("?"); ImGui::TableNextColumn(); ImGui::TextUnformatted(q[8] > 0 ? "instable" : nous && q[9] <= 0 ? "coupé" : q[7] > 0 ? "attaqué" : ""); }
        ImGui::EndTable(); }
      if (ImGui::TreeNodeEx("Divisions", ImGuiTreeNodeFlags_DefaultOpen)) { const int nd = g1_divisions_count(); const std::vector<float> Dv(g1_divisions(), g1_divisions() + size_t(nd) * G1_STRIDE_DIVISION);
        for (int k = 0; k < nd; ++k) { const float* q = &Dv[size_t(k) * G1_STRIDE_DIVISION]; if (int(q[4]) != fj) continue; if (ImGui::Selectable((nomDivision(q) + "##d" + std::to_string(int(q[0]))).c_str(), theatre.choix == int(q[0]))) { theatre.choix = int(q[0]); if (q[13] >= 0) choix = int(q[13]); } ImGui::Indent(); ImGui::PushStyleColor(ImGuiCol_Text, {0.62f, 0.66f, 0.7f, 1}); ImGui::TextWrapped("%s", etatDivision(q).c_str()); ImGui::PopStyleColor(); ImGui::Unindent(); }
        ImGui::TextDisabled("carte : clic = choisir, puis tracer\nMaj + clic = étape suivante\nAlt + clic = attaque, clic droit = annuler"); ImGui::TreePop(); }
      if (g1_ponts_count() && ImGui::TreeNodeEx("Ponts", ImGuiTreeNodeFlags_DefaultOpen)) { const float* B = g1_ponts(); for (int k = 0; k < g1_ponts_count(); ++k) { const float* q = B + k * G1_STRIDE_PONT; bool v = q[7] <= 0; if (q[8] <= 0) { ImGui::BeginDisabled(int(E[5]) != 2); if (ImGui::Checkbox(("réparer##p" + std::to_string(k)).c_str(), &v)) g1_reparation(k, v); ImGui::EndDisabled(); ImGui::SameLine(); } ImGui::TextWrapped("pont %d : %s", k + 1, etatPont(k).c_str()); } ImGui::TreePop(); }
      if (int(E[5]) == 2 && ImGui::TreeNode("Coalitions")) { const float* R = g1_relations(); static const struct { int bit; const char* nom; } TR[] = {{1, "alliance"}, {2, "passage"}, {4, "embargo"}};
        for (int f = 0; f < nf; ++f) { if (f == fj) continue; ImGui::Text("%s : relation %.0f%s", g1_faction_nom(f), R[f * nf + fj], R[nf * nf + f * nf + fj] > 0 ? ", en guerre" : ""); for (int k = 0; k < 3; ++k) { bool v = Tr[fj * nf + f] & TR[k].bit; if (k) ImGui::SameLine(); if (ImGui::Checkbox((std::string(TR[k].nom) + "##" + std::to_string(f)).c_str(), &v)) g1_traite(f, TR[k].bit, v); } }
        ImGui::TreePop(); }
    }
    if (ImGui::CollapsingHeader("Animation")) { auto& R = rendu.persos.reglages; ImGui::Checkbox("fondus selon la circonstance", &R.circonstances); if (!R.circonstances) { ImGui::SameLine(); ImGui::TextDisabled("fixe, %.2f s", double(R.fondu)); } ImGui::Checkbox("jambes PES", &R.pes); ImGui::SameLine(); ImGui::Checkbox("pieds verrouillés", &R.pieds); ImGui::SameLine(); ImGui::Checkbox("buste", &R.buste); ImGui::Text("%d personnages, %.2f ms", rendu.persos.dessines, double(msPersos));
      if (const wr::anim::Soldat* s = rendu.persos.suivi) { const auto v = s->vitesse(), p = s->pente(); ImGui::Text("joueur : %.2f m/s, foulée %.2f, %s", double(std::hypot(v.x, v.z)), double(std::fmod(s->phase(), 1.f)), s->passage() < 0 ? "allure continue (WD2)" : s->volte() ? "demi-tour ou virage (PES)" : "départ, arrêt ou pivot (PES)");
        if (s->passage() >= 0) { ImGui::SameLine(); ImGui::ProgressBar(s->passT(), {80, 0}, ""); } for (int g = 0; g < 2; ++g) { const auto a = s->appui(g); ImGui::TextColored(a.tenu ? ImVec4{0.4f, 1, 0.4f, 1} : ImVec4{0.7f, 0.7f, 0.7f, 1}, "pied %s : %s, écart %.2f m", g ? "droit" : "gauche", a.tenu ? "tenu" : "libre", double(a.ecart)); }
        ImGui::Text("pente %.0f°, bassin %.2f m", double(std::atan(std::hypot(p.x, p.z)) * 57.3f), double(s->bassinPente())); }
      ImGui::SliderFloat("écart du pied tenu (m)", &R.etire, 0.05f, 0.5f, "%.2f"); ImGui::SliderFloat("vitesse d'accroche (m/s)", &R.prise, 0.1f, 1.5f, "%.2f"); ImGui::SliderFloat("bassin en pente (m)", &R.baisse, 0, 0.5f, "%.2f"); ImGui::SliderAngle("inclinaison du pied", &R.incline, 0, 45); }
    if (ImGui::CollapsingHeader("Décrets")) {
      const float* Dc = g1_decrets(fj);
      for (int d = 0; d < 7; ++d) { bool v = Dc[d] > 0.5f; if (ImGui::Checkbox(DECRETS[d], &v)) g1_decret(fj, d, v); }
    }
    if (ImGui::CollapsingHeader("Budget")) {
      const float* Dc = g1_decrets(fj); for (int p = 0; p < 5; ++p) { float v = Dc[7 + p]; if (ImGui::SliderFloat(POSTES[p], &v, 0, 1)) g1_budget(fj, p, v); }
    }
    if (ImGui::CollapsingHeader("Factions", ImGuiTreeNodeFlags_DefaultOpen) && ImGui::BeginTable("f", 5, ImGuiTableFlags_RowBg)) {
      const float* F = g1_factions(); ImGui::TableSetupColumn("faction"); ImGui::TableSetupColumn("trésor"); ImGui::TableSetupColumn("infl."); ImGui::TableSetupColumn("stab."); ImGui::TableSetupColumn("unités"); ImGui::TableHeadersRow();
      for (int f = 0; f < g1_factions_count(); ++f) {
        const float* x = F + f * G1_STRIDE_FACTION; uint32_t c = uint32_t(x[22]); ImGui::TableNextRow();
        ImGui::TableNextColumn(); ImGui::TextColored({((c >> 16) & 255) / 255.f, ((c >> 8) & 255) / 255.f, (c & 255) / 255.f, 1}, "%s", g1_faction_id(f));
        ImGui::TableNextColumn(); ImGui::Text("%.0f", x[0]); ImGui::TableNextColumn(); ImGui::Text("%.1f %%", x[3] * 100); ImGui::TableNextColumn(); ImGui::Text("%.2f", x[7]); ImGui::TableNextColumn(); ImGui::Text("%.0f", x[14]);
      }
      ImGui::EndTable();
    }
    ImGui::Checkbox("vision thermique FLIR (F)", &flir); ImGui::SameLine(); ImGui::Checkbox("contours (O)", &contours); ImGui::Checkbox("flou de mouvement (F9)", &flouActif); ImGui::SameLine(); { bool v = !sansMembres; if (ImGui::Checkbox("flou des membres", &v)) sansMembres = !v; }
    for (size_t k = 0; k < demandes.size(); ++k) {   // négociation (Zero AI Content : texte par modèles, décision du joueur)
      ImGui::Separator(); ImGui::TextWrapped("%s", demandes[k].texte.c_str()); ImGui::TextDisabled("utilité estimée pour vous : %.2f", demandes[k].utilite);
      if (ImGui::Button(("Accepter##" + std::to_string(k)).c_str())) { g1_reponse_diplomatique(demandes[k].de, demandes[k].vers, 1, demandes[k].texte.c_str()); demandes.erase(demandes.begin() + k); break; }
      ImGui::SameLine(); if (ImGui::Button(("Refuser##" + std::to_string(k)).c_str())) { g1_reponse_diplomatique(demandes[k].de, demandes[k].vers, 0, demandes[k].texte.c_str()); demandes.erase(demandes.begin() + k); break; }
    }
    if (ImGui::CollapsingHeader("Journal", ImGuiTreeNodeFlags_DefaultOpen)) for (auto& [l, grave] : fil) { if (grave) ImGui::PushStyleColor(ImGuiCol_Text, {0.89f, 0.27f, 0.23f, 1}); ImGui::TextWrapped("%s", l.c_str()); if (grave) ImGui::PopStyleColor(); }
    ImGui::End();
    if (nu && reporter.actif) { ImGui::EndFrame(); ImGui::NewFrame(); if (!reporter.legende.empty()) { const float* u = g1_unites() + std::max(0, reporter.sujet()) * G1_STRIDE_UNITE; const int f = int(u[7]); const std::string s = std::string(f >= 0 ? g1_faction_nom(f) : "") + "  ·  " + reporter.legende; ImDrawList* D = ImGui::GetForegroundDrawList(); const ImVec2 z = ImGui::CalcTextSize(s.c_str()); const float x = 14, y = io.DisplaySize.y - z.y - 14; D->AddRectFilled({x - 6, y - 4}, {x + z.x + 6, y + z.y + 4}, IM_COL32(0, 0, 0, 130), 3); D->AddText({x, y}, IM_COL32(245, 245, 235, 255), s.c_str()); } }   // sans tableau de bord : la légende seule
    ImGui::Render(); if (!nu || reporter.actif) imgui_bgfx::render(250, ImGui::GetDrawData());

    if (!capture.empty() && ++image == images) bgfx::requestScreenShot(BGFX_INVALID_HANDLE, capture.c_str());
    if (film.actif() && horloge > 0.4) { bgfx::requestScreenShot(BGFX_INVALID_HANDLE, "film"); film.t += dt; if (film.t >= film.duree) { bgfx::frame(); bgfx::frame(); fin = true; continue; } }
    bgfx::frame();
    if (!capture.empty() && (rappels.capturee || image > images + 10)) fin = true;
  }
  film.fermer(); mini.liberer(); rendu.shutdown(); imgui_bgfx::shutdown(); ImGui_ImplSDL3_Shutdown(); ImGui::DestroyContext(); bgfx::shutdown(); SDL_DestroyWindow(win); SDL_Quit();
  return 0;
}

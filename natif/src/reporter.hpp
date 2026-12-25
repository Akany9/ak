// Caméra d'observateur et film : elle regarde, elle ne commande rien. Le sujet change selon ce que l'IA est en train de faire.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>
#include <g1/api.h>
#ifdef _WIN32
#define G1_OUVRIR _popen
#define G1_FERMER _pclose
#define G1_BINAIRE "wb"
#else
#define G1_OUVRIR popen
#define G1_FERMER pclose
#define G1_BINAIRE "w"
#endif

struct Reporter {
  bool actif = false; int faction = -1; std::string legende; float eye[3] = {}, fwd[3] = {0, 0, 1};   // faction : la seule suivie, −1 : toutes
  void signaler(int unite, float poids, float duree, const std::string& texte) { if (unite >= 0) vedettes_[unite] = {poids, duree, texte}; }   // un événement du cœur le met en vue quelque temps
  void maj(float dt, float (*sol)(float, float, const void*), const void* ctx) {
    const float *U = g1_unites(), *G = g1_unites_gestes(); const int n = g1_unites_count(); if (n <= 0) return; for (auto i = vedettes_.begin(); i != vedettes_.end();) if ((i->second.reste -= dt) <= 0) i = vedettes_.erase(i); else ++i;
    if (int(munitions_.size()) != n) munitions_.assign(size_t(n), -1); if (int(tirs_.size()) != n) tirs_.assign(size_t(n), 0.f);
    const auto note = [&](int i, std::string& t) { const float *u = U + i * G1_STRIDE_UNITE, *g = G + i * G1_STRIDE_GESTE; if (u[13] > 0 || u[16] > 0 || (faction >= 0 && int(u[7]) != faction && u[31] <= 0)) return -1.f; if (u[8] == 4) { t = "à terre"; return u[31] > 0 ? 5.f : -1.f; }
      float s = 5 + std::min(3.f, u[5]); t = u[21] > 1 ? "au combat" : u[21] > 0 ? "aux aguets" : u[5] > 0.3f ? "en marche" : u[66] == 1 ? "au repos, l'arme à la bretelle" : "en faction"; if (u[21] > 1) s = 14; if (u[41] >= 0) { s = u[42] == 0 ? 22.f : 12.f; t = u[42] == 0 ? "au volant" : "passager"; }
      if (tirs_[size_t(i)] > 0) { s = 40; t = "fait feu"; } if (u[18] > 0) { s = std::max(s, 24.f); t = "recharge"; } if (u[19] > 0) { s = 60; t = "lance une grenade"; } if (u[47] > 0) { s = 45; t = "emporte une caisse"; } if (u[50] != 0) { s = 55; t = u[50] > 0 ? "ramasse une caisse" : "pose sa caisse"; }
      if (g[0] > 0 && u[41] < 0) { s = 50; t = "à la portière"; } if (u[31] > 0) { s = u[31] < 8 ? 110.f : 60.f; t = u[31] == 4 ? "étrangle une sentinelle" : u[31] < 8 ? "au corps à corps" : "surpris au corps à corps"; } if (const auto v = vedettes_.find(int(u[15])); v != vedettes_.end() && u[31] <= 0) { s = std::max(s, v->second.poids); t = v->second.texte; } return s; };
    for (int i = 0; i < n; ++i) { const int m = int(U[i * G1_STRIDE_UNITE + 10]); tirs_[size_t(i)] = munitions_[size_t(i)] > m ? 1.5f : tirs_[size_t(i)] - dt; munitions_[size_t(i)] = m; }
    std::string t, tm; float ici = sujet_ >= 0 && sujet_ < n ? note(sujet_, t) : -1, mieux = -1; int k = -1; if (ici < 0 && mort_ < 2.5f && sujet_ >= 0) { mort_ += dt; ici = 100; t = legende; } else if (ici >= 0) mort_ = 0; tenu_ += dt;
    for (int i = 0; i < n; ++i) { std::string q; const float s = note(i, q); if (s > mieux) { mieux = s; k = i; tm = q; } } if (k < 0 && sujet_ < 0) return;
    if (k >= 0 && k != sujet_ && (sujet_ < 0 || ici < 0 || (tenu_ > 4 && mieux > ici * 1.35f + 3) || (tenu_ > 1.2f && mieux > ici + 45) || (tenu_ > 14 && mieux > ici * 0.9f))) { const float *a = U + k * G1_STRIDE_UNITE; coupe_ = sujet_ < 0 || std::hypot(a[0] - vise_[0], a[2] - vise_[2]) > 25; sujet_ = k; tenu_ = mort_ = 0; t = tm; angle_ = 1e9f; }
    legende = t; const float* u = U + sujet_ * G1_STRIDE_UNITE; float c[3] = {u[0], u[1] + (u[14] > 0 ? 0.9f : 1.25f), u[2]}, loin = u[21] > 1 ? 5.2f : 4.2f, cap = u[3]; const bool bord = u[41] >= 0 && int(u[41]) < g1_vehicules_count();
    if (bord) { const float* v = g1_vehicules() + int(u[41]) * G1_STRIDE_VEHICULE; c[0] = v[1]; c[1] = v[2] + 1.2f; c[2] = v[3]; loin = 9.5f; cap = std::atan2(2 * (v[5] * v[7] + v[4] * v[6]), 1 - 2 * (v[5] * v[5] + v[6] * v[6])); } else if (u[31] > 0) { c[0] = u[33]; c[2] = u[34]; loin = 3.4f; cap = u[35]; }
    // l'angle : trois quarts arrière de préférence, sans rien entre l'œil et l'homme ; on n'en change que s'il est bouché
    const auto degage = [&](float a, float d) { const float s = 0.24f, x = c[0] - std::sin(a) * std::cos(s) * d, y = c[1] + std::sin(s) * d, z = c[2] - std::cos(a) * std::cos(s) * d; return std::min(1.f, g1_libre(c[0], c[1], c[2], x, y, z)); }; const float vu = angle_ < 1e8f ? degage(angle_, loin) : 0; bouche_ = vu < 0.7f ? bouche_ + dt * (vu < 0.4f ? 4 : 1) : 0;   // collée à l'homme (escalier, porte) : elle en change quatre fois plus vite
    if (angle_ > 1e8f || bouche_ > 0.5f) { const float w0 = angle_ < 1e8f ? angle_ : cap + (u[31] > 0 ? 1.5f : 0.6f); float b = -1e9f, r = w0; for (int i = 0; i < 16; ++i) { const float a = w0 + float(i) * 0.3927f, e = std::fabs(std::remainder(a - w0, 6.2831853f)), s = degage(a, loin) * 4 - e * 0.35f; if (s > b) { b = s; r = a; } } coupe_ |= vu < 0.4f && degage(r, loin) > 0.6f && tenu_ > 0.8f; angle_ = r; bouche_ = 0; }   // franc changement de plan plutôt que de traverser un mur
    if (bord) angle_ += std::remainder(cap + 0.55f - angle_, 6.2831853f) * (1 - std::exp(-dt * 1.2f)); else if (u[31] <= 0 && u[5] > 0.6f) angle_ += std::remainder(cap + 0.5f - angle_, 6.2831853f) * (1 - std::exp(-dt * 0.5f)); else angle_ += dt * 0.05f;
    const float k1 = coupe_ ? 1 : 1 - std::exp(-dt * 6), k2 = coupe_ ? 1 : 1 - std::exp(-dt * 3.5f); for (int i = 0; i < 3; ++i) vise_[i] += (c[i] - vise_[i]) * (bord && !coupe_ ? 1 - std::exp(-dt * 12) : k1); lisse_ = coupe_ ? angle_ : lisse_ + std::remainder(angle_ - lisse_, 6.2831853f) * k2; dist_ += (loin - dist_) * k2; coupe_ = false;
    const float s = 0.24f, f[3] = {std::sin(lisse_) * std::cos(s), -std::sin(s), std::cos(lisse_) * std::cos(s)}, l = std::clamp(g1_libre(vise_[0], vise_[1], vise_[2], vise_[0] - f[0] * dist_, vise_[1] - f[1] * dist_, vise_[2] - f[2] * dist_) * 0.93f, 0.18f, 1.f); recul_ = l < recul_ ? l : recul_ + (l - recul_) * k2;
    for (int i = 0; i < 3; ++i) eye[i] = vise_[i] - f[i] * dist_ * recul_; eye[1] = std::max(eye[1], sol(eye[0], eye[2], ctx) + 0.4f); float d[3], q = 0; for (int i = 0; i < 3; ++i) { d[i] = vise_[i] + (i == 1 ? 0.1f : 0.f) - eye[i]; q += d[i] * d[i]; } q = std::sqrt(std::max(q, 1e-6f)); for (int i = 0; i < 3; ++i) fwd[i] = d[i] / q;
  }
  int sujet() const { return sujet_; }
 private:
  struct Vedette { float poids = 0, reste = 0; std::string texte; }; std::map<int, Vedette> vedettes_; std::vector<int> munitions_; std::vector<float> tirs_;
  int sujet_ = -1; float tenu_ = 0, mort_ = 0, angle_ = 1e9f, lisse_ = 0, dist_ = 5, bouche_ = 0, recul_ = 1, vise_[3] = {}; bool coupe_ = true;
};

struct Film {   // chaque image rendue part à ffmpeg, à pas de temps fixe : le film est fluide même si la machine rame
  std::string sortie; int ips = 30, larg = 0, haut = 0; double duree = 20, avance = 0, t = 0; FILE* f = nullptr; std::vector<uint8_t> ligne; bool rate = false;
  bool actif() const { return !sortie.empty(); }
  void image(uint32_t w, uint32_t h, uint32_t pas, const uint8_t* p, bool retourne) {
    if (!f && !rate) { std::string s; for (char c : sortie) if (c != '\'' && c != '"' && c != '\\' && c != '`' && c != '$') s += c; const std::string q(1, '"'); larg = int(w); haut = int(h);
      const std::string cmd = "ffmpeg -loglevel error -y -f rawvideo -pix_fmt bgra -s " + std::to_string(w) + "x" + std::to_string(h) + " -r " + std::to_string(ips) + " -i - -vf \"crop=trunc(iw/2)*2:trunc(ih/2)*2\" -c:v libx264 -preset veryfast -crf 21 -pix_fmt yuv420p -movflags +faststart " + q + s + q; f = G1_OUVRIR(cmd.c_str(), G1_BINAIRE); if (!f) { rate = true; std::fprintf(stderr, "film : ffmpeg introuvable\n"); } }
    if (!f || int(w) != larg || int(h) != haut) return; for (uint32_t y = 0; y < h; ++y) std::fwrite(p + size_t(retourne ? h - 1 - y : y) * pas, 1, size_t(w) * 4, f);
  }
  void fermer() { if (f) { const int r = G1_FERMER(f); std::printf("film : %s, %.1f s à %d images/s%s\n", sortie.c_str(), t, ips, r ? " (ffmpeg a signalé une erreur)" : ""); f = nullptr; } }
};

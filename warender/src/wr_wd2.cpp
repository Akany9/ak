#include <wr/wr_wd2.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace wr::wd2 {
uint64_t hacher(std::string c) {
  uint64_t h = 0xcbf29ce484222325ull;
  for (char& x : c) { if (x == '/') x = '\\'; else if (x >= 'A' && x <= 'Z') x = char(x + 32); h = (h * 0x100000001b3ull) ^ uint8_t(x); }
  return (h & 0x1fffffffffffffffull) | 0xa000000000000000ull;
}

// En-tête de 28 octets (nombre d'entrées en 24), puis 20 octets par entrée : nom (64 bits), position / 4 et ses 2 bits bas, taille stockée (30 bits),
// taille décompressée (30 bits) et méthode (2 bits : 0 stocké, 2 LZ4LW).
bool lireFat(std::span<const uint8_t> b, std::vector<Entree>& e, std::string& err) {
  uint32_t t[7]; if (b.size() < 28 || (std::memcpy(t, b.data(), 28), std::memcmp(b.data(), "5TAF", 4) != 0) || t[1] != 11) { err = ".fat « 5TAF » version 11 attendu"; return false; }
  if ((b.size() - 28) / 20 < t[6]) { err = ".fat tronqué"; return false; }
  std::vector<Entree> r(t[6]);
  for (size_t i = 0; i < r.size(); ++i) { uint32_t x[5]; std::memcpy(x, b.data() + 28 + 20 * i, 20);
    r[i] = {uint64_t(x[1]) << 32 | x[0], uint64_t(x[3]) << 2 | x[2] >> 30, x[2] & 0x3fffffff, x[4] >> 2, (x[4] & 3) != 0};
    if ((x[4] & 3) == 1 || (x[4] & 3) == 3) { err = ".fat : méthode de compression inconnue"; return false; }
    if (i && r[i].nom < r[i - 1].nom) { err = ".fat : entrées non triées"; return false; }
    if (!r[i].compresse) r[i].taille = r[i].stocke; }
  e = std::move(r); return true;
}

const Entree* trouver(const std::vector<Entree>& e, uint64_t nom) {
  const auto i = std::lower_bound(e.begin(), e.end(), nom, [](const Entree& a, uint64_t n) { return a.nom < n; }); return i != e.end() && i->nom == nom ? &*i : nullptr;
}

// Bloc LZ4 avec trois différences : un entier variable en tête (taille de la dernière zone) ; un décalage ≥ 0xE000 porte un troisième octet (poids 2^13) ;
// décompression sur place. L'entrée est posée à la fin du tampon de sortie : dans la dernière zone, dès que l'écriture rattrape la lecture (il reste au
// moins autant d'octets à lire qu'à écrire), les octets restants sont déjà à leur place et la fin du bloc est brute.
bool decompresser(std::span<const uint8_t> s, size_t taille, std::vector<uint8_t>& d) {
  const size_t n = s.size(); size_t i = 0, fin = 0; d.clear(); if (taille > (1u << 30)) return false; d.reserve(taille);
  for (int k = 0;; k += 7) { if (i >= n || k > 28) return false; const uint8_t c = s[i++]; fin |= size_t(c & 127) << k; if (!(c & 128)) break; }
  const auto suite = [&](size_t& l) { uint8_t c; do { if (i >= n) return false; c = s[i++]; l += c; } while (c == 255); return true; };
  const auto rattrape = [&] { const size_t r = n - i, m = taille - d.size(); if (d.size() + fin <= taille || r < m) return false; d.insert(d.end(), s.end() - std::ptrdiff_t(m), s.end()); return true; };
  while (i < n) {
    if (rattrape()) return true;
    const uint8_t t = s[i++]; size_t l = t >> 4, m = t & 15; if (l == 15 && !suite(l)) return false;
    if (l > n - i || l > taille - d.size()) return false;
    d.insert(d.end(), s.begin() + std::ptrdiff_t(i), s.begin() + std::ptrdiff_t(i + l)); i += l;
    if (i == n) break;
    if (rattrape()) return true;
    if (n - i < 2) return false;
    size_t o = s[i] | size_t(s[i + 1]) << 8; i += 2;
    if (o >= 0xE000) { if (i >= n) return false; o += size_t(s[i++]) << 13; }
    if (m == 15 && !suite(m)) return false;
    m += 4;
    if (o == 0 || o > d.size() || m > taille - d.size()) return false;
    for (size_t k = 0; k < m; ++k) d.push_back(d[d.size() - o]);
  }
  return d.size() == taille;
}

bool lireEnteteMab(std::span<const uint8_t> b, EnteteMab& e, std::string& err) {
  uint32_t magie; float v[2]; if (b.size() < 128 || (std::memcpy(&magie, b.data(), 4), magie != 0x46AF)) { err = ".mab attendu"; return false; }
  std::memcpy(v, b.data() + 40, 8); const float n = v[0] * v[1];
  if (!(v[0] > 0 && v[0] < 3600 && v[1] >= 1 && v[1] <= 240) || std::fabs(n - std::round(n)) > 0.01f) { err = ".mab : durée ou cadence inattendue"; return false; }
  e = {v[0], v[1], int(std::lround(n)) + 1}; return true;
}

bool lireNomFranchissement(const std::string& chemin, NomFranchissement& r) {
  const size_t s = chemin.find_last_of("\\/") + 1, p = chemin.rfind(".mab"); if (p == std::string::npos || p < s) return false;
  NomFranchissement n; n.nom = chemin.substr(s, p - s);
  const auto couper = [](const std::string& t, char c) { std::vector<std::string> v; size_t a = 0; for (;;) { const size_t f = t.find(c, a); v.push_back(t.substr(a, f - a)); if (f == std::string::npos) return v; a = f + 1; } };
  const std::vector<std::string> P = couper(n.nom, '_'); if (P.size() < 6) return false;
  const std::vector<std::string> M = couper(P[1], '-'); if (M[0] != "vaultover" || P[3] != "000f") return false;   // sorties de couverture et prises : autres règles
  n.posture = P[4]; n.arme = P[5];
  const auto allure = [](const std::string& m) { return m == "idle" || m == "jog" || m == "sprint"; };
  for (size_t i = 1; i < M.size(); ++i) { const std::string& m = M[i]; int cm = 0; size_t k = 0; while (k < m.size() && k < 4 && m[k] >= '0' && m[k] <= '9') cm = cm * 10 + (m[k++] - '0');
    if (k && m.compare(k, m.npos, "cm") == 0) (n.obstacleCm ? n.descenteCm : n.obstacleCm) = cm;
    else if (allure(m)) (n.entree.empty() ? n.entree : n.sortie) = m;
    else if (m != "long" && m != "vaultover" && m != "to" && m != "climbdown" && m != "tranout" && m != "tranindown") n.variante += (n.variante.empty() ? "" : "-") + m; }
  if (n.entree.empty() || !n.obstacleCm) return false;
  if (n.sortie.empty()) n.sortie = n.entree;
  r = std::move(n); return true;
}

std::string nomClip(const std::string& chemin) {
  const size_t s = chemin.find_last_of("\\/") + 1, a = chemin.find('_', s), z = chemin.find('_', a == std::string::npos ? a : a + 1); return a == std::string::npos ? "wd2_" + chemin.substr(s) : "wd2_" + chemin.substr(a + 1, z == std::string::npos ? z : z - a - 1);
}
}  // namespace wr::wd2

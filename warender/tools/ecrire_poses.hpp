// Écriture d'os_clips.bin (« PGOS », 15 points, mm) et d'anim_clips.bin (« PGAN », 20 quaternions puis le bassin en mm), communs aux outils d'extraction.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <string>
#include <utility>
#include <vector>

#include <wr/wr_pose.hpp>

namespace wr::outils {
using Paquets = std::vector<std::pair<std::string, std::vector<int16_t>>>;     // nom du clip (63 octets au plus) → mots, image par image
inline void empiler(std::vector<int16_t>& v, const anim::PoseOs& o) {
  for (const auto& q : o.q) for (float x : {q.x, q.y, q.z, q.w}) v.push_back(int16_t(std::lround(x * 32767)));
  for (float x : {o.bassin.x, o.bassin.y, o.bassin.z}) v.push_back(int16_t(std::lround(x * 1000)));
}
inline bool ecrire(Paquets v, const char* magie, uint32_t nb, size_t mots, const std::string& chemin) {
  struct Entree { char nom[64]; uint32_t images, position; }; static_assert(sizeof(Entree) == 72);
  std::sort(v.begin(), v.end());                                             // OsView cherche par dichotomie
  std::ofstream g(chemin, std::ios::binary); const uint32_t h[4] = {2, uint32_t(v.size()), nb, 1000}; g.write(magie, 4); g.write(reinterpret_cast<const char*>(h), sizeof h); uint32_t at = 0;
  for (const auto& [n, P] : v) { Entree x{}; std::memcpy(x.nom, n.data(), std::min<size_t>(n.size(), 63)); x.images = uint32_t(P.size() / mots); x.position = at; at += uint32_t(P.size()); g.write(reinterpret_cast<const char*>(&x), sizeof x); }
  for (const auto& [n, P] : v) g.write(reinterpret_cast<const char*>(P.data()), std::streamsize(P.size() * 2));
  g.close(); return bool(g);
}
}  // namespace wr::outils

// Sons haute définition inclus dans l'exécutable : banques .sqbank (échantillons réels, plusieurs nuances
// par note) ajoutées à la fin du fichier par tools/hdsounds/append_payload.py, puis projetées en mémoire.
// Seules les pages lues pendant le jeu sont chargées par le système.
//
// Structure de la charge utile (à la fin du fichier) :
//   [banques alignées sur 4096 octets][index JSON][pied 32 o : "SQHDPAK1", u64 décalage index, u64 taille index, u64 0]
// Index : {"banks":[{"id":"grand","name":"…","off":…,"size":…,"src":"…"}], "credits":"…"}
// Les décalages sont absolus dans le fichier. Variable d'environnement SQ_HDSOUNDS : autre fichier à lire
// (développement : charge utile seule, sans exécutable devant).
#pragma once
#include <memory>
#include <string>
#include <vector>

namespace audio::bank { class MappedSoundBank; }

namespace sq::hd {

struct Entry { std::string id, name, src; unsigned long long off = 0, size = 0; };

bool available();                                   // charge utile trouvée
const std::vector<Entry>& entries();
const std::string& credits();                       // sources et licences des enregistrements
// Banque HD de l'instrument du catalogue (grand, violin, kit-acoustic…), ou nullptr. Fil principal.
std::shared_ptr<const audio::bank::MappedSoundBank> bank(const std::string& instId);
bool has(const std::string& instId);
// Ouvre toutes les banques (fil principal, au démarrage). Ensuite find() est sûr depuis le fil audio :
// la table ne change plus.
void init();
const std::shared_ptr<const audio::bank::MappedSoundBank>& find(const std::string& instId);

}  // namespace sq::hd

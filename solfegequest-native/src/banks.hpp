// Banques de sons .sqbank (noyau audio « solfege_quest_core », third_party/sq_core) :
// fabrication d'une banque à partir d'un dossier d'échantillons WAV / NCW, registre des banques chargées
// (fichiers projetés en mémoire), et instruments « sqbank:<nom> » utilisables par les pistes.
#pragma once
#include <atomic>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace audio::bank { class MappedSoundBank; }

namespace sq::banks {

struct SampleFile {
    std::string path;
    int root = 60;                 // note MIDI de l'échantillon
    int velLayer = -1;             // couche de vélocité détectée (-1 : aucune)
};

// Analyse d'un nom de fichier : note (C3, F#4, Do3, Sol#2, 60…) et couche de vélocité (v1…, pp…ff)
bool parseName(const std::string& fileName, int* midi, int* velLayer);

// Fabrique une banque à partir des échantillons ; renvoie "" ou un message d'erreur.
std::string build(const std::vector<SampleFile>& files, const std::string& outPath, std::string* report = nullptr);

// Importe tous les WAV / NCW du dossier contenant « anyFile » vers <données>/banks/<dossier>.sqbank ;
// renvoie le nom de la banque, ou "" (erreur dans *err).
std::string importFolder(const std::string& anyFile, std::string* err, std::string* report);
// Copie une banque .sqbank existante dans le dossier des banques ; renvoie son nom.
std::string importBankFile(const std::string& path, std::string* err);

std::string dir();                                                   // <données>/banks
std::vector<std::string> list();                                     // noms des banques disponibles
std::shared_ptr<const audio::bank::MappedSoundBank> get(const std::string& name);   // charge à la demande
void registerInstruments();                                          // ajoute « sqbank:<nom> » au catalogue
inline bool isBank(const std::string& inst) { return inst.rfind("sqbank:", 0) == 0; }
inline std::string bankName(const std::string& inst) { return inst.substr(7); }

}  // namespace sq::banks

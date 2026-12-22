// Plug-ins tiers dans l'application : catalogue (analyse des dossiers VST3 / CLAP), instances par piste,
// fenêtres d'interface, réglages génériques, applications autonomes (.exe) intégrées (Windows).
#pragma once
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace sq {
class App;
struct Project;
struct Track;
}  // namespace sq
namespace sq::plug { class Instance; }

namespace sq::plugins {

// ---- fil principal
void sync(const Project& p);                                    // instances des pistes « plug: » (création, libération)
void idle(App& a);                                              // à chaque image : plug-ins, fenêtres, analyse
void storeStates(Project& p);                                   // état des plug-ins → track.extra["plugState"]
void shutdown();
void openEditor(App& a, const std::string& trackId);
void allNotesOff();
std::string displayName(const std::string& inst);               // nom lisible d'une clé « plug: »
void libraryRows(App& a, const std::function<bool(const std::string&)>& match);   // Bibliothèque › Instruments
void smartPanel(App& a, const Track& t);                        // Smart Controls d'une piste plug-in
void testAction(App& a, const std::string& k, const std::string& v);   // SQ_TEST : plugadd=<fichier>, plugui=1

void insertsPanel(App& a, const Track& t);                      // effets de la piste (10 emplacements, façon console FL)
void windows(App& a);                                           // fenêtres ImGui : réglages des plug-ins intégrés, gestionnaire
void openManager();
bool wantResync();                                              // un chargement attend l'image suivante (écran d'attente)                                             // Gestionnaire de plug-ins (dossiers, chemins, analyse, .exe)
int insertCount(const Track& t);                                // emplacements occupés

// ---- tout fil (sous verrou) : instance d'une piste, lue par Audio::update
std::shared_ptr<plug::Instance> forTrack(const std::string& trackId);
struct InsertRt { std::shared_ptr<plug::Instance> inst; float mix = 1; };
std::vector<InsertRt> insertsFor(const std::string& trackId);   // effets actifs, dans l'ordre de la chaîne

}  // namespace sq::plugins

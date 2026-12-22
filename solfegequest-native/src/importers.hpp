// Importations de la Composition : MIDI configurable, audio → notes, correction des fausses notes,
// partitions PDF / images (reconnaissance optique), bounce WAV → banque .sqbank.
#pragma once
#include <string>

namespace sq {
class App;
std::string gmInstrument(int program, bool drums);   // programme General MIDI → instrument du catalogue
void openMidiImport(const std::string& path);
void openAudioTranscription(const std::string& path);
void importAudioTrack(App& a, const std::string& path);   // fichier audio (WAV, MP3, FLAC) → nouvelle piste audio
void openTakeTranscription(const std::string& regionId);
void openCorrection(const std::string& regionId);
void openBounceImport();
void openOmr(const std::string& path);                 // omr.cpp
void omrWindow(App& a);                                // omr.cpp
void importWindows(App& a);                            // à appeler à chaque cadre
void importMenuButton(App& a);                         // bouton « Importer » de la barre de transport
// Export (export_ui.cpp) : fenêtre de rendu WAV / FLAC / MIDI (Ctrl+R)
void openExport();
void openExportAs(int fmt);                                       // 0 WAV, 1 FLAC
std::string exportMidiFile(App& a, const std::string& path);      // "" ou message d'erreur
// Projet & partage, aide rapide (project_ui.cpp)
void openShare();
void openHelp();
void projectWindows(App& a);
void exportWindow(App& a);
void exportShutdown();
void exportTestAction(App& a, const std::string& key, const std::string& value);
void importTestAction(App& a, const std::string& what);  // banc d'essai : « omr-analyze », « omr-import », « midi-import », « audio-import »
void omrTestAction(App& a, int what);
int catalogInstIndex(const std::string& id);                   // index dans catalog().instruments
bool catalogInstCombo(const char* id, int* idx, float width);  // liste des instruments par catégorie
// Boucles personnelles (loops_ui.cpp)
void loopsToolbar(App& a);                       // boutons « Créer une boucle » et « Importer une boucle »
void loopsList(App& a, bool imported, const std::string& query);  // panneau « Mes boucles » / « Importées »
size_t loopsCount(bool imported);
void loopWindows(App& a);                        // fenêtres de création / d'import (à chaque cadre)
void openLoopImport(const std::string& path);
void loopsTestAction(App& a, const std::string& key, const std::string& value);                  // omr.cpp : 0 reconnaître, 1 importer
}  // namespace sq

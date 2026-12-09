// Importations de la Composition : MIDI configurable, audio → notes, correction des fausses notes,
// partitions PDF / images (reconnaissance optique), bounce WAV → banque .sqbank.
#pragma once
#include <string>

namespace sq {
class App;
std::string gmInstrument(int program, bool drums);   // programme General MIDI → instrument du catalogue
void openMidiImport(const std::string& path);
void openAudioTranscription(const std::string& path);
void openTakeTranscription(const std::string& regionId);
void openCorrection(const std::string& regionId);
void openBounceImport();
void openOmr(const std::string& path);                 // omr.cpp
void omrWindow(App& a);                                // omr.cpp
void importWindows(App& a);                            // à appeler à chaque cadre
void importMenuButton(App& a);                         // bouton « Importer » de la barre de transport
void importTestAction(App& a, const std::string& what);  // banc d'essai : « omr-analyze », « omr-import », « midi-import », « audio-import »
void omrTestAction(App& a, int what);                  // omr.cpp : 0 reconnaître, 1 importer
}  // namespace sq

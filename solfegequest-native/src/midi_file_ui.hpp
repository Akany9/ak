// Studio › Lecteur MIDI (midi_file_ui.cpp) : fichier .mid, double portée, Wait-for-Note, entrée MIDI.
#pragma once
#include <string>
#include <vector>

namespace sq {
class App;
bool midiFileOpen(const std::string& path);                  // charge un .mid dans le lecteur
bool midiFileUseBank(const std::string& path);               // banque .sqbank pour le morceau et l'élève
void midiFileArgs(const std::vector<std::string>& args);     // ligne de commande : [banque.sqbank] [morceau.mid]
void midiFileStudentKey(int midi, bool on);                  // piano à l'écran / AZERTY → Wait-for-Note
void midiInSection();                                        // sélecteur du port d'entrée MIDI
void midiInShutdown();
void midiFileTestAction(App& a, const std::string& key, const std::string& value);
}  // namespace sq

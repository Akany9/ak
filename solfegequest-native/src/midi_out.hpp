// Sortie MIDI native : Music Learning devient un contrôleur maître pour tout instrument virtuel externe
// (en mode Standalone, via un port virtuel loopMIDI sous Windows, IAC sous macOS, snd-virmidi sous Linux).
//   Windows : winmm (midiOutGetNumDevs, midiOutGetDevCapsA, midiOutOpen, midiOutShortMsg, midiOutClose).
//   Linux   : périphériques ALSA « rawmidi » /dev/snd/midiC*D* (noms lus dans /proc/asound), sans bibliothèque.
//   macOS   : liste vide (CoreMIDI non lié) — le moteur interne reste utilisé.
// Les envois sont protégés par un verrou : appelables depuis l'interface comme depuis un fil de lecture.
#pragma once
#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

namespace sq {

class MidiOutPort {
public:
    MidiOutPort() = default;
    ~MidiOutPort() { close(); }
    MidiOutPort(const MidiOutPort&) = delete;
    MidiOutPort& operator=(const MidiOutPort&) = delete;

    std::vector<std::string> listPorts();
    bool openPort(unsigned int index);
    void close();
    bool isOpen() const;
    int portIndex() const { return index_; }
    std::string portName() const { return name_; }
    std::string lastError() const { return error_; }

    void sendNoteOn(uint8_t channel, uint8_t note, uint8_t velocity);
    void sendNoteOff(uint8_t channel, uint8_t note);
    void sendAllNotesOff(uint8_t channel);                       // CC 123
    void sendControlChange(uint8_t channel, uint8_t cc, uint8_t value);
    void sendProgramChange(uint8_t channel, uint8_t program);
    void sendShort(uint8_t status, uint8_t d1, uint8_t d2);      // message de 3 octets (2 pour 0xC0/0xD0)

private:
    mutable std::mutex mu_;
    int index_ = -1;
    std::string name_, error_;
#ifdef _WIN32
    void* handle_ = nullptr;   // HMIDIOUT
#else
    int fd_ = -1;
    std::vector<std::string> paths_;
#endif
    void writeLocked(const uint8_t* b, size_t n);
};

// Routage des notes jouées en direct (piano virtuel, clavier d'ordinateur)
enum class MidiRoute { Internal = 0, Both = 1, ExternalOnly = 2 };
struct MidiOutState {
    MidiOutPort port;
    MidiRoute route = MidiRoute::Both;   // effectif seulement si un port est ouvert
    int channel = 0;                     // 0..15 (le canal 10 = 9 pour la batterie GM)
    std::vector<std::string> ports;      // dernière liste
    std::atomic<float> offsetMs{0};      // lecteur MIDI : décalage d'envoi (compense la latence audio / du synthé)
    bool internalEnabled() const { return !port.isOpen() || route != MidiRoute::ExternalOnly; }
    bool externalEnabled() { return port.isOpen() && route != MidiRoute::Internal; }
};
MidiOutState& midiOut();

// Lecteur MIDI natif (midi_player.cpp) : fil d'envoi des notes du projet vers le port ouvert.
void midiPlayerTick();     // à chaque cadre : active le routage et démarre le fil au besoin
void midiPlayerStop();     // à la fermeture (avant l'arrêt du moteur audio)
class App;
void trackMidiMenu(App& a, const std::string& trackId);   // sous-menu « Sortie MIDI externe » d'une piste
void midiProjectSection(App& a);                          // section « Lecture du projet » du sélecteur MIDI
bool trackMidiInfo(const App& a, const std::string& trackId, int* channel);   // piste routée vers le port ?

}  // namespace sq

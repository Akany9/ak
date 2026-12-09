// Entrée MIDI matérielle (clavier maître, piano numérique, port virtuel) :
//   Windows : winmm (midiInGetNumDevs, midiInGetDevCapsA, midiInOpen + CALLBACK_FUNCTION, midiInStart/Stop/Close) ;
//   Linux   : ALSA « rawmidi » /dev/snd/midiC*D* lu par un fil dédié (+ SQ_MIDI_IN_DEVICE=/chemin pour un FIFO) ;
//   macOS   : liste vide (CoreMIDI non lié).
// Les messages courts (0x80 NoteOff, 0x90 NoteOn, 0xB0 CC, 0xE0 Pitch Bend) sont poussés tels quels dans une file
// SPSC (statut | d1 << 8 | d2 << 16) lue par le fil audio : ni allocation ni verrou dans le rappel système.
#pragma once
#include <atomic>
#include <cstdint>
#include <string>
#include <thread>
#include <vector>

#include "core/midi_schedule.hpp"

namespace audio::driver {

using MidiInRing = sq::midisched::SpscRing<uint32_t, 1024>;

inline uint32_t packMidi(uint8_t st, uint8_t d1, uint8_t d2) noexcept { return uint32_t(st) | uint32_t(d1) << 8 | uint32_t(d2) << 16; }
inline bool acceptedStatus(uint8_t st) noexcept {
    uint8_t t = st & 0xF0u;
    return t == 0x80u || t == 0x90u || t == 0xB0u || t == 0xE0u;
}

class MidiInPort {
public:
    MidiInPort() = default;
    ~MidiInPort() { close(); }
    MidiInPort(const MidiInPort&) = delete;
    MidiInPort& operator=(const MidiInPort&) = delete;

    std::vector<std::string> listPorts();
    // sink : file du moteur audio (doit survivre au port). Renvoie false et lastError() en cas d'échec.
    bool openPort(unsigned int index, MidiInRing* sink);
    void close();
    bool isOpen() const { return open_.load(); }
    int portIndex() const { return index_; }
    std::string portName() const { return name_; }
    std::string lastError() const { return error_; }
    uint32_t received() const { return received_.load(); }

    // Analyse d'un flux d'octets MIDI (statut courant, temps réel et SysEx ignorés) — utilisé par le lecteur
    // Linux, exposé pour les tests. Sans allocation.
    struct Parser {
        uint8_t running = 0, d[2] = {0, 0};
        int have = 0;
        bool sysex = false;
        template <class F> void feed(uint8_t b, F&& emit) {
            if (b >= 0xF8) return;                         // temps réel (horloge…)
            if (b == 0xF0) { sysex = true; return; }
            if (b == 0xF7) { sysex = false; return; }
            if (b & 0x80) { sysex = false; running = b >= 0xF0 ? 0 : b; have = 0; return; }
            if (sysex || !running) return;
            d[have++] = b;
            uint8_t t = running & 0xF0u;
            int need = (t == 0xC0u || t == 0xD0u) ? 1 : 2;
            if (have >= need) { emit(running, d[0], need == 2 ? d[1] : uint8_t(0)); have = 0; }
        }
    };

private:
    std::atomic<bool> open_{false};
    std::atomic<MidiInRing*> sink_{nullptr};
    std::atomic<uint32_t> received_{0};
    int index_ = -1;
    std::string name_, error_;
#ifdef _WIN32
    void* handle_ = nullptr;   // HMIDIIN
    static void __stdcall callback(void* h, unsigned int msg, uintptr_t inst, uintptr_t p1, uintptr_t p2);
#else
    std::vector<std::string> paths_;
    int fd_ = -1;
    std::thread th_;
    std::atomic<bool> run_{false};
    void readLoop();
#endif
    friend struct MidiInAccess;
};

}  // namespace audio::driver

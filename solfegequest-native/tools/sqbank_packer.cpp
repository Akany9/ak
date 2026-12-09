// sqbank_packer — chaîne d'importation « bounce WAV » pour Solfège Quest (C++20, sans dépendance).
//
//   sqbank_packer --gen-midi <calibration.mid> [lowNote] [highNote] [step] [velLayers]
//       MIDI de calibration (SMF format 0, 480 TPQ, 120 BPM) : chaque note dure 2,5 s puis 1,5 s de silence ;
//       défaut : Mi2 = 40 à Mi5 = 76, pas de 3 demi-tons, 3 couches de vélocité (45, 90, 125).
//       Jouez ce fichier dans Kontakt (ou tout instrument), enregistrez le rendu en un seul WAV.
//
//   sqbank_packer --auto-slice <bounce.wav> <instrument.sqbank>
//       Découpe le WAV note par note, détecte la hauteur, répartit les vélocités et écrit la banque .sqbank v2
//       (écriture atomique). Rien n'est lu dans les conteneurs .nkx : seul votre propre enregistrement est utilisé.
//
//   sqbank_packer --list-midi
//       Liste les ports de sortie MIDI (loopMIDI, IAC, snd-virmidi…).
//
//   sqbank_packer --capture-midi <port_index> <sortie.sqbank> [lowNote=40] [highNote=76] [step=3] [velLayers=1]
//       Auto-échantillonnage : pilote l'instrument externe ouvert en Standalone par ce port MIDI, enregistre la
//       sortie audio du système (boucle de retour WASAPI à 48 kHz stéréo sous Windows ; entrée par défaut ailleurs),
//       joue chaque note (2,0 s de tenue + 1,2 s de relâchement) puis découpe et écrit la banque .sqbank v2.
#define MINIAUDIO_IMPLEMENTATION
#define MA_NO_ENCODING
#define MA_NO_DECODING
#define MA_NO_GENERATION
#define MA_NO_RESOURCE_MANAGER
#define MA_NO_NODE_GRAPH
#define MA_NO_ENGINE
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-result"
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#endif
#include "../third_party/miniaudio.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
#define SQ_CAPTURE_MINIAUDIO
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>

#include "ncw_decoder.hpp"
#include "smf.hpp"
#include "sqbank_loader.hpp"
#include "wav_auto_slicer.hpp"
#include "../src/auto_sampler_capture.hpp"
#include "../src/midi_out.hpp"

namespace fs = std::filesystem;

static int usage() {
    std::fprintf(stderr,
                 "Usage :\n"
                 "  sqbank_packer --gen-midi <calibration.mid> [lowNote=40] [highNote=76] [step=3] [velLayers=3]\n"
                 "  sqbank_packer --auto-slice <bounce.wav> <instrument.sqbank>\n"
                 "  sqbank_packer --list-midi\n"
                 "  sqbank_packer --capture-midi <port_index> <sortie.sqbank> [lowNote=40] [highNote=76] [step=3] [velLayers=1]\n");
    return 2;
}

// vélocités réparties sur la plage usuelle : 3 couches → 45, 90, 125
static std::vector<int> velocities(int layers) {
    if (layers == 3) return {45, 90, 125};
    std::vector<int> v;
    for (int i = 0; i < layers; ++i) v.push_back(layers == 1 ? 100 : 30 + (125 - 30) * i / (layers - 1));
    return v;
}

int genMidi(const fs::path& out, int lo, int hi, int step, int layers) {
    if (lo < 0 || hi > 127 || lo > hi || step < 1 || layers < 1 || layers > 16) return usage();
    audio::smf::Writer w(480);
    w.name(0, "Calibration Solfège Quest");
    w.tempo(0, 120);
    w.timeSig(0, 4, 4);
    const uint32_t noteTicks = 2400, gapTicks = 1440;  // 120 BPM : 2,5 s = 5 noires ; 1,5 s = 3 noires
    uint32_t t = 0;
    int n = 0;
    for (int note = lo; note <= hi; note += step)
        for (int vel : velocities(layers)) {
            w.noteOn(t, 0, note, vel);
            w.noteOff(t + noteTicks, 0, note);
            t += noteTicks + gapTicks;
            ++n;
        }
    std::string err = w.save(out);
    if (!err.empty()) { std::fprintf(stderr, "Erreur : %s\n", err.c_str()); return 1; }
    std::printf("%s : %d notes (%d à %d, pas %d, %d couche(s)), %.1f s au total\n", out.string().c_str(), n, lo, hi, step, layers, n * 4.0);
    return 0;
}

int autoSlice(const fs::path& wav, const fs::path& out) {
    audio::import::AudioSampleBuffer b;
    try {
        b = audio::import::loadAudioFile(wav);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "Erreur : %s\n", e.what());
        return 1;
    }
    std::printf("%s : %zu trames, %u Hz, %u canal(aux)\n", wav.string().c_str(), b.frameCount(), b.sampleRate, b.channels);
    audio::slicer::Result r = audio::slicer::sliceToBank(b.interleaved, b.channels, b.sampleRate, out);
    std::fputs(r.report.c_str(), stdout);
    if (!r.error.empty()) { std::fprintf(stderr, "Erreur : %s\n", r.error.c_str()); return 1; }
    // relecture de contrôle par le chargeur du noyau (validation complète du format)
    try {
        audio::bank::MappedSoundBank bank(out);
        std::printf("%s : %u zones, %u trames compressées — banque valide\n", out.string().c_str(), bank.header().zoneCount, bank.header().frameTableCount);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "Banque refusée par le chargeur : %s\n", e.what());
        return 1;
    }
    return 0;
}

static int validateBank(const fs::path& out) {
    try {
        audio::bank::MappedSoundBank bank(out);
        std::printf("%s : %u zones, %u trames compressées — banque valide\n", out.string().c_str(), bank.header().zoneCount, bank.header().frameTableCount);
        return 0;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "Banque refusée par le chargeur : %s\n", e.what());
        return 1;
    }
}

int listMidi() {
    sq::MidiOutPort port;
    auto ports = port.listPorts();
    if (ports.empty()) std::printf("Aucun port de sortie MIDI.\n");
    for (size_t i = 0; i < ports.size(); ++i) std::printf("%zu : %s\n", i, ports[i].c_str());
    return 0;
}

struct MidiSink : audio::capture::NoteSink {
    sq::MidiOutPort& p;
    explicit MidiSink(sq::MidiOutPort& port) : p(port) {}
    void noteOn(int ch, int note, int vel) override { p.sendNoteOn(uint8_t(ch), uint8_t(note), uint8_t(vel)); }
    void noteOff(int ch, int note) override { p.sendNoteOff(uint8_t(ch), uint8_t(note)); }
    void allNotesOff(int ch) override { p.sendAllNotesOff(uint8_t(ch)); }
};

int captureMidi(int port, const fs::path& out, int lo, int hi, int step, int layers) {
    if (port < 0 || lo < 0 || hi > 127 || lo > hi || step < 1 || layers < 1 || layers > 16) return usage();
    sq::MidiOutPort midi;
    auto ports = midi.listPorts();
    if (size_t(port) >= ports.size()) {
        std::fprintf(stderr, "Port MIDI %d introuvable (%zu port(s)) — voir --list-midi\n", port, ports.size());
        return 1;
    }
    if (!midi.openPort(unsigned(port))) { std::fprintf(stderr, "Ouverture du port « %s » : %s\n", ports[size_t(port)].c_str(), midi.lastError().c_str()); return 1; }
    audio::capture::Plan plan;
    plan.lowNote = lo;
    plan.highNote = hi;
    plan.step = step;
    plan.velocities = layers == 1 ? std::vector<int>{100} : velocities(layers);
    plan.rate = 48000;
    plan.channels = 2;
    std::printf("Port MIDI : %s\nCapture : %s, 48 kHz stéréo — durée prévue %.1f s\n", midi.portName().c_str(),
#ifdef _WIN32
                "boucle de retour WASAPI (sortie audio par défaut)",
#else
                "entrée audio par défaut (boucle de retour WASAPI disponible sous Windows)",
#endif
                plan.totalSec());
    MidiSink sink(midi);
    audio::capture::MaRecorder rec;
    auto r = audio::capture::run(plan, sink, rec, out, [](const std::string& m) { std::printf("  %s\n", m.c_str()); std::fflush(stdout); });
    midi.close();
    std::fputs(r.report.c_str(), stdout);
    if (!r.error.empty()) { std::fprintf(stderr, "Erreur : %s\n", r.error.c_str()); return 1; }
    return validateBank(out);
}

int main(int argc, char** argv) {
    if (argc < 2) return usage();
    std::string cmd = argv[1];
    if (cmd == "--gen-midi" && argc >= 3) {
        auto arg = [&](int i, int def) { return argc > i ? std::atoi(argv[i]) : def; };
        return genMidi(argv[2], arg(3, 40), arg(4, 76), arg(5, 3), arg(6, 3));
    }
    if (cmd == "--auto-slice" && argc >= 4) return autoSlice(argv[2], argv[3]);
    if (cmd == "--list-midi") return listMidi();
    if (cmd == "--capture-midi" && argc >= 4) {
        auto arg = [&](int i, int def) { return argc > i ? std::atoi(argv[i]) : def; };
        return captureMidi(std::atoi(argv[2]), argv[3], arg(4, 40), arg(5, 76), arg(6, 3), arg(7, 1));
    }
    return usage();
}

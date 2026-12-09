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
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>

#include "ncw_decoder.hpp"
#include "smf.hpp"
#include "sqbank_loader.hpp"
#include "wav_auto_slicer.hpp"

namespace fs = std::filesystem;

static int usage() {
    std::fprintf(stderr,
                 "Usage :\n"
                 "  sqbank_packer --gen-midi <calibration.mid> [lowNote=40] [highNote=76] [step=3] [velLayers=3]\n"
                 "  sqbank_packer --auto-slice <bounce.wav> <instrument.sqbank>\n");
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

int main(int argc, char** argv) {
    if (argc < 2) return usage();
    std::string cmd = argv[1];
    if (cmd == "--gen-midi" && argc >= 3) {
        auto arg = [&](int i, int def) { return argc > i ? std::atoi(argv[i]) : def; };
        return genMidi(argv[2], arg(3, 40), arg(4, 76), arg(5, 3), arg(6, 3));
    }
    if (cmd == "--auto-slice" && argc >= 4) return autoSlice(argv[2], argv[3]);
    return usage();
}

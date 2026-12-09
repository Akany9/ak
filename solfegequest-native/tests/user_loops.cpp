// Bibliothèque de boucles personnelles : JSON, .sqloop, tempo d'après le nom, mesures d'une boucle audio,
// rééchantillonnage, MIDI → boucle (recalage sur la 1re mesure), notes rognées.
#include <cassert>
#include <cmath>
#include <cstdio>

#include "../src/core/user_loops.hpp"

using namespace sq::loops;

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    // 1. JSON aller-retour
    {
        UserLoop l;
        l.id = "u1"; l.name = "Groove"; l.cat = "Batterie"; l.inst = "drums"; l.origin = "import"; l.kind = "audio";
        l.wav = "boucle-u1.wav"; l.source = "groove_96bpm.wav"; l.bpm = 96; l.bars = 2; l.tsNum = 3; l.tsDen = 4;
        l.notes = {{0, 1, 36, 100}, {1.5, 0.5, 38, 90}};
        auto v = libraryFrom(libraryJson({l}));
        assert(v.size() == 1);
        auto& r = v[0];
        assert(r.id == "u1" && r.name == "Groove" && r.origin == "import" && r.kind == "audio" && r.wav == l.wav && r.source == l.source);
        assert(r.bpm == 96 && r.bars == 2 && r.tsNum == 3 && r.tsDen == 4 && r.notes.size() == 2 && r.notes[1].m == 38);
        assert(std::fabs(r.beats() - 6) < 1e-9);
        // entrées invalides ignorées, valeurs bornées
        auto w = libraryFrom(nlohmann::json::parse(R"({"loops":[{"n":"sans id"},{"id":"x","bars":999,"bpm":5,"notes":[{"m":300}]}]})"));
        assert(w.size() == 1 && w[0].bars == 256 && w[0].bpm == 20 && w[0].notes[0].m == 127);
    }
    // 2. .sqloop : notes seulement, sans fichier audio
    {
        UserLoop l;
        l.id = "a"; l.name = "Riff"; l.notes = {{0, 0.5, 64, 80}};
        UserLoop o;
        std::string err;
        assert(fromSqloop(toSqloop(l), o, err) && o.name == "Riff" && o.notes.size() == 1);
        assert(toSqloop(l).find("\"wav\"") == std::string::npos);
        l.kind = "audio";
        assert(!fromSqloop(toSqloop(l), o, err));
        assert(!fromSqloop("pas du json", o, err) && !err.empty());
    }
    // 3. tempo dans le nom du fichier
    {
        assert(bpmFromName("funk_96bpm") == 96);
        assert(bpmFromName("Groove 120 BPM Am") == 120);
        assert(bpmFromName("beat-140-Am") == 140);
        assert(bpmFromName("kick 808") == 0);       // 808 : hors plage plausible
        assert(bpmFromName("loop2") == 0);
        assert(bpmFromName("trap_150_bpm_v2") == 150);
    }
    // 4. mesures d'une boucle audio : 2 mesures de 4/4 à 100 bpm = 4,8 s
    {
        auto g = guessBars(4.8, 4, 100);
        assert(g.first == 2 && std::fabs(g.second - 100) < 1e-9);
        auto h = guessBars(4.8, 4, 180);            // projet à 180 : 4 mesures à 200 bpm est plus proche
        assert(h.first == 4 && std::fabs(h.second - 200) < 1e-9);
        auto k = guessBars(4.8, 4, 120, 100);       // tempo connu
        assert(k.first == 2 && k.second == 100);
    }
    // 5. rééchantillonnage et ajustement à la mesure
    {
        std::vector<float> v(48000);
        for (size_t i = 0; i < v.size(); ++i) v[i] = float(std::sin(2 * 3.14159265 * 100 * double(i) / 48000));
        auto r = resample(v, 48000, 44100);
        assert(r.size() == 44100);
        assert(std::fabs(r[11025] - float(std::sin(2 * 3.14159265 * 100 * 0.25))) < 1e-3);
        fitToBars(r, 44100, 120, 4, 1);              // 1 mesure à 120 bpm = 2 s
        assert(r.size() == 88200 && r.back() == 0.f);
    }
    // 6. MIDI → boucle : recalage sur la mesure de la 1re note, mesures arrondies, batterie détectée
    {
        audio::smf::File F;
        F.tsNum = 4; F.tsDen = 4; F.bpm = 92;
        audio::smf::Track T;
        T.notes.push_back({4.0, 1.0, 0, 0, 36, 100, 9});
        T.notes.push_back({5.5, 0.5, 0, 0, 38, 90, 9});
        T.notes.push_back({11.0, 1.5, 0, 0, 42, 70, 9});   // dépasse dans la 3e mesure (après recalage : 7 → 8,5)
        F.tracks.push_back(T);
        auto m = midiToLoop(F);
        assert(m.error.empty() && m.drums && m.bars == 3 && m.notes.front().t == 0 && m.notes.back().t == 7 && m.bpm == 92);
        audio::smf::File E;
        assert(!midiToLoop(E).error.empty());
    }
    // 7. notes rognées à la longueur de la boucle
    {
        auto v = clipNotes({{0, 2, 60, 90}, {3, 4, 62, 90}, {8, 1, 64, 90}, {-1, 1, 65, 90}}, 4);
        assert(v.size() == 2 && v[1].d == 1);
    }
    // 8. nom et extension de fichier
    assert(baseName("C:\\Boucles\\Funk 96.WAV") == "Funk 96" && extOf("a/b/Funk.WAV") == "wav" && extOf("dossier.x/fichier") == "");
    std::puts("user_loops : OK");
    return 0;
}

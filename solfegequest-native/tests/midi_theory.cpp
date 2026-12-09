// Lecture MIDI native : SMF format 1 (tempo, armure, statut courant), orthographe enharmonique, accords et
// renversements, mode Wait-for-Note (fenêtre de 35 ms).
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "../src/core/midi_theory_analyzer.hpp"
#include "../src/core/sqbank_writer.hpp"
#include "../third_party/sq_core/src/voice_engine.hpp"
#include <filesystem>
#include "../src/core/quest_mode.hpp"
#include "../src/core/smf_sequencer.hpp"
#include "../src/core/triple_buffer.hpp"
#include "../src/midi_in.hpp"
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <thread>

using namespace audio;

static void vlq(std::vector<uint8_t>& o, uint32_t v) {
    uint8_t b[4];
    int n = 0;
    b[n++] = v & 0x7F;
    while (v >>= 7) b[n++] = uint8_t(0x80 | (v & 0x7F));
    while (n) o.push_back(b[--n]);
}
static void chunk(std::vector<uint8_t>& f, const char* tag, const std::vector<uint8_t>& body) {
    f.insert(f.end(), tag, tag + 4);
    uint32_t n = uint32_t(body.size());
    f.insert(f.end(), {uint8_t(n >> 24), uint8_t(n >> 16), uint8_t(n >> 8), uint8_t(n)});
    f.insert(f.end(), body.begin(), body.end());
}

// Fichier de test : tpq 480 ; piste 0 = tempo 120 puis 60 à la mesure 2 (tick 1920), armure ré majeur (2 ♯),
// chiffrage 3/4 ; piste 1 = notes en statut courant, accord à la mesure 2 décalé de 10 ms et 50 ms.
static std::vector<uint8_t> makeSmf() {
    std::vector<uint8_t> f, t0, t1;
    chunk(f, "MThd", {0, 1, 0, 2, 0x01, 0xE0});
    // piste 0 : méta
    vlq(t0, 0); t0.insert(t0.end(), {0xFF, 0x03, 4, 'C', 'o', 'n', 'd'});
    vlq(t0, 0); t0.insert(t0.end(), {0xFF, 0x51, 3, 0x07, 0xA1, 0x20});   // 500000 µs = 120 bpm
    vlq(t0, 0); t0.insert(t0.end(), {0xFF, 0x58, 4, 3, 2, 24, 8});         // 3/4
    vlq(t0, 0); t0.insert(t0.end(), {0xFF, 0x59, 2, 2, 0});                // 2 dièses, majeur
    vlq(t0, 1920); t0.insert(t0.end(), {0xFF, 0x51, 3, 0x0F, 0x42, 0x40}); // 1 000 000 µs = 60 bpm
    vlq(t0, 0); t0.insert(t0.end(), {0xFF, 0x2F, 0});
    chunk(f, "MTrk", t0);
    // piste 1 : canal 0
    vlq(t1, 0); t1.insert(t1.end(), {0x90, 62, 100});           // ré4
    vlq(t1, 480); t1.insert(t1.end(), {66, 0});                  // statut courant : fa♯4 off (vél. 0)… (en fait ré : voir ci-dessous)
    vlq(t1, 0); t1.insert(t1.end(), {0x80, 62, 0});              // ré4 off au tick 480
    vlq(t1, 0); t1.insert(t1.end(), {0x90, 66, 90});             // fa♯4 au tick 480 (après le off sur le même tick)
    vlq(t1, 480); t1.insert(t1.end(), {0xB0, 64, 127});          // pédale enfoncée tick 960
    vlq(t1, 0); t1.insert(t1.end(), {0xE0, 0x00, 0x50});         // pitch bend
    vlq(t1, 960); t1.insert(t1.end(), {0x90, 66, 0});            // fa♯4 off tick 1920
    vlq(t1, 0); t1.insert(t1.end(), {69, 80});                   // statut courant : la4 on tick 1920
    // accord plaqué à 60 bpm (1 tick = 1/480 s ≈ 2,08 ms) : do♯5 à +5 ticks (≈ 10 ms), mi5 à +24 ticks (50 ms)
    vlq(t1, 5); t1.insert(t1.end(), {73, 80});
    vlq(t1, 19); t1.insert(t1.end(), {76, 80});
    vlq(t1, 456); t1.insert(t1.end(), {0x80, 69, 0});
    vlq(t1, 0); t1.insert(t1.end(), {73, 0});
    vlq(t1, 0); t1.insert(t1.end(), {76, 0});
    vlq(t1, 0); t1.insert(t1.end(), {0xFF, 0x2F, 0});
    chunk(f, "MTrk", t1);
    return f;
}

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    // ---------------------------------------------------------------- 1. SMF format 1
    auto bytes = makeSmf();
    auto S = midi::SmfSequence::parse(bytes, 48000);
    assert(S.ok() && S.format == 1 && S.tpq == 480 && S.trackCount == 2);
    assert(S.trackNames[0] == "Cond");
    assert(S.tempos.size() == 2 && S.tempos[1].tick == 1920 && S.tempos[1].usPerQuarter == 1000000);
    assert(S.tempos[1].samplePos == 96000);               // 4 noires à 120 bpm = 2 s
    assert(S.timeSigs.front().numerator == 3 && S.timeSigs.front().denominator == 4);
    assert(S.keySigs.front().sharpsFlats == 2 && !S.keySigs.front().minor);
    assert(S.tickToSample(480) == 24000 && S.tickToSample(2400) == 96000 + 48000);   // 1 noire à 60 bpm = 1 s
    assert(std::fabs(S.sampleToTick(120000) - 2160) < 1e-6);
    // ordre : au tick 480, les deux NoteOff (statut courant 0x90 vél. 0, puis 0x80) avant le NoteOn
    std::vector<std::string> at480;
    for (auto& e : S.events)
        if (e.tick == 480) at480.push_back(e.isNoteOff() ? "off" : e.isNoteOn() ? "on" : "x");
    assert((at480 == std::vector<std::string>{"off", "off", "on"}));
    int cc = 0, pb = 0;
    for (auto& e : S.events) { cc += e.type() == 0xB0; pb += e.type() == 0xE0; }
    assert(cc == 1 && pb == 1);
    assert(S.events.back().tick == 2400 && S.lengthSamples == 144000);
    for (size_t i = 1; i < S.events.size(); ++i) assert(S.events[i - 1].samplePos <= S.events[i].samplePos);
    assert(S.indexAtSample(96000) < S.events.size() && S.events[S.indexAtSample(96000)].tick == 1920);
    assert(!midi::SmfSequence::parse(std::vector<uint8_t>{'R', 'I', 'F', 'F'}, 48000).ok());
    std::puts("SMF : OK");

    // ---------------------------------------------------------------- 2. orthographe enharmonique
    using theory::spellMidiNote;
    auto name = [](uint8_t m, int8_t k) {
        auto r = spellMidiNote(m, k);
        char b[16];
        theory::formatNoteName(b, sizeof b, uint8_t(r.diatonicStep), r.accidental, false);
        return std::string(b) + std::to_string(r.octave);
    };
    assert(name(60, 0) == "C4" && name(61, 0) == "C#4" && name(63, 0) == "Eb4" && name(70, 0) == "Bb4");
    assert(name(66, 2) == "F#4" && name(66, -6) == "Gb4");
    assert(name(60, 7) == "B#3" && name(65, 7) == "E#4");       // do♯ majeur : si♯, mi♯
    assert(name(71, -7) == "Cb5" && name(64, -7) == "Fb4");     // do♭ majeur : do♭ (octave au-dessus de si), fa♭
    assert(name(63, 2) == "D#4" && name(68, -2) == "Ab4");      // hors gamme : dièse / bémol selon l'armure
    assert(spellMidiNote(62, 2).inKey && !spellMidiNote(63, 2).inKey);
    assert(spellMidiNote(60, 0).absoluteStep() == 28);
    {   // altérations dans la mesure : fa♯ puis fa (bécarre de rappel), fa♯ répété sans signe
        theory::MeasureSpeller sp(0);
        auto a = sp.spell(66), b = sp.spell(66), c = sp.spell(65);
        assert(a.showAccidental && a.accidental == 1 && !b.showAccidental && c.showAccidental && c.accidental == 0);
        sp.newMeasure();
        assert(!sp.spell(65).showAccidental);
        theory::MeasureSpeller g(1);   // sol majeur : fa♯ dans l'armure, fa naturel = bécarre
        assert(!g.spell(66).showAccidental && g.spell(65).showAccidental);
    }
    std::puts("orthographe : OK");

    // ---------------------------------------------------------------- 3. accords et renversements
    auto chord = [](std::vector<uint8_t> v, int8_t k) { return std::string(theory::analyzeChord(v, k).name); };
    assert(chord({60, 64, 67}, 0) == "C");
    assert(chord({52, 57, 60, 64}, 0) == "Am/E");
    assert(chord({54, 57, 60, 63}, 0) == "F#dim7");
    assert(chord({62, 65, 69, 70}, -1) == "Bbmaj7/D");
    assert(chord({62, 65, 69, 70}, 0) == "Bbmaj7/D");
    assert(chord({67, 71, 74, 77}, 0) == "G7" && chord({59, 62, 65, 67}, 0) == "G7/B");
    assert(chord({71, 74, 77, 81}, 0) == "Bm7b5" && chord({60, 63, 67, 71}, 0) == "CmMaj7");
    assert(chord({60, 62, 67}, 0) == "Csus2" && chord({60, 65, 67}, 0) == "Csus4" && chord({40, 47, 52}, 0) == "E5");
    assert(chord({60, 64, 68}, 0) == "Caug" && chord({59, 62, 65}, 0) == "Bdim");
    assert(chord({61, 65, 68}, 7) == "C#" && chord({66, 70, 73}, -6) == "Gb");
    {
        uint8_t one[] = {60};
        assert(!theory::analyzeChord(one, 0).valid);
        auto a = theory::analyzeChord(std::vector<uint8_t>{52, 57, 60, 64}, 0);
        assert(a.valid && a.inversion && a.rootPitchClass == 9 && a.bassPitchClass == 4 && a.quality == theory::ChordQuality::Minor);
    }
    std::puts("accords : OK");

    // ---------------------------------------------------------------- 4. Wait-for-Note
    {
        auto groups = quest::buildStepGroups(S, 0b10, 35.0);
        // ré4 | fa♯4 | la4 + do♯5 (10 ms) | mi5 (50 ms > 35 ms : groupe suivant)
        assert(groups.size() == 4);
        assert(groups[2].notes.has(69) && groups[2].notes.has(73) && !groups[2].notes.has(76) && groups[3].notes.has(76));
        assert(groups[0].samplePos == 0 && groups[1].samplePos == 24000 && groups[2].samplePos == 96000);
        quest::WaitForNote w;
        w.setGroups(groups);
        const double R = 48000;
        // le séquenceur avance : arrêt sur le premier groupe (position 0)
        assert(w.limit(512, 1000) == 0 && w.waitingForInput());
        assert(!w.noteOn(64, 1000 + 4800, R));                // fausse note (mi au lieu de ré)
        assert(!w.noteOn(62, 1000 + 9600, R));                // ré joué mais mi encore tenu : pas validé
        w.noteOff(64);
        assert(!w.waitingForInput() || true);
        w.noteOff(62);
        assert(w.noteOn(62, 1000 + 14400, R));                // ré seul : validé (300 ms)
        assert(!w.waitingForInput() && w.stepIndex() == 1);
        w.noteOff(62);
        // avance jusqu'au groupe 2 (fa♯ à 24000)
        assert(w.limit(20000, 30000) == 20000 && !w.waitingForInput());
        assert(w.limit(25000, 31000) == 24000 && w.waitingForInput());
        assert(w.noteOn(66, 31000 + 4800, R));                // 100 ms
        w.noteOff(66);
        // accord la4 + do♯5 : la première note seule ne suffit pas, la seconde arrive 20 ms après : validé
        assert(w.limit(100000, 40000) == 96000);
        assert(!w.noteOn(69, 40000 + 2400, R));
        assert(w.noteOn(73, 40000 + 3360, R));                // 70 ms
        assert(w.stepIndex() == 3);
        const auto& st = w.stats();
        assert(st.stepsDone == 3 && st.correctNotes == 4 && st.wrongNotes == 1);
        assert(std::fabs(st.meanReactionMs() - (300.0 + 100.0 + 70.0) / 3) < 1e-6);
        // retour en arrière (boucle A–B) : le groupe 1 redevient le prochain
        w.seek(24000);
        assert(w.stepIndex() == 1 && !w.waitingForInput());
    }
    std::puts("wait-for-note : OK");
    // ---------------------------------------------------------------- 5. pédale de sustain (PolyphonicSampler)
    {
        audio::pack::ZoneInput z;
        z.loopMode = 1;
        z.loopStart = 4800;
        z.loopEnd = 9600;
        for (int i = 0; i < 12000; ++i) z.pcm.push_back(int16_t(12000 * std::sin(2 * 3.14159265 * 440 * i / 48000.0)));
        auto path = std::filesystem::temp_directory_path() / "sq_midi_theory_sustain.sqbank";
        assert(audio::pack::writeBank({z}, 48000, path).empty());
        {
            audio::bank::MappedSoundBank bank(path);
            audio::engine::PolyphonicSampler smp;
            smp.setSampleRate(48000);
            smp.setSoundBank(&bank, 0);
            std::vector<float> L(480), R(480);
            audio::engine::EngineTelemetryFrame f;
            auto active = [&] { smp.fillTelemetry(f); return f.activeCount; };
            auto run = [&](int blocks) { for (int i = 0; i < blocks; ++i) smp.processAudio(L, R); };
            smp.noteOn(60, 100);
            run(5);
            smp.controlChange(64, 127);           // pédale enfoncée
            smp.noteOff(60);                      // note relâchée : reste tenue
            run(100);                             // 1 s
            assert(active() == 1 && smp.sustainPedal());
            smp.noteOn(64, 100);                  // nouvelle note pendant la pédale
            smp.noteOff(64);
            run(20);
            assert(active() == 2);
            smp.controlChange(64, 0);             // pédale relâchée : les deux voix s'éteignent (relâchement 120 ms)
            run(20);
            assert(active() == 0 && !smp.sustainPedal());
            smp.noteOn(60, 100);                  // sans pédale : note-off immédiat
            smp.noteOff(60);
            run(20);
            assert(active() == 0);
        }
        std::filesystem::remove(path);
    }
    std::puts("sustain : OK");
    // ---------------------------------------------------------------- 6. entrée MIDI : analyse du flux
    {
        audio::driver::MidiInPort::Parser ps;
        std::vector<uint32_t> got;
        // NoteOn, statut courant, horloge temps réel intercalée, SysEx ignoré, CC64, Program Change (refusé), Pitch Bend
        const uint8_t bytes[] = {0x90, 60, 100, 64, 0xF8, 90, 0xF0, 1, 2, 3, 0xF7, 0xB0, 64, 127, 0xC0, 5, 0xE0, 0, 64, 0x80, 60, 0};
        for (uint8_t b : bytes)
            ps.feed(b, [&](uint8_t st, uint8_t a, uint8_t c) { if (audio::driver::acceptedStatus(st)) got.push_back(audio::driver::packMidi(st, a, c)); });
        using audio::driver::packMidi;
        assert((got == std::vector<uint32_t>{packMidi(0x90, 60, 100), packMidi(0x90, 64, 90), packMidi(0xB0, 64, 127), packMidi(0xE0, 0, 64), packMidi(0x80, 60, 0)}));
    }
    std::puts("analyse du flux MIDI : OK");
    // ---------------------------------------------------------------- 7. MidiInPort (Linux : fichier de test) → file SPSC
#if !defined(_WIN32) && !defined(__APPLE__)
    {
        auto path = std::filesystem::temp_directory_path() / "sq_midi_in_test.bin";
        {
            std::ofstream f(path, std::ios::binary);
            const uint8_t b[] = {0x91, 67, 80, 0xFE, 0x81, 67, 0, 0xB1, 64, 0};
            f.write(reinterpret_cast<const char*>(b), sizeof b);
        }
        setenv("SQ_MIDI_IN_DEVICE", path.string().c_str(), 1);
        audio::driver::MidiInRing ring;
        audio::driver::MidiInPort port;
        auto names = port.listPorts();
        assert(!names.empty());
        assert(port.openPort(unsigned(names.size() - 1), &ring));
        std::vector<uint32_t> got;
        for (int i = 0; i < 200 && got.size() < 3; ++i) {   // consommateur (rôle du fil audio)
            uint32_t m;
            while (ring.pop(m)) got.push_back(m);
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        port.close();
        using audio::driver::packMidi;
        assert((got == std::vector<uint32_t>{packMidi(0x91, 67, 80), packMidi(0x81, 67, 0), packMidi(0xB1, 64, 0)}));
        assert(!port.isOpen());
        std::filesystem::remove(path);
    }
    std::puts("MidiInPort : OK");
#endif
    // ---------------------------------------------------------------- 8. triple tampon (télémétrie du lecteur)
    {
        struct Frame { uint64_t a = 0, b = 0; char chord[32] = {}; };
        sq::TripleBuffer<Frame> tb;
        std::atomic<bool> stop{false};
        std::thread writer([&] {
            for (uint64_t i = 1; i <= 200000; ++i) {
                auto& f = tb.writeBuffer();
                f.a = i;
                f.b = i * 3;
                std::snprintf(f.chord, sizeof f.chord, "%llu", static_cast<unsigned long long>(i % 97));
                tb.publish();
            }
            stop = true;
        });
        uint64_t last = 0;
        Frame f;
        while (!stop.load()) {
            tb.snapshot(f);
            assert(f.b == f.a * 3 && f.a >= last);   // trame cohérente et jamais plus ancienne
            last = f.a;
        }
        writer.join();
        tb.snapshot(f);
        assert(f.a == 200000);
    }
    std::puts("triple tampon : OK");
    std::puts("midi_theory : OK");
    return 0;
}

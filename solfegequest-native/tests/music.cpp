// Tests : détection de tonalité, correction contextuelle des fausses notes, transcription audio → notes.
#include <cmath>
#include <cstdio>
#include <vector>

#include "music_correct.hpp"
#include "transcribe.hpp"

using namespace audio;

static int fails = 0;
#define CHECK(c, ...)                                     \
    do {                                                  \
        if (!(c)) {                                       \
            std::fprintf(stderr, "[ECHEC] " __VA_ARGS__);   \
            std::fputc('\n', stderr);                     \
            ++fails;                                      \
        }                                                 \
    } while (0)

static std::vector<music::NoteIn> seq(std::vector<std::pair<double, double>> pd) {   // (hauteur, durée)
    std::vector<music::NoteIn> v;
    double t = 0;
    for (auto [p, d] : pd) { v.push_back({t, d, p, 90}); t += d; }
    return v;
}

int main() {
    // 1. tonalités
    {
        auto cmaj = seq({{60, 1}, {62, 1}, {64, 1}, {65, 1}, {67, 2}, {69, 1}, {71, 1}, {72, 2}, {67, 1}, {64, 1}, {60, 2}});
        auto k = music::detectKey(cmaj);
        CHECK(k.tonic == 0 && !k.minor, "Do majeur attendu, trouvé %s", k.name().c_str());
        auto amin = seq({{57, 2}, {60, 1}, {64, 1}, {69, 2}, {68, 1}, {69, 1}, {71, 1}, {72, 1}, {64, 1}, {57, 2}});
        auto k2 = music::detectKey(amin);
        CHECK(k2.tonic == 9 && k2.minor, "La mineur attendu, trouvé %s", k2.name().c_str());
    }
    // 1 bis. fausse note ressemblant à une sensible (sol♯ en do majeur) : la cadence finale garde do majeur,
    //        et la correction suit la gamme descendante (la–sol–fa) plutôt que de répéter la note voisine
    {
        auto m = seq({{60, 1}, {62, 1}, {64, 1}, {65, 1}, {67, 1}, {69, 1}, {71, 1}, {72, 1}, {71, 1}, {69, 1}, {68, 2}, {65, 1}, {64, 1}, {62, 1}, {60, 1}});
        auto r = music::correct(m, music::midiOptions());
        CHECK(r.key.tonic == 0 && !r.key.minor, "do majeur attendu (cadence), trouvé %s", r.key.name().c_str());
        CHECK(r.pitch[10] == 67, "sol♯ → sol (gamme descendante) attendu, trouvé %d", r.pitch[10]);
    }
    // 2. MIDI : fausse note longue corrigée, note de passage chromatique conservée
    {
        auto m = seq({{60, 1}, {64, 1}, {67, 1}, {68, 2}, {67, 1}, {65, 1}, {64, 1}, {62, 0.5}, {63, 0.5}, {64, 1}, {60, 2}});
        auto r = music::correct(m, music::midiOptions());
        CHECK(r.key.tonic == 0 && !r.key.minor, "tonalité Do majeur (trouvé %s)", r.key.name().c_str());
        CHECK(r.pitch[3] == 67, "sol♯ long (fausse note) → sol attendu, trouvé %d", r.pitch[3]);
        CHECK(r.pitch[8] == 63, "ré♯ de passage chromatique conservé, trouvé %d", r.pitch[8]);
        int other = 0;
        for (size_t i = 0; i < m.size(); ++i)
            if (i != 3 && r.pitch[i] != int(m[i].pitch)) ++other;
        CHECK(other == 0, "%d note(s) juste(s) modifiée(s) à tort", other);
        CHECK(r.changed == 1, "1 correction attendue, %d", r.changed);
        // accord : do-mi-sol joué avec un fa♯ au lieu de sol → corrigé par la gamme et la consonance
        std::vector<music::NoteIn> ch = {{0, 2, 72, 90}, {0, 2, 66, 90}, {0, 2, 64, 90}, {0, 2, 60, 90}, {2, 2, 71, 90}, {2, 2, 67, 90}, {2, 2, 62, 90}, {4, 4, 72, 90}, {4, 4, 64, 90}, {4, 4, 60, 90}};
        auto rc = music::correct(ch, music::midiOptions());
        CHECK(rc.pitch[1] == 67 || rc.pitch[1] == 65, "fa♯ de l'accord de do corrigé (trouvé %d)", rc.pitch[1]);
    }
    // 3. audio : mélodie chantée (timbre harmonique), une note 0,6 demi-ton trop basse, légère imprécision partout
    {
        const double rate = 44100;
        std::vector<int> expect = {60, 62, 64, 65, 67, 65, 64, 62, 60};
        std::vector<double> sung = {60.1, 61.9, 63.4, 65.05, 67.2, 64.9, 64.1, 61.8, 60.0};   // la 3ᵉ (mi) est chantée trop bas
        std::vector<float> x;
        for (double m : sung) {
            double f = 440 * std::pow(2.0, (m - 69) / 12), ph = 0;
            size_t len = size_t(0.42 * rate);
            for (size_t i = 0; i < len; ++i) {
                double t = i / rate, env = std::min(1.0, t / 0.01) * std::min(1.0, (len - i) / (0.03 * rate));
                ph += 2 * M_PI * f * (1 + 0.003 * std::sin(2 * M_PI * 5 * t)) / rate;   // léger vibrato
                x.push_back(float(0.35 * env * (std::sin(ph) + 0.4 * std::sin(2 * ph) + 0.2 * std::sin(3 * ph))));
            }
            for (int i = 0; i < int(0.08 * rate); ++i) x.push_back(0.f);
        }
        auto fr = transcribe::pitchTrack(x, rate);
        auto notes = transcribe::segment(fr);
        CHECK(notes.size() == expect.size(), "%zu notes attendues, %zu transcrites", expect.size(), notes.size());
        if (notes.size() == expect.size()) {
            std::vector<music::NoteIn> in;
            for (auto& n : notes) in.push_back({n.sec * 2, n.secs * 2, n.pitch, n.vel});
            auto r = music::correct(in, music::audioOptions());
            for (size_t i = 0; i < expect.size(); ++i)
                CHECK(r.pitch[i] == expect[i], "note %zu : %d attendu, %d obtenu (brut %.2f)", i, expect[i], r.pitch[i], notes[i].pitch);
            CHECK(std::lround(notes[2].pitch) == 63, "la note chantée trop bas devait être lue mi♭ avant correction (%.2f)", notes[2].pitch);
            double bpm = transcribe::estimateTempo(notes);
            CHECK(std::fabs(bpm - 60 / 0.5) < 8 || std::fabs(bpm - 60 / 0.25) < 8 || std::fabs(bpm - 60 / 1.0) < 8, "tempo plausible (%.0f BPM)", bpm);
        }
    }
    if (fails) { std::fprintf(stderr, "%d échec(s)\n", fails); return 1; }
    std::printf("[OK] tonalité, correction contextuelle (MIDI et audio), transcription\n");
    return 0;
}

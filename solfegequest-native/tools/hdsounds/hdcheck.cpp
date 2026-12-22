// hdcheck — contrôle et démonstration des banques HD.
//
//   hdcheck <banque.sqbank> [sortie.wav] [batterie]
//
// Joue une gamme (do2 → do6, une note tenue 3 s sur deux pour éprouver les boucles), à deux nuances, avec le
// même échantillonneur que l'application ; affiche crête, niveau moyen, plus grand saut d'un échantillon au
// suivant (clic) et valeurs non finies. « batterie » : joue un rythme sur les touches General MIDI.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <span>
#include <string>
#include <vector>

#include "../../third_party/sq_core/src/voice_engine.hpp"

int main(int argc, char** argv) {
    if (argc < 2) return 2;
    audio::bank::MappedSoundBank bank{std::filesystem::path(argv[1])};
    const bool drums = argc > 3 && std::strcmp(argv[3], "batterie") == 0;
    const bool demo = argc > 3 && std::strncmp(argv[3], "demo", 4) == 0;   // demo[:transposition]
    const int tr = demo && argv[3][4] == ':' ? std::atoi(argv[3] + 5) : 0;
    const int single = argc > 3 && !drums && !demo ? std::atoi(argv[3]) : -1;   // une seule note (contrôle de hauteur)
    audio::engine::PolyphonicSampler smp;
    smp.setSampleRate(48000);
    smp.setSoundBank(&bank, 0);
    std::vector<float> outL, outR;
    std::vector<float> L(480), R(480);
    auto run = [&](double sec) {
        for (int b = 0; b < int(sec * 100); ++b) {
            smp.processAudio(std::span<float>(L), std::span<float>(R));
            outL.insert(outL.end(), L.begin(), L.end());
            outR.insert(outR.end(), R.begin(), R.end());
        }
    };
    if (demo) {   // courte phrase : arpège montant (nuance croissante), puis accord tenu
        const int ph[8] = {0, 4, 7, 12, 16, 12, 7, 4};
        for (int i = 0; i < 8; ++i) {
            smp.noteOn(uint8_t(60 + tr + ph[i]), uint8_t(45 + i * 10));
            run(0.32);
            smp.noteOff(uint8_t(60 + tr + ph[i]));
        }
        for (int n : {0, 7, 12, 16}) smp.noteOn(uint8_t(48 + tr + n), 95);
        run(2.2);
        for (int n : {0, 7, 12, 16}) smp.noteOff(uint8_t(48 + tr + n));
        run(1.2);
    } else if (single >= 0) {
        smp.noteOn(uint8_t(single), 100);
        run(1.0);
    } else if (drums) {
        const int pat[16] = {36, 42, 38, 42, 36, 36, 38, 42, 36, 42, 38, 46, 36, 42, 38, 49};
        for (int bar = 0; bar < 2; ++bar)
            for (int i = 0; i < 16; ++i) {
                int vel = 60 + 50 * (i % 4 == 0) + 10 * (bar == 1);
                smp.noteOn(uint8_t(pat[i]), uint8_t(vel));
                if (pat[i] != 42 && pat[i] != 46) smp.noteOn(42, 70);
                run(0.14);
                smp.noteOff(uint8_t(pat[i]));
            }
        for (int n : {41, 43, 45, 47, 48, 50}) { smp.noteOn(uint8_t(n), 100); run(0.12); smp.noteOff(uint8_t(n)); }
        smp.noteOn(49, 120);
        smp.noteOn(36, 120);
        run(2.5);
    } else {
        int k = 0;
        for (int vel : {50, 110})
            for (int n = 36; n <= 84; n += 4, ++k) {
                smp.noteOn(uint8_t(n), uint8_t(vel));
                run(k % 2 ? 3.0 : 0.6);
                smp.noteOff(uint8_t(n));
                run(0.15);
            }
        for (int n : {48, 52, 55, 60}) smp.noteOn(uint8_t(n), 90);   // accord
        run(4);
        for (int n : {48, 52, 55, 60}) smp.noteOff(uint8_t(n));
        run(2);
    }
    double peak = 0, sum = 0, jump = 0;
    size_t bad = 0;
    for (size_t i = 0; i < outL.size(); ++i) {
        float x = outL[i];
        if (!std::isfinite(x)) { ++bad; continue; }
        peak = std::max(peak, double(std::fabs(x)));
        sum += double(x) * x;
        if (i) jump = std::max(jump, double(std::fabs(x - outL[i - 1])));
    }
    std::printf("%s : crête %.3f, moyen %.4f, saut max %.3f, non finis %zu\n", argv[1], peak,
                std::sqrt(sum / double(outL.size())), jump, bad);
    if (argc > 2) {
        std::ofstream o(argv[2], std::ios::binary);
        auto u32 = [&](uint32_t v) { o.write(reinterpret_cast<const char*>(&v), 4); };
        auto u16 = [&](uint16_t v) { o.write(reinterpret_cast<const char*>(&v), 2); };
        uint32_t n = uint32_t(outL.size());
        o.write("RIFF", 4); u32(36 + n * 4); o.write("WAVEfmt ", 8); u32(16); u16(1); u16(2); u32(48000); u32(48000 * 4); u16(4); u16(16);
        o.write("data", 4); u32(n * 4);
        for (uint32_t i = 0; i < n; ++i) {
            int16_t a = int16_t(std::lround(std::clamp(outL[i], -1.f, 1.f) * 32767)), b = int16_t(std::lround(std::clamp(outR[i], -1.f, 1.f) * 32767));
            o.write(reinterpret_cast<const char*>(&a), 2);
            o.write(reinterpret_cast<const char*>(&b), 2);
        }
    }
    return bad ? 1 : 0;
}

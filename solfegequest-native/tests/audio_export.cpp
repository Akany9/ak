// Tests : export WAV / FLAC sans dépendance (aller-retour FLAC exact, en-têtes WAV, normalisation).
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#include "audio_export.hpp"

using namespace sq::aexport;

static int fails = 0;
#define CHECK(c, ...)                                   \
    do {                                                \
        if (!(c)) {                                     \
            std::fprintf(stderr, "[ECHEC] " __VA_ARGS__); \
            std::fputc('\n', stderr);                   \
            ++fails;                                    \
        }                                               \
    } while (0)

int main(int argc, char** argv) {
    // signal de test : accord + bruit + silence + crête, 1,3 s (plusieurs blocs dont un partiel)
    const int rate = 44100;
    std::vector<float> x;
    uint32_t seed = 7;
    for (int i = 0; i < rate * 13 / 10; ++i) {
        double t = double(i) / rate;
        seed = seed * 1664525u + 1013904223u;
        float noise = (float(seed >> 8) / 16777216.f - 0.5f) * 0.02f;
        float l = float(0.4 * std::sin(2 * M_PI * 220 * t) + 0.2 * std::sin(2 * M_PI * 330 * t)) + noise;
        float r = i > rate / 2 && i < rate * 7 / 10 ? 0.f : float(0.5 * std::sin(2 * M_PI * 440 * t + 1));
        if (i == 1000) l = 1.5f;   // dépassement : écrêté proprement
        x.push_back(l);
        x.push_back(r);
    }
    for (int bps : {16, 24}) {
        std::string f = flac(x, rate, bps, bps == 16);
        std::vector<int32_t> back;
        int b = 0;
        CHECK(flacDecode(f, back, &b), "décodage FLAC %d bits", bps);
        CHECK(b == bps, "bits");
        auto q = quantize(x, bps, bps == 16);
        CHECK(back.size() == q.size(), "taille %zu / %zu", back.size(), q.size());
        size_t diff = 0;
        for (size_t i = 0; i < std::min(back.size(), q.size()); ++i) diff += back[i] != q[i];
        CHECK(diff == 0, "FLAC %d bits sans perte : %zu écarts", bps, diff);
        double raw = double(x.size()) * bps / 8;
        CHECK(double(f.size()) < raw * 0.9, "FLAC compresse : %zu / %.0f", f.size(), raw);
        if (argc > 1) {   // fichier pour vérification externe (ffmpeg)
            std::FILE* o = std::fopen((std::string(argv[1]) + std::to_string(bps) + ".flac").c_str(), "wb");
            if (o) { std::fwrite(f.data(), 1, f.size(), o); std::fclose(o); }
        }
    }
    // WAV : en-tête et taille
    {
        std::string w16 = wav(x, rate, Bits::Pcm16, true), w24 = wav(x, rate, Bits::Pcm24, false), wf = wav(x, rate, Bits::Float32, false);
        CHECK(w16.compare(0, 4, "RIFF") == 0 && w16.compare(8, 8, "WAVEfmt ") == 0, "RIFF");
        CHECK(w16.size() == 44 + x.size() * 2 && w24.size() == 44 + x.size() * 3 && wf.size() == 44 + x.size() * 4, "tailles");
        CHECK(uint8_t(wf[20]) == 3 && uint8_t(w24[20]) == 1, "format flottant / PCM");
        float f0;
        std::memcpy(&f0, wf.data() + 44 + 4 * 2, 4);
        CHECK(std::fabs(f0 - x[2]) < 1e-7f, "flottant exact");
    }
    // normalisation
    {
        std::vector<float> y = {0.25f, -0.5f, 0.1f, 0};
        float g = normalizeGain(y, 0);
        CHECK(std::fabs(g - 2) < 1e-5f, "gain %f", g);
        std::vector<float> z(8, 0.f);
        CHECK(normalizeGain(z) == 1.f, "silence");
        auto q = quantize({1.f, -1.f, 2.f, -2.f}, 16, false);
        CHECK(q[0] == 32767 && q[1] == -32767 && q[2] == 32767 && q[3] == -32768, "bornes 16 bits");
    }
    if (fails) { std::fprintf(stderr, "%d échec(s)\n", fails); return 1; }
    std::puts("audio_export : OK");
    return 0;
}

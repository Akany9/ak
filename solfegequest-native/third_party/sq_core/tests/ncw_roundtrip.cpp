#include "ncw_decoder.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <random>
#include <span>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using namespace audio::import;

constexpr double kPi = 3.14159265358979323846;

struct Metrics { double r = 0.0; double maxAbs = 0.0; double snrDb = 0.0; };

Metrics evaluateChannel(std::span<const int16_t> ref, std::span<const int16_t> cand,
                         uint16_t ch, uint16_t channels, size_t frames) {
    double mr = 0.0, mc = 0.0;
    for (size_t i = 0; i < frames; ++i) { mr += ref[i * channels + ch]; mc += cand[i * channels + ch]; }
    mr /= double(frames); mc /= double(frames);
    double num = 0.0, dr2 = 0.0, dc2 = 0.0, sig = 0.0, err = 0.0, mx = 0.0;
    for (size_t i = 0; i < frames; ++i) {
        const double a = double(ref[i * channels + ch]) - mr;
        const double b = double(cand[i * channels + ch]) - mc;
        num += a * b; dr2 += a * a; dc2 += b * b;
        sig += double(ref[i * channels + ch]) * double(ref[i * channels + ch]);
        const double d = std::abs((a + mr) - (b + mc));
        err += d * d; mx = std::max(mx, d);
    }
    Metrics m;
    m.r = (dr2 > 0.0 && dc2 > 0.0) ? num / std::sqrt(dr2 * dc2) : (dr2 == 0.0 && dc2 == 0.0 ? 1.0 : 0.0);
    m.maxAbs = mx;
    m.snrDb = err > 0.0 ? 10.0 * std::log10(sig / err) : 144.0;
    return m;
}

// Genere un .ncw synthetique avec un silence en tete (couvre la sonde sur bloc
// muet), puis un signal reel, en MSB-first / ones-first.
fs::path writeSyntheticNcw(const fs::path& out, uint32_t rate, uint16_t channels,
                           std::span<const int16_t> pcm, uint32_t silenceFrames) {
    const uint32_t total = uint32_t(pcm.size() / channels);
    const uint32_t bl = 512;
    const uint32_t nb = (total + bl - 1) / bl;
    const uint32_t tableOff = 0x20;
    std::vector<uint8_t> f(tableOff + size_t(nb) * 4, 0);
    auto p32 = [&](size_t o, uint32_t v) { for (int i = 0; i < 4; ++i) f[o + i] = uint8_t(v >> (8 * i)); };
    auto p16 = [&](size_t o, uint16_t v) { f[o] = uint8_t(v); f[o + 1] = uint8_t(v >> 8); };
    p32(0x00, 0x16089C01u); p16(0x08, channels); p16(0x0A, 16);
    p32(0x0C, rate); p32(0x10, total); p32(0x14, nb); p32(0x18, bl); p32(0x1C, tableOff);

    for (uint32_t b = 0; b < nb; ++b) {
        p32(tableOff + size_t(b) * 4, uint32_t(f.size()));
        const uint32_t s = b * bl, cnt = std::min(bl, total - s);
        const size_t hdr = f.size();
        f.resize(hdr + 4 + channels, 0);
        p32(hdr, 0x16089C02u);
        for (uint16_t c = 0; c < channels; ++c) f[hdr + 4 + c] = 8;
        uint32_t acc = 0; int bits = 0;
        auto put = [&](uint32_t bit) { acc = uint8_t((acc << 1) | (bit & 1u)); if (++bits == 8) { f.push_back(uint8_t(acc)); acc = 0; bits = 0; } };
        auto putN = [&](uint32_t v, int k) { for (int i = k - 1; i >= 0; --i) put((v >> i) & 1u); };
        for (uint16_t c = 0; c < channels; ++c) {
            int32_t prev = (s < silenceFrames) ? 0 : pcm[s * channels + c];
            putN(uint32_t(prev), 32);
            for (uint32_t i = 1; i < cnt; ++i) {
                const uint32_t fr = s + i;
                const int32_t cur = (fr < silenceFrames) ? 0 : pcm[fr * channels + c];
                const int32_t d = cur - prev; prev = cur;
                const uint32_t u = uint32_t((d << 1) ^ (d >> 31));
                for (uint32_t z = 0; z < (u >> 8); ++z) put(1);
                put(0);
                putN(u & 0xFFu, 8);
            }
        }
        if (bits) { acc = uint8_t(acc << (8 - bits)); f.push_back(acc); }
    }
    std::ofstream o(out, std::ios::binary);
    o.write(reinterpret_cast<const char*>(f.data()), std::streamsize(f.size()));
    return out;
}

bool compare(const AudioSampleBuffer& ref, const AudioSampleBuffer& dec, int maxShift = 2) {
    if (ref.channels != dec.channels || ref.sampleRate != dec.sampleRate) {
        std::cerr << "[ECHEC] format incompatible\n";
        return false;
    }
    if (ref.frameCount() != dec.frameCount()) {
        std::cerr << "[ECHEC] longueur decodee " << dec.frameCount()
                   << " != reference " << ref.frameCount() << '\n';
        return false;
    }
    int bestShift = 0; double bestR = -2.0;
    for (int sh = -maxShift; sh <= maxShift; ++sh) {
        const size_t off = size_t(std::abs(sh));
        if (ref.frameCount() <= off) continue;
        const size_t n = ref.frameCount() - off;
        if (n < 64) continue;
        double acc = 0.0;
        for (uint16_t c = 0; c < ref.channels; ++c) {
            auto r = std::span(ref.interleaved).subspan((sh > 0 ? off : 0) * ref.channels, n * ref.channels);
            auto d = std::span(dec.interleaved).subspan((sh < 0 ? off : 0) * ref.channels, n * ref.channels);
            acc += evaluateChannel(r, d, c, ref.channels, n).r;
        }
        if (acc > bestR) { bestR = acc; bestShift = sh; }
    }
    if (bestShift) std::cout << "Decalage d'amorce compense: " << bestShift << " frame(s)\n";
    const size_t off = size_t(std::abs(bestShift));
    const size_t n = ref.frameCount() - off;
    bool ok = true;
    for (uint16_t c = 0; c < ref.channels; ++c) {
        auto r = std::span(ref.interleaved).subspan((bestShift > 0 ? off : 0) * ref.channels, n * ref.channels);
        auto d = std::span(dec.interleaved).subspan((bestShift < 0 ? off : 0) * ref.channels, n * ref.channels);
        const Metrics m = evaluateChannel(r, d, c, ref.channels, n);
        std::cout << "Canal " << c << " r=" << m.r << " SNR=" << m.snrDb
                   << " dB ecart_max=" << m.maxAbs << " LSB\n";
        if (!(m.r > 0.999)) { std::cerr << "[ECHEC] correlation canal " << c << "\n"; ok = false; }
    }
    return ok;
}

int main(int argc, char* argv[]) {
    try {
        if (argc == 3) {
            std::cout << "A/B: " << argv[1] << " vs " << argv[2] << '\n';
            const auto dec = loadNcwPcm16Interleaved(argv[1], /*dither=*/false);
            const auto ref = loadWavPcm16Interleaved(argv[2]);
            return compare(ref, dec) ? 0 : 1;
        }

        AudioSampleBuffer ref;
        ref.sampleRate = 48000; ref.channels = 2;
        constexpr size_t frames = 3072;
        ref.interleaved.resize(frames * 2);
        for (size_t i = 0; i < frames; ++i) {
            const double t = double(i) / 48000.0;
            ref.interleaved[i * 2 + 0] = int16_t(std::sin(2.0 * kPi * 220.0 * t) * 20000.0);
            ref.interleaved[i * 2 + 1] = int16_t(std::cos(2.0 * kPi * 330.0 * t) * 18000.0);
        }
        constexpr uint32_t silence = 600;
        // Le silence impose dans l'encodeur doit se refleter dans la reference,
        // sinon la comparaison bit-exacte echoue sur un ecart qu'on a cree soi-meme.
        for (size_t i = 0; i < silence; ++i) { ref.interleaved[i * 2] = 0; ref.interleaved[i * 2 + 1] = 0; }

        std::random_device rd;
        const fs::path tmp = fs::temp_directory_path() / ("sq_probe_" + std::to_string(rd()) + ".ncw");
        writeSyntheticNcw(tmp, ref.sampleRate, ref.channels, ref.interleaved, silence);
        const auto dec = loadNcwPcm16Interleaved(tmp, /*dither=*/false);
        fs::remove(tmp);

        bool ok = compare(ref, dec);
        if (ok && dec.interleaved != ref.interleaved) {
            std::cerr << "[ECHEC] decodage non bit-exact\n";
            ok = false;
        }
        std::cout << (ok ? "[OK] sonde et decodage bit-exact valides\n" : "[ECHEC] voir ci-dessus\n");
        return ok ? 0 : 1;
    } catch (const std::exception& e) {
        std::cerr << "[EXCEPTION] " << e.what() << '\n';
        return 1;
    }
}

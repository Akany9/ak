// Export audio sans dépendance : WAV (PCM 16 / 24 bits, flottant 32 bits) et FLAC sans perte
// (prédicteurs fixes d'ordre 0–4, codage de Rice, une partition par sous-trame), normalisation et
// tramage (dither TPDF) pour le 16 bits. Entrée : stéréo entrelacé en flottants (−1…1).
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace sq::aexport {

enum class Bits { Pcm16, Pcm24, Float32 };

// Gain de normalisation (crête → ceilDb dBFS) ; 1 si silence.
inline float normalizeGain(const std::vector<float>& x, float ceilDb = -0.3f) {
    float pk = 0;
    for (float v : x) pk = std::max(pk, std::fabs(v));
    return pk > 1e-6f ? std::pow(10.f, ceilDb / 20) / pk : 1.f;
}

// Quantification en entiers (16 ou 24 bits) avec tramage TPDF optionnel (graine fixe : export reproductible).
inline std::vector<int32_t> quantize(const std::vector<float>& x, int bits, bool dither, float gain = 1) {
    std::vector<int32_t> q(x.size());
    const double full = double(1 << (bits - 1)) - 1, lo = -double(1 << (bits - 1));
    uint32_t seed = 0x2545F491u;
    auto rnd = [&]() { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return double(seed) / 4294967296.0; };
    for (size_t i = 0; i < x.size(); ++i) {
        double v = double(x[i]) * gain * full;
        if (dither) v += rnd() - rnd();
        q[i] = int32_t(std::clamp(std::floor(v + 0.5), lo, full));
    }
    return q;
}

// ---------------------------------------------------------------- WAV
inline std::string wav(const std::vector<float>& x, int rate, Bits bits, bool dither, float gain = 1) {
    const int ch = 2, bps = bits == Bits::Pcm16 ? 16 : bits == Bits::Pcm24 ? 24 : 32;
    const uint32_t data = uint32_t(x.size() * size_t(bps / 8));
    std::string o;
    auto u16 = [&](uint32_t v) { o.push_back(char(v & 255)); o.push_back(char((v >> 8) & 255)); };
    auto u32 = [&](uint32_t v) { u16(v & 0xffff); u16(v >> 16); };
    o += "RIFF";
    u32(36 + data);
    o += "WAVEfmt ";
    u32(16);
    u16(bits == Bits::Float32 ? 3 : 1);
    u16(ch);
    u32(uint32_t(rate));
    u32(uint32_t(rate * ch * bps / 8));
    u16(uint32_t(ch * bps / 8));
    u16(uint32_t(bps));
    o += "data";
    u32(data);
    o.reserve(o.size() + data);
    if (bits == Bits::Float32) {
        for (float v : x) {
            float f = v * gain;
            uint32_t u;
            static_assert(sizeof u == sizeof f);
            std::copy_n(reinterpret_cast<const char*>(&f), 4, reinterpret_cast<char*>(&u));
            u32(u);
        }
    } else {
        auto q = quantize(x, bps, dither && bps == 16, gain);
        for (int32_t v : q) {
            uint32_t u = uint32_t(v);
            o.push_back(char(u & 255));
            o.push_back(char((u >> 8) & 255));
            if (bps == 24) o.push_back(char((u >> 16) & 255));
        }
    }
    return o;
}

// ---------------------------------------------------------------- FLAC
class BitWriter {
public:
    std::vector<uint8_t> buf;
    void put(uint64_t v, int n) {   // n ≤ 57 bits
        for (int i = n - 1; i >= 0; --i) {
            cur_ = uint8_t((cur_ << 1) | ((v >> i) & 1));
            if (++fill_ == 8) { buf.push_back(cur_); cur_ = 0; fill_ = 0; }
        }
    }
    void putSigned(int64_t v, int n) { put(uint64_t(v) & ((n == 64 ? 0 : (uint64_t(1) << n)) - 1), n); }
    void unary(uint32_t q) {   // q zéros puis un 1
        while (q >= 32) { put(0, 32); q -= 32; }
        put(1, int(q) + 1);
    }
    void align() { while (fill_) put(0, 1); }
private:
    uint8_t cur_ = 0;
    int fill_ = 0;
};

inline uint8_t crc8(const uint8_t* d, size_t n) {
    uint8_t c = 0;
    for (size_t i = 0; i < n; ++i) {
        c ^= d[i];
        for (int k = 0; k < 8; ++k) c = uint8_t(c & 0x80 ? (c << 1) ^ 0x07 : c << 1);
    }
    return c;
}
inline uint16_t crc16(const uint8_t* d, size_t n) {
    uint16_t c = 0;
    for (size_t i = 0; i < n; ++i) {
        c ^= uint16_t(d[i] << 8);
        for (int k = 0; k < 8; ++k) c = uint16_t(c & 0x8000 ? (c << 1) ^ 0x8005 : c << 1);
    }
    return c;
}

// Résidu du prédicteur fixe d'ordre `order` (0–4) à l'indice i ≥ order.
inline int64_t fixedResidual(const int32_t* s, size_t i, int order) {
    switch (order) {
        case 0: return s[i];
        case 1: return int64_t(s[i]) - s[i - 1];
        case 2: return int64_t(s[i]) - 2 * int64_t(s[i - 1]) + s[i - 2];
        case 3: return int64_t(s[i]) - 3 * int64_t(s[i - 1]) + 3 * int64_t(s[i - 2]) - s[i - 3];
        default: return int64_t(s[i]) - 4 * int64_t(s[i - 1]) + 6 * int64_t(s[i - 2]) - 4 * int64_t(s[i - 3]) + s[i - 4];
    }
}

inline void flacSubframe(BitWriter& w, const int32_t* s, size_t n, int bps) {
    // ordre du prédicteur : la plus petite somme des résidus absolus
    int best = 0;
    uint64_t bestSum = UINT64_MAX;
    for (int o = 0; o <= 4 && size_t(o) < n; ++o) {
        uint64_t sum = 0;
        for (size_t i = size_t(o); i < n; ++i) sum += uint64_t(std::llabs(fixedResidual(s, i, o)));
        if (sum < bestSum) { bestSum = sum; best = o; }
    }
    w.put(0, 1);
    w.put(uint64_t(8 | best), 6);   // SUBFRAME_FIXED : 001xxx
    w.put(0, 1);                    // pas de bits perdus
    for (int i = 0; i < best; ++i) w.putSigned(s[i], bps);
    // paramètre de Rice d'après la moyenne des résidus repliés
    size_t cnt = n - size_t(best);
    uint64_t mean = cnt ? (bestSum * 2) / cnt : 0;
    int k = 0;
    while (k < 14 && (uint64_t(1) << (k + 1)) <= mean) ++k;
    w.put(0, 2);   // méthode : Rice, paramètre sur 4 bits
    w.put(0, 4);   // ordre de partition 0
    w.put(uint64_t(k), 4);
    for (size_t i = size_t(best); i < n; ++i) {
        int64_t r = fixedResidual(s, i, best);
        uint64_t u = r >= 0 ? uint64_t(r) << 1 : (uint64_t(-r) << 1) - 1;
        w.unary(uint32_t(u >> k));
        if (k) w.put(u & ((uint64_t(1) << k) - 1), k);
    }
}

// FLAC stéréo (16 ou 24 bits), blocs de 4096 trames, sans somme MD5 (autorisé par le format).
inline std::string flac(const std::vector<float>& x, int rate, int bps, bool dither, float gain = 1) {
    bps = bps == 24 ? 24 : 16;
    const size_t frames = x.size() / 2, B = 4096;
    auto q = quantize(x, bps, dither && bps == 16, gain);
    std::vector<uint8_t> out = {'f', 'L', 'a', 'C'};
    {
        BitWriter m;
        m.put(1, 1);    // dernier bloc de métadonnées
        m.put(0, 7);    // STREAMINFO
        m.put(34, 24);
        m.put(B, 16);
        m.put(B, 16);
        m.put(0, 24);
        m.put(0, 24);
        m.put(uint64_t(rate), 20);
        m.put(1, 3);    // 2 canaux
        m.put(uint64_t(bps - 1), 5);
        m.put(frames, 36);
        for (int i = 0; i < 16; ++i) m.put(0, 8);   // MD5 inconnue
        out.insert(out.end(), m.buf.begin(), m.buf.end());
    }
    std::vector<int32_t> ch[2];
    uint64_t fno = 0;
    for (size_t f0 = 0; f0 < frames; f0 += B, ++fno) {
        size_t n = std::min(B, frames - f0);
        for (int c = 0; c < 2; ++c) {
            ch[c].resize(n);
            for (size_t i = 0; i < n; ++i) ch[c][i] = q[(f0 + i) * 2 + size_t(c)];
        }
        BitWriter w;
        w.put(0x3FFE, 14);   // synchro
        w.put(0, 1);
        w.put(0, 1);         // taille de bloc fixe
        w.put(7, 4);         // taille de bloc : 16 bits en fin d'en-tête
        w.put(rate == 44100 ? 9 : rate == 48000 ? 10 : 0, 4);
        w.put(1, 4);         // 2 canaux indépendants
        w.put(bps == 24 ? 6 : 4, 3);
        w.put(0, 1);
        // numéro de trame en « UTF-8 »
        if (fno < 0x80) w.put(fno, 8);
        else {
            int bytes = fno < 0x800 ? 2 : fno < 0x10000 ? 3 : fno < 0x200000 ? 4 : fno < 0x4000000 ? 5 : 6;
            int lead = (0xFF00 >> bytes) & 0xFF;
            w.put(uint64_t(lead) | (fno >> (6 * (bytes - 1))), 8);
            for (int b = bytes - 2; b >= 0; --b) w.put(0x80 | ((fno >> (6 * b)) & 0x3F), 8);
        }
        w.put(n - 1, 16);
        w.align();
        w.put(crc8(w.buf.data(), w.buf.size()), 8);
        for (int c = 0; c < 2; ++c) flacSubframe(w, ch[c].data(), n, bps);
        w.align();
        uint16_t c16 = crc16(w.buf.data(), w.buf.size());
        w.put(c16, 16);
        out.insert(out.end(), w.buf.begin(), w.buf.end());
    }
    return std::string(out.begin(), out.end());
}

// Décodeur FLAC minimal (sous-trames FIXED / VERBATIM / CONSTANT, Rice 4 bits, sans partitions) : sert aux tests.
inline bool flacDecode(const std::string& d, std::vector<int32_t>& out, int* bpsOut = nullptr) {
    size_t pos = 0;   // en bits
    auto get = [&](int n) -> uint64_t {
        uint64_t v = 0;
        for (int i = 0; i < n; ++i, ++pos) {
            if (pos / 8 >= d.size()) return 0;
            v = (v << 1) | ((uint8_t(d[pos / 8]) >> (7 - pos % 8)) & 1);
        }
        return v;
    };
    auto sget = [&](int n) { uint64_t v = get(n); return int64_t(v << (64 - n)) >> (64 - n); };
    if (d.compare(0, 4, "fLaC") != 0) return false;
    pos = 32;
    get(1);
    if (get(7) != 0) return false;
    get(24);
    get(16 + 16 + 24 + 24 + 20);
    int ch = int(get(3)) + 1, bps = int(get(5)) + 1;
    uint64_t total = get(36);
    pos += 128;
    if (bpsOut) *bpsOut = bps;
    out.clear();
    while (out.size() < total * size_t(ch)) {
        if (get(14) != 0x3FFE) return false;
        size_t frameStart = pos / 8 - 2 + (pos % 8 ? 1 : 0);
        (void)frameStart;
        get(2);
        if (get(4) != 7) return false;
        get(4);
        get(4);
        get(3);
        get(1);
        uint64_t b0 = get(8);
        int extra = 0;
        while (b0 & (0x80 >> extra)) ++extra;
        if (extra > 1) get(8 * (extra - 1));
        size_t n = size_t(get(16)) + 1;
        get(8);
        std::vector<int32_t> s[8];
        for (int c = 0; c < ch; ++c) {
            get(1);
            int type = int(get(6));
            get(1);
            s[c].resize(n);
            if (type == 0) { int64_t v = sget(bps); for (auto& x : s[c]) x = int32_t(v); }
            else if (type == 1) { for (auto& x : s[c]) x = int32_t(sget(bps)); }
            else if ((type & 0x38) == 8) {
                int o = type & 7;
                for (int i = 0; i < o; ++i) s[c][size_t(i)] = int32_t(sget(bps));
                if (get(2) != 0 || get(4) != 0) return false;
                int k = int(get(4));
                for (size_t i = size_t(o); i < n; ++i) {
                    uint64_t qv = 0;
                    while (get(1) == 0) ++qv;
                    uint64_t u = (qv << k) | (k ? get(k) : 0);
                    int64_t r = (u & 1) ? -int64_t((u + 1) >> 1) : int64_t(u >> 1);
                    int64_t p = 0;
                    const int32_t* v = s[c].data();
                    switch (o) {
                        case 0: p = 0; break;
                        case 1: p = v[i - 1]; break;
                        case 2: p = 2 * int64_t(v[i - 1]) - v[i - 2]; break;
                        case 3: p = 3 * int64_t(v[i - 1]) - 3 * int64_t(v[i - 2]) + v[i - 3]; break;
                        default: p = 4 * int64_t(v[i - 1]) - 6 * int64_t(v[i - 2]) + 4 * int64_t(v[i - 3]) - v[i - 4];
                    }
                    s[c][i] = int32_t(p + r);
                }
            } else return false;
        }
        pos = (pos + 7) / 8 * 8;
        get(16);
        for (size_t i = 0; i < n; ++i)
            for (int c = 0; c < ch; ++c) out.push_back(s[c][i]);
    }
    return true;
}

}  // namespace sq::aexport

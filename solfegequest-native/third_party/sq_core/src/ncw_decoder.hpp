#pragma once
#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace audio::import {

struct AudioSampleBuffer {
    uint32_t sampleRate = 0;
    uint16_t channels = 0;
    std::vector<int16_t> interleaved; // [L0, R0, L1, R1...] ou mono
    size_t frameCount() const { return channels ? interleaved.size() / channels : 0; }
};

class DecodeError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

namespace detail {

using Buf = std::vector<uint8_t>;

inline uint16_t rd16(const uint8_t* p) noexcept { return uint16_t(p[0] | (uint16_t(p[1]) << 8)); }
inline uint32_t rd32(const uint8_t* p) noexcept {
    return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
}

inline Buf read_file(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) throw DecodeError("impossible d'ouvrir " + path);
    f.seekg(0, std::ios::end);
    const std::streamoff n = f.tellg();
    if (n < 0) throw DecodeError("taille illisible: " + path);
    f.seekg(0, std::ios::beg);
    Buf b(static_cast<size_t>(n));
    if (n) f.read(reinterpret_cast<char*>(b.data()), n);
    return b;
}

constexpr uint32_t kMagicNcw = 0x16089C01u;
constexpr uint32_t kMagicBlock = 0x16089C02u;
constexpr size_t kHeaderSize = 0x20; // en-tete minimal verifie: magic + champs utilises
constexpr uint32_t kMaxFrames = 1u << 28;
constexpr uint32_t kMaxBlock = 1u << 16;

struct Header {
    uint16_t channels = 0;
    uint16_t bits = 0;
    uint32_t rate = 0;
    uint32_t frames = 0;
    uint32_t blocks = 0;
    uint32_t blockLen = 0;
    uint32_t tableOff = 0;
};

inline Header parseHeader(const Buf& f) {
    if (f.size() < kHeaderSize) throw DecodeError("en-tete NCW tronque");
    if (rd32(f.data()) != kMagicNcw) throw DecodeError("signature NCW absente");
    Header h;
    h.channels = rd16(f.data() + 0x08);
    h.bits = rd16(f.data() + 0x0A);
    h.rate = rd32(f.data() + 0x0C);
    h.frames = rd32(f.data() + 0x10);
    h.blocks = rd32(f.data() + 0x14);
    h.blockLen = rd32(f.data() + 0x18);
    h.tableOff = rd32(f.data() + 0x1C);
    if (h.channels != 1 && h.channels != 2) throw DecodeError("canaux NCW invalides");
    if (h.bits != 16 && h.bits != 24) throw DecodeError("profondeur NCW non geree");
    if (h.rate < 8000 || h.rate > 384000) throw DecodeError("frequence NCW invalide");
    if (h.frames == 0 || h.frames > kMaxFrames) throw DecodeError("nombre de frames invalide");
    if (h.blocks == 0 || h.blocks > h.frames) throw DecodeError("nombre de blocs invalide");
    if (h.blockLen == 0 || h.blockLen > kMaxBlock) h.blockLen = 4096;
    if (h.tableOff < kHeaderSize || h.tableOff + size_t(h.blocks) * 4 > f.size())
        throw DecodeError("table de blocs hors fichier");
    return h;
}

// Curseur binaire parametrable: la polarite (MSB/LSB) et le sens du code unaire
// (terminateur a 0 ou a 1) ne sont pas documentes de facon fiable et different
// selon les encodeurs -> on les sonde plutot que de les figer.
struct BitCursor {
    const uint8_t* p; size_t n; size_t bit = 0; bool msbFirst; bool onesFirst;
    bool bitAt(size_t i) const noexcept {
        return ((p[i >> 3] >> (msbFirst ? (7 - (i & 7)) : (i & 7))) & 1u) != 0;
    }
    bool take(uint32_t& v, int k) noexcept {
        v = 0;
        if (bit + size_t(k) > n * 8) return false;
        for (int i = 0; i < k; ++i) v = (v << 1) | uint32_t(bitAt(bit++));
        return true;
    }
    bool unary(uint32_t& q) noexcept {
        q = 0;
        while (bit < n * 8) {
            const bool b = bitAt(bit++);
            if (b == onesFirst) { if (++q >= (1u << 20)) return false; }
            else break;
        }
        return true;
    }
};

inline int32_t unzigzag(uint32_t u) noexcept { return int32_t(u >> 1) ^ -int32_t(u & 1); }

inline int16_t toInt16(int32_t v, uint16_t srcBits, bool dither) noexcept {
    if (srcBits <= 16) return int16_t(std::clamp(v, -32768, 32767));
    const int shift = srcBits - 16;
    if (!dither) return int16_t(std::clamp(v >> shift, -32768, 32767));
    const int32_t d = int32_t(std::rand() & ((1 << shift) - 1)) - int32_t(std::rand() & ((1 << shift) - 1));
    return int16_t(std::clamp((v + d) >> shift, -32768, 32767));
}

// Decode un bloc; renvoie false si la structure ne se referme pas correctement.
inline bool decodeBlock(const uint8_t* p, size_t n, const Header& h, uint32_t framesInBlock,
                         bool msbFirst, bool onesFirst, std::vector<int32_t>& out) {
    if (n < 4 + size_t(h.channels)) return false;
    if (rd32(p) != kMagicBlock) return false;
    size_t pos = 4;
    std::array<uint8_t, 2> shift{};
    for (size_t c = 0; c < h.channels; ++c) shift[c] = p[pos++];
    BitCursor bc{p + pos, n - pos, 0, msbFirst, onesFirst};
    out.assign(size_t(h.channels) * framesInBlock, 0);
    for (size_t c = 0; c < h.channels; ++c) {
        uint32_t first = 0;
        if (!bc.take(first, 32)) return false;
        int32_t acc = int32_t(first);
        out[c * framesInBlock] = acc;
        const int k = int(shift[c]) > 24 ? 24 : int(shift[c]);
        for (uint32_t i = 1; i < framesInBlock; ++i) {
            uint32_t q = 0, r = 0;
            if (!bc.unary(q) || !bc.take(r, k)) return false;
            acc += unzigzag((q << k) | r);
            if (acc >= (1 << 30) || acc <= -(1 << 30)) return false;
            out[c * framesInBlock + i] = acc;
        }
    }
    return true;
}

// Score de plausibilite: penalise les depassements, puis l'energie residuelle.
inline double scoreBlock(const std::vector<int32_t>& v, uint16_t bits) {
    const int32_t lim = 1 << (bits - 1);
    double s = 0.0;
    for (int32_t x : v) {
        if (x >= lim || x <= -lim) s += 1000.0;
        s += std::abs(double(x)) / double(lim);
    }
    return s;
}

} // namespace detail

inline AudioSampleBuffer loadWavPcm16Interleaved(const std::filesystem::path& path);
inline AudioSampleBuffer loadNcwPcm16Interleaved(const std::filesystem::path& path, bool dither = true);

inline AudioSampleBuffer loadAudioFile(const std::filesystem::path& path) {
    std::string ext = path.extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    if (ext == ".ncw") return loadNcwPcm16Interleaved(path);
    if (ext == ".wav") return loadWavPcm16Interleaved(path);
    throw DecodeError("extension non geree: " + ext);
}

inline AudioSampleBuffer loadNcwPcm16Interleaved(const std::filesystem::path& path, bool dither) {
    using namespace detail;
    const Buf f = read_file(path.string());
    const Header h = parseHeader(f);

    std::vector<uint32_t> off(size_t(h.blocks) + 1, uint32_t(f.size()));
    for (uint32_t i = 0; i < h.blocks; ++i) off[i] = rd32(f.data() + h.tableOff + size_t(i) * 4);
    for (uint32_t i = 0; i < h.blocks; ++i)
        if (off[i] >= off[i + 1] || off[i] < h.tableOff) throw DecodeError("offsets de blocs incoherents");

    // Sonde cumulee sur jusqu'a 3 blocs: 4 variantes (polarite x sens unaire),
    // la meilleure (score le plus bas) est retenue pour tout le fichier.
    std::vector<int32_t> scratch;
    std::array<double, 4> score{1e300, 1e300, 1e300, 1e300};
    const uint32_t probeBlocks = std::min<uint32_t>(3, h.blocks);
    uint32_t probeBase = 0;
    for (uint32_t bi = 0; bi < probeBlocks; ++bi) {
        const uint32_t cnt = std::min(h.blockLen, h.frames - probeBase);
        bool any = false;
        for (int variant = 0; variant < 4; ++variant) {
            const bool msb = (variant & 1) == 0, ones = (variant & 2) == 0;
            if (!decodeBlock(f.data() + off[bi], off[bi + 1] - off[bi], h, cnt, msb, ones, scratch)) continue;
            any = true;
            if (score[variant] >= 1e300) score[variant] = 0.0;
            score[variant] += scoreBlock(scratch, h.bits);
        }
        if (!any) throw DecodeError("bloc de sonde illisible");
        probeBase += cnt;
    }
    size_t bestV = 0;
    for (size_t v = 1; v < 4; ++v) if (score[v] < score[bestV]) bestV = v;
    if (score[bestV] >= 1e300) throw DecodeError("aucune variante ne decode le fichier");
    if (h.blocks == 1) {
        std::array<double, 4> sorted = score;
        std::sort(sorted.begin(), sorted.end());
        if (sorted[0] > 0.0 && sorted[0] * 2.0 >= sorted[1])
            throw DecodeError("sonde ambigue sur fichier mono-bloc");
    }
    const bool bestMsb = (bestV & 1) == 0, bestOnes = (bestV & 2) == 0;

    AudioSampleBuffer out;
    out.sampleRate = h.rate;
    out.channels = h.channels;
    out.interleaved.resize(size_t(h.frames) * h.channels);
    std::vector<int32_t> block;
    uint32_t written = 0;
    for (uint32_t bi = 0; bi < h.blocks && written < h.frames; ++bi) {
        const uint32_t count = std::min(h.blockLen, h.frames - written);
        if (!decodeBlock(f.data() + off[bi], off[bi + 1] - off[bi], h, count, bestMsb, bestOnes, block))
            throw DecodeError("bloc " + std::to_string(bi) + " illisible");
        for (uint32_t i = 0; i < count; ++i)
            for (size_t c = 0; c < h.channels; ++c)
                out.interleaved[size_t(written + i) * h.channels + c] = toInt16(block[c * count + i], h.bits, dither);
        written += count;
    }
    if (written != h.frames) throw DecodeError("nombre de frames decode incomplet");
    return out;
}

inline AudioSampleBuffer loadWavPcm16Interleaved(const std::filesystem::path& path) {
    using detail::rd16;
    using detail::rd32;
    std::ifstream f(path, std::ios::binary);
    if (!f) throw DecodeError("ouverture impossible: " + path.string());
    char riff[12];
    if (!f.read(riff, 12) || std::memcmp(riff, "RIFF", 4) || std::memcmp(riff + 8, "WAVE", 4))
        throw DecodeError("RIFF/WAVE invalide: " + path.string());

    AudioSampleBuffer out;
    uint16_t fmt = 0, bits = 0;
    bool haveFmt = false, haveData = false;
    std::vector<uint8_t> rawData;
    while (f && !(haveFmt && haveData)) {
        char id[4]; uint32_t size = 0;
        if (!f.read(id, 4) || !f.read(reinterpret_cast<char*>(&size), 4)) break;
        if (!std::memcmp(id, "fmt ", 4)) {
            std::vector<uint8_t> b(size);
            f.read(reinterpret_cast<char*>(b.data()), size);
            if (size < 16) throw DecodeError("chunk fmt corrompu");
            fmt = rd16(b.data());
            out.channels = rd16(b.data() + 2);
            out.sampleRate = rd32(b.data() + 4);
            bits = rd16(b.data() + 14);
            if (fmt != 1 || (bits != 16 && bits != 24 && bits != 32) ||
                (out.channels != 1 && out.channels != 2))
                throw DecodeError("PCM 16/24/32 bits mono/stereo requis");
            haveFmt = true;
        } else if (!std::memcmp(id, "data", 4)) {
            if (!haveFmt) throw DecodeError("chunk data avant fmt");
            rawData.resize(size);
            f.read(reinterpret_cast<char*>(rawData.data()), size);
            haveData = true;
        } else {
            f.seekg(size + (size & 1), std::ios::cur);
        }
    }
    if (!haveFmt || !haveData) throw DecodeError("chunks fmt/data manquants");

    const size_t bytesPer = bits / 8;
    const size_t count = rawData.size() / bytesPer;
    out.interleaved.resize(count);
    for (size_t i = 0; i < count; ++i) {
        int32_t v = 0;
        if (bytesPer == 2) {
            v = int16_t(rd16(rawData.data() + i * 2));
        } else if (bytesPer == 3) {
            const uint8_t* p = rawData.data() + i * 3;
            v = int32_t((uint32_t(p[0]) << 8) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 24)) >> 8;
        } else {
            v = int32_t(rd32(rawData.data() + i * 4));
        }
        out.interleaved[i] = int16_t(std::clamp(v >> (bits - 16), -32768, 32767));
    }
    return out;
}

} // namespace audio::import

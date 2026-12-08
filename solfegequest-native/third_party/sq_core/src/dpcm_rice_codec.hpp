#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <span>
#include <vector>

namespace audio::codec {

constexpr size_t FRAME_SLOTS = 512; // slots sur disque (entrelaces si stereo)
constexpr int kKMax = 14;
constexpr uint32_t kUnaryEscape = 31;

enum : uint8_t { kFlagRice = 0, kFlagRaw = 1 };

// Bornes dures reelles (voir audit): flag(1) + pcm brut (FRAME_SLOTS*2) au pire cas.
constexpr size_t FRAME_PAYLOAD_MAX = FRAME_SLOTS * 2 + 1; // 1025
constexpr size_t FRAME_MAX_BYTES = 2 + FRAME_PAYLOAD_MAX; // 1027 (prefixe longueur inclus)

inline uint16_t rd16(const uint8_t* p) noexcept { return uint16_t(p[0] | (uint16_t(p[1]) << 8)); }
inline void wr16(uint8_t* p, uint16_t v) noexcept { p[0] = uint8_t(v); p[1] = uint8_t(v >> 8); }

inline uint32_t zigzag(int32_t v) noexcept { return uint32_t((v << 1) ^ (v >> 31)); }
inline int32_t unzigzag(uint32_t u) noexcept { return int32_t(u >> 1) ^ -int32_t(u & 1); }

class BitWriter {
public:
    explicit BitWriter(std::vector<uint8_t>& o) : out_(o) {}
    void put(uint32_t v, int n) {
        for (int i = n - 1; i >= 0; --i) {
            acc_ = uint8_t((acc_ << 1) | ((v >> i) & 1u));
            if (++bits_ == 8) { out_.push_back(acc_); acc_ = 0; bits_ = 0; }
        }
    }
    void unary(uint32_t q) {
        if (q < kUnaryEscape) {
            for (uint32_t i = 0; i < q; ++i) put(1, 1);
            put(0, 1);
        } else {
            // Mode echappement: pas de bit terminateur - le decodeur sort
            // exactement apres le 31e "1", la ou l'ecriture s'arrete ici.
            for (uint32_t i = 0; i < kUnaryEscape; ++i) put(1, 1);
            put(std::min<uint32_t>(q - kUnaryEscape, 0xFFu), 8);
        }
    }
    void flush() {
        if (bits_) { acc_ = uint8_t(acc_ << (8 - bits_)); out_.push_back(acc_); acc_ = 0; bits_ = 0; }
    }
private:
    std::vector<uint8_t>& out_;
    uint8_t acc_ = 0;
    int bits_ = 0;
};

class BitReader {
public:
    BitReader(const uint8_t* p, size_t n) : p_(p), n_(n) {}
    bool get(int k, uint32_t& v) noexcept {
        v = 0;
        for (int i = 0; i < k; ++i) {
            if (bit_ >= n_ * 8) return false;
            v = (v << 1) | ((p_[bit_ >> 3] >> (7 - (bit_ & 7))) & 1u);
            ++bit_;
        }
        return true;
    }
    bool unary(uint32_t& q) noexcept {
        q = 0;
        for (;;) {
            if (bit_ >= n_ * 8) return false;
            const uint32_t b = (p_[bit_ >> 3] >> (7 - (bit_ & 7))) & 1u;
            ++bit_;
            if (!b) break;
            if (++q >= kUnaryEscape) {
                uint32_t ext = 0;
                if (!get(8, ext)) return false;
                q += ext;
                break;
            }
        }
        return true;
    }
    size_t bytesConsumed() const noexcept { return (bit_ + 7) >> 3; }
private:
    const uint8_t* p_;
    size_t n_;
    size_t bit_ = 0;
};

// Encode une trame de FRAME_SLOTS slots (sans prefixe de longueur).
inline void encodeFrame512(const std::array<int16_t, FRAME_SLOTS>& pcm, std::vector<uint8_t>& out) {
    uint64_t sum = 0;
    for (size_t i = 1; i < FRAME_SLOTS; ++i)
        sum += zigzag(int32_t(pcm[i]) - int32_t(pcm[i - 1]));
    const uint32_t mean = uint32_t(sum / (FRAME_SLOTS - 1));
    int k = 0;
    while (k < kKMax && (uint32_t(1) << k) < mean) ++k;

    const size_t dataStart = out.size();
    out.push_back(kFlagRice);
    out.push_back(uint8_t(k));
    BitWriter bw(out);
    bw.put(uint32_t(uint16_t(pcm[0]) ^ 0x8000u), 16);
    int32_t prev = pcm[0];
    for (size_t i = 1; i < FRAME_SLOTS; ++i) {
        const uint32_t u = zigzag(int32_t(pcm[i]) - prev);
        prev = pcm[i];
        bw.unary(u >> k);
        bw.put(u & ((1u << k) - 1u), k);
    }
    bw.flush();

    if (out.size() - dataStart >= FRAME_SLOTS * 2 + 2) {
        out.resize(dataStart);
        out.push_back(kFlagRaw);
        const uint8_t* raw = reinterpret_cast<const uint8_t*>(pcm.data());
        out.insert(out.end(), raw, raw + FRAME_SLOTS * 2);
    }
}

// Decode exactement FRAME_SLOTS slots depuis un flux sans prefixe de longueur.
inline bool decodeFrame512(std::span<const uint8_t> src, std::array<int16_t, FRAME_SLOTS>& dst,
                            size_t& consumed) noexcept {
    consumed = 0;
    if (src.empty()) return false;
    if (src[0] == kFlagRaw) {
        if (src.size() < FRAME_SLOTS * 2 + 1) return false;
        std::memcpy(dst.data(), src.data() + 1, FRAME_SLOTS * 2);
        consumed = FRAME_SLOTS * 2 + 1;
        return true;
    }
    if (src[0] != kFlagRice || src.size() < 3) return false;
    const int k = int(src[1]) > kKMax ? kKMax : int(src[1]);
    BitReader br(src.data() + 2, src.size() - 2);
    uint32_t first = 0;
    if (!br.get(16, first)) return false;
    int32_t prev = int16_t(uint16_t(first) ^ 0x8000u);
    dst[0] = int16_t(prev);
    for (size_t i = 1; i < FRAME_SLOTS; ++i) {
        uint32_t q = 0, r = 0;
        if (!br.unary(q) || !br.get(k, r)) return false;
        prev += unzigzag((q << k) | r);
        prev = std::clamp(prev, -32768, 32767);
        dst[i] = int16_t(prev);
    }
    consumed = 2 + br.bytesConsumed();
    return consumed <= src.size();
}

// Encodage auto-delimite: [uint16_t payloadLen][flag][donnees...]
inline void encodeFrameSelfDelimited(const std::array<int16_t, FRAME_SLOTS>& pcm, std::vector<uint8_t>& out) {
    const size_t lenOffset = out.size();
    out.resize(lenOffset + 2);
    encodeFrame512(pcm, out);
    const uint16_t payloadLen = uint16_t(out.size() - (lenOffset + 2));
    wr16(out.data() + lenOffset, payloadLen);
}

// Decode une trame auto-delimitee depuis un offset quelconque.
// L'integrite est verifiee: la trame interne doit consommer exactement payloadLen octets.
inline bool decodeFrameSelfDelimited(std::span<const uint8_t> src, std::array<int16_t, FRAME_SLOTS>& dst,
                                      size_t& totalConsumed) noexcept {
    totalConsumed = 0;
    if (src.size() < 2) return false;
    const uint16_t payloadLen = rd16(src.data());
    if (payloadLen == 0 || payloadLen > FRAME_PAYLOAD_MAX) return false;
    if (src.size() < 2 + size_t(payloadLen)) return false;
    size_t inner = 0;
    if (!decodeFrame512(src.subspan(2, payloadLen), dst, inner)) return false;
    if (inner != payloadLen) return false; // integrite: pas de desynchronisation silencieuse
    totalConsumed = 2 + size_t(payloadLen);
    return true;
}

} // namespace audio::codec

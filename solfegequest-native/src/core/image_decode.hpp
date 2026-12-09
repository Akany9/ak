// Décodeurs d'images sans dépendance (hors miniz pour l'inflate) → niveaux de gris 8 bits (0 = noir, 255 = blanc).
//   PNG   : profondeurs 1/2/4/8/16, gris, RVB, palette, alpha (composé sur blanc), entrelacement Adam7.
//   JPEG  : séquentiel de base (Huffman), 1/3/4 composantes, tout sous-échantillonnage, intervalles de reprise.
//   BMP   : 1/4/8/24/32 bits non compressés.   PNM : P1–P6.
//   CCITT : groupe 4 (T.6) et groupe 3 1D (T.4, K = 0) — images de partitions numérisées dans les PDF.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

#include "../../third_party/miniz/miniz.h"

namespace omr {

struct Gray {
    int w = 0, h = 0;
    std::vector<uint8_t> px;
    uint8_t at(int x, int y) const { return px[size_t(y) * size_t(w) + size_t(x)]; }
    uint8_t& at(int x, int y) { return px[size_t(y) * size_t(w) + size_t(x)]; }
};

// Image décodée « brute » (composantes entrelacées 8 bits) : sert aussi aux images des PDF.
struct Raw {
    int w = 0, h = 0, comps = 1;
    std::vector<uint8_t> data;
};

inline uint8_t luma(int r, int g, int b) { return uint8_t((r * 299 + g * 587 + b * 114 + 500) / 1000); }

// ------------------------------------------------------------------ inflate (zlib) via miniz
inline std::vector<uint8_t> inflateZlib(const uint8_t* p, size_t n, bool zlibHeader = true) {
    std::vector<uint8_t> out;
    if (!n) return out;
    tinfl_decompressor d;
    tinfl_init(&d);
    out.resize(std::max<size_t>(n * 4, 4096));
    size_t inPos = 0, outPos = 0;
    mz_uint32 flags = (zlibHeader ? TINFL_FLAG_PARSE_ZLIB_HEADER : 0) | TINFL_FLAG_HAS_MORE_INPUT;
    for (;;) {
        size_t inBytes = n - inPos, outBytes = out.size() - outPos;
        mz_uint32 f = flags;
        if (inPos + inBytes >= n) f &= ~mz_uint32(TINFL_FLAG_HAS_MORE_INPUT);
        tinfl_status st = tinfl_decompress(&d, p + inPos, &inBytes, out.data(), out.data() + outPos, &outBytes,
                                           f | TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF);
        inPos += inBytes;
        outPos += outBytes;
        if (st == TINFL_STATUS_DONE) break;
        if (st == TINFL_STATUS_HAS_MORE_OUTPUT) {
            out.resize(out.size() * 2);
            continue;
        }
        if (st == TINFL_STATUS_NEEDS_MORE_INPUT && inPos >= n) break;   // flux tronqué : on garde ce qui a été décodé
        if (st < 0) {
            if (zlibHeader && outPos == 0) return inflateZlib(p, n, false);   // certains PDF omettent l'en-tête zlib
            break;
        }
    }
    out.resize(outPos);
    return out;
}

// ------------------------------------------------------------------ prédicteurs PNG (aussi utilisés par les PDF)
inline bool pngUnfilter(std::vector<uint8_t>& data, size_t rowBytes, size_t bpp, size_t rows, std::vector<uint8_t>& out) {
    out.assign(rowBytes * rows, 0);
    std::vector<uint8_t> prev(rowBytes, 0);
    size_t p = 0;
    for (size_t y = 0; y < rows; ++y) {
        if (p + 1 + rowBytes > data.size()) return y > 0;
        int ft = data[p++];
        uint8_t* cur = &out[y * rowBytes];
        const uint8_t* src = &data[p];
        for (size_t i = 0; i < rowBytes; ++i) {
            int a = i >= bpp ? cur[i - bpp] : 0, b = prev[i], c = i >= bpp ? prev[i - bpp] : 0;
            int x = src[i], v;
            switch (ft) {
                case 1: v = x + a; break;
                case 2: v = x + b; break;
                case 3: v = x + ((a + b) >> 1); break;
                case 4: {
                    int pp = a + b - c, pa = std::abs(pp - a), pb = std::abs(pp - b), pc = std::abs(pp - c);
                    v = x + (pa <= pb && pa <= pc ? a : pb <= pc ? b : c);
                    break;
                }
                default: v = x;
            }
            cur[i] = uint8_t(v);
        }
        std::memcpy(prev.data(), cur, rowBytes);
        p += rowBytes;
    }
    return true;
}

// lit une valeur de « bits » bits à l'échantillon i d'une ligne
inline int sampleAt(const uint8_t* row, size_t i, int bits) {
    switch (bits) {
        case 8: return row[i];
        case 16: return row[i * 2];   // octet de poids fort
        case 1: return (row[i >> 3] >> (7 - (i & 7))) & 1;
        case 2: return (row[i >> 2] >> (6 - 2 * (i & 3))) & 3;
        case 4: return (row[i >> 1] >> (4 - 4 * (i & 1))) & 15;
    }
    return 0;
}

// ------------------------------------------------------------------ PNG
inline Gray decodePng(const uint8_t* d, size_t n) {
    static const uint8_t sig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    if (n < 8 || std::memcmp(d, sig, 8)) throw std::runtime_error("PNG invalide");
    auto be32 = [&](size_t p) { return uint32_t(d[p]) << 24 | uint32_t(d[p + 1]) << 16 | uint32_t(d[p + 2]) << 8 | d[p + 3]; };
    int w = 0, h = 0, depth = 8, ct = 0, inter = 0;
    std::vector<uint8_t> idat, plte, trns;
    for (size_t p = 8; p + 12 <= n;) {
        uint32_t len = be32(p);
        if (p + 12 + len > n) break;
        const uint8_t* c = d + p + 8;
        std::string type(reinterpret_cast<const char*>(d + p + 4), 4);
        if (type == "IHDR" && len >= 13) {
            w = int(be32(p + 8));
            h = int(be32(p + 12));
            depth = c[8];
            ct = c[9];
            inter = c[12];
        } else if (type == "PLTE") plte.assign(c, c + len);
        else if (type == "tRNS") trns.assign(c, c + len);
        else if (type == "IDAT") idat.insert(idat.end(), c, c + len);
        else if (type == "IEND") break;
        p += 12 + len;
    }
    if (w <= 0 || h <= 0 || w > 40000 || h > 40000) throw std::runtime_error("PNG : dimensions invalides");
    int ch = ct == 0 ? 1 : ct == 2 ? 3 : ct == 3 ? 1 : ct == 4 ? 2 : ct == 6 ? 4 : 0;
    if (!ch) throw std::runtime_error("PNG : type de couleur inconnu");
    auto raw = inflateZlib(idat.data(), idat.size());
    Gray G;
    G.w = w;
    G.h = h;
    G.px.assign(size_t(w) * size_t(h), 255);
    size_t bitsPx = size_t(ch) * size_t(depth), bpp = std::max<size_t>(1, bitsPx / 8);
    int maxv = (1 << std::min(depth, 8)) - 1;
    auto put = [&](int x, int y, const uint8_t* row, size_t i) {
        int v;
        if (ct == 3) {
            int idx = sampleAt(row, i, depth);
            int r = 0, g = 0, b = 0;
            if (size_t(idx) * 3 + 2 < plte.size()) { r = plte[size_t(idx) * 3]; g = plte[size_t(idx) * 3 + 1]; b = plte[size_t(idx) * 3 + 2]; }
            int a = size_t(idx) < trns.size() ? trns[size_t(idx)] : 255;
            v = (luma(r, g, b) * a + 255 * (255 - a)) / 255;
        } else {
            auto S = [&](int k) { int s = sampleAt(row, i * size_t(ch) + size_t(k), depth); return depth < 8 ? s * 255 / maxv : s; };
            int a = 255;
            if (ct == 0) v = S(0);
            else if (ct == 4) { v = S(0); a = S(1); }
            else { v = luma(S(0), S(1), S(2)); if (ct == 6) a = S(3); }
            v = (v * a + 255 * (255 - a)) / 255;
        }
        G.at(x, y) = uint8_t(v);
    };
    if (!inter) {
        size_t rowBytes = (size_t(w) * bitsPx + 7) / 8;
        std::vector<uint8_t> un;
        pngUnfilter(raw, rowBytes, bpp, size_t(h), un);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) put(x, y, &un[size_t(y) * rowBytes], size_t(x));
    } else {
        static const int sx[7] = {0, 4, 0, 2, 0, 1, 0}, sy[7] = {0, 0, 4, 0, 2, 0, 1}, dx[7] = {8, 8, 4, 4, 2, 2, 1}, dy[7] = {8, 8, 8, 4, 4, 2, 2};
        size_t off = 0;
        for (int pass = 0; pass < 7; ++pass) {
            int pw = (w - sx[pass] + dx[pass] - 1) / dx[pass], ph = (h - sy[pass] + dy[pass] - 1) / dy[pass];
            if (pw <= 0 || ph <= 0) continue;
            size_t rowBytes = (size_t(pw) * bitsPx + 7) / 8;
            if (off >= raw.size()) break;
            std::vector<uint8_t> part(raw.begin() + std::ptrdiff_t(off), raw.end()), un;
            pngUnfilter(part, rowBytes, bpp, size_t(ph), un);
            off += (rowBytes + 1) * size_t(ph);
            for (int y = 0; y < ph; ++y)
                for (int x = 0; x < pw; ++x) put(sx[pass] + x * dx[pass], sy[pass] + y * dy[pass], &un[size_t(y) * rowBytes], size_t(x));
        }
    }
    return G;
}

// ------------------------------------------------------------------ JPEG (séquentiel de base)
namespace jpg {
struct Huff {
    uint8_t bits[17] = {};
    uint8_t vals[256] = {};
    int mincode[17] = {}, maxcode[18] = {}, valptr[17] = {};
    void build() {
        int code = 0, k = 0;
        for (int l = 1; l <= 16; ++l) {
            valptr[l] = k;
            mincode[l] = code;
            code += bits[l];
            k += bits[l];
            maxcode[l] = bits[l] ? code - 1 : -1;
            code <<= 1;
        }
        maxcode[17] = 0x7fffffff;
    }
};
struct Comp { int id = 0, h = 1, v = 1, tq = 0, td = 0, ta = 0, dc = 0; std::vector<uint8_t> plane; int pw = 0, ph = 0; };
static const uint8_t zz[64] = {0, 1, 8, 16, 9, 2, 3, 10, 17, 24, 32, 25, 18, 11, 4, 5, 12, 19, 26, 33, 40, 48, 41, 34, 27, 20, 13, 6, 7, 14, 21, 28,
                               35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51, 58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63};

inline void idct(const int* in, uint8_t* out, int stride) {
    static float c[8][8];
    static bool init = false;
    if (!init) {
        for (int x = 0; x < 8; ++x)
            for (int u = 0; u < 8; ++u) c[x][u] = float((u == 0 ? std::sqrt(0.5) : 1.0) * std::cos((2 * x + 1) * u * 3.14159265358979 / 16) / 2);
        init = true;
    }
    float tmp[64];
    for (int y = 0; y < 8; ++y)
        for (int u = 0; u < 8; ++u) {
            float s = 0;
            for (int v = 0; v < 8; ++v) s += c[y][v] * float(in[v * 8 + u]);
            tmp[y * 8 + u] = s;
        }
    for (int y = 0; y < 8; ++y)
        for (int x = 0; x < 8; ++x) {
            float s = 0;
            for (int u = 0; u < 8; ++u) s += c[x][u] * tmp[y * 8 + u];
            int v = int(std::lround(s + 128));
            out[y * stride + x] = uint8_t(std::clamp(v, 0, 255));
        }
}
}  // namespace jpg

inline Raw decodeJpegRaw(const uint8_t* d, size_t n) {
    using namespace jpg;
    if (n < 4 || d[0] != 0xFF || d[1] != 0xD8) throw std::runtime_error("JPEG invalide");
    uint16_t q[4][64] = {};
    Huff hdc[4], hac[4];
    std::vector<Comp> C;
    int W = 0, H = 0, restart = 0, adobe = -1;
    bool progressive = false;
    size_t p = 2;
    auto be16 = [&](size_t i) { return int(d[i]) << 8 | d[i + 1]; };
    while (p + 4 <= n) {
        if (d[p] != 0xFF) { ++p; continue; }
        int m = d[p + 1];
        if (m == 0xFF) { ++p; continue; }
        if (m == 0xD8 || (m >= 0xD0 && m <= 0xD7) || m == 0x01) { p += 2; continue; }
        if (m == 0xD9) break;
        int len = be16(p + 2);
        size_t s = p + 4, e = p + 2 + size_t(len);
        if (e > n) break;
        if (m == 0xDB) {
            for (size_t i = s; i < e;) {
                int pq = d[i] >> 4, tq = d[i] & 3;
                ++i;
                for (int k = 0; k < 64; ++k) { q[tq][zz[k]] = pq ? uint16_t(be16(i + size_t(k) * 2)) : d[i + size_t(k)]; }
                i += pq ? 128 : 64;
            }
        } else if (m == 0xC4) {
            for (size_t i = s; i < e;) {
                int tc = d[i] >> 4, th = d[i] & 3;
                Huff& hf = tc ? hac[th] : hdc[th];
                int tot = 0;
                for (int l = 1; l <= 16; ++l) { hf.bits[l] = d[i + size_t(l)]; tot += hf.bits[l]; }
                i += 17;
                for (int k = 0; k < tot && k < 256; ++k) hf.vals[k] = d[i + size_t(k)];
                i += size_t(tot);
                hf.build();
            }
        } else if (m == 0xC0 || m == 0xC1 || m == 0xC2) {
            progressive = m == 0xC2;
            H = be16(s + 1);
            W = be16(s + 3);
            int nc = d[s + 5];
            for (int k = 0; k < nc; ++k) {
                Comp c;
                c.id = d[s + 6 + size_t(k) * 3];
                c.h = d[s + 7 + size_t(k) * 3] >> 4;
                c.v = d[s + 7 + size_t(k) * 3] & 15;
                c.tq = d[s + 8 + size_t(k) * 3] & 3;
                C.push_back(c);
            }
        } else if (m >= 0xC3 && m <= 0xCF && m != 0xC4 && m != 0xC8 && m != 0xCC) {
            throw std::runtime_error("JPEG : codage non géré (sans perte ou arithmétique)");
        } else if (m == 0xDD) restart = be16(s);
        else if (m == 0xEE && len >= 12 && !std::memcmp(d + s, "Adobe", 5)) adobe = d[s + 11];
        else if (m == 0xDA) {
            if (progressive) throw std::runtime_error("JPEG progressif non géré (réenregistrez en JPEG standard ou PNG)");
            if (C.empty() || W <= 0 || H <= 0) throw std::runtime_error("JPEG : en-tête absent");
            int ns = d[s];
            std::vector<Comp*> sc;
            for (int k = 0; k < ns; ++k) {
                int id = d[s + 1 + size_t(k) * 2];
                for (auto& c : C)
                    if (c.id == id) { c.td = d[s + 2 + size_t(k) * 2] >> 4; c.ta = d[s + 2 + size_t(k) * 2] & 15; sc.push_back(&c); }
            }
            int hmax = 1, vmax = 1;
            for (auto& c : C) { hmax = std::max(hmax, c.h); vmax = std::max(vmax, c.v); }
            int mcux = (W + 8 * hmax - 1) / (8 * hmax), mcuy = (H + 8 * vmax - 1) / (8 * vmax);
            for (auto& c : C) {
                c.pw = mcux * c.h * 8;
                c.ph = mcuy * c.v * 8;
                c.plane.assign(size_t(c.pw) * size_t(c.ph), 128);
                c.dc = 0;
            }
            // flux entropique
            size_t ip = e;
            uint32_t acc = 0;
            int nb = 0;
            auto fill = [&]() {
                while (nb <= 24) {
                    int b = 0;
                    if (ip < n) {
                        b = d[ip];
                        if (b == 0xFF) {
                            int b2 = ip + 1 < n ? d[ip + 1] : 0;
                            if (b2 == 0) ip += 2;
                            else b = 0;   // marqueur : on complète avec des zéros
                        } else ++ip;
                    }
                    acc |= uint32_t(b) << (24 - nb);
                    nb += 8;
                }
            };
            auto bits = [&](int k) { fill(); uint32_t v = acc >> (32 - k); acc <<= k; nb -= k; return int(v); };
            auto decodeH = [&](const Huff& hf) {
                fill();
                int code = 0;
                for (int l = 1; l <= 16; ++l) {
                    code = code << 1 | int(acc >> 31);
                    acc <<= 1;
                    --nb;
                    if (hf.maxcode[l] >= 0 && code <= hf.maxcode[l] && code >= hf.mincode[l]) return int(hf.vals[hf.valptr[l] + code - hf.mincode[l]]);
                }
                return 0;
            };
            auto extend = [](int v, int t) { return t && v < (1 << (t - 1)) ? v - (1 << t) + 1 : v; };
            int blk[64];
            int mcuCount = 0;
            bool single = sc.size() == 1;
            auto decodeBlock = [&](Comp& c, int bx, int by) {
                std::fill(blk, blk + 64, 0);
                int t = decodeH(hdc[c.td]);
                int diff = t ? extend(bits(t), t) : 0;
                c.dc += diff;
                blk[0] = c.dc * q[c.tq][0];
                for (int k = 1; k < 64;) {
                    int rs = decodeH(hac[c.ta]);
                    int r = rs >> 4, sz = rs & 15;
                    if (!sz) {
                        if (r != 15) break;
                        k += 16;
                        continue;
                    }
                    k += r;
                    if (k > 63) break;
                    blk[zz[k]] = extend(bits(sz), sz) * q[c.tq][zz[k]];
                    ++k;
                }
                if (bx * 8 + 8 <= c.pw && by * 8 + 8 <= c.ph) idct(blk, &c.plane[size_t(by) * 8 * size_t(c.pw) + size_t(bx) * 8], c.pw);
            };
            auto doRestart = [&]() {
                acc = 0;
                nb = 0;
                while (ip + 1 < n && !(d[ip] == 0xFF && d[ip + 1] >= 0xD0 && d[ip + 1] <= 0xD7)) ++ip;
                if (ip + 1 < n) ip += 2;
                for (auto& c : C) c.dc = 0;
            };
            if (single) {
                Comp& c = *sc[0];
                int bw = (W * c.h / hmax + 7) / 8, bh = (H * c.v / vmax + 7) / 8;
                for (int by = 0; by < bh; ++by)
                    for (int bx = 0; bx < bw; ++bx) {
                        if (restart && mcuCount && mcuCount % restart == 0) doRestart();
                        decodeBlock(c, bx, by);
                        ++mcuCount;
                    }
            } else {
                for (int my = 0; my < mcuy; ++my)
                    for (int mx = 0; mx < mcux; ++mx) {
                        if (restart && mcuCount && mcuCount % restart == 0) doRestart();
                        for (Comp* c : sc)
                            for (int v = 0; v < c->v; ++v)
                                for (int h = 0; h < c->h; ++h) decodeBlock(*c, mx * c->h + h, my * c->v + v);
                        ++mcuCount;
                    }
            }
            // assemblage
            Raw R;
            R.w = W;
            R.h = H;
            R.comps = int(C.size()) == 1 ? 1 : int(C.size()) == 4 ? 4 : 3;
            R.data.resize(size_t(W) * size_t(H) * size_t(R.comps));
            bool ycc = C.size() == 3 ? adobe != 0 : false;
            bool ycck = C.size() == 4 && adobe == 2;
            for (int y = 0; y < H; ++y)
                for (int x = 0; x < W; ++x) {
                    int v[4] = {0, 0, 0, 0};
                    for (size_t k = 0; k < C.size() && k < 4; ++k) {
                        auto& c = C[k];
                        int sx = x * c.h / hmax, sy = y * c.v / vmax;
                        v[k] = c.plane[size_t(sy) * size_t(c.pw) + size_t(sx)];
                    }
                    uint8_t* o = &R.data[(size_t(y) * size_t(W) + size_t(x)) * size_t(R.comps)];
                    if (R.comps == 1) o[0] = uint8_t(v[0]);
                    else if (ycc || ycck) {
                        double Y = v[0], cb = v[1] - 128, cr = v[2] - 128;
                        int r = int(std::lround(Y + 1.402 * cr)), g = int(std::lround(Y - 0.344136 * cb - 0.714136 * cr)), b = int(std::lround(Y + 1.772 * cb));
                        o[0] = uint8_t(std::clamp(ycck ? 255 - r : r, 0, 255));
                        o[1] = uint8_t(std::clamp(ycck ? 255 - g : g, 0, 255));
                        o[2] = uint8_t(std::clamp(ycck ? 255 - b : b, 0, 255));
                        if (ycck) o[3] = uint8_t(v[3]);
                    } else
                        for (int k = 0; k < R.comps; ++k) o[k] = uint8_t(v[k]);
                }
            return R;
        }
        p = e;
    }
    throw std::runtime_error("JPEG : aucune image");
}

// composantes → gris (adobeInverted : CMJN des JPEG Adobe, stockés inversés)
inline Gray rawToGray(const Raw& R, bool cmykInverted = false) {
    Gray G;
    G.w = R.w;
    G.h = R.h;
    G.px.resize(size_t(R.w) * size_t(R.h));
    for (size_t i = 0; i < G.px.size(); ++i) {
        const uint8_t* s = &R.data[i * size_t(R.comps)];
        if (R.comps == 1) G.px[i] = s[0];
        else if (R.comps == 3) G.px[i] = luma(s[0], s[1], s[2]);
        else {
            int c = s[0], m = s[1], y = s[2], k = s[3];
            if (cmykInverted) { c = 255 - c; m = 255 - m; y = 255 - y; k = 255 - k; }
            G.px[i] = luma((255 - c) * (255 - k) / 255, (255 - m) * (255 - k) / 255, (255 - y) * (255 - k) / 255);
        }
    }
    return G;
}

inline Gray decodeJpeg(const uint8_t* d, size_t n) {
    Raw R = decodeJpegRaw(d, n);
    bool adobeInv = false;
    for (size_t i = 0; i + 16 < n && i < 65536; ++i)
        if (d[i] == 0xFF && d[i + 1] == 0xEE && !std::memcmp(d + i + 4, "Adobe", 5)) { adobeInv = true; break; }
    return rawToGray(R, adobeInv);
}

// ------------------------------------------------------------------ BMP, PNM
inline Gray decodeBmp(const uint8_t* d, size_t n) {
    if (n < 54 || d[0] != 'B' || d[1] != 'M') throw std::runtime_error("BMP invalide");
    auto le32 = [&](size_t p) { return int32_t(uint32_t(d[p]) | uint32_t(d[p + 1]) << 8 | uint32_t(d[p + 2]) << 16 | uint32_t(d[p + 3]) << 24); };
    uint32_t off = uint32_t(le32(10));
    int hs = le32(14), w = le32(18), h = le32(22), bpp = d[28] | d[29] << 8, comp = le32(30);
    if (comp != 0 && comp != 3) throw std::runtime_error("BMP compressé non géré");
    bool flip = h > 0;
    h = std::abs(h);
    if (w <= 0 || h <= 0 || w > 40000 || h > 40000) throw std::runtime_error("BMP : dimensions invalides");
    size_t palOff = 14 + size_t(hs);
    size_t row = (size_t(w) * size_t(bpp) + 31) / 32 * 4;
    Gray G;
    G.w = w;
    G.h = h;
    G.px.assign(size_t(w) * size_t(h), 255);
    for (int y = 0; y < h; ++y) {
        size_t rp = off + size_t(flip ? h - 1 - y : y) * row;
        if (rp + row > n) break;
        for (int x = 0; x < w; ++x) {
            int v;
            if (bpp >= 24) { const uint8_t* s = d + rp + size_t(x) * size_t(bpp / 8); v = luma(s[2], s[1], s[0]); }
            else {
                int idx = sampleAt(d + rp, size_t(x), bpp);
                size_t pp = palOff + size_t(idx) * 4;
                v = pp + 2 < n ? luma(d[pp + 2], d[pp + 1], d[pp]) : 0;
            }
            G.at(x, y) = uint8_t(v);
        }
    }
    return G;
}

inline Gray decodePnm(const uint8_t* d, size_t n) {
    if (n < 3 || d[0] != 'P' || d[1] < '1' || d[1] > '6') throw std::runtime_error("PNM invalide");
    int type = d[1] - '0';
    size_t p = 2;
    auto num = [&]() {
        for (;;) {
            while (p < n && std::isspace(d[p])) ++p;
            if (p < n && d[p] == '#') { while (p < n && d[p] != '\n') ++p; continue; }
            break;
        }
        int v = 0;
        while (p < n && std::isdigit(d[p])) v = v * 10 + (d[p++] - '0');
        return v;
    };
    int w = num(), h = num(), mx = (type == 1 || type == 4) ? 1 : num();
    if (w <= 0 || h <= 0 || mx <= 0) throw std::runtime_error("PNM : en-tête invalide");
    if (type >= 4) ++p;
    Gray G;
    G.w = w;
    G.h = h;
    G.px.assign(size_t(w) * size_t(h), 255);
    int ch = (type == 3 || type == 6) ? 3 : 1;
    size_t rowBits = type == 4 ? (size_t(w) + 7) / 8 : 0;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            int v[3] = {0, 0, 0};
            if (type == 4) {
                size_t q = p + size_t(y) * rowBits;
                v[0] = q + size_t(x) / 8 < n && ((d[q + size_t(x) / 8] >> (7 - x % 8)) & 1) ? 0 : 255;
                v[1] = v[2] = v[0];
            } else if (type >= 5) {
                for (int k = 0; k < ch; ++k) {
                    size_t q = p + ((size_t(y) * size_t(w) + size_t(x)) * size_t(ch) + size_t(k)) * (mx > 255 ? 2 : 1);
                    v[k] = q < n ? d[q] * 255 / std::min(mx, 255) : 255;
                }
                if (ch == 1) v[1] = v[2] = v[0];
            } else {
                for (int k = 0; k < ch; ++k) v[k] = num();
                if (type == 1) v[0] = v[0] ? 0 : 255;
                else for (int k = 0; k < ch; ++k) v[k] = v[k] * 255 / mx;
                if (ch == 1) v[1] = v[2] = v[0];
            }
            G.at(x, y) = luma(v[0], v[1], v[2]);
        }
    return G;
}

// ------------------------------------------------------------------ CCITT groupe 3 / groupe 4
namespace ccitt {
// codes (bits, longueur, valeur) : terminaison + compléments de longueur, blanc puis noir
struct Code { uint16_t code; uint8_t len; int16_t run; };
static const Code white[] = {
    {0x35, 8, 0}, {0x7, 6, 1}, {0x7, 4, 2}, {0x8, 4, 3}, {0xB, 4, 4}, {0xC, 4, 5}, {0xE, 4, 6}, {0xF, 4, 7}, {0x13, 5, 8}, {0x14, 5, 9},
    {0x7, 5, 10}, {0x8, 5, 11}, {0x8, 6, 12}, {0x3, 6, 13}, {0x34, 6, 14}, {0x35, 6, 15}, {0x2A, 6, 16}, {0x2B, 6, 17}, {0x27, 7, 18},
    {0xC, 7, 19}, {0x8, 7, 20}, {0x17, 7, 21}, {0x3, 7, 22}, {0x4, 7, 23}, {0x28, 7, 24}, {0x2B, 7, 25}, {0x13, 7, 26}, {0x24, 7, 27},
    {0x18, 7, 28}, {0x2, 8, 29}, {0x3, 8, 30}, {0x1A, 8, 31}, {0x1B, 8, 32}, {0x12, 8, 33}, {0x13, 8, 34}, {0x14, 8, 35}, {0x15, 8, 36},
    {0x16, 8, 37}, {0x17, 8, 38}, {0x28, 8, 39}, {0x29, 8, 40}, {0x2A, 8, 41}, {0x2B, 8, 42}, {0x2C, 8, 43}, {0x2D, 8, 44}, {0x4, 8, 45},
    {0x5, 8, 46}, {0xA, 8, 47}, {0xB, 8, 48}, {0x52, 8, 49}, {0x53, 8, 50}, {0x54, 8, 51}, {0x55, 8, 52}, {0x24, 8, 53}, {0x25, 8, 54},
    {0x58, 8, 55}, {0x59, 8, 56}, {0x5A, 8, 57}, {0x5B, 8, 58}, {0x4A, 8, 59}, {0x4B, 8, 60}, {0x32, 8, 61}, {0x33, 8, 62}, {0x34, 8, 63},
    {0x1B, 5, 64}, {0x12, 5, 128}, {0x17, 6, 192}, {0x37, 7, 256}, {0x36, 8, 320}, {0x37, 8, 384}, {0x64, 8, 448}, {0x65, 8, 512},
    {0x68, 8, 576}, {0x67, 8, 640}, {0xCC, 9, 704}, {0xCD, 9, 768}, {0xD2, 9, 832}, {0xD3, 9, 896}, {0xD4, 9, 960}, {0xD5, 9, 1024},
    {0xD6, 9, 1088}, {0xD7, 9, 1152}, {0xD8, 9, 1216}, {0xD9, 9, 1280}, {0xDA, 9, 1344}, {0xDB, 9, 1408}, {0x98, 9, 1472}, {0x99, 9, 1536},
    {0x9A, 9, 1600}, {0x18, 6, 1664}, {0x9B, 9, 1728},
    {0x8, 11, 1792}, {0xC, 11, 1856}, {0xD, 11, 1920}, {0x12, 12, 1984}, {0x13, 12, 2048}, {0x14, 12, 2112}, {0x15, 12, 2176},
    {0x16, 12, 2240}, {0x17, 12, 2304}, {0x1C, 12, 2368}, {0x1D, 12, 2432}, {0x1E, 12, 2496}, {0x1F, 12, 2560}};
static const Code black[] = {
    {0x37, 10, 0}, {0x2, 3, 1}, {0x3, 2, 2}, {0x2, 2, 3}, {0x3, 3, 4}, {0x3, 4, 5}, {0x2, 4, 6}, {0x3, 5, 7}, {0x5, 6, 8}, {0x4, 6, 9},
    {0x4, 7, 10}, {0x5, 7, 11}, {0x7, 7, 12}, {0x4, 8, 13}, {0x7, 8, 14}, {0x18, 9, 15}, {0x17, 10, 16}, {0x18, 10, 17}, {0x8, 10, 18},
    {0x67, 11, 19}, {0x68, 11, 20}, {0x6C, 11, 21}, {0x37, 11, 22}, {0x28, 11, 23}, {0x17, 11, 24}, {0x18, 11, 25}, {0xCA, 12, 26},
    {0xCB, 12, 27}, {0xCC, 12, 28}, {0xCD, 12, 29}, {0x68, 12, 30}, {0x69, 12, 31}, {0x6A, 12, 32}, {0x6B, 12, 33}, {0xD2, 12, 34},
    {0xD3, 12, 35}, {0xD4, 12, 36}, {0xD5, 12, 37}, {0xD6, 12, 38}, {0xD7, 12, 39}, {0x6C, 12, 40}, {0x6D, 12, 41}, {0xDA, 12, 42},
    {0xDB, 12, 43}, {0x54, 12, 44}, {0x55, 12, 45}, {0x56, 12, 46}, {0x57, 12, 47}, {0x64, 12, 48}, {0x65, 12, 49}, {0x52, 12, 50},
    {0x53, 12, 51}, {0x24, 12, 52}, {0x37, 12, 53}, {0x38, 12, 54}, {0x27, 12, 55}, {0x28, 12, 56}, {0x58, 12, 57}, {0x59, 12, 58},
    {0x2B, 12, 59}, {0x2C, 12, 60}, {0x5A, 12, 61}, {0x66, 12, 62}, {0x67, 12, 63},
    {0xF, 10, 64}, {0xC8, 12, 128}, {0xC9, 12, 192}, {0x5B, 12, 256}, {0x33, 12, 320}, {0x34, 12, 384}, {0x35, 12, 448}, {0x6C, 13, 512},
    {0x6D, 13, 576}, {0x4A, 13, 640}, {0x4B, 13, 704}, {0x4C, 13, 768}, {0x4D, 13, 832}, {0x72, 13, 896}, {0x73, 13, 960}, {0x74, 13, 1024},
    {0x75, 13, 1088}, {0x76, 13, 1152}, {0x77, 13, 1216}, {0x52, 13, 1280}, {0x53, 13, 1344}, {0x54, 13, 1408}, {0x55, 13, 1472},
    {0x5A, 13, 1536}, {0x5B, 13, 1600}, {0x64, 13, 1664}, {0x65, 13, 1728},
    {0x8, 11, 1792}, {0xC, 11, 1856}, {0xD, 11, 1920}, {0x12, 12, 1984}, {0x13, 12, 2048}, {0x14, 12, 2112}, {0x15, 12, 2176},
    {0x16, 12, 2240}, {0x17, 12, 2304}, {0x1C, 12, 2368}, {0x1D, 12, 2432}, {0x1E, 12, 2496}, {0x1F, 12, 2560}};

struct Bits {
    const uint8_t* d;
    size_t n, pos = 0;   // en bits
    int peek(int k) const {
        int v = 0;
        for (int i = 0; i < k; ++i) {
            size_t b = pos + size_t(i);
            v = v << 1 | (b / 8 < n ? (d[b / 8] >> (7 - b % 8)) & 1 : 0);
        }
        return v;
    }
    void skip(int k) { pos += size_t(k); }
    bool eof() const { return pos / 8 >= n; }
};
inline int readRun(Bits& B, bool isWhite) {
    int total = 0;
    for (int guard = 0; guard < 64; ++guard) {
        const Code* tab = isWhite ? white : black;
        size_t cnt = isWhite ? sizeof(white) / sizeof(Code) : sizeof(black) / sizeof(Code);
        int run = -1;
        for (int len = 2; len <= 13 && run < 0; ++len) {
            int v = B.peek(len);
            for (size_t i = 0; i < cnt; ++i)
                if (tab[i].len == len && tab[i].code == v) { run = tab[i].run; B.skip(len); break; }
        }
        if (run < 0) return -1;
        total += run;
        if (run < 64) return total;
    }
    return -1;
}
}  // namespace ccitt

// K < 0 : groupe 4 ; K = 0 : groupe 3 1D. blackIs1 : convention du PDF (/BlackIs1).
inline Gray decodeCcitt(const uint8_t* d, size_t n, int cols, int rows, int K, bool blackIs1, bool encodedByteAlign = false) {
    using namespace ccitt;
    if (cols <= 0) cols = 1728;
    Gray G;
    G.w = cols;
    std::vector<int> ref{cols, cols}, cur;
    Bits B{d, n};
    int maxRows = rows > 0 ? rows : 1 << 20;
    std::vector<uint8_t> out;
    for (int y = 0; y < maxRows && !B.eof(); ++y) {
        cur.clear();
        if (K == 0) {   // 1D (Huffman modifié), avec EOL facultatifs
            if (encodedByteAlign) B.pos = (B.pos + 7) & ~size_t(7);
            while (B.peek(12) == 1) B.skip(12);
            int a0 = 0;
            bool white = true;
            while (a0 < cols) {
                int r = readRun(B, white);
                if (r < 0) { a0 = cols; break; }
                a0 += r;
                cur.push_back(std::min(a0, cols));
                white = !white;
            }
        } else {        // 2D (T.6) : modes passe, horizontal, vertical par rapport à la ligne de référence
            if (encodedByteAlign) B.pos = (B.pos + 7) & ~size_t(7);
            int a0 = -1;
            bool black = false;
            bool fail = false;
            for (int guard = 0; a0 < cols && guard < cols * 2 + 16; ++guard) {
                size_t i = 0;
                while (i < ref.size() && (ref[i] <= a0 || int(i % 2) != (black ? 1 : 0))) ++i;
                int b1 = i < ref.size() ? ref[i] : cols, b2 = i + 1 < ref.size() ? ref[i + 1] : cols;
                if (B.peek(1) == 1) { B.skip(1); a0 = b1; cur.push_back(a0); black = !black; }
                else if (B.peek(3) == 1) {
                    B.skip(3);
                    int r1 = readRun(B, !black), r2 = readRun(B, black);
                    if (r1 < 0 || r2 < 0) { fail = true; break; }
                    int s0 = std::max(a0, 0);
                    cur.push_back(std::min(cols, s0 + r1));
                    cur.push_back(std::min(cols, s0 + r1 + r2));
                    a0 = s0 + r1 + r2;
                } else if (B.peek(4) == 1) { B.skip(4); a0 = b2; }
                else {
                    int v3 = B.peek(3), v6 = B.peek(6), v7 = B.peek(7), delta = 99;
                    if (v3 == 3) { delta = 1; B.skip(3); }
                    else if (v3 == 2) { delta = -1; B.skip(3); }
                    else if (v6 == 3) { delta = 2; B.skip(6); }
                    else if (v6 == 2) { delta = -2; B.skip(6); }
                    else if (v7 == 3) { delta = 3; B.skip(7); }
                    else if (v7 == 2) { delta = -3; B.skip(7); }
                    if (delta == 99) { fail = true; break; }   // fin de bloc (EOFB) ou donnée invalide
                    a0 = std::clamp(b1 + delta, 0, cols);
                    cur.push_back(a0);
                    black = !black;
                }
            }
            if (fail && cur.empty() && a0 < 0) break;
        }
        // ligne : alternance blanc/noir à partir de 0
        std::vector<uint8_t> line(size_t(cols), 255);
        int x = 0;
        bool blk = false;
        for (int c : cur) {
            c = std::clamp(c, x, cols);
            if (blk) std::fill(line.begin() + x, line.begin() + c, uint8_t(0));
            x = c;
            blk = !blk;
        }
        if (blk) std::fill(line.begin() + x, line.end(), uint8_t(0));
        out.insert(out.end(), line.begin(), line.end());
        // nouvelle ligne de référence : positions de changement, terminées par cols, cols
        ref.clear();
        for (int c : cur) if (ref.empty() || c >= ref.back()) ref.push_back(std::min(c, cols));
        ref.push_back(cols);
        ref.push_back(cols);
    }
    G.h = int(out.size() / size_t(cols));
    G.px = std::move(out);
    if (blackIs1)
        for (auto& v : G.px) v = 255 - v;
    return G;
}

// ------------------------------------------------------------------ détection du format
inline Gray decodeImage(const std::vector<uint8_t>& b) {
    const uint8_t* d = b.data();
    size_t n = b.size();
    if (n >= 8 && d[0] == 137 && d[1] == 'P') return decodePng(d, n);
    if (n >= 3 && d[0] == 0xFF && d[1] == 0xD8) return decodeJpeg(d, n);
    if (n >= 2 && d[0] == 'B' && d[1] == 'M') return decodeBmp(d, n);
    if (n >= 2 && d[0] == 'P' && d[1] >= '1' && d[1] <= '6') return decodePnm(d, n);
    throw std::runtime_error("format d'image non reconnu (PNG, JPEG, BMP, PNM)");
}

}  // namespace omr

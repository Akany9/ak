// Lecture et rendu de pages PDF en niveaux de gris, sans dépendance externe (miniz pour l'inflate, stb_truetype
// de Dear ImGui pour les contours de glyphes). Destiné à la reconnaissance de partitions :
//   • objets, références, flux d'objets (PDF 1.5), mises à jour incrémentales (la dernière définition l'emporte) ;
//   • filtres Flate/LZW (+ prédicteurs PNG/TIFF), ASCIIHex, ASCII85, RunLength, DCT (JPEG), CCITTFax (G3/G4) ;
//   • contenu des pages : chemins (remplissage non nul / pair-impair, traits), images, images en ligne,
//     XObjects de formulaire, texte (TrueType, CFF/Type1C, CID, Type 3 ; le mode 3 « invisible » des couches OCR
//     est ignoré), couleurs grises/RVB/CMJN réduites en luminance ;
//   • rendu anticrénelé (4 sous-lignes par pixel), images échantillonnées 2×2.
// Non gérés (message explicite) : PDF chiffrés, images JBIG2 et JPEG 2000.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "image_decode.hpp"

#ifndef OMR_STBTT_INCLUDED
#define OMR_STBTT_INCLUDED
#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#include "../../third_party/imgui/imstb_truetype.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
#endif

namespace omr::pdf {

// ============================================================================ objets
struct Obj {
    enum K : uint8_t { Null, Bool, Num, Str, Name, Arr, Dict, Ref, Kw } k = Null;
    bool b = false;
    double n = 0;
    std::string s;                                    // chaîne (octets), nom, mot-clé
    std::vector<Obj> a;                               // tableau
    std::vector<std::pair<std::string, Obj>> d;       // dictionnaire
    int id = 0;                                       // référence
    std::shared_ptr<const std::string> stm;           // données brutes si flux
    const Obj* get(std::string_view key) const {
        if (k != Dict) return nullptr;
        for (auto& [kk, v] : d)
            if (kk == key) return &v;
        return nullptr;
    }
    bool isName(std::string_view v) const { return k == Name && s == v; }
    double num(double def = 0) const { return k == Num ? n : def; }
};
inline const Obj& nullObj() {
    static const Obj o;
    return o;
}

// ============================================================================ analyse lexicale
inline bool isWs(int c) { return c == 0 || c == 9 || c == 10 || c == 12 || c == 13 || c == 32; }
inline bool isDelim(int c) { return c == '(' || c == ')' || c == '<' || c == '>' || c == '[' || c == ']' || c == '{' || c == '}' || c == '/' || c == '%'; }

struct Lexer {
    const uint8_t* p;
    const uint8_t* e;
    const uint8_t* b;   // début (pour les positions)
    Lexer(const uint8_t* s, size_t n) : p(s), e(s + n), b(s) {}
    void ws() {
        while (p < e) {
            if (isWs(*p)) ++p;
            else if (*p == '%') { while (p < e && *p != '\n' && *p != '\r') ++p; }
            else break;
        }
    }
    static int hexv(int c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; }
    // lit un objet ; renvoie false en fin de données. Les jetons « ] » et « >> » sont rendus comme mots-clés.
    bool parse(Obj& o, bool allowRef, int depth = 0) {
        o = Obj{};
        ws();
        if (p >= e) return false;
        if (depth > 64) { p = e; return false; }
        int c = *p;
        if (c == '/') {
            ++p;
            o.k = Obj::Name;
            while (p < e && !isWs(*p) && !isDelim(*p)) {
                if (*p == '#' && p + 2 < e && hexv(p[1]) >= 0 && hexv(p[2]) >= 0) { o.s += char(hexv(p[1]) * 16 + hexv(p[2])); p += 3; }
                else o.s += char(*p++);
            }
            return true;
        }
        if (c == '(') {
            ++p;
            o.k = Obj::Str;
            int lvl = 1;
            while (p < e) {
                int ch = *p++;
                if (ch == '\\' && p < e) {
                    int x = *p++;
                    switch (x) {
                        case 'n': o.s += '\n'; break;
                        case 'r': o.s += '\r'; break;
                        case 't': o.s += '\t'; break;
                        case 'b': o.s += '\b'; break;
                        case 'f': o.s += '\f'; break;
                        case '\r': if (p < e && *p == '\n') ++p; break;
                        case '\n': break;
                        default:
                            if (x >= '0' && x <= '7') {
                                int v = x - '0';
                                for (int k = 0; k < 2 && p < e && *p >= '0' && *p <= '7'; ++k) v = v * 8 + (*p++ - '0');
                                o.s += char(v);
                            } else o.s += char(x);
                    }
                } else if (ch == '(') { ++lvl; o.s += '('; }
                else if (ch == ')') { if (--lvl == 0) break; o.s += ')'; }
                else o.s += char(ch);
            }
            return true;
        }
        if (c == '<') {
            if (p + 1 < e && p[1] == '<') {
                p += 2;
                o.k = Obj::Dict;
                for (;;) {
                    Obj key;
                    if (!parse(key, allowRef, depth + 1)) break;
                    if (key.k == Obj::Kw && key.s == ">>") break;
                    if (key.k != Obj::Name) continue;
                    Obj val;
                    if (!parse(val, allowRef, depth + 1)) break;
                    if (val.k == Obj::Kw && val.s == ">>") { o.d.push_back({key.s, Obj{}}); break; }
                    o.d.push_back({key.s, std::move(val)});
                }
                return true;
            }
            ++p;
            o.k = Obj::Str;
            int hi = -1;
            while (p < e && *p != '>') {
                int v = hexv(*p++);
                if (v < 0) continue;
                if (hi < 0) hi = v;
                else { o.s += char(hi * 16 + v); hi = -1; }
            }
            if (hi >= 0) o.s += char(hi * 16);
            if (p < e) ++p;
            return true;
        }
        if (c == '>' && p + 1 < e && p[1] == '>') { p += 2; o.k = Obj::Kw; o.s = ">>"; return true; }
        if (c == '[') {
            ++p;
            o.k = Obj::Arr;
            for (;;) {
                Obj v;
                if (!parse(v, allowRef, depth + 1)) break;
                if (v.k == Obj::Kw && v.s == "]") break;
                o.a.push_back(std::move(v));
            }
            return true;
        }
        if (c == ']') { ++p; o.k = Obj::Kw; o.s = "]"; return true; }
        if (c == '{' || c == '}' || c == ')' || c == '>') { ++p; o.k = Obj::Kw; o.s = std::string(1, char(c)); return true; }
        if ((c >= '0' && c <= '9') || c == '+' || c == '-' || c == '.') {
            const uint8_t* s = p;
            double sign = 1;
            if (*p == '+' || *p == '-') { if (*p == '-') sign = -1; ++p; }
            double v = 0, frac = 0, scale = 1;
            bool dot = false, any = false;
            while (p < e && ((*p >= '0' && *p <= '9') || *p == '.')) {
                if (*p == '.') { if (dot) break; dot = true; }
                else if (!dot) { v = v * 10 + (*p - '0'); any = true; }
                else { scale *= 0.1; frac += (*p - '0') * scale; any = true; }
                ++p;
            }
            while (p < e && *p == '-') ++p;   // « 0.0-0.5 » mal formés
            if (!any) { o.k = Obj::Num; o.n = 0; (void)s; return true; }
            o.k = Obj::Num;
            o.n = sign * (v + frac);
            if (allowRef && !dot && sign > 0) {
                const uint8_t* save = p;
                ws();
                if (p < e && *p >= '0' && *p <= '9') {
                    int gen = 0;
                    while (p < e && *p >= '0' && *p <= '9') gen = gen * 10 + (*p++ - '0');
                    ws();
                    if (p < e && *p == 'R' && (p + 1 >= e || isWs(p[1]) || isDelim(p[1]))) {
                        ++p;
                        o.k = Obj::Ref;
                        o.id = int(v);
                        (void)gen;
                        return true;
                    }
                }
                p = save;
            }
            return true;
        }
        o.k = Obj::Kw;
        while (p < e && !isWs(*p) && !isDelim(*p)) o.s += char(*p++);
        if (o.s.empty()) { ++p; o.s = "?"; }
        if (o.s == "true") { o.k = Obj::Bool; o.b = true; }
        else if (o.s == "false") { o.k = Obj::Bool; o.b = false; }
        else if (o.s == "null") o.k = Obj::Null;
        return true;
    }
};

// ============================================================================ filtres
inline std::vector<uint8_t> applyPredictor(std::vector<uint8_t> data, const Obj* parms) {
    if (!parms || parms->k != Obj::Dict) return data;
    int pred = int(parms->get("Predictor") ? parms->get("Predictor")->num(1) : 1);
    if (pred < 2) return data;
    int colors = int(parms->get("Colors") ? parms->get("Colors")->num(1) : 1);
    int bpc = int(parms->get("BitsPerComponent") ? parms->get("BitsPerComponent")->num(8) : 8);
    int cols = int(parms->get("Columns") ? parms->get("Columns")->num(1) : 1);
    size_t rowBytes = (size_t(cols) * size_t(colors) * size_t(bpc) + 7) / 8;
    size_t bpp = std::max<size_t>(1, size_t(colors) * size_t(bpc) / 8);
    if (!rowBytes) return data;
    if (pred == 2) {   // TIFF (8 bits seulement)
        if (bpc == 8)
            for (size_t r = 0; r + rowBytes <= data.size(); r += rowBytes)
                for (size_t i = bpp; i < rowBytes; ++i) data[r + i] = uint8_t(data[r + i] + data[r + i - bpp]);
        return data;
    }
    size_t rows = data.size() / (rowBytes + 1);
    std::vector<uint8_t> out;
    pngUnfilter(data, rowBytes, bpp, rows, out);
    return out;
}

inline std::vector<uint8_t> lzwDecode(const uint8_t* d, size_t n, int early) {
    std::vector<uint8_t> out;
    std::vector<std::vector<uint8_t>> tab;
    auto reset = [&]() { tab.assign(258, {}); for (int i = 0; i < 256; ++i) tab[size_t(i)] = {uint8_t(i)}; };
    reset();
    int bits = 9;
    size_t bp = 0;
    int prev = -1;
    while ((bp + size_t(bits)) <= n * 8) {
        int code = 0;
        for (int i = 0; i < bits; ++i, ++bp) code = code << 1 | ((d[bp / 8] >> (7 - bp % 8)) & 1);
        if (code == 256) { reset(); bits = 9; prev = -1; continue; }
        if (code == 257) break;
        std::vector<uint8_t> entry;
        if (code < int(tab.size())) entry = tab[size_t(code)];
        else if (prev >= 0) { entry = tab[size_t(prev)]; entry.push_back(tab[size_t(prev)][0]); }
        else break;
        out.insert(out.end(), entry.begin(), entry.end());
        if (prev >= 0 && tab.size() < 4096) { auto ne = tab[size_t(prev)]; ne.push_back(entry[0]); tab.push_back(std::move(ne)); }
        prev = code;
        size_t lim = tab.size() + size_t(early);
        bits = lim >= 2048 ? 12 : lim >= 1024 ? 11 : lim >= 512 ? 10 : 9;
    }
    return out;
}

inline std::vector<uint8_t> ascii85(const uint8_t* d, size_t n) {
    std::vector<uint8_t> out;
    uint32_t acc = 0;
    int cnt = 0;
    for (size_t i = 0; i < n; ++i) {
        int c = d[i];
        if (c == '~') break;
        if (isWs(c)) continue;
        if (c == 'z' && cnt == 0) { out.insert(out.end(), 4, 0); continue; }
        if (c < '!' || c > 'u') continue;
        acc = acc * 85 + uint32_t(c - '!');
        if (++cnt == 5) {
            for (int k = 3; k >= 0; --k) out.push_back(uint8_t(acc >> (k * 8)));
            acc = 0;
            cnt = 0;
        }
    }
    if (cnt > 1) {
        for (int k = cnt; k < 5; ++k) acc = acc * 85 + 84;
        for (int k = 0; k < cnt - 1; ++k) out.push_back(uint8_t(acc >> ((3 - k) * 8)));
    }
    return out;
}

// ============================================================================ document
class Document {
public:
    std::string error;

    bool open(std::vector<uint8_t> bytes) {
        data_ = std::move(bytes);
        const uint8_t* d = data_.data();
        size_t n = data_.size();
        if (n < 8 || std::memcmp(d, "%PDF", 4) != 0) {
            size_t k = 0;
            while (k + 4 < std::min<size_t>(n, 1024) && std::memcmp(d + k, "%PDF", 4) != 0) ++k;
            if (k + 4 >= std::min<size_t>(n, 1024)) { error = "ce fichier n'est pas un PDF"; return false; }
        }
        // repère toutes les définitions « N G obj » (la dernière l'emporte : mises à jour incrémentales)
        for (size_t i = 0; i + 3 < n; ++i) {
            if (d[i] != 'o' || d[i + 1] != 'b' || d[i + 2] != 'j') continue;
            if (i + 3 < n && !isWs(d[i + 3]) && !isDelim(d[i + 3])) continue;
            size_t j = i;
            if (j == 0 || !isWs(d[j - 1])) continue;
            while (j > 0 && isWs(d[j - 1])) --j;
            size_t ge = j;
            while (j > 0 && d[j - 1] >= '0' && d[j - 1] <= '9') --j;
            if (j == ge || j == 0 || !isWs(d[j - 1])) continue;
            size_t ne = j;
            while (j > 0 && isWs(d[j - 1])) --j;
            size_t numEnd = j;
            while (j > 0 && d[j - 1] >= '0' && d[j - 1] <= '9') --j;
            if (j == numEnd) continue;
            (void)ne;
            int num = 0;
            for (size_t k = j; k < numEnd; ++k) num = num * 10 + (d[k] - '0');
            if (num > 0 && num < 10000000) off_[num] = i + 3;
        }
        // objets compressés dans les flux d'objets
        for (auto& [num, pos] : std::map<int, size_t>(off_)) {
            const Obj& o = get(num);
            if (o.k != Obj::Dict || !o.stm) continue;
            const Obj* t = o.get("Type");
            if (t && t->isName("XRef")) {
                if (const Obj* r = o.get("Root"); r && r->k == Obj::Ref) rootId_ = r->id;
                if (o.get("Encrypt")) encrypted_ = true;
            }
            if (!t || !t->isName("ObjStm")) continue;
            auto bytes = decode(o);
            int N = int(o.get("N") ? o.get("N")->num() : 0), first = int(o.get("First") ? o.get("First")->num() : 0);
            Lexer L(bytes.data(), bytes.size());
            std::vector<std::pair<int, int>> hdr;
            for (int k = 0; k < N; ++k) {
                Obj a, b;
                if (!L.parse(a, false) || !L.parse(b, false)) break;
                hdr.push_back({int(a.n), int(b.n)});
            }
            auto shared = std::make_shared<std::vector<uint8_t>>(std::move(bytes));
            for (auto& [id, rel] : hdr)
                if (!off_.count(id) && !packed_.count(id)) packed_[id] = {shared, size_t(first + rel)};
        }
        // racine : remorque classique, sinon flux XRef, sinon /Type /Catalog
        for (size_t i = n; i-- > 7;) {
            if (std::memcmp(d + i - 7, "trailer", 7) != 0) continue;
            Lexer L(d + i, n - i);
            Obj t;
            if (L.parse(t, true) && t.k == Obj::Dict) {
                if (t.get("Encrypt")) encrypted_ = true;
                if (const Obj* r = t.get("Root"); r && r->k == Obj::Ref && !rootId_) rootId_ = r->id;
            }
            if (rootId_) break;
        }
        if (encrypted_) { error = "PDF chiffré (protégé) : réenregistrez-le sans protection ou exportez les pages en PNG"; return false; }
        if (!rootId_)
            for (auto& [num, pos] : off_) {
                const Obj& o = get(num);
                if (const Obj* t = o.get("Type"); t && t->isName("Catalog")) { rootId_ = num; break; }
            }
        const Obj& root = get(rootId_);
        if (const Obj* pg = root.get("Pages")) collectPages(resolve(*pg), nullptr, nullptr, 0, 0);
        if (pages_.empty())   // arbre des pages abîmé : on prend tous les objets /Type /Page
            for (auto& [num, pos] : off_) {
                const Obj& o = get(num);
                if (const Obj* t = o.get("Type"); t && t->isName("Page")) pages_.push_back({&o, o.get("Resources"), o.get("MediaBox"), 0});
            }
        if (pages_.empty()) { error = "aucune page trouvée dans ce PDF"; return false; }
        return true;
    }

    int pageCount() const { return int(pages_.size()); }

    const Obj& resolve(const Obj& o, int depth = 0) {
        if (o.k != Obj::Ref || depth > 16) return o.k == Obj::Ref ? nullObj() : o;
        return resolve(get(o.id), depth + 1);
    }
    const Obj* rget(const Obj& dict, std::string_view key) {
        const Obj* v = dict.get(key);
        return v ? &resolve(*v) : nullptr;
    }

    const Obj& get(int id) {
        if (auto it = cache_.find(id); it != cache_.end()) return it->second ? *it->second : nullObj();
        auto o = std::make_unique<Obj>();
        cache_[id] = nullptr;   // protège contre les cycles
        if (auto it = off_.find(id); it != off_.end()) parseAt(*o, it->second);
        else if (auto pk = packed_.find(id); pk != packed_.end()) {
            auto& buf = *pk->second.first;
            if (pk->second.second < buf.size()) {
                Lexer L(buf.data() + pk->second.second, buf.size() - pk->second.second);
                L.parse(*o, true);
            }
        }
        Obj* raw = o.get();
        cache_[id] = std::move(o);
        return *raw;
    }

    // décode un flux (tous les filtres « généraux ») ; les filtres d'image restent dans *imageFilter
    std::vector<uint8_t> decode(const Obj& s, std::string* imageFilter = nullptr, const Obj** imageParms = nullptr) {
        if (!s.stm) return {};
        std::vector<uint8_t> cur(s.stm->begin(), s.stm->end());
        const Obj* f = s.get("Filter");
        if (!f) f = s.get("F");
        const Obj* pr = s.get("DecodeParms");
        if (!pr) pr = s.get("DP");
        std::vector<const Obj*> fl, pa;
        if (f) {
            const Obj& ff = resolve(*f);
            if (ff.k == Obj::Name) fl.push_back(&ff);
            else if (ff.k == Obj::Arr) for (auto& x : ff.a) fl.push_back(&resolve(x));
        }
        if (pr) {
            const Obj& pp = resolve(*pr);
            if (pp.k == Obj::Dict) pa.push_back(&pp);
            else if (pp.k == Obj::Arr) for (auto& x : pp.a) pa.push_back(&resolve(x));
        }
        for (size_t i = 0; i < fl.size(); ++i) {
            const std::string& nm = fl[i]->s;
            const Obj* parm = i < pa.size() ? pa[i] : nullptr;
            if (nm == "FlateDecode" || nm == "Fl") cur = applyPredictor(inflateZlib(cur.data(), cur.size()), parm);
            else if (nm == "LZWDecode" || nm == "LZW") {
                int early = parm && parm->get("EarlyChange") ? int(parm->get("EarlyChange")->num(1)) : 1;
                cur = applyPredictor(lzwDecode(cur.data(), cur.size(), early), parm);
            } else if (nm == "ASCIIHexDecode" || nm == "AHx") {
                std::vector<uint8_t> o;
                int hi = -1;
                for (uint8_t c : cur) {
                    if (c == '>') break;
                    int v = Lexer::hexv(c);
                    if (v < 0) continue;
                    if (hi < 0) hi = v; else { o.push_back(uint8_t(hi * 16 + v)); hi = -1; }
                }
                if (hi >= 0) o.push_back(uint8_t(hi * 16));
                cur = std::move(o);
            } else if (nm == "ASCII85Decode" || nm == "A85") cur = ascii85(cur.data(), cur.size());
            else if (nm == "RunLengthDecode" || nm == "RL") {
                std::vector<uint8_t> o;
                for (size_t k = 0; k < cur.size();) {
                    int L = cur[k++];
                    if (L == 128) break;
                    if (L < 128) { for (int m = 0; m <= L && k < cur.size(); ++m) o.push_back(cur[k++]); }
                    else if (k < cur.size()) { o.insert(o.end(), size_t(257 - L), cur[k]); ++k; }
                }
                cur = std::move(o);
            } else {   // DCT, CCITTFax, JBIG2, JPX : décodés par le rendu des images
                if (imageFilter) *imageFilter = nm;
                if (imageParms) *imageParms = parm;
                break;
            }
        }
        return cur;
    }

    // rendu d'une page : largeur cible en pixels (la hauteur suit les proportions)
    Gray render(int page, int targetW);

    struct PageRef { const Obj* page; const Obj* res; const Obj* box; int rotate; };
    std::vector<PageRef> pages_;

private:
    std::vector<uint8_t> data_;
    std::map<int, size_t> off_;
    std::map<int, std::pair<std::shared_ptr<std::vector<uint8_t>>, size_t>> packed_;
    std::unordered_map<int, std::unique_ptr<Obj>> cache_;
    int rootId_ = 0;
    bool encrypted_ = false;

    void parseAt(Obj& o, size_t pos) {
        Lexer L(data_.data() + pos, data_.size() - pos);
        if (!L.parse(o, true)) return;
        const uint8_t* save = L.p;
        L.ws();
        if (o.k == Obj::Dict && L.e - L.p >= 6 && std::memcmp(L.p, "stream", 6) == 0) {
            const uint8_t* s = L.p + 6;
            if (s < L.e && *s == '\r') ++s;
            if (s < L.e && *s == '\n') ++s;
            size_t start = size_t(s - data_.data());
            size_t len = SIZE_MAX;
            if (const Obj* l = o.get("Length")) {
                const Obj* lv = l;
                Obj tmp;
                if (l->k == Obj::Ref) {   // longueur indirecte : lecture directe sans passer par le cache
                    auto it = off_.find(l->id);
                    if (it != off_.end()) {
                        Lexer L2(data_.data() + it->second, data_.size() - it->second);
                        L2.parse(tmp, false);
                        lv = &tmp;
                    }
                }
                if (lv->k == Obj::Num && lv->n >= 0) len = size_t(lv->n);
            }
            bool ok = len != SIZE_MAX && start + len <= data_.size();
            if (ok) {   // vérifie « endstream » à proximité
                size_t q = start + len;
                while (q < data_.size() && isWs(data_[q])) ++q;
                ok = q + 9 <= data_.size() && std::memcmp(&data_[q], "endstream", 9) == 0;
            }
            if (!ok) {
                const char* key = "endstream";
                auto it = std::search(data_.begin() + std::ptrdiff_t(start), data_.end(), key, key + 9);
                size_t endp = size_t(it - data_.begin());
                while (endp > start && (data_[endp - 1] == '\n' || data_[endp - 1] == '\r')) --endp;
                len = endp - start;
            }
            o.stm = std::make_shared<const std::string>(reinterpret_cast<const char*>(&data_[start]), len);
        } else L.p = save;
    }

    void collectPages(const Obj& node, const Obj* res, const Obj* box, int rot, int depth) {
        if (depth > 32 || node.k != Obj::Dict || pages_.size() > 2000) return;
        if (const Obj* r = node.get("Resources")) res = &resolve(*r);
        if (const Obj* b = node.get("MediaBox")) box = &resolve(*b);
        if (const Obj* r = node.get("Rotate")) rot = int(resolve(*r).num());
        const Obj* kids = node.get("Kids");
        const Obj* t = node.get("Type");
        if (kids && (!t || !t->isName("Page"))) {
            const Obj& k = resolve(*kids);
            for (auto& c : k.a) collectPages(resolve(c), res, box, rot, depth + 1);
        } else pages_.push_back({&node, res, box, ((rot % 360) + 360) % 360});
    }
};

// ============================================================================ polices
namespace font {
inline uint16_t be16(const uint8_t* p) { return uint16_t(p[0] << 8 | p[1]); }
inline uint32_t be32(const uint8_t* p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }
inline void put16(std::string& s, int v) { s += char((v >> 8) & 255); s += char(v & 255); }
inline void put32(std::string& s, uint32_t v) { for (int k = 3; k >= 0; --k) s += char((v >> (k * 8)) & 255); }

// assemble un conteneur sfnt à partir de tables
inline std::string buildSfnt(const std::map<std::string, std::string>& tabs, bool cff) {
    std::string out;
    put32(out, cff ? 0x4F54544F : 0x00010000);
    int nt = int(tabs.size());
    put16(out, nt);
    int es = 0;
    while ((2 << es) <= nt) ++es;
    put16(out, (1 << es) * 16);
    put16(out, es);
    put16(out, nt * 16 - (1 << es) * 16);
    size_t off = 12 + size_t(nt) * 16;
    std::string body;
    for (auto& [tag, data] : tabs) {
        out += tag.substr(0, 4);
        put32(out, 0);
        put32(out, uint32_t(off + body.size()));
        put32(out, uint32_t(data.size()));
        body += data;
        while (body.size() % 4) body += '\0';
    }
    return out + body;
}
inline std::string dummyCmap() {   // (3,1) format 4 : un seul segment terminal
    std::string c;
    put16(c, 0); put16(c, 1);
    put16(c, 3); put16(c, 1); put32(c, 12);
    put16(c, 4); put16(c, 24); put16(c, 0);
    put16(c, 2); put16(c, 2); put16(c, 0); put16(c, 0);
    put16(c, 0xFFFF); put16(c, 0); put16(c, 0xFFFF); put16(c, 1); put16(c, 0);
    return c;
}
inline std::string minimalHead(int upem) {
    std::string h(54, '\0');
    h[0] = 0; h[1] = 1;
    h[18] = char(upem >> 8); h[19] = char(upem & 255);
    return h;
}
inline std::string minimalHhea() { std::string h(36, '\0'); h[0] = 0; h[1] = 1; h[34] = 0; h[35] = 1; return h; }
inline std::string minimalHmtx() { return std::string(4, '\0'); }

// recherche code → glyphe dans les sous-tables cmap d'origine (formats 0, 4, 6, 12)
struct CmapSub { int plat, enc; const uint8_t* p; size_t n; };
inline int cmapLookup(const CmapSub& s, uint32_t code) {
    const uint8_t* t = s.p;
    if (s.n < 4) return 0;
    int fmt = be16(t);
    if (fmt == 0) return code < 256 && 6 + code < s.n ? t[6 + code] : 0;
    if (fmt == 6) {
        uint32_t first = be16(t + 6), cnt = be16(t + 8);
        if (code >= first && code < first + cnt && 10 + (code - first) * 2 + 1 < s.n) return be16(t + 10 + (code - first) * 2);
        return 0;
    }
    if (fmt == 4) {
        int segX2 = be16(t + 6);
        size_t ends = 14, starts = ends + size_t(segX2) + 2, deltas = starts + size_t(segX2), ranges = deltas + size_t(segX2);
        if (ranges + size_t(segX2) > s.n) return 0;
        for (int i = 0; i < segX2 / 2; ++i) {
            uint32_t e = be16(t + ends + size_t(i) * 2), st = be16(t + starts + size_t(i) * 2);
            if (code > e) continue;
            if (code < st) return 0;
            int delta = int16_t(be16(t + deltas + size_t(i) * 2));
            int ro = be16(t + ranges + size_t(i) * 2);
            if (!ro) return int((code + uint32_t(delta)) & 0xFFFF);
            size_t gp = ranges + size_t(i) * 2 + size_t(ro) + (code - st) * 2;
            if (gp + 1 >= s.n) return 0;
            int g = be16(t + gp);
            return g ? int((uint32_t(g) + uint32_t(delta)) & 0xFFFF) : 0;
        }
        return 0;
    }
    if (fmt == 12) {
        uint32_t ng = be32(t + 12);
        for (uint32_t i = 0; i < ng && 16 + i * 12 + 12 <= s.n; ++i) {
            uint32_t a = be32(t + 16 + i * 12), b = be32(t + 20 + i * 12), g = be32(t + 24 + i * 12);
            if (code >= a && code <= b) return int(g + code - a);
        }
    }
    return 0;
}

// lecture minimale du CFF : jeu de caractères (gid → SID/CID), chaînes, encodage intégré
struct Cff {
    std::vector<std::string> strings;           // chaînes ≥ 391
    std::vector<int> charset;                   // gid → SID (ou CID)
    std::array<int, 256> builtin{};             // code → gid (encodage intégré)
    bool cid = false;
    int nGlyphs = 0;
    static int dictInt(const uint8_t* p, size_t n, int op, int def) {
        std::vector<double> st;
        for (size_t i = 0; i < n;) {
            int b0 = p[i];
            if (b0 <= 21) {
                int o = b0;
                ++i;
                if (b0 == 12 && i < n) o = 0x100 | p[i++];
                if (o == op && !st.empty()) return int(st[0]);
                st.clear();
            } else if (b0 == 28 && i + 2 < n) { st.push_back(int16_t(p[i + 1] << 8 | p[i + 2])); i += 3; }
            else if (b0 == 29 && i + 4 < n) { st.push_back(int32_t(be32(p + i + 1))); i += 5; }
            else if (b0 == 30) { ++i; while (i < n) { int v = p[i++]; if ((v & 15) == 15 || (v >> 4) == 15) break; } st.push_back(0); }
            else if (b0 >= 32 && b0 <= 246) { st.push_back(b0 - 139); ++i; }
            else if (b0 >= 247 && b0 <= 250 && i + 1 < n) { st.push_back((b0 - 247) * 256 + p[i + 1] + 108); i += 2; }
            else if (b0 >= 251 && b0 <= 254 && i + 1 < n) { st.push_back(-(b0 - 251) * 256 - p[i + 1] - 108); i += 2; }
            else ++i;
        }
        return def;
    }
    // INDEX : renvoie les bornes des éléments, avance pos
    static std::vector<std::pair<size_t, size_t>> index(const uint8_t* d, size_t n, size_t& pos) {
        std::vector<std::pair<size_t, size_t>> r;
        if (pos + 2 > n) return r;
        int cnt = be16(d + pos);
        if (!cnt) { pos += 2; return r; }
        int os = d[pos + 2];
        size_t offs = pos + 3, data = offs + size_t(cnt + 1) * size_t(os) - 1;
        auto rd = [&](size_t k) { uint32_t v = 0; for (int i = 0; i < os; ++i) v = v << 8 | d[offs + k * size_t(os) + size_t(i)]; return size_t(v); };
        if (offs + size_t(cnt + 1) * size_t(os) > n) { pos = n; return r; }
        for (int i = 0; i < cnt; ++i) r.push_back({data + rd(size_t(i)), data + rd(size_t(i) + 1)});
        pos = data + rd(size_t(cnt));
        return r;
    }
    bool parse(const uint8_t* d, size_t n) {
        if (n < 4) return false;
        size_t pos = d[2];
        index(d, n, pos);                       // noms
        auto top = index(d, n, pos);            // Top DICT
        auto str = index(d, n, pos);            // chaînes
        if (top.empty()) return false;
        for (auto& [a, b] : str) strings.emplace_back(reinterpret_cast<const char*>(d + a), std::min(b, n) - std::min(a, n));
        const uint8_t* td = d + top[0].first;
        size_t tn = top[0].second - top[0].first;
        int csOff = dictInt(td, tn, 15, 0), chOff = dictInt(td, tn, 17, 0), encOff = dictInt(td, tn, 16, 0);
        cid = dictInt(td, tn, 0x100 | 30, -1) >= 0;
        if (chOff <= 0 || size_t(chOff) >= n) return false;
        size_t cp = size_t(chOff);
        nGlyphs = int(index(d, n, cp).size());
        charset.assign(size_t(nGlyphs), 0);
        if (csOff > 2 && size_t(csOff) < n) {
            size_t p = size_t(csOff);
            int fmt = d[p++];
            int g = 1;
            while (g < nGlyphs && p < n) {
                if (fmt == 0) { if (p + 2 > n) break; charset[size_t(g++)] = be16(d + p); p += 2; }
                else {
                    if (p + 3 > n) break;
                    int first = be16(d + p), left = fmt == 1 ? d[p + 2] : (p + 4 <= n ? be16(d + p + 2) : 0);
                    p += fmt == 1 ? 3 : 4;
                    for (int k = 0; k <= left && g < nGlyphs; ++k) charset[size_t(g++)] = first + k;
                }
            }
        } else
            for (int g = 0; g < nGlyphs; ++g) charset[size_t(g)] = g;   // ISOAdobe approché
        builtin.fill(0);
        if (encOff > 1 && size_t(encOff) < n) {
            size_t p = size_t(encOff);
            int fmt = d[p++] & 0x7f;
            if (fmt == 0 && p < n) {
                int nc = d[p++];
                for (int k = 0; k < nc && p < n; ++k) builtin[d[p++]] = k + 1;
            } else if (fmt == 1 && p < n) {
                int nr = d[p++], g = 1;
                for (int k = 0; k < nr && p + 1 < n; ++k) {
                    int first = d[p], left = d[p + 1];
                    p += 2;
                    for (int m = 0; m <= left && first + m < 256; ++m) builtin[size_t(first + m)] = g++;
                }
            }
        } else
            for (int c = 0; c < 256; ++c) builtin[size_t(c)] = 0;
        return true;
    }
    std::string name(int gid) const {
        if (gid < 0 || gid >= int(charset.size())) return {};
        int sid = charset[size_t(gid)];
        return sid >= 391 && size_t(sid - 391) < strings.size() ? strings[size_t(sid - 391)] : std::string();
    }
    int gidOfName(const std::string& nm) const {
        for (int g = 0; g < int(charset.size()); ++g)
            if (name(g) == nm) return g;
        return -1;
    }
    int gidOfCid(int cidv) const {
        for (int g = 0; g < int(charset.size()); ++g)
            if (charset[size_t(g)] == cidv) return g;
        return cidv < nGlyphs ? cidv : 0;
    }
};

struct Contour { std::vector<std::array<float, 2>> pts; };
struct Glyph { std::vector<Contour> cs; bool ok = false; };
}  // namespace font

struct Font {
    enum Kind { None, TT, CFF, T3 } kind = None;
    bool twoByte = false, symbolic = false, cidKeyed = false;
    std::string sfnt;                         // conteneur reconstruit pour stb_truetype
    stbtt_fontinfo info{};
    bool infoOk = false;
    float unitScale = 0.001f;                 // unités de glyphe → espace texte (1 em = 1)
    std::vector<font::CmapSub> cmaps;         // sous-tables d'origine (pointent dans origTT)
    std::string origTT;
    font::Cff cff;
    std::array<std::string, 256> encNames;    // code → nom de glyphe (Differences)
    std::vector<int> cidToGid;                // CIDToGIDMap explicite
    // largeurs
    int firstChar = 0;
    std::vector<double> widths;               // /Widths (simple)
    std::map<int, double> cidW;               // /W (CID)
    double dw = 1000, missingW = 0;
    // Type 3
    std::array<double, 6> fm{0.001, 0, 0, 0.001, 0, 0};
    const Obj* charProcs = nullptr;
    const Obj* t3res = nullptr;
    std::unordered_map<int, font::Glyph> cache;

    double width(int code) const {   // en millièmes d'em (Type 3 : unités de glyphe)
        if (twoByte) { auto it = cidW.find(code); return it != cidW.end() ? it->second : dw; }
        int i = code - firstChar;
        if (i >= 0 && i < int(widths.size())) return widths[size_t(i)];
        return missingW;
    }
    int gidOf(int code) {
        if (kind == TT) {
            if (twoByte) return code < int(cidToGid.size()) ? cidToGid[size_t(code)] : code;
            for (auto& s : cmaps)
                if (s.plat == 3 && s.enc == 0)
                    for (uint32_t base : {0u, 0xF000u, 0xF100u, 0xF200u})
                        if (int g = font::cmapLookup(s, base + uint32_t(code))) return g;
            for (auto& s : cmaps)
                if (s.plat == 1 && s.enc == 0)
                    if (int g = font::cmapLookup(s, uint32_t(code))) return g;
            for (auto& s : cmaps)
                if (s.plat == 3 || s.plat == 0)
                    if (int g = font::cmapLookup(s, uint32_t(code))) return g;
            return cmaps.empty() ? code : 0;
        }
        if (kind == CFF) {
            if (twoByte) return cff.cid ? cff.gidOfCid(code) : (code < cff.nGlyphs ? code : 0);
            if (code >= 0 && code < 256 && !encNames[size_t(code)].empty()) {
                int g = cff.gidOfName(encNames[size_t(code)]);
                if (g > 0) return g;
            }
            if (code >= 0 && code < 256 && cff.builtin[size_t(code)]) return cff.builtin[size_t(code)];
            return code < cff.nGlyphs ? code : 0;
        }
        return code;
    }
    const font::Glyph& glyph(int gid) {
        auto it = cache.find(gid);
        if (it != cache.end()) return it->second;
        font::Glyph g;
        if (infoOk && gid > 0) {
            stbtt_vertex* v = nullptr;
            int nv = stbtt_GetGlyphShape(&info, gid, &v);
            font::Contour cur;
            float px = 0, py = 0;
            for (int i = 0; i < nv; ++i) {
                float x = v[i].x * unitScale, y = v[i].y * unitScale;
                if (v[i].type == STBTT_vmove) {
                    if (cur.pts.size() > 2) g.cs.push_back(cur);
                    cur.pts.clear();
                    cur.pts.push_back({x, y});
                } else if (v[i].type == STBTT_vline) cur.pts.push_back({x, y});
                else if (v[i].type == STBTT_vcurve) {
                    float cx = v[i].cx * unitScale, cy = v[i].cy * unitScale;
                    for (int k = 1; k <= 6; ++k) {
                        float t = k / 6.f, u = 1 - t;
                        cur.pts.push_back({u * u * px + 2 * u * t * cx + t * t * x, u * u * py + 2 * u * t * cy + t * t * y});
                    }
                } else if (v[i].type == STBTT_vcubic) {
                    float c1x = v[i].cx * unitScale, c1y = v[i].cy * unitScale, c2x = v[i].cx1 * unitScale, c2y = v[i].cy1 * unitScale;
                    for (int k = 1; k <= 8; ++k) {
                        float t = k / 8.f, u = 1 - t;
                        cur.pts.push_back({u * u * u * px + 3 * u * u * t * c1x + 3 * u * t * t * c2x + t * t * t * x,
                                           u * u * u * py + 3 * u * u * t * c1y + 3 * u * t * t * c2y + t * t * t * y});
                    }
                }
                px = x;
                py = y;
            }
            if (cur.pts.size() > 2) g.cs.push_back(cur);
            if (v) stbtt_FreeShape(&info, v);
            g.ok = true;
        }
        return cache[gid] = std::move(g);
    }
};

// ============================================================================ rendu
class Renderer {
public:
    Renderer(Document& doc, Gray& out) : D(doc), G(out) {}

    void run(const Obj& page, const Obj* res, std::array<double, 6> base) {
        St s;
        s.ctm = base;
        st_.push_back(s);
        const Obj* c = page.get("Contents");
        if (!c) return;
        const Obj& cc = D.resolve(*c);
        std::vector<uint8_t> all;
        if (cc.k == Obj::Arr)
            for (auto& x : cc.a) { auto b = D.decode(D.resolve(x)); all.insert(all.end(), b.begin(), b.end()); all.push_back('\n'); }
        else all = D.decode(cc);
        exec(all, res, 0);
    }

    std::vector<std::string> warnings;

private:
    using M = std::array<double, 6>;
    static M mul(const M& a, const M& b) {   // a puis b
        return {a[0] * b[0] + a[1] * b[2], a[0] * b[1] + a[1] * b[3], a[2] * b[0] + a[3] * b[2], a[2] * b[1] + a[3] * b[3],
                a[4] * b[0] + a[5] * b[2] + b[4], a[4] * b[1] + a[5] * b[3] + b[5]};
    }
    static void apply(const M& m, double x, double y, double& ox, double& oy) { ox = m[0] * x + m[2] * y + m[4]; oy = m[1] * x + m[3] * y + m[5]; }
    struct St {
        M ctm{1, 0, 0, 1, 0, 0};
        double fill = 0, stroke = 0, lw = 1;
        int cap = 0;
        Font* font = nullptr;
        double fs = 12, tc = 0, tw = 0, th = 1, tl = 0, rise = 0;
        int tr = 0;
    };
    Document& D;
    Gray& G;
    std::vector<St> st_;
    std::vector<std::vector<std::array<double, 2>>> path_;   // en coordonnées appareil
    M tm_{1, 0, 0, 1, 0, 0}, tlm_{1, 0, 0, 1, 0, 0};
    std::map<const Obj*, std::unique_ptr<Font>> fonts_;
    std::set<std::string> warned_;
    void warn(const std::string& w) { if (warned_.insert(w).second) warnings.push_back(w); }

    St& S() { return st_.back(); }

    // ---------------------------------------------------------------- remplissage anticrénelé
    void fillPolys(const std::vector<std::vector<std::array<double, 2>>>& polys, bool evenOdd, double gray) {
        struct E { double x0, y0, x1, y1; int dir; };
        std::vector<E> edges;
        double ymin = 1e30, ymax = -1e30;
        for (auto& p : polys) {
            if (p.size() < 2) continue;
            for (size_t i = 0; i < p.size(); ++i) {
                auto a = p[i], b = p[(i + 1) % p.size()];
                if (a[1] == b[1]) continue;
                int dir = a[1] < b[1] ? 1 : -1;
                if (dir < 0) std::swap(a, b);
                edges.push_back({a[0], a[1], b[0], b[1], dir});
                ymin = std::min(ymin, a[1]);
                ymax = std::max(ymax, b[1]);
            }
        }
        if (edges.empty()) return;
        int y0 = std::max(0, int(std::floor(ymin))), y1 = std::min(G.h - 1, int(std::ceil(ymax)));
        if (y0 > y1) return;
        const int SS = 4;
        std::vector<float> cov;
        std::vector<std::pair<double, int>> xs;
        for (int y = y0; y <= y1; ++y) {
            cov.assign(size_t(G.w) + 2, 0.f);
            bool any = false;
            int minx = G.w, maxx = -1;
            for (int sub = 0; sub < SS; ++sub) {
                double sy = y + (sub + 0.5) / SS;
                xs.clear();
                for (auto& e : edges)
                    if (sy >= e.y0 && sy < e.y1) xs.push_back({e.x0 + (sy - e.y0) * (e.x1 - e.x0) / (e.y1 - e.y0), e.dir});
                if (xs.size() < 2) continue;
                std::sort(xs.begin(), xs.end());
                int wind = 0;
                for (size_t i = 0; i + 1 < xs.size(); ++i) {
                    wind = evenOdd ? (wind ^ 1) : wind + xs[i].second;
                    if (!wind) continue;
                    double a = std::max(0.0, xs[i].first), b = std::min(double(G.w), xs[i + 1].first);
                    if (b <= a) continue;
                    any = true;
                    int ia = int(a), ib = int(b);
                    minx = std::min(minx, ia);
                    maxx = std::max(maxx, std::min(ib, G.w - 1));
                    if (ia == ib) { cov[size_t(ia)] += float((b - a) / SS); continue; }
                    cov[size_t(ia)] += float((ia + 1 - a) / SS);
                    for (int x = ia + 1; x < ib; ++x) cov[size_t(x)] += 1.f / SS;
                    if (ib < G.w) cov[size_t(ib)] += float((b - ib) / SS);
                }
            }
            if (!any) continue;
            uint8_t* row = &G.px[size_t(y) * size_t(G.w)];
            for (int x = minx; x <= maxx; ++x) {
                float c = std::min(1.f, cov[size_t(x)]);
                if (c <= 0) continue;
                float v = row[x] * (1 - c) + float(gray * 255) * c;
                row[x] = uint8_t(std::min<float>(row[x], v + 0.5f));
            }
        }
    }

    void strokePath(double gray) {
        double sc = std::sqrt(std::abs(S().ctm[0] * S().ctm[3] - S().ctm[1] * S().ctm[2]));
        double w = std::max(1.0, S().lw * sc);
        double h = w / 2;
        std::vector<std::vector<std::array<double, 2>>> quads;
        for (auto& sp : path_) {
            for (size_t i = 0; i + 1 < sp.size(); ++i) {
                double ax = sp[i][0], ay = sp[i][1], bx = sp[i + 1][0], by = sp[i + 1][1];
                double dx = bx - ax, dy = by - ay, L = std::hypot(dx, dy);
                if (L < 1e-9) continue;
                double nx = -dy / L * h, ny = dx / L * h;
                double ex = S().cap == 2 ? dx / L * h : 0, ey = S().cap == 2 ? dy / L * h : 0;
                quads.push_back({{ax + nx - ex, ay + ny - ey}, {bx + nx + ex, by + ny + ey}, {bx - nx + ex, by - ny + ey}, {ax - nx - ex, ay - ny - ey}});
            }
            for (size_t i = 1; i + 1 < sp.size(); ++i)   // jonctions
                quads.push_back({{sp[i][0] - h, sp[i][1] - h}, {sp[i][0] + h, sp[i][1] - h}, {sp[i][0] + h, sp[i][1] + h}, {sp[i][0] - h, sp[i][1] + h}});
        }
        fillPolys(quads, false, gray);
    }

    // ---------------------------------------------------------------- images
    void drawImage(const Obj& dict, const std::vector<uint8_t>& raw, const std::string& filt, const Obj* parms, const Obj* res) {
        auto num = [&](const char* k, const char* k2, double def) {
            const Obj* v = D.rget(dict, k);
            if (!v && k2) v = D.rget(dict, k2);
            return v ? v->num(def) : def;
        };
        int w = int(num("Width", "W", 0)), h = int(num("Height", "H", 0));
        if (w <= 0 || h <= 0 || double(w) * h > 2.5e8) return;
        bool mask = false;
        if (const Obj* m = D.rget(dict, "ImageMask")) mask = m->k == Obj::Bool && m->b;
        if (const Obj* m = D.rget(dict, "IM")) mask = mask || (m->k == Obj::Bool && m->b);
        int bpc = mask ? 1 : int(num("BitsPerComponent", "BPC", 8));
        const Obj* dec = D.rget(dict, "Decode");
        if (!dec) dec = D.rget(dict, "D");
        bool invert = dec && dec->k == Obj::Arr && !dec->a.empty() && dec->a[0].num() == 1;
        // espace de couleurs
        int comps = 1;
        std::vector<uint8_t> palette;   // gris par indice
        bool indexed = false;
        const Obj* cs = D.rget(dict, "ColorSpace");
        if (!cs) cs = D.rget(dict, "CS");
        std::function<void(const Obj*)> setCs = [&](const Obj* c) {
            if (!c) return;
            if (c->k == Obj::Name) {
                const std::string& n = c->s;
                if (n == "DeviceRGB" || n == "RGB" || n == "CalRGB") comps = 3;
                else if (n == "DeviceCMYK" || n == "CMYK") comps = 4;
                else if (n == "DeviceGray" || n == "G" || n == "CalGray") comps = 1;
                else if (res) {   // nom de ressource
                    if (const Obj* csd = D.rget(*res, "ColorSpace"))
                        if (const Obj* v = D.rget(*csd, n)) setCs(v);
                }
            } else if (c->k == Obj::Arr && !c->a.empty()) {
                const Obj& f = D.resolve(c->a[0]);
                if (f.isName("ICCBased") && c->a.size() > 1) { const Obj& s = D.resolve(c->a[1]); comps = int(D.rget(s, "N") ? D.rget(s, "N")->num(3) : 3); }
                else if ((f.isName("Indexed") || f.isName("I")) && c->a.size() > 3) {
                    int bc = 3;
                    const Obj* baseCs = &D.resolve(c->a[1]);
                    comps = 1;
                    setCs(baseCs);
                    bc = comps;
                    comps = 1;
                    indexed = true;
                    const Obj& lk = D.resolve(c->a[3]);
                    std::vector<uint8_t> tbl;
                    if (lk.k == Obj::Str) tbl.assign(lk.s.begin(), lk.s.end());
                    else tbl = D.decode(lk);
                    for (size_t i = 0; i + size_t(bc) <= tbl.size(); i += size_t(bc)) {
                        if (bc == 1) palette.push_back(tbl[i]);
                        else if (bc == 3) palette.push_back(luma(tbl[i], tbl[i + 1], tbl[i + 2]));
                        else { int k = tbl[i + 3]; palette.push_back(luma((255 - tbl[i]) * (255 - k) / 255, (255 - tbl[i + 1]) * (255 - k) / 255, (255 - tbl[i + 2]) * (255 - k) / 255)); }
                    }
                } else if (f.isName("Separation") || f.isName("DeviceN")) { comps = 1; invert = !invert; }
                else if (f.isName("CalRGB") || f.isName("Lab")) comps = 3;
                else if (f.isName("CalGray")) comps = 1;
            }
        };
        setCs(cs);
        // décodage en gris 8 bits (w×h)
        std::vector<uint8_t> gray(size_t(w) * size_t(h), 255);
        if (filt == "DCTDecode" || filt == "DCT") {
            try {
                Raw R = decodeJpegRaw(raw.data(), raw.size());
                bool adobeInv = comps == 4 && invert == false;
                Gray g = rawToGray(R, R.comps == 4 && adobeInv);
                if (g.w != w || g.h != h) { w = g.w; h = g.h; }
                gray = std::move(g.px);
                if (invert && R.comps != 4) for (auto& v : gray) v = 255 - v;
            } catch (const std::exception& e) { warn(std::string("image JPEG : ") + e.what()); return; }
        } else if (filt == "CCITTFaxDecode" || filt == "CCF") {
            int K = 0, cols = 1728, rows = h;
            bool b1 = false, align = false;
            if (parms) {
                if (const Obj* v = parms->get("K")) K = int(v->num());
                if (const Obj* v = parms->get("Columns")) cols = int(v->num(1728));
                if (const Obj* v = parms->get("Rows")) rows = int(v->num(h));
                if (const Obj* v = parms->get("BlackIs1")) b1 = v->k == Obj::Bool && v->b;
                if (const Obj* v = parms->get("EncodedByteAlign")) align = v->k == Obj::Bool && v->b;
            }
            if (K > 0) { warn("image CCITT groupe 3 2D non gérée"); return; }
            Gray g = decodeCcitt(raw.data(), raw.size(), cols, rows, K, b1, align);
            if (g.w <= 0 || g.h <= 0) return;
            w = g.w;
            h = g.h;
            gray = std::move(g.px);
            if (mask) {   // masque : 0 (noir) = peindre si Decode [0 1]
                for (auto& v : gray) v = (v < 128) != invert ? uint8_t(S().fill * 255) : 255;
            } else if (invert) for (auto& v : gray) v = 255 - v;
        } else if (filt == "JBIG2Decode" || filt == "JPXDecode") {
            warn(filt == "JBIG2Decode" ? "images JBIG2 non gérées : exportez la partition en PNG ou en PDF standard" : "images JPEG 2000 non gérées : exportez la partition en PNG");
            return;
        } else {
            size_t rowBytes = (size_t(w) * size_t(comps) * size_t(bpc) + 7) / 8;
            if (raw.size() < rowBytes * size_t(h)) h = int(raw.size() / std::max<size_t>(1, rowBytes));
            int maxv = (1 << std::min(bpc, 8)) - 1;
            for (int y = 0; y < h; ++y) {
                const uint8_t* row = &raw[size_t(y) * rowBytes];
                for (int x = 0; x < w; ++x) {
                    int v;
                    if (mask) {
                        int bit = sampleAt(row, size_t(x), 1);
                        v = (bit == 0) != invert ? int(S().fill * 255) : 255;
                    } else if (indexed) {
                        int idx = sampleAt(row, size_t(x), bpc);
                        v = size_t(idx) < palette.size() ? palette[size_t(idx)] : 0;
                    } else {
                        auto smp = [&](int k) { int s = sampleAt(row, size_t(x) * size_t(comps) + size_t(k), bpc); return bpc < 8 ? s * 255 / maxv : s; };
                        if (comps == 1) v = smp(0);
                        else if (comps == 3) v = luma(smp(0), smp(1), smp(2));
                        else { int k = smp(3); v = luma((255 - smp(0)) * (255 - k) / 255, (255 - smp(1)) * (255 - k) / 255, (255 - smp(2)) * (255 - k) / 255); }
                        if (invert) v = 255 - v;
                    }
                    gray[size_t(y) * size_t(w) + size_t(x)] = uint8_t(v);
                }
            }
        }
        // placement : le carré unité de l'espace utilisateur → l'image (rangée 0 en haut)
        const M& m = S().ctm;
        double det = m[0] * m[3] - m[1] * m[2];
        if (std::abs(det) < 1e-12) return;
        M inv{m[3] / det, -m[1] / det, -m[2] / det, m[0] / det, (m[2] * m[5] - m[3] * m[4]) / det, (m[1] * m[4] - m[0] * m[5]) / det};
        double cx[4], cy[4];
        apply(m, 0, 0, cx[0], cy[0]);
        apply(m, 1, 0, cx[1], cy[1]);
        apply(m, 0, 1, cx[2], cy[2]);
        apply(m, 1, 1, cx[3], cy[3]);
        int x0 = std::max(0, int(std::floor(*std::min_element(cx, cx + 4)))), x1 = std::min(G.w - 1, int(std::ceil(*std::max_element(cx, cx + 4))));
        int y0 = std::max(0, int(std::floor(*std::min_element(cy, cy + 4)))), y1 = std::min(G.h - 1, int(std::ceil(*std::max_element(cy, cy + 4))));
        static const double off[4][2] = {{0.25, 0.25}, {0.75, 0.25}, {0.25, 0.75}, {0.75, 0.75}};
        for (int y = y0; y <= y1; ++y) {
            uint8_t* row = &G.px[size_t(y) * size_t(G.w)];
            for (int x = x0; x <= x1; ++x) {
                int sum = 0, cnt = 0;
                for (auto& o : off) {
                    double u, v;
                    apply(inv, x + o[0], y + o[1], u, v);
                    if (u < 0 || u >= 1 || v < 0 || v >= 1) continue;
                    int ix = std::min(w - 1, int(u * w)), iy = std::min(h - 1, int((1 - v) * h));
                    sum += gray[size_t(iy) * size_t(w) + size_t(ix)];
                    ++cnt;
                }
                if (!cnt) continue;
                int v = (sum + (4 - cnt) * row[x]) / 4;
                row[x] = uint8_t(std::min<int>(row[x], v));
            }
        }
    }

    // ---------------------------------------------------------------- polices
    Font* loadFont(const Obj& fd) {
        auto it = fonts_.find(&fd);
        if (it != fonts_.end()) return it->second.get();
        auto F = std::make_unique<Font>();
        const Obj* sub = D.rget(fd, "Subtype");
        const Obj* desc = &fd;
        if (sub && sub->isName("Type0")) {
            F->twoByte = true;
            if (const Obj* df = D.rget(fd, "DescendantFonts"); df && df->k == Obj::Arr && !df->a.empty()) desc = &D.resolve(df->a[0]);
            if (const Obj* dwv = D.rget(*desc, "DW")) F->dw = dwv->num(1000);
            if (const Obj* W = D.rget(*desc, "W"); W && W->k == Obj::Arr) {
                for (size_t i = 0; i < W->a.size();) {
                    int c0 = int(D.resolve(W->a[i]).num());
                    if (i + 1 >= W->a.size()) break;
                    const Obj& nx = D.resolve(W->a[i + 1]);
                    if (nx.k == Obj::Arr) {
                        for (size_t k = 0; k < nx.a.size(); ++k) F->cidW[c0 + int(k)] = D.resolve(nx.a[k]).num();
                        i += 2;
                    } else if (i + 2 < W->a.size()) {
                        int c1 = int(nx.num());
                        double wv = D.resolve(W->a[i + 2]).num();
                        for (int c = c0; c <= c1 && c - c0 < 65536; ++c) F->cidW[c] = wv;
                        i += 3;
                    } else break;
                }
            }
            if (const Obj* cg = D.rget(*desc, "CIDToGIDMap"); cg && cg->stm) {
                auto b = D.decode(*cg);
                for (size_t i = 0; i + 1 < b.size(); i += 2) F->cidToGid.push_back(b[i] << 8 | b[i + 1]);
            }
        } else {
            if (const Obj* fc = D.rget(fd, "FirstChar")) F->firstChar = int(fc->num());
            if (const Obj* W = D.rget(fd, "Widths"); W && W->k == Obj::Arr)
                for (auto& x : W->a) F->widths.push_back(D.resolve(x).num());
            if (const Obj* enc = D.rget(fd, "Encoding"); enc && enc->k == Obj::Dict)
                if (const Obj* dif = D.rget(*enc, "Differences"); dif && dif->k == Obj::Arr) {
                    int code = 0;
                    for (auto& x : dif->a) {
                        const Obj& v = D.resolve(x);
                        if (v.k == Obj::Num) code = int(v.n);
                        else if (v.k == Obj::Name && code >= 0 && code < 256) F->encNames[size_t(code++)] = v.s;
                    }
                }
        }
        if (sub && sub->isName("Type3")) {
            F->kind = Font::T3;
            if (const Obj* m = D.rget(fd, "FontMatrix"); m && m->k == Obj::Arr && m->a.size() == 6)
                for (int i = 0; i < 6; ++i) F->fm[size_t(i)] = D.resolve(m->a[size_t(i)]).num();
            F->charProcs = D.rget(fd, "CharProcs");
            F->t3res = D.rget(fd, "Resources");
        } else if (const Obj* fdesc = D.rget(*desc, "FontDescriptor")) {
            if (const Obj* fl = D.rget(*fdesc, "Flags")) F->symbolic = (int(fl->num()) & 4) != 0;
            if (const Obj* mw = D.rget(*fdesc, "MissingWidth")) F->missingW = mw->num();
            const Obj* ff2 = D.rget(*fdesc, "FontFile2");
            const Obj* ff3 = D.rget(*fdesc, "FontFile3");
            if (ff2 && ff2->stm) {
                auto b = D.decode(*ff2);
                F->origTT.assign(b.begin(), b.end());
                buildTT(*F);
            } else if (ff3 && ff3->stm) {
                auto b = D.decode(*ff3);
                const Obj* st = D.rget(*ff3, "Subtype");
                if (st && st->isName("OpenType")) {
                    F->origTT.assign(b.begin(), b.end());
                    buildTT(*F);
                } else buildCFF(*F, b);
            } else if (D.rget(*fdesc, "FontFile")) warn("polices Type 1 (PostScript) non rendues");
        }
        Font* raw = F.get();
        fonts_[&fd] = std::move(F);
        return raw;
    }
    void buildTT(Font& F) {
        const std::string& s = F.origTT;
        if (s.size() < 12) return;
        const uint8_t* d = reinterpret_cast<const uint8_t*>(s.data());
        uint32_t ver = font::be32(d);
        bool isCff = ver == 0x4F54544F;
        int nt = font::be16(d + 4);
        std::map<std::string, std::string> tabs;
        for (int i = 0; i < nt && 12 + size_t(i) * 16 + 16 <= s.size(); ++i) {
            const uint8_t* r = d + 12 + i * 16;
            std::string tag(reinterpret_cast<const char*>(r), 4);
            uint32_t off = font::be32(r + 8), len = font::be32(r + 12);
            if (size_t(off) + len > s.size()) continue;
            tabs[tag] = s.substr(off, len);
            if (tag == "cmap" && len >= 4) {
                const uint8_t* c = d + off;
                int ns = font::be16(c + 2);
                for (int k = 0; k < ns && 4 + size_t(k) * 8 + 8 <= len; ++k) {
                    uint32_t so = font::be32(c + 4 + k * 8 + 4);
                    if (so < len) F.cmaps.push_back({font::be16(c + 4 + k * 8), font::be16(c + 4 + k * 8 + 2), c + so, len - so});
                }
            }
        }
        tabs["cmap"] = font::dummyCmap();
        if (!tabs.count("head")) tabs["head"] = font::minimalHead(isCff ? 1000 : 2048);
        if (!tabs.count("hhea")) tabs["hhea"] = font::minimalHhea();
        if (!tabs.count("hmtx")) tabs["hmtx"] = font::minimalHmtx();
        F.sfnt = font::buildSfnt(tabs, isCff);
        F.kind = isCff ? Font::CFF : Font::TT;
        if (isCff && tabs.count("CFF ")) F.cff.parse(reinterpret_cast<const uint8_t*>(tabs["CFF "].data()), tabs["CFF "].size());
        initInfo(F, isCff);
    }
    void buildCFF(Font& F, const std::vector<uint8_t>& b) {
        std::map<std::string, std::string> tabs;
        tabs["CFF "] = std::string(b.begin(), b.end());
        tabs["cmap"] = font::dummyCmap();
        tabs["head"] = font::minimalHead(1000);
        tabs["hhea"] = font::minimalHhea();
        tabs["hmtx"] = font::minimalHmtx();
        F.sfnt = font::buildSfnt(tabs, true);
        F.kind = Font::CFF;
        F.cff.parse(b.data(), b.size());
        initInfo(F, true);
    }
    void initInfo(Font& F, bool isCff) {
        const unsigned char* p = reinterpret_cast<const unsigned char*>(F.sfnt.data());
        F.infoOk = stbtt_InitFont(&F.info, p, 0) != 0;
        if (!F.infoOk) { warn("police intégrée illisible"); return; }
        if (isCff) F.unitScale = 0.001f;
        else {
            int upem = font::be16(p + F.info.head + 18);
            F.unitScale = upem > 0 ? 1.f / float(upem) : 1.f / 2048;
        }
    }

    void showText(const std::string& bytes, const Obj* res, int depth) {
        Font* F = S().font;
        if (!F) return;
        bool twoB = F->twoByte;
        for (size_t i = 0; i < bytes.size();) {
            int code = uint8_t(bytes[i]);
            size_t nb = 1;
            if (twoB && i + 1 < bytes.size()) { code = code << 8 | uint8_t(bytes[i + 1]); nb = 2; }
            i += nb;
            double fs = S().fs, th = S().th;
            M trm = mul(M{fs * th, 0, 0, fs, 0, S().rise}, mul(tm_, S().ctm));
            double w0;
            if (F->kind == Font::T3) {
                w0 = F->width(code) * F->fm[0];
                if (S().tr != 3 && F->charProcs && code < 256) drawType3(*F, code, trm, res, depth);
            } else {
                w0 = F->width(code) / 1000.0;
                if (w0 == 0 && F->infoOk) {
                    int adv, lsb;
                    stbtt_GetGlyphHMetrics(&F->info, F->gidOf(code), &adv, &lsb);
                    w0 = adv * F->unitScale;
                }
                if (S().tr != 3 && S().tr != 7 && F->infoOk) {
                    const font::Glyph& g = F->glyph(F->gidOf(code));
                    if (!g.cs.empty()) {
                        std::vector<std::vector<std::array<double, 2>>> polys;
                        for (auto& c : g.cs) {
                            std::vector<std::array<double, 2>> pp;
                            for (auto& p : c.pts) { double x, y; apply(trm, p[0], p[1], x, y); pp.push_back({x, y}); }
                            polys.push_back(std::move(pp));
                        }
                        fillPolys(polys, false, S().fill);
                    }
                }
            }
            double tx = (w0 * fs + S().tc + (nb == 1 && code == 32 ? S().tw : 0)) * th;
            tm_ = mul(M{1, 0, 0, 1, tx, 0}, tm_);
        }
    }
    void drawType3(Font& F, int code, const M& trm, const Obj* res, int depth) {
        const std::string& nm = F.encNames[size_t(code)];
        if (nm.empty() || depth > 6) return;
        const Obj* proc = D.rget(*F.charProcs, nm);
        if (!proc || !proc->stm) return;
        auto content = D.decode(*proc);
        St saved = S();
        M savedTm = tm_, savedTlm = tlm_;
        auto savedPath = path_;
        st_.push_back(saved);
        S().ctm = mul(F.fm, trm);
        exec(content, F.t3res ? F.t3res : res, depth + 1);
        st_.pop_back();
        tm_ = savedTm;
        tlm_ = savedTlm;
        path_ = savedPath;
    }

    // ---------------------------------------------------------------- interpréteur
    void exec(const std::vector<uint8_t>& content, const Obj* res, int depth) {
        if (depth > 12) return;
        Lexer L(content.data(), content.size());
        std::vector<Obj> ops;
        std::vector<std::array<double, 2>> sub;
        double cx = 0, cy = 0, sx = 0, sy = 0;
        auto devPt = [&](double x, double y) { double ox, oy; apply(S().ctm, x, y, ox, oy); return std::array<double, 2>{ox, oy}; };
        auto flushSub = [&]() { if (sub.size() > 1) path_.push_back(sub); sub.clear(); };
        auto N = [&](size_t i) { return i < ops.size() ? ops[i].num() : 0.0; };
        auto curve = [&](double x1, double y1, double x2, double y2, double x3, double y3) {
            int steps = 12;
            for (int k = 1; k <= steps; ++k) {
                double t = double(k) / steps, u = 1 - t;
                double x = u * u * u * cx + 3 * u * u * t * x1 + 3 * u * t * t * x2 + t * t * t * x3;
                double y = u * u * u * cy + 3 * u * u * t * y1 + 3 * u * t * t * y2 + t * t * t * y3;
                sub.push_back(devPt(x, y));
            }
            cx = x3;
            cy = y3;
        };
        auto setColor = [&](bool fill) {
            double g = 0;
            size_t n = 0;
            for (auto& o : ops) if (o.k == Obj::Num) ++n;
            if (n == 1) g = N(0);
            else if (n == 3) g = (0.299 * N(0) + 0.587 * N(1) + 0.114 * N(2));
            else if (n == 4) g = (1 - N(0)) * (1 - N(3)) * 0.3 + (1 - N(1)) * (1 - N(3)) * 0.59 + (1 - N(2)) * (1 - N(3)) * 0.11;
            (fill ? S().fill : S().stroke) = std::clamp(g, 0.0, 1.0);
        };
        Obj o;
        int guard = 0;
        while (L.parse(o, false) && ++guard < 20000000) {
            if (o.k != Obj::Kw) { ops.push_back(std::move(o)); if (ops.size() > 64) ops.erase(ops.begin()); continue; }
            const std::string& op = o.s;
            if (op == "q") { if (st_.size() < 64) st_.push_back(S()); }
            else if (op == "Q") { if (st_.size() > 1) st_.pop_back(); }
            else if (op == "cm" && ops.size() >= 6) S().ctm = mul(M{N(ops.size() - 6), N(ops.size() - 5), N(ops.size() - 4), N(ops.size() - 3), N(ops.size() - 2), N(ops.size() - 1)}, S().ctm);
            else if (op == "w" && !ops.empty()) S().lw = ops.back().num(1);
            else if (op == "J" && !ops.empty()) S().cap = int(ops.back().num());
            else if (op == "m" && ops.size() >= 2) { flushSub(); cx = sx = N(ops.size() - 2); cy = sy = N(ops.size() - 1); sub.push_back(devPt(cx, cy)); }
            else if (op == "l" && ops.size() >= 2) { cx = N(ops.size() - 2); cy = N(ops.size() - 1); if (sub.empty()) sub.push_back(devPt(sx, sy)); sub.push_back(devPt(cx, cy)); }
            else if (op == "c" && ops.size() >= 6) { size_t b = ops.size() - 6; if (sub.empty()) sub.push_back(devPt(cx, cy)); curve(N(b), N(b + 1), N(b + 2), N(b + 3), N(b + 4), N(b + 5)); }
            else if (op == "v" && ops.size() >= 4) { size_t b = ops.size() - 4; if (sub.empty()) sub.push_back(devPt(cx, cy)); curve(cx, cy, N(b), N(b + 1), N(b + 2), N(b + 3)); }
            else if (op == "y" && ops.size() >= 4) { size_t b = ops.size() - 4; if (sub.empty()) sub.push_back(devPt(cx, cy)); curve(N(b), N(b + 1), N(b + 2), N(b + 3), N(b + 2), N(b + 3)); }
            else if (op == "h") { if (!sub.empty()) { sub.push_back(sub.front()); cx = sx; cy = sy; } }
            else if (op == "re" && ops.size() >= 4) {
                flushSub();
                size_t b = ops.size() - 4;
                double x = N(b), y = N(b + 1), w = N(b + 2), h = N(b + 3);
                path_.push_back({devPt(x, y), devPt(x + w, y), devPt(x + w, y + h), devPt(x, y + h), devPt(x, y)});
                cx = sx = x;
                cy = sy = y;
            } else if (op == "f" || op == "F" || op == "f*" || op == "B" || op == "B*" || op == "b" || op == "b*" || op == "S" || op == "s" || op == "n") {
                if ((op == "s" || op == "b" || op == "b*") && !sub.empty()) sub.push_back(sub.front());
                flushSub();
                bool fillIt = op != "S" && op != "s" && op != "n";
                bool strokeIt = op == "S" || op == "s" || op[0] == 'B' || op[0] == 'b';
                if (fillIt) fillPolys(path_, op.find('*') != std::string::npos, S().fill);
                if (strokeIt) strokePath(S().stroke);
                path_.clear();
            } else if (op == "W" || op == "W*") {
            } else if (op == "g" || op == "rg" || op == "k" || op == "sc" || op == "scn") setColor(true);
            else if (op == "G" || op == "RG" || op == "K" || op == "SC" || op == "SCN") setColor(false);
            else if (op == "cs") S().fill = 0;
            else if (op == "CS") S().stroke = 0;
            else if (op == "Do" && !ops.empty() && ops.back().k == Obj::Name && res) {
                const Obj* xo = D.rget(*res, "XObject");
                const Obj* x = xo ? D.rget(*xo, ops.back().s) : nullptr;
                if (x && x->stm) {
                    const Obj* st = D.rget(*x, "Subtype");
                    if (st && st->isName("Image")) {
                        std::string filt;
                        const Obj* parms = nullptr;
                        auto raw = D.decode(*x, &filt, &parms);
                        drawImage(*x, raw, filt, parms, res);
                    } else if (st && st->isName("Form")) {
                        auto content2 = D.decode(*x);
                        st_.push_back(S());
                        if (const Obj* m = D.rget(*x, "Matrix"); m && m->k == Obj::Arr && m->a.size() == 6) {
                            M fm;
                            for (int i = 0; i < 6; ++i) fm[size_t(i)] = D.resolve(m->a[size_t(i)]).num();
                            S().ctm = mul(fm, S().ctm);
                        }
                        const Obj* r2 = D.rget(*x, "Resources");
                        auto savedPath = path_;
                        path_.clear();
                        exec(content2, r2 ? r2 : res, depth + 1);
                        path_ = savedPath;
                        st_.pop_back();
                    }
                }
            } else if (op == "BI") {
                // image en ligne : dictionnaire abrégé jusqu'à « ID », puis données jusqu'à « EI »
                Obj dict;
                dict.k = Obj::Dict;
                for (;;) {
                    Obj k2;
                    if (!L.parse(k2, false)) break;
                    if (k2.k == Obj::Kw && k2.s == "ID") break;
                    Obj v;
                    if (!L.parse(v, false)) break;
                    if (k2.k == Obj::Name) dict.d.push_back({k2.s, std::move(v)});
                }
                if (L.p < L.e) ++L.p;
                const uint8_t* s = L.p;
                const uint8_t* q = s;
                while (q + 2 < L.e && !(isWs(q[0]) && q[1] == 'E' && q[2] == 'I' && (q + 3 >= L.e || isWs(q[3])))) ++q;
                Obj stmObj = dict;
                stmObj.stm = std::make_shared<const std::string>(reinterpret_cast<const char*>(s), size_t(q - s));
                // noms abrégés des filtres
                std::string filt;
                const Obj* parms = nullptr;
                auto raw = D.decode(stmObj, &filt, &parms);
                drawImage(stmObj, raw, filt, parms, res);
                L.p = std::min(L.e, q + 3);
            } else if (op == "BT") { tm_ = tlm_ = M{1, 0, 0, 1, 0, 0}; }
            else if (op == "ET") {}
            else if (op == "Tf" && ops.size() >= 2) {
                S().fs = ops.back().num(12);
                const Obj& nm = ops[ops.size() - 2];
                S().font = nullptr;
                if (nm.k == Obj::Name && res)
                    if (const Obj* fdict = D.rget(*res, "Font"))
                        if (const Obj* f = D.rget(*fdict, nm.s)) S().font = loadFont(*f);
            } else if (op == "Tc" && !ops.empty()) S().tc = ops.back().num();
            else if (op == "Tw" && !ops.empty()) S().tw = ops.back().num();
            else if (op == "Tz" && !ops.empty()) S().th = ops.back().num(100) / 100;
            else if (op == "TL" && !ops.empty()) S().tl = ops.back().num();
            else if (op == "Ts" && !ops.empty()) S().rise = ops.back().num();
            else if (op == "Tr" && !ops.empty()) S().tr = int(ops.back().num());
            else if ((op == "Td" || op == "TD") && ops.size() >= 2) {
                double tx = N(ops.size() - 2), ty = N(ops.size() - 1);
                if (op == "TD") S().tl = -ty;
                tlm_ = mul(M{1, 0, 0, 1, tx, ty}, tlm_);
                tm_ = tlm_;
            } else if (op == "Tm" && ops.size() >= 6) {
                size_t b = ops.size() - 6;
                tlm_ = tm_ = M{N(b), N(b + 1), N(b + 2), N(b + 3), N(b + 4), N(b + 5)};
            } else if (op == "T*") { tlm_ = mul(M{1, 0, 0, 1, 0, -S().tl}, tlm_); tm_ = tlm_; }
            else if (op == "Tj" && !ops.empty() && ops.back().k == Obj::Str) showText(ops.back().s, res, depth);
            else if (op == "'" && !ops.empty()) { tlm_ = mul(M{1, 0, 0, 1, 0, -S().tl}, tlm_); tm_ = tlm_; if (ops.back().k == Obj::Str) showText(ops.back().s, res, depth); }
            else if (op == "\"" && ops.size() >= 3) {
                S().tw = N(ops.size() - 3);
                S().tc = N(ops.size() - 2);
                tlm_ = mul(M{1, 0, 0, 1, 0, -S().tl}, tlm_);
                tm_ = tlm_;
                if (ops.back().k == Obj::Str) showText(ops.back().s, res, depth);
            } else if (op == "TJ" && !ops.empty() && ops.back().k == Obj::Arr) {
                for (auto& x : ops.back().a) {
                    if (x.k == Obj::Str) showText(x.s, res, depth);
                    else if (x.k == Obj::Num) tm_ = mul(M{1, 0, 0, 1, -x.n / 1000 * S().fs * S().th, 0}, tm_);
                }
            }
            ops.clear();
        }
    }
};

inline Gray Document::render(int page, int targetW) {
    Gray G;
    if (page < 0 || page >= int(pages_.size())) return G;
    auto& P = pages_[size_t(page)];
    double box[4] = {0, 0, 612, 792};
    const Obj* b = P.box;
    if (const Obj* cb = rget(*P.page, "CropBox"); cb && cb->k == Obj::Arr && cb->a.size() == 4) b = cb;
    if (b && b->k == Obj::Arr && b->a.size() == 4)
        for (int i = 0; i < 4; ++i) box[i] = resolve(b->a[size_t(i)]).num(box[i]);
    double x0 = std::min(box[0], box[2]), x1 = std::max(box[0], box[2]), y0 = std::min(box[1], box[3]), y1 = std::max(box[1], box[3]);
    double pw = std::max(1.0, x1 - x0), ph = std::max(1.0, y1 - y0);
    bool swap = P.rotate == 90 || P.rotate == 270;
    double s = targetW / (swap ? ph : pw);
    G.w = targetW;
    G.h = std::max(1, int(std::lround((swap ? pw : ph) * s)));
    G.px.assign(size_t(G.w) * size_t(G.h), 255);
    // espace utilisateur → pixels (origine en haut à gauche), avec la rotation de la page
    std::array<double, 6> m;
    switch (P.rotate) {
        case 90: m = {0, s, s, 0, -y0 * s, -x0 * s}; break;
        case 180: m = {-s, 0, 0, s, x1 * s, -y0 * s}; break;
        case 270: m = {0, -s, -s, 0, y1 * s, x1 * s}; break;
        default: m = {s, 0, 0, -s, -x0 * s, y1 * s};
    }
    Renderer R(*this, G);
    R.run(*P.page, P.res, m);
    for (auto& w : R.warnings) error += (error.empty() ? "" : " ; ") + w;
    return G;
}

}  // namespace omr::pdf

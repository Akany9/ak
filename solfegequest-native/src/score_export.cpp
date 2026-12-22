// Partitions des pistes : notes → notation, MusicXML (export et import), images SVG / PNG.
// Les images reprennent exactement le dessin de l'application (nota::draw) : la liste de dessin est capturée,
// les formes deviennent des triangles et chaque caractère est retrouvé dans sa police (Bravura, Inter…) puis tracé
// par FreeType (contours vectoriels pour le SVG, rendu lissé à la taille finale pour le PNG).
#include "score_export.hpp"
#include "edu.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <map>
#include <set>

#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_OUTLINE_H

#include "../third_party/imgui/imgui.h"
#include "../third_party/imgui/imgui_internal.h"
#include "../third_party/miniz/miniz.h"
#include "app.hpp"
#include "audio.hpp"
#include "catalog.hpp"
#include "icons.hpp"
#include "skeuo.hpp"
#include "theme.hpp"
#include "util.hpp"

namespace sq {
void beginImportModal(const char* title, bool* open, ImVec2 size);   // importers.cpp

namespace sx {

// ======================================================================== notes → notation
bool hasScore(const Project& P, const Track& t) {
    if (t.kind == "audio") return false;
    const Instrument* in = catalog().inst(t.inst);
    if (in && in->drum) return false;
    for (auto& r : t.regions)
        if (!regionNotes(P, r).empty()) return true;
    return false;
}

int projectKs(const Project& P) {
    static const int ks[12] = {0, -5, 2, -3, 4, -1, 6, 1, -4, 3, -2, 5};
    int maj = P.keyMode == "min" ? (P.keyRoot + 3) % 12 : P.keyRoot;
    return ks[((maj % 12) + 12) % 12];
}

std::vector<Note> trackNotes(const Project& P, const Track& t, const Region* only, int* bar0, int* bar1) {
    std::vector<Note> out;
    const double bb = P.barBeats();
    double lo = 1e18, hi = 0;
    for (auto& r : t.regions) {
        if (only && r.id != only->id) continue;
        std::vector<Note> rn = regionNotes(P, r);
        double inner = r.loop && r.ll > 0.01 ? r.ll : r.len;
        for (double off = 0; off < r.len - 1e-9; off += inner) {
            for (auto n : rn) {
                if (n.t >= inner - 1e-9 || off + n.t >= r.len - 1e-9) continue;
                n.t += r.s + off;
                n.d = std::min(n.d, r.s + r.len - n.t);
                out.push_back(n);
            }
            if (!r.loop) break;
        }
        lo = std::min(lo, r.s);
        hi = std::max(hi, r.s + r.len);
    }
    std::sort(out.begin(), out.end(), [](const Note& a, const Note& b) { return a.t < b.t || (a.t == b.t && a.m < b.m); });
    if (lo > hi) lo = hi = 0;
    if (bar0) *bar0 = int(std::floor(lo / bb + 1e-6));
    if (bar1) *bar1 = std::max(int(std::floor(lo / bb + 1e-6)) + 1, int(std::ceil(hi / bb - 1e-6)));
    return out;
}

namespace {
// durée en doubles croches → valeurs écrites (gloutonnement : ronde, blanche pointée, …)
std::vector<std::string> durPieces(int steps) {
    static const std::pair<int, const char*> v[] = {{16, "w"}, {12, "h."}, {8, "h"}, {6, "q."}, {4, "q"}, {3, "e."}, {2, "e"}, {1, "s"}};
    std::vector<std::string> out;
    while (steps > 0)
        for (auto& [n, s] : v)
            if (n <= steps) { out.push_back(s); steps -= n; break; }
    return out;
}
}  // namespace

std::string notesToDsl(const std::vector<Note>& notes, const Project& P, int bar0, int bar1, int ks, const std::string& clef) {
    const double g = 0.25, bb = P.barBeats();
    const int perBar = std::max(1, int(std::lround(bb / g)));
    const int total = std::max(1, bar1 - bar0) * perBar;
    const double t0 = bar0 * bb;
    // attaques regroupées (accords) sur la grille de la double croche
    std::map<int, std::pair<std::vector<int>, int>> on;   // pas → (hauteurs, fin la plus tardive)
    for (auto& n : notes) {
        int a = int(std::lround((n.t - t0) / g)), b = std::max(a + 1, int(std::lround((n.t + n.d - t0) / g)));
        if (a < 0 || a >= total) continue;
        auto& e = on[a];
        if (std::find(e.first.begin(), e.first.end(), n.m) == e.first.end()) e.first.push_back(n.m);
        e.second = std::max(e.second, std::min(b, total));
    }
    struct Seg { int a, b; std::vector<int> ms; };   // ms vide : silence
    std::vector<Seg> segs;
    int cur = 0;
    for (auto it = on.begin(); it != on.end(); ++it) {
        int a = it->first;
        if (a < cur) continue;   // voix intérieure qui chevauche : réduite à la voix principale
        if (a > cur) segs.push_back({cur, a, {}});
        auto nx = std::next(it);
        int b = it->second.second;
        if (nx != on.end()) b = std::min(b, nx->first);
        b = std::max(b, a + 1);
        auto ms = it->second.first;
        std::sort(ms.begin(), ms.end());
        segs.push_back({a, b, ms});
        cur = b;
    }
    if (cur < total) segs.push_back({cur, total, {}});
    auto tok = [&](int m) { nota::Spelled sp = nota::spell(m, ks); return nota::tokOf(sp.d, sp.a); };
    std::string out = clef + " " + std::to_string(P.tsNum) + "/" + std::to_string(P.tsDen) + " K" + (ks >= 0 ? "+" : "") + std::to_string(ks);
    int barEnd = perBar;
    for (auto& sg : segs) {
        int a = sg.a;
        while (a < sg.b) {
            int b = std::min(sg.b, barEnd);
            auto pieces = durPieces(b - a);
            for (size_t k = 0; k < pieces.size(); ++k) {
                out += " ";
                if (sg.ms.empty()) out += "r";
                else if (sg.ms.size() == 1) out += tok(sg.ms[0]);
                else {
                    out += "[";
                    for (size_t j = 0; j < sg.ms.size(); ++j) out += (j ? " " : "") + tok(sg.ms[j]);
                    out += "]";
                }
                out += ":" + pieces[k];
                bool last = k + 1 == pieces.size() && b == sg.b;
                if (!sg.ms.empty() && !last) out += "~";
            }
            a = b;
            if (a == barEnd) {
                out += a >= total ? " |]" : " |";
                barEnd += perBar;
            }
        }
    }
    return out;
}

nota::Score trackScore(const Project& P, const Track& t, const Region* only) {
    int b0 = 0, b1 = 1;
    std::vector<Note> ns = trackNotes(P, t, only, &b0, &b1);
    double avg = 0;
    for (auto& n : ns) avg += n.m;
    avg = ns.empty() ? 64 : avg / double(ns.size());
    std::string clef = avg < 55 ? "bass" : "treble";
    return nota::parse(notesToDsl(ns, P, b0, b1, projectKs(P), clef), clef);
}

// ======================================================================== MusicXML
namespace {
std::string xmlEsc(const std::string& s) {
    std::string o;
    for (char c : s) {
        if (c == '&') o += "&amp;";
        else if (c == '<') o += "&lt;";
        else if (c == '>') o += "&gt;";
        else if (c == '"') o += "&quot;";
        else o += c;
    }
    return o;
}
const char* typeOf(char d) {
    switch (d) {
        case 'w': return "whole";
        case 'h': return "half";
        case 'q': return "quarter";
        case 'e': return "eighth";
        case 's': return "16th";
        case 't': return "32nd";
        default: return "quarter";
    }
}
}  // namespace

std::string musicXml(const Project& P, const std::vector<Part>& parts, const std::string& title) {
    std::string x = "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"no\"?>\n"
                    "<!DOCTYPE score-partwise PUBLIC \"-//Recordare//DTD MusicXML 4.0 Partwise//EN\" \"http://www.musicxml.org/dtds/partwise.dtd\">\n"
                    "<score-partwise version=\"4.0\">\n";
    x += "  <work><work-title>" + xmlEsc(title) + "</work-title></work>\n";
    x += "  <identification><encoding><software>Music Learning</software></encoding></identification>\n  <part-list>\n";
    for (size_t i = 0; i < parts.size(); ++i)
        x += "    <score-part id=\"P" + std::to_string(i + 1) + "\"><part-name>" + xmlEsc(parts[i].name) + "</part-name></score-part>\n";
    x += "  </part-list>\n";
    const int div = 4;   // divisions par noire (double croche = 1)
    for (size_t i = 0; i < parts.size(); ++i) {
        const nota::Score& sc = parts[i].sc;
        x += "  <part id=\"P" + std::to_string(i + 1) + "\">\n";
        std::vector<std::pair<int, int>> tiedFrom;   // hauteurs (degré, altération) liées depuis l'événement précédent
        for (size_t mi = 0; mi < sc.m.size(); ++mi) {
            x += "    <measure number=\"" + std::to_string(mi + 1) + "\">\n";
            if (mi == 0) {
                const std::string& c = sc.clefs.empty() ? "treble" : sc.clefs[0];
                bool bass = c == "bass";
                x += "      <attributes><divisions>" + std::to_string(div) + "</divisions><key><fifths>" + std::to_string(sc.ks) +
                     "</fifths></key><time><beats>" + std::to_string(sc.tsN) + "</beats><beat-type>" + std::to_string(sc.tsD) +
                     "</beat-type></time><clef><sign>" + (bass ? "F" : "G") + "</sign><line>" + (bass ? "4" : "2") + "</line></clef></attributes>\n";
                if (i == 0)
                    x += "      <direction placement=\"above\"><direction-type><metronome><beat-unit>quarter</beat-unit><per-minute>" +
                         std::to_string(int(std::lround(P.bpm))) + "</per-minute></metronome></direction-type><sound tempo=\"" +
                         std::to_string(int(std::lround(P.bpm))) + "\"/></direction>\n";
            }
            for (auto& e : sc.m[mi].st[0]) {
                int dur = std::max(1, int(std::lround(e.len * div)));
                std::vector<std::pair<int, int>> nowTied;
                if (e.rest || e.keys.empty()) {
                    x += "      <note><rest/><duration>" + std::to_string(dur) + "</duration><type>" + typeOf(e.dur) + "</type>";
                    for (int d = 0; d < e.dots; ++d) x += "<dot/>";
                    x += "</note>\n";
                    tiedFrom.clear();
                    continue;
                }
                for (size_t k = 0; k < e.keys.size(); ++k) {
                    const nota::Key& kk = e.keys[k];
                    int step = nota::stepOf(kk.d), oct = (kk.d - step) / 7;
                    x += "      <note>";
                    if (k) x += "<chord/>";
                    x += "<pitch><step>" + std::string(1, "CDEFGAB"[step]) + "</step>";
                    if (kk.ea) x += "<alter>" + std::to_string(kk.ea) + "</alter>";
                    x += "<octave>" + std::to_string(oct) + "</octave></pitch><duration>" + std::to_string(dur) + "</duration>";
                    bool stop = std::find(tiedFrom.begin(), tiedFrom.end(), std::make_pair(kk.d, kk.ea)) != tiedFrom.end();
                    if (stop) x += "<tie type=\"stop\"/>";
                    if (e.tie) x += "<tie type=\"start\"/>";
                    x += "<type>" + std::string(typeOf(e.dur)) + "</type>";
                    for (int d = 0; d < e.dots; ++d) x += "<dot/>";
                    if (stop || e.tie) {
                        x += "<notations>";
                        if (stop) x += "<tied type=\"stop\"/>";
                        if (e.tie) x += "<tied type=\"start\"/>";
                        x += "</notations>";
                    }
                    x += "</note>\n";
                    if (e.tie) nowTied.push_back({kk.d, kk.ea});
                }
                tiedFrom = nowTied;
            }
            if (mi + 1 == sc.m.size()) x += "      <barline location=\"right\"><bar-style>light-heavy</bar-style></barline>\n";
            x += "    </measure>\n";
        }
        x += "  </part>\n";
    }
    x += "</score-partwise>\n";
    return x;
}

// ---- lecture MusicXML (partwise) : petit analyseur XML suffisant pour les fichiers des éditeurs de partitions
namespace {
struct XNode {
    std::string name, text;
    std::map<std::string, std::string> attr;
    std::vector<XNode> kids;
    const XNode* child(const std::string& n) const {
        for (auto& k : kids) if (k.name == n) return &k;
        return nullptr;
    }
    std::string val(const std::string& n, const std::string& def = "") const {
        const XNode* c = child(n);
        return c ? c->text : def;
    }
};
std::string unesc(const std::string& s) {
    std::string o;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] != '&') { o += s[i]; continue; }
        size_t e = s.find(';', i);
        if (e == std::string::npos) { o += s[i]; continue; }
        std::string k = s.substr(i + 1, e - i - 1);
        if (k == "amp") o += '&';
        else if (k == "lt") o += '<';
        else if (k == "gt") o += '>';
        else if (k == "quot") o += '"';
        else if (k == "apos") o += '\'';
        else if (!k.empty() && k[0] == '#') {
            unsigned c = unsigned(k.size() > 1 && k[1] == 'x' ? std::stoul(k.substr(2), nullptr, 16) : std::stoul(k.substr(1)));
            if (c < 0x80) o += char(c);
            else if (c < 0x800) { o += char(0xC0 | (c >> 6)); o += char(0x80 | (c & 0x3F)); }
            else { o += char(0xE0 | (c >> 12)); o += char(0x80 | ((c >> 6) & 0x3F)); o += char(0x80 | (c & 0x3F)); }
        }
        i = e;
    }
    return o;
}
bool parseXml(const std::string& s, XNode& root, std::string& err) {
    std::vector<XNode*> st{&root};
    size_t i = 0, n = s.size();
    while (i < n) {
        size_t lt = s.find('<', i);
        if (lt == std::string::npos) break;
        if (lt > i) {
            std::string t = s.substr(i, lt - i);
            bool blank = t.find_first_not_of(" \t\r\n") == std::string::npos;
            if (!blank) st.back()->text += unesc(t);
        }
        if (s.compare(lt, 4, "<!--") == 0) { size_t e = s.find("-->", lt); i = e == std::string::npos ? n : e + 3; continue; }
        if (s.compare(lt, 9, "<![CDATA[") == 0) {
            size_t e = s.find("]]>", lt);
            st.back()->text += s.substr(lt + 9, (e == std::string::npos ? n : e) - lt - 9);
            i = e == std::string::npos ? n : e + 3;
            continue;
        }
        if (lt + 1 < n && (s[lt + 1] == '?' || s[lt + 1] == '!')) { size_t e = s.find('>', lt); i = e == std::string::npos ? n : e + 1; continue; }
        size_t gt = lt + 1;
        char q = 0;
        while (gt < n && (q || s[gt] != '>')) {
            if (q && s[gt] == q) q = 0;
            else if (!q && (s[gt] == '"' || s[gt] == '\'')) q = s[gt];
            ++gt;
        }
        if (gt >= n) { err = "balise non fermée"; return false; }
        std::string tag = s.substr(lt + 1, gt - lt - 1);
        i = gt + 1;
        if (!tag.empty() && tag[0] == '/') {
            if (st.size() > 1) st.pop_back();
            continue;
        }
        bool selfClose = !tag.empty() && tag.back() == '/';
        if (selfClose) tag.pop_back();
        XNode nd;
        size_t sp = tag.find_first_of(" \t\r\n");
        nd.name = tag.substr(0, sp);
        size_t p = sp;
        while (p != std::string::npos && p < tag.size()) {
            size_t eq = tag.find('=', p);
            if (eq == std::string::npos) break;
            std::string k = tag.substr(p, eq - p);
            k.erase(0, k.find_first_not_of(" \t\r\n"));
            k.erase(k.find_last_not_of(" \t\r\n") + 1);
            size_t q0 = tag.find_first_of("\"'", eq);
            if (q0 == std::string::npos) break;
            size_t q1 = tag.find(tag[q0], q0 + 1);
            if (q1 == std::string::npos) break;
            nd.attr[k] = unesc(tag.substr(q0 + 1, q1 - q0 - 1));
            p = q1 + 1;
        }
        st.back()->kids.push_back(std::move(nd));
        if (!selfClose) st.push_back(&st.back()->kids.back());
    }
    return true;
}
}  // namespace

std::string readMusicXml(const std::string& xml, std::vector<XmlTrack>& out, double* bpm, int* tsN, int* tsD, int* fifths) {
    out.clear();
    XNode root;
    std::string err;
    if (!parseXml(xml, root, err)) return "XML illisible : " + err;
    const XNode* sp = root.child("score-partwise");
    if (!sp) return root.child("score-timewise") ? "format « timewise » non pris en charge (exportez en « partwise »)" : "ce n'est pas un fichier MusicXML";
    std::map<std::string, std::string> names;
    if (const XNode* pl = sp->child("part-list"))
        for (auto& k : pl->kids)
            if (k.name == "score-part") names[k.attr.count("id") ? k.attr.at("id") : ""] = k.val("part-name");
    for (auto& part : sp->kids) {
        if (part.name != "part") continue;
        XmlTrack T;
        std::string id = part.attr.count("id") ? part.attr.at("id") : "";
        T.name = names.count(id) && !names[id].empty() ? names[id] : "Partie " + std::to_string(out.size() + 1);
        double divs = 1, pos = 0, lastStart = 0, measureStart = 0;
        std::map<int, size_t> open;   // hauteur → note liée en cours (index)
        for (auto& ms : part.kids) {
            if (ms.name != "measure") continue;
            measureStart = pos;
            double maxPos = pos;
            for (auto& e : ms.kids) {
                if (e.name == "attributes") {
                    if (const XNode* d = e.child("divisions")) divs = std::max(1.0, std::atof(d->text.c_str()));
                    if (const XNode* t = e.child("time")) {
                        if (tsN) *tsN = std::atoi(t->val("beats", "4").c_str());
                        if (tsD) *tsD = std::atoi(t->val("beat-type", "4").c_str());
                    }
                    if (const XNode* k = e.child("key"))
                        if (fifths) *fifths = std::atoi(k->val("fifths", "0").c_str());
                } else if (e.name == "direction" || e.name == "sound") {
                    const XNode* snd = e.name == "sound" ? &e : e.child("sound");
                    if (snd && snd->attr.count("tempo") && bpm) *bpm = std::atof(snd->attr.at("tempo").c_str());
                } else if (e.name == "backup") {
                    pos -= std::atof(e.val("duration", "0").c_str()) / divs;
                    pos = std::max(pos, measureStart);
                } else if (e.name == "forward") {
                    pos += std::atof(e.val("duration", "0").c_str()) / divs;
                } else if (e.name == "note") {
                    if (e.child("grace")) continue;
                    double d = std::atof(e.val("duration", "0").c_str()) / divs;
                    bool chord = e.child("chord") != nullptr;
                    double st0 = chord ? lastStart : pos;
                    if (const XNode* p = e.child("pitch")) {
                        static const int pc[7] = {0, 2, 4, 5, 7, 9, 11};
                        std::string stp = p->val("step", "C");
                        int si = std::string("CDEFGAB").find(stp.empty() ? 'C' : stp[0]);
                        if (si < 0) si = 0;
                        int m = 12 * (std::atoi(p->val("octave", "4").c_str()) + 1) + pc[si] + int(std::lround(std::atof(p->val("alter", "0").c_str())));
                        bool tieStop = false, tieStart = false;
                        for (auto& k : e.kids)
                            if (k.name == "tie") {
                                std::string ty = k.attr.count("type") ? k.attr.at("type") : "";
                                tieStop = tieStop || ty == "stop";
                                tieStart = tieStart || ty == "start";
                            }
                        if (tieStop && open.count(m)) {
                            T.notes[open[m]].d = st0 + d - T.notes[open[m]].t;
                            if (!tieStart) open.erase(m);
                        } else {
                            Note n;
                            n.t = st0;
                            n.d = std::max(0.05, d);
                            n.m = std::clamp(m, 0, 127);
                            n.v = 92;
                            T.notes.push_back(n);
                            if (tieStart) open[m] = T.notes.size() - 1;
                        }
                    }
                    if (!chord) { lastStart = pos; pos += d; }
                }
                maxPos = std::max(maxPos, pos);
            }
            pos = maxPos;
        }
        if (!T.notes.empty()) out.push_back(std::move(T));
    }
    return out.empty() ? "aucune note trouvée" : "";
}

// ======================================================================== capture du dessin → SVG / PNG
namespace {
struct Tri { ImVec2 p[3]; ImU32 c; };
struct Glyph { const ImFontConfig* cfg; unsigned cp; float px; ImVec2 q0, q1; ImU32 c; };
struct Sheet { std::vector<Tri> tris; std::vector<Glyph> glyphs; float w = 0, h = 0; };

FT_Library ftLib() {
    static FT_Library lib = nullptr;
    if (!lib) FT_Init_FreeType(&lib);
    return lib;
}
FT_Face faceOf(const ImFontConfig* cfg) {
    static std::map<const void*, FT_Face> cache;
    auto it = cache.find(cfg->FontData);
    if (it != cache.end()) return it->second;
    FT_Face f = nullptr;
    if (FT_New_Memory_Face(ftLib(), static_cast<const FT_Byte*>(cfg->FontData), FT_Long(cfg->FontDataSize), FT_Long(cfg->FontNo), &f) != 0) f = nullptr;
    if (f) FT_Select_Charmap(f, FT_ENCODING_UNICODE);
    cache[cfg->FontData] = f;
    return f;
}
bool setSize(FT_Face f, float px) {
    FT_Size_RequestRec req{};
    req.type = FT_SIZE_REQUEST_TYPE_REAL_DIM;   // comme imgui_freetype : hauteur = ascendant + descendant
    req.height = FT_Long(std::lround(px * 64));
    return FT_Request_Size(f, &req) == 0;
}

// titre, noms des pistes, partitions empilées : dessin dans une liste hors écran, puis capture
Sheet capture(const Project& P, const std::vector<Part>& parts, const ImageOpt& o, const std::string& title) {
    Sheet S;
    ImDrawList dl(ImGui::GetDrawListSharedData());
    dl._ResetForNewFrame();
    dl.Flags = ImDrawListFlags_AllowVtxOffset;   // sans anticrénelage : triangles pleins (lissés à l'export)
    dl.PushTextureID(ImGui::GetIO().Fonts->TexID);
    dl.PushClipRect(ImVec2(-1e6f, -1e6f), ImVec2(1e6f, 1e6f));
    const float W = o.width, margin = 36, sp = 8;
    const ImU32 ink = IM_COL32(29, 26, 36, 255);
    float y = margin;
    if (o.title) {
        ImFont* tf = theme().f.title;
        float ts = 30;
        ImVec2 sz = tf->CalcTextSizeA(ts, FLT_MAX, 0, title.c_str());
        dl.AddText(tf, ts, ImVec2(std::round((W - sz.x) / 2), y), ink, title.c_str());
        y += sz.y + 4;
        ImFont* sf = theme().f.small;
        const ImU32 sc = IM_COL32(70, 66, 80, 255);
        // noire : tête Bravura (U+E0A4, interligne 4 px) et hampe
        const float hs = 4 * 4 * 4.024f, hy = y + 11;
        dl.AddText(theme().f.music, hs, ImVec2(margin, hy - hs * 0.5f), sc, "\xEE\x82\xA4");
        dl.AddRectFilled(ImVec2(margin + 4.4f, hy - 13), ImVec2(margin + 5.2f, hy - 0.5f), sc);
        std::string sub = "= " + std::to_string(int(std::lround(P.bpm)));
        dl.AddText(sf, 14, ImVec2(margin + 14, y), sc, sub.c_str());
        y += 26;
    }
    for (size_t i = 0; i < parts.size(); ++i) {
        if (parts.size() > 1 || !o.title) {
            ImFont* bf = theme().f.bold;
            dl.AddText(bf, 14, ImVec2(margin, y), IM_COL32(60, 56, 70, 255), parts[i].name.c_str());
            y += 22;
        }
        nota::DrawOpt d;
        d.sp = sp;
        d.maxW = W - 2 * margin;
        d.paper = true;
        d.ink = ink;
        ImVec2 sz = nota::draw(&dl, ImVec2(margin, y), parts[i].sc, d);
        y += sz.y + 18;
    }
    S.w = W;
    S.h = std::ceil(y + margin - 18);
    // glyphes de l'atlas : coordonnées de texture → (police, caractère)
    std::map<std::pair<float, float>, std::pair<const ImFont*, const ImFontGlyph*>> uv;
    for (ImFont* f : ImGui::GetIO().Fonts->Fonts)
        for (auto& g : f->Glyphs)
            if (g.Visible) uv[{g.U0, g.V0}] = {f, &g};
    const ImVec2 white = ImGui::GetIO().Fonts->TexUvWhitePixel;
    for (auto& cmd : dl.CmdBuffer) {
        for (unsigned i = cmd.IdxOffset; i + 2 < cmd.IdxOffset + cmd.ElemCount; i += 3) {
            const ImDrawVert* v[3];
            for (int k = 0; k < 3; ++k) v[k] = &dl.VtxBuffer[int(cmd.VtxOffset + dl.IdxBuffer[int(i) + k])];
            bool tex = !(v[0]->uv.x == white.x && v[0]->uv.y == white.y) || !(v[1]->uv.x == white.x && v[1]->uv.y == white.y);
            if (!tex) {
                if ((v[0]->col >> 24) == 0) continue;
                S.tris.push_back({{v[0]->pos, v[1]->pos, v[2]->pos}, v[0]->col});
                continue;
            }
            // caractère : quadrilatère (4 sommets, 6 indices) — haut gauche = v0, bas droit = v2
            ImVec2 uv0(std::min({v[0]->uv.x, v[1]->uv.x, v[2]->uv.x}), std::min({v[0]->uv.y, v[1]->uv.y, v[2]->uv.y}));
            auto it = uv.find({uv0.x, uv0.y});
            if (it != uv.end()) {
                const ImFont* f = it->second.first;
                const ImFontGlyph* g = it->second.second;
                ImVec2 q0(std::min({v[0]->pos.x, v[1]->pos.x, v[2]->pos.x}), std::min({v[0]->pos.y, v[1]->pos.y, v[2]->pos.y}));
                ImVec2 q1(std::max({v[0]->pos.x, v[1]->pos.x, v[2]->pos.x}), std::max({v[0]->pos.y, v[1]->pos.y, v[2]->pos.y}));
                float r = (g->Y1 - g->Y0) > 0.01f ? (q1.y - q0.y) / (g->Y1 - g->Y0) : 1.f;
                const ImFontConfig* src = nullptr;
                for (int c = 0; c < f->ConfigDataCount && !src; ++c) {
                    FT_Face face = faceOf(&f->ConfigData[c]);
                    if (face && FT_Get_Char_Index(face, g->Codepoint)) src = &f->ConfigData[c];
                }
                if (src) S.glyphs.push_back({src, g->Codepoint, src->SizePixels * r, q0, q1, v[0]->col});
            }
            i += 3;   // second triangle du quadrilatère
        }
    }
    return S;
}

std::string hexCol(ImU32 c) {
    char b[8];
    std::snprintf(b, sizeof b, "#%02x%02x%02x", unsigned(c & 0xff), unsigned((c >> 8) & 0xff), unsigned((c >> 16) & 0xff));
    return b;
}
std::string fmt(float v) {
    char b[24];
    std::snprintf(b, sizeof b, "%.2f", double(v));
    std::string s = b;
    while (!s.empty() && s.back() == '0') s.pop_back();
    if (!s.empty() && s.back() == '.') s.pop_back();
    return s == "-0" ? "0" : s;
}

struct OutlineCtx { std::string* d; float ox, oy; };
int olMove(const FT_Vector* p, void* u) {
    auto* c = static_cast<OutlineCtx*>(u);
    *c->d += "M" + fmt(c->ox + p->x / 64.f) + " " + fmt(c->oy - p->y / 64.f);
    return 0;
}
int olLine(const FT_Vector* p, void* u) {
    auto* c = static_cast<OutlineCtx*>(u);
    *c->d += "L" + fmt(c->ox + p->x / 64.f) + " " + fmt(c->oy - p->y / 64.f);
    return 0;
}
int olConic(const FT_Vector* a, const FT_Vector* p, void* u) {
    auto* c = static_cast<OutlineCtx*>(u);
    *c->d += "Q" + fmt(c->ox + a->x / 64.f) + " " + fmt(c->oy - a->y / 64.f) + " " + fmt(c->ox + p->x / 64.f) + " " + fmt(c->oy - p->y / 64.f);
    return 0;
}
int olCubic(const FT_Vector* a, const FT_Vector* b, const FT_Vector* p, void* u) {
    auto* c = static_cast<OutlineCtx*>(u);
    *c->d += "C" + fmt(c->ox + a->x / 64.f) + " " + fmt(c->oy - a->y / 64.f) + " " + fmt(c->ox + b->x / 64.f) + " " + fmt(c->oy - b->y / 64.f) + " " +
             fmt(c->ox + p->x / 64.f) + " " + fmt(c->oy - p->y / 64.f);
    return 0;
}

// position du point d'origine du caractère : le quadrilatère de l'atlas commence au coin haut gauche de son image
bool glyphOrigin(const Glyph& g, float scale, FT_Face& face, float& ox, float& oy) {
    face = faceOf(g.cfg);
    if (!face || !setSize(face, g.px * scale)) return false;
    if (FT_Load_Char(face, g.cp, FT_LOAD_NO_HINTING | FT_LOAD_NO_BITMAP) != 0) return false;
    FT_BBox bb;
    FT_Outline_Get_CBox(&face->glyph->outline, &bb);
    // image de l'atlas = boîte du contour arrondie au pixel : coin haut gauche = (floor(xMin), ceil(yMax))
    ox = g.q0.x * scale - std::floor(bb.xMin / 64.f);
    oy = g.q0.y * scale + std::ceil(bb.yMax / 64.f);
    return true;
}
}  // namespace

std::string svg(const Project& P, const std::vector<Part>& parts, const ImageOpt& o, const std::string& title) {
    Sheet S = capture(P, parts, o, title);
    std::string x = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"" + fmt(S.w) + "\" height=\"" +
                    fmt(S.h) + "\" viewBox=\"0 0 " + fmt(S.w) + " " + fmt(S.h) + "\">\n";
    x += "<title>" + xmlEsc(title) + "</title>\n";
    if (o.bg != 2) x += "<rect width=\"100%\" height=\"100%\" fill=\"" + std::string(o.bg == 0 ? "#fbf7ec" : "#ffffff") + "\"/>\n";
    // formes : triangles de même couleur réunis, orientés dans le même sens (règle « nonzero » sans trous)
    std::map<ImU32, std::string> byCol;
    std::vector<ImU32> order;
    for (auto& t : S.tris) {
        ImVec2 a = t.p[0], b = t.p[1], c = t.p[2];
        float cr = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
        if (std::fabs(cr) < 1e-4f) continue;
        if (cr < 0) std::swap(b, c);
        if (!byCol.count(t.c)) order.push_back(t.c);
        byCol[t.c] += "M" + fmt(a.x) + " " + fmt(a.y) + "L" + fmt(b.x) + " " + fmt(b.y) + "L" + fmt(c.x) + " " + fmt(c.y) + "Z";
    }
    auto attrs = [&](ImU32 c) {
        std::string s = " fill=\"" + hexCol(c) + "\"";
        unsigned a = c >> 24;
        if (a < 255) s += " fill-opacity=\"" + fmt(a / 255.f) + "\"";
        return s;
    };
    for (ImU32 c : order) x += "<path" + attrs(c) + " d=\"" + byCol[c] + "\"/>\n";
    // caractères : contours FreeType
    FT_Outline_Funcs fn{olMove, olLine, olConic, olCubic, 0, 0};
    for (auto& g : S.glyphs) {
        FT_Face face;
        float ox, oy;
        if (!glyphOrigin(g, 1.f, face, ox, oy)) continue;
        std::string d;
        OutlineCtx ctx{&d, ox, oy};
        FT_Outline_Decompose(&face->glyph->outline, &fn, &ctx);
        if (!d.empty()) x += "<path" + attrs(g.c) + " d=\"" + d + "Z\"/>\n";
    }
    x += "</svg>\n";
    return x;
}

std::string png(const Project& P, const std::vector<Part>& parts, const ImageOpt& o, const std::string& title) {
    Sheet S = capture(P, parts, o, title);
    const float k = float(std::clamp(o.scale, 1, 4));
    const int W = int(std::ceil(S.w * k)), H = int(std::ceil(S.h * k));
    if (W <= 0 || H <= 0 || double(W) * H > 120e6) return {};
    std::vector<float> px(size_t(W) * H * 4, 0.f);   // RVBA prémultiplié
    if (o.bg != 2) {
        float r = o.bg == 0 ? 0xfb / 255.f : 1, g = o.bg == 0 ? 0xf7 / 255.f : 1, b = o.bg == 0 ? 0xec / 255.f : 1;
        for (size_t i = 0; i < px.size(); i += 4) { px[i] = r; px[i + 1] = g; px[i + 2] = b; px[i + 3] = 1; }
    }
    auto blend = [&](int x, int y, ImU32 c, float cov) {
        if (x < 0 || y < 0 || x >= W || y >= H || cov <= 0) return;
        float a = cov * float(c >> 24) / 255.f;
        float* d = &px[(size_t(y) * W + x) * 4];
        d[0] = float(c & 0xff) / 255.f * a + d[0] * (1 - a);
        d[1] = float((c >> 8) & 0xff) / 255.f * a + d[1] * (1 - a);
        d[2] = float((c >> 16) & 0xff) / 255.f * a + d[2] * (1 - a);
        d[3] = a + d[3] * (1 - a);
    };
    // triangles : couverture par sur-échantillonnage 4 × 4 (bords lisses) ; les triangles d'une même forme se touchent,
    // la couverture est donc cumulée par couleur sur un calque, puis fondue en une fois
    std::map<ImU32, std::vector<const Tri*>> byCol;
    for (auto& t : S.tris) byCol[t.c].push_back(&t);
    std::vector<float> cov(size_t(W) * H);
    for (auto& [c, list] : byCol) {
        std::fill(cov.begin(), cov.end(), 0.f);
        int bx0 = W, by0 = H, bx1 = 0, by1 = 0;
        for (const Tri* t : list) {
            ImVec2 a(t->p[0].x * k, t->p[0].y * k), b(t->p[1].x * k, t->p[1].y * k), cc(t->p[2].x * k, t->p[2].y * k);
            float area = (b.x - a.x) * (cc.y - a.y) - (b.y - a.y) * (cc.x - a.x);
            if (std::fabs(area) < 1e-6f) continue;
            int x0 = std::max(0, int(std::floor(std::min({a.x, b.x, cc.x})))), x1 = std::min(W - 1, int(std::ceil(std::max({a.x, b.x, cc.x}))));
            int y0 = std::max(0, int(std::floor(std::min({a.y, b.y, cc.y})))), y1 = std::min(H - 1, int(std::ceil(std::max({a.y, b.y, cc.y}))));
            bx0 = std::min(bx0, x0); by0 = std::min(by0, y0); bx1 = std::max(bx1, x1); by1 = std::max(by1, y1);
            auto e = [&](ImVec2 p, ImVec2 q, float x, float y) { return ((q.x - p.x) * (y - p.y) - (q.y - p.y) * (x - p.x)) * (area > 0 ? 1.f : -1.f); };
            for (int y = y0; y <= y1; ++y)
                for (int x = x0; x <= x1; ++x) {
                    int n = 0;
                    for (int sy = 0; sy < 4; ++sy)
                        for (int sx = 0; sx < 4; ++sx) {
                            float fx = x + (sx + 0.5f) / 4, fy = y + (sy + 0.5f) / 4;
                            if (e(a, b, fx, fy) >= 0 && e(b, cc, fx, fy) >= 0 && e(cc, a, fx, fy) >= 0) ++n;
                        }
                    if (n) { float& v = cov[size_t(y) * W + x]; v = std::min(1.f, v + n / 16.f); }
                }
        }
        for (int y = by0; y <= by1 && y < H; ++y)
            for (int x = bx0; x <= bx1 && x < W; ++x) blend(x, y, c, cov[size_t(y) * W + x]);
    }
    // caractères : rendu FreeType lissé à la taille finale
    for (auto& g : S.glyphs) {
        FT_Face face;
        float ox, oy;
        if (!glyphOrigin(g, k, face, ox, oy)) continue;
        if (FT_Render_Glyph(face->glyph, FT_RENDER_MODE_NORMAL) != 0) continue;
        const FT_Bitmap& bm = face->glyph->bitmap;
        int gx = int(std::lround(ox)) + face->glyph->bitmap_left, gy = int(std::lround(oy)) - face->glyph->bitmap_top;
        for (unsigned yy = 0; yy < bm.rows; ++yy)
            for (unsigned xx = 0; xx < bm.width; ++xx) blend(gx + int(xx), gy + int(yy), g.c, bm.buffer[yy * unsigned(bm.pitch) + xx] / 255.f);
    }
    std::vector<unsigned char> rgba(size_t(W) * H * 4);
    for (size_t i = 0; i < size_t(W) * H; ++i) {
        float a = px[i * 4 + 3];
        for (int c = 0; c < 3; ++c) rgba[i * 4 + size_t(c)] = (unsigned char)std::lround(std::clamp(a > 0 ? px[i * 4 + size_t(c)] / a : 0.f, 0.f, 1.f) * 255);
        rgba[i * 4 + 3] = (unsigned char)std::lround(std::clamp(a, 0.f, 1.f) * 255);
    }
    size_t len = 0;
    void* mem = tdefl_write_image_to_png_file_in_memory_ex(rgba.data(), W, H, 4, &len, 6, 0);
    std::string out;
    if (mem) { out.assign(static_cast<const char*>(mem), len); mz_free(mem); }
    return out;
}


// ======================================================================== éditeur : mesures, nouvelle partition
void barOp(App& a, const std::string& regionId, int bar, BarOp op) {
    static const char* labels[] = {"Insérer une mesure avant", "Insérer une mesure après", "Dupliquer la mesure", "Vider la mesure", "Supprimer la mesure"};
    const double bb = a.doc.P.barBeats();
    a.doc.edit(labels[int(op)], [&](Project& Q) {
        Region* r = Q.region(regionId);
        if (!r) return;
        const bool llFollows = !r->loop || std::fabs(r->ll - r->len) < 1e-6 || r->ll <= 0;
        const double b0 = bar * bb, b1 = b0 + bb;
        std::vector<Note> out;
        switch (op) {
            case BarOp::InsertBefore:
            case BarOp::InsertAfter: {
                const double at = op == BarOp::InsertBefore ? b0 : b1;
                for (auto n : r->notes) { if (n.t >= at - 1e-9) n.t += bb; out.push_back(n); }
                r->len += bb;
                break;
            }
            case BarOp::Duplicate:
                for (auto n : r->notes) {
                    if (n.t >= b1 - 1e-9) n.t += bb;
                    out.push_back(n);
                }
                for (auto& n : r->notes)
                    if (n.t >= b0 - 1e-9 && n.t < b1 - 1e-9) { Note c = n; c.t += bb; out.push_back(c); }
                r->len += bb;
                break;
            case BarOp::Clear:
                for (auto& n : r->notes)
                    if (n.t < b0 - 1e-9 || n.t >= b1 - 1e-9) out.push_back(n);
                break;
            case BarOp::Delete:
                if (r->len <= bb + 1e-9) {   // dernière mesure : on la vide seulement
                    for (auto& n : r->notes) if (n.t >= b1 - 1e-9) out.push_back(n);
                    break;
                }
                for (auto n : r->notes) {
                    if (n.t >= b0 - 1e-9 && n.t < b1 - 1e-9) continue;
                    if (n.t >= b1 - 1e-9) n.t -= bb;
                    out.push_back(n);
                }
                r->len -= bb;
                break;
        }
        std::sort(out.begin(), out.end(), [](const Note& x, const Note& y) { return x.t < y.t || (x.t == y.t && x.m < y.m); });
        r->notes = out;
        if (llFollows) r->ll = r->len;
    });
}

namespace {
struct NewScore {
    bool open = false;
    int clef = 0, ts = 0, ks = 7, bars = 8, inst = 0;
    char title[80] = "Nouvelle partition";
};
NewScore gN;
}  // namespace

void newScoreDialog(App& a) {
    if (!gN.open) return;
    const float s = theme().scale;
    beginImportModal("Nouvelle partition###sxnew", &gN.open, ImVec2(460, 330));
    static const char* clefs[] = {"Clé de sol", "Clé de fa"};
    static const char* tss[] = {"4/4", "3/4", "2/4", "6/8", "2/2", "5/4", "7/8", "12/8"};
    static const int tsN[] = {4, 3, 2, 6, 2, 5, 7, 12}, tsD[] = {4, 4, 4, 8, 2, 4, 8, 8};
    static const char* ksl[] = {"7 ♭ (Do♭ / la♭ m)", "6 ♭ (Sol♭ / mi♭ m)", "5 ♭ (Ré♭ / si♭ m)", "4 ♭ (La♭ / fa m)", "3 ♭ (Mi♭ / do m)", "2 ♭ (Si♭ / sol m)", "1 ♭ (Fa / ré m)",
                                "Aucune (Do / la m)", "1 ♯ (Sol / mi m)", "2 ♯ (Ré / si m)", "3 ♯ (La / fa♯ m)", "4 ♯ (Mi / do♯ m)", "5 ♯ (Si / sol♯ m)", "6 ♯ (Fa♯ / ré♯ m)", "7 ♯ (Do♯ / la♯ m)"};
    static const char* insts[] = {"Piano", "Flûte", "Violon", "Violoncelle", "Contrebasse", "Saxophone", "Trompette", "Guitare folk", "Chœur"};
    static const char* instIds[] = {"grand", "flute", "violin", "cello", "cbass", "sax", "trumpet", "folk", "choir"};
    const float w = 240 * s;
    ImGui::SetNextItemWidth(w);
    ImGui::InputText("Titre", gN.title, sizeof gN.title);
    ImGui::SetNextItemWidth(w);
    ImGui::Combo("Instrument", &gN.inst, insts, IM_ARRAYSIZE(insts));
    ImGui::SetNextItemWidth(w);
    ImGui::Combo("Clé", &gN.clef, clefs, 2);
    ImGui::SetNextItemWidth(w);
    ImGui::Combo("Chiffrage", &gN.ts, tss, IM_ARRAYSIZE(tss));
    ImGui::SetNextItemWidth(w);
    ImGui::Combo("Armure", &gN.ks, ksl, IM_ARRAYSIZE(ksl));
    ImGui::SetNextItemWidth(w);
    ImGui::SliderInt("Mesures", &gN.bars, 1, 64);
    ImGui::Spacing();
    bool empty = true;
    for (auto& t : a.doc.P.tracks) empty = empty && t.regions.empty();
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    ImGui::TextWrapped("%s", empty ? "Le projet est vide : son chiffrage et sa tonalité prendront ceux de la partition."
                                   : "Une nouvelle piste est ajoutée à la tête de lecture ; le chiffrage et la tonalité du projet restent inchangés.");
    ImGui::PopStyleColor();
    ImGui::Spacing();
    if (skeuo::glossButton("nsgo", ICON_PLUS "  Créer", true, ImVec2(160 * s, 30 * s))) {
        Project& P = a.doc.P;
        std::string tid = newId('t'), rid = newId('r');
        const double at = empty ? 0 : std::floor(audio().position() / P.barBeats() + 1e-6) * P.barBeats();
        a.doc.edit("Nouvelle partition", [&](Project& Q) {
            if (empty) {
                Q.tsNum = tsN[gN.ts];
                Q.tsDen = tsD[gN.ts];
                static const int majRoot[15] = {11, 6, 1, 8, 3, 10, 5, 0, 7, 2, 9, 4, 11, 6, 1};
                Q.keyRoot = majRoot[gN.ks];
                Q.keyMode = "maj";
                if (Q.name.empty() || Q.name == "Sans titre") Q.name = gN.title;
            }
            Track t;
            t.id = tid;
            t.inst = gN.clef == 1 && gN.inst == 0 ? "grand" : instIds[gN.inst];
            t.kind = "inst";
            t.name = gN.title;
            Region r;
            r.id = rid;
            r.name = gN.title;
            r.s = at;
            r.len = r.ll = gN.bars * Q.barBeats();
            t.regions.push_back(r);
            Q.tracks.push_back(t);
        });
        a.doc.selTrack = tid;
        a.doc.selRegion = rid;
        a.ed.scoreLastPitch = gN.clef == 1 ? 48 : 67;
        a.panels.show(P_Score);
        gN.open = false;
        a.notify("Partition créée : choisissez une valeur et cliquez sur la portée pour écrire.");
    }
    ImGui::SameLine();
    if (skeuo::glossButton("nsno", "Annuler", false, ImVec2(110 * s, 30 * s))) gN.open = false;
    ImGui::End();
}

void scoreMenu(App& a, const std::string& regionId, double caret) {
    const float s = theme().scale;
    const char* lab = ICON_SCORE "  Partition  " ICON_CHEVRON_DOWN;
    if (skeuo::glossButton("scmenu", lab, false, ImVec2(labelSize(lab).x + 26 * s, ImGui::GetFrameHeight()), false, "Nouvelle partition, mesures, export"))
        ImGui::OpenPopup("##scmenu");
    if (!ImGui::BeginPopup("##scmenu")) return;
    if (ImGui::MenuItem("Nouvelle partition…")) gN.open = true;
    ImGui::Separator();
    Region* r = regionId.empty() ? nullptr : a.doc.P.region(regionId);
    const double bb = a.doc.P.barBeats();
    const int bar = std::max(0, int(std::floor(std::max(0.0, caret) / bb + 1e-9)));
    const int nb = r ? std::max(1, int(std::ceil(r->len / bb - 1e-9))) : 0;
    char h[64];
    std::snprintf(h, sizeof h, r ? "Mesure %d sur %d (curseur)" : "Mesures", std::min(bar, nb - 1) + 1, nb);
    ImGui::TextDisabled("%s", h);
    ImGui::BeginDisabled(!r);
    const int b = std::min(bar, std::max(0, nb - 1));
    if (ImGui::MenuItem("Insérer une mesure avant")) barOp(a, regionId, b, BarOp::InsertBefore);
    if (ImGui::MenuItem("Insérer une mesure après")) barOp(a, regionId, b, BarOp::InsertAfter);
    if (ImGui::MenuItem("Dupliquer la mesure")) barOp(a, regionId, b, BarOp::Duplicate);
    if (ImGui::MenuItem("Vider la mesure")) barOp(a, regionId, b, BarOp::Clear);
    if (ImGui::MenuItem("Supprimer la mesure", nullptr, false, nb > 1)) barOp(a, regionId, b, BarOp::Delete);
    ImGui::EndDisabled();
    ImGui::Separator();
    if (ImGui::MenuItem("Exporter les partitions (SVG, PNG, MusicXML)…")) openDialog(a);
    if (ImGui::MenuItem("Importer une partition MusicXML…")) {
        std::string f = openFileDialogOf("Importer une partition MusicXML", "musicxml");
        if (!f.empty()) importMusicXmlFile(a, f);
    }
    ImGui::EndPopup();
}

// ======================================================================== fenêtre « Exporter les partitions »
namespace {
struct DlgState {
    bool open = false;
    int fmt = 0;       // 0 SVG, 1 PNG, 2 MusicXML
    int scope = 1;     // 0 région, 1 piste, 2 chaque piste (.zip), 3 toutes dans un fichier
    int width = 1;     // 700, 900, 1200, 1600
    ImageOpt img;
    std::set<std::string> off;   // pistes décochées
};
DlgState gD;
int gFocusScore = 0;   // banc d'essai : afficher l'onglet Partition après le démarrage
const float kWidths[] = {700, 900, 1200, 1600};

std::string safeName(std::string s) {
    for (auto& c : s)
        if (c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|') c = '-';
    return s.empty() ? "partition" : s;
}

struct Item { std::string name; std::vector<Part> parts; };
std::vector<Item> plan(App& a) {
    Project& P = a.doc.P;
    std::vector<Item> items;
    Track* st = P.track(a.doc.selTrack);
    Track* rt = nullptr;
    Region* r = a.doc.selRegion.empty() ? nullptr : P.region(a.doc.selRegion, &rt);
    if (gD.scope == 0 && r && rt && hasScore(P, *rt) && !regionNotes(P, *r).empty()) {
        items.push_back({r->name.empty() ? rt->name : r->name, {{rt->name, trackScore(P, *rt, r)}}});
    } else if (gD.scope == 1 && st && hasScore(P, *st)) {
        items.push_back({st->name, {{st->name, trackScore(P, *st)}}});
    } else if (gD.scope >= 2) {
        Item all{P.name, {}};
        for (auto& t : P.tracks) {
            if (!hasScore(P, t) || gD.off.count(t.id)) continue;
            Part p{t.name, trackScore(P, t)};
            if (gD.scope == 2) items.push_back({t.name, {p}});
            else all.parts.push_back(p);
        }
        if (gD.scope == 3 && !all.parts.empty()) items.push_back(all);
    }
    return items;
}

std::string render(App& a, const Item& it) {
    gD.img.width = kWidths[std::clamp(gD.width, 0, 3)];
    if (gD.fmt == 2) return musicXml(a.doc.P, it.parts, it.name);
    return gD.fmt == 0 ? svg(a.doc.P, it.parts, gD.img, it.name) : png(a.doc.P, it.parts, gD.img, it.name);
}
const char* extOf() { return gD.fmt == 0 ? "svg" : gD.fmt == 1 ? "png" : "musicxml"; }

void doExport(App& a) {
    auto items = plan(a);
    if (items.empty()) { a.notify("Rien à exporter : sélectionnez une région ou une piste avec des notes."); return; }
    if (gD.scope == 2 && items.size() > 1) {
        std::string f = saveFileDialogOf("Exporter les partitions (archive)", safeName(a.doc.P.name) + "-partitions.zip", "zip");
        if (f.empty()) return;
        mz_zip_archive z{};
        if (!mz_zip_writer_init_heap(&z, 0, 0)) { a.notify("Archive impossible."); return; }
        std::set<std::string> used;
        for (auto& it : items) {
            std::string n = safeName(it.name), base = n;
            for (int k = 2; used.count(n); ++k) n = base + "-" + std::to_string(k);
            used.insert(n);
            std::string data = render(a, it), fn = n + "." + extOf();
            mz_zip_writer_add_mem(&z, fn.c_str(), data.data(), data.size(), MZ_DEFAULT_COMPRESSION);
        }
        void* buf = nullptr;
        size_t len = 0;
        mz_zip_writer_finalize_heap_archive(&z, &buf, &len);
        bool ok = buf && writeFile(f, std::string(static_cast<const char*>(buf), len));
        mz_zip_writer_end(&z);
        a.notify(ok ? std::to_string(items.size()) + " partitions exportées dans l'archive." : "Écriture impossible.");
        return;
    }
    const Item& it = items[0];
    std::string f = saveFileDialogOf("Exporter la partition", safeName(it.name) + "." + extOf(), extOf());
    if (f.empty()) return;
    std::string data = render(a, it);
    a.notify(!data.empty() && writeFile(f, data) ? "Partition exportée : " + f.substr(f.find_last_of("/\\") + 1) : "Export impossible.");
}
}  // namespace

void openDialog(App& a) {
    gD.open = true;
    Project& P = a.doc.P;
    Track* rt = nullptr;
    Region* r = a.doc.selRegion.empty() ? nullptr : P.region(a.doc.selRegion, &rt);
    Track* st = P.track(a.doc.selTrack);
    gD.scope = r && rt && hasScore(P, *rt) ? 0 : st && hasScore(P, *st) ? 1 : 3;
}

void dialog(App& a) {
    if (gFocusScore > 0 && --gFocusScore == 0) a.panels.show(P_Score);
    if (!gD.open) return;
    const float s = theme().scale;
    Project& P = a.doc.P;
    beginImportModal("Exporter les partitions###sxdlg", &gD.open, ImVec2(920, 660));
    ImGui::BeginChild("##opts", ImVec2(310 * s, -44 * s));
    ImGui::SeparatorText("Format");
    static const char* fm[] = {"SVG", "PNG", "MusicXML"};
    skeuo::segmented("sxfmt", fm, 3, &gD.fmt);
    ImGui::PushFont(theme().f.small);
    ImGui::TextDisabled("%s", gD.fmt == 0 ? "Vectoriel : net à toutes les tailles, idéal pour imprimer." : gD.fmt == 1 ? "Image : pour partager ou insérer dans un document." : "Pour MuseScore, Sibelius, Finale, Dorico…");
    ImGui::PopFont();
    ImGui::SeparatorText("Contenu");
    Track* rt = nullptr;
    Region* r = a.doc.selRegion.empty() ? nullptr : P.region(a.doc.selRegion, &rt);
    Track* st = P.track(a.doc.selTrack);
    int nScore = 0;
    for (auto& t : P.tracks) nScore += hasScore(P, t);
    const bool okR = r && rt && hasScore(P, *rt) && !regionNotes(P, *r).empty(), okT = st && hasScore(P, *st);
    struct Opt { const char* title; std::string sub; bool ok; };
    Opt opts[] = {{"Région sélectionnée", okR ? (r->name.empty() ? rt->name : r->name) : "sélectionnez une région avec des notes", okR},
                  {"Piste sélectionnée", okT ? st->name + " — toutes ses régions" : "sélectionnez une piste instrumentale", okT},
                  {"Chaque piste", "un fichier par piste, réunis dans une archive .zip", nScore > 0},
                  {"Toutes les pistes dans un seul fichier", "les partitions empilées, avec le nom de chaque piste", nScore > 0}};
    for (int i = 0; i < 4; ++i) {
        ImGui::BeginDisabled(!opts[i].ok);
        if (ImGui::RadioButton(opts[i].title, gD.scope == i)) gD.scope = i;
        ImGui::EndDisabled();
        ImGui::Indent(24 * s);
        ImGui::PushFont(theme().f.small);
        ImGui::TextDisabled("%s", opts[i].sub.c_str());
        ImGui::PopFont();
        ImGui::Unindent(24 * s);
    }
    if (gD.scope >= 2) {
        ImGui::SeparatorText("Pistes incluses");
        for (auto& t : P.tracks) {
            if (!hasScore(P, t)) continue;
            bool on = !gD.off.count(t.id);
            if (ImGui::Checkbox((t.name + "##" + t.id).c_str(), &on)) { if (on) gD.off.erase(t.id); else gD.off.insert(t.id); }
        }
        if (int(P.tracks.size()) > nScore) {
            ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
            ImGui::TextWrapped("%d piste(s) de batterie, audio ou sans notes : pas de partition.", int(P.tracks.size()) - nScore);
            ImGui::PopStyleColor();
        }
    }
    if (gD.fmt != 2) {
        ImGui::SeparatorText("Mise en page");
        static const char* wl[] = {"Étroite (700)", "Standard (900)", "Large (1200)", "Très large (1600)"};
        ImGui::SetNextItemWidth(200 * s);
        ImGui::Combo("Largeur", &gD.width, wl, 4);
        static const char* bl[] = {"Papier crème", "Blanc", "Transparent"};
        ImGui::SetNextItemWidth(200 * s);
        ImGui::Combo("Fond", &gD.img.bg, bl, 3);
        if (gD.fmt == 1) {
            static const char* sl[] = {"×1 (écran)", "×2 (net)", "×3 (impression)", "×4 (grande affiche)"};
            int si = gD.img.scale - 1;
            ImGui::SetNextItemWidth(200 * s);
            if (ImGui::Combo("Résolution", &si, sl, 4)) gD.img.scale = si + 1;
        }
        ImGui::Checkbox("Titre et tempo en haut", &gD.img.title);
    }
    ImGui::EndChild();
    ImGui::SameLine();
    // aperçu (premier fichier)
    ImGui::BeginChild("##prev", ImVec2(0, -44 * s), ImGuiChildFlags_Borders);
    auto items = plan(a);
    if (items.empty()) ImGui::TextDisabled("Aucune partition : la sélection ne contient pas de notes.");
    else {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImVec2 p0 = ImGui::GetCursorScreenPos();
        float w = ImGui::GetContentRegionAvail().x;
        nota::DrawOpt d;
        d.sp = 6.5f * s;
        d.maxW = w - 24 * s;
        float hh = 12 * s;
        for (auto& pt : items[0].parts) hh += nota::draw(nullptr, ImVec2(0, 0), pt.sc, d).y + 30 * s;
        ImU32 bgc = gD.img.bg == 0 ? IM_COL32(251, 247, 236, 255) : IM_COL32_WHITE;
        dl->AddRectFilled(p0, ImVec2(p0.x + w, p0.y + hh), bgc, 6 * s);
        float y = p0.y + 12 * s;
        for (auto& pt : items[0].parts) {
            dl->AddText(theme().f.bold, theme().f.bold->FontSize, ImVec2(p0.x + 12 * s, y), IM_COL32(60, 56, 70, 255), pt.name.c_str());
            y += 18 * s;
            y += nota::draw(dl, ImVec2(p0.x + 12 * s, y), pt.sc, d).y + 12 * s;
        }
        ImGui::Dummy(ImVec2(w, hh));
    }
    ImGui::EndChild();
    if (!items.empty()) {
        int bars = 0;
        for (auto& pt : items[0].parts) bars = std::max(bars, int(pt.sc.m.size()));
        ImGui::TextDisabled("%d fichier(s) · %d mesure(s) · %d/%d · %d bpm", int(items.size()), bars, P.tsNum, P.tsDen, int(std::lround(P.bpm)));
        ImGui::SameLine();
    }
    ImGui::SetCursorPosX(ImGui::GetWindowContentRegionMax().x - 330 * s);
    if (skeuo::glossButton("sxclose", "Fermer", false, ImVec2(110 * s, 30 * s))) gD.open = false;
    ImGui::SameLine();
    ImGui::BeginDisabled(items.empty());
    if (skeuo::glossButton("sxgo", ICON_SHARE "  Exporter…", true, ImVec2(200 * s, 30 * s))) doExport(a);
    ImGui::EndDisabled();
    ImGui::End();
}

void importMusicXmlFile(App& a, const std::string& path) {
    std::string data;
    if (!readFile(path, data)) { a.notify("Fichier illisible."); return; }
    if (data.size() > 2 && data[0] == 'P' && data[1] == 'K') {   // .mxl : MusicXML compressé
        mz_zip_archive z{};
        std::string inner;
        if (mz_zip_reader_init_mem(&z, data.data(), data.size(), 0)) {
            for (unsigned i = 0; i < mz_zip_reader_get_num_files(&z); ++i) {
                char fn[512];
                mz_zip_reader_get_filename(&z, i, fn, sizeof fn);
                std::string n = fn;
                if (n.rfind("META-INF", 0) == 0 || (n.find(".xml") == std::string::npos && n.find(".musicxml") == std::string::npos)) continue;
                size_t len = 0;
                void* p = mz_zip_reader_extract_to_heap(&z, i, &len, 0);
                if (p) { inner.assign(static_cast<const char*>(p), len); mz_free(p); break; }
            }
            mz_zip_reader_end(&z);
        }
        data = inner;
    }
    std::vector<XmlTrack> tr;
    double bpm = 0;
    int tsN = 0, tsD = 0, fifths = 0;
    std::string err = readMusicXml(data, tr, &bpm, &tsN, &tsD, &fifths);
    if (!err.empty()) { a.notify("MusicXML : " + err); return; }
    Project& P = a.doc.P;
    bool empty = true;
    for (auto& t : P.tracks) empty = empty && t.regions.empty();
    const double at = empty ? 0 : std::floor(audio().position() / P.barBeats() + 1e-6) * P.barBeats();
    std::string first;
    a.doc.edit("Importer une partition MusicXML", [&](Project& Q) {
        if (empty) {
            if (bpm > 0) Q.bpm = bpm;
            if (tsN > 0 && tsD > 0) { Q.tsNum = tsN; Q.tsDen = tsD; }
            static const int majRoot[15] = {11, 6, 1, 8, 3, 10, 5, 0, 7, 2, 9, 4, 11, 6, 1};   // −7…+7 quintes
            Q.keyRoot = majRoot[std::clamp(fifths, -7, 7) + 7];
            Q.keyMode = "maj";
        }
        for (auto& x : tr) {
            Track t;
            t.id = newId('t');
            t.name = x.name;
            double avg = 0;
            for (auto& n : x.notes) avg += n.m;
            avg /= double(std::max<size_t>(1, x.notes.size()));
            t.inst = avg < 50 ? "cbass" : "grand";
            Region r;
            r.id = newId('r');
            r.name = x.name;
            r.s = at;
            double end = 0;
            for (auto& n : x.notes) end = std::max(end, n.t + n.d);
            r.len = r.ll = std::max(Q.barBeats(), std::ceil(end / Q.barBeats() - 1e-6) * Q.barBeats());
            r.notes = x.notes;
            t.regions.push_back(r);
            if (first.empty()) first = t.id;
            Q.tracks.push_back(t);
        }
    });
    if (!first.empty()) a.doc.selTrack = first;
    a.notify("Partition MusicXML importée : " + std::to_string(tr.size()) + " piste(s).");
}

void testAction(App& a, const std::string& k, const std::string& v) {
    Project& P = a.doc.P;
    std::vector<Part> parts;
    for (auto& t : P.tracks)
        if (hasScore(P, t)) parts.push_back({t.name, trackScore(P, t)});
    ImageOpt o;
    if (k == "sxsvg") writeFile(v, svg(P, parts, o, P.name));
    if (k == "sxpng") writeFile(v, png(P, parts, o, P.name));
    if (k == "sxxml") writeFile(v, musicXml(P, parts, P.name));
    if (k == "sxread") importMusicXmlFile(a, v);
    if (k == "sxpiece") {   // sxpiece=<n° de morceau de la bibliothèque>:<fichier.png> — gravure pour les textures des illustrations
        size_t c = v.find(':');
        const auto& ps = edu::data()["pieces"];
        size_t i = size_t(std::atoi(v.substr(0, c).c_str()));
        if (c != std::string::npos && i < ps.size()) {
            const auto& pc = ps[i];
            Part pt{pc.value("n", ""), pc.contains("g") ? nota::parseGrand(pc["g"][0].get<std::string>(), pc["g"][1].get<std::string>())
                                                        : nota::parse(pc.value("s", ""))};
            ImageOpt io;
            io.width = 760; io.bg = 1; io.scale = 3; io.title = true;
            Project tmp = P;
            tmp.bpm = pc.value("bpm", 90.0);
            writeFile(v.substr(c + 1), png(tmp, {pt}, io, pt.name));
        }
    }
    if (k == "sxdlg") { openDialog(a); gD.scope = 3; }
    if (k == "sxnew") gN.open = true;
    if (k == "sxfocus") gFocusScore = 12;
    if (k == "sxbar") {   // sxbar=<op>:<mesure> sur la région sélectionnée (op : before, after, dup, clear, del)
        size_t c = v.find(':');
        std::string op = v.substr(0, c);
        int bar = c == std::string::npos ? 0 : std::atoi(v.c_str() + c + 1);
        BarOp o = op == "before" ? BarOp::InsertBefore : op == "after" ? BarOp::InsertAfter : op == "dup" ? BarOp::Duplicate : op == "clear" ? BarOp::Clear : BarOp::Delete;
        if (!a.doc.selRegion.empty()) barOp(a, a.doc.selRegion, bar, o);
    }
}

}  // namespace sx
}  // namespace sq

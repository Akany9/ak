// Panneau « Texte de partition » : on écrit la musique en texte (src/core/score_markdown.hpp) et la partition
// se dessine en direct, y compris la note dont la parenthèse n'est pas encore fermée. Clé choisie au préalable,
// complétion par Tab, erreurs localisées, curseur du texte ↔ note surlignée, synchronisation avec la région.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "../third_party/imgui/imgui_internal.h"
#include "app.hpp"
#include "audio.hpp"
#include "catalog.hpp"
#include "core/score_markdown.hpp"
#include "icons.hpp"
#include "skeuo.hpp"
#include "theme.hpp"
#include "util.hpp"

namespace sq {

std::string rhythmLabelFr(double d);

namespace {

constexpr ImWchar G_GCLEF = 0xE050, G_CCLEF = 0xE05C, G_FCLEF = 0xE062, G_WHOLE = 0xE0A2, G_HALF = 0xE0A3, G_BLACK = 0xE0A4;
constexpr ImWchar G_FLAG8U = 0xE240, G_FLAG8D = 0xE241, G_FLAG16U = 0xE242, G_FLAG16D = 0xE243, G_FLAG32U = 0xE244, G_FLAG32D = 0xE245;
constexpr ImWchar G_FLAT = 0xE260, G_NATURAL = 0xE261, G_SHARP = 0xE262, G_TS0 = 0xE080;
constexpr ImWchar G_REST[] = {0xE4E3, 0xE4E4, 0xE4E5, 0xE4E6, 0xE4E7, 0xE4E8, 0xE4E9};

void glyphAt(ImDrawList* dl, ImWchar c, float x, float y, float sp, ImU32 colr) {
    ImFont* f = theme().f.music;
    float size = sp * 4 * 4.024f;
    char u[4] = {char(0xE0 | (c >> 12)), char(0x80 | ((c >> 6) & 0x3F)), char(0x80 | (c & 0x3F)), 0};
    dl->AddText(f, size, ImVec2(x, y - size * 0.5f), colr, u);
}

ImWchar restGlyph(double b) {
    if (b >= 3.9) return G_REST[0];
    if (b >= 1.9) return G_REST[1];
    if (b >= 0.9) return G_REST[2];
    if (b >= 0.45) return G_REST[3];
    if (b >= 0.2) return G_REST[4];
    if (b >= 0.1) return G_REST[5];
    return G_REST[6];
}

struct TextUi {
    std::string text;
    smd::Clef clef = smd::Clef::Sol;
    bool longNames = true;
    bool live = true;
    bool loaded = false;
    std::string region;          // région liée (lecture / application)
    uint64_t appliedSig = 0;     // empreinte des notes après la dernière synchronisation
    bool external = false;       // la partition a changé ailleurs
    int cursor = 0;
    int wantCursor = -1;
    bool focusEditor = false;
    std::string lastAudition;
    smd::Completion completion;
    bool textChanged = false;
};
TextUi gT;

const char* kClefLabels[] = {"Clé de sol", "Clé de fa", "Clé d'ut 3e ligne", "Clé d'ut 4e ligne"};

uint64_t notesSig(const Region& r) {
    uint64_t h = 1469598103934665603ull;
    auto mix = [&](uint64_t x) { h ^= x; h *= 1099511628211ull; };
    for (auto& n : r.notes) { mix(uint64_t(std::llround(n.t * 960))); mix(uint64_t(std::llround(n.d * 960))); mix(uint64_t(n.m)); }
    mix(uint64_t(std::llround(r.len * 960)));
    return h;
}

const Instrument* findInst(const std::string& name) {
    if (name.empty()) return nullptr;
    std::string f = smd::fold(name);
    for (auto& in : catalog().instruments)
        if (in.id == name || smd::fold(in.name) == f) return &in;
    for (auto& in : catalog().instruments)
        if (smd::fold(in.name).rfind(f, 0) == 0) return &in;
    return nullptr;
}

smd::Options optionsFor(const Project& P) {
    smd::Options o;
    o.clef = gT.clef;
    o.tsNum = P.tsNum;
    o.tsDen = P.tsDen;
    o.keyRoot = P.keyRoot;
    o.minor = P.keyMode == "min";
    o.cursor = size_t(gT.cursor);
    return o;
}

// Texte à partir d'une région (en-tête + section de la piste).
std::string textFromRegion(const Project& P, const Track& t, const Region& r) {
    smd::WriteOptions w;
    w.tsNum = P.tsNum;
    w.tsDen = P.tsDen;
    w.keyRoot = P.keyRoot;
    w.minor = P.keyMode == "min";
    double avg = 0;
    for (auto& n : r.notes) avg += n.m;
    if (!r.notes.empty()) {
        avg /= double(r.notes.size());
        if (!gT.loaded) gT.clef = avg < 57 ? smd::Clef::Fa : smd::Clef::Sol;
    }
    w.clef = gT.clef;
    w.longNames = gT.longNames;
    std::vector<smd::PlayNote> notes;
    for (auto& n : r.notes) notes.push_back({n.t, n.d, n.m, n.v});
    const Instrument* in = catalog().inst(t.inst);
    std::string s = smd::header("", P.bpm, P.tsNum, P.tsDen, P.keyRoot, P.keyMode == "min", gT.clef);
    s += "## " + t.name + " (" + (in ? in->name : t.inst) + ")\n";
    s += smd::write(notes, r.len, w);
    return s;
}

void loadFromRegion(App& A) {
    Track* t = nullptr;
    Region* r = A.doc.selRegion.empty() ? nullptr : A.doc.P.region(A.doc.selRegion, &t);
    if (!r) return;
    gT.text = textFromRegion(A.doc.P, *t, *r);
    gT.region = r->id;
    gT.appliedSig = notesSig(*r);
    gT.external = false;
    gT.loaded = true;
}

// Applique le texte au projet : en-tête → tempo / mesure / tonalité ; chaque section → une piste et sa région.
void applyText(App& A, const smd::Doc& d, bool coalesce) {
    std::string bound = gT.region;
    std::string selTrack = A.doc.selTrack;
    std::string newRegion;
    auto fn = [&](Project& Q) {
        if (d.h.tempo > 0) Q.bpm = d.h.tempo;
        if (d.h.tsNum > 0) { Q.tsNum = d.h.tsNum; Q.tsDen = d.h.tsDen; }
        if (d.h.keyRoot >= 0) { Q.keyRoot = d.h.keyRoot; Q.keyMode = d.h.minor ? "min" : "maj"; }
        double bb = Q.barBeats();
        Track* boundTrack = nullptr;
        Region* boundReg = bound.empty() ? nullptr : Q.region(bound, &boundTrack);
        for (size_t si = 0; si < d.secs.size(); ++si) {
            const smd::Section& sec = d.secs[si];
            Track* tr = nullptr;
            Region* rg = nullptr;
            if (boundReg && (sec.name.empty() || smd::fold(sec.name) == smd::fold(boundTrack->name) || d.secs.size() == 1)) { tr = boundTrack; rg = boundReg; }
            if (!tr && !sec.name.empty())
                for (auto& t : Q.tracks)
                    if (smd::fold(t.name) == smd::fold(sec.name)) { tr = &t; break; }
            if (!tr && sec.name.empty() && !selTrack.empty()) tr = Q.track(selTrack);
            if (!tr) {
                const Instrument* in = findInst(sec.inst);
                Track t;
                t.id = newId('t');
                t.inst = in ? in->id : "grand";
                t.kind = in && in->drum ? "drum" : "inst";
                t.name = !sec.name.empty() ? sec.name : in ? in->name : "Texte";
                Q.tracks.push_back(t);
                tr = &Q.tracks.back();
            } else if (!sec.inst.empty()) {
                if (const Instrument* in = findInst(sec.inst)) tr->inst = in->id;
            }
            if (!rg) {
                for (auto& r : tr->regions)
                    if (r.s < 1e-9) { rg = &r; break; }
                if (!rg && !tr->regions.empty()) rg = &tr->regions.front();
            }
            if (!rg) {
                Region r;
                r.id = newId('r');
                r.name = tr->name;
                tr->regions.push_back(r);
                rg = &tr->regions.back();
            }
            rg->notes.clear();
            for (auto& n : smd::notesOf(sec)) rg->notes.push_back({n.t, std::max(0.05, n.d), n.m, std::clamp(n.v, 1, 127)});
            double need = std::max(sec.end, bb);
            rg->len = std::ceil(need / bb - 1e-9) * bb;
            if (!rg->loop) rg->ll = rg->len;
            if (si == 0) newRegion = rg->id;
        }
    };
    if (coalesce) A.doc.editCoalesced("texte-partition", fn);
    else A.doc.edit("Texte de partition", fn);
    if (!newRegion.empty()) {
        Track* t = nullptr;
        if (Region* r = A.doc.P.region(newRegion, &t)) {
            gT.region = r->id;
            gT.appliedSig = notesSig(*r);
            A.doc.selRegion = r->id;
            A.doc.selTrack = t->id;
        }
    }
    gT.external = false;
}

int textCallback(ImGuiInputTextCallbackData* data) {
    auto* s = static_cast<std::string*>(data->UserData);
    if (data->EventFlag == ImGuiInputTextFlags_CallbackResize) {
        s->resize(size_t(data->BufTextLen));
        data->Buf = s->data();
    } else if (data->EventFlag == ImGuiInputTextFlags_CallbackCompletion) {
        if (gT.completion.pos != std::string::npos && size_t(data->CursorPos) == gT.completion.pos && !gT.completion.insert.empty())
            data->InsertChars(data->CursorPos, gT.completion.insert.c_str());
    } else if (data->EventFlag == ImGuiInputTextFlags_CallbackAlways) {
        if (gT.wantCursor >= 0) {
            data->CursorPos = data->SelectionStart = data->SelectionEnd = std::min(gT.wantCursor, data->BufTextLen);
            gT.wantCursor = -1;
        }
        gT.cursor = data->CursorPos;
    } else if (data->EventFlag == ImGuiInputTextFlags_CallbackEdit) {
        gT.textChanged = true;
    }
    return 0;
}

// ---------------------------------------------------------------- aperçu (portée)
struct Hit { ImVec2 a, b; size_t src; const smd::Event* e; };

float drawSection(ImDrawList* dl, const smd::Section& sec, const smd::Doc& doc, const Project& P, ImVec2 o, float width, size_t cursor,
                  std::vector<Hit>& hits) {
    float s = theme().scale;
    float sp = 8 * s;
    int tsNum = doc.h.tsNum ? doc.h.tsNum : P.tsNum, tsDen = doc.h.tsNum ? doc.h.tsDen : P.tsDen;
    int keyRoot = doc.h.keyRoot >= 0 ? doc.h.keyRoot : P.keyRoot;
    bool minor = doc.h.keyRoot >= 0 ? doc.h.minor : P.keyMode == "min";
    double bb = tsNum * 4.0 / tsDen;
    smd::Clef clef = sec.clef;
    int bottom = smd::clefBottom(clef);
    int fifths = smd::keyFifths(keyRoot, minor);
    // mesures
    // mesures : celles écrites avec « | », puis la grille de la mesure au-delà
    std::vector<double> mb = {0};
    double end = std::max(sec.end, 1e-6);
    std::vector<double> wb = sec.bars;
    std::sort(wb.begin(), wb.end());
    for (double b : wb)
        if (b > mb.back() + 1e-9) mb.push_back(b);
    if (wb.empty() && sec.anacrusis > 0) mb.push_back(sec.anacrusis);
    while (mb.back() < end - 1e-9) mb.push_back(std::min(mb.back() + bb, mb.back() + bb));
    if (mb.size() < 2) mb.push_back(bb);
    int nBars = int(mb.size()) - 1;
    float keyW = std::abs(fifths) * 1.0f * sp;
    float headW = 4.2f * sp + keyW, tsW = 2.6f * sp;
    float avail = width - headW - tsW - 8 * s;
    int perLine = std::clamp(int(avail / (24 * sp)), 1, 8);
    float barW = avail / perLine;
    int nLines = (nBars + perLine - 1) / perLine;
    float sysH = 13 * sp;
    ImU32 ink = col::rgb(28, 28, 30), hi = col::rgb(10, 132, 255), pend = col::rgb(10, 132, 255, 200), bad = col::rgb(230, 50, 40);
    auto top = [&](int L) { return o.y + 4 * sp + L * sysH; };
    auto posY = [&](int L, int dia) { return top(L) + 4 * sp - (dia - bottom) * sp / 2; };
    auto barX0 = [&](int k) { return o.x + headW + ((k % perLine == 0 && k / perLine == 0) ? 0 : 0) + tsW + (k % perLine) * barW; };
    auto measureOf = [&](double t) {
        int k = int(std::upper_bound(mb.begin(), mb.end(), t + 1e-9) - mb.begin()) - 1;
        return std::clamp(k, 0, nBars - 1);
    };
    auto X = [&](double t) {
        int k = measureOf(t);
        double len = mb[size_t(k) + 1] - mb[size_t(k)];
        return barX0(k) + 1.3f * sp + float((t - mb[size_t(k)]) / std::max(len, 1e-6)) * (barW - 2.6f * sp);
    };
    // portées, clé, armure, chiffrage, barres
    static const int shT[7] = {38, 35, 39, 36, 33, 37, 34}, flT[7] = {34, 37, 33, 36, 32, 35, 31};
    for (int L = 0; L < nLines; ++L) {
        float y0 = top(L), x0 = o.x, x1 = barX0(0) + perLine * barW;
        int lastBar = std::min(nBars, (L + 1) * perLine);
        x1 = barX0(lastBar - 1 - 0) + barW;
        if (lastBar - L * perLine < perLine) x1 = barX0(L * perLine) + (lastBar - L * perLine) * barW;
        for (int k = 0; k < 5; ++k) dl->AddLine(ImVec2(x0, y0 + k * sp), ImVec2(x1, y0 + k * sp), ink, 1.f);
        if (clef == smd::Clef::Sol) glyphAt(dl, G_GCLEF, x0 + 0.5f * sp, y0 + 3 * sp, sp, ink);
        else if (clef == smd::Clef::Fa) glyphAt(dl, G_FCLEF, x0 + 0.5f * sp, y0 + 1 * sp, sp, ink);
        else glyphAt(dl, G_CCLEF, x0 + 0.5f * sp, y0 + (clef == smd::Clef::Ut3 ? 2 : 1) * sp, sp, ink);
        for (int i = 0; i < std::abs(fifths); ++i) {
            int d = fifths > 0 ? shT[i] : flT[i];
            if (clef == smd::Clef::Fa) d -= 14;
            else if (clef == smd::Clef::Ut3) d -= 7;
            else if (clef == smd::Clef::Ut4) d -= (fifths > 0 && (i == 0 || i == 2)) ? 14 : 7;
            glyphAt(dl, fifths > 0 ? G_SHARP : G_FLAT, x0 + 3.6f * sp + i * 1.0f * sp, posY(L, d), sp, ink);
        }
        if (L == 0) {
            float tx = x0 + headW - 0.2f * sp;
            auto num = [&](int v, float y) {
                if (v >= 10) { glyphAt(dl, ImWchar(G_TS0 + v / 10), tx - 0.5f * sp, y, sp, ink); glyphAt(dl, ImWchar(G_TS0 + v % 10), tx + 0.5f * sp, y, sp, ink); }
                else glyphAt(dl, ImWchar(G_TS0 + v), tx, y, sp, ink);
            };
            num(tsNum, y0 + sp);
            num(tsDen, y0 + 3 * sp);
        }
        for (int k = L * perLine; k < lastBar; ++k) {
            float bx = barX0(k) + barW;
            double bt = mb[size_t(k) + 1];
            bool isBad = std::any_of(sec.badBars.begin(), sec.badBars.end(), [&](double b) { return std::fabs(b - bt) < 1e-6; });
            bool last = k == nBars - 1;
            dl->AddLine(ImVec2(bx, y0), ImVec2(bx, y0 + 4 * sp), isBad ? bad : ink, isBad ? 2.5f : last ? 2.2f : 1.f);
            if (isBad) {
                ImFont* tf = theme().f.tiny;
                dl->AddText(tf, tf->FontSize, ImVec2(bx - 4 * s, y0 - 1.9f * sp), bad, "!");
            }
        }
        char nb[12];
        std::snprintf(nb, sizeof nb, "%d", L * perLine + (sec.anacrusis > 0 ? 0 : 1));
        dl->AddText(theme().f.tiny, theme().f.tiny->FontSize, ImVec2(x0, y0 - 2.2f * sp), col::rgb(120, 120, 128), nb);
    }
    // événements
    int tupRun = 0;
    for (size_t ei = 0; ei < sec.evs.size(); ++ei) {
        const smd::Event& e = sec.evs[ei];
        tupRun = e.tuplet ? (ei > 0 && sec.evs[ei - 1].tuplet == e.tuplet ? tupRun + 1 : 0) : 0;
        int L = measureOf(e.t) / perLine;
        float x = X(e.t);
        bool atCursor = !e.copy && cursor != std::string::npos && cursor >= e.src0 && cursor <= e.src1;
        ImU32 c = e.pending ? pend : atCursor ? hi : e.copy ? col::rgb(28, 28, 30, 150) : ink;
        rin::Shape sh = rin::classify(e.d);
        if (e.rest()) {
            ImWchar g = std::fabs(e.d - bb) < 1e-6 && bb >= 2 ? G_REST[0] : restGlyph(sh.base);
            float rx = g == G_REST[0] && std::fabs(e.d - bb) < 1e-6 ? barX0(measureOf(e.t)) + barW / 2 - 0.6f * sp : x;
            glyphAt(dl, g, rx, g == G_REST[0] ? posY(L, bottom + 6) : posY(L, bottom + 4), sp, c);
            if (g != G_REST[0])   // la pause de mesure n'est jamais pointée
                for (int k = 0; k < sh.dots; ++k) dl->AddCircleFilled(ImVec2(rx + (1.6f + 0.5f * k) * sp, posY(L, bottom + 5)), 0.16f * sp, c);
            hits.push_back({ImVec2(x - 0.5f * sp, top(L)), ImVec2(x + 1.6f * sp, top(L) + 4 * sp), e.src0, &e});
            continue;
        }
        float headW = 1.18f * sp;
        int dmin = 1000, dmax = -1000;
        for (int d : e.dia) { dmin = std::min(dmin, d); dmax = std::max(dmax, d); }
        bool up = (dmin + dmax) / 2.0 < bottom + 4;
        ImWchar head = sh.base >= 3.9 ? G_WHOLE : sh.base >= 1.9 ? G_HALF : G_BLACK;
        for (size_t k = 0; k < e.m.size() && k < e.dia.size(); ++k) {
            int pos = e.dia[k] - bottom;
            float y = posY(L, e.dia[k]);
            // tête décalée pour une seconde dans l'accord
            bool shift = k > 0 && e.dia[k] - e.dia[k - 1] == 1;
            float hx = x + (shift ? (up ? headW : -headW) * 0.95f : 0);
            for (int l = -2; l >= pos; l -= 2) dl->AddLine(ImVec2(hx - 0.4f * sp, posY(L, bottom + l)), ImVec2(hx + headW + 0.4f * sp, posY(L, bottom + l)), c, 1.2f);
            for (int l = 10; l <= pos; l += 2) dl->AddLine(ImVec2(hx - 0.4f * sp, posY(L, bottom + l)), ImVec2(hx + headW + 0.4f * sp, posY(L, bottom + l)), c, 1.2f);
            int a = k < e.acc.size() ? e.acc[k] : 9;
            if (a != 9) {
                ImWchar ag = a > 0 ? G_SHARP : a < 0 ? G_FLAT : G_NATURAL;
                glyphAt(dl, ag, x - 1.3f * sp - (std::abs(a) == 2 ? 0.9f * sp : 0), y, sp, c);
                if (std::abs(a) == 2) glyphAt(dl, ag, x - 1.3f * sp, y, sp, c);
            }
            glyphAt(dl, head, hx, y, sp, c);
            for (int dd = 0; dd < sh.dots; ++dd)
                dl->AddCircleFilled(ImVec2(x + headW + (0.55f + 0.5f * dd) * sp, y - (pos % 2 == 0 ? sp * 0.5f : 0)), 0.16f * sp, c);
        }
        if (head != G_WHOLE) {
            float yEnd = posY(L, up ? dmax : dmin), yStart = posY(L, up ? dmin : dmax);
            float sx = up ? x + headW - 0.06f * sp : x + 0.06f * sp;
            float ey = up ? yEnd - 3.5f * sp : yEnd + 3.5f * sp;
            dl->AddLine(ImVec2(sx, yStart), ImVec2(sx, ey), c, 0.12f * sp);
            if (sh.base < 0.9) {
                ImWchar f = sh.base < 0.2 ? (up ? G_FLAG32U : G_FLAG32D) : sh.base < 0.4 ? (up ? G_FLAG16U : G_FLAG16D) : (up ? G_FLAG8U : G_FLAG8D);
                glyphAt(dl, f, sx - 0.06f * sp, ey, sp, c);
            }
            if (e.tuplet && tupRun % e.tuplet == e.tuplet / 2) {   // un chiffre par groupe, au milieu
                char tb[4];
                std::snprintf(tb, sizeof tb, "%d", e.tuplet);
                ImFont* tf = theme().f.tiny;
                dl->AddText(tf, tf->FontSize, ImVec2(sx - 0.3f * sp, up ? ey - tf->FontSize - 0.2f * sp : ey + 0.2f * sp), c, tb);
            }
        }
        // liaison vers la note suivante
        if (e.tieNext && ei + 1 < sec.evs.size()) {
            const smd::Event& n = sec.evs[ei + 1];
            int L2 = measureOf(n.t) / perLine;
            float x2 = L2 == L ? X(n.t) : barX0(std::min(nBars - 1, (L + 1) * perLine - 1)) + barW;
            for (size_t k = 0; k < e.dia.size(); ++k) {
                float y = posY(L, e.dia[k]) + (up ? 0.9f : -0.9f) * sp;
                float bend = (up ? 0.8f : -0.8f) * sp;
                ImVec2 p0(x + headW + 0.2f * sp, y), p3(x2 - 0.1f * sp, y);
                dl->AddBezierCubic(p0, ImVec2(p0.x + (p3.x - p0.x) * 0.3f, y + bend), ImVec2(p0.x + (p3.x - p0.x) * 0.7f, y + bend), p3, c, 1.4f * s);
            }
        }
        if (e.pending) {
            ImFont* tf = theme().f.tiny;
            std::string lab = rhythmLabelFr(e.d);
            dl->AddText(tf, tf->FontSize, ImVec2(x - 0.4f * sp, top(L) + 6.4f * sp), pend, (lab + " ?").c_str());
        }
        hits.push_back({ImVec2(x - 1.6f * sp, std::min(top(L), posY(L, dmax) - 3.6f * sp)), ImVec2(x + 2.2f * sp, std::max(top(L) + 4 * sp, posY(L, dmin) + 3.6f * sp)),
                        e.src0, &e});
    }
    return nLines * sysH + 3 * sp;
}

}  // namespace

// libellé d'une durée (aperçu, infobulles)
std::string rhythmLabelFr(double d) {
    std::string t = smd::durText(d, true);
    if (!t.empty()) return t;
    rin::Shape sh = rin::classify(d);
    std::string b = smd::durText(sh.base, true);
    if (sh.tuplet == 3) return b + " de triolet";
    if (sh.tuplet == 5) return b + " de quintolet";
    if (sh.tuplet == 6) return b + " de sextolet";
    return smd::fmtBeats(d) + " temps";
}

void App::scoreTextPanel() {
    float s = theme().scale;
    Project& P = doc.P;
    panels.headerButtons(P_ScoreText);

    // première ouverture : texte de la région sélectionnée, ou exemple
    if (!gT.loaded) {
        if (!doc.selRegion.empty()) loadFromRegion(*this);
        if (gT.text.empty())
            gT.text = smd::header("Au clair de la lune", 100, 4, 4, 0, false, gT.clef) +
                      "## Mélodie (Piano à queue)\ndo4(noire) do do ré | mi(blanche) ré | do(noire) mi ré ré | do(ronde) |\n";
        gT.loaded = true;
    }
    // la partition a-t-elle changé ailleurs (piano roll, partition, import) ?
    if (!gT.region.empty()) {
        if (Region* r = P.region(gT.region)) gT.external = notesSig(*r) != gT.appliedSig;
        else { gT.region.clear(); gT.external = false; }
    }

    // ------------------------------------------------ barre d'outils
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Clé");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(150 * s);
    int ci = int(gT.clef);
    if (ImGui::Combo("##clef", &ci, kClefLabels, 4)) {
        gT.clef = smd::Clef(ci);
        // l'en-tête « clé: » suit le choix
        size_t p = gT.text.find("\ncl\xc3\xa9:");
        if (p != std::string::npos) {
            size_t e = gT.text.find('\n', p + 1);
            gT.text.replace(p + 1, (e == std::string::npos ? gT.text.size() : e) - p - 1, std::string("clé: ") + smd::clefName(gT.clef));
        }
        gT.textChanged = true;
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Clé choisie avant d'écrire : elle place la portée et la première note\n(la plus proche de la ligne du milieu). « clé: » dans l'en-tête ou « ## Piste (…, clé de fa) » la remplacent.");
    ImGui::SameLine(0, 12 * s);
    static const char* names[] = {"Noms (noire)", "Chiffres (4)"};
    int ln = gT.longNames ? 0 : 1;
    ImGui::SetNextItemWidth(200 * s);
    if (skeuo::segmented("smdnames", names, 2, &ln)) gT.longNames = ln == 0;
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Écriture des rythmes quand le texte est généré depuis la partition");
    ImGui::SameLine(0, 12 * s);
    ImGui::Checkbox("Synchroniser", &gT.live);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Chaque modification sans erreur met la partition à jour (une seule annulation par saisie)");
    ImGui::SameLine();
    if (ImGui::Button(ICON_OPEN " Lire la partition")) { loadFromRegion(*this); gT.textChanged = false; }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Remplacer le texte par la région sélectionnée");
    smd::Doc d = smd::parse(gT.text, optionsFor(P));
    gT.completion = d.completion;
    ImGui::SameLine();
    if (!gT.live && ImGui::Button(ICON_CHECK " Appliquer")) applyText(*this, d, false);
    if (!gT.live) ImGui::SameLine();
    if (ImGui::Button(ICON_PLAY " Écouter")) {
        std::vector<Audio::SeqEv> evs;
        double len = 0;
        for (auto& sec : d.secs) {
            for (auto& n : smd::notesOf(sec)) evs.push_back({n.t, n.d, n.m, n.v, 0});
            len = std::max(len, sec.end);
        }
        std::sort(evs.begin(), evs.end(), [](auto& a, auto& b) { return a.b < b.b; });
        std::string inst = "grand";
        if (!d.secs.empty())
            if (const Instrument* in = findInst(d.secs[0].inst)) inst = in->id;
        if (!evs.empty()) audio().playSeq(evs, d.h.tempo > 0 ? d.h.tempo : P.bpm, len + 0.5, inst);
    }
    ImGui::SameLine();
    if (ImGui::Button(ICON_INFO " Aide")) ImGui::OpenPopup("smdhelp");
    if (ImGui::BeginPopup("smdhelp")) {
        ImGui::PushFont(theme().f.bold);
        ImGui::TextUnformatted("Écrire une partition en texte");
        ImGui::PopFont();
        ImGui::TextUnformatted(
            "Notes      do ré mi fa sol la si (ou ut, re) · C D E F G A B\n"
            "Altérations  # b = (bécarre) · l'armure s'applique, et une altération dure jusqu'à la barre\n"
            "Octave     do4 = do central · sans chiffre : la plus proche de la note précédente\n"
            "           ' monte d'une octave, , descend (sol' · do,)\n"
            "Rythme     entre parenthèses, gardé pour les notes suivantes :\n"
            "           (ronde) (blanche) (noire) (croche) (double croche) (triple croche)\n"
            "           (noire pointée) (blanche double pointée) · (r) (b) (n) (c) (dc) (tc) · (1) (2) (4) (8.) (16)\n"
            "Silences   pause (mesure entière) demi-pause soupir demi-soupir quart-de-soupir · -(croche) · -\n"
            "Accords    [do mi sol](blanche)       Liaison  do(blanche)~ do(croche)\n"
            "Nolets     triolet{do ré mi}(croche) · triolet(noire){…} · quintolet{…} · sextolet{…}\n"
            "Reprises   |: … :|   ou   {do ré mi}x2\n"
            "Mesures    |  vérifie chaque mesure (la première peut être une anacrouse)\n"
            "Nuances    @pp @p @mp @mf @f @ff · accent >  · staccato !\n"
            "En-tête    --- titre / tempo / mesure / tonalité / clé ---\n"
            "Pistes     ## Nom (instrument, clé de fa) · # commentaire\n"
            "Tab        complète le rythme en cours : (cro → (croche)");
        ImGui::EndPopup();
    }
    if (gT.external) {
        ImGui::SameLine(0, 12 * s);
        ImGui::TextColored(ImVec4(1, 0.62f, 0.04f, 1), "La partition a été modifiée ailleurs");
        ImGui::SameLine();
        if (ImGui::SmallButton("Mettre le texte à jour")) loadFromRegion(*this);
    }

    // ------------------------------------------------ éditeur | aperçu
    ImVec2 avail = ImGui::GetContentRegionAvail();
    float edW = std::max(260 * s, avail.x * 0.42f);
    ImGui::BeginChild("##smded", ImVec2(edW, avail.y), ImGuiChildFlags_None);
    float issuesH = std::min(6, int(d.issues.size()) + 1) * ImGui::GetTextLineHeightWithSpacing() + 8 * s;
    if (gT.focusEditor) { ImGui::SetKeyboardFocusHere(); gT.focusEditor = false; }
    ImGui::PushStyleColor(ImGuiCol_FrameBg, col::rgb(20, 20, 22));
    ImGuiInputTextFlags fl = ImGuiInputTextFlags_CallbackResize | ImGuiInputTextFlags_CallbackAlways | ImGuiInputTextFlags_CallbackCompletion |
                             ImGuiInputTextFlags_CallbackEdit;
    ImGui::InputTextMultiline("##smdtext", gT.text.data(), gT.text.capacity() + 1, ImVec2(-1, avail.y - issuesH - 4 * s), fl, textCallback, &gT.text);
    ImGui::PopStyleColor();
    bool editing = ImGui::IsItemActive();
    // complétion proposée
    if (gT.completion.pos != std::string::npos && !gT.completion.insert.empty()) {
        ImGui::TextColored(ImVec4(0.04f, 0.52f, 1, 1), "Tab : (%s)", gT.completion.label.c_str());
    } else {
        int ne = d.errors(), nw = int(d.issues.size()) - ne;
        size_t nn = 0;
        for (auto& sec : d.secs) nn += smd::notesOf(sec).size();
        if (ne == 0) ImGui::TextColored(ImVec4(0.19f, 0.82f, 0.35f, 1), ICON_CHECK " %zu note(s), %zu piste(s)%s", nn, d.secs.size(), nw ? " — remarques :" : "");
        else ImGui::TextColored(ImVec4(1, 0.35f, 0.3f, 1), "%d erreur(s) — cliquez pour y aller :", ne);
    }
    for (size_t k = 0; k < d.issues.size() && k < 5; ++k) {
        const auto& is = d.issues[k];
        int line = 1, colN = 1;
        for (size_t p = 0; p < is.pos && p < gT.text.size(); ++p) {
            if (gT.text[p] == '\n') { ++line; colN = 1; } else if ((unsigned char)gT.text[p] < 0x80 || (unsigned char)gT.text[p] >= 0xC0) ++colN;
        }
        char lab[320];
        std::snprintf(lab, sizeof lab, "%s L%d:%d  %s##iss%zu", is.warning ? "·" : "×", line, colN, is.msg.c_str(), k);
        ImGui::PushStyleColor(ImGuiCol_Text, is.warning ? ImVec4(1, 0.62f, 0.04f, 1) : ImVec4(1, 0.42f, 0.38f, 1));
        if (ImGui::Selectable(lab, false)) { gT.wantCursor = int(is.pos); gT.focusEditor = true; }
        ImGui::PopStyleColor();
    }
    ImGui::EndChild();

    // écoute de la note qui vient d'être écrite (ou complétée)
    if (gT.textChanged) {
        gT.textChanged = false;
        const smd::Event* lastE = nullptr;
        for (auto& sec : d.secs)
            for (auto& e : sec.evs)
                if (!e.copy && e.src1 <= size_t(gT.cursor) && (!lastE || e.src1 >= lastE->src1)) lastE = &e;
        if (lastE && !lastE->rest()) {
            char key[64];
            std::snprintf(key, sizeof key, "%zu:%d:%.3f", lastE->src0, lastE->m[0], lastE->d);
            if (gT.lastAudition != key) {
                gT.lastAudition = key;
                std::string inst = "grand";
                if (!d.secs.empty())
                    if (const Instrument* in = findInst(d.secs[0].inst)) inst = in->id;
                for (int m : lastE->m) audio().audition(inst, m, 88, std::min(1.2, lastE->d * 60 / P.bpm), -1);
            }
        }
        if (gT.live && d.errors() == 0) {
            bool pending = false;
            for (auto& sec : d.secs)
                for (auto& e : sec.evs) pending = pending || e.pending;
            if (!pending && !d.secs.empty()) applyText(*this, d, editing);
        }
    }
    if (!editing) doc.endCoalesce();

    ImGui::SameLine(0, 10 * s);
    ImGui::BeginChild("##smdprev", ImVec2(0, avail.y), ImGuiChildFlags_None);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 o = ImGui::GetCursorScreenPos();
    float w = ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ScrollbarSize;
    // papier
    std::vector<Hit> hits;
    float y = o.y;
    float totalH = 0;
    {
        // première passe pour la hauteur (dessin réel ensuite par-dessus le papier)
        ImDrawListSplitter sp;
        sp.Split(dl, 2);
        sp.SetCurrentChannel(dl, 1);
        for (auto& sec : d.secs) {
            ImFont* bf = theme().f.bold;
            std::string title = sec.name.empty() ? std::string("Partition") : sec.name;
            if (!sec.inst.empty()) title += " — " + sec.inst;
            dl->AddText(bf, bf->FontSize, ImVec2(o.x + 14 * s, y + 10 * s), col::rgb(60, 60, 66), title.c_str());
            y += 10 * s + bf->FontSize;
            float h = drawSection(dl, sec, d, P, ImVec2(o.x + 14 * s, y), w - 28 * s, size_t(gT.cursor), hits);
            y += h;
        }
        if (d.secs.empty()) {
            dl->AddText(ImVec2(o.x + 14 * s, y + 14 * s), col::rgb(90, 90, 96), "Écrivez des notes à gauche : do4(noire) ré mi…");
            y += 40 * s;
        }
        totalH = y - o.y + 10 * s;
        sp.SetCurrentChannel(dl, 0);
        ImVec2 pa(o.x + 4 * s, o.y + 2 * s), pb(o.x + w - 2 * s, o.y + totalH);
        skeuo::dropShadow(dl, pa, pb, 3 * s, 10 * s, 0.8f);
        skeuo::material(dl, skeuo::Mat::Paper, pa, pb, col::rgb(252, 248, 236), 3 * s, s);
        dl->AddRect(pa, pb, IM_COL32(0, 0, 0, 60), 3 * s);
        sp.Merge(dl);
    }
    ImGui::Dummy(ImVec2(w, totalH));
    // survol / clic : note ↔ texte
    ImVec2 mp = ImGui::GetIO().MousePos;
    if (ImGui::IsWindowHovered())
        for (auto& h : hits)
            if (mp.x >= h.a.x && mp.x <= h.b.x && mp.y >= h.a.y && mp.y <= h.b.y) {
                const smd::Event& e = *h.e;
                std::string tip;
                if (e.rest()) tip = "Silence";
                else
                    for (size_t k = 0; k < e.m.size(); ++k) tip += (k ? " " : "") + pitchName(e.m[k], e.acc.size() > k && e.acc[k] < 0);
                tip += " · " + rhythmLabelFr(e.d) + "\n« " + gT.text.substr(e.src0, std::min<size_t>(40, e.src1 - e.src0)) + " »\nClic : aller au texte";
                ImGui::SetTooltip("%s", tip.c_str());
                ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
                if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                    gT.wantCursor = int(e.src1);
                    gT.focusEditor = true;
                    if (!e.rest()) for (int m : e.m) audio().audition("grand", m, 88, 0.5, -1);
                }
                break;
            }
    ImGui::EndChild();
}

// Banc d'essai (SQ_TEST) : « text=<texte avec \n> » remplace le texte du panneau ; curseur en fin.
void scoreTextTestAction(App& A, const std::string& v) {
    std::string t;
    for (size_t i = 0; i < v.size(); ++i) {
        if (v[i] == '\\' && i + 1 < v.size() && v[i + 1] == 'n') { t += '\n'; ++i; }
        else t += v[i];
    }
    gT.loaded = true;
    gT.text = t;
    gT.cursor = int(t.size());
    gT.textChanged = true;
    A.panels.show(P_ScoreText);
}

}  // namespace sq

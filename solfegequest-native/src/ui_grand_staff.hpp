// Gravure d'une double portée (clé de Sol + clé de Fa) à partir d'un fichier MIDI (SmfSequence).
//   EngravedScore::buildFromSmf — une fois, au chargement (fil de l'interface) :
//     1. appariement NoteOn / NoteOff, quantification sur la grille de la double-croche (tpq / 4) ;
//     2. table des mesures (chiffrage 0x58, armure 0x59), découpage des notes aux barres de mesure et
//        décomposition en valeurs usuelles (ronde … double-croche, pointées comprises) reliées par des liaisons ;
//     3. accords (même départ, même durée, même portée), direction des hampes, ligatures par temps.
//   renderGrandStaffScore — à chaque image : ne parcourt que la fenêtre visible (recherche dichotomique),
//     trace clés, armure, têtes, points, altérations, hampes, crochets, ligatures (pente bornée à ±0,25),
//     liaisons de Bézier, curseur ; couleurs du mode Wait-for-Note (vert : validée, bleu : attendue, rouge : fausse).
// Glyphes SMuFL (Bravura) si une police musicale est fournie, sinon tracé vectoriel autonome.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <vector>

#include "imgui.h"
#include "core/midi_theory_analyzer.hpp"
#include "core/quest_mode.hpp"
#include "core/smf_sequencer.hpp"

namespace audio::ui {

enum class StaffClef : uint8_t { Treble = 0, Bass = 1 };   // ligne du bas : Mi4 (pas 30) / Sol2 (pas 18)

struct EngravedSlice {
    uint64_t qStartTick = 0;
    uint32_t durSixteenths = 1;   // 16 ronde, 12 blanche pointée, 8 blanche, 6 noire pointée, 4 noire, 3, 2 croche, 1
    uint32_t measureIndex = 0;
    uint8_t midiNote = 60;
    StaffClef clef = StaffClef::Treble;
    int diatonicStep = 28;        // octave × 7 + degré (Do4 = 28)
    int accidental = 0;           // −2…+2
    bool showAccidental = true;   // altération à graver (armure et altérations de la mesure prises en compte)
    bool dotted = false, tieFromPrev = false, tieToNext = false;
    uint64_t tieGroupId = 0;
};

struct NoteCluster {
    uint64_t qStartTick = 0;
    uint32_t durSixteenths = 1;
    uint32_t measureIndex = 0;
    StaffClef clef = StaffClef::Treble;
    bool dotted = false;
    int minStep = 127, maxStep = 0;
    int stemDir = -1;             // −1 : vers le haut (Y écran −), +1 : vers le bas
    int beamGroupId = -1;
    std::vector<EngravedSlice> notes;   // triées par hauteur croissante
};

struct BeamGroup {
    StaffClef clef = StaffClef::Treble;
    int stemDir = -1;
    size_t firstClusterIdx = 0, lastClusterIdx = 0;
    bool hasSixteenths = false;
};

struct MeasureBar {
    uint32_t measureIndex = 0;
    uint64_t startTick = 0, endTick = 0;
    uint8_t numerator = 4, denominator = 4;
    int8_t keySig = 0;
};

class EngravedScore {
public:
    uint16_t tpq = 480;
    uint64_t totalTicks = 0;
    std::vector<MeasureBar> measures;
    std::vector<NoteCluster> trebleClusters, bassClusters;
    std::vector<BeamGroup> trebleBeams, bassBeams;

    uint64_t grid() const noexcept { return std::max<uint64_t>(1, tpq / 4); }
    uint64_t quantize(uint64_t t) const noexcept { uint64_t g = grid(); return (t + g / 2) / g * g; }

    void clear() {
        measures.clear();
        trebleClusters.clear();
        bassClusters.clear();
        trebleBeams.clear();
        bassBeams.clear();
        totalTicks = 0;
    }

    // trackMask : pistes gravées (0 = toutes) ; batterie (canal 10) ignorée.
    // Si exactement deux pistes portent des notes : la première en clé de Sol, la seconde en clé de Fa
    // (fichier de piano main droite / main gauche) ; sinon partage au Do central.
    void buildFromSmf(const midi::SmfSequence& seq, uint64_t trackMask = 0) {
        clear();
        tpq = seq.tpq > 0 ? seq.tpq : 480;
        const uint64_t g = grid();
        struct RawNote { uint64_t startTick, endTick; uint8_t midiNote, track; };
        std::vector<RawNote> raw;
        struct Open { bool on = false; uint64_t tick = 0; uint8_t track = 0; };
        std::array<std::array<Open, 128>, 16> open{};
        uint64_t maxTick = 0;
        auto wanted = [&](uint8_t tr) { return !trackMask || ((trackMask >> std::min<int>(tr, 63)) & 1ull); };
        for (const auto& ev : seq.events) {
            maxTick = std::max(maxTick, ev.tick);
            const uint8_t ch = ev.channel();
            if (ch == 9 || !wanted(ev.track)) continue;
            auto& o = open[ch][ev.data1 & 0x7F];
            if (ev.isNoteOn()) {
                if (o.on) raw.push_back({o.tick, std::max(o.tick + g, ev.tick), ev.data1, o.track});
                o = {true, ev.tick, ev.track};
            } else if (ev.isNoteOff() && o.on) {
                raw.push_back({o.tick, std::max(o.tick + g, ev.tick), ev.data1, o.track});
                o.on = false;
            }
        }
        for (uint8_t ch = 0; ch < 16; ++ch)
            for (uint8_t n = 0; n < 128; ++n)
                if (open[ch][n].on) raw.push_back({open[ch][n].tick, open[ch][n].tick + tpq, n, open[ch][n].track});
        if (raw.empty()) return;
        std::sort(raw.begin(), raw.end(), [](const RawNote& a, const RawNote& b) { return a.startTick < b.startTick || (a.startTick == b.startTick && a.midiNote < b.midiNote); });

        // portées : deux pistes de notes → main droite / main gauche
        int trA = -1, trB = -1;
        bool twoTracks = true;
        for (const auto& r : raw) {
            if (trA < 0 || r.track == trA) trA = r.track;
            else if (trB < 0 || r.track == trB) trB = r.track;
            else twoTracks = false;
        }
        twoTracks = twoTracks && trB >= 0;
        if (twoTracks) {   // la piste la plus aiguë en moyenne va en clé de Sol
            double sa = 0, sb = 0; int na = 0, nb = 0;
            for (const auto& r : raw) (r.track == trA ? (sa += r.midiNote, ++na) : (sb += r.midiNote, ++nb));
            if (na && nb && sb / nb > sa / na) std::swap(trA, trB);
        }

        // mesures
        uint64_t cur = 0;
        uint32_t mi = 0;
        size_t ts = 0, ks = 0;
        uint8_t num = 4, den = 4;
        int8_t key = 0;
        while (cur <= maxTick + tpq && measures.size() < 20000) {
            while (ts < seq.timeSigs.size() && seq.timeSigs[ts].tick <= cur) {
                num = std::max<uint8_t>(1, seq.timeSigs[ts].numerator);
                den = std::max<uint8_t>(1, seq.timeSigs[ts].denominator);
                ++ts;
            }
            while (ks < seq.keySigs.size() && seq.keySigs[ks].tick <= cur) key = seq.keySigs[ks++].sharpsFlats;
            const uint64_t len = std::max<uint64_t>(g, uint64_t(num) * (uint64_t(tpq) * 4 / den));
            measures.push_back({mi++, cur, cur + len, num, den, key});
            cur += len;
        }
        totalTicks = cur;

        // quantification, découpage, décomposition rythmique
        static constexpr std::array<std::pair<uint32_t, bool>, 8> kTokens = {{{16, false}, {12, true}, {8, false}, {6, true}, {4, false}, {3, true}, {2, false}, {1, false}}};
        std::vector<EngravedSlice> all;
        uint64_t tieId = 1;
        for (const auto& rn : raw) {
            uint64_t qs = quantize(rn.startTick), qe = quantize(rn.endTick);
            if (qe <= qs) qe = qs + g;
            const StaffClef clef = twoTracks ? (rn.track == trA ? StaffClef::Treble : StaffClef::Bass)
                                             : (rn.midiNote >= 60 ? StaffClef::Treble : StaffClef::Bass);
            const uint64_t id = tieId++;
            bool first = true;
            while (qs < qe) {
                auto m = std::upper_bound(measures.begin(), measures.end(), qs, [](uint64_t t, const MeasureBar& b) { return t < b.endTick; });
                if (m == measures.end()) break;
                const uint64_t segEnd = std::min(qe, m->endTick);
                uint32_t rem = uint32_t(std::max<uint64_t>(1, (segEnd - qs) / g));
                const auto sp = theory::spellMidiNote(rn.midiNote, m->keySig);
                uint64_t c = qs;
                while (rem > 0) {
                    uint32_t len = 1;
                    bool dot = false;
                    for (const auto& [l, d] : kTokens)
                        if (l <= rem) { len = l; dot = d; break; }
                    const uint64_t nx = c + uint64_t(len) * g;
                    EngravedSlice s;
                    s.qStartTick = c;
                    s.durSixteenths = len;
                    s.measureIndex = m->measureIndex;
                    s.midiNote = rn.midiNote;
                    s.clef = clef;
                    s.diatonicStep = sp.absoluteStep();
                    s.accidental = sp.accidental;
                    s.dotted = dot;
                    s.tieFromPrev = !first;
                    s.tieToNext = nx < qe;
                    s.tieGroupId = id;
                    all.push_back(s);
                    first = false;
                    c = nx;
                    rem -= len;
                }
                qs = segEnd;
            }
        }
        // altérations de mesure : une altération vaut pour toute la mesure (et l'armure n'en demande pas)
        std::sort(all.begin(), all.end(), [](const EngravedSlice& a, const EngravedSlice& b) { return a.qStartTick < b.qStartTick || (a.qStartTick == b.qStartTick && a.diatonicStep < b.diatonicStep); });
        {
            uint32_t curM = ~0u;
            std::array<std::array<int8_t, 128>, 2> state{};   // altération courante par (portée, pas)
            std::array<int, 7> ka{};
            for (auto& s : all) {
                if (s.measureIndex != curM) {
                    curM = s.measureIndex;
                    ka = theory::keyAccidentals(measures[curM].keySig);
                    for (auto& st : state)
                        for (int p = 0; p < 128; ++p) st[size_t(p)] = int8_t(ka[size_t(p % 7)]);
                }
                auto& slot = state[size_t(s.clef)][size_t(std::clamp(s.diatonicStep, 0, 127))];
                s.showAccidental = !s.tieFromPrev && slot != s.accidental;
                slot = int8_t(s.accidental);
            }
        }
        build(all, StaffClef::Treble, trebleClusters, trebleBeams);
        build(all, StaffClef::Bass, bassClusters, bassBeams);
    }

private:
    void build(const std::vector<EngravedSlice>& all, StaffClef clef, std::vector<NoteCluster>& out, std::vector<BeamGroup>& beams) {
        const uint64_t g = grid();
        std::vector<EngravedSlice> f;
        for (const auto& s : all)
            if (s.clef == clef) f.push_back(s);
        std::stable_sort(f.begin(), f.end(), [](const auto& a, const auto& b) {
            if (a.qStartTick != b.qStartTick) return a.qStartTick < b.qStartTick;
            if (a.durSixteenths != b.durSixteenths) return a.durSixteenths < b.durSixteenths;
            return a.diatonicStep < b.diatonicStep;
        });
        for (const auto& s : f) {
            if (!out.empty() && out.back().qStartTick == s.qStartTick && out.back().durSixteenths == s.durSixteenths) {
                auto& c = out.back();
                c.minStep = std::min(c.minStep, s.diatonicStep);
                c.maxStep = std::max(c.maxStep, s.diatonicStep);
                c.notes.push_back(s);
            } else {
                NoteCluster c;
                c.qStartTick = s.qStartTick;
                c.durSixteenths = s.durSixteenths;
                c.measureIndex = s.measureIndex;
                c.clef = clef;
                c.dotted = s.dotted;
                c.minStep = c.maxStep = s.diatonicStep;
                c.notes.push_back(s);
                out.push_back(std::move(c));
            }
        }
        const int mid = clef == StaffClef::Treble ? 34 : 22;   // ligne médiane : Si4 / Ré3
        for (auto& c : out) c.stemDir = (c.minStep + c.maxStep) / 2 >= mid ? +1 : -1;
        size_t i = 0;
        while (i < out.size()) {
            if (out[i].durSixteenths > 2) { ++i; continue; }
            const auto& m = measures[std::min<size_t>(out[i].measureIndex, measures.size() - 1)];
            const uint64_t beat = std::max<uint64_t>(g, uint64_t(tpq) * 4 / m.denominator);
            const uint64_t bi = (out[i].qStartTick - m.startTick) / beat;
            size_t j = i + 1;
            bool six = out[i].durSixteenths == 1;
            while (j < out.size()) {
                if (out[j].measureIndex != out[i].measureIndex || out[j].durSixteenths > 2) break;
                if ((out[j].qStartTick - m.startTick) / beat != bi) break;
                if (out[j].qStartTick > out[j - 1].qStartTick + uint64_t(out[j - 1].durSixteenths) * g) break;
                six = six || out[j].durSixteenths == 1;
                ++j;
            }
            if (j - i >= 2) {
                int sum = 0;
                for (size_t k = i; k < j; ++k) sum += (out[k].minStep + out[k].maxStep) / 2;
                const int dir = sum / int(j - i) >= mid ? +1 : -1;
                const int id = int(beams.size());
                for (size_t k = i; k < j; ++k) { out[k].stemDir = dir; out[k].beamGroupId = id; }
                beams.push_back({clef, dir, i, j - 1, six});
            }
            i = j;
        }
    }
};

// ------------------------------------------------------------------ rendu
struct StaffHighlight {
    bool active = false;                  // mode Wait-for-Note
    uint64_t stepTick = 0;                // tick du pas attendu (non quantifié)
    bool waiting = false;
    quest::NoteMask expected, held, wrong;
};

struct StaffStyle {
    ImFont* music = nullptr;              // police SMuFL (Bravura) ; nul : tracé vectoriel
    ImFont* text = nullptr;
    float pxPerQuarter = 46.f;
    float scale = 1.f;
};

namespace detail {

inline void glyph(ImDrawList* dl, ImFont* f, ImWchar c, float x, float y, float sp, ImU32 col) noexcept {
    const float size = sp * 4 * 4.024f;   // cadratin SMuFL = 4 interlignes (voir theme.cpp)
    char u[4] = {char(0xE0 | (c >> 12)), char(0x80 | ((c >> 6) & 0x3F)), char(0x80 | (c & 0x3F)), 0};
    dl->AddText(f, size, ImVec2(x, y - size * 0.5f), col, u);
}

inline void trebleClef(ImDrawList* dl, float x, float bottom, float sp, ImU32 col) noexcept {
    const float solY = bottom - sp;
    dl->AddCircle(ImVec2(x + 2.0f, solY), sp * 1.05f, col, 24, 2.0f);
    dl->AddBezierCubic(ImVec2(x - sp * 0.9f, solY + sp * 0.2f), ImVec2(x - sp * 1.1f, solY - sp * 2.2f), ImVec2(x + sp * 1.4f, solY - sp * 3.4f),
                       ImVec2(x + sp * 0.3f, bottom - sp * 4.8f), col, 2.1f);
    dl->AddLine(ImVec2(x + sp * 0.3f, bottom - sp * 4.8f), ImVec2(x + sp * 0.1f, bottom + sp * 1.3f), col, 2.0f);
    dl->AddCircleFilled(ImVec2(x - sp * 0.25f, bottom + sp * 1.35f), sp * 0.32f, col, 12);
}

inline void bassClef(ImDrawList* dl, float x, float bottom, float sp, ImU32 col) noexcept {
    const float faY = bottom - 3.0f * sp;
    dl->AddCircleFilled(ImVec2(x - sp * 0.5f, faY), sp * 0.36f, col, 12);
    dl->AddBezierCubic(ImVec2(x - sp * 0.5f, faY - sp * 0.4f), ImVec2(x + sp * 1.3f, faY - sp * 1.4f), ImVec2(x + sp * 1.5f, faY + sp * 1.6f),
                       ImVec2(x - sp * 0.7f, bottom + sp * 0.3f), col, 2.2f);
    dl->AddCircleFilled(ImVec2(x + sp * 1.45f, faY - sp * 0.45f), sp * 0.20f, col, 10);
    dl->AddCircleFilled(ImVec2(x + sp * 1.45f, faY + sp * 0.45f), sp * 0.20f, col, 10);
}

inline void accidental(ImDrawList* dl, ImFont* f, float x, float y, float sp, int acc, ImU32 col) noexcept {
    if (f) {
        ImWchar c = acc == 0 ? 0xE261 : acc == 1 ? 0xE262 : acc == -1 ? 0xE260 : acc == 2 ? 0xE263 : 0xE264;
        glyph(dl, f, c, x - sp * 0.5f, y, sp, col);
        return;
    }
    if (acc == 0) {   // bécarre
        dl->AddLine(ImVec2(x - sp * 0.3f, y - sp * 1.0f), ImVec2(x - sp * 0.3f, y + sp * 0.5f), col, 1.4f);
        dl->AddLine(ImVec2(x + sp * 0.3f, y - sp * 0.5f), ImVec2(x + sp * 0.3f, y + sp * 1.0f), col, 1.4f);
        dl->AddLine(ImVec2(x - sp * 0.3f, y - sp * 0.2f), ImVec2(x + sp * 0.3f, y - sp * 0.4f), col, 2.0f);
        dl->AddLine(ImVec2(x - sp * 0.3f, y + sp * 0.4f), ImVec2(x + sp * 0.3f, y + sp * 0.2f), col, 2.0f);
    } else if (acc > 0) {
        const float w = sp * 0.45f, h = sp * 0.95f;
        dl->AddLine(ImVec2(x - w * 0.4f, y - h), ImVec2(x - w * 0.4f, y + h), col, 1.4f);
        dl->AddLine(ImVec2(x + w * 0.4f, y - h), ImVec2(x + w * 0.4f, y + h), col, 1.4f);
        dl->AddLine(ImVec2(x - w, y - sp * 0.25f + 1.5f), ImVec2(x + w, y - sp * 0.25f - 1.5f), col, 2.0f);
        dl->AddLine(ImVec2(x - w, y + sp * 0.30f + 1.5f), ImVec2(x + w, y + sp * 0.30f - 1.5f), col, 2.0f);
    } else {
        const float h = sp * 1.15f;
        dl->AddLine(ImVec2(x - sp * 0.25f, y - h), ImVec2(x - sp * 0.25f, y + sp * 0.45f), col, 1.5f);
        dl->AddBezierCubic(ImVec2(x - sp * 0.25f, y - sp * 0.1f), ImVec2(x + sp * 0.55f, y - sp * 0.25f), ImVec2(x + sp * 0.55f, y + sp * 0.35f),
                           ImVec2(x - sp * 0.25f, y + sp * 0.48f), col, 1.6f);
    }
}

// position (pas diatonique) des altérations de l'armure, dans l'ordre : Fa Do Sol Ré La Mi Si / Si Mi La Ré Sol Do Fa
inline void keySignature(ImDrawList* dl, ImFont* f, float x0, float bottom, float sp, StaffClef clef, int8_t key, ImU32 col) noexcept {
    static constexpr std::array<int, 7> kST = {38, 35, 39, 36, 33, 37, 34}, kFT = {34, 37, 33, 36, 32, 35, 31};
    static constexpr std::array<int, 7> kSB = {24, 21, 25, 22, 19, 23, 20}, kFB = {20, 23, 19, 22, 18, 21, 17};
    const int bs = clef == StaffClef::Treble ? 30 : 18;
    const bool sharp = key > 0;
    const auto& st = clef == StaffClef::Treble ? (sharp ? kST : kFT) : (sharp ? kSB : kFB);
    for (int i = 0; i < std::min(7, std::abs(int(key))); ++i)
        accidental(dl, f, x0 + float(i) * sp * 0.95f, bottom - float(st[size_t(i)] - bs) * sp * 0.5f, sp, sharp ? 1 : -1, col);
}

inline void noteHead(ImDrawList* dl, ImFont* f, ImVec2 c, float rx, float ry, float sp, uint32_t dur, ImU32 col) noexcept {
    if (f) {
        ImWchar g = dur >= 16 ? 0xE0A2 : dur >= 8 ? 0xE0A3 : 0xE0A4;
        glyph(dl, f, g, c.x - rx, c.y, sp, col);
        return;
    }
    constexpr int kSegs = 16;
    const float ca = std::cos(-0.35f), sa = std::sin(-0.35f);
    ImVec2 pts[kSegs];
    for (int i = 0; i < kSegs; ++i) {
        const float th = float(i) / float(kSegs) * 6.2831853f, lx = rx * std::cos(th), ly = ry * std::sin(th);
        pts[i] = ImVec2(c.x + lx * ca - ly * sa, c.y + lx * sa + ly * ca);
    }
    if (dur >= 8) dl->AddPolyline(pts, kSegs, col, ImDrawFlags_Closed, 2.0f);
    else dl->AddConvexPolyFilled(pts, kSegs, col);
}

}  // namespace detail

inline float staffHeight(float sp) { return sp * 22.5f; }

// Rend la double portée dans [origin, origin + size]. currentTick : position de lecture (curseur, défilement).
inline void renderGrandStaffScore(ImDrawList* dl, ImVec2 origin, ImVec2 size, const EngravedScore& score, uint64_t currentTick,
                                  const char* chordName, int8_t keySig, const StaffHighlight& hl, const StaffStyle& st) noexcept {
    if (!dl || size.x < 120.0f || size.y < 140.0f) return;
    const float k = st.scale;
    const ImU32 paper = IM_COL32(252, 250, 244, 255), ink = IM_COL32(28, 30, 36, 255), grid = IM_COL32(75, 78, 86, 255);
    const ImU32 playing = IM_COL32(29, 78, 216, 255), cursor = IM_COL32(220, 38, 38, 200);
    const ImU32 cExpected = IM_COL32(37, 99, 235, 255), cOk = IM_COL32(22, 163, 74, 255), cWrong = IM_COL32(220, 38, 38, 255);
    dl->AddRectFilled(origin, ImVec2(origin.x + size.x, origin.y + size.y), paper, 8.0f * k);

    const float sp = std::clamp(size.y / 24.0f, 6.5f * k, 12.0f * k);
    const float tTop = origin.y + sp * 4.6f, tBot = tTop + 4 * sp;
    const float bTop = tBot + sp * 5.5f, bBot = bTop + 4 * sp;
    const float left = origin.x + 26.0f * k, right = origin.x + size.x - 18.0f * k;
    ImFont* mf = st.music;

    dl->AddLine(ImVec2(left, tTop), ImVec2(left, bBot), ink, 2.2f);
    dl->AddBezierCubic(ImVec2(left - 3.0f * k, tTop), ImVec2(left - 13.0f * k, (tTop + bBot) * 0.5f - sp), ImVec2(left - 13.0f * k, (tTop + bBot) * 0.5f + sp),
                       ImVec2(left - 3.0f * k, bBot), ink, 2.2f);
    for (int l = 0; l < 5; ++l) {
        dl->AddLine(ImVec2(left, tBot - float(l) * sp), ImVec2(right, tBot - float(l) * sp), grid, 1.1f);
        dl->AddLine(ImVec2(left, bBot - float(l) * sp), ImVec2(right, bBot - float(l) * sp), grid, 1.1f);
    }

    // armure de la mesure courante
    int8_t key = keySig;
    if (!score.measures.empty()) {
        auto m = std::upper_bound(score.measures.begin(), score.measures.end(), currentTick, [](uint64_t t, const MeasureBar& b) { return t < b.endTick; });
        key = (m == score.measures.end() ? score.measures.back() : *m).keySig;
    }
    if (mf) {
        detail::glyph(dl, mf, 0xE050, left + sp * 0.6f, tBot - sp, sp, ink);   // clé de Sol (sur la 2e ligne)
        detail::glyph(dl, mf, 0xE062, left + sp * 0.6f, bBot - 3 * sp, sp, ink);   // clé de Fa (4e ligne)
    } else {
        detail::trebleClef(dl, left + sp * 1.6f, tBot, sp, ink);
        detail::bassClef(dl, left + sp * 1.6f, bBot, sp, ink);
    }
    const float keyX = left + sp * 4.0f;
    detail::keySignature(dl, mf, keyX, tBot, sp, StaffClef::Treble, key, ink);
    detail::keySignature(dl, mf, keyX, bBot, sp, StaffClef::Bass, key, ink);
    float x0 = keyX + float(std::abs(int(key))) * sp * 0.95f + sp * 1.2f;
    // chiffrage de la mesure courante
    if (!score.measures.empty()) {
        auto m = std::upper_bound(score.measures.begin(), score.measures.end(), currentTick, [](uint64_t t, const MeasureBar& b) { return t < b.endTick; });
        const MeasureBar& mb = m == score.measures.end() ? score.measures.back() : *m;
        char nb[8], db[8];
        std::snprintf(nb, sizeof(nb), "%u", unsigned(mb.numerator));
        std::snprintf(db, sizeof(db), "%u", unsigned(mb.denominator));
        for (float bottom : {tBot, bBot}) {
            for (int row = 0; row < 2; ++row) {
                const char* d = row ? db : nb;
                const float y = bottom - (row ? 1.0f : 3.0f) * sp;
                if (mf) {
                    float xx = x0;
                    for (const char* c = d; *c; ++c) { detail::glyph(dl, mf, ImWchar(0xE080 + (*c - '0')), xx, y, sp, ink); xx += sp * 1.6f; }
                } else {
                    ImFont* tf = st.text ? st.text : ImGui::GetFont();
                    dl->AddText(tf, sp * 2.2f, ImVec2(x0, y - sp * 1.1f), ink, d);
                }
            }
        }
        x0 += sp * (mb.numerator >= 10 || mb.denominator >= 10 ? 3.6f : 2.2f);
    }
    x0 += sp * 0.6f;
    const float width = std::max(60.0f, right - x0);

    if (chordName && chordName[0]) {
        ImFont* tf = st.text ? st.text : ImGui::GetFont();
        const float fs = tf->FontSize * 1.25f;
        ImVec2 ts = tf->CalcTextSizeA(fs, FLT_MAX, 0, chordName);
        dl->AddText(tf, fs, ImVec2(right - ts.x - 6 * k, origin.y + 6 * k), playing, chordName);
    }
    if (score.measures.empty()) return;

    const float pxTick = st.pxPerQuarter * k / float(std::max<uint16_t>(1, score.tpq));
    const float headX = x0 + width * 0.22f;
    const float scroll = std::max(0.0f, float(currentTick) * pxTick - (headX - x0));
    auto X = [&](uint64_t t) noexcept { return x0 + float(t) * pxTick - scroll; };
    // fenêtre visible, en ticks
    const uint64_t visA = uint64_t(std::max(0.0f, (scroll - 60 * k) / pxTick));
    const uint64_t visB = uint64_t((scroll + width + 60 * k) / pxTick);

    dl->PushClipRect(ImVec2(x0 - 4.0f, origin.y), ImVec2(right, origin.y + size.y), true);
    {
        auto m = std::upper_bound(score.measures.begin(), score.measures.end(), visA, [](uint64_t t, const MeasureBar& b) { return t < b.endTick; });
        ImFont* tf = st.text ? st.text : ImGui::GetFont();
        for (; m != score.measures.end() && m->startTick <= visB; ++m) {
            const float bx = X(m->endTick);
            dl->AddLine(ImVec2(bx, tTop), ImVec2(bx, bBot), ink, 1.3f);
            char lab[16];
            std::snprintf(lab, sizeof(lab), "%u", m->measureIndex + 2);
            dl->AddText(tf, tf->FontSize * 0.8f, ImVec2(bx + 3.0f, tTop - sp * 2.2f), grid, lab);
        }
    }

    const uint64_t g = score.grid();
    const uint64_t stepQ = score.quantize(hl.stepTick);
    auto renderStaff = [&](const std::vector<NoteCluster>& cl, const std::vector<BeamGroup>& beams, StaffClef clef, float bottom) {
        const int bs = clef == StaffClef::Treble ? 30 : 18;
        const float rx = sp * 0.62f, ry = sp * 0.44f, stem = sp * 3.3f;
        auto Y = [&](int step) { return bottom - float(step - bs) * sp * 0.5f; };
        auto cx = [&](const NoteCluster& c) { return X(c.qStartTick) + rx + 2.0f; };
        auto first = std::lower_bound(cl.begin(), cl.end(), visA > 16 * g ? visA - 16 * g : 0, [](const NoteCluster& c, uint64_t t) { return c.qStartTick < t; });
        for (auto it = first; it != cl.end() && it->qStartTick <= visB; ++it) {
            const NoteCluster& c = *it;
            const float x = cx(c);
            const bool isPlaying = currentTick >= c.qStartTick && currentTick < c.qStartTick + uint64_t(c.durSixteenths) * g;
            const bool isStep = hl.active && hl.waiting && c.qStartTick == stepQ;
            ImU32 col = isPlaying && !hl.active ? playing : ink;
            int prev = -999;
            bool shifted = false;
            for (const auto& n : c.notes) {
                shifted = std::abs(n.diatonicStep - prev) == 1 && !shifted;
                prev = n.diatonicStep;
                const float nx = x + (shifted ? rx * 1.85f : 0.0f), ny = Y(n.diatonicStep);
                for (int s = bs - 2; s >= n.diatonicStep; s -= 2) dl->AddLine(ImVec2(nx - rx * 1.5f, Y(s)), ImVec2(nx + rx * 1.5f, Y(s)), ink, 1.1f);
                for (int s = bs + 10; s <= n.diatonicStep; s += 2) dl->AddLine(ImVec2(nx - rx * 1.5f, Y(s)), ImVec2(nx + rx * 1.5f, Y(s)), ink, 1.1f);
                ImU32 nc = col;
                if (isStep && hl.expected.has(n.midiNote) && !n.tieFromPrev) nc = hl.held.has(n.midiNote) ? cOk : cExpected;
                detail::noteHead(dl, mf, ImVec2(nx, ny), rx, ry, sp, c.durSixteenths, nc);
                if (c.dotted) dl->AddCircleFilled(ImVec2(nx + rx * 1.65f, ny - ((n.diatonicStep - bs) % 2 == 0 ? sp * 0.25f : 0.f)), sp * 0.16f, nc, 8);
                if (n.showAccidental) detail::accidental(dl, mf, nx - rx * 2.2f, ny, sp, n.accidental, nc);
                if (n.tieToNext) {
                    const float nx2 = X(c.qStartTick + uint64_t(c.durSixteenths) * g) + 2.0f;
                    const float d = c.stemDir < 0 ? +1.0f : -1.0f;
                    dl->AddBezierCubic(ImVec2(nx + rx * 0.6f, ny + d * ry * 0.9f), ImVec2((nx + nx2) * 0.5f, ny + d * sp * 1.35f),
                                       ImVec2((nx + nx2) * 0.5f, ny + d * sp * 1.35f), ImVec2(nx2 + rx * 0.6f, ny + d * ry * 0.9f), nc, 1.4f);
                }
            }
            if (c.durSixteenths < 16 && c.beamGroupId < 0) {
                const float yMin = Y(c.maxStep), yMax = Y(c.minStep);
                const float sx = c.stemDir < 0 ? x + rx * 0.9f : x - rx * 0.9f;
                const float y0 = c.stemDir < 0 ? yMax : yMin;
                const float y1 = (c.stemDir < 0 ? yMin : yMax) + float(c.stemDir) * stem;
                dl->AddLine(ImVec2(sx, y0), ImVec2(sx, y1), col, 1.5f);
                if (c.durSixteenths <= 3 && c.durSixteenths != 4) {
                    const bool sixteenth = c.durSixteenths == 1;
                    if (mf) detail::glyph(dl, mf, c.stemDir < 0 ? (sixteenth ? 0xE242 : 0xE240) : (sixteenth ? 0xE243 : 0xE241), sx - 0.7f, y1, sp, col);
                    else {
                        const float fd = float(-c.stemDir);
                        for (int f = 0; f < (sixteenth ? 2 : 1); ++f) {
                            const float yy = y1 + fd * sp * 0.8f * float(f);
                            dl->AddBezierCubic(ImVec2(sx, yy), ImVec2(sx + sp * 0.9f, yy + fd * sp * 0.8f), ImVec2(sx + sp * 0.8f, yy + fd * sp * 1.8f),
                                               ImVec2(sx + sp * 0.2f, yy + fd * sp * 2.2f), col, 1.8f);
                        }
                    }
                }
            }
        }
        // ligatures (groupes visibles seulement)
        for (const auto& bg : beams) {
            const auto& a = cl[bg.firstClusterIdx];
            const auto& b = cl[bg.lastClusterIdx];
            if (b.qStartTick < visA || a.qStartTick > visB) continue;
            const float off = bg.stemDir < 0 ? rx * 0.9f : -rx * 0.9f;
            const float x1 = cx(a) + off, x2 = cx(b) + off;
            float y1 = Y(bg.stemDir < 0 ? a.maxStep : a.minStep) + float(bg.stemDir) * stem;
            float y2 = Y(bg.stemDir < 0 ? b.maxStep : b.minStep) + float(bg.stemDir) * stem;
            // toutes les hampes doivent atteindre la poutre : on la décale au besoin
            const float dx = std::max(1.0f, x2 - x1);
            const float slope = std::clamp((y2 - y1) / dx, -0.25f, 0.25f);
            float shift = 0;
            for (size_t q = bg.firstClusterIdx; q <= bg.lastClusterIdx; ++q) {
                const auto& c = cl[q];
                const float sx = cx(c) + off;
                const float need = Y(bg.stemDir < 0 ? c.maxStep : c.minStep) + float(bg.stemDir) * stem * 0.85f;
                const float by = y1 + slope * (sx - x1);
                if (bg.stemDir < 0) shift = std::min(shift, need - by);
                else shift = std::max(shift, need - by);
            }
            y1 += shift;
            y2 = y1 + slope * dx;
            const float th = sp * 0.42f, od = float(-bg.stemDir);
            ImVec2 quad[4] = {{x1, y1}, {x2, y2}, {x2, y2 + od * th}, {x1, y1 + od * th}};
            dl->AddConvexPolyFilled(quad, 4, ink);
            for (size_t q = bg.firstClusterIdx; q <= bg.lastClusterIdx; ++q) {
                const auto& c = cl[q];
                const float sx = cx(c) + off, by = y1 + slope * (sx - x1);
                dl->AddLine(ImVec2(sx, Y(bg.stemDir < 0 ? c.minStep : c.maxStep)), ImVec2(sx, by), ink, 1.5f);
                if (c.durSixteenths == 1) {
                    const float sub = od * th * 1.6f;
                    float ex;
                    if (q < bg.lastClusterIdx && cl[q + 1].durSixteenths == 1) ex = cx(cl[q + 1]) + off;
                    else if (q < bg.lastClusterIdx) ex = std::min(sx + sp * 1.2f, (sx + cx(cl[q + 1]) + off) * 0.5f);
                    else ex = sx - sp * 1.1f;
                    ImVec2 sq[4] = {{sx, by + sub}, {ex, y1 + slope * (ex - x1) + sub}, {ex, y1 + slope * (ex - x1) + sub + od * th}, {sx, by + sub + od * th}};
                    if (ex < sx) { std::swap(sq[0], sq[1]); std::swap(sq[2], sq[3]); }
                    dl->AddConvexPolyFilled(sq, 4, ink);
                }
            }
        }
    };
    renderStaff(score.trebleClusters, score.trebleBeams, StaffClef::Treble, tBot);
    renderStaff(score.bassClusters, score.bassBeams, StaffClef::Bass, bBot);

    // fausses notes tenues : têtes rouges au curseur
    const float cX = X(currentTick);
    if (hl.active && !hl.wrong.empty()) {
        for (int n = 0; n < 128; ++n) {
            if (!hl.wrong.has(uint8_t(n))) continue;
            const auto s = theory::spellMidiNote(uint8_t(n), key);
            const bool tr = n >= 60;
            const float bottom = tr ? tBot : bBot;
            const int bs = tr ? 30 : 18;
            const float y = bottom - float(s.absoluteStep() - bs) * sp * 0.5f;
            const float wx = cX + sp * 3.4f;   // à droite des notes attendues
            for (int ls = bs - 2; ls >= s.absoluteStep(); ls -= 2) dl->AddLine(ImVec2(wx - sp, bottom - float(ls - bs) * sp * 0.5f), ImVec2(wx + sp * 1.3f, bottom - float(ls - bs) * sp * 0.5f), cWrong, 1.1f);
            for (int ls = bs + 10; ls <= s.absoluteStep(); ls += 2) dl->AddLine(ImVec2(wx - sp, bottom - float(ls - bs) * sp * 0.5f), ImVec2(wx + sp * 1.3f, bottom - float(ls - bs) * sp * 0.5f), cWrong, 1.1f);
            detail::noteHead(dl, mf, ImVec2(wx, y), sp * 0.62f, sp * 0.44f, sp, 4, cWrong);
            if (!s.inKey) detail::accidental(dl, mf, wx - sp * 1.4f, y, sp, s.accidental, cWrong);
        }
    }
    if (cX >= x0 && cX <= right) dl->AddLine(ImVec2(cX, tTop - sp), ImVec2(cX, bBot + sp), hl.active && hl.waiting ? cExpected : cursor, 1.8f);
    dl->PopClipRect();
}

}  // namespace audio::ui

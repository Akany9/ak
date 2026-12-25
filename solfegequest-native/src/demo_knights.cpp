// Démonstration : S. Prokofiev, « Danse des chevaliers » (Roméo et Juliette op. 64, n° 13), version orchestrale.
// Notes et tempos : fichier MIDI de Pierre Gouin (Les Éditions Outremontaises, 2017, IMSLP PMLP79478, CC BY-SA 4.0),
// six pistes de registration d'orgue, embarquées dans assets/knights.json (voir tools/knights_extract.py). Les tempos
// d'origine (ralentis, trio plus lent) sont gardés : les temps sont exprimés en noires à 100 bpm.
// Orchestration réalisée ici, section par section : thème aux violons et aux cors sur l'ostinato des basses (violoncelles,
// contrebasses, bassons, trombones, timbales, grosse caisse), trio à la flûte sur les cordes et la harpe, intermède en
// 3/4 aux cordes avec la mélodie à la flûte et au célesta, montée aux cors, final en tutti avec cymbales et tam-tam.
#include <algorithm>
#include <cmath>
#include <map>
#include <string>
#include <vector>

#include "assets.hpp"
#include "catalog.hpp"
#include "project.hpp"

namespace sq {
void applyPatch(Track& t, const Patch& pt);

namespace {

struct N { double t, d; int m, v; };

// sélection dans une piste du MIDI : toutes les notes, la voix supérieure, les autres, la basse (< ré3), sans la basse
enum Sel { ALL, TOP, LOW, BASS, NOBASS };
enum Ins { VLN, STR, VC, CB, FL, CL, BSN, HN, TPT, TBN, BRS, HARP, CEL, TIMP, PERC, kInsCount };

struct InsDef { const char* name; const char* inst; int lo, hi; float vol, pan, rev; const char* color; };
const InsDef kIns[kInsCount] = {
    {"Violons", "violin", 55, 100, 0.7f, -0.45f, 0.34f, "#b8455a"},
    {"Altos et cordes", "strings", 43, 88, 0.6f, -0.1f, 0.34f, "#a8566a"},
    {"Violoncelles", "cello", 36, 72, 0.7f, 0.3f, 0.32f, "#8e3a52"},
    {"Contrebasses", "cbass", 28, 55, 0.72f, 0.45f, 0.3f, "#6e2a40"},
    {"Flûtes", "flute", 60, 96, 0.6f, -0.2f, 0.36f, "#6fa8c9"},
    {"Clarinettes", "clarinet", 50, 89, 0.56f, 0.1f, 0.34f, "#5a8fb0"},
    {"Bassons", "bassoon", 34, 70, 0.6f, 0.2f, 0.32f, "#4e7896"},
    {"Cors", "horn", 41, 77, 0.58f, -0.3f, 0.4f, "#c99a3c"},
    {"Trompettes", "trumpet", 55, 84, 0.5f, 0.25f, 0.38f, "#d9b04a"},
    {"Trombones et tuba", "trombone", 34, 67, 0.56f, 0.35f, 0.38f, "#b0862e"},
    {"Cuivres (accords)", "brass", 45, 79, 0.46f, 0.15f, 0.4f, "#a87c2a"},
    {"Harpe", "harp", 28, 96, 0.55f, -0.6f, 0.38f, "#c9a96e"},
    {"Célesta", "celesta", 64, 100, 0.4f, -0.5f, 0.42f, "#9a8fc9"},
    {"Timbales", "timpani", 38, 57, 0.62f, 0.05f, 0.36f, "#7a5a3a"},
    {"Percussions (grosse caisse, cymbales, tam-tam)", "kit-orch", 0, 127, 0.62f, 0.0f, 0.4f, "#5a5a6a"},
};

struct Use { int trk; Sel sel; Ins ins; float vel; };
struct Hit { double beat; int note; int vel; };   // percussion ponctuelle (temps du MIDI)
struct Section {
    const char* name;
    double b0, b1;    // bornes en noires du MIDI d'origine
    std::vector<Use> uses;
    bool drive = false;   // timbales et grosse caisse sur l'ostinato de la basse (piste 3)
    float driveVel = 1.f;
    float lift = 1.f;     // nuance des passages doux (le MIDI d'orgue y est très bas : 60-75)
};

// pistes du MIDI (0-5) : 0 accords et mélodie, 1 réduction complète, 2 basse en octaves, 3 mélodie du trio et des
// montées, 4 intermède et tutti, 5 contre-chant aigu
std::vector<Section> sections() {
    return {
        {"Les chevaliers — thème", 0, 72,
         {{0, TOP, VLN, 1.f}, {0, TOP, HN, 0.8f}, {0, LOW, STR, 0.85f}, {0, LOW, CL, 0.6f}, {1, BASS, VC, 0.95f},
          {1, BASS, BSN, 0.8f}, {2, ALL, CB, 1.f}, {2, ALL, TBN, 0.75f}}, true, 0.85f},
        {"Les chevaliers — passage piano", 72, 88,
         {{0, TOP, FL, 0.95f}, {0, TOP, VLN, 0.8f}, {0, LOW, CL, 0.8f}, {1, LOW, STR, 0.7f}, {2, ALL, VC, 0.9f}, {2, ALL, CB, 0.75f},
          {2, ALL, BSN, 0.7f}}},
        {"Les chevaliers — reprise", 88, 128,
         {{0, TOP, VLN, 1.f}, {0, TOP, HN, 0.85f}, {0, LOW, STR, 0.9f}, {0, LOW, CL, 0.6f}, {1, BASS, VC, 0.95f},
          {1, BASS, BSN, 0.8f}, {2, ALL, CB, 1.f}, {2, ALL, TBN, 0.8f}}, true, 0.9f},
        {"Les chevaliers — fortissimo", 128, 184,
         {{0, TOP, VLN, 1.f}, {0, TOP, TPT, 0.85f}, {0, TOP, HN, 0.9f}, {0, LOW, STR, 0.95f}, {0, LOW, BRS, 0.8f},
          {1, BASS, VC, 1.f}, {1, BASS, BSN, 0.85f}, {2, ALL, CB, 1.f}, {2, ALL, TBN, 0.95f}}, true, 1.f},
        {"Trio — Juliette (flûte)", 184, 264,
         {{3, ALL, FL, 1.f}, {3, TOP, CEL, 0.45f}, {0, ALL, CL, 0.85f}, {1, NOBASS, STR, 0.75f}, {1, NOBASS, HARP, 0.6f},
          {1, BASS, VC, 0.8f}, {1, BASS, CB, 0.6f}}, false, 1.f, 1.3f},
        {"Retour du thème", 264, 293,
         {{0, TOP, VLN, 1.f}, {0, TOP, TPT, 0.75f}, {0, TOP, HN, 0.85f}, {0, LOW, STR, 0.9f}, {3, ALL, FL, 0.85f}, {3, ALL, CL, 0.7f},
          {1, BASS, VC, 0.95f}, {1, BASS, BSN, 0.85f}, {2, ALL, CB, 1.f}, {2, ALL, TBN, 0.9f}}, true, 0.95f},
        {"Intermède en 3/4", 293, 341,
         {{4, TOP, VLN, 0.95f}, {4, TOP, FL, 0.6f}, {4, LOW, STR, 0.8f}, {4, LOW, HARP, 0.55f}, {4, BASS, VC, 0.95f}, {4, BASS, CB, 0.6f}}, false, 1.f, 1.3f},
        {"Intermède — la mélodie à la flûte", 341, 389,
         {{5, ALL, FL, 1.1f}, {5, ALL, CEL, 0.5f}, {4, NOBASS, STR, 0.85f}, {4, NOBASS, HARP, 0.6f}, {4, BASS, VC, 0.95f}, {4, BASS, BSN, 0.7f}}, false, 1.f, 1.3f},
        {"Intermède — reprise", 389, 432,
         {{4, TOP, VLN, 0.95f}, {4, TOP, CL, 0.6f}, {4, LOW, STR, 0.8f}, {4, LOW, HARP, 0.55f}, {4, BASS, VC, 0.95f}, {4, BASS, CB, 0.6f}}, false, 1.f, 1.3f},
        {"Montée aux cors", 432, 472,
         {{3, ALL, HN, 1.f}, {1, NOBASS, STR, 0.85f}, {1, BASS, VC, 0.95f}, {1, BASS, CB, 0.8f}, {4, NOBASS, CL, 0.7f}, {4, BASS, BSN, 0.8f}}},
        {"Final — tutti", 472, 520,
         {{0, TOP, VLN, 1.f}, {0, TOP, TPT, 0.9f}, {5, ALL, FL, 0.9f}, {3, ALL, HN, 0.95f}, {0, LOW, STR, 0.95f}, {4, NOBASS, BRS, 0.75f},
          {1, BASS, VC, 1.f}, {1, BASS, BSN, 0.9f}, {2, ALL, CB, 1.f}, {2, ALL, TBN, 1.f}}, true, 1.f},
    };
}

// cymbales, tam-tam, roulements (temps du MIDI) : entrées des sections fortes et accords finaux
const Hit kHits[] = {
    {0, 57, 110},   {88, 57, 96},   {128, 57, 120}, {128, 53, 70}, {176, 52, 90},  {183, 57, 112}, {264, 51, 70},
    {288, 57, 118}, {464, 52, 80},  {471, 40, 90},  {472, 57, 124}, {496, 57, 124}, {496, 53, 90}, {504, 57, 127},
    {504, 53, 120}, {504, 36, 127},
};

int fold(int m, int lo, int hi) {
    while (m < lo) m += 12;
    while (m > hi) m -= 12;
    return m;
}

// voix supérieure / autres voix : à chaque départ, la note la plus aiguë va en haut
void splitTop(const std::vector<N>& in, std::vector<N>& top, std::vector<N>& low) {
    std::map<long, std::vector<const N*>> byT;
    for (auto& n : in) byT[std::lround(n.t * 96)].push_back(&n);
    for (auto& [k, v] : byT) {
        const N* hi = *std::max_element(v.begin(), v.end(), [](const N* a, const N* b) { return a->m < b->m; });
        for (const N* n : v) (n == hi ? top : low).push_back(*n);
    }
}

}  // namespace

Project knightsDemo() {
    Project P;
    P.name = "Danse des chevaliers — Prokofiev (orchestre)";
    P.bpm = 100;
    P.tsNum = 4;
    P.tsDen = 4;
    P.keyRoot = 4;
    P.keyMode = "min";
    P.masterVol = 0.8f;

    std::vector<std::vector<N>> trk;
    std::vector<double> map;   // noire du MIDI → noire du projet
    try {
        json j = json::parse(asset(Asset::Knights).view());
        const double q = j.value("q", 96.0);
        for (auto& st : j["staves"]) {
            trk.emplace_back();
            for (auto& n : st) trk.back().push_back({n[0].get<double>() / q, n[1].get<double>() / q, n[2].get<int>(), n[3].get<int>()});
        }
        for (auto& m : j["map"]) map.push_back(m.get<double>() / q);
    } catch (...) {
        return P;
    }
    if (trk.size() < 6 || map.empty()) return P;
    auto at = [&](double b) {   // conversion des bornes (interpolation linéaire entre deux noires)
        const double i = std::clamp(b, 0.0, double(map.size() - 1));
        const size_t k = size_t(i);
        if (k + 1 >= map.size()) return map.back() + (b - double(map.size() - 1)) * (map.back() - map[map.size() - 2]);
        return map[k] + (i - double(k)) * (map[k + 1] - map[k]);
    };

    // sélections de chaque piste
    std::vector<std::vector<N>> sel[5];
    for (auto& s : sel) s.resize(trk.size());
    for (size_t k = 0; k < trk.size(); ++k) {
        sel[ALL][k] = trk[k];
        splitTop(trk[k], sel[TOP][k], sel[LOW][k]);
        for (const N& n : trk[k]) (n.m < 50 ? sel[BASS][k] : sel[NOBASS][k]).push_back(n);
    }

    P.tracks.reserve(kInsCount);
    for (int i = 0; i < kInsCount; ++i) {
        const InsDef& d = kIns[i];
        Track t;
        t.id = newId('t');
        t.name = d.name;
        Patch pt;
        pt.name = d.name;
        pt.inst = d.inst;
        pt.fx = {{"rev", d.rev}};
        applyPatch(t, pt);
        t.vol = d.vol;
        t.pan = d.pan;
        t.color = d.color;
        t.colorSet = true;
        P.tracks.push_back(std::move(t));
    }

    json marks = json::array();
    int mc = 0;
    for (const Section& sec : sections()) {
        const double s0 = at(sec.b0), s1 = std::max(at(sec.b1), s0 + 1);
        marks.push_back({{"t", s0}, {"c", mc++ % 6}, {"n", sec.name}});
        std::vector<Region> regs(kInsCount);
        auto add = [&](Ins ins, Note x) {
            Region& r = regs[ins];
            for (auto it = r.notes.rbegin(); it != r.notes.rend() && it->t >= x.t - 1e-6; ++it)   // replis d'octave : pas de doublon
                if (std::fabs(it->t - x.t) < 1e-6 && it->m == x.m) return;
            r.notes.push_back(x);
        };
        for (const Use& u : sec.uses) {
            const InsDef& d = kIns[u.ins];
            const float lift = sec.lift;
            for (const N& n : sel[u.sel][size_t(u.trk)]) {
                if (n.t < s0 - 1e-6 || n.t >= s1 - 1e-6) continue;
                Note x;
                x.t = n.t - s0;
                x.d = std::min(n.d, s1 - n.t);
                x.m = fold(n.m, d.lo, d.hi);
                x.v = std::clamp(int(std::lround(n.v * u.vel * lift)), 1, 127);
                add(u.ins, x);
            }
        }
        if (sec.drive) {   // ostinato : timbale sur la note grave de la piste 2, grosse caisse au même instant
            std::map<long, const N*> low;
            for (const N& n : trk[2]) {
                if (n.t < s0 - 1e-6 || n.t >= s1 - 1e-6) continue;
                auto& p = low[std::lround(n.t * 96)];
                if (!p || n.m < p->m) p = &n;
            }
            for (auto& [k, n] : low) {
                Note x;
                x.t = n->t - s0;
                x.d = std::min(0.9, n->d);
                x.m = fold(n->m, kIns[TIMP].lo, kIns[TIMP].hi);
                x.v = std::clamp(int(std::lround(n->v * 0.85f * sec.driveVel)), 1, 127);
                add(TIMP, x);
                x.m = 36;
                x.v = std::clamp(int(std::lround(n->v * 0.62f * sec.driveVel)), 1, 127);
                add(PERC, x);
            }
        }
        for (const Hit& h : kHits) {
            const double t = at(h.beat);
            if (t < s0 - 1e-6 || t >= s1 - 1e-6) continue;
            Note x;
            x.t = t - s0;
            x.d = 2;
            x.m = h.note;
            x.v = h.vel;
            add(PERC, x);
        }
        for (int i = 0; i < kInsCount; ++i) {
            Region& r = regs[size_t(i)];
            if (r.notes.empty()) continue;
            std::sort(r.notes.begin(), r.notes.end(), [](const Note& a, const Note& b) { return a.t < b.t || (a.t == b.t && a.m < b.m); });
            r.id = newId('r');
            r.name = sec.name;
            r.s = s0;
            r.len = r.ll = s1 - s0;
            P.tracks[size_t(i)].regions.push_back(std::move(r));
        }
    }
    P.extra["markers"] = marks;
    P.loopE = 16;
    return P;
}

}  // namespace sq

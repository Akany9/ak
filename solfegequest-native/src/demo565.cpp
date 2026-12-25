// Démonstration : J.-S. Bach, Toccata et fugue en ré mineur BWV 565 (domaine public), version orchestrale complète.
// Notes : les trois portées de l'orgue (main droite, main gauche, pédalier) d'après le MIDI du Mutopia Project
// (édition Bach-Gesellschaft, 1867, domaine public ; voir tools/bwv565_extract.py), embarquées dans assets/bwv565.json.
// Orchestration réalisée ici : chaque section répartit les voix entre cordes, bois, cuivres, harpe, célesta, chœurs et
// orgue (échos cordes/bois de la toccata, exposition de la fugue aux cordes, épisodes aux bois, tutti à l'entrée du
// pédalier, chœurs et cuivres dans les accords de la coda). Les registres sont ramenés dans l'étendue de chaque instrument.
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

enum Part { RH_ALL, RH_TOP, RH_LOW, LH_ALL, LH_TOP, LH_LOW, PED, CHORDS, ALL };
enum Ins { ORG, VLN, STR, VC, CB, HARP, FL, CL, BSN, HN, TPT, TBN, BRS, CEL, CH, CHM, kInsCount };

struct InsDef { const char* name; const char* inst; int lo, hi; float vol, pan, rev; const char* color; };
const InsDef kIns[kInsCount] = {
    {"Orgue d'église", "pipeorg", 24, 96, 0.5f, 0.0f, 0.45f, "#8e6a3c"},
    {"Violons", "violin", 55, 100, 0.72f, -0.45f, 0.38f, "#b8455a"},
    {"Altos et cordes", "strings", 43, 93, 0.62f, -0.1f, 0.38f, "#a8566a"},
    {"Violoncelles", "cello", 36, 76, 0.7f, 0.3f, 0.36f, "#8e3a52"},
    {"Contrebasses", "cbass", 28, 60, 0.7f, 0.45f, 0.34f, "#6e2a40"},
    {"Harpe", "harp", 24, 103, 0.55f, -0.6f, 0.4f, "#c9a96e"},
    {"Flûtes", "flute", 60, 96, 0.58f, -0.2f, 0.36f, "#6fa8c9"},
    {"Clarinettes", "clarinet", 50, 91, 0.58f, 0.1f, 0.36f, "#5a8fb0"},
    {"Bassons", "bassoon", 34, 75, 0.6f, 0.2f, 0.34f, "#4e7896"},
    {"Cors", "horn", 41, 77, 0.56f, -0.3f, 0.42f, "#c99a3c"},
    {"Trompettes", "trumpet", 54, 82, 0.5f, 0.25f, 0.4f, "#d9b04a"},
    {"Trombones", "trombone", 40, 72, 0.55f, 0.35f, 0.4f, "#b0862e"},
    {"Cuivres (tutti)", "brass", 40, 84, 0.5f, 0.15f, 0.42f, "#a87c2a"},
    {"Célesta", "celesta", 60, 108, 0.42f, -0.5f, 0.45f, "#9a8fc9"},
    {"Chœur", "choir", 55, 81, 0.6f, -0.15f, 0.5f, "#c8b49a"},
    {"Chœur d'hommes", "choirm", 40, 67, 0.6f, 0.15f, 0.5f, "#a89478"},
};

struct Use { Part part; Ins ins; float vel; };
struct Section {
    const char* name;
    int bar0, bar1;   // mesures (1 = première), bar1 exclue
    std::vector<Use> uses;
    int echo = 0;     // 1 : alternance mesure par mesure entre deux groupes (échos), voir build
};

std::vector<Section> sections() {
    return {
        {"Toccata — Adagio", 1, 4, {{RH_ALL, VLN, 1.f}, {RH_ALL, FL, 0.85f}, {RH_TOP, TPT, 0.8f}, {LH_ALL, VC, 1.f}, {LH_ALL, BSN, 0.85f}, {LH_ALL, HN, 0.75f},
                                     {PED, CB, 1.f}, {PED, TBN, 0.9f}, {CHORDS, BRS, 0.9f}, {ALL, ORG, 0.75f}}},
        {"Toccata — Prestissimo, échos", 4, 11, {}, 1},
        {"Toccata — Récitatif", 11, 16, {{RH_ALL, VLN, 0.95f}, {RH_TOP, HARP, 0.6f}, {LH_ALL, VC, 0.9f}, {PED, CB, 0.95f}}},
        {"Toccata — Arpèges sur la pédale", 16, 22, {{RH_ALL, VLN, 0.9f}, {RH_TOP, CL, 0.65f}, {RH_TOP, CEL, 0.5f}, {LH_ALL, HN, 0.8f}, {PED, CB, 1.f}, {PED, BSN, 0.8f}}},
        {"Toccata — Crescendo", 22, 28, {{RH_ALL, VLN, 1.f}, {RH_ALL, FL, 0.8f}, {LH_ALL, STR, 0.95f}, {LH_ALL, VC, 0.85f}, {PED, CB, 1.f}, {ALL, ORG, 0.6f}}},
        {"Toccata — Cadence au pédalier", 28, 30, {{RH_ALL, BRS, 0.95f}, {RH_ALL, STR, 0.9f}, {LH_ALL, HN, 0.9f}, {LH_ALL, VC, 0.9f}, {PED, CB, 1.f}, {PED, TBN, 1.f},
                                                   {PED, BSN, 0.85f}, {CHORDS, CH, 0.9f}, {CHORDS, CHM, 0.9f}, {ALL, ORG, 0.8f}}},
        {"Fugue — Exposition (cordes)", 30, 40, {{RH_TOP, VLN, 0.9f}, {RH_LOW, STR, 0.85f}, {LH_TOP, STR, 0.85f}, {LH_LOW, VC, 0.9f}, {PED, CB, 0.9f}}},
        {"Fugue — Les bois", 40, 52, {{RH_TOP, FL, 0.9f}, {RH_LOW, CL, 0.85f}, {LH_TOP, HN, 0.7f}, {LH_LOW, BSN, 0.85f}, {LH_ALL, HARP, 0.35f}}},
        {"Fugue — Entrée du pédalier (tutti)", 52, 58, {{RH_TOP, VLN, 1.f}, {RH_TOP, TPT, 0.7f}, {RH_LOW, STR, 0.95f}, {LH_ALL, VC, 0.95f}, {LH_ALL, HN, 0.75f},
                                                        {PED, CB, 1.f}, {PED, TBN, 0.9f}, {ALL, ORG, 0.55f}}},
        {"Fugue — Épisode du violon", 58, 74, {{RH_TOP, VLN, 0.9f}, {RH_LOW, STR, 0.8f}, {RH_TOP, CEL, 0.35f}, {LH_ALL, VC, 0.85f}, {LH_ALL, HARP, 0.45f}}},
        {"Fugue — Épisode grave", 74, 86, {{RH_ALL, FL, 0.85f}, {LH_TOP, CL, 0.85f}, {LH_LOW, BSN, 0.85f}, {LH_LOW, VC, 0.7f}, {PED, CB, 0.9f}}},
        {"Fugue — Pédalier et cuivres", 86, 97, {{RH_TOP, VLN, 0.95f}, {RH_TOP, TPT, 0.75f}, {RH_LOW, HN, 0.85f}, {LH_TOP, STR, 0.9f}, {LH_LOW, VC, 0.9f},
                                                 {PED, TBN, 0.95f}, {PED, CB, 1.f}, {ALL, ORG, 0.5f}}},
        {"Fugue — Dialogue cordes et bois", 97, 109, {{RH_TOP, FL, 0.85f}, {RH_TOP, VLN, 0.85f}, {RH_LOW, CL, 0.85f}, {LH_TOP, STR, 0.85f}, {LH_LOW, VC, 0.9f},
                                                       {LH_LOW, BSN, 0.7f}, {PED, CB, 0.95f}}},
        {"Fugue — Strette (tutti)", 109, 128, {{RH_TOP, VLN, 1.f}, {RH_TOP, TPT, 0.8f}, {RH_LOW, STR, 0.95f}, {RH_LOW, HN, 0.8f}, {LH_TOP, STR, 0.9f},
                                               {LH_LOW, VC, 0.95f}, {LH_LOW, BSN, 0.8f}, {PED, CB, 1.f}, {PED, TBN, 0.95f}, {CHORDS, BRS, 0.85f}, {ALL, ORG, 0.6f}}},
        {"Coda — Recitativo", 128, 134, {{RH_ALL, VLN, 1.f}, {RH_ALL, FL, 0.8f}, {LH_ALL, VC, 0.95f}, {PED, CB, 1.f}, {CHORDS, BRS, 0.9f}, {ALL, ORG, 0.65f}}},
        {"Coda — Presto", 134, 137, {{RH_ALL, VLN, 1.f}, {RH_ALL, FL, 0.85f}, {RH_ALL, CL, 0.75f}, {LH_ALL, STR, 0.95f}, {PED, CB, 1.f}}},
        {"Coda — Adagissimo, final", 137, 144, {{RH_ALL, VLN, 1.f}, {RH_ALL, FL, 0.85f}, {RH_TOP, TPT, 0.9f}, {LH_ALL, STR, 1.f}, {LH_ALL, VC, 0.95f},
                                                {LH_ALL, HN, 0.9f}, {PED, CB, 1.f}, {PED, TBN, 1.f}, {PED, BSN, 0.85f}, {CHORDS, CH, 1.f}, {CHORDS, CHM, 1.f},
                                                {CHORDS, BRS, 0.95f}, {ALL, ORG, 0.85f}}},
    };
}

// voix supérieure / inférieures d'une portée : à chaque départ, la note la plus aiguë va en haut
void splitTop(const std::vector<N>& in, std::vector<N>& top, std::vector<N>& low) {
    std::map<long, std::vector<const N*>> byT;
    for (auto& n : in) byT[std::lround(n.t * 96)].push_back(&n);
    for (auto& [k, v] : byT) {
        const N* hi = *std::max_element(v.begin(), v.end(), [](const N* a, const N* b) { return a->m < b->m; });
        for (const N* n : v) (n == hi ? top : low).push_back(*n);
    }
}

int fold(int m, int lo, int hi) {
    while (m < lo) m += 12;
    while (m > hi) m -= 12;
    return m;
}

}  // namespace

Project bachToccataDemo() {
    Project P;
    P.name = "Toccata et fugue en ré mineur BWV 565 (orchestre)";
    P.bpm = 76;
    P.tsNum = 4;
    P.tsDen = 4;
    P.keyRoot = 2;
    P.keyMode = "min";
    P.masterVol = 0.82f;
    // les trois portées de l'orgue
    std::vector<N> st[3];
    try {
        json j = json::parse(asset(Asset::Bwv565).view());
        const double q = j.value("q", 96.0);
        for (size_t k = 0; k < 3 && k < j["staves"].size(); ++k)
            for (auto& n : j["staves"][k]) st[k].push_back({n[0].get<double>() / q, n[1].get<double>() / q, n[2].get<int>(), n[3].get<int>()});
    } catch (...) {
        return P;
    }
    std::vector<N> part[ALL + 1];
    part[RH_ALL] = st[0];
    part[LH_ALL] = st[1];
    part[PED] = st[2];
    splitTop(st[0], part[RH_TOP], part[RH_LOW]);
    splitTop(st[1], part[LH_TOP], part[LH_LOW]);
    for (int k = 0; k < 3; ++k) part[ALL].insert(part[ALL].end(), st[k].begin(), st[k].end());
    {   // accords : départs où au moins 4 notes sonnent ensemble (toutes portées)
        std::map<long, std::vector<const N*>> byT;
        for (auto& n : part[ALL]) byT[std::lround(n.t * 96)].push_back(&n);
        for (auto& [k, v] : byT)
            if (v.size() >= 4)
                for (const N* n : v) part[CHORDS].push_back(*n);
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
        const double s0 = (sec.bar0 - 1) * 4.0, s1 = (sec.bar1 - 1) * 4.0;
        marks.push_back({{"t", s0}, {"c", mc++ % 6}, {"n", sec.name}});
        std::vector<Use> uses = sec.uses;
        std::vector<Region> regs(kInsCount);
        auto put = [&](const Use& u, double from, double to) {
            const InsDef& d = kIns[u.ins];
            Region& r = regs[u.ins];
            for (const N& n : part[u.part]) {
                if (n.t < from - 1e-6 || n.t >= to - 1e-6) continue;
                Note x;
                x.t = n.t - s0;
                x.d = std::min(n.d, s1 - n.t);
                x.m = fold(n.m, d.lo, d.hi);
                x.v = std::clamp(int(std::lround(n.v * u.vel)), 1, 127);
                bool dup = false;   // replis d'octave : pas deux fois la même note au même instant
                for (auto it = r.notes.rbegin(); it != r.notes.rend() && it->t >= x.t - 1e-6; ++it)
                    if (std::fabs(it->t - x.t) < 1e-6 && it->m == x.m) { dup = true; break; }
                if (!dup) r.notes.push_back(x);
            }
        };
        if (sec.echo) {   // échos : mesures paires aux cordes, impaires aux bois (et inversement), comme deux claviers
            for (int b = sec.bar0; b < sec.bar1; ++b) {
                const double f = (b - 1) * 4.0, t = b * 4.0;
                const bool strings = (b - sec.bar0) % 2 == 0;
                put({RH_ALL, strings ? VLN : FL, strings ? 1.f : 0.8f}, f, t);
                put({LH_ALL, strings ? STR : CL, strings ? 0.95f : 0.8f}, f, t);
                put({PED, CB, 0.9f}, f, t);
            }
        }
        for (const Use& u : uses) put(u, s0, s1);
        for (int i = 0; i < kInsCount; ++i) {
            Region& r = regs[i];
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

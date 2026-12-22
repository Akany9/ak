// Montage façon Premiere / After Effects : marqueurs, ripple, ciseau, expressions, motifs liés, hauteur des clips.
#include <cassert>
#include <cmath>
#include <cstdio>

#include "montage.hpp"

using namespace sq;
using namespace sq::montage;

static Project base() {
    Project P;
    P.tsNum = 4;
    Track t;
    t.id = "t1";
    Region r;
    r.id = "r1";
    r.s = 0;
    r.len = r.ll = 8;
    r.notes = {{0, 1, 60, 90}, {2, 2, 64, 90}, {4, 1, 67, 90}, {6, 1, 72, 90}};
    t.regions.push_back(r);
    Region r2;
    r2.id = "r2";
    r2.s = 8;
    r2.len = r2.ll = 4;
    r2.notes = {{0, 1, 48, 80}};
    t.regions.push_back(r2);
    P.tracks.push_back(t);
    return P;
}

int main() {
    // marqueurs
    {
        Project P = base();
        addMarker(P, 4);
        addMarker(P, 2, 3, "Erreur");
        addMarker(P, 4);   // doublon ignoré
        auto m = markers(P);
        assert(m.size() == 2 && m[0].t == 2 && m[0].c == 3 && m[0].n == "Erreur");
        assert(nextMarker(P, 2, 1) == 4 && nextMarker(P, 2, -1) < 0 && nextMarker(P, 5, -1) == 4);
        assert(removeMarkerNear(P, 2.1, 0.25) && markers(P).size() == 1);
        assert(!removeMarkerNear(P, 7, 0.25));
    }
    // insertion avec décalage : la mesure insérée au temps 4 pousse notes, régions, marqueurs, boucle
    {
        Project P = base();
        addMarker(P, 6);
        P.loopS = 4;
        P.loopE = 8;
        rippleInsert(P, 4, 4);
        Region* r = P.region("r1");
        assert(r->len == 12 && r->notes[2].t == 8 && r->notes[1].t == 2);
        assert(P.region("r2")->s == 12);
        assert(markers(P)[0].t == 10 && P.loopS == 8 && P.loopE == 12);
    }
    // suppression avec raccord : retirer [2, 4) resserre tout
    {
        Project P = base();
        addMarker(P, 3);
        addMarker(P, 9);
        rippleDelete(P, 2, 4);
        Region* r = P.region("r1");
        assert(r->len == 6 && r->notes.size() == 3);
        assert(r->notes[1].m == 67 && r->notes[1].t == 2 && r->notes[2].t == 4);
        assert(P.region("r2")->s == 6);
        auto m = markers(P);
        assert(m.size() == 1 && m[0].t == 7);
        // plage couvrant une région entière : elle disparaît
        rippleDelete(P, 6, 10);
        assert(!P.region("r2"));
    }
    // ciseau : la blanche à 2 coupée au temps 3 donne deux noires
    {
        Project P = base();
        Region* r = P.region("r1");
        assert(razorNotes(*r, 3) == 1 && r->notes.size() == 5);
        assert(r->notes[1].d == 1 && r->notes[4].t == 3 && r->notes[4].d == 1);
    }
    // expressions
    {
        Region r;
        r.len = 8;
        r.notes = {{0, 2, 60, 90}, {0, 2, 64, 90}, {0, 2, 67, 90}};   // accord de do plaqué (blanche)
        arpeggiate(r, {}, 0.5, 0);
        assert(r.notes[0].t == 0 && r.notes[1].t == 0.5 && r.notes[2].t == 1 && r.notes[2].d == 0.5);
        Region a;
        a.notes = {{0, 0.5, 60, 90}, {1, 0.5, 62, 90}, {2, 0.5, 64, 90}};
        legato(a, {});
        assert(a.notes[0].d == 1 && a.notes[1].d == 1 && a.notes[2].d == 0.5);
        invert(a, {});
        assert(a.notes[1].m == 58 && a.notes[2].m == 56);
        retrograde(a, {});
        assert(a.notes[2].t == 0 && a.notes[0].t == 1.5);
        velocityRamp(a, {}, 40, 120);
        assert(a.notes[2].v == 40 && a.notes[0].v == 120);
        Region h = a;
        humanize(h, {}, 0.02, 8, 7);
        for (size_t i = 0; i < h.notes.size(); ++i) assert(std::fabs(h.notes[i].t - a.notes[i].t) <= 0.02 + 1e-12 && std::abs(h.notes[i].v - a.notes[i].v) <= 8);
        Region st;
        st.notes = {{0, 1, 60, 90}, {0, 1, 64, 90}};
        strum(st, {}, 0.05);
        assert(st.notes[1].t == 0.05);
        Region q;
        q.notes = {{0.9, 1, 60, 90}, {2.6, 1, 62, 90}};
        assert(snapToMarkers(q, {}, {{5, 0, ""}, {7, 0, ""}}, 4, 0.25) == 1 && q.notes[0].t == 1 && q.notes[1].t == 2.6);
    }
    // mains
    {
        assert(handPlays(0, 40) && handPlays(1, 60) && !handPlays(1, 59) && handPlays(2, 59) && !handPlays(2, 72));
    }
    // motifs liés
    {
        Project P = base();
        std::string link = duplicateLinked(P, "r1", "r9", "L1");
        assert(link == "L1" && linkCount(P, "L1") == 2 && P.region("r9")->s == 8);
        P.region("r1")->notes[0].m = 61;
        assert(propagateLinked(P, "r1") == 1 && P.region("r9")->notes[0].m == 61);
        assert(propagateLinked(P, "r1") == 0);
        makeUnique(P, "r9");
        P.region("r1")->notes[0].m = 62;
        assert(propagateLinked(P, "r1") == 0 && P.region("r9")->notes[0].m == 61);
    }
    // hauteur des clips : bande (vitesse) et décalage granulaire (temps conservé)
    {
        const int N = 44100;
        std::vector<float> pcm(static_cast<size_t>(N));
        for (int i = 0; i < N; ++i) pcm[size_t(i)] = float(std::sin(2 * 3.14159265358979 * 220 * i / 44100.0));
        auto freqOf = [&](double ratio, bool lock) {   // passages par zéro montants sur 0,2 s
            int z = 0;
            float prev = clipSample(pcm, 4000, ratio, lock);
            for (int i = 4001; i < 4000 + 8820; ++i) {
                float x = clipSample(pcm, i, ratio, lock);
                if (prev < 0 && x >= 0) ++z;
                prev = x;
            }
            return z / 0.2;
        };
        double f0 = freqOf(1, true), ft = freqOf(std::pow(2, 12 / 12.0), false), fl = freqOf(std::pow(2, 7 / 12.0), true);
        std::printf("clip : %.0f Hz, bande +12 : %.0f Hz, temps conservé +7 : %.0f Hz\n", f0, ft, fl);
        assert(std::fabs(f0 - 220) < 10 && std::fabs(ft - 440) < 15 && std::fabs(fl - 329.6) < 25);
        Region r;
        r.extra["semis"] = 3.5;
        r.extra["lockTempo"] = false;
        auto c = clipPitch(r);
        assert(c.semis == 3.5 && !c.lockTempo && clipPitch(Region{}).lockTempo);
    }
    {   // reprises : |: 0 … [1. 12–16 :|] [2. 16 …  (mesures de 4)
        Project P;
        assert(addVolta(P, 0, 16, 4));
        assert(!addVolta(P, 8, 20, 4));   // chevauche
        assert(!addVolta(P, 30, 32, 4));  // 1re fois plus longue que la reprise
        auto o = playOrder(voltas(P), 0, 24);
        assert(o.size() == 3 && o[0].a == 0 && o[0].b == 16 && o[1].a == 0 && o[1].b == 12 && o[2].a == 16 && o[2].b == 24);
        assert(std::fabs(playedLength(voltas(P), 0, 24) - 36) < 1e-9);
        // départ dans la 2e fois : aucune reprise
        assert(playOrder(voltas(P), 17, 24).size() == 1);
        // deux reprises à la suite
        assert(addVolta(P, 20, 28, 2));
        assert(std::fabs(playedLength(voltas(P), 0, 32) - (32 + 12 + 6)) < 1e-9);
        // insérer une mesure dans la 1re reprise : tout glisse
        rippleInsert(P, 4, 4);
        auto v = voltas(P);
        assert(v.size() == 2 && v[0].s == 0 && v[0].e == 20 && v[0].v1 == 4 && v[1].s == 24 && v[1].e == 32);
        rippleDelete(P, 24, 34);   // coupe la seconde reprise : invalide, retirée
        assert(voltas(P).size() == 1);
        assert(removeVoltaAt(P, 21) && voltas(P).empty());
    }
    {   // quantification de la prise
        double t = 1.07, d = 0.43;
        quantizeTake(t, d, 0.25, 1);
        assert(std::fabs(t - 1.0) < 1e-9 && std::fabs(d - 0.5) < 1e-9);
        t = 1.1; d = 0.1;
        quantizeTake(t, d, 0.5, 0.5);
        assert(std::fabs(t - 1.05) < 1e-9 && std::fabs(d - 0.3) < 1e-9);
        t = 2.13; d = 0.2;
        quantizeTake(t, d, 0, 1);
        assert(t == 2.13 && d == 0.2);
    }
    {   // calques de réglage
        Project P;
        setAdjusts(P, {{4, 8, 12, 0.5, "", true}, {6, 10, -2, 1, "t2", true}, {0, 2, 5, 1, "", false}});
        auto v = adjusts(P);
        assert(v.size() == 3);
        int m = 60, vel = 100;
        applyAdjust(v, "t1", 5, true, m, vel);
        assert(m == 72 && vel == 50);
        m = 60; vel = 100;
        applyAdjust(v, "t2", 7, true, m, vel);   // deux calques empilés
        assert(m == 70 && vel == 50);
        m = 60; vel = 100;
        applyAdjust(v, "t1", 1, true, m, vel);   // calque désactivé
        assert(m == 60 && vel == 100);
        m = 36; vel = 100;
        applyAdjust(v, "t1", 4, false, m, vel);  // batterie : la hauteur ne bouge pas
        assert(m == 36 && vel == 50);
        rippleInsert(P, 5, 3);
        v = adjusts(P);
        assert(v[1].s == 4 && v[1].e == 11 && v[2].s == 9 && v[2].e == 13);
    }
    std::printf("montage : ok\n");
    return 0;
}

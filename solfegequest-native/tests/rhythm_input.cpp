// Tests : saisie rythmique (motifs, hauteurs, insertion, silences, classement des durées).
#include <cmath>
#include <cstdio>
#include <vector>

#include "rhythm_input.hpp"

using namespace sq::rin;

static int fails = 0;
#define CHECK(c, ...)                                     \
    do {                                                  \
        if (!(c)) {                                       \
            std::fprintf(stderr, "[ECHEC] " __VA_ARGS__);   \
            std::fputc('\n', stderr);                     \
            ++fails;                                      \
        }                                                 \
    } while (0)

static bool near(double a, double b) { return std::fabs(a - b) < 1e-9; }

int main() {
    // 1. motifs
    {
        auto r = parseRhythm("4 8 8 | 4. 8 r4 t8 t8 t8 16~8 2.. q16 x16");
        CHECK(r.error.empty() && r.vals.size() == 14, "analyse : %s (%zu)", r.error.c_str(), r.vals.size());
        if (r.vals.size() == 14) {
            CHECK(near(r.vals[0].beats(), 1) && near(r.vals[1].beats(), 0.5), "noire, croche");
            CHECK(near(r.vals[3].beats(), 1.5) && near(r.vals[4].beats(), 0.5), "noire pointée");
            CHECK(r.vals[5].rest && near(r.vals[5].beats(), 1), "soupir");
            CHECK(near(r.vals[6].beats() * 3, 1) && r.vals[6].tuplet == 3, "triolet de croches");
            CHECK(r.vals[9].tie && near(r.vals[9].beats(), 0.25), "liaison");
            CHECK(near(r.vals[11].beats(), 3.5), "blanche double pointée");
            CHECK(near(r.vals[12].beats(), 0.2) && near(r.vals[13].beats() * 6, 1), "quintolet, sextolet");
        }
        CHECK(!parseRhythm("4 7").error.empty() && !parseRhythm("4x").error.empty() && !parseRhythm("8...").error.empty(), "erreurs");
        CHECK(parseRhythm("").vals.empty() && parseRhythm("").error.empty(), "vide");
        CHECK(toText(parseRhythm("r8 t16 4.~ x16").vals) == "r8 t16 4.~ x16", "texte : %s", toText(parseRhythm("r8 t16 4.~ x16").vals).c_str());
        for (auto& p : patterns()) {
            auto x = parseRhythm(p.text);
            CHECK(x.error.empty() && !x.vals.empty(), "motif « %s »", p.name);
            // chaque motif occupe un nombre entier de doubles croches de triolet (pas de reste flottant)
            double t = totalBeats(x.vals) * 60;
            CHECK(std::fabs(t - std::round(t)) < 1e-6, "durée motif %s", p.name);
        }
        CHECK(near(totalBeats(parseRhythm("t8 t8 t8").vals), 1) && near(totalBeats(parseRhythm("x16 x16 x16 x16 x16 x16").vals), 1), "nolets = 1 temps");
    }
    // 2. hauteurs
    {
        auto p = parsePitches("do4 ré mi fa sol la si do");
        CHECK(p.error.empty() && p.groups.size() == 8, "gamme : %s", p.error.c_str());
        int want[] = {60, 62, 64, 65, 67, 69, 71, 72};
        for (int i = 0; i < 8 && i < int(p.groups.size()); ++i) CHECK(p.groups[size_t(i)][0] == want[i], "gamme %d : %d", i, p.groups[size_t(i)][0]);
        auto q = parsePitches("C#5 Bb3 sib fa#2 re5 b3 eb4 ab4 60 _ do-1");
        int w2[] = {73, 58, 58, 42, 74, 59, 63, 68, 60, 60, 0};
        CHECK(q.error.empty() && q.groups.size() == 11, "lettres : %s (%zu)", q.error.c_str(), q.groups.size());
        for (int i = 0; i < 11 && i < int(q.groups.size()); ++i) CHECK(q.groups[size_t(i)][0] == w2[i], "lettres %d : %d", i, q.groups[size_t(i)][0]);
        auto c = parsePitches("[do4 mi sol] [sol3 si ré] la", 60);
        CHECK(c.error.empty() && c.groups.size() == 3 && c.groups[0] == Group({60, 64, 67}) && c.groups[1] == Group({55, 59, 62}) && c.groups[2][0] == 57,
              "accords : %s", c.error.c_str());
        auto u = parsePitches("sol4 do", 60);
        CHECK(u.groups.size() == 2 && u.groups[1][0] == 72, "octave la plus proche (sol4 → do5)");
        auto acc = parsePitches("do\xe2\x99\xaf" "4 mi\xe2\x99\xad" "4");
        CHECK(acc.error.empty() && acc.groups.size() == 2 && acc.groups[0][0] == 61 && acc.groups[1][0] == 63, "♯ ♭ unicode");
        CHECK(!parsePitches("do4 xyz").error.empty() && !parsePitches("[do mi").error.empty() && !parsePitches("200").error.empty(), "erreurs hauteurs");
    }
    // 3. construction : liaisons, silences, cycle des hauteurs
    {
        auto b = build(parseRhythm("8 8 r4 4~8 8").vals, parsePitches("do4 mi").groups, 2.0);
        CHECK(b.notes.size() == 4 && near(b.end, 6), "construction (%zu notes, fin %.3f)", b.notes.size(), b.end);
        if (b.notes.size() == 4) {
            CHECK(near(b.notes[0].t, 2) && b.notes[0].m == 60 && near(b.notes[1].t, 2.5) && b.notes[1].m == 64, "croches");
            CHECK(near(b.notes[2].t, 4) && near(b.notes[2].d, 1.5) && b.notes[2].m == 60, "note liée : t=%.3f d=%.3f m=%d", b.notes[2].t, b.notes[2].d, b.notes[2].m);
            CHECK(near(b.notes[3].t, 5.5) && b.notes[3].m == 64, "après la liaison : reprise du cycle");
        }
        auto ch = build(parseRhythm("2").vals, parsePitches("[do4 mi sol]").groups, 0);
        CHECK(ch.notes.size() == 3 && near(ch.notes[2].d, 2), "accord posé");
        auto rh = build(parseRhythm("4 4").vals, {}, 0);
        CHECK(rh.notes.empty() && near(rh.end, 2), "sans hauteur : rien de posé");
    }
    // 4. insertion : remplacer, insérer (décalage), superposer
    {
        std::vector<NoteV> base = {{0, 1, 60}, {1, 2, 62}, {3, 1, 64}, {4, 1, 65}};
        auto b = build(parseRhythm("8 8").vals, parsePitches("sol4 la").groups, 1.5);
        auto r = base;
        double need = apply(r, b, Mode::Replace);
        CHECK(r.size() == 6 && near(r[1].d, 0.5) && r[2].m == 67 && r[3].m == 69 && near(need, 5), "remplacer (%zu)", r.size());
        auto rep2 = base;
        apply(rep2, build(parseRhythm("2").vals, parsePitches("do5").groups, 3), Mode::Replace);
        CHECK(rep2.size() == 3 && rep2.back().m == 72, "remplacer efface les notes recouvertes");
        auto ins = base;
        need = apply(ins, b, Mode::Insert);
        CHECK(ins.size() == 6 && near(ins[4].t, 4) && near(ins[5].t, 5) && near(ins[1].d, 0.5) && near(need, 6), "insérer décale (%.2f %.2f)", ins[4].t, ins[5].t);
        auto mg = base;
        apply(mg, b, Mode::Merge);
        CHECK(mg.size() == 6 && near(mg[1].d, 2), "superposer");
    }
    // 5. gamme
    {
        CHECK(snapToScale(61, 0, false) == 62 && snapToScale(66, 0, false) == 67 && snapToScale(64, 0, false) == 64, "do majeur");
        CHECK(snapToScale(64, 9, true) == 64 && snapToScale(61, 9, true) == 62, "la mineur");
        CHECK(snapToScale(70, 7, false) == 71, "sol majeur : la♯ → si");
    }
    // 6. affichage : classement des durées et silences
    {
        auto a = classify(1.5);
        CHECK(a.base == 1 && a.dots == 1 && a.exact, "noire pointée");
        auto t = classify(1.0 / 3);
        CHECK(t.base == 0.5 && t.tuplet == 3 && t.exact, "croche de triolet");
        auto d = classify(0.45);
        CHECK(d.base == 0.5 && d.dots == 0 && !d.exact, "croche jouée courte");
        auto full = restsFor(4, 8, 4, 4);
        CHECK(full.size() == 1 && near(full[0].beats, 4), "pause de mesure");
        auto g = restsFor(4.5, 8, 4, 4);   // demi-soupir, soupir, blanche
        CHECK(g.size() == 3 && near(g[0].beats, 0.5) && near(g[1].beats, 1) && near(g[2].beats, 2), "décomposition (%zu)", g.size());
        auto h = restsFor(1, 3, 0, 4);     // pas de blanche sur le 2e temps : soupir + soupir
        CHECK(h.size() == 2 && near(h[0].beats, 1) && near(h[1].beats, 1), "alignement");
        auto w = restsFor(0, 3, 0, 3);
        CHECK(w.size() == 1 && near(w[0].beats, 3), "mesure 3/4 entière");
    }
    if (fails) { std::fprintf(stderr, "%d échec(s)\n", fails); return 1; }
    std::puts("rhythm_input : OK");
    return 0;
}

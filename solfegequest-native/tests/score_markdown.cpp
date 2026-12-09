// Tests : partition en texte (analyse, armure, octaves, rythmes, silences, nolets, reprises, erreurs, écriture).
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "score_markdown.hpp"

using namespace sq::smd;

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
static std::string dump(const Doc& d) {
    std::string o;
    for (auto& i : d.issues) o += "[" + std::to_string(i.pos) + "] " + i.msg + "\n";
    return o;
}
static std::vector<PlayNote> play(const char* txt, Options o = {}) {
    auto d = parse(txt, o);
    return d.secs.empty() ? std::vector<PlayNote>{} : notesOf(d.secs[0]);
}

int main() {
    // 1. Au clair de la lune : en-tête, rythmes conservés, octaves proches, barres justes
    {
        const char* t = "---\ntitre: Au clair de la lune\ntempo: 100\nmesure: 4/4\ntonalité: do majeur\nclé: sol\n---\n"
                        "## Mélodie (piano)\ndo4(noire) do do ré | mi(blanche) ré | do(noire) mi ré ré | do(ronde) |\n";
        auto d = parse(t, {});
        CHECK(d.issues.empty(), "lune : %s", dump(d).c_str());
        CHECK(d.h.title == "Au clair de la lune" && near(d.h.tempo, 100) && d.h.tsNum == 4 && d.h.keyRoot == 0 && d.h.hasClef, "en-tête");
        CHECK(d.secs.size() == 1 && d.secs[0].name == "Mélodie" && d.secs[0].inst == "piano", "section");
        auto n = notesOf(d.secs[0]);
        int want[] = {60, 60, 60, 62, 64, 62, 60, 64, 62, 62, 60};
        double dur[] = {1, 1, 1, 1, 2, 2, 1, 1, 1, 1, 4};
        CHECK(n.size() == 11, "11 notes (%zu)", n.size());
        double tt = 0;
        for (size_t i = 0; i < n.size() && i < 11; ++i) {
            CHECK(n[i].m == want[i] && near(n[i].d, dur[i]) && near(n[i].t, tt), "note %zu : %d %.2f @%.2f", i, n[i].m, n[i].d, n[i].t);
            tt += dur[i];
        }
        CHECK(near(d.secs[0].end, 16) && d.secs[0].bars.size() == 4, "fin et barres");
    }
    // 2. octaves : la plus proche (quarte), chiffres, ' et , ; clé de départ
    {
        auto n = play("do4 sol do' si, fa5 si do,,");
        int want[] = {60, 55, 72, 59, 77, 83, 60};
        CHECK(n.size() == 7, "octaves (%zu)", n.size());
        for (size_t i = 0; i < n.size() && i < 7; ++i) CHECK(n[i].m == want[i], "octave %zu : %d", i, n[i].m);
        Options fa;
        fa.clef = Clef::Fa;
        CHECK(play("do", fa)[0].m == 48 && play("sol", fa)[0].m == 55, "clé de fa : départ près du ré3");
        CHECK(play("do")[0].m == 72 && play("mi")[0].m == 76 && play("fa")[0].m == 65, "clé de sol : départ près du si4");
        Options ut; ut.clef = Clef::Ut3;
        CHECK(play("do", ut)[0].m == 60, "clé d'ut 3");
    }
    // 3. altérations, armure, report dans la mesure, bécarre
    {
        Options g; g.keyRoot = 7;   // sol majeur : fa#
        auto n = play("fa4 sol fa= fa | fa sib la", g);
        int want[] = {66, 67, 65, 65, 66, 70, 69};
        for (size_t i = 0; i < n.size() && i < 7; ++i) CHECK(n[i].m == want[i], "armure %zu : %d", i, n[i].m);
        auto u = play("do#4 ré\xe2\x99\xad mi\xe2\x99\xae C#5 Bb3");
        int w2[] = {61, 61, 64, 73, 58};
        for (size_t i = 0; i < u.size() && i < 5; ++i) CHECK(u[i].m == w2[i], "symboles %zu : %d", i, u[i].m);
        auto d = parse("---\ntonalité: sib majeur\n---\nsi4 mi", {});
        CHECK(d.issues.empty() && notesOf(d.secs[0])[0].m == 70 && notesOf(d.secs[0])[1].m == 75, "tonalité d'en-tête : %s", dump(d).c_str());
    }
    // 4. rythmes : noms, abréviations, chiffres, points, silences
    {
        auto d = parse("do4(croche pointée) ré(double croche) mi(n) fa(4.) sol(8) soupir la(b..) | -(c) si(dc) - do(r)", {});
        auto& e = d.secs[0].evs;
        CHECK(e.size() == 11, "événements (%zu) %s", e.size(), dump(d).c_str());
        if (e.size() == 11) {
            double dd[] = {0.75, 0.25, 1, 1.5, 0.5, 1, 3.5, 0.5, 0.25, 0.25, 4};
            for (int i = 0; i < 11; ++i) CHECK(near(e[size_t(i)].d, dd[i]), "durée %d : %.3f", i, e[size_t(i)].d);
            CHECK(e[5].rest() && e[7].rest() && e[9].rest(), "silences");
        }
        CHECK(near(parseDur("Blanche double pointée"), 3.5) && near(parseDur("croche double pointee"), 0.875) && near(parseDur("double-croche"), 0.25), "noms");
        CHECK(parseDur("noir") == 0 && parseDur("7") == 0, "durées invalides");
        auto p = parse("pause | demi-pause soupir demi-soupir quart-de-soupir quart-de-soupir |", {});
        CHECK(p.issues.empty() && near(p.secs[0].evs[0].d, 4), "pause = mesure : %s", dump(p).c_str());
    }
    // 5. accords, liaisons, nolets, reprises, nuances, articulations
    {
        auto n = play("[do4 mi sol](blanche) [sol3 si ré](blanche)");
        CHECK(n.size() == 6 && n[0].m == 60 && n[2].m == 67 && n[3].m == 55 && n[5].m == 62 && near(n[3].t, 2), "accords");
        auto l = play("do4(blanche)~ do(croche) ré | mi(ronde)~ | mi(noire)");
        CHECK(l.size() == 3 && near(l[0].d, 2.5) && near(l[2].d, 5) && l[2].m == 64, "liaisons (%zu)", l.size());
        auto t = parse("triolet{do4 ré mi}(croche) fa(noire) triolet(noire){sol la si} | sextolet(double croche){do ré mi fa sol la} quintolet(double croche){do si la sol fa} sol(blanche) |", {});
        CHECK(t.issues.empty(), "nolets : %s", dump(t).c_str());
        auto& e = t.secs[0].evs;
        CHECK(e.size() == 19 && near(e[1].t, 1.0 / 3) && near(e[3].t, 1) && near(e[4].d, 2.0 / 3) && near(e[7].d, 1.0 / 6) && near(e[13].d, 0.2), "durées des nolets");
        auto r = play("|: do4 ré :| mi {fa sol}x2");
        int wr[] = {60, 62, 60, 62, 64, 65, 67, 65, 67};
        CHECK(r.size() == 9, "reprises (%zu)", r.size());
        for (size_t i = 0; i < r.size() && i < 9; ++i) CHECK(r[i].m == wr[i] && near(r[i].t, double(i)), "reprise %zu", i);
        auto v = play("@pp do4 @f ré> mi!");
        CHECK(v[0].v == 40 && v[1].v == 126 && v[2].v == 106 && near(v[2].d, 0.5), "nuances et articulations");
    }
    // 6. mesures fausses, anacrouse, erreurs localisées
    {
        auto d = parse("sol4 | do(noire) ré mi | fa sol la si |", {});
        CHECK(d.errors() == 0 && d.issues.size() == 1 && d.issues[0].warning && d.issues[0].msg.find("Mesure 1 : 3 temps au lieu de 4") != std::string::npos, "mesure courte : %s", dump(d).c_str());
        CHECK(near(d.secs[0].anacrusis, 1), "anacrouse");
        auto e = parse("do4 xyz ré(noir) mi", {});
        CHECK(e.errors() == 2 && e.issues[0].pos == 4 && e.issues[1].pos == 11, "erreurs localisées : %s", dump(e).c_str());
        CHECK(notesOf(e.secs[0]).size() == 3, "on continue après une erreur");
        auto m = parse("---\nmesure: 3/4\n---\ndo4 ré mi | fa(blanche pointée) | sol(noire pointée) la(croche) si(noire) |", {});
        CHECK(m.issues.empty(), "3/4 : %s", dump(m).c_str());
    }
    // 7. aperçu pendant la saisie : parenthèse non fermée + complétion
    {
        std::string t = "do4(noire) ré(cro";
        Options o; o.cursor = t.size();
        auto d = parse(t, o);
        CHECK(d.issues.empty() && d.secs[0].evs.size() == 2 && d.secs[0].evs[1].pending && near(d.secs[0].evs[1].d, 0.5), "aperçu : %s", dump(d).c_str());
        CHECK(d.completion.pos == t.size() && d.completion.insert == "che)", "complétion « %s »", d.completion.insert.c_str());
        auto d2 = parse("mi4(double c", {});
        CHECK(d2.secs[0].evs[0].pending && near(d2.secs[0].evs[0].d, 0.25), "aperçu double croche");
        auto d3 = parse("mi4(", {});
        CHECK(d3.secs[0].evs[0].pending && near(d3.secs[0].evs[0].d, 1), "parenthèse vide : valeur courante");
        CHECK(completeDur("noire p") == "ointée", "complétion accentuée « %s »", completeDur("noire p").c_str());
    }
    // 8. sections et clés par piste ; commentaires
    {
        auto d = parse("# un commentaire\n## Chant (voix)\nsol4 la | si\n## Basse (contrebasse, clé de fa)\ndo sol\n", {});
        CHECK(d.issues.empty() && d.secs.size() == 2 && d.secs[1].clef == Clef::Fa && d.secs[1].hasClef && d.secs[1].inst == "contrebasse", "sections : %s", dump(d).c_str());
        CHECK(notesOf(d.secs[1])[0].m == 48, "basse en clé de fa");
    }
    // 9. écriture puis relecture : mêmes notes
    {
        struct Case { std::vector<PlayNote> n; double len; int ts, root; bool minor; };
        std::vector<Case> cases = {
            {{{0, 1, 60, 92}, {1, 0.5, 62, 92}, {1.5, 0.5, 64, 92}, {2, 2, 65, 92}, {4, 1.5, 67, 92}, {5.5, 0.5, 69, 92}, {6, 1, 71, 92}, {7, 1, 72, 92}}, 8, 4, 0, false},
            {{{0, 3, 66, 92}, {3, 2, 61, 92}, {6, 1.0 / 3, 74, 92}, {6 + 1.0 / 3, 1.0 / 3, 73, 92}, {6 + 2.0 / 3, 1.0 / 3, 71, 92}}, 8, 4, 2, false},
            {{{0.5, 2.5, 58, 92}, {3, 1, 62, 92}, {3, 1, 65, 92}, {4, 0.25, 63, 92}, {4.25, 0.25, 70, 92}, {5, 3, 46, 92}}, 8, 4, 5, false},
            {{{0, 1.5, 69, 92}, {1.5, 1.5, 68, 92}, {3, 3, 64, 92}}, 6, 3, 9, true},
        };
        for (size_t c = 0; c < cases.size(); ++c) {
            auto& C = cases[c];
            WriteOptions w; w.tsNum = C.ts; w.keyRoot = C.root; w.minor = C.minor;
            for (bool longN : {true, false}) {
                w.longNames = longN;
                std::string txt = write(C.n, C.len, w);
                Options o; o.tsNum = C.ts; o.keyRoot = C.root; o.minor = C.minor;
                auto d = parse(txt, o);
                auto back = d.secs.empty() ? std::vector<PlayNote>{} : notesOf(d.secs[0]);
                bool same = back.size() == C.n.size() && d.errors() == 0;
                for (size_t i = 0; same && i < back.size(); ++i)
                    same = back[i].m == C.n[i].m && near(back[i].t, C.n[i].t) && std::fabs(back[i].d - C.n[i].d) < 1e-6;
                CHECK(same, "aller-retour %zu (%s) :\n%s%s", c, longN ? "noms" : "chiffres", txt.c_str(), dump(d).c_str());
            }
        }
        WriteOptions w;
        std::string txt = write({{0, 1, 60, 92}, {1, 1, 62, 92}, {2, 2, 64, 92}}, 4, w);
        CHECK(txt == "do4(noire) ré mi(blanche) |\n", "texte lisible : « %s »", txt.c_str());
    }
    if (fails) { std::fprintf(stderr, "%d échec(s)\n", fails); return 1; }
    std::puts("score_markdown : OK");
    return 0;
}

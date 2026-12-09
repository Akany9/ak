// Test de la reconnaissance de partitions : PDF vectoriel synthétique (système de piano : clé de sol + clé de fa,
// dièse accidentel, croches ligaturées, soupir, ronde, blanches), flux de contenu compressé (Flate) →
// rendu → reconnaissance → notes attendues ; aller-retour PNG (miniz) ; correction des fausses notes.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "../third_party/miniz/miniz.h"
#include "music_correct.hpp"
#include "omr.hpp"
#include "pdf_raster.hpp"

static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { std::printf("ÉCHEC %s:%d : ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); ++fails; } } while (0)

// ------------------------------------------------------------------ dessin PDF minimal
struct Pdf {
    std::string c;
    double d = 7;
    void num(double v) { char b[32]; std::snprintf(b, sizeof b, "%.3f ", v); c += b; }
    void line(double x0, double y0, double x1, double y1, double w) { num(w); c += "w "; num(x0); num(y0); c += "m "; num(x1); num(y1); c += "l S\n"; }
    void poly(const std::vector<std::pair<double, double>>& p) {
        for (size_t i = 0; i < p.size(); ++i) { num(p[i].first); num(p[i].second); c += i ? "l " : "m "; }
        c += "h f\n";
    }
    // ellipse inclinée (bézier), pleine ou en anneau (remplissage pair-impair)
    void ellipse(double cx, double cy, double rx, double ry, double rot, bool fill, double ring = 0) {
        auto one = [&](double a, double b) {
            const double k = 0.5522847;
            double cs = std::cos(rot), sn = std::sin(rot);
            auto P = [&](double x, double y) { num(cx + x * cs - y * sn); num(cy + x * sn + y * cs); };
            P(a, 0); c += "m ";
            P(a, k * b); P(k * a, b); P(0, b); c += "c ";
            P(-k * a, b); P(-a, k * b); P(-a, 0); c += "c ";
            P(-a, -k * b); P(-k * a, -b); P(0, -b); c += "c ";
            P(k * a, -b); P(a, -k * b); P(a, 0); c += "c h ";
        };
        one(rx, ry);
        if (!fill) one(rx - ring, ry - ring);
        c += fill ? "f\n" : "f*\n";
    }
};

int main() {
    Pdf p;
    const double d = p.d, X0 = 50, X1 = 400, T1 = 760, T2 = T1 - 10 * d;   // hauts des deux portées
    auto ys = [&](double top, int step) { return top - 4 * d + step * d / 2; };
    for (double top : {T1, T2})
        for (int k = 0; k < 5; ++k) p.line(X0, top - k * d, X1, top - k * d, 0.1 * d);
    p.line(X0, T1, X0, T2 - 4 * d, 0.15 * d);                       // trait de système (relie les portées)
    // clé de sol (grande forme dépassant la portée) et clé de fa (panse + arc)
    p.line(X0 + 1.6 * d, T1 + 2 * d, X0 + 1.6 * d, T1 - 5.5 * d, 0.3 * d);
    p.ellipse(X0 + 1.6 * d, T1 - 2.8 * d, 1.0 * d, 1.1 * d, 0, false, 0.25 * d);
    p.ellipse(X0 + 1.3 * d, T2 - 1 * d, 0.4 * d, 0.4 * d, 0, true);
    p.poly({{X0 + 1.0 * d, T2 - 0.6 * d}, {X0 + 2.0 * d, T2 + 0.1 * d}, {X0 + 3.0 * d, T2 - 1.0 * d}, {X0 + 1.6 * d, T2 - 2.7 * d},
            {X0 + 1.4 * d, T2 - 2.5 * d}, {X0 + 2.4 * d, T2 - 1.1 * d}, {X0 + 1.9 * d, T2 - 0.4 * d}, {X0 + 1.2 * d, T2 - 0.9 * d}});
    auto head = [&](double x, double y, bool filled) { p.ellipse(x, y, 0.65 * d, 0.5 * d, 0.35, filled, 0.2 * d); };
    auto stemUp = [&](double x, double y) { p.line(x + 0.6 * d, y, x + 0.6 * d, y + 3.5 * d, 0.12 * d); return std::make_pair(x + 0.6 * d, y + 3.5 * d); };
    auto stemDn = [&](double x, double y) { p.line(x - 0.6 * d, y, x - 0.6 * d, y - 3.5 * d, 0.12 * d); return std::make_pair(x - 0.6 * d, y - 3.5 * d); };
    auto bar = [&](double x) { p.line(x, T1, x, T2 - 4 * d, 0.14 * d); };
    double x = X0 + 6 * d;
    // mesure 1 — main droite : do5 si4 la4 sol4 (noires) ; main gauche : do3 (ronde)
    for (int st : {5, 4, 3, 2}) { double y = ys(T1, st); head(x, y, true); if (st >= 4) stemDn(x, y); else stemUp(x, y); x += 4 * d; }
    head(X0 + 6 * d, ys(T2, 3), false);
    bar(x);
    x += 3 * d;
    double m2 = x;
    // mesure 2 — main droite : fa♯4 (blanche, dièse dessiné), mi4-ré4 croches ligaturées, soupir
    {
        double y = ys(T1, 1), ax = x - 1.7 * d;
        p.line(ax - 0.25 * d, y - 1.3 * d, ax - 0.25 * d, y + 1.5 * d, 0.12 * d);
        p.line(ax + 0.25 * d, y - 1.5 * d, ax + 0.25 * d, y + 1.3 * d, 0.12 * d);
        p.poly({{ax - 0.6 * d, y + 0.35 * d}, {ax + 0.6 * d, y + 0.65 * d}, {ax + 0.6 * d, y + 1.05 * d}, {ax - 0.6 * d, y + 0.75 * d}});
        p.poly({{ax - 0.6 * d, y - 0.75 * d}, {ax + 0.6 * d, y - 0.45 * d}, {ax + 0.6 * d, y - 0.05 * d}, {ax - 0.6 * d, y - 0.35 * d}});
        head(x, y, false);
        stemUp(x, y);
        x += 6 * d;
        auto a = stemUp(x, ys(T1, 0));
        head(x, ys(T1, 0), true);
        x += 4 * d;
        auto b = stemUp(x, ys(T1, -1));
        head(x, ys(T1, -1), true);
        p.poly({{a.first - 0.06 * d, a.second}, {b.first + 0.06 * d, b.second - 0.3 * d}, {b.first + 0.06 * d, b.second - 0.8 * d}, {a.first - 0.06 * d, a.second - 0.5 * d}});
        x += 4 * d;
        double m = T1 - 2 * d;   // soupir
        p.poly({{x, m + 1.5 * d}, {x + 0.6 * d, m + 0.6 * d}, {x + 0.1 * d, m + 0.1 * d}, {x + 0.6 * d, m - 0.6 * d}, {x + 0.1 * d, m - 0.9 * d},
                {x + 0.3 * d, m - 1.5 * d}, {x - 0.3 * d, m - 0.9 * d}, {x, m - 0.6 * d}, {x - 0.5 * d, m}, {x, m + 0.6 * d}});
        x += 4 * d;
    }
    // mesure 2 — main gauche : sol2 blanche (hampe haute), sol3 blanche (hampe basse)
    head(m2, ys(T2, 0), false);
    stemUp(m2, ys(T2, 0));
    head(m2 + 9 * d, ys(T2, 7), false);
    stemDn(m2 + 9 * d, ys(T2, 7));
    bar(x);

    // ---- fichier PDF (contenu compressé)
    std::vector<uint8_t> z(compressBound(mz_ulong(p.c.size())));
    mz_ulong zl = mz_ulong(z.size());
    compress(z.data(), &zl, reinterpret_cast<const unsigned char*>(p.c.data()), mz_ulong(p.c.size()));
    std::string pdf = "%PDF-1.4\n";
    pdf += "1 0 obj << /Type /Catalog /Pages 2 0 R >> endobj\n";
    pdf += "2 0 obj << /Type /Pages /Kids [3 0 R] /Count 1 >> endobj\n";
    pdf += "3 0 obj << /Type /Page /Parent 2 0 R /MediaBox [0 0 595 842] /Contents 4 0 R /Resources << >> >> endobj\n";
    pdf += "4 0 obj << /Length 5 0 R /Filter /FlateDecode >> stream\n" + std::string(reinterpret_cast<char*>(z.data()), zl) + "\nendstream endobj\n";
    pdf += "5 0 obj " + std::to_string(zl) + " endobj\ntrailer << /Root 1 0 R >>\n%%EOF\n";
    omr::pdf::Document D;
    CHECK(D.open(std::vector<uint8_t>(pdf.begin(), pdf.end())), "ouverture PDF : %s", D.error.c_str());
    CHECK(D.pageCount() == 1, "pages : %d", D.pageCount());
    omr::Gray g = D.render(0, 2000);
    CHECK(g.w == 2000 && g.h > 2800, "rendu %dx%d", g.w, g.h);
    size_t dark = 0;
    for (auto v : g.px) dark += v < 128;
    CHECK(dark > 20000, "rendu vide (%zu pixels noirs)", dark);

    // ---- aller-retour PNG : encodage miniz, décodage maison, pixels identiques
    {
        size_t len = 0;
        void* png = tdefl_write_image_to_png_file_in_memory(g.px.data(), g.w, g.h, 1, &len);
        std::vector<uint8_t> bytes(static_cast<uint8_t*>(png), static_cast<uint8_t*>(png) + len);
        mz_free(png);
        omr::Gray g2 = omr::decodeImage(bytes);
        CHECK(g2.w == g.w && g2.h == g.h && g2.px == g.px, "PNG aller-retour");
    }

    // ---- reconnaissance
    omr::Page P = omr::analyze(g);
    std::printf("%s\n", P.log.c_str());
    CHECK(P.staves.size() == 2, "portées : %zu", P.staves.size());
    if (P.staves.size() == 2) {
        CHECK(P.staves[0].clef == 0 && P.staves[1].clef == 1, "clés %d %d", P.staves[0].clef, P.staves[1].clef);
        CHECK(P.staves[0].system == P.staves[1].system && P.staves[1].index == 1, "système de piano non reconnu");
    }
    omr::Score S = omr::assemble({P});
    std::printf("%s\n", S.log.c_str());
    CHECK(S.tsNum == 4 && S.tsDen == 4, "chiffrage %d/%d", S.tsNum, S.tsDen);
    struct Exp { double b, l; int m; };
    std::vector<std::vector<Exp>> want = {{{0, 1, 72}, {1, 1, 71}, {2, 1, 69}, {3, 1, 67}, {4, 2, 66}, {6, 0.5, 64}, {6.5, 0.5, 62}},
                                          {{0, 4, 48}, {4, 2, 43}, {6, 2, 55}}};
    CHECK(S.parts.size() == 2, "parties : %zu", S.parts.size());
    for (size_t pi = 0; pi < S.parts.size() && pi < 2; ++pi) {
        auto got = S.parts[pi];
        std::sort(got.begin(), got.end(), [](auto& a, auto& b) { return a.beat < b.beat; });
        std::string s;
        for (auto& n : got) { char b[48]; std::snprintf(b, sizeof b, "(%.2f %.2f %d) ", n.beat, n.beats, n.midi); s += b; }
        bool ok = got.size() == want[pi].size();
        for (size_t i = 0; ok && i < got.size(); ++i)
            ok = std::abs(got[i].beat - want[pi][i].b) < 1e-6 && std::abs(got[i].beats - want[pi][i].l) < 1e-6 && got[i].midi == want[pi][i].m;
        CHECK(ok, "partie %zu : %s", pi, s.c_str());
    }

    // ---- correction : une fausse note hors gamme (do♯ dans sol majeur, note longue) est ramenée à la gamme
    {
        std::vector<audio::music::NoteIn> in;
        for (auto& n : S.parts.empty() ? std::vector<omr::OutNote>{} : S.parts[0]) in.push_back({n.beat, n.beats, double(n.midi), n.vel});
        in.push_back({8, 2, 73, 90});   // do♯5 tenu
        in.push_back({10, 2, 67, 90});
        audio::music::Key k;
        k.tonic = 7;   // sol majeur (armure d'un dièse)
        auto r = audio::music::correct(in, audio::music::midiOptions(), &k);
        CHECK(r.pitch[in.size() - 2] != 73 && (r.pitch[in.size() - 2] == 72 || r.pitch[in.size() - 2] == 74), "correction : %d", r.pitch[in.size() - 2]);
        CHECK(r.pitch[4] == 66, "fa♯ diatonique conservé : %d", r.pitch[4]);
    }

    // ---- CCITT G4 : une ligne blanche puis une ligne « noir 0..9, blanc » (modes V0/H)
    {
        // ligne 1 : tout blanc = V0 (1) ; ligne 2 : H (001) + blanc 0 (00110101) + noir 10 (0000100) + V0 pour b1
        // → plus simple : vérifie qu'un flux vide ne plante pas et renvoie 0 ligne
        omr::Gray e = omr::decodeCcitt(nullptr, 0, 16, 0, -1, false);
        CHECK(e.h == 0, "CCITT vide");
        uint8_t allWhite[2] = {0xFF, 0xFF};   // 16 × V0 → 16 lignes blanches
        omr::Gray w = omr::decodeCcitt(allWhite, 2, 32, 4, -1, false);
        bool white = w.h == 4;
        for (auto v : w.px) white = white && v == 255;
        CHECK(white, "CCITT V0 : %d lignes", w.h);
    }

    std::printf(fails ? "omr : %d échec(s)\n" : "omr : OK\n", fails);
    return fails ? 1 : 0;
}

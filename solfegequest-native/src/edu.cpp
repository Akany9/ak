// Éducation musicale de la 1.6, en C++ : voir edu.hpp.
#include "edu.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <map>
#include <random>

#include "../third_party/imgui/imgui_internal.h"
#include "app.hpp"
#include "assets.hpp"
#include "audio.hpp"
#include "catalog.hpp"
#include "icons.hpp"
#include "notation.hpp"
#include "skeuo.hpp"
#include "svgicons.hpp"
#include "theme.hpp"
#include "util.hpp"

namespace sq::edu {

using nota::Score;
using SeqEv = Audio::SeqEv;

// ======================================================================== données et progression
const json& data() {
    static json d;
    static bool loaded = false;
    if (!loaded) {
        loaded = true;
        try {
            d = json::parse(asset(Asset::Edu).view());
        } catch (...) {
            d = json::object();
        }
    }
    return d;
}

static const json& chapters() {
    static const json empty = json::array();
    return data().contains("chapters") ? data()["chapters"] : empty;
}

Progress& prog() {
    static Progress p;
    static bool loaded = false;
    if (!loaded) { loaded = true; p.load(); }
    return p;
}

void Progress::load() {
    std::string s;
    if (!readFile(joinPath(dataDir(), "education.json"), s)) return;
    try {
        json j = json::parse(s);
        xp = j.value("xp", 0);
        for (auto& x : j.value("done", json::array())) done.insert(x.get<std::string>());
        for (auto& x : j.value("quiz", json::array())) quizOk.insert(x.get<std::string>());
        if (j.contains("best"))
            for (auto& [k, v] : j["best"].items()) best[k] = v.get<int>();
        if (j.contains("cfg")) cfg = j["cfg"];
    } catch (...) {
    }
}

void Progress::save() {
    json j;
    j["xp"] = xp;
    j["done"] = done;
    j["quiz"] = quizOk;
    j["best"] = best;
    j["cfg"] = cfg;
    writeFile(joinPath(dataDir(), "education.json"), j.dump());
}

int Progress::level() const { return 1 + int(std::floor(std::sqrt(xp / 30.0))); }
std::pair<int, int> Progress::range() const {
    int l = level();
    return {30 * (l - 1) * (l - 1), 30 * l * l};
}
void Progress::addXP(int n, const std::string& why) {
    int before = level();
    xp += n;
    save();
    std::string t = "+" + std::to_string(n) + " XP" + (why.empty() ? "" : " · " + why);
    if (level() > before) t += " — niveau " + std::to_string(level()) + " atteint !";
    app().notify(t);
}
int Progress::chapterDone(size_t ch) const {
    int n = 0;
    if (ch >= chapters().size()) return 0;
    for (auto& l : chapters()[ch]["lessons"])
        if (done.count(l.value("id", ""))) ++n;
    return n;
}
int Progress::totalDone() const {
    int n = 0;
    for (size_t i = 0; i < chapters().size(); ++i) n += chapterDone(i);
    return n;
}

std::string firstUnfinished(int* ch, int* lesson) {
    for (size_t c = 0; c < chapters().size(); ++c) {
        auto& ls = chapters()[c]["lessons"];
        for (size_t l = 0; l < ls.size(); ++l)
            if (!prog().done.count(ls[l].value("id", ""))) {
                *ch = int(c);
                *lesson = int(l);
                return ls[l].value("n", "");
            }
    }
    *ch = 0;
    *lesson = 0;
    return chapters().empty() ? "" : chapters()[0]["lessons"][0].value("n", "");
}

// ======================================================================== hasard
static std::mt19937& rng() {
    static std::mt19937 r{std::random_device{}()};
    return r;
}
static int rndi(int a, int b) { return std::uniform_int_distribution<int>(a, std::max(a, b))(rng()); }
static double rnd() { return std::uniform_real_distribution<double>(0, 1)(rng()); }
template <class T> static const T& pick(const std::vector<T>& v) { return v[size_t(rndi(0, int(v.size()) - 1))]; }
template <class T> static void shuffle(std::vector<T>& v) { std::shuffle(v.begin(), v.end(), rng()); }

static std::string fmtN(double v) {
    char b[32];
    std::snprintf(b, sizeof b, "%.2f", v);
    std::string s = b;
    while (!s.empty() && s.back() == '0') s.pop_back();
    if (!s.empty() && s.back() == '.') s.pop_back();
    for (auto& c : s)
        if (c == '.') c = ',';
    return s;
}

// ======================================================================== lecture audio
namespace {
struct PlayState { std::string key; int id = -1; };
PlayState gPlay;

std::vector<SeqEv> toSeq(const Score& sc, double* len) {
    std::vector<SeqEv> out;
    bool drums = sc.clefs[0] == "perc5";
    for (auto& n : nota::events(sc, len)) {
        SeqEv e;
        e.b = n.b;
        e.d = n.d;
        e.v = n.v;
        if (n.m < 0) { e.kind = 3; e.m = 37; }   // rythme : bâton sur le bord de la caisse claire
        else if (drums) { e.kind = 3; e.m = n.m; }
        else e.m = n.m;
        out.push_back(e);
    }
    return out;
}

float gTempo = 1.f;   // vitesse des exemples (Lent 0.75 · Normal 1 · Rapide 1.3), comme le HTML
void playEvs(const std::string& key, std::vector<SeqEv> evs, double len, double bpm, int countIn = 0, const std::string& inst = "grand") {
    audio().playSeq(std::move(evs), bpm * gTempo, len, inst, countIn);
    gPlay.key = key;
    gPlay.id = audio().seqId();
}
bool isPlaying(const std::string& key) { return audio().seqPlaying() && gPlay.key == key && audio().seqId() == gPlay.id; }
double hiBeat(const std::string& key) { return isPlaying(key) ? audio().seqBeat() : -1; }
void toggleScore(const std::string& key, const Score& sc, double bpm, int countIn = 0, bool pulse = false) {
    if (isPlaying(key)) { audio().stopSeq(); return; }
    double len = 0;
    auto evs = toSeq(sc, &len);
    if (pulse)
        for (double b = 0; b < len - 1e-6; b += 1) {
            SeqEv c;
            c.b = b;
            c.kind = std::fmod(b, sc.measureLen()) < 1e-6 ? 2 : 1;
            evs.push_back(c);
        }
    playEvs(key, std::move(evs), len + 0.5, bpm, countIn);
}
void tone(int midi, double sec = 1.0) { audio().audition("grand", midi, 90, sec); }
void tones(const std::vector<int>& ms, double sec = 1.4) {
    for (int m : ms) audio().audition("grand", m, 84, sec);
}

std::map<std::string, Score> gScoreCache;
const Score& cached(const std::string& dsl) {
    auto it = gScoreCache.find(dsl);
    if (it != gScoreCache.end()) return it->second;
    if (gScoreCache.size() > 600) gScoreCache.clear();
    return gScoreCache[dsl] = nota::parse(dsl);
}
const Score& cachedGrand(const std::string& a, const std::string& b) {
    std::string k = a + "\x01" + b;
    auto it = gScoreCache.find(k);
    if (it != gScoreCache.end()) return it->second;
    return gScoreCache[k] = nota::parseGrand(a, b);
}

// ======================================================================== petits widgets
float S() { return theme().scale; }

// partition sur papier avec bouton « écouter » (en haut à droite)
void staffBox(const std::string& key, const Score& sc, float sp, bool showTs, double bpm, float width = -1, bool playBtn = true, int countIn = 0,
              bool pulse = false) {
    float s = S();
    if (width <= 0) width = ImGui::GetContentRegionAvail().x;
    nota::DrawOpt o;
    o.sp = sp * s;
    o.showTs = showTs;
    o.hiBeat = hiBeat(key);
    o.center = true;
    ImVec2 p = ImGui::GetCursorScreenPos();
    nota::widget(key.c_str(), sc, o, width);
    ImVec2 e = ImGui::GetItemRectMax();
    if (playBtn) {
        ImVec2 keep = ImGui::GetCursorScreenPos();
        float bs = 28 * s;
        ImGui::SetCursorScreenPos(ImVec2(p.x + width - bs - 6 * s, p.y + 6 * s));
        bool on = isPlaying(key);
        if (skeuo::glossButton((key + "#pl").c_str(), on ? ICON_STOP : ICON_PLAY, on, ImVec2(bs, bs), true, on ? "Arrêter" : "Écouter"))
            toggleScore(key, sc, bpm, countIn, pulse);
        ImGui::SetCursorScreenPos(keep);
    }
    (void)e;
}

void caption(const std::string& html) {
    if (html.empty()) return;
    richText(html, ImGui::GetContentRegionAvail().x, col::ink2, 0.92f);
}

// clavier de piano cliquable (de « from » à « to »), noms français facultatifs, touches surlignées
int keyboard(const char* id, int from, int to, bool names, const std::set<int>& hi = {}, float height = 0, float width = -1) {
    float s = S();
    if (width <= 0) width = ImGui::GetContentRegionAvail().x;
    if (height <= 0) height = 120 * s;
    auto black = [](int m) { int pc = ((m % 12) + 12) % 12; return pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10; };
    std::vector<int> whites;
    for (int m = from; m <= to; ++m)
        if (!black(m)) whites.push_back(m);
    if (whites.empty()) return -1;
    float ww = std::min(width / whites.size(), 46 * s);
    float tw = ww * whites.size();
    ImVec2 p = ImGui::GetCursorScreenPos();
    p.x += std::round((width - tw) / 2);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImGui::SetCursorScreenPos(p);
    ImGui::PushID(id);
    ImGui::InvisibleButton("kb", ImVec2(tw, height));
    bool clicked = ImGui::IsItemClicked();
    ImGui::PopID();
    ImVec2 mp = ImGui::GetIO().MousePos;
    int hit = -1;
    struct K { int m; ImVec2 a, b; };
    std::vector<K> bk;
    for (size_t i = 0; i < whites.size(); ++i) {
        int m = whites[i];
        if (m + 1 <= to && black(m + 1)) {
            float cx = p.x + (i + 1) * ww;
            bk.push_back({m + 1, ImVec2(cx - ww * 0.3f, p.y), ImVec2(cx + ww * 0.3f, p.y + height * 0.6f)});
        }
    }
    for (auto& k : bk)
        if (mp.x >= k.a.x && mp.x < k.b.x && mp.y >= k.a.y && mp.y < k.b.y) hit = k.m;
    for (size_t i = 0; i < whites.size(); ++i) {
        ImVec2 a(p.x + i * ww, p.y), b(p.x + (i + 1) * ww - 1, p.y + height);
        if (hit < 0 && mp.x >= a.x && mp.x < b.x + 1 && mp.y >= a.y && mp.y < b.y) hit = whites[i];
        bool h = hi.count(whites[i]) > 0;
        dl->AddRectFilled(a, b, h ? mixColor(IM_COL32(250, 250, 248, 255), col::accent, 0.45f) : IM_COL32(250, 250, 248, 255), 4 * s, ImDrawFlags_RoundCornersBottom);
        dl->AddRect(a, b, IM_COL32(0, 0, 0, 120), 4 * s, ImDrawFlags_RoundCornersBottom);
        if (names) {
            std::string n = nota::kFR[nota::stepOf(nota::spell(whites[i]).d)];
            if (whites[i] % 12 == 0) n += std::to_string(whites[i] / 12 - 1);
            ImFont* f = theme().f.small;
            ImVec2 ts = f->CalcTextSizeA(f->FontSize, FLT_MAX, 0, n.c_str());
            dl->AddText(f, f->FontSize, ImVec2(std::round(a.x + (ww - ts.x) / 2), b.y - ts.y - 6 * s), IM_COL32(60, 60, 66, 255), n.c_str());
        }
    }
    for (auto& k : bk) {
        bool h = hi.count(k.m) > 0;
        dl->AddRectFilled(k.a, k.b, h ? col::accent : IM_COL32(24, 24, 26, 255), 3 * s, ImDrawFlags_RoundCornersBottom);
    }
    int r = -1;
    if (clicked && hit >= 0) {
        tone(hit, 1.2);
        r = hit;
    }
    return r;
}

// diagramme d'accord de guitare (6 cordes, de mi grave à mi aigu)
void guitarChord(const char* name, const std::vector<int>& shape, float w) {
    float s = S();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    float h = w * 1.25f;
    ImGui::PushID(name);
    bool click = ImGui::InvisibleButton("gc", ImVec2(w, h + 24 * s));
    bool hov = ImGui::IsItemHovered();
    ImGui::PopID();
    dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h + 24 * s), hov ? col::rgb(52, 52, 56) : col::card, 10 * s);
    ImFont* bf = theme().f.bold;
    ImVec2 ns = bf->CalcTextSizeA(bf->FontSize, FLT_MAX, 0, name);
    dl->AddText(bf, bf->FontSize, ImVec2(std::round(p.x + (w - ns.x) / 2), p.y + 6 * s), col::ink, name);
    int maxF = 0, minF = 99;
    for (int f : shape)
        if (f > 0) { maxF = std::max(maxF, f); minF = std::min(minF, f); }
    int base = maxF > 4 ? minF : 1;
    float gx = p.x + w * 0.16f, gw = w * 0.68f, gy = p.y + 40 * s, gh = h - 30 * s;
    int frets = 4;
    for (int i = 0; i < 6; ++i) dl->AddLine(ImVec2(gx + gw * i / 5, gy), ImVec2(gx + gw * i / 5, gy + gh), col::ink2, 1.f);
    for (int f = 0; f <= frets; ++f) dl->AddLine(ImVec2(gx, gy + gh * f / frets), ImVec2(gx + gw, gy + gh * f / frets), col::ink2, f == 0 && base == 1 ? 3.f : 1.f);
    if (base > 1) {
        std::string b = std::to_string(base);
        dl->AddText(theme().f.small, theme().f.small->FontSize, ImVec2(gx - 16 * s, gy + 2 * s), col::ink3, b.c_str());
    }
    for (int i = 0; i < 6 && i < int(shape.size()); ++i) {
        float x = gx + gw * i / 5;
        int f = shape[size_t(i)];
        if (f < 0) {
            float r = 4 * s;
            dl->AddLine(ImVec2(x - r, gy - 12 * s - r), ImVec2(x + r, gy - 12 * s + r), col::ink2, 1.5f);
            dl->AddLine(ImVec2(x - r, gy - 12 * s + r), ImVec2(x + r, gy - 12 * s - r), col::ink2, 1.5f);
        } else if (f == 0) {
            dl->AddCircle(ImVec2(x, gy - 12 * s), 4.5f * s, col::ink2, 0, 1.5f);
        } else {
            float y = gy + gh * (f - base + 0.5f) / frets;
            dl->AddCircleFilled(ImVec2(x, y), 6 * s, col::accent);
        }
    }
    if (click) {
        static const int open[6] = {40, 45, 50, 55, 59, 64};
        std::vector<SeqEv> evs;
        int k = 0;
        for (int i = 0; i < 6 && i < int(shape.size()); ++i)
            if (shape[size_t(i)] >= 0) {
                SeqEv e;
                e.b = k++ * 0.06;
                e.d = 2.5;
                e.m = open[i] + shape[size_t(i)];
                e.v = 84;
                evs.push_back(e);
            }
        playEvs(std::string("gtr:") + name, evs, 3, 60, 0, "acoustic");
    }
}

// tablature (cordes numérotées de 1 = mi aigu à 6 = mi grave)
void tabBlock(const json& notes, const std::string& key) {
    float s = S();
    float w = ImGui::GetContentRegionAvail().x;
    float lh = 12 * s, h = lh * 5 + 30 * s;
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), IM_COL32(255, 253, 246, 255), 10 * s);
    float x0 = p.x + 44 * s, y0 = p.y + 15 * s;
    ImFont* bf = theme().f.bold;
    const char* tab = "TAB";
    for (int i = 0; i < 3; ++i) {
        char c[2] = {tab[i], 0};
        dl->AddText(bf, bf->FontSize, ImVec2(p.x + 16 * s, y0 + lh * (0.6f + i * 1.3f)), IM_COL32(29, 26, 36, 255), c);
    }
    for (int l = 0; l < 6; ++l) dl->AddLine(ImVec2(x0, y0 + l * lh), ImVec2(p.x + w - 14 * s, y0 + l * lh), IM_COL32(29, 26, 36, 160), 1.f);
    size_t n = notes.size();
    float stepX = n ? std::min(44 * s, (w - 70 * s) / float(n)) : 0;
    double hb = hiBeat(key);
    for (size_t i = 0; i < n; ++i) {
        int str = notes[i][0], fr = notes[i][1];
        std::string t = std::to_string(fr);
        float x = x0 + 12 * s + i * stepX, y = y0 + (str - 1) * lh;
        ImVec2 ts = bf->CalcTextSizeA(bf->FontSize, FLT_MAX, 0, t.c_str());
        dl->AddRectFilled(ImVec2(x - 2 * s, y - ts.y / 2), ImVec2(x + ts.x + 2 * s, y + ts.y / 2), IM_COL32(255, 253, 246, 255));
        bool hi = hb >= double(i) && hb < double(i + 1);
        dl->AddText(bf, bf->FontSize, ImVec2(x, y - ts.y / 2), hi ? col::accent : IM_COL32(29, 26, 36, 255), t.c_str());
    }
    ImGui::Dummy(ImVec2(w, h));
    ImVec2 keep = ImGui::GetCursorScreenPos();
    ImGui::SetCursorScreenPos(ImVec2(p.x + w - 34 * s, p.y + 6 * s));
    bool on = isPlaying(key);
    if (skeuo::glossButton((key + "#tp").c_str(), on ? ICON_STOP : ICON_PLAY, on, ImVec2(28 * s, 28 * s), true, "Écouter")) {
        if (on) audio().stopSeq();
        else {
            static const int open[7] = {0, 64, 59, 55, 50, 45, 40};
            std::vector<SeqEv> evs;
            for (size_t i = 0; i < n; ++i) {
                SeqEv e;
                e.b = double(i);
                e.d = 1;
                int str = std::clamp(int(notes[i][0]), 1, 6);
                e.m = open[str] + int(notes[i][1]);
                evs.push_back(e);
            }
            playEvs(key, evs, double(n) + 0.5, 120, 0, "acoustic");
        }
    }
    ImGui::SetCursorScreenPos(keep);
}

void sectionTitle(const char* t) {
    ImGui::PushFont(theme().f.big);
    ImGui::TextUnformatted(t);
    ImGui::PopFont();
}

// boîte colorée (astuce, attention, info, mémo)
void noteBox(const std::string& kind, const std::string& html) {
    float s = S();
    float w = ImGui::GetContentRegionAvail().x;
    ImU32 c = kind == "warn" ? col::orange : kind == "tip" ? col::rgb(255, 214, 10) : kind == "memo" ? col::indigo : col::blue;
    const char* ic = kind == "warn" ? ICON_INFO : kind == "tip" ? ICON_SPARK : kind == "memo" ? ICON_BOOK : ICON_INFO;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    dl->ChannelsSplit(2);
    dl->ChannelsSetCurrent(1);
    ImGui::SetCursorScreenPos(ImVec2(p.x + 44 * s, p.y + 12 * s));
    float h = richText(html, w - 60 * s, col::ink, 0.96f);
    float bh = h + 24 * s;
    svg::drawCentered(dl, ic, ImVec2(p.x + 22 * s, p.y + 22 * s), 18 * s, c, 1.f);
    dl->ChannelsSetCurrent(0);
    dl->AddRectFilled(p, ImVec2(p.x + w, p.y + bh), (c & 0x00ffffff) | (26u << 24), 10 * s);
    dl->AddRectFilled(p, ImVec2(p.x + 4 * s, p.y + bh), c, 2 * s);
    dl->ChannelsMerge();
    ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + bh));
    ImGui::Dummy(ImVec2(w, 1));
}

// ======================================================================== exercices (questions à choix)
struct Ans { std::string t, staff, key; bool ok = false; };
struct Question {
    std::string q, staff, why, playLabel = "Écouter";
    bool showTs = false;
    float sp = 11;
    std::vector<Ans> ans;
    int cols = 2;
    std::vector<SeqEv> play;
    double playLen = 0, bpm = 90;
    int countIn = 0;
    std::vector<int> reveal;
};

std::vector<Ans> pickOpts(Ans ok, std::vector<Ans> pool, size_t n = 4) {
    std::set<std::string> used{ok.key};
    std::vector<Ans> r{ok};
    shuffle(pool);
    for (auto& a : pool)
        if (r.size() < n && !used.count(a.key)) { used.insert(a.key); r.push_back(a); }
    shuffle(r);
    return r;
}
SeqEv evNote(double b, int m, double d, int v = 90) {
    SeqEv e;
    e.b = b; e.m = m; e.d = d; e.v = v;
    return e;
}
SeqEv evClick(double b, bool accent) {
    SeqEv e;
    e.b = b; e.kind = accent ? 2 : 1;
    return e;
}

struct ClefBot { const char* id; int bot; };
int clefBot(const std::string& c) {
    if (c == "bass") return 18;
    if (c == "alto") return 24;
    if (c == "tenor") return 22;
    return 30;
}

struct IvDef { const char* name; int deg, semi; const char* key; };
const std::vector<IvDef>& ivAll() {
    static const std::vector<IvDef> v = {{"Seconde mineure", 2, 1, "2m"}, {"Seconde majeure", 2, 2, "2M"}, {"Tierce mineure", 3, 3, "3m"}, {"Tierce majeure", 3, 4, "3M"},
                                         {"Quarte juste", 4, 5, "4J"}, {"Quarte augmentée (triton)", 4, 6, "4A"}, {"Quinte juste", 5, 7, "5J"}, {"Sixte mineure", 6, 8, "6m"},
                                         {"Sixte majeure", 6, 9, "6M"}, {"Septième mineure", 7, 10, "7m"}, {"Septième majeure", 7, 11, "7M"}, {"Octave juste", 8, 12, "8J"}};
    return v;
}
std::vector<std::string> ivLvl(int l) {
    if (l == 1) return {"3m", "3M", "4J", "5J", "8J"};
    if (l == 2) return {"2m", "2M", "3m", "3M", "4J", "5J", "6m", "6M", "7m", "7M", "8J"};
    std::vector<std::string> r;
    for (auto& i : ivAll()) r.push_back(i.key);
    return r;
}
const IvDef& ivOf(const std::string& k) {
    for (auto& i : ivAll())
        if (k == i.key) return i;
    return ivAll()[0];
}
std::string durTok(double v) {
    static const std::map<double, std::string> m = {{4, "w"}, {3, "h."}, {2, "h"}, {1.5, "q."}, {1, "q"}, {0.75, "e."}, {0.5, "e"}, {0.25, "s"}};
    auto it = m.find(v);
    return it == m.end() ? "q" : it->second;
}
std::string durName(double v) {
    static const std::map<double, std::string> m = {{4, "une ronde"}, {3, "une blanche pointée"}, {2, "une blanche"}, {1.5, "une noire pointée"},
                                                    {1, "une noire"}, {0.75, "une croche pointée"}, {0.5, "une croche"}, {0.25, "une double croche"}};
    auto it = m.find(v);
    return it == m.end() ? "" : it->second;
}
std::string chName(const std::string& q) {
    static const std::map<std::string, std::string> m = {{"", "Accord majeur"}, {"m", "Accord mineur"}, {"dim", "Accord diminué"}, {"aug", "Accord augmenté"},
                                                         {"7", "Septième de dominante"}, {"maj7", "Septième majeure"}, {"m7", "Mineur septième"}};
    return m.count(q) ? m.at(q) : q;
}
std::vector<SeqEv> scoreSeq(const std::string& dsl, double* len) { return toSeq(nota::parse(dsl), len); }

using Cfg = std::map<std::string, std::string>;

Question genDrill(const std::string& id, const Cfg& c) {
    Question Q;
    auto opt = [&](const char* k, const char* def) { auto it = c.find(k); return it == c.end() ? std::string(def) : it->second; };
    if (id == "read") {
        std::string clef = opt("clef", "treble");
        if (clef == "mix") clef = pick(std::vector<std::string>{"treble", "bass", "alto", "tenor"});
        int q = clefBot(clef);
        bool ext = opt("rng", "in") == "ext";
        int E = rndi(q - (ext ? 4 : 1), q + 8 + (ext ? 4 : 1));
        static const std::map<std::string, std::string> cn = {{"treble", "clé de sol"}, {"bass", "clé de fa"}, {"alto", "clé d’ut 3ᵉ"}, {"tenor", "clé d’ut 4ᵉ"}, {"treble8", "clé de sol 8ᵛᵇ"}};
        Q.q = "Quelle est cette note ? <small>(" + cn.at(clef) + ")</small>";
        Q.staff = clef + " 4/4 | " + nota::tokOf(E) + ":w |]";
        Q.cols = 7;
        for (int M = 0; M < 7; ++M) Q.ans.push_back({nota::kFR[M], "", nota::kFR[M], M == nota::stepOf(E)});
        Q.why = "C’est un <b>" + std::string(nota::kFR[nota::stepOf(E)]) + "</b>.";
        Q.reveal = {nota::dMidi(E) + (clef == "treble8" ? -12 : 0)};
    } else if (id == "ryth") {
        int lvl = std::stoi(opt("lvl", "1"));
        std::vector<std::string> V = {"x:q", "x:e x:e", "r:q"};
        if (lvl >= 2) for (auto x : {"x:s x:s x:s x:s", "x:e x:s x:s", "x:s x:s x:e"}) V.push_back(x);
        if (lvl >= 3) for (auto x : {"r:e x:e", "x:e r:e", "x:s x:e x:s"}) V.push_back(x);
        auto gen = [&]() { std::vector<std::string> g; for (int i = 0; i < 4; ++i) g.push_back(pick(V)); return g; };
        auto join = [](const std::vector<std::string>& g) { std::string r; for (auto& x : g) r += (r.empty() ? "" : "|") + x; return r; };
        auto dsl = [](const std::vector<std::string>& g) { std::string r = "perc 4/4"; for (auto& x : g) r += " " + x; return r; };
        auto g = gen();
        if (std::all_of(g.begin(), g.end(), [](auto& x) { return x[0] == 'r'; })) g[0] = "x:q";
        std::vector<std::pair<std::vector<std::string>, bool>> opts{{g, true}};
        std::set<std::string> keys{join(g)};
        for (int o = 0; opts.size() < 4 && o < 60; ++o) {
            auto q2 = g;
            int e = rndi(1, 2);
            for (int i = 0; i < e; ++i) q2[size_t(rndi(0, 3))] = pick(V);
            if (keys.insert(join(q2)).second) opts.push_back({q2, false});
        }
        shuffle(opts);
        Q.q = "Quel rythme entendez-vous ?";
        for (auto& [cells, ok] : opts) Q.ans.push_back({"", dsl(cells), join(cells), ok});
        Q.play = scoreSeq(dsl(g), &Q.playLen);
        Q.bpm = 76;
        Q.countIn = 4;
        Q.why = "Écoutez à nouveau en suivant les temps : un trait = une noire.";
    } else if (id == "figs") {
        std::string mode = opt("mode", "both");
        bool rest = mode == "rests" || (mode == "both" && rnd() < 0.5);
        static const std::vector<std::pair<std::string, std::string>> N = {{"une ronde", "w"}, {"une blanche", "h"}, {"une noire", "q"}, {"une croche", "e"}, {"une double croche", "s"}, {"une triple croche", "t"}};
        static const std::vector<std::pair<std::string, std::string>> R = {{"une pause", "w"}, {"une demi-pause", "h"}, {"un soupir", "q"}, {"un demi-soupir", "e"}, {"un quart de soupir", "s"}, {"un huitième de soupir", "t"}};
        auto& L = rest ? R : N;
        auto g = pick(L);
        Q.q = rest ? "Comment s’appelle ce silence ?" : "Comment s’appelle cette note ?";
        Q.staff = "treble 4/4 | " + std::string(rest ? "r:" : "B4:") + g.second + " |]";
        std::vector<Ans> pool;
        for (auto& x : L) pool.push_back({x.first, "", x.first, false});
        Q.ans = pickOpts({g.first, "", g.first, true}, pool);
        Q.why = "C’est " + g.first + ".";
    } else if (id == "rdur") {
        int V = std::stoi(opt("lvl", "1"));
        std::vector<double> q = V == 1 ? std::vector<double>{4, 2, 1, 0.5} : std::vector<double>{4, 3, 2, 1.5, 1, 0.75, 0.5, 0.25};
        double g = 4, o = 0;
        std::string evs;
        int n = rndi(2, 4);
        for (int M = 0; M < n && g > 0; ++M) {
            std::vector<double> Qd;
            for (double x : q)
                if (x <= g) Qd.push_back(x);
            if (Qd.empty()) break;
            double e = pick(Qd);
            bool r = V == 3 && rnd() < 0.3;
            evs += std::string(" ") + (r ? "r:" : "x:") + durTok(e);
            o += e;
            g -= e;
        }
        std::vector<Ans> pool;
        for (double m : {o + 1, o - 1, o + 0.5, o - 0.5, o + 2, o * 2, o / 2})
            if (m > 0) pool.push_back({fmtN(m) + " temps", "", fmtN(m), false});
        Q.ans = pickOpts({fmtN(o) + " temps", "", fmtN(o), true}, pool);
        Q.q = "Combien de temps (en noires) dure ce groupe de notes ?";
        Q.staff = "perc 4/4" + evs;
        Q.sp = 10;
        Q.why = "Total : <b>" + fmtN(o) + " temps</b>.";
    } else if (id == "keysig") {
        int V = std::stoi(opt("lvl", "4"));
        int q = rndi(-V, V);
        std::string mode = opt("mode", "maj");
        if (mode == "both") mode = pick(std::vector<std::string>{"maj", "min"});
        std::string clef = pick(std::vector<std::string>{"treble", "bass"});
        auto name = [&](const nota::MajKey& k) { return std::string(mode == "maj" ? k.maj : k.min) + (mode == "maj" ? " majeur" : " mineur"); };
        const nota::MajKey* o = nullptr;
        for (auto& k : nota::majKeys())
            if (k.ks == q) o = &k;
        std::vector<Ans> near, all;
        for (auto& k : nota::majKeys()) {
            if (std::abs(k.ks - q) == 1) near.push_back({name(k), "", name(k), false});
            if (std::abs(k.ks) <= std::max(V, 3)) all.push_back({name(k), "", name(k), false});
        }
        near.insert(near.end(), all.begin(), all.end());
        // garder les voisines en priorité
        std::vector<Ans> opts{{name(*o), "", name(*o), true}};
        std::set<std::string> used{name(*o)};
        for (auto& a : near)
            if (opts.size() < 4 && used.insert(a.key).second) opts.push_back(a);
        shuffle(opts);
        Q.ans = opts;
        int aq = std::abs(q);
        std::string alt = q == 0 ? "aucune altération" : std::to_string(aq) + (q > 0 ? " dièse" : " bémol") + (aq > 1 ? "s" : "");
        Q.q = "Quelle tonalité correspond à cette armure ? <small>(" + alt + ")</small>";
        Q.staff = clef + " 4/4 K" + (q >= 0 ? "+" : "") + std::to_string(q) + " | r:w |]";
        Q.why = q == 0 ? "Aucune altération : <b>" + name(*o) + "</b>."
                       : "Avec " + alt + " : <b>" + name(*o) + "</b>" +
                             (q > 0 ? " (la tonique majeure est un demi-ton au-dessus du dernier dièse)." : " (la tonique majeure est l’avant-dernier bémol).");
    } else if (id == "degree") {
        int V = std::stoi(opt("lvl", "3"));
        std::string mode = opt("mode", "maj");
        if (mode == "both") mode = pick(std::vector<std::string>{"maj", "min"});
        std::vector<nota::MajKey> g;
        for (auto& k : nota::majKeys())
            if (std::abs(k.ks) <= V) g.push_back(k);
        auto E = pick(g);
        std::string root = mode == "maj" ? E.maj : E.min;
        auto B = nota::scaleNotes(root, nota::scale(mode == "maj" ? "maj" : "min")->iv, 4);
        int M = rndi(2, 7);
        static const char* Qn[] = {"", "la tonique", "la sus-tonique", "la médiante", "la sous-dominante", "la dominante", "la sus-dominante", "la sensible"};
        auto nm = [](int idx, int acc) { return std::string(nota::kFR[idx]) + nota::accSym(acc); };
        auto& i = B[size_t(M - 1)];
        std::vector<Ans> pool;
        for (int k = 0; k < 7; ++k) {
            pool.push_back({nm(B[size_t(k)].idx, B[size_t(k)].acc), "", nm(B[size_t(k)].idx, B[size_t(k)].acc), false});
            for (int d : {1, -1}) {
                int a = B[size_t(k)].acc + d;
                if (std::abs(a) <= 1) pool.push_back({nm(B[size_t(k)].idx, a), "", nm(B[size_t(k)].idx, a), false});
            }
        }
        Q.ans = pickOpts({nm(i.idx, i.acc), "", nm(i.idx, i.acc), true}, pool);
        Q.q = "Dans la gamme de <b>" + root + (mode == "maj" ? " majeur" : " mineur") + "</b>, quelle est la " + std::to_string(M) + "<sup>e</sup> note ? <small>(" + Qn[M] + ")</small>";
        std::string sc;
        for (size_t k = 0; k < 8 && k < B.size(); ++k) sc += (k ? " – " : "") + nm(B[k].idx, B[k].acc);
        Q.why = "Gamme : " + sc + ".";
        for (size_t k = 0; k < B.size(); ++k) Q.play.push_back(evNote(k * 0.5, nota::midiOf(B[k]), 0.5));
        Q.playLen = B.size() * 0.5;
        Q.bpm = 120;
        Q.playLabel = "Écouter la gamme";
    } else if (id == "intw" || id == "inte") {
        auto V = ivLvl(std::stoi(opt("lvl", "1")));
        const IvDef& g = ivOf(pick(V));
        std::vector<Ans> pool;
        for (auto& i : ivAll())
            if (std::find(V.begin(), V.end(), i.key) != V.end()) pool.push_back({i.name, "", i.key, false});
        Q.ans = pickOpts({g.name, "", g.key, true}, pool);
        if (id == "intw") {
            std::string clef = opt("clef", "treble");
            int E = 0, o = 0, sdiff = 9;
            for (int tries = 0; tries < 40 && std::abs(sdiff) > 1; ++tries) {
                E = clef == "bass" ? rndi(16, 22) : rndi(28, 33);
                o = E + g.deg - 1;
                sdiff = nota::dMidi(E) + g.semi - nota::dMidi(o);
            }
            std::string B = nota::tokOf(E), Mt = nota::tokOf(o, sdiff);
            Q.staff = opt("form", "mel") == "har" ? clef + " 4/4 | [" + B + " " + Mt + "]:w |]" : clef + " 4/4 | " + B + ":h " + Mt + ":h |]";
            Q.q = "Quel est cet intervalle ?";
            int m0 = nota::dMidi(E);
            Q.reveal = {m0, m0 + g.semi};
            if (opt("form", "mel") == "har") { Q.play = {evNote(0, m0, 1.5), evNote(0, m0 + g.semi, 1.5)}; }
            else { Q.play = {evNote(0, m0, 1), evNote(1, m0 + g.semi, 1.5)}; }
        } else {
            int E = rndi(54, 70);
            std::string dir = opt("dir", "up");
            int s2 = dir == "down" ? E - g.semi : E + g.semi;
            if (dir == "har") Q.play = {evNote(0, E, 1.6), evNote(0, s2, 1.6)};
            else Q.play = {evNote(0, E, 1), evNote(1, s2, 1.5)};
            Q.q = "Quel intervalle entendez-vous ?";
        }
        Q.playLen = 2.6;
        Q.bpm = 80;
        Q.why = "<b>" + std::string(g.name) + "</b> : " + std::to_string(g.deg) + " notes de la gamme, " +
                (g.semi == 1 ? std::string("½ ton") : std::to_string(g.semi) + " demi-tons") + ".";
    } else if (id == "chde") {
        int lvl = std::stoi(opt("lvl", "1"));
        std::vector<std::string> V = {"", "m", "dim", "aug", "7", "maj7", "m7"};
        V.resize(size_t(std::vector<int>{0, 2, 4, 7}[size_t(lvl)]));
        std::string q = pick(V);
        int g = rndi(48, 60);
        std::vector<int> o;
        for (int i : nota::chord(q)->iv) o.push_back(g + i);
        for (int m : o) Q.play.push_back(evNote(0, m, 1.8));
        for (size_t B = 0; B < o.size(); ++B) Q.play.push_back(evNote(2.2 + B * 0.35, o[B], 0.9));
        Q.playLen = 5;
        Q.bpm = 80;
        std::vector<Ans> pool;
        for (auto& x : V) pool.push_back({chName(x), "", x, false});
        Q.ans = pickOpts({chName(q), "", q, true}, pool);
        Q.q = "Quel accord entendez-vous ?";
        static const std::map<std::string, std::string> why = {{"", "tierce majeure + quinte juste (son clair)."}, {"m", "tierce mineure + quinte juste (son plus sombre)."},
                                                               {"dim", "deux tierces mineures (son tendu)."}, {"aug", "deux tierces majeures (son suspendu)."},
                                                               {"7", "triade majeure + septième mineure (appelle une résolution)."},
                                                               {"maj7", "triade majeure + septième majeure (son doux, jazzy)."}, {"m7", "triade mineure + septième mineure."}};
        Q.why = "<b>" + chName(q) + "</b> : " + why.at(q);
    } else if (id == "chdw") {
        int lvl = std::stoi(opt("lvl", "1"));
        std::vector<std::string> V = {"", "m", "dim", "aug"};
        V.resize(size_t(lvl == 1 ? 2 : 4));
        std::vector<std::string> roots = {"Do", "Ré", "Mi", "Fa", "Sol", "La", "Si", "Si♭", "Mi♭", "Fa♯"};
        std::string g = pick(V), E = pick(roots);
        auto o = nota::chordDsl(E, g);
        std::vector<Ans> pool;
        for (auto& b : V) { auto x = nota::chordDsl(E, b); pool.push_back({x.name, "", x.name, false}); }
        for (auto& b : roots) { auto x = nota::chordDsl(b, g); pool.push_back({x.name, "", x.name, false}); }
        Q.ans = pickOpts({o.name, "", o.name, true}, pool);
        Q.q = "Quel est cet accord ?";
        Q.staff = o.dsl;
        Q.why = "<b>" + o.name + "</b>.";
        Q.reveal = o.midis;
    } else if (id == "terms") {
        auto& gl = catalog().gloss;
        std::string cat = opt("cat", "all");
        std::vector<const GlossEntry*> q;
        for (auto& g : gl)
            if (cat == "all" || g.cat == cat) q.push_back(&g);
        if (q.empty()) for (auto& g : gl) q.push_back(&g);
        const GlossEntry* g = pick(q);
        std::vector<const GlossEntry*> o;
        for (auto& x : gl)
            if (x.cat == g->cat || cat == "all") o.push_back(&x);
        if (rnd() < 0.35) {
            Q.q = "Quel terme signifie « " + g->desc + " » ?";
            std::vector<Ans> pool;
            for (auto* x : o) pool.push_back({x->term, "", x->term, false});
            Q.ans = pickOpts({g->term, "", g->term, true}, pool);
            Q.why = "<b>" + g->term + "</b> : " + g->desc + ".";
        } else {
            Q.q = "Que signifie <b>" + g->term + "</b> ?";
            Q.cols = 1;
            std::vector<Ans> pool;
            for (auto* x : o) pool.push_back({x->desc, "", x->desc, false});
            Q.ans = pickOpts({g->desc, "", g->desc, true}, pool);
            Q.why = "<b>" + g->term + "</b> : " + g->desc + (g->extra.empty() ? "" : " (" + g->extra + ")") + ".";
        }
    } else if (id == "tempoe") {
        static const std::vector<std::tuple<std::string, int, int>> T = {{"Largo", 40, 60}, {"Adagio", 61, 76}, {"Andante", 77, 108}, {"Moderato", 109, 120},
                                                                        {"Allegro", 121, 156}, {"Vivace", 157, 168}, {"Presto", 169, 200}};
        auto A = pick(T);
        int V = rndi(std::get<1>(A) + 2, std::get<2>(A) - 2);
        for (int E = 0; E < 8; ++E) Q.play.push_back(evClick(E, E % 4 == 0));
        Q.playLen = 8;
        Q.bpm = V;
        std::vector<Ans> pool;
        auto lab = [](auto& t) { return std::get<0>(t) + " <small>(" + std::to_string(std::get<1>(t)) + "–" + std::to_string(std::get<2>(t)) + ")</small>"; };
        for (auto& t : T) pool.push_back({lab(t), "", std::get<0>(t), false});
        Q.ans = pickOpts({lab(A), "", std::get<0>(A), true}, pool);
        Q.q = "Quel est ce tempo ?";
        Q.why = std::to_string(V) + " battements par minute : <b>" + std::get<0>(A) + "</b>.";
    } else if (id == "fill") {
        std::string ts = opt("ts", "4/4");
        int V = ts[0] - '0', q = std::stoi(ts.substr(2));
        double g = V * 4.0 / q;
        std::vector<double> E;
        for (double x : {4.0, 3.0, 2.0, 1.5, 1.0, 0.75, 0.5, 0.25})
            if (x < g) E.push_back(x);
        double o = pick(E), sLeft = g - o;
        std::vector<double> B;
        for (int Qi = 0; sLeft > 1e-9 && Qi < 20; ++Qi) {
            std::vector<double> C;
            for (double a : {2.0, 1.5, 1.0, 0.5, 0.25})
                if (a <= sLeft + 1e-9 && !(sLeft - a > 1e-9 && sLeft - a < 0.25)) C.push_back(a);
            if (C.empty()) break;
            double D = pick(C);
            B.push_back(D);
            sLeft -= D;
        }
        static const char* e[] = {"E4", "G4", "A4", "C5", "D5", "B4", "F4", "G4"};
        std::string dsl = "treble " + ts + " |";
        for (size_t D = 0; D < B.size(); ++D) dsl += std::string(" ") + e[(D * 3 + size_t(rndi(0, 2))) % 8] + ":" + durTok(B[D]);
        dsl += " |]";
        std::vector<Ans> pool;
        for (double x : {4.0, 3.0, 2.0, 1.5, 1.0, 0.75, 0.5, 0.25})
            if (x < g + 0.01) pool.push_back({durName(x), "", fmtN(x), false});
        Q.ans = pickOpts({durName(o), "", fmtN(o), true}, pool);
        Q.q = "Il manque <b>" + fmtN(o) + " temps</b>" + (q == 8 ? " <small>(noire = 1 temps, mesure en croches)</small>" : "") + " pour terminer la mesure. Quelle durée l’achève ?";
        Q.staff = dsl;
        Q.showTs = true;
        Q.why = "Il reste " + fmtN(o) + " temps : " + durName(o) + ".";
    } else if (id == "majmin") {
        int V = rndi(53, 64);
        if (opt("lvl", "1") == "1") {
            std::string o = pick(std::vector<std::string>{"", "m"});
            std::vector<int> sm;
            for (int i : nota::chord(o)->iv) sm.push_back(V + i);
            for (int m : sm) Q.play.push_back(evNote(0, m, 1.8));
            Q.play.push_back(evNote(2, sm[0], 0.6));
            Q.play.push_back(evNote(2.6, sm[1], 0.6));
            Q.play.push_back(evNote(3.2, sm[2], 1));
            Q.playLen = 4.5;
            Q.bpm = 80;
            Q.q = "Cet accord est…";
            Q.ans = {{"Majeur", "", "maj", o.empty()}, {"Mineur", "", "min", o == "m"}};
            Q.why = o.empty() ? "Tierce majeure : son lumineux." : "Tierce mineure : son plus sombre.";
        } else {
            std::string q = pick(std::vector<std::string>{"maj", "min", "harm", "mel"});
            auto g = nota::scale(q)->iv;
            g.push_back(12);
            for (size_t k = 0; k < g.size(); ++k) Q.play.push_back(evNote(k * 0.5, V + g[k], 0.5));
            Q.playLen = 4.5;
            Q.bpm = 110;
            Q.q = "Quelle gamme entendez-vous ?";
            for (auto [k, n] : std::vector<std::pair<std::string, std::string>>{{"maj", "Majeure"}, {"min", "Mineure naturelle"}, {"harm", "Mineure harmonique"}, {"mel", "Mineure mélodique"}})
                Q.ans.push_back({n, "", k, k == q});
            Q.why = q == "maj" ? "Tierce majeure, septième majeure (sensible)." : q == "min" ? "Tierce, sixte et septième mineures."
                    : q == "harm" ? "Septième haussée : seconde augmentée entre le 6ᵉ et le 7ᵉ degré." : "Sixte et septième haussées à la montée.";
        }
    } else if (id == "ts") {
        std::string A = pick(std::vector<std::string>{"2/4", "3/4", "4/4", "6/8"});
        if (A == "6/8") {
            for (int E = 0; E < 4; ++E)
                for (int o = 0; o < 6; ++o) Q.play.push_back(evClick(E * 3 + o * 0.5, o == 0 || o == 3));
            Q.playLen = 12;
            Q.bpm = 100;
        } else {
            int E = A[0] - '0';
            for (int o = 0; o < 4; ++o)
                for (int s = 0; s < E; ++s) Q.play.push_back(evClick(o * E + s, s == 0));
            Q.playLen = 4.0 * E;
            Q.bpm = 96;
        }
        Q.q = "Écoutez l’accent : quelle est la mesure ?";
        Q.cols = 4;
        for (auto x : {"2/4", "3/4", "4/4", "6/8"}) Q.ans.push_back({std::string("<b>") + x + "</b>", "", x, A == x});
        Q.why = A == "2/4" ? "Un temps fort, un faible : marche." : A == "3/4" ? "Fort – faible – faible : valse."
                : A == "4/4" ? "Fort – faible – mi-fort – faible." : "Deux groupes de trois croches.";
    } else if (id == "mel") {
        std::vector<int> V = opt("lvl", "1") == "1" ? std::vector<int>{-1, 1, 0} : std::vector<int>{-2, -1, 1, 2, 3, -3, 0};
        auto gen = [&]() {
            int M = rndi(30, 34);
            std::vector<int> r{M};
            for (int e = 0; e < 3; ++e) { M = std::clamp(M + pick(V), 28, 37); r.push_back(M); }
            return r;
        };
        auto key = [](const std::vector<int>& m) { std::string r; for (int x : m) r += std::to_string(x) + ","; return r; };
        auto dsl = [](const std::vector<int>& m) { std::string r = "treble 4/4 |"; for (int x : m) r += " " + nota::tokOf(x) + ":q"; return r + " |]"; };
        auto E = gen();
        std::vector<std::pair<std::vector<int>, bool>> o{{E, true}};
        std::set<std::string> keys{key(E)};
        for (int s = 0; o.size() < 4 && s < 60; ++s) {
            auto M = E;
            int Qi = rndi(1, 3);
            M[size_t(Qi)] = std::clamp(M[size_t(Qi)] + pick(std::vector<int>{-2, -1, 1, 2}), 28, 37);
            if (keys.insert(key(M)).second) o.push_back({M, false});
        }
        shuffle(o);
        for (auto& [m, ok] : o) Q.ans.push_back({"", dsl(m), key(m), ok});
        for (size_t k = 0; k < E.size(); ++k) Q.play.push_back(evNote(double(k), nota::dMidi(E[k]), 1));
        Q.playLen = 4;
        Q.bpm = 80;
        Q.q = "Quelle mélodie entendez-vous ?";
        Q.why = "Écoutez à nouveau en suivant la hauteur des notes sur la portée.";
    }
    return Q;
}

struct DrillState {
    std::string id;
    Question q;
    bool has = false;
    int chosen = -1;
    int n = 0, ok = 0, streak = 0;
    bool autoPlayed = false;
};
std::map<std::string, DrillState> gDrills;

const json* drillMeta(const std::string& id) {
    auto it = data().find("drills");   // pas de copie : on renvoie un pointeur vers les données
    if (it == data().end()) return nullptr;
    for (auto& d : *it)
        if (d.value("id", "") == id) return &d;
    return nullptr;
}

Cfg drillCfg(const std::string& id, const json& over) {
    Cfg c;
    const json* m = drillMeta(id);
    if (m)
        for (auto& o : m->value("opts", json::array())) c[o.value("k", "")] = o.contains("def") ? (o["def"].is_string() ? o["def"].get<std::string>() : o["def"].dump()) : "";
    auto& pc = prog().cfg;
    if (pc.contains(id))
        for (auto& [k, v] : pc[id].items())
            if (v.is_string()) c[k] = v.get<std::string>();
    if (over.is_object())
        for (auto& [k, v] : over.items()) c[k] = v.is_string() ? v.get<std::string>() : v.dump();
    return c;
}

void drillWidget(const std::string& id, const std::string& inst, const json& over, bool showOpts) {
    float s = S();
    DrillState& st = gDrills[inst];
    Cfg cfg = drillCfg(id, over);
    const json* meta = drillMeta(id);
    ImGui::PushID(inst.c_str());
    // réglages
    if (showOpts && meta && over.is_null()) {
        for (auto& o : meta->value("opts", json::array())) {
            std::string k = o.value("k", "");
            std::vector<std::pair<std::string, std::string>> items;
            if (k == "cat" && id == "terms") {
                items.push_back({"all", "Tout"});
                std::set<std::string> seen;
                for (auto& g : catalog().gloss)
                    if (seen.insert(g.cat).second) items.push_back({g.cat, g.cat});
            } else {
                for (auto& it : o.value("items", json::array())) items.push_back({it[0].is_string() ? it[0].get<std::string>() : it[0].dump(), it[1].is_string() ? it[1].get<std::string>() : it[1].dump()});
            }
            std::string cur = cfg[k], curLab = cur;
            for (auto& [v, l] : items)
                if (v == cur) curLab = l;
            ImGui::BeginGroup();
            ImGui::PushFont(theme().f.tiny);
            ImGui::TextDisabled("%s", o.value("label", "").c_str());
            ImGui::PopFont();
            ImGui::SetNextItemWidth(180 * s);
            if (ImGui::BeginCombo(("##" + k).c_str(), curLab.c_str())) {
                for (auto& [v, l] : items)
                    if (ImGui::Selectable(l.c_str(), v == cur)) {
                        prog().cfg[id][k] = v;
                        prog().save();
                        st.has = false;
                    }
                ImGui::EndCombo();
            }
            ImGui::EndGroup();
            ImGui::SameLine(0, 14 * s);
        }
        ImGui::NewLine();
    }
    if (!st.has || st.id != id) {
        st.id = id;
        st.q = genDrill(id, cfg);
        st.has = true;
        st.chosen = -1;
        st.autoPlayed = false;
    }
    Question& Q = st.q;
    std::string pkey = "drill:" + inst;
    // statistiques
    {
        int best = prog().best.count(id) ? prog().best[id] : 0;
        char b[160];
        std::snprintf(b, sizeof b, "Questions : %d   ·   Réussies : %d   ·   Série : %d   ·   Record : %d", st.n, st.ok, st.streak, best);
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(col::ink3));
        ImGui::TextUnformatted(b);
        ImGui::PopStyleColor();
    }
    ImGui::Dummy(ImVec2(1, 4 * s));
    float W = ImGui::GetContentRegionAvail().x;
    richText(Q.q, W, col::ink, 1.12f);
    ImGui::Dummy(ImVec2(1, 4 * s));
    if (!Q.staff.empty()) staffBox(pkey + ":st", cached(Q.staff), Q.sp, Q.showTs, Q.bpm, std::min(W, 520 * s), false);
    if (!Q.play.empty()) {
        if (!st.autoPlayed) {   // exercices d'oreille : la question se joue d'elle-même
            st.autoPlayed = true;
            if (Q.staff.empty())
                playEvs(pkey, Q.play, Q.playLen + 0.3, Q.bpm, Q.countIn);
        }
        bool on = isPlaying(pkey);
        std::string lab = std::string(on ? ICON_STOP "  Arrêter" : ICON_PLAY "  ") + (on ? "" : Q.playLabel);
        if (skeuo::glossButton("play", lab.c_str(), on, ImVec2(labelSize(lab.c_str()).x + 28 * s, 30 * s))) {
            if (on) audio().stopSeq();
            else playEvs(pkey, Q.play, Q.playLen + 0.3, Q.bpm, Q.countIn);
        }
    }
    ImGui::Dummy(ImVec2(1, 6 * s));
    // réponses
    int cols = std::max(1, std::min(Q.cols, int(Q.ans.size())));
    float gap = 8 * s;
    float cw = (W - gap * (cols - 1)) / cols;
    for (size_t i = 0; i < Q.ans.size(); ++i) {
        Ans& a = Q.ans[i];
        if (i % size_t(cols)) ImGui::SameLine(0, gap);
        ImVec2 p = ImGui::GetCursorScreenPos();
        float h = a.staff.empty() ? 40 * s : 0;
        if (!a.staff.empty()) {
            nota::DrawOpt o;
            o.sp = 8 * s;
            o.showTs = false;
            o.maxW = cw - 20 * s;
            h = nota::draw(nullptr, ImVec2(0, 0), cached(a.staff), o).y + 16 * s;
        }
        ImGui::PushID(int(i));
        bool click = ImGui::InvisibleButton("ans", ImVec2(cw, h)) && st.chosen < 0;
        bool hov = ImGui::IsItemHovered();
        ImGui::PopID();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImU32 bg = col::rgb(44, 44, 46), bd = col::rgb(255, 255, 255, 24);
        if (st.chosen >= 0) {
            if (a.ok) { bg = mixColor(col::rgb(44, 44, 46), col::accent, 0.45f); bd = col::accent; }
            else if (int(i) == st.chosen) { bg = col::rgb(70, 50, 30); bd = col::orange; }
        } else if (hov) bg = col::rgb(58, 58, 62);
        dl->AddRectFilled(p, ImVec2(p.x + cw, p.y + h), a.staff.empty() ? bg : (st.chosen >= 0 && (a.ok || int(i) == st.chosen) ? bg : IM_COL32(255, 253, 246, 255)), 9 * s);
        dl->AddRect(p, ImVec2(p.x + cw, p.y + h), bd, 9 * s, 0, st.chosen >= 0 && (a.ok || int(i) == st.chosen) ? 2.f : 1.f);
        if (a.staff.empty()) {
            float th = richTextAt(nullptr, ImVec2(0, 0), a.t, cw - 16 * s, col::ink, 1.f, true);
            richTextAt(dl, ImVec2(p.x + 8 * s, p.y + (h - th) / 2), a.t, cw - 16 * s, col::ink, 1.f, true);
        } else {
            nota::DrawOpt o;
            o.sp = 8 * s;
            o.showTs = false;
            o.maxW = cw - 20 * s;
            o.paper = true;
            o.center = true;
            nota::draw(dl, ImVec2(p.x + 10 * s, p.y + 4 * s), cached(a.staff), o);
        }
        if (click) {
            st.chosen = int(i);
            st.n++;
            if (a.ok) {
                st.ok++;
                st.streak++;
                int gain = 1 + std::min(2, st.streak / 5);
                prog().xp += gain;
                if (st.streak > (prog().best.count(id) ? prog().best[id] : 0)) prog().best[id] = st.streak;
                prog().save();
            } else {
                st.streak = 0;
            }
            if (!Q.reveal.empty()) tones(Q.reveal);
        }
    }
    if (st.chosen >= 0) {
        bool ok = Q.ans[size_t(st.chosen)].ok;
        ImGui::Dummy(ImVec2(1, 6 * s));
        std::string fb = std::string(ok ? "<b>Juste !</b> " : "<b>Pas tout à fait.</b> ") + Q.why + (ok ? " <small>+" + std::to_string(1 + std::min(2, (st.streak - 1) / 5)) + " XP</small>" : "");
        richText(fb, W, ok ? col::accentHi : col::orange, 1.f);
        ImGui::Dummy(ImVec2(1, 4 * s));
        if (skeuo::glossButton("next", "Question suivante  " ICON_CHEVRON_RIGHT, true, ImVec2(200 * s, 30 * s))) st.has = false;
    }
    ImGui::PopID();
}

// ======================================================================== outils
void metroTool(const std::string& key) {
    float s = S();
    static int bpm = 90, beats = 4, sub = 1;
    static bool on = false;
    static std::vector<double> taps;
    bool playing = isPlaying(key);
    if (on && !playing) on = false;
    auto start = [&]() {
        std::vector<SeqEv> evs;
        for (int b = 0; b < beats; ++b)
            for (int k = 0; k < sub; ++k) evs.push_back(evClick(b + double(k) / sub, b == 0 && k == 0));
        audio().playSeq(evs, bpm, beats, "grand", 0, true);
        gPlay.key = key;
        gPlay.id = audio().seqId();
        on = true;
    };
    ImGui::PushFont(theme().f.hero);
    ImGui::Text("%d", bpm);
    ImGui::PopFont();
    ImGui::SameLine();
    ImGui::AlignTextToFramePadding();
    ImGui::TextDisabled("battements par minute");
    ImGui::SetNextItemWidth(std::min(ImGui::GetContentRegionAvail().x, 420 * s));
    bool ch = ImGui::SliderInt("##bpm", &bpm, 30, 240, "");
    ImGui::SetNextItemWidth(140 * s);
    ch |= ImGui::SliderInt("Temps par mesure", &beats, 1, 12);
    ImGui::SetNextItemWidth(140 * s);
    const char* subs[] = {"Noires", "Croches", "Triolets", "Doubles croches"};
    int si = sub - 1;
    if (ImGui::Combo("Subdivision", &si, subs, 4)) { sub = si + 1; ch = true; }
    if (ch && on) start();
    if (skeuo::glossButton("go", on ? ICON_STOP "  Arrêter" : ICON_PLAY "  Démarrer", on, ImVec2(140 * s, 32 * s))) {
        if (on) { audio().stopSeq(); on = false; }
        else start();
    }
    ImGui::SameLine();
    if (skeuo::glossButton("tap", "Taper le tempo", false, ImVec2(140 * s, 32 * s))) {
        double t = ImGui::GetTime();
        if (!taps.empty() && t - taps.back() > 2) taps.clear();
        taps.push_back(t);
        if (taps.size() > 6) taps.erase(taps.begin());
        if (taps.size() >= 2) {
            bpm = std::clamp(int(std::lround(60.0 * (taps.size() - 1) / (taps.back() - taps.front()))), 30, 240);
            if (on) start();
        }
    }
    // voyants des temps
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    double b = on ? std::fmod(std::max(0.0, audio().seqBeat()), double(beats)) : -1;
    for (int i = 0; i < beats; ++i) {
        bool lit = b >= i && b < i + 0.3;
        dl->AddCircleFilled(ImVec2(p.x + 14 * s + i * 30 * s, p.y + 16 * s), 10 * s, lit ? (i == 0 ? col::orange : col::accent) : col::rgb(255, 255, 255, 30));
    }
    ImGui::Dummy(ImVec2(beats * 30 * s, 34 * s));
}

void circleTool() {
    float s = S();
    static int sel = 0;
    auto& d = data();
    float W = std::min(ImGui::GetContentRegionAvail().x, 520 * s);
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImVec2 c(p.x + W / 2, p.y + W / 2);
    float R1 = W * 0.47f, R2 = W * 0.33f, R3 = W * 0.2f;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImGui::InvisibleButton("circle", ImVec2(W, W));
    bool click = ImGui::IsItemClicked();
    ImVec2 mp = ImGui::GetIO().MousePos;
    float ma = std::atan2(mp.y - c.y, mp.x - c.x), mr = std::hypot(mp.x - c.x, mp.y - c.y);
    int hov = -1;
    for (int i = 0; i < 12; ++i) {
        float a0 = -IM_PI / 2 + (i - 0.5f) * IM_PI / 6, a1 = a0 + IM_PI / 6;
        float am = ma;
        while (am < a0) am += 2 * IM_PI;
        bool inside = am >= a0 && am < a1 && mr > R3 && mr < R1;
        if (inside) hov = i;
        ImU32 fill = i == sel ? col::accent : inside ? col::rgb(70, 70, 74) : col::rgb(52, 52, 56);
        dl->PathArcTo(c, R1, a0, a1, 12);
        dl->PathArcTo(c, R3, a1, a0, 12);
        dl->PathFillConvex(fill);
        dl->PathArcTo(c, R1, a0, a1, 12);
        dl->PathArcTo(c, R3, a1, a0, 12);
        dl->PathStroke(col::rgb(20, 20, 22), ImDrawFlags_Closed, 1.5f);
        float am2 = (a0 + a1) / 2;
        std::string maj = d["circMaj"][size_t(i)].get<std::string>(), mn = d["circMin"][size_t(i)].get<std::string>();
        ImFont* bf = theme().f.bold;
        ImVec2 ts = bf->CalcTextSizeA(bf->FontSize * 1.1f, FLT_MAX, 0, maj.c_str());
        sharpText(dl, bf, bf->FontSize * 1.1f, ImVec2(c.x + std::cos(am2) * (R1 + R2) / 2 - ts.x / 2, c.y + std::sin(am2) * (R1 + R2) / 2 - ts.y / 2), IM_COL32_WHITE, maj.c_str());
        ImFont* sf = theme().f.small;
        ImVec2 ts2 = sf->CalcTextSizeA(sf->FontSize, FLT_MAX, 0, mn.c_str());
        dl->AddText(sf, sf->FontSize, ImVec2(c.x + std::cos(am2) * (R2 + R3) / 2 - ts2.x / 2, c.y + std::sin(am2) * (R2 + R3) / 2 - ts2.y / 2), col::ink2, mn.c_str());
    }
    dl->AddCircle(c, R2, col::rgb(20, 20, 22), 0, 1.5f);
    int ks = d["circKs"][size_t(sel)].get<int>();
    std::string kt = ks == 0 ? "aucune altération" : std::to_string(std::abs(ks)) + (ks > 0 ? " ♯" : " ♭");
    ImFont* bf = theme().f.bold;
    ImVec2 ts = bf->CalcTextSizeA(bf->FontSize, FLT_MAX, 0, kt.c_str());
    dl->AddText(bf, bf->FontSize, ImVec2(c.x - ts.x / 2, c.y - ts.y / 2), col::ink, kt.c_str());
    if (click && hov >= 0) {
        sel = hov;
        std::string root = d["circMaj"][size_t(sel)].get<std::string>();
        tones(nota::chordDsl(root, "").midis);
    }
    std::string root = d["circMaj"][size_t(sel)].get<std::string>(), mn = d["circMin"][size_t(sel)].get<std::string>();
    std::string dsl = std::string("treble 4/4 K") + (ks >= 0 ? "+" : "") + std::to_string(ks) + " | r:w |]";
    richText("<b>" + root + " majeur</b> et sa relative <b>" + mn + " mineur</b> : " + kt + ". Chaque pas dans le sens des aiguilles d’une montre ajoute un dièse (une quinte plus haut).",
             ImGui::GetContentRegionAvail().x, col::ink2);
    staffBox("circle:ks", cached(dsl), 10, false, 90, std::min(ImGui::GetContentRegionAvail().x, 360 * s), false);
}

void rootPicker(const char* id, int* root) {
    static const char* R[] = {"Do", "Do♯", "Ré", "Mi♭", "Mi", "Fa", "Fa♯", "Sol", "La♭", "La", "Si♭", "Si"};
    ImGui::PushID(id);
    for (int i = 0; i < 12; ++i) {
        if (i) ImGui::SameLine(0, 3 * S());
        ImGui::PushID(i);
        if (pillButton(R[i], *root == i)) *root = i;
        ImGui::PopID();
    }
    ImGui::PopID();
}
const char* rootName(int i) {
    static const char* R[] = {"Do", "Do♯", "Ré", "Mi♭", "Mi", "Fa", "Fa♯", "Sol", "La♭", "La", "Si♭", "Si"};
    return R[((i % 12) + 12) % 12];
}

void scaleLab() {
    float s = S();
    static int root = 0, type = 0;
    rootPicker("sr", &root);
    auto& sc = nota::scales();
    std::vector<const char*> names;
    for (auto& x : sc) names.push_back(x.name);
    ImGui::SetNextItemWidth(260 * s);
    ImGui::Combo("Gamme", &type, names.data(), int(names.size()));
    auto d = nota::scaleDsl(rootName(root), sc[size_t(type)].id, "treble", false);
    staffBox("scalelab", cached(d.dsl), 10, true, 110);
    std::string nm;
    auto notes = nota::scaleNotes(rootName(root), sc[size_t(type)].iv, 4);
    for (size_t i = 0; i + 1 < notes.size(); ++i) nm += (i ? " – " : "") + std::string(nota::kFR[notes[i].idx]) + nota::accSym(notes[i].acc);
    std::string iv;
    for (size_t i = 1; i < sc[size_t(type)].iv.size(); ++i) {
        int dd = sc[size_t(type)].iv[i] - sc[size_t(type)].iv[i - 1];
        iv += (i > 1 ? " · " : "") + std::string(dd == 1 ? "½" : dd == 2 ? "1" : dd == 3 ? "1½" : std::to_string(dd));
    }
    richText("<b>" + d.name + "</b> : " + nm + "<br><small>Écarts (en tons) : " + iv + "</small>", ImGui::GetContentRegionAvail().x, col::ink2);
    std::set<int> hi(d.midis.begin(), d.midis.end());
    keyboard("slk", 60, 84, true, hi, 110 * s);
}

void chordLab() {
    float s = S();
    static int root = 0, type = 0;
    rootPicker("cr", &root);
    auto& ch = nota::chords();
    std::vector<const char*> names;
    for (auto& x : ch) names.push_back(x.name);
    ImGui::SetNextItemWidth(260 * s);
    ImGui::Combo("Accord", &type, names.data(), int(names.size()));
    auto d = nota::chordDsl(rootName(root), ch[size_t(type)].id);
    staffBox("chordlab", cached(d.dsl), 10, false, 80);
    if (skeuo::glossButton("arp", ICON_PLAY "  Arpège", false, ImVec2(110 * s, 28 * s))) {
        std::vector<SeqEv> evs;
        for (size_t i = 0; i < d.midis.size(); ++i) evs.push_back(evNote(i * 0.5, d.midis[i], 0.6));
        for (int m : d.midis) evs.push_back(evNote(d.midis.size() * 0.5 + 0.2, m, 2));
        playEvs("chordlab:arp", evs, d.midis.size() * 0.5 + 2.5, 100);
    }
    ImGui::SameLine();
    std::string nm;
    for (int m : d.midis) { auto sp = nota::spell(m, ch[size_t(type)].id == std::string("m") ? -1 : 0); (void)sp; }
    richText("<b>" + d.name + "</b>", ImGui::GetContentRegionAvail().x, col::ink);
    std::set<int> hi(d.midis.begin(), d.midis.end());
    keyboard("clk", 60, 84, true, hi, 110 * s);
}

void intLab() {
    float s = S();
    static int root = 0, iv = 6;
    static bool harm = false;
    rootPicker("ir", &root);
    std::vector<const char*> names;
    for (auto& x : ivAll()) names.push_back(x.name);
    ImGui::SetNextItemWidth(260 * s);
    ImGui::Combo("Intervalle", &iv, names.data(), int(names.size()));
    ImGui::SameLine();
    ImGui::Checkbox("Harmonique", &harm);
    const IvDef& g = ivAll()[size_t(iv)];
    nota::Root r = nota::parseRoot(rootName(root));
    int E = 28 + r.idx, o = E + g.deg - 1;
    int sdiff = nota::dMidi(E, r.acc) + g.semi - nota::dMidi(o);
    std::string B = nota::tokOf(E, r.acc), M = nota::tokOf(o, sdiff);
    std::string dsl = harm ? "treble 4/4 | [" + B + " " + M + "]:w |]" : "treble 4/4 | " + B + ":h " + M + ":h |]";
    staffBox("intlab", cached(dsl), 10, false, 80);
    richText("<b>" + std::string(g.name) + "</b> : " + std::to_string(g.deg) + " degrés, " + (g.semi == 1 ? std::string("½ ton") : std::to_string(g.semi) + " demi-tons") + ".",
             ImGui::GetContentRegionAvail().x, col::ink2);
    int m0 = nota::dMidi(E, r.acc);
    keyboard("ilk", 60, 84, true, {m0, m0 + g.semi}, 110 * s);
}

void tempiTool() {
    float s = S();
    static const std::vector<std::tuple<std::string, int, int, std::string>> T = {
        {"Grave", 40, 44, "très lent et solennel"}, {"Largo", 45, 60, "large, très lent"}, {"Adagio", 61, 76, "à l’aise, lent"},
        {"Andante", 77, 108, "en marchant"}, {"Moderato", 109, 120, "modéré"}, {"Allegro", 121, 156, "vif et joyeux"},
        {"Vivace", 157, 168, "vivant, rapide"}, {"Presto", 169, 200, "très rapide"}, {"Prestissimo", 201, 220, "le plus vite possible"}};
    if (ImGui::BeginTable("tempi", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH)) {
        ImGui::TableSetupColumn("Terme");
        ImGui::TableSetupColumn("Battements / min");
        ImGui::TableSetupColumn("Sens");
        ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, 110 * s);
        ImGui::TableHeadersRow();
        for (auto& [n, a, b, d] : T) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::PushFont(theme().f.bold);
            ImGui::TextUnformatted(n.c_str());
            ImGui::PopFont();
            ImGui::TableNextColumn();
            ImGui::Text("%d – %d", a, b);
            ImGui::TableNextColumn();
            ImGui::TextDisabled("%s", d.c_str());
            ImGui::TableNextColumn();
            std::string key = "tempi:" + n;
            bool on = isPlaying(key);
            if (skeuo::glossButton(key.c_str(), on ? ICON_STOP "  Stop" : ICON_PLAY "  Écouter", on, ImVec2(100 * s, 24 * s))) {
                if (on) audio().stopSeq();
                else {
                    std::vector<SeqEv> e;
                    for (int i = 0; i < 8; ++i) e.push_back(evClick(i, i % 4 == 0));
                    playEvs(key, e, 8, (a + b) / 2.0);
                }
            }
        }
        ImGui::EndTable();
    }
}

void rhythmsTool() {
    float s = S();
    auto& lib = data()["rhyLib"];
    static std::string cat;
    if (cat.empty() && lib.is_object() && !lib.empty()) cat = lib.begin().key();
    for (auto& [k, v] : lib.items()) {
        if (pillButton(k.c_str(), cat == k)) cat = k;
        ImGui::SameLine();
    }
    ImGui::NewLine();
    ImGui::Dummy(ImVec2(1, 6 * s));
    if (!lib.contains(cat)) return;
    float W = ImGui::GetContentRegionAvail().x;
    int cols = W > 760 * s ? 2 : 1;
    float cw = (W - 12 * s * (cols - 1)) / cols;
    int i = 0;
    for (auto& r : lib[cat]) {
        if (i % cols) ImGui::SameLine(0, 12 * s);
        ImGui::BeginGroup();
        std::string name = r[0], dsl = "perc 4/4 " + r[1].get<std::string>(), sub = r.size() > 2 ? r[2].get<std::string>() : "";
        ImGui::PushFont(theme().f.bold);
        ImGui::TextUnformatted(name.c_str());
        ImGui::PopFont();
        if (!sub.empty()) { ImGui::SameLine(); ImGui::TextDisabled("%s", sub.c_str()); }
        staffBox("rhy:" + cat + name, cached(dsl), 9, false, 80, cw, true, 4, true);
        ImGui::EndGroup();
        ++i;
    }
}

void gtrTool() {
    float s = S();
    auto& sh = data()["gtrShapes"];
    float W = ImGui::GetContentRegionAvail().x, cw = 120 * s;
    int cols = std::max(1, int((W + 10 * s) / (cw + 10 * s)));
    int i = 0;
    for (auto& [k, v] : sh.items()) {
        if (i % cols) ImGui::SameLine(0, 10 * s);
        guitarChord(k.c_str(), v.get<std::vector<int>>(), cw);
        ++i;
    }
    ImGui::TextDisabled("Cliquez sur un diagramme pour l’entendre.");
}

// détection de hauteur (autocorrélation normalisée, façon YIN simplifié)
double detectPitch(const std::vector<float>& x, double rate, float* clarity) {
    size_t n = x.size();
    *clarity = 0;
    if (n < 1024) return 0;
    double rms = 0;
    for (float v : x) rms += v * v;
    rms = std::sqrt(rms / n);
    if (rms < 0.01) return 0;
    size_t minLag = size_t(rate / 1200), maxLag = std::min(n / 2, size_t(rate / 50));
    std::vector<double> d(maxLag + 1, 0);
    for (size_t tau = 1; tau <= maxLag; ++tau) {
        double sum = 0;
        for (size_t i = 0; i + tau < n / 2 + maxLag && i + tau < n; ++i) {
            double df = x[i] - x[i + tau];
            sum += df * df;
        }
        d[tau] = sum;
    }
    // différence moyenne cumulée normalisée
    std::vector<double> cm(maxLag + 1, 1);
    double run = 0;
    for (size_t tau = 1; tau <= maxLag; ++tau) {
        run += d[tau];
        cm[tau] = run > 0 ? d[tau] * tau / run : 1;
    }
    size_t best = 0;
    for (size_t tau = minLag; tau <= maxLag; ++tau)
        if (cm[tau] < 0.15) {
            while (tau + 1 <= maxLag && cm[tau + 1] < cm[tau]) ++tau;
            best = tau;
            break;
        }
    if (!best) return 0;
    double t = double(best);
    if (best > 1 && best < maxLag) {
        double a = cm[best - 1], b = cm[best], c = cm[best + 1];
        double den = a - 2 * b + c;
        if (std::fabs(den) > 1e-12) t += 0.5 * (a - c) / den;
    }
    *clarity = float(1 - cm[best]);
    return rate / t;
}

// Accordages (1.6) : chromatique ou cordes d'un instrument (hauteurs MIDI, grave → aigu sauf ukulélé rentrant)
struct Tuning { const char* n; int nb; int m[6]; };
static const Tuning kTunings[] = {{"Chromatique", 0, {}},
                                  {"Guitare", 6, {40, 45, 50, 55, 59, 64}},
                                  {"Guitare Ré grave", 6, {38, 45, 50, 55, 59, 64}},
                                  {"Basse", 4, {28, 33, 38, 43}},
                                  {"Ukulélé", 4, {67, 60, 64, 69}},
                                  {"Violon", 4, {55, 62, 69, 76}}};

static std::string noteFR(int m) {
    return std::string(nota::kFR[nota::stepOf(nota::spell(m).d)]) + nota::accSym(nota::spell(m).a) + std::to_string(m / 12 - 1);
}

void tunerTool() {
    float s = S();
    Audio& au = audio();
    static int tun = 0;
    static float a4 = 440;
    {   // accordage + La de référence
        static const char* names[std::size(kTunings)];
        for (size_t i = 0; i < std::size(kTunings); ++i) names[i] = kTunings[i].n;
        skeuo::segmented("tunings", names, int(std::size(kTunings)), &tun);
        ImGui::SameLine(0, 14 * s);
        ImGui::SetNextItemWidth(150 * s);
        ImGui::SliderFloat("##a4", &a4, 415, 466, "La = %.0f Hz");
        if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) a4 = 440;
        tooltip("Diapason (double-clic : 440 Hz)");
    }
    const Tuning& T = kTunings[tun];
    if (T.nb) {   // cordes : un bouton par corde (joue la note de référence)
        for (int i = 0; i < T.nb; ++i) {
            if (i) ImGui::SameLine();
            ImGui::PushID(i);
            if (skeuo::glossButton("str", noteFR(T.m[i]).c_str(), false, ImVec2(62 * s, 30 * s), false, "Écouter la corde")) tone(T.m[i], 2);
            ImGui::PopID();
        }
    }
    ImGui::Dummy(ImVec2(1, 4 * s));
    if (!au.micOn()) {
        richText("L’accordeur écoute le <b>micro</b> de l’ordinateur et affiche la note jouée et l’écart en <b>cents</b>.", ImGui::GetContentRegionAvail().x, col::ink2);
        if (skeuo::glossButton("micon", ICON_MIC "  Activer le micro", true, ImVec2(190 * s, 32 * s))) au.micStart();
        if (!au.micError().empty()) richText(au.micError(), ImGui::GetContentRegionAvail().x, col::orange);
        return;
    }
    static double hz = 0, shown = 0;
    static float clar = 0;
    std::vector<float> buf(4096);
    buf.resize(au.micRecent(buf.data(), buf.size()));
    float c = 0;
    double f = detectPitch(buf, Audio::kRate, &c);
    if (f > 0 && c > 0.6f) { hz = f; clar = c; }
    else clar *= 0.95f;
    if (hz > 0) shown = shown > 0 ? shown + (hz - shown) * 0.35 : hz;
    double midi = shown > 0 ? 69 + 12 * std::log2(shown / double(a4)) : 0;
    int nearest = int(std::lround(midi));
    if (T.nb && shown > 0) {   // corde la plus proche
        int best = T.m[0];
        for (int i = 1; i < T.nb; ++i) if (std::fabs(T.m[i] - midi) < std::fabs(best - midi)) best = T.m[i];
        nearest = best;
    }
    double cents = (midi - nearest) * 100;
    float W = std::min(ImGui::GetContentRegionAvail().x, 520 * s);
    const char* hint = !T.nb || shown <= 0 ? nullptr : cents < -5 ? "Trop bas : tendez la corde" : cents > 5 ? "Trop haut : détendez la corde" : "Juste !";
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    float h = 220 * s;
    dl->AddRectFilled(p, ImVec2(p.x + W, p.y + h), col::rgb(28, 28, 30), 14 * s);
    ImVec2 pv(p.x + W / 2, p.y + h - 30 * s);
    float R = std::min(W * 0.42f, h * 0.72f);
    for (int k = -50; k <= 50; k += 5) {
        float a = -IM_PI / 2 + k / 50.f * 0.9f;
        float l = k % 25 == 0 ? 16 * s : 8 * s;
        dl->AddLine(ImVec2(pv.x + std::cos(a) * R, pv.y + std::sin(a) * R), ImVec2(pv.x + std::cos(a) * (R - l), pv.y + std::sin(a) * (R - l)),
                    k == 0 ? col::accent : col::rgb(255, 255, 255, 90), k == 0 ? 3.f : 1.5f);
    }
    bool good = shown > 0 && std::fabs(cents) < 5 && clar > 0.3f;
    if (shown > 0) {
        float a = -IM_PI / 2 + float(std::clamp(cents, -50.0, 50.0)) / 50.f * 0.9f;
        dl->AddLine(pv, ImVec2(pv.x + std::cos(a) * (R - 4 * s), pv.y + std::sin(a) * (R - 4 * s)), good ? col::accent : col::orange, 3 * s);
    }
    dl->AddCircleFilled(pv, 6 * s, col::ink);
    std::string nm = shown > 0 ? noteFR(nearest) : "—";
    ImFont* hf = theme().f.hero;
    ImVec2 ts = hf->CalcTextSizeA(hf->FontSize, FLT_MAX, 0, nm.c_str());
    dl->AddText(hf, hf->FontSize, ImVec2(pv.x - ts.x / 2, p.y + h * 0.36f), good ? col::accent : col::ink, nm.c_str());
    char info[128];
    if (shown > 0) std::snprintf(info, sizeof info, "%.1f Hz · %+d cents%s%s", shown, int(std::clamp(std::lround(cents), -999L, 999L)), hint ? " · " : "", hint ? hint : "");
    else std::snprintf(info, sizeof info, "Jouez une note…");
    ImFont* sf = theme().f.small;
    ImVec2 is = sf->CalcTextSizeA(sf->FontSize, FLT_MAX, 0, info);
    dl->AddText(sf, sf->FontSize, ImVec2(pv.x - is.x / 2, pv.y + 10 * s), col::ink2, info);
    ImGui::Dummy(ImVec2(W, h));
    // niveau d'entrée
    float lv = std::min(1.f, au.micLevel());
    ImVec2 q = ImGui::GetCursorScreenPos();
    dl->AddRectFilled(q, ImVec2(q.x + W, q.y + 5 * s), col::rgb(255, 255, 255, 20), 3 * s);
    dl->AddRectFilled(q, ImVec2(q.x + W * lv, q.y + 5 * s), col::accent, 3 * s);
    ImGui::Dummy(ImVec2(W, 10 * s));
    if (skeuo::glossButton("micoff", ICON_MIC "  Couper le micro", false, ImVec2(170 * s, 28 * s))) au.micStop();
    ImGui::SameLine();
    if (skeuo::glossButton("ref", "La de référence", false, ImVec2(140 * s, 28 * s))) tone(69, 2);
}

}  // namespace

void toolWidget(App& a, const std::string& id) {
    (void)a;
    float s = S();
    ImGui::PushID(id.c_str());
    if (id == "metro") metroTool("tool:metro");
    else if (id == "circle") circleTool();
    else if (id == "scalelab") scaleLab();
    else if (id == "chordlab") chordLab();
    else if (id == "intlab") intLab();
    else if (id == "piano") {
        static int names = 1;
        ImGui::RadioButton("Noms français", &names, 1);
        ImGui::SameLine();
        ImGui::RadioButton("Sans noms", &names, 0);
        keyboard("ref", 48, 84, names == 1, {60}, 140 * s);
        ImGui::TextDisabled("Le do central (do4) est surligné. Cliquez sur les touches pour les entendre.");
    } else if (id == "tempi") tempiTool();
    else if (id == "rhythms") rhythmsTool();
    else if (id == "gtr") gtrTool();
    else if (id == "tuner") tunerTool();
    ImGui::PopID();
}

// ======================================================================== leçons
namespace {

void quizBlock(const json& b, const std::string& key) {
    float s = S();
    static std::map<std::string, int> chosen;
    float W = ImGui::GetContentRegionAvail().x;
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->ChannelsSplit(2);
    dl->ChannelsSetCurrent(1);
    ImGui::SetCursorScreenPos(ImVec2(p.x + 16 * s, p.y + 14 * s));
    ImGui::BeginGroup();
    ImGui::PushFont(theme().f.tiny);
    ImGui::TextDisabled("QUESTION");
    ImGui::PopFont();
    richText(b.value("q", ""), W - 32 * s, col::ink, 1.05f);
    int a = b.value("a", 0);
    auto& opts = b["o"];
    int ch = chosen.count(key) ? chosen[key] : -1;
    for (size_t i = 0; i < opts.size(); ++i) {
        std::string t = opts[i].is_string() ? opts[i].get<std::string>() : opts[i].dump();
        ImVec2 q = ImGui::GetCursorScreenPos();
        float bw = W - 32 * s, bh = 34 * s;
        ImGui::PushID(int(i));
        bool click = ImGui::InvisibleButton("o", ImVec2(bw, bh)) && ch < 0;
        bool hov = ImGui::IsItemHovered();
        ImGui::PopID();
        ImU32 bg = hov && ch < 0 ? col::rgb(62, 62, 66) : col::rgb(48, 48, 51), bd = col::rgb(255, 255, 255, 20);
        if (ch >= 0 && int(i) == a) { bg = mixColor(col::rgb(48, 48, 51), col::accent, 0.4f); bd = col::accent; }
        else if (ch >= 0 && int(i) == ch) { bg = col::rgb(70, 50, 30); bd = col::orange; }
        dl->AddRectFilled(q, ImVec2(q.x + bw, q.y + bh), bg, 8 * s);
        dl->AddRect(q, ImVec2(q.x + bw, q.y + bh), bd, 8 * s);
        std::string lab = std::string(1, char('A' + i)) + ".  " + stripTags(t);
        dl->AddText(theme().f.ui, theme().f.ui->FontSize, ImVec2(q.x + 12 * s, q.y + (bh - theme().f.ui->FontSize) / 2), col::ink, lab.c_str());
        if (click) {
            chosen[key] = int(i);
            if (int(i) == a && !prog().quizOk.count(key)) {
                prog().quizOk.insert(key);
                prog().addXP(3, "bonne réponse");
            }
        }
        ImGui::Dummy(ImVec2(1, 2 * s));
    }
    if (ch >= 0) {
        bool ok = ch == a;
        richText(std::string(ok ? "<b>Juste !</b> " : "<b>Pas tout à fait.</b> ") + b.value("why", ""), W - 32 * s, ok ? col::accentHi : col::orange);
        if (!ok && skeuo::glossButton("retry", "Réessayer", false, ImVec2(100 * s, 26 * s))) chosen.erase(key);
    }
    ImGui::EndGroup();
    float h = ImGui::GetItemRectMax().y - p.y + 14 * s;
    dl->ChannelsSetCurrent(0);
    dl->AddRectFilled(p, ImVec2(p.x + W, p.y + h), col::card, 12 * s);
    dl->AddRect(p, ImVec2(p.x + W, p.y + h), col::border, 12 * s);
    dl->ChannelsMerge();
    ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + h));
    ImGui::Dummy(ImVec2(W, 1));
}

void listenBlock(const json& items, const std::string& key, bool pulse) {
    float s = S();
    float W = ImGui::GetContentRegionAvail().x;
    if (pulse) {
        for (size_t i = 0; i < items.size(); ++i) {
            auto& it = items[i];
            std::string lab = it[0], dsl = it[1], sub = it.size() > 3 ? it[3].get<std::string>() : "";
            double bpm = it.size() > 2 ? it[2].get<double>() : 80;
            ImGui::PushFont(theme().f.bold);
            ImGui::TextUnformatted(lab.c_str());
            ImGui::PopFont();
            if (!sub.empty()) { ImGui::SameLine(); ImGui::TextDisabled("%s", sub.c_str()); }
            staffBox(key + ":" + std::to_string(i), cached(dsl), 9, true, bpm, W, true, 4, true);
            ImGui::Dummy(ImVec2(1, 4 * s));
        }
        return;
    }
    float x = 0;
    for (size_t i = 0; i < items.size(); ++i) {
        auto& it = items[i];
        std::string lab = it[0], dsl = it[1];
        double bpm = it.size() > 2 ? it[2].get<double>() : 80;
        std::string k = key + ":" + std::to_string(i);
        bool on = isPlaying(k);
        std::string bl = std::string(on ? ICON_STOP "  " : ICON_PLAY "  ") + lab;
        float bw = labelSize(bl.c_str()).x + 26 * s;
        if (x > 0 && x + bw > W) x = 0;
        else if (x > 0) ImGui::SameLine(0, 8 * s);
        if (skeuo::glossButton(k.c_str(), bl.c_str(), on, ImVec2(bw, 30 * s))) {
            if (on) audio().stopSeq();
            else toggleScore(k, cached(dsl), bpm);
        }
        x += bw + 8 * s;
    }
}

void tableBlock(const json& b) {
    float s = S();
    auto& head = b["head"];
    auto& rows = b["rows"];
    int nc = int(head.size());
    for (auto& r : rows) nc = std::max(nc, int(r.size()));
    if (nc == 0) return;
    if (ImGui::BeginTable("tbl", nc, ImGuiTableFlags_RowBg | ImGuiTableFlags_Borders | ImGuiTableFlags_SizingStretchProp)) {
        ImGui::PushStyleColor(ImGuiCol_TableHeaderBg, ImGui::ColorConvertU32ToFloat4(col::rgb(58, 58, 62)));
        for (int c = 0; c < nc; ++c) ImGui::TableSetupColumn(c < int(head.size()) ? stripTags(head[size_t(c)].is_string() ? head[size_t(c)].get<std::string>() : head[size_t(c)].dump()).c_str() : "");
        if (!head.empty()) ImGui::TableHeadersRow();
        ImGui::PopStyleColor();
        for (auto& r : rows) {
            ImGui::TableNextRow();
            for (int c = 0; c < nc; ++c) {
                ImGui::TableNextColumn();
                if (c < int(r.size())) {
                    std::string t = r[size_t(c)].is_string() ? r[size_t(c)].get<std::string>() : r[size_t(c)].dump();
                    richText(t, ImGui::GetContentRegionAvail().x, c == 0 ? col::ink : col::ink2, 0.95f);
                }
            }
        }
        ImGui::EndTable();
    }
    (void)s;
}

void block(App& a, const json& b, const std::string& key) {
    float s = S();
    float W = ImGui::GetContentRegionAvail().x;
    std::string t = b.value("t", "");
    ImGui::PushID(key.c_str());
    if (t == "p") richText(b.value("x", ""), W, col::ink, 1.06f);
    else if (t == "h") {
        ImGui::Dummy(ImVec2(1, 6 * s));
        richText("<b>" + b.value("x", "") + "</b>", W, col::ink, 1.3f);
    } else if (t == "ul" || t == "ol") {
        int i = 0;
        for (auto& x : b["x"]) {
            ImVec2 p = ImGui::GetCursorScreenPos();
            std::string m = t == "ol" ? std::to_string(++i) + "." : "•";
            ImGui::GetWindowDrawList()->AddText(theme().f.bold, theme().f.bold->FontSize, ImVec2(p.x + 6 * s, p.y + 3 * s), col::accent, m.c_str());
            ImGui::SetCursorScreenPos(ImVec2(p.x + 26 * s, p.y));
            richText(x.get<std::string>(), W - 26 * s, col::ink, 1.02f);
        }
    } else if (t == "note") noteBox(b.value("k", "info"), b.value("x", ""));
    else if (t == "key") {
        std::string h = "<b>À retenir</b>";
        for (auto& x : b["x"]) h += std::string("<br>" ICON_CHECK "  ") + x.get<std::string>();
        noteBox("memo", h);
    } else if (t == "defs") {
        // cartes de définition (grille de 3, comme le HTML) : titre en couleur d'accent, texte dessous
        const auto& items = b["items"];
        int cols = W > 760 * s ? 3 : W > 480 * s ? 2 : 1;
        float gap = 12 * s, cw = (W - gap * float(cols - 1)) / float(cols), pad = 14 * s;
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImVec2 o = ImGui::GetCursorScreenPos();
        float y = o.y;
        for (size_t r0 = 0; r0 < items.size(); r0 += size_t(cols)) {
            dl->ChannelsSplit(2);
            dl->ChannelsSetCurrent(1);
            float rowH = 0;
            for (size_t k = r0; k < std::min(items.size(), r0 + size_t(cols)); ++k) {
                float x = o.x + float(k - r0) * (cw + gap);
                ImGui::SetCursorScreenPos(ImVec2(x + pad, y + pad - 2 * s));
                ImGui::BeginGroup();
                richText("<b>" + items[k][0].get<std::string>() + "</b>", cw - 2 * pad, col::accentHi, 1.12f);
                ImGui::Dummy(ImVec2(1, 2 * s));
                richText(items[k][1].get<std::string>(), cw - 2 * pad, col::ink, 1.0f);
                ImGui::EndGroup();
                rowH = std::max(rowH, ImGui::GetItemRectSize().y + 2 * pad);
            }
            dl->ChannelsSetCurrent(0);
            for (size_t k = r0; k < std::min(items.size(), r0 + size_t(cols)); ++k) {
                float x = o.x + float(k - r0) * (cw + gap);
                dl->AddRectFilled(ImVec2(x, y), ImVec2(x + cw, y + rowH), col::rgb(255, 255, 255, 12), 12 * s);
                dl->AddRect(ImVec2(x, y), ImVec2(x + cw, y + rowH), col::rgb(255, 255, 255, 18), 12 * s);
            }
            dl->ChannelsMerge();
            y += rowH + gap;
        }
        ImGui::SetCursorScreenPos(ImVec2(o.x, y));
        ImGui::Dummy(ImVec2(W, 1));
    } else if (t == "table") tableBlock(b);
    else if (t == "staff") {
        float sp = b.value("sp", 0.f) > 0 ? b.value("sp", 9.f) : 9.f;
        double bpm = b.value("bpm", 90.0);
        if (b.contains("g")) staffBox(key, cachedGrand(b["g"][0], b["g"][1]), sp, b.value("showTs", true), bpm);
        else staffBox(key, cached(b.value("s", "")), sp, b.value("showTs", true), bpm);
        caption(b.value("cap", ""));
    } else if (t == "listen") listenBlock(b["items"], key, false);
    else if (t == "pulse") listenBlock(b["items"], key, true);
    else if (t == "quiz") quizBlock(b, key);
    else if (t == "figs") {
        auto& it = b["items"];
        int cols = W > 900 * s ? 4 : W > 600 * s ? 3 : 2;
        float cw = (W - 10 * s * (cols - 1)) / cols;
        for (size_t i = 0; i < it.size(); ++i) {
            if (i % size_t(cols)) ImGui::SameLine(0, 10 * s);
            ImGui::BeginGroup();
            std::string lab = it[i][0], dsl = it[i][1], sub = it[i].size() > 2 ? it[i][2].get<std::string>() : "";
            staffBox(key + ":" + std::to_string(i), cached(dsl), 8, false, 80, cw);
            richText("<b>" + lab + "</b>" + (sub.empty() ? "" : "<br><small>" + sub + "</small>"), cw, col::ink, 0.95f, true);
            ImGui::EndGroup();
        }
        caption(b.value("cap", ""));
    } else if (t == "keys") {
        int from = b.value("from", 60), to = b.value("to", 72);
        std::set<int> hi;
        if (b.contains("hi"))
            for (auto& x : b["hi"])
                if (x.is_number()) hi.insert(x.get<int>());
        keyboard(key.c_str(), from, to, b.value("names", "fr") != "none", hi, 120 * s);
        caption(b.value("cap", ""));
    } else if (t == "scale") {
        std::string root = b.value("root", "Do"), type = b.value("type", "maj");
        auto d = nota::scaleDsl(root, type, b.value("clef", "treble"), b.value("down", false));
        const nota::ScaleDef* sd = nota::scale(type);
        std::string title = root + " " + (b.contains("title") ? b.value("title", "") : sd ? sd->name : "");
        ImGui::PushFont(theme().f.bold);
        ImGui::TextUnformatted(title.c_str());
        ImGui::PopFont();
        staffBox(key, cached(d.dsl), 9, true, b.value("bpm", 100.0));
        caption(b.value("cap", ""));
    } else if (t == "chord" || t == "chords") {
        json items = t == "chord" ? json::array({json::array({b.value("root", "Do"), b.value("q", "")})}) : b["items"];
        int cols = std::max(1, std::min(int(items.size()), W > 800 * s ? 4 : 2));
        float cw = (W - 10 * s * (cols - 1)) / cols;
        for (size_t i = 0; i < items.size(); ++i) {
            if (i % size_t(cols)) ImGui::SameLine(0, 10 * s);
            ImGui::BeginGroup();
            auto d = nota::chordDsl(items[i][0], items[i][1]);
            staffBox(key + ":" + std::to_string(i), cached(d.dsl), 8, false, 70, cw);
            richText("<b>" + d.name + "</b>", cw, col::ink, 0.95f, true);
            ImGui::EndGroup();
        }
        caption(b.value("cap", ""));
    } else if (t == "tab") {
        tabBlock(b["notes"], key);
        caption(b.value("cap", ""));
    } else if (t == "gtr") {
        auto& sh = data()["gtrShapes"];
        float cw = 120 * s;
        int i = 0;
        for (auto& id : b["ids"]) {
            std::string n = id;
            if (!sh.contains(n)) continue;
            if (i++) ImGui::SameLine(0, 10 * s);
            guitarChord(n.c_str(), sh[n].get<std::vector<int>>(), cw);
        }
        caption(b.value("cap", ""));
    } else if (t == "drill") {
        ImVec2 p = ImGui::GetCursorScreenPos();
        const json* m = drillMeta(b.value("id", ""));
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->ChannelsSplit(2);
        dl->ChannelsSetCurrent(1);
        ImGui::SetCursorScreenPos(ImVec2(p.x + 16 * s, p.y + 12 * s));
        ImGui::BeginGroup();
        ImGui::PushFont(theme().f.tiny);
        ImGui::TextDisabled("EXERCICE");
        ImGui::PopFont();
        ImGui::PushFont(theme().f.bold);
        ImGui::TextUnformatted(m ? m->value("n", "").c_str() : "Exercice");
        ImGui::PopFont();
        ImGui::PushItemWidth(-1);
        ImGui::BeginChild("##drillin", ImVec2(W - 32 * s, 0), ImGuiChildFlags_AutoResizeY, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoBackground);
        drillWidget(b.value("id", ""), key, b.contains("cfg") ? b["cfg"] : json::object(), false);
        ImGui::EndChild();
        ImGui::PopItemWidth();
        ImGui::EndGroup();
        float h = ImGui::GetItemRectMax().y - p.y + 14 * s;
        dl->ChannelsSetCurrent(0);
        dl->AddRectFilled(p, ImVec2(p.x + W, p.y + h), col::card, 12 * s);
        dl->AddRect(p, ImVec2(p.x + W, p.y + h), col::accent, 12 * s);
        dl->ChannelsMerge();
        ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + h));
        ImGui::Dummy(ImVec2(W, 1));
    } else if (t == "tool") {
        ImGui::BeginChild("##toolin", ImVec2(W, 0), ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_Borders, ImGuiWindowFlags_NoScrollbar);
        toolWidget(a, b.value("id", ""));
        ImGui::EndChild();
    }
    ImGui::PopID();
    ImGui::Dummy(ImVec2(1, 8 * s));
}

}  // namespace

void chapterPage(App& a, int ch, int* lesson) {
    (void)a;
    float s = S();
    auto& c = chapters()[size_t(ch)];
    float W = ImGui::GetContentRegionAvail().x;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImFont* bf = theme().f.bold;
    ImFont* sf = theme().f.small;
    int k = 0;
    for (auto& l : c["lessons"]) {
        std::string id = l.value("id", "");
        bool done = prog().done.count(id) > 0;
        ImVec2 p = ImGui::GetCursorScreenPos(), b(p.x + W, p.y + 54 * s);
        ImGui::PushID(k);
        if (ImGui::InvisibleButton("l", ImVec2(W, 54 * s))) *lesson = k;
        bool hov = ImGui::IsItemHovered();
        ImGui::PopID();
        dl->AddRectFilled(p, b, hov ? col::rgb(46, 46, 49) : col::card, 10 * s);
        dl->AddRect(p, b, col::border, 10 * s);
        ImVec2 cc(p.x + 28 * s, p.y + 27 * s);
        if (done) {
            dl->AddCircleFilled(cc, 13 * s, col::accent);
            svg::drawCentered(dl, ICON_CHECK, cc, 15 * s, IM_COL32_WHITE, 1.2f);
        } else {
            dl->AddCircle(cc, 13 * s, col::rgb(255, 255, 255, 60), 0, 1.5f * s);
            std::string num = std::to_string(k + 1);
            ImVec2 ns = bf->CalcTextSizeA(bf->FontSize, FLT_MAX, 0, num.c_str());
            dl->AddText(bf, bf->FontSize, ImVec2(std::round(cc.x - ns.x / 2), std::round(cc.y - ns.y / 2)), col::ink2, num.c_str());
        }
        dl->AddText(bf, bf->FontSize, ImVec2(p.x + 56 * s, p.y + 10 * s), col::ink, l.value("n", "").c_str());
        std::string sub = std::to_string(l.value("min", 0)) + " min";
        dl->AddText(sf, sf->FontSize, ImVec2(p.x + 56 * s, p.y + 30 * s), col::ink3, sub.c_str());
        const char* st = done ? "Terminée" : "Commencer  ›";
        ImVec2 ss = sf->CalcTextSizeA(sf->FontSize, FLT_MAX, 0, st);
        dl->AddText(sf, sf->FontSize, ImVec2(b.x - ss.x - 18 * s, p.y + (54 * s - ss.y) / 2), done ? col::accent : col::link, st);
        ImGui::Dummy(ImVec2(1, 2 * s));
        ++k;
    }
}

void lessonPage(App& a, int ch, int* lesson) {
    float s = S();
    auto& c = chapters()[size_t(ch)];
    auto& ls = c["lessons"];
    int li = std::clamp(*lesson, 0, int(ls.size()) - 1);
    auto& l = ls[size_t(li)];
    std::string id = l.value("id", "");
    float W = std::min(ImGui::GetContentRegionAvail().x, 900 * s);
    float off = std::max(0.f, (ImGui::GetContentRegionAvail().x - W) / 2);
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + off);
    ImGui::BeginGroup();
    ImGui::PushItemWidth(W);
    ImGui::PushFont(theme().f.tiny);
    std::string chn = c.value("n", "");
    for (auto& ch8 : chn) ch8 = char(std::toupper(static_cast<unsigned char>(ch8)));
    std::string hd = "CHAPITRE " + std::to_string(ch + 1) + " · " + chn + " · LEÇON " + std::to_string(li + 1) + "/" + std::to_string(ls.size());
    ImGui::TextDisabled("%s", hd.c_str());
    ImGui::PopFont();
    ImGui::PushFont(theme().f.hero);
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + W);
    ImGui::TextWrapped("%s", l.value("n", "").c_str());
    ImGui::PopTextWrapPos();
    ImGui::PopFont();
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(col::ink3));
    ImGui::Text("≈ %d min de lecture", l.value("min", 0));
    ImGui::PopStyleColor();
    ImGui::Dummy(ImVec2(1, 14 * s));
    int k = 0;
    ImGui::BeginChild("##lessonbody", ImVec2(W, 0), ImGuiChildFlags_AutoResizeY, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoBackground);
    for (auto& b : l["b"]) block(a, b, id + "#" + std::to_string(k++));
    ImGui::EndChild();
    ImGui::Dummy(ImVec2(1, 10 * s));
    bool done = prog().done.count(id) > 0;
    ImGui::GetWindowDrawList()->AddLine(ImGui::GetCursorScreenPos(), ImVec2(ImGui::GetCursorScreenPos().x + W, ImGui::GetCursorScreenPos().y), col::sep);
    ImGui::Dummy(ImVec2(1, 14 * s));
    const char* dl1 = done ? ICON_CHECK "  Leçon terminée" : ICON_CHECK "  Marquer comme terminée (+10 XP)";
    if (skeuo::glossButton("done", dl1, !done, ImVec2(labelSize(dl1).x + 32 * s, 34 * s)) && !done) {
        prog().done.insert(id);
        prog().addXP(10, "leçon terminée");
    }
    // leçon précédente / suivante, au-delà des chapitres (comme le HTML)
    int pc = ch, pl = li - 1, nc = ch, nl = li + 1;
    if (pl < 0 && ch > 0) { pc = ch - 1; pl = int(chapters()[size_t(pc)]["lessons"].size()) - 1; }
    if (nl >= int(ls.size())) { nc = ch + 1; nl = 0; }
    bool hasPrev = pl >= 0, hasNext = nc < int(chapters().size());
    auto nm = [&](int cc, int ll, bool next) {
        std::string n = chapters()[size_t(cc)]["lessons"][size_t(ll)].value("n", "");
        if (n.size() > 34) n = n.substr(0, 32) + "…";
        return next ? n + "  " ICON_CHEVRON_RIGHT : std::string(ICON_CHEVRON_LEFT "  ") + n;
    };
    std::string pn = hasPrev ? nm(pc, pl, false) : "", nn = hasNext ? nm(nc, nl, true) : "";
    float wn = hasNext ? labelSize(nn.c_str()).x + 32 * s : 0, wp = hasPrev ? labelSize(pn.c_str()).x + 32 * s : 0;
    ImGui::SameLine(std::max(ImGui::GetCursorPosX(), W - wn - wp - 10 * s + off));
    if (hasPrev && skeuo::glossButton("prev", pn.c_str(), false, ImVec2(wp, 34 * s))) {
        a.eduChapter = pc;
        *lesson = pl;
        audio().stopSeq();
        ImGui::SetScrollY(0);
    }
    if (hasPrev) ImGui::SameLine();
    if (hasNext && skeuo::glossButton("next", nn.c_str(), true, ImVec2(wn, 34 * s))) {
        a.eduChapter = nc;
        *lesson = nl;
        audio().stopSeq();
        ImGui::SetScrollY(0);
    }
    ImGui::PopItemWidth();
    ImGui::EndGroup();
    ImGui::Dummy(ImVec2(1, 30 * s));
}

// ======================================================================== onglets Exercices, Outils, Partitions
static const char* lucide(const std::string& n);
const char* lucideIcon(const std::string& n) { return lucide(n); }
static const char* lucide(const std::string& n) {
    if (n == "eye") return ICON_EYE;
    if (n == "headphones") return ICON_HEADPHONES;
    if (n == "music") return ICON_MUSIC;
    if (n == "plus-circle") return ICON_PLUS;
    if (n == "key") return ICON_KEYS;
    if (n == "trending-up") return ICON_TRENDING;
    if (n == "arrow-up-right") return ICON_ARROW_UR;
    if (n == "layers") return ICON_CHORDS;
    if (n == "bookmark") return ICON_BOOK;
    if (n == "clock") return ICON_CLOCK;
    if (n == "edit-3" || n == "edit") return ICON_PENCIL;
    if (n == "activity") return ICON_ACTIVITY;
    if (n == "compass") return ICON_COMPASS;
    if (n == "sliders") return ICON_SLIDERS;
    if (n == "grid") return ICON_GRID;
    if (n == "piano") return ICON_PIANO;
    if (n == "list") return ICON_LIST;
    if (n == "guitar") return ICON_GUITAR;
    if (n == "gauge" || n == "tuner") return ICON_TUNER;
    if (n == "timer" || n == "metronome") return ICON_METRONOME;
    if (n == "circle") return ICON_TARGET;
    return ICON_MUSIC;
}

static void cardGrid(const json& items, std::string* sel, const char* kind) {
    float s = S();
    float W = ImGui::GetContentRegionAvail().x;
    int cols = W > 900 * s ? 4 : W > 600 * s ? 3 : 2;
    float gap = 12 * s, cw = (W - gap * (cols - 1)) / cols, chh = 120 * s;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    int i = 0;
    for (auto& d : items) {
        if (i % cols) ImGui::SameLine(0, gap);
        ImVec2 p = ImGui::GetCursorScreenPos();
        std::string id = d.value("id", "");
        ImGui::PushID((std::string(kind) + id).c_str());
        if (ImGui::InvisibleButton("c", ImVec2(cw, chh))) { *sel = id; audio().stopSeq(); }
        bool hov = ImGui::IsItemHovered();
        ImGui::PopID();
        dl->AddRectFilled(p, ImVec2(p.x + cw, p.y + chh), hov ? col::rgb(46, 46, 49) : col::card, 12 * s);
        dl->AddRect(p, ImVec2(p.x + cw, p.y + chh), col::border, 12 * s);
        std::string ic = d.value("ic", "");
        if (std::string(kind) == "t") ic = id;
        dl->AddRectFilled(ImVec2(p.x + 14 * s, p.y + 14 * s), ImVec2(p.x + 52 * s, p.y + 52 * s), col::accent, 9 * s);
        svg::drawCentered(dl, lucide(ic), ImVec2(p.x + 33 * s, p.y + 33 * s), 22 * s, IM_COL32_WHITE, 1.f);
        dl->AddText(theme().f.bold, theme().f.bold->FontSize, ImVec2(p.x + 14 * s, p.y + 62 * s), col::ink, d.value("n", "").c_str());
        dl->AddText(theme().f.small, theme().f.small->FontSize, ImVec2(p.x + 14 * s, p.y + 84 * s), col::ink2, d.value("sub", "").c_str(), nullptr, cw - 28 * s);
        if (std::string(kind) == "d" && prog().best.count(id)) {
            std::string b = "record " + std::to_string(prog().best[id]);
            ImVec2 bs = theme().f.small->CalcTextSizeA(theme().f.small->FontSize, FLT_MAX, 0, b.c_str());
            dl->AddText(theme().f.small, theme().f.small->FontSize, ImVec2(p.x + cw - bs.x - 12 * s, p.y + 16 * s), col::ink3, b.c_str());
        }
        if (i % cols == cols - 1) ImGui::Dummy(ImVec2(1, gap - ImGui::GetStyle().ItemSpacing.y));
        ++i;
    }
}

static std::string gDrillSel, gToolSel;
static int gPieceSel = -1;
std::string& drillSel() { return gDrillSel; }
std::string& toolSel() { return gToolSel; }
int& pieceSel() { return gPieceSel; }
float& tempo() { return gTempo; }

void testSelect(const std::string& v) {
    if (v.rfind("d:", 0) == 0) gDrillSel = v.substr(2);
    if (v.rfind("t:", 0) == 0) gToolSel = v.substr(2);
    if (v.rfind("p:", 0) == 0) gPieceSel = std::atoi(v.c_str() + 2);
}

void exercisesTab(App& a) {
    (void)a;
    float s = S();
    std::string& sel = gDrillSel;
    auto& ds = data()["drills"];
    if (sel.empty()) {
        ImGui::PushFont(theme().f.hero);
        ImGui::TextUnformatted("Exercices");
        ImGui::PopFont();
        richText("Seize exercices générés à l’infini : lecture de notes, rythmes, intervalles, accords, tonalités, oreille… Chaque bonne réponse rapporte des points d’expérience.",
                 ImGui::GetContentRegionAvail().x * 0.8f, col::ink2);
        ImGui::Dummy(ImVec2(1, 10 * s));
        cardGrid(ds, &sel, "d");
        return;
    }
    const json* m = drillMeta(sel);
    ImGui::PushFont(theme().f.ui);
    if (skeuo::glossButton("back", ICON_CHEVRON_LEFT "  Tous les exercices", false, ImVec2(180 * s, 28 * s))) { sel.clear(); audio().stopSeq(); ImGui::PopFont(); return; }
    ImGui::PopFont();
    ImGui::PushFont(theme().f.hero);
    ImGui::TextUnformatted(m ? m->value("n", "").c_str() : sel.c_str());
    ImGui::PopFont();
    if (m && !m->value("tip", "").empty()) noteBox("tip", m->value("tip", ""));
    ImGui::Dummy(ImVec2(1, 6 * s));
    drillWidget(sel, "tab:" + sel, json(), true);
}

void toolsTab(App& a) {
    float s = S();
    std::string& sel = gToolSel;
    auto& ts = data()["tools"];
    if (sel.empty()) {
        ImGui::PushFont(theme().f.hero);
        ImGui::TextUnformatted("Outils");
        ImGui::PopFont();
        richText("Métronome, cercle des quintes, laboratoires de gammes, d’accords et d’intervalles, clavier de référence, rythmes, accords de guitare et accordeur.",
                 ImGui::GetContentRegionAvail().x * 0.8f, col::ink2);
        ImGui::Dummy(ImVec2(1, 10 * s));
        cardGrid(ts, &sel, "t");
        return;
    }
    std::string name = sel;
    for (auto& t : ts)
        if (t.value("id", "") == sel) name = t.value("n", "");
    if (skeuo::glossButton("back", ICON_CHEVRON_LEFT "  Tous les outils", false, ImVec2(160 * s, 28 * s))) { sel.clear(); audio().stopSeq(); return; }
    ImGui::PushFont(theme().f.hero);
    ImGui::TextUnformatted(name.c_str());
    ImGui::PopFont();
    ImGui::Dummy(ImVec2(1, 6 * s));
    toolWidget(a, sel);
}

void piecesTab(App& a) {
    float s = S();
    int& sel = gPieceSel;
    static float tempo = 1.f;
    auto& ps = data()["pieces"];
    if (sel < 0) {
        ImGui::PushFont(theme().f.hero);
        ImGui::TextUnformatted("Partitions");
        ImGui::PopFont();
        richText("Des morceaux célèbres à lire et à écouter, note après note, avec leur histoire. Ouvrez-les ensuite dans la Composition pour les modifier.",
                 ImGui::GetContentRegionAvail().x * 0.8f, col::ink2);
        ImGui::Dummy(ImVec2(1, 10 * s));
        float W = ImGui::GetContentRegionAvail().x;
        int cols = W > 900 * s ? 3 : 2;
        float gap = 12 * s, cw = (W - gap * (cols - 1)) / cols, chh = 96 * s;
        ImDrawList* dl = ImGui::GetWindowDrawList();
        for (size_t i = 0; i < ps.size(); ++i) {
            if (i % size_t(cols)) ImGui::SameLine(0, gap);
            ImVec2 p = ImGui::GetCursorScreenPos();
            ImGui::PushID(int(i));
            if (ImGui::InvisibleButton("p", ImVec2(cw, chh))) sel = int(i);
            bool hov = ImGui::IsItemHovered();
            ImGui::PopID();
            dl->AddRectFilled(p, ImVec2(p.x + cw, p.y + chh), hov ? col::rgb(46, 46, 49) : col::card, 12 * s);
            dl->AddRect(p, ImVec2(p.x + cw, p.y + chh), col::border, 12 * s);
            dl->AddRectFilled(ImVec2(p.x + 14 * s, p.y + 14 * s), ImVec2(p.x + 52 * s, p.y + 52 * s), col::accent, 9 * s);
            svg::drawCentered(dl, ICON_SCORE, ImVec2(p.x + 33 * s, p.y + 33 * s), 22 * s, IM_COL32_WHITE, 1.f);
            dl->AddText(theme().f.bold, theme().f.bold->FontSize, ImVec2(p.x + 64 * s, p.y + 16 * s), col::ink, ps[i].value("n", "").c_str());
            dl->AddText(theme().f.small, theme().f.small->FontSize, ImVec2(p.x + 64 * s, p.y + 38 * s), col::ink2, ps[i].value("sub", "").c_str(), nullptr, cw - 80 * s);
            if (i % size_t(cols) == size_t(cols - 1)) ImGui::Dummy(ImVec2(1, gap - ImGui::GetStyle().ItemSpacing.y));
        }
        return;
    }
    auto& p = ps[size_t(sel)];
    if (skeuo::glossButton("back", ICON_CHEVRON_LEFT "  Toutes les partitions", false, ImVec2(190 * s, 28 * s))) { sel = -1; audio().stopSeq(); return; }
    ImGui::PushFont(theme().f.hero);
    ImGui::TextUnformatted(p.value("n", "").c_str());
    ImGui::PopFont();
    ImGui::TextDisabled("%s", p.value("sub", "").c_str());
    ImGui::Dummy(ImVec2(1, 4 * s));
    const Score* scp = nullptr;   // références vers le cache (jamais vers un temporaire)
    if (p.contains("g")) {
        const std::string tr = p["g"][0], bs = p["g"][1];
        scp = &cachedGrand(tr, bs);
    } else {
        const std::string one = p.value("s", "");
        scp = &cached(one);
    }
    const Score& sc = *scp;
    std::string key = "piece:" + std::to_string(sel);
    double bpm = p.value("bpm", 90.0) * tempo;
    bool on = isPlaying(key);
    if (skeuo::glossButton("pp", on ? ICON_STOP "  Arrêter" : ICON_PLAY "  Écouter", on, ImVec2(120 * s, 30 * s))) toggleScore(key, sc, bpm);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(180 * s);
    ImGui::SliderFloat("##tempo", &tempo, 0.5f, 1.5f, "Tempo × %.2f");
    ImGui::SameLine();
    if (skeuo::glossButton("tocomp", ICON_KEYBOARD "  Ouvrir dans la Composition", false, ImVec2(250 * s, 30 * s))) {
        // nouveau projet : une piste par portée, une région de la longueur du morceau
        Project P;
        P.name = p.value("n", "Partition");
        P.bpm = p.value("bpm", 90.0);
        P.tsNum = sc.tsN;
        P.tsDen = sc.tsD;
        double len = 0;
        auto evs = nota::events(sc, &len);
        int nst = int(sc.clefs.size());
        for (int st = 0; st < nst; ++st) {
            Track t;
            t.id = newId('t');
            t.name = nst > 1 ? (st == 0 ? "Main droite" : "Main gauche") : "Mélodie";
            t.inst = sc.clefs[0] == "perc" || sc.clefs[0] == "perc5" ? "kit-acoustic" : "grand";
            Region r;
            r.id = newId('r');
            r.name = P.name;
            r.s = 0;
            r.len = std::ceil(len / sc.measureLen()) * sc.measureLen();
            r.ll = r.len;
            // répartition des notes : on rejoue la portée seule
            Score one = sc;
            one.clefs = {sc.clefs[size_t(st)]};
            for (auto& m : one.m) m.st[0] = m.st[st];
            for (auto& n : nota::events(one, nullptr)) r.notes.push_back({n.b, n.d, n.m < 0 ? 37 : n.m, n.v});
            t.regions.push_back(r);
            P.tracks.push_back(t);
        }
        (void)evs;
        a.doc.setProject(P);
        a.go(Mode::Comp);
        a.panels.show(P_Score);
        audio().stopSeq();
        a.notify("« " + P.name + " » ouvert dans la Composition (nouveau projet).");
    }
    ImGui::Dummy(ImVec2(1, 6 * s));
    staffBox(key, sc, 9, true, bpm, -1, false);   // même clé que « Écouter » : les notes jouées sont surlignées
    // le surlignage suit la lecture lancée par le bouton « Écouter »
    if (on) {
        // redessin avec la clé de lecture
    }
    caption(p.value("cap", ""));
    ImGui::Dummy(ImVec2(1, 6 * s));
    if (!p.value("notes", "").empty()) noteBox("info", p.value("notes", ""));
    if (p.contains("facts")) {
        ImGui::Dummy(ImVec2(1, 4 * s));
        sectionTitle("Le saviez-vous ?");
        for (auto& f : p["facts"]) {
            ImVec2 q = ImGui::GetCursorScreenPos();
            ImGui::GetWindowDrawList()->AddText(theme().f.bold, theme().f.bold->FontSize, ImVec2(q.x + 6 * s, q.y + 3 * s), col::accent, "•");
            ImGui::SetCursorScreenPos(ImVec2(q.x + 24 * s, q.y));
            richText(f.is_string() ? f.get<std::string>() : f.dump(), ImGui::GetContentRegionAvail().x - 24 * s, col::ink);
        }
    }
}

}  // namespace sq::edu

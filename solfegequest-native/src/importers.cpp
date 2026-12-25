// Importations de la Composition : fichiers MIDI (configurables), audio → notes (transcription), correction
// automatique des fausses notes, bounce Kontakt → banque .sqbank, MIDI de calibration. Partitions PDF : omr.cpp.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <memory>

#include "../third_party/imgui/imgui_internal.h"
#include "../third_party/sq_core/src/ncw_decoder.hpp"
#include "app.hpp"
#include "audio.hpp"
#include "banks.hpp"
#include "busy.hpp"
#include "catalog.hpp"
#include "core/music_correct.hpp"
#include "core/smf.hpp"
#include "core/transcribe.hpp"
#include "core/wav_auto_slicer.hpp"
#include "icons.hpp"
#include "importers.hpp"
#include "score_export.hpp"
#include "skeuo.hpp"
#include "theme.hpp"
#include "util.hpp"

namespace fs = std::filesystem;

namespace sq {

static fs::path u8p(const std::string& s) {
#ifdef _WIN32
    return fs::path(std::u8string(s.begin(), s.end()));
#else
    return fs::path(s);
#endif
}
static std::string baseName(const std::string& p) {
    std::string n = p;
    size_t a = n.find_last_of("/\\");
    if (a != std::string::npos) n = n.substr(a + 1);
    size_t d = n.find_last_of('.');
    if (d != std::string::npos) n = n.substr(0, d);
    return n;
}

// ======================================================================== correspondances General MIDI
std::string gmInstrument(int program, bool drums) {
    if (drums) return "kit-acoustic";
    if (program < 0) return "grand";
    static const struct { int lo, hi; const char* id; } map[] = {
        {0, 1, "grand"},     {2, 3, "upright"},   {4, 5, "epiano"},    {6, 6, "harpsichord"}, {7, 7, "harpsichord"}, {8, 8, "celesta"},
        {9, 10, "vibes"},    {11, 11, "vibes"},   {12, 13, "marimba"}, {14, 15, "vibes"},     {16, 18, "organ"},     {19, 19, "pipeorg"},
        {20, 23, "accordion"}, {24, 24, "nylon"}, {25, 25, "folk"},    {26, 28, "eclean"},    {29, 31, "edrive"},    {32, 32, "upbass"},
        {33, 37, "ebass"},   {38, 39, "bsynth"},  {40, 40, "violin"},  {41, 41, "violin"},    {42, 42, "cello"},     {43, 43, "cbass"},
        {44, 45, "strings"}, {46, 46, "harp"},    {47, 47, "kit-perc"}, {48, 51, "strings"},  {52, 54, "choir"},     {55, 55, "strings"},
        {56, 56, "trumpet"}, {57, 57, "trombone"}, {58, 58, "brass"},  {59, 59, "trumpet"},   {60, 60, "horn"},      {61, 63, "brass"},
        {64, 67, "sax"},     {68, 69, "clarinet"}, {70, 70, "bassoon"}, {71, 71, "clarinet"}, {72, 79, "flute"},     {80, 80, "sqlead"},
        {81, 87, "lead"},    {88, 95, "pad"},     {96, 103, "sweep"},  {104, 104, "pipa"},    {105, 105, "folk"},    {106, 106, "pipa"},
        {107, 107, "kora"},  {108, 108, "kalimba"}, {109, 111, "erhu"}, {112, 119, "kit-perc"}, {120, 127, "pad"},
    };
    for (auto& m : map)
        if (program >= m.lo && program <= m.hi) return m.id;
    return "grand";
}

// grille de quantification (en noires) : 0 = aucune
static double quantizeBeat(double b, double grid) { return grid > 0 ? std::round(b / grid) * grid : b; }

// ======================================================================== état des fenêtres
namespace {
struct MidiState {
    bool open = false;
    std::string path;
    audio::smf::File file;
    std::vector<bool> use;
    std::vector<int> inst;          // index dans catalog().instruments
    bool replace = true, takeTempo = true, correct = false;
    int quant = 3;                  // 0 aucune, 1 noire, 2 croche, 3 double, 4 triple, 5 triolet de croches
    int transpose = 0;
};
struct AudioState {
    bool open = false;
    std::string path, name;
    std::vector<float> mono;
    double rate = 44100;
    std::vector<audio::transcribe::Note> notes;
    double bpmEst = 0;
    bool useEst = false, correct = true, quant = true;
    int instIdx = 0;
    std::string fromRegion;        // transcription d'une prise du projet
    std::string error;
};
struct CorrectState {
    bool open = false;
    std::string region;
    int keyMode = 0;               // 0 auto, 1.. forcée (24 tonalités)
    int preset = 0;                // 0 MIDI joué, 1 audio / chant
    float strength = 1.f;          // multiplicateur de la pénalité hors gamme
};
struct BounceState {
    bool open = false;
    std::string wav, report, error;
    int lo = 40, hi = 76, step = 3, layers = 3;
};
MidiState gMidi;
AudioState gAudio;
CorrectState gCorr;
BounceState gBounce;

int instIndex(const std::string& id) {
    auto& v = catalog().instruments;
    for (size_t i = 0; i < v.size(); ++i)
        if (v[i].id == id) return int(i);
    return 0;
}
bool instCombo(const char* id, int* idx, float w) {
    auto& v = catalog().instruments;
    if (v.empty()) return false;
    *idx = std::clamp(*idx, 0, int(v.size()) - 1);
    ImGui::SetNextItemWidth(w);
    bool ch = false;
    if (ImGui::BeginCombo(id, v[size_t(*idx)].name.c_str())) {
        std::string cat;
        for (size_t i = 0; i < v.size(); ++i) {
            if (v[i].cat != cat) { cat = v[i].cat; ImGui::SeparatorText(cat.c_str()); }
            if (ImGui::Selectable(v[i].name.c_str(), int(i) == *idx)) { *idx = int(i); ch = true; }
        }
        ImGui::EndCombo();
    }
    return ch;
}
const double kGrids[] = {0, 1, 0.5, 0.25, 0.125, 1.0 / 3};
const char* kGridNames[] = {"Aucune", "Noire", "Croche", "Double croche", "Triple croche", "Triolet de croches"};

std::vector<float> toMono(const audio::import::AudioSampleBuffer& b) {
    std::vector<float> m(b.frameCount());
    for (size_t i = 0; i < m.size(); ++i) {
        float s = 0;
        for (int c = 0; c < b.channels; ++c) s += b.interleaved[i * b.channels + size_t(c)];
        m[i] = s / (32768.f * b.channels);
    }
    return m;
}

void beginModal(const char* title, bool* open, ImVec2 size) {
    float s = theme().scale;
    ImGui::SetNextWindowSize(ImVec2(size.x * s, size.y * s), ImGuiCond_Appearing);
    ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(ImVec2(vp->WorkPos.x + vp->WorkSize.x / 2, vp->WorkPos.y + vp->WorkSize.y / 2), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowBgAlpha(0.97f);   // fenêtre de dialogue lisible au-dessus des panneaux (thème « verre »)
    ImGui::Begin(title, open, ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings);
}
}  // namespace

int catalogInstIndex(const std::string& id) { return instIndex(id); }
bool catalogInstCombo(const char* id, int* idx, float w) { return instCombo(id, idx, w); }
void beginImportModal(const char* title, bool* open, ImVec2 size) { beginModal(title, open, size); }

// ======================================================================== MIDI
void openMidiImport(const std::string& path) {
    gMidi = MidiState{};
    gMidi.path = path;
    gMidi.file = audio::smf::readFile(u8p(path));
    if (!gMidi.file.error.empty()) { app().notify("MIDI illisible : " + gMidi.file.error); return; }
    for (auto& t : gMidi.file.tracks) {
        gMidi.use.push_back(true);
        gMidi.inst.push_back(instIndex(gmInstrument(t.program, t.drums())));
    }
    gMidi.open = true;
}

static void applyMidi(App& a) {
    auto& F = gMidi.file;
    double grid = kGrids[gMidi.quant];
    Project P = gMidi.replace ? Project{} : a.doc.P;
    if (gMidi.replace) {
        P.name = baseName(gMidi.path);
        P.tracks.clear();
    }
    if (gMidi.takeTempo || gMidi.replace) {
        P.bpm = std::round(F.bpm);
        P.tsNum = F.tsNum;
        P.tsDen = F.tsDen;
        static const int majorPc[15] = {11, 6, 1, 8, 3, 10, 5, 0, 7, 2, 9, 4, 11, 6, 1};   // armure −7..7 → tonique majeure
        int pc = majorPc[F.keySharps + 7];
        P.keyRoot = F.keyMinor ? (pc + 9) % 12 : pc;
        P.keyMode = F.keyMinor ? "min" : "maj";
    }
    int corrected = 0;
    for (size_t i = 0; i < F.tracks.size(); ++i) {
        if (!gMidi.use[i]) continue;
        auto& T = F.tracks[i];
        Track t;
        t.id = newId('t');
        t.name = T.name.empty() ? "Piste MIDI " + std::to_string(i + 1) : T.name;
        t.inst = catalog().instruments[size_t(gMidi.inst[i])].id;
        Region r;
        r.id = newId('r');
        r.name = t.name;
        r.s = 0;
        std::vector<audio::music::NoteIn> in;
        for (auto& n : T.notes) {
            double b = quantizeBeat(n.beat, grid), d = grid > 0 ? std::max(grid, quantizeBeat(n.beats, grid)) : n.beats;
            int key = std::clamp(n.key + (T.drums() ? 0 : gMidi.transpose), 0, 127);
            r.notes.push_back({b, d, key, n.vel});
            in.push_back({b, d, double(key), n.vel});
        }
        if (gMidi.correct && !T.drums() && !in.empty()) {
            auto res = audio::music::correct(in, audio::music::midiOptions());
            for (size_t k = 0; k < r.notes.size(); ++k) r.notes[k].m = res.pitch[k];
            corrected += res.changed;
        }
        double end = 0;
        for (auto& n : r.notes) end = std::max(end, n.t + n.d);
        double bar = P.barBeats();
        r.len = std::max(bar, std::ceil(end / bar) * bar);
        r.ll = r.len;
        t.regions.push_back(r);
        P.tracks.push_back(t);
    }
    if (gMidi.replace) a.doc.setProject(P);
    else a.doc.edit("Importer un MIDI", [&](Project& Q) { Q = P; });
    a.notify("MIDI importé" + (gMidi.correct ? " — " + std::to_string(corrected) + " fausse(s) note(s) corrigée(s)" : std::string()) + ".");
    gMidi.open = false;
}

static void midiWindow(App& a) {
    if (!gMidi.open) return;
    float s = theme().scale;
    beginModal("Importer un fichier MIDI###midiimp", &gMidi.open, ImVec2(760, 600));
    auto& F = gMidi.file;
    ImGui::TextUnformatted(baseName(gMidi.path).c_str());
    ImGui::TextDisabled("Format %d · %zu piste(s) · %.0f BPM · %d/%d · armure %+d%s", F.format, F.tracks.size(), F.bpm, F.tsNum, F.tsDen, F.keySharps, F.keyMinor ? " (mineur)" : "");
    if (F.tempos.size() > 1) ImGui::TextDisabled("%zu changements de tempo : les notes restent placées en temps musicaux.", F.tempos.size() - 1);
    ImGui::SeparatorText("Pistes");
    if (ImGui::BeginTable("mt", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_ScrollY, ImVec2(0, 260 * s))) {
        ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, 28 * s);
        ImGui::TableSetupColumn("Piste");
        ImGui::TableSetupColumn("Notes", ImGuiTableColumnFlags_WidthFixed, 70 * s);
        ImGui::TableSetupColumn("Instrument", ImGuiTableColumnFlags_WidthFixed, 230 * s);
        ImGui::TableHeadersRow();
        for (size_t i = 0; i < F.tracks.size(); ++i) {
            ImGui::PushID(int(i));
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            bool u = gMidi.use[i];
            if (ImGui::Checkbox("##u", &u)) gMidi.use[i] = u;
            ImGui::TableNextColumn();
            std::string nm = F.tracks[i].name.empty() ? "Piste " + std::to_string(i + 1) : F.tracks[i].name;
            ImGui::TextUnformatted(nm.c_str());
            if (F.tracks[i].drums()) { ImGui::SameLine(); ImGui::TextDisabled("(batterie)"); }
            else if (F.tracks[i].program >= 0) { ImGui::SameLine(); ImGui::TextDisabled("(programme GM %d)", F.tracks[i].program + 1); }
            ImGui::TableNextColumn();
            ImGui::Text("%zu", F.tracks[i].notes.size());
            ImGui::TableNextColumn();
            instCombo("##inst", &gMidi.inst[i], 220 * s);
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    ImGui::SeparatorText("Options");
    if (ImGui::RadioButton("Nouveau projet", gMidi.replace)) gMidi.replace = true;
    ImGui::SameLine();
    if (ImGui::RadioButton("Ajouter au projet en cours", !gMidi.replace)) gMidi.replace = false;
    if (gMidi.replace) gMidi.takeTempo = true;
    ImGui::BeginDisabled(gMidi.replace);
    ImGui::Checkbox("Reprendre tempo, mesure et tonalité du fichier", &gMidi.takeTempo);
    ImGui::EndDisabled();
    ImGui::SetNextItemWidth(200 * s);
    ImGui::Combo("Quantification", &gMidi.quant, kGridNames, 6);
    ImGui::SetNextItemWidth(200 * s);
    ImGui::SliderInt("Transposition (demi-tons)", &gMidi.transpose, -24, 24);
    ImGui::Checkbox("Corriger automatiquement les fausses notes (tonalité et contexte)", &gMidi.correct);
    ImGui::Dummy(ImVec2(1, 6 * s));
    if (skeuo::glossButton("go", ICON_CHECK "  Importer", true, ImVec2(140 * s, 30 * s))) applyMidi(a);
    ImGui::SameLine();
    if (skeuo::glossButton("cancel", "Annuler", false, ImVec2(100 * s, 30 * s))) gMidi.open = false;
    ImGui::End();
}

// ======================================================================== audio → notes
// détection de hauteur puis découpage en notes : sur un fil séparé, avec l'écran de chargement
static void runTranscription() {
    busy::run("Audio → notes", [](busy::Progress& p) {
        p.step("Détection de la hauteur");
        p.value = 0.1f;
        auto fr = audio::transcribe::pitchTrack(gAudio.mono, gAudio.rate);
        p.step("Découpage en notes");
        p.value = 0.75f;
        gAudio.notes = audio::transcribe::segment(fr);
        p.step("Estimation du tempo");
        p.value = 0.92f;
        gAudio.bpmEst = audio::transcribe::estimateTempo(gAudio.notes);
        p.value = 1.f;
    }, [] { gAudio.open = true; });
}

void openAudioTranscription(const std::string& path) {
    if (busy::active()) return;
    gAudio = AudioState{};
    gAudio.path = path;
    gAudio.name = baseName(path);
    gAudio.instIdx = instIndex("grand");
    busy::run("Audio → notes", [path](busy::Progress& p) {
        p.step("Lecture du fichier audio");
        try {
            auto b = audio::import::loadAudioFile(u8p(path));
            gAudio.mono = toMono(b);
            gAudio.rate = b.sampleRate;
        } catch (const std::exception& e) {
            gAudio.error = e.what();
            return;
        }
        p.step("Détection de la hauteur");
        p.value = 0.25f;
        auto fr = audio::transcribe::pitchTrack(gAudio.mono, gAudio.rate);
        p.step("Découpage en notes");
        p.value = 0.8f;
        gAudio.notes = audio::transcribe::segment(fr);
        p.step("Estimation du tempo");
        p.value = 0.94f;
        gAudio.bpmEst = audio::transcribe::estimateTempo(gAudio.notes);
        p.value = 1.f;
    }, [] {
        if (!gAudio.error.empty()) { app().notify("Audio illisible : " + gAudio.error); return; }
        gAudio.open = true;
    });
}

void openTakeTranscription(const std::string& regionId) {
    if (busy::active()) return;
    Region* r = app().doc.P.region(regionId);
    if (!r || !r->extra.contains("wav")) return;
    auto pcm = Audio::clip(r->extra["wav"].get<std::string>());
    if (!pcm) return;
    gAudio = AudioState{};
    gAudio.mono.assign(pcm->begin(), pcm->end());
    gAudio.rate = Audio::kRate;
    gAudio.name = r->name;
    gAudio.fromRegion = regionId;
    gAudio.instIdx = instIndex("grand");
    runTranscription();
}

static void applyAudio(App& a) {
    double bpm = gAudio.useEst && gAudio.bpmEst > 0 ? gAudio.bpmEst : a.doc.P.bpm;
    double start = 0;
    if (!gAudio.fromRegion.empty())
        if (Region* r = a.doc.P.region(gAudio.fromRegion)) start = r->s;
    std::vector<audio::music::NoteIn> in;
    for (auto& n : gAudio.notes) in.push_back({n.sec * bpm / 60, n.secs * bpm / 60, n.pitch, n.vel});
    std::vector<int> pitch;
    int changed = 0;
    std::string keyName;
    if (gAudio.correct) {
        auto res = audio::music::correct(in, audio::music::audioOptions());
        pitch = res.pitch;
        changed = res.changed;
        keyName = res.key.name();
    } else {
        for (auto& n : in) pitch.push_back(int(std::lround(n.pitch)));
    }
    Track t;
    t.id = newId('t');
    t.name = "Transcription · " + gAudio.name;
    t.inst = catalog().instruments[size_t(gAudio.instIdx)].id;
    Region r;
    r.id = newId('r');
    r.name = gAudio.name;
    r.s = start;
    for (size_t i = 0; i < in.size(); ++i) {
        double b = gAudio.quant ? quantizeBeat(in[i].t, 0.25) : in[i].t;
        double d = gAudio.quant ? std::max(0.25, quantizeBeat(in[i].d, 0.25)) : in[i].d;
        r.notes.push_back({b, d, std::clamp(pitch[i], 0, 127), in[i].vel});
    }
    double end = 0;
    for (auto& n : r.notes) end = std::max(end, n.t + n.d);
    r.len = std::max(a.doc.P.barBeats(), std::ceil(end / a.doc.P.barBeats()) * a.doc.P.barBeats());
    r.ll = r.len;
    t.regions.push_back(r);
    bool setBpm = gAudio.useEst && gAudio.bpmEst > 0 && gAudio.fromRegion.empty();
    a.doc.edit("Transcrire l'audio", [&](Project& P) {
        if (setBpm) P.bpm = std::round(bpm);
        P.tracks.push_back(t);
    });
    a.doc.selTrack = t.id;
    a.doc.selRegion = r.id;
    a.notify(std::to_string(r.notes.size()) + " notes transcrites" + (gAudio.correct ? " — tonalité " + keyName + ", " + std::to_string(changed) + " corrigée(s)" : std::string()) + ".");
    gAudio.open = false;
}

static void audioWindow(App& a) {
    if (!gAudio.open) return;
    float s = theme().scale;
    beginModal("Audio → notes###audioimp", &gAudio.open, ImVec2(760, 520));
    ImGui::TextUnformatted(gAudio.name.c_str());
    ImGui::TextDisabled("%.1f s · %zu notes détectées · tempo estimé %.0f BPM", gAudio.mono.size() / gAudio.rate, gAudio.notes.size(), gAudio.bpmEst);
    ImGui::TextDisabled("Transcription monophonique : voix, instrument mélodique (une note à la fois).");
    // aperçu : hauteur brute (points) et notes corrigées (barres)
    ImVec2 p = ImGui::GetCursorScreenPos();
    float W = ImGui::GetContentRegionAvail().x, H = 180 * s;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(p, ImVec2(p.x + W, p.y + H), col::rgb(28, 28, 30), 8 * s);
    double dur = std::max(0.5, gAudio.mono.size() / gAudio.rate);
    double lo = 127, hi = 0;
    for (auto& n : gAudio.notes) { lo = std::min(lo, n.pitch); hi = std::max(hi, n.pitch); }
    if (hi < lo) { lo = 55; hi = 75; }
    lo -= 2; hi += 2;
    std::vector<audio::music::NoteIn> in;
    for (auto& n : gAudio.notes) in.push_back({n.sec, n.secs, n.pitch, n.vel});
    auto res = audio::music::correct(in, audio::music::audioOptions());
    auto Y = [&](double m) { return float(p.y + H - (m - lo) / (hi - lo) * H); };
    for (size_t i = 0; i < gAudio.notes.size(); ++i) {
        auto& n = gAudio.notes[i];
        float x0 = float(p.x + n.sec / dur * W), x1 = float(p.x + (n.sec + n.secs) / dur * W);
        int m = gAudio.correct ? res.pitch[i] : int(std::lround(n.pitch));
        bool moved = gAudio.correct && m != int(std::lround(n.pitch));
        dl->AddRectFilled(ImVec2(x0, Y(m) - 3 * s), ImVec2(std::max(x0 + 2, x1), Y(m) + 3 * s), moved ? col::orange : col::accent, 2 * s);
        dl->AddLine(ImVec2(x0, Y(n.pitch)), ImVec2(x1, Y(n.pitch)), IM_COL32(255, 255, 255, 120), 1.f);
    }
    ImGui::Dummy(ImVec2(W, H));
    ImGui::TextDisabled("Trait fin : hauteur mesurée · barre : note retenue (orange : corrigée)%s",
                        gAudio.correct ? (" · tonalité détectée : " + res.key.name()).c_str() : "");
    ImGui::Checkbox("Corriger les fausses notes (gamme et contexte mélodique)", &gAudio.correct);
    ImGui::Checkbox("Quantifier à la double croche", &gAudio.quant);
    ImGui::BeginDisabled(gAudio.bpmEst <= 0 || !gAudio.fromRegion.empty());
    ImGui::Checkbox("Adopter le tempo estimé", &gAudio.useEst);
    ImGui::EndDisabled();
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Instrument");
    ImGui::SameLine();
    instCombo("##ai", &gAudio.instIdx, 240 * s);
    ImGui::Dummy(ImVec2(1, 6 * s));
    ImGui::BeginDisabled(gAudio.notes.empty());
    if (skeuo::glossButton("go", ICON_CHECK "  Créer la piste", true, ImVec2(170 * s, 30 * s))) applyAudio(a);
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (skeuo::glossButton("cancel", "Annuler", false, ImVec2(100 * s, 30 * s))) gAudio.open = false;
    ImGui::End();
}

// ======================================================================== correction d'une région
void openCorrection(const std::string& regionId) {
    gCorr = CorrectState{};
    gCorr.region = regionId;
    gCorr.open = true;
}

static void correctWindow(App& a) {
    if (!gCorr.open) return;
    float s = theme().scale;
    Region* r = a.doc.P.region(gCorr.region);
    if (!r) { gCorr.open = false; return; }
    beginModal("Corriger les fausses notes###corr", &gCorr.open, ImVec2(560, 360));
    std::vector<audio::music::NoteIn> in;
    for (auto& n : r->notes) in.push_back({n.t, n.d, double(n.m), n.v});
    audio::music::Key detected = audio::music::detectKey(in);
    audio::music::Options o = gCorr.preset ? audio::music::audioOptions() : audio::music::midiOptions();
    o.beta *= gCorr.strength;
    audio::music::Key forced;
    if (gCorr.keyMode > 0) { forced.tonic = (gCorr.keyMode - 1) % 12; forced.minor = gCorr.keyMode > 12; }
    auto res = audio::music::correct(in, o, gCorr.keyMode > 0 ? &forced : nullptr);
    ImGui::Text("« %s » : %zu notes", r->name.empty() ? "Région" : r->name.c_str(), r->notes.size());
    ImGui::TextDisabled("Tonalité détectée : %s (corrélation %.2f)", detected.name().c_str(), detected.score);
    static const char* keys[25];
    static std::string keyStr[25];
    if (!keys[0]) {
        keyStr[0] = "Automatique";
        for (int i = 0; i < 24; ++i) {
            audio::music::Key k;
            k.tonic = i % 12;
            k.minor = i >= 12;
            keyStr[i + 1] = k.name();
        }
        for (int i = 0; i < 25; ++i) keys[i] = keyStr[i].c_str();
    }
    ImGui::SetNextItemWidth(220 * s);
    ImGui::Combo("Tonalité", &gCorr.keyMode, keys, 25);
    const char* presets[] = {"MIDI joué (corrections prudentes)", "Audio ou chant (octaves, justesse)"};
    ImGui::SetNextItemWidth(300 * s);
    ImGui::Combo("Profil", &gCorr.preset, presets, 2);
    ImGui::SetNextItemWidth(220 * s);
    ImGui::SliderFloat("Exigence de la gamme", &gCorr.strength, 0.3f, 3.f, "× %.1f");
    ImGui::TextWrapped("Notes à modifier : %d. Les notes de passage et broderies chromatiques courtes sont conservées ; "
                       "les autres notes hors gamme sont ramenées à la note la plus vraisemblable selon la mélodie et l'harmonie.", res.changed);
    ImGui::Dummy(ImVec2(1, 6 * s));
    ImGui::BeginDisabled(res.changed == 0);
    if (skeuo::glossButton("apply", ICON_CHECK "  Appliquer", true, ImVec2(140 * s, 30 * s))) {
        std::string rid = gCorr.region;
        auto pitches = res.pitch;
        a.doc.edit("Corriger les fausses notes", [&](Project& P) {
            if (Region* x = P.region(rid))
                for (size_t k = 0; k < x->notes.size() && k < pitches.size(); ++k) x->notes[k].m = pitches[k];
        });
        a.notify(std::to_string(res.changed) + " note(s) corrigée(s) — Ctrl+Z pour annuler.");
        gCorr.open = false;
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (skeuo::glossButton("cancel", "Fermer", false, ImVec2(100 * s, 30 * s))) gCorr.open = false;
    ImGui::End();
}

// ======================================================================== bounce Kontakt → banque
void openBounceImport() {
    gBounce = BounceState{};
    gBounce.open = true;
}

static void bounceWindow(App& a) {
    if (!gBounce.open) return;
    float s = theme().scale;
    beginModal("Banque depuis un bounce WAV###bounce", &gBounce.open, ImVec2(720, 560));
    ImGui::TextWrapped("1. Générez le MIDI de calibration et jouez-le dans Kontakt (ou tout instrument) avec votre licence. "
                       "2. Enregistrez le rendu en un seul fichier WAV. 3. Choisissez ce WAV : chaque note est détectée, mesurée et "
                       "rangée dans une banque .sqbank (aucun fichier .nkx n'est lu).");
    ImGui::SeparatorText("1. MIDI de calibration");
    ImGui::SetNextItemWidth(120 * s);
    ImGui::InputInt("Note basse", &gBounce.lo);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(120 * s);
    ImGui::InputInt("Note haute", &gBounce.hi);
    ImGui::SetNextItemWidth(120 * s);
    ImGui::InputInt("Pas (demi-tons)", &gBounce.step);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(120 * s);
    ImGui::InputInt("Couches de vélocité", &gBounce.layers);
    gBounce.lo = std::clamp(gBounce.lo, 0, 127);
    gBounce.hi = std::clamp(gBounce.hi, gBounce.lo, 127);
    gBounce.step = std::clamp(gBounce.step, 1, 12);
    gBounce.layers = std::clamp(gBounce.layers, 1, 8);
    if (skeuo::glossButton("gen", ICON_SAVE "  Enregistrer le MIDI de calibration…", false, ImVec2(300 * s, 28 * s))) {
        std::string f = saveFileDialogOf("MIDI de calibration", "calibration.mid", "savemidi");
        if (!f.empty()) {
            audio::smf::Writer w(480);
            w.name(0, "Calibration Solfège Quest");
            w.tempo(0, 120);
            w.timeSig(0, 4, 4);
            std::vector<int> vels = gBounce.layers == 3 ? std::vector<int>{45, 90, 125} : std::vector<int>{};
            if (vels.empty())
                for (int i = 0; i < gBounce.layers; ++i) vels.push_back(gBounce.layers == 1 ? 100 : 30 + 95 * i / (gBounce.layers - 1));
            uint32_t t = 0;
            int n = 0;
            for (int note = gBounce.lo; note <= gBounce.hi; note += gBounce.step)
                for (int v : vels) { w.noteOn(t, 0, note, v); w.noteOff(t + 2400, 0, note); t += 3840; ++n; }
            std::string e = w.save(u8p(f));
            a.notify(e.empty() ? "MIDI de calibration : " + std::to_string(n) + " notes, " + std::to_string(n * 4) + " s." : "Erreur : " + e);
        }
    }
    ImGui::SeparatorText("2. Bounce WAV → banque");
    if (skeuo::glossButton("pick", ICON_OPEN "  Choisir le WAV enregistré…", true, ImVec2(260 * s, 28 * s))) {
        std::string f = openFileDialogOf("Bounce WAV", "wav");
        if (!f.empty()) {
            gBounce.wav = f;
            gBounce.report.clear();
            gBounce.error.clear();
            try {
                auto b = audio::import::loadAudioFile(u8p(f));
                makeDirs(banks::dir());
                std::string name = baseName(f);
                auto r = audio::slicer::sliceToBank(b.interleaved, b.channels, b.sampleRate, u8p(joinPath(banks::dir(), name + ".sqbank")));
                gBounce.report = r.report;
                gBounce.error = r.error;
                if (r.error.empty()) {
                    banks::registerInstruments();
                    a.notify("Banque « " + name + " » : " + std::to_string(r.slices.size()) + " zones.");
                }
            } catch (const std::exception& e) {
                gBounce.error = e.what();
            }
        }
    }
    if (!gBounce.error.empty()) ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(col::orange), "%s", gBounce.error.c_str());
    if (!gBounce.report.empty()) {
        ImGui::BeginChild("##rep", ImVec2(0, 200 * s), ImGuiChildFlags_Borders);
        ImGui::PushFont(theme().f.small);
        ImGui::TextUnformatted(gBounce.report.c_str());
        ImGui::PopFont();
        ImGui::EndChild();
    }
    ImGui::End();
}

void importTestAction(App& a, const std::string& what) {
    if (what == "omr-analyze") omrTestAction(a, 0);
    else if (what == "omr-import") omrTestAction(a, 1);
    else if (what == "midi-import" && gMidi.open) { gMidi.correct = true; applyMidi(a); }
    else if (what == "audio-import" && gAudio.open) applyAudio(a);
    else if (what == "corr-apply" && gCorr.open) {
        Region* r = a.doc.P.region(gCorr.region);
        if (!r) return;
        std::vector<audio::music::NoteIn> in;
        for (auto& n : r->notes) in.push_back({n.t, n.d, double(n.m), n.v});
        auto res = audio::music::correct(in, audio::music::midiOptions());
        std::string rid = gCorr.region;
        a.doc.edit("Corriger les fausses notes", [&](Project& P) {
            if (Region* x = P.region(rid))
                for (size_t k = 0; k < x->notes.size(); ++k) x->notes[k].m = res.pitch[k];
        });
        a.notify(std::to_string(res.changed) + " note(s) corrigée(s).");
    }
}

// ======================================================================== point d'entrée
void importWindows(App& a) {
    midiWindow(a);
    audioWindow(a);
    correctWindow(a);
    bounceWindow(a);
    omrWindow(a);
}

static void importAudioTrackDecoded(App& a, const std::string& path, std::vector<float>& pcm, const std::string& err);
void importAudioTrack(App& a, const std::string& path) {
    if (busy::active()) return;
    auto pcmP = std::make_shared<std::vector<float>>();
    auto errP = std::make_shared<std::string>();
    busy::run("Import audio", [path, pcmP, errP](busy::Progress& p) {
        p.step("Décodage du fichier");
        *errP = Audio::decodeFileMono(path, *pcmP);
        p.step("Normalisation");
        float pk = 0;
        for (float x : *pcmP) pk = std::max(pk, std::fabs(x));
        if (pk > 1.f) for (float& x : *pcmP) x /= pk;
    }, [&a, path, pcmP, errP] { importAudioTrackDecoded(a, path, *pcmP, *errP); });
}

static void importAudioTrackDecoded(App& a, const std::string& path, std::vector<float>& pcm, const std::string& err) {
    if (!err.empty()) { a.notify("Audio : " + err); return; }
    const std::string clip = Audio::saveClip(pcm);
    std::string base = std::filesystem::path(u8p(path)).stem().string();
    if (base.size() > 40) base.resize(40);
    Project& P = a.doc.P;
    const double bb = P.barBeats();
    const double at = std::floor(audio().position() / bb + 1e-6) * bb;
    const double sec = double(pcm.size()) / Audio::kRate, len = sec * P.bpm / 60.0;
    const std::string tid = newId('t'), rid = newId('r');
    a.doc.edit("Importer un audio", [&](Project& Q) {
        Track t;
        t.id = tid;
        t.kind = "audio";
        t.inst = "mic";
        t.name = base;
        Region r;
        r.id = rid;
        r.name = base;
        r.s = at;
        r.len = r.ll = len;
        r.extra["wav"] = clip;
        t.regions.push_back(r);
        Q.tracks.push_back(t);
    });
    a.doc.selTrack = tid;
    a.doc.selRegion = rid;
    char msg[160];
    std::snprintf(msg, sizeof msg, "Audio importé : %s (%.1f s) — nouvelle piste audio", base.c_str(), sec);
    a.notify(msg);
}

void importMenuButton(App& a) {
    float s = theme().scale;
    float bh = 30 * s;
    if (skeuo::glossButton("importbtn", ICON_OPEN "  Importer", false, ImVec2(110 * s, bh), false, "Importer : MIDI, audio, partition PDF ou image"))
        ImGui::OpenPopup("importmenu");
    if (ImGui::BeginPopup("importmenu")) {
        if (ImGui::Selectable("Fichier MIDI…")) {
            std::string f = openFileDialogOf("Importer un fichier MIDI", "midi");
            if (!f.empty()) openMidiImport(f);
        }
        if (ImGui::Selectable("Fichier audio → piste (WAV, MP3, FLAC)…")) {
            std::string f = openFileDialogOf("Importer un audio", "song");
            if (!f.empty()) importAudioTrack(a, f);
        }
        if (ImGui::Selectable("Partition MusicXML (.musicxml, .mxl)…")) {
            std::string f = openFileDialogOf("Importer une partition MusicXML", "musicxml");
            if (!f.empty()) sx::importMusicXmlFile(a, f);
        }
        if (ImGui::Selectable("Audio → notes (WAV)…")) {
            std::string f = openFileDialogOf("Transcrire un enregistrement", "wav");
            if (!f.empty()) openAudioTranscription(f);
        }
        if (ImGui::Selectable("Partition PDF ou image (reconnaissance)…")) {
            std::string f = openFileDialogOf("Importer une partition", "score");
            if (!f.empty()) openOmr(f);
        }
        ImGui::Separator();
        Region* r = a.doc.selRegion.empty() ? nullptr : a.doc.P.region(a.doc.selRegion);
        ImGui::BeginDisabled(!r || r->notes.empty());
        if (ImGui::Selectable("Corriger les fausses notes de la région…")) openCorrection(a.doc.selRegion);
        ImGui::EndDisabled();
        ImGui::BeginDisabled(!r || !r->extra.contains("wav"));
        if (ImGui::Selectable("Transcrire la prise audio sélectionnée…")) openTakeTranscription(a.doc.selRegion);
        ImGui::EndDisabled();
        ImGui::EndPopup();
    }
    ImGui::SameLine(0, 4 * s);
    if (skeuo::glossButton("exportbtn", ICON_SHARE "  Exporter", false, ImVec2(110 * s, bh), false, "Exporter : rendu WAV / FLAC, pistes séparées, MIDI (Ctrl+R)"))
        openExport();
}

}  // namespace sq

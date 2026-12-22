// Studio › Lecteur MIDI : lecture native d'un fichier .mid (séquenceur à l'échantillon près du moteur audio),
// double portée gravée, accord reconnu et armure en temps réel, mode pédagogique Wait-for-Note, entrée MIDI
// matérielle (MidiInPort) et instruments par canal (moteur interne, banque .sqbank ou sortie MIDI externe).
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "imgui.h"
#include "app.hpp"
#include "audio.hpp"
#include "banks.hpp"
#include "hdsounds.hpp"
#include "catalog.hpp"
#include "icons.hpp"
#include "importers.hpp"
#include "midi_file_ui.hpp"
#include "midi_in.hpp"
#include "midi_out.hpp"
#include "skeuo.hpp"
#include "theme.hpp"
#include "ui_grand_staff.hpp"
#include "util.hpp"

namespace sq {

namespace {

struct TrackInfo { int notes = 0; int lo = 127, hi = 0; uint16_t chMask = 0; };

struct MidiFileState {
    std::string path, name, error;
    std::shared_ptr<const audio::midi::SmfSequence> seq;
    audio::ui::EngravedScore score;
    std::vector<TrackInfo> tracks;
    std::array<int, 16> inst{};          // index dans catalog().instruments
    std::array<bool, 16> used{}, ext{};
    std::string bankInst;                // « sqbank:<nom> » imposé (ligne de commande), sinon vide
    int practice = -1;                   // piste travaillée (−1 : toutes)
    bool wait = false;
    int tempoPct = 100;
    bool loopOn = false;
    int loopA = 1, loopB = 4;            // mesures (1 = première)
    int inputInst = 0;
    std::vector<std::string> inPorts;
    double lastScan = -10;
    Audio::FileTelem tel;
};

MidiFileState& st() {
    static MidiFileState s;
    return s;
}

audio::driver::MidiInPort& inPort() {
    static audio::driver::MidiInPort p;
    return p;
}

const char* const kMajFr[15] = {"Do♭", "Sol♭", "Ré♭", "La♭", "Mi♭", "Si♭", "Fa", "Do", "Sol", "Ré", "La", "Mi", "Si", "Fa♯", "Do♯"};
const char* const kMinFr[15] = {"La♭", "Mi♭", "Si♭", "Fa", "Do", "Sol", "Ré", "La", "Mi", "Si", "Fa♯", "Do♯", "Sol♯", "Ré♯", "La♯"};

std::string keyName(int8_t k, bool minor) {
    int i = std::clamp(int(k), -7, 7) + 7;
    std::string s = minor ? std::string(kMinFr[i]) + " mineur" : std::string(kMajFr[i]) + " majeur";
    if (k) s += " (" + std::to_string(std::abs(int(k))) + (k > 0 ? " ♯)" : " ♭)");
    return s;
}

uint64_t trackMask(int practice) { return practice < 0 ? 0 : 1ull << std::min(practice, 63); }

// Prépare le morceau (instruments, groupes Wait-for-Note) et le confie au moteur audio.
void apply() {
    auto& S = st();
    if (!S.seq) { audio().fileLoad(nullptr); return; }
    auto song = std::make_shared<Audio::MidiSong>();
    song->seq = S.seq;
    const auto& cat = catalog().instruments;
    const bool extOk = midiOut().port.isOpen();
    for (int c = 0; c < 16; ++c) {
        std::string id = c == 9 ? std::string("kit-acoustic") : (S.inst[size_t(c)] >= 0 && S.inst[size_t(c)] < int(cat.size()) ? cat[size_t(S.inst[size_t(c)])].id : std::string("grand"));
        if (!S.bankInst.empty() && c != 9) id = S.bankInst;
        song->inst[size_t(c)] = id;
        if (banks::isBank(id)) song->bank[size_t(c)] = banks::get(banks::bankName(id));
        else if (const auto& hb = hd::find(id)) song->bank[size_t(c)] = hb;   // son haute définition inclus
        song->ext[size_t(c)] = extOk && S.ext[size_t(c)];
    }
    song->practiceMask = trackMask(S.practice);
    song->groups = audio::quest::buildStepGroups(*S.seq, song->practiceMask, 35.0);
    audio().fileLoad(std::move(song));
    audio().fileWait(S.wait);
    audio().fileTempo(float(S.tempoPct) / 100.f);
}

void applyLoop() {
    auto& S = st();
    if (!S.seq || S.score.measures.empty()) { audio().fileLoop(false, 0, 0); return; }
    int n = int(S.score.measures.size());
    int a = std::clamp(S.loopA, 1, n), b = std::clamp(S.loopB, a, n);
    uint64_t ta = S.score.measures[size_t(a - 1)].startTick, tb = S.score.measures[size_t(b - 1)].endTick;
    audio().fileLoop(S.loopOn, S.seq->tickToSample(ta), S.seq->tickToSample(tb));
}

void inputInstrument() {
    auto& S = st();
    const auto& cat = catalog().instruments;
    std::string id = !S.bankInst.empty() ? S.bankInst : S.inputInst >= 0 && S.inputInst < int(cat.size()) ? cat[size_t(S.inputInst)].id : "grand";
    audio().setInputInstrument(id);
}

// mesure (1…) et temps (1…) d'un tick
void measureBeat(uint64_t tick, int* m, double* beat) {
    const auto& ms = st().score.measures;
    *m = 1;
    *beat = 1;
    if (ms.empty()) return;
    auto it = std::upper_bound(ms.begin(), ms.end(), tick, [](uint64_t t, const audio::ui::MeasureBar& b) { return t < b.endTick; });
    if (it == ms.end()) --it;
    *m = int(it->measureIndex) + 1;
    uint64_t beatT = std::max<uint64_t>(1, uint64_t(st().score.tpq) * 4 / std::max<uint8_t>(1, it->denominator));
    *beat = 1.0 + double(tick > it->startTick ? tick - it->startTick : 0) / double(beatT);
}

}  // namespace

bool midiFileOpen(const std::string& path) {
    auto& S = st();
    std::string bytes;
    if (!readFile(path, bytes)) { S.error = "Fichier illisible : " + path; app().notify(S.error); return false; }
    auto seq = std::make_shared<audio::midi::SmfSequence>(audio::midi::SmfSequence::parse(
        std::span<const uint8_t>(reinterpret_cast<const uint8_t*>(bytes.data()), bytes.size()), Audio::kRate));
    if (!seq->error.empty()) { S.error = "MIDI illisible : " + seq->error; app().notify(S.error); return false; }
    audio().filePlay(false);
    S.path = path;
    size_t sl = path.find_last_of("/\\");
    S.name = sl == std::string::npos ? path : path.substr(sl + 1);
    S.error.clear();
    S.tracks.assign(std::max<size_t>(1, seq->trackCount), TrackInfo{});
    S.used = {};
    for (const auto& e : seq->events) {
        if (!e.isNoteOn()) continue;
        if (e.track >= S.tracks.size()) S.tracks.resize(size_t(e.track) + 1);
        auto& t = S.tracks[e.track];
        ++t.notes;
        t.lo = std::min<int>(t.lo, e.data1);
        t.hi = std::max<int>(t.hi, e.data1);
        t.chMask |= uint16_t(1u << e.channel());
        S.used[e.channel()] = true;
    }
    auto prog = seq->initialPrograms();
    for (int c = 0; c < 16; ++c) S.inst[size_t(c)] = catalogInstIndex(gmInstrument(std::max(0, prog[size_t(c)]), c == 9));
    S.score.buildFromSmf(*seq);
    S.seq = std::move(seq);
    S.loopA = 1;
    S.loopB = std::min<int>(4, std::max<int>(1, int(S.score.measures.size())));
    S.loopOn = false;
    apply();
    applyLoop();
    audio().fileSeek(0);
    inputInstrument();
    app().notify("Morceau chargé : " + S.name);
    return true;
}

bool midiFileUseBank(const std::string& path) {
    std::string err;
    std::string name = banks::importBankFile(path, &err);
    if (name.empty()) { app().notify("Banque .sqbank : " + err); return false; }
    banks::registerInstruments();
    st().bankInst = "sqbank:" + name;
    inputInstrument();
    if (st().seq) apply();
    return true;
}

void midiFileArgs(const std::vector<std::string>& args) {
    bool any = false;
    for (const auto& a : args) {
        std::string l = a;
        for (auto& c : l) c = char(std::tolower(static_cast<unsigned char>(c)));
        auto ends = [&](const char* x) { size_t n = std::strlen(x); return l.size() >= n && l.compare(l.size() - n, n, x) == 0; };
        if (ends(".sqbank")) any = midiFileUseBank(a) || any;
        else if (ends(".mid") || ends(".midi") || ends(".rmi") || ends(".kar")) any = midiFileOpen(a) || any;
    }
    if (any && st().seq) {
        app().go(Mode::Studio);
        app().studioPage = 6;
    }
}

// Clavier à l'écran / AZERTY / souris → même file que l'entrée MIDI matérielle (le son est déjà joué par le piano).
void midiFileStudentKey(int midi, bool on) {
    if (!st().seq) return;
    uint8_t n = uint8_t(std::clamp(midi, 0, 127));
    audio().studentInput(on ? 0x90 : 0x80, n, on ? 100 : 0, true);
}

void midiInSection() {
    auto& S = st();
    auto& P = inPort();
    ImGui::SeparatorText("Entrée MIDI (clavier maître)");
    if (ImGui::GetTime() - S.lastScan > 5) { S.inPorts = P.listPorts(); S.lastScan = ImGui::GetTime(); }
    if (ImGui::Selectable("Aucune entrée", !P.isOpen())) P.close();
    for (size_t i = 0; i < S.inPorts.size(); ++i) {
        ImGui::PushID(int(i) + 1000);
        if (ImGui::Selectable(S.inPorts[i].c_str(), P.isOpen() && P.portIndex() == int(i))) {
            if (!P.openPort(unsigned(i), audio().midiInRing())) app().notify("Entrée MIDI : " + P.lastError());
            else app().notify("Entrée MIDI : " + P.portName());
        }
        ImGui::PopID();
    }
    if (S.inPorts.empty()) ImGui::TextDisabled("Aucun périphérique d'entrée MIDI détecté.");
    if (P.isOpen()) {
        bool thru = audio().midiThru.load();
        if (ImGui::Checkbox("Renvoyer l'entrée vers la sortie MIDI (MIDI Thru)", &thru)) audio().midiThru = thru;
        ImGui::TextDisabled("%u messages reçus", P.received());
    }
}

void midiInShutdown() { inPort().close(); }

void App::studioMidiPlayer() {
    auto& S = st();
    float s = theme().scale;
    S.tel = audio().fileTelemetry();
    const auto& T = S.tel;
    const auto& cat = catalog().instruments;

    // ---- barre : fichier, transport, tempo, boucle, Wait-for-Note
    if (skeuo::glossButton("mfopen", ICON_FOLDER "  Charger un .mid", false, ImVec2(170 * s, 32 * s))) {
        std::string p = openFileDialogOf("Ouvrir un fichier MIDI", "midi");
        if (!p.empty()) midiFileOpen(p);
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(!S.seq);
    bool playing = audio().filePlaying();
    if (skeuo::glossButton("mfplay", playing ? ICON_PAUSE : ICON_PLAY, playing, ImVec2(44 * s, 32 * s), false, playing ? "Pause" : "Lecture"))
        audio().filePlay(!playing);
    ImGui::SameLine();
    if (skeuo::glossButton("mfstop", ICON_STOP, false, ImVec2(44 * s, 32 * s), false, "Arrêt (retour au début)")) audio().fileStop();
    ImGui::SameLine();
    ImGui::SetNextItemWidth(150 * s);
    if (ImGui::SliderInt("##tempo", &S.tempoPct, 30, 150, "Tempo %d %%")) audio().fileTempo(float(S.tempoPct) / 100.f);
    if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(0)) { S.tempoPct = 100; audio().fileTempo(1.f); }
    ImGui::SameLine();
    int nm = std::max<int>(1, int(S.score.measures.size()));
    if (ImGui::Checkbox("Boucle A–B", &S.loopOn)) applyLoop();
    ImGui::SameLine();
    ImGui::SetNextItemWidth(90 * s);
    if (ImGui::DragInt("##la", &S.loopA, 0.2f, 1, nm, "A : m. %d")) { S.loopB = std::max(S.loopB, S.loopA); applyLoop(); }
    ImGui::SameLine();
    ImGui::SetNextItemWidth(90 * s);
    if (ImGui::DragInt("##lb", &S.loopB, 0.2f, 1, nm, "B : m. %d")) { S.loopA = std::min(S.loopA, S.loopB); applyLoop(); }
    ImGui::SameLine();
    if (ImGui::Checkbox("Mode Wait-for-Note", &S.wait)) audio().fileWait(S.wait);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("La lecture s'arrête à chaque note de la main travaillée jusqu'à ce que vous la jouiez\n(clavier MIDI, piano à l'écran ou touches AZERTY).");
    ImGui::EndDisabled();

    if (!S.seq) {
        ImGui::Dummy(ImVec2(1, 20 * s));
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(col::ink2));
        ImGui::TextWrapped("Chargez un fichier MIDI (format 0 ou 1) : il est lu par le moteur natif à l'échantillon près, gravé sur une double portée, "
                           "et l'accord joué s'affiche en temps réel. Le mode Wait-for-Note attend que vous jouiez les bonnes notes avant d'avancer.");
        if (!S.error.empty()) ImGui::TextColored(ImVec4(1, 0.45f, 0.4f, 1), "%s", S.error.c_str());
        ImGui::PopStyleColor();
        ImGui::Dummy(ImVec2(1, 10 * s));
        midiInSection();
        return;
    }

    // ---- position
    int m;
    double beat;
    measureBeat(T.tick, &m, &beat);
    double total = S.seq->events.empty() ? 0 : double(S.seq->events.back().samplePos) / Audio::kRate;
    float sec = float(double(T.sample) / Audio::kRate);
    ImGui::SetNextItemWidth(-1);
    char lab[96];
    std::snprintf(lab, sizeof(lab), "%s   ·   mesure %d, temps %.1f   ·   %d:%04.1f / %d:%02d", S.name.c_str(), m, beat, int(sec) / 60, std::fmod(sec, 60.f),
                  int(total) / 60, int(total) % 60);
    if (ImGui::SliderFloat("##pos", &sec, 0, float(std::max(1.0, total)), lab)) audio().fileSeek(uint64_t(double(sec) * Audio::kRate));

    // ---- accord, armure, statistiques
    {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImVec2 p = ImGui::GetCursorScreenPos();
        float w = ImGui::GetContentRegionAvail().x, h = 58 * s;
        dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), col::rgb(36, 37, 41), 8 * s);
        ImFont* tf = theme().f.tiny;
        ImFont* bf = theme().f.big;
        auto cell = [&](float x, const char* cap, const char* val, ImU32 c) {
            dl->AddText(tf, tf->FontSize, ImVec2(x, p.y + 8 * s), col::ink3, cap);
            dl->AddText(bf, bf->FontSize, ImVec2(x, p.y + 24 * s), c, val);
        };
        cell(p.x + 14 * s, "ACCORD", T.chord[0] ? T.chord : "—", col::rgb(147, 197, 253));
        std::string kn = keyName(T.keySig, T.keyMinor);
        cell(p.x + 170 * s, "TONALITÉ", kn.c_str(), IM_COL32_WHITE);
        if (S.wait) {
            char b[64];
            std::snprintf(b, sizeof(b), "%u / %u", T.step, T.steps);
            cell(p.x + 420 * s, "PAS", b, IM_COL32_WHITE);
            std::snprintf(b, sizeof(b), "%u", T.stats.correctNotes);
            cell(p.x + 530 * s, "JUSTES", b, col::rgb(74, 222, 128));
            std::snprintf(b, sizeof(b), "%u", T.stats.wrongNotes);
            cell(p.x + 620 * s, "FAUSSES", b, col::rgb(248, 113, 113));
            std::snprintf(b, sizeof(b), "%.0f ms", T.stats.meanReactionMs());
            cell(p.x + 710 * s, "RÉACTION MOY.", b, IM_COL32_WHITE);
            std::snprintf(b, sizeof(b), "%.0f %%", T.stats.accuracy() * 100);
            cell(p.x + 840 * s, "PRÉCISION", b, IM_COL32_WHITE);
            if (T.waiting) dl->AddText(theme().f.bold, theme().f.bold->FontSize, ImVec2(p.x + w - 190 * s, p.y + 30 * s), col::rgb(147, 197, 253), "À vous de jouer…");
        }
        ImGui::Dummy(ImVec2(w, h + 6 * s));
    }

    // ---- double portée
    {
        ImVec2 p = ImGui::GetCursorScreenPos();
        float w = ImGui::GetContentRegionAvail().x;
        float h = std::clamp(ImGui::GetContentRegionAvail().y - 150 * s, 230 * s, 330 * s);
        audio::ui::StaffHighlight hl;
        hl.active = S.wait;
        hl.waiting = T.waiting;
        hl.expected = T.expected;
        hl.held = T.held;
        hl.wrong = T.wrong;
        hl.stepTick = T.tick;
        audio::ui::StaffStyle sty;
        sty.music = theme().f.music;
        sty.text = theme().f.ui;
        sty.scale = s;
        audio::ui::renderGrandStaffScore(ImGui::GetWindowDrawList(), p, ImVec2(w, h), S.score, T.tick, T.chord, T.keySig, hl, sty);
        ImGui::Dummy(ImVec2(w, h + 8 * s));
    }

    // ---- pistes et canaux
    if (ImGui::BeginTable("##mftr", 2, ImGuiTableFlags_SizingStretchSame)) {
        ImGui::TableNextColumn();
        ImGui::TextUnformatted("Main / piste travaillée");
        std::string cur = S.practice < 0 ? std::string("Toutes les pistes") : "Piste " + std::to_string(S.practice + 1);
        ImGui::SetNextItemWidth(-1);
        if (ImGui::BeginCombo("##practice", cur.c_str())) {
            if (ImGui::Selectable("Toutes les pistes", S.practice < 0)) { S.practice = -1; apply(); }
            for (size_t i = 0; i < S.tracks.size(); ++i) {
                if (!S.tracks[i].notes) continue;
                char b[96];
                std::snprintf(b, sizeof(b), "Piste %zu  (%d notes)", i + 1, S.tracks[i].notes);
                if (ImGui::Selectable(b, S.practice == int(i))) { S.practice = int(i); apply(); }
            }
            ImGui::EndCombo();
        }
        ImGui::TextUnformatted("Instrument joué par l'élève");
        if (S.bankInst.empty()) {
            if (catalogInstCombo("##ininst", &S.inputInst, -1)) inputInstrument();
        } else {
            ImGui::TextDisabled("%s (ligne de commande)", S.bankInst.c_str());
        }
        ImGui::TableNextColumn();
        ImGui::TextUnformatted("Instruments par canal");
        ImGui::BeginChild("##chs", ImVec2(0, 110 * s), ImGuiChildFlags_Borders);
        bool extOk = midiOut().port.isOpen();
        for (int c = 0; c < 16; ++c) {
            if (!S.used[size_t(c)]) continue;
            ImGui::PushID(c);
            ImGui::Text("Canal %2d", c + 1);
            ImGui::SameLine(80 * s);
            if (c == 9) ImGui::TextDisabled("Batterie");
            else if (!S.bankInst.empty()) ImGui::TextDisabled("%s", S.bankInst.c_str());
            else if (catalogInstCombo("##ci", &S.inst[size_t(c)], 200 * s)) apply();
            if (extOk) {
                ImGui::SameLine();
                if (ImGui::Checkbox("MIDI externe", &S.ext[size_t(c)])) apply();
            }
            ImGui::PopID();
        }
        ImGui::EndChild();
        ImGui::EndTable();
    }
    (void)cat;
    if (ImGui::CollapsingHeader("Entrée MIDI")) midiInSection();
}

// Banc d'essai (SQ_TEST) : mfopen=chemin, mfbank=chemin, mfplay=1, mfwait=1, mfpractice=i, mftempo=%, mfloop=a,b,
// mfkey=note (appui), mfkeyup=note, mfseek=échantillon, mfin (entrée MIDI)
void midiFileTestAction(App& a, const std::string& k, const std::string& v) {
    auto& S = st();
    if (k == "mfopen") { midiFileOpen(v); a.go(Mode::Studio); a.studioPage = 6; }
    if (k == "mfbank") midiFileUseBank(v);
    if (k == "mfplay") audio().filePlay(v != "0");
    if (k == "mfwait") { S.wait = v != "0"; audio().fileWait(S.wait); }
    if (k == "mfpractice") { S.practice = std::atoi(v.c_str()); apply(); }
    if (k == "mftempo") { S.tempoPct = std::atoi(v.c_str()); audio().fileTempo(float(S.tempoPct) / 100.f); }
    if (k == "mfloop") { S.loopOn = true; std::sscanf(v.c_str(), "%d,%d", &S.loopA, &S.loopB); applyLoop(); }
    if (k == "mfkey") audio().studentInput(0x90, uint8_t(std::atoi(v.c_str())), 100);
    if (k == "mfkeyup") audio().studentInput(0x80, uint8_t(std::atoi(v.c_str())), 0);
    if (k == "mfin") {   // mfin : ouvre le dernier port d'entrée (SQ_MIDI_IN_DEVICE sous Linux)
        auto names = inPort().listPorts();
        if (!names.empty()) inPort().openPort(unsigned(names.size() - 1), audio().midiInRing());
    }
    if (k == "mfseek") audio().fileSeek(uint64_t(std::atoll(v.c_str())));
}

}  // namespace sq

// Bibliothèque de boucles personnelles (Bibliothèque › Boucles › « Mes boucles » et « Importées ») :
// créer une boucle depuis la région sélectionnée ou à partir de rien, importer une boucle (WAV, MIDI, .sqloop),
// écouter, ajouter au projet, mettre à jour depuis la région liée, renommer, classer, exporter, supprimer.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <random>

#include "../third_party/imgui/imgui.h"
#include "../third_party/sq_core/src/ncw_decoder.hpp"
#include "app.hpp"
#include "audio.hpp"
#include "catalog.hpp"
#include "core/user_loops.hpp"
#include "icons.hpp"
#include "importers.hpp"
#include "skeuo.hpp"
#include "theme.hpp"
#include "util.hpp"

namespace sq {

void beginImportModal(const char* title, bool* open, ImVec2 size);   // importers.cpp

namespace {

using loops::UserLoop;

std::filesystem::path u8path(const std::string& s) {
#ifdef _WIN32
    return std::filesystem::path(std::u8string(s.begin(), s.end()));
#else
    return std::filesystem::path(s);
#endif
}

// ---------------------------------------------------------------- stockage
struct Library {
    std::vector<UserLoop> v;
    bool loaded = false;
    static std::string file() { return joinPath(joinPath(dataDir(), "loops"), "library.json"); }
    void load() {
        if (loaded) return;
        loaded = true;
        std::string t;
        if (readFile(file(), t)) {
            auto j = nlohmann::json::parse(t, nullptr, false);
            if (!j.is_discarded()) v = loops::libraryFrom(j);
        }
    }
    void save() {
        makeDirs(joinPath(dataDir(), "loops"));
        std::string tmp = file() + ".tmp";
        if (writeFile(tmp, loops::libraryJson(v).dump(1))) {
            std::error_code ec;
            std::filesystem::rename(u8path(tmp), u8path(file()), ec);
            if (ec) writeFile(file(), loops::libraryJson(v).dump(1));
        }
    }
    UserLoop* find(const std::string& id) {
        for (auto& l : v)
            if (l.id == id) return &l;
        return nullptr;
    }
};
Library& lib() {
    static Library L;
    L.load();
    return L;
}

std::string newLoopId() {
    static std::mt19937 rng(uint32_t(std::chrono::steady_clock::now().time_since_epoch().count()));
    char b[32];
    std::snprintf(b, sizeof b, "u%llx%04x", static_cast<long long>(std::time(nullptr)), unsigned(rng() & 0xffff));
    return b;
}

std::string catOfInst(const std::string& inst) {
    const Instrument* in = catalog().inst(inst);
    if (!in) return "Autre";
    if (in->drum) return "Batterie";
    for (auto& c : loops::categories())
        if (c == in->cat) return c;
    if (in->cat == "Percussions") return "Batterie";
    if (in->cat == "Vents") return "Monde";
    return "Autre";
}
std::string firstDrumInst() {
    for (auto& i : catalog().instruments)
        if (i.drum) return i.id;
    return "grand";
}
int catIndex(const std::string& c) {
    auto& v = loops::categories();
    for (size_t i = 0; i < v.size(); ++i)
        if (v[i] == c) return int(i);
    return int(v.size()) - 1;
}
bool catCombo(const char* id, int* idx, float w) {
    auto& v = loops::categories();
    ImGui::SetNextItemWidth(w);
    bool ch = false;
    if (ImGui::BeginCombo(id, v[size_t(std::clamp(*idx, 0, int(v.size()) - 1))].c_str())) {
        for (size_t i = 0; i < v.size(); ++i)
            if (ImGui::Selectable(v[i].c_str(), int(i) == *idx)) { *idx = int(i); ch = true; }
        ImGui::EndCombo();
    }
    return ch;
}

std::vector<loops::LNote> toLNotes(const std::vector<Note>& v) {
    std::vector<loops::LNote> o;
    for (auto& n : v) o.push_back({n.t, n.d, n.m, n.v});
    return o;
}

// ---------------------------------------------------------------- projet
// Ajoute la boucle au projet sur une nouvelle piste, à la mesure de la tête de lecture. Renvoie l'id de région.
std::string insertLoop(App& a, const UserLoop& l) {
    Project& P = a.doc.P;
    double bb = P.barBeats(), at = std::floor(audio().position() / bb + 1e-6) * bb;
    std::string tid = newId('t'), rid = newId('r');
    const Instrument* in = catalog().inst(l.inst);
    a.doc.edit("Ajouter une boucle", [&](Project& Q) {
        Track t;
        t.id = tid;
        t.name = l.name.substr(0, 28);
        t.inst = l.inst;
        t.kind = l.kind == "audio" ? "audio" : in && in->drum ? "drum" : "inst";
        Region r;
        r.id = rid;
        r.name = l.name;
        r.s = at;
        r.len = r.ll = std::max(1.0, l.beats());
        for (auto& n : l.notes) r.notes.push_back({n.t, n.d, n.m, n.v});
        if (l.kind == "audio") {
            r.extra["wav"] = l.wav;
            r.extra["bpm"] = l.bpm;
        }
        r.extra["userLoop"] = l.id;
        t.regions.push_back(r);
        Q.tracks.push_back(t);
    });
    a.doc.selTrack = tid;
    a.doc.selRegion = rid;
    return rid;
}

// Région du projet liée à une boucle (créée depuis elle ou enregistrée comme elle).
Region* linkedRegion(App& a, const std::string& loopId) {
    for (auto& t : a.doc.P.tracks)
        for (auto& r : t.regions)
            if (r.extra.contains("userLoop") && r.extra["userLoop"] == loopId) return &r;
    return nullptr;
}
const Track* trackOfRegion(App& a, const std::string& rid) {
    for (auto& t : a.doc.P.tracks)
        for (auto& r : t.regions)
            if (r.id == rid) return &t;
    return nullptr;
}
bool differsFrom(const UserLoop& l, const Region& r, double bb) {
    if (l.kind == "audio") return false;
    double beats = r.loop && r.ll > 0.01 ? r.ll : r.len;
    if (std::max(1, int(std::ceil(beats / bb - 1e-6))) != l.bars) return true;
    auto v = loops::clipNotes(toLNotes(r.notes), l.beats());
    if (v.size() != l.notes.size()) return true;
    for (size_t i = 0; i < v.size(); ++i)
        if (std::fabs(v[i].t - l.notes[i].t) > 1e-6 || std::fabs(v[i].d - l.notes[i].d) > 1e-6 || v[i].m != l.notes[i].m || v[i].v != l.notes[i].v) return true;
    return false;
}
void captureRegion(App& a, UserLoop& l, const Region& r) {
    double bb = a.doc.P.barBeats();
    double beats = r.loop && r.ll > 0.01 ? r.ll : r.len;
    l.bars = std::max(1, int(std::ceil(beats / bb - 1e-6)));
    l.tsNum = a.doc.P.tsNum;
    l.tsDen = a.doc.P.tsDen;
    if (r.extra.contains("wav") && r.extra["wav"].is_string()) {
        l.kind = "audio";
        l.wav = r.extra["wav"].get<std::string>();
        l.bpm = r.extra.contains("bpm") && r.extra["bpm"].is_number() ? r.extra["bpm"].get<double>() : a.doc.P.bpm;
        l.notes.clear();
    } else {
        l.kind = "notes";
        l.bpm = a.doc.P.bpm;
        l.notes = loops::clipNotes(toLNotes(r.notes), l.beats());
    }
}

// ---------------------------------------------------------------- écoute
std::string gPlaying;   // id de la boucle en écoute
void preview(const UserLoop& l) {
    audio().stopSeq();
    audio().stopPreview();
    if (gPlaying == l.id) { gPlaying.clear(); return; }
    gPlaying = l.id;
    if (l.kind == "audio") {
        if (auto pcm = Audio::clip(l.wav)) audio().previewClip(pcm, true);
        else app().notify("Fichier audio de la boucle introuvable : " + l.wav);
        return;
    }
    std::vector<Audio::SeqEv> ev;
    for (auto& n : l.notes) ev.push_back({n.t, n.d, n.m, n.v, 0});
    audio().playSeq(ev, app().doc.P.bpm, l.beats(), l.inst, 0, true);
}
bool isPlaying(const UserLoop& l) {
    if (gPlaying != l.id) return false;
    bool on = l.kind == "audio" ? audio().previewing() : audio().seqPlaying();
    if (!on) gPlaying.clear();
    return on;
}

// ---------------------------------------------------------------- fenêtre « Créer une boucle »
struct CreateState {
    bool open = false;
    int source = 0;          // 0 région sélectionnée, 1 boucle vide
    char name[64] = "";
    int cat = 2, bars = 4, inst = 0;
    bool addToProject = true;
};
CreateState gC;

void openCreate(App& a) {
    gC = CreateState{};
    gC.open = true;
    Region* r = a.doc.selRegion.empty() ? nullptr : a.doc.P.region(a.doc.selRegion);
    const Track* t = r ? trackOfRegion(a, r->id) : nullptr;
    gC.source = r ? 0 : 1;
    std::string base = r ? r->name : "Ma boucle";
    std::snprintf(gC.name, sizeof gC.name, "%s", base.substr(0, 60).c_str());
    std::string inst = t ? t->inst : "grand";
    gC.inst = catalogInstIndex(inst);
    gC.cat = catIndex(r && r->extra.contains("wav") ? "Autre" : catOfInst(inst));
}

void createWindow(App& a) {
    if (!gC.open) return;
    float s = theme().scale;
    beginImportModal(ICON_LOOP "  Créer une boucle###mkloop", &gC.open, ImVec2(460, 340));
    Region* r = a.doc.selRegion.empty() ? nullptr : a.doc.P.region(a.doc.selRegion);
    const Track* t = r ? trackOfRegion(a, r->id) : nullptr;
    double bb = a.doc.P.barBeats();
    ImGui::BeginDisabled(!r);
    std::string lab0 = r ? "Depuis la région « " + r->name + " »" : std::string("Depuis la région sélectionnée (aucune)");
    ImGui::RadioButton(lab0.c_str(), &gC.source, 0);
    ImGui::EndDisabled();
    if (r && gC.source == 0) {
        double beats = r->loop && r->ll > 0.01 ? r->ll : r->len;
        int bars = std::max(1, int(std::ceil(beats / bb - 1e-6)));
        if (r->extra.contains("wav")) ImGui::TextDisabled("     Prise audio · %d mesure(s) · %s", bars, t ? t->name.c_str() : "");
        else ImGui::TextDisabled("     %zu note(s) · %d mesure(s) · %s", r->notes.size(), bars, t && catalog().inst(t->inst) ? catalog().inst(t->inst)->name.c_str() : "");
    }
    ImGui::RadioButton("Boucle vide, à écrire dans le piano roll", &gC.source, 1);
    ImGui::Separator();
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Nom");
    ImGui::SameLine(110 * s);
    ImGui::SetNextItemWidth(-1);
    ImGui::InputText("##nm", gC.name, sizeof gC.name);
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Catégorie");
    ImGui::SameLine(110 * s);
    catCombo("##cat", &gC.cat, 200 * s);
    if (gC.source == 1) {
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("Instrument");
        ImGui::SameLine(110 * s);
        if (catalogInstCombo("##inst", &gC.inst, 260 * s)) gC.cat = catIndex(catOfInst(catalog().instruments[size_t(gC.inst)].id));
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("Mesures");
        ImGui::SameLine(110 * s);
        for (int b : {1, 2, 4, 8}) {
            ImGui::PushID(b);
            if (pillButton(std::to_string(b).c_str(), gC.bars == b)) gC.bars = b;
            ImGui::PopID();
            ImGui::SameLine();
        }
        ImGui::NewLine();
    }
    ImGui::Checkbox(gC.source == 1 ? "Ouvrir dans le projet (nouvelle piste) pour l'écrire" : "Lier la région à la boucle (bouton « Mettre à jour »)", &gC.addToProject);
    ImGui::Dummy(ImVec2(1, 6 * s));
    bool can = gC.name[0] && (gC.source == 1 || r);
    ImGui::BeginDisabled(!can);
    if (skeuo::glossButton("mkok", ICON_CHECK "  Créer", true, ImVec2(120 * s, 30 * s))) {
        UserLoop l;
        l.id = newLoopId();
        l.name = gC.name;
        l.cat = loops::categories()[size_t(gC.cat)];
        l.origin = "perso";
        l.created = std::time(nullptr);
        if (gC.source == 0 && r) {
            l.inst = t ? t->inst : "grand";
            captureRegion(a, l, *r);
            if (gC.addToProject) {
                std::string rid = r->id, id = l.id;
                a.doc.edit("Lier la région à une boucle", [&](Project& Q) { if (Region* x = Q.region(rid)) x->extra["userLoop"] = id; });
            }
        } else {
            l.inst = catalog().instruments.empty() ? "grand" : catalog().instruments[size_t(gC.inst)].id;
            l.bars = gC.bars;
            l.tsNum = a.doc.P.tsNum;
            l.tsDen = a.doc.P.tsDen;
            l.bpm = a.doc.P.bpm;
            if (gC.addToProject) {
                insertLoop(a, l);
                a.panels.show(P_PianoRoll);
            }
        }
        lib().v.insert(lib().v.begin(), l);
        lib().save();
        a.notify(gC.source == 1 && gC.addToProject ? "Boucle créée : écrivez-la dans le piano roll puis « Mettre à jour » dans Mes boucles."
                                                    : "Boucle « " + l.name + " » ajoutée à Mes boucles.");
        gC.open = false;
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (skeuo::glossButton("mkno", "Annuler", false, ImVec2(100 * s, 30 * s))) gC.open = false;
    ImGui::End();
}

// ---------------------------------------------------------------- fenêtre « Importer une boucle »
struct ImportState {
    bool open = false;
    std::string path, error, bpmHint;
    UserLoop loop;
    std::vector<float> pcm;        // audio mono 44,1 kHz (avant ajustement à la mesure)
    char name[64] = "";
    int cat = 0, inst = 0, bars = 4;
    float bpm = 120;
    bool addToProject = false;
    std::shared_ptr<std::vector<float>> previewBuf;
};
ImportState gI;

void prepareAudioPreview() {
    auto v = std::make_shared<std::vector<float>>(gI.pcm);
    loops::fitToBars(*v, Audio::kRate, gI.bpm, gI.loop.barBeats(), gI.bars);
    gI.previewBuf = v;
}

}  // namespace

void openLoopImport(const std::string& path) {
    App& a = app();
    gI = ImportState{};
    gI.path = path;
    UserLoop& l = gI.loop;
    l.origin = "import";
    l.source = std::filesystem::path(u8path(path)).filename().string();
    l.name = loops::baseName(path);
    l.tsNum = a.doc.P.tsNum;
    l.tsDen = a.doc.P.tsDen;
    std::string ext = loops::extOf(path);
    if (ext == "wav" || ext == "ncw") {
        try {
            auto b = audio::import::loadAudioFile(u8path(path));
            std::vector<float> m(b.frameCount());
            for (size_t i = 0; i < m.size(); ++i) {
                float x = 0;
                for (int c = 0; c < b.channels; ++c) x += b.interleaved[i * size_t(b.channels) + size_t(c)];
                m[i] = x / (32768.f * float(std::max<int>(1, b.channels)));
            }
            gI.pcm = loops::resample(m, b.sampleRate, Audio::kRate);
        } catch (const std::exception& e) {
            a.notify(std::string("Audio illisible : ") + e.what());
            return;
        }
        if (gI.pcm.empty()) { a.notify("Fichier audio vide."); return; }
        l.kind = "audio";
        double sec = double(gI.pcm.size()) / Audio::kRate, known = loops::bpmFromName(l.name);
        auto g = loops::guessBars(sec, l.barBeats(), a.doc.P.bpm, known);
        gI.bars = g.first;
        gI.bpm = float(std::round(g.second * 100) / 100);
        gI.bpmHint = known > 0 ? "tempo lu dans le nom du fichier" : "tempo estimé d'après la durée";
        std::string lo = l.name;
        for (auto& c : lo) c = char(std::tolower(static_cast<unsigned char>(c)));
        bool drum = lo.find("drum") != std::string::npos || lo.find("beat") != std::string::npos || lo.find("batt") != std::string::npos
                    || lo.find("kick") != std::string::npos || lo.find("perc") != std::string::npos;
        gI.cat = catIndex(drum ? "Batterie" : lo.find("bass") != std::string::npos || lo.find("basse") != std::string::npos ? "Basse" : "Autre");
        prepareAudioPreview();
    } else if (ext == "mid" || ext == "midi" || ext == "kar" || ext == "rmi") {
        auto F = audio::smf::readFile(u8path(path));
        auto m = loops::midiToLoop(F);
        if (!m.error.empty()) { a.notify("MIDI illisible : " + m.error); return; }
        l.kind = "notes";
        l.notes = m.notes;
        l.bpm = m.bpm;
        l.tsNum = m.tsNum;
        l.tsDen = m.tsDen;
        gI.bars = m.bars;
        gI.bpm = float(m.bpm);
        l.inst = m.drums ? firstDrumInst() : gmInstrument(std::max(0, m.program), false);
        gI.inst = catalogInstIndex(l.inst);
        gI.cat = catIndex(catOfInst(l.inst));
    } else if (ext == "sqloop") {
        std::string t, err;
        if (!readFile(path, t) || !loops::fromSqloop(t, l, err)) { a.notify("Boucle illisible : " + (err.empty() ? std::string("lecture impossible") : err)); return; }
        l.origin = "import";
        l.source = std::filesystem::path(u8path(path)).filename().string();
        gI.bars = l.bars;
        gI.bpm = float(l.bpm);
        gI.inst = catalogInstIndex(l.inst);
        gI.cat = catIndex(l.cat);
    } else {
        a.notify("Format non reconnu : choisissez un fichier .wav, .mid ou .sqloop.");
        return;
    }
    std::snprintf(gI.name, sizeof gI.name, "%s", l.name.substr(0, 60).c_str());
    gI.open = true;
}

namespace {

bool confirmImport(App& a) {
    UserLoop l = gI.loop;
    l.id = newLoopId();
    l.name = gI.name;
    l.cat = loops::categories()[size_t(gI.cat)];
    l.created = std::time(nullptr);
    l.bars = std::max(1, gI.bars);
    if (l.kind == "audio") {
        l.bpm = std::clamp(double(gI.bpm), 20.0, 400.0);
        std::vector<float> v = gI.pcm;
        loops::fitToBars(v, Audio::kRate, l.bpm, l.barBeats(), l.bars);
        l.wav = "boucle-" + l.id + ".wav";
        if (!Audio::saveClipAs(l.wav, v)) { a.notify("Impossible d'enregistrer l'audio de la boucle."); return false; }
    } else {
        if (!catalog().instruments.empty()) l.inst = catalog().instruments[size_t(std::clamp(gI.inst, 0, int(catalog().instruments.size()) - 1))].id;
        l.notes = loops::clipNotes(l.notes, l.beats());
    }
    lib().v.insert(lib().v.begin(), l);
    lib().save();
    if (gI.addToProject) insertLoop(a, l);
    a.notify("Boucle importée : " + l.name + (gI.addToProject ? " (ajoutée au projet)" : ""));
    audio().stopPreview();
    audio().stopSeq();
    gI.open = false;
    return true;
}

void importWindow(App& a) {
    if (!gI.open) return;
    float s = theme().scale;
    beginImportModal(ICON_OPEN "  Importer une boucle###imploop", &gI.open, ImVec2(480, 360));
    UserLoop& l = gI.loop;
    ImGui::TextDisabled("%s · %s", l.source.c_str(), l.kind == "audio" ? "boucle audio" : "boucle de notes");
    ImGui::Separator();
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Nom");
    ImGui::SameLine(120 * s);
    ImGui::SetNextItemWidth(-1);
    ImGui::InputText("##nm", gI.name, sizeof gI.name);
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Catégorie");
    ImGui::SameLine(120 * s);
    catCombo("##cat", &gI.cat, 200 * s);
    if (l.kind == "audio") {
        double sec = double(gI.pcm.size()) / Audio::kRate;
        bool ch = false;
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("Tempo d'origine");
        ImGui::SameLine(120 * s);
        ImGui::SetNextItemWidth(110 * s);
        if (ImGui::InputFloat("##bpm", &gI.bpm, 1, 10, "%.2f")) { gI.bpm = std::clamp(gI.bpm, 20.f, 400.f); ch = true; }
        ImGui::SameLine();
        ImGui::TextDisabled("%s", gI.bpmHint.c_str());
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("Mesures");
        ImGui::SameLine(120 * s);
        ImGui::SetNextItemWidth(110 * s);
        if (ImGui::InputInt("##bars", &gI.bars)) {
            gI.bars = std::clamp(gI.bars, 1, 64);
            gI.bpm = float(gI.bars * l.barBeats() * 60.0 / sec);   // la durée du fichier fixe le tempo
            gI.bpmHint = "tempo déduit des mesures";
            ch = true;
        }
        ImGui::SameLine();
        ImGui::TextDisabled("durée %.2f s", sec);
        if (ch) prepareAudioPreview();
        ImGui::TextWrapped("Dans le projet, la boucle suit le tempo (%.0f bpm) : %s", a.doc.P.bpm,
                           std::fabs(gI.bpm - a.doc.P.bpm) < 0.5 ? "même tempo, lue telle quelle." : "lue plus vite ou plus lentement (la hauteur suit, comme un vinyle).");
    } else {
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("Instrument");
        ImGui::SameLine(120 * s);
        catalogInstCombo("##inst", &gI.inst, 260 * s);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("Mesures");
        ImGui::SameLine(120 * s);
        ImGui::SetNextItemWidth(110 * s);
        if (ImGui::InputInt("##bars", &gI.bars)) gI.bars = std::clamp(gI.bars, 1, 64);
        ImGui::SameLine();
        ImGui::TextDisabled("%zu note(s) · %d/%d", l.notes.size(), l.tsNum, l.tsDen);
    }
    ImGui::Checkbox("Ajouter aussi au projet (nouvelle piste)", &gI.addToProject);
    ImGui::Dummy(ImVec2(1, 6 * s));
    bool playing = l.kind == "audio" ? audio().previewing() : audio().seqPlaying();
    if (skeuo::glossButton("impplay", playing ? ICON_STOP "  Arrêter" : ICON_PLAY "  Écouter", playing, ImVec2(110 * s, 30 * s))) {
        audio().stopPreview();
        audio().stopSeq();
        if (!playing) {
            if (l.kind == "audio") audio().previewClip(gI.previewBuf, true);
            else {
                std::vector<Audio::SeqEv> ev;
                for (auto& n : loops::clipNotes(l.notes, gI.bars * l.barBeats())) ev.push_back({n.t, n.d, n.m, n.v, 0});
                std::string inst = catalog().instruments.empty() ? "grand" : catalog().instruments[size_t(gI.inst)].id;
                audio().playSeq(ev, a.doc.P.bpm, gI.bars * l.barBeats(), inst, 0, true);
            }
        }
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(!gI.name[0]);
    if (skeuo::glossButton("impok", ICON_CHECK "  Importer", true, ImVec2(120 * s, 30 * s))) confirmImport(a);
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (skeuo::glossButton("impno", "Annuler", false, ImVec2(100 * s, 30 * s))) {
        audio().stopPreview();
        audio().stopSeq();
        gI.open = false;
    }
    ImGui::End();
}

// ---------------------------------------------------------------- renommage (popup)
std::string gRenameId;
char gRename[64] = "";

}  // namespace

// ======================================================================== API
size_t loopsCount(bool imported) {
    size_t n = 0;
    for (auto& l : lib().v) n += (l.origin == "import") == imported;
    return n;
}

void loopsToolbar(App& a) {
    float s = theme().scale;
    float avail = ImGui::GetContentRegionAvail().x;
    bool wide = avail >= 340 * s;   // côte à côte si la place le permet, sinon l'un sous l'autre
    float w = wide ? (avail - 4 * s) / 2 : avail;
    if (skeuo::glossButton("mkloopbtn", ICON_PLUS "  Créer une boucle", false, ImVec2(w, 26 * s), false,
                           "Enregistrer la région sélectionnée comme boucle personnelle, ou partir d'une boucle vide"))
        openCreate(a);
    if (wide) ImGui::SameLine(0, 4 * s);
    if (skeuo::glossButton("imploopbtn", ICON_OPEN "  Importer une boucle", false, ImVec2(w, 26 * s), false,
                           "Importer un fichier WAV (audio), MIDI ou .sqloop dans vos boucles")) {
        std::string f = openFileDialogOf("Importer une boucle", "loop");
        if (!f.empty()) openLoopImport(f);
    }
}

void loopsList(App& a, bool imported, const std::string& query) {
    float s = theme().scale;
    auto& L = lib();
    std::string q = query;
    for (auto& c : q) c = char(std::tolower(static_cast<unsigned char>(c)));
    static int catF = -1;
    {
        auto& cats = loops::categories();
        ImGui::SetNextItemWidth(-1);
        if (ImGui::BeginCombo("##ucat", catF < 0 ? "Toutes les catégories" : cats[size_t(catF)].c_str())) {
            if (ImGui::Selectable("Toutes les catégories", catF < 0)) catF = -1;
            for (size_t i = 0; i < cats.size(); ++i)
                if (ImGui::Selectable(cats[i].c_str(), int(i) == catF)) catF = int(i);
            ImGui::EndCombo();
        }
    }
    double bb = a.doc.P.barBeats();
    int shown = 0;
    std::string del, exportId;
    for (auto& l : L.v) {
        if ((l.origin == "import") != imported) continue;
        if (catF >= 0 && l.cat != loops::categories()[size_t(catF)]) continue;
        if (!q.empty()) {
            std::string n = l.name;
            for (auto& c : n) c = char(std::tolower(static_cast<unsigned char>(c)));
            if (n.find(q) == std::string::npos) continue;
        }
        ++shown;
        ImGui::PushID(l.id.c_str());
        bool playing = isPlaying(l);
        Region* lr = linkedRegion(a, l.id);
        bool stale = lr && differsFrom(l, *lr, bb);
        char lab[200];
        const char* ic = l.kind == "audio" ? ICON_WAVE : catalog().icon(l.inst);
        if (l.kind == "audio") std::snprintf(lab, sizeof lab, "%s  %s  · %d mes. · %.0f bpm", playing ? ICON_STOP : ic, l.name.c_str(), l.bars, l.bpm);
        else std::snprintf(lab, sizeof lab, "%s  %s  · %d mes.", playing ? ICON_STOP : ic, l.name.c_str(), l.bars);
        float btns = (stale ? 52 : 28) * s;
        if (ImGui::Selectable(lab, playing, ImGuiSelectableFlags_AllowOverlap, ImVec2(ImGui::GetContentRegionAvail().x - btns, 0))) preview(l);
        if (ImGui::IsItemHovered()) {
            std::string tip = std::string(playing ? "Arrêter l'écoute" : "Écouter (en boucle)") + " — clic droit : renommer, classer, exporter, supprimer";
            tip += "\n" + l.cat + (l.kind == "audio" ? " · audio" : " · " + std::to_string(l.notes.size()) + " note(s)");
            if (!l.source.empty()) tip += " · importée de " + l.source;
            if (lr) tip += stale ? "\nLa région liée a changé : « ↻ » met la boucle à jour." : "\nLiée à une région du projet.";
            ImGui::SetTooltip("%s", tip.c_str());
        }
        if (ImGui::BeginPopupContextItem("ctx")) {
            if (ImGui::MenuItem(playing ? "Arrêter l'écoute" : "Écouter")) preview(l);
            if (ImGui::MenuItem("Ajouter au projet")) { insertLoop(a, l); a.notify("Boucle ajoutée : " + l.name); }
            if (ImGui::MenuItem("Mettre à jour depuis la région liée", nullptr, false, lr != nullptr)) {
                captureRegion(a, l, *lr);
                L.save();
                a.notify("Boucle « " + l.name + " » mise à jour.");
            }
            Region* sr = a.doc.selRegion.empty() ? nullptr : a.doc.P.region(a.doc.selRegion);
            if (ImGui::MenuItem("Remplacer par la région sélectionnée", nullptr, false, sr != nullptr)) {
                captureRegion(a, l, *sr);
                if (const Track* t = trackOfRegion(a, sr->id); t && l.kind == "notes") l.inst = t->inst;
                std::string rid = sr->id, id = l.id;
                a.doc.edit("Lier la région à une boucle", [&](Project& Q) { if (Region* x = Q.region(rid)) x->extra["userLoop"] = id; });
                L.save();
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Renommer…")) {
                gRenameId = l.id;
                std::snprintf(gRename, sizeof gRename, "%s", l.name.substr(0, 60).c_str());
            }
            if (ImGui::BeginMenu("Catégorie")) {
                for (auto& c : loops::categories())
                    if (ImGui::MenuItem(c.c_str(), nullptr, c == l.cat)) { l.cat = c; L.save(); }
                ImGui::EndMenu();
            }
            if (ImGui::MenuItem("Exporter (.sqloop)…", nullptr, false, l.kind == "notes")) exportId = l.id;
            ImGui::Separator();
            if (ImGui::MenuItem("Supprimer de la bibliothèque")) del = l.id;
            ImGui::EndPopup();
        }
        if (stale) {
            ImGui::SameLine();
            ImGui::SetCursorPosX(ImGui::GetWindowContentRegionMax().x - 50 * s);
            ImGui::PushStyleColor(ImGuiCol_Text, col::accentHi);
            if (ImGui::SmallButton(ICON_REPEAT)) {
                captureRegion(a, l, *lr);
                L.save();
                a.notify("Boucle « " + l.name + " » mise à jour depuis la région.");
            }
            ImGui::PopStyleColor();
            tooltip("Mettre à jour la boucle depuis la région liée (modifiée)");
        }
        ImGui::SameLine();
        ImGui::SetCursorPosX(ImGui::GetWindowContentRegionMax().x - 26 * s);
        if (ImGui::SmallButton(ICON_PLUS)) {
            insertLoop(a, l);
            a.notify("Boucle ajoutée : " + l.name);
        }
        tooltip("Ajouter au projet (nouvelle piste, à la tête de lecture)");
        ImGui::PopID();
    }
    if (!shown) {
        ImGui::Dummy(ImVec2(1, 6 * s));
        ImGui::PushTextWrapPos(0);
        if (imported) ImGui::TextDisabled("Aucune boucle importée. « Importer une boucle » accepte les fichiers WAV (boucles audio, calées au tempo), MIDI et .sqloop.");
        else ImGui::TextDisabled("Aucune boucle personnelle. « Créer une boucle » enregistre la région sélectionnée, ou ouvre une boucle vide à écrire dans le piano roll.");
        ImGui::PopTextWrapPos();
    }
    // renommage
    if (!gRenameId.empty()) {
        ImGui::OpenPopup("Renommer la boucle");
        if (ImGui::BeginPopupModal("Renommer la boucle", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
            if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
            ImGui::SetNextItemWidth(280 * s);
            bool enter = ImGui::InputText("##rn", gRename, sizeof gRename, ImGuiInputTextFlags_EnterReturnsTrue);
            if ((enter || ImGui::Button("Renommer")) && gRename[0]) {
                if (UserLoop* x = L.find(gRenameId)) { x->name = gRename; L.save(); }
                gRenameId.clear();
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            if (ImGui::Button("Annuler")) { gRenameId.clear(); ImGui::CloseCurrentPopup(); }
            ImGui::EndPopup();
        }
    }
    if (!exportId.empty())
        if (UserLoop* x = L.find(exportId)) {
            std::string f = saveFileDialogOf("Exporter la boucle", x->name + ".sqloop", "sqloop");
            if (!f.empty()) a.notify(writeFile(f, loops::toSqloop(*x)) ? "Boucle exportée." : "Écriture impossible.");
        }
    if (!del.empty()) {
        if (gPlaying == del) { audio().stopPreview(); audio().stopSeq(); gPlaying.clear(); }
        L.v.erase(std::remove_if(L.v.begin(), L.v.end(), [&](const UserLoop& x) { return x.id == del; }), L.v.end());
        L.save();
        a.notify("Boucle supprimée de la bibliothèque.");
    }
}

void loopWindows(App& a) {
    createWindow(a);
    importWindow(a);
}

// Banc d'essai : loopcreate=Nom (depuis la région sélectionnée), loopempty=Nom, loopimport=chemin,
// loopimportok (valide la fenêtre d'import, ajoute au projet), loopwin=create|import (ouvre la fenêtre).
extern int gBrowserTab, gLoopSub;   // comp_panels.cpp
extern std::string gLoopStyle;
void insertBuiltinLoop(App& a, const Loop& l);
void loopsTestAction(App& a, const std::string& k, const std::string& v) {
    if (k == "loopstyle") { gBrowserTab = 1; gLoopSub = 0; gLoopStyle = v; }
    if (k == "loopadd")   // boucle intégrée par son nom exact
        for (auto& l : catalog().loops) if (l.name == v) insertBuiltinLoop(a, l);
    if (k == "loopsub") { gBrowserTab = 1; gLoopSub = std::atoi(v.c_str()); }
    if (k == "loopcreate" || k == "loopempty") {
        openCreate(a);
        gC.source = k == "loopempty" ? 1 : 0;
        std::snprintf(gC.name, sizeof gC.name, "%s", v.c_str());
        UserLoop l;
        l.id = newLoopId();
        l.name = v;
        l.cat = loops::categories()[size_t(gC.cat)];
        l.created = std::time(nullptr);
        Region* r = a.doc.selRegion.empty() ? nullptr : a.doc.P.region(a.doc.selRegion);
        if (gC.source == 0 && r) {
            const Track* t = trackOfRegion(a, r->id);
            l.inst = t ? t->inst : "grand";
            captureRegion(a, l, *r);
        } else {
            l.inst = "grand";
            l.bars = 2;
            l.bpm = a.doc.P.bpm;
        }
        lib().v.insert(lib().v.begin(), l);
        lib().save();
        gC.open = false;
    }
    if (k == "loopwin") {
        if (v == "create") openCreate(a);
    }
    if (k == "loopimport") openLoopImport(v);
    if (k == "loopimportok" && gI.open) {
        gI.addToProject = true;
        confirmImport(a);
    }
}

}  // namespace sq

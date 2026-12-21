// Fenêtre « Exporter » (Ctrl+R) : rendu hors temps réel du projet, inspirée des fenêtres de rendu des
// stations audionumériques (mode, fin du rendu, format, résolution, options), sans dépendance externe.
//   Mode : tout le projet, la boucle, ou de la tête de lecture à la fin.
//   Fin du rendu : couper le reste, laisser résonner, reboucler le reste (la résonance revient au début).
//   Formats : WAV (16 / 24 bits, flottant 32 bits) et FLAC sans perte ; MIDI (.mid) en plus si demandé.
//   Options : normaliser (−0,3 dBFS), tramage TPDF en 16 bits, pistes séparées (un fichier par piste).
// Le rendu tourne sur un fil à part (une instance audio sans périphérique) : l'interface reste fluide.
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <thread>

#include "app.hpp"
#include "audio.hpp"
#include "catalog.hpp"
#include "core/audio_export.hpp"
#include "core/smf.hpp"
#include "icons.hpp"
#include "importers.hpp"
#include "skeuo.hpp"
#include "theme.hpp"
#include "util.hpp"

namespace sq {

void beginImportModal(const char* title, bool* open, ImVec2 size);

namespace {

struct ExportJob {
    std::atomic<float> part{0};   // progression du fichier en cours
    std::atomic<int> stage{0}, stages{1};
    std::atomic<bool> cancel{false}, done{false};
    std::string message;
    int files = 0;
};

struct ExportOpts {
    int mode = 0, tail = 1, fmt = 0, bits = 1;
    bool normalize = false, dither = true, stems = false, midi = false;
    float tailMax = 8;
};

struct ExportUi {
    bool open = false;
    int mode = 0;          // 0 projet, 1 boucle, 2 tête de lecture → fin
    int tail = 1;          // 0 couper, 1 laisser résonner, 2 reboucler
    int fmt = 0;           // 0 WAV, 1 FLAC
    int bits = 1;          // 0 16 bits, 1 24 bits, 2 flottant 32 bits
    bool normalize = false, dither = true, stems = false, midi = false;
    float tailMax = 8;
    std::shared_ptr<ExportJob> job;
    std::thread worker;
    std::string last;      // dernier fichier écrit
};
ExportUi gE;

std::string ext() { return gE.fmt == 1 ? ".flac" : ".wav"; }

std::string stripExt(const std::string& p) {
    auto dot = p.find_last_of('.');
    auto sl = p.find_last_of("/\\");
    return dot != std::string::npos && (sl == std::string::npos || dot > sl) ? p.substr(0, dot) : p;
}

std::string safeName(std::string s) {
    for (char& c : s)
        if (c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|') c = '_';
    return s;
}

void rangeOf(const Project& P, int mode, double* b0, double* b1) {
    double end = std::max(P.endBeat(), P.barBeats());
    *b0 = 0;
    *b1 = end;
    if (mode == 1 && P.loopE > P.loopS + 0.01) { *b0 = P.loopS; *b1 = P.loopE; }
    if (mode == 2) *b0 = std::min(audio().position(), end - 0.25);
}

// MIDI : une voie par piste (batterie sur le canal 10), régions en boucle dépliées.
std::string writeMidi(const Project& P, const std::string& path, double b0, double b1) {
    audio::smf::Writer w(480);
    w.name(0, P.name);
    w.tempo(0, P.bpm);
    w.timeSig(0, P.tsNum, P.tsDen);
    int ch = 0;
    for (auto& t : P.tracks) {
        if (t.kind == "audio") continue;
        const Instrument* in = catalog().inst(t.inst);
        int c = in && in->drum ? 9 : ch++ % 15;
        if (c >= 9 && !(in && in->drum)) c += 1;
        for (auto& r : t.regions) {
            auto notes = regionNotes(P, r);
            double inner = r.loop && r.ll > 0.01 ? r.ll : r.len;
            for (double off = 0; off < r.len - 1e-9; off += inner) {
                for (auto& n : notes) {
                    if (n.t >= inner || off + n.t >= r.len) continue;
                    double s = r.s + off + n.t, e = std::min(s + n.d, r.s + r.len);
                    if (e <= b0 || s >= b1) continue;
                    s = std::max(s, b0);
                    e = std::min(e, b1);
                    w.noteOn(uint32_t(std::lround((s - b0) * 480)), c, n.m, std::clamp(n.v, 1, 127));
                    w.noteOff(uint32_t(std::lround((e - b0) * 480)), c, n.m);
                }
                if (!r.loop) break;
            }
        }
    }
    #ifdef _WIN32
    return w.save(std::filesystem::path(std::u8string(path.begin(), path.end())));
#else
    return w.save(std::filesystem::path(path));
#endif
}

bool encodeTo(const std::string& path, const std::vector<float>& pcm, int fmt, int bits, bool normalize, bool dither) {
    float g = normalize ? aexport::normalizeGain(pcm) : 1.f;
    std::string data = fmt == 1 ? aexport::flac(pcm, Audio::kRate, bits == 0 ? 16 : 24, dither, g)
                                : aexport::wav(pcm, Audio::kRate, bits == 0 ? aexport::Bits::Pcm16 : bits == 1 ? aexport::Bits::Pcm24 : aexport::Bits::Float32, dither, g);
    return writeFile(path, data);
}

// Lance le rendu (fil séparé). path : fichier principal choisi par l'utilisateur.
void startExport(App& A, const std::string& path, bool sync = false) {
    if (gE.worker.joinable()) gE.worker.join();
    auto job = std::make_shared<ExportJob>();
    gE.job = job;
    Project P = A.doc.P;
    double b0, b1;
    rangeOf(P, gE.mode, &b0, &b1);
    ExportOpts opt;
    opt.mode = gE.mode;
    opt.tail = gE.tail;
    opt.fmt = gE.fmt;
    opt.bits = gE.fmt == 1 ? std::min(gE.bits, 1) : gE.bits;
    opt.normalize = gE.normalize;
    opt.dither = gE.dither;
    opt.stems = gE.stems;
    opt.midi = gE.midi;
    opt.tailMax = gE.tailMax;
    std::string base = stripExt(path), e = opt.fmt == 1 ? ".flac" : ".wav";
    auto run = [job, P, b0, b1, opt, base, e]() {
        Audio::RenderJob rj;
        rj.start = b0;
        rj.end = b1;
        rj.tail = opt.tail;
        rj.tailMax = opt.tailMax;
        rj.cancel = &job->cancel;
        rj.progress = &job->part;
        std::vector<int> targets = {-1};
        if (opt.stems)
            for (size_t i = 0; i < P.tracks.size(); ++i)
                if (!P.tracks[i].mute && !P.tracks[i].regions.empty()) targets.push_back(int(i));
        std::string err;
        job->stages = int(targets.size());
        for (size_t k = 0; k < targets.size(); ++k) {
            rj.solo = targets[k];
            job->stage = int(k);
            job->part = 0;
            auto pcm = Audio::renderProject(P, rj);
            if (job->cancel.load()) { job->message = "Export annulé."; job->done = true; return; }
            std::string f = targets[k] < 0 ? base + e : base + " - " + safeName(P.tracks[size_t(targets[k])].name) + e;
            if (pcm.empty() || !encodeTo(f, pcm, opt.fmt, opt.bits, opt.normalize, opt.dither)) err = "Écriture impossible : " + f;
            else ++job->files;
        }
        if (opt.midi) {
            std::string m = writeMidi(P, base + ".mid", b0, b1);
            if (!m.empty()) err = "MIDI : " + m;
            else ++job->files;
        }
        char b[160];
        std::snprintf(b, sizeof b, "%d fichier%s exporté%s (%.1f s).", job->files, job->files > 1 ? "s" : "", job->files > 1 ? "s" : "",
                      (b1 - b0) * 60.0 / std::max(20.0, P.bpm));
        job->message = err.empty() ? std::string(b) : err;
        job->stage = job->stages.load();
        job->part = 0;
        job->done = true;
    };
    gE.last = base + e;
    if (sync) run();
    else gE.worker = std::thread(run);
}

void radioRow(const char* id, const char* const* labels, const char* const* help, int n, int* v) {
    float s = theme().scale;
    for (int i = 0; i < n; ++i) {
        ImGui::PushID(id);
        ImGui::PushID(i);
        if (ImGui::RadioButton(labels[i], *v == i)) *v = i;
        ImGui::PopID();
        ImGui::PopID();
        if (help && help[i]) {
            ImGui::SameLine(0, 6 * s);
            ImGui::TextDisabled("%s", help[i]);
        }
    }
}

}  // namespace

void openExport() { gE.open = true; }
void openExportAs(int fmt) { gE.fmt = std::clamp(fmt, 0, 1); gE.open = true; }

std::string exportMidiFile(App& A, const std::string& path) {
    double b0, b1;
    rangeOf(A.doc.P, 0, &b0, &b1);
    return writeMidi(A.doc.P, path, b0, b1);
}

void exportWindow(App& A) {
    // fin du rendu : message et fermeture du fil
    if (gE.job && gE.job->done.load() && gE.worker.joinable()) {
        gE.worker.join();
        A.notify(gE.job->message);
    }
    if (!gE.open) return;
    float s = theme().scale;
    Project& P = A.doc.P;
    beginImportModal(ICON_SHARE "  Exporter le projet###export", &gE.open, ImVec2(760, 620));
    const bool busy = gE.worker.joinable();
    double b0, b1;
    rangeOf(P, gE.mode, &b0, &b1);
    double secs = (b1 - b0) * 60.0 / std::max(20.0, P.bpm);
    ImGui::PushFont(theme().f.bold);
    ImGui::TextUnformatted(P.name.c_str());
    ImGui::PopFont();
    ImGui::SameLine();
    ImGui::TextDisabled("— %d piste%s · %.0f BPM · %d:%04.1f · 44,1 kHz stéréo", int(P.tracks.size()), P.tracks.size() > 1 ? "s" : "", P.bpm,
                        int(secs) / 60, std::fmod(secs, 60.0));
    ImGui::Separator();
    ImGui::BeginDisabled(busy);
    float colW = (ImGui::GetContentRegionAvail().x - 16 * s) / 2;
    ImGui::BeginChild("##exl", ImVec2(colW, 410 * s));
    ImGui::SeparatorText("Mode");
    {
        static const char* l[] = {"Tout le projet", "Boucle (début → fin de boucle)", "De la tête de lecture à la fin"};
        radioRow("mode", l, nullptr, 3, &gE.mode);
        if (gE.mode == 1 && !(P.loopE > P.loopS + 0.01)) ImGui::TextColored(ImVec4(1, 0.6f, 0.3f, 1), "Aucune boucle définie : tout le projet sera rendu.");
    }
    ImGui::SeparatorText("Fin du rendu");
    {
        static const char* l[] = {"Couper le reste", "Laisser résonner", "Reboucler le reste"};
        static const char* h[] = {"arrêt net", "réverb., écho, notes tenues", "boucle sans coupure"};
        radioRow("tail", l, h, 3, &gE.tail);
        ImGui::BeginDisabled(gE.tail == 0);
        ImGui::SetNextItemWidth(colW - 20 * s);
        ImGui::SliderFloat("##tmax", &gE.tailMax, 1, 20, "Résonance max : %.0f s");
        ImGui::EndDisabled();
    }
    ImGui::SeparatorText("Options");
    ImGui::Checkbox("Normaliser (crête à −0,3 dBFS)", &gE.normalize);
    ImGui::Checkbox("Pistes séparées (un fichier par piste)", &gE.stems);
    ImGui::Checkbox("Exporter aussi les notes en MIDI (.mid)", &gE.midi);
    ImGui::EndChild();
    ImGui::SameLine(0, 16 * s);
    ImGui::BeginChild("##exr", ImVec2(colW, 410 * s));
    ImGui::SeparatorText("Format");
    {
        static const char* l[] = {"WAV", "FLAC (sans perte)"};
        static const char* h[] = {"universel", "≈ 50 % plus léger"};
        radioRow("fmt", l, h, 2, &gE.fmt);
        ImGui::BeginDisabled();
        bool no = false;
        ImGui::Checkbox("MP3 / OGG", &no);
        ImGui::EndDisabled();
        tooltip("Formats compressés avec perte : demanderaient un encodeur externe, non inclus (application sans dépendance).");
    }
    ImGui::SeparatorText("Résolution");
    {
        static const char* l[] = {"16 bits (CD)", "24 bits (studio)", "32 bits flottant"};
        if (gE.fmt == 1 && gE.bits == 2) gE.bits = 1;
        for (int i = 0; i < 3; ++i) {
            ImGui::BeginDisabled(gE.fmt == 1 && i == 2);
            if (ImGui::RadioButton(l[i], gE.bits == i)) gE.bits = i;
            ImGui::EndDisabled();
        }
        ImGui::BeginDisabled(gE.bits != 0);
        ImGui::Checkbox("Tramage (dither TPDF)", &gE.dither);
        ImGui::EndDisabled();
        tooltip("Masque la distorsion de quantification en 16 bits par un bruit très faible.");
    }
    ImGui::SeparatorText("Fichiers");
    {
        std::string n = safeName(P.name) + ext();
        ImGui::TextDisabled("%s", n.c_str());
        if (gE.stems)
            for (auto& t : P.tracks)
                if (!t.mute && !t.regions.empty()) ImGui::TextDisabled("%s", (safeName(P.name) + " - " + safeName(t.name) + ext()).c_str());
        if (gE.midi) ImGui::TextDisabled("%s", (safeName(P.name) + ".mid").c_str());
    }
    ImGui::EndChild();
    ImGui::EndDisabled();
    ImGui::Separator();
    // progression + actions
    float pr = gE.job ? (float(gE.job->stage.load()) + gE.job->part.load()) / float(std::max(1, gE.job->stages.load())) : 0.f;
    ImGui::ProgressBar(busy ? pr : (gE.job && gE.job->done ? 1.f : 0.f), ImVec2(-1, 6 * s), "");
    if (!busy && gE.job && gE.job->done) ImGui::TextDisabled("%s", gE.job->message.c_str());
    if (busy) {
        ImGui::TextDisabled("Rendu en cours… %d %%", int(pr * 100));
        if (skeuo::glossButton("cancel", ICON_X "  Annuler", false, ImVec2(140 * s, 30 * s))) gE.job->cancel = true;
    } else {
        if (skeuo::glossButton("go", ICON_SHARE "  Démarrer le rendu…", true, ImVec2(200 * s, 30 * s))) {
            std::string f = saveFileDialogOf("Exporter le projet", safeName(P.name) + ext(), gE.fmt == 1 ? "flac" : "wav");
            if (!f.empty()) startExport(A, f);
        }
        ImGui::SameLine();
        if (skeuo::glossButton("close", "Fermer", false, ImVec2(110 * s, 30 * s))) gE.open = false;
    }
    ImGui::End();
}

// Banc d'essai : « export=chemin » (rendu synchrone, format selon l'extension), « exportopt=stems|midi|flac|loop|wrap|cut|norm ».
void exportTestAction(App& A, const std::string& k, const std::string& v) {
    if (k == "exportopt") {
        if (v == "stems") gE.stems = true;
        if (v == "midi") gE.midi = true;
        if (v == "flac") gE.fmt = 1;
        if (v == "loop") gE.mode = 1;
        if (v == "wrap") gE.tail = 2;
        if (v == "cut") gE.tail = 0;
        if (v == "norm") gE.normalize = true;
        if (v == "open") gE.open = true;
        return;
    }
    if (v.size() > 5 && v.substr(v.size() - 5) == ".flac") gE.fmt = 1;
    startExport(A, v, true);
    std::fprintf(stderr, "export : %s\n", gE.job ? gE.job->message.c_str() : "?");
}

void exportShutdown() {
    if (gE.job) gE.job->cancel = true;
    if (gE.worker.joinable()) gE.worker.join();
}

}  // namespace sq

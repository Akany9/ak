// Lecteur MIDI natif : un fil dédié lit la file datée remplie par le moteur audio (pistes routées vers la sortie
// MIDI) et envoie chaque message au port ouvert à l'instant voulu (horloge du moteur + décalage réglable).
// À l'arrêt de la lecture ou à la fermeture du port : panique (note-off de tout ce qui sonne).
#include <chrono>
#include <thread>

#include <cstdio>

#include "../third_party/imgui/imgui.h"
#include "app.hpp"
#include "audio.hpp"
#include "catalog.hpp"
#include "importers.hpp"
#include "theme.hpp"
#include "core/midi_schedule.hpp"
#include "midi_out.hpp"

#ifdef _WIN32
#include <windows.h>
#include <mmsystem.h>
#endif

namespace sq {
namespace {

struct Player {
    std::thread th;
    std::atomic<bool> run{false};
    void loop() {
#ifdef _WIN32
        timeBeginPeriod(1);   // pas de 1 ms pour le sommeil du fil (sinon ~15 ms de gigue)
#endif
        midisched::MidiScheduler sch;
        bool wasPlaying = false, wasOpen = false;
        auto& mo = midiOut();
        auto send = [&](uint8_t st, uint8_t a, uint8_t b) { mo.port.sendShort(st, a, b); };
        while (run.load()) {
            midisched::Ev e;
            while (audio().popMidi(e)) sch.add(e);
            bool open = mo.port.isOpen(), playing = audio().playing();
            if ((wasPlaying && !playing) || (wasOpen && !open)) sch.panic(open ? send : midisched::MidiScheduler::Send([](uint8_t, uint8_t, uint8_t) {}));
            wasPlaying = playing;
            wasOpen = open;
            uint64_t rf;
            int64_t rn;
            audio().midiClock(&rf, &rn);
            int64_t now = int64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
            if (rn > 0) sch.due(midisched::frameAt(rf, rn, now, Audio::kRate, mo.offsetMs.load()), send);
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        if (mo.port.isOpen()) sch.panic(send);
#ifdef _WIN32
        timeEndPeriod(1);
#endif
    }
};
Player& player() {
    static Player p;
    return p;
}

}  // namespace

void midiPlayerTick() {
    bool open = midiOut().port.isOpen();
    audio().setMidiOutActive(open);
    auto& p = player();
    if (open && !p.run.load()) {
        if (p.th.joinable()) p.th.join();
        p.run = true;
        p.th = std::thread([&p] { p.loop(); });
    }
}

void midiPlayerStop() {
    auto& p = player();
    p.run = false;
    if (p.th.joinable()) p.th.join();
    audio().setMidiOutActive(false);
}

// ======================================================================== réglages par piste
namespace {
json midiOf(const Track& t) {
    json m = t.extra.contains("midi") && t.extra["midi"].is_object() ? t.extra["midi"] : json::object();
    if (!m.contains("out")) m["out"] = false;
    if (!m.contains("ch")) m["ch"] = 0;
    if (!m.contains("prog")) m["prog"] = -1;
    return m;
}
void setMidi(App& a, const std::string& tid, const json& m, const char* label) {
    a.doc.edit(label, [&](Project& P) { if (Track* t = P.track(tid)) t->extra["midi"] = m; });
}
// canal proposé : le suivant libre (batterie : canal 10)
int freeChannel(const Project& P, const Track& t) {
    const Instrument* in = catalog().inst(t.inst);
    if (t.kind == "drum" || (in && in->drum)) return 9;
    bool used[16] = {};
    for (auto& x : P.tracks)
        if (x.id != t.id && x.extra.contains("midi") && x.extra["midi"].is_object() && x.extra["midi"].value("out", false))
            used[std::clamp(x.extra["midi"].value("ch", 0), 0, 15)] = true;
    for (int c = 0; c < 16; ++c)
        if (c != 9 && !used[c]) return c;
    return 0;
}
// programme General MIDI proposé d'après l'instrument du catalogue (catégorie)
int gmGuess(const Track& t) {
    const Instrument* in = catalog().inst(t.inst);
    if (!in || in->drum) return -1;
    const std::string& c = in->cat;
    return c == "Clavier" ? 0 : c == "Basse" ? 33 : c == "Guitare" ? 24 : c == "Cordes" ? 48 : c == "Vents" ? 73 : c == "Synthé" ? 81 : c == "Voix" ? 52 : -1;
}
}  // namespace

bool trackMidiInfo(const App& a, const std::string& trackId, int* channel) {
    for (auto& t : a.doc.P.tracks)
        if (t.id == trackId && t.kind != "audio" && t.extra.contains("midi") && t.extra["midi"].is_object() && t.extra["midi"].value("out", false)) {
            if (channel) *channel = std::clamp(t.extra["midi"].value("ch", 0), 0, 15);
            return true;
        }
    return false;
}

void trackMidiMenu(App& a, const std::string& tid) {
    const Track* t = a.doc.P.track(tid);
    if (!t || t->kind == "audio") return;
    if (!ImGui::BeginMenu("Sortie MIDI externe")) return;
    json m = midiOf(*t);
    bool on = m["out"].get<bool>();
    if (ImGui::MenuItem("Jouer cette piste par la sortie MIDI", nullptr, on)) {
        m["out"] = !on;
        if (!on && !(t->extra.contains("midi") && t->extra["midi"].contains("ch"))) { m["ch"] = freeChannel(a.doc.P, *t); m["prog"] = gmGuess(*t); }
        setMidi(a, tid, m, on ? "Piste : moteur interne" : "Piste : sortie MIDI");
    }
    if (!midiOut().port.isOpen()) ImGui::TextDisabled("Aucun port ouvert : choisissez-le dans la barre du haut.");
    ImGui::Separator();
    if (ImGui::BeginMenu("Canal")) {
        for (int c = 0; c < 16; ++c) {
            char l[32];
            std::snprintf(l, sizeof l, "Canal %d%s", c + 1, c == 9 ? " (batterie GM)" : "");
            if (ImGui::MenuItem(l, nullptr, m["ch"].get<int>() == c)) { m["ch"] = c; m["out"] = true; setMidi(a, tid, m, "Canal MIDI"); }
        }
        ImGui::EndMenu();
    }
    int prog = m["prog"].get<int>();
    char pl[48];
    std::snprintf(pl, sizeof pl, prog < 0 ? "Programme : aucun" : "Programme : %d", prog + 1);
    if (ImGui::BeginMenu(pl)) {
        ImGui::TextDisabled("Changement de programme envoyé au début de la lecture");
        if (ImGui::MenuItem("Aucun (garder le son choisi dans le synthé)", nullptr, prog < 0)) { m["prog"] = -1; setMidi(a, tid, m, "Programme MIDI"); }
        int p1 = prog < 0 ? 1 : prog + 1;
        ImGui::SetNextItemWidth(120);
        if (ImGui::InputInt("##prog", &p1)) { m["prog"] = std::clamp(p1, 1, 128) - 1; setMidi(a, tid, m, "Programme MIDI"); }
        ImGui::EndMenu();
    }
    ImGui::EndMenu();
}

void midiProjectSection(App& a) {
    auto& mo = midiOut();
    ImGui::SeparatorText("Lecture du projet (lecteur MIDI)");
    ImGui::TextDisabled("Pistes cochées : jouées par l'instrument externe, pas par le moteur interne.");
    if (ImGui::BeginTable("##mtr", 3, ImGuiTableFlags_SizingFixedFit)) {
        for (auto& t : a.doc.P.tracks) {
            if (t.kind == "audio") continue;
            ImGui::PushID(t.id.c_str());
            json m = midiOf(t);
            bool on = m["out"].get<bool>();
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            if (ImGui::Checkbox(t.name.c_str(), &on)) {
                m["out"] = on;
                if (on && !(t.extra.contains("midi") && t.extra["midi"].contains("ch"))) { m["ch"] = freeChannel(a.doc.P, t); m["prog"] = gmGuess(t); }
                setMidi(a, t.id, m, on ? "Piste : sortie MIDI" : "Piste : moteur interne");
            }
            ImGui::TableNextColumn();
            int ch = m["ch"].get<int>() + 1;
            ImGui::SetNextItemWidth(90);
            ImGui::BeginDisabled(!on);
            if (ImGui::SliderInt("##ch", &ch, 1, 16, "canal %d")) { m["ch"] = ch - 1; setMidi(a, t.id, m, "Canal MIDI"); }
            ImGui::EndDisabled();
            ImGui::TableNextColumn();
            int prog = m["prog"].get<int>();
            if (on && prog >= 0) ImGui::TextDisabled("prog. %d", prog + 1);
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    if (ImGui::Button("Toutes les pistes")) {
        a.doc.edit("Toutes les pistes : sortie MIDI", [&](Project& Q) {
            int next = 0;
            for (auto& t : Q.tracks) {
                if (t.kind == "audio") continue;
                json m = midiOf(t);
                const Instrument* in = catalog().inst(t.inst);
                bool drum = t.kind == "drum" || (in && in->drum);
                if (!(t.extra.contains("midi") && t.extra["midi"].contains("ch"))) {
                    m["ch"] = drum ? 9 : next;
                    m["prog"] = gmGuess(t);
                }
                if (!drum && ++next == 9) ++next;
                next = std::min(next, 15);
                m["out"] = true;
                t.extra["midi"] = m;
            }
        });
    }
    ImGui::SameLine();
    if (ImGui::Button("Aucune")) {
        a.doc.edit("Pistes : moteur interne", [&](Project& Q) {
            for (auto& t : Q.tracks)
                if (t.extra.contains("midi") && t.extra["midi"].is_object()) t.extra["midi"]["out"] = false;
        });
    }
    float off = mo.offsetMs.load();
    ImGui::SetNextItemWidth(180);
    if (ImGui::SliderFloat("Décalage", &off, -100.f, 300.f, "%.0f ms")) mo.offsetMs = off;
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Retarde (+) ou avance (−) l'envoi des notes du projet pour caler l'instrument externe\nsur les pistes du moteur interne (latence de la carte son et du synthé).");
    if (audio().midiDropped() > 0) ImGui::TextColored(ImVec4(1, 0.5f, 0.3f, 1), "%.0f événement(s) MIDI perdu(s) (file pleine)", audio().midiDropped());
}

}  // namespace sq

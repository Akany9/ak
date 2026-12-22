// Piano flottant : fenêtre clavier (souris ou clavier d'ordinateur), notes tenues, octave, vélocité,
// et saisie pas à pas des notes jouées dans la région sélectionnée.
#include <algorithm>
#include <cmath>
#include <cstdio>

#include "montage_ui.hpp"
#include "../third_party/imgui/imgui_internal.h"
#include "app.hpp"
#include "audio.hpp"
#include "catalog.hpp"
#include "icons.hpp"
#include "midi_out.hpp"
#include "midi_file_ui.hpp"
#include "notation.hpp"
#include "core/pedal.hpp"
#include "skeuo.hpp"
#include "theme.hpp"
#include "util.hpp"

namespace sq {

namespace {

struct KeyMap { ImGuiKey key; int semi; const char* label; };
// rangée médiane = touches blanches, rangée du haut = touches noires (comme la version d'origine)
const KeyMap kQwerty[] = {{ImGuiKey_A, 0, "A"}, {ImGuiKey_W, 1, "W"}, {ImGuiKey_S, 2, "S"}, {ImGuiKey_E, 3, "E"}, {ImGuiKey_D, 4, "D"},
                          {ImGuiKey_F, 5, "F"}, {ImGuiKey_T, 6, "T"}, {ImGuiKey_G, 7, "G"}, {ImGuiKey_Y, 8, "Y"}, {ImGuiKey_H, 9, "H"},
                          {ImGuiKey_U, 10, "U"}, {ImGuiKey_J, 11, "J"}, {ImGuiKey_K, 12, "K"}, {ImGuiKey_O, 13, "O"}, {ImGuiKey_L, 14, "L"},
                          {ImGuiKey_P, 15, "P"}, {ImGuiKey_Semicolon, 16, ";"}};
const KeyMap kAzerty[] = {{ImGuiKey_Q, 0, "Q"}, {ImGuiKey_Z, 1, "Z"}, {ImGuiKey_S, 2, "S"}, {ImGuiKey_E, 3, "E"}, {ImGuiKey_D, 4, "D"},
                          {ImGuiKey_F, 5, "F"}, {ImGuiKey_T, 6, "T"}, {ImGuiKey_G, 7, "G"}, {ImGuiKey_Y, 8, "Y"}, {ImGuiKey_H, 9, "H"},
                          {ImGuiKey_U, 10, "U"}, {ImGuiKey_J, 11, "J"}, {ImGuiKey_K, 12, "K"}, {ImGuiKey_O, 13, "O"}, {ImGuiKey_L, 14, "L"},
                          {ImGuiKey_P, 15, "P"}, {ImGuiKey_M, 16, "M"}};


}  // namespace

void App::pianoPress(int midi, bool on) {
    auto it = std::find(piano.held.begin(), piano.held.end(), midi);
    Track* t = doc.P.track(doc.selTrack);
    std::string inst = t ? t->inst : "grand";
    int ti = -1;
    for (size_t i = 0; i < doc.P.tracks.size(); ++i)
        if (doc.P.tracks[i].id == doc.selTrack) ti = int(i);
    if (on) {
        if (it != piano.held.end()) return;
        // corde encore tenue par une pédale : on la relâche avant de la rejouer
        if (auto su = std::find(piano.sustained.begin(), piano.sustained.end(), midi); su != piano.sustained.end()) {
            piano.sustained.erase(su);
            pianoRelease(midi);
        }
        piano.held.push_back(midi);
        const int vel = piano.pedal[0] ? pedal::softVelocity(piano.vel) : piano.vel;   // una corda
        midiFileStudentKey(midi, true);
        montage_ui::recNote(*this, midi, vel, true);   // overdub en cours : la note est enregistrée
        auto& mo = midiOut();
        if (mo.internalEnabled()) audio().liveOn(inst, midi, vel, ti);
        if (mo.externalEnabled()) mo.port.sendNoteOn(uint8_t(mo.channel), uint8_t(std::clamp(midi, 0, 127)), uint8_t(std::clamp(vel, 1, 127)));
        // saisie pas à pas : la note est écrite à la position courante (les notes simultanées forment un accord)
        if (piano.step && !doc.selRegion.empty()) {
            Region* r = doc.P.region(doc.selRegion);
            if (r) {
                if (piano.stepRegion != r->id) { piano.stepRegion = r->id; piano.stepPos = 0; }
                if (piano.stepPos < r->len - 1e-9) {
                    std::string rid = r->id;
                    double st = piano.stepPos, d = std::min(ed.noteLen, r->len - st);
                    int vel = piano.vel;
                    doc.edit("Saisie au clavier", [&](Project& P) { if (Region* x = P.region(rid)) x->notes.push_back({st, d, midi, vel}); });
                    piano.chordAdded = true;
                }
            }
        }
    } else {
        if (it == piano.held.end()) return;
        piano.held.erase(it);
        midiFileStudentKey(midi, false);
        const bool bySost = piano.pedal[1] && std::find(piano.sostenuto.begin(), piano.sostenuto.end(), midi) != piano.sostenuto.end();
        if (piano.pedal[2] || bySost) {   // pédale enfoncée : la note continue de sonner
            if (std::find(piano.sustained.begin(), piano.sustained.end(), midi) == piano.sustained.end()) piano.sustained.push_back(midi);
        } else
            pianoRelease(midi);
        if (piano.held.empty() && piano.chordAdded) {  // accord terminé : on avance d'une durée
            piano.chordAdded = false;
            piano.stepPos += ed.noteLen;
        }
    }
}

void App::pianoRelease(int midi) {
    montage_ui::recNote(*this, midi, 0, false);   // enregistrement : la note dure jusqu'au relevé de la pédale
    audio().liveOff(midi);   // sans effet si la note n'a pas été jouée en interne
    auto& mo = midiOut();
    if (mo.port.isOpen()) mo.port.sendNoteOff(uint8_t(mo.channel), uint8_t(std::clamp(midi, 0, 127)));
}

void App::pianoPedal(int which, bool down) {
    if (which < 0 || which > 2 || piano.pedal[which] == down) return;
    piano.pedal[which] = down;
    auto& mo = midiOut();   // contrôleurs MIDI : 67 una corda, 66 sostenuto, 64 sustain
    static const uint8_t cc[3] = {67, 66, 64};
    if (mo.externalEnabled()) mo.port.sendControlChange(uint8_t(mo.channel), cc[which], down ? 127 : 0);
    if (which == 1) {   // sostenuto : saisit les notes enfoncées à cet instant
        piano.sostenuto = down ? piano.held : std::vector<int>{};
        if (down)
            for (int m : piano.sustained) piano.sostenuto.push_back(m);
    }
    if (down || which == 0) return;
    // pédale relevée : les notes qui ne sont plus tenues par rien s'éteignent
    std::vector<int> keep;
    for (int m : piano.sustained) {
        bool bySost = piano.pedal[1] && std::find(piano.sostenuto.begin(), piano.sostenuto.end(), m) != piano.sostenuto.end();
        if (piano.pedal[2] || bySost) keep.push_back(m);
        else pianoRelease(m);
    }
    piano.sustained = keep;
}

bool App::pianoKey(ImGuiKey k, bool down, bool mods) {
    if (mods) return false;
    const KeyMap* map = azerty ? kAzerty : kQwerty;
    for (int i = 0; i < int(sizeof kQwerty / sizeof kQwerty[0]); ++i)
        if (map[i].key == k) {
            pianoPress(12 * (piano.octave + 1) + map[i].semi, down);
            return true;
        }
    if (k == (azerty ? ImGuiKey_W : ImGuiKey_Z)) { if (down) piano.octave = std::max(0, piano.octave - 1); return true; }
    if (k == ImGuiKey_X) { if (down) piano.octave = std::min(7, piano.octave + 1); return true; }
    if (k == ImGuiKey_C) { if (down) piano.vel = std::max(20, piano.vel - 12); return true; }
    if (k == ImGuiKey_V) { if (down) piano.vel = std::min(127, piano.vel + 12); return true; }
    return false;
}

void App::pianoWindow() {
    if (!piano.open) {
        for (int m : std::vector<int>(piano.held)) pianoPress(m, false);
        for (int k = 0; k < 3; ++k) { piano.pedalLatch[k] = false; pianoPedal(k, false); }
        return;
    }
    float s = theme().scale;
    ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowSize(ImVec2(std::min(980 * s, vp->WorkSize.x * 0.9f), 290 * s), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos(ImVec2(vp->WorkPos.x + vp->WorkSize.x / 2, vp->WorkPos.y + vp->WorkSize.y - 24 * s), ImGuiCond_FirstUseEver, ImVec2(0.5f, 1));
    ImGui::SetNextWindowSizeConstraints(ImVec2(420 * s, 230 * s), ImVec2(FLT_MAX, 460 * s));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(0, 0, 0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0);
    bool open = true;
    bool vis = ImGui::Begin("Piano###piano", &open, ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoScrollbar |
                                                       ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings);
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor();
    if (!vis) {
        ImGui::End();
        return;
    }
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 wp = ImGui::GetWindowPos(), ws = ImGui::GetWindowSize();
    ImVec2 a(wp.x + 6 * s, wp.y + 4 * s), b(wp.x + ws.x - 6 * s, wp.y + ws.y - 8 * s);
    // boîtier : aluminium anodisé
    skeuo::glass(dl, a, b, Theme::kRadius * s, 1.6f);

    // ---- barre de commandes (poignée de déplacement à gauche)
    float hh = ImGui::GetFrameHeight();
    float ry = a.y + 9 * s;
    ImGui::SetCursorScreenPos(ImVec2(a.x + 10 * s, ry));
    {
        // poignée : glisser pour déplacer la fenêtre
        ImVec2 g0 = ImGui::GetCursorScreenPos();
        ImGui::InvisibleButton("##grip", ImVec2(18 * s, hh));
        if (ImGui::IsItemActive()) ImGui::SetWindowPos(ImVec2(wp.x + ImGui::GetIO().MouseDelta.x, wp.y + ImGui::GetIO().MouseDelta.y));
        if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
        for (int r = 0; r < 3; ++r)
            for (int c = 0; c < 2; ++c) dl->AddCircleFilled(ImVec2(g0.x + 5 * s + c * 7 * s, g0.y + hh / 2 - 6 * s + r * 6 * s), 1.4f * s, IM_COL32(220, 220, 230, 120));
        tooltip("Déplacer le piano");
    }
    ImGui::SameLine(0, 8 * s);
    Track* t = doc.P.track(doc.selTrack);
    std::string inst = t ? t->inst : "grand";
    const Instrument* in = catalog().inst(inst);
    {
        ImGui::PushFont(theme().f.bold);
        std::string title = std::string(ICON_PIANO "  ") + (in ? in->name : "Piano") + (t ? "  ·  " + t->name : "");
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(title.c_str());
        ImGui::PopFont();
        tooltip("Le piano joue le son de la piste sélectionnée");
    }
    // commandes à droite
    float bw = hh + 4 * s;
    float right = b.x - 10 * s;
    float wCtl = bw * 3 + 60 * s + 150 * s + 90 * s + bw * 2 + 44 * s;
    ImGui::SameLine(std::max(ImGui::GetCursorPosX() + 12 * s, right - wCtl - wp.x));
    if (skeuo::glossButton("octm", ICON_CHEVRON_LEFT, false, ImVec2(bw, hh), false, azerty ? "Octave − (W)" : "Octave − (Z)")) piano.octave = std::max(0, piano.octave - 1);
    ImGui::SameLine(0, 4 * s);
    {
        char o[24];
        std::snprintf(o, sizeof o, "Do%d", piano.octave);
        ImVec2 p = ImGui::GetCursorScreenPos();
        skeuo::lcd(dl, p, ImVec2(p.x + 56 * s, p.y + hh), 6 * s);
        ImFont* bf = theme().f.bold;
        ImVec2 ts = bf->CalcTextSizeA(bf->FontSize, FLT_MAX, 0, o);
        skeuo::glowText(dl, bf, bf->FontSize, ImVec2(p.x + (56 * s - ts.x) / 2, p.y + (hh - ts.y) / 2), IM_COL32(150, 210, 255, 255), o);
        ImGui::Dummy(ImVec2(56 * s, hh));
        tooltip("Octave du jeu au clavier");
    }
    ImGui::SameLine(0, 4 * s);
    if (skeuo::glossButton("octp", ICON_CHEVRON_RIGHT, false, ImVec2(bw, hh), false, "Octave + (X)")) piano.octave = std::min(7, piano.octave + 1);
    ImGui::SameLine(0, 14 * s);
    ImGui::AlignTextToFramePadding();
    ImGui::TextDisabled("Vélocité");
    ImGui::SameLine(0, 6 * s);
    {
        float v = float(piano.vel);
        ImGui::SetNextItemWidth(90 * s);
        if (ImGui::SliderFloat("##vel", &v, 20, 127, "%.0f")) piano.vel = int(v);
        tooltip("Vélocité (C / V)");
    }
    ImGui::SameLine(0, 14 * s);
    if (skeuo::glossButton("hints", ICON_KEYS, piano.hints, ImVec2(bw, hh), false, "Afficher les lettres du clavier d'ordinateur")) piano.hints = !piano.hints;
    ImGui::SameLine(0, 4 * s);
    bool canStep = !doc.selRegion.empty();
    if (skeuo::glossButton("step", ICON_STEP "  Saisie", piano.step, ImVec2(ImGui::CalcTextSize(ICON_STEP "  Saisie").x + 22 * s, hh), false,
                           canStep ? "Saisie pas à pas : chaque note jouée est écrite dans la région sélectionnée (durée = durée du piano roll)"
                                   : "Saisie pas à pas : sélectionnez d'abord une région")) {
        piano.step = !piano.step;
        piano.stepRegion.clear();
    }
    ImGui::SameLine(0, 4 * s);
    if (skeuo::glossButton("close", ICON_X, false, ImVec2(bw, hh), false, "Fermer le piano (Ctrl+K)")) open = false;

    // ligne d'état de la saisie
    if (piano.step) {
        Region* r = doc.selRegion.empty() ? nullptr : doc.P.region(doc.selRegion);
        char st[160];
        if (r) {
            if (piano.stepRegion != r->id) { piano.stepRegion = r->id; piano.stepPos = 0; }
            double bb = doc.P.barBeats();
            int bar = int(piano.stepPos / bb) + 1;
            double beat = std::fmod(piano.stepPos, bb) * doc.P.tsDen / 4.0 + 1;
            std::snprintf(st, sizeof st, "Saisie dans « %s » : mesure %d, temps %.3g — durée : réglage du piano roll", r->name.empty() ? "région" : r->name.c_str(),
                          bar, beat);
        } else {
            std::snprintf(st, sizeof st, "Saisie : sélectionnez une région dans « Pistes »");
        }
        ImFont* sf = theme().f.small;
        dl->AddText(sf, sf->FontSize, ImVec2(a.x + 14 * s, ry + hh + 4 * s), IM_COL32(150, 210, 255, 220), st);
    }

    // ---- portée (clé de sol) : notes tenues, orthographiées dans l'armure du projet
    float staffW = std::min(170 * s, (b.x - a.x) * 0.22f);
    {
        static const int ksMaj[12] = {0, -5, 2, -3, 4, -1, 6, 1, -4, 3, -2, 5};
        int root = ((doc.P.keyRoot % 12) + 12) % 12;
        int ks = ksMaj[doc.P.keyMode == "min" ? (root + 3) % 12 : root];
        std::vector<int> hs = piano.held;
        std::sort(hs.begin(), hs.end());
        std::string body;
        if (hs.empty()) body = "r:w";
        else {
            body = "[";
            for (int m : hs) {
                auto sp = nota::spell(m, ks);
                body += nota::tokOf(sp.d, sp.a) + " ";
            }
            body += "]:w";
        }
        char ksTok[8];
        std::snprintf(ksTok, sizeof ksTok, "K%+d", ks);
        static std::string lastDsl;
        static nota::Score sc;
        std::string dsl = std::string("treble ") + (ks ? ksTok : "") + " | " + body + " |";
        if (dsl != lastDsl) { sc = nota::parse(dsl, "treble", false); lastDsl = dsl; }
        float sy0 = ry + hh + (piano.step ? 22 : 10) * s, sy1 = b.y - 12 * s;
        ImVec2 s0(a.x + 12 * s, sy0), s1(a.x + 12 * s + staffW, sy1);
        dl->AddRectFilled(s0, s1, IM_COL32(250, 248, 242, 255), 6 * s);
        nota::DrawOpt o;
        o.sp = std::clamp((sy1 - sy0) / 13.f, 5.f * s, 9.f * s);
        o.showTs = false;
        o.paper = false;
        ImVec2 sz = nota::draw(nullptr, ImVec2(0, 0), sc, o);
        dl->PushClipRect(s0, s1, true);
        nota::draw(dl, ImVec2(std::round(s0.x + std::max(4 * s, (staffW - sz.x) / 2)), std::round(sy0 + std::max(0.f, (sy1 - sy0 - sz.y) / 2))), sc, o);
        dl->PopClipRect();
        if (!hs.empty()) {
            std::string names;
            for (int m : hs) names += (names.empty() ? "" : " ") + pitchName(m);
            ImFont* sf2 = theme().f.small;
            dl->AddText(sf2, sf2->FontSize, ImVec2(s0.x + 6 * s, s1.y - sf2->FontSize - 4 * s), IM_COL32(60, 60, 70, 255), names.c_str());
        }
        auto& mo = midiOut();
        if (mo.port.isOpen()) {
            ImFont* sf2 = theme().f.small;
            std::string tag = std::string(mo.route == MidiRoute::ExternalOnly ? "MIDI externe" : "Interne + MIDI") + " · can. " + std::to_string(mo.channel + 1);
            dl->AddText(sf2, sf2->FontSize, ImVec2(s0.x + 6 * s, s0.y + 4 * s), IM_COL32(10, 100, 220, 255), tag.c_str());
        }
    }

    // ---- touches (au-dessus de la lyre et de ses trois pédales)
    const float pedH = 56 * s;
    float kx0 = a.x + 12 * s + staffW + 10 * s, kx1 = b.x - 12 * s, ky0 = ry + hh + (piano.step ? 22 : 10) * s, ky1 = b.y - 12 * s - pedH;
    float wkW = std::clamp((kx1 - kx0) / 21.f, 22 * s, 40 * s);
    int nWhite = std::max(7, int((kx1 - kx0) / wkW));
    wkW = (kx1 - kx0) / nWhite;
    int startOct = std::clamp(piano.octave - (nWhite > 14 ? 1 : 0), 0, 7);
    int firstMidi = 12 * (startOct + 1);
    static const int wSemi[] = {0, 2, 4, 5, 7, 9, 11};
    // positions
    struct K { int midi; ImVec2 a, b; };
    std::vector<K> whites, blacks;
    for (int i = 0; i < nWhite; ++i) {
        int m = firstMidi + 12 * (i / 7) + wSemi[i % 7];
        whites.push_back({m, ImVec2(std::round(kx0 + i * wkW), ky0), ImVec2(std::round(kx0 + (i + 1) * wkW) - 1, ky1)});
        int pc = wSemi[i % 7];
        if (pc != 4 && pc != 11 && i + 1 < nWhite) {
            float bx = kx0 + (i + 1) * wkW, bwid = wkW * 0.58f;
            blacks.push_back({m + 1, ImVec2(std::round(bx - bwid / 2), ky0), ImVec2(std::round(bx + bwid / 2), std::round(ky0 + (ky1 - ky0) * 0.62f))});
        }
    }
    skeuo::well(dl, ImVec2(kx0 - 3 * s, ky0 - 3 * s), ImVec2(kx1 + 3 * s, ky1 + 3 * s), 6 * s);
    const KeyMap* map = azerty ? kAzerty : kQwerty;
    int mapN = 17;
    auto labelFor = [&](int midi) -> const char* {
        for (int i = 0; i < mapN; ++i)
            if (12 * (piano.octave + 1) + map[i].semi == midi) return map[i].label;
        return nullptr;
    };
    auto isHeld = [&](int m) { return std::find(piano.held.begin(), piano.held.end(), m) != piano.held.end(); };
    ImFont* sf = theme().f.small;
    for (auto& k : whites) {
        bool h = isHeld(k.midi);
        gradientRect(dl, k.a, k.b, h ? IM_COL32(200, 222, 255, 255) : IM_COL32(252, 252, 250, 255), h ? IM_COL32(150, 190, 250, 255) : IM_COL32(224, 224, 220, 255), 5 * s);
        dl->AddRectFilledMultiColor(ImVec2(k.a.x, k.b.y - 10 * s), k.b, IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 30), IM_COL32(0, 0, 0, 30));
        dl->AddRect(ImVec2(k.a.x - 0.5f, k.a.y - 0.5f), ImVec2(k.b.x + 0.5f, k.b.y + 0.5f), IM_COL32(0, 0, 0, 120), 5 * s);
        float cx = (k.a.x + k.b.x) / 2;
        if (k.midi % 12 == 0) {
            std::string n = pitchName(k.midi);
            ImVec2 ts = sf->CalcTextSizeA(sf->FontSize, FLT_MAX, 0, n.c_str());
            dl->AddText(sf, sf->FontSize, ImVec2(std::round(cx - ts.x / 2), std::round(k.b.y - ts.y - 6 * s)), IM_COL32(90, 90, 98, 255), n.c_str());
        }
        const char* l = piano.hints ? labelFor(k.midi) : nullptr;
        if (l) {
            ImVec2 ts = sf->CalcTextSizeA(sf->FontSize, FLT_MAX, 0, l);
            float ly = k.midi % 12 == 0 ? k.b.y - ts.y * 2 - 10 * s : k.b.y - ts.y - 6 * s;
            dl->AddRectFilled(ImVec2(std::round(cx - ts.x / 2 - 4 * s), std::round(ly - 1 * s)), ImVec2(std::round(cx + ts.x / 2 + 4 * s), std::round(ly + ts.y + 1 * s)),
                              IM_COL32(10, 132, 255, 40), 4 * s);
            dl->AddText(sf, sf->FontSize, ImVec2(std::round(cx - ts.x / 2), std::round(ly)), IM_COL32(20, 96, 200, 255), l);
        }
    }
    for (auto& k : blacks) {
        bool h = isHeld(k.midi);
        dl->AddRectFilled(ImVec2(k.a.x + 1 * s, k.a.y), ImVec2(k.b.x + 2 * s, k.b.y + 3 * s), IM_COL32(0, 0, 0, 90), 4 * s);  // ombre
        gradientRect(dl, k.a, k.b, h ? IM_COL32(64, 120, 210, 255) : IM_COL32(64, 64, 70, 255), h ? IM_COL32(24, 70, 150, 255) : IM_COL32(14, 14, 16, 255), 4 * s);
        dl->AddRectFilled(ImVec2(k.a.x + 2 * s, k.a.y + 2 * s), ImVec2(k.b.x - 2 * s, k.a.y + (k.b.y - k.a.y) * 0.4f), IM_COL32(255, 255, 255, 14), 3 * s);
        dl->AddLine(ImVec2(k.a.x + 3 * s, k.b.y - 3 * s), ImVec2(k.b.x - 3 * s, k.b.y - 3 * s), IM_COL32(255, 255, 255, 40));
        const char* l = piano.hints ? labelFor(k.midi) : nullptr;
        if (l) {
            ImVec2 ts = sf->CalcTextSizeA(sf->FontSize, FLT_MAX, 0, l);
            dl->AddText(sf, sf->FontSize, ImVec2(std::round((k.a.x + k.b.x - ts.x) / 2), std::round(k.b.y - ts.y - 6 * s)), IM_COL32(170, 200, 255, 255), l);
        }
    }

    // ---- souris (glissando possible)
    ImGui::SetCursorScreenPos(ImVec2(kx0, ky0));
    ImGui::InvisibleButton("##keys", ImVec2(kx1 - kx0, ky1 - ky0));
    int hit = -1;
    ImVec2 mp = ImGui::GetIO().MousePos;
    for (auto& k : blacks)
        if (mp.x >= k.a.x && mp.x < k.b.x && mp.y >= k.a.y && mp.y < k.b.y) hit = k.midi;
    if (hit < 0)
        for (auto& k : whites)
            if (mp.x >= k.a.x && mp.x <= k.b.x && mp.y >= k.a.y && mp.y < k.b.y) hit = k.midi;
    if (ImGui::IsItemActive() && hit >= 0 && hit != piano.mouseNote) {
        if (piano.mouseNote >= 0) pianoPress(piano.mouseNote, false);
        piano.mouseNote = hit;
        pianoPress(hit, true);
    }
    if (!ImGui::IsItemActive() && piano.mouseNote >= 0) {
        pianoPress(piano.mouseNote, false);
        piano.mouseNote = -1;
    }

    // ---- lyre et pédales (laiton) : una corda, sostenuto, sustain — clic maintenu = enfoncée, clic droit = verrouillée,
    // touche Tab maintenue = sustain ; une pédale MIDI branchée (CC 64) agit aussi
    {
        static const char* kName[3] = {"una corda", "sostenuto", "sustain"};
        static const char* kTip[3] = {"Pédale douce (una corda) : son plus feutré, nuance adoucie",
                                      "Sostenuto : prolonge seulement les notes enfoncées au moment où on l'appuie",
                                      "Sustain (forte) : les notes continuent de sonner après le relâchement des touches (Tab)"};
        const float cx = (kx0 + kx1) / 2, py0 = ky1 + 8 * s, py1 = b.y - 12 * s;
        const float pw = 36 * s, gap = 74 * s;
        // lyre : planche de laque noire et montants
        dl->AddRectFilled(ImVec2(cx - gap * 1.5f - 20 * s, py0 + 2 * s), ImVec2(cx + gap * 1.5f + 20 * s, py1 - 2 * s), IM_COL32(12, 12, 14, 235), 8 * s);
        dl->AddRectFilledMultiColor(ImVec2(cx - gap * 1.5f - 18 * s, py0 + 3 * s), ImVec2(cx + gap * 1.5f + 18 * s, py0 + 10 * s), IM_COL32(255, 255, 255, 28),
                                    IM_COL32(255, 255, 255, 28), IM_COL32(255, 255, 255, 0), IM_COL32(255, 255, 255, 0));
        for (float dx : {-gap * 1.5f - 6 * s, gap * 1.5f + 6 * s})
            dl->AddRectFilled(ImVec2(cx + dx - 3 * s, ky1 + 2 * s), ImVec2(cx + dx + 3 * s, py0 + 4 * s), IM_COL32(18, 18, 20, 255), 2 * s);
        // Tab réservée à la pédale tant que le piano est ouvert (sinon la navigation au clavier la prend)
        const ImGuiID tabOwner = ImGui::GetID("##pedaltab");
        bool tab = false;
        if (!ImGui::GetIO().WantTextInput) {
            ImGui::SetKeyOwner(ImGuiKey_Tab, tabOwner);
            tab = ImGui::IsKeyDown(ImGuiKey_Tab, tabOwner);
        }
        ImFont* sf3 = theme().f.small;
        std::string active;
        for (int k = 0; k < 3; ++k) {
            const float x = cx + (k - 1) * gap;
            ImGui::SetCursorScreenPos(ImVec2(x - pw / 2 - 8 * s, py0));
            ImGui::PushID(k);
            ImGui::InvisibleButton("##pedal", ImVec2(pw + 16 * s, py1 - py0));
            const bool hov = ImGui::IsItemHovered(), act = ImGui::IsItemActive();
            if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) piano.pedalLatch[k] = !piano.pedalLatch[k];
            if (hov) ImGui::SetTooltip("%s\nClic maintenu : enfoncer · clic droit : verrouiller%s", kTip[k], piano.pedalLatch[k] ? " (verrouillée)" : "");
            ImGui::PopID();
            const bool down = act || piano.pedalLatch[k] || (k == 2 && tab);
            pianoPedal(k, down);
            // pédale : languette de laiton qui s'enfonce (plus courte, plus sombre)
            const float top = py0 + (down ? 9 : 5) * s, bot = py1 - (down ? 6 : 4) * s;
            ImVec2 p0(x - pw / 2, top), p1(x + pw / 2, bot);
            dl->AddRectFilled(ImVec2(p0.x + 1 * s, p0.y + 3 * s), ImVec2(p1.x + 1 * s, p1.y + 3 * s), IM_COL32(0, 0, 0, 120), 7 * s);   // ombre
            gradientRect(dl, p0, p1, down ? IM_COL32(176, 128, 52, 255) : IM_COL32(246, 210, 128, 255), down ? IM_COL32(110, 74, 24, 255) : IM_COL32(178, 128, 46, 255),
                         7 * s);
            dl->AddRectFilled(ImVec2(p0.x + 4 * s, p0.y + 2 * s), ImVec2(p1.x - 4 * s, p0.y + 7 * s), IM_COL32(255, 248, 220, down ? 40 : 110), 4 * s);   // reflet
            dl->AddRect(p0, p1, IM_COL32(80, 52, 14, 255), 7 * s);
            if (piano.pedalLatch[k]) dl->AddCircleFilled(ImVec2(x, p1.y - 6 * s), 2.5f * s, IM_COL32(255, 90, 60, 255));
            if (down) active += std::string(active.empty() ? "" : " · ") + kName[k];
        }
        // pédales enfoncées, écrites à droite de la lyre
        {
            std::string t = active.empty() ? "Pédales relevées" : active;
            ImVec2 ts = sf3->CalcTextSizeA(sf3->FontSize, FLT_MAX, 0, t.c_str());
            dl->AddText(sf3, sf3->FontSize, ImVec2(std::round(cx + gap * 1.5f + 30 * s), std::round((py0 + py1 - ts.y) / 2)),
                        active.empty() ? IM_COL32(255, 255, 255, 90) : IM_COL32(255, 210, 130, 240), t.c_str());
            (void)ts;
        }
    }

    // ---- clavier d'ordinateur
    ImGuiIO& io = ImGui::GetIO();
    if (!io.WantTextInput && !io.KeyCtrl && !io.KeyAlt) {
        for (int i = 0; i < mapN; ++i) {
            int m = 12 * (piano.octave + 1) + map[i].semi;
            if (ImGui::IsKeyPressed(map[i].key, false)) pianoPress(m, true);
            if (ImGui::IsKeyReleased(map[i].key)) pianoPress(m, false);
        }
        if (ImGui::IsKeyPressed(azerty ? ImGuiKey_W : ImGuiKey_Z, false)) piano.octave = std::max(0, piano.octave - 1);
        if (ImGui::IsKeyPressed(ImGuiKey_X, false)) piano.octave = std::min(7, piano.octave + 1);
        if (ImGui::IsKeyPressed(ImGuiKey_C, false)) piano.vel = std::max(20, piano.vel - 12);
        if (ImGui::IsKeyPressed(ImGuiKey_V, false)) piano.vel = std::min(127, piano.vel + 12);
    }
    // poignée de redimensionnement (coin)
    dl->AddTriangleFilled(ImVec2(b.x - 4 * s, b.y - 14 * s), ImVec2(b.x - 4 * s, b.y - 4 * s), ImVec2(b.x - 14 * s, b.y - 4 * s), IM_COL32(255, 255, 255, 30));
    ImGui::End();
    if (!open) piano.open = false;
}

}  // namespace sq

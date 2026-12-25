// Panneaux de la Composition : Pistes, Piano roll, Partition, Mixeur, Bibliothèque, Accords,
// et choix de la couleur (facultative) d'une piste.
#include <algorithm>
#include <cmath>
#include <cstdio>

#include "../third_party/imgui/imgui_internal.h"
#include "app.hpp"
#include "fx_presets.hpp"
#include "core/legato.hpp"
#include "score_export.hpp"
#include "midi_out.hpp"
#include "importers.hpp"
#include "audio.hpp"
#include "catalog.hpp"
#include "core/accomp.hpp"
#include "core/automation.hpp"
#include "core/glide.hpp"
#include "core/pedal.hpp"
#include "core/rhythm_input.hpp"
#include "icons.hpp"
#include "skeuo.hpp"
#include "inst_art.hpp"
#include "hdsounds.hpp"
#include "montage.hpp"
#include "montage_ui.hpp"
#include "plugins.hpp"
#include "svgicons.hpp"
#include "theme.hpp"
#include "util.hpp"

namespace sq {

bool clipVolumeBusy();
bool clipVolumeOverlay(App& A, const Track& T, const Region& r, ImVec2 a, ImVec2 b, float x0, float ppb);
bool clipCurvesOverlay(App& A, const Track& T, const Region& r, ImVec2 a, ImVec2 b, float x0, float ppb);

namespace {

struct Dur { double beats; const char* name; const char* rest; };
const Dur kDurs[] = {{4, "Ronde", "Pause"}, {2, "Blanche", "Demi-pause"}, {1, "Noire", "Soupir"},
                     {0.5, "Croche", "Demi-soupir"}, {0.25, "Double croche", "Quart de soupir"}, {0.125, "Triple croche", "Huitième de soupir"}};

std::string rhythmLabel(double d) {
    for (auto& k : kDurs) {
        if (std::fabs(d - k.beats) < 1e-6) return k.name;
        if (std::fabs(d - k.beats * 1.5) < 1e-6) return std::string(k.name) + " pointée";
    }
    char b[32];
    std::snprintf(b, sizeof b, "%.3g temps", d);
    return b;
}

std::string posLabel(const Project& P, double beat) {
    double bb = P.barBeats();
    int bar = int(std::floor(beat / bb + 1e-9));
    double in = beat - bar * bb;
    double beatLen = 4.0 / P.tsDen;
    double b = in / beatLen + 1;
    char buf[48];
    if (std::fabs(b - std::round(b)) < 1e-3) std::snprintf(buf, sizeof buf, "mesure %d, temps %d", bar + 1, int(std::lround(b)));
    else std::snprintf(buf, sizeof buf, "mesure %d, temps %.2g", bar + 1, b);
    std::string r = buf;
    for (auto& c : r) if (c == '.') c = ',';   // virgule décimale
    return r;
}

// couleur effective : choisie par l'utilisateur, sinon couleur automatique de la 1.6 (selon le rang de la piste)
ImU32 trackColor(const Track& t) { return hexColor(effectiveTrackColor(app().doc.P, t)); }

ImU32 regionFill(const Track& t, bool sel) {
    ImU32 c = trackColor(t);
    return sel ? mixColor(c, IM_COL32_WHITE, 0.08f) : mixColor(c, IM_COL32(0, 0, 0, 255), 0.18f);
}

bool isBlack(int m) {
    int pc = ((m % 12) + 12) % 12;
    return pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10;
}

int pcOfKey(int r) { return ((r % 12) + 12) % 12; }

double snapDown(double b, double g) { return std::floor(b / g + 1e-6) * g; }

struct SnapOpt { double v; const char* n; };
const SnapOpt kSnaps[] = {{1.0 / 8, "1/32"}, {1.0 / 6, "1/16 triolet"}, {0.25, "1/16"}, {1.0 / 3, "1/8 triolet"}, {0.5, "1/8"},
                          {2.0 / 3, "1/4 triolet"}, {1, "1/4 (temps)"}, {2, "1/2"}, {4, "Mesure"}};

// Verrou de gamme (1.6) : ramène une hauteur à la note de la gamme du projet la plus proche (vers le bas en cas d'égalité)
int lockToScale(const Project& P, int m) {
    static const int maj[] = {0, 2, 4, 5, 7, 9, 11}, mnr[] = {0, 2, 3, 5, 7, 8, 10};
    const int* iv = P.keyMode == "min" ? mnr : maj;
    auto in = [&](int x) { int pc = ((x - P.keyRoot) % 12 + 12) % 12; for (int k = 0; k < 7; ++k) if (iv[k] == pc) return true; return false; };
    for (int d = 0; d < 6; ++d) {
        if (in(m - d)) return m - d;
        if (in(m + d)) return m + d;
    }
    return m;
}

void smallText(ImDrawList* dl, ImVec2 p, ImU32 c, const char* t, float wrap = 0) {
    ImFont* f = theme().f.small;
    dl->AddText(f, f->FontSize, p, c, t, nullptr, wrap);
}

}  // namespace

// ======================================================================== couleur de piste
// texte tronqué avec « … » pour tenir dans maxW pixels
std::string ellipsize(ImFont* f, const std::string& t, float maxW) {
    if (f->CalcTextSizeA(f->FontSize, FLT_MAX, 0, t.c_str()).x <= maxW) return t;
    std::string r = t;
    while (!r.empty()) {
        unsigned char gone;
        do { gone = static_cast<unsigned char>(r.back()); r.pop_back(); } while (!r.empty() && (gone & 0xC0) == 0x80);   // caractère UTF-8 entier
        while (!r.empty() && r.back() == ' ') r.pop_back();
        std::string c = r + "…";
        if (f->CalcTextSizeA(f->FontSize, FLT_MAX, 0, c.c_str()).x <= maxW) return c;
    }
    return "…";
}

// bouton rond « + » centré en c (lignes de la bibliothèque, alignés sur la ligne)
bool addButton(ImVec2 c) {
    const float s = theme().scale, r = 10 * s;
    ImGui::SetCursorScreenPos(ImVec2(c.x - r, c.y - r));
    bool clicked = ImGui::InvisibleButton("##add", ImVec2(2 * r, 2 * r));
    bool hov = ImGui::IsItemHovered();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddCircleFilled(c, r, hov ? col::accent : col::rgb(255, 255, 255, 22));
    dl->AddCircle(c, r, hov ? col::rgb(0, 0, 0, 60) : col::rgb(255, 255, 255, 40), 0, 1.f);
    const float k = 4.5f * s, w = 1.6f * s;
    ImU32 pc = hov ? IM_COL32_WHITE : col::ink2;
    dl->AddLine(ImVec2(std::round(c.x - k), std::round(c.y)), ImVec2(std::round(c.x + k), std::round(c.y)), pc, w);
    dl->AddLine(ImVec2(std::round(c.x), std::round(c.y - k)), ImVec2(std::round(c.x), std::round(c.y + k)), pc, w);
    return clicked;
}

void applyPatch(Track& t, const Patch& pt);   // smart_ui.cpp

// transposition d'une boucle vers la tonalité du projet (loopShift de la 1.6) ; 0 pour la batterie
int loopShift(const Loop& l, const Project& P) {
    const Instrument* in = catalog().inst(l.inst);
    if (in && in->drum) return 0;
    auto pc = [](int x) { return ((x % 12) + 12) % 12; };
    int q = l.mode == "min" ? 9 : 0;
    int g = l.mode == P.keyMode ? P.keyRoot : l.mode == "maj" ? pc(P.keyRoot + 3) : pc(P.keyRoot - 3);
    int e = pc(g - q);
    return e > 6 ? e - 12 : e;
}

// boucle prête à l'emploi → piste (loopToTrack de la 1.6) : piste sélectionnée compatible et libre, sinon nouvelle piste
// avec le son, le volume et le panoramique de la boucle ; projet vide + boucle de style : tempo du style
void insertBuiltinLoop(App& a, const Loop& l) {
    Project& P = a.doc.P;
    const double bb = P.barBeats(), at = snapDown(audio().position(), bb), len = l.bars * bb;
    const int sh = loopShift(l, P);
    const Instrument* in = catalog().inst(l.inst);
    const bool drum = in && in->drum;
    bool empty = true;
    for (auto& t : P.tracks) empty = empty && t.regions.empty();
    std::string tid;
    if (Track* sel = P.track(a.doc.selTrack)) {
        const Instrument* si = catalog().inst(sel->inst);
        bool free = true;
        for (auto& r : sel->regions) free = free && !(r.s < at + len - 1e-9 && r.s + r.len > at + 1e-9);
        if (free && sel->kind != "audio" && bool(si && si->drum) == drum && (sel->inst == "kit-perc") == (l.inst == "kit-perc") &&
            (l.style.empty() || sel->inst == l.inst))
            tid = sel->id;
    }
    const std::string base = l.name.substr(0, l.name.find(" — "));
    const std::string rid = newId('r');
    const bool newTrack = tid.empty();
    if (newTrack) tid = newId('t');
    a.doc.edit("Ajouter une boucle", [&](Project& Q) {
        Track* t = Q.track(tid);
        if (!t) {
            Track nt;
            nt.id = tid;
            nt.inst = l.inst;
            nt.kind = drum ? "drum" : "inst";
            for (auto& pt : catalog().patches)
                if (pt.inst == l.inst) { applyPatch(nt, pt); break; }
            nt.name = base;
            if (l.vol >= 0) nt.vol = l.vol;
            if (l.hasPan) nt.pan = l.pan;
            if (l.p.is_object()) {
                if (!nt.extra.contains("p") || !nt.extra["p"].is_object()) nt.extra["p"] = json::object();
                for (auto& [k, v] : l.p.items()) nt.extra["p"][k] = v;
            }
            Q.tracks.push_back(nt);
            t = &Q.tracks.back();
        }
        Region r;
        r.id = rid;
        r.name = l.name;
        r.s = at;
        r.len = r.ll = len;
        for (auto n : l.notes) { n.m = std::clamp(n.m + sh, 0, 127); r.notes.push_back(n); }
        t->regions.push_back(r);
        if (empty && !l.style.empty() && l.bpm > 0) Q.bpm = l.bpm;
    });
    a.doc.selTrack = tid;
    a.doc.selRegion = rid;
    std::string msg = "« " + l.name + " » ajoutée";
    if (!l.style.empty() && l.bpm > 0) {
        if (empty) msg += " · tempo réglé sur " + std::to_string(int(l.bpm)) + " bpm";
        else if (std::lround(P.bpm) != std::lround(l.bpm))
            msg += " · tempo du style : " + std::to_string(int(l.bpm)) + " bpm (projet : " + std::to_string(int(std::lround(P.bpm))) + ")";
    }
    a.notify(msg);
}

namespace {
std::string gLoopPlaying;   // boucle intégrée en cours d'écoute
}
std::string gLoopStyle = "all";   // filtre de style du navigateur de boucles (banc d'essai : loopstyle=)

void previewBuiltinLoop(const Loop& l, const Project& P) {
    audio().stopSeq();
    audio().stopPreview();
    if (gLoopPlaying == l.id) { gLoopPlaying.clear(); return; }
    gLoopPlaying = l.id;
    const int sh = loopShift(l, P);
    std::vector<Audio::SeqEv> ev;
    for (auto& n : l.notes) ev.push_back({n.t, n.d, std::clamp(n.m + sh, 0, 127), n.v, 0});
    audio().playSeq(ev, !l.style.empty() && l.bpm > 0 ? l.bpm : P.bpm, l.bars * P.barBeats(), l.inst, 0, true);
}

// navigateur des boucles intégrées (Comp.ed_loops de la 1.6) : styles, catégories, recherche, écoute en boucle,
// tempo du style, ajout à la tête de lecture
void builtinLoops(App& a, const std::string& query) {
    const float s = theme().scale;
    const Catalog& cat = catalog();
    Project& P = a.doc.P;
    std::string& style = gLoopStyle;
    static std::string lcat = "all";
    static const char* noteFr[] = {"Do", "Do♯", "Ré", "Mi♭", "Mi", "Fa", "Fa♯", "Sol", "La♭", "La", "Si♭", "Si"};
    auto keyShort = [&](int root, const std::string& mode) { return std::string(noteFr[((root % 12) + 12) % 12]) + (mode == "min" ? " mineur" : " majeur"); };
    // style
    const LoopStyle* st = nullptr;
    for (auto& x : cat.loopStyles) if (x.id == style) st = &x;
    std::string cur = style == "all" ? "Tous les styles" : style == "std" ? "Boucles classiques" : st ? st->name + " — " + st->from : "Tous les styles";
    ImGui::SetNextItemWidth(-1);
    if (ImGui::BeginCombo("##lstyle", cur.c_str(), ImGuiComboFlags_HeightLarge)) {
        if (ImGui::Selectable("Tous les styles", style == "all")) style = "all";
        if (ImGui::Selectable("Boucles classiques", style == "std")) style = "std";
        ImGui::Separator();
        for (auto& x : cat.loopStyles)
            if (ImGui::Selectable((x.name + " — " + x.from).c_str(), style == x.id)) style = x.id;
        ImGui::EndCombo();
    }
    tooltip("Styles du monde : chaque style propose une batterie, des percussions, une basse, des claviers, des guitares… au même tempo");
    // catégories (puces)
    {
        static const char* cats[][2] = {{"all", "Tout"}, {"Batterie", "Batterie"}, {"Percussions", "Percussions"}, {"Basse", "Basse"},
                                         {"Clavier", "Clavier"}, {"Guitare", "Guitare"}, {"Synthé", "Synthé"}, {"Cordes", "Cordes"},
                                         {"Vents", "Vents"}, {"Voix", "Voix"}, {"Monde", "Monde"}};
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(7 * s, 2 * s));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 10 * s);
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(4 * s, 4 * s));
        float x = 0, avail = ImGui::GetContentRegionAvail().x;
        for (auto& c : cats) {
            float w = ImGui::CalcTextSize(c[1]).x + 14 * s;
            if (x > 0 && x + w <= avail) ImGui::SameLine();
            else x = 0;
            x += w + 4 * s;
            bool on = lcat == c[0];
            if (on) ImGui::PushStyleColor(ImGuiCol_Button, ImGui::ColorConvertU32ToFloat4(col::accent));
            if (ImGui::Button(c[1])) lcat = c[0];
            if (on) ImGui::PopStyleColor();
        }
        ImGui::PopStyleVar(3);
    }
    // fiche du style
    if (st) {
        ImGui::Dummy(ImVec2(1, 2 * s));
        ImVec2 p0 = ImGui::GetCursorScreenPos();
        float w = ImGui::GetContentRegionAvail().x;
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->ChannelsSplit(2);
        dl->ChannelsSetCurrent(1);
        ImGui::Indent(8 * s);
        ImGui::Dummy(ImVec2(1, 2 * s));
        ImGui::PushFont(theme().f.bold);
        ImGui::TextUnformatted(st->name.c_str());
        ImGui::PopFont();
        ImGui::TextDisabled("%s · %d bpm · %s", st->from.c_str(), int(st->bpm), keyShort(st->mode == "min" ? 9 : 0, st->mode).c_str());
        ImGui::PushTextWrapPos(p0.x + w - 8 * s - ImGui::GetWindowPos().x);
        ImGui::PushFont(theme().f.small);
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(col::ink2), "%s", st->info.c_str());
        ImGui::PopFont();
        ImGui::PopTextWrapPos();
        bool same = std::lround(P.bpm) == std::lround(st->bpm);
        if (ImGui::SmallButton(same ? ICON_CLOCK "  Tempo du style appliqué" : (std::string(ICON_CLOCK "  Régler le projet sur ") + std::to_string(int(st->bpm)) + " bpm").c_str()) && !same) {
            double b = st->bpm;
            a.doc.edit("Tempo", [&](Project& Q) { Q.bpm = b; });
            a.notify("Tempo du projet : " + std::to_string(int(b)) + " bpm");
        }
        ImGui::Dummy(ImVec2(1, 4 * s));
        ImGui::Unindent(8 * s);
        dl->ChannelsSetCurrent(0);
        ImVec2 p1(p0.x + w, ImGui::GetCursorScreenPos().y);
        dl->AddRectFilled(p0, p1, col::rgb(255, 255, 255, 12), 8 * s);
        dl->AddRect(p0, p1, col::rgb(255, 255, 255, 26), 8 * s);
        dl->ChannelsMerge();
    }
    ImGui::TextDisabled("Tonalité %s · %d bpm", keyShort(P.keyRoot, P.keyMode).c_str(), int(std::lround(P.bpm)));
    // liste
    std::string ql = query;
    for (auto& c : ql) c = char(std::tolower(static_cast<unsigned char>(c)));
    if (!gLoopPlaying.empty() && !audio().seqPlaying()) gLoopPlaying.clear();
    int shown = 0;
    for (auto& l : cat.loops) {
        if (lcat != "all" && l.cat != lcat) continue;
        if (style == "std" ? !l.style.empty() : style != "all" && l.style != style) continue;
        if (!ql.empty()) {
            std::string hay = l.name + " " + l.tags + " " + l.cat;
            for (auto& c : hay) c = char(std::tolower(static_cast<unsigned char>(c)));
            if (hay.find(ql) == std::string::npos) continue;
        }
        ++shown;
        ImGui::PushID(l.id.c_str());
        const bool playing = gLoopPlaying == l.id;
        const float rowH = 40 * s;
        ImVec2 rp = ImGui::GetCursorScreenPos();
        float rw = ImGui::GetContentRegionAvail().x;
        if (ImGui::Selectable("##lp", playing, ImGuiSelectableFlags_AllowOverlap, ImVec2(rw - 30 * s, rowH))) previewBuiltinLoop(l, P);
        tooltip(playing ? "Arrêter l'écoute" : "Écouter (en boucle, transposée dans la tonalité du projet)");
        ImDrawList* dl = ImGui::GetWindowDrawList();
        art::tile(dl, l.inst, ImVec2(rp.x + 2 * s, rp.y + 4 * s), rowH - 8 * s, col::accent, 7 * s);
        if (playing) {   // pastille lecture
            ImVec2 c(rp.x + 2 * s + (rowH - 8 * s) / 2, rp.y + rowH / 2);
            dl->AddCircleFilled(c, 9 * s, col::rgb(0, 0, 0, 150));
            dl->AddRectFilled(ImVec2(c.x - 4 * s, c.y - 4 * s), ImVec2(c.x + 4 * s, c.y + 4 * s), IM_COL32_WHITE, 1 * s);
        }
        const float tx = rp.x + rowH + 4 * s, tw = rw - rowH - 40 * s;
        ImFont* bf = theme().f.ui;
        ImFont* sf = theme().f.small;
        std::string nm = style != "all" && style != "std" && !l.style.empty() ? l.name.substr(0, l.name.find(" — ")) : l.name;
        dl->AddText(bf, bf->FontSize, ImVec2(tx, rp.y + 3 * s), playing ? IM_COL32_WHITE : col::ink, ellipsize(bf, nm, tw).c_str());
        char meta[96];
        int sh = loopShift(l, P);
        if (sh) std::snprintf(meta, sizeof meta, "%s · %d mes. · %+d demi-tons", l.cat.c_str(), l.bars, sh);
        else std::snprintf(meta, sizeof meta, "%s · %d mes.", l.cat.c_str(), l.bars);
        std::string ms = meta;
        if (!l.style.empty() && l.bpm > 0) ms += " · " + std::to_string(int(l.bpm)) + " bpm";
        dl->AddText(sf, sf->FontSize, ImVec2(tx, rp.y + 5 * s + bf->FontSize), col::ink3, ellipsize(sf, ms, tw).c_str());
        ImGui::SameLine();
        if (addButton(ImVec2(ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x - 24 * s, rp.y + rowH / 2))) {
            if (playing) { audio().stopSeq(); gLoopPlaying.clear(); }
            insertBuiltinLoop(a, l);
        }
        tooltip("Ajouter au projet à la tête de lecture");
        ImGui::PopID();
    }
    if (!shown) ImGui::TextDisabled("Aucune boucle ne correspond.");
}

void App::trackColorPopup() {
    if (openColorPopup_) {
        ImGui::OpenPopup("##trackcolor");
        openColorPopup_ = false;
    }
    if (!ImGui::BeginPopup("##trackcolor")) return;
    Track* t = doc.P.track(colorTrack_);
    if (!t) {
        ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
        return;
    }
    float s = theme().scale;
    ImGui::PushFont(theme().f.bold);
    ImGui::Text("Couleur de « %s »", t->name.c_str());
    ImGui::PopFont();
    // palette de la 1.6.1 + aucune couleur (gris neutre) + couleur automatique + couleur personnalisée
    static const char* pal[][2] = {{"#8e2740", "Bordeaux"}, {"#a8223d", "Carmin"}, {"#b5566a", "Rose ancien"}, {"#c98a2e", "Ambre"},
                                   {"#b89b6e", "Sable"}, {"#7f9474", "Sauge"}, {"#3f9a9a", "Turquoise"}, {"#3a7bd5", "Bleu"},
                                   {"#5b6b82", "Ardoise"}, {"#8a7fc4", "Lavande"}, {"#7a4a7e", "Prune"}, {"#4e4e58", "Graphite"},
                                   {"#9a9aa5", "Gris perle"}, {"#e8e2d6", "Blanc cassé"}};
    std::string id = t->id;
    std::string cur = effectiveTrackColor(doc.P, *t);
    auto apply = [&](const std::string& c, bool set, const char* label) {
        doc.edit(label, [&](Project& P) {
            Track* tr = P.track(id);
            if (!tr) return;
            tr->colorSet = set;
            tr->color = c;
        });
    };
    for (int i = 0; i < 14; ++i) {
        float rgb[3];
        hexToFloat(pal[i][0], rgb);
        ImGui::PushID(i);
        ImVec2 p0 = ImGui::GetCursorScreenPos();
        if (ImGui::InvisibleButton("sw", ImVec2(26 * s, 26 * s))) {
            apply(pal[i][0], true, "Couleur de la piste");
            ImGui::CloseCurrentPopup();
        }
        ImDrawList* pdl = ImGui::GetWindowDrawList();
        ImVec2 c(p0.x + 13 * s, p0.y + 13 * s);
        if (cur == pal[i][0]) pdl->AddCircle(c, 13 * s, col::accent, 0, 2 * s);
        pdl->AddCircleFilled(c, (ImGui::IsItemHovered() ? 11.5f : 10.5f) * s, hexColor(pal[i][0]));
        tooltip(pal[i][1]);
        ImGui::PopID();
        if (i % 7 != 6) ImGui::SameLine(0, 5 * s);
    }
    ImGui::Separator();
    if (ImGui::Selectable(ICON_BAN "  Aucune (gris neutre)")) apply(kNeutralTrack, true, "Aucune couleur");
    if (ImGui::Selectable(ICON_LOOP "  Couleur automatique")) apply("", false, "Couleur automatique");
    static float custom[3] = {0.55f, 0.15f, 0.25f};
    if (ImGui::IsWindowAppearing()) hexToFloat(cur, custom);
    ImGui::TextDisabled("Couleur personnalisée");
    ImGui::SetNextItemWidth(220 * s);
    ImGui::ColorPicker3("##custom", custom, ImGuiColorEditFlags_NoSidePreview | ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_PickerHueBar);
    if (skeuo::glossButton("applyc", ICON_CHECK "  Appliquer", true, ImVec2(220 * s, ImGui::GetFrameHeight()))) {
        apply(colorToHex(custom), true, "Couleur personnalisée");
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

// ======================================================================== Pistes (playlist)
void App::playlistPanel() {
    float s = theme().scale;
    Project& P = doc.P;
    Audio& au = audio();

    // barre du panneau
    if (ImGui::Button(ICON_PLUS "  Piste")) addTrack("grand", "Piano");
    tooltip("Nouvelle piste (instrument : piano)");
    ImGui::SameLine();
    if (ImGui::Button(ICON_DRUM "  Batteur")) mkDrummer();
    tooltip("Nouvelle piste Batteur : un batteur virtuel joue un motif réglable (style, intensité, remplissages)");
    ImGui::SameLine();
    if (iconButton("zo", ICON_ZOOM_OUT, "Dézoomer")) ed.zoom = std::max(6.f, ed.zoom / 1.25f);
    ImGui::SameLine();
    if (iconButton("zi", ICON_ZOOM_IN, "Zoomer")) ed.zoom = std::min(160.f, ed.zoom * 1.25f);
    ImGui::SameLine();
    if (iconButton("follow", ICON_TARGET, "Suivre la tête de lecture", ed.follow)) ed.follow = !ed.follow;
    ImGui::SameLine();
    if (iconButton("th-", ICON_CHEVRON_UP, "Pistes moins hautes")) ed.trackH = std::max(44.f, ed.trackH - 11);
    ImGui::SameLine();
    if (iconButton("th+", ICON_CHEVRON_DOWN, "Pistes plus hautes")) ed.trackH = std::min(132.f, ed.trackH + 11);
    ImGui::SameLine(0, 12 * s);
    {   // densité d'affichage : blocs (structure du morceau) ou notes (miniatures)
        static const char* views[] = {"Blocs", "Notes"};
        ImGui::SetNextItemWidth(120 * s);
        skeuo::segmented("plview", views, 2, &ed.plView);
        tooltip("Blocs : vue d'ensemble légère (motifs nommés, répétitions, liens) — double-clic pour déplier un bloc.\n"
                "Notes : miniatures des notes et formes d'onde.");
    }
    ImGui::SameLine(0, 8 * s);
    {   // ligne de volume sur les clips (Premiere Pro) : Maj+V
        const float bw = ImGui::CalcTextSize("Volume").x + 40 * s;
        if (skeuo::glossButton("clipkf", "    Volume", ed.clipKf, ImVec2(bw, 24 * s), false,
                               "Ligne de volume et keyframes sur les régions (Maj+V)\n"
                               "Ctrl+clic : ajouter une clé · glisser une clé : la déplacer · Alt+clic : la supprimer\n"
                               "glisser la ligne : monter ou descendre le passage entre deux clés"))
            ed.clipKf = !ed.clipKf;
        {   // losange de keyframe (jaune, comme la ligne de volume)
            ImVec2 c(ImGui::GetItemRectMin().x + 14 * s, (ImGui::GetItemRectMin().y + ImGui::GetItemRectMax().y) / 2);
            float r = 4.5f * s;
            ImVec2 d[4] = {ImVec2(c.x, c.y - r), ImVec2(c.x + r, c.y), ImVec2(c.x, c.y + r), ImVec2(c.x - r, c.y)};
            ImGui::GetWindowDrawList()->AddConvexPolyFilled(d, 4, IM_COL32(255, 214, 64, 235));
        }
        if (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && !ImGui::GetIO().WantTextInput && ImGui::GetIO().KeyShift &&
            !ImGui::GetIO().KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_V, false))
            ed.clipKf = !ed.clipKf;
    }
    panels.headerButtons(P_Playlist);

    const float headW = 252 * s, rowH = std::round(ed.trackH * s), rulerH = 30 * s, laneH = 64 * s;
    bool anySolo = false;
    for (auto& t : P.tracks) anySolo = anySolo || t.solo;
    auto audible = [&](const Track& t) { return !t.mute && (!anySolo || t.solo); };
    // hauteur de chaque piste : la ligne des régions + le couloir d'automation s'il est ouvert
    std::vector<float> ty(P.tracks.size() + 1, 0.f);
    for (size_t i = 0; i < P.tracks.size(); ++i) {
        auto it = autoLanes_.find(P.tracks[i].id);
        ty[i + 1] = ty[i] + rowH + (it != autoLanes_.end() ? laneH * float(it->second.size()) : 0);
    }
    const float ppb = ed.zoom * s;
    const double bb = P.barBeats();
    const double totalBeats = std::max(P.endBeat() + bb * 16, bb * 32);
    ImVec2 avail = ImGui::GetContentRegionAvail();
    static float scrollY = 0;
    ImDrawList* dl;

    // ---- en-têtes de piste (colonne de gauche, défilement vertical synchronisé)
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 0));
    ImGui::BeginChild("##heads", ImVec2(headW, avail.y), ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleVar();
    ImGui::SetScrollY(scrollY);
    dl = ImGui::GetWindowDrawList();
    {
        ImVec2 o = ImGui::GetCursorScreenPos();
        std::string toDelete, toDup;
        for (size_t i = 0; i < P.tracks.size(); ++i) {
            Track& t = P.tracks[i];
            ImGui::PushID(t.id.c_str());
            ImVec2 a(o.x, o.y + rulerH + ty[i]), b(o.x + headW, a.y + rowH);
            bool sel = doc.selTrack == t.id;
            ImU32 tc = trackColor(t);
            // en-tête de piste façon Logic Pro : verre dégradé, teinte de la piste si choisie, reflet en haut
            const bool on = audible(t);
            gradientRect(dl, a, b, sel ? mixColor(col::rgb(56, 56, 60), tc, 0.26f) : col::rgb(44, 44, 47), sel ? mixColor(col::rgb(36, 36, 39), tc, 0.16f) : col::rgb(33, 33, 35));
            dl->AddLine(ImVec2(a.x, a.y), ImVec2(b.x, a.y), IM_COL32(255, 255, 255, sel ? 40 : 18));
            dl->AddLine(ImVec2(a.x, b.y - 1), ImVec2(b.x, b.y - 1), col::rgb(0, 0, 0, 140));
            dl->AddRectFilled(a, ImVec2(a.x + 4 * s, b.y), on ? tc : mixColor(tc, col::rgb(60, 60, 64), 0.7f));   // barre de couleur
            {   // numéro de piste (colonne façon Logic Pro)
                char num[16];
                std::snprintf(num, sizeof num, "%d", int(i) + 1);
                ImFont* nf = theme().f.small;
                ImVec2 ns = nf->CalcTextSizeA(nf->FontSize, FLT_MAX, 0, num);
                dl->AddText(nf, nf->FontSize, ImVec2(std::round(a.x + 4 * s + (20 * s - ns.x) / 2), std::round(a.y + 8 * s)), sel ? col::ink : col::ink3, num);
            }
            // barre de couleur cliquable (à gauche), puis zone cliquable (sélection, menu contextuel)
            ImGui::SetCursorScreenPos(a);
            if (ImGui::InvisibleButton("cbar", ImVec2(8 * s, rowH))) openTrackColor(t.id);
            tooltip("Couleur de la piste (cliquer pour changer)");
            ImGui::SetCursorScreenPos(ImVec2(a.x + 8 * s, a.y));
            ImGui::SetNextItemAllowOverlap();   // les boutons M / S / R, le volume et le pan posés dessus reçoivent leurs clics
            ImGui::InvisibleButton("hd", ImVec2(headW - 8 * s, rowH));
            if (ImGui::IsItemClicked(ImGuiMouseButton_Left)) doc.selTrack = t.id;
            if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
                ed.renameTrack = t.id;
                std::snprintf(ed.renameBuf, sizeof ed.renameBuf, "%s", t.name.c_str());
            }
            if (ImGui::BeginPopupContextItem("tmenu")) {
                doc.selTrack = t.id;
                if (ImGui::MenuItem("Couleur de la piste…")) openTrackColor(t.id);
                if (ImGui::MenuItem("Renommer")) {
                    ed.renameTrack = t.id;
                    std::snprintf(ed.renameBuf, sizeof ed.renameBuf, "%s", t.name.c_str());
                }
                if (ImGui::MenuItem("Dupliquer la piste")) toDup = t.id;
                if (hasRegionClip_ && ImGui::MenuItem("Coller la région (tête de lecture)", "Ctrl+V")) pasteRegion();
                if (ImGui::MenuItem("Couloirs d'automation (keyframes)", "U", autoLanes_.count(t.id) > 0)) {
                    toggleAutoLanes(t.id);
                }
                if (ImGui::MenuItem("Panneau Automation")) panels.show(P_Automation);
                if (ImGui::MenuItem("Réglages (Smart Controls)")) panels.show(P_Smart);
                if (ImGui::BeginMenu("Douceur de l'attaque")) {
                    const float cur = t.extra.contains("soft") && t.extra["soft"].is_number() ? t.extra["soft"].get<float>() : 0.f;
                    static const struct { const char* n; float v; } kSoft[] = {
                        {"Attaque d'origine", 0}, {"Légère (25 ms)", 0.17f}, {"Douce (80 ms)", 0.3f}, {"Très douce (200 ms)", 0.47f},
                        {"Nappe (500 ms)", 0.745f}, {"Crescendo (900 ms)", 1.f}};
                    for (auto& o : kSoft)
                        if (ImGui::MenuItem(o.n, nullptr, std::fabs(cur - o.v) < 0.02f)) {
                            std::string id = t.id;
                            float v = o.v;
                            doc.edit("Douceur de l'attaque", [id, v](Project& Q) {
                                if (Track* q = Q.track(id)) {
                                    if (v <= 0) q->extra.erase("soft");
                                    else q->extra["soft"] = v;
                                }
                            });
                        }
                    ImGui::EndMenu();
                }
                if (legato::isVoice(t.inst)) {   // chœurs : notes liées par des glissements doux
                    const bool lg = !(t.extra.contains("legato") && t.extra["legato"].is_boolean() && !t.extra["legato"].get<bool>());
                    if (ImGui::MenuItem("Legato chanté (glissements doux)", nullptr, lg)) {
                        std::string id = t.id;
                        doc.edit("Legato chanté", [id, lg](Project& Q) {
                            if (Track* q = Q.track(id)) {
                                if (lg) q->extra["legato"] = false;
                                else q->extra.erase("legato");
                            }
                        });
                    }
                    tooltip("Les voix lient leurs notes comme des chanteurs : petit portamento en S et fondu enchaîné, au lieu d'attaques brutales");
                }
                if (pedal::hasPedals(t.inst) && ImGui::BeginMenu("Pédales du piano")) {
                    const json pd = t.extra.contains("pedal") && t.extra["pedal"].is_object() ? t.extra["pedal"] : json::object();
                    const int sus = std::clamp(pd.value("sus", 0), 0, 3);
                    const bool soft = pd.value("soft", false);
                    std::string id = t.id;
                    auto setPed = [&](const char* label, int nsus, bool nsoft) {
                        doc.edit(label, [id, nsus, nsoft](Project& Q) {
                            if (Track* q = Q.track(id)) {
                                if (nsus == 0 && !nsoft) q->extra.erase("pedal");
                                else q->extra["pedal"] = {{"sus", nsus}, {"soft", nsoft}};
                            }
                        });
                    };
                    for (int k = 0; k < 4; ++k)
                        if (ImGui::MenuItem(pedal::kSustainNames[k], nullptr, sus == k)) setPed("Pédale de sustain", k, soft);
                    ImGui::Separator();
                    if (ImGui::MenuItem("Una corda (pédale douce)", nullptr, soft)) setPed("Una corda", sus, !soft);
                    ImGui::EndMenu();
                }
                trackMidiMenu(*this, t.id);
                ImGui::Separator();
                if (ImGui::MenuItem("Supprimer la piste")) toDelete = t.id;
                ImGui::EndPopup();
            }
            // icône (carré de la couleur de la piste) + nom
            float x = a.x + 26 * s, y = a.y + 8 * s;
            {
                float is = 30 * s;
                art::tile(dl, t.inst, ImVec2(x, y), is, tc, 7 * s, t.kind == "audio");   // illustration de l'instrument
                if (!on) dl->AddRectFilled(ImVec2(x, y), ImVec2(x + is, y + is), col::rgb(30, 30, 32, 150), 7 * s);
            }
            float nx = x + 38 * s;
            if (ed.renameTrack == t.id) {
                ImGui::SetCursorScreenPos(ImVec2(nx, y + 2 * s));
                ImGui::SetNextItemWidth(headW - (nx - a.x) - 8 * s);
                ImGui::SetKeyboardFocusHere();
                if (ImGui::InputText("##rn", ed.renameBuf, sizeof ed.renameBuf, ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll) ||
                    ImGui::IsItemDeactivated()) {
                    std::string nn = ed.renameBuf, tid = t.id;
                    if (!nn.empty() && nn != t.name) doc.edit("Renommer la piste", [&](Project& Q) { if (Track* tr = Q.track(tid)) tr->name = nn; });
                    ed.renameTrack.clear();
                }
            } else {
                ImFont* bf = theme().f.bold;
                ImFont* sf = theme().f.small;
                const float nameW = b.x - 118 * s - nx;
                const bool sub = rowH >= 56 * s;   // ligne de l'instrument sous le nom
                const float ny = sub ? y - 1 * s : std::round(y + (30 * s - bf->FontSize) / 2);
                dl->AddText(bf, bf->FontSize, ImVec2(nx, std::round(ny)), on ? col::ink : col::ink3, ellipsize(bf, t.name, nameW).c_str());
                if (sub) {
                    const Instrument* in = catalog().inst(t.inst);
                    std::string iname = t.kind == "audio" ? std::string("Audio") : in ? in->name : t.inst;
                    dl->AddText(sf, sf->FontSize, ImVec2(nx, std::round(ny + bf->FontSize + 1 * s)), col::ink3, ellipsize(sf, iname, nameW).c_str());
                }
                int mch = 0;
                if (trackMidiInfo(*this, t.id, &mch)) {   // piste jouée par l'instrument externe
                    char mb[24];
                    std::snprintf(mb, sizeof mb, "MIDI %d", mch + 1);
                    ImFont* tf = theme().f.tiny;
                    ImVec2 ts = tf->CalcTextSizeA(tf->FontSize, FLT_MAX, 0, mb);
                    ImVec2 q(nx, y + 30 * s + 3 * s);
                    bool live = midiOut().port.isOpen();
                    dl->AddRectFilled(q, ImVec2(q.x + ts.x + 8 * s, q.y + ts.y + 2 * s), live ? col::rgb(10, 132, 255, 220) : col::rgb(120, 120, 128, 160), 3 * s);
                    dl->AddText(tf, tf->FontSize, ImVec2(q.x + 4 * s, q.y + 1 * s), IM_COL32_WHITE, mb);
                }
            }
            // boutons M S ● (à droite du nom, comme en 1.6)
            ImGui::PushFont(theme().f.small);
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(4 * s, 1 * s));
            ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4 * s);
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(3 * s, 0));
            ImGui::SetCursorScreenPos(ImVec2(b.x - 118 * s, y - 1 * s));
            auto tbtn = [&](const char* label, bool on, const char* tip, ImU32 onCol) {
                // façon Logic Pro : boutons pleins colorés quand ils sont actifs (M bleu, S jaune, R rouge)
                ImGui::PushStyleColor(ImGuiCol_Button, ImGui::ColorConvertU32ToFloat4(on ? onCol : col::rgb(255, 255, 255, 14)));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImGui::ColorConvertU32ToFloat4(on ? mixColor(onCol, IM_COL32_WHITE, 0.15f) : col::rgb(255, 255, 255, 34)));
                ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(on ? (onCol == col::rec ? IM_COL32_WHITE : col::rgb(20, 20, 22)) : col::ink2));
                bool r = ImGui::Button(label, ImVec2(19 * s, 16 * s));
                ImGui::PopStyleColor(3);
                ImGui::GetWindowDrawList()->AddRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), on ? col::rgb(0, 0, 0, 60) : col::rgb(255, 255, 255, 30), 4 * s);
                tooltip(tip);
                ImGui::SameLine();
                return r;
            };
            std::string tid = t.id;
            if (tbtn("M", t.mute, "Muet", col::rgb(64, 156, 255))) doc.edit("Muet", [&](Project& Q) { if (Track* tr = Q.track(tid)) tr->mute = !tr->mute; });
            if (tbtn("S", t.solo, "Solo", col::rgb(255, 204, 0))) doc.edit("Solo", [&](Project& Q) { if (Track* tr = Q.track(tid)) tr->solo = !tr->solo; });
            if (tbtn("R", t.arm, "Armer pour l'enregistrement", col::rec)) doc.edit("Armer", [&](Project& Q) { if (Track* tr = Q.track(tid)) tr->arm = !tr->arm; });
            if (tbtn(ICON_ACTIVITY, autoLanes_.count(tid) > 0, "Automation (U) : keyframes et courbes de Bézier du moteur sonore de la piste", col::accent)) {
                toggleAutoLanes(tid);
            }
            fxpresets::fxButton(*this, tid, 19 * s);   // effets de la piste : doser, couper, retirer
            ImGui::PopStyleVar(3);
            ImGui::PopFont();
            // volume (curseur fin)
            {
                float vx = x, vy = b.y - 13 * s, vw = headW - (x - a.x) - 52 * s;
                ImGui::SetCursorScreenPos(ImVec2(vx, vy - 5 * s));
                ImGui::InvisibleButton("vol", ImVec2(vw, 11 * s));
                if (ImGui::IsItemActive()) {
                    float v = std::clamp((ImGui::GetIO().MousePos.x - vx) / vw, 0.f, 1.f);
                    doc.editCoalesced("vol" + t.id, [&](Project& Q) { if (Track* tr = Q.track(tid)) tr->vol = v; });
                }
                if (ImGui::IsItemDeactivated()) doc.endCoalesce();
                if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
                    doc.edit("Volume", [&](Project& Q) { if (Track* tr = Q.track(tid)) tr->vol = 0.78f; });
                tooltip("Volume (double-clic : valeur par défaut)");
                float vv = P.track(tid) ? P.track(tid)->vol : t.vol;
                dl->AddRectFilled(ImVec2(vx, vy - 1.5f * s), ImVec2(vx + vw, vy + 1.5f * s), col::rgb(0, 0, 0, 110), 2 * s);
                dl->AddRectFilled(ImVec2(vx, vy - 1.5f * s), ImVec2(vx + vw * vv, vy + 1.5f * s), on ? col::accent : col::neutral, 2 * s);
                dl->AddCircleFilled(ImVec2(vx + vw * vv, vy + 1 * s), 6.5f * s, IM_COL32(0, 0, 0, 80));
                gradientRect(dl, ImVec2(vx + vw * vv - 6 * s, vy - 6 * s), ImVec2(vx + vw * vv + 6 * s, vy + 6 * s), col::rgb(250, 250, 252), col::rgb(200, 200, 206), 6 * s);
                // panoramique : petit bouton rotatif (glisser verticalement, double-clic : centre)
                ImVec2 kc(b.x - 34 * s, vy);
                float kr = 8 * s;
                ImGui::SetCursorScreenPos(ImVec2(kc.x - kr - 2 * s, kc.y - kr - 2 * s));
                ImGui::InvisibleButton("pan", ImVec2(2 * kr + 4 * s, 2 * kr + 4 * s));
                float pv = P.track(tid) ? P.track(tid)->pan : t.pan;
                if (ImGui::IsItemActive() && ImGui::GetIO().MouseDelta.y != 0) {
                    float np = std::clamp(pv - ImGui::GetIO().MouseDelta.y / (80 * s), -1.f, 1.f);
                    doc.editCoalesced("pan" + t.id, [&](Project& Q) { if (Track* tr = Q.track(tid)) tr->pan = np; });
                }
                if (ImGui::IsItemDeactivated()) doc.endCoalesce();
                if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
                    doc.edit("Panoramique", [&](Project& Q) { if (Track* tr = Q.track(tid)) tr->pan = 0; });
                {
                    char pt[48];
                    if (std::fabs(pv) < 0.01f) std::snprintf(pt, sizeof pt, "Panoramique : centre");
                    else std::snprintf(pt, sizeof pt, "Panoramique : %d %s", int(std::lround(std::fabs(pv) * 100)), pv < 0 ? "G" : "D");
                    tooltip(pt);
                }
                gradientRect(dl, ImVec2(kc.x - kr, kc.y - kr), ImVec2(kc.x + kr, kc.y + kr), col::rgb(78, 78, 84), col::rgb(44, 44, 48), kr);
                dl->AddCircle(kc, kr, col::rgb(0, 0, 0, 120), 0, 1.f);
                const float pi = 3.14159265f, a0 = -pi / 2, an = a0 + pv * pi * 0.75f;
                dl->PathArcTo(kc, kr + 2.5f * s, std::min(a0, an), std::max(a0, an), 12);
                dl->PathStroke(on ? col::accent : col::neutral, 0, 2 * s);
                dl->AddLine(kc, ImVec2(kc.x + std::cos(an) * (kr - 2 * s), kc.y + std::sin(an) * (kr - 2 * s)), IM_COL32_WHITE, 1.6f * s);
                // vumètre de la piste (bord droit)
                float lv = std::clamp(au.trackLevel(int(i)), 0.f, 1.f);
                float mx = b.x - 9 * s, my0 = a.y + 6 * s, my1 = b.y - 6 * s;
                dl->AddRectFilled(ImVec2(mx, my0), ImVec2(mx + 4 * s, my1), col::rgb(0, 0, 0, 120), 2 * s);
                if (lv > 0.001f) {
                    float db = std::clamp((20 * std::log10(lv) + 48) / 48, 0.f, 1.f);
                    float top = my1 - (my1 - my0) * db;
                    ImU32 mc = db > 0.92f ? col::rec : db > 0.75f ? col::rgb(255, 204, 0) : col::green;
                    dl->AddRectFilledMultiColor(ImVec2(mx, top), ImVec2(mx + 4 * s, my1), mc, mc, col::green, col::green);
                }
            }
            fxpresets::dropTarget(*this, t.id, a, b);   // préréglage d'effet glissé depuis la bibliothèque
            for (size_t k = 0; autoLanes_.count(t.id) && k < autoLanes_[t.id].size(); ++k)   // (un couloir peut se fermer ici)
                    autoLaneHeader(t.id, k, ImVec2(a.x, b.y + laneH * float(k)), ImVec2(b.x, b.y + laneH * float(k + 1)));
            ImGui::PopID();
        }
        ImGui::SetCursorScreenPos(ImVec2(o.x, o.y + rulerH + ty.back()));
        ImGui::Dummy(ImVec2(headW, rowH * 3));
        if (!toDup.empty()) {
            std::string nid = newId('t');
            doc.edit("Dupliquer la piste", [&](Project& Q) {
                for (size_t k = 0; k < Q.tracks.size(); ++k)
                    if (Q.tracks[k].id == toDup) {
                        Track c = Q.tracks[k];
                        c.id = nid;
                        c.name += " copie";
                        for (auto& r : c.regions) r.id = newId('r');
                        Q.tracks.insert(Q.tracks.begin() + long(k) + 1, c);
                        break;
                    }
            });
            doc.selTrack = nid;
        }
        if (!toDelete.empty()) {
            doc.edit("Supprimer la piste", [&](Project& Q) {
                Q.tracks.erase(std::remove_if(Q.tracks.begin(), Q.tracks.end(), [&](auto& x) { return x.id == toDelete; }), Q.tracks.end());
            });
            if (doc.selTrack == toDelete) doc.selTrack = P.tracks.empty() ? "" : P.tracks.front().id;
        }
    }
    ImGui::EndChild();
    ImGui::SameLine(0, 0);

    // ---- pistes (régions)
    ImGui::SetNextWindowContentSize(ImVec2(float(totalBeats) * ppb, rulerH + ty.back() + rowH * 3));
    ImGui::BeginChild("##lanes", ImVec2(0, avail.y), ImGuiChildFlags_None,
                      ImGuiWindowFlags_HorizontalScrollbar | (ImGui::GetIO().KeyCtrl ? ImGuiWindowFlags_NoScrollWithMouse : 0));
    scrollY = ImGui::GetScrollY();
    dl = ImGui::GetWindowDrawList();
    ImVec2 wp = ImGui::GetWindowPos(), ws = ImGui::GetWindowSize();
    ImVec2 o(wp.x - ImGui::GetScrollX(), wp.y - ImGui::GetScrollY());   // origine du contenu
    float viewX0 = ImGui::GetScrollX(), viewX1 = viewX0 + ws.x;
    // fond des pistes + grille
    for (size_t i = 0; i < P.tracks.size(); ++i) {
        float y0 = o.y + rulerH + ty[i];
        dl->AddRectFilled(ImVec2(wp.x, y0), ImVec2(wp.x + ws.x, y0 + rowH), doc.selTrack == P.tracks[i].id ? col::rgb(45, 45, 48) : col::rgb(36, 36, 38));
        dl->AddLine(ImVec2(wp.x, y0 + rowH - 1), ImVec2(wp.x + ws.x, y0 + rowH - 1), col::rgb(0, 0, 0, 130));
    }
    // mesures alternées (FL Studio / Logic Pro) puis grille : mesures, temps, doubles croches selon le zoom
    for (double b = snapDown(viewX0 / ppb, bb); b * ppb < viewX1; b += bb)
        if (int(std::lround(b / bb)) % 2 == 1)
            dl->AddRectFilled(ImVec2(o.x + float(b) * ppb, wp.y + rulerH), ImVec2(o.x + float(b + bb) * ppb, wp.y + ws.y), col::rgb(255, 255, 255, 7));
    const double gstep = ppb >= 64 * s ? 0.25 : 1;
    for (double b = snapDown(viewX0 / ppb, gstep); b * ppb < viewX1; b += gstep) {
        bool barLine = std::fmod(b + 1e-9, bb) < 1e-6;
        bool beat = std::fabs(b - std::round(b)) < 1e-6;
        if (!barLine && ppb < 10 * s) continue;
        float x = std::round(o.x + float(b) * ppb);
        dl->AddLine(ImVec2(x, wp.y + rulerH), ImVec2(x, wp.y + ws.y),
                    barLine ? col::rgb(255, 255, 255, 30) : beat ? col::rgb(255, 255, 255, 11) : col::rgb(255, 255, 255, 5));
    }
    // régions
    struct Hit { int track = -1; std::string rid; bool edge = false; };
    ImVec2 mp = ImGui::GetIO().MousePos;
    Hit hit;
    bool clipGrab = false;   // la ligne de volume d'un clip a pris le clic
    for (size_t i = 0; i < P.tracks.size(); ++i) {
        Track& t = P.tracks[i];
        float y0 = o.y + rulerH + ty[i] + 3 * s, y1 = y0 + rowH - 6 * s;
        fxpresets::dropTarget(*this, t.id, ImVec2(wp.x, y0 - 3 * s), ImVec2(wp.x + ws.x, y1 + 3 * s));   // effet glissé sur le couloir
        for (auto& r : t.regions) {
            float x0 = o.x + float(r.s) * ppb, x1 = o.x + float(r.s + r.len) * ppb;
            if (x1 < wp.x || x0 > wp.x + ws.x) continue;
            bool sel = doc.isSel(r.id);
            {   // région façon Logic Pro : corps teinté translucide (verre), bandeau de titre plein, reflet en haut
                ImU32 fc = regionFill(t, sel);
                if (!audible(t)) fc = mixColor(fc, col::rgb(90, 90, 96), 0.75f);   // piste muette : région grisée
                float rr = 5 * s, hb = std::min(theme().f.small->FontSize + 4 * s, (y1 - y0) * 0.4f);
                ImU32 body = (fc & 0x00FFFFFF) | (ImU32(sel ? 205 : 165) << 24);
                dl->AddRectFilled(ImVec2(x0 + 1, y0), ImVec2(x1 - 1, y1), body, rr);
                gradientRect(dl, ImVec2(x0 + 1, y0), ImVec2(x1 - 1, y0 + hb), mixColor(fc, IM_COL32_WHITE, 0.22f), fc, std::min(rr, (x1 - x0) / 2 - 1));
                dl->AddRectFilled(ImVec2(x0 + 1, y0 + hb - rr), ImVec2(x1 - 1, y0 + hb), fc);   // bas du bandeau à angle droit
                dl->AddLine(ImVec2(x0 + rr, y0 + 1), ImVec2(x1 - rr, y0 + 1), IM_COL32(255, 255, 255, 90));
                dl->AddLine(ImVec2(x0 + 1, y0 + hb), ImVec2(x1 - 1, y0 + hb), IM_COL32(0, 0, 0, 60));
                dl->AddRect(ImVec2(x0 + 1, y0), ImVec2(x1 - 1, y1), sel ? IM_COL32_WHITE : col::rgb(0, 0, 0, 90), rr, 0, sel ? 2.f : 1.f);
            }
            if (ed.plView == 0) montage_ui::regionBlock(*this, dl, t, r, ImVec2(x0, y0), ImVec2(x1, y1));   // vue Blocs
            // prise audio : forme d'onde
            if (ed.plView == 1 && r.extra.contains("wav") && r.extra["wav"].is_string()) {
                if (auto pcm = Audio::clip(r.extra["wav"].get<std::string>())) {
                    float mid = (y0 + 14 * s + y1) / 2, hh = (y1 - y0 - 18 * s) / 2;
                    double spb = 60.0 / P.bpm * Audio::kRate;   // échantillons par noire
                    ImGui::PushClipRect(ImVec2(std::max(x0, wp.x), y0 + 12 * s), ImVec2(std::min(x1, wp.x + ws.x), y1), true);
                    for (float xx = std::max(x0, wp.x); xx < std::min(x1, wp.x + ws.x); xx += 1) {
                        size_t a0 = size_t((xx - x0) / ppb * spb), a1 = size_t((xx + 1 - x0) / ppb * spb);
                        float pk = 0;
                        for (size_t k = a0; k < a1 && k < pcm->size(); k += 8) pk = std::max(pk, std::fabs((*pcm)[k]));
                        if (pk > 0) dl->AddLine(ImVec2(xx, mid - pk * hh), ImVec2(xx, mid + pk * hh), IM_COL32(255, 255, 255, 220));
                    }
                    ImGui::PopClipRect();
                }
            }
            // contenu miniature
            const std::vector<Note> rnotes = ed.plView == 1 ? regionNotes(P, r) : std::vector<Note>{};
            if (!rnotes.empty()) {
                int lo = 127, hi = 0;
                for (auto& n : rnotes) { lo = std::min(lo, n.m); hi = std::max(hi, n.m); }
                float range = float(std::max(hi - lo, 6));
                double inner = r.loop && r.ll > 0.01 ? r.ll : r.len;
                ImGui::PushClipRect(ImVec2(x0 + 2, y0 + 14 * s), ImVec2(x1 - 2, y1 - 2), true);
                for (double off = 0; off < r.len - 1e-9; off += inner) {
                    for (auto& n : rnotes) {
                        if (n.t >= inner || off + n.t >= r.len) continue;
                        float nx0 = o.x + float(r.s + off + n.t) * ppb, nx1 = std::max(nx0 + 2, o.x + float(r.s + off + n.t + n.d) * ppb - 1);
                        float ny = y1 - 4 * s - (float(n.m - lo) / range) * (y1 - y0 - 20 * s);
                        dl->AddRectFilled(ImVec2(nx0, ny - 1), ImVec2(nx1, ny + 1), mixColor(trackColor(t), IM_COL32_WHITE, 0.78f), 1.f);
                    }
                    if (!r.loop) break;
                    if (off > 0) dl->AddLine(ImVec2(o.x + float(r.s + off) * ppb, y0 + 14 * s), ImVec2(o.x + float(r.s + off) * ppb, y1), col::rgb(255, 255, 255, 50));
                }
                ImGui::PopClipRect();
            }
            ImGui::PushClipRect(ImVec2(x0, y0), ImVec2(x1 - 4, y1), true);
            {
                ImFont* bf = theme().f.small;
                std::string nm = r.name.empty() ? (isDrummer(r) ? std::string("Batteur") : t.name) : r.name;
                if (isDrummer(r)) nm = std::string(ICON_DRUM " ") + nm;
                dl->AddText(bf, bf->FontSize, ImVec2(std::round(x0 + 6 * s), std::round(y0 + 1 * s)), IM_COL32_WHITE,
                            ellipsize(bf, nm, std::max(8 * s, x1 - x0 - 12 * s)).c_str());
            }
            montage_ui::regionBadges(*this, dl, r, ImVec2(x0, y0), ImVec2(std::min(x1, wp.x + ws.x - 8 * s), y1));   // motif lié, hauteur du clip
            // courbes et keyframes sur le clip ; un clic sur une courbe l'édite sur place (clics After Effects)
            const bool curveGrab = clipCurvesOverlay(*this, t, r, ImVec2(x0 + 1, y0 + theme().f.small->FontSize + 4 * s), ImVec2(x1 - 1, y1), o.x, ppb);
            clipGrab = curveGrab || clipGrab;
            if (ed.clipKf && !curveGrab)
                clipGrab = clipVolumeOverlay(*this, t, r, ImVec2(x0 + 1, y0 + theme().f.small->FontSize + 4 * s), ImVec2(x1 - 1, y1), o.x, ppb) || clipGrab;
            ImGui::PopClipRect();
            if (mp.x >= x0 && mp.x <= x1 && mp.y >= y0 && mp.y <= y1) {
                hit.track = int(i);
                hit.rid = r.id;
                hit.edge = mp.x > x1 - 7 * s;
            }
        }
    }
    // couloirs d'automation (avant la zone d'interaction : ils reçoivent la souris en priorité)
    for (size_t i = 0; i < P.tracks.size(); ++i)
        if (auto al = autoLanes_.find(P.tracks[i].id); al != autoLanes_.end())
            for (size_t k = 0; k < al->second.size(); ++k) {
                float ly = o.y + rulerH + ty[i] + rowH + laneH * float(k);
                autoLaneCurve(P.tracks[i].id, k, ImVec2(o.x, ly), ImVec2(o.x + std::max(float(totalBeats) * ppb, ws.x), ly + laneH), o.x, ppb);
            }
    // zone d'interaction
    ImGui::SetCursorScreenPos(ImVec2(o.x, o.y));
    ImGui::InvisibleButton("##lanesbtn", ImVec2(std::max(1.f, float(totalBeats) * ppb), std::max(1.f, rulerH + ty.back() + rowH * 3)),
                           ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
    bool hovered = ImGui::IsItemHovered();
    double mBeat = (mp.x - o.x) / ppb;
    int mTrack = int(P.tracks.size());
    bool mInLane = false;
    {
        float rel = mp.y - o.y - rulerH;
        if (rel < 0) mTrack = -1;
        for (size_t i = 0; i < P.tracks.size(); ++i)
            if (rel >= ty[i] && rel < ty[i + 1]) { mTrack = int(i); mInLane = rel - ty[i] >= rowH; break; }
    }
    bool inRuler = mp.y < wp.y + rulerH;
    if (ImGui::IsWindowHovered() && ImGui::GetIO().KeyCtrl && ImGui::GetIO().MouseWheel != 0) {   // Ctrl + molette : zoom
        float nz = std::clamp(ed.zoom * std::pow(1.18f, ImGui::GetIO().MouseWheel), 6.f, 160.f);
        double beatAtMouse = (mp.x - o.x) / ppb;
        ed.zoom = nz;
        ImGui::SetScrollX(std::max(0.f, float(beatAtMouse) * nz * s - (mp.x - wp.x)));
    }
    // Souris façon After Effects / Premiere sur les calques (régions) :
    //   clic = sélectionner (un calque déjà sélectionné garde la sélection pour la déplacer en bloc),
    //   Ctrl+clic = ajouter / retirer, Maj+clic = ajouter, glisser dans le vide = rectangle de sélection
    //   (Ctrl / Maj : ajoute au lieu de remplacer), glisser = déplacer tous les calques sélectionnés.
    static struct { int type = 0; std::string rid; double grab = 0, s0 = 0, len0 = 0; int t0 = 0; } drag;
    struct Orig { std::string rid; double s; int t; };
    static std::vector<Orig> dragOrig;
    static double pendSeek = -1;   // nouvelle position de lecture, appliquée au relâchement
    static ImVec2 marq0;
    static std::set<std::string> marqBase;
    const bool kCtrl = ImGui::GetIO().KeyCtrl || ImGui::GetIO().KeySuper, kShift = ImGui::GetIO().KeyShift;
    if (clipGrab || clipVolumeBusy()) drag.type = 0;
    if (ImGui::IsItemActivated() && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !clipGrab && !clipVolumeBusy()) {
        drag.type = 0;
        if (inRuler) {
            drag.type = 4;
        } else if (!hit.rid.empty()) {
            Track* owner;
            Region* r = P.region(hit.rid, &owner);
            doc.selTrack = owner->id;
            ed.prSel.clear();
            if (kCtrl && doc.isSel(hit.rid) && !hit.edge) {   // Ctrl+clic sur un calque sélectionné : le retirer
                auto cur = doc.selection();
                doc.selRegions.clear();
                for (auto& x : cur)
                    if (x != hit.rid) doc.selRegions.insert(x);
                doc.selRegion = doc.selRegions.empty() ? std::string() : *doc.selRegions.begin();
            } else {
                if (kCtrl || kShift) {
                    for (auto& x : doc.selection()) doc.selRegions.insert(x);
                    doc.selRegions.insert(hit.rid);
                } else if (!doc.isSel(hit.rid)) {
                    doc.selRegions.clear();
                }
                doc.selRegion = hit.rid;   // calque actif (éditeurs, inspecteur)
                drag = {hit.edge ? 2 : 1, hit.rid, mBeat, r->s, r->len, hit.track};
                dragOrig.clear();
                for (auto& x : doc.selection()) {
                    Track* ow = nullptr;
                    if (Region* rr = P.region(x, &ow)) dragOrig.push_back({x, rr->s, int(ow - P.tracks.data())});
                }
            }
        } else {
            if (!kCtrl && !kShift) {
                doc.selRegion.clear();
                doc.selRegions.clear();
            }
            if (mTrack >= 0 && mTrack < int(P.tracks.size())) doc.selTrack = P.tracks[size_t(mTrack)].id;
            if (!mInLane) {   // rectangle de sélection
                drag.type = 5;
                marq0 = mp;
                marqBase.clear();
                for (auto& x : doc.selection()) marqBase.insert(x);
            }
        }
    }
    if (drag.type == 5 && ImGui::IsItemActive()) {
        ImVec2 a(std::min(marq0.x, mp.x), std::min(marq0.y, mp.y)), b(std::max(marq0.x, mp.x), std::max(marq0.y, mp.y));
        if (b.x - a.x > 3 || b.y - a.y > 3) {
            std::set<std::string> sel = marqBase;
            for (size_t i = 0; i < P.tracks.size(); ++i) {
                float y0 = o.y + rulerH + ty[i] + 3 * s, y1 = y0 + rowH - 6 * s;
                if (y1 < a.y || y0 > b.y) continue;
                for (auto& r : P.tracks[i].regions) {
                    float x0 = o.x + float(r.s) * ppb, x1 = o.x + float(r.s + r.len) * ppb;
                    if (x1 >= a.x && x0 <= b.x) sel.insert(r.id);
                }
            }
            doc.selRegions = sel;
            if (!sel.count(doc.selRegion)) doc.selRegion = sel.empty() ? std::string() : *sel.begin();
            ImDrawList* fg = ImGui::GetWindowDrawList();
            fg->AddRectFilled(a, b, col::rgb(120, 170, 255, 40));
            fg->AddRect(a, b, col::rgb(150, 190, 255, 200), 0, 0, 1.f);
        }
    }
    if (ImGui::IsItemActive() && ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
        if (drag.type == 4) {   // tête de lecture : aimantée aux marqueurs
            // l'écran suit la tête quand on la pousse contre un bord
            const float edge = 36 * s;
            if (mp.x > wp.x + ws.x - edge) ImGui::SetScrollX(ImGui::GetScrollX() + std::min(40.f * s, (mp.x - (wp.x + ws.x - edge)) * 0.5f + 3 * s));
            else if (mp.x < wp.x + edge && ImGui::GetScrollX() > 0)
                ImGui::SetScrollX(std::max(0.f, ImGui::GetScrollX() - std::min(40.f * s, (wp.x + edge - mp.x) * 0.5f + 3 * s)));
            double nb = montage_ui::magnet(*this, std::max(0.0, snapDown(mBeat, 0.25)), ppb);
            if (au.playing()) {
                // en lecture : la musique continue sans hoquet pendant le glisser ; on repart du nouvel endroit au relâchement
                // (les notes tenues à cet endroit sont reprises, elles ne s'éteignent pas)
                pendSeek = nb;
            } else {
                // à l'arrêt : déplacement silencieux ; Alt = balayage audible des notes traversées
                double prev = au.position();
                au.seek(nb);
                if (ImGui::GetIO().KeyAlt) montage_ui::scrub(*this, prev, nb);
            }
        }
        else if (drag.type == 1 || drag.type == 2) {
            double g = ImGui::GetIO().KeyAlt ? 0.25 : 1.0;  // Alt : placement fin
            std::string rid = drag.rid;
            if (drag.type == 1 && dragOrig.size() > 1) {   // plusieurs calques : même décalage pour tous
                double d = std::round((mBeat - drag.grab) / g) * g;
                double minS = 1e18;
                int minT = 1 << 20, maxT = -1;
                for (auto& oo : dragOrig) { minS = std::min(minS, oo.s); minT = std::min(minT, oo.t); maxT = std::max(maxT, oo.t); }
                d = std::max(d, -minS);
                int dt = std::clamp(mTrack - drag.t0, -minT, int(P.tracks.size()) - 1 - maxT);
                bool changed = false;
                for (auto& oo : dragOrig) {
                    Track* own = nullptr;
                    Region* r = P.region(oo.rid, &own);
                    if (r && (std::fabs(r->s - (oo.s + d)) > 1e-9 || int(own - P.tracks.data()) != oo.t + dt)) changed = true;
                }
                if (changed)
                    doc.editCoalesced("multi:move", [&](Project& Q) {
                        for (auto& oo : dragOrig) {
                            Track* ow = nullptr;
                            Region* rr = Q.region(oo.rid, &ow);
                            if (!rr) continue;
                            rr->s = oo.s + d;
                            int ct = int(ow - Q.tracks.data()), nt = oo.t + dt;
                            if (nt != ct && nt >= 0 && nt < int(Q.tracks.size())) {
                                Region copy = *rr;
                                const std::string id = oo.rid;
                                ow->regions.erase(std::remove_if(ow->regions.begin(), ow->regions.end(), [&](auto& x) { return x.id == id; }), ow->regions.end());
                                Q.tracks[size_t(nt)].regions.push_back(copy);
                            }
                        }
                    });
            } else if (drag.type == 1) {
                double ns = std::max(0.0, std::round((drag.s0 + mBeat - drag.grab) / g) * g);
                int nt = std::clamp(mTrack, 0, int(P.tracks.size()) - 1);
                Track* own;
                Region* r = P.region(rid, &own);
                int curT = int(own - P.tracks.data());
                if (r && (std::fabs(r->s - ns) > 1e-9 || nt != curT))
                    doc.editCoalesced("move" + rid, [&](Project& Q) {
                        Track* ow;
                        Region* rr = Q.region(rid, &ow);
                        if (!rr) return;
                        rr->s = ns;
                        int ct = int(ow - Q.tracks.data());
                        if (nt != ct) {
                            Region copy = *rr;
                            ow->regions.erase(std::remove_if(ow->regions.begin(), ow->regions.end(), [&](auto& x) { return x.id == rid; }), ow->regions.end());
                            Q.tracks[size_t(nt)].regions.push_back(copy);
                        }
                    });
                doc.selTrack = P.tracks[size_t(nt)].id;
            } else {
                double nl = std::max(g, std::round((drag.len0 + mBeat - drag.grab) / g) * g);
                Region* r = P.region(rid);
                if (r && std::fabs(r->len - nl) > 1e-9)
                    doc.editCoalesced("len" + rid, [&](Project& Q) {
                        if (Region* rr = Q.region(rid)) {
                            if (!rr->loop && nl > rr->len && rr->ll < nl) rr->ll = nl;
                            rr->len = nl;
                        }
                    });
            }
        }
    }
    if (ImGui::IsItemDeactivated()) {
        drag.type = 0;
        doc.endCoalesce();
        if (pendSeek >= 0) { au.seek(pendSeek); pendSeek = -1; }
    }
    if (pendSeek >= 0) {   // tête fantôme pendant le glisser en lecture
        float gx = o.x + float(pendSeek) * ppb;
        ImGui::GetWindowDrawList()->AddLine(ImVec2(gx, wp.y), ImVec2(gx, wp.y + ws.y), col::rgb(255, 255, 255, 150), 2 * s);
    }
    if (hovered && hit.edge) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
    // double-clic sur une piste vide : nouvelle région de 4 mesures
    if (hovered && !inRuler && !mInLane && hit.rid.empty() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) && mTrack >= 0 && mTrack < int(P.tracks.size())) {
        std::string tid = P.tracks[size_t(mTrack)].id, rid = newId('r');
        double st = snapDown(mBeat, bb);
        doc.edit("Nouvelle région", [&](Project& Q) {
            Region r;
            r.id = rid;
            r.s = st;
            r.len = r.ll = bb * 4;
            Q.tracks[size_t(mTrack)].regions.push_back(r);
        });
        doc.selRegion = rid;
        doc.selTrack = tid;
        panels.show(P_PianoRoll);
    }
    // double-clic sur une région : l'éditeur adapté (Batteur, séquenceur de batterie ou piano roll)
    if (hovered && !inRuler && !hit.rid.empty() && !hit.edge && !clipGrab && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
        Track* ow = nullptr;
        if (Region* r = P.region(hit.rid, &ow)) {
            const Instrument* in = catalog().inst(ow->inst);
            panels.show(isDrummer(*r) || (in && in->drum) ? P_Drummer : P_PianoRoll);
        }
    }
    // menu contextuel d'une région
    static std::string menuRid;
    if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Right) && !hit.rid.empty()) {
        menuRid = hit.rid;
        if (!doc.isSel(hit.rid)) doc.selRegions.clear();   // clic droit hors de la sélection : ce calque seul
        doc.selRegion = hit.rid;
        ImGui::OpenPopup("##rgmenu");
    }
    if (ImGui::BeginPopup("##rgmenu")) {
        Region* r = P.region(menuRid);
        if (!r) ImGui::CloseCurrentPopup();
        else {
            std::string rid = menuRid;
            const bool isAudio = r->extra.contains("wav");
            const auto group = doc.selection();   // opérations appliquées à tous les calques sélectionnés
            if (group.size() > 1) ImGui::TextDisabled("%zu calques sélectionnés", group.size());
            if (ImGui::MenuItem(ICON_PENCIL "  Ouvrir dans l'éditeur")) {
                const Instrument* in = nullptr;
                Track* ow = nullptr;
                P.region(rid, &ow);
                if (ow) in = catalog().inst(ow->inst);
                panels.show(isDrummer(*r) || (in && in->drum) ? P_Drummer : P_PianoRoll);
            }
            if (!isAudio && ImGui::MenuItem(ICON_SCORE "  Ouvrir en partition")) panels.show(P_Score);
            if (ImGui::MenuItem(ICON_COPY "  Copier", "Ctrl+C")) { regionClip_ = *r; hasRegionClip_ = true; notify("Région copiée"); }
            if (ImGui::MenuItem(ICON_COPY "  Dupliquer", "Ctrl+D")) {
                std::string nid = newId('r');
                doc.edit("Dupliquer la région", [&](Project& Q) {
                    Track* ow;
                    if (Region* x = Q.region(rid, &ow)) { Region c = *x; c.id = nid; c.s = x->s + x->len; ow->regions.push_back(c); }
                });
                doc.selRegion = nid;
            }
            if (ImGui::MenuItem(ICON_ERASER "  Diviser à la tête de lecture", "S")) splitAtPlayhead(rid);
            if (isDrummer(*r) && ImGui::MenuItem(ICON_MUSIC "  Convertir en notes MIDI"))
                doc.edit("Convertir en notes MIDI", [&](Project& Q) { if (Region* x = Q.region(rid)) flattenDrummer(Q, *x); });
            if (!isAudio) {
                if (ImGui::MenuItem(r->loop ? ICON_REPEAT "  Désactiver la boucle" : ICON_REPEAT "  Boucler la région"))
                    doc.edit("Boucle", [&](Project& Q) { if (Region* x = Q.region(rid)) { x->loop = !x->loop; if (x->ll <= 0.01) x->ll = x->len; } });
                if (ImGui::MenuItem(ICON_GRID "  Quantifier (1/16)", "Q"))
                    doc.edit("Quantifier", [&](Project& Q) { for (auto& id : group) if (Region* x = Q.region(id)) quantizeRegion(*x, 0.25); });
                if (!isDrummer(*r)) {
                    if (ImGui::MenuItem(ICON_CHEVRON_UP "  Transposer +1 demi-ton"))
                        doc.edit("Transposer", [&](Project& Q) { for (auto& id : group) if (Region* x = Q.region(id); x && !isDrummer(*x)) transposeRegion(*x, 1); });
                    if (ImGui::MenuItem(ICON_CHEVRON_DOWN "  Transposer −1 demi-ton"))
                        doc.edit("Transposer", [&](Project& Q) { for (auto& id : group) if (Region* x = Q.region(id); x && !isDrummer(*x)) transposeRegion(*x, -1); });
                }
            }
            montage_ui::regionMenuItems(*this, rid);
            ImGui::Separator();
            if (ImGui::MenuItem(ICON_PENCIL "  Renommer")) {
                renameRegion_ = rid;
                std::snprintf(renameRegionBuf_, sizeof renameRegionBuf_, "%s", r->name.c_str());
            }
            ImGui::Separator();
            if (ImGui::MenuItem(ICON_TRASH "  Supprimer", "Suppr")) {
                doc.edit(group.size() > 1 ? "Supprimer les calques" : "Supprimer la région", [&](Project& Q) {
                    for (auto& t : Q.tracks)
                        t.regions.erase(std::remove_if(t.regions.begin(), t.regions.end(),
                                                       [&](auto& x) { return std::find(group.begin(), group.end(), x.id) != group.end(); }),
                                        t.regions.end());
                });
                doc.selRegion.clear();
                doc.selRegions.clear();
            }
        }
        ImGui::EndPopup();
    }
    const bool curveHot = curveKeysHot();   // les touches vont aux clés d'automation sélectionnées
    if (!curveHot && ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && !ImGui::GetIO().WantTextInput && ImGui::GetIO().KeyCtrl &&
        ImGui::IsKeyPressed(ImGuiKey_V, false))
        pasteRegion();
    regionRenamePopup();
    // touches (quand le panneau a le focus)
    if (!curveHot && doc.selRegion.empty() && !doc.selTrack.empty() && ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) &&
        !ImGui::GetIO().WantTextInput && !ImGui::GetIO().KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_U, false))
        toggleAutoLanes(doc.selTrack);   // U : courbes animées de la piste (After Effects)
    // sélection : Ctrl+A tous les calques, Échap aucun ; crochets d'After Effects à la tête de lecture
    if (!curveHot && ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && !ImGui::GetIO().WantTextInput) {
        ImGuiIO& io = ImGui::GetIO();
        if ((io.KeyCtrl || io.KeySuper) && ImGui::IsKeyPressed(ImGuiKey_A, false)) {
            doc.selRegions.clear();
            for (auto& t : P.tracks)
                for (auto& r : t.regions) doc.selRegions.insert(r.id);
            if (doc.selRegion.empty() && !doc.selRegions.empty()) doc.selRegion = *doc.selRegions.begin();
        }
        if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) { doc.selRegions.clear(); doc.selRegion.clear(); }
        const bool lb = ImGui::IsKeyPressed(ImGuiKey_LeftBracket, false), rb = ImGui::IsKeyPressed(ImGuiKey_RightBracket, false);
        if ((lb || rb) && !doc.selection().empty()) {
            const double ph = au.position();
            const auto sel = doc.selection();
            const char* lab = io.KeyAlt ? (lb ? "Rogner le début (Alt+[)" : "Rogner la fin (Alt+])") : (lb ? "Début à la tête de lecture ([)" : "Fin à la tête de lecture (])");
            doc.edit(lab, [&](Project& Q) {
                for (auto& id : sel)
                    if (Region* x = Q.region(id)) {
                        if (!io.KeyAlt) x->s = std::max(0.0, lb ? ph : ph - x->len);   // [ ] : déplacer le calque
                        else if (lb && ph > x->s && ph < x->s + x->len) {              // Alt+[ : rogner le début
                            const double cut = ph - x->s;
                            std::vector<Note> keep;
                            for (auto n : x->notes)
                                if (n.t >= cut - 1e-9) { n.t -= cut; keep.push_back(n); }
                            x->notes = keep;
                            x->s = ph;
                            x->len -= cut;
                            x->ll = std::max(0.25, x->ll - cut);
                        } else if (rb && ph > x->s && ph < x->s + x->len) x->len = ph - x->s;   // Alt+] : rogner la fin
                    }
            });
        }
    }
    if (!curveHot && ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && !ImGui::GetIO().WantTextInput && !doc.selRegion.empty()) {
        std::string rid = doc.selRegion;
        const auto selAll = doc.selection();
        if (!ImGui::GetIO().KeyShift && (ImGui::IsKeyPressed(ImGuiKey_Delete) || ImGui::IsKeyPressed(ImGuiKey_Backspace))) {
            doc.edit(selAll.size() > 1 ? "Supprimer les calques" : "Supprimer la région", [&](Project& Q) {
                for (auto& t : Q.tracks)
                    t.regions.erase(std::remove_if(t.regions.begin(), t.regions.end(),
                                                   [&](auto& x) { return std::find(selAll.begin(), selAll.end(), x.id) != selAll.end(); }),
                                    t.regions.end());
            });
            doc.selRegion.clear();
            doc.selRegions.clear();
        }
        if (ImGui::GetIO().KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_C, false))
            if (Region* r = P.region(rid)) { regionClip_ = *r; hasRegionClip_ = true; notify("Région copiée"); }
        if (!ImGui::GetIO().KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_S, false)) splitAtPlayhead(rid);
        if (!ImGui::GetIO().KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_U, false)) {
            Track* ow = nullptr;
            if (P.region(rid, &ow) && ow) toggleAutoLanes(ow->id);
        }
        if (!ImGui::GetIO().KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_Q, false))
            doc.edit("Quantifier", [&](Project& Q) {
                for (auto& id : selAll)
                    if (Region* x = Q.region(id)) quantizeRegion(*x, 0.25);
            });
        if (ImGui::GetIO().KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_D, false)) {
            // Ctrl+D (After Effects) : duplique chaque calque sélectionné ; le groupe dupliqué suit le groupe d'origine
            double s0 = 1e18, e0 = 0;
            for (auto& id : selAll)
                if (Region* x = P.region(id)) { s0 = std::min(s0, x->s); e0 = std::max(e0, x->s + x->len); }
            const double shift = selAll.size() > 1 ? e0 - s0 : 0;
            std::vector<std::string> nids;
            for (size_t i = 0; i < selAll.size(); ++i) nids.push_back(newId('r'));
            doc.edit(selAll.size() > 1 ? "Dupliquer les calques" : "Dupliquer la région", [&](Project& Q) {
                for (size_t i = 0; i < selAll.size(); ++i) {
                    Track* ow;
                    if (Region* x = Q.region(selAll[i], &ow)) {
                        Region c = *x;
                        c.id = nids[i];
                        c.s = x->s + (shift > 0 ? shift : x->len);
                        ow->regions.push_back(c);
                    }
                }
            });
            doc.selRegions.clear();
            for (size_t i = 0; i < nids.size(); ++i) {
                doc.selRegions.insert(nids[i]);
                if (selAll[i] == rid) doc.selRegion = nids[i];
            }
            if (nids.size() == 1) doc.selRegions.clear();
        }
    }
    // règle (collée en haut) + boucle + tête de lecture
    // règle façon Logic Pro : verre dégradé, graduations de temps, cycle (boucle) en bande jaune
    gradientRect(dl, wp, ImVec2(wp.x + ws.x, wp.y + rulerH), col::rgb(48, 48, 52), col::rgb(30, 30, 33));
    dl->AddLine(ImVec2(wp.x, wp.y + rulerH - 1), ImVec2(wp.x + ws.x, wp.y + rulerH - 1), col::sep);
    if (P.loopOn) {
        float lx0 = o.x + float(P.loopS) * ppb, lx1 = o.x + float(P.loopE) * ppb;
        dl->AddRectFilled(ImVec2(lx0, wp.y + rulerH), ImVec2(lx1, wp.y + ws.y), col::rgb(255, 204, 0, 10));
        gradientRect(dl, ImVec2(lx0, wp.y + 2 * s), ImVec2(lx1, wp.y + 10 * s), col::rgb(255, 214, 60), col::rgb(214, 160, 0), 3 * s);
        dl->AddLine(ImVec2(lx0, wp.y + rulerH), ImVec2(lx0, wp.y + ws.y), col::rgb(255, 204, 0, 60));
        dl->AddLine(ImVec2(lx1, wp.y + rulerH), ImVec2(lx1, wp.y + ws.y), col::rgb(255, 204, 0, 60));
    }
    if (ppb >= 18 * s)   // graduations des temps
        for (double b = std::floor(viewX0 / ppb); b * ppb < viewX1; b += 1) {
            if (std::fmod(b, bb) < 1e-6) continue;
            float x = o.x + float(b) * ppb;
            dl->AddLine(ImVec2(x, wp.y + rulerH * 0.75f), ImVec2(x, wp.y + rulerH), col::rgb(255, 255, 255, 50));
        }
    {
        ImFont* rf = theme().f.bold;
        ImFont* tf = theme().f.small;
        // une étiquette de mesure toutes les n mesures selon la place disponible
        int every = 1;
        while (float(bb) * ppb * float(every) < 34 * s) every *= 2;
        for (double b = snapDown(viewX0 / ppb, bb); b * ppb < viewX1; b += bb) {
            int bar = int(std::lround(b / bb));
            float x = std::round(o.x + float(b) * ppb);
            bool lab = bar % every == 0;
            dl->AddLine(ImVec2(x, wp.y + (lab ? rulerH * 0.35f : rulerH * 0.6f)), ImVec2(x, wp.y + rulerH), lab ? col::ink2 : col::ink3);
            if (lab) {
                char t[32];
                std::snprintf(t, sizeof t, "%d", bar + 1);
                dl->AddText(rf, rf->FontSize, ImVec2(x + 4 * s, std::round(wp.y + (rulerH - rf->FontSize) / 2 - 2 * s)), col::ink, t);
            }
            if (ppb * float(bb) >= 150 * s)   // temps numérotés quand la mesure est large
                for (int k = 1; k < int(std::lround(bb)); ++k) {
                    char t[32];
                    std::snprintf(t, sizeof t, "%d.%d", bar + 1, k + 1);
                    dl->AddText(tf, tf->FontSize, ImVec2(std::round(x + float(k) * ppb + 3 * s), std::round(wp.y + (rulerH - tf->FontSize) / 2)), col::ink3, t);
                }
        }
    }
    montage_ui::drawRuler(*this, dl, o, ppb, wp.y, rulerH, wp.y + ws.y, 0, "##mkpl");   // marqueurs, points I / O
    float ph = o.x + float(au.position()) * ppb;
    dl->AddLine(ImVec2(ph, wp.y), ImVec2(ph, wp.y + ws.y), IM_COL32_WHITE, 1.5f * s);
    dl->AddTriangleFilled(ImVec2(ph - 5 * s, wp.y), ImVec2(ph + 5 * s, wp.y), ImVec2(ph, wp.y + 7 * s), IM_COL32_WHITE);
    if (ed.follow && au.playing() && (ph > wp.x + ws.x - 40 * s || ph < wp.x)) ImGui::SetScrollX(std::max(0.f, float(au.position()) * ppb - ws.x * 0.2f));
    if (hovered && inRuler) tooltip("Cliquer ou glisser pour déplacer la tête de lecture");
    ImGui::EndChild();
}

// ======================================================================== opérations de région
void App::splitAtPlayhead(const std::string& rid) {
    double beat = audio().position();
    Region* r = doc.P.region(rid);
    if (!r) return;
    if (beat <= r->s + 0.01 || beat >= r->s + r->len - 0.01) {
        notify("Placez la tête de lecture à l'intérieur de la région");
        return;
    }
    std::string nid = newId('r');
    doc.edit("Diviser", [&](Project& Q) { splitRegion(Q, rid, beat, nid); });
    doc.selRegion = nid;
}

void App::pasteRegion() {
    Track* t = doc.P.track(doc.selTrack);
    if (!hasRegionClip_ || !t) return;
    if ((t->kind == "audio") != regionClip_.extra.contains("wav")) {
        notify("Type de région incompatible");
        return;
    }
    std::string nid = newId('r'), tid = t->id;
    double at = audio().position();
    doc.edit("Coller", [&](Project& Q) {
        if (Track* tt = Q.track(tid)) { Region c = regionClip_; c.id = nid; c.s = at; tt->regions.push_back(c); }
    });
    doc.selRegion = nid;
}

void App::regionRenamePopup() {
    if (!renameRegion_.empty() && !ImGui::IsPopupOpen("Renommer la région")) ImGui::OpenPopup("Renommer la région");
    if (ImGui::BeginPopupModal("Renommer la région", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted("Nom");
        if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
        bool ok = ImGui::InputText("##rrn", renameRegionBuf_, sizeof renameRegionBuf_, ImGuiInputTextFlags_EnterReturnsTrue);
        ok |= ImGui::Button("Renommer");
        ImGui::SameLine();
        bool cancel = ImGui::Button("Annuler") || ImGui::IsKeyPressed(ImGuiKey_Escape);
        if (ok) {
            std::string rid = renameRegion_, nn = renameRegionBuf_;
            doc.edit("Renommer", [&](Project& Q) { if (Region* x = Q.region(rid)) x->name = nn; });
        }
        if (ok || cancel) { renameRegion_.clear(); ImGui::CloseCurrentPopup(); }
        ImGui::EndPopup();
    }
}

// ======================================================================== Piano roll
// Demi-tons d'un glissement : entier s'il l'est, sinon au centième
static std::string semiStr(float v) {
    char b[24];
    if (std::fabs(v - std::round(v)) < 1e-3f) std::snprintf(b, sizeof b, "%d", int(std::lround(std::fabs(v))));
    else std::snprintf(b, sizeof b, "%.2f", double(std::fabs(v)));
    return b;
}

void App::pianoRollPanel() {
    float s = theme().scale;
    Project& P = doc.P;
    Track* t = nullptr;
    Region* r = doc.selRegion.empty() ? nullptr : P.region(doc.selRegion, &t);

    const char* tools[] = {ICON_PENCIL, ICON_POINTER, ICON_ERASER, ICON_TRENDING};
    const char* toolTips[] = {"Crayon : cliquer pour poser une note", "Sélection : déplacer, redimensionner", "Gomme : cliquer pour effacer",
                              "Glissement : tirer depuis une note vers la hauteur d'arrivée (Alt : au centième, Maj : début du glissement)"};
    for (int i = 0; i < 4; ++i) {
        ImGui::PushID(i);
        if (iconButton("tool", tools[i], toolTips[i], ed.prTool == i)) ed.prTool = i;
        ImGui::PopID();
        ImGui::SameLine();
    }
    ImGui::SetNextItemWidth(110 * s);
    const char* cur = "1/16";
    for (auto& o : kSnaps) if (std::fabs(o.v - ed.snap) < 1e-9) cur = o.n;
    if (ImGui::BeginCombo("##snap", (std::string(ICON_MAGNET " ") + cur).c_str())) {
        for (auto& o : kSnaps) if (ImGui::Selectable(o.n, std::fabs(o.v - ed.snap) < 1e-9)) ed.snap = o.v;
        ImGui::EndCombo();
    }
    tooltip("Grille (magnétisme)");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(150 * s);
    if (ImGui::BeginCombo("##len", rhythmLabel(ed.noteLen).c_str())) {
        for (auto& d : kDurs) {
            if (ImGui::Selectable(d.name, std::fabs(d.beats - ed.noteLen) < 1e-9)) ed.noteLen = d.beats;
            std::string dl2 = std::string(d.name) + " pointée";
            if (d.beats < 4 && ImGui::Selectable(dl2.c_str(), std::fabs(d.beats * 1.5 - ed.noteLen) < 1e-9)) ed.noteLen = d.beats * 1.5;
        }
        ImGui::EndCombo();
    }
    tooltip("Durée des notes posées");
    ImGui::SameLine();
    if (iconButton("pzo", ICON_ZOOM_OUT, "Dézoomer")) ed.prZoom = std::max(16.f, ed.prZoom / 1.25f);
    ImGui::SameLine();
    if (iconButton("pzi", ICON_ZOOM_IN, "Zoomer")) ed.prZoom = std::min(320.f, ed.prZoom * 1.25f);
    if (t && r) {
        ImGui::SameLine();
        {
            ImVec2 c = ImGui::GetCursorScreenPos();
            ImGui::GetWindowDrawList()->AddCircleFilled(ImVec2(c.x + 5 * s, c.y + ImGui::GetFrameHeight() / 2), 4 * s, trackColor(*t));
            ImGui::Dummy(ImVec2(12 * s, 1));
            ImGui::SameLine();
        }
        montage_ui::breadcrumb(*this, *t, *r);   // Projet › piste › motif
    }
    panels.headerButtons(P_PianoRoll);

    if (r && !isDrummer(*r)) {
        // 2e rangée d'outils (1.6) : gamme, quantifier, humaniser, transposer, dupliquer, supprimer, longueur
        const std::string rid = r->id;
        const bool drumT = t && catalog().inst(t->inst) && catalog().inst(t->inst)->drum;
        auto targets = [&](const Region& x) {
            std::vector<int> v;
            for (int i : ed.prSel) if (i >= 0 && i < int(x.notes.size())) v.push_back(i);
            if (v.empty()) for (int i = 0; i < int(x.notes.size()); ++i) v.push_back(i);
            return v;
        };
        // Menu « Glissement » : préréglages (portamento, montées, chutes), courbe, début, écart
        auto glideMenu = [&](const std::string& rgid, auto&& tgts) {
            Region* rx = P.region(rgid);
            if (!rx) { ImGui::EndPopup(); return; }
            auto tg = tgts(*rx);
            ImGui::TextDisabled("%s", ed.prSel.empty() ? "Toute la région" : (std::to_string(tg.size()) + " note(s) sélectionnée(s)").c_str());
            auto apply = [&](const char* label, auto&& fn) {
                doc.edit(label, [&](Project& Q) {
                    if (Region* x = Q.region(rgid))
                        for (int i : tgts(*x)) fn(*x, i);
                });
            };
            if (ImGui::MenuItem(ICON_TRENDING "  Vers la note suivante (portamento)", "G")) {
                int n = 0;
                apply("Glissement vers la note suivante", [&](Region& x, int i) { n += glide::toNext(x.notes, i) ? 1 : 0; });
                if (!n) notify("Aucune note suivante à rejoindre.");
            }
            // guitare : glissés rapides en fin de note, comme une main qui remonte le manche
            if (ImGui::MenuItem(ICON_TRENDING "  Slide guitare vers la note suivante")) {
                int n = 0;
                apply("Slide guitare", [&](Region& x, int i) {
                    if (glide::toNext(x.notes, i, 0.8f)) { x.notes[size_t(i)].gc = glide::Linear; ++n; }
                });
                if (!n) notify("Aucune note suivante à rejoindre.");
            }
            if (ImGui::MenuItem(ICON_TRENDING "  Glissement d'accord voix par voix (legato)")) {
                int n = 0;
                doc.edit("Glissement d'accord", [&](Project& Q) {
                    if (Region* x = Q.region(rgid)) n = glide::chordVoiceGlide(x->notes, tgts(*x), 0.5, glide::Smooth);
                });
                if (!n) notify("Aucun accord suivant à rejoindre.");
            }
            tooltip("Chaque voix de l'accord glisse vers la note la plus proche de l'accord suivant (cordes, chœurs, nappes) ; les notes communes restent tenues");
            if (ImGui::MenuItem(ICON_TRENDING "  Slide d'accord (barré) vers l'accord suivant")) {
                int n = 0;
                doc.edit("Slide d'accord", [&](Project& Q) {
                    if (Region* x = Q.region(rgid)) n = glide::chordSlide(x->notes, tgts(*x));
                });
                if (!n) notify("Aucun accord suivant à rejoindre.");
            }
            ImGui::Separator();
            struct Pre { const char* n; float gl, gs; uint8_t gc; };
            static const Pre pres[] = {{"Montée d'un demi-ton", 1, 0.5f, 0}, {"Montée d'un ton (bend)", 2, 0.45f, 2}, {"Montée d'une octave", 12, 0.3f, 0},
                                       {"Chute d'un demi-ton", -1, 0.5f, 0}, {"Chute d'un ton", -2, 0.5f, 3}, {"Chute (fall) d'une quinte", -7, 0.6f, 3},
                                       {"Chute d'une octave (dive)", -12, 0.2f, 1}, {"Attaque glissée (scoop)", 0, 0, 0}};
            for (auto& pr : pres) {
                if (pr.gl == 0) {   // scoop : la note part un demi-ton dessous… on la décale et on remonte d'un demi-ton
                    if (ImGui::MenuItem(pr.n)) apply("Attaque glissée", [&](Region& x, int i) { Note& q = x.notes[size_t(i)]; q.m -= 1; q.gl = 1; q.gs = 0; q.gc = glide::Fast; });
                    continue;
                }
                if (ImGui::MenuItem(pr.n)) apply("Glissement", [&](Region& x, int i) { Note& q = x.notes[size_t(i)]; q.gl = pr.gl; q.gs = pr.gs; q.gc = pr.gc; });
            }
            if (ImGui::MenuItem(ICON_X "  Retirer les glissements", "Maj+G")) apply("Retirer les glissements", [&](Region& x, int i) { x.notes[size_t(i)].gl = 0; });
            ImGui::Separator();
            if (!tg.empty()) {
                Note n0 = rx->notes[size_t(tg[0])];
                float gl = n0.gl, gs = n0.gs * 100;
                int gc = n0.gc;
                ImGui::SetNextItemWidth(200 * theme().scale);
                if (ImGui::Combo("Courbe", &gc, glide::kCurveNames, glide::kCurveCount))
                    apply("Courbe du glissement", [&](Region& x, int i) { x.notes[size_t(i)].gc = uint8_t(gc); });
                ImGui::SetNextItemWidth(200 * theme().scale);
                if (ImGui::DragFloat("Écart (demi-tons)", &gl, 0.05f, -24, 24, "%+.2f"))
                    doc.editCoalesced("glide-gl", [&](Project& Q) { if (Region* x = Q.region(rgid)) for (int i : tgts(*x)) x->notes[size_t(i)].gl = std::clamp(gl, -24.f, 24.f); });
                if (ImGui::IsItemDeactivated()) doc.endCoalesce();
                ImGui::SetNextItemWidth(200 * theme().scale);
                float glen = float(std::max(0.0, (1.0 - n0.gs) * n0.d));
                ImGui::SetNextItemWidth(200 * theme().scale);
                if (ImGui::SliderFloat("Durée", &glen, 0.02f, 4.f, "%.2f temps", ImGuiSliderFlags_Logarithmic))
                    doc.editCoalesced("glide-len", [&](Project& Q) {
                        if (Region* x = Q.region(rgid)) for (int i : tgts(*x)) x->notes[size_t(i)].gs = glide::startForLength(x->notes[size_t(i)].d, glen);
                    });
                if (ImGui::IsItemDeactivated()) doc.endCoalesce();
                tooltip("Durée du glissement en temps, jusqu'à la fin de la note (identique pour des notes de longueurs différentes)");
                ImGui::SetNextItemWidth(200 * theme().scale);
                if (ImGui::SliderFloat("Début", &gs, 0, 95, "%.0f %% de la note"))
                    doc.editCoalesced("glide-gs", [&](Project& Q) { if (Region* x = Q.region(rgid)) for (int i : tgts(*x)) x->notes[size_t(i)].gs = gs / 100; });
                if (ImGui::IsItemDeactivated()) doc.endCoalesce();
            }
            ImGui::TextDisabled("Outil Glissement : tirer depuis une note.\nPoignée au bout de la courbe : déplacer l'arrivée.");
            ImGui::EndPopup();
        };
        auto shift = [&](int semis) {
            doc.edit(semis % 12 ? "Transposer" : "Octave", [&](Project& Q) {
                if (Region* x = Q.region(rid)) for (int i : targets(*x)) x->notes[size_t(i)].m = std::clamp(x->notes[size_t(i)].m + semis, 0, 127);
            });
        };
        if (!drumT) {
            ImGui::AlignTextToFramePadding();
            ImGui::TextDisabled("Gamme");
            ImGui::SameLine();
            ImGui::Checkbox("##scale", &ed.prScale);
            tooltip("Verrouiller dans la gamme : les notes posées ou déplacées restent dans la tonalité du projet");
            ImGui::SameLine(0, 14 * s);
        }
        if (ImGui::Button(ICON_GRID " Quantifier"))
            doc.edit("Quantifier", [&](Project& Q) {
                if (Region* x = Q.region(rid))
                    for (int i : targets(*x)) {
                        Note& n = x->notes[size_t(i)];
                        n.t = std::max(0.0, std::round(n.t / ed.snap) * ed.snap);
                        n.d = std::max(ed.snap, std::round(n.d / ed.snap) * ed.snap);
                    }
            });
        tooltip("Aligner sur la grille (la sélection, sinon toute la région)");
        ImGui::SameLine();
        if (ImGui::Button(ICON_SPARK " Humaniser")) {
            uint32_t seed = uint32_t(ImGui::GetFrameCount()) * 2654435761u + 1;
            doc.edit("Humaniser", [&](Project& Q) {
                drummer::Rng rnd(seed);
                if (Region* x = Q.region(rid))
                    for (int i : targets(*x)) {
                        Note& n = x->notes[size_t(i)];
                        n.t = std::max(0.0, n.t + (rnd() - 0.5) * 0.04);
                        n.v = std::clamp(int(std::lround(n.v + (rnd() - 0.5) * 16)), 1, 127);
                    }
            });
        }
        tooltip("Varier légèrement timing et vélocité");
        ImGui::SameLine();
        montage_ui::expressionsButton(*this, rid);
        if (!drumT) {
            ImGui::SameLine();
            if (ImGui::Button("-1")) shift(-1);
            tooltip("Descendre d'un demi-ton");
            ImGui::SameLine();
            if (ImGui::Button("+1")) shift(1);
            tooltip("Monter d'un demi-ton");
            ImGui::SameLine();
            if (ImGui::Button("-8va")) shift(-12);
            tooltip("Descendre d'une octave");
            ImGui::SameLine();
            if (ImGui::Button("+8va")) shift(12);
            tooltip("Monter d'une octave");
        }
        ImGui::SameLine();
        if (ImGui::Button(ICON_COPY " Dupliquer")) {
            std::vector<int> nsel;
            doc.edit("Dupliquer les notes", [&](Project& Q) {
                Region* x = Q.region(rid);
                if (!x) return;
                auto tg = targets(*x);
                if (tg.empty()) return;
                double a = 1e9, b = 0;
                for (int i : tg) { a = std::min(a, x->notes[size_t(i)].t); b = std::max(b, x->notes[size_t(i)].t + x->notes[size_t(i)].d); }
                double span = std::max(ed.snap, std::ceil((b - a) / ed.snap - 1e-6) * ed.snap);
                std::vector<Note> add;
                for (int i : tg) { Note n = x->notes[size_t(i)]; n.t += span; if (n.t < x->len - 1e-9) add.push_back(n); }
                for (auto& n : add) { nsel.push_back(int(x->notes.size())); x->notes.push_back(n); }
            });
            ed.prSel = nsel;
        }
        tooltip("Dupliquer la sélection juste après elle");
        if (!drumT) {
            ImGui::SameLine();
            if (ImGui::Button(ICON_TRENDING " Glissement")) ImGui::OpenPopup("##glide");
            tooltip("Glissements de hauteur (bend, portamento) des notes sélectionnées, sinon de toute la région");
            if (ImGui::BeginPopup("##glide")) glideMenu(rid, targets);
        }
        ImGui::SameLine();
        if (ImGui::Button(ICON_TRASH " Supprimer") && !ed.prSel.empty()) {
            std::vector<int> del = ed.prSel;
            std::sort(del.rbegin(), del.rend());
            doc.edit("Supprimer les notes", [&](Project& Q) {
                if (Region* x = Q.region(rid))
                    for (int i : del) if (i >= 0 && i < int(x->notes.size())) x->notes.erase(x->notes.begin() + i);
            });
            ed.prSel.clear();
        }
        tooltip("Supprimer la sélection");
        ImGui::SameLine(0, 14 * s);
        const double bb = P.barBeats();
        ImGui::AlignTextToFramePadding();
        ImGui::TextDisabled("Longueur");
        ImGui::SameLine();
        auto setLen = [&](double d) {
            doc.edit("Longueur de la région", [&](Project& Q) {
                if (Region* x = Q.region(rid)) {
                    double nl = std::max(bb, x->len + d);
                    if (!x->loop || x->ll >= x->len - 1e-6) x->ll = nl;
                    x->len = nl;
                }
            });
        };
        if (ImGui::Button("-##len")) setLen(-bb);
        tooltip("-1 mesure");
        ImGui::SameLine();
        ImGui::Text("%d mes.", int(std::lround(r->len / bb)));
        ImGui::SameLine();
        if (ImGui::Button("+##len")) setLen(bb);
        tooltip("+1 mesure");
        // couloir sous la grille : vélocité ou courbe d'expression (keyframes de la piste)
        ImGui::SameLine(0, 14 * s);
        ImGui::AlignTextToFramePadding();
        ImGui::TextDisabled("Couloir");
        ImGui::SameLine();
        static std::string lastExpr = "vol";
        if (ed.prLane != "vel" && !ed.prLane.empty()) lastExpr = ed.prLane;
        static const char* lanes[] = {"Vélocité", "Expression", "Masqué"};
        int li = ed.prLane == "vel" ? 0 : ed.prLane.empty() ? 2 : 1;
        if (skeuo::segmented("prlane", lanes, 3, &li)) ed.prLane = li == 0 ? "vel" : li == 2 ? "" : lastExpr;
        if (li == 1 && t) {
            ImGui::SameLine();
            std::string tg = ed.prLane;
            if (autoTargetCombo("##prexpr", t->id, &tg, 170 * s)) ed.prLane = tg;
            ImGui::SameLine();
            autoKeyNav(t->id, ed.prLane);
        }
        // 3e rangée : mains (solo par portée) + inspecteur minimaliste de la note sélectionnée
        if (t && !drumT) {
            montage_ui::handsControl(*this, t->id);
            if (Region* rr = P.region(rid)) {
                ImGui::SameLine(0, 18 * s);
                montage_ui::noteInspector(*this, *rr, *t);
            }
        }
    }

    if (!r) {
        ImGui::Dummy(ImVec2(1, 30 * s));
        ImGui::TextDisabled("Sélectionnez une région dans « Pistes » (double-clic sur une piste vide pour en créer une).");
        Track* st = P.track(doc.selTrack);
        if (st && ImGui::Button(ICON_PLUS "  Créer une région de 4 mesures")) {
            std::string tid = st->id, rid = newId('r');
            double bb = P.barBeats(), at = snapDown(audio().position(), bb);
            doc.edit("Nouvelle région", [&](Project& Q) {
                Region nr;
                nr.id = rid;
                nr.s = at;
                nr.len = nr.ll = bb * 4;
                if (Track* tt = Q.track(tid)) tt->regions.push_back(nr);
            });
            doc.selRegion = rid;
        }
        return;
    }

    const int lo = 21, hi = 108;
    const float rowH = 13 * s, keyW = 52 * s;
    const float ppb = ed.prZoom * s;
    const double inner = r->loop && r->ll > 0.01 ? r->ll : r->len;
    ImVec2 avail = ImGui::GetContentRegionAvail();
    const float laneH = ed.prLane.empty() ? 0.f : std::min(110 * s, avail.y * 0.3f);
    const float prRulerH = 22 * s;
    const float gridH = avail.y - laneH - prRulerH;
    static float gridScrollX = 0;
    static int hoverKey = -1;   // ligne sous la souris (surlignée sur le clavier et la grille)
    static float scrollY = -1;
    static std::string lastRegion;
    if (lastRegion != r->id) {
        lastRegion = r->id;
        int sum = 0;
        for (auto& n : r->notes) sum += n.m;
        int center = r->notes.empty() ? 64 : sum / int(r->notes.size());
        scrollY = std::max(0.f, (hi - center) * rowH - avail.y / 2);
        ed.prSel.clear();
    }

    // règle de la région (mesures et temps), alignée sur le défilement horizontal de la grille
    {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImVec2 ro = ImGui::GetCursorScreenPos();
        float rw = ImGui::GetContentRegionAvail().x;
        gradientRect(dl, ro, ImVec2(ro.x + rw, ro.y + prRulerH), col::rgb(48, 48, 52), col::rgb(30, 30, 33));
        dl->AddLine(ImVec2(ro.x, ro.y + prRulerH - 1), ImVec2(ro.x + rw, ro.y + prRulerH - 1), col::sep);
        const double bbR = P.barBeats();
        const float gx = ro.x + keyW - gridScrollX;
        ImGui::PushClipRect(ImVec2(ro.x + keyW, ro.y), ImVec2(ro.x + rw, ro.y + prRulerH), true);
        ImFont* rf = theme().f.bold;
        ImFont* tf = theme().f.small;
        for (double b = 0; b <= r->len + 1e-9; b += 1) {
            float x = std::round(gx + float(b) * ppb);
            if (x < ro.x + keyW - 60 * s || x > ro.x + rw) continue;
            bool bar = std::fmod(b + 1e-9, bbR) < 1e-6;
            int barN = int(std::lround(std::floor((r->s + b) / bbR + 1e-9))) + 1;
            dl->AddLine(ImVec2(x, ro.y + (bar ? prRulerH * 0.3f : prRulerH * 0.62f)), ImVec2(x, ro.y + prRulerH), bar ? col::ink2 : col::ink3);
            char lab[32];
            if (bar) {
                std::snprintf(lab, sizeof lab, "%d", barN);
                dl->AddText(rf, rf->FontSize, ImVec2(x + 4 * s, std::round(ro.y + (prRulerH - rf->FontSize) / 2 - 1 * s)), col::ink, lab);
            } else if (ppb >= 46 * s) {
                int beatN = int(std::lround(std::fmod(r->s + b, bbR))) + 1;
                std::snprintf(lab, sizeof lab, "%d.%d", barN, beatN);
                dl->AddText(tf, tf->FontSize, ImVec2(x + 3 * s, std::round(ro.y + (prRulerH - tf->FontSize) / 2)), col::ink3, lab);
            }
        }
        montage_ui::drawRuler(*this, dl, ImVec2(gx, ro.y), ppb, ro.y, prRulerH, ro.y + prRulerH, r->s, "##mkpr");
        double pos = audio().position() - r->s;
        if (pos >= 0 && pos <= r->len) {
            float px = gx + float(pos) * ppb;
            dl->AddTriangleFilled(ImVec2(px - 5 * s, ro.y + prRulerH - 8 * s), ImVec2(px + 5 * s, ro.y + prRulerH - 8 * s), ImVec2(px, ro.y + prRulerH), IM_COL32_WHITE);
        }
        ImGui::PopClipRect();
        // cliquer ou glisser dans la règle : déplacer la tête de lecture
        ImGui::SetCursorScreenPos(ImVec2(ro.x + keyW, ro.y));
        ImGui::InvisibleButton("##prruler", ImVec2(std::max(1.f, rw - keyW), prRulerH));
        if (ImGui::IsItemActive()) {
            double bt = (ImGui::GetIO().MousePos.x - gx) / ppb, prev = audio().position();
            double nb = montage_ui::magnet(*this, r->s + std::clamp(snapDown(bt, ed.snap), 0.0, r->len), ppb);
            if (std::fabs(nb - prev) > 1e-9) audio().seek(nb);
            if (ImGui::GetIO().KeyAlt) montage_ui::scrub(*this, prev, nb);   // Alt : balayage audible (silencieux sinon)
        }
        tooltip("Cliquer ou glisser pour déplacer la tête de lecture (Alt : entendre les notes traversées)");
        ImGui::SetCursorScreenPos(ImVec2(ro.x, ro.y + prRulerH));
    }

    // clavier
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 0));
    ImGui::BeginChild("##keys", ImVec2(keyW, gridH), ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleVar();
    ImGui::SetScrollY(scrollY);
    {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImVec2 o = ImGui::GetCursorScreenPos();
        // touches blanches (ivoire) sur toute la largeur, puis touches noires (ébène brillante) par-dessus
        dl->AddRectFilled(o, ImVec2(o.x + keyW, o.y + (hi - lo + 1) * rowH), col::rgb(250, 248, 240));
        static const int wSteps[] = {0, 2, 4, 5, 7, 9, 11};
        float octH = 12 * rowH, wkH = octH / 7;
        for (int oct = lo / 12; oct <= hi / 12; ++oct) {
            float yC = o.y + (hi - oct * 12) * rowH + rowH;   // bas de la touche Do
            for (int k = 0; k < 7; ++k) {
                float y1 = yC - k * wkH, y0 = y1 - wkH;
                if (y1 < o.y || y0 > o.y + (hi - lo + 1) * rowH) continue;
                int v0 = dl->VtxBuffer.Size;
                dl->AddRectFilled(ImVec2(o.x, y0 + 0.5f), ImVec2(o.x + keyW - 1, y1 - 0.5f), col::rgb(250, 248, 240), 2 * s, ImDrawFlags_RoundCornersRight);
                ImGui::ShadeVertsLinearColorGradientKeepAlpha(dl, v0, dl->VtxBuffer.Size, ImVec2(o.x, 0), ImVec2(o.x + keyW, 0), col::rgb(214, 210, 200), col::rgb(252, 250, 244));
                dl->AddLine(ImVec2(o.x, y1), ImVec2(o.x + keyW, y1), col::rgb(120, 116, 108), 1);
                if (wSteps[k] == 0) smallText(dl, ImVec2(o.x + keyW - 28 * s, y1 - rowH - 1 * s), col::rgb(90, 86, 80), pitchName(oct * 12).c_str());
            }
        }
        for (int m = hi; m >= lo; --m) {
            if (!isBlack(m)) continue;
            float y = o.y + (hi - m) * rowH;
            ImVec2 b0(o.x, y + 0.5f), b1(o.x + keyW * 0.6f, y + rowH - 0.5f);
            dl->AddRectFilled(ImVec2(b0.x, b0.y + 1.5f * s), ImVec2(b1.x + 2 * s, b1.y + 1.5f * s), col::rgb(0, 0, 0, 90), 2 * s);  // ombre
            gradientRect(dl, b0, b1, col::rgb(70, 70, 74), col::rgb(12, 12, 14), 2 * s);
            dl->AddLine(ImVec2(b0.x + 2, b0.y + 1.5f), ImVec2(b1.x - 4 * s, b0.y + 1.5f), col::rgb(255, 255, 255, 70));  // reflet
        }
        dl->AddRectFilledMultiColor(o, ImVec2(o.x + 4 * s, o.y + (hi - lo + 1) * rowH), col::rgb(0, 0, 0, 90), col::rgb(0, 0, 0, 0), col::rgb(0, 0, 0, 0), col::rgb(0, 0, 0, 90));
        if (hoverKey >= lo && hoverKey <= hi) {   // touche correspondant à la ligne survolée
            float y = o.y + float(hi - hoverKey) * rowH;
            dl->AddRectFilled(ImVec2(o.x, y + 0.5f), ImVec2(o.x + (isBlack(hoverKey) ? keyW * 0.6f : keyW - 1), y + rowH - 0.5f), ImGui::GetColorU32(col::accent, 0.55f), 2 * s);
        }
        ImGui::SetCursorScreenPos(o);
        ImGui::InvisibleButton("##kb", ImVec2(keyW, (hi - lo + 1) * rowH));
        if (ImGui::IsItemActivated()) {
            int m = hi - int((ImGui::GetIO().MousePos.y - o.y) / rowH);
            audio().audition(t->inst, m, 96, 0.5, -1);
        }
    }
    ImGui::EndChild();
    ImGui::SameLine(0, 0);

    ImGui::SetNextWindowContentSize(ImVec2(float(r->len) * ppb + 120 * s, (hi - lo + 1) * rowH));
    ImGui::BeginChild("##prgrid", ImVec2(0, gridH), ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar);
    if (scrollY >= 0 && ImGui::IsWindowAppearing()) ImGui::SetScrollY(scrollY);
    scrollY = ImGui::GetScrollY();
    gridScrollX = ImGui::GetScrollX();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 wp = ImGui::GetWindowPos(), ws = ImGui::GetWindowSize();
    ImVec2 o(wp.x - ImGui::GetScrollX(), wp.y - ImGui::GetScrollY());
    // fond
    for (int m = hi; m >= lo; --m) {
        float y = o.y + (hi - m) * rowH;
        if (y + rowH < wp.y || y > wp.y + ws.y) continue;
        dl->AddRectFilled(ImVec2(wp.x, y), ImVec2(wp.x + ws.x, y + rowH), isBlack(m) ? col::rgb(24, 24, 26) : col::rgb(30, 30, 33));
        if (m % 12 == 0) dl->AddLine(ImVec2(wp.x, y + rowH), ImVec2(wp.x + ws.x, y + rowH), col::rgb(255, 255, 255, 22));
        if (m == hoverKey) dl->AddRectFilled(ImVec2(wp.x, y), ImVec2(wp.x + ws.x, y + rowH), col::rgb(255, 255, 255, 10));
    }
    // mesures alternées (FL Studio)
    for (double b = 0; b < r->len - 1e-9; b += P.barBeats() * 2) {
        float x0 = o.x + float(b + P.barBeats()) * ppb, x1 = o.x + float(std::min(r->len, b + 2 * P.barBeats())) * ppb;
        if (x1 > wp.x && x0 < wp.x + ws.x) dl->AddRectFilled(ImVec2(x0, wp.y), ImVec2(x1, wp.y + ws.y), col::rgb(255, 255, 255, 6));
    }
    const double bb = P.barBeats();
    for (double b = 0; b <= r->len + 1e-9; b += ed.snap) {
        float x = o.x + float(b) * ppb;
        if (x < wp.x || x > wp.x + ws.x) continue;
        bool bar = std::fmod(b, bb) < 1e-6, beat = std::fmod(b, 1.0) < 1e-6;
        dl->AddLine(ImVec2(x, wp.y), ImVec2(x, wp.y + ws.y), bar ? col::rgb(255, 255, 255, 40) : beat ? col::rgb(255, 255, 255, 18) : col::rgb(255, 255, 255, 7));
    }
    float endX = o.x + float(r->len) * ppb;
    dl->AddRectFilled(ImVec2(endX, wp.y), ImVec2(wp.x + ws.x, wp.y + ws.y), col::rgb(0, 0, 0, 90));
    if (r->loop) dl->AddLine(ImVec2(o.x + float(inner) * ppb, wp.y), ImVec2(o.x + float(inner) * ppb, wp.y + ws.y), col::rgb(10, 132, 255, 160), 1.5f);

    ImU32 noteCol = mixColor(trackColor(*t), IM_COL32_WHITE, 0.12f);
    ImVec2 mp = ImGui::GetIO().MousePos;
    hoverKey = ImGui::IsWindowHovered() ? hi - int(std::floor((mp.y - o.y) / rowH)) : -1;
    int hitNote = -1;
    bool hitEdge = false;
    for (size_t i = 0; i < r->notes.size(); ++i) {
        const Note& n = r->notes[i];
        float x0 = o.x + float(n.t) * ppb, x1 = std::max(x0 + 3, o.x + float(n.t + n.d) * ppb - 1);
        float y = o.y + (hi - n.m) * rowH;
        bool sel = std::find(ed.prSel.begin(), ed.prSel.end(), int(i)) != ed.prSel.end();
        {   // note façon FL Studio : teinte selon la vélocité (douce = plus sombre), verre (reflet en haut, liseré)
            float vk = 0.45f + 0.55f * std::clamp(n.v / 127.f, 0.f, 1.f);
            ImU32 base = sel ? col::accentHi : mixColor(IM_COL32(20, 20, 22, 255), noteCol, vk);
            gradientRect(dl, ImVec2(x0, y + 1), ImVec2(x1, y + rowH - 1), mixColor(base, IM_COL32_WHITE, 0.18f), base, 3 * s);
            if (x1 - x0 > 6 * s) dl->AddLine(ImVec2(x0 + 3 * s, y + 2), ImVec2(x1 - 3 * s, y + 2), IM_COL32(255, 255, 255, 70));
            dl->AddRect(ImVec2(x0, y + 1), ImVec2(x1, y + rowH - 1), sel ? IM_COL32(255, 255, 255, 160) : IM_COL32(0, 0, 0, 110), 3 * s);
        }
        {   // nom de la note dans la note (1.6), si la place le permet
            ImFont* tf = theme().f.tiny;
            std::string nm = pitchName(n.m);
            ImVec2 ts = tf->CalcTextSizeA(tf->FontSize, FLT_MAX, 0, nm.c_str());
            if (x1 - x0 > ts.x + 6 * s && rowH > ts.y - 1)
                dl->AddText(tf, tf->FontSize, ImVec2(std::round(x0 + 3 * s), std::round(y + (rowH - ts.y) / 2)), IM_COL32(255, 255, 255, 210), nm.c_str());
        }
        if (mp.x >= x0 && mp.x <= x1 && mp.y >= y && mp.y < y + rowH) {
            hitNote = int(i);
            hitEdge = mp.x > x1 - 6 * s;
        }
    }
    // glissements : courbe depuis le début du glissement jusqu'à la hauteur d'arrivée, poignée ronde au bout
    int hitGlide = -1, hitGlideStart = -1;
    for (size_t i = 0; i < r->notes.size(); ++i) {
        const Note& n = r->notes[i];
        bool sel = std::find(ed.prSel.begin(), ed.prSel.end(), int(i)) != ed.prSel.end();
        if (n.gl == 0 && !(sel && ed.prTool == 3)) continue;
        float x0 = o.x + float(n.t) * ppb, x1 = std::max(x0 + 3, o.x + float(n.t + n.d) * ppb - 1);
        float yc = o.y + (hi - n.m) * rowH + rowH / 2;
        ImVec2 hp(x1, yc - n.gl * rowH);
        if (n.gl != 0) {
            ImVec2 pts[33];
            for (int k = 0; k <= 32; ++k) {
                double x = n.gs + (1 - n.gs) * k / 32.0;
                pts[k] = ImVec2(x0 + float(x) * (x1 - x0), yc - float(glide::offsetAt(x, n.gl, n.gs, n.gc)) * rowH);
            }
            ImU32 c = sel ? col::rgb(255, 214, 10) : col::rgb(255, 214, 10, 190);
            dl->AddPolyline(pts, 33, col::rgb(0, 0, 0, 120), 0, 4.f * s);
            dl->AddPolyline(pts, 33, c, 0, 2.f * s);
            dl->AddCircleFilled(pts[0], 2.5f * s, c);
            // hauteur d'arrivée : fantôme de note
            dl->AddRect(ImVec2(x1 - 10 * s, hp.y - rowH / 2 + 1), ImVec2(x1 + 2 * s, hp.y + rowH / 2 - 1), col::rgb(255, 214, 10, 110), 3 * s);
        }
        if (n.gl != 0) {   // point où la ligne commence à glisser : le tirer allonge ou raccourcit le glissement
            ImVec2 sp(x0 + n.gs * (x1 - x0), yc);
            bool hs = std::hypot(mp.x - sp.x, mp.y - sp.y) < 5 * s;
            dl->AddCircleFilled(sp, (hs ? 4.5f : 3.f) * s, col::rgb(255, 255, 255));
            if (hs) hitGlideStart = int(i);
        }
        bool hv = std::hypot(mp.x - hp.x, mp.y - hp.y) < 6 * s;
        dl->AddCircleFilled(hp, (hv ? 5.f : 4.f) * s, n.gl != 0 ? col::rgb(255, 214, 10) : col::rgb(255, 214, 10, 120));
        dl->AddCircle(hp, (hv ? 5.f : 4.f) * s, col::rgb(0, 0, 0, 160), 0, 1.f);
        if (hv && (ed.prTool == 1 || ed.prTool == 3 || n.gl != 0)) hitGlide = int(i);
    }
    ImGui::SetCursorScreenPos(o);
    ImGui::InvisibleButton("##prbtn", ImVec2(std::max(1.f, float(r->len) * ppb + 120 * s), (hi - lo + 1) * rowH),
                           ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
    bool hov = ImGui::IsItemHovered();
    double mBeat = (mp.x - o.x) / ppb;
    int mPitch = hi - int(std::floor((mp.y - o.y) / rowH));
    std::string rid = r->id, inst = t->inst;
    static struct { int type = 0; int note = -1; double grab = 0, t0 = 0, d0 = 0; int m0 = 0; float gy = 0; } drag;
    auto delNote = [&](int idx) {
        doc.edit("Effacer la note", [&](Project& Q) { if (Region* x = Q.region(rid)) if (idx >= 0 && idx < int(x->notes.size())) x->notes.erase(x->notes.begin() + idx); });
        ed.prSel.clear();
    };
    if (ImGui::IsItemActivated() && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        drag.type = 0;
        if (hitGlideStart >= 0 && ed.prTool != 2) {   // début du glissement
            const Note& n = r->notes[size_t(hitGlideStart)];
            ed.prSel = {hitGlideStart};
            drag = {6, hitGlideStart, mBeat, n.t, n.d, n.m, n.gl};
        } else if (hitGlide >= 0 && ed.prTool != 2) {   // poignée d'arrivée d'un glissement
            const Note& n = r->notes[size_t(hitGlide)];
            if (std::find(ed.prSel.begin(), ed.prSel.end(), hitGlide) == ed.prSel.end()) ed.prSel = {hitGlide};
            drag = {5, hitGlide, mBeat, n.t, n.d, n.m, n.gl};
        } else if (hitNote >= 0 && (ed.prTool == 3 || ImGui::GetIO().KeyAlt) && ed.prTool != 2) {   // tirer un glissement
            const Note& n = r->notes[size_t(hitNote)];
            if (!ImGui::GetIO().KeyShift) ed.prSel.clear();
            ed.prSel.push_back(hitNote);
            float gs0 = n.gl != 0 ? n.gs : float(std::clamp((mBeat - n.t) / std::max(1e-6, n.d), 0.0, 0.9));
            std::string rgid = rid;
            int idx = hitNote;
            doc.editCoalesced("pr-glide", [&](Project& Q) { if (Region* x = Q.region(rgid)) x->notes[size_t(idx)].gs = gs0; });
            drag = {5, hitNote, mBeat, n.t, n.d, n.m, 0};
        } else if (hitNote >= 0) {
            if (ed.prTool == 2) delNote(hitNote);
            else {
                if (!ImGui::GetIO().KeyShift) ed.prSel.clear();
                ed.prSel.push_back(hitNote);
                const Note& n = r->notes[size_t(hitNote)];
                drag = {hitEdge ? 2 : 1, hitNote, mBeat, n.t, n.d, n.m};
                audio().audition(inst, n.m, n.v, 0.35, -1);
            }
        } else if (ed.prTool == 0 && mBeat < r->len && mPitch >= lo && mPitch <= hi) {
            double st = snapDown(mBeat, ed.snap);
            double d = std::min(ed.noteLen, r->len - st);
            int m = ed.prScale ? lockToScale(P, mPitch) : mPitch;
            doc.edit("Ajouter une note", [&](Project& Q) { if (Region* x = Q.region(rid)) x->notes.push_back({st, d, m, 92}); });
            ed.prSel = {int(P.region(rid)->notes.size()) - 1};
            drag = {2, ed.prSel[0], mBeat, st, d, m};  // glisser juste après = allonger
            audio().audition(inst, m, 92, std::min(1.0, d * 60 / P.bpm), -1);
        } else {
            ed.prSel.clear();
        }
    }
    if (ImGui::IsItemActive() && ImGui::IsMouseDown(ImGuiMouseButton_Left) && drag.note >= 0 && (drag.type == 1 || drag.type == 2)) {
        Region* rr = P.region(rid);
        if (rr && drag.note < int(rr->notes.size())) {
            int idx = drag.note;
            if (drag.type == 1) {
                double nt = std::clamp(std::round((drag.t0 + mBeat - drag.grab) / ed.snap) * ed.snap, 0.0, std::max(0.0, rr->len - ed.snap));
                int nm = std::clamp(ed.prScale ? lockToScale(P, mPitch) : mPitch, lo, hi);
                const Note& n = rr->notes[size_t(idx)];
                if (std::fabs(n.t - nt) > 1e-9 || n.m != nm) {
                    if (n.m != nm) audio().audition(inst, nm, n.v, 0.25, -1);
                    doc.editCoalesced("pr-move", [&](Project& Q) { if (Region* x = Q.region(rid)) { x->notes[size_t(idx)].t = nt; x->notes[size_t(idx)].m = nm; } });
                }
            } else {
                double nd = std::max(ed.snap, std::round((drag.d0 + mBeat - drag.grab) / ed.snap) * ed.snap);
                nd = std::min(nd, rr->len - rr->notes[size_t(idx)].t);
                if (std::fabs(rr->notes[size_t(idx)].d - nd) > 1e-9)
                    doc.editCoalesced("pr-len", [&](Project& Q) { if (Region* x = Q.region(rid)) x->notes[size_t(idx)].d = nd; });
            }
        }
    }
    if (ImGui::IsItemActive() && ImGui::IsMouseDown(ImGuiMouseButton_Left) && drag.type == 5 && drag.note >= 0) {
        Region* rr = P.region(rid);
        if (rr && drag.note < int(rr->notes.size())) {
            int idx = drag.note;
            const Note& n = rr->notes[size_t(idx)];
            // hauteur d'arrivée : demi-ton sous la souris (Alt : au centième, glissement continu)
            float yc = o.y + (hi - n.m) * rowH + rowH / 2;
            float semi = (yc - mp.y) / rowH;
            float gl = ImGui::GetIO().KeyAlt ? std::round(semi * 100) / 100 : std::round(semi);
            gl = std::clamp(gl, -24.f, 24.f);
            float gs = n.gs;
            if (ImGui::GetIO().KeyShift) gs = float(std::clamp((mBeat - n.t) / std::max(1e-6, n.d), 0.0, 0.95));
            if (std::fabs(gl - n.gl) > 1e-4f || std::fabs(gs - n.gs) > 1e-4f) {
                if (std::lround(gl) != std::lround(n.gl)) audio().audition(inst, std::clamp(n.m + int(std::lround(gl)), 0, 127), 70, 0.15, -1);
                doc.editCoalesced("pr-glide", [&](Project& Q) { if (Region* x = Q.region(rid)) { x->notes[size_t(idx)].gl = gl; x->notes[size_t(idx)].gs = gs; } });
            }
            std::string tip = std::string("Glissement ") + (gl >= 0 ? "+" : "-") + semiStr(gl) + " demi-ton(s) → " + pitchName(std::clamp(n.m + int(std::lround(gl)), 0, 127)) +
                              "\nDébut à " + std::to_string(int(std::lround(gs * 100))) + " % de la note (Maj : déplacer le début, Alt : au centième)";
            ImGui::SetTooltip("%s", tip.c_str());
        }
    }
    if (ImGui::IsItemActive() && ImGui::IsMouseDown(ImGuiMouseButton_Left) && drag.type == 6 && drag.note >= 0) {
        Region* rr = P.region(rid);
        if (rr && drag.note < int(rr->notes.size())) {
            int idx = drag.note;
            const Note& n = rr->notes[size_t(idx)];
            float gs = float(std::clamp((mBeat - n.t) / std::max(1e-6, n.d), 0.0, 0.95));
            if (!ImGui::GetIO().KeyShift) gs = std::round(gs * 20) / 20;   // pas de 5 % (Maj : libre)
            if (std::fabs(gs - n.gs) > 1e-4f)
                doc.editCoalesced("pr-glide", [&](Project& Q) { if (Region* x = Q.region(rid)) x->notes[size_t(idx)].gs = gs; });
            ImGui::SetTooltip("Le glissement commence à %d %% de la note (%s)", int(std::lround(gs * 100)), gs < 0.3f ? "long" : gs > 0.7f ? "court" : "moyen");
        }
        ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
    }
    if (ImGui::IsItemDeactivated()) {
        drag = {};
        doc.endCoalesce();
    }
    if (hov && hitGlideStart >= 0 && drag.type == 0) {
        ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
        ImGui::SetTooltip("Début du glissement : tirer pour l'allonger ou le raccourcir");
    }
    if (hov && hitGlide >= 0 && drag.type == 0) {
        const Note& n = r->notes[size_t(hitGlide)];
        ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNS);
        if (n.gl != 0) ImGui::SetTooltip("Glissement %s%s demi-ton(s) · %s\nTirer : hauteur d'arrivée · double-clic : retirer", n.gl > 0 ? "+" : "-", semiStr(n.gl).c_str(), glide::kCurveNames[n.gc % glide::kCurveCount]);
        if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) && n.gl != 0) {
            int idx = hitGlide;
            doc.edit("Retirer le glissement", [&](Project& Q) { if (Region* x = Q.region(rid)) x->notes[size_t(idx)].gl = 0; });
        }
    }
    if (hov && ImGui::IsMouseClicked(ImGuiMouseButton_Right) && hitGlide >= 0) {
        ed.prSel = {hitGlide};
        ImGui::OpenPopup("##glidectx");
    } else if (hov && ImGui::IsMouseClicked(ImGuiMouseButton_Right) && hitNote >= 0) delNote(hitNote);
    if (ImGui::BeginPopup("##glidectx")) {
        int idx = ed.prSel.empty() ? -1 : ed.prSel[0];
        Region* rr = P.region(rid);
        if (rr && idx >= 0 && idx < int(rr->notes.size())) {
            Note& n = rr->notes[size_t(idx)];
            for (int c = 0; c < glide::kCurveCount; ++c)
                if (ImGui::MenuItem(glide::kCurveNames[c], nullptr, n.gc == c))
                    doc.edit("Courbe du glissement", [&](Project& Q) { if (Region* x = Q.region(rid)) x->notes[size_t(idx)].gc = uint8_t(c); });
            ImGui::Separator();
            if (ImGui::MenuItem("Vers la note suivante"))
                doc.edit("Glissement vers la note suivante", [&](Project& Q) { if (Region* x = Q.region(rid)) glide::toNext(x->notes, idx); });
            if (ImGui::MenuItem("Retirer le glissement"))
                doc.edit("Retirer le glissement", [&](Project& Q) { if (Region* x = Q.region(rid)) x->notes[size_t(idx)].gl = 0; });
        }
        ImGui::EndPopup();
    }
    // G : portamento vers la note suivante ; Maj+G : retirer
    if (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && !ed.prSel.empty() && !ImGui::GetIO().WantTextInput &&
        ImGui::IsKeyPressed(ImGuiKey_G, false) && !ImGui::GetIO().KeyCtrl) {
        std::vector<int> selc = ed.prSel;
        bool rm = ImGui::GetIO().KeyShift;
        doc.edit(rm ? "Retirer les glissements" : "Glissement vers la note suivante", [&](Project& Q) {
            if (Region* x = Q.region(rid))
                for (int k : selc)
                    if (k >= 0 && k < int(x->notes.size())) { if (rm) x->notes[size_t(k)].gl = 0; else glide::toNext(x->notes, k); }
        });
    }
    if (hov && hitEdge && hitGlide < 0 && ed.prTool != 2 && ed.prTool != 3) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);

    // aperçu de la note à poser (crayon)
    if (hov && hitNote < 0 && ed.prTool == 0 && drag.type == 0 && mPitch >= lo && mPitch <= hi && mBeat >= 0) {
        double st = snapDown(mBeat, ed.snap);
        bool ok = st < r->len - 1e-9;
        double d = std::min(ed.noteLen, std::max(ed.snap, r->len - st));
        float x0 = o.x + float(st) * ppb, x1 = o.x + float(st + d) * ppb - 1;
        float y = o.y + (hi - mPitch) * rowH;
        ImU32 gc = ok ? col::rgb(10, 132, 255, 110) : col::rgb(255, 159, 10, 110);
        dl->AddRectFilled(ImVec2(x0, y + 1), ImVec2(x1, y + rowH - 1), gc, 3 * s);
        dl->AddRect(ImVec2(x0, y + 1), ImVec2(x1, y + rowH - 1), ok ? col::accentHi : col::orange, 3 * s, 0, 1.5f);
        std::string tip = pitchName(mPitch) + " · " + rhythmLabel(ed.noteLen) + "\n" + (ok ? posLabel(P, st) : "Hors de la région : allongez-la");
        ImGui::SetTooltip("%s", tip.c_str());
    }
    // suppression au clavier
    if (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && !ed.prSel.empty() &&
        (ImGui::IsKeyPressed(ImGuiKey_Delete) || ImGui::IsKeyPressed(ImGuiKey_Backspace))) {
        std::vector<int> selc = ed.prSel;
        std::sort(selc.rbegin(), selc.rend());
        doc.edit("Effacer les notes", [&](Project& Q) {
            if (Region* x = Q.region(rid))
                for (int k : selc) if (k < int(x->notes.size())) x->notes.erase(x->notes.begin() + k);
        });
        ed.prSel.clear();
    }
    // tête de lecture
    double pos = audio().position() - r->s;
    if (pos >= 0 && pos <= r->len) {
        float x = o.x + float(pos) * ppb;
        dl->AddLine(ImVec2(x, wp.y), ImVec2(x, wp.y + ws.y), IM_COL32_WHITE, 1.5f * s);
    }
    ImGui::EndChild();
    if (laneH > 0) pianoRollLane(*t, *r, keyW, laneH, ppb, gridScrollX);
}

// Couloir sous le piano roll : vélocités (barres à peindre, comme dans les séquenceurs) ou courbe d'expression
// (keyframes et courbes de Bézier de la piste, mêmes clics qu'ailleurs).
void App::pianoRollLane(Track& T, Region& R, float keyW, float laneH, float ppb, float scrollX) {
    float s = theme().scale;
    const bool vel = ed.prLane == "vel";
    const std::string rid = R.id, tid = T.id;
    // étiquette à gauche (sous le clavier)
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 0));
    ImGui::BeginChild("##prlanehd", ImVec2(keyW, laneH), ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleVar();
    {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImVec2 p = ImGui::GetWindowPos();
        dl->AddRectFilled(p, ImVec2(p.x + keyW, p.y + laneH), col::rgb(30, 30, 33));
        ImFont* tf = theme().f.tiny;
        const char* l1 = vel ? "Vélo-" : "Expres-";
        const char* l2 = vel ? "cité" : "sion";
        dl->AddText(tf, tf->FontSize, ImVec2(p.x + 6 * s, p.y + 8 * s), col::ink2, l1);
        dl->AddText(tf, tf->FontSize, ImVec2(p.x + 6 * s, p.y + 8 * s + tf->FontSize), col::ink2, l2);
        if (vel) dl->AddText(tf, tf->FontSize, ImVec2(p.x + 6 * s, p.y + laneH - 6 * s - tf->FontSize), col::ink3, "1–127");
    }
    ImGui::EndChild();
    ImGui::SameLine(0, 0);
    ImGui::SetNextWindowContentSize(ImVec2(float(R.len) * ppb + 120 * s, laneH));
    ImGui::BeginChild("##prlane", ImVec2(0, laneH), ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::SetScrollX(scrollX);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 wp = ImGui::GetWindowPos(), ws = ImGui::GetWindowSize();
    ImVec2 o(wp.x - scrollX, wp.y);
    dl->AddRectFilled(wp, ImVec2(wp.x + ws.x, wp.y + ws.y), col::rgb(24, 24, 27));
    dl->AddLine(wp, ImVec2(wp.x + ws.x, wp.y), col::rgb(0, 0, 0, 160), 2 * s);
    const double bb = doc.P.barBeats();
    for (double b = 0; b <= R.len + 1e-9; b += 1) {
        float x = o.x + float(b) * ppb;
        if (x < wp.x - 2 || x > wp.x + ws.x + 2) continue;
        dl->AddLine(ImVec2(x, wp.y), ImVec2(x, wp.y + ws.y), std::fmod(b, bb) < 1e-6 ? col::rgb(255, 255, 255, 30) : col::rgb(255, 255, 255, 10));
    }
    const ImVec2 a(o.x, wp.y), b(o.x + float(R.len) * ppb + 120 * s, wp.y + laneH);
    if (!vel) {
        exprCurve(tid, ed.prLane, a, b, o.x - float(R.s) * ppb, ppb);
    } else {
        const float y0 = wp.y + 8 * s, y1 = wp.y + laneH - 6 * s;
        auto Yv = [&](int v) { return y1 - float(v - 1) / 126.f * (y1 - y0); };
        for (int g : {1, 64, 127}) dl->AddLine(ImVec2(wp.x, Yv(g)), ImVec2(wp.x + ws.x, Yv(g)), col::rgb(255, 255, 255, g == 64 ? 18 : 10));
        ImU32 tc = hexColor(effectiveTrackColor(doc.P, T));
        auto isSel = [&](int i) { return std::find(ed.prSel.begin(), ed.prSel.end(), i) != ed.prSel.end(); };
        for (size_t i = 0; i < R.notes.size(); ++i) {
            const Note& n = R.notes[i];
            float x = o.x + float(n.t) * ppb + 1 * s;
            if (x < wp.x - 8 || x > wp.x + ws.x + 8) continue;
            bool sl = isSel(int(i));
            ImU32 c = sl ? col::accentHi : mixColor(tc, IM_COL32_WHITE, 0.2f);
            float yt = Yv(n.v);
            dl->AddRectFilled(ImVec2(x - 1.5f * s, yt), ImVec2(x + 1.5f * s, y1), (c & 0x00ffffff) | 0xB0000000u);
            dl->AddCircleFilled(ImVec2(x, yt), 3.5f * s, c);
            dl->AddCircle(ImVec2(x, yt), 3.5f * s, IM_COL32(0, 0, 0, 140), 0, 1 * s);
        }
        ImGui::SetCursorScreenPos(a);
        ImGui::InvisibleButton("##velbtn", ImVec2(std::max(1.f, b.x - a.x), laneH));
        static float lastX = 0;
        ImVec2 mp = ImGui::GetIO().MousePos;
        if (ImGui::IsItemActivated()) lastX = mp.x;
        if (ImGui::IsItemActive()) {
            // peindre : toutes les notes balayées depuis le cadre précédent (les notes sélectionnées seulement, s'il y en a)
            float xa = std::min(lastX, mp.x) - 4 * s, xb = std::max(lastX, mp.x) + 4 * s;
            int v = std::clamp(int(std::lround(1 + (y1 - mp.y) / (y1 - y0) * 126)), 1, 127);
            std::vector<int> hit;
            for (size_t i = 0; i < R.notes.size(); ++i) {
                float x = o.x + float(R.notes[i].t) * ppb + 1 * s;
                if (x >= xa && x <= xb && (ed.prSel.empty() || isSel(int(i))) && R.notes[i].v != v) hit.push_back(int(i));
            }
            if (!hit.empty())
                doc.editCoalesced("vel" + rid, [&](Project& Q) {
                    if (Region* x = Q.region(rid))
                        for (int i : hit) if (i < int(x->notes.size())) x->notes[size_t(i)].v = v;
                });
            ImGui::SetTooltip("Vélocité %d", v);
            lastX = mp.x;
        }
        if (ImGui::IsItemDeactivated()) doc.endCoalesce();
        if (ImGui::IsItemHovered() && !ImGui::IsItemActive()) ImGui::SetTooltip("Glisser : peindre les vélocités%s", ed.prSel.empty() ? "" : " (notes sélectionnées)");
    }
    // tête de lecture
    double pos = audio().position() - R.s;
    if (pos >= 0 && pos <= R.len) {
        float x = o.x + float(pos) * ppb;
        dl->AddLine(ImVec2(x, wp.y), ImVec2(x, wp.y + ws.y), IM_COL32_WHITE, 1.5f * s);
    }
    ImGui::EndChild();
}

// ======================================================================== Partition
namespace {
// glyphes SMuFL (police Bravura)
constexpr ImWchar G_GCLEF = 0xE050, G_FCLEF = 0xE062, G_WHOLE = 0xE0A2, G_HALF = 0xE0A3, G_BLACK = 0xE0A4;
constexpr ImWchar G_FLAG8U = 0xE240, G_FLAG8D = 0xE241, G_FLAG16U = 0xE242, G_FLAG16D = 0xE243;
constexpr ImWchar G_FLAT = 0xE260, G_SHARP = 0xE262, G_DOT = 0xE1E7, G_TS0 = 0xE080;

std::string utf8(ImWchar c) {
    std::string s;
    if (c < 0x80) s += char(c);
    else if (c < 0x800) { s += char(0xC0 | (c >> 6)); s += char(0x80 | (c & 0x3F)); }
    else { s += char(0xE0 | (c >> 12)); s += char(0x80 | ((c >> 6) & 0x3F)); s += char(0x80 | (c & 0x3F)); }
    return s;
}

// dessine un glyphe Bravura dont l'origine (ligne de base) est en (x, y)
void glyph(ImDrawList* dl, ImWchar c, float x, float y, float sp, ImU32 colr) {
    // Bravura : cadratin = 4 interlignes ; hauteur de ligne ImGui = 4,024 cadratins ; ligne de base au milieu
    ImFont* f = theme().f.music;
    float size = sp * 4 * 4.024f;
    std::string u = utf8(c);
    dl->AddText(f, size, ImVec2(x, y - size * 0.5f), colr, u.c_str());
}

int diatonic(int midi, bool flats, int* acc) {
    int pc = ((midi % 12) + 12) % 12;
    static const int sh[] = {0, 0, 1, 1, 2, 3, 3, 4, 4, 5, 5, 6}, shA[] = {0, 1, 0, 1, 0, 0, 1, 0, 1, 0, 1, 0};
    static const int fl[] = {0, 1, 1, 2, 2, 3, 4, 4, 5, 5, 6, 6}, flA[] = {0, -1, 0, -1, 0, 0, -1, 0, -1, 0, -1, 0};
    *acc = flats ? flA[pc] : shA[pc];
    return 7 * (midi / 12 - 1) + (flats ? fl[pc] : sh[pc]);
}

int midiFromDiatonic(int d, int acc) {
    static const int pcs[] = {0, 2, 4, 5, 7, 9, 11};
    int oct = int(std::floor(d / 7.0));
    int st = d - oct * 7;
    return 12 * (oct + 1) + pcs[st] + acc;
}
}  // namespace

// Saisie de la partition : valeurs (notes / silences, points, triolets, liaisons) note à note, ou motifs
// rythmiques complets avec leurs hauteurs (rhythm_input.hpp), aperçu fantôme avant insertion, écoute,
// curseur de saisie au clavier (2–7 : valeurs, lettres : hauteurs, 0 : silence, flèches, retour arrière).
namespace {
constexpr ImWchar G_REST[] = {0xE4E3, 0xE4E4, 0xE4E5, 0xE4E6, 0xE4E7, 0xE4E8, 0xE4E9};   // pause → 64e de soupir
const int kDens[] = {1, 2, 4, 8, 16, 32};

ImWchar restGlyph(double beats) {
    if (beats >= 3.9) return G_REST[0];
    if (beats >= 1.9) return G_REST[1];
    if (beats >= 0.9) return G_REST[2];
    if (beats >= 0.45) return G_REST[3];
    if (beats >= 0.2) return G_REST[4];
    if (beats >= 0.1) return G_REST[5];
    return G_REST[6];
}

// bouton de palette dessiné avec un glyphe musical
bool glyphButton(const char* id, ImWchar g, bool active, const char* tip, bool rest) {
    float s = theme().scale;
    ImVec2 sz(30 * s, 34 * s);
    ImVec2 a = ImGui::GetCursorScreenPos();
    bool pressed = ImGui::InvisibleButton(id, sz);
    bool hov = ImGui::IsItemHovered();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 b(a.x + sz.x, a.y + sz.y);
    dl->AddRectFilled(a, b, active ? col::segOn : hov ? col::rgb(255, 255, 255, 30) : col::rgb(255, 255, 255, 12), 6 * s);
    float sp = 4.6f * s;
    ImU32 c = active ? IM_COL32_WHITE : col::ink;
    if (rest) {
        float y = a.y + sz.y / 2 - (g == G_REST[0] ? 0.8f * sp : 0);
        glyph(dl, g, a.x + sz.x / 2 - 0.7f * sp, y, sp, c);
    } else {
        // note isolée composée : tête + hampe + crochets (index de valeur dans g : 0 ronde … 5 triple croche)
        int v = int(g);
        float x = a.x + sz.x / 2 - 0.9f * sp, y = b.y - 1.5f * sp;
        if (v == 0) y = a.y + sz.y / 2;
        glyph(dl, v == 0 ? G_WHOLE : v == 1 ? G_HALF : G_BLACK, x, y, sp, c);
        if (v > 0) {
            float sx = x + 1.18f * sp - 0.06f * sp, ey = y - 3.5f * sp;
            dl->AddLine(ImVec2(sx, y), ImVec2(sx, ey), c, std::max(1.f, 0.12f * sp));
            if (v >= 3) glyph(dl, v == 3 ? G_FLAG8U : v == 4 ? G_FLAG16U : ImWchar(0xE244), sx - 0.06f * sp, ey, sp, c);
        }
    }
    if (hov && tip) ImGui::SetTooltip("%s", tip);
    return pressed;
}
}  // namespace

void App::scorePanel() {
    float s = theme().scale;
    Project& P = doc.P;
    Track* t = nullptr;
    Region* r = doc.selRegion.empty() ? nullptr : P.region(doc.selRegion, &t);

    // ------------------------------------------------ palette : valeurs, silences, points, triolet, liaison
    rin::Value cur;
    cur.den = kDens[std::clamp(ed.scoreDur, 0, 5)];
    cur.dots = ed.scoreDots;
    cur.tuplet = ed.scoreTuplet;
    cur.rest = ed.scoreRest;
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(3 * s, ImGui::GetStyle().ItemSpacing.y));
    static const char* keysTip[] = {"7", "6", "5", "4", "3", "2"};
    for (int i = 0; i < 6; ++i) {
        ImGui::PushID(i);
        std::string tip = std::string(ed.scoreRest ? kDurs[i].rest : kDurs[i].name) + " (touche " + keysTip[i] + ")";
        if (glyphButton("v", ed.scoreRest ? G_REST[i] : ImWchar(i), ed.scoreDur == i, tip.c_str(), ed.scoreRest)) ed.scoreDur = i;
        ImGui::PopID();
        ImGui::SameLine();
    }
    ImGui::SameLine(0, 8 * s);
    if (glyphButton("rest", G_REST[2], ed.scoreRest, "Silences (touche 0 : poser un silence au curseur)", true)) ed.scoreRest = !ed.scoreRest;
    ImGui::SameLine();
    ImGui::PopStyleVar();
    float bh = 34 * s;
    ImGui::SameLine(0, 8 * s);
    if (pillButton(ed.scoreDots == 2 ? "··" : "·", ed.scoreDots > 0, "Pointée / double pointée (touche .)")) ed.scoreDots = (ed.scoreDots + 1) % 3;
    ImGui::SameLine(0, 3 * s);
    if (pillButton("3", ed.scoreTuplet == 3, "Triolet : 3 valeurs dans le temps de 2 (touche T)")) ed.scoreTuplet = ed.scoreTuplet == 3 ? 0 : 3;
    ImGui::SameLine(0, 3 * s);
    if (pillButton("Liaison", ed.scoreTie, "Lier à la note précédente de même hauteur (touche L)")) ed.scoreTie = !ed.scoreTie;
    ImGui::SameLine(0, 8 * s);
    if (pillButton("♯", ed.scoreAcc == 1, "Dièse")) ed.scoreAcc = ed.scoreAcc == 1 ? 0 : 1;
    ImGui::SameLine(0, 3 * s);
    if (pillButton("♭", ed.scoreAcc == -1, "Bémol")) ed.scoreAcc = ed.scoreAcc == -1 ? 0 : -1;
    ImGui::SameLine(0, 10 * s);
    static const char* inputs[] = {"Note à note", "Motif rythmique"};
    ImGui::SetNextItemWidth(250 * s);
    skeuo::segmented("scin", inputs, 2, &ed.scoreInput);
    (void)bh;
    ImGui::SameLine(0, 22 * s);
    sx::scoreMenu(*this, r ? r->id : std::string(), ed.scoreCaret);
    if (r) {   // solo par portée : clé de Sol (main droite) ou clé de Fa (main gauche)
        Track* ow = nullptr;
        if (doc.P.region(r->id, &ow) && ow) {
            ImGui::SameLine(0, 14 * s);
            montage_ui::handsControl(*this, ow->id);
            ImGui::SameLine(0, 8 * s);
            if (pillButton("Vélocité", ed.scoreVel, "Courbe de vélocité sous la portée : glisser pour dessiner les nuances")) ed.scoreVel = !ed.scoreVel;
        }
    }
    panels.headerButtons(P_Score);

    // ------------------------------------------------ groupes rythmiques (dessinés en petite notation) : un clic choisit le
    // groupe, puis chaque clic sur la portée le pose en entier (mode « Motif rythmique »)
    {
        static const char* kGroups[] = {"8 8", "8 8 8 8", "16 16 16 16", "8 16 16", "16 16 8", "16 8 16", "8. 16", "16 8.",
                                        "t8 t8 t8", "t16 t16 t16", "t4 t4 t4", "t8 t4", "x16 x16 x16 x16 x16 x16", "q16 q16 q16 q16 q16",
                                        "16. 32", "32 32 32 32", "4 8 8", "r8 8", "r16 16 16 16", "8 16 16 8"};
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(3 * s, 3 * s));
        const float gw = 50 * s, gh = 36 * s;
        float avail = ImGui::GetContentRegionAvail().x;
        float used = 0;
        for (int gi = 0; gi < int(IM_ARRAYSIZE(kGroups)); ++gi) {
            rin::Rhythm gr = rin::parseRhythm(kGroups[gi]);
            if (gr.vals.empty()) continue;
            float w = std::max(gw, (14 + 11 * float(gr.vals.size())) * s);
            if (gi > 0) {
                if (used + w + 3 * s < avail) ImGui::SameLine();
                else used = 0;
            }
            used += w + 3 * s;
            ImGui::PushID(gi);
            bool sel = ed.scoreInput == 1 && std::string(ed.scorePattern) == kGroups[gi];
            if (ImGui::InvisibleButton("g", ImVec2(w, gh))) {
                std::snprintf(ed.scorePattern, sizeof ed.scorePattern, "%s", kGroups[gi]);
                ed.scoreInput = 1;
            }
            const bool hv = ImGui::IsItemHovered();
            ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
            ImDrawList* gd = ImGui::GetWindowDrawList();
            gd->AddRectFilled(a, b, sel ? col::rgb(252, 246, 230) : hv ? col::rgb(236, 230, 214) : col::rgb(222, 216, 200), 7 * s);
            if (sel) gd->AddRect(a, b, col::accent, 7 * s, 0, 2 * s);
            // mini-portée : têtes, hampes en haut, barres selon les valeurs, chiffre du n-olet
            const ImU32 k = col::rgb(30, 28, 26);
            const float hy = b.y - 10 * s, top = a.y + 9 * s, n = float(gr.vals.size());
            const float x0 = a.x + 10 * s, dx = (w - 22 * s) / std::max(1.f, n - 1);
            std::vector<float> xs;
            for (size_t q = 0; q < gr.vals.size(); ++q) {
                const auto& v = gr.vals[q];
                float x = n > 1 ? x0 + dx * float(q) : (a.x + b.x) / 2 - 3 * s;
                xs.push_back(x);
                if (v.rest) {   // silence : petit crochet de soupir
                    gd->AddLine(ImVec2(x - 1 * s, hy - 12 * s), ImVec2(x + 3 * s, hy - 7 * s), k, 1.4f * s);
                    gd->AddLine(ImVec2(x + 3 * s, hy - 7 * s), ImVec2(x - 1 * s, hy - 3 * s), k, 1.4f * s);
                    gd->AddCircleFilled(ImVec2(x - 1 * s, hy - 12 * s), 1.6f * s, k);
                    continue;
                }
                if (v.den <= 2) gd->AddEllipse(ImVec2(x, hy), ImVec2(3.6f * s, 2.6f * s), k, -0.35f, 16, 1.3f * s);
                else gd->AddEllipseFilled(ImVec2(x, hy), ImVec2(3.6f * s, 2.6f * s), k, -0.35f, 16);
                if (v.den >= 2) gd->AddLine(ImVec2(x + 3.2f * s, hy - 0.5f * s), ImVec2(x + 3.2f * s, top), k, 1.1f * s);
                if (v.dots) gd->AddCircleFilled(ImVec2(x + 6.5f * s, hy - 1 * s), 1.1f * s, k);
            }
            // barres : entre notes consécutives (non silences) de valeur ≥ croche
            auto lv = [](const rin::Value& v) { return v.rest ? 0 : v.den >= 32 ? 3 : v.den >= 16 ? 2 : v.den >= 8 ? 1 : 0; };
            for (int L2 = 1; L2 <= 3; ++L2)
                for (size_t q = 0; q < gr.vals.size(); ++q) {
                    if (lv(gr.vals[q]) < L2) continue;
                    bool nx = q + 1 < gr.vals.size() && lv(gr.vals[q + 1]) >= L2;
                    bool pv = q > 0 && lv(gr.vals[q - 1]) >= L2;
                    float y = top + float(L2 - 1) * 3.6f * s, sx = xs[q] + 3.2f * s;
                    bool alone = true;
                    for (size_t z = 0; z < gr.vals.size(); ++z) if (z != q && lv(gr.vals[z]) >= 1) alone = false;
                    if (alone) {   // note seule : crochets
                        gd->AddLine(ImVec2(sx, y), ImVec2(sx + 4 * s, y + 5 * s), k, 1.4f * s);
                        continue;
                    }
                    if (nx) gd->AddRectFilled(ImVec2(sx, y), ImVec2(xs[q + 1] + 3.2f * s, y + 2.2f * s), k);
                    else if (!pv) {
                        bool right = q + 1 < gr.vals.size() && lv(gr.vals[q + 1]) >= 1;
                        float w2 = 5 * s;
                        gd->AddRectFilled(ImVec2(right ? sx : sx - w2, y), ImVec2(right ? sx + w2 : sx, y + 2.2f * s), k);
                    }
                }
            if (gr.vals[0].tuplet) {
                char tb[4];
                std::snprintf(tb, sizeof tb, "%d", gr.vals[0].tuplet);
                ImFont* tf = theme().f.tiny;
                ImVec2 tsz = tf->CalcTextSizeA(tf->FontSize, 100, 0, tb);
                gd->AddText(tf, tf->FontSize, ImVec2((a.x + b.x) / 2 - tsz.x / 2, a.y + 0.5f * s), k, tb);
            }
            if (hv) {
                const char* nm = kGroups[gi];
                for (auto& pt : rin::patterns()) if (std::string(pt.text) == kGroups[gi]) nm = pt.name;
                ImGui::SetTooltip("%s  (%s)\nClic : choisir ce groupe, puis cliquer sur la portée pour le poser", nm, kGroups[gi]);
            }
            ImGui::PopID();
        }
        ImGui::PopStyleVar();
    }

    // ------------------------------------------------ motif rythmique + hauteurs
    rin::Rhythm rhythm = rin::parseRhythm(ed.scorePattern);
    int prevPitch = ed.scoreLastPitch;
    rin::Pitches pitches = rin::parsePitches(ed.scorePitches, prevPitch);
    static const char* modes[] = {"Remplacer", "Insérer", "Superposer"};
    if (ed.scoreInput == 1) {
        ImGui::SetNextItemWidth(170 * s);
        if (ImGui::BeginCombo("##pat", "Motifs…", ImGuiComboFlags_HeightLarge)) {
            for (auto& p : rin::patterns()) {
                std::string lab = std::string(p.name) + "   " + p.text;
                if (ImGui::Selectable(lab.c_str())) std::snprintf(ed.scorePattern, sizeof ed.scorePattern, "%s", p.text);
            }
            ImGui::EndCombo();
        }
        ImGui::SameLine();
        ImGui::SetNextItemWidth(190 * s);
        ImGui::InputTextWithHint("##ptxt", "Rythme : 8 8 4 r4 t8 t8 t8", ed.scorePattern, sizeof ed.scorePattern);
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("1 ronde · 2 blanche · 4 noire · 8 croche · 16 double · 32 triple\n"
                              ". pointée · r silence · t triolet · q quintolet · x sextolet · ~ liaison\n"
                              "Exemple : 4. 8 r8 t16 t16 t16 2~8");
        if (ImGui::IsItemDeactivatedAfterEdit() || ImGui::IsItemActive()) {}
        ImGui::SameLine();
        if (ImGui::Button("+ valeur")) {   // ajoute la valeur de la palette au motif
            std::string add = rin::toText({cur});
            std::string txt = ed.scorePattern;
            if (!txt.empty() && txt.back() != ' ') txt += ' ';
            txt += add;
            std::snprintf(ed.scorePattern, sizeof ed.scorePattern, "%s", txt.c_str());
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Ajouter la valeur choisie dans la palette à la fin du motif");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(200 * s);
        ImGui::InputTextWithHint("##pitch", "Hauteurs : do4 mi sol [do mi sol]", ed.scorePitches, sizeof ed.scorePitches);
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Notes à poser sur le rythme, dans l'ordre (reprises en boucle) :\n"
                              "do ré mi fa sol la si · C D E F G A B · # ♯ b ♭ · octave (do4 = Do central)\n"
                              "sans octave : la plus proche · 60 (MIDI) · [do mi sol] accord · _ même note\n"
                              "Vide : toutes les notes à la hauteur pointée par la souris.");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(230 * s);
        skeuo::segmented("scmode", modes, 3, &ed.scoreMode);
        ImGui::SameLine();
        ImGui::Checkbox("Gamme", &ed.scoreScale);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Ajuster chaque hauteur à la gamme du projet");
        ImGui::SameLine();
        ImGui::Checkbox("Allonger", &ed.scoreExtend);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Allonger la région si le motif dépasse sa fin");
        double tb = rin::totalBeats(rhythm.vals);
        if (!rhythm.error.empty()) ImGui::TextColored(ImVec4(1, 0.45f, 0.4f, 1), "%s", rhythm.error.c_str());
        else if (!pitches.error.empty()) ImGui::TextColored(ImVec4(1, 0.45f, 0.4f, 1), "%s", pitches.error.c_str());
        else {
            int sounding = 0;
            for (auto& v : rhythm.vals) sounding += !v.rest && !v.tie;
            char b[200];
            std::snprintf(b, sizeof b, "%zu valeur(s), %d note(s) · %.4g temps · %s", rhythm.vals.size(), sounding, tb / (4.0 / P.tsDen),
                          pitches.groups.empty() ? "hauteur : celle de la souris" : (std::to_string(pitches.groups.size()) + " hauteur(s)").c_str());
            ImGui::TextDisabled("%s · clic : poser à la souris · Inser : poser au curseur", b);
        }
    } else {
        ImGui::TextDisabled("Clic : poser · Maj+clic : accord · clic droit : effacer · clavier : 2–7 valeurs, lettres A–G hauteurs, 0 silence, "
                            ". point, T triolet, ←/→ curseur, ↑/↓ demi-ton (Ctrl : octave), ⌫ effacer");
    }

    if (!r) {
        ImGui::Dummy(ImVec2(1, 30 * s));
        ImGui::TextDisabled("Sélectionnez une région dans « Pistes » pour l'afficher en partition.");
        return;
    }
    const Instrument* in = catalog().inst(t->inst);
    bool drums = in && in->drum;
    if (drums) {
        ImGui::Dummy(ImVec2(1, 30 * s));
        ImGui::TextDisabled("Notation de batterie : éditez cette région dans le piano roll.");
        return;
    }
    if (ed.scoreCaretRegion != r->id) { ed.scoreCaretRegion = r->id; ed.scoreCaret = -1; }
    double avgM = 0;
    for (auto& n : r->notes) avgM += n.m;
    avgM = r->notes.empty() ? 67 : avgM / double(r->notes.size());
    bool treble = avgM >= 57;
    const int bot = treble ? 30 : 18;   // degré diatonique de la ligne du bas (Mi4 / Sol2)
    bool flats = ed.scoreAcc == -1 || P.keyRoot == 5 || P.keyRoot == 10 || P.keyRoot == 3 || P.keyRoot == 8 || P.keyRoot == 1;
    std::string rid = r->id, inst = t->inst;
    const double bb = P.barBeats();
    bool minor = P.keyMode == "min";

    // insertion (commune à la souris, au bouton et au clavier) ; renvoie la fin du motif posé
    auto doInsert = [&](const rin::Built& B, const char* label, rin::Mode mode) {
        double need = 0;
        doc.edit(label, [&](Project& Q) {
            Region* x = Q.region(rid);
            if (!x) return;
            std::vector<rin::NoteV> v;
            for (auto& n : x->notes) v.push_back({n.t, n.d, n.m, n.v});
            need = rin::apply(v, B, mode);
            if (need > x->len + 1e-9 && ed.scoreExtend) {
                x->len = std::ceil(need / bb - 1e-9) * bb;
                if (!x->loop) x->ll = x->len;
            }
            x->notes.clear();
            for (auto& n : v)
                if (n.t < x->len - 1e-9) x->notes.push_back({n.t, std::min(n.d, x->len - n.t), n.m, n.v});
        });
        ed.scoreCaret = B.end;
        if (!B.notes.empty()) ed.scoreLastPitch = B.notes.back().m;
        // écoute des notes posées
        std::vector<Audio::SeqEv> evs;
        for (auto& n : B.notes) evs.push_back({n.t - B.start, n.d, n.m, n.v, 0});
        if (!evs.empty()) audio().playSeq(evs, P.bpm, B.end - B.start + 0.25, inst);
        return B.end;
    };
    auto groupsWith = [&](int hoverMidi) {
        std::vector<rin::Group> g = pitches.groups;
        if (g.empty()) g.push_back({hoverMidi});
        if (ed.scoreScale)
            for (auto& x : g)
                for (auto& m : x) m = rin::snapToScale(m, P.keyRoot, minor);
        return g;
    };
    auto singleValue = [&](int midi, double st, bool chord) {
        rin::Value v = cur;
        v.tie = false;
        std::vector<rin::Group> g;
        if (!v.rest) g.push_back({ed.scoreScale ? rin::snapToScale(midi, P.keyRoot, minor) : midi});
        rin::Built B = rin::build({v}, g, st);
        if (ed.scoreTie && !v.rest && !g.empty()) {
            // liaison : prolonge la note précédente de même hauteur qui finit exactement ici
            int m = g[0][0];
            bool tied = false;
            doc.edit("Lier la note", [&](Project& Q) {
                Region* x = Q.region(rid);
                if (!x) return;
                for (auto& n : x->notes)
                    if (n.m == m && std::fabs(n.t + n.d - st) < 1e-6) { n.d += v.beats(); tied = true; break; }
                if (tied && st + v.beats() > x->len && ed.scoreExtend) x->len = std::ceil((st + v.beats()) / bb - 1e-9) * bb;
            });
            if (tied) { ed.scoreCaret = st + v.beats(); return; }
            doc.undo();   // aucune note à lier : annule le point d'annulation vide et pose une note normale
        }
        doInsert(B, v.rest ? "Poser un silence" : "Poser une note", chord ? rin::Mode::Merge : v.rest ? rin::Mode::Replace : rin::Mode(ed.scoreMode));
    };

    ImGui::BeginChild("##score", ImVec2(0, 0), ImGuiChildFlags_None, ImGuiWindowFlags_None);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 ws = ImGui::GetWindowSize();
    ImVec2 o = ImGui::GetCursorScreenPos();
    float sp = 9 * s;                  // interligne
    int nBars = std::max(1, int(std::ceil(r->len / bb - 1e-9)));
    float clefW = 5.5f * sp, marginL = 14 * s, marginR = 14 * s;
    float lineW = ws.x - marginL - marginR - ImGui::GetStyle().ScrollbarSize;
    int perLine = std::clamp(int((lineW - clefW) / (30 * sp)), 1, 6);
    float barW = (lineW - clefW) / perLine;
    float sysH = (ed.scoreVel ? 19.5f : 15.f) * sp;   // + courbe de vélocité sous la portée
    int nLines = (nBars + perLine - 1) / perLine;
    float paperH = nLines * sysH + 4 * sp;
    {
        ImVec2 pa(o.x + 6 * s, o.y + 2 * s), pb(o.x + ws.x - 6 * s - ImGui::GetStyle().ScrollbarSize, o.y + paperH);
        skeuo::dropShadow(dl, pa, pb, 3 * s, 10 * s, 0.8f);
        skeuo::material(dl, skeuo::Mat::Paper, pa, pb, col::rgb(252, 248, 236), 3 * s, s);
        dl->AddRectFilledMultiColor(pa, ImVec2(pb.x, pa.y + 18 * s), IM_COL32(0, 0, 0, 14), IM_COL32(0, 0, 0, 14), IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 0));
        dl->AddRect(pa, pb, IM_COL32(0, 0, 0, 60), 3 * s);
    }
    ImU32 ink = col::rgb(28, 28, 30);
    auto lineY = [&](int line) { return o.y + 2 * sp + line * sysH + 5 * sp; };            // ligne du haut
    auto posY = [&](int line, int pos) { return lineY(line) + 4 * sp - pos * sp / 2; };    // pos 0 = ligne du bas
    auto barX = [&](int bar) { return o.x + marginL + clefW + (bar % perLine) * barW; };
    for (int L = 0; L < nLines; ++L) {
        float y0 = lineY(L), x0 = o.x + marginL, x1 = barX(0) + perLine * barW;
        for (int k = 0; k < 5; ++k) dl->AddLine(ImVec2(x0, y0 + k * sp), ImVec2(x1, y0 + k * sp), ink, 1.f);
        glyph(dl, treble ? G_GCLEF : G_FCLEF, x0 + 0.6f * sp, y0 + (treble ? 3 : 1) * sp, sp, ink);
        if (L == 0) {
            glyph(dl, ImWchar(G_TS0 + P.tsNum % 10), x0 + 3.6f * sp, y0 + 1 * sp, sp, ink);
            glyph(dl, ImWchar(G_TS0 + P.tsDen % 10), x0 + 3.6f * sp, y0 + 3 * sp, sp, ink);
        }
        for (int b = 0; b <= perLine; ++b) {
            int bar = L * perLine + b;
            if (bar > nBars) break;
            float x = b == perLine ? x1 : barX(L * perLine + b);
            if (b == 0) continue;
            dl->AddLine(ImVec2(x, y0), ImVec2(x, y0 + 4 * sp), ink, bar == nBars ? 2.5f : 1.f);
        }
        char num[16];
        std::snprintf(num, sizeof num, "%d", L * perLine + 1);
        smallText(dl, ImVec2(x0, y0 - 2.4f * sp), col::rgb(120, 120, 128), num);
    }
    auto noteX = [&](double beat) {
        int bar = std::clamp(int(std::floor(beat / bb + 1e-9)), 0, nBars - 1);
        double inb = beat - bar * bb;
        return barX(bar) + 1.2f * sp + float(inb / bb) * (barW - 2.4f * sp);
    };
    auto lineOf = [&](double beat) { return std::clamp(int(std::floor(beat / bb + 1e-9)), 0, nBars - 1) / perLine; };
    // reprises (1re / 2e fois) : barres de reprise et crochets au-dessus de la portée
    for (auto& v : montage::voltas(P)) {
        const double ls = v.s - r->s, le = v.e - r->s, l1 = le - v.v1, l2 = le + v.v1;
        if (l2 <= 0 || ls >= nBars * bb) continue;
        auto barLine = [&](double beat, bool start) {   // x et ligne d'une barre de mesure
            int bar = int(std::lround(beat / bb));
            if (!start && bar > 0 && bar % perLine == 0) return std::pair<float, int>(barX(bar - 1) + barW, (bar - 1) / perLine);
            bar = std::clamp(bar, 0, nBars);
            return std::pair<float, int>(bar >= nBars ? barX(nBars - 1) + barW : barX(bar), std::min(bar, nBars - 1) / perLine);
        };
        auto repeatSign = [&](double beat, bool start) {
            if (beat < -1e-9 || beat > nBars * bb + 1e-9) return;
            auto [x, L] = barLine(beat, start);
            float y0 = lineY(L), dir = start ? 1.f : -1.f;
            dl->AddLine(ImVec2(x, y0), ImVec2(x, y0 + 4 * sp), ink, 3.f * s);
            dl->AddLine(ImVec2(x + dir * 0.5f * sp, y0), ImVec2(x + dir * 0.5f * sp, y0 + 4 * sp), ink, 1.f);
            for (float k : {1.5f, 2.5f}) dl->AddCircleFilled(ImVec2(x + dir * 0.95f * sp, y0 + k * sp), 0.22f * sp, ink);
        };
        auto bracket = [&](double a0, double a1, const char* lab, bool closed) {
            int b0 = std::max(0, int(std::floor(a0 / bb + 1e-9))), b1 = std::min(nBars, int(std::ceil(a1 / bb - 1e-9)));
            for (int b = b0; b < b1; ++b) {
                float x0 = barX(b) + (b == b0 ? 0.3f * sp : 0), x1 = barX(b) + barW - (b == b1 - 1 && closed ? 0.3f * sp : 0);
                float y = lineY(b / perLine) - 2.4f * sp;
                dl->AddLine(ImVec2(x0, y), ImVec2(x1, y), ink, 1.2f * s);
                if (b == b0) {
                    dl->AddLine(ImVec2(x0, y), ImVec2(x0, y + 1.4f * sp), ink, 1.2f * s);
                    smallText(dl, ImVec2(x0 + 0.4f * sp, y + 0.15f * sp), ink, lab);
                }
                if (b == b1 - 1 && closed) dl->AddLine(ImVec2(x1, y), ImVec2(x1, y + 1.4f * sp), ink, 1.2f * s);
            }
        };
        if (ls > 1e-9) repeatSign(ls, true);
        repeatSign(le, false);
        bracket(l1, le, "1.", true);
        bracket(le, l2, "2.", false);
    }
    auto drawNote = [&](double beat, double dur, int midi, ImU32 c, int accOverride, bool forceAcc, bool beamed = false) {
        int acc = 0;
        int d = diatonic(midi, flats, &acc);
        if (forceAcc) acc = accOverride;
        int pos = d - bot;
        int L = lineOf(beat);
        float x = noteX(beat), y = posY(L, pos);
        float headW = 1.18f * sp;
        for (int l = -2; l >= pos; l -= 2) dl->AddLine(ImVec2(x - 0.4f * sp, posY(L, l)), ImVec2(x + headW + 0.4f * sp, posY(L, l)), c, 1.2f);
        for (int l = 10; l <= pos; l += 2) dl->AddLine(ImVec2(x - 0.4f * sp, posY(L, l)), ImVec2(x + headW + 0.4f * sp, posY(L, l)), c, 1.2f);
        if (acc) glyph(dl, acc > 0 ? G_SHARP : G_FLAT, x - 1.3f * sp, y, sp, c);
        rin::Shape sh = rin::classify(dur);
        double base = sh.base;
        ImWchar head = base >= 3.9 ? G_WHOLE : base >= 1.9 ? G_HALF : G_BLACK;
        glyph(dl, head, x, y, sp, c);
        bool up = pos < 4;
        if (head != G_WHOLE && !beamed) {   // note ligaturée : hampe et barres tracées avec son groupe
            float sx = up ? x + headW - 0.06f * sp : x + 0.06f * sp;
            float ey = up ? y - 3.5f * sp : y + 3.5f * sp;
            dl->AddLine(ImVec2(sx, y), ImVec2(sx, ey), c, 0.12f * sp);
            if (base < 0.9) {
                ImWchar f = base < 0.2 ? (up ? 0xE244 : 0xE245) : base < 0.4 ? (up ? G_FLAG16U : G_FLAG16D) : (up ? G_FLAG8U : G_FLAG8D);
                glyph(dl, f, sx - 0.06f * sp, ey, sp, c);
            }
            if (sh.tuplet) {
                char tb[4];
                std::snprintf(tb, sizeof tb, "%d", sh.tuplet);
                ImFont* tf = theme().f.tiny;
                dl->AddText(tf, tf->FontSize, ImVec2(sx - 0.3f * sp, up ? ey - tf->FontSize - 0.2f * sp : ey + 0.2f * sp), c, tb);
            }
        }
        for (int k = 0; k < sh.dots; ++k)
            dl->AddCircleFilled(ImVec2(x + headW + (0.55f + 0.5f * k) * sp, y - (pos % 2 == 0 ? sp * 0.5f : 0)), 0.17f * sp, c);
    };
    auto drawRest = [&](double beat, double beats, ImU32 c, bool fullBar) {
        int L = lineOf(beat);
        ImWchar g = fullBar ? G_REST[0] : restGlyph(beats);
        float x = fullBar ? barX(std::clamp(int(std::floor(beat / bb + 1e-9)), 0, nBars - 1)) + barW / 2 - 0.6f * sp : noteX(beat);
        float y = g == G_REST[0] ? posY(L, 6) : posY(L, 4);
        glyph(dl, g, x, y, sp, c);
    };

    // ligatures : croches et valeurs plus brèves d'un même temps (ou d'un même n-olet) reliées par des barres
    std::vector<char> beamedNote(r->notes.size(), 0);
    {
        struct On { double t, base, span; int tuplet, lo, hi, line; float x; std::vector<size_t> idx; };
        std::vector<size_t> order(r->notes.size());
        for (size_t i = 0; i < order.size(); ++i) order[i] = i;
        std::sort(order.begin(), order.end(), [&](size_t a, size_t b) { return r->notes[a].t < r->notes[b].t; });
        std::vector<On> ons;
        for (size_t i : order) {
            const Note& n = r->notes[i];
            if (n.t >= r->len) continue;
            int acc = 0, pos = diatonic(n.m, flats, &acc) - bot;
            if (!ons.empty() && std::fabs(ons.back().t - n.t) < 1e-6) {   // accord : même départ
                ons.back().lo = std::min(ons.back().lo, pos);
                ons.back().hi = std::max(ons.back().hi, pos);
                ons.back().idx.push_back(i);
                continue;
            }
            rin::Shape sh = rin::classify(n.d);
            ons.push_back({n.t, sh.base, sh.base * (sh.dots == 2 ? 1.75 : sh.dots == 1 ? 1.5 : 1.0), sh.tuplet, pos, pos, lineOf(n.t), noteX(n.t), {i}});
        }
        const float headW = 1.18f * sp, beamT = 0.48f * sp, beamGap = 0.76f * sp;
        auto levels = [](double base) { return base < 0.2 ? 3 : base < 0.4 ? 2 : 1; };
        size_t i = 0;
        while (i < ons.size()) {
            size_t j = i;
            if (ons[i].base < 0.9) {
                // le groupe s'étend tant que les départs restent dans le même temps, sur la même ligne, sans silence
                const double beat0 = std::floor(ons[i].t + 1e-6);
                while (j + 1 < ons.size() && ons[j + 1].base < 0.9 && ons[j + 1].line == ons[i].line &&
                       std::floor(ons[j + 1].t + 1e-6) == beat0 && ons[j + 1].t - ons[j].t <= std::max(ons[j].span, ons[j].base) + 0.02 &&
                       ons[j + 1].tuplet == ons[i].tuplet)
                    ++j;
            }
            if (j == i) { ++i; continue; }
            // direction : selon la moyenne des notes du groupe par rapport à la ligne du milieu
            double avg = 0;
            for (size_t k = i; k <= j; ++k) avg += (ons[k].lo + ons[k].hi) * 0.5;
            avg /= double(j - i + 1);
            const bool up = avg < 4;
            const int L0 = ons[i].line;
            auto stemX = [&](const On& o2) { return up ? o2.x + headW - 0.06f * sp : o2.x + 0.06f * sp; };
            auto natural = [&](const On& o2) { return up ? posY(L0, o2.hi) - 3.5f * sp : posY(L0, o2.lo) + 3.5f * sp; };
            float xa = stemX(ons[i]), xb = stemX(ons[j]);
            float slope = xb > xa ? (natural(ons[j]) - natural(ons[i])) / (xb - xa) : 0;
            slope = std::clamp(slope, -0.22f, 0.22f);
            float y0 = natural(ons[i]), adj = 0;
            for (size_t k = i; k <= j; ++k) {   // la barre passe au-delà de toutes les hampes naturelles
                float d = natural(ons[k]) - (y0 + slope * (stemX(ons[k]) - xa));
                adj = up ? std::min(adj, d) : std::max(adj, d);
            }
            auto beamY = [&](float x) { return y0 + adj + slope * (x - xa); };
            for (size_t k = i; k <= j; ++k) {
                float sx = stemX(ons[k]);
                float from = up ? posY(L0, ons[k].lo) : posY(L0, ons[k].hi);
                dl->AddLine(ImVec2(sx, from), ImVec2(sx, beamY(sx)), ink, 0.12f * sp);
                for (size_t q : ons[k].idx) beamedNote[q] = 1;
            }
            auto bar = [&](float x0, float x1, int lvl) {
                float off = (up ? 1.f : -1.f) * lvl * beamGap;
                float ya = beamY(x0) + off, yb = beamY(x1) + off, th = up ? beamT : -beamT;
                dl->AddQuadFilled(ImVec2(x0, ya), ImVec2(x1, yb), ImVec2(x1, yb + th), ImVec2(x0, ya + th), ink);
            };
            bar(xa, xb, 0);
            for (int lvl = 1; lvl < 3; ++lvl)
                for (size_t k = i; k <= j; ++k) {
                    if (levels(ons[k].base) <= lvl) continue;
                    bool next = k < j && levels(ons[k + 1].base) > lvl, prev = k > i && levels(ons[k - 1].base) > lvl;
                    float sx = stemX(ons[k]);
                    if (next) bar(sx, stemX(ons[k + 1]), lvl);
                    else if (!prev) {   // demi-barre vers la voisine (à droite pour la première note, sinon à gauche)
                        float w = std::min(1.1f * sp, (xb - xa) * 0.4f);
                        if (k == i) bar(sx, sx + w, lvl);
                        else bar(sx - w, sx, lvl);
                    }
                }
            if (ons[i].tuplet) {   // chiffre du n-olet au milieu de la barre
                char tb[4];
                std::snprintf(tb, sizeof tb, "%d", ons[i].tuplet);
                ImFont* tf = theme().f.tiny;
                float cx = (xa + xb) / 2, cy = beamY(cx);
                ImVec2 tsz = tf->CalcTextSizeA(tf->FontSize, 100, 0, tb);
                dl->AddText(tf, tf->FontSize, ImVec2(cx - tsz.x / 2, up ? cy - 1.2f * sp - tsz.y : cy + 1.2f * sp), ink, tb);
            }
            i = j + 1;
        }
    }
    // notes existantes
    for (size_t k = 0; k < r->notes.size(); ++k) {
        const Note& n = r->notes[k];
        if (n.t < r->len) drawNote(n.t, n.d, n.m, ink, 0, false, beamedNote[k] != 0);
    }
    // silences : comble les vides de chaque mesure (bornes arrondies au 1/8 de temps)
    {
        auto q8 = [](double x) { return std::round(x * 8) / 8; };
        for (int bar = 0; bar < nBars; ++bar) {
            double b0 = bar * bb, b1 = std::min(r->len, b0 + bb);
            std::vector<std::pair<double, double>> occ;
            for (auto& n : r->notes)
                if (n.t < b1 - 1e-9 && n.t + n.d > b0 + 1e-9) occ.push_back({std::max(b0, q8(n.t)), std::min(b1, std::max(q8(n.t + n.d), q8(n.t) + 0.125))});
            std::sort(occ.begin(), occ.end());
            double p = b0, prevLen = 0;
            auto gap = [&](double a, double b) {
                if (b - a < 0.125 - 1e-9) return;
                // jeu détaché : un blanc plus court qu'une double croche après une note longue n'est pas un silence écrit
                if (b - a < 0.25 - 1e-9 && b - a <= 0.2 * prevLen + 1e-9) return;
                for (auto& g : rin::restsFor(a, b, b0, bb)) drawRest(g.t, g.beats, col::rgb(28, 28, 30, 200), std::fabs(g.beats - bb) < 1e-6 && bb != 2);
            };
            for (auto& [a, b] : occ) {
                if (a > p) gap(p, a);
                if (b > p) prevLen = b - a;
                p = std::max(p, b);
            }
            gap(p, b1);
        }
    }

    // courbe de vélocité sous chaque portée (avant la zone de saisie : elle a la priorité à la souris)
    if (ed.scoreVel)
        for (int L = 0; L < nLines; ++L) {
            int b0 = L * perLine, b1 = std::min(nBars, b0 + perLine);
            ImVec2 q0(barX(b0), lineY(L) + 8.6f * sp), q1(barX(b1 - 1) + barW, lineY(L) + 13.2f * sp);
            ImGui::PushID(L);
            montage_ui::scoreVelocityLane(*this, r->id, dl, q0, q1, [&](double b) { return noteX(b) + 0.59f * sp; }, b0 * bb, b1 * bb);
            ImGui::PopID();
        }

    // ------------------------------------------------ souris : aperçu + pose
    ImGui::SetCursorScreenPos(o);
    ImGui::InvisibleButton("##scbtn", ImVec2(std::max(1.f, ws.x - ImGui::GetStyle().ScrollbarSize), paperH), ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
    bool hov = ImGui::IsItemHovered();
    ImVec2 mp = ImGui::GetIO().MousePos;
    int L = std::clamp(int((mp.y - o.y - 2 * sp) / sysH), 0, nLines - 1);
    int pos = int(std::lround((posY(L, 0) - mp.y) / (sp / 2)));
    double durB = cur.beats();
    double grid = cur.tuplet ? durB : std::min(4.0 / cur.den, 1.0);
    if (ed.scoreInput == 1) grid = std::min(grid, 0.25);
    int barIdx = -1;
    double beatIn = 0;
    for (int b = 0; b < perLine; ++b) {
        int bar = L * perLine + b;
        if (bar >= nBars) break;
        float x0 = barX(bar), x1 = x0 + barW;
        if (mp.x >= x0 && mp.x < x1) {
            barIdx = bar;
            beatIn = std::clamp(double((mp.x - x0 - 1.2f * sp) / (barW - 2.4f * sp)) * bb, 0.0, bb - std::min(grid, bb));
        }
    }
    ImU32 ghostOk = col::rgb(10, 132, 255, 210), ghostBad = col::rgb(255, 159, 10, 210);
    auto drawGhost = [&](const rin::Built& B, const std::vector<rin::Value>& vals, bool ok, int alpha) {
        ImU32 c = (ok ? ghostOk : ghostBad) & 0x00ffffff;
        c |= ImU32(alpha) << 24;
        // zone couverte, mesure par mesure
        for (double b = std::floor(B.start / bb) * bb; b < B.end - 1e-9; b += bb) {
            double a0 = std::max(b, B.start), a1 = std::min(b + bb, B.end);
            if (a0 >= nBars * bb) break;
            int Lg = lineOf(a0);
            float xa = noteX(a0) - 0.5f * sp, xb = a1 >= b + bb - 1e-9 ? barX(int(b / bb)) + barW - 0.3f * sp : noteX(a1) - 0.2f * sp;
            dl->AddRectFilled(ImVec2(xa, lineY(Lg) - 1.5f * sp), ImVec2(xb, lineY(Lg) + 5.5f * sp), (c & 0x00ffffff) | 0x1c000000u, 0.6f * sp);
        }
        for (auto& n : B.notes)
            if (n.t < nBars * bb) drawNote(n.t, n.d, n.m, c, 0, false);
        double tt = B.start;
        for (auto& v : vals) {
            if (v.rest && tt < nBars * bb) drawRest(tt, v.beats(), c, false);
            tt += v.beats();
        }
    };
    if (hov && barIdx >= 0 && pos >= -8 && pos <= 16) {
        double st = barIdx * bb + std::round(beatIn / grid) * grid;
        int d = pos + bot;
        int acc = ed.scoreAcc;
        int midi = midiFromDiatonic(d, acc);
        if (ed.scoreScale) midi = rin::snapToScale(midi, P.keyRoot, minor);
        int near = -1;
        for (size_t i = 0; i < r->notes.size(); ++i) {
            const Note& n = r->notes[i];
            int a2 = 0;
            if (std::fabs(n.t - st) < grid / 2 + 1e-6 && diatonic(n.m, flats, &a2) - bot == pos) near = int(i);
        }
        std::string tip;
        if (ed.scoreInput == 1 && rhythm.error.empty() && pitches.error.empty() && !rhythm.vals.empty()) {
            rin::Built B = rin::build(rhythm.vals, groupsWith(midi), st);
            bool ok = ed.scoreExtend || B.end <= r->len + 1e-9;
            drawGhost(B, rhythm.vals, ok, 210);
            tip = std::string(ed.scorePattern) + "\n" + posLabel(P, st) + " → " + posLabel(P, B.end) + " · " + modes[ed.scoreMode];
            if (!B.notes.empty()) {
                tip += "\n";
                for (size_t i = 0; i < B.notes.size() && i < 12; ++i) tip += (i ? " " : "") + pitchName(B.notes[i].m, flats);
                if (B.notes.size() > 12) tip += " …";
            }
            if (!ok) tip += "\nDépasse la région (activez « Allonger »)";
            if (ImGui::IsItemClicked(ImGuiMouseButton_Left) && ok) doInsert(B, "Poser un motif rythmique", rin::Mode(ed.scoreMode));
        } else {
            bool ok = st + 1e-9 < r->len || ed.scoreExtend;
            float gx = noteX(st);
            dl->AddRectFilled(ImVec2(gx - 0.9f * sp, lineY(L) - 1.5f * sp), ImVec2(gx + 2.1f * sp, lineY(L) + 5.5f * sp), ok ? col::rgb(10, 132, 255, 26) : col::rgb(255, 159, 10, 26), 0.6f * sp);
            if (cur.rest) drawRest(st, durB, ok ? ghostOk : ghostBad, false);
            else drawNote(st, durB, midi, ok ? ghostOk : ghostBad, acc, acc != 0);
            tip = (cur.rest ? std::string("Silence") : pitchName(midi, acc < 0)) + " · " + rin::toText({cur}) + " (" + rhythmLabel(durB) + ")\n" + posLabel(P, st);
            if (ed.scoreTie && !cur.rest) tip += "\nLiée à la note précédente si elle finit ici";
            if (near >= 0) tip += "\nClic droit : effacer la note";
            if (ImGui::IsItemClicked(ImGuiMouseButton_Left) && ok) singleValue(midi, st, ImGui::GetIO().KeyShift);
        }
        ImGui::SetTooltip("%s", tip.c_str());
        if (ImGui::IsItemClicked(ImGuiMouseButton_Right) && near >= 0)
            doc.edit("Effacer la note", [&](Project& Q) { if (Region* x = Q.region(rid)) if (near < int(x->notes.size())) x->notes.erase(x->notes.begin() + near); });
        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    } else if (ed.scoreInput == 1 && ed.scoreCaret >= 0 && rhythm.error.empty() && pitches.error.empty() && !rhythm.vals.empty() && !pitches.groups.empty()) {
        // aperçu de ce que posera « Inser » au curseur
        rin::Built B = rin::build(rhythm.vals, groupsWith(ed.scoreLastPitch), ed.scoreCaret);
        drawGhost(B, rhythm.vals, ed.scoreExtend || B.end <= r->len + 1e-9, 90);
    }

    // ------------------------------------------------ clavier (panneau actif)
    ImGuiIO& io = ImGui::GetIO();
    bool focused = ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) || ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows);
    if (focused && !io.WantTextInput && !piano.open && !io.KeyCtrl) {
        static const ImGuiKey dk[] = {ImGuiKey_7, ImGuiKey_6, ImGuiKey_5, ImGuiKey_4, ImGuiKey_3, ImGuiKey_2};
        for (int i = 0; i < 6; ++i)
            if (ImGui::IsKeyPressed(dk[i], false)) ed.scoreDur = i;
        if (ImGui::IsKeyPressed(ImGuiKey_Period, false) || ImGui::IsKeyPressed(ImGuiKey_KeypadDecimal, false)) ed.scoreDots = (ed.scoreDots + 1) % 3;
        if (ImGui::IsKeyPressed(ImGuiKey_T, false)) ed.scoreTuplet = ed.scoreTuplet ? 0 : 3;
        if (ImGui::IsKeyPressed(ImGuiKey_L, false)) ed.scoreTie = !ed.scoreTie;
    }
    if (focused && !io.WantTextInput && !piano.open) {
        double caret = ed.scoreCaret;
        if (caret < 0) {
            caret = 0;
            for (auto& n : r->notes) caret = std::max(caret, n.t + n.d);
        }
        static const ImGuiKey letters[] = {ImGuiKey_C, ImGuiKey_D, ImGuiKey_E, ImGuiKey_F, ImGuiKey_G, ImGuiKey_A, ImGuiKey_B};
        static const int pcs[] = {0, 2, 4, 5, 7, 9, 11};
        if (!io.KeyCtrl)
            for (int i = 0; i < 7; ++i)
                if (ImGui::IsKeyPressed(letters[i], false)) {
                    int pc = (pcs[i] + ed.scoreAcc + 12) % 12;
                    if (ed.scoreAcc == 0) {   // armure du projet : altérations de la gamme
                        int snapped = rin::snapToScale(pcs[i] + 60, P.keyRoot, minor) - 60;
                        if (std::abs(snapped - pcs[i]) == 1) pc = (snapped + 12) % 12;
                    }
                    int m = rin::nearestOctave(pc, ed.scoreLastPitch);
                    rin::Value v = cur;
                    v.rest = false;
                    rin::Value keep = cur;
                    cur = v;
                    singleValue(m, caret, io.KeyShift);
                    cur = keep;
                    if (io.KeyShift) ed.scoreCaret = caret;   // accord : le curseur reste en place
                    audio().audition(inst, m, 92, 0.4, -1);
                }
        if (ImGui::IsKeyPressed(ImGuiKey_0, false) || ImGui::IsKeyPressed(ImGuiKey_Keypad0, false)) {
            rin::Value v = cur;
            v.rest = true;
            doInsert(rin::build({v}, {}, caret), "Poser un silence", rin::Mode::Replace);
        }
        if (ImGui::IsKeyPressed(ImGuiKey_Insert, false) && ed.scoreInput == 1 && rhythm.error.empty() && pitches.error.empty() && !rhythm.vals.empty())
            doInsert(rin::build(rhythm.vals, groupsWith(ed.scoreLastPitch), caret), "Poser un motif rythmique", rin::Mode(ed.scoreMode));
        double stepB = std::max(0.125, durB);
        if (ImGui::IsKeyPressed(ImGuiKey_RightArrow)) ed.scoreCaret = std::min(r->len, caret + stepB);
        if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow)) ed.scoreCaret = std::max(0.0, caret - stepB);
        if (ImGui::IsKeyPressed(ImGuiKey_Home, false)) ed.scoreCaret = 0;
        // ↑/↓ : transpose les notes qui finissent au curseur (la dernière posée)
        int tr = ImGui::IsKeyPressed(ImGuiKey_UpArrow) ? 1 : ImGui::IsKeyPressed(ImGuiKey_DownArrow) ? -1 : 0;
        if (tr) {
            int st = io.KeyCtrl ? 12 * tr : tr;
            int last = -1;
            doc.edit("Transposer", [&](Project& Q) {
                Region* x = Q.region(rid);
                if (!x) return;
                double lastEnd = -1;
                for (auto& n : x->notes)
                    if (n.t < caret - 1e-9) lastEnd = std::max(lastEnd, n.t);
                for (auto& n : x->notes)
                    if (std::fabs(n.t - lastEnd) < 1e-9) { n.m = std::clamp(n.m + st, 0, 127); last = n.m; }
            });
            if (last >= 0) { ed.scoreLastPitch = last; audio().audition(inst, last, 92, 0.35, -1); }
        }
        if (ImGui::IsKeyPressed(ImGuiKey_Backspace)) {
            double startOfLast = -1;
            for (auto& n : r->notes)
                if (n.t < caret - 1e-9) startOfLast = std::max(startOfLast, n.t);
            if (startOfLast >= 0) {
                doc.edit("Effacer la note", [&](Project& Q) {
                    Region* x = Q.region(rid);
                    if (!x) return;
                    x->notes.erase(std::remove_if(x->notes.begin(), x->notes.end(), [&](const Note& n) { return std::fabs(n.t - startOfLast) < 1e-9; }), x->notes.end());
                });
                ed.scoreCaret = startOfLast;
            }
        }
    }

    // curseur de saisie
    if (ed.scoreCaret >= 0 && ed.scoreCaret <= nBars * bb + 1e-9) {
        double c = std::min(ed.scoreCaret, nBars * bb - 1e-6);
        int Lc = lineOf(c);
        float x = ed.scoreCaret >= nBars * bb - 1e-9 ? barX(nBars - 1) + barW - 0.6f * sp : noteX(c) - 0.45f * sp;
        float blink = 0.55f + 0.45f * float(std::sin(ImGui::GetTime() * 6));
        ImU32 cc = col::rgb(10, 132, 255, int(255 * blink));
        dl->AddLine(ImVec2(x, lineY(Lc) - 1.6f * sp), ImVec2(x, lineY(Lc) + 5.6f * sp), cc, 2 * s);
        dl->AddTriangleFilled(ImVec2(x - 0.5f * sp, lineY(Lc) - 2.1f * sp), ImVec2(x + 0.5f * sp, lineY(Lc) - 2.1f * sp), ImVec2(x, lineY(Lc) - 1.5f * sp), cc);
    }
    // tête de lecture
    double pp = audio().position() - r->s;
    if (pp >= 0 && pp < r->len) {
        int Lp = lineOf(pp);
        float x = noteX(pp);
        dl->AddLine(ImVec2(x, lineY(Lp) - 1.2f * sp), ImVec2(x, lineY(Lp) + 5.2f * sp), col::accent, 2);
    }
    ImGui::EndChild();
}

// Banc d'essai (SQ_TEST) : « score=<motif>/<hauteurs>/<début en noires>/<mode> » pose un motif dans la région sélectionnée.
void scoreTestAction(App& A, const std::string& spec) {
    std::vector<std::string> f;
    size_t p = 0;
    for (;;) {
        size_t q = spec.find('/', p);
        f.push_back(spec.substr(p, q == std::string::npos ? std::string::npos : q - p));
        if (q == std::string::npos) break;
        p = q + 1;
    }
    if (f.size() < 3) return;
    Project& P = A.doc.P;
    if (A.doc.selRegion.empty()) {
        for (auto& t : P.tracks)
            if (!t.regions.empty()) { A.doc.selTrack = t.id; A.doc.selRegion = t.regions.front().id; break; }
    }
    if (A.doc.selRegion.empty()) return;
    auto rh = rin::parseRhythm(f[0]);
    auto pi = rin::parsePitches(f[1]);
    if (!rh.error.empty() || !pi.error.empty()) { std::fprintf(stderr, "score: %s%s\n", rh.error.c_str(), pi.error.c_str()); return; }
    rin::Built B = rin::build(rh.vals, pi.groups, std::atof(f[2].c_str()));
    int mode = f.size() > 3 ? std::atoi(f[3].c_str()) : 0;
    std::string rid = A.doc.selRegion;
    double bb = P.barBeats();
    A.doc.edit("Motif (test)", [&](Project& Q) {
        Region* x = Q.region(rid);
        if (!x) return;
        std::vector<rin::NoteV> v;
        for (auto& n : x->notes) v.push_back({n.t, n.d, n.m, n.v});
        double need = rin::apply(v, B, rin::Mode(mode));
        if (need > x->len) { x->len = std::ceil(need / bb - 1e-9) * bb; if (!x->loop) x->ll = x->len; }
        x->notes.clear();
        for (auto& n : v) x->notes.push_back({n.t, n.d, n.m, n.v});
    });
    A.ed.scoreCaretRegion = rid;
    A.ed.scoreCaret = B.end;
    std::snprintf(A.ed.scorePattern, sizeof A.ed.scorePattern, "%s", f[0].c_str());
    std::snprintf(A.ed.scorePitches, sizeof A.ed.scorePitches, "%s", f[1].c_str());
    A.ed.scoreInput = 1;
    A.panels.show(P_Score);
}

// ======================================================================== Mixeur
void App::mixerPanel(bool large) {
    float s = theme().scale;
    Project& P = doc.P;
    if (!large) panels.headerButtons(P_Mixer);
    // console « en dur » : tranches en aluminium brossé, étiquettes papier, potentiomètres, faders à capuchon,
    // vumètres à LED, joues en bois aux extrémités
    float stripW = 116 * s, gap = 10 * s, cheek = 0, h = ImGui::GetContentRegionAvail().y;
    int n = int(P.tracks.size()) + 1;
    float totalW = cheek * 2 + n * (stripW + gap) + 14 * s;
    ImGui::SetNextWindowContentSize(ImVec2(totalW, 0));
    ImGui::BeginChild("##strips", ImVec2(0, h), ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar);
    float sh = std::max(260 * s, ImGui::GetContentRegionAvail().y - 4 * s);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 origin = ImGui::GetCursorScreenPos();
    // joues en bois
    ImVec2 w0 = origin, w1(origin.x + cheek, origin.y + sh);
    ImVec2 w2(origin.x + totalW - cheek, origin.y), w3(origin.x + totalW, origin.y + sh);
    (void)w0; (void)w1; (void)w2; (void)w3;

    auto strip = [&](int idx, float x, const char* name, const char* icon, int artKind, bool colored, ImU32 color, float* vol, float* pan, bool* mute, bool* solo,
                     float level, bool sel) {
        ImGui::PushID(idx);
        ImVec2 a(x, origin.y), b(x + stripW, origin.y + sh);
        // tranche de la 1.6 : carte sombre, piste sélectionnée entourée de la couleur d'accent
        // + verre (Logic Pro / liquid glass) : teinte de la couleur de piste en dégradé, bande de couleur en haut (FL Studio)
        ImU32 tint = colored ? color : col::rgb(110, 110, 116);
        gradientRect(dl, a, b, mixColor(col::rgb(30, 30, 33), tint, 0.16f), col::rgb(24, 24, 27), 12 * s);
        dl->AddRectFilled(ImVec2(a.x + 10 * s, a.y + 3 * s), ImVec2(b.x - 10 * s, a.y + 6 * s), tint, 2 * s);
        dl->AddLine(ImVec2(a.x + 12 * s, a.y + 1), ImVec2(b.x - 12 * s, a.y + 1), IM_COL32(255, 255, 255, 50));
        dl->AddRect(a, b, sel ? col::accent : col::rgb(255, 255, 255, 26), 12 * s, 0, sel ? 2 * s : 1.f);
        // icône (couleur de la piste), nom, sous-titre
        {
            float is = 30 * s;
            ImVec2 ia(std::round(a.x + (stripW - is) / 2), a.y + 11 * s);
            if (artKind >= 0) art::tile(dl, art::Kind(artKind), ia, is, colored ? color : col::rgb(72, 72, 74), 7 * s);
            else skeuo::iconTile(dl, ia, is, icon, colored ? color : col::rgb(72, 72, 74), IM_COL32_WHITE, 7 * s);
            ImFont* bf = theme().f.bold;
            ImVec2 tsz = bf->CalcTextSizeA(bf->FontSize * 0.9f, FLT_MAX, 0, name);
            float tx = tsz.x < stripW - 12 * s ? std::round(a.x + (stripW - tsz.x) / 2) : a.x + 6 * s;
            ImGui::PushClipRect(ImVec2(a.x + 4 * s, a.y), ImVec2(b.x - 4 * s, b.y), true);
            sharpText(dl, bf, bf->FontSize * 0.9f, ImVec2(tx, a.y + 46 * s), IM_COL32_WHITE, name);
            ImGui::PopClipRect();
        }
        bool changed = false;
        // panoramique
        float kr = 21 * s;
        if (pan) {
            ImGui::SetCursorScreenPos(ImVec2(std::round(a.x + stripW / 2 - kr), a.y + 74 * s));
            changed |= skeuo::knob("pan", pan, -1, 1, kr, "Panoramique (glisser ; double-clic : centre)", 0, true);
            ImFont* tf = theme().f.tiny;
            ImVec2 ps0 = tf->CalcTextSizeA(tf->FontSize, FLT_MAX, 0, "PAN");
            dl->AddText(tf, tf->FontSize, ImVec2(std::round(a.x + (stripW - ps0.x) / 2), std::round(a.y + 80 * s + kr * 2)), col::ink2, "PAN");
            ImFont* sf = theme().f.small;
            char pl[16];
            if (std::fabs(*pan) < 0.02f) std::snprintf(pl, sizeof pl, "C");
            else std::snprintf(pl, sizeof pl, "%s%d", *pan < 0 ? "G" : "D", int(std::lround(std::fabs(*pan) * 100)));
            ImVec2 psz = sf->CalcTextSizeA(sf->FontSize, FLT_MAX, 0, pl);
            dl->AddText(sf, sf->FontSize, ImVec2(std::round(a.x + (stripW - psz.x) / 2), std::round(a.y + 94 * s + kr * 2)), col::ink3, pl);
        }
        // fader + vumètre
        float fy = a.y + (pan ? 150 : 80) * s, fh = sh - (fy - a.y) - 74 * s;
        skeuo::ledMeter(dl, ImVec2(a.x + 10 * s, fy + 6 * s), ImVec2(a.x + 16 * s, fy + fh - 6 * s), std::min(1.f, level));
        ImGui::SetCursorScreenPos(ImVec2(a.x + 22 * s, fy));
        changed |= skeuo::fader("vol", vol, ImVec2(stripW - 30 * s, fh));
        float vdb = 20 * std::log10(std::max(1e-4f, *vol * *vol * 1.6f));
        if (ImGui::IsItemActive() || ImGui::IsItemHovered()) ImGui::SetTooltip("%.1f dB (double-clic : défaut)", vdb);
        {
            ImFont* sf = theme().f.small;
            char vb[16];
            std::snprintf(vb, sizeof vb, "%.1f", vdb);
            ImVec2 vs = sf->CalcTextSizeA(sf->FontSize, FLT_MAX, 0, vb);
            dl->AddText(sf, sf->FontSize, ImVec2(std::round(a.x + (stripW - vs.x) / 2), std::round(fy + fh + 6 * s)), col::ink2, vb);
        }
        // muet / solo
        if (mute) {
            float bw = (stripW - 22 * s) / 2;
            ImGui::SetCursorScreenPos(ImVec2(a.x + 8 * s, b.y - 36 * s));
            if (skeuo::glossButton("m", "M", *mute, ImVec2(bw, 24 * s), false, "Muet")) { *mute = !*mute; changed = true; }
            ImGui::SameLine(0, 6 * s);
            if (skeuo::glossButton("s", "S", *solo, ImVec2(bw, 24 * s), false, "Solo")) { *solo = !*solo; changed = true; }
        }
        ImGui::PopID();
        return changed;
    };
    float x = origin.x + cheek + gap;
    for (size_t i = 0; i < P.tracks.size(); ++i) {
        Track t = P.tracks[i];
        std::string tid = t.id;
        // volume / panoramique automatisés : le fader suit la courbe (la valeur fixe de la piste reste inchangée)
        bool autoVol = false, autoPan = false;
        if (t.extra.contains("auto"))
            for (auto& l : autom::fromJson(t.extra["auto"])) {
                if (!l.on || l.keys.empty()) continue;
                if (l.target == "vol") { autoVol = true; t.vol = autom::eval(l, audio().position(), t.vol); }
                if (l.target == "pan") { autoPan = true; t.pan = autom::eval(l, audio().position(), 0.5f) * 2 - 1; }
            }
        bool ch = strip(int(i), x, t.name.c_str(), (t.kind == "audio" ? ICON_MIC : catalog().icon(t.inst)), int(art::kindFor(t.inst, t.kind == "audio")), true, trackColor(t), &t.vol, &t.pan, &t.mute, &t.solo,
                        audio().trackLevel(int(i)), doc.selTrack == t.id);
        if (ch) doc.editCoalesced("mix" + tid + std::to_string(int(ImGui::GetActiveID())), [&](Project& Q) {
            if (Track* tr = Q.track(tid)) {
                if (!autoVol) tr->vol = t.vol;
                if (!autoPan) tr->pan = t.pan;
                tr->mute = t.mute;
                tr->solo = t.solo;
            }
        });
        if ((autoVol || autoPan)) {
            ImFont* tf = theme().f.tiny;
            ImGui::GetWindowDrawList()->AddText(tf, tf->FontSize, ImVec2(x + 8 * s, origin.y + 8 * s), col::accent, "AUTO");
        }
        if (int nfx = plugins::insertCount(t)) {   // effets insérés : pastille cliquable (ouvre Smart Controls)
            ImFont* tf = theme().f.tiny;
            char b[16];
            std::snprintf(b, sizeof b, "FX %d", nfx);
            ImVec2 ts = tf->CalcTextSizeA(tf->FontSize, FLT_MAX, 0, b);
            ImVec2 pa(x + stripW - ts.x - 14 * s, origin.y + 8 * s), pb(x + stripW - 6 * s, origin.y + 10 * s + ts.y);
            ImDrawList* fdl = ImGui::GetWindowDrawList();
            fdl->AddRectFilled(pa, pb, IM_COL32(64, 156, 255, 60), 4 * s);
            fdl->AddText(tf, tf->FontSize, ImVec2(pa.x + 4 * s, pa.y + 1 * s), IM_COL32(150, 200, 255, 255), b);
            ImVec2 keep = ImGui::GetCursorScreenPos();
            ImGui::SetCursorScreenPos(pa);
            ImGui::PushID(int(i));
            if (ImGui::InvisibleButton("##fxb", ImVec2(pb.x - pa.x, pb.y - pa.y))) { doc.selTrack = tid; panels.show(P_Smart); }
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("%d effet(s) inséré(s) — cliquer pour les régler", nfx);
            ImGui::PopID();
            ImGui::SetCursorScreenPos(keep);
        }

        x += stripW + gap;
    }
    x += 10 * s;
    float mv = P.masterVol;
    if (strip(999, x, "Général", ICON_SPEAKER, -1, false, 0, &mv, nullptr, nullptr, nullptr, std::max(audio().masterLevel(0), audio().masterLevel(1)), false))
        doc.editCoalesced("master", [&](Project& Q) { Q.masterVol = mv; });
    if (!ImGui::IsAnyItemActive()) doc.endCoalesce();
    ImGui::SetCursorScreenPos(ImVec2(origin.x, origin.y + sh));
    ImGui::Dummy(ImVec2(totalW, 1));
    ImGui::EndChild();
}

// ======================================================================== Bibliothèque
int gBrowserTab = 0, gLoopSub = 0;   // onglet (0 instruments, 1 boucles) ; boucles : 0 catalogue, 1 mes boucles, 2 importées
void App::browserPanel() {
    float s = theme().scale;
    Project& P = doc.P;
    Catalog& cat = catalog();
    static char q[64] = "";
    int& tab = gBrowserTab;
    // onglets qui passent à la ligne quand le panneau est étroit
    auto tabPill = [&](const char* l, int id, bool first) {
        if (!first) {
            float w = ImGui::CalcTextSize(l, nullptr, true).x + ImGui::GetStyle().FramePadding.x * 2 + 10 * s;
            if (ImGui::GetItemRectMax().x + 2 + w < ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x) ImGui::SameLine(0, 2);
        }
        if (pillButton(l, tab == id)) tab = id;
    };
    tabPill(ICON_SLIDERS "  Sons", 2, true);
    tooltip("Sons prêts à jouer de la 1.6 (réglages d'instrument et effets)");
    tabPill(ICON_PIANO "  Instruments", 0, false);
    tabPill(ICON_LOOP "  Boucles", 1, false);
    tabPill(ICON_SPARK "  Effets", 3, false);
    tooltip("Préréglages d'effets et de transitions (fondus, balayages) à glisser sur une piste");
    if (mode == Mode::Comp) panels.headerButtons(P_Browser);
    ImGui::SetNextItemWidth(-1);
    ImGui::InputTextWithHint("##q", "Rechercher un son…", q, sizeof q);
    std::string ql = q;
    for (auto& c : ql) c = char(tolower(c));
    auto match = [&](const std::string& n) {
        if (ql.empty()) return true;
        std::string l = n;
        for (auto& c : l) c = char(tolower(c));
        return l.find(ql) != std::string::npos;
    };
    Track* st = P.track(doc.selTrack);
    int& loopSub = gLoopSub;
    if (tab == 1) {
        loopsToolbar(*this);
        char l1[48], l2[48];
        std::snprintf(l1, sizeof l1, "Mes boucles (%zu)###mine", loopsCount(false));
        std::snprintf(l2, sizeof l2, "Importées (%zu)###imp", loopsCount(true));
        // onglets qui passent à la ligne si le panneau est étroit
        bool first = true;
        auto pill = [&](const char* l, bool act, const char* tip) {
            float w = ImGui::CalcTextSize(l, nullptr, true).x + ImGui::GetStyle().FramePadding.x * 2 + 10 * s;
            if (!first && ImGui::GetItemRectMax().x + 2 + w < ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x) ImGui::SameLine(0, 2);
            first = false;
            return pillButton(l, act, tip);
        };
        if (pill("Catalogue", loopSub == 0, "Boucles fournies avec l'application")) loopSub = 0;
        if (pill(l1, loopSub == 1, "Boucles que vous avez créées")) loopSub = 1;
        if (pill(l2, loopSub == 2, "Boucles importées (WAV, MIDI, .sqloop)")) loopSub = 2;
    }
    ImGui::BeginChild("##blist");
    if (tab == 3) {
        fxpresets::browserList(*this, q);
    } else if (tab == 2) {
        patchList(q);
    } else if (tab == 0) {
        for (auto& c : cat.categories) {
            bool any = false;
            for (auto& i : cat.instruments) any = any || (i.cat == c && match(i.name));
            if (!any) continue;
            if (!ql.empty()) ImGui::SetNextItemOpen(true, ImGuiCond_Always);
            else ImGui::SetNextItemOpen(c == "Clavier", ImGuiCond_FirstUseEver);
            if (!ImGui::CollapsingHeader(c.c_str())) continue;
            for (auto& i : cat.instruments) {
                if (i.cat != c || !match(i.name)) continue;
                ImGui::PushID(i.id.c_str());
                bool cur = st && st->inst == i.id;
                // ligne : tuile illustrée de l'instrument + nom centré verticalement
                const float rowH = 34 * s;
                ImVec2 rp = ImGui::GetCursorScreenPos();
                bool clicked = ImGui::Selectable("##row", cur, ImGuiSelectableFlags_AllowOverlap, ImVec2(ImGui::GetContentRegionAvail().x - 30 * s, rowH));
                {
                    ImDrawList* ldl = ImGui::GetWindowDrawList();
                    art::tile(ldl, i.id, ImVec2(rp.x + 2 * s, rp.y + 2 * s), rowH - 4 * s, col::accent, 7 * s);
                    float th = ImGui::GetTextLineHeight();
                    ldl->AddText(ImVec2(rp.x + rowH + 8 * s, rp.y + (rowH - th) / 2), cur ? IM_COL32_WHITE : ImGui::GetColorU32(ImGuiCol_Text), i.name.c_str());
                    if (hd::find(i.id)) {   // pastille « HD » : enregistrements réels inclus
                        float nw = ImGui::CalcTextSize(i.name.c_str()).x;
                        ImVec2 ts = ImGui::CalcTextSize("HD");
                        ImVec2 a(rp.x + rowH + 14 * s + nw, rp.y + (rowH - ts.y - 4 * s) / 2);
                        ldl->AddRectFilled(a, ImVec2(a.x + ts.x + 10 * s, a.y + ts.y + 4 * s), cur ? IM_COL32(255, 255, 255, 60) : ImGui::GetColorU32(col::accent, 0.22f), 5 * s);
                        ldl->AddText(ImVec2(a.x + 5 * s, a.y + 2 * s), cur ? IM_COL32_WHITE : ImGui::GetColorU32(col::accent), "HD");
                    }
                }
                if (clicked) {
                    if (st) {
                        std::string tid = st->id, iid = i.id;
                        bool drum = i.drum;
                        doc.edit("Changer d'instrument", [&](Project& Q) { if (Track* tr = Q.track(tid)) { tr->inst = iid; tr->kind = drum ? "drum" : "inst"; } });
                    }
                    audio().audition(i.id, i.drum ? 38 : 60, 96, 0.6, -1);
                }
                tooltip(st ? ("Utiliser pour la piste « " + st->name + " »").c_str() : "Écouter");
                ImGui::SameLine();
                if (addButton(ImVec2(ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x - 24 * s, rp.y + rowH / 2))) addTrack(i.id);
                tooltip("Nouvelle piste avec ce son");
                ImGui::PopID();
            }
        }
        plugins::libraryRows(*this, match);
    } else if (loopSub != 0) {
        loopsList(*this, loopSub == 2, q);
    } else {
        builtinLoops(*this, q);
    }
    ImGui::EndChild();
}

// ======================================================================== Accords
void App::chordsPanel() {
    const float s = theme().scale;
    Project& P = doc.P;
    static bool chIns = true, chSev = false;
    static int acProg = 0, acBars = 8;
    static std::string acStyle = "pop";
    panels.headerButtons(P_Chords);
    const bool minor = P.keyMode == "min";
    static const char* romMaj[] = {"I", "ii", "iii", "IV", "V", "vi", "vii°"};
    static const char* romMin[] = {"i", "ii°", "♭III", "iv", "v", "♭VI", "♭VII"};
    static const char* noteFr[] = {"Do", "Do♯", "Ré", "Ré♯", "Mi", "Fa", "Fa♯", "Sol", "Sol♯", "La", "La♯", "Si"};
    const double bw = P.barBeats();

    if (!ImGui::BeginTable("##chords", ImGui::GetContentRegionAvail().x > 700 * s ? 2 : 1, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_PadOuterX)) return;
    ImGui::TableSetupColumn("a", ImGuiTableColumnFlags_WidthStretch, 1.4f);
    if (ImGui::TableGetColumnCount() > 1) ImGui::TableSetupColumn("b", ImGuiTableColumnFlags_WidthStretch, 1.0f);
    ImGui::TableNextColumn();
    ImGui::PushFont(theme().f.bold);
    ImGui::Text("Accords de %s %s", noteFr[pcOfKey(P.keyRoot)], minor ? "mineur" : "majeur");
    ImGui::PopFont();
    ImGui::Checkbox("Insérer à la tête de lecture", &chIns);
    ImGui::SameLine();
    ImGui::Checkbox("Septièmes", &chSev);
    ImGui::SameLine();
    if (ImGui::Button(ICON_HASH "  Tonalité")) ImGui::OpenPopup("##key");
    if (ImGui::BeginPopup("##key")) {
        for (int r = 0; r < 12; ++r) {
            if (r % 6) ImGui::SameLine();
            ImGui::PushID(r);
            if (pillButton(noteFr[r], P.keyRoot == r)) doc.edit("Tonalité", [&](Project& Q) { Q.keyRoot = r; });
            ImGui::PopID();
        }
        if (pillButton("Majeur", !minor)) doc.edit("Mode", [&](Project& Q) { Q.keyMode = "maj"; });
        ImGui::SameLine();
        if (pillButton("Mineur", minor)) doc.edit("Mode", [&](Project& Q) { Q.keyMode = "min"; });
        ImGui::EndPopup();
    }
    ImGui::Spacing();
    {
        float w = ImGui::GetContentRegionAvail().x;
        float pw = std::max(60 * s, (w - 6 * 6 * s) / 7);
        for (int I = 0; I < 7; ++I) {
            if (I) ImGui::SameLine(0, 6 * s);
            accomp::ChordOpt co;
            co.sev = chSev;
            accomp::Chord C = accomp::chordAt(P.keyRoot, minor, I, co);
            ImGui::PushID(I);
            ImVec2 a = ImGui::GetCursorScreenPos();
            bool click = ImGui::InvisibleButton("pad", ImVec2(pw, 64 * s));
            ImDrawList* dl = ImGui::GetWindowDrawList();
            ImU32 bg = I == 0 ? mixColor(col::panel2, col::accent, 0.35f) : I == 4 ? mixColor(col::panel2, col::orange, 0.3f) : col::panel2;
            if (ImGui::IsItemHovered()) bg = mixColor(bg, IM_COL32_WHITE, 0.08f);
            if (ImGui::IsItemActive()) bg = mixColor(bg, col::accent, 0.4f);
            dl->AddRectFilled(a, ImVec2(a.x + pw, a.y + 64 * s), bg, 10 * s);
            ImFont* bf = theme().f.bold;
            const char* rn = (minor ? romMin : romMaj)[I];
            ImVec2 ts = bf->CalcTextSizeA(bf->FontSize, FLT_MAX, 0, rn);
            dl->AddText(bf, bf->FontSize, ImVec2(a.x + (pw - ts.x) / 2, a.y + 10 * s), col::ink, rn);
            ImVec2 ns = ImGui::CalcTextSize(C.name.c_str());
            dl->AddText(ImVec2(a.x + (pw - ns.x) / 2, a.y + 36 * s), col::ink2, C.name.c_str());
            if (click) {
                Track* T = P.track(doc.selTrack);
                const Instrument* in = T ? catalog().inst(T->inst) : nullptr;
                auto voiced = accomp::voiceChord(C, 60);
                if (!T || T->kind == "audio" || (in && in->drum)) {
                    for (size_t k = 0; k < voiced.size(); ++k) audio().audition("grand", voiced[k], 84 - int(k) * 3, 1.4, -1);
                    notify("Sélectionnez une piste d'instrument");
                } else {
                    for (size_t k = 0; k < voiced.size(); ++k) audio().audition(T->inst, voiced[k], 84 - int(k) * 3, 1.4, -1);
                    if (chIns) {
                        const double g = std::floor(audio().position() / bw + 1e-6) * bw;
                        const std::string tid = T->id, nrid = newId('r');
                        doc.edit("Insérer un accord", [&](Project& Q) {
                            Track* tt = Q.track(tid);
                            if (!tt) return;
                            Region* B = nullptr;
                            for (auto& rr : tt->regions)
                                if (!rr.extra.contains("wav") && !isDrummer(rr) && rr.s <= g + 1e-6 && g < rr.s + rr.len - 1e-6) { B = &rr; break; }
                            if (B) {
                                if (g + bw > B->s + B->len + 1e-6) { B->len = g + bw - B->s; if (!B->loop) B->ll = B->len; }
                            } else {
                                Region nr;
                                nr.id = nrid;
                                nr.name = "Accords";
                                nr.s = g;
                                nr.len = nr.ll = bw;
                                tt->regions.push_back(nr);
                                B = &tt->regions.back();
                            }
                            for (size_t k = 0; k < voiced.size(); ++k)
                                B->notes.push_back({std::round((g - B->s + k * 0.012) * 1000) / 1000, bw * 0.94, voiced[k], 84 - int(k) * 3});
                        });
                        audio().seek(g + bw);
                    }
                }
            }
            tooltip(chIns ? "Écouter et insérer l'accord (une mesure) dans la piste sélectionnée" : "Écouter l'accord");
            ImGui::PopID();
        }
    }
    ImGui::PushTextWrapPos(0);
    ImGui::TextDisabled("Touchez un accord pour l'entendre ; il est ajouté sur une mesure de la piste sélectionnée, puis la tête de lecture avance.");
    ImGui::PopTextWrapPos();

    // ---- glissements d'accords : conduite des voix de la progression choisie (à droite)
    if (!catalog().progs.empty()) {
        static bool vlOn = true;
        const Progression& pr = catalog().progs[size_t(std::clamp(acProg, 0, int(catalog().progs.size()) - 1))];
        const bool pm = pr.mode == "min";
        std::vector<accomp::Chord> cs;
        for (int d : pr.degrees) {
            accomp::ChordOpt co;
            co.sev = pr.sev || chSev;
            co.domV = pr.domV;
            co.dom = pr.dom && (d == 0 || d == 3 || d == 4);
            cs.push_back(accomp::chordAt(P.keyRoot, pm, d, co));
        }
        std::vector<std::vector<int>> vs;
        if (vlOn) vs = accomp::voiceLeadAll(cs, 62);
        else
            for (auto& c : cs) {   // position fondamentale, sans conduite
                std::vector<int> v;
                for (int x : c.rel) v.push_back(48 + c.rootPc + x + (c.rootPc < 5 ? 12 : 0));
                vs.push_back(v);
            }
        int total = 0;
        for (size_t i = 1; i < vs.size(); ++i) total += accomp::leadCost(vs[i - 1], vs[i]);
        ImGui::Spacing();
        ImGui::PushFont(theme().f.bold);
        ImGui::TextUnformatted("Glissements d'accords");
        ImGui::PopFont();
        ImGui::SameLine();
        ImGui::TextDisabled("— %s · %s", pr.name.c_str(), pr.sub.c_str());
        static const char* vm[] = {"Conduite des voix", "Position fondamentale"};
        int vi = vlOn ? 0 : 1;
        if (skeuo::segmented("vlmode", vm, 2, &vi)) vlOn = vi == 0;
        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        ImGui::TextDisabled("Mouvement total : %d demi-tons", total);
        // glissements entre accords : chaque voix glisse vers la note qu'elle rejoint (courbes du canevas)
        static bool vgOn = true;
        static float vgLen = 0.5f;
        static int vgCurve = glide::Smooth;
        ImGui::Checkbox("Glisser entre les accords", &vgOn);
        tooltip("Les voix glissent vers l'accord suivant (portamento voix par voix) à l'écoute et à l'insertion ; les notes communes restent tenues");
        ImGui::BeginDisabled(!vgOn);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(150 * s);
        ImGui::SliderFloat("Durée##vg", &vgLen, 0.05f, 2.f, "%.2f temps");
        tooltip("Durée du glissement avant le changement d'accord");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(150 * s);
        ImGui::Combo("Courbe##vg", &vgCurve, glide::kCurveNames, glide::kCurveCount);
        ImGui::EndDisabled();
        // notes de la progression (glissements compris) : partagées par l'écoute et l'insertion
        auto progNotes = [&]() {
            std::vector<Note> out;
            for (size_t i = 0; i < vs.size(); ++i)
                for (size_t k = 0; k < vs[i].size(); ++k) out.push_back({double(i) * bw, bw * 0.94, vs[i][k], 84 - int(k) * 3});
            if (vgOn) {
                std::vector<int> all(out.size());
                for (size_t k = 0; k < all.size(); ++k) all[k] = int(k);
                glide::chordVoiceGlide(out, all, vgLen, uint8_t(vgCurve));
            }
            return out;
        };
        // canevas : blocs d'accords, voix en traits, glissements en courbes de Bézier
        float W = ImGui::GetContentRegionAvail().x, H = 150 * s;
        ImVec2 a = ImGui::GetCursorScreenPos();
        ImGui::Dummy(ImVec2(W, H));
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(a, ImVec2(a.x + W, a.y + H), col::rgb(22, 22, 25), 8 * s);
        int lo = 127, hi = 0;
        for (auto& v : vs) for (int n : v) { lo = std::min(lo, n); hi = std::max(hi, n); }
        lo -= 2;
        hi += 2;
        const float top = a.y + 22 * s, bot = a.y + H - 10 * s;
        auto Yn = [&](int n) { return bot - float(n - lo) / float(std::max(1, hi - lo)) * (bot - top); };
        const size_t N = vs.size();
        const float cw = W / float(std::max<size_t>(1, N)), blk = cw * 0.52f;
        double ph = audio().seqPlaying() ? audio().seqBeat() / bw : -1;
        for (size_t i = 0; i < N; ++i) {
            float x0 = a.x + cw * float(i) + (cw - blk) / 2, x1 = x0 + blk;
            bool now = ph >= double(i) && ph < double(i + 1);
            dl->AddRectFilled(ImVec2(x0 - 4 * s, top - 6 * s), ImVec2(x1 + 4 * s, bot + 6 * s), now ? col::rgb(10, 132, 255, 60) : col::rgb(255, 255, 255, 10), 6 * s);
            ImVec2 ts = ImGui::CalcTextSize(cs[i].name.c_str());
            dl->AddText(ImVec2(std::round((x0 + x1 - ts.x) / 2), a.y + 3 * s), now ? col::accent : col::ink, cs[i].name.c_str());
            for (size_t k = 0; k < vs[i].size(); ++k) {
                float y = Yn(vs[i][k]);
                dl->AddLine(ImVec2(x0, y), ImVec2(x1, y), k == 0 ? col::orange : col::accentHi, 3 * s);
            }
            if (i + 1 < N) {
                float nx0 = a.x + cw * float(i + 1) + (cw - blk) / 2;
                for (auto [p, q] : accomp::leadLinks(vs[i], vs[i + 1])) {
                    int d = vs[i + 1][size_t(q)] - vs[i][size_t(p)];
                    ImVec2 A(x1, Yn(vs[i][size_t(p)])), B(nx0, Yn(vs[i + 1][size_t(q)]));
                    float mx = (A.x + B.x) / 2;
                    ImU32 c = d == 0 ? col::rgb(255, 255, 255, 70) : std::abs(d) <= 2 ? col::rgb(10, 132, 255, 200) : col::rgb(255, 159, 10, 200);
                    dl->AddBezierCubic(A, ImVec2(mx, A.y), ImVec2(mx, B.y), B, c, (d == 0 ? 1.2f : 2.f) * s);
                }
            }
        }
        if (ImGui::IsItemHovered()) {
            float mx = ImGui::GetIO().MousePos.x - a.x;
            size_t i = std::min(N - 1, size_t(std::max(0.f, mx / cw)));
            std::string t = cs[i].name + " :";
            for (int n : vs[i]) t += " " + pitchName(n);
            if (i > 0) t += "\nmouvement depuis l'accord précédent : " + std::to_string(accomp::leadCost(vs[i - 1], vs[i])) + " demi-ton(s)";
            ImGui::SetTooltip("%s\nBleu : pas conjoint · orange : saut · gris : note commune", t.c_str());
        }
        Track* T = P.track(doc.selTrack);
        const Instrument* in = T ? catalog().inst(T->inst) : nullptr;
        const bool okT = T && T->kind != "audio" && !(in && in->drum);
        if (ImGui::Button(audio().seqPlaying() ? ICON_STOP "  Arrêter##vl" : ICON_PLAY "  Écouter##vl")) {
            if (audio().seqPlaying()) audio().stopSeq();
            else {
                std::vector<Audio::SeqEv> evs;
                for (const Note& n : progNotes()) evs.push_back({n.t, n.d, n.m, 80, 0, n.gl, n.gs, n.gc});
                audio().playSeq(evs, P.bpm, double(N) * bw, okT ? T->inst : "grand");
            }
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(!okT);
        if (ImGui::Button(ICON_PLUS "  Insérer dans la piste##vl")) {
            const double g = std::floor(audio().position() / bw + 1e-6) * bw;
            const std::string tid = T->id, nrid = newId('r'), nm = pr.name;
            const std::vector<Note> pn = progNotes();
            doc.edit("Insérer la progression", [&](Project& Q) {
                Track* tt = Q.track(tid);
                if (!tt) return;
                Region nr;
                nr.id = nrid;
                nr.name = nm;
                nr.s = g;
                nr.len = nr.ll = double(N) * bw;
                nr.notes = pn;
                tt->regions.push_back(nr);
            });
            doc.selRegion = nrid;
            notify("Progression insérée (" + std::to_string(N) + " mesures)");
        }
        ImGui::EndDisabled();
        if (!okT) tooltip("Sélectionnez une piste d'instrument");
    }

    // ---- accompagnement automatique
    ImGui::TableNextColumn();
    ImGui::PushFont(theme().f.bold);
    ImGui::TextUnformatted("Accompagnement automatique");
    ImGui::PopFont();
    auto& progs = catalog().progs;
    if (progs.empty()) { ImGui::EndTable(); return; }
    acProg = std::clamp(acProg, 0, int(progs.size()) - 1);
    ImGui::TextUnformatted("Progression");
    ImGui::SetNextItemWidth(-1);
    std::string cur = progs[size_t(acProg)].sub + " — " + progs[size_t(acProg)].name;
    if (ImGui::BeginCombo("##prog", cur.c_str())) {
        for (int i = 0; i < int(progs.size()); ++i) {
            std::string l = progs[size_t(i)].sub + " — " + progs[size_t(i)].name;
            if (ImGui::Selectable(l.c_str(), i == acProg)) acProg = i;
        }
        ImGui::EndCombo();
    }
    ImGui::TextUnformatted("Style");
    ImGui::SetNextItemWidth(-1);
    if (ImGui::BeginCombo("##acstyle", drummer::style(acStyle).name)) {
        for (auto& st : drummer::styles())
            if (ImGui::Selectable(st.name, acStyle == st.id)) acStyle = st.id;
        ImGui::EndCombo();
    }
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Mesures");
    for (int n : {4, 8, 16}) {
        ImGui::SameLine(0, 4 * s);
        ImGui::PushID(n);
        if (pillButton(std::to_string(n).c_str(), acBars == n)) acBars = n;
        ImGui::PopID();
    }
    ImGui::Spacing();
    if (skeuo::glossButton("create", ICON_ZAP "  Créer l'accompagnement", true, ImVec2(ImGui::GetContentRegionAvail().x, ImGui::GetFrameHeight() + 6 * s), false,
                           "Crée les pistes batterie, basse, accords et nappe")) {
        const Progression& pr = progs[size_t(acProg)];
        const bool pm = pr.mode == "min";
        std::vector<accomp::Chord> base, M;
        for (int d : pr.degrees) {
            accomp::ChordOpt co;
            co.sev = pr.sev;
            co.domV = pr.domV;
            co.dom = pr.dom && (d == 0 || d == 3 || d == 4);
            base.push_back(accomp::chordAt(P.keyRoot, pm, d, co));
        }
        for (int D = 0; D < acBars; ++D) M.push_back(base[size_t(D) % base.size()]);
        const double e = acBars * bw;
        const drummer::Style& ds = drummer::style(acStyle);
        const accomp::StyleMap sm = accomp::styleMap(acStyle);
        auto toNotes = [](const std::vector<accomp::Ev>& v) { std::vector<Note> o; for (auto& x : v) o.push_back({x.t, x.d, x.m, x.v}); return o; };
        auto bass = toNotes(accomp::genBass(M, sm.bass, bw));
        auto comp = toNotes(accomp::genComp(M, sm.comp, bw));
        auto pad = toNotes(accomp::genPad(M, bw));
        const std::string style = acStyle, pname = pr.name, mode = pr.mode;
        std::string firstId;
        int created = 0;
        doc.edit("Accompagnement", [&](Project& Q) {
            Q.keyMode = mode;
            auto mkT = [&](const std::string& inst, const std::string& name, float vol) -> Track& {
                Track t;
                t.id = newId('t');
                t.inst = inst;
                t.name = name;
                t.vol = vol;
                const Instrument* in = catalog().inst(inst);
                t.kind = in && in->drum ? "drum" : "inst";
                Q.tracks.push_back(t);
                ++created;
                return Q.tracks.back();
            };
            auto mkR = [&](Track& t, const std::string& name, std::vector<Note> notes) {
                Region r;
                r.id = newId('r');
                r.name = name;
                r.s = 0;
                r.len = r.ll = e;
                r.notes = std::move(notes);
                t.regions.push_back(r);
                return &t.regions.back();
            };
            Track& d = mkT(std::string("kit-") + ds.kit, std::string("Batteur · ") + ds.name, 0.78f);
            firstId = d.id;
            Region* dr = mkR(d, ds.name, {});
            drummer::Params q;
            q.style = style;
            setDrummerParams(*dr, q);
            Track& b = mkT(accomp::bassInst(style), "Basse", 0.78f);
            mkR(b, "Basse", bass);
            Track& c = mkT(sm.inst, "Accords", 0.78f);
            mkR(c, pname, comp);
            if (style != "metal") {
                Track& p = mkT("pad", "Nappe", 0.5f);
                mkR(p, "Nappe", pad);
            }
        });
        doc.selTrack = firstId;
        doc.selRegion.clear();
        audio().seek(0);
        notify(std::to_string(created) + " pistes créées : batterie, basse, accords…");
        panels.show(P_Mixer);
    }
    ImGui::EndTable();
}

}  // namespace sq

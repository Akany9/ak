// Studio de la 1.6 en C++ : pédalier & amplis (effets par piste), enregistrement au micro, boîte à rythmes.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "../third_party/imgui/imgui_internal.h"
#include "app.hpp"
#include "audio.hpp"
#include "../third_party/sq_core/src/sqbank_loader.hpp"
#include "banks.hpp"
#include "catalog.hpp"
#include "fx.hpp"
#include "icons.hpp"
#include "skeuo.hpp"
#include "svgicons.hpp"
#include "theme.hpp"
#include "util.hpp"

namespace sq {

namespace {

float S() { return theme().scale; }
ImU32 rgbHex(unsigned c, int a = 255) { return IM_COL32((c >> 16) & 255, (c >> 8) & 255, c & 255, a); }

// choix de la piste concernée (la piste sélectionnée par défaut)
Track* trackPicker(App& a, const char* label) {
    float s = S();
    Project& P = a.doc.P;
    if (P.tracks.empty()) return nullptr;
    Track* t = P.track(a.doc.selTrack);
    if (!t) { a.doc.selTrack = P.tracks[0].id; t = &P.tracks[0]; }
    ImGui::AlignTextToFramePadding();
    ImGui::TextDisabled("%s", label);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(260 * s);
    if (ImGui::BeginCombo("##trk", t->name.c_str())) {
        for (auto& x : P.tracks)
            if (ImGui::Selectable(x.name.c_str(), x.id == t->id)) a.doc.selTrack = x.id;
        ImGui::EndCombo();
    }
    return P.track(a.doc.selTrack);
}

int trackIndex(const Project& P, const std::string& id) {
    for (size_t i = 0; i < P.tracks.size(); ++i)
        if (P.tracks[i].id == id) return int(i);
    return -1;
}

}  // namespace

// ======================================================================== banques de sons .sqbank
void App::studioBanks() {
    float s = S();
    float W = ImGui::GetContentRegionAvail().x;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImGui::PushFont(theme().f.bold);
    ImGui::TextUnformatted("Banques de sons (.sqbank)");
    ImGui::PopFont();
    richText("Créez un instrument à partir de vos propres échantillons : choisissez un fichier d’un dossier de <b>WAV</b> (ou <b>NCW</b> non chiffrés) "
             "dont le nom indique la note — « Guitare_C3.wav », « Do3_v2.wav », « 052.wav »… Les couches de vélocité (v1, v2… ou pp, mf, ff) sont reconnues. "
             "Pour une bibliothèque Kontakt, enregistrez d’abord ses notes en WAV depuis Kontakt avec votre licence.",
             W, col::ink2, 0.95f);
    static std::string lastReport;
    if (skeuo::glossButton("imp", ICON_OPEN "  Importer un dossier d'échantillons…", true, ImVec2(290 * s, 30 * s))) {
        std::string f = openFileDialogOf("Choisissez un échantillon du dossier à importer", "audio");
        if (!f.empty()) {
            std::string err, rep;
            std::string name = banks::importFolder(f, &err, &rep);
            if (name.empty()) notify("Import impossible : " + err);
            else { notify("Banque « " + name + " » créée."); lastReport = rep; audio().update(doc.P); }
        }
    }
    ImGui::SameLine();
    if (skeuo::glossButton("open", ICON_OPEN "  Ouvrir une banque .sqbank…", false, ImVec2(240 * s, 30 * s))) {
        std::string f = openFileDialogOf("Ouvrir une banque de sons", "sqbank");
        if (!f.empty()) {
            std::string err;
            std::string name = banks::importBankFile(f, &err);
            notify(name.empty() ? "Banque refusée : " + err : "Banque « " + name + " » ajoutée.");
        }
    }
    if (!lastReport.empty() && ImGui::TreeNode("Détail du dernier import")) {
        ImGui::TextUnformatted(lastReport.c_str());
        ImGui::TreePop();
    }
    auto names = banks::list();
    Track* t = doc.P.track(doc.selTrack);
    int ti = -1;
    for (size_t i = 0; i < doc.P.tracks.size(); ++i)
        if (doc.P.tracks[i].id == doc.selTrack) ti = int(i);
    audio().setTelemetryTrack(t && banks::isBank(t->inst) ? ti : -1);
    for (auto& n : names) {
        ImGui::PushID(n.c_str());
        auto bk = banks::get(n);
        ImVec2 p = ImGui::GetCursorScreenPos();
        float h = 46 * s;
        bool used = t && t->inst == "sqbank:" + n;
        dl->AddRectFilled(p, ImVec2(p.x + W, p.y + h), used ? mixColor(col::card, col::accent, 0.25f) : col::card, 10 * s);
        dl->AddRect(p, ImVec2(p.x + W, p.y + h), used ? col::accent : col::border, 10 * s);
        svg::drawCentered(dl, ICON_GUITAR, ImVec2(p.x + 24 * s, p.y + h / 2), 20 * s, col::ink2, 1.f);
        dl->AddText(theme().f.bold, theme().f.bold->FontSize, ImVec2(p.x + 46 * s, p.y + 6 * s), col::ink, n.c_str());
        char info[96];
        if (bk) std::snprintf(info, sizeof info, "%u zones · %u Hz", bk->header().zoneCount, bk->header().sampleRate);
        else std::snprintf(info, sizeof info, "banque illisible");
        dl->AddText(theme().f.small, theme().f.small->FontSize, ImVec2(p.x + 46 * s, p.y + 26 * s), col::ink3, info);
        ImGui::SetCursorScreenPos(ImVec2(p.x + W - 300 * s, p.y + 9 * s));
        if (skeuo::glossButton("try", ICON_PLAY "  Essayer", false, ImVec2(100 * s, 28 * s)))
            for (int k = 0; k < 3; ++k) audio().audition("sqbank:" + n, 52 + k * 4, 100, 1.5, -1);
        ImGui::SameLine(0, 6 * s);
        if (t && skeuo::glossButton("use", used ? "Sur la piste" : "Utiliser sur la piste", used, ImVec2(180 * s, 28 * s)) && !used) {
            std::string tid = t->id, inst = "sqbank:" + n;
            doc.edit("Instrument : banque", [&](Project& P) { if (Track* x = P.track(tid)) x->inst = inst; });
        }
        ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + h + 6 * s));
        ImGui::PopID();
    }
    if (names.empty()) ImGui::TextDisabled("Aucune banque importée pour l'instant.");
    // télémétrie des voix (TelemetryTripleBuffer du noyau)
    if (t && banks::isBank(t->inst)) {
        auto tel = audio().bankTelemetry();
        ImVec2 p = ImGui::GetCursorScreenPos();
        char b[64];
        std::snprintf(b, sizeof b, "Voix actives : %d / 64", tel.active);
        dl->AddText(theme().f.small, theme().f.small->FontSize, p, col::ink2, b);
        float cw = std::min(10 * s, (W - 160 * s) / 64);
        for (int i = 0; i < 64; ++i) {
            ImVec2 a(p.x + 150 * s + i * (cw + 1), p.y);
            float e = std::clamp(tel.env[size_t(i)], 0.f, 1.f);
            dl->AddRectFilled(a, ImVec2(a.x + cw, a.y + 14 * s), col::rgb(255, 255, 255, 18), 2);
            if (e > 0) dl->AddRectFilled(ImVec2(a.x, a.y + 14 * s * (1 - e)), ImVec2(a.x + cw, a.y + 14 * s), col::accent, 2);
        }
        ImGui::Dummy(ImVec2(W, 20 * s));
    }
    ImGui::Dummy(ImVec2(1, 10 * s));
}

// Réglette « Intensité » d'un effet (dosage son direct / son traité) : glisser, double-clic = 100 %.
static bool intensityBar(const char* id, float* v, ImVec2 p, float w, float s) {
    float h = 14 * s;
    ImGui::SetCursorScreenPos(p);
    ImGui::InvisibleButton(id, ImVec2(w, h));
    bool ch = false;
    if (ImGui::IsItemActive()) {
        float nv = std::clamp((ImGui::GetIO().MousePos.x - p.x) / w, 0.f, 1.f);
        if (nv != *v) { *v = nv; ch = true; }
    }
    if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(0) && *v != 1.f) { *v = 1.f; ch = true; }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Intensité de l'effet : %d %%\n(dosage entre le son direct et le son traité ; automatisable)", int(std::lround(*v * 100)));
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), IM_COL32(0, 0, 0, 110), h / 2);
    dl->AddRectFilled(p, ImVec2(p.x + std::max(h, w * *v), p.y + h), IM_COL32(255, 255, 255, ImGui::IsItemActive() ? 150 : 95), h / 2);
    char b[32];
    std::snprintf(b, sizeof b, "Intensité %d %%", int(std::lround(*v * 100)));
    ImFont* tf = theme().f.tiny;
    ImVec2 ts = tf->CalcTextSizeA(tf->FontSize, FLT_MAX, 0, b);
    dl->AddText(tf, tf->FontSize, ImVec2(p.x + (w - ts.x) / 2, p.y + (h - ts.y) / 2), IM_COL32_WHITE, b);
    return ch;
}

// ======================================================================== pédalier & amplis
void App::studioPedals() {
    float s = S();
    Track* t = trackPicker(*this, "Piste");
    if (!t) { ImGui::TextDisabled("Aucune piste."); return; }
    std::string tid = t->id;
    json fxj = t->extra.contains("fx") && t->extra["fx"].is_object() ? t->extra["fx"] : json::object();
    if (!fxj.contains("pedals") || !fxj["pedals"].is_array()) fxj["pedals"] = json::array();
    if (!fxj.contains("amp") || !fxj["amp"].is_object()) fxj["amp"] = {{"on", false}, {"type", "british"}, {"p", json::object()}};
    auto commit = [&](const std::string& label, const json& nf, bool coalesce) {
        auto fn = [&](Project& P) { if (Track* x = P.track(tid)) x->extra["fx"] = nf; };
        if (coalesce) doc.editCoalesced("fx" + tid + label, fn);
        else doc.edit(label, fn);
    };
    ImGui::SameLine(0, 16 * s);
    int ti = trackIndex(doc.P, tid);
    if (skeuo::glossButton("try", ICON_PLAY "  Essayer (accord)", false, ImVec2(170 * s, ImGui::GetFrameHeight()), false, "Joue un accord avec le son de la piste et ses effets"))
        for (int m : {48, 55, 60, 64, 67}) audio().audition(t->inst, m, 96, 1.6, ti);
    ImGui::SameLine();
    ImGui::TextDisabled("Astuce : ouvrez le clavier numérique pour jouer à travers les effets.");
    ImGui::Dummy(ImVec2(1, 8 * s));

    // ---- pédalier : pédales de la chaîne, dans l'ordre du signal
    ImGui::PushFont(theme().f.bold);
    ImGui::TextUnformatted("Pédalier");
    ImGui::PopFont();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    float pw = 150 * s, ph = 236 * s, gap = 12 * s;
    float W = ImGui::GetContentRegionAvail().x;
    int perRow = std::max(1, int((W + gap) / (pw + gap)));
    auto& peds = fxj["pedals"];
    int remove = -1, moveL = -1;
    for (size_t i = 0; i < peds.size(); ++i) {
        const fx::Def* d = fx::pedalDef(peds[i].value("type", ""));
        if (!d) continue;
        if (i % size_t(perRow)) ImGui::SameLine(0, gap);
        ImGui::PushID(int(i));
        ImVec2 p = ImGui::GetCursorScreenPos();
        bool on = peds[i].value("on", true);
        // boîtier
        dl->AddRectFilledMultiColor(p, ImVec2(p.x + pw, p.y + ph), rgbHex(d->col0), rgbHex(d->col0), rgbHex(d->col1), rgbHex(d->col1));
        dl->AddRect(p, ImVec2(p.x + pw, p.y + ph), IM_COL32(0, 0, 0, 120), 10 * s, 0, 1.5f);
        dl->AddText(theme().f.bold, theme().f.bold->FontSize, ImVec2(p.x + 10 * s, p.y + 8 * s), IM_COL32_WHITE, d->name);
        dl->AddText(theme().f.small, theme().f.small->FontSize, ImVec2(p.x + 10 * s, p.y + 28 * s), IM_COL32(255, 255, 255, 190), d->sub);
        // voyant
        dl->AddCircleFilled(ImVec2(p.x + pw - 16 * s, p.y + 16 * s), 5 * s, on ? IM_COL32(255, 70, 60, 255) : IM_COL32(60, 20, 20, 255));
        // boutons
        float kr = 17 * s;
        size_t nk = d->knobs.size();
        for (size_t k = 0; k < nk; ++k) {
            const fx::Knob& kn = d->knobs[k];
            float v = kn.def;
            if (peds[i].contains("p") && peds[i]["p"].contains(kn.id)) v = peds[i]["p"][kn.id].get<float>();
            int col = int(k % 2), row = int(k / 2);
            float kx = p.x + (nk == 1 ? pw / 2 - kr : col == 0 ? pw * 0.27f - kr : pw * 0.73f - kr);
            if (nk % 2 == 1 && k == nk - 1 && nk > 1) kx = p.x + pw / 2 - kr;
            float ky = p.y + 52 * s + row * 64 * s;
            ImGui::SetCursorScreenPos(ImVec2(kx, ky));
            if (skeuo::knob(kn.id, &v, 0, 1, kr, kn.label, kn.def)) {
                json nf = fxj;
                nf["pedals"][i]["p"][kn.id] = v;
                commit(std::string("Effet : ") + kn.label, nf, true);
            }
            if (ImGui::IsItemDeactivated()) doc.endCoalesce();
            ImFont* tf = theme().f.tiny;
            ImVec2 ls = tf->CalcTextSizeA(tf->FontSize, FLT_MAX, 0, kn.label);
            dl->AddText(tf, tf->FontSize, ImVec2(kx + kr - ls.x / 2, ky + kr * 2 + 2 * s), IM_COL32(255, 255, 255, 220), kn.label);
        }
        {   // intensité
            float iv = peds[i].value("intensity", 1.f);
            if (intensityBar("int", &iv, ImVec2(p.x + 12 * s, p.y + ph - 64 * s), pw - 24 * s, s)) {
                json nf = fxj;
                nf["pedals"][i]["intensity"] = iv;
                commit("Effet : Intensité", nf, true);
            }
            if (ImGui::IsItemDeactivated()) doc.endCoalesce();
        }
        // interrupteur au pied
        ImVec2 fs(p.x + pw / 2, p.y + ph - 34 * s);
        ImGui::SetCursorScreenPos(ImVec2(fs.x - 22 * s, fs.y - 16 * s));
        if (ImGui::InvisibleButton("foot", ImVec2(44 * s, 32 * s))) {
            json nf = fxj;
            nf["pedals"][i]["on"] = !on;
            commit(on ? "Pédale coupée" : "Pédale activée", nf, false);
        }
        dl->AddCircleFilled(fs, 15 * s, IM_COL32(200, 200, 206, 255));
        dl->AddCircleFilled(fs, 11 * s, ImGui::IsItemHovered() ? IM_COL32(240, 240, 245, 255) : IM_COL32(170, 170, 178, 255));
        dl->AddCircle(fs, 15 * s, IM_COL32(0, 0, 0, 120), 0, 1.5f);
        // retirer / déplacer
        ImGui::SetCursorScreenPos(ImVec2(p.x + 6 * s, p.y + ph - 26 * s));
        if (i > 0 && skeuo::glossButton("ml", ICON_CHEVRON_LEFT, false, ImVec2(22 * s, 20 * s), false, "Déplacer avant")) moveL = int(i);
        ImGui::SetCursorScreenPos(ImVec2(p.x + pw - 28 * s, p.y + ph - 26 * s));
        if (skeuo::glossButton("rm", ICON_X, false, ImVec2(22 * s, 20 * s), false, "Retirer la pédale")) remove = int(i);
        ImGui::SetCursorScreenPos(p);
        ImGui::Dummy(ImVec2(pw, ph));
        ImGui::PopID();
    }
    if (!peds.empty() && peds.size() % size_t(perRow)) ImGui::SameLine(0, gap);
    {
        ImVec2 p = ImGui::GetCursorScreenPos();
        if (ImGui::InvisibleButton("addped", ImVec2(pw, peds.empty() ? 80 * s : ph))) ImGui::OpenPopup("pedmenu");
        bool hov = ImGui::IsItemHovered();
        dl->AddRect(p, ImVec2(p.x + pw, p.y + (peds.empty() ? 80 * s : ph)), hov ? col::accent : col::rgb(255, 255, 255, 50), 10 * s, 0, 1.5f);
        const char* t2 = ICON_PLUS "  Ajouter une pédale";
        ImVec2 ls = labelSize(t2);
        drawLabel(dl, ImVec2(p.x + pw / 2, p.y + (peds.empty() ? 40 * s : ph / 2)), hov ? col::accentHi : col::ink2, t2);
        (void)ls;
        if (ImGui::BeginPopup("pedmenu")) {
            for (auto& d : fx::pedalDefs()) {
                std::string l = std::string(d.name) + " — " + d.sub;
                if (ImGui::Selectable(l.c_str())) {
                    json nf = fxj;
                    nf["pedals"].push_back({{"type", d.id}, {"on", true}, {"p", json::object()}});
                    commit("Ajouter une pédale", nf, false);
                }
            }
            ImGui::EndPopup();
        }
    }
    if (remove >= 0) {
        json nf = fxj;
        nf["pedals"].erase(size_t(remove));
        commit("Retirer une pédale", nf, false);
    }
    if (moveL > 0) {
        json nf = fxj;
        std::swap(nf["pedals"][size_t(moveL)], nf["pedals"][size_t(moveL - 1)]);
        commit("Déplacer une pédale", nf, false);
    }

    // ---- ampli
    ImGui::Dummy(ImVec2(1, 16 * s));
    ImGui::PushFont(theme().f.bold);
    ImGui::TextUnformatted("Ampli");
    ImGui::PopFont();
    json& amp = fxj["amp"];
    bool aon = amp.value("on", false);
    const fx::Def* ad = fx::ampDef(amp.value("type", "british"));
    if (!ad) ad = fx::ampDef("british");
    for (auto& d : fx::ampDefs()) {
        ImGui::PushID(d.id);
        if (pillButton(d.name, ad == &d)) {
            json nf = fxj;
            nf["amp"]["type"] = d.id;
            nf["amp"]["on"] = true;
            commit("Choisir l'ampli", nf, false);
        }
        ImGui::PopID();
        ImGui::SameLine();
    }
    if (skeuo::glossButton("ampon", aon ? "Allumé" : "Éteint", aon, ImVec2(90 * s, ImGui::GetFrameHeight()))) {
        json nf = fxj;
        nf["amp"]["on"] = !aon;
        commit(aon ? "Éteindre l'ampli" : "Allumer l'ampli", nf, false);
    }
    ImVec2 p = ImGui::GetCursorScreenPos();
    float aw = std::min(W, 720 * s), ah = 150 * s;
    dl->AddRectFilledMultiColor(p, ImVec2(p.x + aw, p.y + ah), rgbHex(ad->col0), rgbHex(ad->col0), rgbHex(ad->col1), rgbHex(ad->col1));
    dl->AddRect(p, ImVec2(p.x + aw, p.y + ah), IM_COL32(0, 0, 0, 160), 12 * s, 0, 2.f);
    // grille de tissu
    for (float yy = p.y + 84 * s; yy < p.y + ah - 8 * s; yy += 6 * s) dl->AddLine(ImVec2(p.x + 10 * s, yy), ImVec2(p.x + aw - 10 * s, yy), IM_COL32(0, 0, 0, 70));
    dl->AddText(theme().f.title, theme().f.title->FontSize * 0.8f, ImVec2(p.x + 16 * s, p.y + 10 * s), IM_COL32(240, 220, 170, 255), ad->name);
    dl->AddCircleFilled(ImVec2(p.x + aw - 20 * s, p.y + 22 * s), 6 * s, aon ? IM_COL32(255, 70, 60, 255) : IM_COL32(60, 20, 20, 255));
    {
        float iv = amp.value("intensity", 1.f);
        if (intensityBar("ampint", &iv, ImVec2(p.x + 16 * s, p.y + 52 * s), 170 * s, s)) {
            json nf = fxj;
            nf["amp"]["intensity"] = iv;
            nf["amp"]["on"] = true;
            commit("Ampli : Intensité", nf, true);
        }
        if (ImGui::IsItemDeactivated()) doc.endCoalesce();
    }
    float kr = 16 * s;
    for (size_t k = 0; k < ad->knobs.size(); ++k) {
        const fx::Knob& kn = ad->knobs[k];
        float v = kn.def;
        if (amp.contains("p") && amp["p"].contains(kn.id)) v = amp["p"][kn.id].get<float>();
        float kx = p.x + 210 * s + k * 82 * s, ky = p.y + 12 * s;
        if (kx + kr * 2 > p.x + aw) break;
        ImGui::SetCursorScreenPos(ImVec2(kx, ky));
        ImGui::PushID(int(k) + 100);
        if (skeuo::knob(kn.id, &v, 0, 1, kr, kn.label, kn.def)) {
            json nf = fxj;
            nf["amp"]["p"][kn.id] = v;
            nf["amp"]["on"] = true;
            commit(std::string("Ampli : ") + kn.label, nf, true);
        }
        if (ImGui::IsItemDeactivated()) doc.endCoalesce();
        ImGui::PopID();
        ImFont* tf = theme().f.tiny;
        ImVec2 ls = tf->CalcTextSizeA(tf->FontSize, FLT_MAX, 0, kn.label);
        dl->AddText(tf, tf->FontSize, ImVec2(kx + kr - ls.x / 2, ky + kr * 2 + 3 * s), IM_COL32(240, 220, 170, 255), kn.label);
    }
    ImGui::SetCursorScreenPos(p);
    ImGui::Dummy(ImVec2(aw, ah));
}

// ======================================================================== enregistrement
void App::studioRecord() {
    float s = S();
    Audio& au = audio();
    static bool countIn = true;
    static double recStartBeat = 0;
    static std::string recTrack;
    static double countEnd = -1;
    float W = ImGui::GetContentRegionAvail().x;
    if (!au.micOn()) {
        richText("Enregistrez votre voix ou un instrument avec le <b>micro</b> de l’ordinateur. Chaque prise devient une <b>région audio</b> dans la piste choisie, "
                 "jouée avec le reste du projet et enregistrée dans le fichier <b>.sqproj</b>.",
                 W, col::ink2);
        if (skeuo::glossButton("micon", ICON_MIC "  Activer le micro", true, ImVec2(190 * s, 32 * s))) au.micStart();
        if (!au.micError().empty()) richText(au.micError(), W, col::orange);
        return;
    }
    // piste de destination : une piste « audio » (créée au besoin)
    std::vector<Track*> audioTracks;
    for (auto& t : doc.P.tracks)
        if (t.kind == "audio") audioTracks.push_back(&t);
    ImGui::AlignTextToFramePadding();
    ImGui::TextDisabled("Piste");
    ImGui::SameLine();
    std::string cur = recTrack;
    Track* rt = doc.P.track(cur);
    if (!rt || rt->kind != "audio") rt = audioTracks.empty() ? nullptr : audioTracks.front();
    ImGui::SetNextItemWidth(240 * s);
    if (ImGui::BeginCombo("##rt", rt ? rt->name.c_str() : "Nouvelle piste audio")) {
        for (auto* t : audioTracks)
            if (ImGui::Selectable(t->name.c_str(), rt == t)) recTrack = t->id;
        if (ImGui::Selectable("Nouvelle piste audio", rt == nullptr)) recTrack.clear();
        ImGui::EndCombo();
    }
    if (rt) recTrack = rt->id;
    ImGui::SameLine();
    ImGui::Checkbox("Décompte d'une mesure", &countIn);
    ImGui::SameLine();
    bool met = au.metronome;
    if (ImGui::Checkbox("Métronome", &met)) au.metronome = met;
    // niveau d'entrée
    ImVec2 q = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    float lv = std::min(1.f, au.micLevel());
    dl->AddRectFilled(q, ImVec2(q.x + W, q.y + 8 * s), col::rgb(255, 255, 255, 20), 4 * s);
    dl->AddRectFilled(q, ImVec2(q.x + W * lv, q.y + 8 * s), lv > 0.9f ? col::rec : col::accent, 4 * s);
    ImGui::Dummy(ImVec2(W, 14 * s));
    bool rec = au.recording();
    // décompte : enregistrement à la fin de la mesure de décompte
    if (countEnd >= 0 && au.playing() && au.position() >= countEnd) {
        au.recStart();
        recStartBeat = countEnd;
        countEnd = -1;
    }
    bool waiting = countEnd >= 0;
    const char* lab = rec ? ICON_STOP "  Arrêter l'enregistrement" : waiting ? "Décompte…" : ICON_RECORD "  Enregistrer";
    if (skeuo::glossButton("rec", lab, rec || waiting, ImVec2(240 * s, 40 * s))) {
        if (rec) {
            std::vector<float> pcm = au.recStop();
            au.stop();
            if (pcm.size() > size_t(Audio::kRate) / 5) {
                std::string name = Audio::saveClip(pcm);
                double beats = double(pcm.size()) / Audio::kRate * doc.P.bpm / 60.0;
                std::string tid = recTrack;
                std::string nid = newId('t');
                double st = recStartBeat;
                int n = 0;
                for (auto& t : doc.P.tracks)
                    for (auto& r : t.regions)
                        if (r.extra.contains("wav")) ++n;
                doc.edit("Enregistrement", [&](Project& P) {
                    Track* t = P.track(tid);
                    if (!t || t->kind != "audio") {
                        Track nt;
                        nt.id = nid;
                        nt.name = "Prises audio";
                        nt.kind = "audio";
                        nt.inst = "grand";
                        P.tracks.push_back(nt);
                        t = &P.tracks.back();
                    }
                    Region r;
                    r.id = newId('r');
                    r.name = "Prise " + std::to_string(n + 1);
                    r.s = st;
                    r.len = beats;
                    r.ll = beats;
                    r.extra["wav"] = name;
                    t->regions.push_back(r);
                });
                if (doc.P.track(tid) == nullptr) recTrack = nid;
                notify("Prise enregistrée (" + std::to_string(int(pcm.size() / Audio::kRate)) + " s).");
            }
        } else if (!waiting) {
            double start = std::floor(au.position() / doc.P.barBeats() + 1e-6) * doc.P.barBeats();
            if (countIn) {
                double pre = std::max(0.0, start - doc.P.barBeats());
                au.seek(pre);
                countEnd = start > 0 ? start : -1;
                bool m = au.metronome;
                au.metronome = true;
                au.play();
                if (countEnd < 0) { au.recStart(); recStartBeat = 0; }
                (void)m;
            } else {
                au.seek(start);
                au.play();
                au.recStart();
                recStartBeat = start;
            }
        }
    }
    ImGui::SameLine();
    if (rec) {
        char b[48];
        std::snprintf(b, sizeof b, "%.1f s", au.recSeconds());
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(col::rec), ICON_RECORD "  %s", b);
    }
    ImGui::SameLine();
    if (skeuo::glossButton("micoff", "Couper le micro", false, ImVec2(150 * s, 40 * s))) au.micStop();

    // prises
    ImGui::Dummy(ImVec2(1, 12 * s));
    ImGui::PushFont(theme().f.bold);
    ImGui::TextUnformatted("Prises");
    ImGui::PopFont();
    std::string delTrack, delReg;
    int nTakes = 0;
    for (auto& t : doc.P.tracks)
        for (auto& r : t.regions) {
            if (!r.extra.contains("wav")) continue;
            ++nTakes;
            auto pcm = Audio::clip(r.extra["wav"].get<std::string>());
            ImVec2 p = ImGui::GetCursorScreenPos();
            float h = 64 * s;
            dl->AddRectFilled(p, ImVec2(p.x + W, p.y + h), col::card, 10 * s);
            dl->AddRect(p, ImVec2(p.x + W, p.y + h), col::border, 10 * s);
            char info[128];
            std::snprintf(info, sizeof info, "%s · %s · mesure %d · %.1f s", t.name.c_str(), r.name.c_str(), int(r.s / doc.P.barBeats()) + 1,
                          pcm ? double(pcm->size()) / Audio::kRate : 0.0);
            dl->AddText(theme().f.small, theme().f.small->FontSize, ImVec2(p.x + 12 * s, p.y + 6 * s), col::ink2, info);
            // forme d'onde
            float wx0 = p.x + 12 * s, wx1 = p.x + W - 120 * s, wy = p.y + 40 * s, wh = 16 * s;
            if (pcm && !pcm->empty()) {
                int cols = int(wx1 - wx0);
                for (int c = 0; c < cols; ++c) {
                    size_t a0 = size_t(double(c) / cols * pcm->size()), a1 = size_t(double(c + 1) / cols * pcm->size());
                    float pk = 0;
                    for (size_t k = a0; k < a1 && k < pcm->size(); k += 4) pk = std::max(pk, std::fabs((*pcm)[k]));
                    dl->AddLine(ImVec2(wx0 + c, wy - pk * wh), ImVec2(wx0 + c, wy + pk * wh), col::accent);
                }
            }
            ImGui::PushID(r.id.c_str());
            ImGui::SetCursorScreenPos(ImVec2(p.x + W - 104 * s, p.y + 18 * s));
            if (skeuo::glossButton("go", ICON_PLAY, false, ImVec2(40 * s, 28 * s), false, "Écouter depuis cette prise")) { au.seek(r.s); au.play(); }
            ImGui::SameLine(0, 6 * s);
            if (skeuo::glossButton("del", ICON_TRASH, false, ImVec2(40 * s, 28 * s), false, "Supprimer la prise")) { delTrack = t.id; delReg = r.id; }
            ImGui::PopID();
            ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + h + 6 * s));
        }
    if (!nTakes) ImGui::TextDisabled("Aucune prise pour l'instant.");
    if (!delReg.empty())
        doc.edit("Supprimer la prise", [&](Project& P) {
            if (Track* t = P.track(delTrack))
                t->regions.erase(std::remove_if(t->regions.begin(), t->regions.end(), [&](auto& r) { return r.id == delReg; }), t->regions.end());
        });
}

// ======================================================================== boîte à rythmes
namespace {
struct DrumRow { const char* name; int midi; };
const DrumRow kRows[] = {{"Crash", 49}, {"Ride", 51}, {"Charleston ouvert", 46}, {"Charleston fermé", 42}, {"Tom aigu", 48},
                         {"Tom grave", 43}, {"Clap / rim", 37}, {"Caisse claire", 38}, {"Grosse caisse", 36}};
constexpr int kRowsN = 9, kSteps = 16;
struct Preset { const char* name; int bpm; const char* rows[kRowsN]; };
// 16 pas par ligne : « x » = coup, « X » = coup accentué, « . » = rien
const Preset kPresets[] = {
    {"Rock", 110, {"X...............", "................", "................", "x.x.x.x.x.x.x.x.", "................", "................", "................", "....X.......X...", "X.......X.X....."}},
    {"Pop", 100, {"X...............", "................", "..............x.", "x.x.x.x.x.x.x.x.", "................", "................", "................", "....X.......X...", "X......x..X....."}},
    {"Funk", 98, {"................", "................", "......x.........", "xxxxxx.xxxxxxx.x", "................", "................", "................", "....X..x.x..X..x", "X.x.......X..x.."}},
    {"Hip-hop", 88, {"................", "................", "................", "x.x.x.x.x.x.xxx.", "................", "................", "....x.......x...", "....X.......X...", "X......x.xX....."}},
    {"Bossa nova", 130, {"................", "x.x.x.x.x.x.x.x.", "................", "................", "................", "................", "x..x..x...x..x..", "................", "X..xX..xX..xX..x"}},
    {"Disco", 120, {"X...............", "................", "..x...x...x...x.", "x...x...x...x...", "................", "................", "....x.......x...", "....X.......X...", "X...X...X...X..."}},
    {"Reggae", 76, {"................", "................", "................", "x.x.x.x.x.x.x.x.", "................", "................", "....x.......x...", "................", "........X......."}},
    {"Valse (3/4)", 140, {"X...........", "............", "............", "x.x.x.x.x.x.", "............", "............", "............", "....x...x...", "X..........."}},
};
}  // namespace

void App::studioDrums() {
    float s = S();
    static int grid[kRowsN][kSteps] = {};
    static int steps = 16, bpm = 100, bars = 4, kit = 0;
    static bool init = false, playing = false;
    static int seqId = -1;
    static const char* kits[] = {"kit-acoustic", "kit-jazz", "kit-e909", "kit-e808", "kit-lofi", "kit-trap"};
    static const char* kitN[] = {"Acoustique", "Jazz", "909", "808", "Lo-fi", "Trap"};
    auto loadPreset = [&](const Preset& p) {
        std::memset(grid, 0, sizeof grid);
        steps = int(std::strlen(p.rows[0]));
        for (int r = 0; r < kRowsN; ++r)
            for (int c = 0; c < steps && p.rows[r][c]; ++c) grid[r][c] = p.rows[r][c] == 'X' ? 2 : p.rows[r][c] == 'x' ? 1 : 0;
        bpm = p.bpm;
    };
    if (!init) { init = true; loadPreset(kPresets[0]); bpm = int(doc.P.bpm); }
    double stepLen = steps == 12 ? 0.25 : 0.25;   // doubles croches (12 pas = mesure à 3 temps)
    double barLen = steps * stepLen;
    auto build = [&](int nb) {
        std::vector<Audio::SeqEv> evs;
        for (int b = 0; b < nb; ++b)
            for (int r = 0; r < kRowsN; ++r)
                for (int c = 0; c < steps; ++c)
                    if (grid[r][c]) {
                        Audio::SeqEv e;
                        e.b = b * barLen + c * stepLen;
                        e.d = stepLen;
                        e.m = kRows[r].midi;
                        e.v = grid[r][c] == 2 ? 118 : 86;
                        e.kind = 3;
                        evs.push_back(e);
                    }
        return evs;
    };
    auto restart = [&]() {
        audio().playSeq(build(1), bpm, barLen, kits[kit], 0, true);
        seqId = audio().seqId();
        playing = true;
    };
    if (playing && (!audio().seqPlaying() || audio().seqId() != seqId)) playing = false;
    // barre de commandes
    if (skeuo::glossButton("play", playing ? ICON_STOP "  Arrêter" : ICON_PLAY "  Écouter", playing, ImVec2(120 * s, 30 * s))) {
        if (playing) { audio().stopSeq(); playing = false; }
        else restart();
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth(150 * s);
    bool ch = ImGui::SliderInt("##bpm", &bpm, 50, 200, "%d bpm");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(130 * s);
    ch |= ImGui::Combo("##kit", &kit, kitN, 6);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(170 * s);
    if (ImGui::BeginCombo("##preset", "Motifs…")) {
        for (auto& p : kPresets)
            if (ImGui::Selectable(p.name)) { loadPreset(p); ch = true; }
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    if (skeuo::glossButton("clear", "Effacer", false, ImVec2(90 * s, 30 * s))) { std::memset(grid, 0, sizeof grid); ch = true; }
    // grille
    ImGui::Dummy(ImVec2(1, 8 * s));
    float W = ImGui::GetContentRegionAvail().x;
    float lw = 150 * s, cw = std::min(46 * s, (W - lw) / steps - 4 * s), chh = 34 * s;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    double beat = playing ? std::fmod(std::max(0.0, audio().seqBeat()), barLen) : -1;
    int curStep = beat >= 0 ? int(beat / stepLen) : -1;
    for (int r = 0; r < kRowsN; ++r) {
        ImVec2 p = ImGui::GetCursorScreenPos();
        ImGui::PushID(r);
        if (ImGui::InvisibleButton("lab", ImVec2(lw - 8 * s, chh))) audio().audition(kits[kit], kRows[r].midi, 100, 0.5);
        dl->AddText(theme().f.ui, theme().f.ui->FontSize, ImVec2(p.x, p.y + (chh - theme().f.ui->FontSize) / 2), ImGui::IsItemHovered() ? col::ink : col::ink2, kRows[r].name);
        for (int c = 0; c < steps; ++c) {
            ImVec2 a(p.x + lw + c * (cw + 4 * s) + (c / 4) * 4 * s, p.y);
            ImGui::SetCursorScreenPos(a);
            ImGui::PushID(c);
            if (ImGui::InvisibleButton("st", ImVec2(cw, chh))) {
                grid[r][c] = (grid[r][c] + 1) % 3;
                if (grid[r][c]) audio().audition(kits[kit], kRows[r].midi, grid[r][c] == 2 ? 118 : 86, 0.5);
                ch = true;
            }
            bool hov = ImGui::IsItemHovered();
            ImGui::PopID();
            int v = grid[r][c];
            ImU32 bg = v == 2 ? col::accentHi : v == 1 ? col::accent : (c / 4) % 2 ? col::rgb(52, 52, 56) : col::rgb(62, 62, 66);
            if (hov && !v) bg = col::rgb(80, 80, 86);
            dl->AddRectFilled(a, ImVec2(a.x + cw, a.y + chh), bg, 6 * s);
            if (c == curStep) dl->AddRect(a, ImVec2(a.x + cw, a.y + chh), IM_COL32_WHITE, 6 * s, 0, 2.f);
        }
        ImGui::PopID();
        ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + chh + 5 * s));
    }
    ImGui::Dummy(ImVec2(W, 4 * s));
    ImGui::TextDisabled("Clic : coup · second clic : coup accentué · troisième clic : effacer. Cliquez sur un nom pour entendre le son.");
    if (ch && playing) restart();
    // ajout au projet
    ImGui::Dummy(ImVec2(1, 8 * s));
    ImGui::SetNextItemWidth(120 * s);
    ImGui::SliderInt("##bars", &bars, 1, 16, "%d mesures");
    ImGui::SameLine();
    if (skeuo::glossButton("add", ICON_PLUS "  Ajouter au projet (nouvelle piste)", true, ImVec2(300 * s, 30 * s))) {
        auto evs = build(bars);
        std::string kitId = kits[kit];
        double start = 0;
        doc.edit("Boîte à rythmes", [&](Project& P) {
            Track t;
            t.id = newId('t');
            t.name = std::string("Batterie · ") + kitN[kit];
            t.inst = kitId;
            Region r;
            r.id = newId('r');
            r.name = "Motif";
            r.s = start;
            r.len = bars * barLen;
            r.ll = r.len;
            for (auto& e : evs) r.notes.push_back({e.b, e.d, e.m, e.v});
            t.regions.push_back(r);
            P.tracks.push_back(t);
        });
        notify("Motif ajouté au projet : nouvelle piste de batterie.");
    }
}

}  // namespace sq

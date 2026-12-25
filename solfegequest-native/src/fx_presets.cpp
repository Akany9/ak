#include "fx_presets.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "../third_party/imgui/imgui_internal.h"
#include "app.hpp"
#include "audio.hpp"
#include "core/automation.hpp"
#include "fx.hpp"
#include "icons.hpp"
#include "skeuo.hpp"
#include "theme.hpp"

namespace sq::fxpresets {

namespace {
// une pédale du préréglage : type et réglages (identifiants des boutons de fx.cpp), intensité
struct Ped { const char* type; std::vector<std::pair<const char*, float>> p; float intensity = 1.f; };
// une courbe : cible et clés relatives au début de la piste (en mesures) ou à sa fin (fromEnd)
struct Curve { const char* target; bool fromEnd; std::vector<std::pair<float, float>> keys; };
struct Preset {
    const char* cat;
    const char* name;
    const char* desc;
    std::vector<Ped> pedals;
    std::vector<Curve> curves;
    bool replace = false;   // remplace les pédales de la piste (sinon : ajoutées à la suite)
};

const std::vector<Preset>& presets() {
    static const std::vector<Preset> v = {
        // ---- Espace
        {"Espace", "Petite salle", "Réverbération courte et sèche, pour placer un instrument dans une pièce.", {{"reverb", {{"size", 0.25f}, {"mix", 0.22f}, {"tone", 0.55f}}}}, {}},
        {"Espace", "Cathédrale", "Grande nef : longue queue de réverbération, son lointain et solennel.", {{"reverb", {{"size", 0.92f}, {"mix", 0.48f}, {"tone", 0.42f}}}}, {}},
        {"Espace", "Plaque des années 60", "Réverbération brillante et dense, typique des studios d'époque.", {{"reverb", {{"size", 0.6f}, {"mix", 0.35f}, {"tone", 0.75f}}}}, {}},
        {"Espace", "Écho lointain", "Écho à bande lent avec répétitions qui s'éteignent dans l'espace.",
         {{"delay", {{"time", 0.62f}, {"fb", 0.45f}, {"mix", 0.3f}, {"tone", 0.35f}}}, {"reverb", {{"size", 0.7f}, {"mix", 0.3f}, {"tone", 0.45f}}}}, {}},
        {"Espace", "Slapback rockabilly", "Écho unique très court, le « slap » des guitares et voix des années 50.", {{"delay", {{"time", 0.12f}, {"fb", 0.05f}, {"mix", 0.35f}, {"tone", 0.6f}}}}, {}},
        // ---- Modulation
        {"Modulation", "Chorus doux", "Léger dédoublement qui élargit et adoucit le son.", {{"chorus", {{"rate", 0.25f}, {"depth", 0.4f}, {"mix", 0.4f}}}}, {}},
        {"Modulation", "Phaser psychédélique", "Balayage lent et profond, couleur des années 70.", {{"phaser", {{"rate", 0.2f}, {"depth", 0.85f}, {"mix", 0.6f}}}}, {}},
        {"Modulation", "Trémolo de surf", "Pulsation régulière du volume, rapide et marquée.", {{"trem", {{"rate", 0.65f}, {"depth", 0.7f}}}}, {}},
        {"Modulation", "Orgue tournant", "Chorus et trémolo combinés, à la manière d'un haut-parleur rotatif.",
         {{"chorus", {{"rate", 0.55f}, {"depth", 0.55f}, {"mix", 0.5f}}}, {"trem", {{"rate", 0.55f}, {"depth", 0.3f}}}}, {}},
        // ---- Saturation
        {"Saturation", "Chaleur à lampes", "Saturation légère qui épaissit sans écraser.", {{"drive", {{"drive", 0.3f}, {"tone", 0.45f}, {"level", 0.55f}}}}, {}},
        {"Saturation", "Fuzz des années 60", "Distorsion granuleuse et baveuse des premiers rocks psychédéliques.", {{"fuzz", {{"fuzz", 0.78f}, {"tone", 0.55f}, {"level", 0.45f}}}}, {}},
        {"Saturation", "Octave hurlante", "Fuzz doublé à l'octave haute, pour des solos perçants.",
         {{"fuzz", {{"fuzz", 0.7f}, {"tone", 0.6f}, {"level", 0.45f}}}, {"octave", {{"mix", 0.55f}, {"tone", 0.6f}, {"level", 0.5f}}}}, {}},
        // ---- Dynamique
        {"Dynamique", "Compression douce", "Égalise les nuances sans les écraser.", {{"comp", {{"amount", 0.35f}, {"level", 0.55f}}}}, {}},
        {"Dynamique", "Voix en avant", "Compression marquée et petite salle : la partie passe devant le mixage.",
         {{"comp", {{"amount", 0.6f}, {"level", 0.6f}}}, {"reverb", {{"size", 0.3f}, {"mix", 0.18f}, {"tone", 0.6f}}}}, {}},
        // ---- Wah
        {"Filtres", "Wah automatique", "Filtre qui s'ouvre à chaque attaque (funk, soul).", {{"wah", {{"pedal", 0.5f}, {"auto", 0.85f}, {"q", 0.65f}}}}, {}},
        {"Filtres", "Wah mi-ouverte", "Filtre fixe nasillard, couleur « radio ».", {{"wah", {{"pedal", 0.45f}, {"auto", 0.f}, {"q", 0.75f}}}}, {}},
        // ---- Courbes (keyframes posées sur la piste)
        {"Transitions", "Fondu d'entrée", "Le volume monte de rien à son niveau sur les 2 premières mesures de la piste.", {}, {{"vol", false, {{0.f, 0.f}, {2.f, -1.f}}}}},
        {"Transitions", "Fondu de sortie", "Le volume s'éteint sur les 2 dernières mesures de la piste.", {}, {{"vol", true, {{-2.f, -1.f}, {0.f, 0.f}}}}},
        {"Transitions", "Fondu enchaîné", "Entrée et sortie en fondu (1 mesure chacune).", {}, {{"vol", false, {{0.f, 0.f}, {1.f, -1.f}}}, {"vol", true, {{-1.f, -1.f}, {0.f, 0.f}}}}},
        {"Transitions", "Balayage gauche → droite", "Le son traverse la stéréo de gauche à droite pendant la piste.", {}, {{"pan", false, {{0.f, 0.1f}}}, {"pan", true, {{0.f, 0.9f}}}}},
        {"Transitions", "Montée du filtre", "Le filtre s'ouvre progressivement sur les 4 premières mesures (montée de tension).", {}, {{"mix.cut", false, {{0.f, 0.1f}, {4.f, 1.f}}}}},
        {"Transitions", "Réverbération qui s'étend", "La réverbération grandit sur les 4 dernières mesures (fin aérienne).", {}, {{"mix.rev", true, {{-4.f, 0.2f}, {0.f, 0.85f}}}}},
    };
    return v;
}

const char* kPayload = "SQ_FXPRESET";

const Preset* hovered = nullptr;
}  // namespace

int count() { return int(presets().size()); }

bool applyPreset(App& a, const std::string& tid, int index) {
    if (index < 0 || index >= count()) return false;
    const Preset& pr = presets()[size_t(index)];
    Project& P = a.doc.P;
    Track* t = P.track(tid);
    if (!t) return false;
    double s0 = 1e18, s1 = -1;
    for (auto& r : t->regions) { s0 = std::min(s0, r.s); s1 = std::max(s1, r.s + r.len); }
    if (s1 <= s0) { s0 = 0; s1 = P.barBeats() * 8; }
    const double bb = P.barBeats();
    const float curVol = t->vol;
    a.doc.edit(std::string("Effet : ") + pr.name, [&](Project& Q) {
        Track* tr = Q.track(tid);
        if (!tr) return;
        if (!pr.pedals.empty()) {
            json fx = tr->extra.contains("fx") && tr->extra["fx"].is_object() ? tr->extra["fx"] : json::object();
            if (!fx.contains("pedals") || !fx["pedals"].is_array() || pr.replace) fx["pedals"] = json::array();
            for (auto& pd : pr.pedals) {
                json p = json::object();
                for (auto& [k, v] : pd.p) p[k] = v;
                fx["pedals"].push_back({{"type", pd.type}, {"on", true}, {"p", p}, {"intensity", pd.intensity}});
            }
            tr->extra["fx"] = fx;
        }
        if (!pr.curves.empty()) {
            auto L = tr->extra.contains("auto") ? autom::fromJson(tr->extra["auto"]) : std::vector<autom::Lane>{};
            for (auto& c : pr.curves) {
                autom::Lane* l = nullptr;
                for (auto& x : L) if (x.target == c.target) l = &x;
                if (!l) { L.push_back({c.target, true, {}}); l = &L.back(); }
                for (auto& [bar, v] : c.keys) {
                    double b = (c.fromEnd ? s1 : s0) + double(bar) * bb;
                    float val = v < 0 ? curVol : v;   // -1 : niveau actuel de la piste
                    autom::addKey(*l, std::max(0.0, b), val);
                }
                l->on = true;
            }
            tr->extra["auto"] = autom::toJson(L);
        }
    });
    a.notify(std::string("« ") + pr.name + " » appliqué à " + t->name + " — bouton fx de la piste pour doser");
    return true;
}

void browserList(App& a, const char* query) {
    const float s = theme().scale;
    std::string ql = query ? query : "";
    for (auto& c : ql) c = char(std::tolower(uint8_t(c)));
    auto match = [&](const Preset& p) {
        if (ql.empty()) return true;
        std::string l = std::string(p.name) + " " + p.cat + " " + p.desc;
        for (auto& c : l) c = char(std::tolower(uint8_t(c)));
        return l.find(ql) != std::string::npos;
    };
    ImGui::TextDisabled("Glissez un effet sur une piste (ou double-clic :\npiste sélectionnée).");
    std::string cat;
    bool open = true;
    for (int i = 0; i < count(); ++i) {
        const Preset& p = presets()[size_t(i)];
        if (!match(p)) continue;
        if (cat != p.cat) {
            if (!cat.empty() && open) ImGui::TreePop();
            cat = p.cat;
            ImGui::SetNextItemOpen(true, ImGuiCond_Once);
            open = ImGui::TreeNodeEx(p.cat, ImGuiTreeNodeFlags_SpanAvailWidth);
        }
        if (!open) continue;
        ImGui::PushID(i);
        const bool curve = !p.curves.empty();
        std::string lab = std::string(curve ? ICON_ACTIVITY "  " : ICON_SPARK "  ") + p.name;
        if (ImGui::Selectable(lab.c_str(), false, ImGuiSelectableFlags_AllowDoubleClick, ImVec2(0, 22 * s))) {
            if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) applyPreset(a, a.doc.selTrack, i);
        }
        if (ImGui::BeginDragDropSource(ImGuiDragDropFlags_None)) {
            ImGui::SetDragDropPayload(kPayload, &i, sizeof i);
            ImGui::Text("%s  %s", curve ? ICON_ACTIVITY : ICON_SPARK, p.name);
            ImGui::TextDisabled("Déposer sur une piste");
            ImGui::EndDragDropSource();
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s\n%s", p.name, p.desc);
        ImGui::PopID();
    }
    if (!cat.empty() && open) ImGui::TreePop();
    (void)hovered;
}

bool dropTarget(App& a, const std::string& tid, ImVec2 p0, ImVec2 p1) {
    const ImGuiPayload* pl = ImGui::GetDragDropPayload();
    if (!pl || !pl->IsDataType(kPayload)) return false;
    ImGuiID id = ImGui::GetID(("##fxdrop" + tid).c_str());
    bool done = false;
    if (ImGui::BeginDragDropTargetCustom(ImRect(p0, p1), id)) {
        // la piste survolée s'éclaire pendant le glisser
        ImGui::GetWindowDrawList()->AddRectFilled(p0, p1, col::rgb(10, 132, 255, 50), 4);
        if (const ImGuiPayload* d = ImGui::AcceptDragDropPayload(kPayload, ImGuiDragDropFlags_AcceptNoDrawDefaultRect)) {
            int idx = *static_cast<const int*>(d->Data);
            done = applyPreset(a, tid, idx);
        }
        ImGui::EndDragDropTarget();
    }
    return done;
}

// ----------------------------------------------------------------- bouton « fx » de la piste
void fxButton(App& a, const std::string& tid, float size) {
    const float s = theme().scale;
    Track* t = a.doc.P.track(tid);
    if (!t) return;
    const fx::ChainDesc d = t->extra.contains("fx") ? fx::fromJson(t->extra["fx"]) : fx::ChainDesc{};
    int nOn = 0;
    for (auto& u : d.pedals) nOn += u.on ? 1 : 0;
    const bool any = !d.pedals.empty() || d.ampOn;
    ImGui::PushStyleColor(ImGuiCol_Button, ImGui::ColorConvertU32ToFloat4(nOn ? col::rgb(191, 90, 242) : col::rgb(255, 255, 255, 14)));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImGui::ColorConvertU32ToFloat4(nOn ? col::rgb(210, 130, 255) : col::rgb(255, 255, 255, 34)));
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(nOn ? IM_COL32_WHITE : col::ink2));
    if (ImGui::Button("fx", ImVec2(size, 16 * s))) ImGui::OpenPopup("##fxdose");
    ImGui::PopStyleColor(3);
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip(any ? "Effets de la piste : %d actif(s) — cliquer pour doser" : "Aucun effet : glissez un préréglage depuis « Effets » de la bibliothèque", nOn);
    if (ImGui::BeginPopup("##fxdose")) {
        ImGui::TextUnformatted((std::string("Effets de « ") + t->name + " »").c_str());
        ImGui::Separator();
        if (d.pedals.empty()) ImGui::TextDisabled("Aucune pédale. Onglet « Effets » de la bibliothèque :\nglissez un préréglage sur la piste.");
        int removeAt = -1;
        for (size_t i = 0; i < d.pedals.size(); ++i) {
            const fx::Def* def = fx::pedalDef(d.pedals[i].type);
            if (!def) continue;
            ImGui::PushID(int(i));
            bool on = d.pedals[i].on;
            if (ImGui::Checkbox("##on", &on))
                a.doc.edit("Effet actif", [&](Project& Q) {
                    if (Track* tr = Q.track(tid); tr && tr->extra.contains("fx") && i < tr->extra["fx"]["pedals"].size()) tr->extra["fx"]["pedals"][i]["on"] = on;
                });
            ImGui::SameLine();
            ImGui::Text("%s", def->name);
            ImGui::SameLine(150 * s);
            float in = d.pedals[i].p[fx::kIntensity] * 100;
            ImGui::SetNextItemWidth(150 * s);
            if (ImGui::SliderFloat("##int", &in, 0, 100, "%.0f %%"))
                a.doc.editCoalesced("fxint" + tid + std::to_string(i), [&](Project& Q) {
                    if (Track* tr = Q.track(tid); tr && tr->extra.contains("fx") && i < tr->extra["fx"]["pedals"].size()) tr->extra["fx"]["pedals"][i]["intensity"] = in / 100;
                });
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("Intensité : part de son traité (0 %% = effet coupé, 100 %% = effet plein)");
            ImGui::SameLine();
            if (ImGui::SmallButton(ICON_X)) removeAt = int(i);
            ImGui::PopID();
        }
        if (!ImGui::IsAnyItemActive()) a.doc.endCoalesce();
        if (removeAt >= 0)
            a.doc.edit("Retirer l'effet", [&](Project& Q) {
                if (Track* tr = Q.track(tid); tr && tr->extra.contains("fx")) tr->extra["fx"]["pedals"].erase(size_t(removeAt));
            });
        if (!d.pedals.empty()) {
            ImGui::Separator();
            if (ImGui::Button("Tout couper"))
                a.doc.edit("Effets coupés", [&](Project& Q) {
                    if (Track* tr = Q.track(tid); tr && tr->extra.contains("fx"))
                        for (auto& p : tr->extra["fx"]["pedals"]) p["on"] = false;
                });
            ImGui::SameLine();
            if (ImGui::Button("Tout retirer"))
                a.doc.edit("Retirer les effets", [&](Project& Q) {
                    if (Track* tr = Q.track(tid); tr && tr->extra.contains("fx")) tr->extra["fx"]["pedals"] = json::array();
                });
        }
        ImGui::EndPopup();
    }
}

}  // namespace sq::fxpresets

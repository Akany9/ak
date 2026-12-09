// Panneau « Automation » de la Composition : courbes de keyframes (Bézier, linéaire, paliers) pour le volume,
// le panoramique, l'égaliseur 3 bandes et chaque réglage des pédales / de l'ampli de la piste (modulation,
// réverbération, délai…), plus l'égaliseur de la piste avec sa courbe de réponse.
//
// Souris : double-clic (ou Ctrl+clic) = ajouter une clé ; glisser = déplacer (Maj : sans magnétisme) ;
// glisser une poignée = courbure (Alt : poignées indépendantes) ; clic droit sur une clé = supprimer.
#include <algorithm>
#include <cmath>
#include <cstdio>

#include "app.hpp"
#include "audio.hpp"
#include "core/automation.hpp"
#include "fx.hpp"
#include "icons.hpp"
#include "skeuo.hpp"
#include "theme.hpp"
#include "util.hpp"

namespace sq {

namespace {

struct AutoUi {
    std::string track, target = "vol";
    int sel = -1;            // clé sélectionnée
    int drag = 0;            // 1 clé, 2 poignée entrante, 3 poignée sortante
    float zoom = 36;         // pixels par noire (avant échelle)
    bool snap = true;
};
AutoUi gA;

struct TargetInfo { std::string id, label, group; };

fx::ChainDesc chainOf(const Track& t) { return t.extra.contains("fx") ? fx::fromJson(t.extra.at("fx")) : fx::ChainDesc{}; }
autom::EqParams eqOf(const Track& t) { return t.extra.contains("eq") ? autom::eqFromJson(t.extra.at("eq")) : autom::EqParams{}; }

std::vector<TargetInfo> targetsFor(const Track& t) {
    std::vector<TargetInfo> v = {{"vol", "Volume", "Piste"},
                                 {"pan", "Panoramique", "Piste"},
                                 {"eq.low", "Grave (plateau 120 Hz)", "Égaliseur"},
                                 {"eq.mid", "Médium (cloche)", "Égaliseur"},
                                 {"eq.freq", "Fréquence du médium", "Égaliseur"},
                                 {"eq.high", "Aigu (plateau 6 kHz)", "Égaliseur"}};
    fx::ChainDesc d = chainOf(t);
    for (size_t i = 0; i < d.pedals.size(); ++i) {
        const fx::Def* def = fx::pedalDef(d.pedals[i].type);
        if (!def) continue;
        std::string grp = std::string(def->name) + " (" + def->sub + ")" + (d.pedals[i].on ? "" : " — éteinte");
        v.push_back({"fx." + std::to_string(i) + "." + std::to_string(fx::kIntensity), "Intensité", grp});
        for (size_t k = 0; k < def->knobs.size() && k < 8; ++k)
            v.push_back({"fx." + std::to_string(i) + "." + std::to_string(k), def->knobs[k].label, grp});
    }
    if (d.ampOn)
        if (const fx::Def* def = fx::ampDef(d.amp.type)) {
            v.push_back({"amp." + std::to_string(fx::kIntensity), "Intensité", std::string("Ampli ") + def->name});
            for (size_t k = 0; k < def->knobs.size() && k < 8; ++k)
                v.push_back({"amp." + std::to_string(k), def->knobs[k].label, std::string("Ampli ") + def->name});
        }
    return v;
}

std::string labelOf(const Track& t, const std::string& id) {
    for (auto& x : targetsFor(t))
        if (x.id == id) return x.group + " · " + x.label;
    return id;
}

float staticNorm(const Track& t, const std::string& id) {
    if (id == "vol") return t.vol;
    if (id == "pan") return (std::clamp(t.pan, -1.f, 1.f) + 1) / 2;
    autom::EqParams e = eqOf(t);
    if (id == "eq.low") return autom::toNorm(id, e.low);
    if (id == "eq.mid") return autom::toNorm(id, e.mid);
    if (id == "eq.high") return autom::toNorm(id, e.high);
    if (id == "eq.freq") return autom::toNorm(id, e.freq);
    auto tg = autom::parseTarget(id);
    fx::ChainDesc d = chainOf(t);
    if (tg.kind == autom::Target::Fx && size_t(tg.unit) < d.pedals.size()) return d.pedals[size_t(tg.unit)].p[size_t(tg.knob)];
    if (tg.kind == autom::Target::Amp) return d.amp.p[size_t(tg.knob)];
    return 0.5f;
}

std::string fmtValue(const std::string& id, float n) {
    char b[48];
    if (id == "vol") {
        float g = n * n * 1.6f;
        if (g < 1e-4f) std::snprintf(b, sizeof b, "-inf dB");
        else std::snprintf(b, sizeof b, "%.1f dB", 20 * std::log10(g));
    } else if (id == "pan") {
        float p = n * 2 - 1;
        if (std::fabs(p) < 0.02f) std::snprintf(b, sizeof b, "Centre");
        else std::snprintf(b, sizeof b, "%s %d", p < 0 ? "Gauche" : "Droite", int(std::lround(std::fabs(p) * 100)));
    } else if (id == "eq.freq") std::snprintf(b, sizeof b, "%.0f Hz", autom::toReal(id, n));
    else if (id.rfind("eq.", 0) == 0) std::snprintf(b, sizeof b, "%+.1f dB", autom::toReal(id, n));
    else std::snprintf(b, sizeof b, "%d %%", int(std::lround(n * 100)));
    return b;
}

std::vector<autom::Lane> lanesOf(const Track& t) { return t.extra.contains("auto") ? autom::fromJson(t.extra.at("auto")) : std::vector<autom::Lane>{}; }

autom::Lane* findLane(std::vector<autom::Lane>& L, const std::string& id) {
    for (auto& l : L)
        if (l.target == id) return &l;
    return nullptr;
}

// Modifie les courbes de la piste (un point d'annulation, ou un seul pour tout un glisser).
void editLanes(App& A, const std::string& tid, const std::string& label, bool coalesce, const std::function<void(std::vector<autom::Lane>&)>& fn) {
    auto apply = [&](Project& Q) {
        Track* t = Q.track(tid);
        if (!t) return;
        auto L = lanesOf(*t);
        fn(L);
        L.erase(std::remove_if(L.begin(), L.end(), [](const autom::Lane& l) { return l.keys.empty(); }), L.end());
        if (L.empty()) t->extra.erase("auto");
        else t->extra["auto"] = autom::toJson(L);
    };
    if (coalesce) A.doc.editCoalesced(label, apply);
    else A.doc.edit(label, apply);
}

void editEq(App& A, const std::string& tid, const autom::EqParams& e, bool coalesce) {
    auto apply = [&](Project& Q) {
        if (Track* t = Q.track(tid)) t->extra["eq"] = {{"on", e.on}, {"low", e.low}, {"mid", e.mid}, {"high", e.high}, {"freq", e.freq}};
    };
    if (coalesce) A.doc.editCoalesced("eq" + tid, apply);
    else A.doc.edit("Égaliseur", apply);
}

// Égaliseur de la piste : interrupteur, 4 potentiomètres, courbe de réponse.
void eqColumn(App& A, const Track& t, float w) {
    float s = theme().scale;
    autom::EqParams e = eqOf(t);
    ImGui::PushFont(theme().f.bold);
    ImGui::TextUnformatted("Égaliseur 3 bandes");
    ImGui::PopFont();
    bool on = e.on;
    if (ImGui::Checkbox("Activé##eqon", &on)) { e.on = on; editEq(A, t.id, e, false); }
    // courbe de réponse (avec l'automation au point de lecture)
    autom::Eq3 q;
    auto L = lanesOf(t);
    double here = audio().position();
    auto cur = [&](const char* id, float v) {
        autom::Lane* l = findLane(L, id);
        return l && l->on ? autom::toReal(id, autom::eval(*l, here, autom::toNorm(id, v))) : v;
    };
    q.configure(cur("eq.low", e.low), cur("eq.mid", e.mid), cur("eq.high", e.high), cur("eq.freq", e.freq), 48000);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 a = ImGui::GetCursorScreenPos(), b(a.x + w, a.y + 92 * s);
    dl->AddRectFilled(a, b, col::rgb(22, 22, 24), 6 * s);
    for (double f : {100.0, 1000.0, 10000.0}) {
        float x = a.x + float(std::log(f / 20) / std::log(1000.0)) * w;
        dl->AddLine(ImVec2(x, a.y), ImVec2(x, b.y), col::rgb(255, 255, 255, 18));
    }
    float mid = (a.y + b.y) / 2;
    dl->AddLine(ImVec2(a.x, mid), ImVec2(b.x, mid), col::rgb(255, 255, 255, 30));
    std::vector<ImVec2> pts;
    for (int i = 0; i <= 80; ++i) {
        double f = 20 * std::pow(1000.0, i / 80.0);
        float db = float(std::clamp(q.responseDb(f, 48000), -18.0, 18.0));
        pts.push_back(ImVec2(a.x + w * float(i) / 80, mid - db / 18 * (b.y - a.y) / 2 * 0.9f));
    }
    bool eqAuto = false;
    for (auto& l : L) eqAuto = eqAuto || (l.on && l.target.rfind("eq.", 0) == 0);
    dl->AddPolyline(pts.data(), int(pts.size()), e.on || eqAuto ? col::accent : col::ink3, 0, 2 * s);
    ImGui::Dummy(ImVec2(w, 96 * s));
    // potentiomètres
    struct K { const char* id; const char* lab; float* v; float lo, hi; bool bip; };
    K ks[4] = {{"eql", "Grave", &e.low, -15, 15, true}, {"eqm", "Médium", &e.mid, -15, 15, true}, {"eqf", "Fréq.", &e.freq, 200, 5000, false},
               {"eqh", "Aigu", &e.high, -15, 15, true}};
    float kr = 17 * s, cw = w / 4;
    ImVec2 o = ImGui::GetCursorScreenPos();
    bool changed = false;
    for (int i = 0; i < 4; ++i) {
        ImGui::SetCursorScreenPos(ImVec2(o.x + cw * i + cw / 2 - kr, o.y));
        float nv = i == 2 ? autom::toNorm("eq.freq", *ks[i].v) : *ks[i].v;
        float lo = i == 2 ? 0.f : ks[i].lo, hi = i == 2 ? 1.f : ks[i].hi;
        if (skeuo::knob(ks[i].id, &nv, lo, hi, kr, ks[i].lab, i == 2 ? autom::toNorm("eq.freq", 1000) : 0, ks[i].bip)) {
            *ks[i].v = i == 2 ? autom::toReal("eq.freq", nv) : nv;
            changed = true;
        }
        char vb[24];
        if (i == 2) std::snprintf(vb, sizeof vb, "%.0f Hz", *ks[i].v);
        else std::snprintf(vb, sizeof vb, "%+.1f", *ks[i].v);
        ImFont* tf = theme().f.tiny;
        ImVec2 ls = tf->CalcTextSizeA(tf->FontSize, FLT_MAX, 0, ks[i].lab), vs = tf->CalcTextSizeA(tf->FontSize, FLT_MAX, 0, vb);
        dl->AddText(tf, tf->FontSize, ImVec2(std::round(o.x + cw * i + (cw - ls.x) / 2), o.y + kr * 2 + 3 * s), col::ink2, ks[i].lab);
        dl->AddText(tf, tf->FontSize, ImVec2(std::round(o.x + cw * i + (cw - vs.x) / 2), o.y + kr * 2 + 3 * s + tf->FontSize), col::ink3, vb);
    }
    ImGui::SetCursorScreenPos(ImVec2(o.x, o.y + kr * 2 + 8 * s + theme().f.tiny->FontSize * 2));
    if (changed) {
        if (!e.on) e.on = true;   // toucher un réglage active l'égaliseur
        editEq(A, t.id, e, true);
    }
}

}  // namespace

void App::automationPanel() {
    float s = theme().scale;
    Project& P = doc.P;
    panels.headerButtons(P_Automation);
    if (P.tracks.empty()) {
        ImGui::TextDisabled("Ajoutez une piste pour dessiner des courbes d'automation.");
        return;
    }
    // piste suivie : la piste sélectionnée de la Composition
    if (!doc.selTrack.empty() && P.track(doc.selTrack)) gA.track = doc.selTrack;
    if (!P.track(gA.track)) gA.track = P.tracks.front().id;
    Track& T = *P.track(gA.track);
    std::string tid = T.id;
    auto targets = targetsFor(T);
    if (std::none_of(targets.begin(), targets.end(), [](auto& x) { return x.id == gA.target; })) { gA.target = "vol"; gA.sel = -1; }
    auto L = lanesOf(T);
    autom::Lane* lane = findLane(L, gA.target);
    if (!lane || gA.sel >= int(lane->keys.size())) gA.sel = lane && gA.sel < int(lane->keys.size()) ? gA.sel : -1;
    float def = staticNorm(T, gA.target);

    // ------------------------------------------------ barre d'outils
    ImGui::SetNextItemWidth(150 * s);
    if (ImGui::BeginCombo("##atrack", T.name.c_str())) {
        for (auto& t : P.tracks)
            if (ImGui::Selectable(t.name.c_str(), t.id == tid)) { doc.selTrack = t.id; gA.track = t.id; gA.sel = -1; }
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth(260 * s);
    if (ImGui::BeginCombo("##atarget", labelOf(T, gA.target).c_str(), ImGuiComboFlags_HeightLarge)) {
        std::string grp;
        for (auto& x : targets) {
            if (x.group != grp) { grp = x.group; ImGui::SeparatorText(grp.c_str()); }
            autom::Lane* ex = findLane(L, x.id);
            std::string lab = std::string(ex ? "● " : "   ") + x.label + "##" + x.id;
            if (ImGui::Selectable(lab.c_str(), x.id == gA.target)) { gA.target = x.id; gA.sel = -1; }
            if (ex && ImGui::IsItemHovered()) ImGui::SetTooltip("%zu clé(s)%s", ex->keys.size(), ex->on ? "" : " — courbe désactivée");
        }
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    if (lane) {
        bool on = lane->on;
        if (ImGui::Checkbox("Active", &on)) editLanes(*this, tid, "Activer la courbe", false, [&](auto& M) { if (auto* l = findLane(M, gA.target)) l->on = on; });
        ImGui::SameLine();
        if (ImGui::Button(ICON_TRASH " Effacer")) {
            editLanes(*this, tid, "Effacer la courbe", false, [&](auto& M) { if (auto* l = findLane(M, gA.target)) l->keys.clear(); });
            gA.sel = -1;
        }
        ImGui::SameLine();
    }
    ImGui::Checkbox("Magnétisme", &gA.snap);
    ImGui::SameLine();
    if (ImGui::Button(ICON_ZOOM_OUT "##azo")) gA.zoom = std::max(6.f, gA.zoom / 1.25f);
    ImGui::SameLine();
    if (ImGui::Button(ICON_ZOOM_IN "##azi")) gA.zoom = std::min(240.f, gA.zoom * 1.25f);

    // clé sélectionnée : interpolation, position, valeur
    if (lane && gA.sel >= 0) {
        autom::Key k = lane->keys[size_t(gA.sel)];
        static const char* modes[] = {"Bézier", "Linéaire", "Palier"};
        int m = int(k.mode);
        ImGui::AlignTextToFramePadding();
        ImGui::TextDisabled("Clé %d :", gA.sel + 1);
        ImGui::SameLine();
        if (skeuo::segmented("amode", modes, 3, &m))
            editLanes(*this, tid, "Interpolation", false, [&](auto& M) { if (auto* l = findLane(M, gA.target)) l->keys[size_t(gA.sel)].mode = autom::Mode(m); });
        ImGui::SameLine();
        if (ImGui::Button("Lisser"))
            editLanes(*this, tid, "Lisser la clé", false, [&](auto& M) { if (auto* l = findLane(M, gA.target)) autom::smoothHandles(*l, size_t(gA.sel)); });
        ImGui::SameLine();
        float pb = float(k.b);
        double lo = gA.sel > 0 ? lane->keys[size_t(gA.sel - 1)].b + 1e-3 : 0, hi = gA.sel + 1 < int(lane->keys.size()) ? lane->keys[size_t(gA.sel + 1)].b - 1e-3 : 1e6;
        ImGui::SetNextItemWidth(110 * s);
        int bar = int(k.b / P.barBeats()) + 1;
        double inBar = std::fmod(k.b, P.barBeats()) + 1;
        char fmt[48];
        std::snprintf(fmt, sizeof fmt, "Mes. %d · %.2f", bar, inBar);
        if (ImGui::DragFloat("##apos", &pb, 0.05f, float(lo), float(hi), fmt))
            editLanes(*this, tid, "akpos", true, [&](auto& M) { if (auto* l = findLane(M, gA.target)) l->keys[size_t(gA.sel)].b = std::clamp<double>(pb, lo, hi); });
        ImGui::SameLine();
        float rv = autom::toReal(gA.target, k.v);
        auto rg = autom::rangeOf(gA.target);
        ImGui::SetNextItemWidth(110 * s);
        std::string vf = fmtValue(gA.target, k.v);
        if (ImGui::DragFloat("##aval", &rv, (rg.hi - rg.lo) / 400, rg.lo, rg.hi, vf.c_str(), rg.log ? ImGuiSliderFlags_Logarithmic : 0))
            editLanes(*this, tid, "akval", true, [&](auto& M) { if (auto* l = findLane(M, gA.target)) l->keys[size_t(gA.sel)].v = autom::toNorm(gA.target, rv); });
        ImGui::SameLine();
        if (ImGui::Button(ICON_PLAY " Écouter")) {
            audio().seek(std::max(0.0, k.b - P.barBeats()));
            audio().play();
        }
        ImGui::SameLine();
        if (ImGui::Button(ICON_X " Supprimer")) {
            int idx = gA.sel;
            editLanes(*this, tid, "Supprimer la clé", false, [&](auto& M) { if (auto* l = findLane(M, gA.target)) l->keys.erase(l->keys.begin() + idx); });
            gA.sel = -1;
        }
    } else {
        ImGui::TextDisabled("Double-clic : ajouter une clé · glisser : déplacer (Maj : libre) · poignées : courbure (Alt : indépendantes) · clic droit : supprimer");
    }
    if (!ImGui::IsAnyItemActive()) doc.endCoalesce();

    // ------------------------------------------------ éditeur de courbe + égaliseur
    float eqW = 230 * s;
    ImVec2 avail = ImGui::GetContentRegionAvail();
    float canvasW = std::max(200 * s, avail.x - eqW - 12 * s);
    double endB = std::max(P.endBeat(), 16.0) + P.barBeats() * 4;
    float ppb = gA.zoom * s;
    ImGui::SetNextWindowContentSize(ImVec2(float(endB) * ppb + 20 * s, 0));
    ImGui::BeginChild("##acanvas", ImVec2(canvasW, avail.y), ImGuiChildFlags_Borders, ImGuiWindowFlags_HorizontalScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    if (ImGui::IsWindowHovered() && ImGui::GetIO().MouseWheel != 0) {
        if (ImGui::GetIO().KeyCtrl) gA.zoom = std::clamp(gA.zoom * (ImGui::GetIO().MouseWheel > 0 ? 1.15f : 1 / 1.15f), 6.f, 240.f);
        else ImGui::SetScrollX(ImGui::GetScrollX() - ImGui::GetIO().MouseWheel * 60 * s);
    }
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 o = ImGui::GetCursorScreenPos();
    float H = std::max(80 * s, ImGui::GetContentRegionAvail().y - ImGui::GetStyle().ScrollbarSize * 0.2f);
    float ruler = 18 * s, pad = 10 * s;
    float W = float(endB) * ppb;
    float y0 = o.y + ruler + pad, y1 = o.y + H - pad;
    auto X = [&](double b) { return o.x + float(b) * ppb; };
    auto Y = [&](float v) { return y1 - v * (y1 - y0); };
    auto Bof = [&](float x) { return std::max(0.0, double(x - o.x) / ppb); };
    auto Vof = [&](float y) { return std::clamp((y1 - y) / (y1 - y0), 0.f, 1.f); };
    ImU32 tc = hexColor(effectiveTrackColor(P, T));
    float vx0 = o.x + ImGui::GetScrollX(), vx1 = vx0 + canvasW;
    // fond, grille des mesures, graduations de valeur
    dl->AddRectFilled(ImVec2(vx0, o.y), ImVec2(vx1, o.y + H), col::rgb(24, 24, 27));
    dl->AddRectFilled(ImVec2(vx0, o.y), ImVec2(vx1, o.y + ruler), col::rgb(36, 36, 40));
    for (double b = 0; b <= endB; b += 1) {
        float x = X(b);
        if (x < vx0 - 2 || x > vx1 + 2) continue;
        bool isBar = std::fmod(b, P.barBeats()) < 1e-6;
        dl->AddLine(ImVec2(x, o.y + ruler), ImVec2(x, o.y + H), isBar ? col::rgb(255, 255, 255, 34) : col::rgb(255, 255, 255, 12));
        if (isBar) {
            char nb[12];
            std::snprintf(nb, sizeof nb, "%d", int(b / P.barBeats()) + 1);
            dl->AddText(theme().f.tiny, theme().f.tiny->FontSize, ImVec2(x + 3 * s, o.y + 2 * s), col::ink2, nb);
        }
    }
    for (float g : {0.f, 0.25f, 0.5f, 0.75f, 1.f}) {
        dl->AddLine(ImVec2(vx0, Y(g)), ImVec2(vx1, Y(g)), col::rgb(255, 255, 255, g == 0.5f ? 26 : 14));
        std::string lab = fmtValue(gA.target, g);
        dl->AddText(theme().f.tiny, theme().f.tiny->FontSize, ImVec2(vx0 + 4 * s, Y(g) - (g > 0.9f ? 0 : theme().f.tiny->FontSize)), col::ink3, lab.c_str());
    }
    // autres courbes de la piste en filigrane
    for (auto& l : L) {
        if (l.target == gA.target || !l.on) continue;
        std::vector<ImVec2> pts;
        for (float x = vx0; x <= vx1; x += 4 * s) pts.push_back(ImVec2(x, Y(autom::eval(l, Bof(x), 0.5f))));
        dl->AddPolyline(pts.data(), int(pts.size()), col::rgb(255, 255, 255, 30), 0, 1 * s);
    }
    // courbe éditée : remplissage + trait
    bool active = lane && lane->on;
    ImU32 lineC = active ? mixColor(tc, IM_COL32_WHITE, 0.25f) : col::ink3;
    {
        std::vector<ImVec2> pts;
        for (float x = vx0; x <= vx1 + 2 * s; x += 2 * s) pts.push_back(ImVec2(x, Y(lane ? autom::eval(*lane, Bof(x), def) : def)));
        for (size_t i = 0; i + 1 < pts.size(); ++i) {
            ImU32 fc = (tc & 0x00ffffff) | (active ? 0x30000000u : 0x14000000u);
            dl->AddQuadFilled(pts[i], pts[i + 1], ImVec2(pts[i + 1].x, y1), ImVec2(pts[i].x, y1), fc);
        }
        dl->AddPolyline(pts.data(), int(pts.size()), lineC, 0, (lane ? 2.f : 1.f) * s);
        if (!lane) dl->AddText(ImVec2(vx0 + 60 * s, Y(def) - 18 * s), col::ink3, ("Valeur fixe de la piste : " + fmtValue(gA.target, def)).c_str());
    }
    // boucle et tête de lecture
    if (P.loopOn) {
        dl->AddRectFilled(ImVec2(X(P.loopS), o.y), ImVec2(X(P.loopE), o.y + ruler), col::rgb(10, 132, 255, 70));
    }
    double ph = audio().position();
    dl->AddLine(ImVec2(X(ph), o.y), ImVec2(X(ph), o.y + H), col::rgb(255, 69, 58), 1.5f * s);
    if (lane && audio().playing()) {
        float v = autom::eval(*lane, ph, def);
        dl->AddCircleFilled(ImVec2(X(ph), Y(v)), 4 * s, col::rgb(255, 69, 58));
    }

    // clés et poignées
    ImGui::SetCursorScreenPos(o);
    ImGui::InvisibleButton("##acv", ImVec2(std::max(W, canvasW), H), ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
    bool hovered = ImGui::IsItemHovered();
    ImVec2 mp = ImGui::GetIO().MousePos;
    float hr = 6 * s;
    auto inHandle = [&](const autom::Key& k) { return ImVec2(X(k.b + k.ix), Y(k.v + k.iy)); };
    auto outHandle = [&](const autom::Key& k) { return ImVec2(X(k.b + k.ox), Y(k.v + k.oy)); };
    auto near2 = [&](ImVec2 p) { float dx = p.x - mp.x, dy = p.y - mp.y; return dx * dx + dy * dy <= hr * hr * 2.2f; };
    int hitKey = -1, hitHandle = 0;
    if (lane) {
        for (size_t i = 0; i < lane->keys.size(); ++i) {
            const auto& k = lane->keys[i];
            bool sel = int(i) == gA.sel;
            if (sel) {
                if (i > 0 && lane->keys[i - 1].mode == autom::Mode::Bezier) {
                    ImVec2 h = inHandle(k);
                    dl->AddLine(ImVec2(X(k.b), Y(k.v)), h, col::ink2, 1 * s);
                    dl->AddCircleFilled(h, hr * 0.7f, col::ink);
                    if (hovered && near2(h)) { hitKey = int(i); hitHandle = 2; }
                }
                if (i + 1 < lane->keys.size() && k.mode == autom::Mode::Bezier) {
                    ImVec2 h = outHandle(k);
                    dl->AddLine(ImVec2(X(k.b), Y(k.v)), h, col::ink2, 1 * s);
                    dl->AddCircleFilled(h, hr * 0.7f, col::ink);
                    if (hovered && near2(h)) { hitKey = int(i); hitHandle = 3; }
                }
            }
            ImVec2 c(X(k.b), Y(k.v));
            ImVec2 dia[4] = {ImVec2(c.x, c.y - hr), ImVec2(c.x + hr, c.y), ImVec2(c.x, c.y + hr), ImVec2(c.x - hr, c.y)};
            dl->AddConvexPolyFilled(dia, 4, sel ? col::accent : lineC);
            dl->AddPolyline(dia, 4, IM_COL32(0, 0, 0, 160), ImDrawFlags_Closed, 1 * s);
            if (hovered && hitHandle == 0 && near2(c)) hitKey = int(i);
        }
    }
    auto snapB = [&](double b) {
        if (!gA.snap || ImGui::GetIO().KeyShift || ed.snap <= 0) return b;
        return std::round(b / ed.snap) * ed.snap;
    };
    std::string target = gA.target;
    // ajout : double-clic ou Ctrl+clic sur le vide
    if (hovered && hitKey < 0 &&
        (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) || (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && ImGui::GetIO().KeyCtrl))) {
        double b = snapB(Bof(mp.x));
        float v = Vof(mp.y);
        int newSel = 0;
        editLanes(*this, tid, "Ajouter une clé", false, [&](auto& M) {
            autom::Lane* l = findLane(M, target);
            if (!l) { M.push_back({target, true, {}}); l = &M.back(); }
            for (auto& k : l->keys)
                if (std::fabs(k.b - b) < 1e-6) { k.v = v; return; }
            autom::Key k;
            k.b = b;
            k.v = v;
            l->keys.push_back(k);
            l->sort();
            for (size_t i = 0; i < l->keys.size(); ++i)
                if (l->keys[i].b == b) { newSel = int(i); autom::smoothHandles(*l, i); }
        });
        gA.sel = newSel;
        gA.drag = 0;
    } else if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        gA.sel = hitKey;
        gA.drag = hitKey >= 0 ? (hitHandle ? hitHandle : 1) : 0;
    }
    if (hovered && hitKey >= 0 && hitHandle == 0 && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
        int idx = hitKey;
        editLanes(*this, tid, "Supprimer la clé", false, [&](auto& M) { if (auto* l = findLane(M, target)) l->keys.erase(l->keys.begin() + idx); });
        gA.sel = -1;
    }
    if (gA.drag && lane && gA.sel >= 0 && gA.sel < int(lane->keys.size()) && ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
        if (ImGui::IsMouseDragging(ImGuiMouseButton_Left, 2)) {
            int i = gA.sel, mode = gA.drag;
            bool alt = ImGui::GetIO().KeyAlt;
            double mb = Bof(mp.x);
            float mv = Vof(mp.y);
            float rawV = (y1 - mp.y) / (y1 - y0);
            editLanes(*this, tid, "akdrag" + tid + target, true, [&](auto& M) {
                autom::Lane* l = findLane(M, target);
                if (!l || i >= int(l->keys.size())) return;
                autom::Key& k = l->keys[size_t(i)];
                if (mode == 1) {
                    double lo = i > 0 ? l->keys[size_t(i - 1)].b + 1e-3 : 0, hi = i + 1 < int(l->keys.size()) ? l->keys[size_t(i + 1)].b - 1e-3 : 1e9;
                    k.b = std::clamp(snapB(mb), lo, hi);
                    k.v = mv;
                } else if (mode == 3) {
                    k.ox = float(std::max(0.0, mb - k.b));
                    k.oy = rawV - k.v;
                    if (!alt && k.ox > 1e-4f) k.iy = k.oy / k.ox * k.ix;   // tangente continue
                } else {
                    k.ix = float(std::min(0.0, mb - k.b));
                    k.iy = rawV - k.v;
                    if (!alt && k.ix < -1e-4f) k.oy = k.iy / k.ix * k.ox;
                }
            });
        }
        float tv = gA.drag == 1 ? Vof(mp.y) : lane->keys[size_t(gA.sel)].v;
        ImGui::SetTooltip("%s", fmtValue(target, tv).c_str());
    } else if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
        gA.drag = 0;
    }
    if (hovered && !gA.drag) {
        float v = lane ? autom::eval(*lane, Bof(mp.x), def) : def;
        if (hitKey >= 0) ImGui::SetTooltip("%s (%s)", fmtValue(target, lane->keys[size_t(hitKey)].v).c_str(), hitHandle ? "poignée" : "clé");
        else if (ImGui::GetIO().KeyCtrl) ImGui::SetTooltip("Ajouter : %s", fmtValue(target, Vof(mp.y)).c_str());
        else (void)v;
    }
    if (ImGui::IsWindowFocused() && gA.sel >= 0 && lane && (ImGui::IsKeyPressed(ImGuiKey_Delete) || ImGui::IsKeyPressed(ImGuiKey_Backspace))) {
        int idx = gA.sel;
        editLanes(*this, tid, "Supprimer la clé", false, [&](auto& M) { if (auto* l = findLane(M, target)) l->keys.erase(l->keys.begin() + idx); });
        gA.sel = -1;
    }
    ImGui::EndChild();

    ImGui::SameLine(0, 12 * s);
    ImGui::BeginChild("##aeq", ImVec2(0, avail.y));
    eqColumn(*this, *doc.P.track(tid), ImGui::GetContentRegionAvail().x - 4 * s);
    ImGui::Separator();
    ImGui::TextDisabled("Courbes de la piste :");
    for (auto& l : L) {
        std::string lab = std::string(l.target == gA.target ? "▶ " : "") + labelOf(T, l.target) + " (" + std::to_string(l.keys.size()) + ")";
        if (ImGui::Selectable(lab.c_str(), l.target == gA.target)) { gA.target = l.target; gA.sel = -1; }
    }
    if (L.empty()) ImGui::TextDisabled("aucune");
    ImGui::EndChild();
}

// Commandes de test (SQ_TEST) : "auto=<cible>:b,v|b,v…" pose une courbe sur la piste sélectionnée.
void automationTestAction(App& A, const std::string& spec) {
    auto colon = spec.find(':');
    if (colon == std::string::npos || A.doc.P.tracks.empty()) return;
    std::string target = spec.substr(0, colon), rest = spec.substr(colon + 1);
    if (A.doc.selTrack.empty()) A.doc.selTrack = A.doc.P.tracks.front().id;
    std::vector<autom::Key> keys;
    size_t p = 0;
    while (p < rest.size()) {
        size_t q = rest.find('|', p);
        std::string kv = rest.substr(p, q == std::string::npos ? std::string::npos : q - p);
        double b = 0;
        float v = 0;
        if (std::sscanf(kv.c_str(), "%lf,%f", &b, &v) == 2) { autom::Key k; k.b = b; k.v = v; keys.push_back(k); }
        if (q == std::string::npos) break;
        p = q + 1;
    }
    editLanes(A, A.doc.selTrack, "Courbe (test)", false, [&](auto& M) {
        autom::Lane* l = findLane(M, target);
        if (!l) { M.push_back({target, true, {}}); l = &M.back(); }
        l->keys = keys;
        l->sort();
        for (size_t i = 0; i < l->keys.size(); ++i) autom::smoothHandles(*l, i);
    });
    gA.track = A.doc.selTrack;
    gA.target = target;
    gA.sel = keys.empty() ? -1 : 1 % int(keys.size());
    A.panels.show(P_Automation);
}

}  // namespace sq

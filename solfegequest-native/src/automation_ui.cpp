// Panneau « Automation » de la Composition : courbes de keyframes (Bézier, linéaire, paliers) pour le volume,
// le panoramique, l'égaliseur 3 bandes et chaque réglage des pédales / de l'ampli de la piste (modulation,
// réverbération, délai…), plus l'égaliseur de la piste avec sa courbe de réponse.
//
// Le même éditeur de courbe sert au panneau et aux couloirs d'automation affichés sous chaque piste (Pistes).
//
// Souris, façon After Effects : clic = sélectionner (Maj : ajouter / retirer), glisser dans le vide = rectangle de
// sélection, glisser une clé = déplacer toute la sélection (Maj : sans magnétisme), Ctrl+clic sur une clé =
// linéaire ↔ auto-Bézier, Ctrl+Alt+clic = clé maintenue (palier), poignées = influence / vitesse (Alt : poignées
// indépendantes), chronomètre ⏱ et navigateur ◀ ◆ ▶ à la tête de lecture.
// Clavier : F9 Easy Ease, Maj+F9 entrant, Ctrl+Maj+F9 sortant, J / K clé précédente / suivante, Ctrl+A, Ctrl+C / V,
// Suppr, Échap.
// Façon FL Studio : double-clic ou clic droit dans le vide = ajouter un point, clic droit sur un point = menu des
// courbes (Alt+clic droit : supprimer), rond au milieu d'un segment = tension de la courbe.
#include <algorithm>
#include <cmath>
#include <cstdio>

#include "app.hpp"
#include "catalog.hpp"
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
    float zoom = 36;         // pixels par noire (avant échelle)
    bool snap = true;
};
AutoUi gA;

// Sélection de clés (une seule courbe à la fois : « piste|cible »), glisser en cours, presse-papiers.
struct CurveSel {
    std::string owner;
    std::vector<int> keys;
    int drag = 0;              // 1 clés, 2 poignée entrante, 3 sortante, 4 rectangle, 5 tension
    int dragKey = -1;          // clé de la poignée / segment de la tension
    double grabB = 0, anchorB = 0;
    float grabV = 0, t0 = 0;
    ImVec2 m0;
    std::vector<autom::Key> orig;
    std::vector<int> origSel;
    int hotFrame = -10, hoverFrame = -10;
};
CurveSel gC;
std::vector<autom::Key> gClip;   // clés copiées (positions relatives à la première)

// Couleur propre à chaque courbe (comme les propriétés d'After Effects) : volume jaune, panoramique cyan, réverbération
// violette, écho vert, filtre orange, égaliseur bleu ; les autres réglages reçoivent une teinte stable dérivée du nom.
ImU32 laneColor(const std::string& target, int alpha = 255) {
    struct C { const char* id; int r, g, b; };
    static const C fixed[] = {{"vol", 255, 214, 10},   {"pan", 90, 200, 250},     {"mix.rev", 191, 90, 242}, {"mix.del", 48, 209, 88},
                              {"mix.cut", 255, 159, 10}, {"mix.amb", 255, 120, 180}, {"mix.comp", 255, 99, 71},  {"mix.lowcut", 200, 160, 110},
                              {"eq.low", 64, 156, 255},  {"eq.mid", 94, 92, 230},    {"eq.freq", 150, 140, 255}, {"eq.high", 100, 210, 255}};
    for (auto& c : fixed)
        if (target == c.id) return IM_COL32(c.r, c.g, c.b, alpha);
    uint32_t h = 2166136261u;
    for (char ch : target) h = (h ^ uint8_t(ch)) * 16777619u;
    float hue = float(h % 360) / 360.f, r, g, b;
    ImGui::ColorConvertHSVtoRGB(hue, 0.62f, 1.f, r, g, b);
    return IM_COL32(int(r * 255), int(g * 255), int(b * 255), alpha);
}

// début et fin de la piste (première et dernière région), en temps
bool trackSpan(const Track& t, double& s0, double& s1) {
    s0 = 1e18;
    s1 = -1;
    for (auto& r : t.regions) { s0 = std::min(s0, r.s); s1 = std::max(s1, r.s + r.len); }
    return s1 > s0;
}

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
    // moteur sonore de la piste (sons de la 1.6) : réglages de l'instrument puis tranche de mixage
    if (t.kind != "audio")
        if (const Instrument* in = catalog().inst(t.inst))
            for (auto& c : in->ctl)
                if (int si = autom::stripIndex("p." + c.key); si >= 0) v.push_back({autom::kStripIds[si], c.label, "Instrument (" + in->name + ")"});
    static const char* mixLab[] = {"Filtre (Transform Pad)", "Coupe-bas", "Compression", "Réverbération (envoi)", "Écho (envoi)", "Ambiance (envoi)"};
    for (int k = 5; k < autom::kStripCount; ++k) v.push_back({autom::kStripIds[k], mixLab[k - 5], "Moteur sonore · Mixage"});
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
    if (tg.kind == autom::Target::Strip) {
        if (id.rfind("p.", 0) == 0) {
            std::string k = id.substr(2);
            const json* pj = t.extra.contains("p") && t.extra.at("p").is_object() ? &t.extra.at("p") : nullptr;
            if (pj && pj->contains(k) && (*pj)[k].is_number()) return std::clamp((*pj)[k].get<float>(), 0.f, 1.f);
            if (const Instrument* in = catalog().inst(t.inst))
                for (auto& c : in->ctl)
                    if (c.key == k) return c.def;
            return id == "p.bright" ? 0.5f : 0.f;
        }
        const json* fj = t.extra.contains("fx") && t.extra.at("fx").is_object() ? &t.extra.at("fx") : nullptr;
        auto num = [&](const json* j, const char* k, float d) { return j && j->contains(k) && (*j)[k].is_number() ? std::clamp((*j)[k].get<float>(), 0.f, 1.f) : d; };
        if (id == "mix.cut") return fj && fj->contains("cut") && (*fj)["cut"].is_null() ? 1.f : num(fj, "cut", 1);
        if (id == "mix.lowcut") return num(fj && fj->contains("eq") && (*fj)["eq"].is_object() ? &(*fj)["eq"] : nullptr, "lowcut", 0);
        return num(fj, id.c_str() + 4, 0);
    }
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
    else if (id == "mix.cut") {
        if (n >= 0.99f) std::snprintf(b, sizeof b, "Ouvert");
        else std::snprintf(b, sizeof b, "%.0f Hz", 200 * std::pow(100.f, n));
    } else if (id == "mix.lowcut") {
        if (n <= 0.001f) std::snprintf(b, sizeof b, "Aucun");
        else std::snprintf(b, sizeof b, "%.0f Hz", 20 * std::pow(25.f, n));
    }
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

// ---------------------------------------------------------------- éditeur de courbe partagé (panneau + couloirs)
struct CurveGeom {
    ImVec2 a, b;        // zone interactive (écran)
    float x0 = 0;       // abscisse écran de la noire 0
    float ppb = 1;      // pixels par noire
    float y0 = 0, y1 = 0;   // ordonnées des valeurs 1 et 0
    bool compact = false;
};

std::string ownerOf(const std::string& tid, const std::string& target) { return tid + "|" + target; }

double snapBeat(const App& A, double b) {
    if (!gA.snap || ImGui::GetIO().KeyShift || A.ed.snap <= 0) return b;
    return std::round(b / A.ed.snap) * A.ed.snap;
}

// Applique une opération à la courbe et à sa sélection (un point d'annulation).
void editSel(App& A, const std::string& tid, const std::string& target, const char* label,
             const std::function<void(autom::Lane&, std::vector<int>&)>& fn) {
    std::vector<int> sel = gC.owner == ownerOf(tid, target) ? gC.keys : std::vector<int>{};
    editLanes(A, tid, label, false, [&](auto& M) {
        if (auto* l = findLane(M, target)) fn(*l, sel);
    });
    gC.owner = ownerOf(tid, target);
    gC.keys = sel;
}

void easeSel(App& A, const std::string& tid, const std::string& target, bool in, bool out) {
    editSel(A, tid, target, in && out ? "Easy Ease" : in ? "Easy Ease entrant" : "Easy Ease sortant", [&](autom::Lane& l, std::vector<int>& sel) {
        for (int i : sel) autom::easeKey(l, size_t(i), in, out);
    });
}
void deleteSel(App& A, const std::string& tid, const std::string& target) {
    editSel(A, tid, target, "Supprimer les clés", [&](autom::Lane& l, std::vector<int>& sel) {
        std::vector<int> d = sel;
        std::sort(d.rbegin(), d.rend());
        for (int i : d)
            if (i < int(l.keys.size())) l.keys.erase(l.keys.begin() + i);
        sel.clear();
    });
}
void copySel(const autom::Lane& l) {
    gClip.clear();
    double b0 = 1e18;
    for (int i : gC.keys)
        if (i < int(l.keys.size())) b0 = std::min(b0, l.keys[size_t(i)].b);
    for (int i : gC.keys)
        if (i < int(l.keys.size())) { autom::Key k = l.keys[size_t(i)]; k.b -= b0; gClip.push_back(k); }
}
void pasteAt(App& A, const std::string& tid, const std::string& target, double at) {
    if (gClip.empty()) return;
    std::vector<int> sel;
    editLanes(A, tid, "Coller les clés", false, [&](auto& M) {
        autom::Lane* l = findLane(M, target);
        if (!l) { M.push_back({target, true, {}}); l = &M.back(); }
        for (auto k : gClip) {
            k.b += at;
            int ex = autom::keyAt(*l, k.b, 1e-6);
            if (ex >= 0) l->keys[size_t(ex)] = k;
            else l->keys.push_back(k);
        }
        l->sort();
        for (auto& k : gClip) sel.push_back(autom::keyAt(*l, k.b + at, 1e-6));
    });
    gC.owner = ownerOf(tid, target);
    gC.keys = sel;
}

// Ajoute / retire la clé à la tête de lecture (◆ du navigateur d'After Effects).
void toggleKeyAtPlayhead(App& A, const Track& T, const std::string& target) {
    double ph = audio().position();
    auto L = lanesOf(T);
    autom::Lane* l = findLane(L, target);
    float def = staticNorm(T, target);
    float v = l ? autom::eval(*l, ph, def) : def;
    int at = l ? autom::keyAt(*l, ph, 1e-3) : -1;
    std::string tid = T.id;
    editLanes(A, tid, at >= 0 ? "Retirer la clé" : "Ajouter une clé", false, [&](auto& M) {
        autom::Lane* x = findLane(M, target);
        if (!x) { M.push_back({target, true, {}}); x = &M.back(); }
        if (at >= 0 && at < int(x->keys.size())) x->keys.erase(x->keys.begin() + at);
        else autom::addKey(*x, ph, v);
    });
    gC.owner.clear();
    gC.keys.clear();
}

// Chronomètre et navigateur de clés : ⏱ ◀ ◆ ▶ (renvoie la largeur utilisée)
void keyNav(App& A, const Track& T, const std::string& target) {
    float s = theme().scale;
    auto L = lanesOf(T);
    const autom::Lane* l = findLane(L, target);
    double ph = audio().position();
    std::string tid = T.id;
    ImGui::PushID(target.c_str());
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(4 * s, 2 * s));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(2 * s, 0));
    // chronomètre : active l'animation (clé à la tête de lecture) ou la supprime
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(l ? col::accent : col::ink3));
    if (ImGui::Button(ICON_CLOCK "##sw")) {
        if (l) {
            editLanes(A, tid, "Supprimer l'animation", false, [&](auto& M) { if (auto* x = findLane(M, target)) x->keys.clear(); });
            gC.keys.clear();
        } else {
            float v = staticNorm(T, target);
            editLanes(A, tid, "Animer le réglage", false, [&](auto& M) {
                M.push_back({target, true, {}});
                autom::addKey(M.back(), ph, v);
            });
        }
    }
    ImGui::PopStyleColor();
    tooltip(l ? "Chronomètre : supprimer toutes les clés de ce réglage" : "Chronomètre : animer ce réglage (clé à la tête de lecture)");
    ImGui::SameLine();
    ImGui::BeginDisabled(!l || autom::prevKey(*l, ph) < 0);
    if (ImGui::Button(ICON_CHEVRON_LEFT "##pk")) audio().seek(autom::prevKey(*l, ph));
    ImGui::EndDisabled();
    tooltip("Clé précédente (J)");
    ImGui::SameLine();
    // ◆ : clé à la tête de lecture (pleine si une clé y est déjà)
    bool on = l && autom::keyAt(*l, ph, 1e-3) >= 0;
    float h = ImGui::GetFrameHeight();
    if (ImGui::InvisibleButton("##kd", ImVec2(h, h))) toggleKeyAtPlayhead(A, T, target);
    {
        ImVec2 c((ImGui::GetItemRectMin().x + ImGui::GetItemRectMax().x) / 2, (ImGui::GetItemRectMin().y + ImGui::GetItemRectMax().y) / 2);
        float r = h * 0.3f;
        ImVec2 d[4] = {ImVec2(c.x, c.y - r), ImVec2(c.x + r, c.y), ImVec2(c.x, c.y + r), ImVec2(c.x - r, c.y)};
        ImDrawList* dl = ImGui::GetWindowDrawList();
        if (ImGui::IsItemHovered()) dl->AddRectFilled(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), col::rgb(255, 255, 255, 24), 4 * s);
        if (on) dl->AddConvexPolyFilled(d, 4, col::accent);
        dl->AddPolyline(d, 4, on ? IM_COL32_WHITE : col::ink2, ImDrawFlags_Closed, 1.3f * s);
    }
    tooltip(on ? "Retirer la clé à la tête de lecture" : "Ajouter une clé à la tête de lecture");
    ImGui::SameLine();
    ImGui::BeginDisabled(!l || autom::nextKey(*l, ph) < 0);
    if (ImGui::Button(ICON_CHEVRON_RIGHT "##nk")) audio().seek(autom::nextKey(*l, ph));
    ImGui::EndDisabled();
    tooltip("Clé suivante (K)");
    ImGui::PopStyleVar(2);
    ImGui::PopID();
}

void keyMenuItems(App& A, const std::string& tid, const std::string& target, const autom::Lane* lane) {
    size_t n = gC.keys.size();
    ImGui::TextDisabled("%zu clé%s", n, n > 1 ? "s" : "");
    if (ImGui::MenuItem("Easy Ease", "F9")) easeSel(A, tid, target, true, true);
    if (ImGui::MenuItem("Easy Ease entrant", "Maj+F9")) easeSel(A, tid, target, true, false);
    if (ImGui::MenuItem("Easy Ease sortant", "Ctrl+Maj+F9")) easeSel(A, tid, target, false, true);
    ImGui::Separator();
    if (ImGui::MenuItem("Auto-Bézier"))
        editSel(A, tid, target, "Auto-Bézier", [](autom::Lane& l, std::vector<int>& sel) {
            for (int i : sel) { l.keys[size_t(i)].mode = autom::Mode::Bezier; autom::autoBezier(l, size_t(i)); }
        });
    if (ImGui::MenuItem("Bézier continue (tangente plate)"))
        editSel(A, tid, target, "Lisser", [](autom::Lane& l, std::vector<int>& sel) {
            for (int i : sel) { l.keys[size_t(i)].mode = autom::Mode::Bezier; autom::smoothHandles(l, size_t(i)); }
        });
    if (ImGui::MenuItem("Linéaire", "Ctrl+clic"))
        editSel(A, tid, target, "Linéaire", [](autom::Lane& l, std::vector<int>& sel) {
            for (int i : sel) l.keys[size_t(i)].mode = autom::Mode::Linear;
        });
    if (ImGui::MenuItem("Maintien (palier)", "Ctrl+Alt+clic"))
        editSel(A, tid, target, "Maintien", [](autom::Lane& l, std::vector<int>& sel) {
            for (int i : sel) l.keys[size_t(i)].mode = autom::Mode::Hold;
        });
    if (ImGui::BeginMenu("Tension du segment (FL Studio)")) {
        static const float ts[] = {-1, -0.5f, 0, 0.5f, 1};
        static const char* tl[] = {"Départ très rapide", "Départ rapide", "Droite", "Départ lent", "Départ très lent"};
        for (int k = 0; k < 5; ++k)
            if (ImGui::MenuItem(tl[k]))
                editSel(A, tid, target, "Tension", [&](autom::Lane& l, std::vector<int>& sel) {
                    for (int i : sel) autom::setSegmentTension(l, size_t(i), ts[k]);
                });
        ImGui::EndMenu();
    }
    ImGui::Separator();
    if (ImGui::MenuItem("Copier", "Ctrl+C") && lane) copySel(*lane);
    if (ImGui::MenuItem("Coller à la tête de lecture", "Ctrl+V", false, !gClip.empty())) pasteAt(A, tid, target, audio().position());
    if (n == 1 && lane && gC.keys[0] < int(lane->keys.size()) && ImGui::MenuItem("Aller à la clé")) audio().seek(lane->keys[size_t(gC.keys[0])].b);
    if (ImGui::MenuItem("Supprimer", "Suppr")) deleteSel(A, tid, target);
}

// Dessine la courbe (remplissage, trait, clés, poignées, tensions) et gère la souris et le clavier.
void curveEdit(App& A, const std::string& tid, const std::string& target, const CurveGeom& g) {
    float s = theme().scale;
    Project& P = A.doc.P;
    Track* T = P.track(tid);
    if (!T) return;
    const std::string me = ownerOf(tid, target);
    auto L = lanesOf(*T);
    autom::Lane* lane = findLane(L, target);
    const float def = staticNorm(*T, target);
    if (gC.owner == me) {
        size_t n = lane ? lane->keys.size() : 0;
        gC.keys.erase(std::remove_if(gC.keys.begin(), gC.keys.end(), [&](int i) { return i < 0 || size_t(i) >= n; }), gC.keys.end());
    }
    const bool mine = gC.owner == me;
    auto isSel = [&](int i) { return mine && std::find(gC.keys.begin(), gC.keys.end(), i) != gC.keys.end(); };
    ImDrawList* dl = ImGui::GetWindowDrawList();
    auto X = [&](double b) { return g.x0 + float(b) * g.ppb; };
    auto Y = [&](float v) { return g.y1 - v * (g.y1 - g.y0); };
    auto Bof = [&](float x) { return std::max(0.0, double(x - g.x0) / g.ppb); };
    auto Vof = [&](float y) { return std::clamp((g.y1 - y) / (g.y1 - g.y0), 0.f, 1.f); };
    ImU32 tc = laneColor(target);   // teinte propre à la courbe (volume jaune, panoramique cyan…)
    const bool active = lane && lane->on;
    ImU32 lineC = active ? mixColor(tc, IM_COL32_WHITE, 0.15f) : col::ink3;
    float vx0 = std::max(g.a.x, dl->GetClipRectMin().x), vx1 = std::min(g.b.x, dl->GetClipRectMax().x);
    if (vx1 <= vx0) return;
    // courbe : remplissage + trait
    {
        std::vector<ImVec2> pts;
        for (float x = vx0; x <= vx1 + 2 * s; x += 2 * s) pts.push_back(ImVec2(x, Y(lane ? autom::eval(*lane, Bof(x), def) : def)));
        ImU32 fc = (tc & 0x00ffffff) | (active ? 0x30000000u : 0x14000000u);
        for (size_t i = 0; i + 1 < pts.size(); ++i) dl->AddQuadFilled(pts[i], pts[i + 1], ImVec2(pts[i + 1].x, g.y1), ImVec2(pts[i].x, g.y1), fc);
        dl->AddPolyline(pts.data(), int(pts.size()), lineC, 0, (lane ? 2.f : 1.f) * s);
    }
    double ph = audio().position();
    if (lane && audio().playing()) dl->AddCircleFilled(ImVec2(X(ph), Y(autom::eval(*lane, ph, def))), 3.5f * s, col::rgb(255, 69, 58));

    // zone interactive
    ImGui::SetCursorScreenPos(g.a);
    ImGui::InvisibleButton(("##cv" + me).c_str(), ImVec2(std::max(1.f, g.b.x - g.a.x), std::max(1.f, g.b.y - g.a.y)),
                           ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
    const bool hovered = ImGui::IsItemHovered(), itemActive = ImGui::IsItemActive();
    if (hovered) gC.hoverFrame = ImGui::GetFrameCount();
    ImGuiIO& io = ImGui::GetIO();
    ImVec2 mp = io.MousePos;
    const float hr = (g.compact ? 5.f : 6.f) * s;
    auto near2 = [&](ImVec2 p, float r) { float dx = p.x - mp.x, dy = p.y - mp.y; return dx * dx + dy * dy <= r * r * 2.2f; };
    int hitKey = -1, hitHandle = 0, hitSeg = -1;
    if (lane) {
        const auto& K = lane->keys;
        // tensions (rond au milieu des segments, façon FL Studio)
        for (size_t i = 0; i + 1 < K.size(); ++i) {
            if (K[i].mode == autom::Mode::Hold || std::fabs(K[i + 1].v - K[i].v) < 0.02f) continue;
            float xa = X(K[i].b), xc = X(K[i + 1].b);
            if (xc - xa < 18 * s || xc < vx0 || xa > vx1) continue;
            float xm = (xa + xc) / 2;
            ImVec2 c(xm, Y(autom::eval(*lane, Bof(xm), def)));
            bool hot = hovered && near2(c, hr * 0.8f);
            dl->AddCircle(c, hr * 0.55f, hot || (gC.drag == 5 && mine && gC.dragKey == int(i)) ? IM_COL32_WHITE : (lineC & 0x00ffffff) | 0x90000000u, 0, 1.4f * s);
            if (hot) hitSeg = int(i);
        }
        // clés (losanges) et poignées des clés sélectionnées
        for (size_t i = 0; i < K.size(); ++i) {
            const auto& k = K[i];
            ImVec2 c(X(k.b), Y(k.v));
            if (c.x < vx0 - 40 * s || c.x > vx1 + 40 * s) continue;
            bool sel = isSel(int(i));
            if (sel) {
                if (i > 0 && K[i - 1].mode == autom::Mode::Bezier) {
                    ImVec2 h(X(k.b + k.ix), Y(k.v + k.iy));
                    dl->AddLine(c, h, col::ink2, 1 * s);
                    dl->AddCircleFilled(h, hr * 0.62f, col::ink);
                    if (hovered && near2(h, hr)) { hitKey = int(i); hitHandle = 2; }
                }
                if (i + 1 < K.size() && k.mode == autom::Mode::Bezier) {
                    ImVec2 h(X(k.b + k.ox), Y(k.v + k.oy));
                    dl->AddLine(c, h, col::ink2, 1 * s);
                    dl->AddCircleFilled(h, hr * 0.62f, col::ink);
                    if (hovered && near2(h, hr)) { hitKey = int(i); hitHandle = 3; }
                }
            }
            // forme selon l'interpolation sortante : losange (Bézier), losange creux (linéaire), carré (maintien)
            bool hot = hovered && hitHandle == 0 && near2(c, hr);
            if (hot) hitKey = int(i);
            ImU32 fill = sel ? col::accent : hot ? IM_COL32_WHITE : lineC;
            if (k.mode == autom::Mode::Hold) {
                dl->AddRectFilled(ImVec2(c.x - hr * 0.72f, c.y - hr * 0.72f), ImVec2(c.x + hr * 0.72f, c.y + hr * 0.72f), fill);
                dl->AddRect(ImVec2(c.x - hr * 0.72f, c.y - hr * 0.72f), ImVec2(c.x + hr * 0.72f, c.y + hr * 0.72f), sel ? IM_COL32_WHITE : IM_COL32(0, 0, 0, 160), 0, 0, 1 * s);
            } else {
                ImVec2 dia[4] = {ImVec2(c.x, c.y - hr), ImVec2(c.x + hr, c.y), ImVec2(c.x, c.y + hr), ImVec2(c.x - hr, c.y)};
                if (k.mode == autom::Mode::Linear && !sel) {
                    dl->AddConvexPolyFilled(dia, 4, col::rgb(28, 28, 30));
                    dl->AddPolyline(dia, 4, fill, ImDrawFlags_Closed, 1.6f * s);
                } else {
                    dl->AddConvexPolyFilled(dia, 4, fill);
                    dl->AddPolyline(dia, 4, sel ? IM_COL32_WHITE : IM_COL32(0, 0, 0, 160), ImDrawFlags_Closed, 1 * s);
                }
            }
        }
    }
    if (hitKey >= 0) hitSeg = -1;

    // ---- souris
    auto beginKeyDrag = [&](int key) {
        gC.drag = 1;
        gC.dragKey = key;
        gC.grabB = Bof(mp.x);
        gC.grabV = Vof(mp.y);
        gC.anchorB = lane->keys[size_t(key)].b;
        gC.orig = lane->keys;
        gC.origSel = gC.keys;
    };
    const bool lclick = hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left);
    const bool dclick = hovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left);
    const bool rclick = hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Right);
    auto addAtMouse = [&]() {
        double b = snapBeat(A, Bof(mp.x));
        float v = Vof(mp.y);
        int ns = 0;
        editLanes(A, tid, "Ajouter une clé", false, [&](auto& M) {
            autom::Lane* l = findLane(M, target);
            if (!l) { M.push_back({target, true, {}}); l = &M.back(); }
            ns = int(autom::addKey(*l, b, v));
        });
        gC.owner = me;
        gC.keys = {ns};
        gC.drag = 0;
    };
    if (dclick && hitKey < 0 && hitSeg < 0) addAtMouse();   // double-clic dans le vide : nouvelle clé
    else if (lclick) {
        if (!mine) { gC.owner = me; gC.keys.clear(); }
        if (hitKey >= 0 && hitHandle) {
            gC.drag = hitHandle;
            gC.dragKey = hitKey;
        } else if (hitKey >= 0) {
            if (io.KeyCtrl && io.KeyAlt) {
                int i = hitKey;
                editSel(A, tid, target, "Clé maintenue", [&](autom::Lane& l, std::vector<int>&) { autom::toggleHold(l, size_t(i)); });
                gC.drag = 0;
            } else if (io.KeyCtrl) {
                int i = hitKey;
                editSel(A, tid, target, "Interpolation", [&](autom::Lane& l, std::vector<int>&) { autom::toggleLinear(l, size_t(i)); });
                gC.drag = 0;
            } else if (io.KeyShift) {
                auto it = std::find(gC.keys.begin(), gC.keys.end(), hitKey);
                if (it != gC.keys.end()) { gC.keys.erase(it); gC.drag = 0; }
                else { gC.keys.push_back(hitKey); beginKeyDrag(hitKey); }
            } else {
                if (!isSel(hitKey) || gC.owner != me) gC.keys = {hitKey};
                gC.owner = me;
                beginKeyDrag(hitKey);
            }
        } else if (hitSeg >= 0) {
            gC.drag = 5;
            gC.dragKey = hitSeg;
            gC.m0 = mp;
            gC.t0 = autom::segmentTension(*lane, size_t(hitSeg));
        } else if (io.KeyCtrl) {
            addAtMouse();
        } else {
            gC.drag = 4;   // rectangle de sélection
            gC.m0 = mp;
            gC.origSel = io.KeyShift ? gC.keys : std::vector<int>{};
            if (!io.KeyShift) gC.keys.clear();
        }
    }
    static std::string menuOwner;
    if (rclick) {
        if (hitKey >= 0 && hitHandle == 0) {
            if (io.KeyAlt) {   // Alt+clic droit : supprimer tout de suite
                gC.owner = me;
                gC.keys = {hitKey};
                deleteSel(A, tid, target);
            } else {
                if (!mine || !isSel(hitKey)) { gC.owner = me; gC.keys = {hitKey}; }
                menuOwner = me;
                ImGui::OpenPopup("##keymenu");
            }
        } else if (hitKey < 0 && hitSeg < 0) {
            addAtMouse();   // FL Studio : clic droit dans le vide = point
        }
    }
    if (menuOwner == me && ImGui::BeginPopup("##keymenu")) {
        keyMenuItems(A, tid, target, lane);
        ImGui::EndPopup();
    }
    // glisser
    if (mine && itemActive && ImGui::IsMouseDown(ImGuiMouseButton_Left) && gC.drag) {
        bool moved = ImGui::IsMouseDragging(ImGuiMouseButton_Left, 2);
        if (gC.drag == 1 && moved && lane && !gC.orig.empty()) {
            double db = snapBeat(A, gC.anchorB + (Bof(mp.x) - gC.grabB)) - gC.anchorB;
            float dv = (g.y1 - mp.y) / (g.y1 - g.y0) - gC.grabV;
            std::vector<int> sel = gC.origSel;
            if (std::find(sel.begin(), sel.end(), gC.dragKey) == sel.end()) sel.push_back(gC.dragKey);
            auto orig = gC.orig;
            editLanes(A, tid, "akdrag" + me, true, [&](auto& M) {
                if (auto* l = findLane(M, target)) autom::moveKeys(*l, orig, sel, db, dv);
            });
            gC.keys = sel;
        } else if ((gC.drag == 2 || gC.drag == 3) && moved) {
            int i = gC.dragKey, mode = gC.drag;
            bool alt = io.KeyAlt;
            double mb = Bof(mp.x);
            float rawV = (g.y1 - mp.y) / (g.y1 - g.y0);
            editLanes(A, tid, "akdrag" + me, true, [&](auto& M) {
                autom::Lane* l = findLane(M, target);
                if (!l || i >= int(l->keys.size())) return;
                autom::Key& k = l->keys[size_t(i)];
                if (mode == 3) {
                    double lim = i + 1 < int(l->keys.size()) ? l->keys[size_t(i + 1)].b - k.b : 1e9;
                    k.ox = float(std::clamp(mb - k.b, 0.0, lim));
                    k.oy = rawV - k.v;
                    if (!alt && k.ox > 1e-4f) k.iy = k.oy / k.ox * k.ix;   // tangente continue
                } else {
                    double lim = i > 0 ? k.b - l->keys[size_t(i - 1)].b : 1e9;
                    k.ix = float(std::clamp(mb - k.b, -lim, 0.0));
                    k.iy = rawV - k.v;
                    if (!alt && k.ix < -1e-4f) k.oy = k.iy / k.ix * k.ox;
                }
            });
        } else if (gC.drag == 5 && lane) {
            int i = gC.dragKey;
            if (i + 1 < int(lane->keys.size())) {
                float dv = lane->keys[size_t(i + 1)].v - lane->keys[size_t(i)].v;
                float t = gC.t0 + (mp.y - gC.m0.y) / (60 * s) * (dv > 0 ? 1.f : -1.f);
                editLanes(A, tid, "akdrag" + me, true, [&](auto& M) { if (auto* l = findLane(M, target)) autom::setSegmentTension(*l, size_t(i), t); });
                ImGui::SetTooltip("Tension %+.0f %%", std::clamp(t, -1.f, 1.f) * 100);
            }
        } else if (gC.drag == 4) {
            ImVec2 r0(std::min(gC.m0.x, mp.x), std::min(gC.m0.y, mp.y)), r1(std::max(gC.m0.x, mp.x), std::max(gC.m0.y, mp.y));
            dl->AddRectFilled(r0, r1, col::rgb(10, 132, 255, 40));
            dl->AddRect(r0, r1, col::rgb(10, 132, 255, 200), 0, 0, 1 * s);
            gC.keys = gC.origSel;
            if (lane)
                for (size_t i = 0; i < lane->keys.size(); ++i) {
                    ImVec2 c(X(lane->keys[i].b), Y(lane->keys[i].v));
                    if (c.x >= r0.x && c.x <= r1.x && c.y >= r0.y && c.y <= r1.y && std::find(gC.keys.begin(), gC.keys.end(), int(i)) == gC.keys.end())
                        gC.keys.push_back(int(i));
                }
        }
        if (gC.drag == 1 && lane && gC.dragKey >= 0) {
            // valeur et position de la clé saisie
            double b = snapBeat(A, gC.anchorB + (Bof(mp.x) - gC.grabB));
            int bar = int(b / P.barBeats()) + 1;
            ImGui::SetTooltip("%s · mes. %d · %.2f", fmtValue(target, Vof(mp.y)).c_str(), bar, std::fmod(b, P.barBeats()) + 1);
        } else if ((gC.drag == 2 || gC.drag == 3) && moved) ImGui::SetTooltip("Influence (Alt : poignées indépendantes)");
    }
    if (mine && ImGui::IsItemDeactivated()) {
        gC.drag = 0;
        gC.orig.clear();
        A.doc.endCoalesce();
    }
    // clic ailleurs dans la même fenêtre : la sélection se vide
    if (mine && !hovered && !itemActive && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && ImGui::IsWindowHovered() &&
        !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId))
        gC.keys.clear();
    if (hovered && !gC.drag) {
        if (hitKey >= 0 && lane) {
            const auto& k = lane->keys[size_t(hitKey)];
            const char* mn = k.mode == autom::Mode::Hold ? "maintien" : k.mode == autom::Mode::Linear ? "linéaire" : "Bézier";
            if (hitHandle) ImGui::SetTooltip("Poignée d'influence — glisser (Alt : indépendante)");
            else ImGui::SetTooltip("%s · %s\nCtrl+clic : linéaire/Bézier · Ctrl+Alt+clic : maintien · clic droit : menu", fmtValue(target, k.v).c_str(), mn);
        } else if (hitSeg >= 0) ImGui::SetTooltip("Tension du segment — glisser vers le haut / le bas");
        else if (io.KeyCtrl) ImGui::SetTooltip("Ajouter : %s", fmtValue(target, Vof(mp.y)).c_str());
    }

    // ---- clavier (After Effects)
    const bool focused = ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && !io.WantTextInput;
    if (focused && (hovered || (mine && !gC.keys.empty()))) {
        if (lane && ImGui::IsKeyPressed(ImGuiKey_J, false) && !io.KeyCtrl) { double b = autom::prevKey(*lane, ph); if (b >= 0) audio().seek(b); }
        if (lane && ImGui::IsKeyPressed(ImGuiKey_K, false) && !io.KeyCtrl) { double b = autom::nextKey(*lane, ph); if (b >= 0) audio().seek(b); }
        if (lane && io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_A, false)) {
            gC.owner = me;
            gC.keys.clear();
            for (size_t i = 0; i < lane->keys.size(); ++i) gC.keys.push_back(int(i));
        }
        if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_V, false) && !gClip.empty()) pasteAt(A, tid, target, ph);
    }
    if (focused && mine && !gC.keys.empty() && lane) {
        gC.hotFrame = ImGui::GetFrameCount();
        if (ImGui::IsKeyPressed(ImGuiKey_F9, false)) {
            if (io.KeyCtrl && io.KeyShift) easeSel(A, tid, target, false, true);
            else if (io.KeyShift) easeSel(A, tid, target, true, false);
            else easeSel(A, tid, target, true, true);
        }
        if (ImGui::IsKeyPressed(ImGuiKey_Delete, false) || ImGui::IsKeyPressed(ImGuiKey_Backspace, false)) deleteSel(A, tid, target);
        if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_C, false)) { copySel(*lane); A.notify("Clés copiées"); }
        if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) gC.keys.clear();
    }
}

}  // namespace

// ---------------------------------------------------------------- ligne de volume des clips (Premiere Pro)
// Ligne jaune sur chaque région = courbe de volume de la piste. Ctrl+clic : ajouter une clé ; glisser une clé :
// la déplacer (Maj : sans magnétisme) ; Alt+clic sur une clé : la supprimer ; glisser la ligne entre deux clés :
// monter / descendre ce passage ; sans clé : régler le volume de la piste.
namespace {
struct ClipKf {
    int mode = 0;              // 1 clé, 2 segment, 3 volume fixe
    std::string tid, rid;
    std::vector<autom::Key> orig;
    std::vector<int> sel;
    int k1 = -1, k2 = -1;
    double grabB = 0;
    float grabV = 0, v0 = 0;
};
ClipKf gK;
}  // namespace

bool clipVolumeBusy() { return gK.mode != 0; }

// Courbes d'automation visibles sur les clips (hors volume, qui a sa propre ligne jaune) : chaque courbe dans sa
// couleur, translucide, avec ses keyframes ; double-clic sur une courbe : l'ouvrir dans l'éditeur de courbes.
// Courbe d'un clip en cours d'édition sur la piste (mécanique After Effects complète : curveEdit)
struct ClipEdit { std::string tid, rid, target; };
ClipEdit gCE;

bool clipCurveEditing(const std::string& tid, const std::string& rid) { return gCE.tid == tid && gCE.rid == rid && !gCE.target.empty(); }

void beginClipCurveEdit(App& A, const std::string& tid, const std::string& rid, const std::string& target) {
    gCE = {tid, rid, target};
    gA.track = tid;
    gA.target = target;
    A.doc.selTrack = tid;
    gC.owner = ownerOf(tid, target);
    gC.keys.clear();
}

bool clipCurvesOverlay(App& A, const Track& T, const Region& r, ImVec2 a, ImVec2 b, float x0, float ppb) {
    auto L = lanesOf(T);
    if (b.y - a.y < 14) return false;
    const float s = theme().scale;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImGuiIO& io = ImGui::GetIO();
    const ImVec2 mp = io.MousePos;
    const bool inClip = ImGui::IsMouseHoveringRect(a, b) && ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows) &&
                        !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId);
    float y0 = a.y + 3 * s, y1 = b.y - 3 * s;
    auto Y = [&](float v) { return y1 - v * (y1 - y0); };
    const bool editing = clipCurveEditing(T.id, r.id);
    // fin de l'édition sur place : clic hors du clip, Entrée, ou Échap quand aucune clé n'est sélectionnée
    if (editing) {
        const bool outside = ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !ImGui::IsMouseHoveringRect(a, b) && ImGui::IsWindowHovered();
        const bool noSel = gC.owner != ownerOf(T.id, gCE.target) || gC.keys.empty();
        if (outside || ImGui::IsKeyPressed(ImGuiKey_Enter, false) || (noSel && ImGui::IsKeyPressed(ImGuiKey_Escape, false))) {
            gCE = {};
            return false;
        }
    }
    std::string pick;   // courbe cliquée : passe en édition sur place
    for (auto& l : L) {
        if (l.keys.empty()) continue;
        if (editing && l.target == gCE.target) continue;   // dessinée et éditée par curveEdit
        if (l.target == "vol" && !(editing || !A.ed.clipKf)) continue;   // volume : ligne jaune du clip (clipVolumeOverlay)
        const float dv = staticNorm(T, l.target);
        const int al = editing ? 70 : l.on ? 150 : 60;
        std::vector<ImVec2> pts;
        float xa = std::max(a.x, dl->GetClipRectMin().x), xb = std::min(b.x, dl->GetClipRectMax().x);
        for (float x = xa; x <= xb + 2 * s; x += 3 * s) pts.push_back(ImVec2(std::min(x, xb), Y(autom::eval(l, double(x - x0) / ppb, dv))));
        if (pts.size() < 2) continue;
        // voile coloré sous la courbe, puis le trait
        for (size_t i = 0; i + 1 < pts.size(); ++i)
            dl->AddQuadFilled(pts[i], pts[i + 1], ImVec2(pts[i + 1].x, y1), ImVec2(pts[i].x, y1), laneColor(l.target, editing ? 6 : l.on ? 22 : 8));
        dl->AddPolyline(pts.data(), int(pts.size()), laneColor(l.target, al), 0, 1.5f * s);
        bool nearKey = false;
        for (auto& k : l.keys) {
            if (k.b < r.s - 1e-9 || k.b > r.s + r.len + 1e-9) continue;
            ImVec2 c(x0 + float(k.b) * ppb, Y(k.v));
            float rr = 3.2f * s;
            ImVec2 d[4] = {ImVec2(c.x, c.y - rr), ImVec2(c.x + rr, c.y), ImVec2(c.x, c.y + rr), ImVec2(c.x - rr, c.y)};
            dl->AddConvexPolyFilled(d, 4, laneColor(l.target, std::min(255, al + 60)));
            dl->AddPolyline(d, 4, IM_COL32(0, 0, 0, 120), ImDrawFlags_Closed, 1.f);
            if (std::hypot(mp.x - c.x, mp.y - c.y) < 6 * s) nearKey = true;
        }
        const bool nearLine = std::fabs(Y(autom::eval(l, double(mp.x - x0) / ppb, dv)) - mp.y) < 4 * s;
        if (inClip && (nearLine || nearKey) && pick.empty()) {
            ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            ImGui::SetTooltip("%s : %s\nClic : éditer ici (clics After Effects) · double-clic : éditeur de courbes", labelOf(T, l.target).c_str(),
                              fmtValue(l.target, autom::eval(l, double(mp.x - x0) / ppb, dv)).c_str());
            if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
                gA.track = T.id;
                gA.target = l.target;
                A.doc.selTrack = T.id;
                A.panels.show(P_Automation);
                gCE = {};
                return true;
            }
            if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) pick = l.target;
        }
    }
    if (!pick.empty()) {
        beginClipCurveEdit(A, T.id, r.id, pick);
        return true;
    }
    if (!clipCurveEditing(T.id, r.id)) return false;
    // édition sur place : la zone du clip devient l'éditeur de la courbe (sélection, rectangle, Ctrl+clic linéaire / Bézier,
    // poignées, Alt, F9 Easy Ease, J/K, Ctrl+C/V, Suppr), comme une propriété dépliée dans After Effects
    dl->AddRectFilled(a, b, IM_COL32(0, 0, 0, 70), 4 * s);
    dl->AddRect(a, b, laneColor(gCE.target, 200), 4 * s, 0, 1.5f * s);
    CurveGeom g;
    g.a = a;
    g.b = b;
    g.x0 = x0;
    g.ppb = ppb;
    g.y0 = y0;
    g.y1 = y1;
    g.compact = true;
    curveEdit(A, T.id, gCE.target, g);
    {   // pastille : courbe éditée et sortie
        std::string nm = labelOf(T, gCE.target);
        if (size_t k = nm.rfind(" · "); k != std::string::npos) nm = nm.substr(k + 3 + 1 - 1);
        std::string lab = nm + "  ·  Entrée : terminer";
        ImFont* f = theme().f.tiny;
        ImVec2 ts = f->CalcTextSizeA(f->FontSize, FLT_MAX, 0, lab.c_str());
        ImVec2 p(std::max(a.x, dl->GetClipRectMin().x) + 4 * s, a.y + 2 * s);
        dl->AddRectFilled(p, ImVec2(p.x + ts.x + 8 * s, p.y + ts.y + 2 * s), laneColor(gCE.target, 210), 3 * s);
        dl->AddText(f, f->FontSize, ImVec2(p.x + 4 * s, p.y + 1 * s), IM_COL32(20, 20, 22, 255), lab.c_str());
    }
    return true;
}

bool clipVolumeOverlay(App& A, const Track& T, const Region& r, ImVec2 a, ImVec2 b, float x0, float ppb) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImGuiIO& io = ImGui::GetIO();
    const float s = theme().scale;
    auto L = lanesOf(T);
    const autom::Lane* lane = nullptr;
    for (auto& l : L)
        if (l.target == "vol") { lane = &l; break; }
    const float fallback = staticNorm(T, "vol");
    const float top = a.y + 3 * s, bot = b.y - 3 * s;
    auto yOf = [&](float v) { return bot - (bot - top) * std::clamp(v, 0.f, 1.f); };
    auto vOf = [&](float y) { return std::clamp((bot - y) / std::max(1.f, bot - top), 0.f, 1.f); };
    auto valAt = [&](double beat) { return lane && lane->on ? autom::eval(*lane, beat, fallback) : fallback; };
    const ImU32 yel = IM_COL32(255, 214, 64, 235), yelD = IM_COL32(0, 0, 0, 120);
    // ligne
    {
        const int n = std::clamp(int((b.x - a.x) / (3 * s)), 2, 600);
        ImVec2 prev;
        for (int i = 0; i <= n; ++i) {
            float x = a.x + (b.x - a.x) * float(i) / float(n);
            ImVec2 p(x, yOf(valAt((x - x0) / ppb)));
            if (i) {
                dl->AddLine(ImVec2(prev.x, prev.y + 1), ImVec2(p.x, p.y + 1), yelD, 2.f);
                dl->AddLine(prev, p, yel, 1.6f * s);
            }
            prev = p;
        }
    }
    // clés visibles dans la région
    const ImVec2 mp = io.MousePos;
    int hk = -1;
    float best = 8 * s;
    if (lane)
        for (size_t i = 0; i < lane->keys.size(); ++i) {
            const auto& k = lane->keys[i];
            if (k.b < r.s - 1e-9 || k.b > r.s + r.len + 1e-9) continue;
            ImVec2 c(x0 + float(k.b) * ppb, yOf(k.v));
            float d = std::hypot(mp.x - c.x, mp.y - c.y);
            if (d < best) { best = d; hk = int(i); }
            const bool on = gK.mode == 1 && gK.tid == T.id && std::find(gK.sel.begin(), gK.sel.end(), int(i)) != gK.sel.end();
            float rr = 4.5f * s;
            ImVec2 q[4] = {{c.x, c.y - rr}, {c.x + rr, c.y}, {c.x, c.y + rr}, {c.x - rr, c.y}};
            dl->AddConvexPolyFilled(q, 4, on ? IM_COL32_WHITE : yel);
            dl->AddPolyline(q, 4, IM_COL32(0, 0, 0, 160), ImDrawFlags_Closed, 1.f);
        }
    const bool inside = ImGui::IsMouseHoveringRect(a, b);   // tient compte du découpage (région en partie hors du panneau)
    const double mb = (mp.x - x0) / ppb;
    const bool nearLine = inside && std::fabs(mp.y - yOf(valAt(mb))) < 5 * s;
    const bool canClick = inside && ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows) && !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId);
    bool grabbed = false;
    const std::string tid = T.id;
    if (gK.mode == 0 && canClick && (hk >= 0 || nearLine || io.KeyCtrl || io.KeySuper)) {
        ImGui::SetMouseCursor(hk >= 0 || io.KeyCtrl ? ImGuiMouseCursor_Hand : ImGuiMouseCursor_ResizeNS);
        char tip[96];
        std::snprintf(tip, sizeof tip, "Volume : %s", fmtValue("vol", hk >= 0 ? lane->keys[size_t(hk)].v : valAt(mb)).c_str());
        ImGui::SetTooltip("%s\n%s", tip, hk >= 0 ? "Glisser : déplacer · Alt+clic : supprimer" : io.KeyCtrl ? "Clic : ajouter une clé" : "Glisser : monter / descendre ce passage");
    }
    if (gK.mode == 0 && canClick && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        if (hk >= 0 && io.KeyAlt) {
            const int k = hk;
            editLanes(A, tid, "Supprimer une clé de volume", false, [&](std::vector<autom::Lane>& LL) {
                if (autom::Lane* l = findLane(LL, "vol"); l && k < int(l->keys.size())) l->keys.erase(l->keys.begin() + k);
            });
            grabbed = true;
        } else if (hk >= 0 || io.KeyCtrl || io.KeySuper) {
            int k = hk;
            if (k < 0) {   // Ctrl+clic : nouvelle clé sur la ligne (à la hauteur du clic)
                const double nb = snapBeat(A, mb);
                const float nv = nearLine ? valAt(nb) : vOf(mp.y);
                editLanes(A, tid, "Clé de volume", false, [&](std::vector<autom::Lane>& LL) {
                    autom::Lane* l = findLane(LL, "vol");
                    if (!l) {
                        LL.push_back(autom::Lane{});
                        l = &LL.back();
                        l->target = "vol";
                    }
                    k = int(autom::addKey(*l, nb, nv));
                });
            }
            Track* tt = A.doc.P.track(tid);
            auto L2 = tt ? lanesOf(*tt) : std::vector<autom::Lane>{};
            if (autom::Lane* l = findLane(L2, "vol"); l && k >= 0 && k < int(l->keys.size())) {
                gK = ClipKf{};
                gK.mode = 1;
                gK.tid = tid;
                gK.rid = r.id;
                gK.orig = l->keys;
                gK.sel = {k};
                gK.grabB = mb;
                gK.grabV = vOf(mp.y);
            }
            grabbed = true;
        } else if (nearLine) {
            gK = ClipKf{};
            gK.tid = tid;
            gK.rid = r.id;
            gK.grabV = vOf(mp.y);
            if (!lane || lane->keys.empty()) { gK.mode = 3; gK.v0 = T.vol; }
            else {
                gK.mode = 2;
                gK.orig = lane->keys;
                const auto& K = lane->keys;
                auto it = std::upper_bound(K.begin(), K.end(), mb, [](double x, const autom::Key& kk) { return x < kk.b; });
                gK.k2 = it == K.end() ? -1 : int(it - K.begin());
                gK.k1 = it == K.begin() ? -1 : int(it - K.begin()) - 1;
            }
            grabbed = true;
        }
    }
    if (gK.mode != 0 && gK.rid == r.id) {
        if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            const float dv = vOf(mp.y) - gK.grabV;
            if (gK.mode == 1) {
                double db = snapBeat(A, gK.orig[size_t(gK.sel[0])].b + (mb - gK.grabB)) - gK.orig[size_t(gK.sel[0])].b;
                auto orig = gK.orig;
                auto sel = std::vector<int>{gK.sel[0]};
                editLanes(A, tid, "autoclip" + tid, true, [&](std::vector<autom::Lane>& LL) {
                    if (autom::Lane* l = findLane(LL, "vol")) autom::moveKeys(*l, orig, sel, db, dv);
                });
                ImGui::SetTooltip("Volume : %s", fmtValue("vol", std::clamp(gK.orig[size_t(gK.sel[0])].v + dv, 0.f, 1.f)).c_str());
            } else if (gK.mode == 2) {
                auto orig = gK.orig;
                const int k1 = gK.k1, k2 = gK.k2;
                editLanes(A, tid, "autoclip" + tid, true, [&](std::vector<autom::Lane>& LL) {
                    if (autom::Lane* l = findLane(LL, "vol")) {
                        for (int k : {k1, k2})
                            if (k >= 0 && k < int(l->keys.size()) && k < int(orig.size())) l->keys[size_t(k)].v = std::clamp(orig[size_t(k)].v + dv, 0.f, 1.f);
                    }
                });
            } else {
                const float nv = std::clamp(gK.v0 + dv, 0.f, 1.f);
                A.doc.editCoalesced("vol" + tid, [&](Project& Q) { if (Track* q = Q.track(tid)) q->vol = nv; });
                ImGui::SetTooltip("Volume : %s", fmtValue("vol", nv).c_str());
            }
        } else {
            gK.mode = 0;
            A.doc.endCoalesce();
        }
    }
    return grabbed || gK.mode != 0;
}

bool curveKeysHot() {
    int f = ImGui::GetFrameCount();
    return (gC.hotFrame >= f - 1 && !gC.keys.empty()) || gC.hoverFrame >= f - 1;
}

// U (After Effects) : ouvre un couloir par réglage animé de la piste (le volume s'il n'y en a aucun), ou les referme.
void App::toggleAutoLanes(const std::string& tid) {
    if (autoLanes_.erase(tid)) return;
    const Track* T = doc.P.track(tid);
    if (!T) return;
    std::vector<std::string> v;
    for (auto& l : lanesOf(*T)) v.push_back(l.target);
    if (v.empty()) v.push_back("vol");
    autoLanes_[tid] = v;
}

// Couloir d'automation sous une piste (Pistes) : en-tête (réglage, chronomètre, navigateur de clés, valeur)
void App::autoLaneHeader(const std::string& tid, size_t idx, ImVec2 a, ImVec2 b) {
    float s = theme().scale;
    Track* T = doc.P.track(tid);
    auto al = autoLanes_.find(tid);
    if (!T || al == autoLanes_.end() || idx >= al->second.size()) return;
    std::string target = al->second[idx];
    auto targets = targetsFor(*T);
    if (std::none_of(targets.begin(), targets.end(), [&](auto& x) { return x.id == target; })) target = al->second[idx] = "vol";
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImU32 tc = hexColor(effectiveTrackColor(doc.P, *T));
    dl->AddRectFilled(a, b, col::rgb(30, 30, 33));
    dl->AddRectFilled(a, ImVec2(a.x + 5 * s, b.y), (tc & 0x00ffffff) | 0x90000000u);
    dl->AddLine(ImVec2(a.x, b.y - 1), ImVec2(b.x, b.y - 1), col::rgb(0, 0, 0, 120));
    ImGui::PushID(("al" + tid + std::to_string(idx)).c_str());
    ImGui::PushFont(theme().f.small);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(5 * s, 2 * s));
    auto L = lanesOf(*T);
    ImGui::SetCursorScreenPos(ImVec2(a.x + 12 * s, a.y + 6 * s));
    ImGui::SetNextItemWidth(b.x - a.x - 66 * s);
    auto lab = [&](const std::string& id) {
        for (auto& x : targets)
            if (x.id == id) return x.label;
        return id;
    };
    if (ImGui::BeginCombo("##alt", lab(target).c_str(), ImGuiComboFlags_HeightLarge)) {
        std::string grp;
        for (auto& x : targets) {
            if (x.group != grp) { grp = x.group; ImGui::SeparatorText(grp.c_str()); }
            autom::Lane* ex = findLane(L, x.id);
            std::string l = std::string(ex ? "● " : "   ") + x.label + "##" + x.id;
            if (ImGui::Selectable(l.c_str(), x.id == target)) al->second[idx] = x.id;
        }
        ImGui::EndCombo();
    }
    tooltip(labelOf(*T, target).c_str());
    ImGui::SameLine(0, 3 * s);
    bool close = false;
    if (ImGui::Button(ICON_PLUS "##ala")) {
        // un couloir de plus : le premier réglage animé non affiché, sinon le suivant de la liste
        std::string add;
        for (auto& l : L)
            if (std::find(al->second.begin(), al->second.end(), l.target) == al->second.end()) { add = l.target; break; }
        if (add.empty())
            for (auto& x : targets)
                if (std::find(al->second.begin(), al->second.end(), x.id) == al->second.end()) { add = x.id; break; }
        if (!add.empty()) al->second.insert(al->second.begin() + long(idx) + 1, add);
    }
    tooltip("Ajouter un couloir (autre réglage)");
    ImGui::SameLine(0, 3 * s);
    if (ImGui::Button(ICON_X "##alx")) close = true;
    tooltip("Masquer ce couloir");
    ImGui::SetCursorScreenPos(ImVec2(a.x + 12 * s, a.y + 34 * s));
    keyNav(*this, *T, target);
    ImGui::SameLine(0, 6 * s);
    autom::Lane* l = findLane(L, target);
    float v = l && l->on ? autom::eval(*l, audio().position(), staticNorm(*T, target)) : staticNorm(*T, target);
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(l ? col::ink : col::ink3), "%s", fmtValue(target, v).c_str());
    ImGui::PopStyleVar();
    ImGui::PopFont();
    ImGui::PopID();
    if (close) {
        al->second.erase(al->second.begin() + long(idx));
        if (al->second.empty()) autoLanes_.erase(al);
    }
}

// Courbe d'expression dans une zone quelconque (sous le piano roll : x0 = abscisse de la noire 0 du projet)
void App::exprCurve(const std::string& tid, const std::string& target, ImVec2 a, ImVec2 b, float x0, float ppb) {
    float s = theme().scale;
    if (!doc.P.track(tid)) return;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    float vx0 = std::max(a.x, dl->GetClipRectMin().x), vx1 = std::min(b.x, dl->GetClipRectMax().x);
    CurveGeom g;
    g.a = a;
    g.b = b;
    g.x0 = x0;
    g.ppb = ppb;
    g.y0 = a.y + 7 * s;
    g.y1 = b.y - 7 * s;
    g.compact = true;
    for (float q : {0.f, 0.25f, 0.5f, 0.75f, 1.f}) {
        float y = g.y1 - q * (g.y1 - g.y0);
        dl->AddLine(ImVec2(vx0, y), ImVec2(vx1, y), col::rgb(255, 255, 255, q == 0.5f ? 18 : 9));
    }
    curveEdit(*this, tid, target, g);
}

bool App::autoTargetCombo(const char* id, const std::string& tid, std::string* target, float width) {
    const Track* T = doc.P.track(tid);
    if (!T) return false;
    auto targets = targetsFor(*T);
    auto L = lanesOf(*T);
    bool changed = false;
    ImGui::SetNextItemWidth(width);
    std::string cur = *target;
    for (auto& x : targets)
        if (x.id == *target) cur = x.label;
    if (ImGui::BeginCombo(id, cur.c_str(), ImGuiComboFlags_HeightLarge)) {
        std::string grp;
        for (auto& x : targets) {
            if (x.group != grp) { grp = x.group; ImGui::SeparatorText(grp.c_str()); }
            std::string l = std::string(findLane(L, x.id) ? "● " : "   ") + x.label + "##" + x.id;
            if (ImGui::Selectable(l.c_str(), x.id == *target)) { *target = x.id; changed = true; }
        }
        ImGui::EndCombo();
    }
    return changed;
}

void App::autoKeyNav(const std::string& tid, const std::string& target) {
    if (const Track* T = doc.P.track(tid)) keyNav(*this, *T, target);
}

// Couloir d'automation : courbe éditable alignée sur la grille des pistes
void App::autoLaneCurve(const std::string& tid, size_t idx, ImVec2 a, ImVec2 b, float x0, float ppb) {
    float s = theme().scale;
    Track* T = doc.P.track(tid);
    auto it = autoLanes_.find(tid);
    if (!T || it == autoLanes_.end() || idx >= it->second.size()) return;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    float vx0 = std::max(a.x, dl->GetClipRectMin().x), vx1 = std::min(b.x, dl->GetClipRectMax().x);
    dl->AddRectFilled(ImVec2(vx0, a.y), ImVec2(vx1, b.y), col::rgb(26, 26, 29, 235));
    dl->AddLine(ImVec2(vx0, b.y - 1), ImVec2(vx1, b.y - 1), col::rgb(0, 0, 0, 120));
    CurveGeom g;
    g.a = a;
    g.b = b;
    g.x0 = x0;
    g.ppb = ppb;
    g.y0 = a.y + 7 * s;
    g.y1 = b.y - 7 * s;
    g.compact = true;
    for (float q : {0.f, 0.5f, 1.f}) {
        float y = g.y1 - q * (g.y1 - g.y0);
        dl->AddLine(ImVec2(vx0, y), ImVec2(vx1, y), col::rgb(255, 255, 255, q == 0.5f ? 16 : 10));
    }
    std::string target = it->second[idx];
    curveEdit(*this, tid, target, g);
}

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
    if (std::none_of(targets.begin(), targets.end(), [](auto& x) { return x.id == gA.target; })) { gA.target = "vol"; }
    auto L = lanesOf(T);
    autom::Lane* lane = findLane(L, gA.target);
    float def = staticNorm(T, gA.target);

    // ------------------------------------------------ barre d'outils
    ImGui::SetNextItemWidth(150 * s);
    if (ImGui::BeginCombo("##atrack", T.name.c_str())) {
        for (auto& t : P.tracks)
            if (ImGui::Selectable(t.name.c_str(), t.id == tid)) { doc.selTrack = t.id; gA.track = t.id; }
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
            if (ImGui::Selectable(lab.c_str(), x.id == gA.target)) gA.target = x.id;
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
        }
        ImGui::SameLine();
    }
    ImGui::Checkbox("Magnétisme", &gA.snap);
    ImGui::SameLine();
    if (ImGui::Button(ICON_ZOOM_OUT "##azo")) gA.zoom = std::max(6.f, gA.zoom / 1.25f);
    ImGui::SameLine();
    if (ImGui::Button(ICON_ZOOM_IN "##azi")) gA.zoom = std::min(240.f, gA.zoom * 1.25f);
    ImGui::SameLine();
    static bool fitReq = false;
    if (ImGui::Button("Ajuster")) fitReq = true;   // After Effects : « ajuster tous les graphiques à la vue »
    tooltip("Cadrer la piste entière (de son début à sa fin) dans l'éditeur");

    ImGui::SameLine();
    keyNav(*this, T, gA.target);
    // clés sélectionnées : interpolation, Easy Ease, position, valeur
    const std::string me = ownerOf(tid, gA.target);
    int one = gC.owner == me && gC.keys.size() == 1 && lane && gC.keys[0] < int(lane->keys.size()) ? gC.keys[0] : -1;
    if (lane && gC.owner == me && !gC.keys.empty()) {
        ImGui::AlignTextToFramePadding();
        if (one >= 0) ImGui::TextDisabled("Clé %d :", one + 1);
        else ImGui::TextDisabled("%zu clés :", gC.keys.size());
        ImGui::SameLine();
        if (one >= 0) {
            autom::Key k = lane->keys[size_t(one)];
            static const char* modes[] = {"Bézier", "Linéaire", "Maintien"};
            int m = int(k.mode);
            if (skeuo::segmented("amode", modes, 3, &m))
                editSel(*this, tid, gA.target, "Interpolation", [&](autom::Lane& l, std::vector<int>&) { l.keys[size_t(one)].mode = autom::Mode(m); });
            ImGui::SameLine();
        }
        if (ImGui::Button("Easy Ease")) easeSel(*this, tid, gA.target, true, true);
        tooltip("F9 — vitesse nulle aux clés (influence 33 %)");
        ImGui::SameLine();
        if (ImGui::Button("Entrant")) easeSel(*this, tid, gA.target, true, false);
        tooltip("Easy Ease entrant (Maj+F9)");
        ImGui::SameLine();
        if (ImGui::Button("Sortant")) easeSel(*this, tid, gA.target, false, true);
        tooltip("Easy Ease sortant (Ctrl+Maj+F9)");
        ImGui::SameLine();
        if (ImGui::Button("Auto-Bézier"))
            editSel(*this, tid, gA.target, "Auto-Bézier", [](autom::Lane& l, std::vector<int>& sel) {
                for (int i : sel) { l.keys[size_t(i)].mode = autom::Mode::Bezier; autom::autoBezier(l, size_t(i)); }
            });
        ImGui::SameLine();
        if (one >= 0) {
            autom::Key k = lane->keys[size_t(one)];
            float pb = float(k.b);
            double lo = one > 0 ? lane->keys[size_t(one - 1)].b + 1e-3 : 0, hi = one + 1 < int(lane->keys.size()) ? lane->keys[size_t(one + 1)].b - 1e-3 : 1e6;
            ImGui::SetNextItemWidth(110 * s);
            char fmt[48];
            std::snprintf(fmt, sizeof fmt, "Mes. %d · %.2f", int(k.b / P.barBeats()) + 1, std::fmod(k.b, P.barBeats()) + 1);
            if (ImGui::DragFloat("##apos", &pb, 0.05f, float(lo), float(hi), fmt))
                editLanes(*this, tid, "akpos", true, [&](auto& M) { if (auto* l = findLane(M, gA.target)) l->keys[size_t(one)].b = std::clamp<double>(pb, lo, hi); });
            ImGui::SameLine();
            float rv = autom::toReal(gA.target, k.v);
            auto rg = autom::rangeOf(gA.target);
            ImGui::SetNextItemWidth(110 * s);
            std::string vf;
            for (char c : fmtValue(gA.target, k.v)) { vf += c; if (c == '%') vf += '%'; }   // format ImGui : « % » → « %% »
            if (ImGui::DragFloat("##aval", &rv, (rg.hi - rg.lo) / 400, rg.lo, rg.hi, vf.c_str(), rg.log ? ImGuiSliderFlags_Logarithmic : 0))
                editLanes(*this, tid, "akval", true, [&](auto& M) { if (auto* l = findLane(M, gA.target)) l->keys[size_t(one)].v = autom::toNorm(gA.target, rv); });
            ImGui::SameLine();
            if (ImGui::Button(ICON_PLAY " Écouter")) {
                audio().seek(std::max(0.0, k.b - P.barBeats()));
                audio().play();
            }
            ImGui::SameLine();
        }
        if (ImGui::Button(ICON_X " Supprimer")) deleteSel(*this, tid, gA.target);
    } else {
        ImGui::TextDisabled("Clic : sélection (Maj : +) · glisser le vide : rectangle · Ctrl+clic clé : linéaire/Bézier · F9 : Easy Ease · "
                            "double-clic / clic droit : point · rond : tension · J/K : clés");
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
    if (fitReq) {
        fitReq = false;
        double s0, s1;
        if (!trackSpan(T, s0, s1)) { s0 = 0; s1 = std::max(P.endBeat(), 16.0); }
        double span = std::max(1.0, s1 - s0) * 1.08;
        gA.zoom = std::clamp(float((canvasW - 20 * s) / span / s), 6.f, 240.f);
        ImGui::SetScrollX(std::max(0.f, float(s0 - span * 0.04) * gA.zoom * s));
    }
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
    // début et fin de la piste : repères dorés, l'extérieur est assombri (comme les points d'entrée / sortie d'un calque)
    {
        double s0, s1;
        if (trackSpan(T, s0, s1)) {
            const ImU32 gold = col::rgb(246, 196, 90), shade = col::rgb(0, 0, 0, 70);
            if (X(s0) > vx0) dl->AddRectFilled(ImVec2(vx0, o.y + ruler), ImVec2(std::min(X(s0), vx1), o.y + H), shade);
            if (X(s1) < vx1) dl->AddRectFilled(ImVec2(std::max(X(s1), vx0), o.y + ruler), ImVec2(vx1, o.y + H), shade);
            auto mark = [&](double b, const char* lab, bool start) {
                float x = X(b);
                if (x < vx0 - 60 * s || x > vx1 + 60 * s) return;
                for (float yy = o.y + ruler; yy < o.y + H; yy += 8 * s) dl->AddLine(ImVec2(x, yy), ImVec2(x, std::min(yy + 4 * s, o.y + H)), gold, 1.4f * s);
                ImFont* tf = theme().f.tiny;
                ImVec2 ts = tf->CalcTextSizeA(tf->FontSize, 200, 0, lab);
                float tx = start ? x + 4 * s : x - ts.x - 10 * s;
                ImVec2 ta(tx - 3 * s, o.y + ruler + 3 * s), tb(tx + ts.x + 3 * s, o.y + ruler + 3 * s + ts.y + 2 * s);
                dl->AddRectFilled(ta, tb, col::rgb(246, 196, 90, 220), 3 * s);
                dl->AddText(tf, tf->FontSize, ImVec2(tx, ta.y + 1 * s), col::rgb(30, 22, 8), lab);
                // fanion dans la règle
                ImVec2 f0(x, o.y), f1(x + (start ? 7 : -7) * s, o.y + 5 * s), f2(x, o.y + 10 * s);
                dl->AddTriangleFilled(f0, f1, f2, gold);
            };
            mark(s0, "Début de la piste", true);
            mark(s1, "Fin de la piste", false);
        }
    }
    // autres courbes de la piste : chacune dans sa couleur, translucide ; un clic dessus la rend active (After Effects)
    std::string pickTarget;
    for (auto& l : L) {
        if (l.target == gA.target) continue;
        const float dv = staticNorm(T, l.target);
        std::vector<ImVec2> pts;
        for (float x = vx0; x <= vx1; x += 3 * s) pts.push_back(ImVec2(x, Y(autom::eval(l, Bof(x), dv))));
        const int al = l.on ? 120 : 50;
        dl->AddPolyline(pts.data(), int(pts.size()), laneColor(l.target, al), 0, 1.6f * s);
        for (auto& k : l.keys) {
            ImVec2 c(X(k.b), Y(k.v));
            if (c.x < vx0 || c.x > vx1) continue;
            float r = 3.5f * s;
            ImVec2 d[4] = {ImVec2(c.x, c.y - r), ImVec2(c.x + r, c.y), ImVec2(c.x, c.y + r), ImVec2(c.x - r, c.y)};
            dl->AddConvexPolyFilled(d, 4, laneColor(l.target, al + 40));
        }
        // survol : la courbe s'éclaire ; clic (sans clé active sous la souris) : elle devient la courbe éditée
        ImVec2 mp = ImGui::GetIO().MousePos;
        if (ImGui::IsWindowHovered() && mp.x > vx0 && mp.x < vx1 && mp.y > y0 - 6 * s && mp.y < y1 + 6 * s &&
            std::fabs(Y(autom::eval(l, Bof(mp.x), dv)) - mp.y) < 5 * s && (!lane || std::fabs(Y(autom::eval(*lane, Bof(mp.x), def)) - mp.y) > 7 * s)) {
            dl->AddPolyline(pts.data(), int(pts.size()), laneColor(l.target, 230), 0, 2.4f * s);
            ImGui::SetTooltip("%s — clic : éditer cette courbe", labelOf(T, l.target).c_str());
            if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) pickTarget = l.target;
        }
    }
    if (!lane) dl->AddText(ImVec2(vx0 + 60 * s, Y(def) - 18 * s), col::ink3, ("Valeur fixe de la piste : " + fmtValue(gA.target, def)).c_str());
    // boucle et tête de lecture
    if (P.loopOn) {
        dl->AddRectFilled(ImVec2(X(P.loopS), o.y), ImVec2(X(P.loopE), o.y + ruler), col::rgb(10, 132, 255, 70));
    }
    double ph = audio().position();
    dl->AddLine(ImVec2(X(ph), o.y), ImVec2(X(ph), o.y + H), col::rgb(255, 69, 58), 1.5f * s);

    // courbe, clés, poignées, tensions : éditeur partagé avec les couloirs des pistes
    CurveGeom g;
    g.a = o;
    g.b = ImVec2(o.x + std::max(W, canvasW), o.y + H);
    g.x0 = o.x;
    g.ppb = ppb;
    g.y0 = y0;
    g.y1 = y1;
    if (pickTarget.empty()) curveEdit(*this, tid, gA.target, g);
    else gA.target = pickTarget;
    ImGui::EndChild();

    ImGui::SameLine(0, 12 * s);
    ImGui::BeginChild("##aeq", ImVec2(0, avail.y));
    eqColumn(*this, *doc.P.track(tid), ImGui::GetContentRegionAvail().x - 4 * s);
    ImGui::Separator();
    ImGui::TextDisabled("Courbes de la piste :");
    for (auto& l : L) {
        std::string lab = "      " + labelOf(T, l.target) + " (" + std::to_string(l.keys.size()) + ")##" + l.target;
        if (ImGui::Selectable(lab.c_str(), l.target == gA.target)) gA.target = l.target;
        ImVec2 ra = ImGui::GetItemRectMin(), rb = ImGui::GetItemRectMax();
        ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(ra.x + 3 * s, (ra.y + rb.y) / 2 - 4 * s), ImVec2(ra.x + 15 * s, (ra.y + rb.y) / 2 + 4 * s),
                                                  laneColor(l.target, l.on ? 255 : 90), 2 * s);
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
    gC.owner = ownerOf(A.doc.selTrack, target);
    gC.keys.clear();
    if (!keys.empty()) gC.keys.push_back(1 % int(keys.size()));
    A.panels.show(P_Automation);
}

}  // namespace sq

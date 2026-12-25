// Smart Controls de la 1.6 (onglet « smart ») : réglages d'instrument, mixage (volume, pan, envois,
// filtre, compresseur), égaliseur et Transform Pad ; + sons prêts à jouer (PATCHES) dans la bibliothèque.
#include <algorithm>
#include <cmath>
#include <cstdio>

#include "inst_art.hpp"
#include "plugin_host.hpp"
#include "plugins.hpp"
#include "../third_party/imgui/imgui_internal.h"
#include "app.hpp"
#include "audio.hpp"
#include "catalog.hpp"
#include "core/automation.hpp"
#include "icons.hpp"
#include "skeuo.hpp"
#include "theme.hpp"
#include "util.hpp"
#include "core/pedal.hpp"

namespace sq {
extern int gBrowserTab;

// ------------------------------------------------------------------ sons (PATCHES)
void applyPatch(Track& t, const Patch& pt) {
    const Instrument* in = catalog().inst(pt.inst);
    json p = json::object();
    if (in) for (auto& c : in->ctl) p[c.key] = c.def;
    for (auto& [k, v] : pt.p.items()) p[k] = v;
    t.inst = pt.inst;
    t.extra["p"] = p;
    t.kind = in && in->drum ? "drum" : "inst";
    t.extra["patch"] = pt.name;
    json fx = {{"rev", 0}, {"del", 0}, {"amb", 0}, {"comp", 0}, {"eq", {{"low", 0}, {"mid", 0}, {"midf", 0.5}, {"high", 0}, {"lowcut", 0}}},
               {"amp", {{"on", false}, {"type", "british"}, {"p", json::object()}}}, {"pedals", json::array()}};
    for (auto& [k, v] : pt.fx.items()) {
        if ((k == "eq" || k == "amp") && v.is_object()) for (auto& [k2, v2] : v.items()) fx[k][k2] = v2;
        else fx[k] = v;
    }
    t.extra["fx"] = fx;
    // égaliseur natif repris du son (format 1.6 : −1…1 → ±14 dB)
    if (pt.fx.contains("eq")) {
        const json& e = fx["eq"];
        float lo = e.value("low", 0.f) * 14, mi = e.value("mid", 0.f) * 14, hi = e.value("high", 0.f) * 14;
        t.extra["eq"] = {{"on", true}, {"low", lo}, {"mid", mi}, {"high", hi}, {"freq", 300 * std::pow(20.f, e.value("midf", 0.5f))}};
    } else t.extra.erase("eq");
}

std::string trackPatchName(const Track& t) { return t.extra.contains("patch") && t.extra["patch"].is_string() ? t.extra["patch"].get<std::string>() : ""; }

// Liste des sons d'une catégorie (bibliothèque, onglet « Sons »)
void App::patchList(const char* query) {
    const float s = theme().scale;
    static std::string curCat = "piano";
    Project& P = doc.P;
    Track* st = P.track(doc.selTrack);
    std::string ql = query ? query : "";
    for (auto& c : ql) c = char(tolower(c));
    // catégories en icônes (PATCH_CATS)
    for (size_t i = 0; i < patchCats().size(); ++i) {
        const PatchCat& pc = patchCats()[i];
        if (i) ImGui::SameLine(0, 3 * s);
        ImGui::PushID(int(i));
        const char* ic = std::string(pc.icon) == "piano" ? ICON_PIANO : std::string(pc.icon) == "guitar" ? ICON_GUITAR : std::string(pc.icon) == "bars" ? ICON_BARS
                         : std::string(pc.icon) == "cpu" ? ICON_WAVE : std::string(pc.icon) == "wind" ? ICON_WIND : std::string(pc.icon) == "globe" ? ICON_GLOBE
                         : std::string(pc.icon) == "mic" ? ICON_MIC : std::string(pc.icon) == "drum" ? ICON_DRUM : std::string(pc.icon) == "moon" ? ICON_SPARK : ICON_VIOLIN;
        if (iconButton("pc", ic, pc.name, ql.empty() && curCat == pc.id, ImVec2(26 * s, 26 * s))) curCat = pc.id;
        ImGui::PopID();
        if (ImGui::GetItemRectMax().x + 30 * s > ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x) ImGui::NewLine();
    }
    std::string title = ql.empty() ? "" : "Résultats";
    for (auto& pc : patchCats()) if (ql.empty() && curCat == pc.id) title = pc.name;
    ImGui::PushFont(theme().f.bold);
    ImGui::TextUnformatted(title.c_str());
    ImGui::PopFont();
    int shown = 0;
    for (size_t i = 0; i < catalog().patches.size(); ++i) {
        const Patch& pt = catalog().patches[i];
        const Instrument* in = catalog().inst(pt.inst);
        if (!ql.empty()) {
            std::string l = pt.name + " " + (in ? in->name : "");
            for (auto& c : l) c = char(tolower(c));
            if (l.find(ql) == std::string::npos) continue;
        } else if (pt.cat != curCat) continue;
        ++shown;
        ImGui::PushID(int(i) + 1000);
        bool cur = st && trackPatchName(*st) == pt.name;
        std::string lab = std::string(catalog().icon(pt.inst)) + "  " + pt.name;
        if (ImGui::Selectable(lab.c_str(), cur, ImGuiSelectableFlags_AllowOverlap, ImVec2(ImGui::GetContentRegionAvail().x - 30 * s, 0))) usePatch(pt, false);
        tooltip(st ? ("Appliquer à la piste « " + st->name + " »").c_str() : "Nouvelle piste avec ce son");
        ImGui::SameLine();
        ImGui::SetCursorPosX(ImGui::GetWindowContentRegionMax().x - 26 * s);
        if (ImGui::SmallButton(ICON_PLUS)) usePatch(pt, true);
        tooltip("Nouvelle piste avec ce son");
        ImGui::PopID();
    }
    if (!shown) ImGui::TextDisabled("Aucun son trouvé.");
}

// Comp.usePatch : applique à la piste sélectionnée (même famille) ou crée une piste
void App::usePatch(const Patch& pt, bool newTrack) {
    Project& P = doc.P;
    Track* q = P.track(doc.selTrack);
    const Instrument* g = catalog().inst(pt.inst);
    auto family = [](const std::string& inst) {
        const Instrument* i = catalog().inst(inst);
        return inst == "kit-perc" ? 2 : (i && i->drum) ? 1 : 0;
    };
    bool hasNotes = false;
    if (q) for (auto& r : q->regions) hasNotes = hasNotes || !r.notes.empty() || isDrummer(r);
    const std::string base = pt.name.substr(0, pt.name.find(" — "));
    if (!newTrack && q && q->kind != "audio" && (!hasNotes || family(pt.inst) == family(q->inst))) {
        std::string tid = q->id;
        doc.edit("Changer de son", [&](Project& Q) {
            Track* o = Q.track(tid);
            if (!o) return;
            const Instrument* oi = catalog().inst(o->inst);
            bool rename = (oi && o->name == oi->name) || o->name == trackPatchName(*o) || o->name.rfind("Batteur", 0) == 0;
            applyPatch(*o, pt);
            if (rename) o->name = base;
        });
        audio().audition(pt.inst, g && g->drum ? (pt.inst == "kit-perc" ? 63 : 36) : 60, 100, 0.8, int(&*q - &P.tracks[0]));
        return;
    }
    if (!newTrack && q && q->kind != "audio")
        notify("Cette piste contient déjà des notes d'une autre famille : le son est ajouté sur une nouvelle piste");
    std::string id = newId('t');
    doc.edit("Nouvelle piste", [&](Project& Q) {
        Track t;
        t.id = id;
        t.name = base;
        applyPatch(t, pt);
        Q.tracks.push_back(t);
    });
    doc.selTrack = id;
    doc.selRegion.clear();
    audio().audition(pt.inst, g && g->drum ? 36 : 60, 100, 0.8, int(P.tracks.size()) - 1);
}

// ------------------------------------------------------------------ Smart Controls
namespace {
struct KnobSpec { const char* label; float* v; float min, max, def; bool bipolar; std::string fmt; };

bool knobCell(const char* id, const char* label, float* v, float mn, float mx, float def, bool bip, const std::string& val) {
    const float s = theme().scale;
    const float w = 70 * s, r = 22 * s;
    ImGui::BeginGroup();
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::SetCursorScreenPos(ImVec2(p.x + (w - 2 * r) / 2, p.y));
    bool ch = skeuo::knob(id, v, mn, mx, r, nullptr, def, bip);
    bool act = ImGui::IsItemActive(), deact = ImGui::IsItemDeactivated();
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s : %s\n(glisser verticalement, Maj = fin, double-clic = défaut)", label, val.c_str());
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImFont* f = theme().f.small;
    ImVec2 ls = f->CalcTextSizeA(f->FontSize, FLT_MAX, 0, label), vs = f->CalcTextSizeA(f->FontSize, FLT_MAX, 0, val.c_str());
    float y = p.y + 2 * r + 4 * s;
    dl->AddText(f, f->FontSize, ImVec2(p.x + (w - ls.x) / 2, y), col::ink, label);
    dl->AddText(f, f->FontSize, ImVec2(p.x + (w - vs.x) / 2, y + f->FontSize + 1), act ? col::accent : col::ink3, val.c_str());
    ImGui::SetCursorScreenPos(p);
    ImGui::Dummy(ImVec2(w, 2 * r + 8 * s + 2 * f->FontSize));
    ImGui::EndGroup();
    (void)deact;
    return ch;
}

std::string pct(float v) { char b[16]; std::snprintf(b, sizeof b, "%d %%", int(std::lround(v * 100))); return b; }
std::string db(float v) { char b[16]; std::snprintf(b, sizeof b, "%+.1f dB", v); return b; }
}  // namespace

void App::smartPanel() {
    const float s = theme().scale;
    Project& P = doc.P;
    panels.headerButtons(P_Smart);
    Track* T = P.track(doc.selTrack);
    if (!T) {
        ImGui::Dummy(ImVec2(0, 24 * s));
        ImGui::TextDisabled("Ajoutez une piste pour régler son son.");
        if (ImGui::Button(ICON_PLUS "  Nouvelle piste")) addTrack("grand", "Piano");
        return;
    }
    const std::string tid = T->id;
    const bool isAudio = T->kind == "audio";
    const Instrument* in = catalog().inst(T->inst);
    // en-tête
    {
        ImVec2 a = ImGui::GetCursorScreenPos();
        float is = 40 * s;
        float is2 = 56 * s;   // grande tuile illustrée de l'instrument
        art::tile(ImGui::GetWindowDrawList(), T->inst, a, is2, hexColor(effectiveTrackColor(P, *T)), 13 * s, isAudio);
        is = is2;
        ImGui::Dummy(ImVec2(is, is));
        ImGui::SameLine(0, 10 * s);
        ImGui::BeginGroup();
        ImGui::PushFont(theme().f.bold);
        ImGui::TextUnformatted(T->name.c_str());
        ImGui::PopFont();
        std::string pn = trackPatchName(*T);
        ImGui::TextDisabled("%s", isAudio ? "Piste audio" : ((pn.empty() ? "" : pn + " · ") + (in ? in->name : plugins::displayName(T->inst))).c_str());
        ImGui::EndGroup();
        if (!isAudio) {
            ImGui::SameLine(0, 16 * s);
            if (ImGui::Button(ICON_MUSIC "  Instrument")) ImGui::OpenPopup("##pickinst");
            if (ImGui::BeginPopup("##pickinst")) {
                for (auto& c : catalog().categories) {
                    if (!ImGui::BeginMenu(c.c_str())) continue;
                    for (auto& i : catalog().instruments)
                        if (i.cat == c && ImGui::MenuItem(i.name.c_str(), nullptr, T->inst == i.id)) {
                            std::string iid = i.id;
                            bool drum = i.drum;
                            doc.edit("Changer d'instrument", [&](Project& Q) {
                                if (Track* tr = Q.track(tid)) {
                                    tr->inst = iid;
                                    tr->kind = drum ? "drum" : "inst";
                                    json p = json::object();
                                    if (const Instrument* ni = catalog().inst(iid)) for (auto& cc : ni->ctl) p[cc.key] = cc.def;
                                    tr->extra["p"] = p;
                                    tr->extra.erase("patch");
                                }
                            });
                        }
                    ImGui::EndMenu();
                }
                ImGui::EndPopup();
            }
            ImGui::SameLine();
            if (ImGui::Button(ICON_BROWSER "  Sons")) { gBrowserTab = 2; panels.show(P_Browser); }
            tooltip("Sons prêts à jouer (bibliothèque)");
        }
        ImGui::SameLine();
        if (ImGui::Button(ICON_SPEAKER "  Pédalier")) { go(Mode::Studio); studioPage = 1; }
        tooltip("Pédales d'effets et ampli de cette piste (Studio)");
    }
    ImGui::Spacing();
    if (plug::isPluginKey(T->inst)) {   // instrument plug-in : interface, réglages publiés, clavier
        plugins::smartPanel(*this, *T);
        ImGui::Spacing();
        ImGui::Separator();
    }
    // effets insérés (VST3 / CLAP / intégrés) : chaîne de 10 emplacements, façon console FL Studio
    if (const Track* T2 = doc.P.track(tid)) {
        plugins::insertsPanel(*this, *T2);
        ImGui::Spacing();
        ImGui::Separator();
    }
    T = P.track(tid);
    if (!T) return;

    // valeurs courantes
    json p = T->extra.contains("p") && T->extra["p"].is_object() ? T->extra["p"] : json::object();
    json fx = T->extra.contains("fx") && T->extra["fx"].is_object() ? T->extra["fx"] : json::object();
    auto fnum = [&](const char* k, float d) { return fx.contains(k) && fx[k].is_number() ? fx[k].get<float>() : d; };
    autom::EqParams eq = T->extra.contains("eq") ? autom::eqFromJson(T->extra["eq"]) : autom::EqParams{};
    float lowcut = fx.contains("eq") && fx["eq"].is_object() ? fx["eq"].value("lowcut", 0.f) : 0.f;

    auto setFx = [&](const char* k, float v, bool nullIfOne = false) {
        std::string key = k;
        doc.editCoalesced("fx." + key + tid, [&](Project& Q) {
            if (Track* t = Q.track(tid)) {
                if (!t->extra.contains("fx") || !t->extra["fx"].is_object()) t->extra["fx"] = json::object();
                if (nullIfOne && v >= 0.99f) t->extra["fx"].erase(key);
                else t->extra["fx"][key] = v;
            }
        });
    };

    const float colW = 70 * s;
    auto section = [&](const char* title, int nKnobs) {
        ImGui::PushFont(theme().f.bold);
        ImGui::TextUnformatted(title);
        ImGui::PopFont();
        (void)nKnobs;
    };
    auto flow = [&](int i) {
        if (i == 0) return;
        if (ImGui::GetItemRectMax().x + colW + 4 * s < ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x) ImGui::SameLine(0, 4 * s);
    };
    const int cols = ImGui::GetContentRegionAvail().x > 900 * s ? 2 : 1;
    if (!ImGui::BeginTable("##smart", cols, ImGuiTableFlags_SizingStretchSame | ImGuiTableFlags_PadOuterX)) return;

    // Instrument
    if (!isAudio) {
        ImGui::TableNextColumn();
        section("Instrument", 0);
        size_t nctl = in ? in->ctl.size() : 0;
        if (in)
            for (size_t i = 0; i < in->ctl.size(); ++i) {
                const InstCtl& c = in->ctl[i];
                float v = p.contains(c.key) && p[c.key].is_number() ? p[c.key].get<float>() : c.def;
                flow(int(i));
                if (knobCell(c.key.c_str(), c.label.c_str(), &v, 0, 1, c.def, false, pct(v))) {
                    std::string key = c.key;
                    doc.editCoalesced("p." + key + tid, [&](Project& Q) {
                        if (Track* t = Q.track(tid)) {
                            if (!t->extra.contains("p") || !t->extra["p"].is_object()) t->extra["p"] = json::object();
                            t->extra["p"][key] = v;
                        }
                    });
                }
                if (ImGui::IsItemDeactivated()) doc.endCoalesce();
            }
        // douceur de l'attaque : rampe d'entrée de chaque note, pour tous les instruments (sauf plug-ins externes)
        {
            float soft = T->extra.contains("soft") && T->extra["soft"].is_number() ? T->extra["soft"].get<float>() : 0.f;
            char sb[24];
            if (soft < 0.005f) std::snprintf(sb, sizeof sb, "Origine");
            else std::snprintf(sb, sizeof sb, "%d ms", int(std::lround(900 * soft * soft)));
            flow(int(nctl));
            if (knobCell("soft", "Douceur att.", &soft, 0, 1, 0, false, sb))
                doc.editCoalesced("soft" + tid, [&](Project& Q) {
                    if (Track* t = Q.track(tid)) {
                        if (soft < 0.005f) t->extra.erase("soft");
                        else t->extra["soft"] = soft;
                    }
                });
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("Douceur de l'attaque : %s\nAdoucit l'entrée de chaque note (cordes, vents, pianos, synthés).\n"
                                                          "Double-clic : attaque d'origine.", sb);
            if (ImGui::IsItemDeactivated()) doc.endCoalesce();
        }
        // pédales des pianos : sustain (forte) et una corda, appliquées à la lecture et à l'export
        if (pedal::hasPedals(T->inst)) {
            const json pd = T->extra.contains("pedal") && T->extra["pedal"].is_object() ? T->extra["pedal"] : json::object();
            int sus = std::clamp(pd.value("sus", 0), 0, 3);
            bool soft = pd.value("soft", false);
            auto setPed = [&](const char* label, int nsus, bool nsoft) {
                doc.edit(label, [&](Project& Q) {
                    if (Track* t = Q.track(tid)) {
                        if (nsus == 0 && !nsoft) t->extra.erase("pedal");
                        else t->extra["pedal"] = {{"sus", nsus}, {"soft", nsoft}};
                    }
                });
            };
            ImGui::Spacing();
            ImGui::AlignTextToFramePadding();
            ImGui::TextDisabled(ICON_PIANO "  Pédales");
            ImGui::SameLine(0, 8 * s);
            ImGui::SetNextItemWidth(230 * s);
            if (ImGui::Combo("##sus", &sus, pedal::kSustainNames, 4)) setPed("Pédale de sustain", sus, soft);
            tooltip("Pédale de sustain (forte) : les notes résonnent jusqu'au relevé de la pédale.\n"
                    "À chaque mesure, à chaque accord (changement de basse) ou tenue jusqu'à la fin de la région.");
            ImGui::SameLine(0, 6 * s);
            if (skeuo::glossButton(("unacorda" + tid).c_str(), "Una corda", soft, ImVec2(ImGui::CalcTextSize("Una corda").x + 22 * s, ImGui::GetFrameHeight()), false,
                                   "Pédale douce (una corda) : son plus feutré, nuance adoucie"))
                setPed("Una corda", sus, !soft);
        }
        ImGui::Spacing();
    }

    // Mixage
    ImGui::TableNextColumn();
    section("Mixage", 0);
    {
        float vol = T->vol, pan = T->pan, rev = fnum("rev", 0), del = fnum("del", 0), amb = fnum("amb", 0), cut = fnum("cut", 1), comp = fnum("comp", 0);
        char vb[24];
        std::snprintf(vb, sizeof vb, "%.1f dB", vol > 0.001f ? 20 * std::log10(vol * vol * 1.6f) : -60.f);
        if (knobCell("vol", "Volume", &vol, 0, 1, 0.78f, false, vb))
            doc.editCoalesced("vol" + tid, [&](Project& Q) { if (Track* t = Q.track(tid)) t->vol = vol; });
        flow(1);
        char pb[16];
        if (std::fabs(pan) < 0.04f) std::snprintf(pb, sizeof pb, "C");
        else std::snprintf(pb, sizeof pb, "%s%d", pan < 0 ? "G" : "D", int(std::lround(std::fabs(pan) * 100)));
        if (knobCell("pan", "Pan", &pan, -1, 1, 0, true, pb))
            doc.editCoalesced("pan" + tid, [&](Project& Q) { if (Track* t = Q.track(tid)) t->pan = std::fabs(pan) < 0.04f ? 0 : pan; });
        flow(2);
        if (knobCell("rev", "Réverb.", &rev, 0, 1, 0, false, pct(rev))) setFx("rev", rev);
        flow(3);
        if (knobCell("del", "Écho", &del, 0, 1, 0, false, pct(del))) setFx("del", del);
        flow(4);
        if (knobCell("amb", "Ambiance", &amb, 0, 1, 0, false, pct(amb))) setFx("amb", amb);
        flow(5);
        char cb[24];
        if (cut >= 0.99f) std::snprintf(cb, sizeof cb, "ouvert");
        else std::snprintf(cb, sizeof cb, "%d Hz", int(200 * std::pow(100.f, cut)));
        if (knobCell("cut", "Filtre", &cut, 0, 1, 1, false, cb)) setFx("cut", cut, true);
        flow(6);
        if (knobCell("comp", "Compress.", &comp, 0, 1, 0, false, pct(comp))) setFx("comp", comp);
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) doc.endCoalesce();
    }
    ImGui::Spacing();

    // Égaliseur
    ImGui::TableNextColumn();
    section("Égaliseur", 0);
    {
        auto setEq = [&](autom::EqParams e) {
            doc.editCoalesced("eq" + tid, [&](Project& Q) {
                if (Track* t = Q.track(tid)) t->extra["eq"] = {{"on", true}, {"low", e.low}, {"mid", e.mid}, {"high", e.high}, {"freq", e.freq}};
            });
        };
        autom::EqParams e = eq;
        if (knobCell("low", "Graves", &e.low, -14, 14, 0, true, db(e.low))) setEq(e);
        flow(1);
        if (knobCell("mid", "Médiums", &e.mid, -14, 14, 0, true, db(e.mid))) setEq(e);
        flow(2);
        float mf = std::log(std::clamp(e.freq, 300.f, 6000.f) / 300.f) / std::log(20.f);
        char fb[24];
        std::snprintf(fb, sizeof fb, "%d Hz", int(std::lround(e.freq)));
        if (knobCell("midf", "Fréq. méd.", &mf, 0, 1, 0.5f, false, fb)) { e.freq = 300 * std::pow(20.f, mf); setEq(e); }
        flow(3);
        if (knobCell("high", "Aigus", &e.high, -14, 14, 0, true, db(e.high))) setEq(e);
        flow(4);
        char lb[24];
        if (lowcut <= 0.001f) std::snprintf(lb, sizeof lb, "off");
        else std::snprintf(lb, sizeof lb, "%d Hz", int(20 * std::pow(25.f, lowcut)));
        if (knobCell("lowcut", "Coupe-bas", &lowcut, 0, 1, 0, false, lb))
            doc.editCoalesced("lowcut" + tid, [&](Project& Q) {
                if (Track* t = Q.track(tid)) {
                    if (!t->extra.contains("fx") || !t->extra["fx"].is_object()) t->extra["fx"] = json::object();
                    if (!t->extra["fx"].contains("eq") || !t->extra["fx"]["eq"].is_object()) t->extra["fx"]["eq"] = json::object();
                    t->extra["fx"]["eq"]["lowcut"] = lowcut;
                }
            });
    }
    ImGui::Spacing();

    // Transform Pad : filtre (horizontal) et réverbération (vertical)
    ImGui::TableNextColumn();
    section("Transform Pad", 0);
    {
        float cut = fnum("cut", 1), rev = fnum("rev", 0);
        float side = std::min(ImGui::GetContentRegionAvail().x, 200 * s);
        ImVec2 a = ImGui::GetCursorScreenPos(), b(a.x + side, a.y + side);
        ImGui::InvisibleButton("##tpad", ImVec2(side, side));
        ImDrawList* dl = ImGui::GetWindowDrawList();
        int v0 = dl->VtxBuffer.Size;
        dl->AddRectFilled(a, b, IM_COL32_WHITE, 10 * s);
        ImGui::ShadeVertsLinearColorGradientKeepAlpha(dl, v0, dl->VtxBuffer.Size, a, b, mixColor(col::bg1, col::accent, 0.15f), mixColor(col::bg1, col::indigo, 0.35f));
        for (int k = 1; k < 4; ++k) {
            dl->AddLine(ImVec2(a.x + side * k / 4, a.y), ImVec2(a.x + side * k / 4, b.y), col::sep);
            dl->AddLine(ImVec2(a.x, a.y + side * k / 4), ImVec2(b.x, a.y + side * k / 4), col::sep);
        }
        dl->AddRect(a, b, col::border, 10 * s);
        if (ImGui::IsItemActive()) {
            ImVec2 m = ImGui::GetIO().MousePos;
            float nx = std::clamp((m.x - a.x) / side, 0.f, 1.f), ny = std::clamp(1 - (m.y - a.y) / side, 0.f, 1.f);
            float nrev = ny * 0.8f;
            doc.editCoalesced("tpad" + tid, [&](Project& Q) {
                if (Track* t = Q.track(tid)) {
                    if (!t->extra.contains("fx") || !t->extra["fx"].is_object()) t->extra["fx"] = json::object();
                    if (nx >= 0.99f) t->extra["fx"].erase("cut");
                    else t->extra["fx"]["cut"] = nx;
                    t->extra["fx"]["rev"] = nrev;
                }
            });
            cut = nx;
            rev = nrev;
        }
        if (ImGui::IsItemDeactivated()) doc.endCoalesce();
        ImVec2 pt(a.x + std::min(cut, 1.f) * side, a.y + (1 - std::clamp(rev / 0.8f, 0.f, 1.f)) * side);
        dl->AddCircleFilled(pt, 10 * s, col::accent);
        dl->AddCircle(pt, 10 * s, IM_COL32_WHITE, 0, 2 * s);
        ImFont* f = theme().f.small;
        dl->AddText(f, f->FontSize, ImVec2(a.x + 6 * s, b.y - f->FontSize - 4 * s), col::ink3, "Filtre → ouvert");
        dl->AddText(f, f->FontSize, ImVec2(a.x + 6 * s, a.y + 4 * s), col::ink3, "Réverb. ↑");
    }
    ImGui::EndTable();
}

}  // namespace sq

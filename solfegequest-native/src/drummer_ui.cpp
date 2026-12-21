// Panneau « Batteur » de la Composition (onglet Batterie de la 1.6) :
//  - région Batteur : styles, pavé Intensité & complexité, parties, remplissages, swing, kit, durée,
//    aperçu du motif, « Nouvelle variation », « Convertir en MIDI » ;
//  - autre région d'une piste de batterie : séquenceur pas à pas (mesure, pinceau, copier, effacer).
#include <algorithm>
#include <cmath>
#include <cstdio>

#include "app.hpp"
#include "audio.hpp"
#include "catalog.hpp"
#include "core/drummer.hpp"
#include "icons.hpp"
#include "theme.hpp"
#include "util.hpp"

namespace sq {

namespace {

struct DrumRow { int m; const char* name; };
const DrumRow kDrums[] = {{36, "Grosse caisse"}, {38, "Caisse claire"}, {37, "Rim shot"}, {39, "Clap"}, {42, "Charleston fermé"},
                          {46, "Charleston ouvert"}, {50, "Tom aigu"}, {47, "Tom médium"}, {43, "Tom grave"}, {49, "Crash"},
                          {51, "Ride"}, {56, "Cloche à vache"}, {54, "Tambourin"}, {70, "Shaker"}};
const DrumRow kPerc[] = {{63, "Conga ouverte"}, {62, "Conga sourde"}, {64, "Conga grave"}, {72, "Conga claquée"}, {60, "Bongo aigu"},
                         {61, "Bongo grave"}, {65, "Timbale"}, {66, "Timbale (cadre)"}, {78, "Djembé grave"}, {79, "Djembé ton"},
                         {82, "Djembé claqué"}, {67, "Agogo aigu"}, {68, "Agogo grave"}, {56, "Cloche à vache"}, {80, "Bouteille"},
                         {75, "Claves"}, {76, "Wood-block"}, {73, "Güiro court"}, {74, "Güiro long"}, {70, "Shaker"},
                         {69, "Cabasa"}, {54, "Tambourin"}, {81, "Triangle"}};

int drumAlias(int m) {
    switch (m) {
        case 35: return 36; case 40: return 38; case 44: return 42; case 41: return 43; case 45: return 47; case 48: return 47;
        case 53: return 51; case 57: return 49; case 69: return 70; case 75: case 76: case 77: return 37;
        case 52: case 55: return 49; case 59: return 51; default: return m;
    }
}

const char* styleIcon(const std::string& id) {
    if (id == "rock" || id == "metal") return ICON_ZAP;
    if (id == "funk") return ICON_ACTIVITY;
    if (id == "hiphop") return ICON_HEADPHONES;
    if (id == "trap") return ICON_SPARK;
    if (id == "house") return ICON_SPEAKER;
    if (id == "jazz" || id == "bossa") return ICON_MUSIC2;
    if (id == "reggae") return ICON_WIND;
    return ICON_MUSIC;
}

const char* kitName(const std::string& k) {
    static std::string other;
    if (k == "acoustic") return "Batterie acoustique";
    if (k == "jazz") return "Batterie jazz";
    if (k == "e909") return "Boîte 909";
    if (k == "e808") return "Boîte 808";
    if (k == "lofi") return "Lo-fi";
    if (k == "trap") return "Trap";
    other = k;
    return other.c_str();
}
const char* const kKits[] = {"acoustic", "jazz", "e909", "e808", "lofi", "trap"};

bool isDrumTrack(const Track& t) {
    const Instrument* in = catalog().inst(t.inst);
    return (in && in->drum) || t.inst.rfind("kit-", 0) == 0;
}
bool isPercKit(const Track& t) { return t.inst == "kit-perc"; }

int trackIndex(const Project& P, const std::string& id) {
    for (size_t i = 0; i < P.tracks.size(); ++i)
        if (P.tracks[i].id == id) return int(i);
    return -1;
}

// Interrupteur façon 1.6 (pastille)
bool switchRow(const char* id, const char* label, bool* v) {
    float s = theme().scale;
    ImGui::PushID(id);
    float w = ImGui::GetContentRegionAvail().x;
    ImVec2 p = ImGui::GetCursorScreenPos();
    float h = 22 * s, sw = 38 * s;
    bool clicked = ImGui::InvisibleButton("##sw", ImVec2(w, h));
    if (clicked) *v = !*v;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddText(ImVec2(p.x, p.y + (h - ImGui::GetFontSize()) / 2), col::ink, label);
    ImVec2 a(p.x + w - sw, p.y + 2 * s), b(p.x + w, p.y + h - 2 * s);
    dl->AddRectFilled(a, b, *v ? col::green : col::ctl, (b.y - a.y) / 2);
    float r = (b.y - a.y) / 2 - 2 * s;
    float cx = *v ? b.x - r - 2 * s : a.x + r + 2 * s;
    dl->AddCircleFilled(ImVec2(cx, (a.y + b.y) / 2), r, IM_COL32_WHITE);
    ImGui::PopID();
    return clicked;
}

}  // namespace

// Nouvelle piste « Batteur · Pop » avec une région Batteur de 8 mesures (Comp.mkDrummer).
void App::mkDrummer() {
    std::string tid = newId('t'), rid = newId('r');
    const double bb = doc.P.barBeats();
    const double at = std::floor(audio().position() / bb + 1e-6) * bb;
    doc.edit("Nouvelle piste Batteur", [&](Project& P) {
        Track t;
        t.id = tid;
        t.inst = "kit-acoustic";
        t.kind = "drum";
        t.name = "Batteur · Pop";
        Region r;
        r.id = rid;
        r.name = "Pop";
        r.s = at;
        r.len = r.ll = bb * 8;
        drummer::Params q;
        q.style = "pop";
        setDrummerParams(r, q);
        t.regions.push_back(r);
        P.tracks.push_back(t);
    });
    doc.selTrack = tid;
    doc.selRegion = rid;
    panels.show(P_Drummer);
}

void App::drummerPanel() {
    const float s = theme().scale;
    Project& P = doc.P;
    panels.headerButtons(P_Drummer);
    Track* T = P.track(doc.selTrack);
    Region* R = nullptr;
    if (!doc.selRegion.empty()) {
        Track* ow = nullptr;
        R = P.region(doc.selRegion, &ow);
        if (R) T = ow;
    }
    auto centered = [&](const char* msg) {
        ImGui::Dummy(ImVec2(0, 24 * s));
        float w = ImGui::GetContentRegionAvail().x;
        ImGui::SetCursorPosX((w - ImGui::CalcTextSize(msg).x) / 2);
        ImGui::TextDisabled("%s", msg);
        ImGui::Dummy(ImVec2(0, 6 * s));
    };
    if (!T) {
        centered("Ajoutez une piste Batteur pour commencer.");
        ImGui::SetCursorPosX((ImGui::GetContentRegionAvail().x - 220 * s) / 2);
        if (ImGui::Button(ICON_DRUM "  Nouvelle piste Batteur", ImVec2(220 * s, 0))) mkDrummer();
        return;
    }
    if (!isDrumTrack(*T)) {
        centered("Cette piste n'est pas une batterie.");
        ImGui::SetCursorPosX((ImGui::GetContentRegionAvail().x - 400 * s) / 2);
        if (ImGui::Button(ICON_GRID "  Piano roll", ImVec2(190 * s, 0))) panels.show(P_PianoRoll);
        ImGui::SameLine();
        if (ImGui::Button(ICON_DRUM "  Nouvelle piste Batteur", ImVec2(200 * s, 0))) mkDrummer();
        return;
    }
    const double bb = P.barBeats();
    const std::string tid = T->id;
    if (!R) {
        const bool perc = isPercKit(*T);
        centered(perc ? "Créez une région, puis dessinez vos motifs de percussions pas à pas."
                      : "Créez une région : le Batteur jouera dessus automatiquement.");
        ImGui::SetCursorPosX((ImGui::GetContentRegionAvail().x - (perc ? 220 : 450) * s) / 2);
        auto mk = [&](bool drum, double bars) {
            std::string rid = newId('r');
            double at = std::floor(audio().position() / bb + 1e-6) * bb;
            doc.edit(drum ? "Région Batteur" : "Nouvelle région", [&](Project& Q) {
                Track* t = Q.track(tid);
                if (!t) return;
                Region r;
                r.id = rid;
                r.s = at;
                r.len = r.ll = bb * bars;
                if (drum) {
                    r.name = "Pop";
                    setDrummerParams(r, drummer::Params{});
                }
                t->regions.push_back(r);
            });
            doc.selRegion = rid;
        };
        if (!perc) {
            if (ImGui::Button(ICON_PLUS "  Région Batteur (4 mesures)", ImVec2(230 * s, 0))) mk(true, 4);
            ImGui::SameLine();
        }
        if (ImGui::Button("Région vide (séquenceur)", ImVec2(210 * s, 0))) mk(false, 2);
        return;
    }
    if (!isDrummer(*R)) {
        drumStepSeq(*T, *R);
        return;
    }

    // ------------------------------------------------------------ région Batteur
    const std::string rid = R->id;
    drummer::Params q = drummerParams(*R);
    const drummer::Style& st = drummer::style(q.style);
    auto setParams = [&](const char* label, const drummer::Params& nq, bool coalesce) {
        auto fn = [&](Project& Q) { if (Region* x = Q.region(rid)) setDrummerParams(*x, nq); };
        if (coalesce) doc.editCoalesced(std::string("drum:") + label + rid, fn);
        else doc.edit(label, fn);
    };

    const float availW = ImGui::GetContentRegionAvail().x;
    const int cols = availW > 1100 * s ? 4 : availW > 560 * s ? 2 : 1;
    if (!ImGui::BeginTable("##drum", cols, ImGuiTableFlags_SizingStretchSame | ImGuiTableFlags_PadOuterX)) return;
    auto head = [&](const char* t) {
        ImGui::PushFont(theme().f.bold);
        ImGui::TextUnformatted(t);
        ImGui::PopFont();
        ImGui::Spacing();
    };

    // 1. Style
    ImGui::TableNextColumn();
    head("Style");
    {
        float w = ImGui::GetContentRegionAvail().x;
        float bw = (w - 6 * s) / 2;
        int i = 0;
        for (auto& sty : drummer::styles()) {
            if (i % 2) ImGui::SameLine(0, 6 * s);
            std::string lbl = std::string(styleIcon(sty.id)) + "  " + sty.name;
            ImGui::PushID(sty.id);
            bool on = q.style == sty.id;
            if (on) ImGui::PushStyleColor(ImGuiCol_Button, col::accent);
            if (ImGui::Button(lbl.c_str(), ImVec2(bw, 30 * s)) && !on) {
                std::string sid = sty.id, sname = sty.name, kit = std::string("kit-") + sty.kit;
                doc.edit("Style du batteur", [&](Project& Q) {
                    Track* ow = nullptr;
                    Region* x = Q.region(rid, &ow);
                    if (!x) return;
                    drummer::Params nq = drummerParams(*x);
                    nq.style = sid;
                    nq.swing = -1;
                    setDrummerParams(*x, nq);
                    x->name = sname;
                    if (ow->inst != kit) ow->inst = kit;
                    if (ow->name.rfind("Batteur", 0) == 0) ow->name = "Batteur · " + sname;
                });
            }
            if (on) ImGui::PopStyleColor();
            ImGui::PopID();
            ++i;
        }
    }

    // 2. Pavé XY
    ImGui::TableNextColumn();
    head("Intensité & complexité");
    {
        float w = ImGui::GetContentRegionAvail().x;
        float side = std::min(w, 230 * s);
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (w - side) / 2);
        ImVec2 a = ImGui::GetCursorScreenPos(), b(a.x + side, a.y + side);
        ImGui::InvisibleButton("##xy", ImVec2(side, side));
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(a, b, col::bg1, 8 * s);
        for (int k = 1; k < 4; ++k) {
            float fx = a.x + side * k / 4, fy = a.y + side * k / 4;
            dl->AddLine(ImVec2(fx, a.y), ImVec2(fx, b.y), col::sep);
            dl->AddLine(ImVec2(a.x, fy), ImVec2(b.x, fy), col::sep);
        }
        dl->AddRect(a, b, col::border, 8 * s);
        if (ImGui::IsItemActive()) {
            ImVec2 m = ImGui::GetIO().MousePos;
            drummer::Params nq = q;
            nq.c = std::clamp((m.x - a.x) / side, 0.f, 1.f);
            nq.l = std::clamp(1 - (m.y - a.y) / side, 0.f, 1.f);
            if (std::fabs(nq.c - q.c) > 1e-4 || std::fabs(nq.l - q.l) > 1e-4) { setParams("Intensité", nq, true); q = nq; }
        }
        if (ImGui::IsItemDeactivated()) doc.endCoalesce();
        ImVec2 pt(a.x + float(q.c) * side, a.y + (1 - float(q.l)) * side);
        dl->AddCircleFilled(pt, 11 * s, col::accent);
        dl->AddCircle(pt, 11 * s, IM_COL32_WHITE, 0, 2 * s);
        ImFont* f = theme().f.small;
        dl->AddText(f, f->FontSize, ImVec2(a.x + 6 * s, b.y - f->FontSize - 4 * s), col::ink3, "Simple ◂ ▸ Complexe");
        dl->AddText(f, f->FontSize, ImVec2(a.x + 6 * s, a.y + 4 * s), col::ink3, "Fort");
        dl->AddText(f, f->FontSize, ImVec2(a.x + 6 * s, (a.y + b.y) / 2 - f->FontSize / 2), col::ink3, "Doux ◂ ▸ Fort");
        tooltip("Glissez dans le pavé : horizontalement la densité, verticalement la force de jeu.");
        ImGui::PushTextWrapPos(0);
        ImGui::TextDisabled("Glissez dans le pavé : horizontalement la densité, verticalement la force de jeu.");
        ImGui::PopTextWrapPos();
    }

    // 3. Réglages
    ImGui::TableNextColumn();
    head("Réglages");
    {
        drummer::Params nq = q;
        bool ch = false;
        ch |= switchRow("k", "Grosse caisse", &nq.kick);
        ch |= switchRow("s", "Caisse claire", &nq.snare);
        ch |= switchRow("h", "Charleston & cymbales", &nq.hat);
        ch |= switchRow("t", "Toms & remplissages", &nq.toms);
        ch |= switchRow("p", "Percussions", &nq.perc);
        if (ch) setParams("Parties", nq, false);
        ImGui::Spacing();
        ImGui::TextUnformatted("Remplissages");
        float fl = float(q.fills);
        ImGui::SetNextItemWidth(-1);
        if (ImGui::SliderFloat("##fills", &fl, 0, 1, "%.2f")) { nq = q; nq.fills = fl; setParams("Remplissages", nq, true); }
        if (ImGui::IsItemDeactivatedAfterEdit()) doc.endCoalesce();
        ImGui::TextUnformatted("Swing");
        float sw = float(q.swing < 0 ? st.swing : q.swing);
        ImGui::SetNextItemWidth(-1);
        if (ImGui::SliderFloat("##swing", &sw, 0, 1, "%.2f")) { nq = q; nq.swing = sw; setParams("Swing", nq, true); }
        if (ImGui::IsItemDeactivatedAfterEdit()) doc.endCoalesce();
        float half = (ImGui::GetContentRegionAvail().x - 6 * s) / 2;
        ImGui::BeginGroup();
        ImGui::TextUnformatted("Kit");
        ImGui::SetNextItemWidth(half);
        std::string curKit = T->inst.rfind("kit-", 0) == 0 ? T->inst.substr(4) : "acoustic";
        if (ImGui::BeginCombo("##kit", kitName(curKit))) {
            for (const char* k : kKits)
                if (ImGui::Selectable(kitName(k), curKit == k)) {
                    std::string nk = std::string("kit-") + k;
                    doc.edit("Kit", [&](Project& Q) { if (Track* t = Q.track(tid)) t->inst = nk; });
                }
            ImGui::EndCombo();
        }
        ImGui::EndGroup();
        ImGui::SameLine(0, 6 * s);
        ImGui::BeginGroup();
        ImGui::TextUnformatted("Durée");
        ImGui::SetNextItemWidth(half);
        int bars = std::max(1, int(std::lround(R->len / bb)));
        char cur[32];
        std::snprintf(cur, sizeof cur, "%d mesure%s", bars, bars > 1 ? "s" : "");
        if (ImGui::BeginCombo("##len", cur)) {
            for (int n : {1, 2, 4, 8, 16}) {
                char l[32];
                std::snprintf(l, sizeof l, "%d mesure%s", n, n > 1 ? "s" : "");
                if (ImGui::Selectable(l, n == bars))
                    doc.edit("Longueur", [&](Project& Q) { if (Region* x = Q.region(rid)) x->len = x->ll = n * bb; });
            }
            ImGui::EndCombo();
        }
        ImGui::EndGroup();
    }

    // 4. Aperçu
    ImGui::TableNextColumn();
    head("Aperçu du motif");
    {
        Region* x = P.region(rid);
        if (x) {
            auto notes = regionNotes(P, *x);
            int nb = std::min(2, std::max(1, int(std::lround(x->len / bb))));
            double K = nb * bb;
            float w = ImGui::GetContentRegionAvail().x, h = 150 * s;
            ImVec2 a = ImGui::GetCursorScreenPos();
            ImGui::Dummy(ImVec2(w, h));
            ImDrawList* dl = ImGui::GetWindowDrawList();
            const float c = 92 * s;
            const auto& L = drummer::lanes();
            float ph = (h - 6 * s) / float(L.size());
            ImFont* f = theme().f.small;
            for (size_t k = 0; k < L.size(); ++k) {
                float y = a.y + 3 * s + k * ph;
                dl->AddRectFilled(ImVec2(a.x + c, y), ImVec2(a.x + w, y + ph), k % 2 ? IM_COL32(255, 255, 255, 13) : IM_COL32(255, 255, 255, 5));
                dl->AddText(f, f->FontSize, ImVec2(a.x + 2 * s, y + (ph - f->FontSize) / 2), col::ink2, L[k].name);
            }
            for (int k = 0; k <= int(K); ++k)
                dl->AddRectFilled(ImVec2(a.x + c + (w - c - 2) * float(k / K), a.y + 3 * s), ImVec2(a.x + c + (w - c - 2) * float(k / K) + 1, a.y + h - 3 * s),
                                  std::fmod(k, bb) == 0 ? IM_COL32(255, 255, 255, 77) : IM_COL32(255, 255, 255, 26));
            ImU32 tc = hexColor(effectiveTrackColor(P, *T));
            for (auto& n : notes) {
                if (n.t >= K) continue;
                int ln = drummer::laneOf(n.m);
                if (ln < 0) continue;
                float px = a.x + c + (w - c - 2) * float(n.t / K), py = a.y + 3 * s + ln * ph + ph / 2, o = n.v / 127.f;
                ImU32 cc = (tc & 0x00FFFFFF) | (ImU32(255 * (0.35f + 0.65f * o)) << 24);
                dl->AddCircleFilled(ImVec2(px + 3 * s, py), (2.2f + o * 2.2f) * s, cc);
            }
            // tête de lecture
            double pos = audio().position() - x->s;
            if (audio().playing() && pos >= 0 && pos < x->len) {
                double inner = x->loop && x->ll > 0.01 ? x->ll : x->len;
                double ppos = std::fmod(std::fmod(pos, inner), K);
                float px = a.x + c + (w - c - 2) * float(ppos / K);
                dl->AddLine(ImVec2(px, a.y), ImVec2(px, a.y + h), col::accent, 2 * s);
            }
            ImGui::Spacing();
            if (ImGui::Button(ICON_RESET "  Nouvelle variation")) {
                drummer::Params nq = q;
                nq.seed += 1;
                setParams("Nouvelle variation", nq, false);
            }
            ImGui::SameLine();
            if (ImGui::Button(ICON_MUSIC "  Convertir en MIDI")) {
                doc.edit("Convertir en notes MIDI", [&](Project& Q) { if (Region* y = Q.region(rid)) flattenDrummer(Q, *y); });
                panels.show(P_PianoRoll);
            }
            tooltip("Fige le motif en notes modifiables dans le piano roll");
        }
    }
    ImGui::EndTable();
}

// Séquenceur pas à pas (Comp.stepSeq de la 1.6)
void App::drumStepSeq(Track& T, Region& R) {
    const float s = theme().scale;
    Project& P = doc.P;
    const double o = P.barBeats();
    const int steps = std::max(4, int(std::lround(o / 0.25)));
    const int bars = std::max(1, int(std::lround(R.len / o)));
    static int stepBar = 0, stepVel = 96;
    static std::string lastRid;
    if (lastRid != R.id) { stepBar = 0; lastRid = R.id; }
    stepBar = std::clamp(stepBar, 0, bars - 1);
    const bool perc = isPercKit(T);
    const std::string rid = R.id;
    const int ti = trackIndex(P, T.id);
    const std::string inst = T.inst;
    auto key = [&](int m) { return perc ? m : drumAlias(m); };

    // barre d'outils
    ImGui::TextDisabled("Mesure");
    for (int b = 0; b < bars; ++b) {
        ImGui::SameLine(0, 4 * s);
        char l[16];
        std::snprintf(l, sizeof l, "%d", b + 1);
        ImGui::PushID(b);
        if (pillButton(l, b == stepBar)) stepBar = b;
        ImGui::PopID();
    }
    ImGui::SameLine(0, 14 * s);
    ImGui::TextDisabled("Pinceau");
    struct V { int v; const char* n; } vels[] = {{56, "Douce"}, {96, "Normale"}, {124, "Forte"}};
    int curV = stepVel < 76 ? 56 : stepVel > 110 ? 124 : 96;
    for (auto& v : vels) {
        ImGui::SameLine(0, 4 * s);
        if (pillButton(v.n, curV == v.v)) stepVel = v.v;
    }
    ImGui::SameLine(0, 14 * s);
    if (ImGui::Button(ICON_COPY "  Copier sur toutes les mesures")) {
        int sb = stepBar;
        doc.edit("Copier la mesure", [&](Project& Q) {
            Region* x = Q.region(rid);
            if (!x) return;
            std::vector<Note> src, keep;
            for (auto& n : x->notes) if (n.t >= sb * o - 1e-6 && n.t < (sb + 1) * o - 1e-6) src.push_back(n);
            keep = src;
            for (int b = 0; b < bars; ++b)
                if (b != sb)
                    for (auto n : src) { n.t = n.t - sb * o + b * o; keep.push_back(n); }
            x->notes = keep;
        });
    }
    ImGui::SameLine();
    if (ImGui::Button(ICON_TRASH "  Effacer la mesure")) {
        int sb = stepBar;
        doc.edit("Effacer la mesure", [&](Project& Q) {
            Region* x = Q.region(rid);
            if (!x) return;
            x->notes.erase(std::remove_if(x->notes.begin(), x->notes.end(), [&](const Note& n) { return int(std::floor(n.t / o + 1e-6)) == sb; }), x->notes.end());
        });
    }
    if (!perc) {
        ImGui::SameLine();
        if (ImGui::Button(ICON_ZAP "  Utiliser le Batteur")) {
            if (!R.notes.empty()) ImGui::OpenPopup("##usedrummer");
            else {
                doc.edit("Batteur", [&](Project& Q) { if (Region* x = Q.region(rid)) { setDrummerParams(*x, drummer::Params{}); x->name = "Pop"; } });
                return;
            }
        }
        if (ImGui::BeginPopup("##usedrummer")) {
            ImGui::TextUnformatted("Les notes de cette région seront remplacées par un motif généré.");
            if (ImGui::Button("Remplacer")) {
                doc.edit("Batteur", [&](Project& Q) { if (Region* x = Q.region(rid)) { x->notes.clear(); setDrummerParams(*x, drummer::Params{}); x->name = "Pop"; } });
                ImGui::CloseCurrentPopup();
                ImGui::EndPopup();
                return;
            }
            ImGui::SameLine();
            if (ImGui::Button("Annuler")) ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
    }
    ImGui::Spacing();

    // grille
    const DrumRow* rows = perc ? kPerc : kDrums;
    const int nrows = perc ? int(std::size(kPerc)) : int(std::size(kDrums));
    ImGui::BeginChild("##steps", ImVec2(0, 0), ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar);
    const float labW = 130 * s, cell = std::max(18 * s, std::min(34 * s, (ImGui::GetContentRegionAvail().x - labW) / steps)), rowH = 24 * s;
    ImVec2 org = ImGui::GetCursorScreenPos();
    ImGui::Dummy(ImVec2(labW + cell * steps, rowH * nrows));
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImU32 tc = hexColor(effectiveTrackColor(P, T));
    double pos = audio().position() - R.s - stepBar * o;
    int curStep = audio().playing() && pos >= 0 ? int(std::floor(pos / 0.25)) : -1;
    static int painting = 0;  // 1 poser, 2 effacer
    ImVec2 mp = ImGui::GetIO().MousePos;
    bool hov = ImGui::IsWindowHovered();
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) { painting = 0; doc.endCoalesce(); }
    for (int i = 0; i < nrows; ++i) {
        const DrumRow& row = rows[nrows - 1 - i];
        float y = org.y + i * rowH;
        ImVec2 la(org.x, y), lb(org.x + labW - 4 * s, y + rowH - 2 * s);
        bool lh = hov && mp.x >= la.x && mp.x < lb.x && mp.y >= la.y && mp.y < lb.y;
        dl->AddRectFilled(la, lb, lh ? col::ctlHi : col::panel2, 4 * s);
        dl->AddText(theme().f.small, theme().f.small->FontSize, ImVec2(la.x + 6 * s, y + (rowH - 2 * s - theme().f.small->FontSize) / 2), col::ink, row.name);
        if (lh && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) audio().audition(inst, row.m, 100, 0.4, ti);
        for (int st = 0; st < steps; ++st) {
            ImVec2 a(org.x + labW + st * cell, y), b(a.x + cell - 2 * s, y + rowH - 2 * s);
            double t = stepBar * o + st * 0.25;
            int idx = -1;
            for (size_t k = 0; k < R.notes.size(); ++k)
                if (key(R.notes[k].m) == row.m && std::fabs(R.notes[k].t - t) < 0.06) { idx = int(k); break; }
            ImU32 bg = st % 4 == 0 ? col::ctl : col::seg;
            if (st == curStep) bg = mixColor(bg, col::accent, 0.35f);
            dl->AddRectFilled(a, b, bg, 3 * s);
            if (idx >= 0) {
                float vv = R.notes[size_t(idx)].v / 127.f;
                dl->AddRectFilled(a, b, (tc & 0x00FFFFFF) | (ImU32(255 * (0.45f + 0.55f * vv)) << 24), 3 * s);
            }
            bool in = hov && mp.x >= a.x && mp.x < b.x + 2 * s && mp.y >= a.y && mp.y < b.y + 2 * s;
            if (!in) continue;
            bool same = idx >= 0 && std::abs(R.notes[size_t(idx)].v - stepVel) < 4;
            int act = 0;
            if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) { painting = same ? 2 : 1; act = painting; }
            else if (painting == 1 && !same) act = 1;
            else if (painting == 2 && idx >= 0) act = 2;
            if (act) {
                int m = row.m, vel = stepVel;
                doc.editCoalesced("steps" + rid, [&](Project& Q) {
                    Region* x = Q.region(rid);
                    if (!x) return;
                    auto it = std::find_if(x->notes.begin(), x->notes.end(), [&](const Note& n) { return key(n.m) == m && std::fabs(n.t - t) < 0.06; });
                    if (act == 1) {
                        if (it == x->notes.end()) x->notes.push_back({t, 0.25, m, vel});
                        else it->v = vel;
                    } else if (it != x->notes.end()) x->notes.erase(it);
                });
                if (act == 1) audio().audition(inst, m, vel, 0.3, ti);
                ImGui::EndChild();
                return;
            }
        }
    }
    ImGui::EndChild();
}

}  // namespace sq

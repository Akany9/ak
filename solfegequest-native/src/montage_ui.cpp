// Montage façon Premiere / After Effects dans la Composition (voir montage_ui.hpp).
#include "montage_ui.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "app.hpp"
#include "audio.hpp"
#include "catalog.hpp"
#include "icons.hpp"
#include "montage.hpp"
#include "project.hpp"
#include "skeuo.hpp"
#include "theme.hpp"
#include "util.hpp"

namespace sq::montage_ui {

namespace {
const ImU32 kMarkCol[montage::kMarkerColors] = {IM_COL32(255, 196, 0, 255), IM_COL32(255, 90, 80, 255), IM_COL32(70, 200, 120, 255),
                                                IM_COL32(80, 160, 255, 255), IM_COL32(190, 120, 255, 255), IM_COL32(235, 235, 240, 255)};
const char* kMarkName[montage::kMarkerColors] = {"Jaune (temps fort)", "Rouge (erreur)", "Vert", "Bleu", "Violet", "Blanc"};

double snapTo(double b, double g) { return g > 0 ? std::round(b / g) * g : b; }

std::string durName(double d) {
    struct D { double b; const char* n; };
    static const D ds[] = {{4, "ronde"}, {3, "blanche pointée"}, {2, "blanche"}, {1.5, "noire pointée"}, {1, "noire"}, {0.75, "croche pointée"},
                           {0.5, "croche"}, {1.0 / 3, "croche de triolet"}, {0.25, "double-croche"}, {0.125, "triple-croche"}};
    for (auto& x : ds)
        if (std::fabs(x.b - d) < 1e-3) return x.n;
    char b[32];
    std::snprintf(b, sizeof b, "%.3g temps", d);
    return b;
}

const char* kIntervals[] = {"unisson", "seconde mineure", "seconde majeure", "tierce mineure", "tierce majeure", "quarte juste", "triton",
                            "quinte juste", "sixte mineure", "sixte majeure", "septième mineure", "septième majeure"};
const char* kDegrees[] = {"I", "bII", "II", "bIII", "III", "IV", "#IV", "V", "bVI", "VI", "bVII", "VII"};
const char* kSharp[] = {"Do", "Do#", "Ré", "Ré#", "Mi", "Fa", "Fa#", "Sol", "Sol#", "La", "La#", "Si"};
const char* kFlat[] = {"Do", "Réb", "Ré", "Mib", "Mi", "Fa", "Solb", "Sol", "Lab", "La", "Sib", "Si"};
}  // namespace

// ======================================================================== raccourcis
void shortcuts(App& a) {
    ImGuiIO& io = ImGui::GetIO();
    if (io.WantTextInput || a.piano.open) return;   // piano flottant ouvert : les lettres jouent des notes
    Project& P = a.doc.P;
    const double pos = audio().position();
    const bool ctrl = io.KeyCtrl, shift = io.KeyShift, alt = io.KeyAlt;
    auto pressed = [](ImGuiKey k) { return ImGui::IsKeyPressed(k, false); };
    // M : marqueur à la volée (pendant la lecture : à l'endroit entendu)
    if (!ctrl && !shift && !alt && pressed(ImGuiKey_M)) {
        double at = snapTo(pos, 0.125);
        a.doc.edit("Marqueur", [&](Project& Q) { montage::addMarker(Q, at); });
        a.notify("Marqueur posé (Maj+M : suivant, Alt+M : précédent)");
    }
    if (!ctrl && shift && !alt && pressed(ImGuiKey_M)) {
        double n = montage::nextMarker(P, pos, 1);
        if (n >= 0) audio().seek(n);
    }
    if (!ctrl && !shift && alt && pressed(ImGuiKey_M)) {
        double n = montage::nextMarker(P, pos, -1);
        if (n >= 0) audio().seek(n);
    }
    if (ctrl && shift && pressed(ImGuiKey_M))
        a.doc.edit("Supprimer le marqueur", [&](Project& Q) {
            if (!montage::removeMarkerNear(Q, pos, 1.0)) a.notify("Aucun marqueur près de la tête de lecture");
        });
    // I / O : zone de travail bouclée (aimantée au temps)
    if (!ctrl && !alt && (pressed(ImGuiKey_I) || pressed(ImGuiKey_O))) {
        const bool in = pressed(ImGuiKey_I);
        double at = std::max(0.0, snapTo(pos, shift ? P.barBeats() : 1.0));
        a.doc.edit(in ? "Point d'entrée" : "Point de sortie", [&](Project& Q) {
            if (in) {
                Q.loopS = at;
                if (Q.loopE <= at) Q.loopE = at + Q.barBeats();
            } else {
                Q.loopE = std::max(at, Q.loopS + 0.25);
            }
            Q.loopOn = true;
        });
    }
    // Maj+Suppr : suppression avec raccord de la zone I → O
    if (shift && !ctrl && (pressed(ImGuiKey_Delete) || pressed(ImGuiKey_Backspace)) && P.loopOn && P.loopE > P.loopS) {
        double s0 = P.loopS, e0 = P.loopE;
        a.doc.edit("Supprimer avec raccord", [&](Project& Q) { montage::rippleDelete(Q, s0, e0); Q.loopOn = false; });
        a.notify("Zone supprimée, la suite a été resserrée");
    }
    // Ctrl+Maj+I : insérer une mesure à la tête de lecture (décalage automatique)
    if (ctrl && shift && pressed(ImGuiKey_I)) {
        double at = std::floor(pos / P.barBeats() + 1e-9) * P.barBeats();
        a.doc.edit("Insérer une mesure", [&](Project& Q) { montage::rippleInsert(Q, at, Q.barBeats()); });
    }
    // Ctrl+Maj+K : ciseau à la tête de lecture (notes de la région choisie)
    if (ctrl && shift && pressed(ImGuiKey_K) && !a.doc.selRegion.empty()) {
        std::string rid = a.doc.selRegion;
        int n = 0;
        a.doc.edit("Ciseau", [&](Project& Q) {
            if (Region* r = Q.region(rid)) n = montage::razorNotes(*r, pos - r->s);
        });
        a.notify(n ? std::to_string(n) + " note(s) coupée(s) à la tête de lecture" : "Aucune note sous la tête de lecture");
    }
    // Ctrl+L : convertir la région en boucle (poignée à droite pour répéter)
    if (ctrl && !shift && pressed(ImGuiKey_L) && !a.doc.selRegion.empty()) {
        std::string rid = a.doc.selRegion;
        a.doc.edit("Convertir en boucle", [&](Project& Q) {
            if (Region* r = Q.region(rid)) {
                r->loop = !r->loop;
                if (r->loop) r->ll = r->len;
                else r->len = r->ll;
            }
        });
    }
    // Alt+D : dupliquer en motif lié
    if (alt && !ctrl && pressed(ImGuiKey_D) && !a.doc.selRegion.empty()) {
        std::string rid = a.doc.selRegion, nid = newId('r'), lid = newId('l');
        a.doc.edit("Dupliquer en motif lié", [&](Project& Q) { montage::duplicateLinked(Q, rid, nid, lid); });
        a.doc.selRegion = nid;
    }
}

// ======================================================================== règles
double magnet(App& a, double beat, float ppb) {
    double best = beat, bd = 8 * theme().scale / std::max(1.f, ppb);
    for (auto& m : montage::markers(a.doc.P))
        if (std::fabs(m.t - beat) < bd) { bd = std::fabs(m.t - beat); best = m.t; }
    for (double x : {a.doc.P.loopS, a.doc.P.loopE})
        if (a.doc.P.loopOn && std::fabs(x - beat) < bd) { bd = std::fabs(x - beat); best = x; }
    return best;
}

void drawRuler(App& a, ImDrawList* dl, ImVec2 o, float ppb, float yTop, float rulerH, float yBottom, double off, const char* id) {
    const float s = theme().scale;
    Project& P = a.doc.P;
    ImVec2 mp = ImGui::GetMousePos();
    static int menuIdx = -1;
    static double menuT = 0;
    // points d'entrée / sortie (drapeaux I et O)
    if (P.loopOn) {
        ImFont* f = theme().f.tiny;
        for (int k = 0; k < 2; ++k) {
            float x = o.x + float((k ? P.loopE : P.loopS) - off) * ppb;
            ImVec2 p0(x + (k ? -12 * s : 0), yTop + rulerH - 12 * s), p1(x + (k ? 0 : 12 * s), yTop + rulerH);
            dl->AddRectFilled(p0, p1, IM_COL32(255, 204, 0, 230), 2 * s);
            dl->AddText(f, f->FontSize, ImVec2(p0.x + 3 * s, p0.y + (12 * s - f->FontSize) / 2), IM_COL32(40, 30, 0, 255), k ? "O" : "I");
        }
    }
    auto ms = montage::markers(P);
    int hover = -1;
    for (size_t i = 0; i < ms.size(); ++i) {
        float x = std::round(o.x + float(ms[i].t - off) * ppb);
        ImU32 c = kMarkCol[ms[i].c];
        dl->AddLine(ImVec2(x, yTop + rulerH), ImVec2(x, yBottom), (c & 0x00FFFFFF) | 0x70000000, 1.2f * s);
        dl->AddTriangleFilled(ImVec2(x - 5 * s, yTop + 2 * s), ImVec2(x + 5 * s, yTop + 2 * s), ImVec2(x, yTop + 10 * s), c);
        if (!ms[i].n.empty() && yBottom > yTop + rulerH + 14 * s) {   // nom sous la règle, sur fond sombre
            ImFont* f = theme().f.tiny;
            ImVec2 ts = f->CalcTextSizeA(f->FontSize, FLT_MAX, 0, ms[i].n.c_str());
            ImVec2 p0(x + 2 * s, yTop + rulerH + 1 * s);
            dl->AddRectFilled(p0, ImVec2(p0.x + ts.x + 6 * s, p0.y + ts.y + 2 * s), IM_COL32(0, 0, 0, 170), 3 * s);
            dl->AddText(f, f->FontSize, ImVec2(p0.x + 3 * s, p0.y + 1 * s), c, ms[i].n.c_str());
        }
        if (std::fabs(mp.x - x) < 5 * s && mp.y >= yTop && mp.y <= yTop + rulerH && ImGui::IsWindowHovered()) hover = int(i);
    }
    if (hover >= 0) {
        ImGui::SetTooltip("Marqueur %s%s\nClic droit : renommer, couleur, supprimer", ms[size_t(hover)].n.empty() ? "" : "« ", ms[size_t(hover)].n.empty() ? "" : (ms[size_t(hover)].n + " »").c_str());
        if (ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
            menuIdx = hover;
            menuT = ms[size_t(hover)].t;
            ImGui::OpenPopup(id);
        }
    }
    if (ImGui::BeginPopup(id)) {
        auto m = montage::markers(P);
        auto it = std::find_if(m.begin(), m.end(), [](auto& x) { return std::fabs(x.t - menuT) < 1e-6; });
        if (it == m.end()) ImGui::CloseCurrentPopup();
        else {
            static char nm[64];
            if (ImGui::IsWindowAppearing()) std::snprintf(nm, sizeof nm, "%s", it->n.c_str());
            ImGui::SetNextItemWidth(200 * s);
            if (ImGui::InputTextWithHint("##n", "Nom (ex. Refrain, erreur m. 12)", nm, sizeof nm, ImGuiInputTextFlags_EnterReturnsTrue)) {
                std::string n = nm;
                a.doc.edit("Renommer le marqueur", [&](Project& Q) { auto mm = montage::markers(Q); for (auto& x : mm) if (std::fabs(x.t - menuT) < 1e-6) x.n = n; montage::setMarkers(Q, mm); });
                ImGui::CloseCurrentPopup();
            }
            for (int c = 0; c < montage::kMarkerColors; ++c) {
                ImGui::PushID(c);
                ImVec2 p = ImGui::GetCursorScreenPos();
                if (ImGui::InvisibleButton("##c", ImVec2(18 * s, 18 * s)))
                    a.doc.edit("Couleur du marqueur", [&](Project& Q) { auto mm = montage::markers(Q); for (auto& x : mm) if (std::fabs(x.t - menuT) < 1e-6) x.c = c; montage::setMarkers(Q, mm); });
                if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", kMarkName[c]);
                ImGui::GetWindowDrawList()->AddCircleFilled(ImVec2(p.x + 9 * s, p.y + 9 * s), 7 * s, kMarkCol[c]);
                if (c == it->c) ImGui::GetWindowDrawList()->AddCircle(ImVec2(p.x + 9 * s, p.y + 9 * s), 8.5f * s, IM_COL32_WHITE, 0, 1.5f * s);
                ImGui::PopID();
                ImGui::SameLine();
            }
            ImGui::NewLine();
            if (ImGui::MenuItem(ICON_PLAY "  Aller au marqueur")) audio().seek(menuT);
            if (ImGui::MenuItem(ICON_TRASH "  Supprimer"))
                a.doc.edit("Supprimer le marqueur", [&](Project& Q) { montage::removeMarkerNear(Q, menuT, 1e-4); });
        }
        ImGui::EndPopup();
    }
    (void)menuIdx;
}

// ======================================================================== balayage audio
void scrub(App& a, double from, double to) {
    if (audio().playing() || std::fabs(to - from) < 1e-9) return;
    const double lo = std::min(from, to), hi = std::max(from, to);
    Project& P = a.doc.P;
    bool anySolo = false;
    for (auto& t : P.tracks) anySolo = anySolo || t.solo;
    int played = 0;
    for (size_t ti = 0; ti < P.tracks.size() && played < 10; ++ti) {
        const Track& t = P.tracks[ti];
        if (t.mute || (anySolo && !t.solo) || t.kind == "audio") continue;
        const int hand = montage::handMode(t);
        for (auto& r : t.regions) {
            if (r.s > hi || r.s + r.len < lo) continue;
            double inner = r.loop && r.ll > 0.01 ? r.ll : r.len;
            for (auto& n : regionNotes(P, r)) {
                if (!montage::handPlays(hand, n.m)) continue;
                for (double off = 0; off < r.len - 1e-9; off += inner) {
                    double b = r.s + off + n.t;
                    // la tête traverse l'attaque (vers la droite comme vers la gauche)
                    if (b > lo && b <= hi && played < 10) {
                        audio().audition(t.inst, n.m, std::min(n.v, 100), std::clamp(n.d * 60 / P.bpm, 0.12, 0.6), int(ti));
                        ++played;
                    }
                    if (!r.loop) break;
                }
            }
        }
    }
}

// ======================================================================== motifs liés
void syncLinked(App& a) {
    const std::string rid = a.doc.selRegion;
    if (rid.empty()) return;
    Region* r = a.doc.P.region(rid);
    if (!r || montage::linkOf(*r).empty()) return;
    montage::propagateLinked(a.doc.P, rid);   // même point d'annulation que la modification d'origine
}

// ======================================================================== Expressions (piano roll)
void expressionsButton(App& a, const std::string& rid) {
    const float s = theme().scale;
    if (ImGui::Button(ICON_SPARK " Expressions")) ImGui::OpenPopup("##expr");
    tooltip("Comportements musicaux en un clic (sélection, sinon toute la région)");
    if (!ImGui::BeginPopup("##expr")) return;
    Region* r = a.doc.P.region(rid);
    if (!r) { ImGui::EndPopup(); return; }
    const std::vector<int> sel = a.ed.prSel;
    ImGui::TextDisabled("%s", sel.empty() ? "Toute la région" : (std::to_string(sel.size()) + " note(s) sélectionnée(s)").c_str());
    auto apply = [&](const char* label, auto&& fn) {
        a.doc.edit(label, [&](Project& Q) {
            if (Region* x = Q.region(rid)) fn(*x);
        });
    };
    ImGui::SeparatorText("Rythme");
    if (ImGui::MenuItem("Quantifier au temps")) apply("Quantifier au temps", [&](Region& x) { for (int i : montage::targetsOf(x, sel)) x.notes[size_t(i)].t = std::round(x.notes[size_t(i)].t); });
    if (ImGui::MenuItem("Lier (legato)")) apply("Legato", [&](Region& x) { montage::legato(x, sel); });
    if (ImGui::MenuItem("Détacher (staccato)")) apply("Staccato", [&](Region& x) { montage::staccato(x, sel); });
    if (ImGui::BeginMenu("Arpéger l'accord")) {
        static int mode = 0;
        const char* modes[] = {"Montant", "Descendant", "Aller-retour"};
        ImGui::SetNextItemWidth(140 * s);
        ImGui::Combo("##am", &mode, modes, 3);
        struct St { const char* n; double v; };
        static const St st[] = {{"en doubles-croches", 0.25}, {"en croches", 0.5}, {"en triolets", 1.0 / 3}, {"en noires", 1}};
        for (auto& x : st)
            if (ImGui::MenuItem(x.n)) apply("Arpéger", [&](Region& rr) { montage::arpeggiate(rr, sel, x.v, mode); });
        ImGui::EndMenu();
    }
    if (ImGui::MenuItem("Égrener (strum)")) apply("Égrener", [&](Region& x) { montage::strum(x, sel, 0.06); });
    if (ImGui::MenuItem("Rétrograde (à l'envers)")) apply("Rétrograde", [&](Region& x) { montage::retrograde(x, sel); });
    {
        auto ms = montage::markers(a.doc.P);
        if (ImGui::MenuItem("Aimanter aux marqueurs", nullptr, false, !ms.empty())) {
            int n = 0;
            apply("Aimanter aux marqueurs", [&](Region& x) { n = montage::snapToMarkers(x, sel, ms, x.s, 0.5); });
            a.notify(std::to_string(n) + " note(s) calée(s) sur les marqueurs");
        }
    }
    if (ImGui::MenuItem("Couper à la tête de lecture", "Ctrl+Maj+K")) {
        double pos = audio().position();
        apply("Ciseau", [&](Region& x) { montage::razorNotes(x, pos - x.s); });
    }
    ImGui::SeparatorText("Hauteur");
    auto tr = [&](int k) { apply("Transposer", [&](Region& x) { for (int i : montage::targetsOf(x, sel)) x.notes[size_t(i)].m = std::clamp(x.notes[size_t(i)].m + k, 0, 127); }); };
    if (ImGui::MenuItem("Transposer d'un demi-ton ↑")) tr(1);
    if (ImGui::MenuItem("Transposer d'un demi-ton ↓")) tr(-1);
    if (ImGui::MenuItem("Octave ↑")) tr(12);
    if (ImGui::MenuItem("Octave ↓")) tr(-12);
    if (ImGui::MenuItem("Renverser les intervalles")) apply("Renversement", [&](Region& x) { montage::invert(x, sel); });
    ImGui::SeparatorText("Nuances");
    if (ImGui::MenuItem("Crescendo (p → f)")) apply("Crescendo", [&](Region& x) { montage::velocityRamp(x, sel, 45, 112); });
    if (ImGui::MenuItem("Diminuendo (f → p)")) apply("Diminuendo", [&](Region& x) { montage::velocityRamp(x, sel, 112, 45); });
    if (ImGui::MenuItem("Tout en mf")) apply("Nuance mf", [&](Region& x) { for (int i : montage::targetsOf(x, sel)) x.notes[size_t(i)].v = 80; });
    ImGui::SeparatorText("Humaniser");
    static float tim = 12, vel = 10;   // millisecondes (à 120 bpm), vélocité
    ImGui::SetNextItemWidth(180 * s);
    ImGui::SliderFloat("Timing", &tim, 0, 40, "± %.0f ms");
    ImGui::SetNextItemWidth(180 * s);
    ImGui::SliderFloat("Vélocité", &vel, 0, 30, "± %.0f");
    if (ImGui::Button("Appliquer")) {
        uint32_t seed = uint32_t(ImGui::GetFrameCount()) * 2654435761u + 7;
        double beats = tim / 1000.0 * a.doc.P.bpm / 60.0;
        apply("Humaniser", [&](Region& x) { montage::humanize(x, sel, beats, vel, seed); });
    }
    ImGui::EndPopup();
}

// ======================================================================== mains (solo / muet par portée)
void handsControl(App& a, const std::string& tid) {
    Track* t = a.doc.P.track(tid);
    if (!t) return;
    int h = montage::handMode(*t);
    static const char* labsTxt[] = {"Les deux", "Sol", "Fa"};
    ImGui::AlignTextToFramePadding();
    ImGui::TextDisabled("Mains");
    ImGui::SameLine();
    if (skeuo::segmented("hands", labsTxt, 3, &h))
        a.doc.edit("Mains", [&](Project& Q) {
            if (Track* x = Q.track(tid)) {
                if (h == 0) x->extra.erase("hand");
                else x->extra["hand"] = h;
            }
        });
    tooltip("Solo par portée : n'entendre que la clé de Sol (main droite, à partir du do central) ou que la clé de Fa (main gauche)");
}

// ======================================================================== inspecteur de note (divulgation progressive)
void noteInspector(App& a, const Region& r, const Track& t) {
    if (a.ed.prSel.size() != 1) return;
    int i = a.ed.prSel[0];
    if (i < 0 || i >= int(r.notes.size())) return;
    const Note& n = r.notes[size_t(i)];
    const char* dyn = n.v < 40 ? "pp" : n.v < 56 ? "p" : n.v < 72 ? "mp" : n.v < 88 ? "mf" : n.v < 104 ? "f" : "ff";
    ImGui::AlignTextToFramePadding();
    ImGui::Text("%s  ·  %s  ·  %s (%d)", pitchName(n.m).c_str(), durName(n.d).c_str(), dyn, n.v);
    ImGui::SameLine();
    static bool more = false;
    if (ImGui::SmallButton(more ? "Analyse " ICON_CHEVRON_DOWN : "Analyse " ICON_CHEVRON_RIGHT)) more = !more;
    tooltip("Fonction, intervalle avec la basse, enharmonie, main");
    if (!more) return;
    // basse : plus grave des notes qui sonnent en même temps
    int bass = n.m;
    for (auto& x : r.notes)
        if (x.t <= n.t + 1e-6 && x.t + x.d > n.t + 1e-6) bass = std::min(bass, x.m);
    int iv = (n.m - bass) % 12;
    int deg = ((n.m - a.doc.P.keyRoot) % 12 + 12) % 12;
    int pc = n.m % 12;
    bool black = kSharp[pc] != std::string(kFlat[pc]);
    ImGui::TextDisabled("Degré %s dans la tonalité · %s au-dessus de la basse (%s)%s%s · %s · MIDI %d", kDegrees[deg],
                        n.m == bass ? "basse elle-même" : kIntervals[iv], pitchName(bass).c_str(), black ? " · enharmonie " : "",
                        black ? (std::string(kSharp[pc]) + " = " + kFlat[pc]).c_str() : "", n.m >= 60 ? "clé de Sol (main droite)" : "clé de Fa (main gauche)", n.m);
    (void)t;
}

// ======================================================================== régions : motifs liés, hauteur des clips
void regionMenuItems(App& a, const std::string& rid) {
    const float s = theme().scale;
    Region* r = a.doc.P.region(rid);
    if (!r) return;
    const bool isAudio = r->extra.contains("wav");
    ImGui::Separator();
    if (!isAudio) {
        if (ImGui::MenuItem(ICON_COPY "  Dupliquer en motif lié", "Alt+D")) {
            std::string nid = newId('r'), lid = newId('l');
            a.doc.edit("Dupliquer en motif lié", [&](Project& Q) { montage::duplicateLinked(Q, rid, nid, lid); });
            a.doc.selRegion = nid;
        }
        std::string link = montage::linkOf(*r);
        if (!link.empty() && ImGui::MenuItem((ICON_UNPIN "  Rendre unique (" + std::to_string(montage::linkCount(a.doc.P, link)) + " instances)").c_str()))
            a.doc.edit("Rendre unique", [&](Project& Q) { montage::makeUnique(Q, rid); });
        if (ImGui::MenuItem(r->loop ? ICON_REPEAT "  Clip de boucle (actif)" : ICON_REPEAT "  Convertir en clip de boucle", "Ctrl+L", r->loop))
            a.doc.edit("Convertir en boucle", [&](Project& Q) { if (Region* x = Q.region(rid)) { x->loop = !x->loop; if (x->loop) x->ll = x->len; else x->len = x->ll; } });
        return;
    }
    // clip audio : hauteur (bande magnétique ou temps conservé)
    auto cp = montage::clipPitch(*r);
    float st = float(cp.semis);
    ImGui::TextDisabled("Hauteur du clip");
    ImGui::SetNextItemWidth(200 * s);
    float speed = ImGui::GetIO().KeyShift ? 0.01f : 0.05f;   // Maj : réglage fin (cents)
    if (ImGui::DragFloat("##semis", &st, speed, -12, 12, "%+.2f demi-tons")) {
        double v = std::clamp(double(st), -12.0, 12.0);
        if (!ImGui::GetIO().KeyShift) v = std::round(v);
        a.doc.editCoalesced("semis" + rid, [&](Project& Q) {
            if (Region* x = Q.region(rid)) { if (std::fabs(v) < 1e-6) x->extra.erase("semis"); else x->extra["semis"] = v; }
        });
    }
    if (ImGui::IsItemDeactivated()) a.doc.endCoalesce();
    tooltip("Glisser : demi-tons ; Maj : réglage fin en cents ; double-clic : saisir");
    bool lock = cp.lockTempo;
    if (ImGui::Checkbox("Conserver le tempo", &lock))
        a.doc.edit("Conserver le tempo", [&](Project& Q) { if (Region* x = Q.region(rid)) x->extra["lockTempo"] = lock; });
    tooltip("Coché : la hauteur change, la durée reste calée sur la grille (décalage granulaire).\n"
            "Décoché : bande magnétique — monter accélère, descendre ralentit (aucune latence, style vinyle).");
    if (std::fabs(cp.semis) > 4 && lock) ImGui::TextDisabled("Au-delà de ±4 demi-tons, une voix prend un timbre « dessin animé ».");
    if (ImGui::MenuItem("Hauteur d'origine")) a.doc.edit("Hauteur d'origine", [&](Project& Q) { if (Region* x = Q.region(rid)) x->extra.erase("semis"); });
}

void regionBadges(App& a, ImDrawList* dl, const Region& r, ImVec2 a0, ImVec2 a1) {
    const float s = theme().scale;
    ImFont* f = theme().f.tiny;
    float x = a1.x - 4 * s;
    auto badge = [&](const std::string& t, ImU32 bg) {
        ImVec2 ts = f->CalcTextSizeA(f->FontSize, FLT_MAX, 0, t.c_str());
        if (x - ts.x - 8 * s < a0.x + 20 * s) return;
        ImVec2 p0(x - ts.x - 8 * s, a0.y + 3 * s), p1(x, a0.y + 5 * s + ts.y);
        dl->AddRectFilled(p0, p1, bg, 3 * s);
        dl->AddText(f, f->FontSize, ImVec2(p0.x + 4 * s, p0.y + 1 * s), IM_COL32_WHITE, t.c_str());
        x = p0.x - 3 * s;
    };
    std::string link = montage::linkOf(r);
    if (!link.empty()) badge("lié ×" + std::to_string(montage::linkCount(a.doc.P, link)), IM_COL32(90, 70, 200, 200));
    if (r.extra.contains("wav")) {
        auto cp = montage::clipPitch(r);
        if (std::fabs(cp.semis) > 1e-6) {
            char b[32];
            if (std::fabs(cp.semis - std::round(cp.semis)) < 1e-6) std::snprintf(b, sizeof b, "%+d dt%s", int(std::lround(cp.semis)), cp.lockTempo ? "" : " bande");
            else std::snprintf(b, sizeof b, "%+.2f dt%s", cp.semis, cp.lockTempo ? "" : " bande");
            badge(b, IM_COL32(0, 0, 0, 150));
        }
    }
}

// ======================================================================== tests (SQ_TEST)
void testAction(App& a, const std::string& k, const std::string& v) {
    if (k == "mtgmark") a.doc.edit("Marqueur", [&](Project& Q) { montage::addMarker(Q, std::atof(v.c_str()), int(montage::markers(Q).size()) % montage::kMarkerColors, "Repère"); });
    if (k == "mtgio") {   // mtgio=début,fin
        double s0 = std::atof(v.c_str()), e0 = std::atof(v.substr(v.find(',') + 1).c_str());
        a.doc.edit("I / O", [&](Project& Q) { Q.loopS = s0; Q.loopE = e0; Q.loopOn = true; });
    }
    if (k == "mtglink" && !a.doc.selRegion.empty()) {
        std::string rid = a.doc.selRegion, nid = newId('r'), lid = newId('l');
        a.doc.edit("Dupliquer en motif lié", [&](Project& Q) { montage::duplicateLinked(Q, rid, nid, lid); });
    }
    if (k == "mtgnote") a.ed.prSel = {std::atoi(v.c_str())};
    if (k == "mtghand") a.doc.edit("Mains", [&](Project& Q) { if (Track* t = Q.track(a.doc.selTrack)) t->extra["hand"] = std::atoi(v.c_str()); });
}

}  // namespace sq::montage_ui

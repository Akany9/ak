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
#include "panels.hpp"
#include "project.hpp"
#include "skeuo.hpp"
#include "theme.hpp"
#include "util.hpp"

namespace sq::montage_ui {

namespace {
const ImU32 kMarkCol[montage::kMarkerColors] = {IM_COL32(255, 196, 0, 255), IM_COL32(255, 90, 80, 255), IM_COL32(70, 200, 120, 255),
                                                IM_COL32(80, 160, 255, 255), IM_COL32(190, 120, 255, 255), IM_COL32(235, 235, 240, 255)};
const char* kMarkName[montage::kMarkerColors] = {"Jaune (temps fort)", "Rouge (erreur)", "Vert", "Bleu", "Violet", "Blanc"};

std::string ellipsize(ImFont* f, const std::string& t, float maxW) {
    if (f->CalcTextSizeA(f->FontSize, FLT_MAX, 0, t.c_str()).x <= maxW) return t;
    std::string r = t;
    while (!r.empty()) {
        do r.pop_back(); while (!r.empty() && (static_cast<unsigned char>(r.back()) & 0xC0) == 0x80);   // UTF-8
        while (!r.empty() && r.back() == ' ') r.pop_back();
        std::string c = r + "…";
        if (f->CalcTextSizeA(f->FontSize, FLT_MAX, 0, c.c_str()).x <= maxW) return c;
    }
    return "…";
}
void smallText(ImDrawList* dl, ImVec2 p, ImU32 c, const char* t) { dl->AddText(theme().f.small, theme().f.small->FontSize, p, c, t); }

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

// ======================================================================== enregistrement en overdub
namespace {
struct Rec {
    bool on = false, sawPlay = false;
    std::string tid, rid;                 // piste enregistrée ; région créée par la prise
    double open[128] = {};                // attaque (noires) des notes tenues
    int vel[128] = {};
    bool held[128] = {};
    int count = 0;
    RecSettings set;
} gRec;
const double kGrid[] = {0, 1, 0.5, 0.25, 1.0 / 3};
const char* kGridName[] = {"Brut (aucune)", "Noire", "Croche", "Double-croche", "Triolet de croches"};

void commitNote(App& a, int midi, double t, double d, int vel) {
    Project& P = a.doc.P;
    montage::quantizeTake(t, d, kGrid[gRec.set.grid], gRec.set.strength);
    const double bb = P.barBeats();
    std::string tid = gRec.tid, created = gRec.rid, chosen;
    a.doc.editCoalesced("rec:" + tid, [&](Project& Q) {
        Track* T = Q.track(tid);
        if (!T) return;
        Region* tgt = nullptr;
        for (auto& r : T->regions)   // région qui contient l'attaque (superposition)
            if (t >= r.s - 1e-9 && t < r.s + r.len - 1e-9 && !r.extra.contains("wav") && !isDrummer(r)) { tgt = &r; break; }
        if (!tgt && !created.empty())   // la région de la prise s'allonge mesure par mesure
            for (auto& r : T->regions)
                if (r.id == created && t >= r.s) {
                    r.len = std::max(r.len, std::ceil((t + d - r.s) / bb - 1e-9) * bb);
                    if (!r.loop) r.ll = r.len;
                    tgt = &r;
                }
        if (!tgt) {
            Region r;
            r.id = newId('r');
            r.name = "Prise";
            r.s = std::floor(t / bb + 1e-9) * bb;
            r.len = std::max(bb, std::ceil((t + d - r.s) / bb - 1e-9) * bb);
            r.ll = r.len;
            T->regions.push_back(r);
            tgt = &T->regions.back();
            created = r.id;
        }
        double loc = t - tgt->s;
        if (tgt->loop && tgt->ll > 0.01) loc = std::fmod(loc, tgt->ll);   // clip de boucle : dans le motif
        double inner = tgt->loop && tgt->ll > 0.01 ? tgt->ll : tgt->len;
        d = std::min(d, std::max(0.03, inner - loc));
        // même hauteur au même endroit (2e tour de boucle) : remplacée plutôt que doublée
        auto& ns = tgt->notes;
        ns.erase(std::remove_if(ns.begin(), ns.end(), [&](const Note& n) { return n.m == midi && std::fabs(n.t - loc) < 1e-3; }), ns.end());
        ns.push_back({loc, d, midi, std::clamp(vel, 1, 127)});
        std::sort(ns.begin(), ns.end(), [](auto& x, auto& y) { return x.t < y.t || (x.t == y.t && x.m < y.m); });
        chosen = tgt->id;
    });
    gRec.rid = created;
    if (!chosen.empty()) a.doc.selRegion = chosen;
    ++gRec.count;
}

void noteOff(App& a, int midi, double beat) {
    if (midi < 0 || midi > 127 || !gRec.held[midi]) return;
    gRec.held[midi] = false;
    const Project& P = a.doc.P;
    double t = gRec.open[midi], d = beat - t;
    if (d < 0) d = P.loopOn ? (P.loopE - t) + (beat - P.loopS) : 0.25;   // relâchée après le retour de boucle
    commitNote(a, midi, t, std::max(0.05, d), gRec.vel[midi]);
}

void noteOn(int midi, int vel, double beat) {
    if (midi < 0 || midi > 127) return;
    gRec.held[midi] = true;
    gRec.open[midi] = beat;
    gRec.vel[midi] = vel;
}

void stopRec(App& a) {
    double pos = audio().position();
    for (int m = 0; m < 128; ++m) noteOff(a, m, pos);
    gRec.on = false;
    audio().recCapture = false;
    Audio::RecEv e;
    while (audio().popRec(e)) {}
    a.doc.endCoalesce();
    a.notify(gRec.count ? "Prise terminée : " + std::to_string(gRec.count) + " note(s) ajoutée(s) — Ctrl+Z pour l'annuler"
                        : std::string("Prise terminée : aucune note jouée"));
}
}  // namespace

bool recording() { return gRec.on; }

void recToggle(App& a) {
    if (gRec.on) { stopRec(a); audio().stop(); return; }
    Track* t = a.doc.P.track(a.doc.selTrack);
    if (!t || t->kind == "audio") { a.notify("Choisissez d'abord une piste d'instrument à enregistrer"); return; }
    gRec = Rec{true, false, t->id, "", {}, {}, {}, 0, gRec.set};
    a.doc.endCoalesce();
    Audio::RecEv e;
    while (audio().popRec(e)) {}
    audio().recCapture = true;
    if (!audio().playing()) audio().play();
    a.notify(std::string("Enregistrement sur « ") + t->name + " » — quantification : " + kGridName[gRec.set.grid]);
}

void recNote(App& a, int midi, int vel, bool on) {
    if (!gRec.on || !audio().playing()) return;
    if (on) noteOn(midi, vel, audio().position());
    else noteOff(a, midi, audio().position());
}

void recTick(App& a) {
    Audio::RecEv e;
    while (audio().popRec(e)) {
        if (!gRec.on) continue;
        uint8_t st = uint8_t(e.m & 0xF0), d1 = uint8_t((e.m >> 8) & 0x7F), d2 = uint8_t((e.m >> 16) & 0x7F);
        if (st == 0x90 && d2 > 0) noteOn(d1, d2, e.beat);
        else if (st == 0x80 || st == 0x90) noteOff(a, d1, e.beat);
    }
    if (!gRec.on) return;
    if (audio().playing()) gRec.sawPlay = true;
    else if (gRec.sawPlay) stopRec(a);   // arrêt du transport : fin de la prise
    if (!a.doc.P.track(gRec.tid)) stopRec(a);
}

void recButton(App& a, ImVec2 size) {
    const float s = theme().scale;
    bool blink = gRec.on && std::fmod(ImGui::GetTime(), 1.0) < 0.6;
    bool clicked = skeuo::glossButton("rec", "", gRec.on, size, false, nullptr);
    {   // pastille rouge (blanche clignotante pendant la prise)
        ImVec2 c((ImGui::GetItemRectMin().x + ImGui::GetItemRectMax().x) / 2, (ImGui::GetItemRectMin().y + ImGui::GetItemRectMax().y) / 2);
        ImU32 dc = gRec.on ? (blink ? IM_COL32_WHITE : IM_COL32(255, 255, 255, 110)) : IM_COL32(255, 69, 58, 255);
        ImGui::GetWindowDrawList()->AddCircleFilled(c, 5.5f * s, dc, 24);
    }
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Enregistrer en overdub (R) : les notes s'ajoutent aux régions de la piste choisie,\n"
                          "quantifiées à la volée (%s, %.0f %%). Boucle I/O active : chaque tour ajoute une couche.\n"
                          "Clic droit : quantification.", kGridName[gRec.set.grid], gRec.set.strength * 100);
    if (clicked) recToggle(a);
    if (ImGui::BeginPopupContextItem("##recset")) {
        ImGui::SeparatorText("Quantification à la volée");
        for (int i = 0; i < 5; ++i)
            if (ImGui::RadioButton(kGridName[i], gRec.set.grid == i)) gRec.set.grid = i;
        ImGui::SetNextItemWidth(200 * s);
        float pc = gRec.set.strength * 100;
        if (ImGui::SliderFloat("Force", &pc, 0, 100, "%.0f %%")) gRec.set.strength = pc / 100;
        ImGui::TextDisabled("100 %% : calé net sur la grille ; moins : garde une part du jeu");
        ImGui::EndPopup();
    }
}

// ======================================================================== reprises (1re / 2e fois)
void voltaMenu(App& a, double beat) {
    Project& P = a.doc.P;
    const double bb = P.barBeats();
    auto vs = montage::voltas(P);
    auto in = std::find_if(vs.begin(), vs.end(), [&](auto& v) { return beat >= v.s && beat < v.e + v.v1; });
    if (in != vs.end()) {
        if (ImGui::MenuItem(ICON_TRASH "  Supprimer la reprise")) a.doc.edit("Supprimer la reprise", [&](Project& Q) { montage::removeVoltaAt(Q, beat); });
        if (ImGui::BeginMenu("Longueur de la 1re fois")) {
            for (int k = 1; k <= 4; ++k) {
                std::string lab = std::to_string(k) + (k == 1 ? " mesure" : " mesures");
                double v1 = k * bb;
                bool ok = in->e - v1 > in->s + 1e-9;
                if (ImGui::MenuItem(lab.c_str(), nullptr, std::fabs(in->v1 - v1) < 1e-6, ok)) {
                    double s0 = in->s;
                    a.doc.edit("1re fois", [&](Project& Q) { auto v = montage::voltas(Q); for (auto& x : v) if (std::fabs(x.s - s0) < 1e-9) x.v1 = v1; montage::setVoltas(Q, v); });
                }
            }
            ImGui::EndMenu();
        }
        return;
    }
    // zone I → O si elle existe, sinon les 4 mesures autour du clic
    double s0 = P.loopOn && P.loopE > P.loopS ? P.loopS : std::floor(beat / bb + 1e-9) * bb;
    double e0 = P.loopOn && P.loopE > P.loopS ? P.loopE : s0 + 4 * bb;
    double v1 = e0 - s0 > bb * 1.5 ? bb : (e0 - s0) / 2;
    char lab[96];
    std::snprintf(lab, sizeof lab, ICON_REPEAT "  Reprise avec 1re / 2e fois (mes. %d à %d)", int(s0 / bb) + 1, int(std::ceil(e0 / bb - 1e-9)));
    if (ImGui::MenuItem(lab)) {
        bool ok = false;
        a.doc.edit("Reprise 1re / 2e fois", [&](Project& Q) { ok = montage::addVolta(Q, s0, e0, v1); });
        a.notify(ok ? "Reprise ajoutée : la dernière mesure est la 1re fois, la suivante la 2e fois"
                    : "Impossible : la zone chevauche une autre reprise");
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("La zone est jouée deux fois : 1re fois à la fin du premier passage,\n2e fois juste après au second passage (sans recopier les notes).");
}

// ======================================================================== raccourcis
void shortcuts(App& a) {
    ImGuiIO& io = ImGui::GetIO();
    if (io.WantTextInput || a.piano.open) return;   // piano flottant ouvert : les lettres jouent des notes
    Project& P = a.doc.P;
    const double pos = audio().position();
    const bool ctrl = io.KeyCtrl, shift = io.KeyShift, alt = io.KeyAlt;
    auto pressed = [](ImGuiKey k) { return ImGui::IsKeyPressed(k, false); };
    if (!ctrl && !shift && !alt && pressed(ImGuiKey_R)) recToggle(a);   // enregistrer en overdub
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
    // reprises : |: … [1. … :|] [2. …
    {
        ImFont* f = theme().f.tiny;
        const ImU32 vc = IM_COL32(120, 200, 255, 235);
        for (auto& v : montage::voltas(P)) {
            float xs = o.x + float(v.s - off) * ppb, x1 = o.x + float(v.e - v.v1 - off) * ppb, xe = o.x + float(v.e - off) * ppb,
                  x2 = o.x + float(v.e + v.v1 - off) * ppb;
            float yb = yTop + rulerH * 0.5f, yt = yTop + 2 * s;
            for (float x : {xs, xe}) dl->AddLine(ImVec2(x, yTop), ImVec2(x, yBottom), (vc & 0x00FFFFFF) | 0x60000000, 2 * s);
            dl->AddText(f, f->FontSize, ImVec2(xs + 2 * s, yb - f->FontSize / 2), vc, "|:");
            dl->AddText(f, f->FontSize, ImVec2(xe - 10 * s, yb - f->FontSize / 2), vc, ":|");
            auto bracket = [&](float a0, float a1, const char* t, bool closed) {
                dl->AddLine(ImVec2(a0 + 1 * s, yb), ImVec2(a0 + 1 * s, yt), vc, 1.4f * s);
                dl->AddLine(ImVec2(a0 + 1 * s, yt), ImVec2(a1 - 2 * s, yt), vc, 1.4f * s);
                if (closed) dl->AddLine(ImVec2(a1 - 2 * s, yt), ImVec2(a1 - 2 * s, yb), vc, 1.4f * s);
                dl->AddText(f, f->FontSize, ImVec2(a0 + 4 * s, yt + 1 * s), vc, t);
            };
            bracket(x1, xe, "1.", true);
            bracket(xe, x2, "2.", false);
        }
    }
    // calques de réglage : bande violette en bas de la règle, teinte légère sur la plage
    for (auto& x : montage::adjusts(P)) {
        float xa = o.x + float(x.s - off) * ppb, xb = o.x + float(x.e - off) * ppb;
        ImU32 c = x.on ? IM_COL32(175, 110, 255, 255) : IM_COL32(130, 130, 140, 255);
        dl->AddRectFilled(ImVec2(xa, yTop + rulerH - 5 * s), ImVec2(xb, yTop + rulerH), c, 2 * s);
        if (yBottom > yTop + rulerH + 30 * s) {
            dl->AddRectFilled(ImVec2(xa, yTop + rulerH), ImVec2(xb, yBottom), (c & 0x00FFFFFF) | 0x10000000);
            char lab[48];
            std::snprintf(lab, sizeof lab, "%s%+d dt · %.0f %%%s", x.on ? "" : "(inactif) ", x.semis, x.vel * 100,
                          x.tid.empty() ? "" : (" · " + (P.track(x.tid) ? P.track(x.tid)->name : std::string("?"))).c_str());
            ImFont* f = theme().f.tiny;
            ImVec2 ts = f->CalcTextSizeA(f->FontSize, FLT_MAX, 0, lab);
            ImVec2 q(xa + 3 * s, yTop + rulerH + 18 * s);   // sous les noms des marqueurs
            if (xb - xa > ts.x + 8 * s) {
                dl->AddRectFilled(q, ImVec2(q.x + ts.x + 6 * s, q.y + ts.y + 2 * s), IM_COL32(40, 20, 70, 210), 3 * s);
                dl->AddText(f, f->FontSize, ImVec2(q.x + 3 * s, q.y + 1 * s), c, lab);
            }
        }
    }
    // prise en cours : bande rouge du début de l'enregistrement à la tête de lecture
    if (gRec.on) {
        float xp = o.x + float(audio().position() - off) * ppb;
        dl->AddRectFilled(ImVec2(xp - 3 * s, yTop), ImVec2(xp + 3 * s, yTop + rulerH), IM_COL32(255, 59, 48, 200), 2 * s);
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
    // clic droit ailleurs sur la règle : marqueur ici, reprise 1re / 2e fois
    static double rulerBeat = 0;
    std::string rid = std::string(id) + "r";
    if (hover < 0 && ImGui::IsWindowHovered() && mp.y >= yTop && mp.y <= yTop + rulerH && mp.x >= o.x && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
        rulerBeat = std::max(0.0, off + (mp.x - o.x) / ppb);
        ImGui::OpenPopup(rid.c_str());
    }
    if (ImGui::BeginPopup(rid.c_str())) {
        if (ImGui::MenuItem(ICON_PIN "  Marqueur ici", "M")) {
            double at = snapTo(rulerBeat, 0.25);
            a.doc.edit("Marqueur", [&](Project& Q) { montage::addMarker(Q, at); });
        }
        voltaMenu(a, rulerBeat);
        adjustMenu(a, rulerBeat);
        ImGui::EndPopup();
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

// ======================================================================== vue Blocs, fil d'Ariane
void regionBlock(App& a, ImDrawList* dl, const Track& t, const Region& r, ImVec2 a0, ImVec2 a1) {
    const float s = theme().scale;
    if (a1.x - a0.x < 30 * s) return;
    const double bb = a.doc.P.barBeats();
    std::string nm = r.name.empty() ? t.name : r.name;
    char sub[64];
    double inner = r.loop && r.ll > 0.01 ? r.ll : r.len;
    int reps = r.loop ? int(std::ceil(r.len / inner - 1e-9)) : 1;
    std::snprintf(sub, sizeof sub, "%g mes.%s", std::round(inner / bb * 10) / 10, reps > 1 ? ("  ×" + std::to_string(reps)).c_str() : "");
    ImFont* bf = theme().f.bold;
    ImFont* tf = theme().f.tiny;
    float cy = (a0.y + a1.y) / 2 + 4 * s;
    std::string e = ellipsize(bf, nm, a1.x - a0.x - 14 * s);
    ImVec2 ts = bf->CalcTextSizeA(bf->FontSize, FLT_MAX, 0, e.c_str());
    ImGui::PushClipRect(a0, a1, true);
    dl->AddText(bf, bf->FontSize, ImVec2(std::round((a0.x + a1.x - ts.x) / 2), std::round(cy - ts.y + 2 * s)), IM_COL32(255, 255, 255, 235), e.c_str());
    ImVec2 ss = tf->CalcTextSizeA(tf->FontSize, FLT_MAX, 0, sub);
    if (a1.y - a0.y > 40 * s) dl->AddText(tf, tf->FontSize, ImVec2(std::round((a0.x + a1.x - ss.x) / 2), std::round(cy + 3 * s)), IM_COL32(255, 255, 255, 150), sub);
    if (r.loop && reps > 1)   // séparations des répétitions
        for (int k = 1; k < reps; ++k) {
            float x = a0.x + float((a1.x - a0.x) * (k * inner / r.len));
            dl->AddLine(ImVec2(x, a0.y + 16 * s), ImVec2(x, a1.y - 3 * s), IM_COL32(255, 255, 255, 60), 1.f);
        }
    ImGui::PopClipRect();
}

void breadcrumb(App& a, const Track& t, const Region& r) {
    ImGui::AlignTextToFramePadding();
    ImGui::PushStyleColor(ImGuiCol_TextLink, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    if (ImGui::TextLink("Projet")) {   // remonter à la structure du morceau
        a.ed.plView = 0;
        a.panels.show(P_Playlist);
    }
    tooltip("Revenir à la vue d'ensemble (Pistes en blocs)");
    ImGui::SameLine(0, 4);
    ImGui::TextDisabled(ICON_CHEVRON_RIGHT);
    ImGui::SameLine(0, 4);
    if (ImGui::TextLink((t.name + "##bct").c_str())) a.panels.show(P_Playlist);
    ImGui::PopStyleColor();
    ImGui::SameLine(0, 4);
    ImGui::TextDisabled(ICON_CHEVRON_RIGHT);
    ImGui::SameLine(0, 4);
    ImGui::TextUnformatted(r.name.empty() ? "Région" : r.name.c_str());
    std::string link = montage::linkOf(r);
    if (!link.empty()) {
        ImGui::SameLine(0, 6);
        ImGui::TextDisabled("(motif lié ×%d : les modifications s'appliquent partout)", montage::linkCount(a.doc.P, link));
    }
}

// ======================================================================== calques de réglage
void adjustMenu(App& a, double beat) {
    const float s = theme().scale;
    Project& P = a.doc.P;
    const double bb = P.barBeats();
    auto v = montage::adjusts(P);
    int idx = -1;
    for (size_t i = 0; i < v.size(); ++i)
        if (beat >= v[i].s && beat < v[i].e) idx = int(i);
    ImGui::Separator();
    if (idx >= 0) {
        montage::Adjust x = v[size_t(idx)];
        ImGui::SeparatorText("Calque de réglage");
        bool ch = false;
        ch |= ImGui::Checkbox("Actif", &x.on);
        ImGui::SetNextItemWidth(200 * s);
        ch |= ImGui::SliderInt("Transposition", &x.semis, -12, 12, "%+d demi-tons");
        float pc = float(x.vel * 100);
        ImGui::SetNextItemWidth(200 * s);
        if (ImGui::SliderFloat("Vélocité", &pc, 25, 200, "%.0f %%")) { x.vel = pc / 100; ch = true; }
        Track* tt = x.tid.empty() ? nullptr : P.track(x.tid);
        ImGui::SetNextItemWidth(200 * s);
        if (ImGui::BeginCombo("Cible", tt ? tt->name.c_str() : "Toutes les pistes")) {
            if (ImGui::Selectable("Toutes les pistes", x.tid.empty())) { x.tid.clear(); ch = true; }
            for (auto& t : P.tracks)
                if (ImGui::Selectable((t.name + "##" + t.id).c_str(), x.tid == t.id)) { x.tid = t.id; ch = true; }
            ImGui::EndCombo();
        }
        if (ch) {
            double s0 = x.s;
            a.doc.editCoalesced("adj" + std::to_string(s0), [&](Project& Q) {
                auto w = montage::adjusts(Q);
                for (auto& y : w) if (std::fabs(y.s - s0) < 1e-9) y = x;
                montage::setAdjusts(Q, w);
            });
        }
        if (ImGui::IsItemDeactivated() || ImGui::IsMouseReleased(ImGuiMouseButton_Left)) a.doc.endCoalesce();
        ImGui::TextDisabled("Non destructif : les notes ne sont pas modifiées.");
        if (ImGui::MenuItem(ICON_TRASH "  Supprimer le calque")) {
            double s0 = x.s;
            a.doc.edit("Supprimer le calque", [&](Project& Q) {
                auto w = montage::adjusts(Q);
                w.erase(std::remove_if(w.begin(), w.end(), [&](auto& y) { return std::fabs(y.s - s0) < 1e-9; }), w.end());
                montage::setAdjusts(Q, w);
            });
        }
        return;
    }
    double s0 = P.loopOn && P.loopE > P.loopS ? P.loopS : std::floor(beat / bb + 1e-9) * bb;
    double e0 = P.loopOn && P.loopE > P.loopS ? P.loopE : s0 + 4 * bb;
    if (ImGui::BeginMenu("Calque de réglage (non destructif)")) {
        ImGui::TextDisabled("Mesures %d à %d%s", int(s0 / bb) + 1, int(std::ceil(e0 / bb - 1e-9)), P.loopOn ? " (zone I / O)" : "");
        struct Pr { const char* n; int st; double v; };
        static const Pr pr[] = {{"Octave au-dessus", 12, 1}, {"Octave au-dessous", -12, 1}, {"Un ton plus haut", 2, 1}, {"Un demi-ton plus haut", 1, 1},
                                {"Plus doux (-30 %)", 0, 0.7}, {"Plus fort (+30 %)", 0, 1.3}, {"Neutre (à régler)", 0, 1}};
        for (auto& x : pr)
            if (ImGui::MenuItem(x.n)) {
                a.doc.edit("Calque de réglage", [&](Project& Q) {
                    auto w = montage::adjusts(Q);
                    w.push_back({s0, e0, x.st, x.v, "", true});
                    montage::setAdjusts(Q, w);
                });
                a.notify("Calque ajouté — clic droit sur sa bande violette pour le régler");
            }
        ImGui::EndMenu();
    }
}

// ======================================================================== courbe de vélocité (partition)
void scoreVelocityLane(App& a, const std::string& rid, ImDrawList* dl, ImVec2 p0, ImVec2 p1, const std::function<float(double)>& xOf,
                       double fromBeat, double toBeat) {
    const float s = theme().scale;
    Region* r = a.doc.P.region(rid);
    if (!r || p1.x <= p0.x) return;
    const ImU32 ink = IM_COL32(28, 28, 30, 255), faint = IM_COL32(28, 28, 30, 40);
    dl->AddRectFilled(p0, p1, IM_COL32(0, 0, 0, 10), 3 * s);
    for (float f : {0.f, 0.5f, 1.f}) dl->AddLine(ImVec2(p0.x, p1.y - f * (p1.y - p0.y)), ImVec2(p1.x, p1.y - f * (p1.y - p0.y)), faint, 1.f);
    smallText(dl, ImVec2(p0.x - 2.2f * (p1.y - p0.y) * 0.35f, p0.y), IM_COL32(120, 120, 128, 255), "vél.");
    auto yOf = [&](int v) { return p1.y - float(v) / 127.f * (p1.y - p0.y); };
    // courbe reliant les notes
    ImVec2 prev(-1, 0);
    for (auto& n : r->notes) {
        if (n.t < fromBeat - 1e-9 || n.t >= toBeat - 1e-9) continue;
        ImVec2 q(xOf(n.t), yOf(n.v));
        if (prev.x >= 0 && q.x > prev.x) dl->AddLine(prev, q, IM_COL32(28, 28, 30, 90), 1.2f * s);
        prev = q;
    }
    for (auto& n : r->notes) {
        if (n.t < fromBeat - 1e-9 || n.t >= toBeat - 1e-9) continue;
        float x = xOf(n.t);
        dl->AddLine(ImVec2(x, p1.y), ImVec2(x, yOf(n.v)), ink, 1.4f * s);
        dl->AddCircleFilled(ImVec2(x, yOf(n.v)), 2.6f * s, ink);
    }
    // dessiner : la note la plus proche (horizontalement) prend la hauteur de la souris
    ImGui::SetCursorScreenPos(ImVec2(p0.x - 4 * s, p0.y));
    ImGui::InvisibleButton("##vlane", ImVec2(p1.x - p0.x + 8 * s, p1.y - p0.y));
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Glisser pour dessiner les nuances (vélocité des notes)");
    if (ImGui::IsItemActive()) {
        ImVec2 mp = ImGui::GetIO().MousePos;
        int v = std::clamp(int(std::lround((p1.y - mp.y) / (p1.y - p0.y) * 127)), 1, 127);
        int best = -1;
        float bd = 10 * s;
        for (size_t i = 0; i < r->notes.size(); ++i) {
            const Note& n = r->notes[i];
            if (n.t < fromBeat - 1e-9 || n.t >= toBeat - 1e-9) continue;
            float d = std::fabs(xOf(n.t) - mp.x);
            if (d < bd) { bd = d; best = int(i); }
        }
        if (best >= 0) {
            double bt = r->notes[size_t(best)].t;
            a.doc.editCoalesced("scvel" + rid, [&](Project& Q) {
                if (Region* x = Q.region(rid))
                    for (auto& n : x->notes)   // l'accord entier suit
                        if (std::fabs(n.t - bt) < 1e-6) n.v = v;
            });
        }
    }
    if (ImGui::IsItemDeactivated()) a.doc.endCoalesce();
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
    if (k == "mtgvolta") {   // mtgvolta=début,fin,1re
        double s0 = std::atof(v.c_str());
        size_t c1 = v.find(','), c2 = v.find(',', c1 + 1);
        double e0 = std::atof(v.substr(c1 + 1).c_str()), v1 = std::atof(v.substr(c2 + 1).c_str());
        a.doc.edit("Reprise", [&](Project& Q) { montage::addVolta(Q, s0, e0, v1); });
    }
    if (k == "mtgrec") {   // mtgrec=1 : simule une prise (do-mi-sol joués légèrement en décalé)
        recToggle(a);
        double p0 = audio().position();
        int ms[] = {60, 64, 67};
        for (int i = 0; i < 3; ++i) { noteOn(ms[i], 90, p0 + i * 1.07); noteOff(a, ms[i], p0 + i * 1.07 + 0.83); }
        stopRec(a);
        audio().stop();
    }
    if (k == "mtgrender") {   // reprise 0–12 (1re fois 9–12) : notes à 9 (1re fois) et 12 (2e fois) ; attaques entendues
        Project P;
        P.bpm = 120;
        P.tsNum = 3;
        Track t;
        t.id = "t";
        t.inst = a.doc.P.tracks.empty() ? std::string("grand") : a.doc.P.tracks[0].inst;
        Region r;
        r.id = "r";
        r.len = r.ll = 15;
        r.notes = {{9, 0.5, 72, 100}, {12, 0.5, 60, 100}};
        t.regions.push_back(r);
        P.tracks.push_back(t);
        montage::addVolta(P, 0, 12, 3);
        Audio::RenderJob job;
        job.end = 15;
        job.tail = 0;
        auto pcm = Audio::renderProject(P, job);
        const double spb = 60.0 / P.bpm * Audio::kRate;
        std::string on;
        size_t quiet = size_t(Audio::kRate);
        for (size_t i = 0; i < pcm.size() / 2; ++i) {
            bool loud = std::fabs(pcm[i * 2]) > 0.01f;
            if (loud && quiet > size_t(Audio::kRate) / 4) on += std::to_string(int(std::lround(double(i) / spb))) + " ";
            quiet = loud ? 0 : quiet + 1;
        }
        std::fprintf(stderr, "mtgrender: %.2f noires (attendu 24), attaques : %s(attendu 9 21)\n", double(pcm.size() / 2) / spb, on.c_str());
    }
    if (k == "mtgadj") {   // mtgadj=début,fin,demi-tons
        double s0 = std::atof(v.c_str());
        size_t c1 = v.find(','), c2 = v.find(',', c1 + 1);
        double e0 = std::atof(v.substr(c1 + 1).c_str());
        int st = std::atoi(v.substr(c2 + 1).c_str());
        a.doc.edit("Calque", [&](Project& Q) { auto w = montage::adjusts(Q); w.push_back({s0, e0, st, 0.7, "", true}); montage::setAdjusts(Q, w); });
    }
    if (k == "mtgview") a.ed.plView = std::atoi(v.c_str());
    if (k == "mtgscvel") a.ed.scoreVel = true;
    if (k == "mtgnote") a.ed.prSel = {std::atoi(v.c_str())};
    if (k == "mtghand") a.doc.edit("Mains", [&](Project& Q) { if (Track* t = Q.track(a.doc.selTrack)) t->extra["hand"] = std::atoi(v.c_str()); });
}

}  // namespace sq::montage_ui

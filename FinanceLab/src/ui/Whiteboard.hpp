#pragma once
// Tableau blanc infini à calques (stylo, surligneur, gomme, schémas) opérant sur cl::ProjectState.
#include "../core/Model.hpp"
#include "Effects.hpp"
#include "MathRender.hpp"
#include "PdfView.hpp"
#include "ShapeRender.hpp"
#include "Ribbon.hpp"
#include "Theme.hpp"
#include "imgui_stdlib.h"
#include <algorithm>
#include <cmath>
#include <string>

namespace cl::ui {

enum class Tool { Pen = 0, Highlighter, Eraser, Block, Link, Equation, Element };

inline const char* const* ShapeNames() {
    static const char* n[(int)ShapeKind::Count]; static bool init = false;
    if (!init) { for (int i = 0; i < (int)ShapeKind::Count; ++i) n[i] = ShapeKindName(i); init = true; }
    return n;
}

struct WbOutcome { bool changed = false; std::string label; };

class Whiteboard {
public:
    Tool tool = Tool::Pen;
    float color[3] = {0.04f, 0.52f, 1.0f};
    float brush = 3.5f, opacity = 1.0f;
    int activeLayer = 0;
    int shapeKind = (int)ShapeKind::Note;  // élément posé par l'outil « Élément »
    float topInset = 0;                    // hauteur du ruban flottant posé sur le canevas (verre liquide)
    PdfDocument pdf;                       // support de cours en arrière-plan
    bool pdfVisible = true;
    float pdfOpacity = 1.0f;

    bool LoadPdf(const std::string& path) {
        bool ok = pdf.Load(path);
        if (ok) { pan_ = {40.0f, 24.0f + topInset}; zoom_ = 1.0f; }   // page à gauche : la marge de droite sert aux annotations
        return ok;
    }
    void ClosePdf() { pdf.Close(); }
    int CurrentPdfPage() const { return pdf.Loaded() ? pdf.PageAtY(-pan_.y / zoom_ + 40.0f) : 0; }
    void JumpToPdfPage(int i) { if (pdf.Loaded()) { i = std::clamp(i, 0, pdf.PageCount() - 1); pan_.y = 24 - pdf.PageOrigin(i).y * zoom_; } }
    ImVec2 ViewCenterWorld() const { return {(canvasW_ / 2 - pan_.x) / zoom_ - 60, (canvasH_ / 2 - pan_.y) / zoom_ - 20}; }
    int AddEquation(ProjectState& doc, const std::string& latex, ImVec2 at, bool dark) {
        int id = 1; for (auto& q : doc.equations) id = std::max(id, q.id + 1);
        Equation q; q.id = id; q.x = at.x; q.y = at.y; q.latex = latex; q.r = color[0]; q.g = color[1]; q.b = color[2];
        (void)dark; doc.equations.push_back(q); selectedEq_ = id; return id;
    }

    WbOutcome Render(ProjectState& doc, ImVec2 size, bool dark) {
        WbOutcome out;
        if (doc.layers.empty()) doc.layers.push_back({"Calque 1", true, 1.0f});
        activeLayer = std::clamp(activeLayer, 0, (int)doc.layers.size() - 1);

        ImGui::BeginChild("wb", size, true, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoMove);
        ImDrawList* dl = ImGui::GetWindowDrawList();
        origin_ = ImGui::GetCursorScreenPos();
        ImVec2 avail = ImGui::GetContentRegionAvail();
        if (topInset > 0 && !insetApplied_) { pan_.y += topInset; insetApplied_ = true; }
        float statusH = S(34);                                          // réservé à la barre d'état
        ImVec2 maxp(origin_.x + avail.x, origin_.y + avail.y - statusH);
        ImVec2 canvas(avail.x, std::max(40.0f, avail.y - statusH));

        canvasW_ = canvas.x; canvasH_ = canvas.y;
        bool havePdf = pdf.Loaded() && pdfVisible;
        const Look& lk = doc.look;
        bool shaderBg = !havePdf && lk.backdrop > 0 && fx::Available();
        boardDark_ = shaderBg ? fx::BackdropIsDark(lk.backdrop, dark) : dark;
        dl->AddRectFilled(origin_, maxp, havePdf ? (dark ? IM_COL32(60, 63, 72, 255) : IM_COL32(232, 234, 240, 255)) : (dark ? IM_COL32(36, 38, 44, 255) : IM_COL32(250, 250, 252, 255)), 0);
        if (shaderBg) fx::Backdrop(dl, {{origin_.x, origin_.y, maxp.x, maxp.y}, lk.backdrop, dark ? 1 : 0, pan_.x, pan_.y, zoom_});
        else if (!havePdf) DrawGrid(dl, origin_, maxp, dark);

        ImGui::SetNextItemAllowOverlap();
        ImGui::InvisibleButton("##wbhit", canvas, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonMiddle | ImGuiButtonFlags_MouseButtonRight);
        bool hovered = ImGui::IsItemHovered();
        ImGuiIO& io = ImGui::GetIO();

        if (hovered && io.MouseWheel != 0 && havePdf && !io.KeyCtrl) pan_.y += io.MouseWheel * 60.0f;
        else if (hovered && io.MouseWheel != 0) {
            ImVec2 before = ToWorld(io.MousePos);
            zoom_ = std::clamp(zoom_ * (io.MouseWheel > 0 ? 1.1f : 0.9f), 0.2f, 5.0f);
            ImVec2 after = ToScreen(before);
            pan_.x += io.MousePos.x - after.x; pan_.y += io.MousePos.y - after.y;
        }
        bool panning = (ImGui::IsMouseDragging(ImGuiMouseButton_Middle, 0) && hovered) ||
                       (ImGui::IsKeyDown(ImGuiKey_Space) && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 0) && ImGui::IsItemActive());
        if (panning) { pan_.x += io.MouseDelta.x; pan_.y += io.MouseDelta.y; }
        else Interact(doc, hovered, io, out);

        dl->PushClipRect(origin_, maxp, true);
        if (havePdf) pdf.Render(dl, origin_, canvas, pan_, zoom_, pdfOpacity);
        PruneSelection(doc);
        for (auto& h : doc.shapes) DrawShape(dl, h);
        if (creating_) DrawShape(dl, newShape_);
        for (auto& k : doc.strokes) DrawStroke(dl, doc, k);
        if (drawing_) DrawStroke(dl, doc, cur_);
        DrawDiagram(dl, doc, boardDark_);
        DrawEquations(dl, doc, boardDark_);
        if (lk.grade && fx::Available())
            fx::Grade(dl, {{origin_.x, origin_.y, maxp.x, maxp.y}, lk.preset, lk.mix, lk.exposure, lk.contrast, lk.saturation, lk.temperature, lk.tint,
                           lk.fade, lk.sharpen, lk.vignette, lk.grain, lk.aberration, lk.letterbox ? 1 : 0});
        DrawSelection(dl, doc);
        dl->PopClipRect();
        dark_ = dark;
        MiniBar(doc, out);

        // HUD Procreate : taille et opacité, sur une palette en verre dépoli
        ImVec2 ga(origin_.x + S(10), origin_.y + topInset + S(12)), gb(ga.x + S(36), ga.y + S(268));
        fx::LiquidPanel(dl, ga, gb, S(18), dark, 0.8f);
        ImGui::SetCursorScreenPos({ga.x + S(7), ga.y + S(10)});
        VerticalPill("##size", &brush, 1.0f, 30.0f, S(ImVec2(22, 116)));
        if (ImGui::IsItemHovered() || ImGui::IsItemActive()) ImGui::SetTooltip("Épaisseur : %.1f", brush);
        ImGui::SetCursorScreenPos({ga.x + S(7), ga.y + S(140)});
        VerticalPill("##opac", &opacity, 0.1f, 1.0f, S(ImVec2(22, 116)));
        if (ImGui::IsItemHovered() || ImGui::IsItemActive()) ImGui::SetTooltip("Opacité : %.0f %%", opacity * 100);

        // Barre d'état + édition de l'objet sélectionné
        ImGui::SetCursorScreenPos({origin_.x + S(6), maxp.y + S(6)});
        ImGui::TextDisabled("Zoom %.0f %%  ·  molette : zoom  ·  clic milieu ou Espace+glisser : déplacer", zoom_ * 100.0f);
        if (painter_) { ImGui::SameLine(); ImGui::TextColored(Pal().accent, "·  Pinceau : cliquez l'élément qui doit recevoir la mise en forme (Échap pour annuler)"); }
        else if (!sel_.empty()) { ImGui::SameLine(); ImGui::TextDisabled(sel_.size() > 1 ? "·  %zu éléments  ·  Ctrl+G grouper  ·  Ctrl+Maj+G dissocier  ·  flèches : déplacer" : "·  double-clic : texte  ·  poignée ronde : rotation (Maj = 15°)  ·  Ctrl+D dupliquer  ·  flèches : déplacer%.0zu", sel_.size() > 1 ? sel_.size() : (size_t)0); }
        TextEditor(doc, out);
        if (selectedEq_ > 0) {
            Equation* q = FindEq(doc, selectedEq_);
            if (q) {
                ImGui::SameLine(); ImGui::SetNextItemWidth(S(360)); ImGui::InputText("##eq", &q->latex);
                if (ImGui::IsItemDeactivatedAfterEdit()) { out.changed = true; out.label = "Modifier une équation"; }
                ImGui::SameLine();
                if (ImGui::SmallButton("Supprimer##eq")) { doc.equations.erase(std::remove_if(doc.equations.begin(), doc.equations.end(), [&](const Equation& e) { return e.id == selectedEq_; }), doc.equations.end()); selectedEq_ = -1; out.changed = true; out.label = "Supprimer une équation"; }
            } else selectedEq_ = -1;
        }
        if (selected_ > 0) {
            Node* n = FindNode(doc, selected_);
            if (n) {
                ImGui::SameLine(); ImGui::SetNextItemWidth(S(150)); ImGui::InputText("##nt", &n->title);
                if (ImGui::IsItemDeactivatedAfterEdit()) { out.changed = true; out.label = "Renommer un bloc"; }
                ImGui::SameLine(); ImGui::SetNextItemWidth(S(180)); ImGui::InputText("##ns", &n->subtitle);
                if (ImGui::IsItemDeactivatedAfterEdit()) { out.changed = true; out.label = "Modifier un bloc"; }
                ImGui::SameLine();
                if (ImGui::SmallButton("Supprimer")) { DeleteNode(doc, selected_); selected_ = -1; out.changed = true; out.label = "Supprimer un bloc"; }
            } else selected_ = -1;
        }
        ImGui::EndChild();
        return out;
    }

    void ResetView() { pan_ = {40, 40 + topInset}; zoom_ = 1.0f; selected_ = selectedEq_ = -1; ClearSel(); drawing_ = creating_ = false; }
    void Deselect() { selected_ = selectedEq_ = -1; ClearSel(); painter_ = false; }

private:
    ImVec2 origin_{0, 0}, pan_{40, 40};
    float zoom_ = 1.0f;
    Stroke cur_; bool drawing_ = false;
    bool erased_ = false, nodeMoved_ = false, nodeCreated_ = false;
    int dragNode_ = -1, selected_ = -1, linkFrom_ = -1, selectedEq_ = -1, dragEq_ = -1;
    bool eqMoved_ = false, eqCreated_ = false;
    float canvasW_ = 0, canvasH_ = 0;
    bool boardDark_ = false;
    // éléments
    int selectedShape_ = -1, dragShape_ = -1; bool resizing_ = false, creating_ = false, shapeMoved_ = false;
    Shape newShape_; ImVec2 anchor_{0, 0};
    bool insetApplied_ = false, dark_ = false;
    // sélection multiple, groupes, pinceau
    std::vector<int> sel_;
    bool painter_ = false; Shape painterSrc_;
    enum class Mode { None, Move, Rotate, Resize, ArrowEnd } mode_ = Mode::None;
    int handle_ = 0;
    struct Frame { ImVec2 c; float hw, hh, rad; };
    Frame start_{};

    ImVec2 ToScreen(ImVec2 w) const { return {origin_.x + pan_.x + w.x * zoom_, origin_.y + pan_.y + w.y * zoom_}; }
    ImVec2 ToWorld(ImVec2 s) const { return {(s.x - origin_.x - pan_.x) / zoom_, (s.y - origin_.y - pan_.y) / zoom_}; }

    static Equation* FindEq(ProjectState& d, int id) { for (auto& q : d.equations) if (q.id == id) return &q; return nullptr; }
    static Node* FindNode(ProjectState& d, int id) { for (auto& n : d.nodes) if (n.id == id) return &n; return nullptr; }
    static Node* HitNode(ProjectState& d, ImVec2 w) {
        for (auto it = d.nodes.rbegin(); it != d.nodes.rend(); ++it)
            if (w.x >= it->x && w.x <= it->x + it->w && w.y >= it->y && w.y <= it->y + it->h) return &*it;
        return nullptr;
    }
    static Shape* FindShape(ProjectState& d, int id) { for (auto& h : d.shapes) if (h.id == id) return &h; return nullptr; }
    static void DeleteShape(ProjectState& d, int id) { d.shapes.erase(std::remove_if(d.shapes.begin(), d.shapes.end(), [&](const Shape& h) { return h.id == id; }), d.shapes.end()); }
    // Boîte englobante (monde) ; le titre se mesure sur son texte.
    static ImVec4 Bounds(const Shape& h) {
        float x0 = std::min(h.x, h.x + h.w), y0 = std::min(h.y, h.y + h.h), x1 = std::max(h.x, h.x + h.w), y1 = std::max(h.y, h.y + h.h);
        if (h.kind == (int)ShapeKind::Title) {
            ImVec2 t = shapes::MeasureWorld(h);
            x0 = h.x; y0 = h.y; x1 = h.x + t.x; y1 = h.y + t.y;
        }
        return {x0, y0, x1, y1};
    }
    static ImVec2 Rot(ImVec2 v, float a) { float c = std::cos(a), sn = std::sin(a); return {v.x * c - v.y * sn, v.x * sn + v.y * c}; }
    static Frame FrameOf(const Shape& h) { ImVec4 b = Bounds(h); return {{(b.x + b.z) * 0.5f, (b.y + b.w) * 0.5f}, (b.z - b.x) * 0.5f, (b.w - b.y) * 0.5f, h.rot * IM_PI / 180.0f}; }
    static ImVec2 LocalOf(const Frame& f, ImVec2 w) { return Rot({w.x - f.c.x, w.y - f.c.y}, -f.rad); }
    static ImVec2 WorldOf(const Frame& f, ImVec2 l) { ImVec2 r = Rot(l, f.rad); return {f.c.x + r.x, f.c.y + r.y}; }
    static ImVec2 HandleLocal(int i, float hw, float hh) {
        static const float hx[8] = {-1, 0, 1, 1, 1, 0, -1, -1}, hy[8] = {-1, -1, -1, 0, 1, 1, 1, 0};
        return {hx[i] * hw, hy[i] * hh};
    }
    ImVec2 RotHandle(const Frame& f) const { return ToScreen(WorldOf(f, {0, -f.hh - 26 / zoom_})); }
    Shape* HitShape(ProjectState& d, ImVec2 w) const {
        for (auto it = d.shapes.rbegin(); it != d.shapes.rend(); ++it) {
            if (it->kind == (int)ShapeKind::Arrow) {
                ImVec2 a(it->x, it->y), b(it->x + it->w, it->y + it->h);
                float L2 = (b.x - a.x) * (b.x - a.x) + (b.y - a.y) * (b.y - a.y);
                float t = L2 > 0 ? std::clamp(((w.x - a.x) * (b.x - a.x) + (w.y - a.y) * (b.y - a.y)) / L2, 0.0f, 1.0f) : 0;
                if (std::hypot(w.x - (a.x + t * (b.x - a.x)), w.y - (a.y + t * (b.y - a.y))) < 8 / zoom_) return &*it;
                continue;
            }
            Frame f = FrameOf(*it); ImVec2 l = LocalOf(f, w);
            if (std::fabs(l.x) <= f.hw && std::fabs(l.y) <= f.hh) return &*it;
        }
        return nullptr;
    }
    bool IsSel(int id) const { return std::find(sel_.begin(), sel_.end(), id) != sel_.end(); }
    void ClearSel() { sel_.clear(); selectedShape_ = -1; mode_ = Mode::None; }
    void SelectWithGroup(ProjectState& d, int id) {
        sel_.clear(); Shape* h = FindShape(d, id);
        if (h && h->group) { for (auto& e : d.shapes) if (e.group == h->group) sel_.push_back(e.id); }
        else sel_.push_back(id);
        selectedShape_ = id;
    }
    void PruneSelection(ProjectState& d) {
        sel_.erase(std::remove_if(sel_.begin(), sel_.end(), [&](int id) { return !FindShape(d, id); }), sel_.end());
        if (selectedShape_ > 0 && !IsSel(selectedShape_)) selectedShape_ = sel_.empty() ? -1 : sel_.back();
    }

public:
    // Élément prêt à poser, couleur principale = couleur de l'encre ; style par défaut du type.
    static Shape DefaultShape(int kind, const float* rgb) {
        Shape h; h.kind = kind; h.r = rgb[0]; h.g = rgb[1]; h.b = rgb[2];
        bool legacyFilled = true;
        switch ((ShapeKind)kind) {
            case ShapeKind::Rect: h.w = 180; h.h = 110; break;
            case ShapeKind::Ellipse: h.w = 160; h.h = 110; break;
            case ShapeKind::Arrow: h.w = 160; h.h = 0; h.stroke = 3; break;
            case ShapeKind::Note: h.w = 170; h.h = 150; h.text = "Idée à retenir"; legacyFilled = false; break;
            case ShapeKind::Title: h.text = "Titre de la séance"; break;
            case ShapeKind::LowerThird: h.w = 340; h.h = 66; h.text = "Valeur actuelle nette"; h.sub = "VAN = somme des flux actualisés - I0"; break;
            case ShapeKind::Bubble: h.w = 210; h.h = 84; h.text = "Attention au signe du BFR !"; break;
            case ShapeKind::TextBox: h.w = 280; h.h = 70; h.text = "Double-cliquez pour saisir du texte"; break;
            case ShapeKind::Triangle: case ShapeKind::Diamond: h.w = 140; h.h = 120; break;
            case ShapeKind::Hexagon: h.w = 160; h.h = 120; break;
            case ShapeKind::Star: h.w = 140; h.h = 135; break;
            case ShapeKind::BlockArrow: h.w = 180; h.h = 90; break;
            default: break;
        }
        ApplyDefaultStyle(h, legacyFilled);
        return h;
    }
    Shape* Selected(ProjectState& d) { return selectedShape_ > 0 ? FindShape(d, selectedShape_) : nullptr; }
    void Select(int id) { sel_ = {id}; selectedShape_ = id; selected_ = selectedEq_ = -1; }
    const std::vector<int>& SelectionIds() const { return sel_; }
    void StartPainter(const Shape& src) { painter_ = true; painterSrc_ = src; tool = Tool::Element; }
    bool PainterActive() const { return painter_; }
    // Supprime tous les éléments sélectionnés.
    bool DeleteSelection(ProjectState& d) {
        if (sel_.empty()) return false;
        d.shapes.erase(std::remove_if(d.shapes.begin(), d.shapes.end(), [&](const Shape& h) { return IsSel(h.id); }), d.shapes.end());
        ClearSel(); return true;
    }
    bool Group(ProjectState& d) {
        if (sel_.size() < 2) return false;
        int g = 1; for (auto& e : d.shapes) g = std::max(g, e.group + 1);
        for (int id : sel_) if (Shape* h = FindShape(d, id)) h->group = g;
        return true;
    }
    bool Ungroup(ProjectState& d) {
        bool any = false;
        for (int id : sel_) if (Shape* h = FindShape(d, id)) if (h->group) { h->group = 0; any = true; }
        return any;
    }
    // Reporte sur les autres éléments sélectionnés uniquement les propriétés modifiées sur l'élément principal.
    void PropagateStyle(ProjectState& d, const Shape& before, const Shape& after) {
        if (sel_.size() < 2) return;
        auto split = [](const std::string& st) {
            std::vector<std::string> kv; size_t fp = st.find(" font=");
            std::string head = st.substr(0, fp); size_t i = 0;
            while (i < head.size()) { size_t e = head.find(' ', i); if (e == std::string::npos) e = head.size(); kv.push_back(head.substr(i, e - i)); i = e + 1; }
            kv.push_back(fp == std::string::npos ? "" : st.substr(fp)); return kv;
        };
        auto A = split(ShapeStyleToString(before)), B = split(ShapeStyleToString(after));
        for (int id : sel_) {
            if (id == after.id) continue;
            Shape* o = FindShape(d, id); if (!o) continue;
            for (size_t k = 0; k < B.size() && k < A.size(); ++k) {
                if (A[k] == B[k] || B[k].rfind("rot=", 0) == 0 || B[k].rfind("grp=", 0) == 0) continue;
                ShapeStyleFromString(*o, k + 1 == B.size() ? B[k] : B[k]);
            }
            if (before.r != after.r || before.g != after.g || before.b != after.b || before.a != after.a) { o->r = after.r; o->g = after.g; o->b = after.b; o->a = after.a; }
            if (before.stroke != after.stroke) o->stroke = after.stroke;
        }
    }
    void EditText(int id) { editing_ = id; editFocus_ = true; }
    static int NextShapeId(const ProjectState& d) { int id = 1; for (auto& e : d.shapes) id = std::max(id, e.id + 1); return id; }
    // Duplique l'élément sélectionné (décalé), comme Ctrl+D dans PowerPoint.
    bool Duplicate(ProjectState& d) {
        if (sel_.empty()) return false;
        std::vector<int> fresh; int g0 = 1; for (auto& e : d.shapes) g0 = std::max(g0, e.group + 1);
        std::vector<std::pair<int, int>> gmap;
        std::vector<Shape> copies;
        for (auto& e : d.shapes) if (IsSel(e.id)) copies.push_back(e);
        for (auto& c : copies) {
            c.id = NextShapeId(d); c.x += 24; c.y += 24;
            if (c.group) { int ng = 0; for (auto& m : gmap) if (m.first == c.group) ng = m.second; if (!ng) { ng = g0++; gmap.push_back({c.group, ng}); } c.group = ng; }
            d.shapes.push_back(c); fresh.push_back(c.id);
        }
        sel_ = fresh; selectedShape_ = fresh.back(); return true;
    }
    // Ordre d'empilement : +1 premier plan, -1 arrière-plan (la sélection garde son ordre interne).
    bool Reorder(ProjectState& d, int dir) {
        if (sel_.empty()) return false;
        std::vector<Shape> a, b;
        for (auto& e : d.shapes) (IsSel(e.id) ? a : b).push_back(e);
        d.shapes = dir > 0 ? b : a; auto& rest = dir > 0 ? a : b;
        d.shapes.insert(d.shapes.end(), rest.begin(), rest.end());
        return true;
    }
private:
    int editing_ = -1; bool editFocus_ = false; std::string editBefore_;
    // Fenêtre flottante de saisie (double-clic), ancrée sous l'élément.
    void TextEditor(ProjectState& doc, WbOutcome& out) {
        if (editing_ <= 0) return;
        Shape* h = FindShape(doc, editing_);
        if (!h) { editing_ = -1; return; }
        ImVec4 r = Bounds(*h); ImVec2 at = ToScreen({r.x, r.w});
        ImGui::SetNextWindowPos({at.x, at.y + S(10)}, ImGuiCond_Always);
        ImGui::SetNextWindowSize({S(360), 0});
        bool open = true;
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, S(ImVec2(10, 8)));
        if (ImGui::Begin("Texte de l'élément##edit", &open, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove)) {
            if (editFocus_) { ImGui::SetKeyboardFocusHere(); editBefore_ = h->text + "\x1f" + h->sub; editFocus_ = false; }
            ImGui::InputTextMultiline("##txt", &h->text, ImVec2(-1, S(96)));
            if (h->kind == (int)ShapeKind::LowerThird) { ImGui::SetNextItemWidth(-1); ImGui::InputTextWithHint("##sub", "Sous-titre", &h->sub); }
            ImGui::TextDisabled("Une ligne commençant par « - » devient une puce.");
            ImGui::SameLine(ImGui::GetContentRegionMax().x - ButtonWidth("Terminer"));
            if (Button("Terminer", {0, 0}, true)) open = false;
        }
        ImGui::End();
        ImGui::PopStyleVar();
        if (!open || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
            if (h->text + "\x1f" + h->sub != editBefore_) { out.changed = true; out.label = "Texte d'un élément"; }
            editing_ = -1;
        }
    }
    static void DeleteNode(ProjectState& d, int id) {
        d.nodes.erase(std::remove_if(d.nodes.begin(), d.nodes.end(), [&](const Node& n) { return n.id == id; }), d.nodes.end());
        d.edges.erase(std::remove_if(d.edges.begin(), d.edges.end(), [&](const Edge& e) { return e.from == id || e.to == id; }), d.edges.end());
    }

    void DrawGrid(ImDrawList* dl, ImVec2 a, ImVec2 b, bool dark) const {
        float step = 32 * zoom_; if (step < 8) return;
        ImU32 col = dark ? IM_COL32(52, 55, 64, 255) : IM_COL32(226, 229, 236, 255);
        for (float x = a.x + std::fmod(pan_.x, step); x < b.x; x += step) dl->AddLine({x, a.y}, {x, b.y}, col);
        for (float y = a.y + std::fmod(pan_.y, step); y < b.y; y += step) dl->AddLine({a.x, y}, {b.x, y}, col);
    }

    void Interact(ProjectState& doc, bool hovered, const ImGuiIO& io, WbOutcome& out) {
        ImVec2 w = ToWorld(io.MousePos);
        bool clicked = hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left);
        bool down = ImGui::IsMouseDown(ImGuiMouseButton_Left);
        bool released = ImGui::IsMouseReleased(ImGuiMouseButton_Left);

        if (tool == Tool::Pen || tool == Tool::Highlighter) {
            if (clicked) {
                drawing_ = true; cur_ = Stroke{};
                bool hl = tool == Tool::Highlighter;
                cur_.highlighter = hl; cur_.layer = activeLayer;
                cur_.r = color[0]; cur_.g = color[1]; cur_.b = color[2]; cur_.a = hl ? 0.32f : opacity;
                cur_.width = hl ? brush * 3.2f : brush;
                cur_.pts.push_back({w.x, w.y, 1.0f});
            }
            if (drawing_ && down) {
                auto& l = cur_.pts.back();
                if (std::hypot(w.x - l.x, w.y - l.y) > 1.5f / zoom_) cur_.pts.push_back({w.x, w.y, 1.0f});
            }
            if (drawing_ && released) {
                drawing_ = false;
                if (!cur_.pts.empty()) {
                    if (cur_.pts.size() == 1) cur_.pts.push_back({cur_.pts[0].x + 0.1f, cur_.pts[0].y, 1.0f});
                    doc.strokes.push_back(std::move(cur_)); cur_ = Stroke{};
                    out.changed = true; out.label = tool == Tool::Pen ? "Tracé au stylo" : "Surlignage";
                }
            }
        } else if (tool == Tool::Eraser) {
            if (hovered && down) {
                float rad = brush * 2.5f / zoom_;
                size_t before = doc.strokes.size();
                doc.strokes.erase(std::remove_if(doc.strokes.begin(), doc.strokes.end(), [&](const Stroke& s) {
                    if (s.layer != activeLayer) return false;
                    for (auto& p : s.pts) if (std::hypot(p.x - w.x, p.y - w.y) < rad) return true;
                    return false; }), doc.strokes.end());
                if (doc.strokes.size() != before) erased_ = true;
            }
            if (released && erased_) { erased_ = false; out.changed = true; out.label = "Gomme"; }
        } else if (tool == Tool::Block) {
            if (clicked) {
                Node* hit = HitNode(doc, w);
                if (hit) { dragNode_ = selected_ = hit->id; }
                else {
                    int id = 1; for (auto& n : doc.nodes) id = std::max(id, n.id + 1);
                    Node n; n.id = id; n.x = w.x; n.y = w.y; n.title = "Bloc " + std::to_string(id); n.subtitle = "Variable / État";
                    n.r = color[0]; n.g = color[1]; n.b = color[2];
                    doc.nodes.push_back(n); selected_ = id; nodeCreated_ = true;
                }
            }
            if (dragNode_ > 0 && down) {
                if (Node* n = FindNode(doc, dragNode_)) {
                    if (io.MouseDelta.x != 0 || io.MouseDelta.y != 0) { n->x += io.MouseDelta.x / zoom_; n->y += io.MouseDelta.y / zoom_; nodeMoved_ = true; }
                }
            }
            if (released) {
                if (nodeCreated_) { out.changed = true; out.label = "Nouveau bloc"; }
                else if (nodeMoved_) { out.changed = true; out.label = "Déplacer un bloc"; }
                nodeCreated_ = nodeMoved_ = false; dragNode_ = -1;
            }
            if (selected_ > 0 && !io.WantTextInput && ImGui::IsKeyPressed(ImGuiKey_Delete)) { DeleteNode(doc, selected_); selected_ = -1; out.changed = true; out.label = "Supprimer un bloc"; }
        } else if (tool == Tool::Link) {
            if (clicked) {
                if (Node* n = HitNode(doc, w)) {
                    if (linkFrom_ < 0) linkFrom_ = n->id;
                    else if (linkFrom_ != n->id) { doc.edges.push_back({linkFrom_, n->id, "Flux"}); linkFrom_ = -1; out.changed = true; out.label = "Nouvelle liaison"; }
                } else linkFrom_ = -1;
            }
        }
        else if (tool == Tool::Element) {
            Shape* pr = Selected(doc);
            if (clicked) {
                mode_ = Mode::None;
                if (pr && !painter_) {
                    if (pr->kind == (int)ShapeKind::Arrow) {
                        ImVec2 p0 = ToScreen({pr->x, pr->y}), p1 = ToScreen({pr->x + pr->w, pr->y + pr->h});
                        if (std::hypot(io.MousePos.x - p0.x, io.MousePos.y - p0.y) < S(8)) { mode_ = Mode::ArrowEnd; handle_ = 0; }
                        else if (std::hypot(io.MousePos.x - p1.x, io.MousePos.y - p1.y) < S(8)) { mode_ = Mode::ArrowEnd; handle_ = 1; }
                    } else {
                        Frame f = FrameOf(*pr); ImVec2 rh = RotHandle(f);
                        if (std::hypot(io.MousePos.x - rh.x, io.MousePos.y - rh.y) < S(8)) mode_ = Mode::Rotate;
                        else if (pr->kind != (int)ShapeKind::Title)
                            for (int i = 0; i < 8; ++i) { ImVec2 hp = ToScreen(WorldOf(f, HandleLocal(i, f.hw, f.hh)));
                                if (std::fabs(io.MousePos.x - hp.x) < S(7) && std::fabs(io.MousePos.y - hp.y) < S(7)) { mode_ = Mode::Resize; handle_ = i; break; } }
                        start_ = f;
                    }
                    if (mode_ != Mode::None) dragShape_ = pr->id;
                }
                if (mode_ == Mode::None) {
                    if (Shape* hit = HitShape(doc, w)) {
                        if (painter_) { CopyStyle(*hit, painterSrc_); painter_ = false; Select(hit->id); out.changed = true; out.label = "Reproduire la mise en forme"; }
                        else if (io.KeyShift) {
                            if (IsSel(hit->id)) sel_.erase(std::remove(sel_.begin(), sel_.end(), hit->id), sel_.end());
                            else { if (hit->group) { for (auto& e : doc.shapes) if (e.group == hit->group && !IsSel(e.id)) sel_.push_back(e.id); } else sel_.push_back(hit->id); }
                            selectedShape_ = IsSel(hit->id) ? hit->id : (sel_.empty() ? -1 : sel_.back());
                        } else {
                            if (!IsSel(hit->id)) SelectWithGroup(doc, hit->id);
                            selectedShape_ = hit->id; mode_ = Mode::Move; dragShape_ = hit->id;
                        }
                    } else if (!io.KeyShift) {
                        painter_ = false; ClearSel(); creating_ = true; anchor_ = w;
                        newShape_ = DefaultShape(shapeKind, color); newShape_.x = w.x; newShape_.y = w.y;
                        if (shapeKind != (int)ShapeKind::Title) { newShape_.w = 0; newShape_.h = 0; }
                    }
                }
            }
            if (down && (io.MouseDelta.x != 0 || io.MouseDelta.y != 0)) {
                if (creating_ && newShape_.kind != (int)ShapeKind::Title) { newShape_.w = w.x - anchor_.x; newShape_.h = w.y - anchor_.y; }
                else if (mode_ == Mode::Move) {
                    for (int id : sel_) if (Shape* h = FindShape(doc, id)) { h->x += io.MouseDelta.x / zoom_; h->y += io.MouseDelta.y / zoom_; }
                    shapeMoved_ = true;
                } else if (Shape* h = dragShape_ > 0 ? FindShape(doc, dragShape_) : nullptr) {
                    if (mode_ == Mode::Rotate) {
                        float ang = std::atan2(w.y - start_.c.y, w.x - start_.c.x) * 180.0f / IM_PI + 90.0f;
                        if (io.KeyShift) ang = std::round(ang / 15.0f) * 15.0f;
                        while (ang > 180) ang -= 360; while (ang <= -180) ang += 360;
                        h->rot = std::fabs(ang) < 0.01f ? 0 : ang;
                    } else if (mode_ == Mode::Resize) {
                        const Frame& f = start_;
                        ImVec2 H = HandleLocal(handle_, f.hw, f.hh), A = HandleLocal((handle_ + 4) % 8, f.hw, f.hh), P = LocalOf(f, w);
                        float x0 = -f.hw, x1 = f.hw, y0 = -f.hh, y1 = f.hh;
                        if (H.x != 0) { x0 = std::min(A.x, P.x); x1 = std::max(A.x, P.x); if (x1 - x0 < 20) { if (P.x < A.x) x0 = x1 - 20; else x1 = x0 + 20; } }
                        if (H.y != 0) { y0 = std::min(A.y, P.y); y1 = std::max(A.y, P.y); if (y1 - y0 < 16) { if (P.y < A.y) y0 = y1 - 16; else y1 = y0 + 16; } }
                        ImVec2 wc = WorldOf(f, {(x0 + x1) * 0.5f, (y0 + y1) * 0.5f});
                        h->w = x1 - x0; h->h = y1 - y0; h->x = wc.x - h->w * 0.5f; h->y = wc.y - h->h * 0.5f;
                    } else if (mode_ == Mode::ArrowEnd) {
                        if (handle_ == 0) { ImVec2 e(h->x + h->w, h->y + h->h); h->x = w.x; h->y = w.y; h->w = e.x - w.x; h->h = e.y - w.y; }
                        else { h->w = w.x - h->x; h->h = w.y - h->y; }
                    }
                    shapeMoved_ = true;
                }
            }
            if (released) {
                if (creating_) {
                    creating_ = false;
                    Shape h = newShape_;
                    bool click = std::fabs(h.w) < 6 / zoom_ && std::fabs(h.h) < 6 / zoom_;
                    if (click) { Shape d = DefaultShape(h.kind, color); h.w = d.w; h.h = d.h; }
                    if (h.kind != (int)ShapeKind::Arrow) {
                        if (h.w < 0) { h.x += h.w; h.w = -h.w; }
                        if (h.h < 0) { h.y += h.h; h.h = -h.h; }
                        h.w = std::max(h.w, 24.0f); h.h = std::max(h.h, 18.0f);
                    }
                    h.id = NextShapeId(doc); doc.shapes.push_back(h); Select(h.id);
                    out.changed = true; out.label = std::string("Nouvel élément : ") + ShapeKindName(h.kind);
                } else if (shapeMoved_) {
                    out.changed = true;
                    out.label = mode_ == Mode::Rotate ? "Faire pivoter un élément" : mode_ == Mode::Resize || mode_ == Mode::ArrowEnd ? "Redimensionner un élément" : "Déplacer un élément";
                }
                shapeMoved_ = false; dragShape_ = -1; mode_ = Mode::None;
            }
            if (hovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) if (Shape* hit = HitShape(doc, w)) { Select(hit->id); EditText(hit->id); }
            if (!io.WantTextInput && editing_ <= 0) {
                if (ImGui::IsKeyPressed(ImGuiKey_Escape)) { painter_ = false; ClearSel(); }
                if (!sel_.empty()) {
                    if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_D)) { if (Duplicate(doc)) { out.changed = true; out.label = "Dupliquer"; } }
                    if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_G)) {
                        if (io.KeyShift) { if (Ungroup(doc)) { out.changed = true; out.label = "Dissocier"; } }
                        else if (Group(doc)) { out.changed = true; out.label = "Grouper"; }
                    }
                    if (ImGui::IsKeyPressed(ImGuiKey_Delete) || ImGui::IsKeyPressed(ImGuiKey_Backspace)) { if (DeleteSelection(doc)) { out.changed = true; out.label = "Supprimer"; } }
                    float step = io.KeyShift ? 10.0f : 1.0f; ImVec2 dv(0, 0);
                    if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow)) dv.x -= step; if (ImGui::IsKeyPressed(ImGuiKey_RightArrow)) dv.x += step;
                    if (ImGui::IsKeyPressed(ImGuiKey_UpArrow)) dv.y -= step; if (ImGui::IsKeyPressed(ImGuiKey_DownArrow)) dv.y += step;
                    if (dv.x != 0 || dv.y != 0) { for (int id : sel_) if (Shape* h = FindShape(doc, id)) { h->x += dv.x; h->y += dv.y; } out.changed = true; out.label = "Déplacer (clavier)"; }
                }
            }
        }
        else if (tool == Tool::Equation) {
            if (clicked) {
                Equation* hit = nullptr;
                for (auto it = doc.equations.rbegin(); it != doc.equations.rend(); ++it) {
                    const auto& b = Typeset(it->latex, 20.0f);
                    if (w.x >= it->x && w.x <= it->x + b.w + 16 && w.y >= it->y && w.y <= it->y + b.H() + 12) { hit = &*it; break; }
                }
                if (hit) dragEq_ = selectedEq_ = hit->id;
                else { AddEquation(doc, "x = \\frac{-b \\pm \\sqrt{b^2 - 4ac}}{2a}", w, false); dragEq_ = selectedEq_; eqCreated_ = true; }
            }
            if (dragEq_ > 0 && down) if (Equation* q = FindEq(doc, dragEq_)) if (io.MouseDelta.x != 0 || io.MouseDelta.y != 0) { q->x += io.MouseDelta.x / zoom_; q->y += io.MouseDelta.y / zoom_; eqMoved_ = true; }
            if (released) {
                if (eqCreated_) { out.changed = true; out.label = "Nouvelle équation"; } else if (eqMoved_) { out.changed = true; out.label = "Déplacer une équation"; }
                eqCreated_ = eqMoved_ = false; dragEq_ = -1;
            }
        }
        if (tool != Tool::Link) linkFrom_ = -1;
        if (tool != Tool::Element) { creating_ = false; ClearSel(); painter_ = false; }
    }

    // ---------------------------------------------------------------- éléments (cartons de montage)
    void DrawShape(ImDrawList* dl, const Shape& h) const {
        if (h.kind == (int)ShapeKind::Arrow) { shapes::Draw(dl, h, ToScreen({h.x, h.y}), ToScreen({h.x + h.w, h.y + h.h}), zoom_, boardDark_); return; }
        ImVec4 bw = Bounds(h);
        ImVec2 tl = ToScreen({bw.x, bw.y}), br = ToScreen({bw.z, bw.w});
        Shape t = h;
        if (boardDark_ && !h.text.empty() && shapes::Luma(h.tc) < 0.35f && h.fill == (int)FillType::None) t.tc[0] = t.tc[1] = t.tc[2] = 0.94f;   // texte sombre sur ardoise / nuit
        if (h.rot != 0) t.glass = false;               // le verre GPU suit un rectangle d'écran : désactivé une fois pivoté
        int v0 = dl->VtxBuffer.Size;
        shapes::Draw(dl, t, tl, br, zoom_, boardDark_);
        if (h.rot != 0) {                               // rotation de tous les sommets émis (forme, effets et texte)
            ImVec2 c((tl.x + br.x) * 0.5f, (tl.y + br.y) * 0.5f);
            float a = h.rot * IM_PI / 180.0f, cs = std::cos(a), sn = std::sin(a);
            for (int i = v0; i < dl->VtxBuffer.Size; ++i) {
                ImVec2& p = dl->VtxBuffer[i].pos; float dx = p.x - c.x, dy = p.y - c.y;
                p = {c.x + dx * cs - dy * sn, c.y + dx * sn + dy * cs};
            }
        }
    }

    void DrawSelection(ImDrawList* dl, ProjectState& doc) const {
        ImU32 acc = IM_COL32(10, 132, 255, 230), white = IM_COL32(255, 255, 255, 255);
        for (int id : sel_) {
            const Shape* h = nullptr; for (auto& e : doc.shapes) if (e.id == id) h = &e;
            if (!h) continue;
            bool primary = id == selectedShape_ && sel_.size() == 1;
            if (h->kind == (int)ShapeKind::Arrow) {
                for (ImVec2 p : {ToScreen({h->x, h->y}), ToScreen({h->x + h->w, h->y + h->h})}) { dl->AddCircleFilled(p, S(5.5f), white); dl->AddCircle(p, S(5.5f), acc, 0, S(1.5f)); }
                continue;
            }
            Frame f = FrameOf(*h);
            float pad = S(4) / zoom_;
            ImVec2 q[4]; for (int i = 0; i < 4; ++i) q[i] = ToScreen(WorldOf(f, {(i == 1 || i == 2 ? 1 : -1) * (f.hw + pad), (i >= 2 ? 1 : -1) * (f.hh + pad)}));
            ImU32 lc = h->group ? IM_COL32(175, 82, 222, 230) : acc;
            dl->AddPolyline(q, 4, lc, ImDrawFlags_Closed, S(1.2f));
            if (!primary) continue;
            ImVec2 rh = RotHandle(f), top = ToScreen(WorldOf(f, {0, -f.hh - pad}));
            dl->AddLine(top, rh, acc, S(1.2f));
            dl->AddCircleFilled(rh, S(6), white); dl->AddCircle(rh, S(6), acc, 0, S(1.5f));
            dl->AddCircle(rh, S(2.6f), acc, 0, S(1.2f));
            if (h->kind != (int)ShapeKind::Title)
                for (int i = 0; i < 8; ++i) {
                    ImVec2 p = ToScreen(WorldOf(f, HandleLocal(i, f.hw, f.hh)));
                    dl->AddRectFilled({p.x - S(4), p.y - S(4)}, {p.x + S(4), p.y + S(4)}, white, S(1.5f));
                    dl->AddRect({p.x - S(4), p.y - S(4)}, {p.x + S(4), p.y + S(4)}, acc, S(1.5f), 0, S(1.3f));
                }
        }
    }

    // Mini-barre de mise en forme (comme PowerPoint) flottant au-dessus de la sélection, en verre liquide.
    void MiniBar(ProjectState& doc, WbOutcome& out) {
        Shape* h = Selected(doc);
        if (!h || tool != Tool::Element || creating_ || mode_ != Mode::None || editing_ > 0 || painter_) return;
        namespace rb = ribbon;
        float fh = ImGui::GetFrameHeight(), sp = S(3), padX = S(10), padY = S(6);
        bool line = h->kind == (int)ShapeKind::Arrow;
        int squares = line ? 2 : 6, colors = line ? 1 : 3;
        float W = squares * fh + colors * (fh + S(10)) + (squares + colors + 1) * sp + S(16) + padX * 2, H = fh + padY * 2;
        ImVec2 mn(1e9f, 1e9f), mx(-1e9f, -1e9f);
        if (line) { for (ImVec2 p : {ToScreen({h->x, h->y}), ToScreen({h->x + h->w, h->y + h->h})}) { mn = ImMin(mn, p); mx = ImMax(mx, p); } }
        else { Frame f = FrameOf(*h); for (int i = 0; i < 4; ++i) { ImVec2 p = ToScreen(WorldOf(f, {(i & 1 ? 1 : -1) * f.hw, (i & 2 ? 1 : -1) * f.hh})); mn = ImMin(mn, p); mx = ImMax(mx, p); } mn.y -= 26; }
        ImVec2 a((mn.x + mx.x - W) * 0.5f, mn.y - H - S(14));
        if (a.y < origin_.y + topInset + S(6)) a.y = mx.y + S(16);
        a.x = std::clamp(a.x, origin_.x + S(54), std::max(origin_.x + S(54), origin_.x + canvasW_ - W - S(8)));
        a.y = std::clamp(a.y, origin_.y + topInset + S(6), std::max(origin_.y + topInset + S(6), origin_.y + canvasH_ - H - S(6)));
        ImVec2 b(a.x + W, a.y + H);
        ImDrawList* dl = ImGui::GetWindowDrawList();
        fx::LiquidPanel(dl, a, b, H * 0.5f, dark_, 1.0f);
        Shape before = *h;
        std::string label;
        ImGui::PushID("minibar");
        ImGui::SetCursorScreenPos({a.x + padX, a.y + padY});
        auto txt = [&](const char* id, const char* t, const char* tip) {
            return rb::IconButton(id, false, [&](ImDrawList* d, ImVec2 p, ImVec2 q, ImU32 c) {
                ImVec2 ts = ImGui::CalcTextSize(t); d->AddText({(p.x + q.x - ts.x) * 0.5f, (p.y + q.y - ts.y) * 0.5f}, c, t); }, tip);
        };
        if (!line) {
            if (txt("##am", "A-", "Réduire le texte")) { h->fontSize = std::max(6.0f, std::round(h->fontSize / 1.15f)); label = "Réduire le texte"; }
            ImGui::SameLine(0, sp); if (txt("##ap", "A+", "Agrandir le texte")) { h->fontSize = std::min(160.0f, std::round(h->fontSize * 1.15f)); label = "Agrandir le texte"; }
            ImGui::SameLine(0, sp); if (rb::TextToggle("G", &h->bold, "Gras")) label = "Gras";
            ImGui::SameLine(0, sp); if (rb::TextToggle("S", &h->underline, "Souligné", nullptr, true)) label = "Souligné";
            ImGui::SameLine(0, S(8));
            float c1[4] = {h->r, h->g, h->b, h->a};
            if (rb::ColorButton("mf", c1, "■", "Remplissage")) { h->r = c1[0]; h->g = c1[1]; h->b = c1[2]; h->a = c1[3]; if (h->fill == (int)FillType::None) h->fill = (int)FillType::Solid; label = "Couleur de remplissage"; }
            ImGui::SameLine(0, sp);
        }
        if (rb::ColorButton("ml", h->lc, "✎", "Contour")) { h->outline = true; label = "Couleur du contour"; }
        if (!line) { ImGui::SameLine(0, sp); if (rb::ColorButton("mt", h->tc, "A", "Couleur du texte")) label = "Couleur du texte"; }
        ImGui::SameLine(0, S(8));
        if (txt("##dup", "⊕", "Dupliquer (Ctrl+D)")) { if (Duplicate(doc)) { out.changed = true; out.label = "Dupliquer"; } ImGui::PopID(); return; }
        ImGui::SameLine(0, sp);
        if (txt("##del", "✕", "Supprimer (Suppr)")) { if (DeleteSelection(doc)) { out.changed = true; out.label = "Supprimer"; } ImGui::PopID(); return; }
        ImGui::PopID();
        if (!label.empty()) { PropagateStyle(doc, before, *h); out.changed = true; out.label = label; }
    }

    void DrawStroke(ImDrawList* dl, const ProjectState& doc, const Stroke& s) const {
        if (s.pts.size() < 2) return;
        if (s.layer < 0 || s.layer >= (int)doc.layers.size() || !doc.layers[s.layer].visible) { if (&s != &cur_) return; }
        float lo = (s.layer >= 0 && s.layer < (int)doc.layers.size() && &s != &cur_) ? doc.layers[s.layer].opacity : 1.0f;
        ImU32 col = ImGui::ColorConvertFloat4ToU32({s.r, s.g, s.b, s.a * lo});
        std::vector<ImVec2> poly; poly.reserve(s.pts.size() * 4);
        auto P = [&](size_t i) { return ImVec2(s.pts[i].x, s.pts[i].y); };
        for (size_t i = 0; i + 1 < s.pts.size(); ++i) {
            ImVec2 p0 = P(i ? i - 1 : 0), p1 = P(i), p2 = P(i + 1), p3 = P(i + 2 < s.pts.size() ? i + 2 : i + 1);
            for (int k = 0; k < 4; ++k) {                       // spline de Catmull-Rom
                float t = k / 4.0f, t2 = t * t, t3 = t2 * t;
                ImVec2 q(0.5f * (2 * p1.x + (-p0.x + p2.x) * t + (2 * p0.x - 5 * p1.x + 4 * p2.x - p3.x) * t2 + (-p0.x + 3 * p1.x - 3 * p2.x + p3.x) * t3),
                         0.5f * (2 * p1.y + (-p0.y + p2.y) * t + (2 * p0.y - 5 * p1.y + 4 * p2.y - p3.y) * t2 + (-p0.y + 3 * p1.y - 3 * p2.y + p3.y) * t3));
                poly.push_back(ToScreen(q));
            }
        }
        poly.push_back(ToScreen(P(s.pts.size() - 1)));
        dl->AddPolyline(poly.data(), (int)poly.size(), col, ImDrawFlags_None, std::max(1.0f, s.width * zoom_));
    }

    void DrawEquations(ImDrawList* dl, const ProjectState& d, bool dark) const {
        for (auto& q : d.equations) {
            const auto& b = Typeset(q.latex, 20.0f * zoom_);
            ImVec2 tl = ToScreen({q.x, q.y});
            ImVec2 br(tl.x + (float)b.w + 16 * zoom_, tl.y + (float)b.H() + 12 * zoom_);
            if (q.card) {
                dl->AddRectFilled(tl, br, dark ? IM_COL32(44, 46, 54, 235) : IM_COL32(255, 255, 255, 238), 7 * zoom_);
                dl->AddRect(tl, br, ImGui::ColorConvertFloat4ToU32({q.r, q.g, q.b, 1}), 7 * zoom_, 0, q.id == selectedEq_ ? 3.0f : 1.5f);
            }
            DrawBox(dl, b, ImVec2(tl.x + 8 * zoom_, tl.y + 6 * zoom_), dark ? IM_COL32(235, 238, 245, 255) : IM_COL32(24, 26, 32, 255));
        }
    }

    void DrawDiagram(ImDrawList* dl, const ProjectState& d, bool dark) const {
        auto find = [&](int id) -> const Node* { for (auto& n : d.nodes) if (n.id == id) return &n; return nullptr; };
        for (auto& e : d.edges) {
            auto *a = find(e.from), *b = find(e.to); if (!a || !b) continue;
            ImVec2 p1 = ToScreen({a->x + a->w, a->y + a->h / 2}), p4 = ToScreen({b->x, b->y + b->h / 2});
            dl->AddBezierCubic(p1, {p1.x + 50 * zoom_, p1.y}, {p4.x - 50 * zoom_, p4.y}, p4, IM_COL32(90, 100, 120, 220), 2.2f * zoom_);
            dl->AddTriangleFilled(p4, {p4.x - 11 * zoom_, p4.y - 5.5f * zoom_}, {p4.x - 11 * zoom_, p4.y + 5.5f * zoom_}, IM_COL32(90, 100, 120, 235));
            if (!e.label.empty() && std::fabs(p4.x - p1.x) > ImGui::CalcTextSize(e.label.c_str()).x + 16) { ImVec2 ts = ImGui::CalcTextSize(e.label.c_str()); ImVec2 m((p1.x + p4.x) / 2 - ts.x / 2, (p1.y + p4.y) / 2 - ts.y - 4 * zoom_); dl->AddText(m, IM_COL32(110, 118, 135, 255), e.label.c_str()); }
        }
        for (auto& n : d.nodes) {
            ImVec2 tl = ToScreen({n.x, n.y}), br = ToScreen({n.x + n.w, n.y + n.h});
            dl->AddRectFilled(tl, br, dark ? IM_COL32(48, 50, 58, 245) : IM_COL32(255, 255, 255, 245), 8 * zoom_);
            bool sel = n.id == selected_ || n.id == linkFrom_;
            dl->AddRect(tl, br, ImGui::ColorConvertFloat4ToU32({n.r, n.g, n.b, 1}), 8 * zoom_, 0, sel ? 3.5f : 2.0f);
            ImU32 t1 = dark ? IM_COL32(235, 238, 245, 255) : IM_COL32(25, 28, 35, 255), t2 = IM_COL32(125, 133, 150, 255);
            dl->AddText({tl.x + 10 * zoom_, tl.y + 10 * zoom_}, t1, n.title.c_str());
            dl->AddText({tl.x + 10 * zoom_, tl.y + 34 * zoom_}, t2, n.subtitle.c_str());
        }
    }
};

} // namespace cl::ui

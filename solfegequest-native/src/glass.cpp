// Thème « verre liquide » de la 1.6 HTML (classe .glass) adapté à Dear ImGui :
//  - arrière-plan de l'écran : dégradé à 160° (--bg0 → --bg1 → --bg2) et halos colorés qui dérivent lentement
//    (le flou d'arrière-plan du HTML est simulé : ce qui passe derrière le verre est déjà doux) ;
//  - panneaux translucides (--glass), liseré clair (--stroke), reflet intérieur en haut (--hi),
//    ombre intérieure en bas (--lo) et reflet diagonal à 155° (.glass:before).
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

#include "../third_party/imgui/imgui_internal.h"
#include "theme.hpp"

namespace sq {

namespace {
struct Palette { ImU32 bg0, bg1, bg2, blobA, blobB, blobC, glass; };
// couleurs de 00-base.css (#app[data-mode=…]) ; l'Éducation garde un fond sombre (thème natif sombre)
Palette palette(int mode) {
    switch (mode) {
        // accueil : verre fumé chaud (taupe, brun, ambre)
        case 0: return {col::rgb(20, 18, 17), col::rgb(46, 40, 37), col::rgb(74, 64, 58), col::rgb(214, 160, 96), col::rgb(150, 110, 84), col::rgb(110, 96, 120), col::rgb(52, 46, 42, 150)};
        // éducation : verre fumé neutre (graphite), sans teinte verte
        case 1: return {col::rgb(14, 14, 15), col::rgb(34, 33, 34), col::rgb(60, 58, 58), col::rgb(190, 176, 160), col::rgb(110, 110, 122), col::rgb(150, 132, 112), col::rgb(36, 35, 35, 150)};
        case 2: return {col::rgb(5, 5, 6), col::rgb(18, 18, 20), col::rgb(42, 42, 46), col::rgb(120, 120, 130), col::rgb(60, 90, 140), col::rgb(90, 90, 100), col::rgb(30, 30, 33, 160)};
        default: return {col::rgb(5, 4, 5), col::rgb(18, 16, 18), col::rgb(44, 14, 22), col::rgb(184, 40, 63), col::rgb(120, 30, 60), col::rgb(230, 227, 229), col::rgb(24, 21, 23, 168)};
    }
}
int gMode = 0;
}  // namespace

bool glassEnabled() {
    static int on = -1;
    if (on < 0) {
        const char* e = std::getenv("SQ_FLAT");
        on = !(e && *e && std::strcmp(e, "0") != 0);
    }
    return on != 0;
}

ImU32 glassFill() { return palette(gMode).glass; }

void glassBackdrop(int mode) {
    gMode = mode;
    if (!glassEnabled()) return;
    const Palette p = palette(mode);
    ImGuiViewport* vp = ImGui::GetMainViewport();
    ImDrawList* dl = ImGui::GetBackgroundDrawList(vp);
    ImVec2 a = vp->Pos, b(vp->Pos.x + vp->Size.x, vp->Pos.y + vp->Size.y);
    // dégradé à 160° : de haut-gauche vers bas-droite, en deux segments (bg0 → bg1 à 55 % → bg2)
    const float ang = 160.f * 3.14159265f / 180.f;
    ImVec2 dir(std::sin(ang), -std::cos(ang));   // 160° CSS : vers le bas, légèrement à droite
    ImVec2 c((a.x + b.x) / 2, (a.y + b.y) / 2);
    float half = std::fabs(dir.x) * vp->Size.x / 2 + std::fabs(dir.y) * vp->Size.y / 2;
    ImVec2 p0(c.x - dir.x * half, c.y - dir.y * half), p1(c.x + dir.x * half, c.y + dir.y * half);
    ImVec2 pm(p0.x + (p1.x - p0.x) * 0.55f, p0.y + (p1.y - p0.y) * 0.55f);
    int v0 = dl->VtxBuffer.Size;
    dl->AddRectFilled(a, b, p.bg0);
    ImGui::ShadeVertsLinearColorGradientKeepAlpha(dl, v0, dl->VtxBuffer.Size, p0, pm, p.bg0, p.bg1);
    // second segment : recouvrement depuis 55 % (transparent → bg2)
    int v1 = dl->VtxBuffer.Size;
    dl->AddRectFilled(a, b, p.bg2);
    for (int i = v1; i < dl->VtxBuffer.Size; ++i) {
        ImDrawVert& v = dl->VtxBuffer[i];
        float t = ((v.pos.x - pm.x) * (p1.x - pm.x) + (v.pos.y - pm.y) * (p1.y - pm.y)) /
                  std::max(1.f, (p1.x - pm.x) * (p1.x - pm.x) + (p1.y - pm.y) * (p1.y - pm.y));
        t = std::clamp(t, 0.f, 1.f);
        v.col = (v.col & 0x00FFFFFF) | (ImU32(255 * t) << 24);
    }
    // halos qui dérivent (animation « drift » de 38 s)
    const double tm = ImGui::GetTime();
    struct Blob { float x, y, r; ImU32 c; float ph; };
    const float W = vp->Size.x, H = vp->Size.y, R = std::max(W, H);
    const Blob blobs[] = {{0.18f, 0.22f, 0.42f, p.blobA, 0.f}, {0.82f, 0.30f, 0.36f, p.blobB, 1.7f}, {0.55f, 0.88f, 0.48f, p.blobC, 3.1f}};
    for (const Blob& bl : blobs) {
        float k = float(std::sin(tm * 2 * 3.14159265 / 38.0 + bl.ph));
        ImVec2 ctr(a.x + bl.x * W - 26 * k * theme().scale, a.y + bl.y * H + 14 * k * theme().scale);
        const int steps = 22;
        for (int i = steps; i >= 1; --i) {
            float f = float(i) / steps;
            float alpha = 0.055f * (1 - f) * (1 - f) + 0.004f;
            dl->AddCircleFilled(ctr, bl.r * R * f * 0.6f, (bl.c & 0x00FFFFFF) | (ImU32(255 * alpha) << 24), 48);
        }
    }
    // vignette (.bgs:after) : assombrit légèrement les bords
    const ImU32 clear = IM_COL32(0, 0, 0, 0), dark = IM_COL32(0, 0, 0, 46);
    dl->AddRectFilledMultiColor(ImVec2(a.x, b.y - H * 0.3f), b, clear, clear, dark, dark);
}

// Décor de verre d'un rectangle (panneau, carte) : reflet diagonal, reflet haut, ombre basse, liseré.
void glassSheen(ImDrawList* dl, ImVec2 a, ImVec2 b, float rounding) {
    const float s = theme().scale;
    // .glass:before : linear-gradient(155deg, #ffffff52, transparent 34% 66%, #ffffff1a), soft-light → atténué
    int v0 = dl->VtxBuffer.Size;
    dl->AddRectFilled(a, b, IM_COL32(255, 255, 255, 255), rounding);
    const float ang = 155.f * 3.14159265f / 180.f;
    ImVec2 dir(std::sin(ang), -std::cos(ang));
    ImVec2 c((a.x + b.x) / 2, (a.y + b.y) / 2);
    float half = std::fabs(dir.x) * (b.x - a.x) / 2 + std::fabs(dir.y) * (b.y - a.y) / 2;
    for (int i = v0; i < dl->VtxBuffer.Size; ++i) {
        ImDrawVert& v = dl->VtxBuffer[i];
        float t = ((v.pos.x - c.x) * dir.x + (v.pos.y - c.y) * dir.y) / std::max(1.f, 2 * half) + 0.5f;
        float al = t < 0.34f ? 0.11f * (1 - t / 0.34f) : t > 0.66f ? 0.035f * (t - 0.66f) / 0.34f : 0.f;
        v.col = (v.col & 0x00FFFFFF) | (ImU32(255 * al) << 24);
    }
    // inset 0 1px 0 var(--hi) / inset 0 -1px 0 var(--lo)
    float r = std::min(rounding, (b.y - a.y) / 2);
    dl->AddLine(ImVec2(a.x + r, a.y + 1), ImVec2(b.x - r, a.y + 1), IM_COL32(255, 255, 255, 60), 1.f);
    dl->AddLine(ImVec2(a.x + r, b.y - 1), ImVec2(b.x - r, b.y - 1), IM_COL32(0, 0, 0, 90), 1.f);
    // inset 0 0 22px -6px #ffffff1f : léger halo intérieur
    for (int i = 1; i <= 3; ++i)
        dl->AddRect(ImVec2(a.x + i * s, a.y + i * s), ImVec2(b.x - i * s, b.y - i * s), IM_COL32(255, 255, 255, 6), std::max(0.f, rounding - i * s), 0, 1.f);
    dl->AddRect(ImVec2(a.x + 0.5f, a.y + 0.5f), ImVec2(b.x - 0.5f, b.y - 0.5f), IM_COL32(255, 255, 255, 40), rounding, 0, 1.f);
}

// Tuile en verre transparent (accueil, éducation) : ombre douce, voile clair dégradé, reflet diagonal, sans liseré.
void glassTile(ImDrawList* dl, ImVec2 a, ImVec2 b, float hv, float rounding) {
    const float s = theme().scale;
    const float r = rounding < 0 ? 10 * s : rounding;
    a = ImVec2(std::round(a.x), std::round(a.y));
    b = ImVec2(std::round(b.x), std::round(b.y));
    for (int k = 1; k <= 4; ++k)
        dl->AddRectFilled(ImVec2(a.x + 2 * s, a.y + float(k) * 2.5f * s), ImVec2(b.x - 2 * s, b.y + float(k) * 2.5f * s), IM_COL32(0, 0, 0, 11), r);
    // voile : plus clair en haut (dégradé vertical par bandes jointives)
    const int n = 12;
    for (int i = 0; i < n; ++i) {
        float y0 = std::round(a.y + (b.y - a.y) * float(i) / n), y1 = std::round(a.y + (b.y - a.y) * float(i + 1) / n);
        if (y1 <= y0) continue;
        int al = int(20 + 14 * hv - 10 * float(i) / n);
        ImDrawFlags f = i == 0 ? ImDrawFlags_RoundCornersTop : i == n - 1 ? ImDrawFlags_RoundCornersBottom : ImDrawFlags_RoundCornersNone;
        dl->AddRectFilled(ImVec2(a.x, y0), ImVec2(b.x, y1), IM_COL32(255, 250, 244, al), (i == 0 || i == n - 1) ? std::min(r, y1 - y0) : 0.f, f);
    }
    dl->AddRectFilled(a, b, IM_COL32(12, 11, 10, 30), r);
    // reflet diagonal
    int v0 = dl->VtxBuffer.Size;
    dl->AddRectFilled(a, b, IM_COL32_WHITE, r);
    const ImVec2 c((a.x + b.x) / 2, (a.y + b.y) / 2), dir(0.42f, 0.906f);
    const float half = dir.x * (b.x - a.x) / 2 + dir.y * (b.y - a.y) / 2;
    for (int i = v0; i < dl->VtxBuffer.Size; ++i) {
        ImDrawVert& v = dl->VtxBuffer[i];
        float t = ((v.pos.x - c.x) * dir.x + (v.pos.y - c.y) * dir.y) / std::max(1.f, 2 * half) + 0.5f;
        float al = t < 0.4f ? 0.07f * (1 - t / 0.4f) : 0.f;
        v.col = (v.col & 0x00FFFFFF) | (ImU32(255 * al) << 24);
    }
}

// Appelé juste avant ImGui::Render : pose le verre sur chaque fenêtre visible (panneaux, popups, fenêtres flottantes).
void glassDecorate() {
    if (!glassEnabled()) return;
    ImGuiContext& g = *ImGui::GetCurrentContext();
    for (ImGuiWindow* w : g.Windows) {
        if (!w->WasActive || w->Hidden || w->SkipItems) continue;
        if (w->Flags & ImGuiWindowFlags_ChildWindow) continue;
        if (w->Flags & ImGuiWindowFlags_NoBackground) continue;
        if (w->Name[0] == '#' && w->Name[1] == '#' && (std::strcmp(w->Name, "##comp") == 0 || std::strcmp(w->Name, "##studio") == 0 ||
                                                       std::strcmp(w->Name, "##edu") == 0 || std::strcmp(w->Name, "##home") == 0))
            continue;
        ImDrawList* dl = w->DrawList;
        dl->PushClipRect(w->Pos, ImVec2(w->Pos.x + w->Size.x, w->Pos.y + w->Size.y), false);
        glassSheen(dl, w->Pos, ImVec2(w->Pos.x + w->Size.x, w->Pos.y + w->Size.y), w->WindowRounding);
        dl->PopClipRect();
    }
}

}  // namespace sq

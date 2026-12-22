#include "inst_art.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

#include <vector>

#include "../third_party/imgui/imgui_internal.h"
#include "../third_party/miniz/miniz.h"
#include "assets.hpp"
#include "catalog.hpp"
#include "skeuo.hpp"

namespace sq::art {

namespace {

constexpr float kPi = 3.14159265f;

ImU32 rgb(int r, int g, int b, int a = 255) { return IM_COL32(r, g, b, a); }

ImU32 mix(ImU32 x, ImU32 y, float t) {
    ImVec4 a = ImGui::ColorConvertU32ToFloat4(x), b = ImGui::ColorConvertU32ToFloat4(y);
    return ImGui::ColorConvertFloat4ToU32(ImVec4(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t));
}

// Crayon : coordonnées normalisées (0..1 dans le carré), rotation optionnelle autour du centre
struct Pen {
    ImDrawList* dl;
    ImVec2 a;
    float S;
    float ca = 1, sa = 0;
    void rotate(float deg) { ca = std::cos(deg * kPi / 180); sa = std::sin(deg * kPi / 180); }
    ImVec2 P(float x, float y) const {
        float dx = x - 0.5f, dy = y - 0.5f;
        return ImVec2(a.x + (0.5f + dx * ca - dy * sa) * S, a.y + (0.5f + dx * sa + dy * ca) * S);
    }
    float L(float v) const { return v * S; }
    // dégradé linéaire sur les sommets ajoutés depuis v0 (entre deux points normalisés)
    void shade(int v0, ImVec2 p0, ImVec2 p1, ImU32 c0, ImU32 c1) const {
        ImGui::ShadeVertsLinearColorGradientKeepAlpha(dl, v0, dl->VtxBuffer.Size, P(p0.x, p0.y), P(p1.x, p1.y), c0, c1);
    }
    // alpha dégressif (de p0 à p1) sur les sommets depuis v0
    void fade(int v0, ImVec2 p0, ImVec2 p1, float a0, float a1) const {
        ImVec2 q0 = P(p0.x, p0.y), q1 = P(p1.x, p1.y);
        ImVec2 d(q1.x - q0.x, q1.y - q0.y);
        float dd = std::max(1e-3f, d.x * d.x + d.y * d.y);
        for (int i = v0; i < dl->VtxBuffer.Size; ++i) {
            ImDrawVert& v = dl->VtxBuffer[i];
            float t = std::clamp(((v.pos.x - q0.x) * d.x + (v.pos.y - q0.y) * d.y) / dd, 0.f, 1.f);
            float al = (a0 + (a1 - a0) * t) * float((v.col >> 24) & 0xFF) / 255.f;
            v.col = (v.col & 0x00FFFFFF) | (ImU32(std::clamp(al, 0.f, 255.f)) << 24);
        }
    }
    // quadrilatère (convexe) en dégradé vertical local (haut c0 → bas c1)
    void quad(ImVec2 p0, ImVec2 p1, ImVec2 p2, ImVec2 p3, ImU32 c0, ImU32 c1, ImVec2 g0 = ImVec2(-1, -1), ImVec2 g1 = ImVec2(-1, -1)) const {
        int v0 = dl->VtxBuffer.Size;
        ImVec2 pts[4] = {P(p0.x, p0.y), P(p1.x, p1.y), P(p2.x, p2.y), P(p3.x, p3.y)};
        dl->AddConvexPolyFilled(pts, 4, IM_COL32_WHITE);
        if (g0.x < 0) { g0 = ImVec2((p0.x + p1.x) / 2, std::min(p0.y, p1.y)); g1 = ImVec2(g0.x, std::max(p2.y, p3.y)); }
        shade(v0, g0, g1, c0, c1);
    }
    // rectangle arrondi (non tourné si sa == 0 ; sinon quadrilatère)
    void rect(float x0, float y0, float x1, float y1, ImU32 c0, ImU32 c1, float r = 0, ImDrawFlags f = 0) const {
        if (sa != 0) { quad(ImVec2(x0, y0), ImVec2(x1, y0), ImVec2(x1, y1), ImVec2(x0, y1), c0, c1); return; }
        int v0 = dl->VtxBuffer.Size;
        dl->AddRectFilled(P(x0, y0), P(x1, y1), IM_COL32_WHITE, L(r), f);
        shade(v0, ImVec2(x0, y0), ImVec2(x0, y1), c0, c1);
    }
    void circle(float x, float y, float r, ImU32 c0, ImU32 c1, int seg = 0) const {   // dégradé haut → bas
        int v0 = dl->VtxBuffer.Size;
        dl->AddCircleFilled(P(x, y), L(r), IM_COL32_WHITE, seg);
        shade(v0, ImVec2(x, y - r), ImVec2(x, y + r), c0, c1);
    }
    void ellipse(float x, float y, float rx, float ry, ImU32 c0, ImU32 c1) const {
        int v0 = dl->VtxBuffer.Size;
        dl->AddEllipseFilled(P(x, y), ImVec2(L(rx), L(ry)), IM_COL32_WHITE, std::atan2(sa, ca));
        shade(v0, ImVec2(x, y - ry), ImVec2(x, y + ry), c0, c1);
    }
    void ring(float x, float y, float r, ImU32 c, float w) const { dl->AddCircle(P(x, y), L(r), c, 0, std::max(0.8f, L(w))); }
    void line(float x0, float y0, float x1, float y1, ImU32 c, float w) const { dl->AddLine(P(x0, y0), P(x1, y1), c, std::max(0.6f, L(w))); }
    void bez(ImVec2 p0, ImVec2 p1, ImVec2 p2, ImVec2 p3, ImU32 c, float w) const {
        dl->AddBezierCubic(P(p0.x, p0.y), P(p1.x, p1.y), P(p2.x, p2.y), P(p3.x, p3.y), c, std::max(0.8f, L(w)), 24);
    }
    // ombre portée douce sous un objet (ellipse aplatie)
    void floorShadow(float x, float y, float rx, float ry) const {
        for (int i = 4; i >= 1; --i) dl->AddEllipseFilled(P(x, y), ImVec2(L(rx * (0.7f + 0.1f * i)), L(ry * (0.7f + 0.1f * i))), IM_COL32(0, 0, 0, 30));
    }
};

// ---- matières
const ImU32 kLacq0 = rgb(58, 58, 64), kLacq1 = rgb(8, 8, 10);              // laque noire
const ImU32 kIvory0 = rgb(255, 255, 252), kIvory1 = rgb(206, 204, 198);    // touches blanches
const ImU32 kEbony0 = rgb(70, 70, 76), kEbony1 = rgb(6, 6, 8);             // touches noires
const ImU32 kWood0 = rgb(214, 140, 70), kWood1 = rgb(120, 58, 20);         // bois verni
const ImU32 kChrome0 = rgb(250, 250, 252), kChrome1 = rgb(120, 122, 130);  // chrome
const ImU32 kGold0 = rgb(255, 224, 140), kGold1 = rgb(170, 110, 30);       // laiton

// Clavier : n touches blanches dans le rectangle, touches noires par-dessus (motif de l'octave)
void keyboard(const Pen& p, float x0, float y0, float x1, float y1, int n, int startStep = 0) {
    float w = (x1 - x0) / n;
    p.rect(x0 - 0.008f, y0 - 0.008f, x1 + 0.008f, y1 + 0.01f, rgb(10, 10, 12), rgb(10, 10, 12), 0.02f);
    for (int i = 0; i < n; ++i) {
        float a = x0 + i * w + 0.0035f, b = x0 + (i + 1) * w - 0.0035f;
        p.rect(a, y0, b, y1, kIvory0, kIvory1, 0.012f, ImDrawFlags_RoundCornersBottom);
        p.line(a + 0.004f, y1 - 0.012f, b - 0.004f, y1 - 0.012f, IM_COL32(255, 255, 255, 200), 0.006f);   // nez de touche
    }
    static const bool hasBlack[7] = {true, true, false, true, true, true, false};   // après Do, Ré, Fa, Sol, La
    for (int i = 0; i < n - 1; ++i) {
        if (!hasBlack[(i + startStep) % 7]) continue;
        float cx = x0 + (i + 1) * w, bw = w * 0.58f;
        p.rect(cx - bw / 2, y0, cx + bw / 2, y0 + (y1 - y0) * 0.6f, kEbony0, kEbony1, 0.008f, ImDrawFlags_RoundCornersBottom);
        p.line(cx - bw / 2 + 0.006f, y0 + 0.01f, cx - bw / 2 + 0.006f, y0 + (y1 - y0) * 0.52f, IM_COL32(255, 255, 255, 40), 0.006f);
    }
    // ombre sous la joue du clavier
    p.rect(x0, y0, x1, y0 + 0.02f, IM_COL32(0, 0, 0, 120), IM_COL32(0, 0, 0, 0));
}

void knob(const Pen& p, float x, float y, float r) {
    p.circle(x, y + r * 0.15f, r * 1.05f, IM_COL32(0, 0, 0, 120), IM_COL32(0, 0, 0, 0));
    p.circle(x, y, r, rgb(235, 235, 240), rgb(120, 120, 128));
    p.circle(x, y, r * 0.78f, rgb(150, 150, 158), rgb(230, 230, 236));
    p.line(x, y - r * 0.7f, x, y - r * 0.2f, rgb(30, 30, 34), r * 0.22f);
}

void led(const Pen& p, float x, float y, float r, ImU32 c) {
    p.dl->AddCircleFilled(p.P(x, y), p.L(r * 2.4f), (c & 0x00FFFFFF) | 0x30000000);
    p.dl->AddCircleFilled(p.P(x, y), p.L(r), c);
    p.dl->AddCircleFilled(p.P(x - r * 0.3f, y - r * 0.3f), p.L(r * 0.4f), IM_COL32(255, 255, 255, 180));
}

// reflet spéculaire en haut d'une surface laquée
void gloss(const Pen& p, float x0, float y0, float x1, float y1, float a = 70) {
    int v0 = p.dl->VtxBuffer.Size;
    if (p.sa != 0) {   // crayon tourné : quadrilatère qui suit la rotation
        ImVec2 q[4] = {p.P(x0, y0), p.P(x1, y0), p.P(x1, y1), p.P(x0, y1)};
        p.dl->AddConvexPolyFilled(q, 4, IM_COL32_WHITE);
    } else {
        p.dl->AddRectFilled(p.P(x0, y0), p.P(x1, y1), IM_COL32_WHITE, p.L(0.02f));
    }
    p.fade(v0, ImVec2(x0, y0), ImVec2(x0, y1), a, 0);
}

// ---------------------------------------------------------------- dessins

void grand(const Pen& p, bool upright) {
    p.floorShadow(0.5f, 0.86f, 0.38f, 0.05f);
    p.rect(0.12f, 0.16f, 0.88f, 0.84f, kLacq0, kLacq1, 0.07f);
    if (!upright) {
        // intérieur doré (cordes) puis couvercle levé en diagonale
        p.rect(0.18f, 0.22f, 0.82f, 0.50f, rgb(200, 140, 60), rgb(96, 56, 18), 0.02f);
        for (int i = 0; i < 16; ++i) { float x = 0.20f + i * 0.039f; p.line(x, 0.24f, x, 0.49f, IM_COL32(255, 230, 170, 90), 0.004f); }
        p.quad(ImVec2(0.12f, 0.16f), ImVec2(0.88f, 0.16f), ImVec2(0.88f, 0.27f), ImVec2(0.12f, 0.52f), rgb(70, 70, 78), rgb(10, 10, 12),
               ImVec2(0.3f, 0.16f), ImVec2(0.5f, 0.5f));
        p.line(0.14f, 0.18f, 0.86f, 0.18f, IM_COL32(255, 255, 255, 110), 0.008f);
        int v0 = p.dl->VtxBuffer.Size;   // reflet diagonal sur la laque
        ImVec2 r[4] = {p.P(0.30f, 0.16f), p.P(0.46f, 0.16f), p.P(0.30f, 0.44f), p.P(0.18f, 0.48f)};
        p.dl->AddConvexPolyFilled(r, 4, IM_COL32(255, 255, 255, 40));
        (void)v0;
    } else {
        gloss(p, 0.14f, 0.18f, 0.86f, 0.45f, 60);
        p.rect(0.40f, 0.30f, 0.60f, 0.34f, kGold0, kGold1, 0.01f);   // plaque de marque
    }
    // pupitre et cylindre
    p.rect(0.32f, 0.50f, 0.68f, 0.55f, rgb(40, 40, 46), rgb(4, 4, 6), 0.015f);
    p.rect(0.12f, 0.55f, 0.88f, 0.62f, rgb(30, 30, 34), rgb(0, 0, 0), 0);
    p.dl->AddCircleFilled(p.P(0.5f, 0.585f), p.L(0.008f), rgb(230, 190, 90));
    keyboard(p, 0.16f, 0.62f, 0.84f, 0.80f, 10);
}

void epiano(const Pen& p) {
    p.floorShadow(0.5f, 0.80f, 0.40f, 0.05f);
    p.rect(0.08f, 0.30f, 0.92f, 0.76f, rgb(150, 36, 36), rgb(70, 12, 14), 0.06f);   // tolex rouge
    p.rect(0.08f, 0.30f, 0.92f, 0.42f, rgb(52, 52, 58), rgb(14, 14, 16), 0.06f, ImDrawFlags_RoundCornersTop);
    p.rect(0.08f, 0.40f, 0.92f, 0.43f, kChrome0, kChrome1);   // baguette chromée
    for (int i = 0; i < 3; ++i) knob(p, 0.20f + i * 0.09f, 0.36f, 0.025f);
    p.rect(0.62f, 0.34f, 0.84f, 0.38f, rgb(240, 240, 240), rgb(170, 170, 170), 0.01f);
    keyboard(p, 0.12f, 0.46f, 0.88f, 0.70f, 11, 2);
}

void organ(const Pen& p) {
    p.floorShadow(0.5f, 0.84f, 0.40f, 0.05f);
    p.rect(0.10f, 0.22f, 0.90f, 0.80f, rgb(176, 104, 50), rgb(92, 46, 14), 0.06f);   // meuble en bois
    gloss(p, 0.12f, 0.23f, 0.88f, 0.40f, 50);
    // tirettes colorées
    static const ImU32 dc[9] = {rgb(150, 70, 40), rgb(150, 70, 40), rgb(245, 245, 240), rgb(245, 245, 240), rgb(30, 30, 30),
                                rgb(245, 245, 240), rgb(30, 30, 30), rgb(30, 30, 30), rgb(245, 245, 240)};
    static const float dl_[9] = {0.6f, 0.9f, 0.5f, 0.8f, 0.3f, 0.6f, 0.2f, 0.4f, 0.7f};
    for (int i = 0; i < 9; ++i) {
        float x = 0.22f + i * 0.064f;
        p.rect(x - 0.016f, 0.28f, x + 0.016f, 0.28f + 0.16f * dl_[i], mix(dc[i], IM_COL32_WHITE, 0.25f), mix(dc[i], IM_COL32_BLACK, 0.3f), 0.008f);
    }
    p.rect(0.10f, 0.50f, 0.90f, 0.54f, rgb(40, 40, 44), rgb(0, 0, 0));
    keyboard(p, 0.14f, 0.54f, 0.86f, 0.74f, 10);
}

void synth(const Pen& p, ImU32 accent) {
    p.floorShadow(0.5f, 0.82f, 0.42f, 0.05f);
    p.rect(0.06f, 0.26f, 0.94f, 0.78f, rgb(62, 62, 68), rgb(16, 16, 18), 0.07f);
    gloss(p, 0.08f, 0.27f, 0.92f, 0.40f, 50);
    // écran à LED
    p.rect(0.12f, 0.31f, 0.38f, 0.43f, rgb(6, 10, 8), rgb(16, 22, 18), 0.02f);
    for (int i = 0; i < 3; ++i) led(p, 0.17f + i * 0.08f, 0.37f, 0.014f, accent);
    // potentiomètres et tirettes
    for (int i = 0; i < 4; ++i) knob(p, 0.48f + i * 0.08f, 0.36f, 0.024f);
    p.rect(0.06f, 0.45f, 0.94f, 0.47f, rgb(0, 0, 0, 160), rgb(0, 0, 0, 0));
    keyboard(p, 0.10f, 0.47f, 0.90f, 0.73f, 9, 0);
}

void drumMachine(const Pen& p, bool sampler) {
    p.floorShadow(0.5f, 0.84f, 0.38f, 0.05f);
    p.rect(0.12f, 0.16f, 0.88f, 0.82f, rgb(70, 70, 76), rgb(24, 24, 28), 0.07f);
    gloss(p, 0.14f, 0.17f, 0.86f, 0.32f, 55);
    // écran
    p.rect(0.18f, 0.22f, 0.58f, 0.34f, rgb(10, 30, 40), rgb(4, 12, 18), 0.02f);
    if (sampler) {
        for (int i = 0; i < 18; ++i) {
            float x = 0.20f + i * 0.02f, h = 0.01f + 0.04f * std::fabs(std::sin(i * 1.7f)) * (1 - i / 22.f);
            p.line(x, 0.28f - h, x, 0.28f + h, rgb(90, 220, 255), 0.006f);
        }
    } else {
        p.line(0.21f, 0.28f, 0.55f, 0.28f, rgb(90, 220, 255, 140), 0.004f);
        for (int i = 0; i < 4; ++i) p.rect(0.21f + i * 0.085f, 0.25f, 0.27f + i * 0.085f, 0.31f, rgb(90, 220, 255), rgb(40, 140, 200), 0.008f);
    }
    knob(p, 0.68f, 0.28f, 0.035f);
    knob(p, 0.79f, 0.28f, 0.035f);
    // pads 4 × 3
    static const ImU32 pc[4] = {rgb(255, 120, 60), rgb(255, 200, 60), rgb(120, 210, 255), rgb(240, 240, 240)};
    for (int r = 0; r < 3; ++r)
        for (int c = 0; c < 4; ++c) {
            float x = 0.19f + c * 0.165f, y = 0.40f + r * 0.135f;
            ImU32 k = pc[(r + c) % 4];
            p.rect(x, y + 0.008f, x + 0.13f, y + 0.115f, IM_COL32(0, 0, 0, 120), IM_COL32(0, 0, 0, 120), 0.02f);
            p.rect(x, y, x + 0.13f, y + 0.105f, mix(k, IM_COL32_WHITE, 0.35f), mix(k, IM_COL32_BLACK, 0.25f), 0.02f);
            gloss(p, x + 0.01f, y + 0.008f, x + 0.12f, y + 0.05f, 90);
        }
}

void snare(const Pen& p, ImU32 shell0, ImU32 shell1) {
    p.floorShadow(0.5f, 0.82f, 0.36f, 0.06f);
    // fût
    p.rect(0.16f, 0.40f, 0.84f, 0.74f, shell0, shell1);
    int v0 = p.dl->VtxBuffer.Size;   // reflet vertical du fût (cylindre)
    p.dl->AddRectFilled(p.P(0.16f, 0.40f), p.P(0.84f, 0.74f), IM_COL32_WHITE);
    for (int i = v0; i < p.dl->VtxBuffer.Size; ++i) {
        ImDrawVert& v = p.dl->VtxBuffer[i];
        float t = (v.pos.x - p.P(0.16f, 0).x) / std::max(1.f, p.L(0.68f));
        v.col = (v.col & 0x00FFFFFF) | (ImU32(70 * std::exp(-std::pow((t - 0.3f) * 5, 2))) << 24);
    }
    p.ellipse(0.5f, 0.74f, 0.34f, 0.075f, shell1, shell1);
    // cercles chromés et tirants
    p.rect(0.15f, 0.70f, 0.85f, 0.76f, kChrome0, kChrome1, 0.01f);
    for (int i = 0; i < 6; ++i) {
        float x = 0.22f + i * 0.112f;
        p.rect(x - 0.012f, 0.46f, x + 0.012f, 0.66f, kChrome0, kChrome1, 0.008f);
        p.rect(x - 0.02f, 0.53f, x + 0.02f, 0.59f, kChrome0, kChrome1, 0.01f);
    }
    // peau (ellipse du dessus) et cercle
    p.ellipse(0.5f, 0.40f, 0.35f, 0.085f, kChrome0, kChrome1);
    p.ellipse(0.5f, 0.395f, 0.325f, 0.07f, rgb(252, 252, 248), rgb(214, 212, 204));
    p.dl->AddEllipseFilled(p.P(0.42f, 0.385f), ImVec2(p.L(0.12f), p.L(0.022f)), IM_COL32(255, 255, 255, 120));
    // baguettes croisées
    p.bez(ImVec2(0.20f, 0.12f), ImVec2(0.35f, 0.22f), ImVec2(0.5f, 0.32f), ImVec2(0.62f, 0.38f), rgb(120, 70, 30), 0.03f);
    p.bez(ImVec2(0.20f, 0.12f), ImVec2(0.35f, 0.22f), ImVec2(0.5f, 0.32f), ImVec2(0.62f, 0.38f), rgb(236, 196, 140), 0.018f);
    p.bez(ImVec2(0.82f, 0.14f), ImVec2(0.7f, 0.22f), ImVec2(0.6f, 0.30f), ImVec2(0.46f, 0.37f), rgb(120, 70, 30), 0.03f);
    p.bez(ImVec2(0.82f, 0.14f), ImVec2(0.7f, 0.22f), ImVec2(0.6f, 0.30f), ImVec2(0.46f, 0.37f), rgb(236, 196, 140), 0.018f);
}

void bongos(const Pen& p) {
    p.floorShadow(0.5f, 0.84f, 0.36f, 0.05f);
    auto drum = [&](float cx, float w, float top, float bot) {
        p.quad(ImVec2(cx - w, top), ImVec2(cx + w, top), ImVec2(cx + w * 0.72f, bot), ImVec2(cx - w * 0.72f, bot), kWood0, kWood1,
               ImVec2(cx - w, top), ImVec2(cx + w, top));
        p.rect(cx - w * 0.9f, top + 0.12f, cx + w * 0.9f, top + 0.15f, kChrome0, kChrome1);
        p.ellipse(cx, top, w + 0.01f, w * 0.28f, kChrome0, kChrome1);
        p.ellipse(cx, top - 0.004f, w - 0.01f, w * 0.24f, rgb(240, 222, 186), rgb(200, 170, 120));
    };
    drum(0.34f, 0.15f, 0.34f, 0.80f);
    drum(0.66f, 0.17f, 0.28f, 0.80f);
}

void mallets(const Pen& p) {
    p.floorShadow(0.5f, 0.84f, 0.40f, 0.05f);
    p.rect(0.10f, 0.40f, 0.90f, 0.44f, rgb(60, 60, 66), rgb(20, 20, 24), 0.01f);
    p.rect(0.10f, 0.68f, 0.90f, 0.72f, rgb(60, 60, 66), rgb(20, 20, 24), 0.01f);
    for (int i = 0; i < 7; ++i) {
        float x = 0.13f + i * 0.108f, h = 0.40f - i * 0.03f;
        float y0 = 0.56f - h / 2, y1 = 0.56f + h / 2;
        p.rect(x, y0 + 0.01f, x + 0.09f, y1 + 0.012f, IM_COL32(0, 0, 0, 110), IM_COL32(0, 0, 0, 110), 0.015f);
        p.rect(x, y0, x + 0.09f, y1, rgb(226, 150, 90), rgb(140, 70, 30), 0.015f);
        gloss(p, x + 0.01f, y0 + 0.01f, x + 0.08f, y0 + 0.08f, 80);
    }
    // baguettes à tête de feutre
    p.line(0.70f, 0.12f, 0.52f, 0.36f, rgb(230, 200, 150), 0.016f);
    p.circle(0.72f, 0.10f, 0.045f, rgb(150, 160, 255), rgb(60, 60, 170));
    p.line(0.86f, 0.18f, 0.66f, 0.40f, rgb(230, 200, 150), 0.016f);
    p.circle(0.88f, 0.16f, 0.045f, rgb(150, 160, 255), rgb(60, 60, 170));
}

void kalimba(const Pen& p) {
    p.floorShadow(0.5f, 0.88f, 0.34f, 0.05f);
    p.rect(0.18f, 0.14f, 0.82f, 0.84f, kWood0, kWood1, 0.10f);
    gloss(p, 0.20f, 0.15f, 0.80f, 0.40f, 50);
    p.circle(0.5f, 0.70f, 0.07f, rgb(30, 14, 4), rgb(70, 36, 12));
    p.rect(0.22f, 0.34f, 0.78f, 0.38f, kChrome0, kChrome1, 0.01f);   // chevalet
    for (int i = 0; i < 9; ++i) {
        float x = 0.26f + i * 0.06f, len = 0.10f + 0.12f * (1 - std::fabs(i - 4) / 4.f);
        p.rect(x - 0.012f, 0.36f, x + 0.012f, 0.36f + len, kChrome0, kChrome1, 0.008f);
    }
}

void steelPan(const Pen& p) {
    p.floorShadow(0.5f, 0.84f, 0.36f, 0.06f);
    p.ellipse(0.5f, 0.62f, 0.36f, 0.20f, kChrome1, rgb(40, 40, 46));    // jupe
    p.ellipse(0.5f, 0.50f, 0.38f, 0.26f, kChrome0, kChrome1);
    p.ellipse(0.5f, 0.505f, 0.33f, 0.22f, rgb(160, 162, 170), rgb(235, 236, 240));
    for (int i = 0; i < 8; ++i) {   // notes martelées
        float a = i * kPi / 4;
        p.ellipse(0.5f + 0.22f * std::cos(a), 0.505f + 0.14f * std::sin(a), 0.05f, 0.035f, rgb(250, 250, 252), rgb(150, 152, 160));
    }
    p.ellipse(0.5f, 0.505f, 0.07f, 0.05f, rgb(250, 250, 252), rgb(150, 152, 160));
}

// guitare : corps en huit, rosace ou micros, manche, tête
void guitar(const Pen& p, int type, ImU32 body0, ImU32 body1) {   // type 0 acoustique, 1 électrique, 2 basse
    Pen q = p;
    q.rotate(-35);
    q.floorShadow(0.5f, 0.92f, 0.30f, 0.04f);
    float lb = type == 0 ? 0.215f : 0.20f, ub = type == 0 ? 0.165f : 0.15f;
    float cyL = 0.68f, cyU = type == 0 ? 0.43f : 0.48f;
    // manche et tête (sous le corps)
    float neckTop = type == 2 ? -0.02f : 0.02f;
    q.quad(ImVec2(0.47f, neckTop + 0.06f), ImVec2(0.53f, neckTop + 0.06f), ImVec2(0.535f, cyU), ImVec2(0.465f, cyU), rgb(60, 34, 16), rgb(30, 16, 6));
    q.quad(ImVec2(0.455f, neckTop), ImVec2(0.545f, neckTop), ImVec2(0.53f, neckTop + 0.07f), ImVec2(0.47f, neckTop + 0.07f), rgb(40, 40, 44), rgb(10, 10, 12));
    for (int i = 0; i < 3; ++i) {   // mécaniques
        q.circle(0.44f, neckTop + 0.012f + i * 0.02f, 0.008f, kChrome0, kChrome1);
        q.circle(0.56f, neckTop + 0.012f + i * 0.02f, 0.008f, kChrome0, kChrome1);
    }
    for (int i = 1; i < 6; ++i) q.line(0.474f, neckTop + 0.07f + i * 0.045f, 0.526f, neckTop + 0.07f + i * 0.045f, IM_COL32(220, 220, 220, 160), 0.003f);
    // corps
    if (type == 0) {
        q.circle(0.5f, cyL, lb, body0, body1, 48);
        q.circle(0.5f, cyU, ub, body0, body1, 48);
        q.quad(ImVec2(0.5f - ub * 0.85f, cyU), ImVec2(0.5f + ub * 0.85f, cyU), ImVec2(0.5f + lb * 0.8f, cyL), ImVec2(0.5f - lb * 0.8f, cyL), body0, body1,
               ImVec2(0.5f, cyU - ub), ImVec2(0.5f, cyL + lb));
        q.ring(0.5f, cyU + 0.10f, 0.065f, rgb(40, 20, 8), 0.012f);
        q.circle(0.5f, cyU + 0.10f, 0.055f, rgb(16, 8, 2), rgb(40, 22, 8));
        q.rect(0.44f, cyL + 0.06f, 0.56f, cyL + 0.085f, rgb(50, 26, 10), rgb(20, 10, 2), 0.01f);   // chevalet
    } else {
        q.circle(0.5f, cyL, lb, body0, body1, 48);
        q.circle(0.46f, cyU, ub, body0, body1, 48);
        q.quad(ImVec2(0.5f - ub, cyU), ImVec2(0.5f + ub * 0.6f, cyU + 0.02f), ImVec2(0.5f + lb, cyL), ImVec2(0.5f - lb, cyL), body0, body1,
               ImVec2(0.5f, cyU - ub), ImVec2(0.5f, cyL + lb));
        q.circle(0.58f, cyU - 0.04f, 0.05f, body0, body1, 32);   // corne
        // plaque de protection
        q.circle(0.43f, cyL + 0.03f, 0.085f, rgb(40, 40, 44), rgb(8, 8, 10), 32);   // plaque de protection sombre
        for (int i = 0; i < (type == 2 ? 1 : 2); ++i)
            q.rect(0.44f, cyU + 0.07f + i * 0.08f, 0.56f, cyU + 0.10f + i * 0.08f, kChrome0, kChrome1, 0.008f);
        q.rect(0.45f, cyL + 0.07f, 0.55f, cyL + 0.09f, kChrome0, kChrome1, 0.006f);
        knob(q, 0.60f, cyL + 0.06f, 0.016f);
    }
    gloss(q, 0.40f, cyU - ub * 0.8f, 0.60f, cyU, 45);
    // cordes
    int ns = type == 2 ? 4 : 6;
    for (int i = 0; i < ns; ++i) {
        float x = 0.485f + i * (0.03f / (ns - 1));
        q.line(x, neckTop + 0.07f, x, cyL + 0.07f, IM_COL32(240, 240, 240, 200), 0.003f);
    }
}

void violin(const Pen& p, bool cello, ImU32 body0, ImU32 body1) {
    Pen q = p;
    q.rotate(cello ? 0 : -30);
    q.floorShadow(0.5f, 0.92f, 0.26f, 0.04f);
    float k = cello ? 1.08f : 1.f;
    // volute et manche
    q.rect(0.48f, 0.08f, 0.52f, 0.40f, rgb(30, 30, 32), rgb(6, 6, 8), 0.01f);
    q.circle(0.5f, 0.07f, 0.03f, body0, body1);
    q.ring(0.5f, 0.07f, 0.014f, body1, 0.006f);
    // corps : deux lobes et la taille en C
    q.circle(0.5f, 0.70f, 0.16f * k, body0, body1, 48);
    q.circle(0.5f, 0.45f, 0.13f * k, body0, body1, 48);
    q.quad(ImVec2(0.43f, 0.50f), ImVec2(0.57f, 0.50f), ImVec2(0.58f, 0.62f), ImVec2(0.42f, 0.62f), body0, body1, ImVec2(0.5f, 0.32f), ImVec2(0.5f, 0.86f));
    gloss(q, 0.40f, 0.34f, 0.60f, 0.48f, 55);
    // touche, ouïes en f, chevalet, cordier
    q.rect(0.475f, 0.30f, 0.525f, 0.62f, rgb(30, 30, 32), rgb(6, 6, 8), 0.01f);
    q.bez(ImVec2(0.42f, 0.58f), ImVec2(0.40f, 0.62f), ImVec2(0.44f, 0.66f), ImVec2(0.42f, 0.70f), rgb(20, 8, 2), 0.01f);
    q.bez(ImVec2(0.58f, 0.58f), ImVec2(0.60f, 0.62f), ImVec2(0.56f, 0.66f), ImVec2(0.58f, 0.70f), rgb(20, 8, 2), 0.01f);
    q.rect(0.45f, 0.655f, 0.55f, 0.67f, rgb(240, 220, 180), rgb(180, 150, 100), 0.004f);
    q.quad(ImVec2(0.47f, 0.72f), ImVec2(0.53f, 0.72f), ImVec2(0.52f, 0.82f), ImVec2(0.48f, 0.82f), rgb(30, 30, 32), rgb(6, 6, 8));
    for (int i = 0; i < 4; ++i) q.line(0.488f + i * 0.008f, 0.10f, 0.488f + i * 0.008f, 0.74f, IM_COL32(235, 235, 235, 190), 0.0025f);
    if (cello) q.line(0.5f, 0.82f, 0.5f, 0.95f, kChrome1, 0.012f);   // pique
}

void harp(const Pen& p) {
    p.floorShadow(0.5f, 0.90f, 0.30f, 0.04f);
    // colonne, console courbe et caisse
    p.rect(0.22f, 0.14f, 0.28f, 0.88f, kGold0, kGold1, 0.02f);
    p.bez(ImVec2(0.25f, 0.16f), ImVec2(0.45f, 0.06f), ImVec2(0.62f, 0.30f), ImVec2(0.80f, 0.20f), kWood1, 0.05f);
    p.bez(ImVec2(0.25f, 0.16f), ImVec2(0.45f, 0.06f), ImVec2(0.62f, 0.30f), ImVec2(0.80f, 0.20f), kWood0, 0.03f);
    p.quad(ImVec2(0.76f, 0.20f), ImVec2(0.84f, 0.22f), ImVec2(0.40f, 0.88f), ImVec2(0.30f, 0.88f), kWood0, kWood1, ImVec2(0.84f, 0.2f), ImVec2(0.30f, 0.88f));
    for (int i = 0; i < 9; ++i) {
        float t = i / 8.f;
        float xt = 0.30f + t * 0.46f, yt = 0.17f - 0.03f * std::sin(t * kPi) + t * 0.02f;
        float xb = 0.35f + t * 0.44f, yb = 0.86f - t * 0.64f;
        p.line(xt, yt + 0.03f, xb - 0.03f, yb, i % 3 == 0 ? rgb(220, 60, 50, 220) : IM_COL32(245, 240, 230, 210), 0.004f);
    }
    p.rect(0.18f, 0.86f, 0.44f, 0.90f, kGold0, kGold1, 0.01f);
}

void sax(const Pen& p) {
    p.floorShadow(0.5f, 0.90f, 0.28f, 0.04f);
    // corps conique courbé en laiton : traits épais superposés (ombre → reflet)
    ImVec2 a0(0.40f, 0.10f), a1(0.42f, 0.40f), a2(0.40f, 0.80f), a3(0.56f, 0.80f);
    p.bez(a0, a1, a2, a3, kGold1, 0.11f);
    p.bez(a0, a1, a2, a3, rgb(230, 170, 60), 0.085f);
    p.bez(ImVec2(a0.x - 0.012f, a0.y), ImVec2(a1.x - 0.015f, a1.y), ImVec2(a2.x - 0.01f, a2.y - 0.02f), ImVec2(a3.x, a3.y - 0.03f), IM_COL32(255, 240, 190, 200), 0.02f);
    // pavillon
    p.quad(ImVec2(0.54f, 0.74f), ImVec2(0.64f, 0.52f), ImVec2(0.78f, 0.56f), ImVec2(0.62f, 0.86f), rgb(250, 200, 90), kGold1, ImVec2(0.64f, 0.52f), ImVec2(0.6f, 0.86f));
    p.ellipse(0.71f, 0.54f, 0.075f, 0.03f, kGold0, kGold1);
    p.ellipse(0.71f, 0.545f, 0.058f, 0.02f, rgb(90, 50, 10), rgb(40, 20, 4));
    // bec et clés nacrées
    p.bez(ImVec2(0.40f, 0.10f), ImVec2(0.38f, 0.06f), ImVec2(0.30f, 0.06f), ImVec2(0.26f, 0.10f), rgb(20, 20, 22), 0.03f);
    for (int i = 0; i < 6; ++i) p.circle(0.43f, 0.24f + i * 0.08f, 0.018f, rgb(250, 248, 240), rgb(190, 180, 160));
}

void flute(const Pen& p) {
    Pen q = p;
    q.rotate(-35);
    q.floorShadow(0.5f, 0.80f, 0.40f, 0.03f);
    q.rect(0.06f, 0.46f, 0.94f, 0.54f, kChrome0, rgb(110, 112, 120), 0.04f);
    gloss(q, 0.08f, 0.465f, 0.92f, 0.50f, 120);
    q.rect(0.12f, 0.45f, 0.14f, 0.55f, kChrome1, kChrome1);
    q.ellipse(0.20f, 0.47f, 0.022f, 0.012f, rgb(20, 20, 24), rgb(60, 60, 66));   // embouchure
    for (int i = 0; i < 7; ++i) {
        float x = 0.38f + i * 0.075f;
        q.circle(x, 0.47f, 0.022f, kChrome0, kChrome1);
        q.circle(x, 0.47f, 0.012f, rgb(120, 122, 130), rgb(220, 222, 228));
    }
}

void trumpet(const Pen& p) {
    p.floorShadow(0.5f, 0.82f, 0.40f, 0.04f);
    // boucle de tubes
    p.rect(0.14f, 0.40f, 0.66f, 0.46f, kGold0, kGold1, 0.03f);
    p.rect(0.22f, 0.58f, 0.62f, 0.64f, kGold0, kGold1, 0.03f);
    p.bez(ImVec2(0.22f, 0.61f), ImVec2(0.10f, 0.61f), ImVec2(0.10f, 0.43f), ImVec2(0.18f, 0.43f), kGold1, 0.065f);
    p.bez(ImVec2(0.22f, 0.61f), ImVec2(0.10f, 0.61f), ImVec2(0.10f, 0.43f), ImVec2(0.18f, 0.43f), rgb(240, 190, 80), 0.045f);
    // pistons
    for (int i = 0; i < 3; ++i) {
        float x = 0.40f + i * 0.08f;
        p.rect(x - 0.025f, 0.30f, x + 0.025f, 0.66f, kGold0, kGold1, 0.01f);
        p.circle(x, 0.27f, 0.03f, rgb(255, 255, 250), rgb(200, 190, 170));
    }
    // pavillon évasé
    p.quad(ImVec2(0.64f, 0.40f), ImVec2(0.88f, 0.26f), ImVec2(0.88f, 0.60f), ImVec2(0.64f, 0.46f), kGold0, kGold1, ImVec2(0.7f, 0.26f), ImVec2(0.7f, 0.6f));
    p.ellipse(0.88f, 0.43f, 0.035f, 0.17f, kGold0, kGold1);
    p.ellipse(0.885f, 0.43f, 0.022f, 0.14f, rgb(110, 60, 10), rgb(50, 26, 4));
    p.rect(0.06f, 0.415f, 0.14f, 0.445f, kChrome0, kChrome1, 0.01f);   // embouchure
    gloss(p, 0.16f, 0.40f, 0.64f, 0.43f, 120);
}

void accordion(const Pen& p) {
    p.floorShadow(0.5f, 0.86f, 0.40f, 0.05f);
    // soufflet
    for (int i = 0; i < 8; ++i) {
        float x = 0.32f + i * 0.045f;
        p.rect(x, 0.22f, x + 0.0225f, 0.80f, rgb(60, 60, 66), rgb(10, 10, 12));
        p.rect(x + 0.0225f, 0.22f, x + 0.045f, 0.80f, rgb(130, 130, 140), rgb(40, 40, 46));
    }
    // caisse droite (clavier) et gauche (boutons)
    p.rect(0.10f, 0.18f, 0.34f, 0.84f, rgb(200, 40, 50), rgb(100, 12, 20), 0.04f);
    gloss(p, 0.11f, 0.19f, 0.33f, 0.40f, 70);
    Pen r = p;
    keyboard(r, 0.15f, 0.24f, 0.30f, 0.78f, 1);
    for (int i = 0; i < 7; ++i) r.rect(0.15f, 0.24f + i * 0.077f, 0.30f, 0.24f + i * 0.077f + 0.07f, kIvory0, kIvory1, 0.006f);
    for (int i = 0; i < 6; ++i) r.rect(0.15f, 0.29f + i * 0.077f, 0.24f, 0.29f + i * 0.077f + 0.04f, kEbony0, kEbony1, 0.004f);
    p.rect(0.68f, 0.18f, 0.90f, 0.84f, rgb(200, 40, 50), rgb(100, 12, 20), 0.04f);
    gloss(p, 0.69f, 0.19f, 0.89f, 0.40f, 70);
    for (int rr = 0; rr < 6; ++rr)
        for (int c = 0; c < 3; ++c) p.circle(0.73f + c * 0.055f, 0.28f + rr * 0.09f, 0.017f, kIvory0, kIvory1);
}

void mic(const Pen& p) {
    p.floorShadow(0.5f, 0.92f, 0.22f, 0.04f);
    // pied et étrier
    p.rect(0.47f, 0.66f, 0.53f, 0.90f, kChrome0, kChrome1, 0.01f);
    p.ellipse(0.5f, 0.90f, 0.16f, 0.035f, kChrome0, kChrome1);
    p.bez(ImVec2(0.30f, 0.44f), ImVec2(0.30f, 0.70f), ImVec2(0.70f, 0.70f), ImVec2(0.70f, 0.44f), kChrome1, 0.022f);
    // capsule à grille
    p.rect(0.36f, 0.10f, 0.64f, 0.62f, kChrome0, kChrome1, 0.14f);
    for (int i = 0; i < 9; ++i) p.line(0.38f, 0.14f + i * 0.034f, 0.62f, 0.14f + i * 0.034f, IM_COL32(60, 60, 70, 120), 0.004f);
    for (int i = 0; i < 6; ++i) p.line(0.39f + i * 0.044f, 0.12f, 0.39f + i * 0.044f, 0.43f, IM_COL32(60, 60, 70, 90), 0.004f);
    p.rect(0.36f, 0.43f, 0.64f, 0.47f, kGold0, kGold1);   // bague dorée
    gloss(p, 0.38f, 0.11f, 0.48f, 0.60f, 110);
}

// ---- rendus 3D (Blender / Cycles, tools/blender/inst_icons.py) : atlas assets/instart.bin
// Trois niveaux (256, 128, 64 px par case) calculés au chargement, pour des icônes nettes à toutes les tailles.
struct Atlas {
    bool tried = false;
    int count = 0, cols = 0;
    ImTextureID tex[3] = {};
    int cell[3] = {};
    int w[3] = {}, h[3] = {};
};

Atlas& loadAtlas(Atlas& A, Asset which) {
    if (A.tried) return A;
    A.tried = true;
    Blob b = asset(which);
    if (!b.data || b.size < 16 || std::memcmp(b.data, "SQIA", 4) != 0 || !skeuo::createTexture) return A;
    auto u16 = [&](size_t o) { return int(b.data[o] | (b.data[o + 1] << 8)); };
    int count = u16(4), cell = u16(6), cols = u16(8);
    uint32_t zsz = uint32_t(b.data[12] | (b.data[13] << 8) | (b.data[14] << 16) | (uint32_t(b.data[15]) << 24));
    if (count <= 0 || cell <= 0 || cols <= 0 || 16 + size_t(zsz) > b.size) return A;
    int rows = (count + cols - 1) / cols, W = cols * cell, H = rows * cell;
    std::vector<unsigned> px(size_t(W) * size_t(H));
    mz_ulong out = mz_ulong(px.size() * 4);
    if (mz_uncompress(reinterpret_cast<unsigned char*>(px.data()), &out, b.data + 16, mz_ulong(zsz)) != MZ_OK || out != px.size() * 4) return A;
    A.count = count;
    A.cols = cols;
    for (int lv = 0; lv < 3; ++lv) {
        A.tex[lv] = skeuo::createTexture(px.data(), W, H);
        A.cell[lv] = cell;
        A.w[lv] = W;
        A.h[lv] = H;
        if (lv == 2 || (cell & 1) || (W & 1) || (H & 1)) break;
        // réduction ×2 pondérée par l'alpha (pas de liseré sombre autour des objets)
        int w2 = W / 2, h2 = H / 2;
        std::vector<unsigned> nx(size_t(w2) * size_t(h2));
        for (int y = 0; y < h2; ++y)
            for (int x = 0; x < w2; ++x) {
                unsigned acc[4] = {0, 0, 0, 0};
                for (int k = 0; k < 4; ++k) {
                    unsigned c = px[size_t(2 * y + (k >> 1)) * size_t(W) + size_t(2 * x + (k & 1))];
                    unsigned al = c >> 24;
                    acc[0] += (c & 0xFF) * al;
                    acc[1] += ((c >> 8) & 0xFF) * al;
                    acc[2] += ((c >> 16) & 0xFF) * al;
                    acc[3] += al;
                }
                unsigned r = acc[3] ? acc[0] / acc[3] : 0, g = acc[3] ? acc[1] / acc[3] : 0, bl = acc[3] ? acc[2] / acc[3] : 0;
                nx[size_t(y) * size_t(w2) + size_t(x)] = r | (g << 8) | (bl << 16) | ((acc[3] / 4) << 24);
            }
        px.swap(nx);
        W = w2;
        H = h2;
        cell /= 2;
    }
    return A;
}

Atlas& atlas() {
    static Atlas A;
    return loadAtlas(A, Asset::InstArt);
}

// case i d'un atlas dans le carré [a, a + size] : niveau de détail le plus proche au-dessus de la taille affichée
bool drawCell(ImDrawList* dl, Atlas& A, int i, ImVec2 a, float size, float zoom, float rounding, ImU32 tint = IM_COL32_WHITE) {
    if (!A.tex[0] || i < 0 || i >= A.count) return false;
    int lv = size * 1.5f >= float(A.cell[0]) || !A.tex[1] ? 0 : (size * 1.5f >= float(A.cell[1]) || !A.tex[2] ? 1 : 2);
    int cx = i % A.cols, cy = i / A.cols;
    float cw = float(A.cell[lv]) / float(A.w[lv]), ch = float(A.cell[lv]) / float(A.h[lv]);
    float inset = (1 - 1 / zoom) / 2;
    ImVec2 uv0((float(cx) + inset) * cw, (float(cy) + inset) * ch), uv1((float(cx) + 1 - inset) * cw, (float(cy) + 1 - inset) * ch);
    dl->AddImageRounded(A.tex[lv], a, ImVec2(a.x + size, a.y + size), uv0, uv1, tint, rounding);
    return true;
}

// dessine le rendu 3D (si disponible) ; zoom > 1 pour rogner les marges sur les petites tuiles
bool drawRender(ImDrawList* dl, Kind k, ImVec2 a, float size, float zoom, float rounding = 0) {
    return drawCell(dl, atlas(), int(k), a, size, zoom, rounding);
}

}  // namespace

Kind kindFor(const std::string& id, bool audioTrack) {
    if (audioTrack) return Kind::Mic;
    if (id.rfind("plug:", 0) == 0) return Kind::Synth;   // instrument plug-in (VST3, CLAP)
    static const struct { const char* id; Kind k; } map[] = {
        {"grand", Kind::Grand}, {"harpsichord", Kind::Grand}, {"upright", Kind::Upright}, {"celesta", Kind::Upright},
        {"epiano", Kind::EPiano}, {"organ", Kind::Organ}, {"pipeorg", Kind::Organ}, {"accordion", Kind::Accordion},
        {"vibes", Kind::Mallets}, {"marimba", Kind::Mallets}, {"kit-perc", Kind::Bongos},
        {"kalimba", Kind::Kalimba}, {"steel", Kind::SteelPan}, {"pipa", Kind::Acoustic}, {"kora", Kind::Harp}, {"erhu", Kind::Violin},
        {"strings", Kind::Violin}, {"violin", Kind::Violin}, {"cello", Kind::Cello}, {"cbass", Kind::Cello}, {"harp", Kind::Harp},
        {"sax", Kind::Sax}, {"clarinet", Kind::Flute}, {"bassoon", Kind::Sax}, {"flute", Kind::Flute},
        {"brass", Kind::Trumpet}, {"trumpet", Kind::Trumpet}, {"trombone", Kind::Trumpet}, {"horn", Kind::Trumpet},
        {"nylon", Kind::Acoustic}, {"folk", Kind::Acoustic}, {"eclean", Kind::Electric}, {"edrive", Kind::Electric}, {"muted", Kind::Electric},
        {"ebass", Kind::Bass}, {"upbass", Kind::Cello}, {"bsynth", Kind::Synth}, {"sub808", Kind::DrumMachine},
        {"kit-acoustic", Kind::Snare}, {"kit-jazz", Kind::Snare}, {"kit-lofi", Kind::Snare},
        {"kit-e909", Kind::DrumMachine}, {"kit-e808", Kind::DrumMachine}, {"kit-trap", Kind::DrumMachine},
        {"choir", Kind::Mic}, {"choirm", Kind::Mic}, {"sampler", Kind::Sampler}, {"sf2", Kind::Sampler},
    };
    for (auto& m : map)
        if (id == m.id) return m.k;
    if (const Instrument* in = catalog().inst(id)) {
        if (in->drum) return Kind::Snare;
        const std::string& c = in->cat;
        if (c == "Clavier") return Kind::Grand;
        if (c == "Guitare") return Kind::Electric;
        if (c == "Basse") return Kind::Bass;
        if (c == "Cordes") return Kind::Violin;
        if (c == "Vents") return Kind::Sax;
        if (c == "Voix") return Kind::Mic;
        if (c == "Percussions") return Kind::Mallets;
        if (c == "Monde") return Kind::Kalimba;
        if (c == "Synthé") return Kind::Synth;
    }
    return Kind::Sampler;   // banques importées, échantillons
}

const char* kindName(Kind k) {
    static const char* n[] = {"Piano à queue", "Piano droit", "Piano électrique", "Orgue", "Synthé", "Boîte à rythmes", "Caisse claire", "Bongos",
                              "Marimba", "Kalimba", "Steel drum", "Guitare acoustique", "Guitare électrique", "Basse", "Violon", "Violoncelle",
                              "Harpe", "Saxophone", "Flûte", "Trompette", "Accordéon", "Micro", "Échantillonneur"};
    return n[std::clamp(int(k), 0, int(Kind::Count) - 1)];
}

void drawArt(ImDrawList* dl, Kind k, ImVec2 a, float size) {
    Pen p{dl, a, size};
    switch (k) {
        case Kind::Grand: grand(p, false); break;
        case Kind::Upright: grand(p, true); break;
        case Kind::EPiano: epiano(p); break;
        case Kind::Organ: organ(p); break;
        case Kind::Synth: synth(p, rgb(60, 230, 140)); break;
        case Kind::DrumMachine: drumMachine(p, false); break;
        case Kind::Sampler: drumMachine(p, true); break;
        case Kind::Snare: snare(p, rgb(200, 50, 60), rgb(90, 14, 24)); break;
        case Kind::Bongos: bongos(p); break;
        case Kind::Mallets: mallets(p); break;
        case Kind::Kalimba: kalimba(p); break;
        case Kind::SteelPan: steelPan(p); break;
        case Kind::Acoustic: guitar(p, 0, kWood0, kWood1); break;
        case Kind::Electric: guitar(p, 1, rgb(230, 70, 60), rgb(110, 14, 20)); break;
        case Kind::Bass: guitar(p, 2, rgb(70, 130, 230), rgb(20, 40, 110)); break;
        case Kind::Violin: violin(p, false, rgb(220, 120, 40), rgb(110, 40, 8)); break;
        case Kind::Cello: violin(p, true, rgb(170, 80, 30), rgb(80, 26, 6)); break;
        case Kind::Harp: harp(p); break;
        case Kind::Sax: sax(p); break;
        case Kind::Flute: flute(p); break;
        case Kind::Trumpet: trumpet(p); break;
        case Kind::Accordion: accordion(p); break;
        case Kind::Mic: mic(p); break;
        default: break;
    }
}

void tile(ImDrawList* dl, Kind k, ImVec2 a, float size, ImU32 tint, float rounding) {
    if (rounding < 0) rounding = size * 0.225f;
    ImVec2 b(a.x + size, a.y + size);
    // ombre portée
    for (int i = 3; i >= 1; --i)
        dl->AddRectFilled(ImVec2(a.x - i * 0.5f, a.y + i * 1.0f), ImVec2(b.x + i * 0.5f, b.y + i * 1.4f), IM_COL32(0, 0, 0, 36), rounding + i);
    // icône remplie par l'instrument (rendu 3D cadré bord à bord, coins arrondis), reflet vitré en haut
    if (drawRender(dl, k, a, size, 1.0f, rounding)) {
        int vg = dl->VtxBuffer.Size;
        dl->AddRectFilled(a, ImVec2(b.x, a.y + size * 0.5f), IM_COL32_WHITE, rounding, ImDrawFlags_RoundCornersTop);
        for (int i = vg; i < dl->VtxBuffer.Size; ++i) {
            ImDrawVert& v = dl->VtxBuffer[i];
            float t = std::clamp((v.pos.y - a.y) / (size * 0.5f), 0.f, 1.f);
            v.col = (v.col & 0x00FFFFFF) | (ImU32(34 * (1 - t) * (1 - t)) << 24);
        }
        (void)tint;
    } else {
    // repli : verre sombre (dégradé diagonal, lueur de la couleur de la piste) et dessin vectoriel
    int v0 = dl->VtxBuffer.Size;
    dl->AddRectFilled(a, b, IM_COL32_WHITE, rounding);
    ImGui::ShadeVertsLinearColorGradientKeepAlpha(dl, v0, dl->VtxBuffer.Size, a, b, rgb(52, 52, 58), rgb(16, 16, 18));
    {
        int v1 = dl->VtxBuffer.Size;
        dl->AddRectFilled(a, b, tint, rounding);
        for (int i = v1; i < dl->VtxBuffer.Size; ++i) {
            ImDrawVert& v = dl->VtxBuffer[i];
            float dx = (v.pos.x - a.x) / size, dy = (b.y - v.pos.y) / size;
            float t = std::clamp(1.f - std::sqrt(dx * dx + dy * dy) / 1.1f, 0.f, 1.f);
            v.col = (v.col & 0x00FFFFFF) | (ImU32(90 * t * t) << 24);
        }
    }
    // trait de lumière diagonal (comme une lumière rasante sur la scène)
    if (size >= 40) {
        int v2 = dl->VtxBuffer.Size;
        dl->AddLine(ImVec2(a.x + size * 0.02f, a.y + size * 0.78f), ImVec2(b.x - size * 0.02f, a.y + size * 0.30f), tint, std::max(1.f, size * 0.008f));
        for (int i = v2; i < dl->VtxBuffer.Size; ++i) {
            ImDrawVert& v = dl->VtxBuffer[i];
            float u = (v.pos.x - a.x) / size;
            v.col = (v.col & 0x00FFFFFF) | (ImU32(150 * std::sin(std::clamp(u, 0.f, 1.f) * kPi)) << 24);
        }
    }
    dl->PushClipRect(a, b, true);
    // petites tuiles : le dessin déborde légèrement (rogné par le coin arrondi) pour rester lisible
    const float m = size < 48 ? -0.07f : 0.06f;
    drawArt(dl, k, ImVec2(a.x + size * m, a.y + size * (m - (size < 48 ? 0.03f : 0))), size * (1 - 2 * m));
    dl->PopClipRect();
    }
    // rebord spéculaire (haut gauche) et bord sombre
    {
        const float lw = std::max(1.f, size * 0.018f);
        int v3 = dl->VtxBuffer.Size;
        dl->AddRect(ImVec2(a.x + lw * 0.5f, a.y + lw * 0.5f), ImVec2(b.x - lw * 0.5f, b.y - lw * 0.5f), IM_COL32_WHITE, rounding, 0, lw);
        for (int i = v3; i < dl->VtxBuffer.Size; ++i) {
            ImDrawVert& v = dl->VtxBuffer[i];
            float u = ((v.pos.x - a.x) + (v.pos.y - a.y)) / (2 * size);
            float al = u < 0.5f ? 120 * (1 - u * 2) + 18 : 18;
            v.col = (v.col & 0x00FFFFFF) | (ImU32(al) << 24);
        }
    }
    dl->AddRect(ImVec2(a.x - 0.5f, a.y - 0.5f), ImVec2(b.x + 0.5f, b.y + 0.5f), IM_COL32(0, 0, 0, 110), rounding + 0.5f, 0, 1.f);
}

bool drawHome(ImDrawList* dl, Home h, ImVec2 a, float size, ImU32 tint) {
    static Atlas A;
    return drawCell(dl, loadAtlas(A, Asset::HomeArt), int(h), a, size, 1.f, 0, tint);
}

bool drawLogo(ImDrawList* dl, ImVec2 a, float size, ImU32 tint) {
    static Atlas A;
    return drawCell(dl, loadAtlas(A, Asset::Logo), 0, a, size, 1.f, 0, tint);
}

Home chapterArt(int i) {
    static const Home k[] = {Home::ChBases, Home::ChRythme, Home::ChMesure, Home::ChAlter, Home::ChGammes, Home::ChInter,
                             Home::ChHarm, Home::ChNuances, Home::Partition, Home::ChOreille, Home::Instruments};
    return k[size_t(std::clamp(i, 0, int(std::size(k)) - 1))];
}

}  // namespace sq::art

// Écran de chargement : l'icône de l'application (piano à queue laqué, rendu Blender) sur un fond de bois sombre
// éclairé, le nom, la version et une barre de progression qui suit les étapes de démarrage. Il s'efface en fondu ;
// un clic ou une touche le passe.
#include <algorithm>
#include <cmath>

#include "app.hpp"
#include "inst_art.hpp"
#include "resource_ids.h"
#include "theme.hpp"

namespace sq {

namespace {
constexpr double kShow = 2.1;   // durée d'affichage (s)
constexpr double kFade = 0.45;  // fondu de sortie (s)

ImU32 withAlpha(ImU32 c, float a) { return (c & 0x00FFFFFF) | (ImU32(float(c >> 24) * std::clamp(a, 0.f, 1.f)) << 24); }

void centered(ImDrawList* dl, ImFont* f, float px, float cx, float y, ImU32 c, const char* t) {
    if (!f) return;
    ImVec2 sz = f->CalcTextSizeA(px, 1e9f, 0, t);
    dl->AddText(f, px, ImVec2(std::floor(cx - sz.x / 2), std::floor(y)), c, t);
}
}  // namespace

bool App::drawSplash() {
    if (!splash) return false;
    double now = ImGui::GetTime();
    if (splashT0 < 0) splashT0 = now;
    double t = splashHold >= 0 ? splashHold : now - splashT0;
    // un clic ou une touche : on passe directement au fondu
    if (t < kShow && t > 0.25 && (ImGui::IsMouseClicked(0) || ImGui::IsKeyPressed(ImGuiKey_Escape) || ImGui::IsKeyPressed(ImGuiKey_Space) ||
                                  ImGui::IsKeyPressed(ImGuiKey_Enter))) {
        splashT0 = now - kShow;
        t = kShow;
    }
    if (t >= kShow + kFade) {
        splash = false;
        return false;
    }
    float alpha = t < kShow ? 1.f : float(1 - (t - kShow) / kFade);
    alpha = alpha * alpha * (3 - 2 * alpha);

    // fenêtre invisible au premier plan : elle absorbe les clics tant que l'écran est visible
    ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->Pos);
    ImGui::SetNextWindowSize(vp->Size);
    ImGui::SetNextWindowBgAlpha(0);
    ImGui::SetNextWindowFocus();
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0);
    ImGui::Begin("##splash", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                                          ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoDocking);
    ImGui::End();
    ImGui::PopStyleVar();

    ImDrawList* dl = ImGui::GetForegroundDrawList();
    const ImVec2 o = vp->Pos, S = vp->Size;
    const float s = theme().scale, cx = o.x + S.x / 2;
    // fond : brun profond, halo chaud derrière le piano, vignette
    dl->AddRectFilledMultiColor(o, ImVec2(o.x + S.x, o.y + S.y), withAlpha(IM_COL32(44, 30, 20, 255), alpha), withAlpha(IM_COL32(40, 27, 18, 255), alpha),
                                withAlpha(IM_COL32(16, 11, 8, 255), alpha), withAlpha(IM_COL32(18, 12, 9, 255), alpha));
    const float logo = std::min(S.x, S.y) * 0.36f;
    const float ly = o.y + S.y * 0.44f - logo / 2;
    for (int i = 48; i >= 1; --i) {   // halo doré (disques très légers superposés : dégradé sans paliers)
        float r = logo * (0.40f + 0.022f * float(i));
        dl->AddCircleFilled(ImVec2(cx, ly + logo * 0.5f), r, withAlpha(IM_COL32(255, 196, 120, 1), alpha), 96);
    }
    // entrée : léger zoom et montée pendant la première demi-seconde
    float in = float(std::min(1.0, t / 0.55));
    in = 1 - (1 - in) * (1 - in) * (1 - in);
    float sz = logo * (0.92f + 0.08f * in);
    ImVec2 la(cx - sz / 2, ly + (logo - sz) / 2 + (1 - in) * 14 * s);
    if (!art::drawLogo(dl, la, sz, withAlpha(IM_COL32_WHITE, alpha * in)))
        dl->AddRectFilled(la, ImVec2(la.x + sz, la.y + sz), withAlpha(IM_COL32(8, 8, 9, 255), alpha * in), sz * 0.22f);
    // titre, sous-titre
    const Fonts& F = theme().f;
    float y = ly + logo + 26 * s;
    centered(dl, F.hero, F.hero ? F.hero->FontSize : 0, cx, y, withAlpha(IM_COL32(246, 236, 220, 255), alpha * in), "Music Learning");
    y += (F.hero ? F.hero->FontSize : 30 * s) + 6 * s;
    centered(dl, F.ui, F.ui ? F.ui->FontSize : 0, cx, y, withAlpha(IM_COL32(222, 198, 160, 170), alpha * in),
             "Solfège · Studio · Composition");

    // progression : étapes du démarrage (les atlas d'images et les sons se chargent pendant ces premiers cadres)
    static const char* kSteps[] = {"Préparation du piano…", "Chargement des sons haute définition…", "Chargement des illustrations…",
                                   "Accordage des instruments…", "Prêt"};
    float p = float(std::min(1.0, t / (kShow - 0.25)));
    p = 1 - (1 - p) * (1 - p);
    int step = std::min(4, int(t / (kShow - 0.1) * 4.999));
    float bw = std::min(320 * s, S.x * 0.5f), bh = 4 * s;
    float by = o.y + S.y * 0.86f;
    ImVec2 b0(cx - bw / 2, by), b1(cx + bw / 2, by + bh);
    dl->AddRectFilled(b0, b1, withAlpha(IM_COL32(255, 255, 255, 28), alpha), bh / 2);
    dl->AddRectFilledMultiColor(b0, ImVec2(b0.x + bw * p, b1.y), withAlpha(IM_COL32(196, 140, 64, 255), alpha), withAlpha(IM_COL32(246, 206, 130, 255), alpha),
                                withAlpha(IM_COL32(246, 206, 130, 255), alpha), withAlpha(IM_COL32(196, 140, 64, 255), alpha));
    centered(dl, F.small, F.small ? F.small->FontSize : 0, cx, by + 12 * s, withAlpha(IM_COL32(235, 225, 210, 150), alpha), kSteps[step]);
    dl->AddText(F.small, F.small ? F.small->FontSize : 0, ImVec2(o.x + 18 * s, o.y + S.y - 18 * s - (F.small ? F.small->FontSize : 12)),
                withAlpha(IM_COL32(235, 225, 210, 90), alpha), "v" SQ_VERSION_STR);
    return true;
}

}  // namespace sq

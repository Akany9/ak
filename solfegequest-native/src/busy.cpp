#include "busy.hpp"

#include <algorithm>
#include <cmath>
#include <memory>
#include <thread>

#include "../third_party/imgui/imgui.h"
#include "inst_art.hpp"
#include "theme.hpp"

namespace sq::busy {

namespace {
struct Job {
    std::string title;
    std::function<void()> done;
    Progress prog;
    std::thread th;
    std::atomic<bool> finished{false};
    bool cancellable = false;
    double t0 = 0;
};
std::unique_ptr<Job> gJob;

ImU32 withAlpha(ImU32 c, float a) { return (c & 0x00FFFFFF) | (ImU32(float(c >> 24) * std::clamp(a, 0.f, 1.f)) << 24); }
}  // namespace

void run(const std::string& title, std::function<void(Progress&)> work, std::function<void()> done, bool cancellable) {
    if (gJob) return;   // une opération à la fois
    if (syncMode) {
        Progress p;
        try { work(p); } catch (...) {}
        if (done) done();
        return;
    }
    gJob = std::make_unique<Job>();
    Job* j = gJob.get();
    j->title = title;
    j->done = std::move(done);
    j->cancellable = cancellable;
    j->t0 = ImGui::GetCurrentContext() ? ImGui::GetTime() : 0;
    j->th = std::thread([j, w = std::move(work)] {
        try { w(j->prog); } catch (...) {}
        j->finished = true;
    });
}

bool active() { return gJob != nullptr; }

void shutdown() {
    if (!gJob) return;
    gJob->prog.cancel = true;
    if (gJob->th.joinable()) gJob->th.join();
    gJob.reset();
}

void frame() {
    if (!gJob) return;
    Job& j = *gJob;
    if (j.finished.load()) {
        if (j.th.joinable()) j.th.join();
        auto done = std::move(j.done);
        bool cancelled = j.prog.cancel.load();
        gJob.reset();
        if (done && !cancelled) done();
        return;
    }
    const double t = ImGui::GetTime() - j.t0;
    // fondu d'entrée rapide ; les opérations très courtes (< 0,15 s) ne font pas clignoter l'écran
    float alpha = float(std::clamp((t - 0.15) / 0.25, 0.0, 1.0));
    ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->Pos);
    ImGui::SetNextWindowSize(vp->Size);
    ImGui::SetNextWindowBgAlpha(0);
    ImGui::SetNextWindowFocus();
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0);
    ImGui::Begin("##busy", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                                        ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoDocking);
    const ImVec2 o = vp->Pos, S = vp->Size;
    const float s = theme().scale, cx = o.x + S.x / 2, cy = o.y + S.y / 2;
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    dl->AddRectFilled(o, ImVec2(o.x + S.x, o.y + S.y), withAlpha(IM_COL32(12, 9, 7, 205), alpha));
    // carte centrale en verre sombre
    const float W = 380 * s, H = 250 * s;
    ImVec2 a(cx - W / 2, cy - H / 2), b(cx + W / 2, cy + H / 2);
    dl->AddRectFilled(ImVec2(a.x, a.y + 10 * s), ImVec2(b.x, b.y + 14 * s), withAlpha(IM_COL32(0, 0, 0, 90), alpha), 22 * s);
    dl->AddRectFilled(a, b, withAlpha(IM_COL32(34, 25, 19, 248), alpha), 22 * s);
    dl->AddRectFilled(a, ImVec2(b.x, a.y + H * 0.5f), withAlpha(IM_COL32(255, 220, 170, 10), alpha), 22 * s, ImDrawFlags_RoundCornersTop);
    dl->AddRect(a, b, withAlpha(IM_COL32(255, 230, 190, 40), alpha), 22 * s, 0, 1.f);
    // icône qui « respire », entourée d'un anneau tournant
    const float L = 84 * s;
    ImVec2 lc(cx, a.y + 22 * s + L / 2);
    float br = 1.f + 0.025f * float(std::sin(t * 3.0));
    float ls = L * br;
    if (!art::drawLogo(dl, ImVec2(lc.x - ls / 2, lc.y - ls / 2), ls, withAlpha(IM_COL32_WHITE, alpha)))
        dl->AddRectFilled(ImVec2(lc.x - ls / 2, lc.y - ls / 2), ImVec2(lc.x + ls / 2, lc.y + ls / 2), withAlpha(IM_COL32(10, 10, 10, 255), alpha), ls * 0.22f);
    const float R = L * 0.66f;
    const float a0 = float(t * 4.2);
    dl->PathArcTo(lc, R, a0, a0 + 1.9f, 40);
    dl->PathStroke(withAlpha(IM_COL32(246, 206, 130, 230), alpha), 0, 2.5f * s);
    dl->PathArcTo(lc, R, a0 + 3.14f, a0 + 3.14f + 0.7f, 20);
    dl->PathStroke(withAlpha(IM_COL32(246, 206, 130, 110), alpha), 0, 2.5f * s);
    // titre et étape
    const Fonts& F = theme().f;
    float y = lc.y + L / 2 + 22 * s;
    auto center = [&](ImFont* f, float px, ImU32 c, const std::string& txt) {
        if (!f) return;
        ImVec2 sz = f->CalcTextSizeA(px, W - 30 * s, 0, txt.c_str());
        dl->AddText(f, px, ImVec2(std::floor(cx - sz.x / 2), std::floor(y)), c, txt.c_str());
        y += sz.y + 4 * s;
    };
    center(F.bold, F.bold ? F.bold->FontSize * 1.1f : 0, withAlpha(IM_COL32(246, 236, 220, 255), alpha), j.title);
    std::string st = j.prog.stepText();
    int dots = int(t * 2.5) % 4;
    if (st.empty()) st = "Veuillez patienter";
    center(F.small, F.small ? F.small->FontSize : 0, withAlpha(IM_COL32(230, 214, 190, 170), alpha), st + std::string(size_t(dots), '.'));
    // barre : déterminée si le calcul donne sa progression, sinon une vague qui va et vient
    const float bw = W - 70 * s, bh = 4 * s;
    ImVec2 b0(cx - bw / 2, b.y - 30 * s), b1(cx + bw / 2, b.y - 30 * s + bh);
    dl->AddRectFilled(b0, b1, withAlpha(IM_COL32(255, 255, 255, 30), alpha), bh / 2);
    float p = j.prog.value.load();
    ImU32 g0 = withAlpha(IM_COL32(196, 140, 64, 255), alpha), g1 = withAlpha(IM_COL32(246, 206, 130, 255), alpha);
    if (p >= 0) {
        dl->AddRectFilledMultiColor(b0, ImVec2(b0.x + bw * std::clamp(p, 0.f, 1.f), b1.y), g0, g1, g1, g0);
    } else {
        float u = float(std::fmod(t * 0.7, 1.0));
        float x0 = b0.x + bw * std::max(0.f, u * 1.3f - 0.3f), x1 = b0.x + bw * std::min(1.f, u * 1.3f);
        if (x1 > x0) dl->AddRectFilledMultiColor(ImVec2(x0, b0.y), ImVec2(x1, b1.y), g0, g1, g1, g0);
    }
    if (j.cancellable) {
        ImGui::SetCursorScreenPos(ImVec2(cx - 50 * s, b.y + 22 * s));
        if (ImGui::Button("Annuler", ImVec2(100 * s, 28 * s))) j.prog.cancel = true;
    }
    ImGui::End();
    ImGui::PopStyleVar();
}

}  // namespace sq::busy

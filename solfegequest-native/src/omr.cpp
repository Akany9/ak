// Import de partitions PDF ou images (PNG, JPEG, BMP, PNM) avec reconnaissance optique (core/omr.hpp) :
// aperçu des pages avec les éléments reconnus superposés, choix des pages et des instruments, correction
// facultative des fausses notes selon l'armure, création des pistes.
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>

#include "app.hpp"
#include "busy.hpp"
#include "catalog.hpp"
#include "core/music_correct.hpp"
#include "core/omr.hpp"
#include "core/pdf_raster.hpp"
#include "icons.hpp"
#include "importers.hpp"
#include "project.hpp"
#include "skeuo.hpp"
#include "theme.hpp"

namespace sq {

namespace {
constexpr int kAnalyzeW = 2000;   // largeur de rendu pour la reconnaissance (≈ 240 ppp en A4)
constexpr int kPreviewW = 1000;

struct PageState {
    omr::Gray img;                  // rendu à kAnalyzeW
    ImTextureID tex{};
    int tw = 0, th = 0;
    bool use = true, analyzed = false;
    omr::Page res;
};
struct OmrState {
    bool open = false;
    std::string path, name, error;
    std::unique_ptr<omr::pdf::Document> doc;
    std::vector<PageState> pages;
    int view = 0;
    omr::Score score;
    bool scored = false;
    std::vector<int> inst;
    bool replace = true, correct = false;
    float bpm = 96;
};
OmrState gO;

std::string baseNameOf(const std::string& p) {
    std::string n = p;
    if (size_t a = n.find_last_of("/\\"); a != std::string::npos) n = n.substr(a + 1);
    if (size_t d = n.find_last_of('.'); d != std::string::npos) n = n.substr(0, d);
    return n;
}

void makeTexture(PageState& P) {
    if (P.tex || !skeuo::createTexture || P.img.w <= 0) return;
    int f = std::max(1, P.img.w / kPreviewW);
    P.tw = P.img.w / f;
    P.th = P.img.h / f;
    std::vector<unsigned> rgba(size_t(P.tw) * size_t(P.th));
    for (int y = 0; y < P.th; ++y)
        for (int x = 0; x < P.tw; ++x) {
            int m = 255;
            for (int dy = 0; dy < f; ++dy)
                for (int dx = 0; dx < f; ++dx) m = std::min<int>(m, P.img.at(x * f + dx, y * f + dy));
            rgba[size_t(y) * size_t(P.tw) + size_t(x)] = 0xFF000000u | unsigned(m) << 16 | unsigned(m) << 8 | unsigned(m);
        }
    P.tex = skeuo::createTexture(rgba.data(), P.tw, P.th);
}

void ensureRendered(int i) {
    auto& P = gO.pages[size_t(i)];
    if (P.img.w > 0) return;
    if (gO.doc) P.img = gO.doc->render(i, kAnalyzeW);
    if (gO.doc && !gO.doc->error.empty()) gO.error = gO.doc->error;
}

// rendu des pages et reconnaissance : sur un fil séparé, avec l'écran de chargement (la fenêtre attend la fin)
void analyzeAll() {
    if (busy::active()) return;
    busy::run("Reconnaissance de la partition", [](busy::Progress& p) {
        int todo = 0, k = 0;
        for (auto& P : gO.pages) todo += P.use ? 1 : 0;
        for (size_t i = 0; i < gO.pages.size(); ++i) {
            auto& P = gO.pages[i];
            if (!P.use) continue;
            if (p.cancel) return;
            p.step("Page " + std::to_string(i + 1) + " : lecture des portées et des notes");
            p.value = float(k) / float(std::max(1, todo));
            ensureRendered(int(i));
            if (!P.analyzed) { P.res = omr::analyze(P.img); P.analyzed = true; }
            ++k;
        }
        p.step("Assemblage des parties");
        p.value = 1.f;
    }, [] {
        std::vector<omr::Page> res;
        for (auto& P : gO.pages)
            if (P.use && P.analyzed) res.push_back(P.res);
        gO.score = omr::assemble(res);
        gO.scored = true;
        gO.inst.assign(gO.score.parts.size(), 0);
        auto& v = catalog().instruments;
        for (size_t k = 0; k < gO.inst.size(); ++k)
            for (size_t i = 0; i < v.size(); ++i)
                if (v[i].id == "grand") gO.inst[k] = int(i);
    }, true);
}

void applyImport(App& a) {
    auto& S = gO.score;
    Project P = gO.replace ? Project{} : a.doc.P;
    if (gO.replace) { P.name = gO.name; P.tracks.clear(); }
    if (gO.replace) {
        P.bpm = std::round(gO.bpm);
        P.tsNum = S.tsNum;
        P.tsDen = S.tsDen;
        static const int majorPc[15] = {11, 6, 1, 8, 3, 10, 5, 0, 7, 2, 9, 4, 11, 6, 1};
        P.keyRoot = majorPc[std::clamp(S.keySharps, -7, 7) + 7];
        P.keyMode = "maj";
    }
    int changed = 0;
    static const char* clefName[3] = {"clé de sol", "clé de fa", "clé d'ut"};
    for (size_t pi = 0; pi < S.parts.size(); ++pi) {
        auto& notes = S.parts[pi];
        if (notes.empty()) continue;
        Track t;
        t.id = newId('t');
        t.name = gO.name + " — " + clefName[std::clamp(S.partClef[pi], 0, 2)];
        t.inst = catalog().instruments[size_t(std::clamp(gO.inst[pi], 0, int(catalog().instruments.size()) - 1))].id;
        Region r;
        r.id = newId('r');
        r.name = t.name;
        std::vector<audio::music::NoteIn> in;
        for (auto& n : notes) {
            r.notes.push_back({n.beat, n.beats, n.midi, n.vel});
            in.push_back({n.beat, n.beats, double(n.midi), n.vel});
        }
        if (gO.correct) {
            audio::music::Key k;
            static const int majorPc[15] = {11, 6, 1, 8, 3, 10, 5, 0, 7, 2, 9, 4, 11, 6, 1};
            k.tonic = majorPc[std::clamp(S.keySharps, -7, 7) + 7];
            auto res = audio::music::correct(in, audio::music::midiOptions(), &k);
            for (size_t i = 0; i < r.notes.size(); ++i) r.notes[i].m = res.pitch[i];
            changed += res.changed;
        }
        double end = 0;
        for (auto& n : r.notes) end = std::max(end, n.t + n.d);
        double bar = P.barBeats();
        r.len = std::max(bar, std::ceil(end / bar) * bar);
        r.ll = r.len;
        t.regions.push_back(r);
        P.tracks.push_back(t);
    }
    if (gO.replace) a.doc.setProject(P);
    else a.doc.edit("Importer une partition", [&](Project& Q) { Q = P; });
    a.notify("Partition importée : " + S.log + (gO.correct ? " — " + std::to_string(changed) + " note(s) corrigée(s)" : std::string()) + ".");
    gO.open = false;
}
}  // namespace

void openOmr(const std::string& path) {
    gO = OmrState{};
    gO.path = path;
    gO.name = baseNameOf(path);
    std::ifstream f(
#ifdef _WIN32
        std::filesystem::path(std::u8string(path.begin(), path.end())),
#else
        path,
#endif
        std::ios::binary);
    std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(f)), {});
    if (bytes.empty()) { app().notify("Fichier illisible."); return; }
    bool isPdf = bytes.size() > 4 && std::search(bytes.begin(), bytes.begin() + std::ptrdiff_t(std::min<size_t>(bytes.size(), 1024)), "%PDF", "%PDF" + 4) !=
                                         bytes.begin() + std::ptrdiff_t(std::min<size_t>(bytes.size(), 1024));
    try {
        if (isPdf) {
            gO.doc = std::make_unique<omr::pdf::Document>();
            if (!gO.doc->open(std::move(bytes))) { app().notify("PDF : " + gO.doc->error); return; }
            gO.pages.resize(size_t(gO.doc->pageCount()));
        } else {
            gO.pages.resize(1);
            omr::Gray g = omr::decodeImage(bytes);
            // ramène l'image à la largeur d'analyse (les petites restent telles quelles)
            if (g.w > kAnalyzeW * 3 / 2) {
                int f2 = (g.w + kAnalyzeW - 1) / kAnalyzeW;
                omr::Gray s;
                s.w = g.w / f2;
                s.h = g.h / f2;
                s.px.resize(size_t(s.w) * size_t(s.h));
                for (int y = 0; y < s.h; ++y)
                    for (int x = 0; x < s.w; ++x) {
                        int sum = 0;
                        for (int dy = 0; dy < f2; ++dy)
                            for (int dx = 0; dx < f2; ++dx) sum += g.at(x * f2 + dx, y * f2 + dy);
                        s.px[size_t(y) * size_t(s.w) + size_t(x)] = uint8_t(sum / (f2 * f2));
                    }
                g = std::move(s);
            }
            gO.pages[0].img = std::move(g);
        }
    } catch (const std::exception& e) {
        app().notify(std::string("Partition illisible : ") + e.what());
        return;
    }
    gO.bpm = float(app().doc.P.bpm);
    gO.open = true;
}

void omrTestAction(App& a, int what) {
    if (!gO.open) return;
    if (what == 0) analyzeAll();
    else if (gO.scored) applyImport(a);
}

void omrWindow(App& a) {
    if (!gO.open) return;
    float s = theme().scale;
    ImGui::SetNextWindowSize(ImVec2(1100 * s, 760 * s), ImGuiCond_Appearing);
    ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(ImVec2(vp->WorkPos.x + vp->WorkSize.x / 2, vp->WorkPos.y + vp->WorkSize.y / 2), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::Begin("Importer une partition###omr", &gO.open, ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings);
    int np = int(gO.pages.size());
    gO.view = std::clamp(gO.view, 0, std::max(0, np - 1));
    // ---- colonne de gauche : réglages
    ImGui::BeginChild("##omrL", ImVec2(330 * s, 0));
    ImGui::TextUnformatted(gO.name.c_str());
    ImGui::TextDisabled("%d page(s)", np);
    if (!gO.error.empty()) ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(col::orange), "%s", gO.error.c_str());
    ImGui::SeparatorText("Pages");
    ImGui::BeginChild("##pg", ImVec2(0, std::min(np, 8) * 26 * s + 6 * s));
    for (int i = 0; i < np; ++i) {
        ImGui::PushID(i);
        bool u = gO.pages[size_t(i)].use;
        if (ImGui::Checkbox("##u", &u)) { gO.pages[size_t(i)].use = u; gO.scored = false; }
        ImGui::SameLine();
        char lab[48];
        std::snprintf(lab, sizeof lab, "Page %d%s", i + 1, gO.pages[size_t(i)].analyzed ? "  ✓" : "");
        if (ImGui::Selectable(lab, gO.view == i)) gO.view = i;
        ImGui::PopID();
    }
    ImGui::EndChild();
    if (skeuo::glossButton("ana", ICON_SPARK "  Reconnaître", !gO.scored, ImVec2(ImGui::GetContentRegionAvail().x, 30 * s))) analyzeAll();
    if (gO.scored) {
        auto& S = gO.score;
        ImGui::SeparatorText("Résultat");
        ImGui::TextWrapped("%s", S.log.c_str());
        for (int i = 0; i < np; ++i)
            if (gO.pages[size_t(i)].analyzed && gO.pages[size_t(i)].use) ImGui::TextDisabled("p.%d : %s", i + 1, gO.pages[size_t(i)].res.log.c_str());
        ImGui::SeparatorText("Instruments");
        auto& v = catalog().instruments;
        for (size_t k = 0; k < S.parts.size(); ++k) {
            ImGui::PushID(int(k));
            static const char* cl[3] = {"Sol", "Fa", "Ut"};
            ImGui::AlignTextToFramePadding();
            ImGui::Text("%s · %zu notes", cl[std::clamp(S.partClef[k], 0, 2)], S.parts[k].size());
            ImGui::SameLine(150 * s);
            ImGui::SetNextItemWidth(-1);
            int& idx = gO.inst[k];
            if (ImGui::BeginCombo("##i", v.empty() ? "" : v[size_t(std::clamp(idx, 0, int(v.size()) - 1))].name.c_str())) {
                for (size_t i = 0; i < v.size(); ++i)
                    if (ImGui::Selectable(v[i].name.c_str(), int(i) == idx)) idx = int(i);
                ImGui::EndCombo();
            }
            ImGui::PopID();
        }
        ImGui::SeparatorText("Options");
        int rep = gO.replace ? 1 : 0;
        if (ImGui::RadioButton("Nouveau projet", rep == 1)) gO.replace = true;
        ImGui::SameLine();
        if (ImGui::RadioButton("Ajouter", rep == 0)) gO.replace = false;
        ImGui::BeginDisabled(!gO.replace);
        ImGui::SetNextItemWidth(140 * s);
        ImGui::DragFloat("Tempo (BPM)", &gO.bpm, 0.5f, 30, 260, "%.0f");
        ImGui::EndDisabled();
        ImGui::Checkbox("Corriger les fausses notes (armure)", &gO.correct);
        ImGui::Dummy(ImVec2(1, 4 * s));
        bool any = false;
        for (auto& p : S.parts) any = any || !p.empty();
        ImGui::BeginDisabled(!any);
        if (skeuo::glossButton("imp", ICON_CHECK "  Importer", true, ImVec2(ImGui::GetContentRegionAvail().x, 30 * s))) applyImport(a);
        ImGui::EndDisabled();
    }
    ImGui::EndChild();
    ImGui::SameLine();
    // ---- aperçu de la page avec les éléments reconnus
    ImGui::BeginChild("##omrR", ImVec2(0, 0), ImGuiChildFlags_Borders, ImGuiWindowFlags_HorizontalScrollbar);
    if (np > 0) {
        ensureRendered(gO.view);
        auto& P = gO.pages[size_t(gO.view)];
        makeTexture(P);
        float avail = ImGui::GetContentRegionAvail().x;
        float sc = P.tw > 0 ? avail / float(P.tw) : 1;
        ImVec2 p0 = ImGui::GetCursorScreenPos();
        if (P.tex) ImGui::Image(P.tex, ImVec2(P.tw * sc, P.th * sc));
        else ImGui::Dummy(ImVec2(avail, avail * 1.4f));
        if (P.analyzed && P.img.w > 0) {
            ImDrawList* dl = ImGui::GetWindowDrawList();
            float k = avail / float(P.img.w);
            auto X = [&](double x) { return p0.x + float(x) * k; };
            auto Y = [&](double y) { return p0.y + float(y) * k; };
            for (auto& st : P.res.staves) {
                dl->AddRect(ImVec2(X(st.x0), Y(st.top() - 1)), ImVec2(X(st.x1), Y(st.bottom() + 1)), IM_COL32(10, 132, 255, 140), 0, 0, 1.5f);
                dl->AddLine(ImVec2(X(st.headerEnd), Y(st.top() - st.d)), ImVec2(X(st.headerEnd), Y(st.bottom() + st.d)), IM_COL32(48, 209, 88, 160), 1.5f);
            }
            for (auto& b : P.res.bars) {
                auto& st = P.res.staves[size_t(b.staff)];
                dl->AddLine(ImVec2(X(b.x), Y(st.top() - st.d * 0.6)), ImVec2(X(b.x), Y(st.bottom() + st.d * 0.6)), IM_COL32(255, 159, 10, 220), 2.f);
            }
            static const char* nm[12] = {"do", "do♯", "ré", "mi♭", "mi", "fa", "fa♯", "sol", "la♭", "la", "si♭", "si"};
            for (auto& h : P.res.heads) {
                float r = float(P.res.staves[size_t(h.staff)].d * 0.6) * k;
                ImU32 c = h.acc ? IM_COL32(255, 55, 95, 230) : IM_COL32(10, 132, 255, 230);
                dl->AddCircle(ImVec2(X(h.x), Y(h.y)), r + 2, c, 0, 2.f);
                char lab[24];
                std::snprintf(lab, sizeof lab, "%s%d", nm[h.midi % 12], h.midi / 12 - 1);
                dl->AddText(theme().f.small, theme().f.small->FontSize, ImVec2(X(h.x) - r, Y(h.y) + r + 2), c, lab);
            }
            for (auto& rr : P.res.rests) {
                float r = float(P.res.staves[size_t(rr.staff)].d * 0.8) * k;
                dl->AddRect(ImVec2(X(rr.x) - r, Y(rr.y) - r), ImVec2(X(rr.x) + r, Y(rr.y) + r), IM_COL32(94, 92, 230, 220), 2, 0, 2.f);
            }
        }
    }
    ImGui::EndChild();
    ImGui::End();
}

}  // namespace sq

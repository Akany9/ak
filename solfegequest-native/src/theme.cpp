#include "theme.hpp"

#include <cmath>
#include <cstring>
#include <string>
#include <vector>
#include <algorithm>
#include <cctype>

#include "../third_party/imgui/imgui_internal.h"
#ifdef IMGUI_ENABLE_FREETYPE
#include "../third_party/imgui/misc/freetype/imgui_freetype.h"
#endif

#include "assets.hpp"
#include "icons.hpp"
#include "svgicons.hpp"

namespace sq {

Theme& theme() {
    static Theme t;
    return t;
}

static ImFont* addFont(Asset a, float size, bool withIcons, const ImWchar* ranges) {
    bool symbols = a != Asset::Bravura;
    ImGuiIO& io = ImGui::GetIO();
    Blob b = asset(a);
    ImFontConfig cfg;
    cfg.FontDataOwnedByAtlas = false;  // données embarquées dans l'exécutable
    // netteté : FreeType avec hinting léger (calage vertical sur la grille, formes conservées), glyphes calés
    // sur les pixels et rastérisés à la taille exacte d'affichage ; Bravura (symboles musicaux) sans hinting
    cfg.OversampleH = 1;
    cfg.OversampleV = 1;
    cfg.PixelSnapH = a != Asset::Bravura;
    size = std::round(size);
#ifdef IMGUI_ENABLE_FREETYPE
    cfg.FontBuilderFlags = a == Asset::Bravura ? ImGuiFreeTypeBuilderFlags_NoHinting : ImGuiFreeTypeBuilderFlags_LightHinting;
    cfg.RasterizerMultiply = a == Asset::Bravura ? 1.0f : size < 14 ? 1.18f : size < 20 ? 1.08f : 1.0f;   // petits corps plus contrastés
#else
    cfg.OversampleH = a == Asset::Bravura ? 2 : 1;
#endif
    ImFont* f = io.Fonts->AddFontFromMemoryTTF(const_cast<uint8_t*>(b.data), int(b.size), size, &cfg, ranges);
    if (symbols) {
        // ♭ ♮ ♯ et flèches (DejaVu Sans), absents d'Inter et de Fraunces
        static const ImWchar symRanges[] = {0x0391, 0x03C9, 0x25A0, 0x25FF, 0x2713, 0x2717, 0x02B0, 0x02E4, 0x1D2C, 0x1D6A, 0x2070, 0x209C, 0x2022, 0x2026, 0x2190, 0x21BB, 0x2248, 0x2248, 0x2264, 0x2265, 0x266D, 0x266F, 0};
        Blob sb = asset(Asset::Symbols);
        ImFontConfig sc;
        sc.FontDataOwnedByAtlas = false;
        sc.MergeMode = true;
        sc.OversampleH = 1;
        sc.PixelSnapH = true;
        sc.FontBuilderFlags = cfg.FontBuilderFlags;
        sc.RasterizerMultiply = cfg.RasterizerMultiply;
        io.Fonts->AddFontFromMemoryTTF(const_cast<uint8_t*>(sb.data), int(sb.size), size, &sc, symRanges);
    }
    // icônes SVG : glyphes rastérisés pixel pour pixel à cette taille (voir svgicons.cpp)
    if (withIcons) svg::addToFont(f, size);
    return f;
}

namespace {
struct FontInfo { Asset a; float base; bool icons; };
struct Extra { Asset a; float base; bool icons; ImFont* f; };
std::vector<std::pair<ImFont*, FontInfo>> gInfo;   // police chargée → famille et taille de base (sans échelle)
std::vector<Extra> gExtra;                         // tailles exactes demandées (texte agrandi ou réduit)
}  // namespace

ImFont* Theme::sized(ImFont* base, float px) {
    if (!base || std::fabs(px - base->FontSize) < 0.5f) return base;
    const FontInfo* fi = nullptr;
    for (auto& [f, i] : gInfo) if (f == base) { fi = &i; break; }
    if (!fi) return nullptr;
    float b = std::round(px / scale * 2) / 2;   // demi-pixel près, indépendant de l'échelle
    for (auto& e : gExtra) if (e.a == fi->a && e.base == b) return e.f;
    if (gExtra.size() < 48) { gExtra.push_back({fi->a, b, fi->icons, nullptr}); fontsDirty = true; }
    return nullptr;
}

void sharpText(ImDrawList* dl, ImFont* font, float size, ImVec2 pos, ImU32 col, const char* b, const char* e, float wrap) {
    ImFont* f = theme().sized(font, size);
    if (f) dl->AddText(f, f->FontSize, pos, col, b, e, wrap);
    else dl->AddText(font, size, pos, col, b, e, wrap);
}

void Theme::buildFonts() {
    ImGuiIO& io = ImGui::GetIO();
    io.Fonts->Clear();
    gInfo.clear();
    static const ImWchar latin[] = {0x0020, 0x00FF, 0x0100, 0x017F, 0x2000, 0x206F, 0x2190, 0x21FF, 0x2190, 0x2199, 0x266D, 0x266F, 0x2212, 0x2212, 0x2248, 0x2248, 0x2264, 0x2265, 0x02B0, 0x02E4, 0x1D2C, 0x1D6A, 0x2070, 0x209C, 0x0391, 0x03C9, 0x25A0, 0x25FF, 0x2713, 0x2717, 0};
    static const ImWchar smufl[] = {0xE000, 0xF8FF, 0};
    float s = scale;
    auto add = [&](Asset a, float base, bool icons) {
        ImFont* r = addFont(a, base * s, icons, latin);
        gInfo.push_back({r, {a, base, icons}});
        return r;
    };
    f.ui = add(Asset::Inter, 15, true);
    f.bold = add(Asset::InterSemiBold, 15, true);
    f.small = add(Asset::Inter, 13, true);
    f.big = add(Asset::InterSemiBold, 22, true);
    f.tiny = add(Asset::InterSemiBold, 11, false);
    f.title = add(Asset::Fraunces, 26, false);
    f.hero = add(Asset::Fraunces, 46, false);
    for (auto& e : gExtra) e.f = add(e.a, e.base, e.icons);
    f.icons = f.ui;  // les grandes icônes sont tracées en vectoriel (svg::draw)
    // Bravura : ascendant + descendant = 4,024 cadratins ; cadratin visé = 4 interlignes de 9 px
    f.music = addFont(Asset::Bravura, 36 * s * 4.024f, false, smufl);
    io.FontDefault = f.ui;
    io.Fonts->Build();
    svg::rasterizePending();
    fontsDirty = false;
    applyStyle();
}

void Theme::setAccent(ImU32 c) {
    col::accent = c;
    ImVec4 v = ImGui::ColorConvertU32ToFloat4(c);
    col::accentHi = ImGui::ColorConvertFloat4ToU32(ImVec4(std::min(1.f, v.x + 0.12f), std::min(1.f, v.y + 0.12f), std::min(1.f, v.z + 0.12f), 1));
    if (!ImGui::GetCurrentContext()) return;
    ImVec4* k = ImGui::GetStyle().Colors;
    for (ImGuiCol i : {ImGuiCol_SeparatorHovered, ImGuiCol_SeparatorActive, ImGuiCol_ResizeGripHovered, ImGuiCol_ResizeGripActive,
                       ImGuiCol_TabSelectedOverline, ImGuiCol_PlotHistogram, ImGuiCol_NavHighlight})
        k[i] = v;
    k[ImGuiCol_DockingPreview] = ImVec4(v.x, v.y, v.z, 0.35f);
    k[ImGuiCol_TextSelectedBg] = ImVec4(v.x, v.y, v.z, 0.3f);
    k[ImGuiCol_SliderGrab] = ImVec4(1, 1, 1, 1);
}

void Theme::applyStyle() {
    ImGuiStyle st;
    ImGui::StyleColorsDark(&st);
    st.WindowRounding = Theme::kRadius;   // un seul rayon pour toutes les fenêtres (macOS 27)
    st.ChildRounding = Theme::kRadius;
    st.FrameRounding = 8;
    st.PopupRounding = Theme::kRadius;
    st.GrabRounding = 8;
    st.TabRounding = 8;
    st.ScrollbarRounding = 8;
    st.WindowBorderSize = 1;
    st.FrameBorderSize = 1;   // liseré du verre (couleur ImGuiCol_Border)
    st.PopupBorderSize = 1;
    st.WindowPadding = ImVec2(10, 10);
    st.FramePadding = ImVec2(9, 5);
    st.ItemSpacing = ImVec2(8, 6);
    st.ItemInnerSpacing = ImVec2(6, 5);
    st.ScrollbarSize = 11;
    st.GrabMinSize = 10;
    st.TabBarBorderSize = 1;
    st.DockingSeparatorSize = 3;
    st.WindowTitleAlign = ImVec2(0.0f, 0.5f);
    st.WindowMenuButtonPosition = ImGuiDir_None;
    auto c = [](ImU32 u) { return ImGui::ColorConvertU32ToFloat4(u); };
    ImVec4* k = st.Colors;
    k[ImGuiCol_Text] = c(col::ink);
    k[ImGuiCol_TextDisabled] = c(col::ink3);
    k[ImGuiCol_WindowBg] = c(col::panel);
    k[ImGuiCol_ChildBg] = c(IM_COL32(0, 0, 0, 0));
    k[ImGuiCol_PopupBg] = c(col::rgb(44, 44, 46, 250));
    k[ImGuiCol_Border] = c(col::border);
    k[ImGuiCol_BorderShadow] = c(IM_COL32(0, 0, 0, 0));
    // Champs en verre (Logic Pro / liquid glass) : fond translucide, liseré fin, plus clair au survol
    k[ImGuiCol_FrameBg] = c(col::rgb(255, 255, 255, 13));
    k[ImGuiCol_FrameBgHovered] = c(col::rgb(255, 255, 255, 22));
    k[ImGuiCol_FrameBgActive] = c(col::rgb(255, 255, 255, 30));
    k[ImGuiCol_TitleBg] = c(col::rgb(30, 30, 33));
    k[ImGuiCol_TitleBgActive] = c(col::rgb(40, 40, 44));
    k[ImGuiCol_TitleBgCollapsed] = c(col::rgb(30, 30, 33));
    k[ImGuiCol_MenuBarBg] = c(col::bg1);
    k[ImGuiCol_ScrollbarBg] = c(IM_COL32(0, 0, 0, 0));
    k[ImGuiCol_ScrollbarGrab] = c(col::rgb(255, 255, 255, 40));
    k[ImGuiCol_ScrollbarGrabHovered] = c(col::rgb(255, 255, 255, 70));
    k[ImGuiCol_ScrollbarGrabActive] = c(col::rgb(255, 255, 255, 100));
    k[ImGuiCol_CheckMark] = c(col::ink);
    k[ImGuiCol_SliderGrab] = c(col::rgb(229, 229, 234));
    k[ImGuiCol_SliderGrabActive] = c(col::rgb(255, 255, 255));
    k[ImGuiCol_Button] = c(col::rgb(255, 255, 255, 20));
    k[ImGuiCol_ButtonHovered] = c(col::rgb(255, 255, 255, 34));
    k[ImGuiCol_ButtonActive] = c(col::rgb(255, 255, 255, 48));
    k[ImGuiCol_Header] = c(col::rgb(255, 255, 255, 18));
    k[ImGuiCol_HeaderHovered] = c(col::rgb(255, 255, 255, 30));
    k[ImGuiCol_HeaderActive] = c(col::rgb(255, 255, 255, 40));
    k[ImGuiCol_Separator] = c(col::sep);
    k[ImGuiCol_SeparatorHovered] = c(col::accent);
    k[ImGuiCol_SeparatorActive] = c(col::accent);
    k[ImGuiCol_ResizeGrip] = c(col::rgb(255, 255, 255, 20));
    k[ImGuiCol_ResizeGripHovered] = c(col::accent);
    k[ImGuiCol_ResizeGripActive] = c(col::accent);
    // onglets façon FL Studio : verre discret, onglet choisi plus clair avec liseré d'accent en haut
    k[ImGuiCol_Tab] = c(col::rgb(255, 255, 255, 8));
    k[ImGuiCol_TabHovered] = c(col::rgb(255, 255, 255, 30));
    k[ImGuiCol_TabSelected] = c(col::rgb(255, 255, 255, 42));
    k[ImGuiCol_TabSelectedOverline] = c(col::accent);
    k[ImGuiCol_TabDimmed] = c(col::rgb(255, 255, 255, 6));
    k[ImGuiCol_TabDimmedSelected] = c(col::rgb(255, 255, 255, 26));
    k[ImGuiCol_TabDimmedSelectedOverline] = c(col::rgb(0, 0, 0, 0));
    k[ImGuiCol_DockingPreview] = c(col::rgb(10, 132, 255, 90));
    k[ImGuiCol_DockingEmptyBg] = c(col::bg0);
    k[ImGuiCol_PlotHistogram] = c(col::accent);
    k[ImGuiCol_TextSelectedBg] = c(col::rgb(10, 132, 255, 80));
    k[ImGuiCol_NavHighlight] = c(col::accent);
    k[ImGuiCol_ModalWindowDimBg] = c(col::rgb(0, 0, 0, 120));
    st.ScaleAllSizes(scale);
    ImGui::GetStyle() = st;
    setAccent(col::accent);
}

void gradientRect(ImDrawList* dl, ImVec2 a, ImVec2 b, ImU32 top, ImU32 bottom, float rounding) {
    // rectangle arrondi puis dégradé vertical appliqué aux sommets (pas de bandes)
    int v0 = dl->VtxBuffer.Size;
    dl->AddRectFilled(a, b, top, rounding);
    int v1 = dl->VtxBuffer.Size;
    ImGui::ShadeVertsLinearColorGradientKeepAlpha(dl, v0, v1, ImVec2(a.x, a.y), ImVec2(a.x, b.y), top | IM_COL32_A_MASK, bottom | IM_COL32_A_MASK);
}

void tooltip(const char* text) {
    if (text && *text && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort | ImGuiHoveredFlags_AllowWhenDisabled)) ImGui::SetTooltip("%s", text);
}

static bool isIcon(unsigned cp) { return cp >= 0xEA00 && cp < 0xEB00; }

// mesure avec la police réellement dessinée par sharpText (rastérisée à la taille exacte : avances arrondies au pixel)
static ImVec2 textSizeSharp(ImFont* f, float fs, const char* a, const char* b) {
    if (a >= b) return ImVec2(0, 0);
    ImFont* sf = theme().sized(f, fs);
    return sf ? sf->CalcTextSizeA(sf->FontSize, FLT_MAX, 0, a, b) : f->CalcTextSizeA(fs, FLT_MAX, 0, a, b);
}

ImVec2 labelSize(const char* label, const char* end) {
    if (!end) end = ImGui::FindRenderedTextEnd(label);
    ImFont* f = ImGui::GetFont();
    float fs = ImGui::GetFontSize();
    unsigned cp = 0;
    int n = label < end ? ImTextCharFromUtf8(&cp, label, end) : 0;
    const ImFontGlyph* g = n && isIcon(cp) ? f->FindGlyph(ImWchar(cp)) : nullptr;
    if (!g) return textSizeSharp(f, fs, label, end);
    float k = fs / f->FontSize;
    ImVec2 rs = textSizeSharp(f, fs, label + n, end);
    return ImVec2((g->X1 - g->X0) * k + rs.x, fs);
}

void drawLabel(ImDrawList* dl, ImVec2 c, ImU32 col, const char* label, const char* end, ImU32 shadow) {
    if (!end) end = ImGui::FindRenderedTextEnd(label);
    if (label >= end) return;
    ImFont* f = ImGui::GetFont();
    float fs = ImGui::GetFontSize();
    auto put = [&](ImVec2 p, const char* a, const char* b) {
        if (shadow) sharpText(dl, f, fs, ImVec2(p.x, p.y + 1), shadow, a, b);
        sharpText(dl, f, fs, p, col, a, b);
    };
    unsigned cp = 0;
    int n = ImTextCharFromUtf8(&cp, label, end);
    const ImFontGlyph* g = isIcon(cp) ? f->FindGlyph(ImWchar(cp)) : nullptr;
    if (!g) {
        ImVec2 ts = textSizeSharp(f, fs, label, end);
        put(ImVec2(std::round(c.x - ts.x / 2), std::round(c.y - fs / 2)), label, end);
        return;
    }
    float k = fs / f->FontSize;
    const char* rest = label + n;
    float iw = (g->X1 - g->X0) * k;
    ImVec2 rs = textSizeSharp(f, fs, rest, end);
    float x0 = c.x - (iw + rs.x) / 2;
    float ty = std::round(c.y - fs / 2);
    // icône seule : centre exact ; avec texte : centre optique des minuscules et capitales (≈ 54 % de la ligne)
    float iy = rest < end ? ty + fs * 0.54f : c.y;
    put(ImVec2(std::round(x0 - g->X0 * k), std::round(iy - (g->Y0 + g->Y1) * 0.5f * k)), label, rest);
    if (rest < end) put(ImVec2(std::round(x0 + iw), ty), rest, end);
}

bool iconButton(const char* id, const char* icon, const char* tip, bool active, ImVec2 size) {
    ImGui::PushID(id);
    float h = ImGui::GetFrameHeight();
    if (size.x <= 0) size = ImVec2(h, h);
    if (active) {
        ImGui::PushStyleColor(ImGuiCol_Button, ImGui::ColorConvertU32ToFloat4(col::accent));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImGui::ColorConvertU32ToFloat4(col::accentHi));
    }
    bool r = ImGui::Button("##ib", size);
    {
        ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
        drawLabel(ImGui::GetWindowDrawList(), ImVec2((a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f), ImGui::GetColorU32(ImGuiCol_Text), icon);
    }
    if (active) ImGui::PopStyleColor(2);
    tooltip(tip);
    ImGui::PopID();
    return r;
}

bool pillButton(const char* label, bool active, const char* tip) {
    if (active) {
        ImGui::PushStyleColor(ImGuiCol_Button, ImGui::ColorConvertU32ToFloat4(col::segOn));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImGui::ColorConvertU32ToFloat4(col::rgb(112, 112, 116)));
    } else {
        ImGui::PushStyleColor(ImGuiCol_Button, ImGui::ColorConvertU32ToFloat4(col::seg));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImGui::ColorConvertU32ToFloat4(col::ctl));
    }
    const char* le = ImGui::FindRenderedTextEnd(label);
    ImVec2 ls = labelSize(label, le);
    ImVec2 pad = ImGui::GetStyle().FramePadding;
    ImGui::PushID(label);
    bool r = ImGui::Button("##pill", ImVec2(std::round(ls.x + pad.x * 2), ImGui::GetFrameHeight()));
    ImGui::PopID();
    ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
    drawLabel(ImGui::GetWindowDrawList(), ImVec2((a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f), ImGui::GetColorU32(ImGuiCol_Text), label, le);
    ImGui::PopStyleColor(2);
    tooltip(tip);
    return r;
}

void sectionLabel(const char* text) {
    ImGui::PushFont(theme().f.small);
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(col::ink3));
    ImGui::TextUnformatted(text);
    ImGui::PopStyleColor();
    ImGui::PopFont();
}

float centeredText(ImDrawList* dl, ImFont* font, float size, float cx, float y, float wrap, ImU32 col, const char* text) {
    const char* p = text;
    const char* end = text + std::strlen(text);
    float lineH = size * 1.32f, y0 = y;
    while (p < end) {
        const char* e = font->CalcWordWrapPositionA(size / font->FontSize, p, end, wrap);
        if (e == p) e = p + 1;
        const char* le = e;
        while (le > p && (le[-1] == ' ' || le[-1] == '\n')) --le;
        ImVec2 sz = font->CalcTextSizeA(size, FLT_MAX, 0, p, le);
        sharpText(dl, font, size, ImVec2(std::round(cx - sz.x / 2), std::round(y)), col, p, le);
        y += lineH;
        p = e;
        while (p < end && (*p == ' ' || *p == '\n')) ++p;
    }
    return y - y0;
}


// ------------------------------------------------------------------ texte enrichi
namespace {
struct Run { std::string t; bool b = false, i = false, sm = false, sup = false, br = false; };
std::string entity(const std::string& e) {
    if (e == "nbsp") return "\xC2\xA0";
    if (e == "lt") return "<";
    if (e == "gt") return ">";
    if (e == "amp") return "&";
    if (e == "quot") return "\"";
    if (e == "thinsp" || e == "#8201") return "\xE2\x80\x89";
    return "";
}
std::vector<Run> parseRich(const std::string& h) {
    std::vector<Run> out;
    Run cur;
    int b = 0, it = 0, sm = 0, sup = 0;
    auto flush = [&]() {
        if (!cur.t.empty()) out.push_back(cur);
        cur = Run{};
        cur.b = b > 0; cur.i = it > 0; cur.sm = sm > 0; cur.sup = sup > 0;
    };
    for (size_t i = 0; i < h.size();) {
        char c = h[i];
        if (c == '<') {
            size_t e = h.find('>', i);
            if (e == std::string::npos) { cur.t += c; ++i; continue; }
            std::string tag = h.substr(i + 1, e - i - 1);
            bool close = !tag.empty() && tag[0] == '/';
            std::string name;
            for (size_t k = close ? 1 : 0; k < tag.size() && std::isalnum(static_cast<unsigned char>(tag[k])); ++k) name += char(std::tolower(static_cast<unsigned char>(tag[k])));
            flush();
            int d = close ? -1 : 1;
            if (name == "b" || name == "strong") b = std::max(0, b + d);
            else if (name == "i" || name == "em") it = std::max(0, it + d);
            else if (name == "small") sm = std::max(0, sm + d);
            else if (name == "sup") sup = std::max(0, sup + d);
            else if (name == "br") { Run r; r.br = true; out.push_back(r); }
            cur.b = b > 0; cur.i = it > 0; cur.sm = sm > 0; cur.sup = sup > 0;
            i = e + 1;
            continue;
        }
        if (c == '&') {
            size_t e = h.find(';', i);
            if (e != std::string::npos && e - i < 10) {
                cur.t += entity(h.substr(i + 1, e - i - 1));
                i = e + 1;
                continue;
            }
        }
        cur.t += c;
        ++i;
    }
    flush();
    return out;
}
}  // namespace

std::string stripTags(const std::string& html) {
    std::string r;
    for (auto& x : parseRich(html)) r += x.br ? " " : x.t;
    return r;
}

float richText(const std::string& html, float wrap, ImU32 col, float scale, bool center) {
    ImVec2 p0 = ImGui::GetCursorScreenPos();
    float w = 0;
    float h = richTextAt(ImGui::GetWindowDrawList(), p0, html, wrap, col, scale, center, &w);
    ImGui::Dummy(ImVec2(wrap > 0 ? wrap : std::max(1.f, w), h));
    return h;
}

float richTextAt(ImDrawList* dl, ImVec2 p0, const std::string& html, float wrap, ImU32 col, float scale, bool center, float* widthOut) {
    std::vector<Run> runs = parseRich(html);
    ImFont* fu = theme().f.ui;
    ImFont* fb = theme().f.bold;
    ImFont* fs = theme().f.small;
    float base = fu->FontSize * scale;
    float lineH = base * 1.45f;
    // découpe en mots (avec leurs espaces) puis en lignes
    struct W { std::string t; ImFont* f; float size; ImU32 c; float w; bool sup; bool br; bool space; };
    std::vector<W> words;
    for (auto& r : runs) {
        if (r.br) { words.push_back({"", fu, base, col, 0, false, true, false}); continue; }
        ImFont* f = r.sm ? fs : r.b ? fb : fu;
        float size = r.sm || r.sup ? base * 0.8f : base;
        ImU32 c = r.sm ? ((col & 0x00ffffff) | (150u << 24)) : r.i ? ((col & 0x00ffffff) | (215u << 24)) : col;
        std::string w;
        auto push = [&](bool sp) {
            if (w.empty()) return;
            words.push_back({w, f, size, c, f->CalcTextSizeA(size, FLT_MAX, 0, w.c_str()).x, r.sup, false, sp});
            w.clear();
        };
        for (size_t i = 0; i < r.t.size(); ++i) {
            char ch = r.t[i];
            if (ch == ' ' || ch == '\n') { w += ' '; push(true); }
            else w += ch;
        }
        push(false);
    }
    std::vector<std::vector<const W*>> lines(1);
    std::vector<float> lw(1, 0);
    for (auto& w : words) {
        if (w.br) { lines.emplace_back(); lw.push_back(0); continue; }
        if (wrap > 0 && lw.back() + w.w > wrap && !lines.back().empty()) { lines.emplace_back(); lw.push_back(0); }
        lines.back().push_back(&w);
        lw.back() += w.w;
    }
    float y = p0.y;
    for (size_t l = 0; l < lines.size(); ++l) {
        float x = p0.x + (center && wrap > 0 ? std::round((wrap - lw[l]) / 2) : 0);
        for (const W* w : lines[l]) {
            float yy = y + (lineH - base) * 0.5f + (base - w->size) * (w->sup ? 0.f : 0.75f) - (w->sup ? base * 0.15f : 0);
            if (dl) sharpText(dl, w->f, w->size, ImVec2(std::round(x), std::round(yy)), w->c, w->t.c_str());
            x += w->w;
        }
        y += lineH;
    }
    if (widthOut) *widthOut = lw.empty() ? 0 : *std::max_element(lw.begin(), lw.end());
    return y - p0.y;
}

}  // namespace sq

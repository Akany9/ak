// Écrans de la version 1.6 en C++ natif : barre du haut, transport, accueil en carrousel,
// Éducation (programme, chapitres, glossaire), Studio (barre latérale, console, vumètres), Composition.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cctype>
#include <cstring>

#include "montage_ui.hpp"
#include "../third_party/imgui/imgui_internal.h"
#include "app.hpp"
#include "inst_art.hpp"
#include "importers.hpp"
#include "midi_out.hpp"
#include "midi_file_ui.hpp"
#include "audio.hpp"
#include "catalog.hpp"
#include "edu.hpp"
#include "icons.hpp"
#include "resource_ids.h"
#include "skeuo.hpp"
#include "svgicons.hpp"
#include "theme.hpp"
#include "util.hpp"

namespace sq {

// ============================================================================ accueil (tableau de bord)
// Direction artistique : verre fumé chaud, typographie sobre, cartes de données vivantes (progression, niveau,
// projet), tuiles hautes en dégradé de couleur avec l'illustration 3D, la donnée qui compte et un bouton rond.
namespace {

struct HomeTile {
    int sec;              // 0 Éducation, 1 Studio, 2 Composition
    int art;              // illustration (art::Home)
    const char* title;
    const char* desc;
};
const char* kSecName[] = {"Éducation", "Studio", "Composition"};
const HomeTile kTiles[] = {
    {0, 3, "Cours", "75 leçons en 11 chapitres, de la portée aux accords."},
    {0, 4, "Exercices", "Lecture, dictées, intervalles, rythmes : entraînement chronométré."},
    {0, 5, "Outils", "Cercle des quintes, métronome, accordeur, gammes."},
    {0, 6, "Partitions", "Morceaux du domaine public à lire et écouter."},
    {0, 7, "Glossaire", "Tous les termes du solfège, expliqués simplement."},
    {1, 8, "Instruments", "Piano, cordes, vents, synthés, chœur : jouez-les."},
    {1, 9, "Pédalier", "Pédales d'effet et amplis à brancher en chaîne."},
    {1, 10, "Enregistreur", "Micro, niveau, prises et export audio."},
    {1, 11, "Rythmes", "Boîte à rythmes à 16 pas et styles prêts à jouer."},
    {1, 12, "Console", "Tranches, départs, effets et bus de mixage."},
    {2, 13, "Pistes", "Régions, boucles, batteur et automation."},
    {2, 14, "Piano roll", "Dessinez les notes, vélocités et courbes."},
    {2, 15, "Partition", "Saisie sur portée, export SVG, PNG, MusicXML."},
    {2, 16, "Mixeur", "Volume, panoramique, effets par piste."},
    {2, 17, "Accords", "Grilles d'accords et progressions jouées."},
};

// dégradé vertical à plusieurs arrêts dans un rectangle arrondi : bandes horizontales (ImGui n'interpole
// qu'entre les sommets, un seul rectangle arrondi ne donnerait qu'un dégradé linéaire coin à coin)
template <class F>
void vgrad(ImDrawList* dl, ImVec2 a, ImVec2 b, float r, F colAt) {
    a.y = std::round(a.y); b.y = std::round(b.y); r = std::round(r);
    const float h = b.y - a.y;
    const int n = 28;
    auto cy = [&](float y) { return colAt(std::clamp((y - a.y) / h, 0.f, 1.f)); };
    // bande haute et bande basse arrondies
    int v0 = dl->VtxBuffer.Size;
    dl->AddRectFilled(a, ImVec2(b.x, a.y + r), cy(a.y), r, ImDrawFlags_RoundCornersTop);   // l'alpha vient de la couleur (KeepAlpha)
    ImGui::ShadeVertsLinearColorGradientKeepAlpha(dl, v0, dl->VtxBuffer.Size, a, ImVec2(a.x, a.y + r), cy(a.y), cy(a.y + r));
    v0 = dl->VtxBuffer.Size;
    dl->AddRectFilled(ImVec2(a.x, b.y - r), b, cy(b.y), r, ImDrawFlags_RoundCornersBottom);
    ImGui::ShadeVertsLinearColorGradientKeepAlpha(dl, v0, dl->VtxBuffer.Size, ImVec2(a.x, b.y - r), ImVec2(a.x, b.y), cy(b.y - r), cy(b.y));
    for (int i = 0; i < n; ++i) {
        // bandes jointives alignées sur les pixels (un recouvrement doublerait l'alpha et dessinerait des stries)
        float y0 = std::round(a.y + r + (h - 2 * r) * float(i) / n), y1 = std::round(a.y + r + (h - 2 * r) * float(i + 1) / n);
        if (y1 <= y0) continue;
        ImU32 c0 = cy(y0), c1 = cy(y1);
        dl->AddRectFilledMultiColor(ImVec2(a.x, y0), ImVec2(b.x, y1), c0, c0, c1, c1);
    }
}

// Tuile en verre transparent façon macOS / Logic Pro X : angles à peine arrondis, reflet du verre, halo de
// lumière doux derrière le modèle 3D. Aucune couleur : le modèle et les données portent l'information.
void glassCard(ImDrawList* dl, ImVec2 a, ImVec2 b, float hv, ImVec2 spot = ImVec2(-1, -1), float spotR = 0) {
    const float s = theme().scale;
    const float r = 6 * s;
    for (int k = 1; k <= 4; ++k)   // ombre portée douce
        dl->AddRectFilled(ImVec2(a.x + 2 * s, a.y + float(k) * 2.5f * s), ImVec2(b.x - 2 * s, b.y + float(k) * 2.5f * s), IM_COL32(0, 0, 0, 12), r);
    vgrad(dl, a, b, r, [&](float t) { return IM_COL32(255, 250, 244, int(20 + 14 * hv - 10 * t)); });
    dl->AddRectFilled(a, b, IM_COL32(12, 11, 10, 34), r);
    // reflet diagonal du verre (sans liseré)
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
    if (spotR > 0) {   // halo de lumière derrière le modèle
        dl->PushClipRect(a, b, true);
        for (int k = 12; k >= 1; --k)
            dl->AddCircleFilled(spot, spotR * float(k) / 12.f, IM_COL32(255, 246, 232, int((5 + 8 * hv) * (1.f - float(k) / 13.f) + 2)), 48);
        dl->PopClipRect();
    }
}

// texte coupé avec « … » s'il dépasse la largeur
std::string fitText(ImFont* f, float fs, const std::string& t, float w) {
    if (f->CalcTextSizeA(fs, FLT_MAX, 0, t.c_str()).x <= w) return t;
    std::string r = t;
    while (!r.empty()) {
        do r.pop_back(); while (!r.empty() && (static_cast<unsigned char>(r.back()) & 0xC0) == 0x80);
        if (!r.empty()) r.pop_back();
        if (f->CalcTextSizeA(fs, FLT_MAX, 0, (r + "…").c_str()).x <= w) return r + "…";
    }
    return "…";
}

// pastille arrondie (capsule) avec texte
void pill(ImDrawList* dl, ImVec2 p, const char* t, ImU32 bg, ImU32 fg, ImFont* f, float fs, float padX, float h, float rad = -1) {
    ImVec2 ts = f->CalcTextSizeA(fs, FLT_MAX, 0, t);
    ImVec2 b(p.x + ts.x + 2 * padX, p.y + h);
    dl->AddRectFilled(p, b, bg, rad < 0 ? h / 2 : rad);
    sharpText(dl, f, fs, ImVec2(std::round(p.x + padX), std::round(p.y + (h - fs) / 2 - 1)), fg, t);
}

// survol animé : renvoie 0..1 (lissé) pour la carte « id »
float hoverAnim(ImGuiID id, bool hov) {
    float* v = ImGui::GetStateStorage()->GetFloatRef(id, 0.f);
    *v += ((hov ? 1.f : 0.f) - *v) * std::min(1.f, ImGui::GetIO().DeltaTime * 14);
    return *v;
}

}  // namespace


float& screenScale(int mode);  // app.cpp

namespace {

// ------------------------------------------------------------------ petits outils

void beginRoot(const char* name, ImU32 bg = col::bg0) {
    ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->WorkPos);
    ImGui::SetNextWindowSize(vp->WorkSize);
    ImGui::SetNextWindowViewport(vp->ID);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImGui::ColorConvertU32ToFloat4(glassEnabled() ? IM_COL32(0, 0, 0, 0) : bg));
    ImGui::Begin(name, nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBringToFrontOnFocus |
                                    ImGuiWindowFlags_NoNavFocus | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoSavedSettings);
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(3);
}

// bouton texte transparent (lien bleu, « ‹ Accueil »)
bool linkButton(const char* id, const char* label, ImU32 color) {
    ImGui::PushID(id);
    ImVec2 ls = labelSize(label);
    ImVec2 pad = ImGui::GetStyle().FramePadding;
    ImVec2 sz(ls.x + pad.x * 2, ImGui::GetFrameHeight());
    ImVec2 a = ImGui::GetCursorScreenPos();
    bool r = ImGui::InvisibleButton("##l", sz);
    if (ImGui::IsItemHovered()) ImGui::GetWindowDrawList()->AddRectFilled(a, ImVec2(a.x + sz.x, a.y + sz.y), IM_COL32(255, 255, 255, 14), 6 * theme().scale);
    drawLabel(ImGui::GetWindowDrawList(), ImVec2(a.x + sz.x / 2, a.y + sz.y / 2), color, label);
    ImGui::PopID();
    return r;
}

// petit titre de section en capitales grises (« PROGRAMME », « SOURCE »…)
void capsLabel(ImDrawList* dl, ImVec2 p, const char* t, ImU32 c = col::ink3) {
    ImFont* f = theme().f.tiny;
    dl->AddText(f, f->FontSize, ImVec2(std::round(p.x), std::round(p.y)), c, t);
}

// carré d'icône (tuile)
void iconTile(ImDrawList* dl, ImVec2 a, float size, const char* icon, ImU32 bg, ImU32 fg, float rounding) {
    skeuo::iconTile(dl, a, size, icon, bg, fg, rounding);   // tuile sobre (aplat mat, liseré, icône au trait)
}

// commande d'échelle « − 85 % + » (reprise de la version 2.0)
void scaleBox(Mode m) {
    float s = theme().scale;
    float& sc = screenScale(int(m));
    ImDrawList* dl = ImGui::GetWindowDrawList();
    float h = ImGui::GetFrameHeight(), bw = h - 2 * s, pw = 50 * s;
    ImVec2 a = ImGui::GetCursorScreenPos();
    ImVec2 b(a.x + bw * 2 + pw + 4 * s, a.y + h);
    dl->AddRectFilled(a, b, IM_COL32(255, 255, 255, 14), 8 * s);
    dl->AddRect(ImVec2(a.x + 0.5f, a.y + 0.5f), ImVec2(b.x - 0.5f, b.y - 0.5f), IM_COL32(255, 255, 255, 20), 8 * s);
    auto btn = [&](const char* id, const char* icon, ImVec2 p, ImVec2 sz, const char* tip) {
        ImGui::SetCursorScreenPos(p);
        bool r = ImGui::InvisibleButton(id, sz);
        if (ImGui::IsItemHovered()) dl->AddRectFilled(p, ImVec2(p.x + sz.x, p.y + sz.y), IM_COL32(255, 255, 255, 24), 6 * s);
        drawLabel(dl, ImVec2(p.x + sz.x / 2, p.y + sz.y / 2), ImGui::IsItemHovered() ? col::ink : col::ink2, icon);
        tooltip(tip);
        return r;
    };
    float old = sc;
    ImVec2 sz(bw, h - 4 * s);
    if (btn("scm", ICON_MINUS, ImVec2(a.x + 2 * s, a.y + 2 * s), sz, "Réduire l'échelle (Ctrl+Alt+−)")) sc = std::max(0.7f, sc - 0.05f);
    char pct[16];
    std::snprintf(pct, sizeof pct, "%d %%", int(std::lround(sc * 100)));
    ImGui::PushFont(theme().f.bold);
    if (btn("scr", pct, ImVec2(a.x + 2 * s + bw, a.y + 2 * s), ImVec2(pw, h - 4 * s), "Échelle de l'interface (cliquer : 100 %)")) sc = 1;
    ImGui::PopFont();
    if (btn("scp", ICON_PLUS, ImVec2(a.x + 2 * s + bw + pw, a.y + 2 * s), sz, "Agrandir l'échelle (Ctrl+Alt+=)")) sc = std::min(1.4f, sc + 0.05f);
    if (sc != old) theme().setUserScale(sc);
    ImGui::SetCursorScreenPos(ImVec2(b.x, a.y));
    ImGui::Dummy(ImVec2(0, h));
}

float scaleBoxWidth() { return (ImGui::GetFrameHeight() - 2 * theme().scale) * 2 + 54 * theme().scale; }

std::string fmtTime(double sec) {
    char b[32];
    int m = int(sec / 60);
    std::snprintf(b, sizeof b, "%02d:%04.1f", m, sec - m * 60);
    return b;
}

std::string lower(const std::string& x) {
    std::string r = x;
    for (auto& c : r) c = char(std::tolower(static_cast<unsigned char>(c)));
    return r;
}

const char* kKeysEn[] = {"C", "C♯", "D", "E♭", "E", "F", "F♯", "G", "A♭", "A", "B♭", "B"};
const char* kKeysFr[] = {"Do", "Do♯", "Ré", "Mi♭", "Mi", "Fa", "Fa♯", "Sol", "La♭", "La", "Si♭", "Si"};

}  // namespace

// ================================================================== barre du haut (1.6)
// Sélecteur de sortie MIDI : moteur interne, ou un port externe (loopMIDI, IAC, snd-virmidi…) avec routage
static float midiOutWidth(float s) { return 236 * s; }
static void midiOutSelector(float s) {
    auto& mo = midiOut();
    std::string cur = mo.port.isOpen() ? std::string(ICON_PIANO "  ") + mo.port.portName() : std::string(ICON_PIANO "  Désactivé (Moteur interne)");
    ImGui::SetNextItemWidth(midiOutWidth(s));
    ImGui::PushFont(theme().f.small);
    if (ImGui::IsWindowAppearing() || mo.ports.empty()) {
        static double lastScan = -10;
        if (ImGui::GetTime() - lastScan > 5) { mo.ports = mo.port.listPorts(); lastScan = ImGui::GetTime(); }
    }
    if (ImGui::BeginCombo("##midiout", cur.c_str(), ImGuiComboFlags_HeightLarge)) {
        mo.ports = mo.port.listPorts();
        ImGui::SeparatorText("Sortie MIDI");
        if (ImGui::Selectable("Désactivé (Moteur interne)", !mo.port.isOpen())) mo.port.close();
        for (size_t i = 0; i < mo.ports.size(); ++i) {
            ImGui::PushID(int(i));
            if (ImGui::Selectable(mo.ports[i].c_str(), mo.port.isOpen() && mo.port.portIndex() == int(i))) {
                if (!mo.port.openPort(unsigned(i))) app().notify("Port MIDI : " + mo.port.lastError());
                else app().notify("Sortie MIDI : " + mo.port.portName());
            }
            ImGui::PopID();
        }
        if (mo.ports.empty()) ImGui::TextDisabled("Aucun port MIDI détecté (installez loopMIDI ou un port virtuel).");
        ImGui::SeparatorText("Routage du jeu en direct");
        if (ImGui::RadioButton("Moteur interne + MIDI externe", mo.route == MidiRoute::Both)) mo.route = MidiRoute::Both;
        if (ImGui::RadioButton("MIDI externe uniquement", mo.route == MidiRoute::ExternalOnly)) mo.route = MidiRoute::ExternalOnly;
        ImGui::SetNextItemWidth(120 * s);
        int ch = mo.channel + 1;
        if (ImGui::SliderInt("Canal", &ch, 1, 16)) {
            if (mo.port.isOpen()) mo.port.sendAllNotesOff(uint8_t(mo.channel));
            mo.channel = ch - 1;
        }
        if (mo.port.isOpen() && ImGui::Button("Couper toutes les notes (CC 123)"))
            for (uint8_t c = 0; c < 16; ++c) mo.port.sendAllNotesOff(c);
        {
            float off = mo.offsetMs.load();
            ImGui::SetNextItemWidth(160 * s);
            if (ImGui::SliderFloat("Compenser la latence", &off, -100.f, 300.f, "%.0f ms")) mo.offsetMs = off;
            tooltip("Décale l'envoi des notes MIDI si le son de l'instrument externe arrive en avance ou en retard");
        }
        if (ImGui::TreeNode("Guide : relier un instrument virtuel externe")) {
            ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + 420 * s);
            ImGui::TextWrapped("Deux possibilités : charger directement un plug-in VST3 ou CLAP dans Music Learning (Bibliothèque → Plug-ins), "
                               "ou envoyer les notes en MIDI à un logiciel qui héberge l'instrument (sa version autonome, ou un hôte : Reaper, "
                               "Ableton Live, Cubase, FL Studio…).");
            ImGui::BulletText("Créer un port MIDI virtuel. Windows : le logiciel gratuit loopMIDI (Tobias Erichsen). Mac : "
                              "Configuration audio et MIDI → studio MIDI → Pilote IAC → « en ligne ».");
            ImGui::BulletText("Ici : choisir ce port en sortie, puis, par piste, « Sortie MIDI externe » dans le menu de la piste "
                              "(un canal par piste).");
            ImGui::BulletText("Dans l'instrument ou l'hôte : choisir ce même port en entrée MIDI. Les instruments multitimbraux "
                              "reçoivent chaque piste sur son canal.");
            ImGui::BulletText("Jouer : « MIDI externe uniquement » coupe le son interne ; ajuster « Compenser la latence » si le son "
                              "externe est décalé.");
            ImGui::TextDisabled("Clavier MIDI : choisir comme entrée un port différent de la sortie pour éviter l'écho.");
            ImGui::PopTextWrapPos();
            ImGui::TreePop();
        }
        midiProjectSection(app());
        midiInSection();
        ImGui::EndCombo();
    }
    ImGui::PopFont();
    tooltip("Sortie MIDI : piloter un instrument virtuel externe (port loopMIDI, IAC…)");
}

void App::topBar(const char* title, const char* icon, bool) {
    float s = theme().scale;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p0 = ImGui::GetCursorScreenPos();
    float h = 52 * s;
    ImVec2 p1(p0.x + ImGui::GetContentRegionAvail().x, p0.y + h);
    dl->AddRectFilled(p0, p1, col::bg0);
    dl->AddLine(ImVec2(p0.x, p1.y - 0.5f), ImVec2(p1.x, p1.y - 0.5f), col::rgb(255, 255, 255, 16));
    float fh = ImGui::GetFrameHeight();
    float cy = p0.y + (h - fh) / 2;
    ImGui::SetCursorScreenPos(ImVec2(p0.x + 12 * s, cy));
    ImGui::PushFont(theme().f.big);
    ImGui::PopFont();
    {
        ImFont* uf = theme().f.ui;
        ImGui::PushFont(uf);
        if (linkButton("back", ICON_CHEVRON_LEFT " Accueil", col::link)) go(Mode::Home);
        tooltip("Menu principal");
        ImGui::PopFont();
    }
    ImGui::SameLine(0, 14 * s);
    {
        // icône de l'écran (couleur d'accent) + titre en Fraunces
        ImVec2 ip = ImGui::GetCursorScreenPos();
        float isz = 22 * s;
        svg::drawCentered(dl, icon, ImVec2(ip.x + isz / 2, p0.y + h / 2), isz, mode == Mode::Edu ? col::ink : col::accent, 1.f);   // Éducation : icône neutre
        ImFont* tf = theme().f.title;
        ImVec2 tsz = tf->CalcTextSizeA(tf->FontSize, FLT_MAX, 0, title);
        dl->AddText(tf, tf->FontSize, ImVec2(std::round(ip.x + isz + 12 * s), std::round(p0.y + (h - tsz.y) / 2 - 1 * s)), col::ink, title);
        ImGui::Dummy(ImVec2(isz + 12 * s + tsz.x + 4 * s, fh));
        ImGui::SameLine(0, 14 * s);
    }
    if (mode == Mode::Comp || mode == Mode::Studio) {
        // pastille du projet (cliquer pour renommer)
        static char buf[96];
        static bool editing = false;
        if (!editing) {
            std::string label = std::string(ICON_FOLDER "  ") + doc.P.name + (doc.dirty ? "  •" : "");
            ImGui::PushFont(theme().f.small);
            ImVec2 ls = labelSize(label.c_str());
            ImVec2 a = ImGui::GetCursorScreenPos();
            a.y = std::round(p0.y + (h - 24 * s) / 2);
            ImGui::SetCursorScreenPos(a);
            ImVec2 sz(std::min(220 * s, ls.x + 22 * s), 24 * s);
            if (ImGui::InvisibleButton("proj", sz)) openShare();   // Projet & partage (comme la 1.6)
            if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {   // double-clic : renommer ici
                editing = true;
                std::snprintf(buf, sizeof buf, "%s", doc.P.name.c_str());
            }
            dl->AddRectFilled(a, ImVec2(a.x + sz.x, a.y + sz.y), ImGui::IsItemHovered() ? col::rgb(58, 58, 60) : col::rgb(44, 44, 46), 6 * s);
            dl->AddRect(a, ImVec2(a.x + sz.x, a.y + sz.y), col::rgb(255, 255, 255, 20), 6 * s);
            dl->PushClipRect(a, ImVec2(a.x + sz.x - 6 * s, a.y + sz.y), true);
            drawLabel(dl, ImVec2(a.x + std::min(sz.x, ls.x + 22 * s) / 2, a.y + sz.y / 2), col::ink2, label.c_str());
            dl->PopClipRect();
            ImGui::PopFont();
            tooltip("Projet & partage : nom, exports, imports, nouveau projet (double-clic : renommer)");
        } else {
            ImGui::SetNextItemWidth(200 * s);
            ImGui::SetKeyboardFocusHere();
            if (ImGui::InputText("##pname", buf, sizeof buf, ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll) ||
                ImGui::IsItemDeactivated()) {
                if (*buf && doc.P.name != buf) doc.edit("Renommer le projet", [&](Project& P) { P.name = buf; });
                editing = false;
            }
        }
        ImGui::SameLine();
    }
    if (mode == Mode::Edu) {
        // niveau et points d'expérience (pastille)
        ImVec2 a = ImGui::GetCursorScreenPos();
        a.y = std::round(p0.y + (h - 28 * s) / 2);
        ImVec2 sz(178 * s, 28 * s);
        dl->AddRectFilled(a, ImVec2(a.x + sz.x, a.y + sz.y), col::rgb(28, 28, 30), sz.y / 2);
        dl->AddRect(a, ImVec2(a.x + sz.x, a.y + sz.y), col::rgb(255, 255, 255, 20), sz.y / 2);
        svg::drawCentered(dl, ICON_AWARD, ImVec2(a.x + 16 * s, a.y + sz.y / 2), 16 * s, col::orange, 1.f);
        ImFont* bf = theme().f.bold;
        auto& pr = edu::prog();
        std::string lv = "Niv. " + std::to_string(pr.level()), xp = std::to_string(pr.xp) + " XP";
        auto rg = pr.range();
        float fr = std::clamp(float(pr.xp - rg.first) / std::max(1, rg.second - rg.first), 0.f, 1.f);
        dl->AddText(bf, bf->FontSize, ImVec2(a.x + 30 * s, std::round(a.y + (sz.y - bf->FontSize) / 2)), col::ink, lv.c_str());
        dl->AddRectFilled(ImVec2(a.x + 84 * s, a.y + sz.y / 2 - 2 * s), ImVec2(a.x + 132 * s, a.y + sz.y / 2 + 2 * s), col::rgb(255, 255, 255, 30), 2 * s);
        dl->AddRectFilled(ImVec2(a.x + 84 * s, a.y + sz.y / 2 - 2 * s), ImVec2(a.x + 84 * s + 48 * s * fr, a.y + sz.y / 2 + 2 * s), col::orange, 2 * s);
        ImFont* sf = theme().f.small;
        dl->AddText(sf, sf->FontSize, ImVec2(a.x + 140 * s, std::round(a.y + (sz.y - sf->FontSize) / 2)), col::ink3, xp.c_str());
        ImGui::SetCursorScreenPos(a);
        ImGui::Dummy(sz);
        tooltip("Niveau et points d'expérience");
        ImGui::SameLine();
    }

    // à droite : sélecteur d'écran, échelle, piano
    const char* names[] = {ICON_GRAD " ÉDUCATION", ICON_MIXER " STUDIO", ICON_KEYBOARD " COMPOSITION"};
    ImGui::PushFont(theme().f.small);
    float wMode = 4 * s;
    for (auto n : names) wMode += std::round(labelSize(n).x + 26 * s);
    ImGui::PopFont();
    float wRight = midiOutWidth(s) + 10 * s + wMode + 10 * s + scaleBoxWidth() + 10 * s + fh + 6 * s;
    float right = p1.x - 14 * s - wRight;
    ImGui::SetCursorScreenPos(ImVec2(std::max(ImGui::GetCursorScreenPos().x, right), cy));
    midiOutSelector(s);
    ImGui::SameLine(0, 10 * s);
    ImGui::SetCursorScreenPos(ImVec2(ImGui::GetCursorScreenPos().x, cy));
    ImGui::PushFont(theme().f.small);
    {
        Mode modes[] = {Mode::Edu, Mode::Studio, Mode::Comp};
        int sel = mode == Mode::Edu ? 0 : mode == Mode::Studio ? 1 : mode == Mode::Comp ? 2 : -1;
        if (skeuo::segmented("modes", names, 3, &sel)) go(modes[sel]);
    }
    ImGui::PopFont();
    ImGui::SameLine(0, 10 * s);
    ImGui::SetCursorScreenPos(ImVec2(ImGui::GetCursorScreenPos().x, cy));
    scaleBox(mode);
    ImGui::SameLine(0, 10 * s);
    ImGui::SetCursorScreenPos(ImVec2(ImGui::GetCursorScreenPos().x, cy));
    if (skeuo::glossButton("pianobtn", ICON_PIANO, piano.open, ImVec2(fh + 6 * s, fh), false,
                           piano.open ? "Fermer le clavier numérique (Ctrl+K)" : "Ouvrir le clavier numérique (Ctrl+K)"))
        piano.open = !piano.open;
    ImGui::SetCursorScreenPos(ImVec2(p0.x, p1.y));
    ImGui::Dummy(ImVec2(1, 0));
}

// ================================================================== transport (1.6)
void App::transportBar(bool full) {
    float s = theme().scale;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p0 = ImGui::GetCursorScreenPos();
    p0.y -= ImGui::GetStyle().ItemSpacing.y;
    float h = 62 * s;
    ImVec2 p1(p0.x + ImGui::GetContentRegionAvail().x, p0.y + h);
    dl->AddRectFilled(p0, p1, col::bg1);
    dl->AddLine(ImVec2(p0.x, p1.y - 0.5f), ImVec2(p1.x, p1.y - 0.5f), col::rgb(0, 0, 0, 200));
    float bh = 30 * s;
    float by = std::round(p0.y + (h - bh) / 2);
    ImVec2 sq(bh, bh);
    Audio& au = audio();

    // ---- à gauche : fichier + affichage des panneaux (Composition)
    ImGui::SetCursorScreenPos(ImVec2(p0.x + 14 * s, by));
    if (skeuo::glossButton("new", ICON_NEW, false, sq, false, "Nouveau projet (Ctrl+N)")) newProject();
    ImGui::SameLine(0, 4 * s);
    if (skeuo::glossButton("open", ICON_OPEN, false, sq, false, "Ouvrir un projet .sqproj (Ctrl+O)")) openProject();
    if (full) {
        ImGui::SameLine(0, 4 * s);
        importMenuButton(*this);
        ImGui::SameLine(0, 14 * s);
        panels.toggleBar();
    }

    // ---- au centre : transport + écran
    // le groupe central ne doit chevaucher ni les boutons de gauche (fichier, panneaux) ni ceux de droite :
    // on le décale après le dernier bouton de gauche et on rétrécit l'écran si la fenêtre est étroite
    float leftEnd = ImGui::GetItemRectMax().x + 18 * s;
    float rightStart;
    {
        ImGui::PushFont(theme().f.bold);
        float wsv0 = std::round(labelSize(ICON_SAVE "  Enregistrer").x + 24 * s);
        ImGui::PopFont();
        rightStart = p1.x - 14 * s - wsv0 - 8 * s - sq.x * 3 - 8 * s - 18 * s;
    }
    const float lcdH = 46 * s;
    float tw = bh * 6 + 4 * s * 5 + 14 * s;
    const float lcdW = std::clamp(rightStart - leftEnd - tw, 260 * s, 520 * s);
    float groupW = tw + lcdW;
    float gx = std::round(p0.x + (p1.x - p0.x - groupW) / 2);
    gx = std::max(gx, leftEnd);
    if (gx + groupW > rightStart) gx = std::max(leftEnd, rightStart - groupW);
    ImGui::SetCursorScreenPos(ImVec2(gx, by));
    if (skeuo::glossButton("rew", ICON_SKIP_BACK, false, sq, false, "Retour au début (Entrée)")) au.seek(0);
    ImGui::SameLine(0, 4 * s);
    if (skeuo::glossButton("play", au.playing() ? ICON_PAUSE : ICON_PLAY, au.playing(), sq, false, "Lecture / pause (Espace)")) au.toggle();
    ImGui::SameLine(0, 4 * s);
    if (skeuo::glossButton("stop", ICON_STOP, false, sq, false, "Arrêt")) { au.stop(); au.seek(0); }
    ImGui::SameLine(0, 4 * s);
    montage_ui::recButton(*this, sq);   // enregistrement en overdub (clic droit : quantification)
    ImGui::SameLine(0, 4 * s);
    if (skeuo::glossButton("loop", ICON_REPEAT, doc.P.loopOn, sq, false, "Boucle — sur la région sélectionnée ou les 4 premières mesures")) {
        doc.edit("Boucle", [&](Project& P) {
            P.loopOn = !P.loopOn;
            if (P.loopOn) {
                Region* r = doc.selRegion.empty() ? nullptr : P.region(doc.selRegion);
                if (r) { P.loopS = r->s; P.loopE = r->s + r->len; }
                else if (P.loopE <= P.loopS + 0.5) { P.loopS = 0; P.loopE = P.barBeats() * 4; }
            }
        });
    }
    ImGui::SameLine(0, 4 * s);
    bool met = au.metronome;
    if (skeuo::glossButton("met", ICON_METRONOME, met, sq, false, "Métronome")) au.metronome = !met;
    ImGui::SameLine(0, 14 * s);

    // écran : MESURE · TEMPS · TEMPO · TONALITÉ · MESURE (chiffrage)
    {
        ImVec2 c0(ImGui::GetCursorScreenPos().x, std::round(p0.y + (h - lcdH) / 2));
        ImVec2 c1(c0.x + lcdW, c0.y + lcdH);
        skeuo::lcd(dl, c0, c1, 10 * s);
        double pos = au.position();
        double bb = doc.P.barBeats();
        int bar = int(pos / bb) + 1;
        double inBar = pos - (bar - 1) * bb;
        int beat = int(inBar * doc.P.tsDen / 4.0) + 1;
        int sub = int(std::fmod(inBar, 4.0 / doc.P.tsDen) / 0.25) + 1;
        char v0[48], v2[16], v4[24];
        std::snprintf(v0, sizeof v0, "%03d.%d.%d", bar, beat, sub);
        std::string v1 = fmtTime(pos * 60 / doc.P.bpm);
        std::snprintf(v2, sizeof v2, "%d", int(std::lround(doc.P.bpm)));
        std::string v3 = std::string(kKeysEn[(doc.P.keyRoot % 12 + 12) % 12]) + (doc.P.keyMode == "min" ? "min" : "maj");
        std::snprintf(v4, sizeof v4, "%d/%d", doc.P.tsNum, doc.P.tsDen);
        const char* vals[] = {v0, v1.c_str(), v2, v3.c_str(), v4};
        const char* labs[] = {"MESURE", "TEMPS", "TEMPO", "TONALITÉ", "MESURE"};
        const float ws[] = {0.25f, 0.25f, 0.15f, 0.19f, 0.16f};
        ImFont* bf = theme().f.big;
        ImFont* tf = theme().f.tiny;
        float x = c0.x;
        for (int i = 0; i < 5; ++i) {
            float w = lcdW * ws[i];
            float cx = x + w / 2;
            ImVec2 vs = bf->CalcTextSizeA(bf->FontSize, FLT_MAX, 0, vals[i]);
            ImVec2 lsz = tf->CalcTextSizeA(tf->FontSize, FLT_MAX, 0, labs[i]);
            float vy = c0.y + 4 * s;
            dl->AddText(bf, bf->FontSize, ImVec2(std::round(cx - vs.x / 2), std::round(vy)), col::ink, vals[i]);
            dl->AddText(tf, tf->FontSize, ImVec2(std::round(cx - lsz.x / 2), std::round(c1.y - lsz.y - 4 * s)), col::rgb(235, 235, 245, 90), labs[i]);
            if (i > 0) dl->AddLine(ImVec2(std::round(x) + 0.5f, c0.y + 10 * s), ImVec2(std::round(x) + 0.5f, c1.y - 10 * s), col::rgb(255, 255, 255, 26));
            ImGui::SetCursorScreenPos(ImVec2(x, c0.y));
            ImGui::PushID(i);
            if (i == 2) {  // tempo : glisser
                ImGui::InvisibleButton("tempo", ImVec2(w, lcdH));
                if (ImGui::IsItemActive()) {
                    float d = ImGui::GetIO().MouseDelta.x - ImGui::GetIO().MouseDelta.y;
                    static float acc = 0;
                    acc += d * 0.25f;
                    if (std::fabs(acc) >= 1) {
                        int step = int(acc);
                        acc -= step;
                        doc.editCoalesced("tempo", [&](Project& P) { P.bpm = std::clamp(std::round(P.bpm) + step, 30.0, 260.0); });
                    }
                }
                if (ImGui::IsItemDeactivated()) doc.endCoalesce();
                if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
                tooltip("Tempo : glisser pour régler");
            } else if (i == 3) {  // tonalité
                if (ImGui::InvisibleButton("key", ImVec2(w, lcdH))) ImGui::OpenPopup("keypop");
                tooltip("Tonalité");
                if (ImGui::BeginPopup("keypop")) {
                    for (int m = 0; m < 2; ++m) {
                        if (m) ImGui::Separator();
                        for (int k = 0; k < 12; ++k) {
                            std::string l = std::string(kKeysFr[k]) + (m ? " mineur" : " majeur");
                            if (ImGui::Selectable(l.c_str(), doc.P.keyRoot == k && (doc.P.keyMode == "min") == bool(m)))
                                doc.edit("Tonalité", [&](Project& P) { P.keyRoot = k; P.keyMode = m ? "min" : "maj"; });
                        }
                    }
                    ImGui::EndPopup();
                }
            } else if (i == 4) {  // chiffrage
                if (ImGui::InvisibleButton("ts", ImVec2(w, lcdH))) ImGui::OpenPopup("tspop");
                tooltip("Chiffrage de la mesure");
                if (ImGui::BeginPopup("tspop")) {
                    int opts[][2] = {{4, 4}, {3, 4}, {2, 4}, {6, 8}, {5, 4}, {7, 8}, {12, 8}};
                    for (auto& o : opts) {
                        char l[16];
                        std::snprintf(l, sizeof l, "%d/%d", o[0], o[1]);
                        if (ImGui::Selectable(l, doc.P.tsNum == o[0] && doc.P.tsDen == o[1]))
                            doc.edit("Mesure", [&](Project& P) { P.tsNum = o[0]; P.tsDen = o[1]; });
                    }
                    ImGui::EndPopup();
                }
            } else {
                ImGui::Dummy(ImVec2(w, lcdH));
            }
            ImGui::PopID();
            x += w;
        }
    }

    // ---- à droite : annuler / rétablir, enregistrer
    {
        ImGui::PushFont(theme().f.bold);
        const char* sv = ICON_SAVE "  Enregistrer";
        float wsv = std::round(labelSize(sv).x + 24 * s);
        ImGui::PopFont();
        float rx = p1.x - 14 * s - wsv - 8 * s - sq.x * 3 - 8 * s;
        ImGui::SetCursorScreenPos(ImVec2(rx, by));
        ImGui::BeginDisabled(!doc.canUndo());
        if (skeuo::glossButton("undo", ICON_UNDO, false, sq, false, ("Annuler " + doc.undoLabel() + " (Ctrl+Z)").c_str())) doc.undo();
        ImGui::EndDisabled();
        ImGui::SameLine(0, 4 * s);
        ImGui::BeginDisabled(!doc.canRedo());
        if (skeuo::glossButton("redo", ICON_REDO, false, sq, false, ("Rétablir " + doc.redoLabel() + " (Ctrl+Maj+Z)").c_str())) doc.redo();
        ImGui::EndDisabled();
        ImGui::SameLine(0, 4 * s);
        // Historique façon After Effects : toutes les étapes ; un clic revient à cet état (les suivantes restent rétablissables)
        if (skeuo::glossButton("hist", ICON_CLOCK, ImGui::IsPopupOpen("##history"), sq, false, "Historique des modifications (Ctrl+Alt+Z)") ||
            (ImGui::GetIO().KeyCtrl && ImGui::GetIO().KeyAlt && ImGui::IsKeyPressed(ImGuiKey_Z, false)))
            ImGui::OpenPopup("##history");
        ImGui::SetNextWindowSizeConstraints(ImVec2(260 * s, 0), ImVec2(340 * s, 460 * s));
        if (ImGui::BeginPopup("##history")) {
            ImGui::PushFont(theme().f.bold);
            ImGui::TextUnformatted(ICON_CLOCK "  Historique");
            ImGui::PopFont();
            ImGui::TextDisabled("Clic : revenir à cette étape");
            ImGui::Separator();
            const size_t nu = doc.undoCount(), nr = doc.redoCount();
            long jump = -1;
            ImGui::BeginChild("##hl", ImVec2(0, std::min(380 * s, (nu + nr + 1) * ImGui::GetFrameHeightWithSpacing())), ImGuiChildFlags_None);
            // état n : après n étapes. Étape 0 = ouverture du projet ; étapes > nu : annulées (grises), rétablissables
            for (size_t n = 0; n <= nu + nr; ++n) {
                std::string lab = n == 0 ? std::string("Ouverture du projet") : n <= nu ? doc.undoStepLabel(n - 1) : doc.redoStepLabel(n - nu - 1);
                char row[256];
                std::snprintf(row, sizeof row, "%s%3zu  %s##h%zu", n == nu ? ICON_CHEVRON_RIGHT " " : "   ", n, lab.c_str(), n);
                if (n > nu) ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
                if (ImGui::Selectable(row, n == nu)) jump = long(n);
                if (n > nu) ImGui::PopStyleColor();
                if (n == nu && ImGui::IsWindowAppearing()) ImGui::SetScrollHereY(1.0f);
            }
            ImGui::EndChild();
            if (jump >= 0 && size_t(jump) != nu) doc.gotoStep(size_t(jump));
            ImGui::EndPopup();
        }
        ImGui::SameLine(0, 8 * s);
        ImGui::PushFont(theme().f.bold);
        if (skeuo::glossButton("save", sv, true, ImVec2(wsv, bh), false, "Enregistrer le projet (Ctrl+S) — Maj : enregistrer sous")) saveProject(ImGui::GetIO().KeyShift);
        ImGui::PopFont();
    }
    ImGui::SetCursorScreenPos(ImVec2(p0.x, p1.y));
    ImGui::Dummy(ImVec2(1, 0));
}

// ================================================================== Composition
void App::compScreen() {
    beginRoot("##comp");
    topBar("Composition", ICON_KEYBOARD);
    transportBar(true);
    float s = theme().scale;
    ImGui::SetCursorPos(ImVec2(8 * s, ImGui::GetCursorPosY() + 6 * s));
    ImGui::BeginChild("##dockhost", ImVec2(-8 * s, -8 * s), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
    panels.dockspace();
    ImGui::EndChild();
    ImGui::End();

    if (panels.begin(P_Playlist)) playlistPanel();
    panels.end();
    if (panels.begin(P_PianoRoll)) pianoRollPanel();
    panels.end();
    if (panels.begin(P_Score)) scorePanel();
    panels.end();
    if (panels.begin(P_Mixer)) mixerPanel(false);
    panels.end();
    if (panels.begin(P_Browser)) browserPanel();
    panels.end();
    if (panels.begin(P_Chords)) chordsPanel();
    panels.end();
    if (panels.begin(P_Automation)) automationPanel();
    panels.end();
    if (panels.begin(P_ScoreText)) scoreTextPanel();
    panels.end();
    if (panels.begin(P_Drummer)) drummerPanel();
    panels.end();
    if (panels.begin(P_Smart)) smartPanel();
    panels.end();
}

// ================================================================== Studio
namespace {
struct StudioItem { const char* section; const char* icon; const char* title; const char* sub; };
const StudioItem kStudio[] = {
    {"SOURCE", ICON_PIANO, "Instruments", "Choisir le son"},
    {nullptr, ICON_SPEAKER, "Pédalier & amplis", "Effets d'instrument"},
    {nullptr, ICON_MIC, "Enregistrement", "Micro & prises"},
    {nullptr, ICON_DRUM, "Boîte à rythmes", "Motifs & pads"},
    {"MIXAGE", ICON_MIXER, "Console", "Volume et panoramique"},
    {"OUTILS", ICON_TUNER, "Accordeur", "Chromatique, guitare, basse…"},
    {nullptr, ICON_SCORE, "Lecteur MIDI", "Fichiers .mid, déchiffrage"},
};

// vumètre à aiguille (cadran clair, zone rouge à droite)
void vuMeter(ImDrawList* dl, ImVec2 a, ImVec2 b, float level, const char* ch, float& needle) {
    float s = theme().scale;
    dl->AddRectFilled(a, b, col::rgb(232, 232, 235), 8 * s);
    dl->AddRect(a, b, col::rgb(0, 0, 0, 120), 8 * s, 0, 1.f);
    float w = b.x - a.x, h = b.y - a.y;
    ImVec2 pv(a.x + w / 2, b.y - 8 * s);
    float R = std::min(w * 0.46f, h * 0.78f);
    const float a0 = -IM_PI * 0.80f, a1 = -IM_PI * 0.20f;
    // échelle
    dl->PathArcTo(pv, R, a0, a0 + (a1 - a0) * 0.72f, 24);
    dl->PathStroke(col::rgb(30, 30, 32), 0, 1.4f * s);
    dl->PathArcTo(pv, R, a0 + (a1 - a0) * 0.72f, a1, 12);
    dl->PathStroke(col::rgb(214, 54, 48), 0, 2.4f * s);
    for (int i = 0; i <= 10; ++i) {
        float t = a0 + (a1 - a0) * i / 10.f;
        float l = i % 2 ? 5 * s : 9 * s;
        dl->AddLine(ImVec2(pv.x + std::cos(t) * R, pv.y + std::sin(t) * R), ImVec2(pv.x + std::cos(t) * (R - l), pv.y + std::sin(t) * (R - l)),
                    i >= 8 ? col::rgb(214, 54, 48) : col::rgb(30, 30, 32), 1.2f * s);
    }
    ImFont* tf = theme().f.title;
    float fs = tf->FontSize * 0.62f;
    ImVec2 ts = tf->CalcTextSizeA(fs, FLT_MAX, 0, "VU");
    dl->AddText(tf, fs, ImVec2(std::round(pv.x - ts.x / 2), std::round(pv.y - R * 0.55f)), col::rgb(30, 30, 32), "VU");
    ImFont* sf = theme().f.tiny;
    dl->AddText(sf, sf->FontSize, ImVec2(a.x + 8 * s, a.y + 6 * s), col::rgb(30, 30, 32), ch);
    // aiguille (balistique douce)
    float db = 20 * std::log10(std::max(1e-4f, level));
    float target = std::clamp((db + 20) / 23.f, 0.f, 1.f);
    float dt = ImGui::GetIO().DeltaTime;
    needle += (target - needle) * std::min(1.f, dt * (target > needle ? 14.f : 5.f));
    float an = a0 + (a1 - a0) * needle;
    dl->AddLine(pv, ImVec2(pv.x + std::cos(an) * (R + 2 * s), pv.y + std::sin(an) * (R + 2 * s)), col::rgb(20, 20, 22), 1.6f * s);
    dl->AddCircleFilled(pv, 4 * s, col::rgb(20, 20, 22));
}

void pageHeader(const char* title, const char* desc, float rightReserve) {
    ImGui::PushFont(theme().f.title);
    ImGui::TextUnformatted(title);
    ImGui::PopFont();
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(col::ink2));
    ImGui::PushTextWrapPos(ImGui::GetContentRegionMax().x - rightReserve);
    ImGui::TextWrapped("%s", desc);
    ImGui::PopTextWrapPos();
    ImGui::PopStyleColor();
}

void notPorted(const char* icon, const char* what) {
    float s = theme().scale;
    ImVec2 av = ImGui::GetContentRegionAvail();
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    float cy = p.y + std::max(120 * s, av.y * 0.35f);
    svg::drawCentered(dl, icon, ImVec2(p.x + av.x / 2, cy), 44 * s, col::ink3, 1.f);
    std::string t = std::string(what) + " : cette partie de la 1.6 n'est pas encore portée en C++ natif.";
    centeredText(dl, theme().f.ui, theme().f.ui->FontSize, p.x + av.x / 2, cy + 40 * s, std::min(av.x - 40 * s, 520 * s), col::ink2, t.c_str());
    ImGui::Dummy(ImVec2(av.x, cy + 80 * s - p.y));
}
}  // namespace

void App::studioScreen() {
    beginRoot("##studio", col::rgb(35, 36, 38));
    topBar("Studio", ICON_MIXER);
    transportBar(false);
    float s = theme().scale;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 wp = ImGui::GetWindowPos(), ws = ImGui::GetWindowSize();
    float y0 = ImGui::GetCursorScreenPos().y - ImGui::GetStyle().ItemSpacing.y + 14 * s;
    float sw = std::round(220 * s), m = 14 * s;
    // ---- barre latérale : SOURCE / MIXAGE / OUTILS
    ImVec2 sa(wp.x + m, y0), sb(wp.x + m + sw, wp.y + ws.y - m);
    dl->AddRectFilled(sa, sb, col::rgb(45, 45, 49), Theme::kRadius * s);
    dl->AddRect(sa, sb, col::border, Theme::kRadius * s);
    float y = sa.y + 14 * s;
    for (int i = 0; i < 7; ++i) {
        const StudioItem& it = kStudio[i];
        if (it.section) {
            if (i) y += 6 * s;
            capsLabel(dl, ImVec2(sa.x + 20 * s, y), it.section);
            y += 18 * s;
        }
        ImVec2 a(sa.x + 10 * s, y), b(sb.x - 10 * s, y + 52 * s);
        ImGui::SetCursorScreenPos(a);
        ImGui::PushID(i);
        if (ImGui::InvisibleButton("it", ImVec2(b.x - a.x, b.y - a.y))) studioPage = i;
        bool hov = ImGui::IsItemHovered();
        ImGui::PopID();
        bool sel = studioPage == i;
        if (sel) dl->AddRectFilled(a, b, col::accent, 8 * s);
        else if (hov) dl->AddRectFilled(a, b, col::rgb(255, 255, 255, 12), 8 * s);
        iconTile(dl, ImVec2(a.x + 8 * s, a.y + 10 * s), 32 * s, it.icon, sel ? col::rgb(255, 255, 255, 50) : col::rgb(60, 60, 64), IM_COL32_WHITE, 7 * s);
        ImFont* bf = theme().f.bold;
        ImFont* sf = theme().f.small;
        dl->PushClipRect(a, ImVec2(b.x - 4 * s, b.y), true);
        dl->AddText(bf, bf->FontSize, ImVec2(a.x + 50 * s, a.y + 9 * s), IM_COL32_WHITE, it.title);
        dl->AddText(sf, sf->FontSize, ImVec2(a.x + 50 * s, a.y + 28 * s), sel ? col::rgb(255, 255, 255, 200) : col::ink3, it.sub);
        dl->PopClipRect();
        y += 56 * s;
    }
    // ---- page principale
    ImVec2 ma(sb.x + m, y0), mb(wp.x + ws.x - m, wp.y + ws.y - m);
    dl->AddRectFilled(ma, mb, col::rgb(49, 49, 54), Theme::kRadius * s);
    dl->AddRect(ma, mb, col::border, Theme::kRadius * s);
    ImGui::SetCursorScreenPos(ma);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(22 * s, 18 * s));
    ImGui::BeginChild("##stpage", ImVec2(mb.x - ma.x, mb.y - ma.y), ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoBackground);
    ImGui::PopStyleVar();
    switch (studioPage) {
        case 0:
            pageHeader("Instruments", "Choisissez le son de la piste sélectionnée ; double-cliquez ou « + » pour créer une nouvelle piste.", 0);
            ImGui::Dummy(ImVec2(1, 6 * s));
            studioBanks();
            browserPanel();
            break;
        case 4: {
            float rr = 340 * s;
            ImVec2 hp = ImGui::GetCursorScreenPos();
            pageHeader("Console de mixage", "Volume, panoramique, muet et solo de chaque piste. Double-clic sur un fader : retour au niveau par défaut.", rr);
            // vumètres + « + Piste »
            ImDrawList* cdl = ImGui::GetWindowDrawList();
            float right = ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x;
            static float nd[2] = {0, 0};
            ImVec2 v0(right - rr, hp.y - 4 * s);
            vuMeter(cdl, v0, ImVec2(v0.x + 140 * s, v0.y + 86 * s), audio().masterLevel(0), "G", nd[0]);
            vuMeter(cdl, ImVec2(v0.x + 152 * s, v0.y), ImVec2(v0.x + 292 * s, v0.y + 86 * s), audio().masterLevel(1), "D", nd[1]);
            ImVec2 keep = ImGui::GetCursorScreenPos();
            ImGui::SetCursorScreenPos(ImVec2(right - 40 * s, v0.y + 24 * s));
            if (skeuo::glossButton("addtrk", ICON_PLUS, true, ImVec2(36 * s, 30 * s), false, "Nouvelle piste (piano)")) addTrack("grand", "Piano");
            ImGui::SetCursorScreenPos(ImVec2(keep.x, std::max(keep.y, v0.y + 100 * s)));
            mixerPanel(true);
            break;
        }
        case 1:
            pageHeader("Pédalier & amplis", "Branchez des pédales d'effet et un ampli sur la piste choisie : le son de la piste les traverse, en lecture comme au clavier.", 0);
            ImGui::Dummy(ImVec2(1, 8 * s));
            studioPedals();
            break;
        case 2:
            pageHeader("Enregistrement", "Enregistrez au micro sur une piste audio, en rythme avec le projet.", 0);
            ImGui::Dummy(ImVec2(1, 8 * s));
            studioRecord();
            break;
        case 3:
            pageHeader("Boîte à rythmes", "Quatre motifs A–D, swing, pads au clavier (1 2 3 / Q W E / A S D) et REC pads, puis envoi au projet.", 0);
            ImGui::Dummy(ImVec2(1, 8 * s));
            studioDrums();
            break;
        case 5:
            pageHeader("Accordeur", "Choisissez un accordage, jouez une corde devant le micro : la note, l’écart en cents et le sens à corriger s’affichent.", 0);
            ImGui::Dummy(ImVec2(1, 8 * s));
            edu::toolWidget(*this, "tuner");
            break;
        case 6:
            pageHeader("Lecteur MIDI", "Lecture native d'un fichier .mid, double portée, accord et tonalité en temps réel, mode Wait-for-Note.", 0);
            ImGui::Dummy(ImVec2(1, 6 * s));
            studioMidiPlayer();
            break;
        default: {
            const StudioItem& it = kStudio[std::clamp(studioPage, 0, 6)];
            pageHeader(it.title, it.sub, 0);
            notPorted(it.icon, it.title);
            break;
        }
            break;
    }
    ImGui::EndChild();
    ImGui::End();
}

// ================================================================== Éducation
namespace {
// bouton discret du HTML (« btn ghost sm ») : icône + texte, fond au survol
bool ghostBtn(const char* id, const char* icon, const char* label) {
    float s = theme().scale;
    ImFont* f = theme().f.ui;
    ImVec2 ts = f->CalcTextSizeA(f->FontSize, FLT_MAX, 0, label);
    ImVec2 sz(ts.x + (icon ? 34 : 18) * s, 28 * s);
    ImVec2 a = ImGui::GetCursorScreenPos();
    bool c = ImGui::InvisibleButton(id, sz);
    bool h = ImGui::IsItemHovered();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    if (h) dl->AddRectFilled(a, ImVec2(a.x + sz.x, a.y + sz.y), col::rgb(255, 255, 255, 14), 7 * s);
    float x = a.x + 9 * s;
    if (icon) {
        svg::drawCentered(dl, icon, ImVec2(x + 7 * s, a.y + sz.y / 2), std::round(14 * s), col::ink2);
        x += 22 * s;
    }
    sharpText(dl, f, f->FontSize, ImVec2(std::round(x), std::round(a.y + (sz.y - f->FontSize) / 2 - 1)), h ? col::ink : col::ink2, label);
    return c;
}

int gGlossCat = -1;      // catégorie du glossaire (-1 : toutes)
bool gSommaire = false;  // fenêtre « Sommaire du cours »

// rangée du rail (« eri » du HTML) : vignette (modèle 3D ou icône), titre, sous-titre, barre de progression
bool railRow(const char* id, int art3d, const char* icon, const std::string& title, const std::string& sub, bool on, float prog = -1) {
    float s = theme().scale;
    float w = ImGui::GetContentRegionAvail().x, h = (sub.empty() ? 40 : 52) * s;
    ImVec2 a = ImGui::GetCursorScreenPos(), b(a.x + w, a.y + h);
    bool c = ImGui::InvisibleButton(id, ImVec2(w, h));
    bool hv = ImGui::IsItemHovered();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    glassTile(dl, a, b, on ? 1.f : hv ? 0.5f : 0.f, 10 * s);
    float t = h - 14 * s;
    ImVec2 ta(a.x + 7 * s, a.y + 7 * s);
    dl->AddRectFilled(ta, ImVec2(ta.x + t, ta.y + t), col::rgb(255, 255, 255, on ? 30 : 12), 8 * s);
    if (art3d >= 0) {
        float z = t * 1.3f;   // le modèle déborde un peu de sa vignette
        art::drawHome(dl, art::Home(art3d), ImVec2(ta.x + (t - z) / 2, ta.y + (t - z) / 2 - 1 * s), z);
    } else if (icon) {
        svg::drawCentered(dl, icon, ImVec2(ta.x + t / 2, ta.y + t / 2), std::round(16 * s), on ? IM_COL32_WHITE : col::ink2);
    }
    if (on) dl->AddRectFilled(ImVec2(a.x, a.y + 10 * s), ImVec2(a.x + 3 * s, b.y - 10 * s), col::rgb(255, 255, 255, 200), 2 * s);   // repère de sélection
    ImFont* bf = theme().f.bold;
    ImFont* sf = theme().f.small;
    float tx = ta.x + t + 11 * s;
    dl->PushClipRect(a, ImVec2(b.x - 6 * s, b.y), true);
    float ty = sub.empty() ? a.y + (h - bf->FontSize) / 2 - 1 : a.y + 9 * s;
    sharpText(dl, bf, bf->FontSize, ImVec2(tx, std::round(ty)), col::ink, title.c_str());
    if (!sub.empty()) sharpText(dl, sf, sf->FontSize, ImVec2(tx, a.y + 28 * s), col::ink3, sub.c_str());
    dl->PopClipRect();
    if (prog >= 0) {
        float x0 = b.x - 46 * s, x1 = b.x - 12 * s, y = a.y + h / 2;
        dl->AddRectFilled(ImVec2(x0, y - 1.5f * s), ImVec2(x1, y + 1.5f * s), col::rgb(255, 255, 255, 22), 2 * s);
        if (prog > 0) dl->AddRectFilled(ImVec2(x0, y - 1.5f * s), ImVec2(x0 + (x1 - x0) * prog, y + 1.5f * s), col::rgb(255, 255, 255, 210), 2 * s);
    }
    ImGui::Dummy(ImVec2(1, 4 * s));
    return c;
}

// en-tête de page (« edh » du HTML) avec, à droite, le modèle 3D de la rubrique
void eduHead(const char* title, const char* desc, int art3d, float W) {
    float s = theme().scale;
    ImVec2 p = ImGui::GetCursorScreenPos();
    if (art3d >= 0) art::drawHome(ImGui::GetWindowDrawList(), art::Home(art3d), ImVec2(p.x + W - 128 * s, p.y - 18 * s), 132 * s);
    ImGui::PushFont(theme().f.hero);
    ImGui::TextUnformatted(title);
    ImGui::PopFont();
    if (desc && *desc) {
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(col::ink2));
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + W - 170 * s);
        ImGui::TextWrapped("%s", desc);
        ImGui::PopTextWrapPos();
        ImGui::PopStyleColor();
    }
    ImGui::SetCursorScreenPos(ImVec2(p.x, std::max(ImGui::GetCursorScreenPos().y, p.y + 104 * s)));
}
}  // namespace

void App::eduScreen() {
    beginRoot("##edu");
    topBar("Éducation musicale", ICON_GRAD);
    float s = theme().scale;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 wp = ImGui::GetWindowPos(), ws = ImGui::GetWindowSize();
    auto& cat = catalog();
    auto& ed = edu::data();
    float y0 = ImGui::GetCursorScreenPos().y - ImGui::GetStyle().ItemSpacing.y;
    // ---- rubriques : Cours, Exercices, Outils, Partitions, Glossaire
    {
        const char* tabs[] = {ICON_BOOK "  Cours", ICON_TARGET "  Exercices", ICON_SLIDERS "  Outils", ICON_SCORE "  Partitions", ICON_LIST "  Glossaire"};
        ImGui::PushFont(theme().f.bold);
        float tw = 4 * s;
        for (auto t : tabs) tw += std::round(labelSize(t).x + 26 * s);
        ImGui::SetCursorScreenPos(ImVec2(std::round(wp.x + (ws.x - tw) / 2), y0 + 8 * s));
        ImGuiStyle& st = ImGui::GetStyle();
        float fy = st.FramePadding.y;
        st.FramePadding.y = 9 * s;
        int prev = eduTab;
        skeuo::segmented("edutabs", tabs, 5, &eduTab);
        if (eduTab != prev) audio().stopSeq();
        st.FramePadding.y = fy;
        ImGui::PopFont();
    }
    float top = y0 + 8 * s + ImGui::GetFontSize() + 18 * s + 4 * s + 14 * s;
    float m = 14 * s;
    const float sideW = std::round(300 * s);
    // ---- rail (sommaire de la rubrique), comme le HTML : présent dans toutes les rubriques
    {
        ImVec2 sa(wp.x + m, top), sb(wp.x + m + sideW, wp.y + ws.y - m);
        dl->AddRectFilled(sa, sb, col::rgb(22, 21, 21, 120), Theme::kRadius * s);
        ImGui::SetCursorScreenPos(sa);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12 * s, 14 * s));
        ImGui::BeginChild("##prog", ImVec2(sideW, sb.y - sa.y), ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoBackground);
        ImGui::PopStyleVar();
        ImDrawList* cdl = ImGui::GetWindowDrawList();
        static const char* heads[] = {"PROGRAMME", "ENTRAÎNEMENTS", "OUTILS", "PARTITIONS", "GLOSSAIRE"};
        capsLabel(cdl, ImVec2(ImGui::GetCursorScreenPos().x + 8 * s, ImGui::GetCursorScreenPos().y), heads[std::clamp(eduTab, 0, 4)]);
        ImGui::Dummy(ImVec2(1, 18 * s));
        if (eduTab == 0) {
            for (size_t i = 0; i < cat.chapters.size(); ++i) {
                const Chapter& c = cat.chapters[i];
                ImGui::PushID(int(i));
                int dn = edu::prog().chapterDone(i);
                bool open = eduChapter == int(i);
                if (railRow("ch", int(art::chapterArt(int(i))), nullptr, std::to_string(i + 1) + ". " + c.name,
                            std::to_string(dn) + " / " + std::to_string(c.lessons) + " leçons", open && eduLesson < 0,
                            c.lessons ? float(dn) / float(c.lessons) : 0.f)) {
                    eduChapter = open && eduLesson < 0 ? -1 : int(i);
                    eduLesson = -1;
                    audio().stopSeq();
                }
                // chapitre ouvert : ses leçons (« 1.1 », coche si terminée)
                if (open) {
                    ImVec2 la = ImGui::GetCursorScreenPos();
                    float lw = ImGui::GetContentRegionAvail().x;
                    for (size_t k = 0; k < c.list.size(); ++k) {
                        const Lesson& L = c.list[k];
                        ImVec2 a(la.x + 18 * s, ImGui::GetCursorScreenPos().y);
                        float h = 30 * s;
                        ImGui::SetCursorScreenPos(a);
                        ImGui::PushID(int(k));
                        bool clk = ImGui::InvisibleButton("ls", ImVec2(lw - 18 * s, h));
                        bool hv = ImGui::IsItemHovered();
                        ImGui::PopID();
                        bool on = eduLesson == int(k);
                        bool dn1 = edu::prog().done.count(L.id) > 0;
                        if (on || hv) cdl->AddRectFilled(a, ImVec2(a.x + lw - 18 * s, a.y + h), on ? col::rgb(255, 255, 255, 22) : col::rgb(255, 255, 255, 10), 7 * s);
                        std::string badge = std::to_string(i + 1) + "." + std::to_string(k + 1);
                        ImFont* tf = theme().f.small;
                        ImVec2 bs = tf->CalcTextSizeA(tf->FontSize * 0.9f, FLT_MAX, 0, badge.c_str());
                        ImVec2 ba(a.x + 8 * s, a.y + (h - 18 * s) / 2), bb(ba.x + std::max(26 * s, bs.x + 10 * s), ba.y + 18 * s);
                        cdl->AddRectFilled(ba, bb, on ? col::rgb(255, 255, 255, 70) : dn1 ? col::rgb(255, 255, 255, 34) : col::rgb(255, 255, 255, 12), 5 * s);
                        if (dn1 && !on) svg::drawCentered(cdl, ICON_CHECK, ImVec2((ba.x + bb.x) / 2, (ba.y + bb.y) / 2), std::round(12 * s), IM_COL32_WHITE);
                        else sharpText(cdl, tf, tf->FontSize * 0.9f, ImVec2(std::round((ba.x + bb.x - bs.x) / 2), std::round(ba.y + (18 * s - bs.y) / 2)), on ? IM_COL32_WHITE : col::ink2, badge.c_str());
                        cdl->PushClipRect(a, ImVec2(a.x + lw - 22 * s, a.y + h), true);
                        sharpText(cdl, theme().f.ui, theme().f.ui->FontSize, ImVec2(bb.x + 10 * s, std::round(a.y + (h - theme().f.ui->FontSize) / 2 - 1)), on ? col::ink : col::ink2, L.name.c_str());
                        cdl->PopClipRect();
                        if (clk) { eduChapter = int(i); eduLesson = int(k); audio().stopSeq(); }
                    }
                    cdl->AddLine(ImVec2(la.x + 12 * s, la.y), ImVec2(la.x + 12 * s, ImGui::GetCursorScreenPos().y), col::rgb(255, 255, 255, 50), 2 * s);
                    ImGui::Dummy(ImVec2(1, 6 * s));
                }
                ImGui::PopID();
            }
        } else if (eduTab == 1 || eduTab == 2) {
            std::string& sel = eduTab == 1 ? edu::drillSel() : edu::toolSel();
            const json& items = ed[eduTab == 1 ? "drills" : "tools"];
            if (railRow("all", -1, ICON_GRID, eduTab == 1 ? "Tous les exercices" : "Tous les outils", "", sel.empty())) { sel.clear(); audio().stopSeq(); }
            for (auto& d : items) {
                std::string id = d.value("id", "");
                ImGui::PushID(id.c_str());
                if (railRow("d", -1, edu::lucideIcon(eduTab == 1 ? d.value("ic", "") : id), d.value("n", ""), d.value("sub", ""), sel == id)) { sel = id; audio().stopSeq(); }
                ImGui::PopID();
            }
        } else if (eduTab == 3) {
            int& ps = edu::pieceSel();
            const json& items = ed["pieces"];
            for (size_t i = 0; i < items.size(); ++i) {
                ImGui::PushID(int(i));
                if (railRow("p", -1, ICON_SCORE, items[i].value("n", ""), items[i].value("sub", ""), ps == int(i))) { ps = int(i); audio().stopSeq(); }
                ImGui::PopID();
            }
        } else {
            std::vector<std::string> cats;
            for (auto& g : cat.gloss)
                if (std::find(cats.begin(), cats.end(), g.cat) == cats.end()) cats.push_back(g.cat);
            if (railRow("all", -1, ICON_GRID, "Tous les termes", std::to_string(cat.gloss.size()) + " termes", gGlossCat < 0)) gGlossCat = -1;
            for (size_t i = 0; i < cats.size(); ++i) {
                int n = int(std::count_if(cat.gloss.begin(), cat.gloss.end(), [&](const GlossEntry& g) { return g.cat == cats[i]; }));
                ImGui::PushID(int(i));
                if (railRow("g", -1, ICON_LIST, cats[i], std::to_string(n) + " termes", gGlossCat == int(i))) gGlossCat = int(i);
                ImGui::PopID();
            }
        }
        ImGui::EndChild();
    }
    // ---- contenu
    ImVec2 ma(wp.x + m + sideW + m, top), mb(wp.x + ws.x - m, wp.y + ws.y - m);
    dl->AddRectFilled(ma, mb, col::rgb(26, 25, 25, 130), Theme::kRadius * s);
    ImGui::SetCursorScreenPos(ma);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(40 * s, 22 * s));
    ImGui::BeginChild("##edumain", ImVec2(mb.x - ma.x, mb.y - ma.y), ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoBackground);
    ImGui::PopStyleVar();
    ImDrawList* cdl = ImGui::GetWindowDrawList();
    float W = ImGui::GetContentRegionAvail().x;
    ImFont* bf = theme().f.bold;
    ImFont* sf = theme().f.small;
    ImFont* bigf = theme().f.big;
    auto clampCh = [&](int c) { return size_t(std::clamp(c, 0, int(cat.chapters.size()) - 1)); };
    if (eduTab == 0 && eduChapter < 0) {
        // ---------------- accueil du cours
        {
            ImVec2 hp = ImGui::GetCursorScreenPos();
            eduHead("Cours de solfège", "De la première note jusqu’à la lecture de partitions complètes : rythmes, mesures, nuances, gammes, intervalles, accords…", -1, W);
            ImVec2 back = ImGui::GetCursorScreenPos();
            ImGui::SetCursorScreenPos(ImVec2(hp.x + W - 110 * s, hp.y + 6 * s));
            if (ghostBtn("somm", ICON_LIST, "Sommaire")) gSommaire = true;
            ImGui::SetCursorScreenPos(back);
        }
        // carte « Commencer »
        {
            ImVec2 a = ImGui::GetCursorScreenPos(), b(a.x + W, a.y + 168 * s);
            glassTile(cdl, a, b, 0.f, 14 * s);
            int nc = 0, nl = 0;
            std::string ln = edu::firstUnfinished(&nc, &nl);
            const Chapter* c0 = cat.chapters.empty() ? nullptr : &cat.chapters[size_t(nc)];
            const Lesson* l0 = c0 && size_t(nl) < c0->list.size() ? &c0->list[size_t(nl)] : nullptr;
            auto& pr = edu::prog();
            int done = pr.totalDone(), total = std::max(1, cat.totalLessons());
            // modèle 3D du chapitre en cours
            art::drawHome(cdl, art::chapterArt(nc), ImVec2(a.x + 14 * s, a.y + 10 * s), 148 * s);
            float lx = a.x + 178 * s;
            capsLabel(cdl, ImVec2(lx, a.y + 26 * s), done ? "CONTINUER" : "COMMENCER");
            sharpText(cdl, bigf, bigf->FontSize * 1.35f, ImVec2(lx, a.y + 44 * s), col::ink, ln.c_str());
            std::string sub = c0 ? "Chapitre " + std::to_string(nc + 1) + " · " + c0->name + (l0 ? " · " + std::to_string(l0->minutes) + " min" : "") : "";
            cdl->AddText(theme().f.ui, theme().f.ui->FontSize, ImVec2(lx, a.y + 86 * s), col::ink2, sub.c_str());
            ImGui::SetCursorScreenPos(ImVec2(lx, a.y + 116 * s));
            const char* go1 = done ? ICON_PLAY "  Reprendre le cours" : ICON_PLAY "  Commencer le cours";
            if (skeuo::glossButton("start", go1, false, ImVec2(labelSize(go1).x + 28 * s, 28 * s))) { eduChapter = nc; eduLesson = nl; }
            ImVec2 rc(b.x - 270 * s, a.y + 84 * s);
            float rr = 44 * s;
            float frac = float(done) / float(total);
            cdl->AddCircleFilled(rc, rr, col::rgb(28, 28, 30));
            cdl->AddCircle(rc, rr - 5 * s, col::rgb(255, 255, 255, 22), 0, 7 * s);
            if (frac > 0) {
                cdl->PathArcTo(rc, rr - 5 * s, -IM_PI / 2, -IM_PI / 2 + 2 * IM_PI * frac, 48);
                cdl->PathStroke(col::rgb(255, 255, 255, 220), 0, 7 * s);
            }
            std::string pc = std::to_string(int(std::lround(frac * 100))) + "%";
            ImVec2 ps = bigf->CalcTextSizeA(bigf->FontSize, FLT_MAX, 0, pc.c_str());
            cdl->AddText(bigf, bigf->FontSize, ImVec2(rc.x - ps.x / 2, rc.y - ps.y / 2 - 6 * s), col::ink, pc.c_str());
            ImVec2 dc = sf->CalcTextSizeA(sf->FontSize * 0.85f, FLT_MAX, 0, "du cours");
            sharpText(cdl, sf, sf->FontSize * 0.85f, ImVec2(rc.x - dc.x / 2, rc.y + 10 * s), col::ink3, "du cours");
            float tx = rc.x + rr + 22 * s;
            std::string tot = std::to_string(done) + " / " + std::to_string(cat.totalLessons());
            sharpText(cdl, bigf, bigf->FontSize * 0.85f, ImVec2(tx, a.y + 34 * s), col::ink, tot.c_str());
            cdl->AddText(sf, sf->FontSize, ImVec2(tx, a.y + 60 * s), col::ink2, "leçons terminées");
            std::string lv = "Niveau " + std::to_string(pr.level());
            sharpText(cdl, bigf, bigf->FontSize * 0.85f, ImVec2(tx, a.y + 86 * s), col::ink, lv.c_str());
            std::string xp = std::to_string(pr.xp) + " XP · prochain : " + std::to_string(pr.range().second);
            cdl->AddText(sf, sf->FontSize, ImVec2(tx, a.y + 112 * s), col::ink2, xp.c_str());
            ImGui::SetCursorScreenPos(ImVec2(a.x, b.y + 22 * s));
        }
        ImGui::PushFont(theme().f.big);
        ImGui::TextUnformatted("Les chapitres");
        ImGui::PopFont();
        ImGui::Dummy(ImVec2(1, 6 * s));
        // grille des chapitres (« chcard » du HTML) : modèle 3D, chapitre, titre, résumé, progression
        int cols = W > 900 * s ? 3 : W > 560 * s ? 2 : 1;
        float gap = 16 * s, cw = (W - gap * float(cols - 1)) / float(cols), chh = 290 * s;
        for (size_t i = 0; i < cat.chapters.size(); ++i) {
            const Chapter& c = cat.chapters[i];
            if (i % size_t(cols)) ImGui::SameLine(0, gap);
            ImVec2 a = ImGui::GetCursorScreenPos(), b(a.x + cw, a.y + chh);
            ImGui::PushID(int(i));
            if (ImGui::InvisibleButton("card", ImVec2(cw, chh))) { eduChapter = int(i); eduLesson = -1; }
            bool hov = ImGui::IsItemHovered();
            ImGui::PopID();
            float hv = hoverAnim(ImGui::GetID(("chcard" + std::to_string(i)).c_str()), hov);
            float lift = std::round(-3 * s * hv);
            a.y += lift;
            b.y += lift;
            glassTile(cdl, a, b, hv, 14 * s);
            // modèle 3D (halo doux derrière)
            ImVec2 mc(a.x + cw / 2, a.y + 84 * s);
            for (int k = 10; k >= 1; --k) cdl->AddCircleFilled(mc, 80 * s * float(k) / 10.f, IM_COL32(255, 246, 232, int((4 + 6 * hv) * (1.f - float(k) / 11.f) + 1)), 40);
            float z = 160 * s + 8 * s * hv;
            art::drawHome(cdl, art::chapterArt(int(i)), ImVec2(mc.x - z / 2, a.y + 6 * s - 4 * s * hv), z);
            int dn = edu::prog().chapterDone(i);
            float t = c.lessons ? float(dn) / float(c.lessons) : 0.f;
            std::string ch = "CHAPITRE " + std::to_string(i + 1);
            float ty = a.y + 166 * s;
            capsLabel(cdl, ImVec2(a.x + 18 * s, ty), ch.c_str(), col::ink3);
            sharpText(cdl, bigf, bigf->FontSize * 0.86f, ImVec2(a.x + 18 * s, ty + 15 * s), col::ink, c.name.c_str());
            cdl->PushClipRect(ImVec2(a.x, ty + 44 * s), ImVec2(b.x, b.y - 40 * s), true);
            sharpText(cdl, sf, sf->FontSize, ImVec2(a.x + 18 * s, ty + 46 * s), col::ink2, c.desc.c_str(), nullptr, cw - 36 * s);
            cdl->PopClipRect();
            float py = b.y - 30 * s;
            cdl->AddRectFilled(ImVec2(a.x + 18 * s, py), ImVec2(b.x - 18 * s, py + 3 * s), col::rgb(255, 255, 255, 20), 2 * s);
            if (t > 0) cdl->AddRectFilled(ImVec2(a.x + 18 * s, py), ImVec2(a.x + 18 * s + (cw - 36 * s) * t, py + 3 * s), col::rgb(255, 255, 255, 210), 2 * s);
            std::string l = std::to_string(dn) + " / " + std::to_string(c.lessons) + " leçons";
            cdl->AddText(sf, sf->FontSize, ImVec2(a.x + 18 * s, py + 7 * s), col::ink3, l.c_str());
            if (i % size_t(cols) == size_t(cols - 1)) ImGui::Dummy(ImVec2(1, gap - ImGui::GetStyle().ItemSpacing.y));
        }
    } else if (eduTab == 0 && eduLesson >= 0) {
        // ---------------- leçon : fil d'Ariane, sommaire, vitesse
        size_t ci = clampCh(eduChapter);
        ImVec2 rp = ImGui::GetCursorScreenPos();
        std::string back = "Chapitre " + std::to_string(ci + 1);
        if (ghostBtn("chap", ICON_CHEVRON_LEFT, back.c_str())) { eduLesson = -1; audio().stopSeq(); }
        ImGui::SameLine(0, 6 * s);
        if (ghostBtn("somm", ICON_LIST, "Sommaire")) gSommaire = true;
        {
            static const char* sp[] = {"Lent", "Normal", "Rapide"};
            float& tp = edu::tempo();
            int k = tp < 0.9f ? 0 : tp > 1.1f ? 2 : 1;
            float segW = 0;
            for (auto t : sp) segW += labelSize(t).x + 26 * s;
            ImGui::SetCursorScreenPos(ImVec2(rp.x + W - segW - 4 * s, rp.y - 12 * s));
            capsLabel(cdl, ImGui::GetCursorScreenPos(), "VITESSE");
            ImGui::SetCursorScreenPos(ImVec2(rp.x + W - segW - 4 * s, rp.y + 2 * s));
            if (skeuo::segmented("tempo", sp, 3, &k)) tp = k == 0 ? 0.75f : k == 2 ? 1.3f : 1.f;
        }
        ImGui::SetCursorScreenPos(ImVec2(rp.x, rp.y + 46 * s));
        edu::lessonPage(*this, eduChapter, &eduLesson);
    } else if (eduTab == 0) {
        // ---------------- chapitre ouvert
        size_t ci = clampCh(eduChapter);
        const Chapter& c = cat.chapters[ci];
        if (ghostBtn("cours", ICON_CHEVRON_LEFT, "Cours")) eduChapter = -1;
        ImVec2 tp = ImGui::GetCursorScreenPos();
        art::drawHome(cdl, art::chapterArt(int(ci)), ImVec2(tp.x - 14 * s, tp.y - 6 * s), 132 * s);
        std::string ch = "CHAPITRE " + std::to_string(ci + 1);
        capsLabel(cdl, ImVec2(tp.x + 128 * s, tp.y + 20 * s), ch.c_str());
        ImFont* hf = theme().f.hero;
        sharpText(cdl, hf, hf->FontSize * 0.85f, ImVec2(tp.x + 128 * s, tp.y + 34 * s), col::ink, c.name.c_str());
        ImGui::SetCursorScreenPos(ImVec2(tp.x + 128 * s, tp.y + 34 * s + hf->FontSize * 0.85f + 8 * s));
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(col::ink2));
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + W - 140 * s);
        ImGui::TextWrapped("%s", c.desc.c_str());
        ImGui::PopTextWrapPos();
        ImGui::PopStyleColor();
        ImGui::SetCursorScreenPos(ImVec2(tp.x, std::max(ImGui::GetCursorScreenPos().y + 14 * s, tp.y + 136 * s)));
        edu::chapterPage(*this, eduChapter, &eduLesson);
    } else if (eduTab == 4) {
        // ---------------- glossaire
        eduHead("Glossaire musical", "Tempo, nuances, articulations, signes de reprise… tous les termes du solfège, expliqués simplement.", int(art::Home::Glossaire), W);
        std::vector<std::string> cats;
        for (auto& g : cat.gloss)
            if (std::find(cats.begin(), cats.end(), g.cat) == cats.end()) cats.push_back(g.cat);
        if (gGlossCat >= int(cats.size())) gGlossCat = -1;
        ImGui::SetNextItemWidth(std::min(W, 360 * s));
        ImGui::InputTextWithHint("##gq", ICON_SEARCH "  Rechercher un terme…", glossQuery, sizeof glossQuery);
        ImGui::Dummy(ImVec2(1, 8 * s));
        std::string q = lower(glossQuery);
        std::string cur;
        for (auto& g : cat.gloss) {
            if (gGlossCat >= 0 && g.cat != cats[size_t(gGlossCat)]) continue;
            if (!q.empty() && lower(g.term).find(q) == std::string::npos && lower(g.desc).find(q) == std::string::npos) continue;
            if (g.cat != cur && gGlossCat < 0) {   // intertitre de catégorie (« gcat » du HTML)
                cur = g.cat;
                ImVec2 a = ImGui::GetCursorScreenPos();
                cdl->AddRectFilled(ImVec2(a.x, a.y + 4 * s), ImVec2(a.x + W, a.y + 28 * s), col::rgb(255, 255, 255, 12), 6 * s);
                capsLabel(cdl, ImVec2(a.x + 10 * s, a.y + 11 * s), g.cat.c_str(), col::ink2);
                ImGui::Dummy(ImVec2(W, 34 * s));
            }
            ImVec2 a = ImGui::GetCursorScreenPos();
            float tw = std::min(220 * s, W * 0.3f);
            cdl->AddText(bf, bf->FontSize, a, col::ink, g.term.c_str(), nullptr, tw - 10 * s);
            std::string d = g.desc + (g.extra.empty() ? "" : "  · " + g.extra);
            ImVec2 ds = theme().f.ui->CalcTextSizeA(theme().f.ui->FontSize, FLT_MAX, W - tw, d.c_str());
            cdl->AddText(theme().f.ui, theme().f.ui->FontSize, ImVec2(a.x + tw, a.y), col::ink2, d.c_str(), nullptr, W - tw);
            float rh = std::max(ds.y, bf->FontSize) + 14 * s;
            cdl->AddLine(ImVec2(a.x, a.y + rh - 7 * s), ImVec2(a.x + W, a.y + rh - 7 * s), col::sep);
            ImGui::Dummy(ImVec2(W, rh));
        }
    } else {
        // ---------------- exercices, outils, partitions : modèle 3D de la rubrique sur la page d'accueil
        bool list = eduTab == 1 ? edu::drillSel().empty() : eduTab == 2 ? edu::toolSel().empty() : edu::pieceSel() < 0;
        if (list) {
            ImVec2 p = ImGui::GetCursorScreenPos();
            art::drawHome(cdl, eduTab == 1 ? art::Home::Exercices : eduTab == 2 ? art::Home::Outils : art::Home::Partitions,
                          ImVec2(p.x + W - 128 * s, p.y - 18 * s), 132 * s);
        }
        if (eduTab == 1) edu::exercisesTab(*this);
        else if (eduTab == 2) edu::toolsTab(*this);
        else edu::piecesTab(*this);
    }
    ImGui::EndChild();
    // ---- fenêtre « Sommaire du cours »
    if (gSommaire) {
        ImGui::OpenPopup("Sommaire du cours");
        gSommaire = false;
    }
    ImGui::SetNextWindowSize(ImVec2(620 * s, std::min(ws.y - 120 * s, 680 * s)), ImGuiCond_Appearing);
    ImGui::SetNextWindowPos(ImVec2(wp.x + ws.x / 2, wp.y + ws.y / 2), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    if (ImGui::BeginPopupModal("Sommaire du cours", nullptr, ImGuiWindowFlags_NoSavedSettings)) {
        ImGui::BeginChild("##somm", ImVec2(0, -40 * s));
        ImDrawList* pdl = ImGui::GetWindowDrawList();
        for (size_t i = 0; i < cat.chapters.size(); ++i) {
            const Chapter& c = cat.chapters[i];
            ImVec2 a = ImGui::GetCursorScreenPos();
            art::drawHome(pdl, art::chapterArt(int(i)), ImVec2(a.x - 4 * s, a.y - 6 * s), 44 * s);
            std::string t = std::to_string(i + 1) + ". " + c.name;
            sharpText(pdl, bf, bf->FontSize, ImVec2(a.x + 44 * s, a.y + 8 * s), col::ink, t.c_str());
            std::string n = std::to_string(edu::prog().chapterDone(i)) + "/" + std::to_string(c.lessons);
            ImVec2 ns = sf->CalcTextSizeA(sf->FontSize, FLT_MAX, 0, n.c_str());
            sharpText(pdl, sf, sf->FontSize, ImVec2(a.x + ImGui::GetContentRegionAvail().x - ns.x - 6 * s, a.y + 10 * s), col::ink3, n.c_str());
            ImGui::Dummy(ImVec2(1, 38 * s));
            for (size_t k = 0; k < c.list.size(); ++k) {
                const Lesson& L = c.list[k];
                bool dn1 = edu::prog().done.count(L.id) > 0;
                std::string lab = (dn1 ? std::string(ICON_CHECK) : std::to_string(i + 1) + "." + std::to_string(k + 1)) + "   " + L.name;
                ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 44 * s);
                ImGui::PushID(int(i * 100 + k));
                ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(dn1 ? col::ink : col::ink2));
                if (ImGui::Selectable(lab.c_str(), eduChapter == int(i) && eduLesson == int(k))) {
                    eduTab = 0;
                    eduChapter = int(i);
                    eduLesson = int(k);
                    audio().stopSeq();
                    ImGui::CloseCurrentPopup();
                }
                ImGui::PopStyleColor();
                ImGui::PopID();
            }
            ImGui::Dummy(ImVec2(1, 8 * s));
        }
        ImGui::EndChild();
        if (skeuo::glossButton("fermer", "Fermer", false, ImVec2(110 * s, 30 * s))) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    ImGui::End();
}

// ================================================================== Accueil (carrousel de la 1.6)
void App::homeScreen() {
    beginRoot("##home");
    ImGuiViewport* vp = ImGui::GetMainViewport();
    const float s = theme().scale;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float W = vp->WorkSize.x, H = vp->WorkSize.y;
    const ImVec2 o = vp->WorkPos;
    ImFont* uf = theme().f.ui;
    ImFont* bf = theme().f.bold;
    ImFont* tf = theme().f.tiny;
    ImFont* smf = theme().f.small;
    ImFont* hf = theme().f.hero;
    const float maxW = 1420 * s;
    const float X0 = std::round(o.x + std::max(28 * s, (W - maxW) / 2)), X1 = std::round(o.x + W - std::max(28 * s, (W - maxW) / 2));
    const float GW = X1 - X0;
    auto& pg = edu::prog();
    int nextCh = 0, nextL = 0;
    const std::string nextLesson = edu::firstUnfinished(&nextCh, &nextL);
    int totalLessons = 0;
    for (auto& c : edu::data()["chapters"]) totalLessons += int(c["lessons"].size());
    size_t nNotes = 0;
    for (auto& t : doc.P.tracks)
        for (auto& r : t.regions) nNotes += r.notes.size();

    // ------------------------------------------------------------ barre du haut : marque, navigation, actions
    float y = std::round(o.y + 20 * s);
    const float barH = 38 * s;
    {
        const float lg = 30 * s;
        // marque : l'icône de l'application (piano à queue) ; à défaut, cercle, carré et triangle dans une tuile sombre
        ImVec2 la(X0, std::round(y + (barH - lg) / 2));
        if (!art::drawLogo(dl, ImVec2(la.x - 3 * s, la.y - 3 * s), lg + 6 * s)) {
            dl->AddRectFilled(la, ImVec2(la.x + lg, la.y + lg), IM_COL32(18, 16, 15, 255), 8 * s);
            dl->AddCircleFilled(ImVec2(la.x + lg * 0.34f, la.y + lg * 0.36f), lg * 0.17f, col::rgb(232, 176, 60), 24);
            dl->AddRectFilled(ImVec2(la.x + lg * 0.56f, la.y + lg * 0.2f), ImVec2(la.x + lg * 0.82f, la.y + lg * 0.46f), col::rgb(226, 72, 86));
            dl->AddTriangleFilled(ImVec2(la.x + lg * 0.2f, la.y + lg * 0.82f), ImVec2(la.x + lg * 0.5f, la.y + lg * 0.56f), ImVec2(la.x + lg * 0.8f, la.y + lg * 0.82f),
                                  col::rgb(80, 120, 230));
        }
        float fs = bf->FontSize * 1.12f;
        sharpText(dl, bf, fs, ImVec2(la.x + lg + 10 * s, std::round(y + (barH - fs) / 2 - 1)), col::ink, "Music Learning");
    }
    {   // navigation en capsule (centrée)
        static const char* nav[] = {"Accueil", "Éducation", "Studio", "Composition"};
        static const Mode navM[] = {Mode::Home, Mode::Edu, Mode::Studio, Mode::Comp};
        float fs = uf->FontSize, padX = 16 * s, ih = 28 * s;
        float tot = 8 * s;
        for (auto* n : nav) tot += uf->CalcTextSizeA(fs, FLT_MAX, 0, n).x + 2 * padX;
        ImVec2 na(std::round(o.x + (W - tot) / 2), std::round(y + (barH - ih - 8 * s) / 2));
        ImVec2 nb(na.x + tot, na.y + ih + 8 * s);
        dl->AddRectFilled(na, nb, IM_COL32(255, 248, 240, 18), 4 * s);
        float x = na.x + 4 * s;
        for (int i = 0; i < 4; ++i) {
            float w = uf->CalcTextSizeA(fs, FLT_MAX, 0, nav[i]).x + 2 * padX;
            ImGui::SetCursorScreenPos(ImVec2(x, na.y + 4 * s));
            ImGui::PushID(300 + i);
            bool clk = ImGui::InvisibleButton("nav", ImVec2(w, ih));
            bool hov = ImGui::IsItemHovered();
            ImGui::PopID();
            if (i == 0) dl->AddRectFilled(ImVec2(x, na.y + 4 * s), ImVec2(x + w, na.y + 4 * s + ih), IM_COL32(255, 255, 255, 40), 2 * s);
            else if (hov) dl->AddRectFilled(ImVec2(x, na.y + 4 * s), ImVec2(x + w, na.y + 4 * s + ih), IM_COL32(255, 255, 255, 16), 2 * s);
            sharpText(dl, uf, fs, ImVec2(std::round(x + padX), std::round(na.y + 4 * s + (ih - fs) / 2 - 1)), i == 0 ? col::ink : col::ink2, nav[i]);
            if (clk && i > 0) go(navM[i]);
            x += w;
        }
    }
    {   // à droite : clavier numérique + pastille de niveau
        float bh = 30 * s, by = std::round(y + (barH - bh) / 2);
        float av = bh;
        ImVec2 ac(X1 - av / 2, by + av / 2);
        dl->AddRectFilled(ImVec2(ac.x - av / 2, ac.y - av / 2), ImVec2(ac.x + av / 2, ac.y + av / 2), IM_COL32(255, 248, 240, 26), 3 * s);
        char lv[16];
        std::snprintf(lv, sizeof lv, "%d", pg.level());
        ImVec2 ls = bf->CalcTextSizeA(bf->FontSize, FLT_MAX, 0, lv);
        sharpText(dl, bf, bf->FontSize, ImVec2(std::round(ac.x - ls.x / 2), std::round(ac.y - ls.y / 2)), col::ink, lv);
        const char* kb = ICON_PIANO "  Clavier";
        float kw = std::round(labelSize(kb).x + 26 * s);
        ImGui::SetCursorScreenPos(ImVec2(X1 - av - 10 * s - kw, by));
        if (skeuo::glossButton("homepiano", kb, piano.open, ImVec2(kw, bh), false, "Clavier numérique (Ctrl+K)")) piano.open = !piano.open;
    }
    y += barH + 26 * s;

    // ------------------------------------------------------------ titre
    {
        const char* t = "Votre atelier musical";
        dl->AddText(hf, hf->FontSize * 0.78f, ImVec2(X0, y), col::ink, t);
        y += std::round(hf->FontSize * 0.78f + 6 * s);
        char sub[200];
        std::snprintf(sub, sizeof sub, "Niveau %d  ·  %d XP  ·  %d leçons terminées sur %d  ·  projet « %s »", pg.level(), pg.xp, pg.totalDone(),
                      totalLessons, doc.P.name.c_str());
        sharpText(dl, uf, uf->FontSize, ImVec2(X0, y), col::ink3, sub);
        y += std::round(uf->FontSize + 20 * s);
    }

    // ------------------------------------------------------------ cartes de données
    {
        const float ch = 104 * s, g = 16 * s, cw = std::floor((GW - 2 * g) / 3);
        for (int k = 0; k < 3; ++k) {
            ImVec2 a(X0 + float(k) * (cw + g), y), b(a.x + cw, y + ch);
            ImGui::SetCursorScreenPos(a);
            ImGui::PushID(400 + k);
            bool clk = ImGui::InvisibleButton("stat", ImVec2(cw, ch));
            bool hov = ImGui::IsItemHovered();
            ImGui::PopID();
            glassCard(dl, a, b, hov ? 1.f : 0.f);
            const float px = a.x + 18 * s;
            static const char* lab[] = {"Prochaine leçon", "Niveau", "Projet en cours"};
            static const char* ic[] = {ICON_BOOK, ICON_AWARD, ICON_MUSIC};
            sharpText(dl, smf, smf->FontSize, ImVec2(px, a.y + 16 * s), col::ink2, lab[k]);
            // pastille d'icône en haut à droite
            ImVec2 icC(b.x - 26 * s, a.y + 26 * s);
            dl->AddRectFilled(ImVec2(icC.x - 13 * s, icC.y - 13 * s), ImVec2(icC.x + 13 * s, icC.y + 13 * s), IM_COL32(255, 255, 255, 18), 3 * s);
            svg::drawCentered(dl, ic[k], icC, std::round(15 * s), col::ink2);
            float vfs = theme().f.big->FontSize * 0.92f;
            if (k == 0) {
                std::string v = fitText(theme().f.big, vfs, nextLesson, cw - 70 * s);
                sharpText(dl, theme().f.big, vfs, ImVec2(px, a.y + 40 * s), col::ink, v.c_str());
                std::string chn = edu::data()["chapters"].size() > size_t(nextCh) ? edu::data()["chapters"][size_t(nextCh)].value("n", "") : "";
                char sub[160];
                std::snprintf(sub, sizeof sub, "Chapitre %d · %s", nextCh + 1, chn.c_str());
                sharpText(dl, smf, smf->FontSize, ImVec2(px, b.y - 26 * s), col::ink3, fitText(smf, smf->FontSize, sub, cw - 36 * s).c_str());
                if (clk) { go(Mode::Edu); eduTab = 0; eduChapter = nextCh; eduLesson = nextL; }
            } else if (k == 1) {
                char v[32];
                std::snprintf(v, sizeof v, "%d", pg.level());
                sharpText(dl, theme().f.big, vfs, ImVec2(px, a.y + 40 * s), col::ink, v);
                auto [lo, hi] = pg.range();
                float t = hi > lo ? std::clamp(float(pg.xp - lo) / float(hi - lo), 0.f, 1.f) : 1.f;
                float bx0 = px + 46 * s, bx1 = b.x - 60 * s, byy = a.y + 40 * s + vfs * 0.55f;
                dl->AddRectFilled(ImVec2(bx0, byy - 3 * s), ImVec2(bx1, byy + 3 * s), IM_COL32(255, 255, 255, 30), 0);
                for (int q = 0; q <= 10; ++q)   // graduations
                    dl->AddLine(ImVec2(bx0 + (bx1 - bx0) * q / 10.f, byy + 5 * s), ImVec2(bx0 + (bx1 - bx0) * q / 10.f, byy + (q % 5 ? 8 : 11) * s), IM_COL32(255, 255, 255, 60));
                dl->AddRectFilled(ImVec2(bx0, byy - 3 * s), ImVec2(bx0 + (bx1 - bx0) * t, byy + 3 * s), IM_COL32(255, 255, 255, 230), 0);
                char sub[96];
                std::snprintf(sub, sizeof sub, "%d / %d XP vers le niveau %d", pg.xp, hi, pg.level() + 1);
                sharpText(dl, smf, smf->FontSize, ImVec2(px, b.y - 26 * s), col::ink3, sub);
                if (clk) { go(Mode::Edu); eduTab = 0; eduChapter = -1; }
            } else {
                std::string v = fitText(theme().f.big, vfs, doc.P.name, cw - 70 * s);
                sharpText(dl, theme().f.big, vfs, ImVec2(px, a.y + 40 * s), col::ink, v.c_str());
                char sub[160];
                std::snprintf(sub, sizeof sub, "%.0f BPM · %d/%d · %d pistes · %zu notes", doc.P.bpm, doc.P.tsNum, doc.P.tsDen, int(doc.P.tracks.size()), nNotes);
                sharpText(dl, smf, smf->FontSize, ImVec2(px, b.y - 26 * s), col::ink3, sub);
                // bouton rond « reprendre »
                ImVec2 pc(b.x - 26 * s, b.y - 26 * s);
                dl->AddRectFilled(ImVec2(pc.x - 13 * s, pc.y - 13 * s), ImVec2(pc.x + 13 * s, pc.y + 13 * s), hov ? IM_COL32_WHITE : IM_COL32(255, 255, 255, 225), 2 * s);
                svg::drawCentered(dl, ICON_PLAY, ImVec2(pc.x + 1 * s, pc.y), std::round(13 * s), col::rgb(20, 18, 16));
                if (clk) go(Mode::Comp);
            }
        }
        y += ch + 22 * s;
    }

    // ------------------------------------------------------------ filtres
    int& filt = homeCard;   // 0 tout, 1 Éducation, 2 Studio, 3 Composition
    filt = std::clamp(filt, 0, 3);
    {
        static const char* fl[] = {"Tout", "Éducation", "Studio", "Composition"};
        static const int cnt[] = {15, 5, 5, 5};
        float x = X0, h = 28 * s, fs = smf->FontSize;
        for (int i = 0; i < 4; ++i) {
            char lab[48];
            std::snprintf(lab, sizeof lab, "%s", fl[i]);
            char nb[8];
            std::snprintf(nb, sizeof nb, "%d", cnt[i]);
            float tw = smf->CalcTextSizeA(fs, FLT_MAX, 0, lab).x, nw = smf->CalcTextSizeA(fs, FLT_MAX, 0, nb).x;
            float w = std::round(tw + nw + 34 * s);
            ImGui::SetCursorScreenPos(ImVec2(x, y));
            ImGui::PushID(500 + i);
            bool clk = ImGui::InvisibleButton("flt", ImVec2(w, h));
            bool hov = ImGui::IsItemHovered();
            ImGui::PopID();
            bool on = filt == i;
            dl->AddRectFilled(ImVec2(x, y), ImVec2(x + w, y + h), on ? IM_COL32(245, 240, 232, 255) : IM_COL32(255, 248, 240, hov ? 30 : 16), 3 * s);
            ImU32 fg = on ? col::rgb(24, 20, 18) : col::ink2;
            sharpText(dl, smf, fs, ImVec2(std::round(x + 12 * s), std::round(y + (h - fs) / 2 - 1)), fg, lab);
            ImVec2 nc(x + 12 * s + tw + 6 * s + nw / 2 + 2 * s, y + h / 2);
            dl->AddRectFilled(ImVec2(nc.x - 8 * s, nc.y - 7 * s), ImVec2(nc.x + 8 * s, nc.y + 7 * s), on ? col::rgb(24, 20, 18) : IM_COL32(255, 255, 255, 30), 2 * s);
            sharpText(dl, smf, fs * 0.86f, ImVec2(std::round(nc.x - nw * 0.43f), std::round(nc.y - fs * 0.43f - 1)), on ? IM_COL32_WHITE : col::ink2, nb);
            if (clk) filt = i;
            x += w + 8 * s;
        }
        const char* hint = "Faites défiler pour tout parcourir";
        float hw = smf->CalcTextSizeA(smf->FontSize, FLT_MAX, 0, hint).x;
        sharpText(dl, smf, smf->FontSize, ImVec2(X1 - hw, std::round(y + (h - smf->FontSize) / 2 - 1)), col::ink3, hint);
        y += h + 18 * s;
    }

    // ------------------------------------------------------------ grille de tuiles (défilante)
    const float footH = 40 * s;
    ImGui::SetCursorScreenPos(ImVec2(X0 - 12 * s, y));
    ImGui::PushStyleColor(ImGuiCol_ChildBg, IM_COL32(0, 0, 0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, 6 * s);
    ImGui::BeginChild("##homegrid", ImVec2(GW + 24 * s, std::max(120 * s, o.y + H - footH - y)), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
    {
        ImDrawList* gl = ImGui::GetWindowDrawList();
        const float g = 16 * s;
        const int cols = std::clamp(int((GW + g) / (176 * s + g)), 3, 8);
        const float cw = std::floor((GW - float(cols - 1) * g) / float(cols));
        const float th = std::round(cw * 1.36f);
        float gx = ImGui::GetCursorScreenPos().x + 12 * s;
        float gy = ImGui::GetCursorScreenPos().y + 4 * s;
        const double tm = ImGui::GetTime();
        for (int sec = 0; sec < 3; ++sec) {
            if (filt != 0 && filt != sec + 1) continue;
            static const char* secCap[] = {"ÉDUCATION MUSICALE — apprendre le solfège", "STUDIO — enregistrer et façonner le son",
                                           "COMPOSITION — une station audio complète"};
            sharpText(gl, tf, tf->FontSize, ImVec2(gx, gy), col::ink3, secCap[sec]);
            gy += tf->FontSize + 10 * s;
            // carte de section : 2 colonnes, donnée visualisée + grande illustration
            int slot = 0;
            auto place = [&](int span, ImVec2& a, ImVec2& b) {
                if (slot + span > cols) { slot = 0; gy += th + g; }
                a = ImVec2(gx + float(slot) * (cw + g), gy);
                b = ImVec2(a.x + float(span) * cw + float(span - 1) * g, gy + th);
                slot += span;
            };
            ImVec2 a, b;
            place(std::min(2, cols), a, b);
            {
                ImGui::SetCursorScreenPos(a);
                ImGui::PushID(600 + sec);
                bool clk = ImGui::InvisibleButton("sec", ImVec2(b.x - a.x, th));
                bool hov = ImGui::IsItemHovered();
                float hv = hoverAnim(ImGui::GetItemID(), hov);
                ImGui::PopID();
                float lift = std::round(-4 * s * hv);
                a.y += lift; b.y += lift;
                // grande illustration (zoomée) à droite, sur fond technique, données en blanc
                const float big = std::round(std::min((b.x - a.x) * 0.62f, th * 0.86f) * (1.f + 0.04f * hv));
                const ImVec2 bic(std::round(b.x - (b.x - a.x) * 0.29f), std::round(a.y + th * 0.47f));
                glassCard(gl, a, b, hv, bic, th * 0.46f);
                const ImU32 ink = IM_COL32(255, 255, 255, 235), inkDim = IM_COL32(255, 255, 255, 46);
                const float px = a.x + 20 * s;
                pill(gl, ImVec2(px, a.y + 18 * s), kSecName[sec], IM_COL32(0, 0, 0, 90), col::ink2, smf, smf->FontSize, 9 * s, 21 * s, 2 * s);
                static const char* secT[] = {"Éducation\nmusicale", "Studio", "Composition"};
                static const char* secD[] = {"Un cours progressif, des exercices et des outils pour lire et entendre la musique.",
                                             "Instruments, pédales, amplis, micro et console : le son de bout en bout.",
                                             "Pistes, piano roll, partition et mixeur dans une station audio."};
                ImFont* ttf = theme().f.title;
                float tfs = ttf->FontSize * 1.18f;
                gl->AddText(ttf, tfs, ImVec2(px, a.y + 52 * s), col::ink, secT[sec]);
                float tH = ttf->CalcTextSizeA(tfs, FLT_MAX, 0, secT[sec]).y;
                float wrapW = (b.x - a.x) * 0.4f;
                gl->AddText(smf, smf->FontSize, ImVec2(px, a.y + 60 * s + tH), col::ink3, secD[sec], nullptr, wrapW);
                // donnée visualisée
                ImVec2 vz(px, b.y - 86 * s);
                if (sec == 0) {   // anneau de progression du cours
                    float t = totalLessons ? float(pg.totalDone()) / float(totalLessons) : 0.f;
                    ImVec2 c(vz.x + 30 * s, vz.y + 36 * s);
                    gl->PathArcTo(c, 26 * s, 0, 6.2831853f, 48);
                    gl->PathStroke(inkDim, 0, 4 * s);
                    for (int q = 0; q < 24; ++q) {   // graduations de cadran
                        float an = 6.2831853f * float(q) / 24.f;
                        gl->AddLine(ImVec2(c.x + std::cos(an) * 31 * s, c.y + std::sin(an) * 31 * s), ImVec2(c.x + std::cos(an) * 34 * s, c.y + std::sin(an) * 34 * s), inkDim);
                    }
                    if (t > 0) {
                        gl->PathArcTo(c, 26 * s, -1.5707963f, -1.5707963f + 6.2831853f * t, 48);
                        gl->PathStroke(ink, 0, 4 * s);
                    }
                    char pc[16];
                    std::snprintf(pc, sizeof pc, "%d %%", int(std::lround(t * 100)));
                    ImVec2 ps = bf->CalcTextSizeA(bf->FontSize, FLT_MAX, 0, pc);
                    sharpText(gl, bf, bf->FontSize, ImVec2(std::round(c.x - ps.x / 2), std::round(c.y - ps.y / 2)), col::ink, pc);
                    char d[64];
                    std::snprintf(d, sizeof d, "%d / %d leçons", pg.totalDone(), totalLessons);
                    sharpText(gl, smf, smf->FontSize, ImVec2(c.x + 38 * s, c.y - smf->FontSize / 2 - 1), col::ink2, d);
                } else if (sec == 1) {   // vumètre animé
                    for (int k = 0; k < 9; ++k) {
                        float v = 0.35f + 0.55f * float(0.5 + 0.5 * std::sin(tm * 2.1 + k * 0.9)) * (1.f - std::fabs(float(k) - 4.f) / 6.f);
                        float bh2 = 56 * s * v;
                        ImVec2 ba(vz.x + float(k) * 11 * s, vz.y + 64 * s - bh2), bb(ba.x + 7 * s, vz.y + 64 * s);
                        gl->AddRectFilled(ba, bb, IM_COL32(255, 255, 255, int(70 + 160 * v)), 1 * s);
                    }
                    sharpText(gl, smf, smf->FontSize, ImVec2(vz.x + 108 * s, vz.y + 50 * s - 1), col::ink2, "Entrée −12 dB");
                } else {   // densité de notes du projet par piste
                    int nt = std::min<int>(int(doc.P.tracks.size()), 10);
                    size_t mx = 1;
                    std::vector<size_t> nn;
                    for (int k = 0; k < nt; ++k) {
                        size_t c = 0;
                        for (auto& rg : doc.P.tracks[size_t(k)].regions) c += rg.notes.size();
                        nn.push_back(c);
                        mx = std::max(mx, c);
                    }
                    for (int k = 0; k < nt; ++k) {
                        float v = 0.12f + 0.88f * float(nn[size_t(k)]) / float(mx);
                        ImVec2 ba(vz.x + float(k) * 12 * s, vz.y + 64 * s - 56 * s * v), bb(ba.x + 8 * s, vz.y + 64 * s);
                        gl->AddRectFilled(ba, bb, IM_COL32(255, 255, 255, int(90 + 140 * v)), 1 * s);
                    }
                    char d[64];
                    std::snprintf(d, sizeof d, "%d pistes · %zu notes", int(doc.P.tracks.size()), nNotes);
                    sharpText(gl, smf, smf->FontSize, ImVec2(vz.x + float(std::max(nt, 1)) * 12 * s + 10 * s, vz.y + 50 * s - 1), col::ink2, d);
                }
                gl->PushClipRect(ImVec2(a.x + 1, a.y + 1), ImVec2(b.x - 1, b.y - 1), true);
                art::drawHome(gl, art::Home(sec), ImVec2(std::round(bic.x - big / 2), std::round(bic.y - big / 2)), big);
                gl->PopClipRect();
                // bouton « Entrer »
                const char* el = "Entrer";
                float ew = bf->CalcTextSizeA(bf->FontSize, FLT_MAX, 0, el).x + 40 * s, eh = 30 * s;
                ImVec2 ea(b.x - ew - 18 * s, b.y - eh - 18 * s);
                gl->AddRectFilled(ea, ImVec2(ea.x + ew, ea.y + eh), hov ? IM_COL32_WHITE : IM_COL32(245, 240, 232, 235), 2 * s);
                sharpText(gl, bf, bf->FontSize, ImVec2(std::round(ea.x + 14 * s), std::round(ea.y + (eh - bf->FontSize) / 2 - 1)), col::rgb(24, 20, 18), el);
                svg::drawCentered(gl, ICON_ARROW_UR, ImVec2(ea.x + ew - 16 * s, ea.y + eh / 2), std::round(13 * s), col::rgb(24, 20, 18));
                if (clk) go(sec == 0 ? Mode::Edu : sec == 1 ? Mode::Studio : Mode::Comp);
            }
            // tuiles de la section
            for (int k = 0; k < 5; ++k) {
                const HomeTile& T = kTiles[sec * 5 + k];
                place(1, a, b);
                ImGui::SetCursorScreenPos(a);
                ImGui::PushID(700 + sec * 5 + k);
                bool clk = ImGui::InvisibleButton("tile", ImVec2(cw, th));
                bool hov = ImGui::IsItemHovered();
                float hv = hoverAnim(ImGui::GetItemID(), hov);
                ImGui::PopID();
                float lift = std::round(-5 * s * hv);
                a.y += lift; b.y += lift;
                // illustration agrandie, centrée sur la partie haute, sur fond technique
                const float isz = std::round(std::min(cw * 1.08f, th * 0.66f) * (1.f + 0.05f * hv));
                const ImVec2 ic(std::round((a.x + b.x) / 2), std::round(a.y + th * 0.37f));
                glassCard(gl, a, b, hv, ic, cw * 0.5f);
                // donnée en haut à gauche, pastille en haut à droite
                std::string chip;
                char cb[64];
                switch (sec * 5 + k) {
                    case 0: std::snprintf(cb, sizeof cb, "%d/%d", pg.totalDone(), totalLessons); chip = cb; break;
                    case 1: chip = std::to_string(edu::data()["drills"].size()) + " exercices"; break;
                    case 2: chip = std::to_string(edu::data()["tools"].size()) + " outils"; break;
                    case 3: chip = std::to_string(edu::data()["pieces"].size()) + " morceaux"; break;
                    case 4: chip = std::to_string(catalog().gloss.size()) + " termes"; break;
                    case 5: chip = std::to_string(catalog().patches.size()) + " sons"; break;
                    case 6: chip = std::to_string(edu::data()["pedals"].size()) + " pédales"; break;
                    case 7: chip = "Micro"; break;
                    case 8: chip = "16 pas"; break;
                    case 9: chip = std::to_string(doc.P.tracks.size()) + " voies"; break;
                    case 10: chip = std::to_string(doc.P.tracks.size()) + " pistes"; break;
                    case 11: chip = std::to_string(nNotes) + " notes"; break;
                    case 12: chip = "MusicXML"; break;
                    case 13: std::snprintf(cb, sizeof cb, "%.0f BPM", doc.P.bpm); chip = cb; break;
                    default: chip = "Grilles"; break;
                }
                gl->PushClipRect(ImVec2(a.x + 1, a.y + 1), ImVec2(b.x - 1, a.y + th * 0.64f), true);
                if (!art::drawHome(gl, art::Home(T.art), ImVec2(std::round(ic.x - isz / 2), std::round(ic.y - isz / 2)), isz))
                    svg::drawCentered(gl, ICON_MUSIC, ic, std::round(40 * s), IM_COL32_WHITE);
                gl->PopClipRect();
                // donnée par-dessus le modèle
                pill(gl, ImVec2(a.x + 14 * s, a.y + 14 * s), chip.c_str(), IM_COL32(20, 18, 16, 170), IM_COL32(255, 255, 255, 235), smf, smf->FontSize * 0.92f, 8 * s,
                     19 * s, 3 * s);
                // textes
                float ty = a.y + th * 0.66f;
                sharpText(gl, tf, tf->FontSize, ImVec2(a.x + 14 * s, ty), IM_COL32(255, 255, 255, 120), kSecName[T.sec]);
                ty += tf->FontSize + 4 * s;
                sharpText(gl, bf, bf->FontSize * 1.08f, ImVec2(a.x + 14 * s, ty), IM_COL32_WHITE, T.title);
                ty += bf->FontSize * 1.08f + 4 * s;
                gl->PushClipRect(ImVec2(a.x, ty), ImVec2(b.x - 44 * s, b.y - 8 * s), true);
                gl->AddText(smf, smf->FontSize, ImVec2(a.x + 14 * s, ty), IM_COL32(255, 255, 255, 140), T.desc, nullptr, cw - 60 * s);
                gl->PopClipRect();
                // bouton carré
                ImVec2 pc(b.x - 24 * s, b.y - 24 * s);
                gl->AddRectFilled(ImVec2(pc.x - 12 * s, pc.y - 12 * s), ImVec2(pc.x + 12 * s, pc.y + 12 * s), hov ? IM_COL32_WHITE : IM_COL32(255, 255, 255, 30), 2 * s);
                svg::drawCentered(gl, ICON_ARROW_UR, pc, std::round(13 * s), hov ? col::rgb(20, 18, 16) : IM_COL32_WHITE);
                if (clk) {
                    go(sec == 0 ? Mode::Edu : sec == 1 ? Mode::Studio : Mode::Comp);
                    if (sec == 0) { eduTab = k; eduChapter = -1; }
                    if (sec == 1) studioPage = k;
                    if (sec == 2) { static const PanelId ids[] = {P_Playlist, P_PianoRoll, P_Score, P_Mixer, P_Chords}; panels.show(ids[k]); }
                }
            }
            gy += th + 26 * s;
        }
        ImGui::SetCursorScreenPos(ImVec2(gx, gy));
        ImGui::Dummy(ImVec2(1, 1));
    }
    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();

    // ------------------------------------------------------------ pied : version, échelle
    ImGui::SetCursorScreenPos(ImVec2(o.x + W - 18 * s - scaleBoxWidth(), o.y + H - 10 * s - ImGui::GetFrameHeight()));
    scaleBox(Mode::Home);
    dl->AddText(smf, smf->FontSize, ImVec2(o.x + 18 * s, o.y + H - 12 * s - smf->FontSize - 4 * s), col::ink3, "v" SQ_VERSION_STR " · C++ natif");
    ImGui::End();
}

}  // namespace sq

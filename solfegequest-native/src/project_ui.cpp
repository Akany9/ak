// « Projet & partage » (clic sur le nom du projet) et « Aide rapide » (F1), repris de la 1.6 :
// nom du projet, exports (WAV, FLAC, MIDI, projet), imports (MIDI, audio → notes, partition, projet, boucle),
// nouveau projet / démonstration, raccourcis clavier (dont ceux des keyframes façon After Effects).
#include <algorithm>
#include <cstdio>

#include "app.hpp"
#include "icons.hpp"
#include "svgicons.hpp"
#include "hdsounds.hpp"
#include "importers.hpp"
#include "score_export.hpp"
#include "skeuo.hpp"
#include "theme.hpp"
#include "util.hpp"

namespace sq {

void beginImportModal(const char* title, bool* open, ImVec2 size);

namespace {
bool gShare = false, gHelp = false;
int gConfirm = 0;   // 1 nouveau projet, 2 démonstration Bach, 3–4 démonstrations psychédéliques

// Tuile : icône, titre, sous-titre (grille de la 1.6)
bool tile(const char* id, const char* icon, const char* title, const char* sub, float w, bool enabled = true) {
    float s = theme().scale;
    ImGui::PushID(id);
    ImVec2 a = ImGui::GetCursorScreenPos(), sz(w, 54 * s);
    ImGui::BeginDisabled(!enabled);
    bool r = ImGui::InvisibleButton("t", sz);
    ImGui::EndDisabled();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    bool hov = ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled) && enabled;
    // tuile en verre fumé : pastille ronde teintée (icône au trait fin), flèche au survol
    const float rr = 14 * s;
    dl->AddRectFilled(a, ImVec2(a.x + sz.x, a.y + sz.y), hov ? IM_COL32(255, 248, 240, 30) : IM_COL32(255, 248, 240, 14), rr);
    dl->AddRect(a, ImVec2(a.x + sz.x, a.y + sz.y), IM_COL32(255, 255, 255, hov ? 56 : 24), rr);
    dl->AddLine(ImVec2(a.x + rr, a.y + 0.5f), ImVec2(a.x + sz.x - rr, a.y + 0.5f), IM_COL32(255, 255, 255, 34));
    float is = 34 * s;
    ImVec2 ic(a.x + 10 * s, a.y + (sz.y - is) / 2);
    ImVec2 cc(ic.x + is / 2, ic.y + is / 2);
    const ImU32 tint = enabled ? col::accent : col::ink3;
    dl->AddCircleFilled(cc, is / 2, (tint & 0x00FFFFFF) | (ImU32(hov ? 70 : 46) << 24), 32);
    dl->AddCircle(cc, is / 2 - 0.5f, (tint & 0x00FFFFFF) | (ImU32(120) << 24), 32, 1.f);
    svg::drawCentered(dl, icon, cc, std::round(18 * s), enabled ? IM_COL32_WHITE : col::ink3);
    if (hov) svg::drawCentered(dl, ICON_ARROW_UR, ImVec2(a.x + sz.x - 16 * s, a.y + sz.y / 2), std::round(13 * s), col::ink2);
    ImFont* bf = theme().f.bold;
    ImFont* tf = theme().f.small;
    dl->PushClipRect(a, ImVec2(a.x + sz.x - 6 * s, a.y + sz.y), true);
    dl->AddText(bf, bf->FontSize, ImVec2(ic.x + is + 10 * s, a.y + 9 * s), enabled ? col::ink : col::ink3, title);
    dl->AddText(tf, tf->FontSize, ImVec2(ic.x + is + 10 * s, a.y + 11 * s + bf->FontSize), col::ink3, sub);
    dl->PopClipRect();
    ImGui::PopID();
    return r && enabled;
}

void grid(int n, int* i, float w) {
    if (*i % n) ImGui::SameLine(0, 8 * theme().scale);
    (void)w;
    ++*i;
}

void shareWindow(App& A) {
    if (!gShare) return;
    float s = theme().scale;
    beginImportModal(ICON_SHARE "  Projet & partage###share", &gShare, ImVec2(760, 600));
    // nom du projet
    static char name[96];
    static std::string lastName;
    if (lastName != A.doc.P.name || !ImGui::IsWindowFocused()) {
        if (!ImGui::IsAnyItemActive()) std::snprintf(name, sizeof name, "%s", A.doc.P.name.c_str());
        lastName = A.doc.P.name;
    }
    ImGui::TextUnformatted("Nom du projet");
    ImGui::SetNextItemWidth(-1);
    if (ImGui::InputText("##pname", name, sizeof name, ImGuiInputTextFlags_EnterReturnsTrue) || ImGui::IsItemDeactivatedAfterEdit()) {
        std::string n = name;
        while (!n.empty() && n.back() == ' ') n.pop_back();
        if (n.empty()) n = "Sans titre";
        if (n != A.doc.P.name) A.doc.edit("Nom du projet", [&](Project& Q) { Q.name = n; });
    }
    const float W = ImGui::GetContentRegionAvail().x, tw = (W - 16 * s) / 3;
    int i = 0;
    ImGui::SeparatorText("Exporter");
    grid(3, &i, tw);
    if (tile("wav", ICON_MUSIC, "Audio WAV", "Qualité studio, sans perte", tw)) { gShare = false; openExportAs(0); }
    grid(3, &i, tw);
    if (tile("flac", ICON_MUSIC, "Audio FLAC", "Sans perte, ≈ 2× plus léger", tw)) { gShare = false; openExportAs(1); }
    grid(3, &i, tw);
    if (tile("midi", ICON_KEYS, "Fichier MIDI", "Pour d'autres logiciels", tw)) {
        std::string f = saveFileDialogOf("Exporter en MIDI", A.doc.P.name + ".mid", "savemidi");
        if (!f.empty()) {
            std::string e = exportMidiFile(A, f);
            A.notify(e.empty() ? "MIDI exporté : " + f.substr(f.find_last_of("/\\") + 1) : "MIDI : " + e);
        }
    }
    grid(3, &i, tw);
    if (tile("sxexp", ICON_SCORE, "Partitions", "SVG, PNG ou MusicXML", tw)) { gShare = false; sx::openDialog(A); }
    grid(3, &i, tw);
    if (tile("proj", ICON_SAVE, "Projet", "Fichier .sqproj à rouvrir ici", tw)) { gShare = false; A.saveProject(true); }
    grid(3, &i, tw);
    if (tile("stems", ICON_COPY, "Pistes séparées", "Un fichier audio par piste", tw)) {
        gShare = false;
        exportTestAction(A, "exportopt", "stems");
        openExport();
    }
    i = 0;
    ImGui::SeparatorText("Importer");
    grid(3, &i, tw);
    if (tile("imidi", ICON_KEYS, "MIDI", "Ajoute les pistes du fichier", tw)) {
        std::string f = openFileDialogOf("Importer un fichier MIDI", "midi");
        if (!f.empty()) { gShare = false; openMidiImport(f); }
    }
    grid(3, &i, tw);
    if (tile("isong", ICON_WAVE, "Audio", "WAV, MP3, FLAC → piste audio", tw)) {
        std::string f = openFileDialogOf("Importer un audio", "song");
        if (!f.empty()) { gShare = false; importAudioTrack(A, f); }
    }
    grid(3, &i, tw);
    if (tile("iaudio", ICON_ACTIVITY, "Audio → notes", "Détecteur de notes (WAV)", tw)) {
        std::string f = openFileDialogOf("Transcrire un enregistrement", "wav");
        if (!f.empty()) { gShare = false; openAudioTranscription(f); }
    }
    grid(3, &i, tw);
    if (tile("iscore", ICON_SCORE, "Partition", "PDF ou photo (reconnaissance)", tw)) {
        std::string f = openFileDialogOf("Importer une partition", "score");
        if (!f.empty()) { gShare = false; openOmr(f); }
    }
    grid(3, &i, tw);
    if (tile("ixml", ICON_SCORE, "MusicXML", ".musicxml, .xml, .mxl → pistes", tw)) {
        std::string f = openFileDialogOf("Importer une partition MusicXML", "musicxml");
        if (!f.empty()) { gShare = false; sx::importMusicXmlFile(A, f); }
    }
    grid(3, &i, tw);
    if (tile("iproj", ICON_OPEN, "Projet", "Ouvrir un fichier .sqproj", tw)) { gShare = false; A.openProject(); }
    grid(3, &i, tw);
    if (tile("iloop", ICON_LOOP, "Boucle", "WAV, MIDI ou .sqloop", tw)) {
        std::string f = openFileDialogOf("Importer une boucle", "loop");
        if (!f.empty()) { gShare = false; openLoopImport(f); }
    }
    i = 0;
    ImGui::SeparatorText("Projet");
    grid(3, &i, tw);
    if (tile("new", ICON_NEW, "Nouveau projet", "Repartir de zéro", tw)) gConfirm = 1;
    grid(3, &i, tw);
    if (tile("demo", ICON_SPARK, "Projet de démonstration", "« Jesus bleibet meine Freude » (Bach)", tw)) gConfirm = 2;
    grid(3, &i, tw);
    if (tile("demo67a", ICON_SPARK, "Démo psychédélique 1967", "« Le jardin des lanternes » : mellotron, jangle, violoncelles", tw)) gConfirm = 3;
    grid(3, &i, tw);
    if (tile("demo67b", ICON_SPARK, "Démo psychédélique 1967", "« Hymne aux couleurs » : chœurs, cuivres, coda en fondu", tw)) gConfirm = 4;
    grid(3, &i, tw);
    if (tile("demo565", ICON_SPARK, "Toccata et fugue (Bach)", "BWV 565 complète, orchestre : cordes, bois, cuivres, harpe, chœurs, orgue", tw)) gConfirm = 5;
    grid(3, &i, tw);
    if (tile("knights", ICON_SPARK, "Danse des chevaliers (Prokofiev)", "Roméo et Juliette op. 64 : cordes, cuivres, timbales, grosse caisse, cymbales", tw)) gConfirm = 6;
    grid(3, &i, tw);
    if (tile("help", ICON_HELP, "Aide rapide", "Raccourcis clavier (F1)", tw)) { gShare = false; gHelp = true; }
    ImGui::Spacing();
    ImGui::TextDisabled(ICON_CHECK "  Sauvegarde automatique : le projet est enregistré toutes les 3 secondes après une modification.");
    if (gConfirm) {
        ImGui::Separator();
        ImGui::TextColored(ImVec4(1, 0.7f, 0.3f, 1), "%s", gConfirm == 1 ? "Le projet actuel sera remplacé (pensez à l'enregistrer)." : "Le projet actuel sera remplacé par la démonstration.");
        if (ImGui::Button(gConfirm == 1 ? "Nouveau projet" : "Charger la démonstration")) {
            if (gConfirm == 1) A.newProject();
            else A.loadDemo(gConfirm - 3);
            gConfirm = 0;
            gShare = false;
        }
        ImGui::SameLine();
        if (ImGui::Button("Annuler")) gConfirm = 0;
    }
    ImGui::End();
}

void helpWindow() {
    if (!gHelp) return;
    float s = theme().scale;
    beginImportModal(ICON_HELP "  Aide rapide###help", &gHelp, ImVec2(720, 640));
    ImGui::PushTextWrapPos(0);
    ImGui::TextUnformatted("Music Learning réunit trois volets : Éducation musicale (cours de solfège interactif), Studio (console, pédales, "
                           "enregistrement) et Composition (pistes, piano roll, partition). Studio et Composition partagent le même projet.");
    ImGui::PopTextWrapPos();
    auto section = [&](const char* t, std::initializer_list<std::pair<const char*, const char*>> rows) {
        ImGui::SeparatorText(t);
        if (ImGui::BeginTable(t, 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
            for (auto& [a, b] : rows) {
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(a);
                ImGui::TableNextColumn();
                ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(col::accentHi), "%s", b);
            }
            ImGui::EndTable();
        }
    };
    ImGui::BeginChild("##helpbody", ImVec2(0, ImGui::GetContentRegionAvail().y - 40 * s));
    section("Général", {{"Lecture / pause · retour au début", "Espace · Entrée"},
                        {"Annuler / rétablir", "Ctrl+Z / Ctrl+Maj+Z"},
                        {"Nouveau · ouvrir · enregistrer", "Ctrl+N · Ctrl+O · Ctrl+S"},
                        {"Exporter (rendu audio)", "Ctrl+R"},
                        {"Piano flottant", "Ctrl+K"},
                        {"Zoom de l'interface", "Ctrl+Alt+ + / − / 0"},
                        {"Aide rapide", "F1"}});
    section("Panneaux de la Composition", {{"Pistes · Accords · Piano roll", "F5 · F6 · F7"},
                                           {"Bibliothèque · Mixeur", "F8 · F9"},
                                           {"Batteur · Texte de partition · Partition", "Maj+F5 · Maj+F6 · Maj+F7"},
                                           {"Smart Controls · Automation", "Maj+F8 · Maj+F9"}});
    section("Régions (Pistes)", {{"Copier · coller · dupliquer", "Ctrl+C · Ctrl+V · Ctrl+D"},
                                 {"Diviser à la tête de lecture · quantifier", "S · Q"},
                                 {"Supprimer", "Suppr"},
                                 {"Couloirs d'automation de la piste", "U"}});
    section("Keyframes et courbes (façon After Effects)", {{"Sélectionner · ajouter à la sélection", "clic · Maj+clic"},
                                                          {"Rectangle de sélection", "glisser dans le vide"},
                                                          {"Linéaire ↔ auto-Bézier · maintien", "Ctrl+clic · Ctrl+Alt+clic"},
                                                          {"Easy Ease · entrant · sortant", "F9 · Maj+F9 · Ctrl+Maj+F9"},
                                                          {"Clé précédente / suivante", "J / K"},
                                                          {"Tout sélectionner · copier · coller à la tête", "Ctrl+A · Ctrl+C · Ctrl+V"},
                                                          {"Poignées indépendantes", "Alt + glisser une poignée"},
                                                          {"Déplacer sans magnétisme", "Maj + glisser"}});
    section("Courbes (façon FL Studio)", {{"Ajouter un point", "double-clic · clic droit dans le vide"},
                                          {"Menu des courbes (tension, Easy Ease…)", "clic droit sur un point"},
                                          {"Supprimer un point", "Alt+clic droit"},
                                          {"Tension d'un segment", "glisser le rond au milieu"}});
    section("Piano flottant", {{"Jouer des notes", "A W S E D F T G Y H U J K"}, {"Octave − / +", "Z / X"}, {"Vélocité − / +", "C / V"}});
    ImGui::SeparatorText("Crédits des sons");
    ImGui::PushTextWrapPos(0);
    if (hd::available()) {   // sons haute définition inclus : sources et licences (attribution CC BY)
        ImGui::TextUnformatted(hd::credits().c_str());
        ImGui::Spacing();
        ImGui::TextDisabled("Sons de secours (sans les sons HD) :");
    }
    ImGui::TextDisabled("Piano : Salamander Grand Piano (Alexander Holm, CC-BY 3.0). Instruments échantillonnés : projet tonejs-instruments "
                        "(Univ. of Iowa, Karoryfer Samples, VSCO 2 Community ; CC-BY 3.0 / CC0). Batterie : Virtuosity Drums (Versilian Studios, CC0). "
                        "Synthés, percussions du monde et boîtes à rythmes : synthèse temps réel.");
    ImGui::Spacing();
    ImGui::TextDisabled("Rendu des polices : FreeType. Portions of this software are copyright © 2024 The FreeType Project "
                        "(www.freetype.org). All rights reserved. Interface : Dear ImGui (MIT).");
    ImGui::Spacing();
    ImGui::TextDisabled("Illustrations 3D : modèles originaux rendus avec Blender (Cycles). Textures PBR : Poly Haven et ambientCG "
                        "(domaine public, CC0) — bois, cuir, toile de reliure, toile de jute, polaire, tôle, papier. Icônes : Iconoir, copyright © 2021 Luca Burgio, licence MIT (iconoir.com) "
                        "et dessins originaux.");
    ImGui::Spacing();
    ImGui::TextDisabled("Projet de démonstration : J.-S. Bach, « Jesus bleibet meine Freude » (cantate BWV 147, 1723, domaine public). "
                        "Voix d'après la transcription flûte et piano de flutetunes.com (usage personnel, non commercial) ; harmonisation "
                        "du chœur et orchestration réalisées par l'application.");
    ImGui::Spacing();
    ImGui::TextDisabled("Démonstrations « psychédéliques 1967 » (« Le jardin des lanternes », « Hymne aux couleurs ») : compositions originales "
                        "écrites pour l'application dans l'esprit de l'époque ; la coda de l'hymne cite des airs traditionnels du domaine "
                        "public (« Au clair de la lune », « Frère Jacques », « Greensleeves »).");
    ImGui::Spacing();
    ImGui::TextDisabled("Toccata et fugue en ré mineur BWV 565 (J.-S. Bach) : notes d'après l'édition Bach-Gesellschaft (1867) "
                        "saisie par le Mutopia Project (mutopiaproject.org, domaine public) ; orchestration réalisée par l'application.");
    ImGui::Spacing();
    ImGui::TextDisabled("Danse des chevaliers (S. Prokofiev, Roméo et Juliette op. 64, 1935-1936) : notes et tempos d'après le fichier MIDI "
                        "de Pierre Gouin (Les Éditions Outremontaises, 2017), publié sur IMSLP sous licence Creative Commons BY-SA 4.0 ; "
                        "orchestration réalisée par l'application. L'œuvre est du domaine public dans l'Union européenne depuis 2024, "
                        "mais pas encore aux États-Unis.");
    ImGui::PopTextWrapPos();
    ImGui::EndChild();
    if (skeuo::glossButton("hclose", "Fermer", true, ImVec2(120 * s, 30 * s))) gHelp = false;
    ImGui::End();
}
}  // namespace

void openShare() { gShare = true; gConfirm = 0; }
void openHelp() { gHelp = true; }
void projectWindows(App& A) {
    shareWindow(A);
    helpWindow();
}

}  // namespace sq

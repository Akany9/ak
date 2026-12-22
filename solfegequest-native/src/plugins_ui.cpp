// Plug-ins tiers dans l'application (voir plugins.hpp).
#include "plugins.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <map>
#include <mutex>
#include <set>

#include "app.hpp"
#include "audio.hpp"
#include "icons.hpp"
#include "inst_art.hpp"
#include "plugin_host.hpp"
#include "plugin_window.hpp"
#include "project.hpp"
#include "theme.hpp"
#include "util.hpp"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace fs = std::filesystem;

namespace sq::plugins {

namespace {

// ------------------------------------------------------------------ instances par piste
struct Slot {
    std::string key;
    std::shared_ptr<plug::Instance> inst;
    plugwin::Window* win = nullptr;
    std::string trackName;
    std::vector<plug::Param> params;
    bool paramsLoaded = false;
};
std::mutex gMu;                                         // gSlots : lu par Audio::update (tout fil)
std::map<std::string, Slot> gSlots;                     // id de piste → instance
std::vector<std::shared_ptr<plug::Instance>> gGrave;    // instances retirées, détruites quand plus personne ne les tient
std::map<std::string, std::string> gFailed;             // « piste\nclé » → erreur (pas de nouvel essai à chaque image)
std::string gOpenAfter;                                 // piste dont l'interface s'ouvre dès que l'instance existe
bool gKeyHook = false;

// ------------------------------------------------------------------ catalogue
struct Cat {
    std::vector<plug::Info> infos;
    std::map<std::string, int64_t> files;   // fichier → date (analysé)
    std::vector<std::string> bad, dirs, apps;
    std::string pending;                    // fichier en cours d'analyse (plantage → exclu au prochain lancement)
    bool loaded = false;
} gCat;
std::vector<std::string> gQueue;
size_t gQueueTotal = 0;

std::string catFile() { return joinPath(dataDir(), "plugins.json"); }
std::u8string u8(const std::string& s) { return std::u8string(s.begin(), s.end()); }
int64_t mtime(const std::string& p) {
    std::error_code ec;
    auto t = fs::last_write_time(fs::path(u8(p)), ec);
    return ec ? 0 : int64_t(t.time_since_epoch().count());
}
bool exists(const std::string& p) {
    std::error_code ec;
    return fs::exists(fs::path(u8(p)), ec);
}
std::string fileStem(const std::string& p) {
    auto s = fs::path(u8(p)).stem().u8string();
    return std::string(s.begin(), s.end());
}

json infoJson(const plug::Info& i) {
    return {{"fmt", int(i.fmt)}, {"path", i.path}, {"id", i.id}, {"name", i.name}, {"vendor", i.vendor}, {"version", i.version},
            {"cat", i.category}, {"inst", i.instrument}};
}
plug::Info infoFrom(const json& j) {
    plug::Info i;
    i.fmt = plug::Format(std::clamp(j.value("fmt", 0), 0, 2));
    i.path = j.value("path", "");
    i.id = j.value("id", "");
    i.name = j.value("name", "");
    i.vendor = j.value("vendor", "");
    i.version = j.value("version", "");
    i.category = j.value("cat", "");
    i.instrument = j.value("inst", true);
    return i;
}

void saveCat() {
    json j = json::object();
    j["infos"] = json::array();
    for (auto& i : gCat.infos) j["infos"].push_back(infoJson(i));
    j["files"] = gCat.files;
    j["bad"] = gCat.bad;
    j["dirs"] = gCat.dirs;
    j["apps"] = gCat.apps;
    j["pending"] = gCat.pending;
    writeFile(catFile(), j.dump(1));
}

void loadCat() {
    if (gCat.loaded) return;
    gCat.loaded = true;
    std::string t;
    if (!readFile(catFile(), t)) return;
    try {
        json j = json::parse(t);
        if (j.contains("infos"))
            for (auto& x : j["infos"]) gCat.infos.push_back(infoFrom(x));
        if (j.contains("files")) gCat.files = j["files"].get<std::map<std::string, int64_t>>();
        if (j.contains("bad")) gCat.bad = j["bad"].get<std::vector<std::string>>();
        if (j.contains("dirs")) gCat.dirs = j["dirs"].get<std::vector<std::string>>();
        if (j.contains("apps")) gCat.apps = j["apps"].get<std::vector<std::string>>();
        std::string pend = j.value("pending", "");
        if (!pend.empty()) {   // l'application s'est arrêtée pendant l'analyse de ce fichier : il est écarté
            gCat.bad.push_back(pend);
            saveCat();
        }
    } catch (...) {
    }
}

void probeOne(const std::string& f, std::string* err) {
    gCat.pending = f;
    saveCat();
    std::string e;
    auto infos = plug::probe(f, &e);
    gCat.pending.clear();
    gCat.infos.erase(std::remove_if(gCat.infos.begin(), gCat.infos.end(), [&](auto& i) { return i.path == f; }), gCat.infos.end());
    for (auto& i : infos) gCat.infos.push_back(i);
    gCat.files[f] = mtime(f);
    if (infos.empty() && err) *err = e.empty() ? "aucun instrument dans ce fichier" : e;
    saveCat();
}

void startScan(bool all) {
    loadCat();
    auto dirs = plug::standardDirs();
    dirs.insert(dirs.end(), gCat.dirs.begin(), gCat.dirs.end());
    auto files = plug::listFiles(dirs);
    // fichiers disparus : retirés du catalogue
    gCat.infos.erase(std::remove_if(gCat.infos.begin(), gCat.infos.end(), [](auto& i) { return !exists(i.path); }), gCat.infos.end());
    for (auto it = gCat.files.begin(); it != gCat.files.end();) it = exists(it->first) ? std::next(it) : gCat.files.erase(it);
    gQueue.clear();
    for (auto& f : files) {
        if (std::find(gCat.bad.begin(), gCat.bad.end(), f) != gCat.bad.end()) continue;
        auto it = gCat.files.find(f);
        if (all || it == gCat.files.end() || it->second != mtime(f)) gQueue.push_back(f);
    }
    std::reverse(gQueue.begin(), gQueue.end());
    gQueueTotal = gQueue.size();
    saveCat();
}

const plug::Info* catInfo(const std::string& path, const std::string& id) {
    for (auto& i : gCat.infos)
        if (i.path == path && (id.empty() || i.id == id)) return &i;
    return nullptr;
}

// ------------------------------------------------------------------ applications autonomes (.exe, Windows)
#ifdef _WIN32
struct AppWin {
    std::string path, name;
    plugwin::Window* w = nullptr;
    HANDLE proc = nullptr;
    DWORD pid = 0;
    HWND child = nullptr;
    LONG_PTR oldStyle = 0;
    double t0 = 0;
};
std::vector<AppWin> gApps;

std::wstring widen(const std::string& s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
    std::wstring w(size_t(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), w.data(), n);
    return w;
}

bool launchApp(App& a, const std::string& path) {
    STARTUPINFOW si{};
    si.cb = sizeof si;
    PROCESS_INFORMATION pi{};
    std::wstring cmd = L"\"" + widen(path) + L"\"";
    std::wstring dir = fs::path(u8(path)).parent_path().wstring();
    if (!CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, dir.c_str(), &si, &pi)) {
        a.notify("Impossible de lancer l'application (erreur " + std::to_string(GetLastError()) + ")");
        return false;
    }
    CloseHandle(pi.hThread);
    AppWin w;
    w.path = path;
    w.name = fileStem(path);
    w.proc = pi.hProcess;
    w.pid = pi.dwProcessId;
    w.t0 = ImGui::GetTime();
    w.w = plugwin::create(w.name + " — Music Learning", 1000, 680, true);
    gApps.push_back(w);
    a.notify("Lancement de « " + w.name + " »…");
    return true;
}

struct FindCtx { DWORD pid; HWND found; };
BOOL CALLBACK findWin(HWND h, LPARAM lp) {
    auto* c = reinterpret_cast<FindCtx*>(lp);
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    if (pid == c->pid && IsWindowVisible(h) && !GetWindow(h, GW_OWNER)) {
        RECT r;
        GetWindowRect(h, &r);
        if (r.right - r.left > 120 && r.bottom - r.top > 80) { c->found = h; return FALSE; }
    }
    return TRUE;
}

void detach(AppWin& w) {
    if (w.child && IsWindow(w.child)) {
        SetParent(w.child, nullptr);
        SetWindowLongPtrW(w.child, GWL_STYLE, w.oldStyle);
        PostMessageW(w.child, WM_CLOSE, 0, 0);
    }
    w.child = nullptr;
}

void appsIdle(App& a) {
    for (size_t i = 0; i < gApps.size();) {
        AppWin& w = gApps[i];
        bool exited = WaitForSingleObject(w.proc, 0) == WAIT_OBJECT_0;
        bool closed = plugwin::takeClosed(w.w);
        if (closed) detach(w);
        if (closed || exited || (!w.child && ImGui::GetTime() - w.t0 > 25)) {
            if (!closed && !exited) a.notify("« " + w.name + " » n'a pas ouvert de fenêtre à intégrer.");
            plugwin::destroy(w.w);
            CloseHandle(w.proc);
            gApps.erase(gApps.begin() + long(i));
            continue;
        }
        HWND host = static_cast<HWND>(plugwin::native(w.w));
        if (!w.child) {
            FindCtx c{w.pid, nullptr};
            EnumWindows(findWin, LPARAM(&c));
            if (c.found) {   // fenêtre principale de l'application : devient enfant de la fenêtre hôte
                RECT r;
                GetClientRect(c.found, &r);
                w.child = c.found;
                w.oldStyle = GetWindowLongPtrW(c.found, GWL_STYLE);
                LONG_PTR st = (w.oldStyle & ~LONG_PTR(WS_POPUP | WS_CAPTION | WS_THICKFRAME | WS_MINIMIZEBOX | WS_MAXIMIZEBOX | WS_SYSMENU)) | WS_CHILD;
                SetWindowLongPtrW(c.found, GWL_STYLE, st);
                SetParent(c.found, host);
                int cw = std::clamp(int(r.right - r.left), 320, 1600), ch = std::clamp(int(r.bottom - r.top), 200, 1000);
                plugwin::setClientSize(w.w, cw, ch);
                SetWindowPos(c.found, nullptr, 0, 0, cw, ch, SWP_NOZORDER | SWP_FRAMECHANGED | SWP_SHOWWINDOW);
            }
        }
        int cw, ch;
        if (w.child && plugwin::takeResized(w.w, &cw, &ch)) MoveWindow(w.child, 0, 0, cw, ch, TRUE);
        ++i;
    }
}
#endif

// ------------------------------------------------------------------ fenêtres d'interface
void closeWin(Slot& s) {
    if (!s.win) return;
    if (s.inst) s.inst->closeEditor();
    plugwin::destroy(s.win);
    s.win = nullptr;
}

bool keyToPiano(int key, bool down, bool mods) { return app().pianoKey(ImGuiKey(key), down, mods); }

}  // namespace

// ======================================================================== API
std::shared_ptr<plug::Instance> forTrack(const std::string& trackId) {
    std::lock_guard<std::mutex> l(gMu);
    auto it = gSlots.find(trackId);
    return it == gSlots.end() ? nullptr : it->second.inst;
}

std::string displayName(const std::string& inst) {
    plug::Info i;
    if (!plug::parseKey(inst, &i)) return inst;
    loadCat();
    if (const plug::Info* c = catInfo(i.path, i.id)) return c->name;
    return i.name;
}

void sync(const Project& p) {
    loadCat();
    std::set<std::string> live;
    for (auto& t : p.tracks) {
        if (!plug::isPluginKey(t.inst)) continue;
        live.insert(t.id);
        {
            std::lock_guard<std::mutex> l(gMu);
            auto it = gSlots.find(t.id);
            if (it != gSlots.end() && it->second.key == t.inst) { it->second.trackName = t.name; continue; }
        }
        std::string fk = t.id + "\n" + t.inst;
        if (gFailed.count(fk)) continue;
        plug::Info I;
        plug::parseKey(t.inst, &I);
        if (const plug::Info* c = catInfo(I.path, I.id)) I = *c;
        std::string err;
        std::shared_ptr<plug::Instance> inst(plug::load(I, &err).release());
        if (inst && !inst->activate(Audio::kRate, Audio::kMaxBlock)) { err = inst->error(); inst.reset(); }
        if (!inst) {
            gFailed[fk] = err.empty() ? "chargement impossible" : err;
            app().notify("Plug-in « " + I.name + " » : " + gFailed[fk]);
            continue;
        }
        if (t.extra.contains("plugState") && t.extra["plugState"].is_string()) inst->loadState(plug::unb64(t.extra["plugState"].get<std::string>()));
        Slot old;
        {
            std::lock_guard<std::mutex> l(gMu);
            Slot& s = gSlots[t.id];
            old = std::move(s);
            s = Slot{};
            s.key = t.inst;
            s.inst = inst;
            s.trackName = t.name;
        }
        closeWin(old);
        if (old.inst) gGrave.push_back(std::move(old.inst));
    }
    std::vector<Slot> gone;
    {
        std::lock_guard<std::mutex> l(gMu);
        for (auto it = gSlots.begin(); it != gSlots.end();)
            if (!live.count(it->first)) { gone.push_back(std::move(it->second)); it = gSlots.erase(it); }
            else ++it;
    }
    for (auto& s : gone) {
        closeWin(s);
        if (s.inst) gGrave.push_back(std::move(s.inst));
    }
}

void openEditor(App& a, const std::string& trackId) {
    Slot* s = nullptr;
    {
        std::lock_guard<std::mutex> l(gMu);
        auto it = gSlots.find(trackId);
        if (it != gSlots.end()) s = &it->second;
    }
    if (!s || !s->inst) return;
    if (s->win) { plugwin::raise(s->win); return; }
    if (!s->inst->hasEditor()) { a.notify("Ce plug-in n'a pas d'interface : réglez-le dans Smart Controls."); return; }
    std::string title = s->inst->info().name + " — " + s->trackName;
    s->win = plugwin::create(title, 640, 400, false);
    if (!s->win) { a.notify("Fenêtre du plug-in impossible à créer"); return; }
    int w = 640, h = 400;
    if (!s->inst->openEditor(plugwin::native(s->win), &w, &h)) {
        a.notify("Interface du plug-in : " + s->inst->error());
        plugwin::destroy(s->win);
        s->win = nullptr;
        return;
    }
    plugwin::setClientSize(s->win, w, h);
    plugwin::setResizable(s->win, s->inst->editorResizable());
}

void allNotesOff() {
    for (int m : std::vector<int>(app().piano.held)) app().pianoPress(m, false);
    audio().panic();
}

void idle(App& a) {
    if (!gKeyHook) {
        plugwin::setKeyHandler(keyToPiano);
        gKeyHook = true;
    }
    // piste sélectionnée : reçoit l'entrée MIDI matérielle
    int sel = -1;
    for (size_t i = 0; i < a.doc.P.tracks.size(); ++i)
        if (a.doc.P.tracks[i].id == a.doc.selTrack) sel = int(i);
    audio().liveTrack = sel;

    std::vector<std::string> ids;
    {
        std::lock_guard<std::mutex> l(gMu);
        for (auto& [id, s] : gSlots) ids.push_back(id);
    }
    for (auto& id : ids) {
        Slot* s;
        {
            std::lock_guard<std::mutex> l(gMu);
            auto it = gSlots.find(id);
            if (it == gSlots.end()) continue;
            s = &it->second;
        }
        if (!s->inst) continue;
        s->inst->idle();
        if (!s->win) continue;
        if (plugwin::takeClosed(s->win) || s->inst->takeEditorClosed()) { closeWin(*s); continue; }
        int w, h;
        if (s->inst->takeResizeRequest(&w, &h)) plugwin::setClientSize(s->win, w, h);
        else if (plugwin::takeResized(s->win, &w, &h)) {
            int rw = w, rh = h;
            s->inst->resizeEditor(&rw, &rh);
            if (rw != w || rh != h) plugwin::setClientSize(s->win, rw, rh);
        }
    }
    if (!gOpenAfter.empty() && forTrack(gOpenAfter)) {
        std::string id = gOpenAfter;
        gOpenAfter.clear();
        openEditor(a, id);
    }
    // instances retirées : détruites sur le fil principal quand le moteur audio ne les tient plus
    gGrave.erase(std::remove_if(gGrave.begin(), gGrave.end(), [](auto& p) { return p.use_count() == 1; }), gGrave.end());
    // analyse : un fichier par image
    if (!gQueue.empty()) {
        std::string f = gQueue.back();
        gQueue.pop_back();
        probeOne(f, nullptr);
        if (gQueue.empty()) {
            size_t n = 0;
            for (auto& i : gCat.infos) n += i.instrument;
            a.notify("Analyse terminée : " + std::to_string(n) + " instrument(s) plug-in.");
        }
    }
#ifdef _WIN32
    appsIdle(a);
#endif
}

void storeStates(Project& p) {
    std::lock_guard<std::mutex> l(gMu);
    for (auto& t : p.tracks) {
        auto it = gSlots.find(t.id);
        if (it == gSlots.end() || !it->second.inst || it->second.key != t.inst) continue;
        auto st = it->second.inst->saveState();
        if (!st.empty()) t.extra["plugState"] = plug::b64(st);
    }
}

void shutdown() {
    std::lock_guard<std::mutex> l(gMu);
    // le moteur audio est arrêté : interfaces fermées, plug-ins désactivés ; les instances restent en mémoire
    // jusqu'à la fin du processus (certaines bibliothèques supportent mal d'être détruites à la sortie)
    static auto* keep = new std::vector<std::shared_ptr<plug::Instance>>();
    for (auto& [id, s] : gSlots) {
        closeWin(s);
        if (s.inst) { s.inst->deactivate(); keep->push_back(s.inst); }
    }
    for (auto& g : gGrave) keep->push_back(g);
    gGrave.clear();
#ifdef _WIN32
    for (auto& w : gApps) { detach(w); plugwin::destroy(w.w); CloseHandle(w.proc); }
    gApps.clear();
#endif
}

// ======================================================================== Bibliothèque
void libraryRows(App& a, const std::function<bool(const std::string&)>& match) {
    loadCat();
    const float s = theme().scale;
    size_t nInst = 0, nFx = 0;
    for (auto& i : gCat.infos) (i.instrument ? nInst : nFx)++;
    char head[96];
    std::snprintf(head, sizeof head, "Plug-ins (%zu)###plugins", nInst);
    if (!ImGui::CollapsingHeader(head)) return;
    ImGui::PushID("plugins");
    // barre d'outils
    if (ImGui::SmallButton(ICON_SEARCH "  Analyser")) startScan(false);
    tooltip("Cherche les plug-ins VST3 et CLAP installés (dossiers standard et dossiers ajoutés)");
    ImGui::SameLine();
    if (ImGui::SmallButton(ICON_PLUS "  Fichier…")) {
        std::string f = openFileDialogOf("Ajouter un plug-in (VST3 ou CLAP)", "plugin");
        if (!f.empty()) {
            // binaire choisi dans un paquet .vst3 : on garde le paquet
            std::string pkg = f;
            for (fs::path p = fs::path(u8(f)); !p.empty() && p != p.parent_path(); p = p.parent_path()) {
                auto ext = p.extension().u8string();
                if ((ext == u8".vst3" || ext == u8".VST3") && fs::is_directory(p)) { auto u = p.u8string(); pkg = std::string(u.begin(), u.end()); }
            }
            std::string err;
            probeOne(pkg, &err);
            a.notify(err.empty() ? "Plug-in ajouté : " + fileStem(pkg) : "Plug-in : " + err);
        }
    }
    tooltip("Ajouter un fichier .vst3 ou .clap");
    ImGui::SameLine();
    if (ImGui::SmallButton(ICON_FOLDER "  Dossier…")) ImGui::OpenPopup("##adddir");
    tooltip("Ajouter un dossier où chercher des plug-ins");
#ifdef _WIN32
    ImGui::SameLine();
    if (ImGui::SmallButton(ICON_DETACH "  Application…")) {
        std::string f = openFileDialogOf("Intégrer une application d'instrument (.exe)", "exe");
        if (!f.empty()) {
            if (std::find(gCat.apps.begin(), gCat.apps.end(), f) == gCat.apps.end()) { gCat.apps.push_back(f); saveCat(); }
            launchApp(a, f);
        }
    }
    tooltip("Version autonome d'un instrument (.exe), affichée dans une fenêtre du logiciel.\n"
            "Les notes du clavier lui parviennent par la sortie MIDI choisie (port virtuel, ex. loopMIDI).");
#endif
    if (ImGui::BeginPopup("##adddir")) {
        static char dir[512] = "";
        ImGui::TextUnformatted("Dossier de plug-ins :");
        ImGui::SetNextItemWidth(320 * s);
        ImGui::InputText("##dir", dir, sizeof dir);
        if (ImGui::Button("Ajouter et analyser") && dir[0]) {
            gCat.dirs.push_back(dir);
            dir[0] = 0;
            startScan(false);
            ImGui::CloseCurrentPopup();
        }
        if (!gCat.dirs.empty()) {
            ImGui::Separator();
            for (size_t i = 0; i < gCat.dirs.size(); ++i) {
                ImGui::PushID(int(i));
                if (ImGui::SmallButton(ICON_X)) { gCat.dirs.erase(gCat.dirs.begin() + long(i)); saveCat(); ImGui::PopID(); break; }
                ImGui::SameLine();
                ImGui::TextUnformatted(gCat.dirs[i].c_str());
                ImGui::PopID();
            }
        }
        ImGui::EndPopup();
    }
    if (!gQueue.empty()) {
        float f = gQueueTotal ? 1.f - float(gQueue.size()) / float(gQueueTotal) : 0.f;
        ImGui::ProgressBar(f, ImVec2(-1, 0), ("Analyse : " + fileStem(gQueue.back())).c_str());
    }
    if (gCat.infos.empty() && gQueue.empty()) {
        ImGui::PushTextWrapPos(0);
        ImGui::TextDisabled("Aucun plug-in. Cliquez sur « Analyser » pour chercher les instruments VST3 / CLAP installés, "
                            "ou ajoutez un fichier .vst3 / .clap.");
        ImGui::PopTextWrapPos();
    }
    Track* st = a.doc.P.track(a.doc.selTrack);
    std::vector<const plug::Info*> rows;
    for (auto& i : gCat.infos)
        if (i.instrument && (match(i.name) || match(i.vendor))) rows.push_back(&i);
    std::sort(rows.begin(), rows.end(), [](auto* x, auto* y) { return x->name < y->name; });
    for (const plug::Info* i : rows) {
        std::string k = plug::key(*i);
        ImGui::PushID(k.c_str());
        bool cur = st && st->inst == k;
        const float rowH = 34 * s;
        ImVec2 rp = ImGui::GetCursorScreenPos();
        bool clicked = ImGui::Selectable("##row", cur, ImGuiSelectableFlags_AllowOverlap, ImVec2(ImGui::GetContentRegionAvail().x - 30 * s, rowH));
        {
            ImDrawList* dl = ImGui::GetWindowDrawList();
            art::tile(dl, k, ImVec2(rp.x + 2 * s, rp.y + 2 * s), rowH - 4 * s, col::accent, 7 * s);
            float th = ImGui::GetTextLineHeight();
            dl->AddText(ImVec2(rp.x + rowH + 8 * s, rp.y + rowH / 2 - th + 1 * s), cur ? IM_COL32_WHITE : ImGui::GetColorU32(ImGuiCol_Text), i->name.c_str());
            std::string sub = std::string(plug::formatName(i->fmt)) + (i->vendor.empty() ? "" : " · " + i->vendor);
            dl->AddText(theme().f.small, theme().f.small->FontSize, ImVec2(rp.x + rowH + 8 * s, rp.y + rowH / 2 + 1 * s), ImGui::GetColorU32(ImGuiCol_TextDisabled), sub.c_str());
        }
        if (clicked && st && st->kind != "audio") {
            std::string tid = st->id, name = i->name;
            a.doc.edit("Changer d'instrument", [&](Project& Q) {
                if (Track* tr = Q.track(tid)) {
                    tr->inst = k;
                    tr->kind = "inst";
                    tr->extra.erase("plugState");
                    tr->extra.erase("patch");
                }
            });
            gOpenAfter = tid;
        }
        tooltip(st ? ("Utiliser pour la piste « " + st->name + " » (ouvre son interface)").c_str() : "Ajoutez une piste avec « + »");
        ImGui::SameLine();
        ImGui::SetCursorPosX(ImGui::GetWindowContentRegionMax().x - 26 * s);
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + (rowH - ImGui::GetFrameHeight()) / 2);
        if (ImGui::SmallButton(ICON_PLUS)) {
            a.addTrack(k, i->name);
            gOpenAfter = a.doc.selTrack;
        }
        tooltip("Nouvelle piste jouée par ce plug-in");
        ImGui::PopID();
    }
    if (nFx) ImGui::TextDisabled("%zu effet(s) plug-in trouvé(s) (non utilisés comme instrument)", nFx);
#ifdef _WIN32
    for (size_t i = 0; i < gCat.apps.size(); ++i) {
        ImGui::PushID(int(1000 + i));
        std::string n = fileStem(gCat.apps[i]);
        if (match(n)) {
            if (ImGui::Selectable((std::string(ICON_DETACH "  ") + n + "  (application)").c_str(), false, ImGuiSelectableFlags_AllowOverlap,
                                  ImVec2(ImGui::GetContentRegionAvail().x - 30 * s, 0)))
                launchApp(a, gCat.apps[i]);
            tooltip("Ouvrir l'application dans une fenêtre du logiciel");
            ImGui::SameLine();
            ImGui::SetCursorPosX(ImGui::GetWindowContentRegionMax().x - 26 * s);
            if (ImGui::SmallButton(ICON_X)) { gCat.apps.erase(gCat.apps.begin() + long(i)); saveCat(); ImGui::PopID(); break; }
            tooltip("Retirer de la liste");
        }
        ImGui::PopID();
    }
#endif
    ImGui::PopID();
}

// ======================================================================== Smart Controls
void smartPanel(App& a, const Track& t) {
    const float s = theme().scale;
    std::shared_ptr<plug::Instance> inst;
    Slot* slot = nullptr;
    {
        std::lock_guard<std::mutex> l(gMu);
        auto it = gSlots.find(t.id);
        if (it != gSlots.end()) { slot = &it->second; inst = it->second.inst; }
    }
    ImGui::PushID("plugsmart");
    if (!inst) {
        auto f = gFailed.find(t.id + "\n" + t.inst);
        ImGui::PushStyleColor(ImGuiCol_Text, col::rec);
        ImGui::TextWrapped("Plug-in non chargé : %s", f != gFailed.end() ? f->second.c_str() : "en attente");
        ImGui::PopStyleColor();
        if (ImGui::Button(ICON_RESET "  Réessayer")) {
            gFailed.erase(t.id + "\n" + t.inst);
            sync(a.doc.P);
            audio().update(a.doc.P);
        }
        ImGui::PopID();
        return;
    }
    const plug::Info& I = inst->info();
    ImGui::TextDisabled("%s%s%s", plug::formatName(I.fmt), I.vendor.empty() ? "" : (" · " + I.vendor).c_str(),
                        I.version.empty() ? "" : (" · " + I.version).c_str());
    bool open = slot->win != nullptr;
    if (ImGui::Button(open ? ICON_EYE "  Interface ouverte" : ICON_EYE "  Afficher l'interface")) openEditor(a, t.id);
    tooltip("Fenêtre du plug-in (son interface d'origine)");
    ImGui::SameLine();
    if (ImGui::Button(ICON_KEYBOARD "  Clavier")) a.piano.open = !a.piano.open;
    tooltip("Piano à l'écran (Ctrl+K). Les touches du clavier d'ordinateur jouent aussi quand la fenêtre du plug-in est au premier plan.");
    ImGui::SameLine();
    if (ImGui::Button(ICON_BAN "  Couper")) allNotesOff();
    tooltip("Relâcher toutes les notes tenues");
    ImGui::Spacing();

    // réglages génériques (paramètres publiés par le plug-in)
    if (!slot->paramsLoaded || ImGui::SmallButton(ICON_RESET)) {
        slot->params = inst->params();
        slot->paramsLoaded = true;
    }
    ImGui::SameLine();
    static char filt[64] = "";
    ImGui::SetNextItemWidth(220 * s);
    ImGui::InputTextWithHint("##pf", "Filtrer les paramètres…", filt, sizeof filt);
    std::string fl = filt;
    for (auto& c : fl) c = char(std::tolower(static_cast<unsigned char>(c)));
    int shown = 0, total = 0;
    float colW = std::max(200 * s, (ImGui::GetContentRegionAvail().x - 8 * s) / 2);
    int ncol = std::max(1, int((ImGui::GetContentRegionAvail().x + 8 * s) / (colW + 8 * s)));
    if (ImGui::BeginTable("##params", ncol, ImGuiTableFlags_SizingStretchSame)) {
        for (auto& p : slot->params) {
            if (p.hidden) continue;
            ++total;
            if (!fl.empty()) {
                std::string n = p.name;
                for (auto& c : n) c = char(std::tolower(static_cast<unsigned char>(c)));
                if (n.find(fl) == std::string::npos) continue;
            }
            if (shown >= 160) continue;
            ++shown;
            ImGui::TableNextColumn();
            ImGui::PushID(int(p.id));
            double v = inst->param(p.id);
            std::string txt;   // texte du plug-in, « % » échappé (chaîne de format ImGui)
            for (char c : inst->paramText(p.id, v)) { txt += c; if (c == '%') txt += '%'; }
            ImGui::TextUnformatted(p.name.c_str());
            ImGui::SetNextItemWidth(-1);
            if (p.readOnly) ImGui::BeginDisabled();
            if (p.steps > 0 && p.steps < 256) {
                int k = int(std::lround((v - p.min) / std::max(1e-9, p.max - p.min) * p.steps));
                if (ImGui::SliderInt("##v", &k, 0, p.steps, txt.c_str())) inst->setParam(p.id, p.min + (p.max - p.min) * k / p.steps);
            } else {
                float f = float(v);
                if (ImGui::SliderFloat("##v", &f, float(p.min), float(p.max), txt.c_str())) inst->setParam(p.id, f);
                if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(0)) inst->setParam(p.id, p.def);
            }
            if (p.readOnly) ImGui::EndDisabled();
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    if (total == 0) ImGui::TextDisabled("Ce plug-in ne publie pas de paramètres : utilisez son interface.");
    else if (shown < total) ImGui::TextDisabled("%d / %d paramètres affichés (filtrez pour en voir d'autres)", shown, total);
    ImGui::PopID();
}

// ======================================================================== tests (SQ_TEST)
void testAction(App& a, const std::string& k, const std::string& v) {
    if (k == "plugadd") {   // plugadd=<fichier> : analyse, nouvelle piste, interface ouverte
        std::string err;
        probeOne(v, &err);
        for (auto& i : gCat.infos)
            if (i.path == v && i.instrument) {
                a.addTrack(plug::key(i), i.name);
                gOpenAfter = a.doc.selTrack;
                break;
            }
    }
    if (k == "plugscan") startScan(true);
    if (k == "plugrender") {   // rendu hors temps réel de la piste sélectionnée (une note) : niveau sur la sortie d'erreur
        Project P = a.doc.P;
        for (auto& t : P.tracks) {
            t.mute = t.id != a.doc.selTrack;
            if (t.id == a.doc.selTrack) {
                Region r;
                r.id = "rt";
                r.s = 0;
                r.len = r.ll = 4;
                r.notes.push_back({0, 2, 69, 100});
                t.regions = {r};
            }
        }
        Audio::RenderJob j;
        j.start = 0;
        j.end = 4;
        auto pcm = Audio::renderProject(P, j);
        double e = 0;
        for (float x : pcm) e += double(x) * x;
        std::fprintf(stderr, "plugrender: %zu trames, rms %.4f\n", pcm.size() / 2, pcm.empty() ? 0.0 : std::sqrt(e / double(pcm.size())));
    }
}

}  // namespace sq::plugins

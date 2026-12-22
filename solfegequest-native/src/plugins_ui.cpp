// Plug-ins tiers dans l'application (voir plugins.hpp).
#include "plugins.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwctype>
#include <filesystem>
#include <map>
#include <mutex>
#include <set>
#include <utility>

#include "app.hpp"
#include "audio.hpp"
#include "builtin_plugins.hpp"
#include "icons.hpp"
#include "inst_art.hpp"
#include "plugin_host.hpp"
#include "plugin_window.hpp"
#include "project.hpp"
#include "skeuo.hpp"
#include "theme.hpp"
#include "util.hpp"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>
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
std::string gLoading;                                   // plug-in en cours de chargement (écran d'attente)
std::set<std::string> gAnnounced;                       // chargements annoncés (l'écran d'attente a été affiché)
bool gResync = false;                                   // relancer sync() à l'image suivante
std::string gOpenAfter;                                 // piste dont l'interface s'ouvre dès que l'instance existe
bool gKeyHook = false;

// effets insérés : 10 emplacements par piste (console façon FL Studio)
constexpr int kIns = 10;
struct InsSlot {
    std::string key;
    std::shared_ptr<plug::Instance> inst;
    plugwin::Window* win = nullptr;
    bool on = true;
    float mix = 1;
};
std::map<std::string, std::array<InsSlot, kIns>> gIns;  // id de piste → emplacements (sous gMu)
std::set<std::string> gPanels;                          // fenêtres de réglages ouvertes : « t:<piste> » ou « i:<piste>#<k> »
bool gManagerOpen = false;

// ------------------------------------------------------------------ catalogue
struct Cat {
    std::vector<plug::Info> infos;
    std::map<std::string, int64_t> files;   // fichier → date (analysé)
    std::vector<std::string> bad, dirs, apps;
    std::set<std::string> fav;              // clés favorites (en tête des listes)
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
    i.fmt = plug::Format(std::clamp(j.value("fmt", 0), 0, 3));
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
    j["fav"] = gCat.fav;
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
        if (j.contains("fav")) gCat.fav = j["fav"].get<std::set<std::string>>();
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

// ------------------------------------------------------------------ Native Instruments (Kontakt, Native Access)
// Lecture seule du registre et des dossiers : noms des produits installés, dossiers VST3 choisis à l'installation.
// Aucun fichier de bibliothèque n'est ouvert (formats propriétaires non lus).
struct NiLib { std::string name, dir; bool present = false; };
struct NiState {
    bool scanned = false;
    std::string nativeAccess;           // exécutable de Native Access
    std::vector<std::string> vst3Dirs;  // dossiers VST3 déclarés par les installateurs NI
    std::vector<NiLib> libs;            // bibliothèques (ContentDir)
} gNi;

#ifdef _WIN32
std::string narrow(const std::wstring& w) {
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(size_t(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), s.data(), n, nullptr, nullptr);
    return s;
}
#endif

void scanNi(bool force = false) {
    if (gNi.scanned && !force) return;
    gNi = NiState{};
    gNi.scanned = true;
#ifdef _WIN32
    std::error_code ec;
    for (const wchar_t* pf : {L"ProgramW6432", L"ProgramFiles"}) {
        wchar_t buf[MAX_PATH];
        DWORD k = GetEnvironmentVariableW(pf, buf, MAX_PATH);
        if (!k || k >= MAX_PATH) continue;
        fs::path p = fs::path(buf) / L"Native Instruments" / L"Native Access" / L"Native Access.exe";
        if (fs::exists(p, ec)) { gNi.nativeAccess = narrow(p.wstring()); break; }
    }
    HKEY root;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Native Instruments", 0, KEY_READ | KEY_WOW64_64KEY, &root) != ERROR_SUCCESS) return;
    wchar_t sub[256];
    for (DWORD i = 0;; ++i) {
        DWORD sl = 256;
        if (RegEnumKeyExW(root, i, sub, &sl, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS) break;
        HKEY k;
        if (RegOpenKeyExW(root, sub, 0, KEY_READ | KEY_WOW64_64KEY, &k) != ERROR_SUCCESS) continue;
        wchar_t vn[256];
        BYTE data[2048];
        std::string content;
        for (DWORD j = 0;; ++j) {
            DWORD nl = 256, dl = sizeof data - 2, type = 0;
            if (RegEnumValueW(k, j, vn, &nl, nullptr, &type, data, &dl) != ERROR_SUCCESS) break;
            if (type != REG_SZ && type != REG_EXPAND_SZ) continue;
            data[dl] = data[dl + 1] = 0;
            std::wstring name(vn, nl), val(reinterpret_cast<wchar_t*>(data));
            while (!val.empty() && val.back() == L'\0') val.pop_back();
            if (val.empty()) continue;
            std::wstring up = name;
            for (auto& c : up) c = wchar_t(std::towupper(c));
            if (up.find(L"VST3") != std::wstring::npos && fs::is_directory(fs::path(val), ec)) gNi.vst3Dirs.push_back(narrow(val));
            if (up == L"CONTENTDIR") content = narrow(val);
        }
        RegCloseKey(k);
        if (!content.empty()) gNi.libs.push_back({narrow(sub), content, fs::is_directory(u8(content), ec)});
    }
    RegCloseKey(root);
    std::sort(gNi.vst3Dirs.begin(), gNi.vst3Dirs.end());
    gNi.vst3Dirs.erase(std::unique(gNi.vst3Dirs.begin(), gNi.vst3Dirs.end()), gNi.vst3Dirs.end());
    std::sort(gNi.libs.begin(), gNi.libs.end(), [](auto& a, auto& b) { return a.name < b.name; });
#endif
}

#ifdef _WIN32
void shellOpen(const std::string& target) {   // application ou adresse web
    std::wstring w = fs::path(u8(target)).wstring();
    if (target.rfind("http", 0) == 0) w.assign(target.begin(), target.end());
    ShellExecuteW(nullptr, L"open", w.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}
#endif

bool isKontakt(const plug::Info& i) {
    std::string n = i.name;
    for (auto& c : n) c = char(std::tolower(static_cast<unsigned char>(c)));
    return n.find("kontakt") != std::string::npos;
}

void startScan(bool all) {
    loadCat();
    scanNi(true);
    auto dirs = plug::standardDirs();
    dirs.insert(dirs.end(), gNi.vst3Dirs.begin(), gNi.vst3Dirs.end());   // dossiers VST3 choisis dans Native Access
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

const std::vector<plug::Info>& builtins() {
    static const std::vector<plug::Info> b = plug::builtin::list();
    return b;
}
const plug::Info* catInfo(const std::string& path, const std::string& id) {
    if (path == "builtin")
        for (auto& i : builtins())
            if (i.id == id) return &i;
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

void closeWin(InsSlot& s) {
    if (!s.win) return;
    if (s.inst) s.inst->closeEditor();
    plugwin::destroy(s.win);
    s.win = nullptr;
}

bool keyToPiano(int key, bool down, bool mods) { return app().pianoKey(ImGuiKey(key), down, mods); }

// instance prête (chargée, activée, état restauré)
std::shared_ptr<plug::Instance> makeInst(const std::string& key, const std::string& state, std::string* err) {
    plug::Info I;
    plug::parseKey(key, &I);
    if (const plug::Info* c = catInfo(I.path, I.id)) I = *c;
    std::shared_ptr<plug::Instance> inst(plug::load(I, err).release());
    if (inst && !inst->activate(Audio::kRate, Audio::kMaxBlock)) { *err = inst->error(); inst.reset(); }
    if (inst && !state.empty()) inst->loadState(plug::unb64(state));
    return inst;
}

struct InsDesc { std::string key, state; bool on = true; float mix = 1; };
std::array<InsDesc, kIns> parseInserts(const Track& t) {
    std::array<InsDesc, kIns> d;
    if (!t.extra.contains("inserts") || !t.extra["inserts"].is_array()) return d;
    const json& a = t.extra["inserts"];
    for (size_t k = 0; k < a.size() && k < size_t(kIns); ++k) {
        if (!a[k].is_object()) continue;
        d[k].key = a[k].value("k", "");
        d[k].state = a[k].value("st", "");
        d[k].on = a[k].value("on", true);
        d[k].mix = std::clamp(a[k].value("mix", 1.f), 0.f, 1.f);
    }
    return d;
}

// édition de la liste des inserts d'une piste (tableau de 10 entrées au plus)
void editInserts(App& a, const std::string& tid, const char* label, const std::function<void(json&)>& fn) {
    a.doc.edit(label, [&](Project& Q) {
        Track* t = Q.track(tid);
        if (!t) return;
        if (!t->extra.contains("inserts") || !t->extra["inserts"].is_array()) t->extra["inserts"] = json::array();
        json& arr = t->extra["inserts"];
        while (arr.size() < size_t(kIns)) arr.push_back(json::object());
        fn(arr);
        while (!arr.empty() && (!arr.back().is_object() || arr.back().value("k", "").empty())) arr.erase(arr.size() - 1);
        if (arr.empty()) t->extra.erase("inserts");
    });
}

}  // namespace

// ======================================================================== API
std::shared_ptr<plug::Instance> forTrack(const std::string& trackId) {
    std::lock_guard<std::mutex> l(gMu);
    auto it = gSlots.find(trackId);
    return it == gSlots.end() ? nullptr : it->second.inst;
}

std::vector<InsertRt> insertsFor(const std::string& trackId) {
    std::vector<InsertRt> out;
    std::lock_guard<std::mutex> l(gMu);
    auto it = gIns.find(trackId);
    if (it == gIns.end()) return out;
    for (auto& sl : it->second)
        if (sl.inst && sl.on) out.push_back({sl.inst, sl.mix});
    return out;
}

int insertCount(const Track& t) {
    int n = 0;
    for (auto& d : parseInserts(t)) n += !d.key.empty();
    return n;
}

void openManager() { gManagerOpen = true; }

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
        // plug-in externe : une image d'attente s'affiche avant le chargement (Kontakt peut demander plusieurs secondes)
        if (I.fmt != plug::Format::Builtin && !gAnnounced.count(fk)) {
            gAnnounced.insert(fk);
            gLoading = I.name.empty() ? displayName(t.inst) : I.name;
            gResync = true;
            continue;
        }
        gAnnounced.erase(fk);
        gLoading.clear();
        const auto t0 = std::chrono::steady_clock::now();
        std::string err;
        std::shared_ptr<plug::Instance> inst(plug::load(I, &err).release());
        if (inst && !inst->activate(Audio::kRate, Audio::kMaxBlock)) { err = inst->error(); inst.reset(); }
        if (!inst) {
            gFailed[fk] = err.empty() ? "chargement impossible" : err;
            app().notify("Plug-in « " + I.name + " » : " + gFailed[fk]);
            continue;
        }
        const bool hasState = t.extra.contains("plugState") && t.extra["plugState"].is_string();
        if (hasState) inst->loadState(plug::unb64(t.extra["plugState"].get<std::string>()));
        const double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        if (isKontakt(I) && !hasState) {   // Kontakt vide : son interface s'ouvre pour choisir une bibliothèque
            gOpenAfter = t.id;
            app().notify("Kontakt est prêt : choisissez votre bibliothèque dans son navigateur (onglet Libraries)");
        } else if (sec > 1.5) {
            char b[96];
            std::snprintf(b, sizeof b, " chargé en %.1f s", sec);
            app().notify("« " + I.name + " »" + b);
        }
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
    // effets insérés
    std::set<std::string> withIns;
    for (auto& t : p.tracks) {
        auto d = parseInserts(t);
        bool any = false;
        for (auto& x : d) any = any || !x.key.empty();
        if (!any && !gIns.count(t.id)) continue;
        withIns.insert(t.id);
        for (int k = 0; k < kIns; ++k) {
            std::string cur;
            {
                std::lock_guard<std::mutex> l(gMu);
                InsSlot& sl = gIns[t.id][size_t(k)];
                sl.on = d[size_t(k)].on;
                sl.mix = d[size_t(k)].mix;
                cur = sl.key;
            }
            if (cur == d[size_t(k)].key) continue;
            std::shared_ptr<plug::Instance> inst;
            std::string fk = t.id + "#" + std::to_string(k) + "\n" + d[size_t(k)].key;
            if (!d[size_t(k)].key.empty() && !gFailed.count(fk)) {
                std::string err;
                inst = makeInst(d[size_t(k)].key, d[size_t(k)].state, &err);
                if (!inst) {
                    gFailed[fk] = err.empty() ? "chargement impossible" : err;
                    app().notify("Effet « " + displayName(d[size_t(k)].key) + " » : " + gFailed[fk]);
                }
            }
            InsSlot old;
            {
                std::lock_guard<std::mutex> l(gMu);
                InsSlot& sl = gIns[t.id][size_t(k)];
                old = std::move(sl);
                sl = InsSlot{};
                sl.key = d[size_t(k)].key;
                sl.inst = inst;
                sl.on = d[size_t(k)].on;
                sl.mix = d[size_t(k)].mix;
            }
            closeWin(old);
            if (old.inst) gGrave.push_back(std::move(old.inst));
        }
    }
    std::vector<InsSlot> goneIns;
    {
        std::lock_guard<std::mutex> l(gMu);
        for (auto it = gIns.begin(); it != gIns.end();)
            if (!withIns.count(it->first)) {
                for (auto& sl : it->second) goneIns.push_back(std::move(sl));
                it = gIns.erase(it);
            } else ++it;
    }
    for (auto& sl : goneIns) {
        closeWin(sl);
        if (sl.inst) gGrave.push_back(std::move(sl.inst));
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
    if (plug::builtin::isBuiltin(s->inst->info())) { gPanels.insert("t:" + trackId); return; }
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
    {
        std::vector<InsSlot*> all;
        {
            std::lock_guard<std::mutex> l(gMu);
            for (auto& [id, arr] : gIns)
                for (auto& sl : arr)
                    if (sl.inst) all.push_back(&sl);
        }
        for (InsSlot* sl : all) {
            sl->inst->idle();
            if (!sl->win) continue;
            if (plugwin::takeClosed(sl->win) || sl->inst->takeEditorClosed()) { closeWin(*sl); continue; }
            int w, h;
            if (sl->inst->takeResizeRequest(&w, &h)) plugwin::setClientSize(sl->win, w, h);
            else if (plugwin::takeResized(sl->win, &w, &h)) {
                int rw = w, rh = h;
                sl->inst->resizeEditor(&rw, &rh);
                if (rw != w || rh != h) plugwin::setClientSize(sl->win, rw, rh);
            }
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
    for (auto& t : p.tracks) {
        auto it = gIns.find(t.id);
        if (it == gIns.end() || !t.extra.contains("inserts") || !t.extra["inserts"].is_array()) continue;
        json& arr = t.extra["inserts"];
        for (size_t k = 0; k < arr.size() && k < size_t(kIns); ++k) {
            const InsSlot& sl = it->second[k];
            if (!arr[k].is_object() || !sl.inst || sl.key != arr[k].value("k", "")) continue;
            auto st = sl.inst->saveState();
            if (!st.empty()) arr[k]["st"] = plug::b64(st);
        }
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
    for (auto& [id, arr] : gIns)
        for (auto& sl : arr) {
            closeWin(sl);
            if (sl.inst) { sl.inst->deactivate(); keep->push_back(sl.inst); }
        }
    for (auto& g : gGrave) keep->push_back(g);
    gGrave.clear();
#ifdef _WIN32
    for (auto& w : gApps) { detach(w); plugwin::destroy(w.w); CloseHandle(w.proc); }
    gApps.clear();
#endif
}

// ======================================================================== plug-ins intégrés : réglages par boutons rotatifs
namespace {

std::string lowerStr(std::string x) {
    for (auto& c : x) c = char(std::tolower(static_cast<unsigned char>(c)));
    return x;
}

void centeredSmall(const char* t, float x0, float w, ImU32 c) {
    ImFont* f = theme().f.small;
    ImVec2 sz = f->CalcTextSizeA(f->FontSize, w, 0, t);
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::GetWindowDrawList()->AddText(f, f->FontSize, ImVec2(x0 + std::max(0.f, (w - sz.x) / 2), p.y), c, t);
    ImGui::Dummy(ImVec2(w, f->FontSize + 1));
}

// instruments enregistrés par l'utilisateur (réglages d'un plug-in) : dataDir/instruments/*.json
struct UserInst { std::string name, key, state, file; };
std::vector<UserInst> gUser;
bool gUserLoaded = false;
std::string userInstDir() {
    std::string d = joinPath(dataDir(), "instruments");
    std::error_code ec;
    fs::create_directories(fs::path(u8(d)), ec);
    return d;
}
void loadUser() {
    if (gUserLoaded) return;
    gUserLoaded = true;
    gUser.clear();
    std::error_code ec;
    for (auto& e : fs::directory_iterator(fs::path(u8(userInstDir())), ec)) {
        if (e.path().extension() != ".json") continue;
        auto u = e.path().u8string();
        std::string f(u.begin(), u.end()), t;
        if (!readFile(f, t)) continue;
        try {
            json j = json::parse(t);
            UserInst x{j.value("name", fileStem(f)), j.value("key", ""), j.value("state", ""), f};
            if (plug::isPluginKey(x.key)) gUser.push_back(x);
        } catch (...) {
        }
    }
    std::sort(gUser.begin(), gUser.end(), [](auto& x, auto& y) { return lowerStr(x.name) < lowerStr(y.name); });
}
bool saveUser(const std::string& name, const std::string& key, const std::vector<uint8_t>& st) {
    std::string safe;
    for (char c : name) safe += std::strchr("/\\:*?\"<>|", c) ? '_' : c;
    if (safe.empty()) return false;
    gUserLoaded = false;
    return writeFile(joinPath(userInstDir(), safe + ".json"), json{{"name", name}, {"key", key}, {"state", plug::b64(st)}}.dump(1));
}

// panneau de réglages d'un plug-in intégré (préréglages, modules, boutons rotatifs)
bool builtinPanel(plug::Instance* inst) {
    const float s = theme().scale;
    bool changed = false;
    auto ps = inst->params();
    const std::string bid = inst->info().id;
    auto pr = plug::builtin::presets(bid);
    if (!pr.empty()) {
        ImGui::SetNextItemWidth(190 * s);
        if (ImGui::BeginCombo("##preset", ICON_LIST "  Préréglages")) {
            for (auto& p : pr)
                if (ImGui::Selectable(p.first.c_str())) { plug::builtin::applyPreset(inst, p.second); changed = true; }
            ImGui::EndCombo();
        }
        ImGui::SameLine();
    }
    if (ImGui::Button(ICON_RESET "  Réinitialiser")) {
        for (auto& p : ps) inst->setParam(p.id, p.def);
        changed = true;
    }
    tooltip("Toutes les valeurs par défaut (double-clic sur un bouton : sa valeur par défaut)");
    std::vector<std::string> mods;
    for (auto& p : ps)
        if (std::find(mods.begin(), mods.end(), p.module) == mods.end()) mods.push_back(p.module);
    const float cw = 74 * s, rad = 17 * s;
    const ImU32 dim = ImGui::GetColorU32(ImGuiCol_TextDisabled), ink = ImGui::GetColorU32(ImGuiCol_Text);
    for (auto& m : mods) {
        ImGui::Spacing();
        ImVec2 h = ImGui::GetCursorScreenPos();
        ImGui::TextUnformatted(m.c_str());
        // oscillateurs du synthé : forme d'onde dessinée à côté du titre
        if (bid == "synth3" && m.rfind("Oscillateur ", 0) == 0) {
            int k = m.back() - '1';
            auto w = plug::builtin::oscPreview(inst, k, 64);
            ImDrawList* dl = ImGui::GetWindowDrawList();
            float x0 = h.x + ImGui::CalcTextSize(m.c_str()).x + 12 * s, y0 = h.y + 1 * s, ww = 54 * s, hh = ImGui::GetTextLineHeight() - 2 * s;
            dl->AddRectFilled(ImVec2(x0 - 3 * s, y0 - 1 * s), ImVec2(x0 + ww + 3 * s, y0 + hh + 1 * s), IM_COL32(0, 0, 0, 90), 4 * s);
            std::vector<ImVec2> pts;
            for (size_t i = 0; i < w.size(); ++i) pts.push_back(ImVec2(x0 + ww * float(i) / float(w.size() - 1), y0 + hh * (0.5f - 0.45f * w[i])));
            dl->AddPolyline(pts.data(), int(pts.size()), IM_COL32(120, 190, 255, 230), 0, 1.4f * s);
        }
        ImGui::Separator();
        int per = std::max(1, int(ImGui::GetContentRegionAvail().x / cw));
        if (!ImGui::BeginTable(("##m" + m).c_str(), per, ImGuiTableFlags_SizingFixedSame | ImGuiTableFlags_NoPadOuterX)) continue;
        for (int c = 0; c < per; ++c) ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, cw);
        for (auto& p : ps) {
            if (p.module != m) continue;
            ImGui::TableNextColumn();
            ImGui::PushID(int(p.id));
            const plug::builtin::ParamUi* u = plug::builtin::paramUi(inst, p.id);
            double v = inst->param(p.id);
            std::string txt = inst->paramText(p.id, v);
            float x0 = ImGui::GetCursorScreenPos().x;
            centeredSmall(p.name.c_str(), x0, cw, dim);
            if (u && !u->labels.empty()) {
                ImGui::SetCursorScreenPos(ImVec2(x0 + 3 * s, ImGui::GetCursorScreenPos().y + 4 * s));
                ImGui::SetNextItemWidth(cw - 6 * s);
                int k = int(std::lround(v));
                if (ImGui::BeginCombo("##c", txt.c_str(), ImGuiComboFlags_NoArrowButton)) {
                    for (int i = 0; i < int(u->labels.size()); ++i)
                        if (ImGui::Selectable(u->labels[size_t(i)], i == k)) { inst->setParam(p.id, i); changed = true; }
                    ImGui::EndCombo();
                }
                ImGui::Dummy(ImVec2(cw, rad * 2 - ImGui::GetFrameHeight() + 2 * s + theme().f.small->FontSize));
                ImGui::PopID();
                continue;
            } else if (u) {
                float n = float(plug::builtin::toNorm(p, *u, v));
                ImGui::SetCursorScreenPos(ImVec2(x0 + cw / 2 - rad, ImGui::GetCursorScreenPos().y + 2 * s));
                std::string tip = p.name + " : " + txt + "\n(glisser ; Maj : précis ; double-clic : par défaut)";
                if (skeuo::knob("##k", &n, 0, 1, rad, tip.c_str(), float(plug::builtin::toNorm(p, *u, p.def)), p.min < 0 && p.max > 0)) {
                    inst->setParam(p.id, plug::builtin::fromNorm(p, *u, n));
                    changed = true;
                }
                ImGui::SetCursorScreenPos(ImVec2(x0, ImGui::GetCursorScreenPos().y + 1 * s));
            }
            centeredSmall(txt.c_str(), x0, cw, ink);
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    return changed;
}

std::shared_ptr<plug::Instance> insertInst(const std::string& tid, int k, InsSlot** out = nullptr) {
    std::lock_guard<std::mutex> l(gMu);
    auto it = gIns.find(tid);
    if (it == gIns.end() || k < 0 || k >= kIns) return nullptr;
    if (out) *out = &it->second[size_t(k)];
    return it->second[size_t(k)].inst;
}

void openInsertEditor(App& a, const std::string& tid, int k, const std::string& trackName) {
    InsSlot* sl = nullptr;
    auto inst = insertInst(tid, k, &sl);
    if (!inst || !sl) return;
    if (plug::builtin::isBuiltin(inst->info())) { gPanels.insert("i:" + tid + "#" + std::to_string(k)); return; }
    if (sl->win) { plugwin::raise(sl->win); return; }
    if (!inst->hasEditor()) { gPanels.insert("i:" + tid + "#" + std::to_string(k)); return; }   // réglages génériques
    sl->win = plugwin::create(inst->info().name + " — " + trackName + " (effet " + std::to_string(k + 1) + ")", 640, 400, false);
    if (!sl->win) { a.notify("Fenêtre du plug-in impossible à créer"); return; }
    int w = 640, h = 400;
    if (!inst->openEditor(plugwin::native(sl->win), &w, &h)) {
        a.notify("Interface du plug-in : " + inst->error());
        plugwin::destroy(sl->win);
        sl->win = nullptr;
        return;
    }
    plugwin::setClientSize(sl->win, w, h);
    plugwin::setResizable(sl->win, inst->editorResizable());
}

// réglages génériques (curseurs) pour un plug-in sans interface
void genericParams(App& a, plug::Instance* inst) {
    for (auto& p : inst->params()) {
        if (p.hidden) continue;
        ImGui::PushID(int(p.id));
        double v = inst->param(p.id);
        std::string txt;
        for (char c : inst->paramText(p.id, v)) { txt += c; if (c == '%') txt += '%'; }
        float f = float(v);
        ImGui::SetNextItemWidth(-160 * theme().scale);
        if (ImGui::SliderFloat(p.name.c_str(), &f, float(p.min), float(p.max), txt.c_str())) { inst->setParam(p.id, f); a.doc.dirty = true; }
        ImGui::PopID();
    }
}

// menu d'ajout d'un effet dans l'emplacement k
void addFxMenu(App& a, const std::string& tid, int k) {
    const float s = theme().scale;
    static char filt[64] = "";
    ImGui::SetNextItemWidth(240 * s);
    if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
    ImGui::InputTextWithHint("##ff", ICON_SEARCH "  Chercher un effet…", filt, sizeof filt);
    std::string fl = lowerStr(filt);
    auto pick = [&](const plug::Info& i) {
        std::string key = plug::key(i);
        storeStates(a.doc.P);
        editInserts(a, tid, "Ajouter un effet", [&](json& arr) { arr[size_t(k)] = json{{"k", key}, {"on", true}, {"mix", 1.0}}; });
        filt[0] = 0;
        ImGui::CloseCurrentPopup();
    };
    auto ok = [&](const plug::Info& i) { return fl.empty() || lowerStr(i.name).find(fl) != std::string::npos || lowerStr(i.vendor).find(fl) != std::string::npos; };
    ImGui::SeparatorText("Effets intégrés");
    for (auto& i : builtins())
        if (!i.instrument && ok(i) && ImGui::Selectable((i.name + "##" + i.id).c_str())) pick(i);
    std::vector<const plug::Info*> ext;
    for (auto& i : gCat.infos)
        if (!i.instrument && ok(i)) ext.push_back(&i);
    std::sort(ext.begin(), ext.end(), [](auto* x, auto* y) {
        bool fx = gCat.fav.count(plug::key(*x)) > 0, fy = gCat.fav.count(plug::key(*y)) > 0;
        return fx != fy ? fx : lowerStr(x->name) < lowerStr(y->name);
    });
    ImGui::SeparatorText("Plug-ins VST3 / CLAP");
    if (ext.empty()) ImGui::TextDisabled(gCat.infos.empty() ? "Aucun plug-in analysé" : "Aucun effet trouvé");
    for (auto* i : ext) {
        std::string lab = (gCat.fav.count(plug::key(*i)) ? ICON_SPARK " " : "") + i->name + "##" + plug::key(*i);
        if (ImGui::Selectable(lab.c_str())) pick(*i);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s · %s\n%s", plug::formatName(i->fmt), i->vendor.c_str(), i->path.c_str());
    }
    ImGui::Separator();
    if (ImGui::Selectable(ICON_PLUG "  Gestionnaire de plug-ins…")) gManagerOpen = true;
}

}  // namespace

// ======================================================================== effets insérés (console façon FL Studio)
void insertsPanel(App& a, const Track& t) {
    const float s = theme().scale;
    loadCat();
    auto d = parseInserts(t);
    int used = 0;
    for (auto& x : d) used += !x.key.empty();
    ImGui::PushID("inserts");
    ImGui::Text("%s  Effets insérés  ", ICON_ZAP);
    ImGui::SameLine();
    ImGui::TextDisabled("%d / %d", used, kIns);
    ImGui::SameLine(ImGui::GetContentRegionAvail().x + ImGui::GetCursorPosX() - 30 * s);
    if (ImGui::SmallButton(ICON_PLUG)) gManagerOpen = true;
    tooltip("Gestionnaire de plug-ins : dossiers, chemins, analyse, applications");
    const std::string tid = t.id;
    int lastUsed = -1;
    for (int k = 0; k < kIns; ++k)
        if (!d[size_t(k)].key.empty()) lastUsed = k;
    int firstFree = -1;
    for (int k = 0; k < kIns; ++k)
        if (d[size_t(k)].key.empty()) { firstFree = k; break; }
    const float rowH = 28 * s;
    for (int k = 0; k < kIns; ++k) {
        const InsDesc& x = d[size_t(k)];
        if (x.key.empty() && k != firstFree && k > lastUsed) continue;
        ImGui::PushID(k);
        ImVec2 p0 = ImGui::GetCursorScreenPos();
        float w = ImGui::GetContentRegionAvail().x;
        ImDrawList* dl = ImGui::GetWindowDrawList();
        glassTile(dl, p0, ImVec2(p0.x + w, p0.y + rowH), 0, 6 * s);
        char num[16];
        std::snprintf(num, sizeof num, "%d", k + 1);
        dl->AddText(theme().f.small, theme().f.small->FontSize, ImVec2(p0.x + 7 * s, p0.y + rowH / 2 - theme().f.small->FontSize / 2),
                    ImGui::GetColorU32(ImGuiCol_TextDisabled), num);
        ImGui::SetCursorScreenPos(ImVec2(p0.x + 22 * s, p0.y + (rowH - ImGui::GetFrameHeight()) / 2));
        if (x.key.empty()) {
            if (ImGui::Button(ICON_PLUS "  Ajouter un effet…", ImVec2(w - 26 * s, 0))) ImGui::OpenPopup("##add");
            if (ImGui::BeginPopup("##add")) { addFxMenu(a, tid, k); ImGui::EndPopup(); }
        } else {
            // marche / arrêt
            ImGui::PushStyleColor(ImGuiCol_Text, x.on ? ImVec4(0.45f, 0.78f, 1.f, 1.f) : ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
            if (ImGui::SmallButton(ICON_ZAP)) editInserts(a, tid, x.on ? "Effet désactivé" : "Effet activé", [&](json& arr) { arr[size_t(k)]["on"] = !x.on; });
            ImGui::PopStyleColor();
            tooltip(x.on ? "Désactiver l'effet (contourné)" : "Activer l'effet");
            ImGui::SameLine();
            auto inst = insertInst(tid, k);
            std::string name = displayName(x.key);
            bool failed = !inst;
            float nameW = std::max(60 * s, w - 26 * s - 200 * s);
            if (failed) ImGui::PushStyleColor(ImGuiCol_Text, col::rec);
            if (ImGui::Button((name + "##n").c_str(), ImVec2(nameW, 0)) && inst) openInsertEditor(a, tid, k, t.name);
            if (failed) ImGui::PopStyleColor();
            if (ImGui::IsItemHovered()) {
                plug::Info I;
                plug::parseKey(x.key, &I);
                auto f = gFailed.find(tid + "#" + std::to_string(k) + "\n" + x.key);
                ImGui::SetTooltip("%s\n%s%s%s", failed ? "Non chargé — cliquez sur ⋯ › Recharger" : "Ouvrir les réglages / l'interface",
                                  plug::formatName(I.fmt), I.path == "builtin" ? "" : ("\n" + I.path).c_str(),
                                  f != gFailed.end() ? ("\n" + f->second).c_str() : "");
            }
            ImGui::SameLine();
            float mix = x.mix * 100;
            ImGui::SetNextItemWidth(92 * s);
            if (ImGui::SliderFloat("##mix", &mix, 0, 100, "Dosage %.0f %%")) {
                float nm = mix / 100;
                a.doc.editCoalesced("insmix:" + tid + std::to_string(k), [&](Project& Q) {
                    if (Track* tr = Q.track(tid))
                        if (tr->extra.contains("inserts") && tr->extra["inserts"].size() > size_t(k)) tr->extra["inserts"][size_t(k)]["mix"] = nm;
                });
            }
            tooltip("Proportion du son traité (0 % : son direct, 100 % : effet seul)");
            ImGui::SameLine();
            if (ImGui::SmallButton(ICON_MORE)) ImGui::OpenPopup("##slot");
            if (ImGui::BeginPopup("##slot")) {
                auto move = [&](int dir) {
                    int j = k + dir;
                    storeStates(a.doc.P);
                    {
                        std::lock_guard<std::mutex> l(gMu);
                        auto it = gIns.find(tid);
                        if (it != gIns.end()) std::swap(it->second[size_t(k)], it->second[size_t(j)]);
                    }
                    editInserts(a, tid, "Déplacer l'effet", [&](json& arr) { std::swap(arr[size_t(k)], arr[size_t(j)]); });
                };
                if (ImGui::MenuItem(ICON_CHEVRON_UP "  Monter", nullptr, false, k > 0)) move(-1);
                if (ImGui::MenuItem(ICON_CHEVRON_DOWN "  Descendre", nullptr, false, k < kIns - 1)) move(+1);
                if (ImGui::BeginMenu(ICON_RESET "  Remplacer par…")) { addFxMenu(a, tid, k); ImGui::EndMenu(); }
                if (ImGui::MenuItem(ICON_RESET "  Recharger")) {
                    gFailed.erase(tid + "#" + std::to_string(k) + "\n" + x.key);
                    std::lock_guard<std::mutex> l(gMu);
                    auto it = gIns.find(tid);
                    if (it != gIns.end()) it->second[size_t(k)].key.clear();   // le prochain sync recrée l'instance
                    a.doc.touch();
                }
                plug::Info I;
                plug::parseKey(x.key, &I);
                if (I.path != "builtin" && ImGui::MenuItem(ICON_FOLDER "  Afficher le fichier")) revealInFileManager(I.path);
                ImGui::Separator();
                if (ImGui::MenuItem(ICON_TRASH "  Retirer")) {
                    gPanels.erase("i:" + tid + "#" + std::to_string(k));
                    editInserts(a, tid, "Retirer l'effet", [&](json& arr) { arr[size_t(k)] = json::object(); });
                }
                ImGui::EndPopup();
            }
        }
        ImGui::SetCursorScreenPos(ImVec2(p0.x, p0.y + rowH + 3 * s));
        ImGui::Dummy(ImVec2(1, 0));
        ImGui::PopID();
    }
    ImGui::PopID();
}

// ======================================================================== Gestionnaire de plug-ins
namespace {
// Kontakt et Native Instruments : état de l'installation, actions directes
void kontaktSection(App& a) {
    const float s = theme().scale;
    scanNi();
    std::vector<const plug::Info*> kon;
    for (auto& i : gCat.infos)
        if (isKontakt(i) && i.instrument) kon.push_back(&i);
    bool any = !kon.empty() || !gNi.nativeAccess.empty() || !gNi.libs.empty();
    if (!ImGui::CollapsingHeader(ICON_PLUG "  Kontakt et Native Instruments", any ? ImGuiTreeNodeFlags_DefaultOpen : 0)) return;
    ImGui::Indent(8 * s);
    auto status = [&](bool ok, const char* t) {
        ImGui::TextColored(ok ? ImVec4(0.30f, 0.85f, 0.45f, 1) : ImVec4(1.f, 0.62f, 0.25f, 1), ok ? ICON_CHECK : "!");
        ImGui::SameLine();
        ImGui::TextUnformatted(t);
    };
    // Kontakt (plug-in VST3)
    if (kon.empty()) {
        status(false, "Kontakt introuvable dans les plug-ins analysés");
        ImGui::TextDisabled("Installez Kontakt Player (gratuit) avec Native Access, puis cliquez sur « Analyser les nouveautés ».\n"
#ifdef _WIN32
                            "Emplacement habituel : C:\\Program Files\\Common Files\\VST3\\Kontakt 8.vst3 (ou Kontakt 7.vst3)."
#else
                            "Kontakt n'existe que pour Windows et macOS : utilisez la version Windows de Music Learning."
#endif
        );
    } else {
        for (auto* k : kon) {
            ImGui::PushID(k);
            std::string t = k->name + (k->version.empty() ? "" : "  " + k->version);
            status(true, t.c_str());
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", k->path.c_str());
            ImGui::SameLine();
            if (ImGui::SmallButton(ICON_PLUS " Nouvelle piste")) {
                a.addTrack(plug::key(*k), k->name);
                gOpenAfter = a.doc.selTrack;
            }
            tooltip("Crée une piste jouée par Kontakt et ouvre son interface pour charger une bibliothèque");
            ImGui::PopID();
        }
    }
    // Native Access
#ifdef _WIN32
    if (!gNi.nativeAccess.empty()) {
        status(true, "Native Access installé (activation et téléchargement des bibliothèques)");
        ImGui::SameLine();
        if (ImGui::SmallButton("Ouvrir Native Access")) shellOpen(gNi.nativeAccess);
    } else {
        status(false, "Native Access introuvable : il sert à activer vos achats (numéro de série) et à installer Kontakt Player");
        ImGui::SameLine();
        if (ImGui::SmallButton("Page de téléchargement")) shellOpen("https://www.native-instruments.com/en/specials/native-access-2/");
    }
#endif
    // bibliothèques déclarées par les installateurs
    if (!gNi.libs.empty()) {
        int bad = 0;
        for (auto& l : gNi.libs) bad += !l.present;
        std::string h = std::to_string(gNi.libs.size()) + " produit(s) Native Instruments installé(s)" + (bad ? " — " + std::to_string(bad) + " dossier(s) introuvable(s)" : "");
        if (ImGui::TreeNode("##nilibs", "%s", h.c_str())) {
            for (auto& l : gNi.libs) {
                ImGui::TextColored(l.present ? ImVec4(0.30f, 0.85f, 0.45f, 1) : ImVec4(1.f, 0.45f, 0.4f, 1), l.present ? ICON_CHECK : "x");
                ImGui::SameLine();
                ImGui::TextUnformatted(l.name.c_str());
                ImGui::SameLine();
                ImGui::TextDisabled("%s%s", l.dir.c_str(), l.present ? "" : "  (déplacé ? relocalisez-le dans Native Access)");
            }
            ImGui::TreePop();
        }
    }
    if (!gNi.vst3Dirs.empty()) {
        std::string d;
        for (auto& x : gNi.vst3Dirs) d += (d.empty() ? "" : " ; ") + x;
        ImGui::TextDisabled("Dossiers VST3 de Native Instruments ajoutés à l'analyse : %s", d.c_str());
    }
    ImGui::TextDisabled("Les bibliothèques (ex. Session Guitarist) se choisissent dans l'interface de Kontakt ; "
                        "l'instrument chargé est enregistré avec le projet.");
    if (ImGui::SmallButton(ICON_RESET " Revérifier")) scanNi(true);
    ImGui::Unindent(8 * s);
    ImGui::Separator();
}

void managerWindow(App& a) {
    if (!gManagerOpen) return;
    const float s = theme().scale;
    ImGui::SetNextWindowSize(ImVec2(900 * s, 580 * s), ImGuiCond_FirstUseEver);
    ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(ImVec2(vp->WorkPos.x + vp->WorkSize.x / 2, vp->WorkPos.y + vp->WorkSize.y / 2), ImGuiCond_FirstUseEver, ImVec2(0.5f, 0.5f));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.075f, 0.075f, 0.085f, 0.97f));
    bool vis = ImGui::Begin(ICON_PLUG "  Gestionnaire de plug-ins###plugmgr", &gManagerOpen, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoDocking);
    ImGui::PopStyleColor();
    if (!vis) {
        ImGui::End();
        return;
    }
    loadCat();
    if (ImGui::BeginTabBar("##mgr")) {
        // ---- plug-ins
        if (ImGui::BeginTabItem(ICON_LIST "  Plug-ins")) {
            kontaktSection(a);
            if (ImGui::Button(ICON_SEARCH "  Analyser les nouveautés")) startScan(false);
            tooltip("Analyse les fichiers nouveaux ou modifiés des dossiers de recherche");
            ImGui::SameLine();
            if (ImGui::Button(ICON_RESET "  Tout réanalyser")) startScan(true);
            ImGui::SameLine();
            if (ImGui::Button(ICON_PLUS "  Ajouter un fichier…")) {
                std::string f = openFileDialogOf("Ajouter un plug-in (VST3 ou CLAP)", "plugin");
                if (!f.empty()) {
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
            if (!gQueue.empty()) {
                float f = gQueueTotal ? 1.f - float(gQueue.size()) / float(gQueueTotal) : 0.f;
                ImGui::ProgressBar(f, ImVec2(-1, 0), ("Analyse : " + fileStem(gQueue.back())).c_str());
            }
            static char filt[96] = "";
            static int kind = 0;
            ImGui::SetNextItemWidth(260 * s);
            ImGui::InputTextWithHint("##f", ICON_SEARCH "  Nom, éditeur, chemin…", filt, sizeof filt);
            ImGui::SameLine();
            ImGui::SetNextItemWidth(160 * s);
            const char* kinds[] = {"Tout", "Instruments", "Effets", "Favoris"};
            ImGui::Combo("##k", &kind, kinds, 4);
            std::string fl = lowerStr(filt);
            std::vector<plug::Info> rows = builtins();
            rows.insert(rows.end(), gCat.infos.begin(), gCat.infos.end());
            if (ImGui::BeginTable("##pl", 6, ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_Resizable | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_Sortable,
                                  ImVec2(0, ImGui::GetContentRegionAvail().y))) {
                ImGui::TableSetupScrollFreeze(0, 1);
                ImGui::TableSetupColumn(ICON_SPARK, ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_NoSort, 24 * s);
                ImGui::TableSetupColumn("Nom", ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_DefaultSort, 210 * s);
                ImGui::TableSetupColumn("Type", ImGuiTableColumnFlags_WidthFixed, 84 * s);
                ImGui::TableSetupColumn("Format", ImGuiTableColumnFlags_WidthFixed, 70 * s);
                ImGui::TableSetupColumn("Éditeur", ImGuiTableColumnFlags_WidthFixed, 130 * s);
                ImGui::TableSetupColumn("Chemin", ImGuiTableColumnFlags_WidthStretch);
                ImGui::TableHeadersRow();
                int sc = 1;
                bool asc = true;
                if (ImGuiTableSortSpecs* ss = ImGui::TableGetSortSpecs())
                    if (ss->SpecsCount > 0) { sc = ss->Specs[0].ColumnIndex; asc = ss->Specs[0].SortDirection == ImGuiSortDirection_Ascending; }
                std::stable_sort(rows.begin(), rows.end(), [&](const plug::Info& x, const plug::Info& y) {
                    std::string kx, ky;
                    switch (sc) {
                        case 2: kx = x.instrument ? "a" : "b"; ky = y.instrument ? "a" : "b"; break;
                        case 3: kx = plug::formatName(x.fmt); ky = plug::formatName(y.fmt); break;
                        case 4: kx = lowerStr(x.vendor); ky = lowerStr(y.vendor); break;
                        case 5: kx = x.path; ky = y.path; break;
                        default: kx = lowerStr(x.name); ky = lowerStr(y.name);
                    }
                    return asc ? kx < ky : kx > ky;
                });
                for (auto& i : rows) {
                    std::string k = plug::key(i);
                    bool fav = gCat.fav.count(k) > 0;
                    if (kind == 1 && !i.instrument) continue;
                    if (kind == 2 && i.instrument) continue;
                    if (kind == 3 && !fav) continue;
                    if (!fl.empty() && lowerStr(i.name + " " + i.vendor + " " + i.path).find(fl) == std::string::npos) continue;
                    ImGui::PushID(k.c_str());
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn();
                    ImGui::PushStyleColor(ImGuiCol_Text, fav ? ImVec4(1.f, 0.78f, 0.3f, 1.f) : ImVec4(1, 1, 1, 0.25f));
                    bool fz = ImGui::SmallButton(ICON_SPARK);
                    ImGui::PopStyleColor();
                    tooltip(fav ? "Retirer des favoris" : "Ajouter aux favoris (en tête des listes)");
                    if (fz) {
                        if (fav) gCat.fav.erase(k);
                        else gCat.fav.insert(k);
                        saveCat();
                    }
                    ImGui::TableNextColumn();
                    bool sel = ImGui::Selectable(i.name.c_str(), false, ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowOverlap);
                    if (ImGui::BeginPopupContextItem("##ctx") || (sel && (ImGui::OpenPopup("##ctx"), false))) ImGui::EndPopup();
                    if (ImGui::BeginPopup("##ctx")) {
                        Track* st = a.doc.P.track(a.doc.selTrack);
                        if (i.instrument) {
                            if (ImGui::MenuItem(ICON_PLUS "  Nouvelle piste avec cet instrument")) { a.addTrack(k, i.name); gOpenAfter = a.doc.selTrack; }
                        } else if (st) {
                            auto d = parseInserts(*st);
                            int free = -1;
                            for (int j = 0; j < kIns; ++j)
                                if (d[size_t(j)].key.empty()) { free = j; break; }
                            if (ImGui::MenuItem((ICON_ZAP "  Insérer sur « " + st->name + " »").c_str(), nullptr, false, free >= 0)) {
                                std::string tid = st->id;
                                storeStates(a.doc.P);
                                editInserts(a, tid, "Ajouter un effet", [&](json& arr) { arr[size_t(free)] = json{{"k", k}, {"on", true}, {"mix", 1.0}}; });
                            }
                        }
                        if (i.path != "builtin") {
                            if (ImGui::MenuItem(ICON_FOLDER "  Afficher dans l'explorateur")) revealInFileManager(i.path);
                            if (ImGui::MenuItem(ICON_COPY "  Copier le chemin")) ImGui::SetClipboardText(i.path.c_str());
                            if (ImGui::MenuItem(ICON_RESET "  Réanalyser ce fichier")) { std::string e; probeOne(i.path, &e); }
                            if (ImGui::MenuItem(ICON_BAN "  Exclure")) {
                                gCat.bad.push_back(i.path);
                                std::string pth = i.path;
                                gCat.infos.erase(std::remove_if(gCat.infos.begin(), gCat.infos.end(), [&](auto& x) { return x.path == pth; }), gCat.infos.end());
                                saveCat();
                                ImGui::EndPopup();
                                ImGui::PopID();
                                break;
                            }
                        }
                        ImGui::EndPopup();
                    }
                    ImGui::TableNextColumn();
                    ImGui::TextUnformatted(i.instrument ? "Instrument" : "Effet");
                    ImGui::TableNextColumn();
                    ImGui::TextUnformatted(plug::formatName(i.fmt));
                    ImGui::TableNextColumn();
                    ImGui::TextUnformatted(i.vendor.c_str());
                    ImGui::TableNextColumn();
                    ImGui::TextDisabled("%s", i.path == "builtin" ? "(intégré au logiciel)" : i.path.c_str());
                    ImGui::PopID();
                }
                ImGui::EndTable();
            }
            ImGui::EndTabItem();
        }
        // ---- dossiers
        if (ImGui::BeginTabItem(ICON_FOLDER "  Dossiers de recherche")) {
            ImGui::TextDisabled("Dossiers standard (toujours analysés) :");
            for (auto& d : plug::standardDirs()) {
                ImGui::PushID(d.c_str());
                ImGui::BulletText("%s%s", d.c_str(), exists(d) ? "" : "   (absent)");
                ImGui::SameLine();
                if (exists(d) && ImGui::SmallButton(ICON_FOLDER)) revealInFileManager(d);
                ImGui::PopID();
            }
            ImGui::Spacing();
            ImGui::TextDisabled("Dossiers ajoutés :");
            for (size_t i = 0; i < gCat.dirs.size(); ++i) {
                ImGui::PushID(int(i));
                if (ImGui::SmallButton(ICON_X)) { gCat.dirs.erase(gCat.dirs.begin() + long(i)); saveCat(); ImGui::PopID(); break; }
                tooltip("Retirer ce dossier");
                ImGui::SameLine();
                if (ImGui::SmallButton(ICON_FOLDER)) revealInFileManager(gCat.dirs[i]);
                ImGui::SameLine();
                ImGui::TextUnformatted(gCat.dirs[i].c_str());
                if (!exists(gCat.dirs[i])) { ImGui::SameLine(); ImGui::TextColored(ImVec4(1, 0.45f, 0.4f, 1), "(introuvable)"); }
                ImGui::PopID();
            }
            if (gCat.dirs.empty()) ImGui::TextDisabled("  (aucun)");
            ImGui::Spacing();
            if (ImGui::Button(ICON_FOLDER "  Parcourir…")) {
                std::string d = pickFolderDialog("Dossier de plug-ins VST3 / CLAP");
                if (!d.empty() && std::find(gCat.dirs.begin(), gCat.dirs.end(), d) == gCat.dirs.end()) { gCat.dirs.push_back(d); startScan(false); }
            }
            ImGui::SameLine();
            static char dir[512] = "";
            ImGui::SetNextItemWidth(360 * s);
            bool enter = ImGui::InputTextWithHint("##dir", "ou collez un chemin : C:\\VST3, D:\\Plugins…", dir, sizeof dir, ImGuiInputTextFlags_EnterReturnsTrue);
            ImGui::SameLine();
            if ((ImGui::Button("Ajouter") || enter) && dir[0]) {
                std::string d = dir;
                while (!d.empty() && (d.back() == '/' || d.back() == '\\' || d.back() == ' ')) d.pop_back();
                if (!exists(d)) a.notify("Dossier introuvable : " + d);
                else if (std::find(gCat.dirs.begin(), gCat.dirs.end(), d) == gCat.dirs.end()) { gCat.dirs.push_back(d); startScan(false); }
                dir[0] = 0;
            }
            ImGui::Spacing();
            ImGui::SeparatorText("Fichiers exclus");
            ImGui::TextDisabled("Plug-ins qui ont échoué ou planté pendant l'analyse : ils sont ignorés jusqu'à nouvel essai.");
            for (size_t i = 0; i < gCat.bad.size(); ++i) {
                ImGui::PushID(int(5000 + i));
                if (ImGui::SmallButton(ICON_RESET " Réessayer")) {
                    std::string f = gCat.bad[i];
                    gCat.bad.erase(gCat.bad.begin() + long(i));
                    std::string err;
                    probeOne(f, &err);
                    a.notify(err.empty() ? "Plug-in réintégré : " + fileStem(f) : "Toujours en échec : " + err);
                    ImGui::PopID();
                    break;
                }
                ImGui::SameLine();
                ImGui::TextUnformatted(gCat.bad[i].c_str());
                ImGui::PopID();
            }
            if (gCat.bad.empty()) ImGui::TextDisabled("  (aucun)");
            ImGui::EndTabItem();
        }
        // ---- applications
        if (ImGui::BeginTabItem(ICON_DETACH "  Applications (.exe)")) {
            ImGui::PushTextWrapPos(0);
            ImGui::TextDisabled("Versions autonomes d'instruments (.exe) : l'application est lancée et sa fenêtre intégrée au logiciel. "
                                "Les notes lui parviennent par la sortie MIDI choisie dans la barre du haut (port virtuel, ex. loopMIDI).");
            ImGui::PopTextWrapPos();
            if (ImGui::Button(ICON_PLUS "  Ajouter une application…")) {
                std::string f = openFileDialogOf("Application d'instrument (.exe)", "exe");
                if (!f.empty() && std::find(gCat.apps.begin(), gCat.apps.end(), f) == gCat.apps.end()) { gCat.apps.push_back(f); saveCat(); }
            }
            for (size_t i = 0; i < gCat.apps.size(); ++i) {
                ImGui::PushID(int(9000 + i));
                bool ok = exists(gCat.apps[i]);
#ifdef _WIN32
                if (ImGui::SmallButton(ICON_PLAY " Lancer") && ok) launchApp(a, gCat.apps[i]);
                ImGui::SameLine();
#endif
                if (ImGui::SmallButton(ICON_FOLDER)) revealInFileManager(gCat.apps[i]);
                ImGui::SameLine();
                if (ImGui::SmallButton(ICON_X)) { gCat.apps.erase(gCat.apps.begin() + long(i)); saveCat(); ImGui::PopID(); break; }
                ImGui::SameLine();
                ImGui::Text("%s", fileStem(gCat.apps[i]).c_str());
                ImGui::SameLine();
                ImGui::TextDisabled("%s%s", gCat.apps[i].c_str(), ok ? "" : "  (introuvable)");
                ImGui::PopID();
            }
            if (gCat.apps.empty()) ImGui::TextDisabled("(aucune application)");
            ImGui::EndTabItem();
        }
        // ---- projet : plug-ins introuvables, relocalisation
        if (ImGui::BeginTabItem(ICON_SHARE "  Chemins du projet")) {
            ImGui::TextDisabled("Plug-ins utilisés par le projet. Un fichier déplacé peut être relocalisé.");
            std::map<std::string, int> uses;
            for (auto& t : a.doc.P.tracks) {
                if (plug::isPluginKey(t.inst)) uses[t.inst]++;
                for (auto& x : parseInserts(t))
                    if (!x.key.empty()) uses[x.key]++;
            }
            if (uses.empty()) ImGui::TextDisabled("(aucun plug-in dans ce projet)");
            for (auto& [k, n] : uses) {
                plug::Info I;
                if (!plug::parseKey(k, &I)) continue;
                ImGui::PushID(k.c_str());
                bool ok = I.path == "builtin" || exists(I.path);
                ImGui::TextColored(ok ? ImVec4(0.6f, 0.85f, 0.65f, 1) : ImVec4(1, 0.45f, 0.4f, 1), "%s", ok ? ICON_CHECK : ICON_X);
                ImGui::SameLine();
                ImGui::Text("%s", displayName(k).c_str());
                ImGui::SameLine();
                ImGui::TextDisabled("× %d · %s", n, I.path == "builtin" ? "intégré" : I.path.c_str());
                if (I.path != "builtin") {
                    ImGui::SameLine();
                    if (ImGui::SmallButton(ok ? "Changer…" : "Localiser…")) {
                        std::string f = openFileDialogOf(("Nouvel emplacement de « " + displayName(k) + " »").c_str(), "plugin");
                        if (!f.empty()) {
                            std::string pkg = f;
                            for (fs::path p = fs::path(u8(f)); !p.empty() && p != p.parent_path(); p = p.parent_path()) {
                                auto ext = p.extension().u8string();
                                if ((ext == u8".vst3" || ext == u8".VST3") && fs::is_directory(p)) { auto u = p.u8string(); pkg = std::string(u.begin(), u.end()); }
                            }
                            std::string err;
                            probeOne(pkg, &err);
                            plug::Info N = I;
                            N.path = pkg;
                            std::string nk = plug::key(N), ok2 = k;
                            storeStates(a.doc.P);
                            a.doc.edit("Relocaliser un plug-in", [&](Project& Q) {
                                for (auto& t : Q.tracks) {
                                    if (t.inst == ok2) t.inst = nk;
                                    if (t.extra.contains("inserts") && t.extra["inserts"].is_array())
                                        for (auto& x : t.extra["inserts"])
                                            if (x.is_object() && x.value("k", "") == ok2) x["k"] = nk;
                                }
                            });
                            for (auto it = gFailed.begin(); it != gFailed.end();) it = it->first.find(ok2) != std::string::npos ? gFailed.erase(it) : std::next(it);
                            a.notify("Plug-in relocalisé : " + pkg);
                        }
                    }
                }
                ImGui::PopID();
            }
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    ImGui::End();
}
}  // namespace

bool wantResync() { return std::exchange(gResync, false); }

void loadingOverlay() {
    if (gLoading.empty()) return;
    const float s = theme().scale;
    ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(ImVec2(vp->WorkPos.x + vp->WorkSize.x / 2, vp->WorkPos.y + vp->WorkSize.y / 2), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowBgAlpha(0.96f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(22 * s, 16 * s));
    ImGui::Begin("##plugload", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings |
                                          ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoDocking);
    ImGui::PushFont(theme().f.bold);
    ImGui::Text(ICON_PLUG "  Chargement de « %s »…", gLoading.c_str());
    ImGui::PopFont();
    std::string low = gLoading;
    for (auto& c : low) c = char(std::tolower(static_cast<unsigned char>(c)));
    ImGui::TextDisabled("%s", low.find("kontakt") != std::string::npos
                                  ? "Kontakt démarre et vérifie ses bibliothèques : cela peut prendre de 5 à 30 secondes."
                                  : "Le plug-in s'initialise, l'application reprend dans un instant.");
    ImGui::End();
    ImGui::PopStyleVar();
}

void windows(App& a) {
    loadingOverlay();
    managerWindow(a);
    const float s = theme().scale;
    std::vector<std::string> close;
    int nth = 0;
    for (const std::string& id : gPanels) {
        std::shared_ptr<plug::Instance> inst;
        std::string title;
        const Track* t = nullptr;
        std::string tid = id.substr(2);
        int k = -1;
        if (id[0] == 'i') {
            auto h = tid.rfind('#');
            k = std::atoi(tid.c_str() + h + 1);
            tid = tid.substr(0, h);
        }
        for (auto& x : a.doc.P.tracks)
            if (x.id == tid) t = &x;
        inst = k >= 0 ? insertInst(tid, k) : forTrack(tid);
        bool gone = !t || (k >= 0 ? parseInserts(*t)[size_t(k)].key.empty() : !plug::isPluginKey(t->inst));
        if (gone) { close.push_back(id); continue; }
        if (!inst) continue;   // instance en cours de création (prochaine synchronisation)
        title = inst->info().name + "  —  " + t->name + (k >= 0 ? "  ·  effet " + std::to_string(k + 1) : "") + "###" + id;
        bool open = true;
        ImGuiViewport* vp = ImGui::GetMainViewport();
        float off = float(nth++ % 6) * 34 * s;
        ImGui::SetNextWindowPos(ImVec2(vp->WorkPos.x + vp->WorkSize.x * 0.30f + off, vp->WorkPos.y + 90 * s + off), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize(ImVec2((inst->info().instrument ? 600 : 470) * s, (inst->info().instrument ? 640 : 430) * s), ImGuiCond_FirstUseEver);
        ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.075f, 0.075f, 0.085f, 0.97f));
        bool vis = ImGui::Begin(title.c_str(), &open, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoDocking);
        ImGui::PopStyleColor();
        if (vis) {
            bool ch = plug::builtin::isBuiltin(inst->info()) ? builtinPanel(inst.get()) : (genericParams(a, inst.get()), false);
            if (ch) a.doc.dirty = true;
        }
        ImGui::End();
        if (!open) close.push_back(id);
    }
    for (auto& c : close) gPanels.erase(c);
}

// ======================================================================== Bibliothèque
void libraryRows(App& a, const std::function<bool(const std::string&)>& match) {
    loadCat();
    const float s = theme().scale;
    loadUser();
    size_t nInst = 0, nFx = 0;
    for (auto& i : gCat.infos) (i.instrument ? nInst : nFx)++;
    for (auto& i : builtins()) nInst += i.instrument;
    nInst += gUser.size();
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
    if (ImGui::SmallButton(ICON_FOLDER "  Dossier…")) {
        std::string d = pickFolderDialog("Dossier de plug-ins VST3 / CLAP");
        if (!d.empty()) {
            if (std::find(gCat.dirs.begin(), gCat.dirs.end(), d) == gCat.dirs.end()) gCat.dirs.push_back(d);
            startScan(false);
        } else ImGui::OpenPopup("##adddir");
    }
    tooltip("Ajouter un dossier où chercher des plug-ins (sélecteur de dossier ; annuler : saisir un chemin)");
    ImGui::SameLine();
    if (ImGui::SmallButton(ICON_PLUG "  Gestionnaire")) gManagerOpen = true;
    tooltip("Gestionnaire de plug-ins : liste complète, favoris, dossiers, fichiers exclus, applications, chemins du projet");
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
    // mes instruments (plug-in + réglages enregistrés)
    {
        Track* st0 = a.doc.P.track(a.doc.selTrack);
        for (size_t u = 0; u < gUser.size(); ++u) {
            const UserInst& x = gUser[u];
            if (!match(x.name)) continue;
            ImGui::PushID(int(20000 + u));
            if (ImGui::Selectable((std::string(ICON_SAVE "  ") + x.name).c_str(), false, ImGuiSelectableFlags_AllowOverlap,
                                  ImVec2(ImGui::GetContentRegionAvail().x - 56 * s, 0))) {
                if (st0 && st0->kind != "audio") {
                    std::string tid = st0->id;
                    a.doc.edit("Changer d'instrument", [&](Project& Q) {
                        if (Track* tr = Q.track(tid)) {
                            tr->inst = x.key;
                            tr->kind = "inst";
                            tr->extra["plugState"] = x.state;
                            tr->extra.erase("patch");
                        }
                    });
                } else {
                    a.addTrack(x.key, x.name);
                    std::string tid = a.doc.selTrack;
                    a.doc.edit("Réglages de l'instrument", [&](Project& Q) {
                        if (Track* tr = Q.track(tid)) tr->extra["plugState"] = x.state;
                    });
                }
            }
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("Mon instrument · %s\n%s", displayName(x.key).c_str(), x.file.c_str());
            ImGui::SameLine();
            ImGui::SetCursorPosX(ImGui::GetWindowContentRegionMax().x - 52 * s);
            if (ImGui::SmallButton(ICON_PLUS)) {
                a.addTrack(x.key, x.name);
                std::string tid = a.doc.selTrack;
                a.doc.edit("Réglages de l'instrument", [&](Project& Q) {
                    if (Track* tr = Q.track(tid)) tr->extra["plugState"] = x.state;
                });
            }
            tooltip("Nouvelle piste avec cet instrument");
            ImGui::SameLine();
            if (ImGui::SmallButton(ICON_TRASH)) {
                std::error_code ec;
                fs::remove(fs::path(u8(x.file)), ec);
                gUserLoaded = false;
                ImGui::PopID();
                break;
            }
            tooltip("Supprimer cet instrument enregistré");
            ImGui::PopID();
        }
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
    std::sort(rows.begin(), rows.end(), [](auto* x, auto* y) {
        bool fx = gCat.fav.count(plug::key(*x)) > 0, fy = gCat.fav.count(plug::key(*y)) > 0;
        return fx != fy ? fx : x->name < y->name;
    });
    for (auto it = builtins().rbegin(); it != builtins().rend(); ++it)   // instruments intégrés en tête
        if (it->instrument && (match(it->name) || match("intégré"))) rows.insert(rows.begin(), &*it);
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
    ImGui::SameLine();
    if (ImGui::Button(ICON_SAVE "  Enregistrer comme instrument…")) ImGui::OpenPopup("##saveinst");
    tooltip("Garde ce plug-in et tous ses réglages comme instrument réutilisable (Bibliothèque › Plug-ins › Mes instruments)");
    if (ImGui::BeginPopup("##saveinst")) {
        static char nm[96] = "";
        if (ImGui::IsWindowAppearing()) {
            std::snprintf(nm, sizeof nm, "%s", t.name.c_str());
            ImGui::SetKeyboardFocusHere();
        }
        ImGui::SetNextItemWidth(260 * s);
        bool enter = ImGui::InputText("##nm", nm, sizeof nm, ImGuiInputTextFlags_EnterReturnsTrue);
        ImGui::SameLine();
        if ((ImGui::Button("Enregistrer") || enter) && nm[0]) {
            a.notify(saveUser(nm, t.inst, inst->saveState()) ? std::string("Instrument enregistré : ") + nm : std::string("Enregistrement impossible"));
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    ImGui::Spacing();
    if (plug::builtin::isBuiltin(I)) {   // instrument intégré : préréglages ici, tous les réglages dans sa fenêtre
        auto pr = plug::builtin::presets(I.id);
        ImGui::SetNextItemWidth(220 * s);
        if (ImGui::BeginCombo("##bpre", ICON_LIST "  Préréglages")) {
            for (auto& p : pr)
                if (ImGui::Selectable(p.first.c_str())) { plug::builtin::applyPreset(inst.get(), p.second); a.doc.dirty = true; }
            ImGui::EndCombo();
        }
        ImGui::SameLine();
        ImGui::TextDisabled("Oscillateurs, filtre, enveloppes, LFO, unisson : « Afficher l'interface »");
        ImGui::PopID();
        return;
    }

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
    if (k == "plugloading") gLoading = v;   // écran d'attente (capture)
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
    if (k == "plugint") {   // plugint=<id> : piste jouée par un instrument intégré, réglages ouverts
        for (auto& i : builtins())
            if (i.id == v) { a.addTrack(plug::key(i), i.name); gOpenAfter = a.doc.selTrack; }
    }
    if (k == "pluginsfx") {   // pluginsfx=<id> : effet intégré inséré sur la piste sélectionnée, réglages ouverts
        for (auto& i : builtins())
            if (i.id == v && a.doc.P.track(a.doc.selTrack)) {
                auto d = parseInserts(*a.doc.P.track(a.doc.selTrack));
                int free = 0;
                while (free < kIns && !d[size_t(free)].key.empty()) ++free;
                if (free >= kIns) break;
                std::string key = plug::key(i), tid = a.doc.selTrack;
                editInserts(a, tid, "Ajouter un effet", [&](json& arr) { arr[size_t(free)] = json{{"k", key}, {"on", true}, {"mix", 1.0}}; });
                gPanels.insert("i:" + tid + "#" + std::to_string(free));
            }
    }
    if (k == "plugmgr") gManagerOpen = true;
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

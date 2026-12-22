// Hôte de plug-ins CLAP et VST3 (voir plugin_host.hpp).
#include "plugin_host.hpp"
#include "builtin_plugins.hpp"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <map>
#include <mutex>
#include <thread>
#include <variant>

#include "../third_party/clap/clap/clap.h"
#include "../third_party/vst3_c_api/vst3_c_api.h"
#include "../third_party/json.hpp"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <dlfcn.h>
#include <poll.h>
#endif

namespace fs = std::filesystem;

namespace sq::plug {

// ======================================================================== utilitaires
namespace {

std::thread::id gMainThread = std::this_thread::get_id();
thread_local bool tAudioThread = false;

fs::path u8path(const std::string& s) { return fs::path(std::u8string(s.begin(), s.end())); }
std::string pathStr(const fs::path& p) {
    auto u = p.u8string();
    return std::string(u.begin(), u.end());
}
bool endsWithI(const std::string& s, const char* suf) {
    size_t n = std::strlen(suf);
    if (s.size() < n) return false;
    for (size_t i = 0; i < n; ++i)
        if (std::tolower(static_cast<unsigned char>(s[s.size() - n + i])) != std::tolower(static_cast<unsigned char>(suf[i]))) return false;
    return true;
}
std::string u16to8(const char16_t* s, size_t max) {
    std::string o;
    for (size_t i = 0; i < max && s[i]; ++i) {
        uint32_t c = s[i];
        if (c >= 0xD800 && c < 0xDC00 && i + 1 < max && s[i + 1] >= 0xDC00 && s[i + 1] < 0xE000) {
            c = 0x10000 + ((c - 0xD800) << 10) + (uint32_t(s[i + 1]) - 0xDC00);
            ++i;
        }
        if (c < 0x80) o += char(c);
        else if (c < 0x800) { o += char(0xC0 | (c >> 6)); o += char(0x80 | (c & 63)); }
        else if (c < 0x10000) { o += char(0xE0 | (c >> 12)); o += char(0x80 | ((c >> 6) & 63)); o += char(0x80 | (c & 63)); }
        else { o += char(0xF0 | (c >> 18)); o += char(0x80 | ((c >> 12) & 63)); o += char(0x80 | ((c >> 6) & 63)); o += char(0x80 | (c & 63)); }
    }
    return o;
}
void u8to16(const std::string& s, char16_t* out, size_t max) {
    size_t o = 0;
    for (size_t i = 0; i < s.size() && o + 1 < max;) {
        unsigned char c = static_cast<unsigned char>(s[i]);
        uint32_t cp = c;
        int n = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
        if (n > 1) cp = c & (0x7F >> n);
        for (int k = 1; k < n && i + size_t(k) < s.size(); ++k) cp = (cp << 6) | (static_cast<unsigned char>(s[i + size_t(k)]) & 63);
        i += size_t(n);
        if (cp >= 0x10000 && o + 2 < max) {
            cp -= 0x10000;
            out[o++] = char16_t(0xD800 + (cp >> 10));
            out[o++] = char16_t(0xDC00 + (cp & 0x3FF));
        } else out[o++] = char16_t(cp);
    }
    out[o] = 0;
}
std::string hex16(const char* uid) {
    static const char* h = "0123456789ABCDEF";
    std::string s;
    for (int i = 0; i < 16; ++i) { s += h[(uint8_t(uid[i]) >> 4) & 15]; s += h[uint8_t(uid[i]) & 15]; }
    return s;
}
bool unhex16(const std::string& s, char* uid) {
    if (s.size() != 32) return false;
    auto v = [](char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'A' && c <= 'F' ? c - 'A' + 10 : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1; };
    for (int i = 0; i < 16; ++i) {
        int a = v(s[size_t(2 * i)]), b = v(s[size_t(2 * i + 1)]);
        if (a < 0 || b < 0) return false;
        uid[i] = char((a << 4) | b);
    }
    return true;
}

// ------------------------------------------------------------------ bibliothèques (gardées chargées jusqu'à la fin)
struct Lib {
    void* h = nullptr;
    std::string path;
    void* sym(const char* n) const {
#ifdef _WIN32
        return reinterpret_cast<void*>(GetProcAddress(static_cast<HMODULE>(h), n));
#else
        return dlsym(h, n);
#endif
    }
};

std::mutex gLibMu;
std::map<std::string, std::shared_ptr<Lib>>& libs() {
    static std::map<std::string, std::shared_ptr<Lib>> m;
    return m;
}

}  // namespace

std::string loadErrorText(unsigned long code) {
    switch (code) {
        case 126: return "une bibliothèque dont dépend le plug-in est absente (erreur 126) : réinstallez-le, "
                         "ou installez les « Microsoft Visual C++ Redistributable » x64";
        case 127: return "point d'entrée manquant (erreur 127) : plug-in incomplet ou trop ancien pour ce système";
        case 193: return "ce fichier n'est pas un plug-in Windows 64 bits valide (erreur 193)";
        case 5: return "accès refusé (erreur 5) : antivirus ou droits insuffisants sur le dossier";
        case 1114: return "le plug-in a échoué à son initialisation (erreur 1114) : relancez son installateur";
        case 2: case 3: return "fichier introuvable (erreur " + std::to_string(code) + ") : le plug-in a été déplacé ou désinstallé";
        default: return "impossible d'ouvrir la bibliothèque (erreur " + std::to_string(code) + ")";
    }
}

int binaryBits(const std::string& file) {
    std::ifstream f(u8path(file), std::ios::binary);
    unsigned char h[0x40] = {};
    if (!f.read(reinterpret_cast<char*>(h), sizeof h)) return 0;
    if (h[0] == 0x7F && h[1] == 'E' && h[2] == 'L' && h[3] == 'F') return h[4] == 2 ? 64 : h[4] == 1 ? 32 : 0;
    if (h[0] != 'M' || h[1] != 'Z') return 0;
    uint32_t pe = uint32_t(h[0x3C]) | uint32_t(h[0x3D]) << 8 | uint32_t(h[0x3E]) << 16 | uint32_t(h[0x3F]) << 24;
    unsigned char p[6] = {};
    f.seekg(pe);
    if (!f.read(reinterpret_cast<char*>(p), sizeof p) || p[0] != 'P' || p[1] != 'E' || p[2] || p[3]) return 0;
    uint16_t m = uint16_t(p[4] | p[5] << 8);
    return m == 0x8664 || m == 0xAA64 ? 64 : m == 0x14C ? 32 : 0;
}

// moduleinfo.json (JSON5 : commentaires et virgules finales tolérés) → classes, sans charger le binaire
std::vector<Info> probeModuleInfo(const std::string& bundle, std::string* err) {
    std::vector<Info> out;
    std::ifstream f(u8path(bundle) / "Contents" / "Resources" / "moduleinfo.json", std::ios::binary);
    if (!f) return out;
    std::string t((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    std::string c;   // nettoyage : commentaires, virgules finales
    c.reserve(t.size());
    bool str = false;
    for (size_t i = 0; i < t.size(); ++i) {
        char ch = t[i];
        if (str) {
            c += ch;
            if (ch == '\\' && i + 1 < t.size()) c += t[++i];
            else if (ch == '"') str = false;
            continue;
        }
        if (ch == '"') { str = true; c += ch; continue; }
        if (ch == '/' && i + 1 < t.size() && t[i + 1] == '/') { while (i < t.size() && t[i] != '\n') ++i; continue; }
        if (ch == '/' && i + 1 < t.size() && t[i + 1] == '*') { i += 2; while (i + 1 < t.size() && !(t[i] == '*' && t[i + 1] == '/')) ++i; ++i; continue; }
        if (ch == '}' || ch == ']') {
            size_t k = c.size();
            while (k > 0 && std::isspace(static_cast<unsigned char>(c[k - 1]))) --k;
            if (k > 0 && c[k - 1] == ',') c.erase(k - 1, 1);
        }
        c += ch;
    }
    try {
        auto j = nlohmann::json::parse(c);
        std::string vendor = j.contains("Factory Info") ? j["Factory Info"].value("Vendor", std::string()) : std::string();
        for (auto& k : j.value("Classes", nlohmann::json::array())) {
            if (k.value("Category", std::string()) != "Audio Module Class") continue;
            std::string cid = k.value("CID", std::string());
            if (cid.size() != 32) continue;
#ifdef _WIN32
            // Windows (GUID compatible COM) : les 3 premiers champs sont écrits en entiers, octets inversés en mémoire
            auto sw = [&](size_t a, size_t n) {
                for (size_t x = 0; x < n / 2; ++x) {
                    std::swap(cid[a + 2 * x], cid[a + 2 * (n - 1 - x)]);
                    std::swap(cid[a + 2 * x + 1], cid[a + 2 * (n - 1 - x) + 1]);
                }
            };
            sw(0, 4); sw(8, 2); sw(12, 2);
#endif
            Info x;
            x.fmt = Format::Vst3;
            x.path = bundle;
            x.id = cid;
            for (auto& ch : x.id) ch = char(std::toupper(static_cast<unsigned char>(ch)));
            x.name = k.value("Name", std::string());
            x.vendor = k.value("Vendor", vendor);
            x.version = k.value("Version", j.value("Version", std::string()));
            for (auto& sc : k.value("Sub Categories", nlohmann::json::array()))
                if (sc.is_string()) x.category += (x.category.empty() ? "" : "|") + sc.get<std::string>();
            x.instrument = x.category.find("Instrument") != std::string::npos;
            out.push_back(x);
        }
    } catch (const std::exception& e) {
        if (err) *err = std::string("moduleinfo.json illisible : ") + e.what();
        out.clear();
    }
    return out;
}

namespace {

std::shared_ptr<Lib> openLib(const std::string& file, std::string* err) {
    std::lock_guard<std::mutex> l(gLibMu);
    auto& m = libs();
    if (auto it = m.find(file); it != m.end()) return it->second;
    auto L = std::make_shared<Lib>();
    L->path = file;
#ifdef _WIN32
    std::wstring w = u8path(file).wstring();
    L->h = LoadLibraryExW(w.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (!L->h) {
        if (err) *err = loadErrorText(GetLastError());
        return nullptr;
    }
#else
    L->h = dlopen(file.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (!L->h) {
        if (err) { const char* e = dlerror(); *err = e ? e : "dlopen"; }
        return nullptr;
    }
#endif
    m[file] = L;
    return L;
}

// fichier binaire d'un plug-in VST3 (paquet .vst3 : Contents/<arch>/<nom>.vst3 ou .so)
std::string vst3Binary(const std::string& path) {
    fs::path p = u8path(path);
    std::error_code ec;
    if (!fs::is_directory(p, ec)) return path;
    std::string stem = pathStr(p.stem());
#ifdef _WIN32
    const char* arch = sizeof(void*) == 8 ? "x86_64-win" : "x86-win";
    fs::path b = p / "Contents" / arch / (u8path(stem).native() + L".vst3");
#else
    const char* arch = sizeof(void*) == 8 ? "x86_64-linux" : "i386-linux";
    fs::path b = p / "Contents" / arch / (stem + ".so");
#endif
    if (fs::exists(b, ec)) return pathStr(b);
    // nom de fichier différent du paquet : premier binaire du dossier d'architecture
    for (auto& e : fs::directory_iterator(p / "Contents" / arch, ec))
#ifdef _WIN32
        if (endsWithI(pathStr(e.path()), ".vst3") || endsWithI(pathStr(e.path()), ".dll")) return pathStr(e.path());
#else
        if (endsWithI(pathStr(e.path()), ".so")) return pathStr(e.path());
#endif
    return pathStr(b);
}

// point d'entrée CLAP initialisé une seule fois par bibliothèque
const clap_plugin_entry* clapEntry(const std::shared_ptr<Lib>& L, const std::string& path, std::string* err) {
    static std::mutex mu;
    static std::map<const void*, bool> inited;
    auto* e = static_cast<const clap_plugin_entry*>(L->sym("clap_entry"));
    if (!e) { if (err) *err = "symbole clap_entry absent"; return nullptr; }
    std::lock_guard<std::mutex> l(mu);
    if (!inited[e]) {
        if (!e->init(path.c_str())) { if (err) *err = "clap_entry.init a échoué"; return nullptr; }
        inited[e] = true;
    }
    return e;
}

}  // namespace

// ======================================================================== clés, base64
const char* formatName(Format f) { return f == Format::Clap ? "CLAP" : f == Format::Vst3 ? "VST3" : f == Format::Builtin ? "Intégré" : "Application"; }

std::string key(const Info& i) {
    const char* f = i.fmt == Format::Clap ? "clap" : i.fmt == Format::Vst3 ? "vst3" : i.fmt == Format::Builtin ? "int" : "app";
    return std::string("plug:") + f + "|" + i.id + "|" + i.path;
}
bool isPluginKey(const std::string& s) { return s.rfind("plug:", 0) == 0; }
bool parseKey(const std::string& s, Info* out) {
    if (!isPluginKey(s)) return false;
    size_t a = s.find('|', 5);
    if (a == std::string::npos) return false;
    size_t b = s.find('|', a + 1);
    if (b == std::string::npos) return false;
    std::string f = s.substr(5, a - 5);
    out->fmt = f == "clap" ? Format::Clap : f == "vst3" ? Format::Vst3 : f == "int" ? Format::Builtin : Format::App;
    out->id = s.substr(a + 1, b - a - 1);
    out->path = s.substr(b + 1);
    if (out->name.empty()) out->name = pathStr(u8path(out->path).stem());
    return !out->path.empty();
}

std::string b64(const std::vector<uint8_t>& d) {
    static const char* t = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string o;
    o.reserve((d.size() + 2) / 3 * 4);
    for (size_t i = 0; i < d.size(); i += 3) {
        uint32_t v = uint32_t(d[i]) << 16 | (i + 1 < d.size() ? uint32_t(d[i + 1]) << 8 : 0) | (i + 2 < d.size() ? d[i + 2] : 0);
        o += t[(v >> 18) & 63];
        o += t[(v >> 12) & 63];
        o += i + 1 < d.size() ? t[(v >> 6) & 63] : '=';
        o += i + 2 < d.size() ? t[v & 63] : '=';
    }
    return o;
}
std::vector<uint8_t> unb64(const std::string& s) {
    auto v = [](char c) -> int {
        if (c >= 'A' && c <= 'Z') return c - 'A';
        if (c >= 'a' && c <= 'z') return c - 'a' + 26;
        if (c >= '0' && c <= '9') return c - '0' + 52;
        return c == '+' ? 62 : c == '/' ? 63 : -1;
    };
    std::vector<uint8_t> o;
    uint32_t acc = 0;
    int bits = 0;
    for (char c : s) {
        int x = v(c);
        if (x < 0) continue;
        acc = (acc << 6) | uint32_t(x);
        bits += 6;
        if (bits >= 8) { bits -= 8; o.push_back(uint8_t((acc >> bits) & 0xFF)); }
    }
    return o;
}

// ======================================================================== dossiers et sonde
std::vector<std::string> standardDirs() {
    std::vector<std::string> d;
#ifdef _WIN32
    auto env = [](const wchar_t* n) -> fs::path {
        wchar_t buf[1024];
        DWORD k = GetEnvironmentVariableW(n, buf, 1024);
        return k && k < 1024 ? fs::path(buf) : fs::path();
    };
    fs::path cpf = env(L"COMMONPROGRAMFILES"), lad = env(L"LOCALAPPDATA");
    if (!cpf.empty()) { d.push_back(pathStr(cpf / "VST3")); d.push_back(pathStr(cpf / "CLAP")); }
    if (!lad.empty()) { d.push_back(pathStr(lad / "Programs" / "Common" / "VST3")); d.push_back(pathStr(lad / "Programs" / "Common" / "CLAP")); }
#else
    const char* home = std::getenv("HOME");
    if (home) { d.push_back(std::string(home) + "/.vst3"); d.push_back(std::string(home) + "/.clap"); }
    for (const char* p : {"/usr/lib/vst3", "/usr/local/lib/vst3", "/usr/lib/clap", "/usr/local/lib/clap"}) d.push_back(p);
#endif
    if (const char* extra = std::getenv("CLAP_PATH")) {
#ifdef _WIN32
        char sep = ';';
#else
        char sep = ':';
#endif
        std::string e = extra;
        size_t a = 0;
        while (a <= e.size()) {
            size_t b = e.find(sep, a);
            if (b == std::string::npos) b = e.size();
            if (b > a) d.push_back(e.substr(a, b - a));
            a = b + 1;
        }
    }
    return d;
}

std::vector<std::string> listFiles(const std::vector<std::string>& dirs) {
    std::vector<std::string> out;
    std::error_code ec;
    for (auto& dir : dirs) {
        fs::path root = u8path(dir);
        if (!fs::is_directory(root, ec)) continue;
        fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, ec), end;
        for (; it != end; it.increment(ec)) {
            if (ec) break;
            std::string p = pathStr(it->path());
            if (endsWithI(p, ".vst3") || endsWithI(p, ".clap")) {
                out.push_back(p);
                if (it->is_directory(ec)) it.disable_recursion_pending();   // paquet : ne pas descendre
            } else if (it.depth() > 4) it.disable_recursion_pending();
        }
    }
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
    return out;
}

// ======================================================================== Instance (commun)
void Instance::setParam(uint32_t id, double v) {
    editParam(id, v);
    pin_.push({id, v});
}

bool Instance::takeResizeRequest(int* w, int* h) {
    if (!reqResize_.exchange(false)) return false;
    *w = reqW_.load();
    *h = reqH_.load();
    return true;
}

void Instance::markActive(bool on) {
    if (on) { active_.store(true); return; }
    active_.store(false);
    while (inProcess_.load()) std::this_thread::yield();   // attend la fin du bloc audio en cours
}

void Instance::beginExclusive() {
    excl_.store(true);
    while (inProcess_.load()) std::this_thread::yield();
}
void Instance::endExclusive() { excl_.store(false); }

void Instance::process(const Ev* ev, uint32_t nev, float* L, float* R, uint32_t frames, bool offline, const Transport* tp) {
    inProcess_.fetch_add(1);
    if (!active_.load() || excl_.load() != offline) {
        inProcess_.fetch_sub(1);
        std::memset(L, 0, sizeof(float) * frames);
        std::memset(R, 0, sizeof(float) * frames);
        return;
    }
    tAudioThread = true;
    static const Transport kStopped{};
    doProcess(ev, nev, L, R, frames, offline, tp ? *tp : kStopped);
    blocks.fetch_add(1, std::memory_order_relaxed);
    inProcess_.fetch_sub(1);
}

// ======================================================================== boucle d'événements (Linux)
// Minuteries et descripteurs demandés par les interfaces des plug-ins, servis par idle() sur le fil principal.
namespace {
struct RunLoop {
    struct Timer { uint64_t id; uint32_t ms; std::chrono::steady_clock::time_point next; void* h; };
    struct Fd { int fd; uint32_t flags; void* h; };
    std::vector<Timer> timers;
    std::vector<Fd> fds;
    uint64_t nextId = 1;
    template <class OnTimer, class OnFd>
    void run(OnTimer onTimer, OnFd onFd) {
        auto now = std::chrono::steady_clock::now();
        for (size_t i = 0; i < timers.size(); ++i)
            if (timers[i].next <= now) {
                timers[i].next = now + std::chrono::milliseconds(std::max<uint32_t>(timers[i].ms, 1));
                onTimer(timers[i]);
            }
#ifndef _WIN32
        if (fds.empty()) return;
        std::vector<pollfd> p;
        for (auto& f : fds) p.push_back({f.fd, short(((f.flags & 1) ? POLLIN : 0) | ((f.flags & 2) ? POLLOUT : 0) | POLLERR), 0});
        if (poll(p.data(), p.size(), 0) > 0)
            for (size_t i = 0; i < p.size() && i < fds.size(); ++i)
                if (p[i].revents) onFd(fds[i], uint32_t(((p[i].revents & POLLIN) ? 1 : 0) | ((p[i].revents & POLLOUT) ? 2 : 0) | ((p[i].revents & POLLERR) ? 4 : 0)));
#else
        (void)onFd;
#endif
    }
};
}  // namespace

// ======================================================================== CLAP
namespace {

struct ClapInst final : Instance {
    std::shared_ptr<Lib> lib;
    const clap_plugin_entry* entry = nullptr;
    const clap_plugin* p = nullptr;
    clap_host host{};
    const clap_plugin_params* xparams = nullptr;
    const clap_plugin_state* xstate = nullptr;
    const clap_plugin_gui* xgui = nullptr;
    const clap_plugin_audio_ports* xaports = nullptr;
    const clap_plugin_note_ports* xnports = nullptr;
    const clap_plugin_timer_support* xtimer = nullptr;
    const clap_plugin_posix_fd_support* xfd = nullptr;
    bool activated = false, started = false, midiDialect = false;
    int64_t steady = 0;   // trames traitées depuis l'activation (steady_time)
    std::atomic<bool> wantCallback{false}, wantRestart{false}, wantFlush{false};
    double rate = 44100;
    uint32_t maxFrames = 0;
    const char* guiApi = nullptr;
    RunLoop loop;

    // ---- tampons du fil audio (alloués à l'activation)
    struct PortBuf { std::vector<float*> ptr; std::vector<std::vector<float>> data; clap_audio_buffer b{}; };
    std::vector<PortBuf> ins, outs;
    std::vector<clap_audio_buffer> inB, outB;
    union AnyEv { clap_event_header h; clap_event_note n; clap_event_midi m; clap_event_param_value pv; };
    std::array<AnyEv, 1024> evs{};
    uint32_t nevs = 0;
    clap_input_events inEvs{};
    clap_output_events outEvs{};

    static ClapInst* self(const clap_host* h) { return static_cast<ClapInst*>(h->host_data); }

    // ---- extensions de l'hôte
    static void logFn(const clap_host*, clap_log_severity, const char*) {}
    static bool isMain(const clap_host*) { return std::this_thread::get_id() == gMainThread; }
    static bool isAudio(const clap_host*) { return tAudioThread; }
    static void pRescan(const clap_host*, clap_param_rescan_flags) {}
    static void pClear(const clap_host*, clap_id, clap_param_clear_flags) {}
    static void pFlush(const clap_host* h) { self(h)->wantFlush = true; }
    static void gHints(const clap_host*) {}
    static bool gResize(const clap_host* h, uint32_t w, uint32_t hh) { self(h)->requestResize(int(w), int(hh)); return true; }
    static bool gShow(const clap_host*) { return true; }
    static bool gHide(const clap_host*) { return true; }
    static void gClosed(const clap_host* h, bool) { self(h)->guiClosed_ = true; }
    static void sDirty(const clap_host*) {}
    static bool tReg(const clap_host* h, uint32_t ms, clap_id* id) {
        auto* s = self(h);
        *id = clap_id(s->loop.nextId++);
        s->loop.timers.push_back({*id, ms, std::chrono::steady_clock::now() + std::chrono::milliseconds(ms), nullptr});
        return true;
    }
    static bool tUnreg(const clap_host* h, clap_id id) {
        auto& t = self(h)->loop.timers;
        t.erase(std::remove_if(t.begin(), t.end(), [&](auto& x) { return x.id == id; }), t.end());
        return true;
    }
    static bool fdReg(const clap_host* h, int fd, clap_posix_fd_flags_t f) { self(h)->loop.fds.push_back({fd, uint32_t(f), nullptr}); return true; }
    static bool fdMod(const clap_host* h, int fd, clap_posix_fd_flags_t f) {
        for (auto& x : self(h)->loop.fds) if (x.fd == fd) x.flags = uint32_t(f);
        return true;
    }
    static bool fdUnreg(const clap_host* h, int fd) {
        auto& v = self(h)->loop.fds;
        v.erase(std::remove_if(v.begin(), v.end(), [&](auto& x) { return x.fd == fd; }), v.end());
        return true;
    }
    static uint32_t npDialects(const clap_host*) { return CLAP_NOTE_DIALECT_CLAP | CLAP_NOTE_DIALECT_MIDI; }
    static void npRescan(const clap_host*, uint32_t) {}
    static bool apFlag(const clap_host*, uint32_t) { return false; }
    static void apRescan(const clap_host*, uint32_t) {}
    static void latChanged(const clap_host*) {}

    static const void* getExt(const clap_host* h, const char* id) {
        static const clap_host_log log{logFn};
        static const clap_host_thread_check tc{isMain, isAudio};
        static const clap_host_params par{pRescan, pClear, pFlush};
        static const clap_host_gui gui{gHints, gResize, gShow, gHide, gClosed};
        static const clap_host_state st{sDirty};
        static const clap_host_timer_support ts{tReg, tUnreg};
        static const clap_host_posix_fd_support fd{fdReg, fdMod, fdUnreg};
        static const clap_host_note_ports np{npDialects, npRescan};
        static const clap_host_audio_ports ap{apFlag, apRescan};
        static const clap_host_latency lat{latChanged};
        if (!std::strcmp(id, CLAP_EXT_LOG)) return &log;
        if (!std::strcmp(id, CLAP_EXT_THREAD_CHECK)) return &tc;
        if (!std::strcmp(id, CLAP_EXT_PARAMS)) return &par;
        if (!std::strcmp(id, CLAP_EXT_GUI)) return &gui;
        if (!std::strcmp(id, CLAP_EXT_STATE)) return &st;
        if (!std::strcmp(id, CLAP_EXT_TIMER_SUPPORT)) return &ts;
        if (!std::strcmp(id, CLAP_EXT_POSIX_FD_SUPPORT)) return &fd;
        if (!std::strcmp(id, CLAP_EXT_NOTE_PORTS)) return &np;
        if (!std::strcmp(id, CLAP_EXT_AUDIO_PORTS)) return &ap;
        if (!std::strcmp(id, CLAP_EXT_LATENCY)) return &lat;
        (void)h;
        return nullptr;
    }
    static void reqRestart(const clap_host* h) { self(h)->wantRestart = true; }
    static void reqProcess(const clap_host*) {}
    static void reqCallback(const clap_host* h) { self(h)->wantCallback = true; }

    // ---- événements d'entrée
    static uint32_t evSize(const clap_input_events* l) { return static_cast<const ClapInst*>(l->ctx)->nevs; }
    static const clap_event_header* evGet(const clap_input_events* l, uint32_t i) {
        auto* s = static_cast<const ClapInst*>(l->ctx);
        return i < s->nevs ? &s->evs[i].h : nullptr;
    }
    static bool evPush(const clap_output_events*, const clap_event_header*) { return true; }   // sorties ignorées

    bool init(const Info& i) {
        info_ = i;
        lib = openLib(i.path, &err_);
        if (!lib) return false;
        entry = clapEntry(lib, i.path, &err_);
        if (!entry) return false;
        auto* f = static_cast<const clap_plugin_factory*>(entry->get_factory(CLAP_PLUGIN_FACTORY_ID));
        if (!f) { err_ = "fabrique CLAP absente"; return false; }
        host.clap_version = CLAP_VERSION;
        host.host_data = this;
        host.name = "Music Learning";
        host.vendor = "Music Learning";
        host.url = "";
        host.version = "1.6";
        host.get_extension = getExt;
        host.request_restart = reqRestart;
        host.request_process = reqProcess;
        host.request_callback = reqCallback;
        std::string id = i.id;
        if (id.empty() && f->get_plugin_count(f) > 0) id = f->get_plugin_descriptor(f, 0)->id;
        p = f->create_plugin(f, &host, id.c_str());
        if (!p) { err_ = "création du plug-in impossible (" + id + ")"; return false; }
        if (!p->init(p)) { p->destroy(p); p = nullptr; err_ = "initialisation du plug-in refusée"; return false; }
        if (p->desc) {
            info_.name = p->desc->name ? p->desc->name : info_.name;
            info_.vendor = p->desc->vendor ? p->desc->vendor : "";
            info_.version = p->desc->version ? p->desc->version : "";
            info_.id = p->desc->id;
        }
        xparams = static_cast<const clap_plugin_params*>(p->get_extension(p, CLAP_EXT_PARAMS));
        xstate = static_cast<const clap_plugin_state*>(p->get_extension(p, CLAP_EXT_STATE));
        xgui = static_cast<const clap_plugin_gui*>(p->get_extension(p, CLAP_EXT_GUI));
        xaports = static_cast<const clap_plugin_audio_ports*>(p->get_extension(p, CLAP_EXT_AUDIO_PORTS));
        xnports = static_cast<const clap_plugin_note_ports*>(p->get_extension(p, CLAP_EXT_NOTE_PORTS));
        xtimer = static_cast<const clap_plugin_timer_support*>(p->get_extension(p, CLAP_EXT_TIMER_SUPPORT));
        xfd = static_cast<const clap_plugin_posix_fd_support*>(p->get_extension(p, CLAP_EXT_POSIX_FD_SUPPORT));
        inEvs.ctx = this;
        inEvs.size = evSize;
        inEvs.get = evGet;
        outEvs.ctx = this;
        outEvs.try_push = evPush;
#ifdef _WIN32
        guiApi = CLAP_WINDOW_API_WIN32;
#else
        guiApi = CLAP_WINDOW_API_X11;
#endif
        return true;
    }

    ~ClapInst() override {
        if (!p) return;
        closeEditor();
        deactivate();
        p->destroy(p);
    }

    void buildPorts(bool input, std::vector<PortBuf>& v, std::vector<clap_audio_buffer>& b) {
        v.clear();
        uint32_t n = xaports ? xaports->count(p, input) : (input ? 0 : 1);
        for (uint32_t i = 0; i < n; ++i) {
            uint32_t ch = 2;
            if (xaports) {
                clap_audio_port_info pi{};
                if (xaports->get(p, i, input, &pi)) ch = std::max<uint32_t>(1, pi.channel_count);
            }
            PortBuf pb;
            pb.data.assign(ch, std::vector<float>(maxFrames, 0.f));
            for (auto& d : pb.data) pb.ptr.push_back(d.data());
            v.push_back(std::move(pb));
        }
        b.assign(v.size(), clap_audio_buffer{});
        for (size_t i = 0; i < v.size(); ++i) {
            b[i].data32 = v[i].ptr.data();
            b[i].channel_count = uint32_t(v[i].ptr.size());
        }
    }

    bool activate(double r, uint32_t mf) override {
        if (!p) return false;
        if (activated) deactivate();
        rate = r;
        maxFrames = mf;
        buildPorts(true, ins, inB);
        buildPorts(false, outs, outB);
        midiDialect = false;
        if (xnports && xnports->count(p, true) > 0) {
            clap_note_port_info ni{};
            if (xnports->get(p, 0, true, &ni)) midiDialect = !(ni.supported_dialects & CLAP_NOTE_DIALECT_CLAP);
        }
        if (!p->activate(p, r, 1, mf)) { err_ = "activation refusée"; return false; }
        activated = true;
        started = false;
        markActive(true);
        return true;
    }

    void deactivate() override {
        if (!activated) return;
        markActive(false);
        if (started) { p->stop_processing(p); started = false; }
        p->deactivate(p);
        activated = false;
    }

    std::vector<Param> params() override {
        std::vector<Param> v;
        if (!xparams) return v;
        uint32_t n = xparams->count(p);
        for (uint32_t i = 0; i < n; ++i) {
            clap_param_info pi{};
            if (!xparams->get_info(p, i, &pi)) continue;
            Param q;
            q.id = pi.id;
            q.name = pi.name;
            q.module = pi.module;
            q.min = pi.min_value;
            q.max = pi.max_value;
            q.def = pi.default_value;
            q.steps = (pi.flags & CLAP_PARAM_IS_STEPPED) ? int(std::lround(pi.max_value - pi.min_value)) : 0;
            q.hidden = pi.flags & CLAP_PARAM_IS_HIDDEN;
            q.readOnly = pi.flags & CLAP_PARAM_IS_READONLY;
            v.push_back(q);
        }
        return v;
    }
    double param(uint32_t id) override {
        double v = 0;
        if (xparams) xparams->get_value(p, id, &v);
        return v;
    }
    std::string paramText(uint32_t id, double v) override {
        char buf[256] = {};
        if (xparams && xparams->value_to_text(p, id, v, buf, sizeof buf)) return buf;
        char t[32];
        std::snprintf(t, sizeof t, "%.3f", v);
        return t;
    }

    // ---- état
    struct OStream { clap_ostream s; std::vector<uint8_t>* d; };
    struct IStream { clap_istream s; const std::vector<uint8_t>* d; size_t pos; };
    std::vector<uint8_t> saveState() override {
        std::vector<uint8_t> d;
        if (!xstate) return d;
        OStream o{{nullptr, [](const clap_ostream* s, const void* buf, uint64_t n) -> int64_t {
                       auto* os = reinterpret_cast<const OStream*>(s);
                       auto* b = static_cast<const uint8_t*>(buf);
                       os->d->insert(os->d->end(), b, b + n);
                       return int64_t(n);
                   }},
                  &d};
        o.s.ctx = &o;
        if (!xstate->save(p, &o.s)) d.clear();
        return d;
    }
    bool loadState(const std::vector<uint8_t>& d) override {
        if (!xstate || d.empty()) return false;
        IStream in{{nullptr, [](const clap_istream* s, void* buf, uint64_t n) -> int64_t {
                        auto* is = reinterpret_cast<IStream*>(const_cast<clap_istream*>(s));
                        size_t k = std::min<size_t>(size_t(n), is->d->size() - is->pos);
                        std::memcpy(buf, is->d->data() + is->pos, k);
                        is->pos += k;
                        return int64_t(k);
                    }},
                   &d, 0};
        in.s.ctx = &in;
        return xstate->load(p, &in.s);
    }

    // ---- éditeur
    bool hasEditor() override { return xgui && xgui->is_api_supported(p, guiApi, false); }
    bool openEditor(void* parent, int* w, int* h) override {
        if (!hasEditor()) return false;
        if (editorOpen_) closeEditor();
        if (!xgui->create(p, guiApi, false)) { err_ = "l'interface du plug-in n'a pas pu être créée"; return false; }
        uint32_t gw = 640, gh = 400;
        xgui->get_size(p, &gw, &gh);
        clap_window win{};
        win.api = guiApi;
#ifdef _WIN32
        win.win32 = parent;
#else
        win.x11 = clap_xwnd(reinterpret_cast<uintptr_t>(parent));
#endif
        if (!xgui->set_parent(p, &win)) { xgui->destroy(p); err_ = "rattachement de l'interface refusé"; return false; }
        xgui->show(p);
        editorOpen_ = true;
        *w = int(gw);
        *h = int(gh);
        return true;
    }
    void closeEditor() override {
        if (!editorOpen_) return;
        xgui->hide(p);
        xgui->destroy(p);
        editorOpen_ = false;
    }
    bool editorResizable() override { return editorOpen_ && xgui->can_resize(p); }
    bool resizeEditor(int* w, int* h) override {
        if (!editorOpen_) return false;
        uint32_t gw = uint32_t(std::max(*w, 1)), gh = uint32_t(std::max(*h, 1));
        if (!xgui->can_resize(p)) { xgui->get_size(p, &gw, &gh); *w = int(gw); *h = int(gh); return false; }
        xgui->adjust_size(p, &gw, &gh);
        bool ok = xgui->set_size(p, gw, gh);
        *w = int(gw);
        *h = int(gh);
        return ok;
    }

    void idle() override {
        if (!p) return;
        if (wantCallback.exchange(false)) p->on_main_thread(p);
        if (wantRestart.exchange(false) && activated) activate(rate, maxFrames);
        // paramètres modifiés hors traitement : flush
        if (!activated && xparams && (wantFlush.exchange(false) || pin_.size())) {
            nevs = 0;
            PChange c;
            while (nevs < evs.size() && pin_.pop(c)) pushParam(0, c);
            xparams->flush(p, &inEvs, &outEvs);
            nevs = 0;
        }
        loop.run([&](RunLoop::Timer& t) { if (xtimer) xtimer->on_timer(p, clap_id(t.id)); },
                 [&](RunLoop::Fd& f, uint32_t fl) { if (xfd) xfd->on_fd(p, f.fd, clap_posix_fd_flags_t(fl)); });
    }

    void pushParam(uint32_t at, const PChange& c) {
        auto& e = evs[nevs++].pv;
        e = clap_event_param_value{};
        e.header = {sizeof(clap_event_param_value), at, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_PARAM_VALUE, 0};
        e.param_id = c.id;
        e.cookie = nullptr;
        e.note_id = -1;
        e.port_index = -1;
        e.channel = -1;
        e.key = -1;
        e.value = c.v;
    }

    void doProcess(const Ev* ev, uint32_t nev, float* L, float* R, uint32_t frames, bool offline, const Transport& tp) override {
        if (!started) { started = p->start_processing(p); if (!started) { std::memset(L, 0, frames * 4); std::memset(R, 0, frames * 4); return; } }
        nevs = 0;
        PChange c;
        while (nevs < evs.size() && pin_.pop(c)) pushParam(0, c);
        for (uint32_t i = 0; i < nev && nevs < evs.size(); ++i) {
            const Ev& m = ev[i];
            uint8_t type = m.st & 0xF0;
            uint32_t at = std::min(m.at, frames - 1);
            if (!midiDialect && (type == 0x90 || type == 0x80)) {
                bool on = type == 0x90 && m.d2 > 0;
                auto& n = evs[nevs++].n;
                n = clap_event_note{};
                n.header = {sizeof(clap_event_note), at, CLAP_CORE_EVENT_SPACE_ID, uint16_t(on ? CLAP_EVENT_NOTE_ON : CLAP_EVENT_NOTE_OFF), 0};
                n.note_id = -1;
                n.port_index = 0;
                n.channel = int16_t(m.st & 15);
                n.key = int16_t(m.d1);
                n.velocity = on ? m.d2 / 127.0 : 0.0;
            } else {
                auto& x = evs[nevs++].m;
                x = clap_event_midi{};
                x.header = {sizeof(clap_event_midi), at, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_MIDI, 0};
                x.port_index = 0;
                x.data[0] = m.st;
                x.data[1] = m.d1;
                x.data[2] = m.d2;
            }
        }
        // entrées : silence pour un instrument, copie du signal pour un effet
        for (size_t i = 0; i < ins.size(); ++i)
            for (size_t ch = 0; ch < ins[i].ptr.size(); ++ch) {
                float* d = ins[i].ptr[ch];
                if (i == 0 && !info_.instrument) std::memcpy(d, ch == 0 ? L : R, frames * 4);
                else std::memset(d, 0, frames * 4);
            }
        clap_process pr{};
        pr.steady_time = steady;
        steady += frames;
        pr.frames_count = frames;
        auto bt = [](double b) { return clap_beattime(std::llround(b * double(CLAP_BEATTIME_FACTOR))); };
        auto sec = [&](double b) { return clap_sectime(std::llround(b * 60.0 / tp.tempo * double(CLAP_SECTIME_FACTOR))); };
        clap_event_transport tr{};
        tr.header = {sizeof(clap_event_transport), 0, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_TRANSPORT, 0};
        tr.flags = CLAP_TRANSPORT_HAS_TEMPO | CLAP_TRANSPORT_HAS_BEATS_TIMELINE | CLAP_TRANSPORT_HAS_SECONDS_TIMELINE |
                   CLAP_TRANSPORT_HAS_TIME_SIGNATURE | (tp.playing ? CLAP_TRANSPORT_IS_PLAYING : 0) |
                   (tp.loop ? CLAP_TRANSPORT_IS_LOOP_ACTIVE : 0);
        tr.song_pos_beats = bt(tp.beat);
        tr.song_pos_seconds = sec(tp.beat);
        tr.tempo = tp.tempo;
        tr.loop_start_beats = bt(tp.loopS);
        tr.loop_end_beats = bt(tp.loopE);
        tr.loop_start_seconds = sec(tp.loopS);
        tr.loop_end_seconds = sec(tp.loopE);
        tr.bar_start = bt(tp.barStart);
        tr.bar_number = tp.bar;
        tr.tsig_num = uint16_t(tp.num);
        tr.tsig_denom = uint16_t(tp.den);
        pr.transport = &tr;
        pr.audio_inputs = inB.data();
        pr.audio_inputs_count = uint32_t(inB.size());
        pr.audio_outputs = outB.data();
        pr.audio_outputs_count = uint32_t(outB.size());
        pr.in_events = &inEvs;
        pr.out_events = &outEvs;
        (void)offline;
        clap_process_status st = p->process(p, &pr);
        if (st == CLAP_PROCESS_ERROR || outs.empty()) {
            std::memset(L, 0, frames * 4);
            std::memset(R, 0, frames * 4);
            return;
        }
        const auto& o = outs[0].ptr;
        std::memcpy(L, o[0], frames * 4);
        std::memcpy(R, o.size() > 1 ? o[1] : o[0], frames * 4);
    }
};

}  // namespace

// ======================================================================== VST3
namespace {

#define V3(obj, fn, ...) ((obj)->lpVtbl->fn((obj) __VA_OPT__(, ) __VA_ARGS__))
using tresult = Steinberg_tresult;
bool same(const Steinberg_TUID a, const Steinberg_TUID b) { return std::memcmp(a, b, 16) == 0; }

// Fabrique et module (chargement unique par binaire)
struct Vst3Module {
    std::shared_ptr<Lib> lib;
    Steinberg_IPluginFactory* f = nullptr;
};
std::shared_ptr<Vst3Module> vst3Module(const std::string& path, std::string* err) {
    static std::mutex mu;
    static std::map<std::string, std::shared_ptr<Vst3Module>> mods;
    std::lock_guard<std::mutex> l(mu);
    if (auto it = mods.find(path); it != mods.end()) return it->second;
    std::string bin = vst3Binary(path);
    {
        std::error_code ec;
        if (!fs::exists(u8path(bin), ec)) {
            if (err) *err = "binaire absent du paquet pour ce système (" + pathStr(u8path(bin).parent_path().filename()) +
                            ") : plug-in incomplet ou prévu pour un autre système — réinstallez-le";
            return nullptr;
        }
    }
    {   // architecture vérifiée avant le chargement : message clair plutôt qu'un code d'erreur système
        int bits = binaryBits(bin), mine = int(sizeof(void*) * 8);
        if (bits && bits != mine) {
            if (err) *err = "plug-in " + std::to_string(bits) + " bits : Music Learning est en " + std::to_string(mine) +
                            " bits — installez la version " + std::to_string(mine) + " bits du plug-in";
            return nullptr;
        }
    }
    auto L = openLib(bin, err);
    if (!L) return nullptr;
#ifdef _WIN32
    if (auto init = reinterpret_cast<bool (*)()>(L->sym("InitDll"))) init();
#else
    if (auto me = reinterpret_cast<bool (*)(void*)>(L->sym("ModuleEntry"))) {
        if (!me(L->h)) { if (err) *err = "ModuleEntry a échoué"; return nullptr; }
    }
#endif
    using GetF = Steinberg_IPluginFactory* (SMTG_STDMETHODCALLTYPE*)();
    auto gf = reinterpret_cast<GetF>(L->sym("GetPluginFactory"));
    if (!gf) { if (err) *err = "symbole GetPluginFactory absent"; return nullptr; }
    auto m = std::make_shared<Vst3Module>();
    m->lib = L;
    m->f = gf();
    if (!m->f) { if (err) *err = "fabrique VST3 nulle"; return nullptr; }
    mods[path] = m;
    return m;
}

// ---- objets de l'hôte (interfaces COM écrites à la main : pointeur de table virtuelle en tête)
struct AttrList {
    Steinberg_Vst_IAttributeListVtbl* lpVtbl;
    std::atomic<uint32_t> ref{1};
    std::map<std::string, std::variant<int64_t, double, std::u16string, std::vector<uint8_t>>> m;
};
struct Message {
    Steinberg_Vst_IMessageVtbl* lpVtbl;
    std::atomic<uint32_t> ref{1};
    std::string id;
    AttrList* attrs = nullptr;
};

tresult SMTG_STDMETHODCALLTYPE alQI(void* t, const Steinberg_TUID iid, void** o) {
    if (same(iid, Steinberg_FUnknown_iid) || same(iid, Steinberg_Vst_IAttributeList_iid)) {
        static_cast<AttrList*>(t)->ref++;
        *o = t;
        return Steinberg_kResultOk;
    }
    *o = nullptr;
    return Steinberg_kNoInterface;
}
uint32_t SMTG_STDMETHODCALLTYPE alAdd(void* t) { return ++static_cast<AttrList*>(t)->ref; }
uint32_t SMTG_STDMETHODCALLTYPE alRel(void* t) {
    auto* a = static_cast<AttrList*>(t);
    uint32_t r = --a->ref;
    if (!r) delete a;
    return r;
}
template <class T>
tresult alSet(void* t, const char* id, T v) {
    if (!id) return Steinberg_kInvalidArgument;
    static_cast<AttrList*>(t)->m[id] = std::move(v);
    return Steinberg_kResultOk;
}
template <class T>
const T* alGet(void* t, const char* id) {
    if (!id) return nullptr;
    auto& m = static_cast<AttrList*>(t)->m;
    auto it = m.find(id);
    return it == m.end() ? nullptr : std::get_if<T>(&it->second);
}
Steinberg_Vst_IAttributeListVtbl gAttrVt = {
    alQI, alAdd, alRel,
    [](void* t, const char* id, Steinberg_int64 v) SMTG_STDMETHODCALLTYPE { return alSet<int64_t>(t, id, v); },
    [](void* t, const char* id, Steinberg_int64* v) SMTG_STDMETHODCALLTYPE -> tresult {
        auto* x = alGet<int64_t>(t, id);
        if (!x) return Steinberg_kResultFalse;
        *v = *x;
        return Steinberg_kResultOk;
    },
    [](void* t, const char* id, double v) SMTG_STDMETHODCALLTYPE { return alSet<double>(t, id, v); },
    [](void* t, const char* id, double* v) SMTG_STDMETHODCALLTYPE -> tresult {
        auto* x = alGet<double>(t, id);
        if (!x) return Steinberg_kResultFalse;
        *v = *x;
        return Steinberg_kResultOk;
    },
    [](void* t, const char* id, const Steinberg_Vst_TChar* s) SMTG_STDMETHODCALLTYPE { return alSet<std::u16string>(t, id, s ? std::u16string(s) : std::u16string()); },
    [](void* t, const char* id, Steinberg_Vst_TChar* s, Steinberg_uint32 bytes) SMTG_STDMETHODCALLTYPE -> tresult {
        auto* x = alGet<std::u16string>(t, id);
        if (!x || !s || bytes < 2) return Steinberg_kResultFalse;
        size_t n = std::min<size_t>(x->size(), bytes / 2 - 1);
        std::memcpy(s, x->data(), n * 2);
        s[n] = 0;
        return Steinberg_kResultOk;
    },
    [](void* t, const char* id, const void* d, Steinberg_uint32 n) SMTG_STDMETHODCALLTYPE {
        auto* b = static_cast<const uint8_t*>(d);
        return alSet<std::vector<uint8_t>>(t, id, std::vector<uint8_t>(b, b + n));
    },
    [](void* t, const char* id, const void** d, Steinberg_uint32* n) SMTG_STDMETHODCALLTYPE -> tresult {
        auto* x = alGet<std::vector<uint8_t>>(t, id);
        if (!x) return Steinberg_kResultFalse;
        *d = x->data();
        *n = Steinberg_uint32(x->size());
        return Steinberg_kResultOk;
    },
};
AttrList* newAttrList() {
    auto* a = new AttrList;
    a->lpVtbl = &gAttrVt;
    return a;
}

Steinberg_Vst_IMessageVtbl gMsgVt = {
    [](void* t, const Steinberg_TUID iid, void** o) SMTG_STDMETHODCALLTYPE -> tresult {
        if (same(iid, Steinberg_FUnknown_iid) || same(iid, Steinberg_Vst_IMessage_iid)) {
            static_cast<Message*>(t)->ref++;
            *o = t;
            return Steinberg_kResultOk;
        }
        *o = nullptr;
        return Steinberg_kNoInterface;
    },
    [](void* t) SMTG_STDMETHODCALLTYPE -> Steinberg_uint32 { return ++static_cast<Message*>(t)->ref; },
    [](void* t) SMTG_STDMETHODCALLTYPE -> Steinberg_uint32 {
        auto* m = static_cast<Message*>(t);
        uint32_t r = --m->ref;
        if (!r) {
            if (m->attrs) alRel(m->attrs);
            delete m;
        }
        return r;
    },
    [](void* t) SMTG_STDMETHODCALLTYPE -> Steinberg_FIDString { return static_cast<Message*>(t)->id.c_str(); },
    [](void* t, Steinberg_FIDString id) SMTG_STDMETHODCALLTYPE { static_cast<Message*>(t)->id = id ? id : ""; },
    [](void* t) SMTG_STDMETHODCALLTYPE -> Steinberg_Vst_IAttributeList* {
        return reinterpret_cast<Steinberg_Vst_IAttributeList*>(static_cast<Message*>(t)->attrs);
    },
};

// Flux mémoire (état)
struct MemStream {
    Steinberg_IBStreamVtbl* lpVtbl;
    std::vector<uint8_t> d;
    int64_t pos = 0;
};
Steinberg_IBStreamVtbl gStreamVt = {
    [](void* t, const Steinberg_TUID iid, void** o) SMTG_STDMETHODCALLTYPE -> tresult {
        if (same(iid, Steinberg_FUnknown_iid) || same(iid, Steinberg_IBStream_iid)) { *o = t; return Steinberg_kResultOk; }
        *o = nullptr;
        return Steinberg_kNoInterface;
    },
    [](void*) SMTG_STDMETHODCALLTYPE -> Steinberg_uint32 { return 1; },
    [](void*) SMTG_STDMETHODCALLTYPE -> Steinberg_uint32 { return 1; },
    [](void* t, void* buf, Steinberg_int32 n, Steinberg_int32* got) SMTG_STDMETHODCALLTYPE -> tresult {
        auto* s = static_cast<MemStream*>(t);
        int64_t k = std::clamp<int64_t>(int64_t(s->d.size()) - s->pos, 0, std::max(n, 0));
        if (k) std::memcpy(buf, s->d.data() + s->pos, size_t(k));
        s->pos += k;
        if (got) *got = Steinberg_int32(k);
        return Steinberg_kResultOk;
    },
    [](void* t, void* buf, Steinberg_int32 n, Steinberg_int32* put) SMTG_STDMETHODCALLTYPE -> tresult {
        auto* s = static_cast<MemStream*>(t);
        if (n < 0) return Steinberg_kInvalidArgument;
        if (size_t(s->pos) + size_t(n) > s->d.size()) s->d.resize(size_t(s->pos) + size_t(n));
        if (n) std::memcpy(s->d.data() + s->pos, buf, size_t(n));
        s->pos += n;
        if (put) *put = n;
        return Steinberg_kResultOk;
    },
    [](void* t, Steinberg_int64 p, Steinberg_int32 mode, Steinberg_int64* res) SMTG_STDMETHODCALLTYPE -> tresult {
        auto* s = static_cast<MemStream*>(t);
        int64_t base = mode == 1 ? s->pos : mode == 2 ? int64_t(s->d.size()) : 0;
        s->pos = std::clamp<int64_t>(base + p, 0, int64_t(s->d.size()));
        if (res) *res = s->pos;
        return Steinberg_kResultOk;
    },
    [](void* t, Steinberg_int64* p) SMTG_STDMETHODCALLTYPE -> tresult {
        *p = static_cast<MemStream*>(t)->pos;
        return Steinberg_kResultOk;
    },
};

// Liste d'événements (tableau fixe)
struct EventList {
    Steinberg_Vst_IEventListVtbl* lpVtbl;
    std::array<Steinberg_Vst_Event, 1024> e{};
    int32_t n = 0;
    bool output = false;
};
Steinberg_Vst_IEventListVtbl gEvVt = {
    [](void* t, const Steinberg_TUID iid, void** o) SMTG_STDMETHODCALLTYPE -> tresult {
        if (same(iid, Steinberg_FUnknown_iid) || same(iid, Steinberg_Vst_IEventList_iid)) { *o = t; return Steinberg_kResultOk; }
        *o = nullptr;
        return Steinberg_kNoInterface;
    },
    [](void*) SMTG_STDMETHODCALLTYPE -> Steinberg_uint32 { return 1; },
    [](void*) SMTG_STDMETHODCALLTYPE -> Steinberg_uint32 { return 1; },
    [](void* t) SMTG_STDMETHODCALLTYPE -> Steinberg_int32 { return static_cast<EventList*>(t)->n; },
    [](void* t, Steinberg_int32 i, Steinberg_Vst_Event* ev) SMTG_STDMETHODCALLTYPE -> tresult {
        auto* l = static_cast<EventList*>(t);
        if (i < 0 || i >= l->n || !ev) return Steinberg_kInvalidArgument;
        *ev = l->e[size_t(i)];
        return Steinberg_kResultOk;
    },
    [](void* t, Steinberg_Vst_Event* ev) SMTG_STDMETHODCALLTYPE -> tresult {
        auto* l = static_cast<EventList*>(t);
        if (!ev || l->n >= int32_t(l->e.size())) return Steinberg_kResultFalse;
        l->e[size_t(l->n++)] = *ev;
        return Steinberg_kResultOk;
    },
};

// Changements de paramètres (files fixes)
struct ParamQueue {
    Steinberg_Vst_IParamValueQueueVtbl* lpVtbl;
    uint32_t id = 0;
    int32_t n = 0;
    std::array<std::pair<int32_t, double>, 32> pts{};
};
Steinberg_Vst_IParamValueQueueVtbl gPqVt = {
    [](void* t, const Steinberg_TUID iid, void** o) SMTG_STDMETHODCALLTYPE -> tresult {
        if (same(iid, Steinberg_FUnknown_iid) || same(iid, Steinberg_Vst_IParamValueQueue_iid)) { *o = t; return Steinberg_kResultOk; }
        *o = nullptr;
        return Steinberg_kNoInterface;
    },
    [](void*) SMTG_STDMETHODCALLTYPE -> Steinberg_uint32 { return 1; },
    [](void*) SMTG_STDMETHODCALLTYPE -> Steinberg_uint32 { return 1; },
    [](void* t) SMTG_STDMETHODCALLTYPE -> Steinberg_Vst_ParamID { return static_cast<ParamQueue*>(t)->id; },
    [](void* t) SMTG_STDMETHODCALLTYPE -> Steinberg_int32 { return static_cast<ParamQueue*>(t)->n; },
    [](void* t, Steinberg_int32 i, Steinberg_int32* off, Steinberg_Vst_ParamValue* v) SMTG_STDMETHODCALLTYPE -> tresult {
        auto* q = static_cast<ParamQueue*>(t);
        if (i < 0 || i >= q->n) return Steinberg_kInvalidArgument;
        *off = q->pts[size_t(i)].first;
        *v = q->pts[size_t(i)].second;
        return Steinberg_kResultOk;
    },
    [](void* t, Steinberg_int32 off, Steinberg_Vst_ParamValue v, Steinberg_int32* idx) SMTG_STDMETHODCALLTYPE -> tresult {
        auto* q = static_cast<ParamQueue*>(t);
        for (int32_t i = 0; i < q->n; ++i)
            if (q->pts[size_t(i)].first == off) { q->pts[size_t(i)].second = v; if (idx) *idx = i; return Steinberg_kResultOk; }
        if (q->n >= int32_t(q->pts.size())) return Steinberg_kResultFalse;
        q->pts[size_t(q->n)] = {off, v};
        if (idx) *idx = q->n;
        q->n++;
        return Steinberg_kResultOk;
    },
};
struct ParamChanges {
    Steinberg_Vst_IParameterChangesVtbl* lpVtbl;
    std::array<ParamQueue, 64> q{};
    int32_t n = 0;
    ParamQueue* add(uint32_t id, int32_t* idx) {
        for (int32_t i = 0; i < n; ++i)
            if (q[size_t(i)].id == id) { if (idx) *idx = i; return &q[size_t(i)]; }
        if (n >= int32_t(q.size())) return nullptr;
        ParamQueue& x = q[size_t(n)];
        x.id = id;
        x.n = 0;
        if (idx) *idx = n;
        n++;
        return &x;
    }
};
Steinberg_Vst_IParameterChangesVtbl gPcVt = {
    [](void* t, const Steinberg_TUID iid, void** o) SMTG_STDMETHODCALLTYPE -> tresult {
        if (same(iid, Steinberg_FUnknown_iid) || same(iid, Steinberg_Vst_IParameterChanges_iid)) { *o = t; return Steinberg_kResultOk; }
        *o = nullptr;
        return Steinberg_kNoInterface;
    },
    [](void*) SMTG_STDMETHODCALLTYPE -> Steinberg_uint32 { return 1; },
    [](void*) SMTG_STDMETHODCALLTYPE -> Steinberg_uint32 { return 1; },
    [](void* t) SMTG_STDMETHODCALLTYPE -> Steinberg_int32 { return static_cast<ParamChanges*>(t)->n; },
    [](void* t, Steinberg_int32 i) SMTG_STDMETHODCALLTYPE -> Steinberg_Vst_IParamValueQueue* {
        auto* c = static_cast<ParamChanges*>(t);
        if (i < 0 || i >= c->n) return nullptr;
        return reinterpret_cast<Steinberg_Vst_IParamValueQueue*>(&c->q[size_t(i)]);
    },
    [](void* t, const Steinberg_Vst_ParamID* id, Steinberg_int32* idx) SMTG_STDMETHODCALLTYPE -> Steinberg_Vst_IParamValueQueue* {
        auto* c = static_cast<ParamChanges*>(t);
        if (!id) return nullptr;
        return reinterpret_cast<Steinberg_Vst_IParamValueQueue*>(c->add(*id, idx));
    },
};

struct Vst3Inst;
// Objets de l'hôte : chaque structure a la table virtuelle en tête et un pointeur vers l'instance.
struct HostApp { Steinberg_Vst_IHostApplicationVtbl* lpVtbl; Vst3Inst* o; };
struct CompHandler { Steinberg_Vst_IComponentHandlerVtbl* lpVtbl; Vst3Inst* o; };
struct PlugFrame { Steinberg_IPlugFrameVtbl* lpVtbl; Vst3Inst* o; };
struct RunLoopObj { Steinberg_Linux_IRunLoopVtbl* lpVtbl; Vst3Inst* o; };

struct Vst3Inst final : Instance {
    std::shared_ptr<Vst3Module> mod;
    Steinberg_Vst_IComponent* comp = nullptr;
    Steinberg_Vst_IAudioProcessor* proc = nullptr;
    Steinberg_Vst_IEditController* ctrl = nullptr;
    Steinberg_Vst_IConnectionPoint *cpComp = nullptr, *cpCtrl = nullptr;
    Steinberg_IPlugView* view = nullptr;
    bool ctrlSeparate = false, activated = false;
    double rate = 44100;
    uint32_t maxFrames = 0;
    HostApp hostApp{};
    CompHandler handler{};
    PlugFrame frame{};
    RunLoopObj runLoop{};
    RunLoop loop;
    std::atomic<int> restartFlags{0};
    // MIDI CC → paramètre (IMidiMapping), index 0–129 (128 : après-toucher, 129 : pitch-bend)
    std::array<int64_t, 130> ccMap{};

    // ---- tampons audio
    struct Bus { std::vector<std::vector<float>> data; std::vector<float*> ptr; };
    std::vector<Bus> inBus, outBus;
    std::vector<Steinberg_Vst_AudioBusBuffers> inB, outB;
    EventList evIn{}, evOut{};
    ParamChanges pcIn{}, pcOut{};
    int64_t cont = 0;     // trames traitées (continousTimeSamples)
    Steinberg_Vst_ProcessContext ctx{};

    bool init(const Info& i) {
        info_ = i;
        mod = vst3Module(i.path, &err_);
        if (!mod) return false;
        hostApp = {&hostAppVt(), this};
        handler = {&handlerVt(), this};
        frame = {&frameVt(), this};
        runLoop = {&runLoopVt(), this};
        evIn.lpVtbl = evOut.lpVtbl = &gEvVt;
        pcIn.lpVtbl = pcOut.lpVtbl = &gPcVt;
        for (auto& q : pcIn.q) q.lpVtbl = &gPqVt;
        for (auto& q : pcOut.q) q.lpVtbl = &gPqVt;
        ccMap.fill(-1);
        Steinberg_IPluginFactory* f = mod->f;
        // giver le contexte d'hôte à la fabrique (Factory3)
        Steinberg_IPluginFactory3* f3 = nullptr;
        if (V3(f, queryInterface, Steinberg_IPluginFactory3_iid, reinterpret_cast<void**>(&f3)) == Steinberg_kResultOk && f3) {
            V3(f3, setHostContext, reinterpret_cast<Steinberg_FUnknown*>(&hostApp));
            V3(f3, release);
        }
        // classe à créer : identifiant exact, sinon même nom (catalogue lu dans moduleinfo.json ou plug-in mis à jour),
        // sinon premier « Audio Module Class »
        char cid[16];
        bool want = unhex16(i.id, cid), exact = false;
        int byName = -1, first = -1;
        Steinberg_PClassInfo cls[64];
        int32_t n = std::min<int32_t>(V3(f, countClasses), 64);
        for (int32_t k = 0; k < n; ++k) {
            cls[k] = Steinberg_PClassInfo{};
            if (V3(f, getClassInfo, k, &cls[k]) != Steinberg_kResultOk || std::strcmp(cls[k].category, "Audio Module Class")) continue;
            if (first < 0) first = k;
            if (want && !std::memcmp(cls[k].cid, cid, 16)) exact = true;
            if (byName < 0 && !i.name.empty() && i.name == cls[k].name) byName = k;
        }
        if (!exact) {
            int k = byName >= 0 ? byName : first;
            if (k < 0) { err_ = "aucune classe audio dans le module"; return false; }
            std::memcpy(cid, cls[k].cid, 16);
            info_.id = hex16(cid);
        }
        if (V3(f, createInstance, cid, Steinberg_Vst_IComponent_iid, reinterpret_cast<void**>(&comp)) != Steinberg_kResultOk || !comp) {
            err_ = "création du composant VST3 impossible";
            comp = nullptr;
            return false;
        }
        if (V3(comp, initialize, reinterpret_cast<Steinberg_FUnknown*>(&hostApp)) != Steinberg_kResultOk) {
            err_ = "initialisation du composant refusée";
            V3(comp, release);
            comp = nullptr;
            return false;
        }
        if (V3(comp, queryInterface, Steinberg_Vst_IAudioProcessor_iid, reinterpret_cast<void**>(&proc)) != Steinberg_kResultOk || !proc) {
            err_ = "le composant n'est pas un processeur audio";
            proc = nullptr;
            return false;
        }
        // contrôleur : intégré au composant, ou classe séparée
        if (V3(comp, queryInterface, Steinberg_Vst_IEditController_iid, reinterpret_cast<void**>(&ctrl)) != Steinberg_kResultOk) ctrl = nullptr;
        if (!ctrl) {
            Steinberg_TUID ccid{};
            if (V3(comp, getControllerClassId, ccid) == Steinberg_kResultOk &&
                V3(f, createInstance, ccid, Steinberg_Vst_IEditController_iid, reinterpret_cast<void**>(&ctrl)) == Steinberg_kResultOk && ctrl) {
                ctrlSeparate = true;
                if (V3(ctrl, initialize, reinterpret_cast<Steinberg_FUnknown*>(&hostApp)) != Steinberg_kResultOk) {
                    V3(ctrl, release);
                    ctrl = nullptr;
                }
            } else ctrl = nullptr;
        }
        if (ctrl) {
            V3(ctrl, setComponentHandler, reinterpret_cast<Steinberg_Vst_IComponentHandler*>(&handler));
            if (ctrlSeparate) {   // connexion directe composant ↔ contrôleur
                if (V3(comp, queryInterface, Steinberg_Vst_IConnectionPoint_iid, reinterpret_cast<void**>(&cpComp)) != Steinberg_kResultOk) cpComp = nullptr;
                if (V3(ctrl, queryInterface, Steinberg_Vst_IConnectionPoint_iid, reinterpret_cast<void**>(&cpCtrl)) != Steinberg_kResultOk) cpCtrl = nullptr;
                if (cpComp && cpCtrl) {
                    V3(cpComp, connect, cpCtrl);
                    V3(cpCtrl, connect, cpComp);
                }
                syncControllerFromComponent();
            }
            Steinberg_Vst_IMidiMapping* mm = nullptr;
            if (V3(ctrl, queryInterface, Steinberg_Vst_IMidiMapping_iid, reinterpret_cast<void**>(&mm)) == Steinberg_kResultOk && mm) {
                for (int c = 0; c < 130; ++c) {
                    Steinberg_Vst_ParamID pid = 0;
                    if (V3(mm, getMidiControllerAssignment, 0, 0, Steinberg_Vst_CtrlNumber(c), &pid) == Steinberg_kResultOk) ccMap[size_t(c)] = pid;
                }
                V3(mm, release);
            }
        }
        // classe : nom et catégorie
        {
            Steinberg_IPluginFactory2* f2 = nullptr;
            int32_t n = V3(f, countClasses);
            if (V3(f, queryInterface, Steinberg_IPluginFactory2_iid, reinterpret_cast<void**>(&f2)) == Steinberg_kResultOk && f2) {
                for (int32_t k = 0; k < n; ++k) {
                    Steinberg_PClassInfo2 ci{};
                    if (V3(f2, getClassInfo2, k, &ci) == Steinberg_kResultOk && same(ci.cid, cid)) {
                        info_.name = ci.name;
                        info_.vendor = ci.vendor;
                        info_.version = ci.version;
                        info_.category = ci.subCategories;
                    }
                }
                V3(f2, release);
            }
        }
        // instrument : au moins une entrée d'événements
        info_.instrument = V3(comp, getBusCount, Steinberg_Vst_MediaTypes_kEvent, Steinberg_Vst_BusDirections_kInput) > 0;
        return true;
    }

    void syncControllerFromComponent() {
        if (!ctrl || !ctrlSeparate) return;
        MemStream s{&gStreamVt, {}, 0};
        if (V3(comp, getState, reinterpret_cast<Steinberg_IBStream*>(&s)) == Steinberg_kResultOk) {
            s.pos = 0;
            V3(ctrl, setComponentState, reinterpret_cast<Steinberg_IBStream*>(&s));
        }
    }

    ~Vst3Inst() override {
        closeEditor();
        deactivate();
        if (cpComp && cpCtrl) {
            V3(cpComp, disconnect, cpCtrl);
            V3(cpCtrl, disconnect, cpComp);
        }
        if (cpComp) V3(cpComp, release);
        if (cpCtrl) V3(cpCtrl, release);
        if (ctrl) {
            V3(ctrl, setComponentHandler, nullptr);
            if (ctrlSeparate) V3(ctrl, terminate);
            V3(ctrl, release);
        }
        if (proc) V3(proc, release);
        if (comp) {
            V3(comp, terminate);
            V3(comp, release);
        }
    }

    void buildBuses(Steinberg_Vst_BusDirection dir, std::vector<Bus>& v, std::vector<Steinberg_Vst_AudioBusBuffers>& b) {
        int32_t n = V3(comp, getBusCount, Steinberg_Vst_MediaTypes_kAudio, dir);
        v.assign(size_t(std::max(n, 0)), Bus{});
        b.assign(v.size(), Steinberg_Vst_AudioBusBuffers{});
        for (int32_t i = 0; i < n; ++i) {
            Steinberg_Vst_BusInfo bi{};
            int32_t ch = 2;
            if (V3(comp, getBusInfo, Steinberg_Vst_MediaTypes_kAudio, dir, i, &bi) == Steinberg_kResultOk) ch = std::max(bi.channelCount, 0);
            auto& B = v[size_t(i)];
            B.data.assign(size_t(ch), std::vector<float>(maxFrames, 0.f));
            for (auto& d : B.data) B.ptr.push_back(d.data());
            b[size_t(i)].numChannels = ch;
            b[size_t(i)].Steinberg_Vst_AudioBusBuffers_channelBuffers32 = B.ptr.empty() ? nullptr : B.ptr.data();
            V3(comp, activateBus, Steinberg_Vst_MediaTypes_kAudio, dir, i, i == 0 ? 1 : 0);
        }
    }

    bool activate(double r, uint32_t mf) override {
        if (!proc) return false;
        if (activated) deactivate();
        rate = r;
        maxFrames = mf;
        // stéréo partout (le plug-in peut refuser : on garde alors ses dispositions)
        int32_t nin = V3(comp, getBusCount, Steinberg_Vst_MediaTypes_kAudio, Steinberg_Vst_BusDirections_kInput);
        int32_t nout = V3(comp, getBusCount, Steinberg_Vst_MediaTypes_kAudio, Steinberg_Vst_BusDirections_kOutput);
        std::vector<Steinberg_Vst_SpeakerArrangement> ai(size_t(std::max(nin, 0)), Steinberg_Vst_SpeakerArr_kStereo),
            ao(size_t(std::max(nout, 0)), Steinberg_Vst_SpeakerArr_kStereo);
        V3(proc, setBusArrangements, ai.empty() ? nullptr : ai.data(), nin, ao.empty() ? nullptr : ao.data(), nout);
        int32_t nev = V3(comp, getBusCount, Steinberg_Vst_MediaTypes_kEvent, Steinberg_Vst_BusDirections_kInput);
        for (int32_t i = 0; i < nev; ++i) V3(comp, activateBus, Steinberg_Vst_MediaTypes_kEvent, Steinberg_Vst_BusDirections_kInput, i, i == 0 ? 1 : 0);
        buildBuses(Steinberg_Vst_BusDirections_kInput, inBus, inB);
        buildBuses(Steinberg_Vst_BusDirections_kOutput, outBus, outB);
        Steinberg_Vst_ProcessSetup ps{Steinberg_Vst_ProcessModes_kRealtime, Steinberg_Vst_SymbolicSampleSizes_kSample32, int32_t(mf), r};
        if (V3(proc, setupProcessing, &ps) != Steinberg_kResultOk) { err_ = "setupProcessing refusé"; return false; }
        if (V3(comp, setActive, 1) != Steinberg_kResultOk) { err_ = "activation refusée"; return false; }
        V3(proc, setProcessing, 1);
        activated = true;
        markActive(true);
        return true;
    }

    void deactivate() override {
        if (!activated) return;
        markActive(false);
        V3(proc, setProcessing, 0);
        V3(comp, setActive, 0);
        activated = false;
    }

    std::vector<Param> params() override {
        std::vector<Param> v;
        if (!ctrl) return v;
        int32_t n = V3(ctrl, getParameterCount);
        for (int32_t i = 0; i < n; ++i) {
            Steinberg_Vst_ParameterInfo pi{};
            if (V3(ctrl, getParameterInfo, i, &pi) != Steinberg_kResultOk) continue;
            Param q;
            q.id = pi.id;
            q.name = u16to8(pi.title, 128);
            q.min = 0;
            q.max = 1;
            q.def = pi.defaultNormalizedValue;
            q.steps = pi.stepCount;
            q.hidden = pi.flags & Steinberg_Vst_ParameterInfo_ParameterFlags_kIsHidden;
            q.readOnly = pi.flags & Steinberg_Vst_ParameterInfo_ParameterFlags_kIsReadOnly;
            v.push_back(q);
        }
        return v;
    }
    double param(uint32_t id) override { return ctrl ? V3(ctrl, getParamNormalized, id) : 0; }
    std::string paramText(uint32_t id, double v) override {
        Steinberg_Vst_String128 s{};
        if (ctrl && V3(ctrl, getParamStringByValue, id, v, s) == Steinberg_kResultOk) return u16to8(s, 128);
        char t[32];
        std::snprintf(t, sizeof t, "%.3f", v);
        return t;
    }
    void editParam(uint32_t id, double v) override {
        if (ctrl) V3(ctrl, setParamNormalized, id, v);
    }

    // état : [taille composant u32][composant][contrôleur]
    std::vector<uint8_t> saveState() override {
        std::vector<uint8_t> out;
        MemStream a{&gStreamVt, {}, 0}, b{&gStreamVt, {}, 0};
        if (V3(comp, getState, reinterpret_cast<Steinberg_IBStream*>(&a)) != Steinberg_kResultOk) return out;
        if (ctrl) V3(ctrl, getState, reinterpret_cast<Steinberg_IBStream*>(&b));
        uint32_t n = uint32_t(a.d.size());
        out.resize(4);
        std::memcpy(out.data(), &n, 4);
        out.insert(out.end(), a.d.begin(), a.d.end());
        out.insert(out.end(), b.d.begin(), b.d.end());
        return out;
    }
    bool loadState(const std::vector<uint8_t>& d) override {
        if (d.size() < 4) return false;
        uint32_t n;
        std::memcpy(&n, d.data(), 4);
        if (size_t(n) + 4 > d.size()) return false;
        MemStream a{&gStreamVt, std::vector<uint8_t>(d.begin() + 4, d.begin() + 4 + n), 0};
        MemStream b{&gStreamVt, std::vector<uint8_t>(d.begin() + 4 + n, d.end()), 0};
        bool wasActive = activated;
        if (wasActive) markActive(false);
        bool ok = V3(comp, setState, reinterpret_cast<Steinberg_IBStream*>(&a)) == Steinberg_kResultOk;
        if (ctrl) {
            a.pos = 0;
            V3(ctrl, setComponentState, reinterpret_cast<Steinberg_IBStream*>(&a));
            if (!b.d.empty()) V3(ctrl, setState, reinterpret_cast<Steinberg_IBStream*>(&b));
        }
        if (wasActive) markActive(true);
        return ok;
    }

    // ---- éditeur
    static const char* platform() {
#ifdef _WIN32
        return Steinberg_kPlatformTypeHWND;
#else
        return Steinberg_kPlatformTypeX11EmbedWindowID;
#endif
    }
    bool hasEditor() override { return ctrl != nullptr; }
    bool openEditor(void* parent, int* w, int* h) override {
        if (!ctrl) return false;
        if (editorOpen_) closeEditor();
        view = V3(ctrl, createView, "editor");
        if (!view) { err_ = "ce plug-in n'a pas d'interface graphique"; return false; }
        if (V3(view, isPlatformTypeSupported, platform()) != Steinberg_kResultTrue) {
            V3(view, release);
            view = nullptr;
            err_ = "interface non disponible pour ce système";
            return false;
        }
        V3(view, setFrame, reinterpret_cast<Steinberg_IPlugFrame*>(&frame));
        if (V3(view, attached, parent, platform()) != Steinberg_kResultOk) {
            V3(view, setFrame, nullptr);
            V3(view, release);
            view = nullptr;
            err_ = "rattachement de l'interface refusé";
            return false;
        }
        Steinberg_ViewRect r{0, 0, 640, 400};
        V3(view, getSize, &r);
        *w = r.right - r.left;
        *h = r.bottom - r.top;
        editorOpen_ = true;
        return true;
    }
    void closeEditor() override {
        if (!view) { editorOpen_ = false; return; }
        V3(view, removed);
        V3(view, setFrame, nullptr);
        V3(view, release);
        view = nullptr;
        editorOpen_ = false;
    }
    bool editorResizable() override { return view && V3(view, canResize) == Steinberg_kResultTrue; }
    bool resizeEditor(int* w, int* h) override {
        if (!view) return false;
        Steinberg_ViewRect r{0, 0, *w, *h};
        if (V3(view, canResize) != Steinberg_kResultTrue) {
            V3(view, getSize, &r);
        } else
            V3(view, checkSizeConstraint, &r);
        bool ok = V3(view, onSize, &r) == Steinberg_kResultOk;
        *w = r.right - r.left;
        *h = r.bottom - r.top;
        return ok;
    }

    void idle() override {
        int fl = restartFlags.exchange(0);
        if (fl & (Steinberg_Vst_RestartFlags_kReloadComponent | Steinberg_Vst_RestartFlags_kIoChanged))
            if (activated) activate(rate, maxFrames);
        loop.run(
            [&](RunLoop::Timer& t) {
                auto* h = static_cast<Steinberg_Linux_ITimerHandler*>(t.h);
                V3(h, onTimer);
            },
            [&](RunLoop::Fd& f, uint32_t) {
                auto* h = static_cast<Steinberg_Linux_IEventHandler*>(f.h);
                V3(h, onFDIsSet, f.fd);
            });
    }

    void doProcess(const Ev* ev, uint32_t nev, float* L, float* R, uint32_t frames, bool offline, const Transport& tp) override {
        evIn.n = 0;
        evOut.n = 0;
        pcIn.n = 0;
        pcOut.n = 0;
        PChange c;
        while (pin_.pop(c)) {
            int32_t idx;
            if (ParamQueue* q = pcIn.add(c.id, &idx)) {
                q->n = 0;
                q->pts[0] = {0, c.v};
                q->n = 1;
            }
        }
        for (uint32_t i = 0; i < nev; ++i) {
            const Ev& m = ev[i];
            uint8_t type = m.st & 0xF0;
            int32_t at = int32_t(std::min(m.at, frames - 1));
            if (type == 0x90 || type == 0x80) {
                if (evIn.n >= int32_t(evIn.e.size())) continue;
                auto& e = evIn.e[size_t(evIn.n++)];
                e = Steinberg_Vst_Event{};
                e.busIndex = 0;
                e.sampleOffset = at;
                bool on = type == 0x90 && m.d2 > 0;
                if (on) {
                    e.type = Steinberg_Vst_Event_EventTypes_kNoteOnEvent;
                    e.Steinberg_Vst_Event_noteOn = {int16_t(m.st & 15), int16_t(m.d1), 0.f, m.d2 / 127.f, 0, -1};
                } else {
                    e.type = Steinberg_Vst_Event_EventTypes_kNoteOffEvent;
                    e.Steinberg_Vst_Event_noteOff = {int16_t(m.st & 15), int16_t(m.d1), 0.f, -1, 0.f};
                }
            } else if (type == 0xB0 || type == 0xE0 || type == 0xD0) {   // CC, pitch-bend, après-toucher → paramètres
                int cc = type == 0xB0 ? m.d1 : type == 0xE0 ? 129 : 128;
                if (cc >= 130 || ccMap[size_t(cc)] < 0) continue;
                double v = type == 0xE0 ? double((m.d2 << 7) | m.d1) / 16383.0 : type == 0xD0 ? m.d1 / 127.0 : m.d2 / 127.0;
                int32_t idx;
                if (ParamQueue* q = pcIn.add(uint32_t(ccMap[size_t(cc)]), &idx)) {
                    int32_t k;
                    gPqVt.addPoint(q, at, v, &k);
                }
            }
        }
        // entrées : silence pour un instrument, signal pour un effet
        for (size_t b = 0; b < inBus.size(); ++b)
            for (size_t ch = 0; ch < inBus[b].ptr.size(); ++ch) {
                float* d = inBus[b].ptr[ch];
                if (b == 0 && !info_.instrument) std::memcpy(d, ch == 0 ? L : R, frames * 4);
                else std::memset(d, 0, frames * 4);
            }
        for (auto& o : outB) o.silenceFlags = 0;
        ctx = Steinberg_Vst_ProcessContext{};
        ctx.sampleRate = rate;
        ctx.tempo = tp.tempo;
        ctx.timeSigNumerator = tp.num;
        ctx.timeSigDenominator = tp.den;
        ctx.projectTimeMusic = tp.beat;
        ctx.projectTimeSamples = Steinberg_Vst_TSamples(std::llround(tp.beat * 60.0 / tp.tempo * rate));
        ctx.barPositionMusic = tp.barStart;
        ctx.cycleStartMusic = tp.loopS;
        ctx.cycleEndMusic = tp.loopE;
        ctx.continousTimeSamples = Steinberg_Vst_TSamples(cont);
        cont += frames;
        ctx.state = Steinberg_Vst_ProcessContext_StatesAndFlags_kTempoValid | Steinberg_Vst_ProcessContext_StatesAndFlags_kTimeSigValid |
                    Steinberg_Vst_ProcessContext_StatesAndFlags_kProjectTimeMusicValid |
                    Steinberg_Vst_ProcessContext_StatesAndFlags_kBarPositionValid |
                    Steinberg_Vst_ProcessContext_StatesAndFlags_kCycleValid |
                    Steinberg_Vst_ProcessContext_StatesAndFlags_kContTimeValid |
                    (tp.playing ? Steinberg_Vst_ProcessContext_StatesAndFlags_kPlaying : 0) |
                    (tp.loop ? Steinberg_Vst_ProcessContext_StatesAndFlags_kCycleActive : 0);
        Steinberg_Vst_ProcessData pd{};
        pd.processMode = offline ? Steinberg_Vst_ProcessModes_kOffline : Steinberg_Vst_ProcessModes_kRealtime;
        pd.symbolicSampleSize = Steinberg_Vst_SymbolicSampleSizes_kSample32;
        pd.numSamples = int32_t(frames);
        pd.numInputs = int32_t(inB.size());
        pd.numOutputs = int32_t(outB.size());
        pd.inputs = inB.empty() ? nullptr : inB.data();
        pd.outputs = outB.empty() ? nullptr : outB.data();
        pd.inputParameterChanges = reinterpret_cast<Steinberg_Vst_IParameterChanges*>(&pcIn);
        pd.outputParameterChanges = reinterpret_cast<Steinberg_Vst_IParameterChanges*>(&pcOut);
        pd.inputEvents = reinterpret_cast<Steinberg_Vst_IEventList*>(&evIn);
        pd.outputEvents = reinterpret_cast<Steinberg_Vst_IEventList*>(&evOut);
        pd.processContext = &ctx;
        tresult r = V3(proc, process, &pd);
        if (r != Steinberg_kResultOk || outBus.empty() || outBus[0].ptr.empty()) {
            std::memset(L, 0, frames * 4);
            std::memset(R, 0, frames * 4);
            return;
        }
        const auto& o = outBus[0].ptr;
        std::memcpy(L, o[0], frames * 4);
        std::memcpy(R, o.size() > 1 ? o[1] : o[0], frames * 4);
    }

    // ---- tables virtuelles des objets de l'hôte
    static Steinberg_Vst_IHostApplicationVtbl& hostAppVt() {
        static Steinberg_Vst_IHostApplicationVtbl v = {
            [](void* t, const Steinberg_TUID iid, void** o) SMTG_STDMETHODCALLTYPE -> tresult {
                if (same(iid, Steinberg_FUnknown_iid) || same(iid, Steinberg_Vst_IHostApplication_iid)) { *o = t; return Steinberg_kResultOk; }
                *o = nullptr;
                return Steinberg_kNoInterface;
            },
            [](void*) SMTG_STDMETHODCALLTYPE -> Steinberg_uint32 { return 1; },
            [](void*) SMTG_STDMETHODCALLTYPE -> Steinberg_uint32 { return 1; },
            [](void*, Steinberg_Vst_String128 name) SMTG_STDMETHODCALLTYPE -> tresult {
                u8to16("Music Learning", name, 128);
                return Steinberg_kResultOk;
            },
            [](void*, Steinberg_TUID cid, Steinberg_TUID iid, void** o) SMTG_STDMETHODCALLTYPE -> tresult {
                if (same(cid, Steinberg_Vst_IMessage_iid) && same(iid, Steinberg_Vst_IMessage_iid)) {
                    auto* m = new Message;
                    m->lpVtbl = &gMsgVt;
                    m->attrs = newAttrList();
                    *o = m;
                    return Steinberg_kResultOk;
                }
                if (same(cid, Steinberg_Vst_IAttributeList_iid) && same(iid, Steinberg_Vst_IAttributeList_iid)) {
                    *o = newAttrList();
                    return Steinberg_kResultOk;
                }
                *o = nullptr;
                return Steinberg_kResultFalse;
            },
        };
        return v;
    }
    static Steinberg_Vst_IComponentHandlerVtbl& handlerVt() {
        static Steinberg_Vst_IComponentHandlerVtbl v = {
            [](void* t, const Steinberg_TUID iid, void** o) SMTG_STDMETHODCALLTYPE -> tresult {
                if (same(iid, Steinberg_FUnknown_iid) || same(iid, Steinberg_Vst_IComponentHandler_iid)) { *o = t; return Steinberg_kResultOk; }
                *o = nullptr;
                return Steinberg_kNoInterface;
            },
            [](void*) SMTG_STDMETHODCALLTYPE -> Steinberg_uint32 { return 1; },
            [](void*) SMTG_STDMETHODCALLTYPE -> Steinberg_uint32 { return 1; },
            [](void*, Steinberg_Vst_ParamID) SMTG_STDMETHODCALLTYPE -> tresult { return Steinberg_kResultOk; },
            [](void* t, Steinberg_Vst_ParamID id, Steinberg_Vst_ParamValue v) SMTG_STDMETHODCALLTYPE -> tresult {
                static_cast<CompHandler*>(t)->o->pin_.push({id, v});   // éditeur → processeur
                return Steinberg_kResultOk;
            },
            [](void*, Steinberg_Vst_ParamID) SMTG_STDMETHODCALLTYPE -> tresult { return Steinberg_kResultOk; },
            [](void* t, Steinberg_int32 flags) SMTG_STDMETHODCALLTYPE -> tresult {
                static_cast<CompHandler*>(t)->o->restartFlags |= flags;
                return Steinberg_kResultOk;
            },
        };
        return v;
    }
    static Steinberg_IPlugFrameVtbl& frameVt() {
        static Steinberg_IPlugFrameVtbl v = {
            [](void* t, const Steinberg_TUID iid, void** o) SMTG_STDMETHODCALLTYPE -> tresult {
                if (same(iid, Steinberg_FUnknown_iid) || same(iid, Steinberg_IPlugFrame_iid)) { *o = t; return Steinberg_kResultOk; }
#ifndef _WIN32
                if (same(iid, Steinberg_Linux_IRunLoop_iid)) { *o = &static_cast<PlugFrame*>(t)->o->runLoop; return Steinberg_kResultOk; }
#endif
                *o = nullptr;
                return Steinberg_kNoInterface;
            },
            [](void*) SMTG_STDMETHODCALLTYPE -> Steinberg_uint32 { return 1; },
            [](void*) SMTG_STDMETHODCALLTYPE -> Steinberg_uint32 { return 1; },
            [](void* t, Steinberg_IPlugView* view, Steinberg_ViewRect* r) SMTG_STDMETHODCALLTYPE -> tresult {
                if (!r) return Steinberg_kInvalidArgument;
                auto* o = static_cast<PlugFrame*>(t)->o;
                o->requestResize(r->right - r->left, r->bottom - r->top);
                if (view) V3(view, onSize, r);
                return Steinberg_kResultOk;
            },
        };
        return v;
    }
    static Steinberg_Linux_IRunLoopVtbl& runLoopVt() {
        static Steinberg_Linux_IRunLoopVtbl v = {
            [](void* t, const Steinberg_TUID iid, void** o) SMTG_STDMETHODCALLTYPE -> tresult {
                if (same(iid, Steinberg_FUnknown_iid) || same(iid, Steinberg_Linux_IRunLoop_iid)) { *o = t; return Steinberg_kResultOk; }
                *o = nullptr;
                return Steinberg_kNoInterface;
            },
            [](void*) SMTG_STDMETHODCALLTYPE -> Steinberg_uint32 { return 1; },
            [](void*) SMTG_STDMETHODCALLTYPE -> Steinberg_uint32 { return 1; },
            [](void* t, Steinberg_Linux_IEventHandler* h, Steinberg_Linux_FileDescriptor fd) SMTG_STDMETHODCALLTYPE -> tresult {
                static_cast<RunLoopObj*>(t)->o->loop.fds.push_back({fd, 1, h});
                return Steinberg_kResultOk;
            },
            [](void* t, Steinberg_Linux_IEventHandler* h) SMTG_STDMETHODCALLTYPE -> tresult {
                auto& v2 = static_cast<RunLoopObj*>(t)->o->loop.fds;
                v2.erase(std::remove_if(v2.begin(), v2.end(), [&](auto& x) { return x.h == h; }), v2.end());
                return Steinberg_kResultOk;
            },
            [](void* t, Steinberg_Linux_ITimerHandler* h, Steinberg_Linux_TimerInterval ms) SMTG_STDMETHODCALLTYPE -> tresult {
                auto& L = static_cast<RunLoopObj*>(t)->o->loop;
                L.timers.push_back({L.nextId++, uint32_t(ms), std::chrono::steady_clock::now() + std::chrono::milliseconds(ms), h});
                return Steinberg_kResultOk;
            },
            [](void* t, Steinberg_Linux_ITimerHandler* h) SMTG_STDMETHODCALLTYPE -> tresult {
                auto& v2 = static_cast<RunLoopObj*>(t)->o->loop.timers;
                v2.erase(std::remove_if(v2.begin(), v2.end(), [&](auto& x) { return x.h == h; }), v2.end());
                return Steinberg_kResultOk;
            },
        };
        return v;
    }
};

}  // namespace

// ======================================================================== sonde et chargement
std::vector<Info> probe(const std::string& path, std::string* err) {
    std::vector<Info> out;
    if (endsWithI(path, ".clap")) {
        auto L = openLib(path, err);
        if (!L) return out;
        auto* e = clapEntry(L, path, err);
        if (!e) return out;
        auto* f = static_cast<const clap_plugin_factory*>(e->get_factory(CLAP_PLUGIN_FACTORY_ID));
        if (!f) { if (err) *err = "fabrique CLAP absente"; return out; }
        uint32_t n = f->get_plugin_count(f);
        for (uint32_t i = 0; i < n; ++i) {
            const clap_plugin_descriptor* d = f->get_plugin_descriptor(f, i);
            if (!d) continue;
            Info x;
            x.fmt = Format::Clap;
            x.path = path;
            x.id = d->id;
            x.name = d->name ? d->name : d->id;
            x.vendor = d->vendor ? d->vendor : "";
            x.version = d->version ? d->version : "";
            x.instrument = false;
            for (const char* const* ft = d->features; ft && *ft; ++ft) {
                if (!std::strcmp(*ft, CLAP_PLUGIN_FEATURE_INSTRUMENT)) x.instrument = true;
                if (!x.category.empty()) x.category += "|";
                x.category += *ft;
            }
            out.push_back(x);
        }
        return out;
    }
    if (endsWithI(path, ".vst3")) {
        // paquet récent : classes décrites dans moduleinfo.json, lues sans exécuter le plug-in
        // (analyse instantanée et sans risque, même pour les gros instruments comme Kontakt)
        if (auto mi = probeModuleInfo(path, nullptr); !mi.empty()) return mi;
        auto m = vst3Module(path, err);
        if (!m) return out;
        Steinberg_IPluginFactory* f = m->f;
        Steinberg_IPluginFactory2* f2 = nullptr;
        if (V3(f, queryInterface, Steinberg_IPluginFactory2_iid, reinterpret_cast<void**>(&f2)) != Steinberg_kResultOk) f2 = nullptr;
        Steinberg_PFactoryInfo fi{};
        V3(f, getFactoryInfo, &fi);
        int32_t n = V3(f, countClasses);
        for (int32_t i = 0; i < n; ++i) {
            Info x;
            x.fmt = Format::Vst3;
            x.path = path;
            x.vendor = fi.vendor;
            if (f2) {
                Steinberg_PClassInfo2 ci{};
                if (V3(f2, getClassInfo2, i, &ci) != Steinberg_kResultOk || std::strcmp(ci.category, "Audio Module Class")) continue;
                x.id = hex16(ci.cid);
                x.name = ci.name;
                if (ci.vendor[0]) x.vendor = ci.vendor;
                x.version = ci.version;
                x.category = ci.subCategories;
                x.instrument = x.category.find("Instrument") != std::string::npos;
            } else {
                Steinberg_PClassInfo ci{};
                if (V3(f, getClassInfo, i, &ci) != Steinberg_kResultOk || std::strcmp(ci.category, "Audio Module Class")) continue;
                x.id = hex16(ci.cid);
                x.name = ci.name;
                x.instrument = true;
            }
            out.push_back(x);
        }
        if (f2) V3(f2, release);
        return out;
    }
    if (err) *err = "format non reconnu (attendu : .vst3 ou .clap)";
    return out;
}

std::unique_ptr<Instance> load(const Info& i, std::string* err) {
    if (i.fmt == Format::Clap) {
        auto c = std::make_unique<ClapInst>();
        c->info_.instrument = i.instrument;
        if (!c->init(i)) { if (err) *err = c->error(); return nullptr; }
        // un plug-in CLAP sans port de notes est un effet
        if (c->xnports && c->xnports->count(c->p, true) == 0) c->info_.instrument = false;
        else if (c->xnports) c->info_.instrument = true;
        return c;
    }
    if (i.fmt == Format::Vst3) {
        auto v = std::make_unique<Vst3Inst>();
        if (!v->init(i)) { if (err) *err = v->error(); return nullptr; }
        return v;
    }
    if (i.fmt == Format::Builtin) return builtin::create(i, err);
    if (err) *err = "les applications autonomes ne se chargent pas comme plug-in";
    return nullptr;
}

}  // namespace sq::plug

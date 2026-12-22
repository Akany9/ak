// Sons haute définition inclus dans l'exécutable (voir hdsounds.hpp).
#include "hdsounds.hpp"

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>

#include "../third_party/json.hpp"
#include "../third_party/sq_core/src/sqbank_loader.hpp"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace fs = std::filesystem;

namespace sq::hd {
namespace {

struct State {
    bool scanned = false, ok = false;
    fs::path file;
    std::vector<Entry> list;
    std::string credits;
    std::map<std::string, std::shared_ptr<const audio::bank::MappedSoundBank>> open;
    std::map<std::string, bool> failed;
};

State& st() {
    static State s;
    return s;
}

fs::path selfPath() {
    if (const char* e = std::getenv("SQ_HDSOUNDS"); e && *e) return fs::path(std::u8string(reinterpret_cast<const char8_t*>(e)));
#ifdef _WIN32
    std::wstring buf(32768, L'\0');
    DWORD n = GetModuleFileNameW(nullptr, buf.data(), DWORD(buf.size()));
    buf.resize(n);
    return fs::path(buf);
#else
    std::error_code ec;
    return fs::read_symlink("/proc/self/exe", ec);
#endif
}

uint64_t rd64(const unsigned char* p) {
    uint64_t v = 0;
    for (int i = 7; i >= 0; --i) v = (v << 8) | p[i];
    return v;
}

void scan() {
    State& s = st();
    if (s.scanned) return;
    s.scanned = true;
    s.file = selfPath();
    if (s.file.empty()) return;
    std::ifstream f(s.file, std::ios::binary);
    if (!f) return;
    f.seekg(0, std::ios::end);
    const uint64_t size = uint64_t(f.tellg());
    if (size < 32) return;
    unsigned char foot[32];
    f.seekg(std::streamoff(size - 32));
    if (!f.read(reinterpret_cast<char*>(foot), 32)) return;
    if (std::memcmp(foot, "SQHDPAK1", 8) != 0) return;
    const uint64_t io = rd64(foot + 8), is = rd64(foot + 16);
    if (io > size - 32 || is > size - 32 - io || is > (64u << 20)) return;
    std::string idx(size_t(is), '\0');
    f.seekg(std::streamoff(io));
    if (!f.read(idx.data(), std::streamsize(is))) return;
    try {
        auto j = nlohmann::json::parse(idx);
        for (auto& b : j.at("banks")) {
            Entry e;
            e.id = b.at("id").get<std::string>();
            e.name = b.value("name", e.id);
            e.src = b.value("src", "");
            e.off = b.at("off").get<unsigned long long>();
            e.size = b.at("size").get<unsigned long long>();
            if (e.off > io || e.size > io - e.off) continue;   // banque hors de la zone des données
            s.list.push_back(std::move(e));
        }
        s.credits = j.value("credits", "");
        s.ok = !s.list.empty();
    } catch (...) {
        s.list.clear();
    }
}

}  // namespace

bool available() {
    scan();
    return st().ok;
}

const std::vector<Entry>& entries() {
    scan();
    return st().list;
}

const std::string& credits() {
    scan();
    return st().credits;
}

bool has(const std::string& instId) {
    scan();
    for (auto& e : st().list)
        if (e.id == instId) return true;
    return false;
}

std::shared_ptr<const audio::bank::MappedSoundBank> bank(const std::string& instId) {
    scan();
    State& s = st();
    if (!s.ok || instId.empty()) return nullptr;
    if (auto it = s.open.find(instId); it != s.open.end()) return it->second;
    if (s.failed.count(instId)) return nullptr;
    for (auto& e : s.list) {
        if (e.id != instId) continue;
        try {
            auto b = std::make_shared<const audio::bank::MappedSoundBank>(s.file, e.off, e.size);
            s.open[instId] = b;
            return b;
        } catch (const std::exception& ex) {
            std::fprintf(stderr, "sons HD : %s : %s\n", instId.c_str(), ex.what());
            s.failed[instId] = true;
            return nullptr;
        }
    }
    return nullptr;
}

namespace {
std::atomic<bool> gReady{false};
std::vector<std::pair<std::string, std::shared_ptr<const audio::bank::MappedSoundBank>>> gTable;   // figée après init()
const char* alias(const std::string& id) {
    if (id == "kit-jazz") return "kit-acoustic";
    return nullptr;
}
}  // namespace

void init() {
    if (gReady.load()) return;
    for (auto& e : entries())
        if (auto b = bank(e.id)) gTable.emplace_back(e.id, b);
    for (const char* a : {"kit-jazz"})
        if (auto b = bank(alias(a))) gTable.emplace_back(a, b);
    gReady.store(true);
}

const std::shared_ptr<const audio::bank::MappedSoundBank>& find(const std::string& instId) {
    static const std::shared_ptr<const audio::bank::MappedSoundBank> none;
    if (!gReady.load(std::memory_order_acquire)) return none;
    for (auto& [id, b] : gTable)
        if (id == instId) return b;
    return none;
}

}  // namespace sq::hd

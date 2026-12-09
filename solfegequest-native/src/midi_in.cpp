#include "midi_in.hpp"

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <mmsystem.h>
#else
#include <algorithm>
#include <dirent.h>
#include <fcntl.h>
#include <fstream>
#include <poll.h>
#include <unistd.h>
#endif

namespace audio::driver {

#ifdef _WIN32
// ============================================================================ Windows : winmm
std::vector<std::string> MidiInPort::listPorts() {
    std::vector<std::string> out;
    UINT n = midiInGetNumDevs();
    for (UINT i = 0; i < n; ++i) {
        MIDIINCAPSA caps{};
        if (midiInGetDevCapsA(i, &caps, sizeof caps) == MMSYSERR_NOERROR) out.emplace_back(caps.szPname);
        else out.emplace_back("Entrée MIDI " + std::to_string(i + 1));
    }
    return out;
}

// Rappel du pilote (fil système) : uniquement des écritures atomiques dans la file SPSC.
void __stdcall MidiInPort::callback(void*, unsigned int msg, uintptr_t inst, uintptr_t p1, uintptr_t) {
    if (msg != MIM_DATA) return;
    auto* self = reinterpret_cast<MidiInPort*>(inst);
    uint8_t st = uint8_t(p1 & 0xFF);
    if (!acceptedStatus(st)) return;
    if (MidiInRing* r = self->sink_.load(std::memory_order_acquire)) {
        r->push(uint32_t(p1 & 0xFFFFFF));
        self->received_.fetch_add(1, std::memory_order_relaxed);
    }
}

bool MidiInPort::openPort(unsigned int index, MidiInRing* sink) {
    close();
    auto names = listPorts();
    if (index >= names.size()) { error_ = "entrée inexistante"; return false; }
    sink_ = sink;
    HMIDIIN h = nullptr;
    MMRESULT r = midiInOpen(&h, index, reinterpret_cast<DWORD_PTR>(&MidiInPort::callback), reinterpret_cast<DWORD_PTR>(this), CALLBACK_FUNCTION);
    if (r != MMSYSERR_NOERROR) {
        char buf[256] = {};
        midiInGetErrorTextA(r, buf, sizeof buf);
        error_ = buf;
        sink_ = nullptr;
        return false;
    }
    handle_ = h;
    midiInStart(h);
    index_ = int(index);
    name_ = names[index];
    error_.clear();
    open_ = true;
    return true;
}

void MidiInPort::close() {
    if (handle_) {
        HMIDIIN h = static_cast<HMIDIIN>(handle_);
        midiInStop(h);
        midiInReset(h);
        midiInClose(h);
    }
    handle_ = nullptr;
    sink_ = nullptr;
    open_ = false;
    index_ = -1;
    name_.clear();
}

#elif defined(__APPLE__)
// ============================================================================ macOS : CoreMIDI non lié
std::vector<std::string> MidiInPort::listPorts() { return {}; }
bool MidiInPort::openPort(unsigned int, MidiInRing*) { error_ = "entrée MIDI non disponible sur cette plateforme"; return false; }
void MidiInPort::close() { open_ = false; }
void MidiInPort::readLoop() {}

#else
// ============================================================================ Linux : ALSA rawmidi
static std::string cardName(int card) {
    std::ifstream f("/proc/asound/card" + std::to_string(card) + "/id");
    std::string id;
    std::getline(f, id);
    return id.empty() ? "Carte " + std::to_string(card) : id;
}

std::vector<std::string> MidiInPort::listPorts() {
    std::vector<std::pair<std::pair<int, int>, std::string>> found;
    if (DIR* d = opendir("/dev/snd")) {
        while (dirent* e = readdir(d)) {
            int card = 0, dev = 0;
            if (std::sscanf(e->d_name, "midiC%dD%d", &card, &dev) == 2) found.push_back({{card, dev}, std::string("/dev/snd/") + e->d_name});
        }
        closedir(d);
    }
    std::sort(found.begin(), found.end());
    if (const char* extra = std::getenv("SQ_MIDI_IN_DEVICE"); extra && *extra) found.push_back({{99, 0}, extra});
    std::vector<std::string> out;
    paths_.clear();
    for (auto& [cd, path] : found) {
        out.push_back(cd.first == 99 ? "Périphérique " + path : cardName(cd.first) + " (" + std::to_string(cd.first) + ":" + std::to_string(cd.second) + ")");
        paths_.push_back(path);
    }
    return out;
}

bool MidiInPort::openPort(unsigned int index, MidiInRing* sink) {
    close();
    auto names = listPorts();
    if (index >= paths_.size()) { error_ = "entrée inexistante"; return false; }
    int fd = ::open(paths_[index].c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) { error_ = std::string("ouverture impossible : ") + std::strerror(errno); return false; }
    fd_ = fd;
    sink_ = sink;
    index_ = int(index);
    name_ = names[index];
    error_.clear();
    run_ = true;
    open_ = true;
    th_ = std::thread([this] { readLoop(); });
    return true;
}

// Fil de lecture : poll() avec délai (pour pouvoir s'arrêter), analyse sans allocation, file SPSC.
void MidiInPort::readLoop() {
    Parser ps;
    uint8_t buf[256];
    while (run_.load()) {
        pollfd p{fd_, POLLIN, 0};
        int r = ::poll(&p, 1, 50);
        if (r <= 0) continue;
        ssize_t n = ::read(fd_, buf, sizeof buf);
        if (n <= 0) {
            if (n == 0 || (errno != EAGAIN && errno != EINTR)) {   // FIFO fermé par l'écrivain : on attend la suite
                struct timespec ts{0, 20'000'000};
                nanosleep(&ts, nullptr);
            }
            continue;
        }
        for (ssize_t i = 0; i < n; ++i)
            ps.feed(buf[i], [&](uint8_t st, uint8_t a, uint8_t b) {
                if (!acceptedStatus(st)) return;
                if (MidiInRing* q = sink_.load(std::memory_order_acquire)) {
                    q->push(packMidi(st, a, b));
                    received_.fetch_add(1, std::memory_order_relaxed);
                }
            });
    }
}

void MidiInPort::close() {
    run_ = false;
    if (th_.joinable()) th_.join();
    if (fd_ >= 0) ::close(fd_);
    fd_ = -1;
    sink_ = nullptr;
    open_ = false;
    index_ = -1;
    name_.clear();
}
#endif

}  // namespace audio::driver

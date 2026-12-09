#include "midi_out.hpp"

#include <algorithm>
#include <cstdio>
#include <cerrno>
#include <cstdlib>
#include <cstring>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <mmsystem.h>
#else
#include <dirent.h>
#include <fcntl.h>
#include <unistd.h>

#include <fstream>
#endif

namespace sq {

MidiOutState& midiOut() {
    static MidiOutState s;
    return s;
}

bool MidiOutPort::isOpen() const {
    std::lock_guard<std::mutex> lk(mu_);
#ifdef _WIN32
    return handle_ != nullptr;
#else
    return fd_ >= 0;
#endif
}

#ifdef _WIN32
// ============================================================================ Windows : winmm
std::vector<std::string> MidiOutPort::listPorts() {
    std::vector<std::string> out;
    UINT n = midiOutGetNumDevs();
    for (UINT i = 0; i < n; ++i) {
        MIDIOUTCAPSA caps{};
        if (midiOutGetDevCapsA(i, &caps, sizeof caps) == MMSYSERR_NOERROR) out.emplace_back(caps.szPname);
        else out.emplace_back("Port MIDI " + std::to_string(i + 1));
    }
    return out;
}

bool MidiOutPort::openPort(unsigned int index) {
    close();
    auto names = listPorts();
    std::lock_guard<std::mutex> lk(mu_);
    if (index >= names.size()) { error_ = "port inexistant"; return false; }
    HMIDIOUT h = nullptr;
    MMRESULT r = midiOutOpen(&h, index, 0, 0, CALLBACK_NULL);
    if (r != MMSYSERR_NOERROR) {
        char buf[256] = {};
        midiOutGetErrorTextA(r, buf, sizeof buf);
        error_ = buf;
        return false;
    }
    handle_ = h;
    index_ = int(index);
    name_ = names[index];
    error_.clear();
    return true;
}

void MidiOutPort::close() {
    if (isOpen())
        for (uint8_t c = 0; c < 16; ++c) sendAllNotesOff(c);
    std::lock_guard<std::mutex> lk(mu_);
    if (handle_) {
        midiOutReset(static_cast<HMIDIOUT>(handle_));
        midiOutClose(static_cast<HMIDIOUT>(handle_));
    }
    handle_ = nullptr;
    index_ = -1;
    name_.clear();
}

void MidiOutPort::writeLocked(const uint8_t* b, size_t n) {
    if (!handle_ || n == 0) return;
    DWORD msg = b[0] | (n > 1 ? DWORD(b[1]) << 8 : 0) | (n > 2 ? DWORD(b[2]) << 16 : 0);
    midiOutShortMsg(static_cast<HMIDIOUT>(handle_), msg);
}

#else
// ============================================================================ Linux : ALSA rawmidi (fichiers de périphérique)
static std::string cardName(int card) {
    std::ifstream f("/proc/asound/card" + std::to_string(card) + "/id");
    std::string id;
    std::getline(f, id);
    std::ifstream c("/proc/asound/cards");
    std::string line, want = std::to_string(card) + " [";
    while (std::getline(c, line)) {   // «  1 [VirMIDI        ]: VirMIDI - Virtual MIDI Card 1 »
        size_t p = line.find_first_not_of(' ');
        if (p != std::string::npos && line.compare(p, want.size(), want) == 0) {
            size_t d = line.find(" - ");
            if (d != std::string::npos) return line.substr(d + 3);
        }
    }
    return id.empty() ? "Carte " + std::to_string(card) : id;
}

std::vector<std::string> MidiOutPort::listPorts() {
    std::vector<std::string> out;
    std::vector<std::pair<std::pair<int, int>, std::string>> found;
    if (DIR* d = opendir("/dev/snd")) {
        while (dirent* e = readdir(d)) {
            int card = 0, dev = 0;
            if (std::sscanf(e->d_name, "midiC%dD%d", &card, &dev) == 2) found.push_back({{card, dev}, std::string("/dev/snd/") + e->d_name});
        }
        closedir(d);
    }
    std::sort(found.begin(), found.end());
    // périphérique supplémentaire (fichier, FIFO, port de test) : SQ_MIDI_DEVICE=/chemin
    if (const char* extra = std::getenv("SQ_MIDI_DEVICE"); extra && *extra) found.push_back({{99, 0}, extra});
    std::lock_guard<std::mutex> lk(mu_);
    paths_.clear();
    for (auto& [cd, path] : found) {
        out.push_back(cd.first == 99 ? "Périphérique " + path : cardName(cd.first) + " (" + std::to_string(cd.first) + ":" + std::to_string(cd.second) + ")");
        paths_.push_back(path);
    }
    return out;
}

bool MidiOutPort::openPort(unsigned int index) {
    close();
    auto names = listPorts();
    std::lock_guard<std::mutex> lk(mu_);
    if (index >= paths_.size()) { error_ = "port inexistant"; return false; }
    int fd = ::open(paths_[index].c_str(), O_WRONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) { error_ = std::string("ouverture impossible : ") + std::strerror(errno); return false; }
    fd_ = fd;
    index_ = int(index);
    name_ = names[index];
    error_.clear();
    return true;
}

void MidiOutPort::close() {
    if (isOpen())
        for (uint8_t c = 0; c < 16; ++c) sendAllNotesOff(c);
    std::lock_guard<std::mutex> lk(mu_);
    if (fd_ >= 0) ::close(fd_);
    fd_ = -1;
    index_ = -1;
    name_.clear();
}

void MidiOutPort::writeLocked(const uint8_t* b, size_t n) {
    if (fd_ < 0 || n == 0) return;
    ssize_t w = ::write(fd_, b, n);
    if (w < 0 && errno != EAGAIN) error_ = std::strerror(errno);
}
#endif

// ============================================================================ messages
void MidiOutPort::sendShort(uint8_t status, uint8_t d1, uint8_t d2) {
    uint8_t b[3] = {status, uint8_t(d1 & 0x7F), uint8_t(d2 & 0x7F)};
    size_t n = (status & 0xF0) == 0xC0 || (status & 0xF0) == 0xD0 ? 2 : 3;
    std::lock_guard<std::mutex> lk(mu_);
    writeLocked(b, n);
}
void MidiOutPort::sendNoteOn(uint8_t channel, uint8_t note, uint8_t velocity) {
    sendShort(uint8_t(0x90 | (channel & 15)), note, std::max<uint8_t>(1, velocity & 0x7F));
}
void MidiOutPort::sendNoteOff(uint8_t channel, uint8_t note) { sendShort(uint8_t(0x80 | (channel & 15)), note, 0); }
void MidiOutPort::sendAllNotesOff(uint8_t channel) { sendShort(uint8_t(0xB0 | (channel & 15)), 123, 0); }
void MidiOutPort::sendControlChange(uint8_t channel, uint8_t cc, uint8_t value) { sendShort(uint8_t(0xB0 | (channel & 15)), cc, value); }
void MidiOutPort::sendProgramChange(uint8_t channel, uint8_t program) { sendShort(uint8_t(0xC0 | (channel & 15)), program, 0); }

}  // namespace sq

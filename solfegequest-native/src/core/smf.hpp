// Fichiers MIDI standard (SMF) : écriture (format 0) et lecture (formats 0 et 1), sans dépendance.
// Lecture : statut courant (running status), tempo variable (carte des tempos → temps en secondes et en noires),
// chiffrage, armure, changements de programme, canal 10 = batterie.
#pragma once
#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <vector>

namespace audio::smf {

// ======================================================================== écriture
class Writer {
public:
    explicit Writer(uint16_t tpq = 480) : tpq_(tpq) {}
    void tempo(uint32_t tick, double bpm) {
        uint32_t us = uint32_t(60000000.0 / bpm);
        meta(tick, 0x51, {uint8_t(us >> 16), uint8_t(us >> 8), uint8_t(us)});
    }
    void timeSig(uint32_t tick, int num, int den) {
        int d = 0;
        while ((1 << d) < den) ++d;
        meta(tick, 0x58, {uint8_t(num), uint8_t(d), 24, 8});
    }
    void name(uint32_t tick, const std::string& n) { meta(tick, 0x03, std::vector<uint8_t>(n.begin(), n.end())); }
    void noteOn(uint32_t tick, int ch, int note, int vel) { ev(tick, {uint8_t(0x90 | (ch & 15)), uint8_t(note & 127), uint8_t(vel & 127)}); }
    void noteOff(uint32_t tick, int ch, int note) { ev(tick, {uint8_t(0x80 | (ch & 15)), uint8_t(note & 127), 0}); }
    void program(uint32_t tick, int ch, int prog) { ev(tick, {uint8_t(0xC0 | (ch & 15)), uint8_t(prog & 127)}); }

    // Format 0, une piste ; écriture atomique (.tmp puis renommage). Renvoie "" ou un message d'erreur.
    std::string save(const std::filesystem::path& path) {
        std::stable_sort(evs_.begin(), evs_.end(), [](const E& a, const E& b) { return a.tick < b.tick || (a.tick == b.tick && a.order < b.order); });
        std::vector<uint8_t> trk;
        uint32_t last = 0;
        for (auto& e : evs_) {
            vlq(trk, e.tick - last);
            last = e.tick;
            trk.insert(trk.end(), e.bytes.begin(), e.bytes.end());
        }
        vlq(trk, 0);
        trk.insert(trk.end(), {0xFF, 0x2F, 0x00});   // fin de piste
        std::vector<uint8_t> f = {'M', 'T', 'h', 'd', 0, 0, 0, 6, 0, 0, 0, 1, uint8_t(tpq_ >> 8), uint8_t(tpq_)};
        f.insert(f.end(), {'M', 'T', 'r', 'k'});
        be32(f, uint32_t(trk.size()));
        f.insert(f.end(), trk.begin(), trk.end());
        std::filesystem::path tmp = path;
        tmp += ".tmp";
        {
            std::ofstream o(tmp, std::ios::binary | std::ios::trunc);
            if (!o) return "écriture impossible : " + tmp.string();
            o.write(reinterpret_cast<const char*>(f.data()), std::streamsize(f.size()));
            if (!o) return "écriture impossible : " + tmp.string();
        }
        std::error_code ec;
        std::filesystem::rename(tmp, path, ec);
        if (ec) {
            std::filesystem::remove(path, ec);
            ec.clear();
            std::filesystem::rename(tmp, path, ec);
            if (ec) return "renommage impossible : " + ec.message();
        }
        return {};
    }
    uint16_t tpq() const { return tpq_; }

private:
    struct E { uint32_t tick; int order; std::vector<uint8_t> bytes; };
    std::vector<E> evs_;
    uint16_t tpq_;
    int n_ = 0;
    void ev(uint32_t t, std::vector<uint8_t> b) {
        // à tick égal : métadonnées, puis relâchements, puis attaques
        int pri = b[0] == 0xFF ? 0 : (b[0] & 0xF0) == 0x80 ? 1 : 2;
        evs_.push_back({t, pri * 1000000 + n_++, std::move(b)});
    }
    void meta(uint32_t t, uint8_t type, std::vector<uint8_t> data) {
        std::vector<uint8_t> b = {0xFF, type};
        vlq(b, uint32_t(data.size()));
        b.insert(b.end(), data.begin(), data.end());
        ev(t, std::move(b));
    }
    static void vlq(std::vector<uint8_t>& o, uint32_t v) {
        uint8_t buf[5];
        int n = 0;
        buf[n++] = uint8_t(v & 0x7F);
        while (v >>= 7) buf[n++] = uint8_t(0x80 | (v & 0x7F));
        while (n) o.push_back(buf[--n]);
    }
    static void be32(std::vector<uint8_t>& o, uint32_t v) { o.insert(o.end(), {uint8_t(v >> 24), uint8_t(v >> 16), uint8_t(v >> 8), uint8_t(v)}); }
};

// ======================================================================== lecture
struct Note {
    double beat = 0, beats = 0;   // en noires (d'après la résolution du fichier)
    double sec = 0, secs = 0;     // en secondes (d'après la carte des tempos)
    int key = 60, vel = 90, channel = 0;
};
struct Track {
    std::string name;
    int program = -1;             // programme General MIDI (-1 : aucun)
    std::vector<Note> notes;
    std::map<int, int> channels;  // canal → nombre de notes
    bool drums() const { auto it = channels.find(9); return it != channels.end() && it->second * 2 >= int(notes.size()); }
};
struct File {
    int format = 0, tpq = 480;
    double bpm = 120;              // premier tempo
    int tsNum = 4, tsDen = 4;
    int keySharps = 0;             // armure (−7…7)
    bool keyMinor = false;
    std::vector<std::pair<double, double>> tempos;   // (noire, bpm)
    std::vector<Track> tracks;
    std::string error;
};

inline File read(const std::vector<uint8_t>& d) {
    File F;
    size_t p = 0;
    auto u32 = [&](size_t at) { return at + 4 <= d.size() ? (uint32_t(d[at]) << 24 | uint32_t(d[at + 1]) << 16 | uint32_t(d[at + 2]) << 8 | d[at + 3]) : 0u; };
    auto u16 = [&](size_t at) { return at + 2 <= d.size() ? uint16_t(d[at] << 8 | d[at + 1]) : uint16_t(0); };
    // en-tête RIFF « RMID » éventuel
    if (d.size() > 20 && std::equal(d.begin(), d.begin() + 4, "RIFF") && std::equal(d.begin() + 8, d.begin() + 12, "RMID")) p = 20;
    if (d.size() < p + 14 || !std::equal(d.begin() + std::ptrdiff_t(p), d.begin() + std::ptrdiff_t(p + 4), "MThd")) { F.error = "pas un fichier MIDI (MThd absent)"; return F; }
    uint32_t hl = u32(p + 4);
    F.format = u16(p + 8);
    int ntr = u16(p + 10);
    int div = u16(p + 12);
    if (div & 0x8000) { F.error = "résolution SMPTE non gérée"; return F; }
    F.tpq = div ? div : 480;
    p += 8 + hl;
    struct Raw { uint32_t tick; int kind; int ch; int a, b; int track; };  // kind : 0 off, 1 on, 2 tempo (a = µs), 3 ts, 4 key, 5 prog
    std::vector<Raw> all;
    std::vector<std::string> names(size_t(std::max(0, ntr)));
    for (int t = 0; t < ntr && p + 8 <= d.size(); ++t) {
        if (!std::equal(d.begin() + std::ptrdiff_t(p), d.begin() + std::ptrdiff_t(p + 4), "MTrk")) { p += 8 + u32(p + 4); --t; continue; }
        size_t len = u32(p + 4), q = p + 8, end = std::min(d.size(), q + len);
        uint32_t tick = 0;
        uint8_t status = 0;
        while (q < end) {
            uint32_t dt = 0;
            for (int i = 0; i < 4 && q < end; ++i) { uint8_t c = d[q++]; dt = (dt << 7) | (c & 0x7F); if (!(c & 0x80)) break; }
            tick += dt;
            if (q >= end) break;
            uint8_t c = d[q];
            if (c & 0x80) { status = c; ++q; }
            if (status == 0xFF) {
                if (q >= end) break;
                uint8_t type = d[q++];
                uint32_t l = 0;
                for (int i = 0; i < 4 && q < end; ++i) { uint8_t x = d[q++]; l = (l << 7) | (x & 0x7F); if (!(x & 0x80)) break; }
                if (q + l > end) break;
                if (type == 0x51 && l == 3) all.push_back({tick, 2, 0, int(d[q] << 16 | d[q + 1] << 8 | d[q + 2]), 0, t});
                else if (type == 0x58 && l >= 2) all.push_back({tick, 3, 0, d[q], 1 << d[q + 1], t});
                else if (type == 0x59 && l >= 2) all.push_back({tick, 4, 0, int(int8_t(d[q])), d[q + 1], t});
                else if ((type == 0x03 || type == 0x04) && names[size_t(t)].empty()) names[size_t(t)] = std::string(d.begin() + std::ptrdiff_t(q), d.begin() + std::ptrdiff_t(q + l));
                q += l;
                status = 0;   // les métadonnées annulent le statut courant
                continue;
            }
            if (status == 0xF0 || status == 0xF7) {
                uint32_t l = 0;
                for (int i = 0; i < 4 && q < end; ++i) { uint8_t x = d[q++]; l = (l << 7) | (x & 0x7F); if (!(x & 0x80)) break; }
                q += l;
                status = 0;
                continue;
            }
            int hi = status & 0xF0, ch = status & 0x0F;
            int n = (hi == 0xC0 || hi == 0xD0) ? 1 : 2;
            if (!status || q + size_t(n) > end) break;
            int a = d[q], b = n > 1 ? d[q + 1] : 0;
            q += size_t(n);
            if (hi == 0x90 && b > 0) all.push_back({tick, 1, ch, a, b, t});
            else if (hi == 0x80 || (hi == 0x90 && b == 0)) all.push_back({tick, 0, ch, a, 0, t});
            else if (hi == 0xC0) all.push_back({tick, 5, ch, a, 0, t});
        }
        p = end;
    }
    std::stable_sort(all.begin(), all.end(), [](const Raw& x, const Raw& y) { return x.tick < y.tick; });
    // carte des tempos : tick → secondes
    std::vector<std::pair<uint32_t, double>> tmap = {{0, 500000.0}};
    bool tsSet = false, keySet = false;
    for (auto& r : all) {
        if (r.kind == 2) {
            if (r.tick == tmap.back().first) tmap.back().second = r.a;
            else tmap.push_back({r.tick, double(r.a)});
        }
        if (r.kind == 3 && !tsSet) { F.tsNum = r.a; F.tsDen = r.b; tsSet = true; }
        if (r.kind == 4 && !keySet) { F.keySharps = std::clamp(r.a, -7, 7); F.keyMinor = r.b != 0; keySet = true; }
    }
    F.bpm = 60000000.0 / tmap.front().second;
    for (auto& [tk, us] : tmap) F.tempos.push_back({double(tk) / F.tpq, 60000000.0 / us});
    auto secOf = [&](uint32_t tick) {
        double s = 0;
        for (size_t i = 0; i < tmap.size(); ++i) {
            uint32_t a = tmap[i].first, b = i + 1 < tmap.size() ? tmap[i + 1].first : UINT32_MAX;
            if (tick <= a) break;
            uint32_t e = std::min(tick, b);
            s += double(e - a) / F.tpq * tmap[i].second * 1e-6;
        }
        return s;
    };
    // appariement attaque / relâchement par (piste, canal, note) — premier entré, premier sorti
    std::map<std::tuple<int, int, int>, std::vector<std::pair<uint32_t, int>>> open;
    std::map<std::pair<int, int>, size_t> trackOf;   // (piste, canal) → piste produite
    std::map<std::pair<int, int>, int> prog;
    auto out = [&](int t, int ch) -> Track& {
        auto key = F.format == 0 ? std::make_pair(0, ch) : std::make_pair(t, F.format == 1 ? -1 : ch);
        auto it = trackOf.find(key);
        if (it != trackOf.end()) return F.tracks[it->second];
        F.tracks.push_back({});
        Track& T = F.tracks.back();
        T.name = F.format == 0 ? (ch == 9 ? "Batterie" : "Canal " + std::to_string(ch + 1)) : names[size_t(t)];
        trackOf[key] = F.tracks.size() - 1;
        return F.tracks.back();
    };
    for (auto& r : all) {
        if (r.kind == 5) prog[{r.track, r.ch}] = r.a;
        if (r.kind == 1) open[{r.track, r.ch, r.a}].push_back({r.tick, r.b});
        if (r.kind == 0) {
            auto& v = open[{r.track, r.ch, r.a}];
            if (v.empty()) continue;
            auto [t0, vel] = v.front();
            v.erase(v.begin());
            Track& T = out(r.track, r.ch);
            Note n;
            n.beat = double(t0) / F.tpq;
            n.beats = std::max(1.0 / 64, double(r.tick - t0) / F.tpq);
            n.sec = secOf(t0);
            n.secs = secOf(r.tick) - n.sec;
            n.key = r.a;
            n.vel = vel;
            n.channel = r.ch;
            T.notes.push_back(n);
            T.channels[r.ch]++;
            auto pg = prog.find({r.track, r.ch});
            if (pg != prog.end() && T.program < 0) T.program = pg->second;
        }
    }
    // notes jamais relâchées : une noire
    for (auto& [k, v] : open)
        for (auto& [t0, vel] : v) {
            Track& T = out(std::get<0>(k), std::get<1>(k));
            T.notes.push_back({double(t0) / F.tpq, 1.0, secOf(t0), 0.5, std::get<2>(k), vel, std::get<1>(k)});
            T.channels[std::get<1>(k)]++;
        }
    F.tracks.erase(std::remove_if(F.tracks.begin(), F.tracks.end(), [](const Track& t) { return t.notes.empty(); }), F.tracks.end());
    for (auto& T : F.tracks) std::sort(T.notes.begin(), T.notes.end(), [](const Note& a, const Note& b) { return a.beat < b.beat || (a.beat == b.beat && a.key < b.key); });
    if (F.tracks.empty()) F.error = "aucune note dans ce fichier MIDI";
    return F;
}

inline File readFile(const std::filesystem::path& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) { File F; F.error = "ouverture impossible"; return F; }
    std::vector<uint8_t> d((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    return read(d);
}

}  // namespace audio::smf

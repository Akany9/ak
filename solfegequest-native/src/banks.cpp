// Banques .sqbank (voir banks.hpp). Le format et le décodage viennent du noyau « solfege_quest_core » :
// en-tête v2 de 128 octets, zones de 64 octets, réserve de préchargement (4096 trames PCM 16 bits par zone),
// puis trames de 512 emplacements compressées en DPCM + Rice, auto-délimitées.
#include "banks.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <regex>
#include <set>

#include "../third_party/sq_core/src/dpcm_rice_codec.hpp"
#include "../third_party/sq_core/src/ncw_decoder.hpp"
#include "../third_party/sq_core/src/sqbank_loader.hpp"
#include "catalog.hpp"
#include "util.hpp"

namespace fs = std::filesystem;

namespace sq::banks {

using audio::bank::BankHeader;
using audio::bank::SampleZone;
using audio::bank::PRELOAD_SAMPLES;
using audio::codec::FRAME_SLOTS;

static fs::path u8path(const std::string& s) {
#ifdef _WIN32
    return fs::path(std::u8string(s.begin(), s.end()));
#else
    return fs::path(s);
#endif
}
static std::string u8str(const fs::path& p) {
#ifdef _WIN32
    auto u = p.u8string();
    return std::string(u.begin(), u.end());
#else
    return p.string();
#endif
}

std::string dir() { return joinPath(dataDir(), "banks"); }

// ------------------------------------------------------------------ noms de fichiers
bool parseName(const std::string& fileName, int* midi, int* velLayer) {
    std::string base = u8str(u8path(fileName).stem());
    std::string low = base;
    for (auto& c : low) c = char(std::tolower(static_cast<unsigned char>(c)));
    *velLayer = -1;
    // couche de vélocité : v1…v9, vel1…, ou nuance (pp, p, mp, mf, f, ff)
    static const std::regex reV("(?:^|[^a-z])(?:v|vel|velocity|layer|l)[ _-]?(\\d{1,3})(?:$|[^0-9])");
    static const std::regex reDyn("(?:^|[^a-z])(ppp|pp|p|mp|mf|f|ff|fff)(?:$|[^a-z#0-9])");
    std::smatch m;
    if (std::regex_search(low, m, reV)) *velLayer = std::stoi(m[1]);
    else if (std::regex_search(low, m, reDyn)) {
        static const std::map<std::string, int> d = {{"ppp", 0}, {"pp", 1}, {"p", 2}, {"mp", 3}, {"mf", 4}, {"f", 5}, {"ff", 6}, {"fff", 7}};
        *velLayer = d.at(m[1]);
    }
    // note en notation française (Do3, Ré#4, Solb2…), puis anglo-saxonne (C3, F#4, Bb2), puis numéro MIDI
    static const std::regex reFr("(?:^|[^a-z])(do|re|ré|mi|fa|sol|la|si)(#|b|♯|♭)?(-?\\d)(?:$|[^0-9])");
    static const std::regex reEn("(?:^|[^a-z])([a-g])(#|b|♯|♭)?(-?\\d)(?:$|[^0-9])");
    static const std::regex reNum("(?:^|[^0-9a-z])(\\d{2,3})(?:$|[^0-9])");
    auto accOf = [](const std::string& a) { return a == "#" || a == "♯" ? 1 : a == "b" || a == "♭" ? -1 : 0; };
    if (std::regex_search(low, m, reFr)) {
        static const std::map<std::string, int> pc = {{"do", 0}, {"re", 2}, {"ré", 2}, {"mi", 4}, {"fa", 5}, {"sol", 7}, {"la", 9}, {"si", 11}};
        *midi = 12 * (std::stoi(m[3]) + 1) + pc.at(m[1]) + accOf(m[2]);
        return *midi >= 0 && *midi < 128;
    }
    // la notation anglo-saxonne ne doit pas confondre « v1 » ou une nuance avec une note : on retire ces jetons
    std::string scan = std::regex_replace(low, reV, " ");
    if (std::regex_search(scan, m, reEn)) {
        static const int pcs[7] = {9, 11, 0, 2, 4, 5, 7};  // a b c d e f g
        *midi = 12 * (std::stoi(m[3]) + 1) + pcs[m[1].str()[0] - 'a'] + accOf(m[2]);
        return *midi >= 0 && *midi < 128;
    }
    if (std::regex_search(scan, m, reNum)) {
        int v = std::stoi(m[1]);
        if (v >= 12 && v <= 120) { *midi = v; return true; }
    }
    return false;
}

// ------------------------------------------------------------------ fabrication
namespace {
struct Prepared {
    std::vector<int16_t> pcm;  // entrelacé, à la fréquence de la banque
    int channels = 1;
    int root = 60, lo = 0, hi = 127, vlo = 0, vhi = 127;
};

std::vector<int16_t> resample(const std::vector<int16_t>& in, int ch, uint32_t from, uint32_t to) {
    if (from == to || from == 0) return in;
    size_t n = in.size() / size_t(ch);
    size_t m = size_t(double(n) * to / from);
    std::vector<int16_t> out(m * size_t(ch));
    double step = double(from) / to;
    for (size_t i = 0; i < m; ++i) {
        double p = i * step;
        size_t i0 = size_t(p), i1 = std::min(n - 1, i0 + 1);
        double f = p - double(i0);
        for (int c = 0; c < ch; ++c)
            out[i * size_t(ch) + size_t(c)] = int16_t(std::lround(in[i0 * size_t(ch) + size_t(c)] * (1 - f) + in[i1 * size_t(ch) + size_t(c)] * f));
    }
    return out;
}
}  // namespace

std::string build(const std::vector<SampleFile>& files, const std::string& outPath, std::string* report) {
    const uint32_t rate = 44100;
    std::vector<Prepared> zs;
    std::string rep;
    for (auto& f : files) {
        try {
            audio::import::AudioSampleBuffer b = audio::import::loadAudioFile(u8path(f.path));
            if (b.frameCount() == 0) continue;
            Prepared p;
            p.channels = b.channels == 2 ? 2 : 1;
            p.pcm = resample(b.interleaved, p.channels, b.sampleRate, rate);
            p.root = f.root;
            zs.push_back(std::move(p));
            // la couche de vélocité est rangée à part (index parallèle)
            zs.back().vlo = f.velLayer;
        } catch (const std::exception& e) {
            rep += u8str(u8path(f.path).filename()) + " : " + e.what() + "\n";
        }
    }
    if (zs.empty()) return "Aucun échantillon lisible (WAV PCM 16/24/32 bits ou NCW).";
    // couches de vélocité : réparties uniformément de 1 à 127
    std::set<int> layers;
    for (auto& z : zs) layers.insert(z.vlo);
    std::vector<int> L(layers.begin(), layers.end());
    for (auto& z : zs) {
        size_t k = size_t(std::find(L.begin(), L.end(), z.vlo) - L.begin());
        z.vlo = int(1 + 127 * k / L.size());
        z.vhi = int(127 * (k + 1) / L.size());
        if (k == 0) z.vlo = 0;
    }
    // étendue de chaque zone : jusqu'au milieu entre deux notes voisines de la même couche
    for (auto& z : zs) {
        int below = -1, above = 128;
        for (auto& o : zs) {
            if (o.vlo != z.vlo || &o == &z) continue;
            if (o.root < z.root) below = std::max(below, o.root);
            if (o.root > z.root) above = std::min(above, o.root);
        }
        z.lo = below < 0 ? 0 : (below + z.root) / 2 + 1;
        z.hi = above > 127 ? 127 : (z.root + above) / 2;
    }
    // sections du fichier
    std::vector<SampleZone> zones(zs.size());
    std::vector<uint32_t> frameTable;
    std::vector<int16_t> preload;
    std::vector<uint8_t> comp;
    for (size_t i = 0; i < zs.size(); ++i) {
        Prepared& p = zs[i];
        SampleZone& z = zones[i];
        size_t frames = p.pcm.size() / size_t(p.channels);
        z.instrumentId = 0;
        z.rootNote = uint8_t(std::clamp(p.root, 0, 127));
        z.lowNote = uint8_t(std::clamp(p.lo, 0, 127));
        z.highNote = uint8_t(std::clamp(p.hi, 0, 127));
        z.lowVel = uint8_t(std::clamp(p.vlo, 0, 127));
        z.highVel = uint8_t(std::clamp(p.vhi, 0, 127));
        z.channels = uint8_t(p.channels);
        z.loopMode = 0;
        z.totalFrames = uint32_t(frames);
        z.preloadSampleIndex = uint32_t(preload.size());
        size_t pre = std::min(frames, PRELOAD_SAMPLES) * size_t(p.channels);
        preload.insert(preload.end(), p.pcm.begin(), p.pcm.begin() + long(pre));
        // reste : trames de 512 emplacements (entrelacés en stéréo)
        z.firstFrameTableIdx = uint32_t(frameTable.size());
        z.compressedByteOffset = comp.size();
        size_t rest = p.pcm.size() - pre, nfr = (rest + FRAME_SLOTS - 1) / FRAME_SLOTS;
        for (size_t f = 0; f < nfr; ++f) {
            std::array<int16_t, FRAME_SLOTS> blk{};
            size_t a = pre + f * FRAME_SLOTS, n = std::min<size_t>(FRAME_SLOTS, p.pcm.size() - a);
            std::copy(p.pcm.begin() + long(a), p.pcm.begin() + long(a + n), blk.begin());
            frameTable.push_back(uint32_t(comp.size() - z.compressedByteOffset));
            audio::codec::encodeFrameSelfDelimited(blk, comp);
        }
        z.compressedFrameCount = uint32_t(nfr);
        z.compressedByteSize = comp.size() - z.compressedByteOffset;
        char line[160];
        std::snprintf(line, sizeof line, "zone %zu : note %d (%d–%d), vélocité %d–%d, %zu trames, %s\n", i, p.root, p.lo, p.hi, p.vlo, p.vhi, frames,
                      p.channels == 2 ? "stéréo" : "mono");
        rep += line;
    }
    BankHeader h{};
    h.magic = audio::bank::MAGIC_SQBK;
    h.version = audio::bank::FORMAT_VERSION;
    h.headerBytes = sizeof(BankHeader);
    h.sampleRate = rate;
    h.zoneCount = uint32_t(zones.size());
    h.frameTableCount = uint32_t(frameTable.size());
    h.zonesOffset = sizeof(BankHeader);
    h.frameTableOffset = h.zonesOffset + zones.size() * sizeof(SampleZone);
    h.preloadPoolOffset = h.frameTableOffset + frameTable.size() * 4;
    h.compressedDataOffset = h.preloadPoolOffset + preload.size() * 2;
    std::ofstream o(u8path(outPath), std::ios::binary);
    if (!o) return "Écriture impossible : " + outPath;
    o.write(reinterpret_cast<const char*>(&h), sizeof h);
    o.write(reinterpret_cast<const char*>(zones.data()), std::streamsize(zones.size() * sizeof(SampleZone)));
    o.write(reinterpret_cast<const char*>(frameTable.data()), std::streamsize(frameTable.size() * 4));
    o.write(reinterpret_cast<const char*>(preload.data()), std::streamsize(preload.size() * 2));
    o.write(reinterpret_cast<const char*>(comp.data()), std::streamsize(comp.size()));
    if (!o) return "Écriture impossible : " + outPath;
    if (report) *report = rep;
    return "";
}

// ------------------------------------------------------------------ registre
namespace {
std::mutex gMu;
std::map<std::string, std::shared_ptr<const audio::bank::MappedSoundBank>> gBanks;

std::string safeName(std::string n) {
    for (auto& c : n)
        if (c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|') c = '_';
    return n.empty() ? "banque" : n;
}
}  // namespace

std::vector<std::string> list() {
    std::vector<std::string> r;
    std::error_code ec;
    for (auto& e : fs::directory_iterator(u8path(dir()), ec))
        if (e.is_regular_file() && e.path().extension() == ".sqbank") r.push_back(u8str(e.path().stem()));
    std::sort(r.begin(), r.end());
    return r;
}

std::shared_ptr<const audio::bank::MappedSoundBank> get(const std::string& name) {
    std::lock_guard<std::mutex> l(gMu);
    auto it = gBanks.find(name);
    if (it != gBanks.end()) return it->second;
    std::shared_ptr<const audio::bank::MappedSoundBank> b;
    try {
        b = std::make_shared<audio::bank::MappedSoundBank>(u8path(joinPath(dir(), safeName(name) + ".sqbank")));
    } catch (...) {
        b = nullptr;
    }
    gBanks[name] = b;
    return b;
}

void registerInstruments() {
    auto& cat = catalog();
    for (auto& n : list()) {
        std::string id = "sqbank:" + n;
        if (cat.inst(id)) continue;
        Instrument in;
        in.id = id;
        in.name = n;
        in.cat = "Banques importées";
        cat.instruments.push_back(in);
        if (std::find(cat.categories.begin(), cat.categories.end(), in.cat) == cat.categories.end()) cat.categories.push_back(in.cat);
    }
}

std::string importFolder(const std::string& anyFile, std::string* err, std::string* report) {
    fs::path folder = u8path(anyFile).parent_path();
    std::vector<SampleFile> files;
    std::string skipped;
    std::error_code ec;
    for (auto& e : fs::directory_iterator(folder, ec)) {
        if (!e.is_regular_file()) continue;
        std::string ext = u8str(e.path().extension());
        for (auto& c : ext) c = char(std::tolower(static_cast<unsigned char>(c)));
        if (ext != ".wav" && ext != ".ncw") continue;
        SampleFile f;
        f.path = u8str(e.path());
        if (!parseName(u8str(e.path().filename()), &f.root, &f.velLayer)) {
            skipped += u8str(e.path().filename()) + " (note introuvable dans le nom)\n";
            continue;
        }
        files.push_back(f);
    }
    if (files.empty()) {
        *err = "Aucun échantillon WAV / NCW nommé avec sa note (ex. « Guitare_C3.wav », « Do3_v2.wav ») dans ce dossier.";
        return "";
    }
    std::string name = safeName(u8str(folder.filename()));
    makeDirs(dir());
    std::string rep;
    std::string e = build(files, joinPath(dir(), name + ".sqbank"), &rep);
    if (!e.empty()) { *err = e; return ""; }
    {
        std::lock_guard<std::mutex> l(gMu);
        gBanks.erase(name);  // rechargement si la banque existait
    }
    if (report) *report = rep + skipped;
    registerInstruments();
    return name;
}

std::string importBankFile(const std::string& path, std::string* err) {
    try {
        audio::bank::MappedSoundBank test(u8path(path));  // validation complète par le noyau
    } catch (const std::exception& e) {
        *err = e.what();
        return "";
    }
    std::string name = safeName(u8str(u8path(path).stem()));
    makeDirs(dir());
    std::error_code ec;
    fs::copy_file(u8path(path), u8path(joinPath(dir(), name + ".sqbank")), fs::copy_options::overwrite_existing, ec);
    if (ec) { *err = ec.message(); return ""; }
    {
        std::lock_guard<std::mutex> l(gMu);
        gBanks.erase(name);
    }
    registerInstruments();
    return name;
}

}  // namespace sq::banks

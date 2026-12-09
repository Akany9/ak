// Bibliothèque de boucles personnelles : boucles créées dans l'application (depuis une région ou à partir de
// rien) et boucles importées (MIDI, WAV, .sqloop). Stockage : <données>/loops/library.json ; l'audio des
// boucles WAV est rangé avec les prises (WAV mono 16 bits à 44,1 kHz) et lu au tempo du projet.
// Sans dépendance hors nlohmann::json ; testé par tests/user_loops.cpp.
#pragma once
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

#include "../../third_party/json.hpp"
#include "smf.hpp"

namespace sq::loops {

struct LNote { double t = 0, d = 1; int m = 60, v = 92; };

struct UserLoop {
    std::string id, name, cat = "Clavier", inst = "grand";
    std::string origin = "perso";   // "perso" (créée ici) ou "import"
    std::string kind = "notes";     // "notes" ou "audio"
    std::string wav;                // audio : nom du fichier dans le dossier des prises
    std::string source;             // import : nom du fichier d'origine
    double bpm = 120;               // tempo d'origine (audio : tempo auquel la boucle a été jouée)
    int bars = 4, tsNum = 4, tsDen = 4;
    long long created = 0;
    std::vector<LNote> notes;
    double barBeats() const { return tsNum * 4.0 / tsDen; }
    double beats() const { return bars * barBeats(); }
};

inline const std::vector<std::string>& categories() {
    static const std::vector<std::string> c = {"Batterie", "Basse", "Clavier", "Guitare", "Synthé", "Cordes", "Monde", "Voix", "Autre"};
    return c;
}

// ---------------------------------------------------------------- JSON
inline nlohmann::json toJson(const UserLoop& l) {
    nlohmann::json ns = nlohmann::json::array();
    for (auto& n : l.notes) ns.push_back({{"t", n.t}, {"d", n.d}, {"m", n.m}, {"v", n.v}});
    nlohmann::json j = {{"id", l.id}, {"n", l.name}, {"cat", l.cat}, {"inst", l.inst}, {"origin", l.origin}, {"kind", l.kind},
                        {"bpm", l.bpm}, {"bars", l.bars}, {"ts", {l.tsNum, l.tsDen}}, {"created", l.created}, {"notes", ns}};
    if (!l.wav.empty()) j["wav"] = l.wav;
    if (!l.source.empty()) j["source"] = l.source;
    return j;
}
inline UserLoop fromJson(const nlohmann::json& j) {
    UserLoop l;
    if (!j.is_object()) return l;
    l.id = j.value("id", "");
    l.name = j.value("n", "Boucle");
    l.cat = j.value("cat", "Autre");
    l.inst = j.value("inst", "grand");
    l.origin = j.value("origin", "perso") == "import" ? "import" : "perso";
    l.kind = j.value("kind", "notes") == "audio" ? "audio" : "notes";
    l.wav = j.value("wav", "");
    l.source = j.value("source", "");
    l.bpm = std::clamp(j.value("bpm", 120.0), 20.0, 400.0);
    l.bars = std::clamp(j.value("bars", 4), 1, 256);
    if (j.contains("ts") && j["ts"].is_array() && j["ts"].size() == 2) {
        l.tsNum = std::clamp(j["ts"][0].get<int>(), 1, 32);
        l.tsDen = std::clamp(j["ts"][1].get<int>(), 1, 32);
    }
    l.created = j.value("created", 0LL);
    if (j.contains("notes") && j["notes"].is_array())
        for (auto& n : j["notes"])
            if (n.is_object()) l.notes.push_back({n.value("t", 0.0), n.value("d", 1.0), std::clamp(n.value("m", 60), 0, 127), std::clamp(n.value("v", 92), 1, 127)});
    return l;
}
// Fichier .sqloop (partage d'une boucle de notes) : {"sqloop": 1, "loop": {…}}
inline std::string toSqloop(const UserLoop& l) {
    nlohmann::json j = {{"sqloop", 1}, {"loop", toJson(l)}};
    j["loop"].erase("wav");
    return j.dump(1);
}
inline bool fromSqloop(const std::string& text, UserLoop& out, std::string& err) {
    nlohmann::json j = nlohmann::json::parse(text, nullptr, false);
    if (j.is_discarded() || !j.is_object() || !j.contains("loop")) { err = "fichier .sqloop invalide"; return false; }
    out = fromJson(j["loop"]);
    if (out.kind == "audio") { err = "une boucle .sqloop ne contient que des notes"; return false; }
    return true;
}

inline nlohmann::json libraryJson(const std::vector<UserLoop>& v) {
    nlohmann::json a = nlohmann::json::array();
    for (auto& l : v) a.push_back(toJson(l));
    return {{"v", 1}, {"loops", a}};
}
inline std::vector<UserLoop> libraryFrom(const nlohmann::json& j) {
    std::vector<UserLoop> v;
    if (j.is_object() && j.contains("loops") && j["loops"].is_array())
        for (auto& x : j["loops"]) {
            UserLoop l = fromJson(x);
            if (!l.id.empty()) v.push_back(std::move(l));
        }
    return v;
}

// ---------------------------------------------------------------- outils
inline std::string baseName(const std::string& path) {
    std::string n = path;
    size_t a = n.find_last_of("/\\");
    if (a != std::string::npos) n = n.substr(a + 1);
    size_t d = n.find_last_of('.');
    if (d != std::string::npos && d > 0) n = n.substr(0, d);
    return n;
}
inline std::string extOf(const std::string& path) {
    size_t d = path.find_last_of('.'), a = path.find_last_of("/\\");
    if (d == std::string::npos || (a != std::string::npos && d < a)) return "";
    std::string e = path.substr(d + 1);
    for (auto& c : e) c = char(std::tolower(static_cast<unsigned char>(c)));
    return e;
}

// Tempo écrit dans le nom du fichier : « funk_96bpm », « Groove 120 BPM », « beat-140-Am »… (0 si absent).
inline double bpmFromName(const std::string& name) {
    std::string l = name;
    for (auto& c : l) c = char(std::tolower(static_cast<unsigned char>(c)));
    auto numBefore = [&](size_t end) -> double {   // nombre qui se termine en end (espaces / _ / - tolérés)
        size_t e = end;
        while (e > 0 && (l[e - 1] == ' ' || l[e - 1] == '_' || l[e - 1] == '-')) --e;
        size_t b = e;
        while (b > 0 && std::isdigit(static_cast<unsigned char>(l[b - 1]))) --b;
        if (b == e || e - b > 3) return 0;
        double v = std::stod(l.substr(b, e - b));
        return v >= 40 && v <= 300 ? v : 0;
    };
    for (size_t p = l.find("bpm"); p != std::string::npos; p = l.find("bpm", p + 1))
        if (double v = numBefore(p)) return v;
    // nombre isolé de 2 ou 3 chiffres entre séparateurs, plausible comme tempo
    for (size_t i = 0; i < l.size();) {
        if (!std::isdigit(static_cast<unsigned char>(l[i]))) { ++i; continue; }
        size_t j = i;
        while (j < l.size() && std::isdigit(static_cast<unsigned char>(l[j]))) ++j;
        bool sepL = i == 0 || l[i - 1] == '_' || l[i - 1] == '-' || l[i - 1] == ' ';
        bool sepR = j == l.size() || l[j] == '_' || l[j] == '-' || l[j] == ' ';
        if (sepL && sepR && j - i >= 2 && j - i <= 3) {
            double v = std::stod(l.substr(i, j - i));
            if (v >= 60 && v <= 200) return v;
        }
        i = j;
    }
    return 0;
}

// Boucle audio sans tempo connu : nombre de mesures (1, 2, 4, 8, 16) donnant le tempo le plus proche de
// « près » (souvent le tempo du projet), dans 60–200. Renvoie {mesures, tempo}.
inline std::pair<int, double> guessBars(double seconds, double barBeats, double near, double knownBpm = 0) {
    if (seconds <= 0) return {1, near};
    if (knownBpm > 0) {
        int b = std::max(1, int(std::lround(seconds * knownBpm / 60.0 / barBeats)));
        return {b, knownBpm};
    }
    int best = 1;
    double bestBpm = 0, bestCost = 1e9;
    for (int b : {1, 2, 4, 8, 16, 32}) {
        double bpm = b * barBeats * 60.0 / seconds;
        if (bpm < 50 || bpm > 220) continue;
        double cost = std::fabs(std::log2(bpm / near)) + (bpm < 60 || bpm > 200 ? 1 : 0);
        if (cost < bestCost) { bestCost = cost; best = b; bestBpm = bpm; }
    }
    if (bestBpm == 0) { best = std::max(1, int(std::lround(seconds * near / 60.0 / barBeats))); bestBpm = best * barBeats * 60.0 / seconds; }
    return {best, bestBpm};
}

// Rééchantillonnage linéaire (import d'un WAV d'une autre fréquence vers 44,1 kHz).
inline std::vector<float> resample(const std::vector<float>& in, double from, double to) {
    if (in.empty() || from <= 0 || to <= 0 || std::fabs(from - to) < 0.5) return in;
    size_t n = size_t(double(in.size()) * to / from);
    std::vector<float> out(n);
    double step = from / to;
    for (size_t i = 0; i < n; ++i) {
        double x = double(i) * step;
        size_t a = size_t(x);
        double f = x - double(a);
        float y0 = in[std::min(a, in.size() - 1)], y1 = in[std::min(a + 1, in.size() - 1)];
        out[i] = float(y0 + (y1 - y0) * f);
    }
    return out;
}

// Ajuste une boucle audio à un nombre entier de mesures au tempo donné (complète de silence ou tronque).
inline void fitToBars(std::vector<float>& pcm, double rate, double bpm, double barBeats, int bars) {
    size_t want = size_t(std::lround(bars * barBeats * 60.0 / bpm * rate));
    pcm.resize(want, 0.f);
}

// Fichier MIDI → notes d'une boucle (toutes les pistes fusionnées), mesures arrondies.
struct MidiLoop { std::vector<LNote> notes; int bars = 1, tsNum = 4, tsDen = 4; double bpm = 120; bool drums = false; int program = -1; std::string error; };
inline MidiLoop midiToLoop(const audio::smf::File& F) {
    MidiLoop r;
    if (!F.error.empty()) { r.error = F.error; return r; }
    r.tsNum = F.tsNum;
    r.tsDen = F.tsDen;
    r.bpm = F.bpm;
    size_t drumNotes = 0, all = 0;
    double first = 1e18, end = 0;
    for (auto& T : F.tracks) {
        if (r.program < 0 && T.program >= 0 && !T.drums()) r.program = T.program;
        for (auto& n : T.notes) {
            r.notes.push_back({n.beat, std::max(1.0 / 64, n.beats), std::clamp(n.key, 0, 127), std::clamp(n.vel, 1, 127)});
            first = std::min(first, n.beat);
            end = std::max(end, n.beat + n.beats);
            ++all;
            if (n.channel == 9) ++drumNotes;
        }
    }
    if (r.notes.empty()) { r.error = "aucune note dans le fichier"; return r; }
    r.drums = drumNotes * 2 >= all;
    double bb = r.tsNum * 4.0 / r.tsDen;
    // les fichiers de boucles commencent souvent après une mesure vide : on recale sur la mesure de la 1re note
    double shift = std::floor(first / bb + 1e-9) * bb;
    for (auto& n : r.notes) n.t -= shift;
    end -= shift;
    r.bars = std::max(1, int(std::ceil(end / bb - 1e-6)));
    std::sort(r.notes.begin(), r.notes.end(), [](const LNote& a, const LNote& b) { return a.t < b.t || (a.t == b.t && a.m < b.m); });
    return r;
}

// Notes d'une région → boucle (notes rognées à la longueur de la boucle).
inline std::vector<LNote> clipNotes(const std::vector<LNote>& in, double beats) {
    std::vector<LNote> v;
    for (auto n : in) {
        if (n.t >= beats - 1e-9 || n.t < 0) continue;
        n.d = std::min(n.d, beats - n.t);
        v.push_back(n);
    }
    return v;
}

}  // namespace sq::loops

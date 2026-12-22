// hdpack — écrit une banque .sqbank v2 à partir d'un manifeste préparé par tools/hdsounds/build.py.
//
//   hdpack <manifeste.json> <sortie.sqbank>
//
// Manifeste : {"rate":44100, "zones":[{"raw":"…/z0.s16", "ch":2, "root":60, "lo":58, "hi":62, "vlo":1, "vhi":64,
//              "loopS":0, "loopE":0, "rel":350, "vm":1}, …]}
// « raw » : PCM 16 bits signé, petit-boutiste, entrelacé.
#include <cstdio>
#include <fstream>
#include <string>
#include <vector>

#include "../../src/core/sqbank_writer.hpp"
#include "../../third_party/json.hpp"

int main(int argc, char** argv) {
    if (argc != 3) {
        std::fprintf(stderr, "usage : hdpack <manifeste.json> <sortie.sqbank>\n");
        return 2;
    }
    nlohmann::json m;
    try {
        std::ifstream f(argv[1]);
        m = nlohmann::json::parse(f);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "manifeste illisible : %s\n", e.what());
        return 1;
    }
    std::vector<audio::pack::ZoneInput> zones;
    for (auto& z : m.at("zones")) {
        audio::pack::ZoneInput in;
        std::ifstream r(z.at("raw").get<std::string>(), std::ios::binary | std::ios::ate);
        if (!r) {
            std::fprintf(stderr, "échantillon introuvable : %s\n", z.at("raw").get<std::string>().c_str());
            return 1;
        }
        const auto bytes = size_t(r.tellg());
        in.pcm.resize(bytes / 2);
        r.seekg(0);
        r.read(reinterpret_cast<char*>(in.pcm.data()), std::streamsize(in.pcm.size() * 2));
        in.channels = uint8_t(z.value("ch", 1));
        in.rootNote = uint8_t(z.at("root").get<int>());
        in.lowNote = uint8_t(z.at("lo").get<int>());
        in.highNote = uint8_t(z.at("hi").get<int>());
        in.lowVel = uint8_t(z.value("vlo", 1));
        in.highVel = uint8_t(z.value("vhi", 127));
        in.loopStart = z.value("loopS", 0u);
        in.loopEnd = z.value("loopE", 0u);
        in.loopMode = in.loopEnd > in.loopStart ? 1 : 0;
        in.releaseMs = uint16_t(z.value("rel", 0));
        in.velMode = uint8_t(z.value("vm", 0));
        zones.push_back(std::move(in));
    }
    std::string err = audio::pack::writeBank(zones, m.value("rate", 44100u), argv[2]);
    if (!err.empty()) {
        std::fprintf(stderr, "écriture : %s\n", err.c_str());
        return 1;
    }
    std::printf("%s : %zu zones\n", argv[2], zones.size());
    return 0;
}

// Test des sons HD inclus : banque écrite, ajoutée derrière un faux exécutable (pied SQHDPAK1),
// relue par décalage (hdsounds.cpp, SQ_HDSOUNDS), puis jouée par l'échantillonneur : nuances, relâchement.
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <span>
#include <string>
#include <vector>

#include "../src/core/sqbank_writer.hpp"
#include "../src/hdsounds.hpp"
#include "../third_party/sq_core/src/voice_engine.hpp"

namespace fs = std::filesystem;

static void put64(std::ofstream& o, uint64_t v) {
    for (int i = 0; i < 8; ++i) o.put(char((v >> (8 * i)) & 0xFF));
}

int main() {
    fs::path dir = fs::temp_directory_path() / "sq_hd_test";
    fs::create_directories(dir);
    // banque : sinus 440 Hz, deux nuances (douce : amplitude 0,2 ; forte : 0,8), relâchement 500 ms
    std::vector<audio::pack::ZoneInput> zs;
    for (int layer = 0; layer < 2; ++layer) {
        audio::pack::ZoneInput z;
        z.channels = 1;
        z.rootNote = 69;
        z.lowNote = 60;
        z.highNote = 80;
        z.lowVel = layer ? 64 : 1;
        z.highVel = layer ? 127 : 63;
        z.releaseMs = 500;
        z.velMode = 1;
        const double amp = layer ? 0.8 : 0.2;
        for (int i = 0; i < 44100 * 2; ++i) z.pcm.push_back(int16_t(std::lround(32767 * amp * std::sin(2 * M_PI * 440 * i / 44100.0))));
        zs.push_back(std::move(z));
    }
    fs::path bankFile = dir / "t.sqbank";
    assert(audio::pack::writeBank(zs, 44100, bankFile).empty());
    // faux exécutable de 1234 octets + banque alignée sur 4096 + index + pied
    fs::path pay = dir / "fake.exe";
    {
        std::ofstream o(pay, std::ios::binary | std::ios::trunc);
        for (int i = 0; i < 1234; ++i) o.put(char(i & 0x7F));
        while (o.tellp() % 4096) o.put(0);
        uint64_t off = uint64_t(o.tellp());
        std::ifstream b(bankFile, std::ios::binary);
        o << b.rdbuf();
        uint64_t size = uint64_t(o.tellp()) - off;
        std::string idx = "{\"banks\":[{\"id\":\"grand\",\"name\":\"Test\",\"off\":" + std::to_string(off) +
                          ",\"size\":" + std::to_string(size) + "}],\"credits\":\"essai\"}";
        uint64_t io = uint64_t(o.tellp());
        o << idx;
        o.write("SQHDPAK1", 8);
        put64(o, io);
        put64(o, idx.size());
        put64(o, 0);
    }
#ifdef _WIN32
    _putenv_s("SQ_HDSOUNDS", pay.string().c_str());
#else
    setenv("SQ_HDSOUNDS", pay.c_str(), 1);
#endif
    assert(sq::hd::available());
    assert(sq::hd::entries().size() == 1 && sq::hd::credits() == "essai");
    sq::hd::init();
    const auto bk = sq::hd::find("grand");
    assert(bk && !sq::hd::find("violin"));
    assert(bk->zones().size() == 2 && bk->zones()[0].releaseMs() == 500 && bk->zones()[0].velMode() == 1);

    auto play = [&](uint8_t vel, double* afterRelease) {
        audio::engine::PolyphonicSampler smp;
        smp.setSampleRate(44100);
        smp.setSoundBank(bk.get(), 0);
        smp.noteOn(69, vel);
        std::vector<float> L(4410), R(4410);
        double peak = 0;
        for (int b = 0; b < 5; ++b) {
            smp.processAudio(std::span<float>(L), std::span<float>(R));
            for (float x : L) peak = std::max(peak, double(std::fabs(x)));
        }
        smp.noteOff(69);
        // 250 ms après le relâchement (500 ms) : encore audible ; 700 ms après : silence
        double mid = 0, late = 0;
        for (int b = 0; b < 7; ++b) {
            smp.processAudio(std::span<float>(L), std::span<float>(R));
            for (float x : L) (b < 2 ? mid : late) = std::max(b < 2 ? mid : late, double(std::fabs(x)));
            if (b == 2) mid = std::max(mid, 0.0);
        }
        *afterRelease = mid;
        assert(late < peak * 0.6);
        return peak;
    };
    double relSoft, relLoud;
    double soft = play(30, &relSoft), loud = play(120, &relLoud);
    std::printf("crête nuance douce %.3f, forte %.3f, relâchement %.3f\n", soft, loud, relLoud);
    assert(soft > 0.05 && soft < 0.25);   // couche douce (0,2) × gain 0,62…1
    assert(loud > 0.6);                   // couche forte (0,8)
    assert(relLoud > 0.2);                // relâchement de 500 ms : encore audible au début
    fs::remove_all(dir);
    std::printf("ok\n");
    return 0;
}

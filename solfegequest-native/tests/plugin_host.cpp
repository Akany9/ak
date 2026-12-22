#include <fstream>
#include <filesystem>
// Tests de l'hôte de plug-ins : sonde, chargement, notes, paramètres, état, fil audio concurrent.
// Les plug-ins de test (tests/plugins) sont construits à côté : SQ_TEST_CLAP, SQ_TEST_VST3.
#include <cassert>
#include <cmath>
#include <cstdio>
#include <thread>
#include <vector>

#include "plugin_host.hpp"
#include "builtin_plugins.hpp"

#ifndef _WIN32
#include <dlfcn.h>
#endif

using namespace sq::plug;

static double rms(const std::vector<float>& v) {
    double s = 0;
    for (float x : v) s += double(x) * x;
    return std::sqrt(s / double(v.size()));
}

static void check(const std::string& path, Format fmt, const std::string& binary) {
    std::printf("== %s\n", path.c_str());
    std::string err;
    auto infos = probe(path, &err);
    if (infos.empty()) std::printf("sonde : %s\n", err.c_str());
    assert(infos.size() == 1);
    const Info& I = infos[0];
    assert(I.fmt == fmt);
    assert(I.instrument);
    std::printf("classe : %s (%s) id=%s cat=%s\n", I.name.c_str(), I.vendor.c_str(), I.id.c_str(), I.category.c_str());

    // clé d'instrument
    Info back;
    assert(parseKey(key(I), &back));
    assert(back.fmt == I.fmt && back.id == I.id && back.path == I.path);

    auto inst = load(I, &err);
    if (!inst) std::printf("chargement : %s\n", err.c_str());
    assert(inst);
    assert(inst->info().instrument);
    constexpr uint32_t N = 512;
    assert(inst->activate(44100, N));
    auto ps = inst->params();
    assert(ps.size() == 1 && ps[0].id == 7 && ps[0].name == "Volume");
    assert(std::fabs(inst->param(7) - 0.5) < 1e-9);
    std::printf("paramètre : %s = %s\n", ps[0].name.c_str(), inst->paramText(7, 0.5).c_str());

    std::vector<float> L(N), R(N);
    // silence sans note
    inst->process(nullptr, 0, L.data(), R.data(), N);
    assert(rms(L) < 1e-6);
#ifndef _WIN32
    // transport : tempo, position, lecture et signature du projet transmis au plug-in
    if (void* h = dlopen(binary.c_str(), RTLD_NOW | RTLD_NOLOAD)) {
        auto* got = static_cast<double*>(dlsym(h, "sq_test_transport"));
        assert(got);
        Transport tp;
        tp.tempo = 93;
        tp.num = 3;
        tp.playing = true;
        tp.beat = 13.5;
        tp.bar = 4;
        tp.barStart = 12;
        inst->process(nullptr, 0, L.data(), R.data(), N, false, &tp);
        std::printf("transport reçu : %.1f bpm, noire %.2f, lecture %d, %d temps\n", got[0], got[1], int(got[2]), int(got[3]));
        assert(std::fabs(got[0] - 93) < 1e-9 && std::fabs(got[1] - 13.5) < 1e-6 && got[2] == 1 && got[3] == 3);
        inst->process(nullptr, 0, L.data(), R.data(), N);   // sans transport : arrêté, 120 bpm
        assert(got[2] == 0 && std::fabs(got[0] - 120) < 1e-9);
        dlclose(h);
    } else {
        std::printf("binaire introuvable pour le transport : %s\n", binary.c_str());
        assert(false);
    }
#else
    (void)binary;
#endif
    // la 440 Hz, vélocité 100
    Ev on{10, 0x90, 69, 100};
    inst->process(&on, 1, L.data(), R.data(), N);
    for (uint32_t i = 0; i < 10; ++i) assert(L[i] == 0.f);
    std::vector<float> acc;
    for (int b = 0; b < 8; ++b) {
        inst->process(nullptr, 0, L.data(), R.data(), N);
        acc.insert(acc.end(), L.begin(), L.end());
    }
    double r1 = rms(acc);
    int zc = 0;
    for (size_t i = 1; i < acc.size(); ++i) zc += (acc[i - 1] < 0) != (acc[i] < 0);
    double hz = zc / 2.0 / (double(acc.size()) / 44100.0);
    std::printf("note : rms %.4f, %.1f Hz\n", r1, hz);
    assert(r1 > 0.02);
    assert(std::fabs(hz - 440) < 12);
    assert(R == L);

    // paramètre : volume 0 → silence
    inst->setParam(7, 0.0);
    inst->process(nullptr, 0, L.data(), R.data(), N);
    inst->process(nullptr, 0, L.data(), R.data(), N);
    assert(rms(L) < 1e-6);

    // état : sauvé à 0, modifié, rechargé
    auto st = inst->saveState();
    assert(!st.empty());
    assert(unb64(b64(st)) == st);
    inst->setParam(7, 1.0);
    inst->process(nullptr, 0, L.data(), R.data(), N);
    assert(rms(L) > 0.02);
    assert(inst->loadState(st));
    inst->process(nullptr, 0, L.data(), R.data(), N);
    assert(std::fabs(inst->param(7)) < 1e-9);
    assert(rms(L) < 1e-6);

    // relâchement : extinction en ~50 ms
    inst->setParam(7, 0.8);
    Ev off{0, 0x80, 69, 0};
    inst->process(&off, 1, L.data(), R.data(), N);
    for (int b = 0; b < 8; ++b) inst->process(nullptr, 0, L.data(), R.data(), N);
    assert(rms(L) < 1e-6);

    // fil audio concurrent : traitement en boucle pendant que l'interface règle le volume puis désactive
    std::atomic<bool> stop{false};
    std::thread audio([&] {
        std::vector<float> l(N), r(N);
        uint32_t k = 0;
        while (!stop.load()) {
            Ev e{0, uint8_t((k & 1) ? 0x80 : 0x90), uint8_t(60 + (k % 12)), 90};
            inst->process(&e, 1, l.data(), r.data(), N);
            ++k;
        }
    });
    for (int i = 0; i < 400; ++i) { inst->setParam(7, (i % 10) / 10.0); std::this_thread::yield(); }
    inst->deactivate();   // attend la fin du bloc en cours ; les blocs suivants rendent du silence
    uint32_t b0 = inst->blocks.load();
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    assert(inst->blocks.load() == b0);
    stop = true;
    audio.join();
    assert(inst->activate(44100, N));
    inst->process(&on, 1, L.data(), R.data(), N);
    inst->process(nullptr, 0, L.data(), R.data(), N);
    assert(rms(L) > 0.01);
    inst->deactivate();
    // pas d'éditeur ouvert sans fenêtre parente : l'appel n'est pas fait ici (test sans affichage)
    inst.reset();
    std::printf("ok\n");
}

// instruments et effets intégrés : clé, chargement, son, silence après relâchement, état, valeurs finies
// Analyse sans chargement (moduleinfo.json), architecture des binaires, erreurs de chargement expliquées
static void checkScanHelpers() {
    namespace fs = std::filesystem;
    fs::path root = fs::temp_directory_path() / "sq_mi_test";
    fs::remove_all(root);
    fs::path b = root / "Kontakt Test.vst3";
    fs::create_directories(b / "Contents" / "Resources");
    {
        std::ofstream f(b / "Contents" / "Resources" / "moduleinfo.json");
        f << "{\n  // JSON5 : commentaires et virgules finales\n  \"Name\": \"Kontakt Test\",\n  \"Version\": \"7.10.1\",\n"
             "  \"Factory Info\": { \"Vendor\": \"Native Instruments\", },\n"
             "  \"Classes\": [\n    { \"CID\": \"5653544e694b3762b4fc8dd0a7b4a3c1\", \"Category\": \"Audio Module Class\",\n"
             "      \"Name\": \"Kontakt 7\", \"Sub Categories\": [\"Instrument\", \"Sampler\",], /* fin */ },\n"
             "    { \"CID\": \"00000000000000000000000000000001\", \"Category\": \"Component Controller Class\", \"Name\": \"x\" },\n  ],\n}\n";
    }
    std::string err;
    auto mi = probeModuleInfo(b.string(), &err);
    if (mi.size() != 1) { std::fprintf(stderr, "moduleinfo : %zu classe(s), %s\n", mi.size(), err.c_str()); std::exit(1); }
    const auto& k = mi[0];
    assert(k.name == "Kontakt 7" && k.vendor == "Native Instruments" && k.version == "7.10.1" && k.instrument);
    assert(k.category == "Instrument|Sampler" && k.id.size() == 32 && k.fmt == Format::Vst3);
#ifndef _WIN32
    assert(k.id == "5653544E694B3762B4FC8DD0A7B4A3C1");
#endif
    auto pr = probe(b.string(), &err);   // probe passe par moduleinfo.json : aucun binaire n'est chargé
    assert(pr.size() == 1 && pr[0].name == "Kontakt 7");
    // en-têtes : PE 32 bits, PE 64 bits, ELF 64 bits, fichier quelconque
    auto pe = [&](const char* name, uint16_t machine) {
        std::vector<unsigned char> h(0x100, 0);
        h[0] = 'M'; h[1] = 'Z'; h[0x3C] = 0x80;
        h[0x80] = 'P'; h[0x81] = 'E'; h[0x84] = uint8_t(machine & 0xFF); h[0x85] = uint8_t(machine >> 8);
        std::ofstream f(root / name, std::ios::binary);
        f.write(reinterpret_cast<const char*>(h.data()), std::streamsize(h.size()));
        return (root / name).string();
    };
    assert(binaryBits(pe("a32.dll", 0x14C)) == 32);
    assert(binaryBits(pe("a64.dll", 0x8664)) == 64);
    {
        std::ofstream f(root / "x.txt");
        f << "pas un binaire, mais un texte assez long pour l'en-tete ............................................";
    }
    assert(binaryBits((root / "x.txt").string()) == 0);
#ifndef _WIN32
    assert(binaryBits("/proc/self/exe") == int(sizeof(void*) * 8));
#endif
    assert(loadErrorText(126).find("Visual C++") != std::string::npos);
    assert(loadErrorText(193).find("64 bits") != std::string::npos);
    fs::remove_all(root);
    std::printf("analyse : moduleinfo.json (JSON5), architecture des binaires, erreurs expliquées : ok\n");
}

static void checkBuiltins() {
    auto all = builtin::list();
    assert(all.size() >= 9);
    const uint32_t N = 512;
    std::vector<float> L(N), R(N);
    for (auto& i : all) {
        Info k;
        assert(parseKey(key(i), &k) && k.fmt == Format::Builtin && k.id == i.id);
        std::string err;
        auto inst = load(k, &err);
        assert(inst && err.empty());
        assert(inst->activate(44100, N));
        auto ps = inst->params();
        assert(!ps.empty());
        Transport tp;
        tp.tempo = 120;
        tp.playing = true;
        if (i.instrument) {
            for (auto& pr : builtin::presets(i.id)) {
                builtin::applyPreset(inst.get(), pr.second);
                Ev on{0, 0x90, 60, 100}, off{0, 0x80, 60, 0}, cut{0, 0xB0, 120, 0};
                double e = 0;
                inst->process(&on, 1, L.data(), R.data(), N, false, &tp);
                for (int b = 0; b < 20; ++b) {
                    inst->process(nullptr, 0, L.data(), R.data(), N, false, &tp);
                    for (uint32_t j = 0; j < N; ++j) { assert(std::isfinite(L[j]) && std::isfinite(R[j])); e += L[j] * L[j] + R[j] * R[j]; }
                }
                std::printf("  %s / %s : énergie %.2f\n", i.name.c_str(), pr.first.c_str(), e);
                assert(e > 0.01);
                inst->process(&off, 1, L.data(), R.data(), N, false, &tp);
                inst->process(&cut, 1, L.data(), R.data(), N, false, &tp);
                inst->process(nullptr, 0, L.data(), R.data(), N, false, &tp);
                for (uint32_t j = 0; j < N; ++j) assert(L[j] == 0 && R[j] == 0);
            }
        } else {
            uint32_t rng = 1;
            for (int b = 0; b < 40; ++b) {
                for (uint32_t j = 0; j < N; ++j) {
                    rng = rng * 1664525u + 1013904223u;
                    L[j] = R[j] = (float(rng >> 9) / 4194304.f - 1.f) * 0.5f;
                }
                inst->process(nullptr, 0, L.data(), R.data(), N, false, &tp);
                for (uint32_t j = 0; j < N; ++j) assert(std::isfinite(L[j]) && std::isfinite(R[j]) && std::fabs(L[j]) < 8);
            }
        }
        // état : sauvegarde puis rechargement dans une autre instance
        inst->setParam(ps[0].id, ps[0].max);
        inst->process(nullptr, 0, L.data(), R.data(), N, false, &tp);
        auto st = inst->saveState();
        auto inst2 = load(k, &err);
        assert(inst2->loadState(st));
        assert(std::fabs(inst2->param(ps[0].id) - ps[0].max) < 1e-9);
        inst->deactivate();
        std::printf("intégré %s : ok\n", i.name.c_str());
    }
}

int main() {
    checkScanHelpers();
    checkBuiltins();
    assert(isPluginKey("plug:clap|x|/a/b.clap"));
    assert(!isPluginKey("grand"));
    assert(b64({}) == "");
    assert(b64({'M', 'a', 'n'}) == "TWFu");
    assert(unb64("TWE=") == std::vector<uint8_t>({'M', 'a'}));
    check(SQ_TEST_CLAP, Format::Clap, SQ_TEST_CLAP);
#ifdef _WIN32
    check(SQ_TEST_VST3, Format::Vst3, "");
#else
    check(SQ_TEST_VST3, Format::Vst3, std::string(SQ_TEST_VST3) + "/Contents/x86_64-linux/sq_test_sine.so");
#endif
    // dossier de recherche : les deux fichiers de test sont trouvés
    auto files = listFiles({SQ_TEST_PLUGDIR});
    std::printf("fichiers trouvés : %zu\n", files.size());
    assert(files.size() >= 2);
    std::string err;
    assert(probe(std::string(SQ_TEST_PLUGDIR) + "/absent.clap", &err).empty() && !err.empty());
    return 0;
}

// Test de l'auto-échantillonneur (auto_sampler_capture.hpp) sans matériel : un synthétiseur simulé reçoit les
// messages MIDI et produit l'audio que « capture » un enregistreur à horloge simulée. Vérifie le plan (tenue 2,0 s,
// relâchement 1,2 s), la banque obtenue (zones, notes de référence, couches de vélocité, couverture complète),
// sa validation par le chargeur du noyau, et le cas d'un son non tonal (bruit) grâce aux notes de référence.
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <map>
#include <random>

#include "../src/auto_sampler_capture.hpp"
#include "sqbank_loader.hpp"

namespace fs = std::filesystem;
static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { std::printf("ÉCHEC %s:%d : ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); ++fails; } } while (0)

// synthétiseur simulé : sinus + harmonique (ou bruit), enveloppe attaque 5 ms / relâchement exponentiel 120 ms
struct FakeSynth : audio::capture::NoteSink {
    bool noise = false;
    struct V { double f, amp, phase = 0, env = 0; bool on = true; };
    std::map<int, V> voices;
    std::mt19937 rng{7};
    std::vector<std::string> log;
    void noteOn(int ch, int note, int vel) override {
        voices[note] = {440.0 * std::pow(2.0, (note - 69) / 12.0), 0.5 * vel / 127.0};
        log.push_back("on " + std::to_string(ch) + " " + std::to_string(note) + " " + std::to_string(vel));
    }
    void noteOff(int, int note) override { if (voices.count(note)) voices[note].on = false; log.push_back("off " + std::to_string(note)); }
    void allNotesOff(int) override { for (auto& [n, v] : voices) v.on = false; log.push_back("all-off"); }
    void render(float* out, int ch, size_t frames, double rate) {
        std::uniform_real_distribution<double> U(-1, 1);
        for (size_t i = 0; i < frames; ++i) {
            double s = 0;
            for (auto& [n, v] : voices) {
                v.env = v.on ? std::min(1.0, v.env + 1.0 / (0.005 * rate)) : v.env * std::exp(-1.0 / (0.12 * rate));
                if (v.env < 1e-7) continue;
                double x = noise ? U(rng) : std::sin(v.phase) + 0.3 * std::sin(2 * v.phase);
                s += v.amp * v.env * x;
                v.phase += 2 * M_PI * v.f / rate;
            }
            for (int c = 0; c < ch; ++c) out[i * size_t(ch) + size_t(c)] = float(s * (c ? 0.9 : 1.0));
        }
    }
};

// enregistreur à horloge simulée : waitMs fait « passer le temps » en faisant jouer le synthétiseur
struct FakeRecorder : audio::capture::Recorder {
    FakeSynth& synth;
    std::vector<float> buf;
    size_t n = 0, cap = 0;
    uint32_t rate = 48000;
    int ch = 2;
    explicit FakeRecorder(FakeSynth& s) : synth(s) {}
    bool start(uint32_t r, int c, size_t maxFrames, std::string&) override {
        rate = r; ch = c; cap = maxFrames; n = 0;
        buf.assign(maxFrames * size_t(c), 0.f);
        return true;
    }
    size_t frames() const override { return n; }
    double elapsedSec() const override { return double(n) / rate; }
    void stop() override {}
    const std::vector<float>& data() const override { return buf; }
    void waitMs(double ms) override {
        size_t k = std::min(cap - n, size_t(std::max(1.0, ms * rate / 1000.0)));
        synth.render(buf.data() + n * size_t(ch), ch, k, rate);
        n += k;
    }
};

int main() {
    fs::path dir = fs::temp_directory_path() / "sq_auto_sampler_test";
    fs::create_directories(dir);

    // ---- 1. instrument tonal : 7 notes × 2 couches de vélocité
    {
        audio::capture::Plan P;
        P.lowNote = 40; P.highNote = 76; P.step = 6;
        P.velocities = {60, 120};
        auto ev = P.events();
        CHECK(ev.size() == 28, "événements : %zu", ev.size());
        CHECK(std::abs(ev[1].t - ev[0].t - 2.0) < 1e-9 && std::abs(ev[2].t - ev[1].t - 1.2) < 1e-9, "tenue 2,0 s + relâchement 1,2 s");
        FakeSynth synth;
        FakeRecorder rec(synth);
        fs::path out = dir / "tonal.sqbank";
        auto R = audio::capture::run(P, synth, rec, out);
        std::fputs(R.report.c_str(), stdout);
        CHECK(R.error.empty(), "erreur : %s", R.error.c_str());
        CHECK(synth.log.size() == 29 && synth.log.front() == "on 0 40 60" && synth.log.back() == "all-off", "messages MIDI (%zu)", synth.log.size());
        CHECK(R.slice.slices.size() == 14, "tranches : %zu", R.slice.slices.size());
        CHECK(R.report.find("0 hauteur(s) détectée(s) différente(s)") != std::string::npos, "hauteurs détectées ≠ notes jouées");
        try {
            audio::bank::MappedSoundBank bank(out);
            CHECK(uint32_t(bank.zones().size()) == 14, "zones : %u", uint32_t(bank.zones().size()));
            // couverture : chaque (note, vélocité) trouve exactement une zone
            int holes = 0, dup = 0;
            for (int note = 0; note < 128; ++note)
                for (int vel = 1; vel < 128; ++vel) {
                    int c = 0;
                    for (uint32_t z = 0; z < uint32_t(bank.zones().size()); ++z) {
                        auto& Z = bank.zones()[z];
                        c += note >= Z.lowNote && note <= Z.highNote && vel >= Z.lowVel && vel <= Z.highVel;
                    }
                    holes += c == 0;
                    dup += c > 1;
                }
            CHECK(holes == 0 && dup == 0, "couverture : %d trou(s), %d recouvrement(s)", holes, dup);
            std::map<int, int> roots;
            for (uint32_t z = 0; z < uint32_t(bank.zones().size()); ++z) ++roots[bank.zones()[z].rootNote];
            bool ok = roots.size() == 7;
            for (int n = 40; n <= 76; n += 6) ok = ok && roots[n] == 2;
            CHECK(ok, "notes racines (2 couches par note)");
        } catch (const std::exception& e) {
            CHECK(false, "chargeur : %s", e.what());
        }
    }

    // ---- 2. son non tonal (bruit) : les notes de référence donnent quand même une banque correcte
    {
        audio::capture::Plan P;
        P.lowNote = 36; P.highNote = 48; P.step = 4;
        FakeSynth synth;
        synth.noise = true;
        FakeRecorder rec(synth);
        fs::path out = dir / "noise.sqbank";
        auto R = audio::capture::run(P, synth, rec, out);
        CHECK(R.error.empty(), "erreur (bruit) : %s", R.error.c_str());
        CHECK(R.slice.slices.size() == 4, "tranches (bruit) : %zu", R.slice.slices.size());
        try {
            audio::bank::MappedSoundBank bank(out);
            bool ok = uint32_t(bank.zones().size()) == 4;
            for (uint32_t z = 0; ok && z < 4; ++z) ok = bank.zones()[z].rootNote == 36 + 4 * int(z);
            CHECK(ok, "notes de référence appliquées (bruit)");
        } catch (const std::exception& e) {
            CHECK(false, "chargeur (bruit) : %s", e.what());
        }
    }

    // ---- 3. silence : message explicite
    {
        audio::capture::Plan P;
        P.lowNote = 60; P.highNote = 60;
        struct Mute : audio::capture::NoteSink {
            void noteOn(int, int, int) override {}
            void noteOff(int, int) override {}
            void allNotesOff(int) override {}
        } mute;
        FakeSynth idle;
        FakeRecorder rec(idle);
        auto R = audio::capture::run(P, mute, rec, dir / "silence.sqbank");
        CHECK(R.error.find("silence") != std::string::npos, "silence non signalé : %s", R.error.c_str());
    }

    fs::remove_all(dir);
    std::printf(fails ? "auto_sampler : %d échec(s)\n" : "auto_sampler : OK\n", fails);
    return fails ? 1 : 0;
}

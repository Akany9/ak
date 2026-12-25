#define MINIAUDIO_IMPLEMENTATION
#define MA_NO_ENCODING
#define MA_NO_GENERATION
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-result"
#pragma GCC diagnostic ignored "-Wunused-but-set-variable"
#endif
#include "../third_party/miniaudio.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

#include "audio.hpp"
#include "core/pedal.hpp"
#include "core/legato.hpp"
#include "core/analog.hpp"
#include "core/bell.hpp"
#include "core/glide.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <map>
#include <thread>
#include <ctime>
#include <cstdio>

#include "../third_party/sq_core/src/voice_engine.hpp"
#include "assets.hpp"
#include "banks.hpp"
#include "catalog.hpp"
#include "hdsounds.hpp"
#include "core/midi_theory_analyzer.hpp"
#include "core/strip.hpp"
#include "plugin_host.hpp"
#include "montage.hpp"
#include "plugins.hpp"
#include "util.hpp"

namespace sq {

static constexpr double kPi = 3.14159265358979323846;

// ======================================================================== banque d'échantillons
// assets/samples.bin : "SQSB" u32 n, puis n × { u8 lenPack, pack, u8 lenKey, key, i16 couche, f32 a, f32 b, u32 taille, mp3 }
struct Zone {
    int key = 60;          // hauteur MIDI (banques mélodiques)
    std::string name;      // nom (batterie : kick, snare…)
    int layer = 0;
    float a = 0, b = 0;    // points de boucle (secondes) pour les sons tenus
    const uint8_t* mp3 = nullptr;
    uint32_t size = 0;
    std::vector<float> pcm;  // mono, 44,1 kHz, après décodage
};

class SampleBank {
public:
    void index() {
        Blob b = asset(Asset::Samples);
        if (b.size < 8 || std::memcmp(b.data, "SQSB", 4) != 0) return;
        uint32_t n;
        std::memcpy(&n, b.data + 4, 4);
        size_t p = 8;
        for (uint32_t i = 0; i < n && p < b.size; ++i) {
            std::string pack(reinterpret_cast<const char*>(b.data + p + 1), b.data[p]);
            p += 1 + b.data[p];
            std::string key(reinterpret_cast<const char*>(b.data + p + 1), b.data[p]);
            p += 1 + b.data[p];
            Zone z;
            int16_t layer;
            std::memcpy(&layer, b.data + p, 2);
            std::memcpy(&z.a, b.data + p + 2, 4);
            std::memcpy(&z.b, b.data + p + 6, 4);
            std::memcpy(&z.size, b.data + p + 10, 4);
            p += 14;
            z.mp3 = b.data + p;
            p += z.size;
            z.layer = layer;
            if (pack == "drums") z.name = key; else z.key = std::atoi(key.c_str());
            packs_[pack].zones.push_back(std::move(z));
        }
    }
    // demande le décodage d'une banque (fil séparé) ; renvoie vrai si elle est prête
    bool want(const std::string& pack) {
        auto it = packs_.find(pack);
        if (it == packs_.end()) return false;
        Pack& pk = it->second;
        int st = pk.state.load();
        if (st == 2) return true;
        if (st == 0 && pk.state.compare_exchange_strong(st, 1)) {
            std::thread([&pk] {
                for (auto& z : pk.zones) {
                    ma_decoder_config cfg = ma_decoder_config_init(ma_format_f32, 1, Audio::kRate);
                    ma_decoder dec;
                    if (ma_decoder_init_memory(z.mp3, z.size, &cfg, &dec) != MA_SUCCESS) continue;
                    std::vector<float> out;
                    float buf[4096];
                    ma_uint64 got = 0;
                    while (ma_decoder_read_pcm_frames(&dec, buf, 4096, &got) == MA_SUCCESS && got > 0) out.insert(out.end(), buf, buf + got);
                    ma_decoder_uninit(&dec);
                    z.pcm = std::move(out);
                }
                pk.state = 2;
            }).detach();
        }
        return false;
    }
    bool ready(const std::string& pack) const {
        auto it = packs_.find(pack);
        return it != packs_.end() && it->second.state.load() == 2;
    }
    // zone la plus proche (hauteur) pour une couche donnée
    const Zone* nearest(const std::string& pack, int midi, int vel) const {
        auto it = packs_.find(pack);
        if (it == packs_.end() || it->second.state.load() != 2) return nullptr;
        int maxLayer = 0;
        for (auto& z : it->second.zones) maxLayer = std::max(maxLayer, z.layer);
        int layer = maxLayer > 0 ? (vel >= 80 ? maxLayer : 0) : 0;
        const Zone* best = nullptr;
        int bd = 1 << 30;
        for (auto& z : it->second.zones) {
            if (z.layer != layer || z.pcm.empty()) continue;
            int d = std::abs(z.key - midi) * 2 + (z.key > midi ? 1 : 0);  // préfère transposer vers le haut
            if (d < bd) { bd = d; best = &z; }
        }
        return best;
    }
    const Zone* drum(const std::string& name, int vel, unsigned rr) const {
        auto it = packs_.find("drums");
        if (it == packs_.end() || it->second.state.load() != 2) return nullptr;
        std::vector<const Zone*> c;
        for (auto& z : it->second.zones)
            if (z.name == name && !z.pcm.empty()) c.push_back(&z);
        if (c.empty()) return nullptr;
        // couche = unité (variante*10 + couche) ; couche 1 pour les frappes fortes si elle existe
        std::vector<const Zone*> f;
        for (auto* z : c)
            if ((z->layer % 10) == (vel >= 90 ? 1 : 0)) f.push_back(z);
        auto& pool = f.empty() ? c : f;
        return pool[rr % pool.size()];
    }

private:
    struct Pack {
        std::vector<Zone> zones;
        std::atomic<int> state{0};  // 0 = à décoder, 1 = en cours, 2 = prêt
    };
    std::map<std::string, Pack> packs_;
};

static SampleBank& bank() {
    static SampleBank b;
    return b;
}

// ======================================================================== instantané du projet
struct Snapshot {
    struct Ev { double b, d; int m, v, track; float gl = 0, gs = 0.5f; uint8_t gc = 0; };
    struct Lane { autom::Target tgt; autom::Lane lane; };
    struct Tr { std::string inst; float gl = 1, gr = 1; bool audible = true; std::shared_ptr<fx::ChainDesc> fx; uint64_t fxHash = 0;
                std::shared_ptr<const audio::bank::MappedSoundBank> bank;
                std::shared_ptr<plug::Instance> plug;   // instrument plug-in (CLAP, VST3)
                std::vector<plugins::InsertRt> ins;     // effets insérés (plug-ins VST3 / CLAP / intégrés), après la chaîne
                // bus : la piste est rendue dans son propre tampon (effets, égaliseur ou automation)
                bool bus = false, fader = false, eqOn = false, stripAuto = false;
                float vol = 0.78f, pan = 0;
                autom::EqParams eq;
                std::vector<Lane> lanes;
                // lecteur MIDI natif : canal 0–15 (−1 = moteur interne), programme (−1 = aucun), volume/pan CC
                int midiCh = -1, midiProg = -1; uint8_t cc7 = 100, cc10 = 64;
                // sons de la 1.6 : réglages d'instrument (track.p) et de mixage (track.fx)
                strip::Params sp;
                float relScale = 1, atkScale = 1;
                float softMs = 0;                // douceur de l'attaque (ms de rampe d'entrée, 0 = attaque d'origine)
                audio::engine::Expression hx;   // Smart Controls appliqués aux voix échantillonnées (sons HD)
                };
    // région audio : srcBpm = tempo d'origine (la boucle suit le tempo du projet, comme un vinyle accéléré) ;
    // ll > 0 : la région répète ses ll premières noires
    struct AReg { double s, len; int track; std::shared_ptr<const std::vector<float>> pcm; double srcBpm = 0, ll = 0, ratio = 1; bool lock = true; };
    std::vector<AReg> aregs;
    std::vector<Ev> evs;
    std::vector<Tr> tracks;
    double bpm = 110, end = 32, loopS = 0, loopE = 8, bar = 4;
    bool loopOn = false;
    struct Rep { double s, e, v1; };   // reprises avec 1re / 2e fois (8 au plus)
    Rep reps[8] = {};
    int nrep = 0;
    float master = 0.85f;
};

// ======================================================================== voix
enum class VKind : uint8_t { Off, Sample, Synth, Click };
enum class Syn : uint8_t { Sine, EPiano, Organ, Pluck, Bell, Saw, Square, Pad, Sub, Choir, Mallet, Steel, Modal, Analog };

struct Audio::Voice {
    VKind kind = VKind::Off;
    int track = -1;
    uint32_t delay = 0;        // trames avant le départ
    int64_t hold = 0;          // trames avant le relâchement
    float gain = 1, env = 0, att = 1, rel = 0.9995f, dec = 1;
    bool released = false;
    int live = -1;             // note tenue (piano flottant) : hauteur MIDI, sinon -1
    // échantillon
    const float* pcm = nullptr;
    size_t len = 0;
    double pos = 0, step = 1, loopA = 0, loopB = 0;
    // synthèse
    Syn syn = Syn::Sine;
    double ph = 0, ph2 = 0, ph3 = 0, freq = 440, t = 0;
    float sr = 1, sStep = 0;   // attaque adoucie (rampe d'entrée, réglage « Douceur de l'attaque » de la piste)
    float lp = 0, cut = 1;
    // glissement (core/glide.hpp) : rapport recalculé toutes les 32 trames depuis la hauteur de départ
    float gl = 0, gs = 0.5f;
    uint8_t gc = 0;
    int64_t age = 0, gTot = 1;
    double step0 = 1, freq0 = 440;
    // cloches modales (core/bell.hpp) : phase, amplitude et décroissance par partiel, bruit de frappe
    double bP[bell::kMaxPartials] = {};
    float bA[bell::kMaxPartials] = {}, bD[bell::kMaxPartials] = {};
    uint8_t bKind = 0, bN = 0;
    uint32_t rng = 0x9E3779B9u;
    float nz = 0, nzPrev = 0;
    // synthèse analogique (core/analog.hpp) : voix stéréo complète (unisson, filtre, enveloppes)
    analog::Voice an;
};

static Syn synthFor(const std::string& id) {
    if (analog::find(id)) return Syn::Analog;
    if (id == "epiano") return Syn::EPiano;
    if (id == "organ" || id == "accordion") return Syn::Organ;
    if (id == "harpsichord" || id == "pipa" || id == "kora" || id == "pluck" || id == "dantranh" || id == "ukulele" || id == "ejazz") return Syn::Pluck;
    if (id == "steel") return Syn::Steel;
    if (id == "bells" || id == "tubular") return Syn::Modal;
    if (id == "celesta" || id == "kalimba" || id == "mbira") return Syn::Bell;
    if (id == "vibes" || id == "marimba" || id == "balafon" || id == "timpani") return Syn::Mallet;
    if (id == "lead" || id == "tosc" || id == "bsynth") return Syn::Saw;
    if (id == "sqlead") return Syn::Square;
    if (id == "pad" || id == "sweep") return Syn::Pad;
    if (id == "sub808") return Syn::Sub;
    if (id == "choir" || id == "choirm") return Syn::Choir;
    return Syn::Sine;
}

static const char* drumName(int m, const std::string& kit, float* pitch) {
    *pitch = 1;
    bool jazz = kit == "kit-jazz";
    switch (m) {
        case 35: case 36: return jazz ? "jkick" : "kick";
        case 38: case 40: return jazz ? "jsnare" : "snare";
        case 37: case 75: case 76: case 77: return "rim";
        case 39: return "snare";
        case 42: return "hat";
        case 44: return "phat";
        case 46: return "ohat";
        case 49: case 52: case 55: case 57: return "crash";
        case 51: case 59: return "ride";
        case 53: return "bell";
        case 50: *pitch = 1.12f; return "htom";
        case 48: return "htom";
        case 47: *pitch = 0.84f; return "htom";
        case 45: *pitch = 1.12f; return "ltom";
        case 43: return "ltom";
        case 41: *pitch = 0.84f; return "ltom";
        case 54: return "tamb";
        case 56: return "cow";
        case 69: case 70: return "shake";
        default: return m < 45 ? "kick" : "hat";
    }
}

// ======================================================================== moteur

Audio& audio() {
    static Audio a;
    return a;
}

static void dataCallback(ma_device* dev, void* out, const void*, ma_uint32 frames) {
    static_cast<Audio*>(dev->pUserData)->render(static_cast<float*>(out), frames);
}

// ------------------------------------------------------------------ échantillonneurs .sqbank
struct Audio::BankRt {
    struct Ev { int64_t at; uint8_t note, vel; bool on; float gl = 0, gs = 0.5f; uint8_t gc = 0; int64_t hold = 0; };
    struct Slot {
        std::unique_ptr<audio::engine::PolyphonicSampler> smp;
        std::shared_ptr<const audio::bank::MappedSoundBank> bank;
        std::vector<Ev> evs;
        bool live = false;   // a joué depuis le dernier silence
    };
    std::array<Slot, Audio::kMaxTracks + 1> slots;  // dernier : aperçus (bibliothèque, piano sans piste)
    audio::engine::TelemetryTripleBuffer telem;
    std::array<float, Audio::kMaxFrames> L{}, R{};
};

// ------------------------------------------------------------------ plug-ins (CLAP, VST3)
struct Audio::PlugRt {
    struct PEv { int64_t at; uint8_t st, d1, d2; };
    std::array<PEv, 2048> q{};          // événements en attente (trame relative au bloc courant)
    size_t n = 0;
    std::array<plug::Ev, 1024> blk{};   // événements du bloc, triés
    std::array<float, Audio::kMaxFrames> L{}, R{};
    std::array<float, Audio::kMaxFrames> dL{}, dR{};   // son direct (dosage des effets insérés)
    plug::Instance* cur = nullptr;
    bool push(int64_t at, uint8_t st, uint8_t d1, uint8_t d2) {
        if (n >= q.size()) return false;
        q[n++] = {at, st, d1, d2};
        return true;
    }
};

void Audio::plugNote(int track, int midi, int vel, uint32_t delay, int64_t holdFrames) {
    if (!prt_ || track < 0 || track >= kMaxTracks) return;
    auto& P = (*prt_)[size_t(track)];
    if (P.n + 2 > P.q.size()) return;
    uint8_t m = uint8_t(std::clamp(midi, 0, 127)), v = uint8_t(std::clamp(vel, 1, 127));
    P.push(int64_t(delay), 0x90, m, v);
    P.push(int64_t(delay) + std::max<int64_t>(1, holdFrames), 0x80, m, 0);
}

void Audio::plugMidi(int track, uint8_t st, uint8_t d1, uint8_t d2, uint32_t delay) {
    if (!prt_ || track < 0 || track >= kMaxTracks) return;
    (*prt_)[size_t(track)].push(int64_t(delay), st, d1, d2);
}

void Audio::renderPlugins(const Snapshot* s, float* out, uint32_t frames, float* tl, const plug::Transport& tp) {
    if (!prt_ || !s) return;
    int nTr = std::min<int>(int(s->tracks.size()), kMaxTracks);
    for (int t = 0; t < nTr; ++t) {
        const auto& tr = s->tracks[size_t(t)];
        auto& P = (*prt_)[size_t(t)];
        plug::Instance* inst = tr.plug.get();
        if (inst != P.cur) {   // autre plug-in sur la piste : notes de l'ancien abandonnées (pas au premier bloc)
            if (P.cur) P.n = 0;
            P.cur = inst;
        }
        if (!inst) continue;
        // événements du bloc : triés (note-off avant note-on à la même trame)
        std::sort(P.q.begin(), P.q.begin() + long(P.n), [](auto& a, auto& b) {
            return a.at < b.at || (a.at == b.at && (a.st & 0xF0) == 0x80 && (b.st & 0xF0) != 0x80);
        });
        uint32_t nb = 0;
        size_t keep = 0;
        for (size_t i = 0; i < P.n; ++i) {
            auto& e = P.q[i];
            if (e.at < int64_t(frames) && nb < P.blk.size()) P.blk[nb++] = {uint32_t(std::max<int64_t>(0, e.at)), e.st, e.d1, e.d2};
            else { P.q[keep] = e; P.q[keep].at -= frames; ++keep; }
        }
        P.n = keep;
        inst->process(P.blk.data(), nb, P.L.data(), P.R.data(), frames, offline_, &tp);
        float* dst = tr.bus ? tbuf_.data() + size_t(t) * kMaxFrames * 2 : out;
        float peak = 0;
        for (uint32_t i = 0; i < frames; ++i) {
            float l = P.L[i] * tr.gl, r = P.R[i] * tr.gr;
            if (!std::isfinite(l) || !std::isfinite(r)) { l = r = 0; }   // plug-in défaillant : pas de NaN dans le mixage
            dst[2 * i] += l;
            dst[2 * i + 1] += r;
            peak = std::max(peak, std::max(std::fabs(l), std::fabs(r)));
        }
        tl[t] = std::max(tl[t], peak);
    }
}

// ======================================================================== lecteur de fichiers MIDI
// Canaux 0–15 : morceau ; 16 : entrée de l'élève. Notes du moteur interne étiquetées (Voice::live) pour le
// relâchement : 1000 + canal × 128 + note. Pédale de sustain (CC64) gérée ici pour les voix internes, par
// l'échantillonneur pour les banques .sqbank.
struct Audio::FileRt {
    static constexpr int kIn = 16;
    std::shared_ptr<MidiSong> song;
    double pos = 0;                  // position en échantillons du fichier (avant mise à l'échelle du tempo)
    size_t next = 0;
    audio::quest::WaitForNote quest;
    std::array<bool, 17> sus{};
    std::array<audio::quest::NoteMask, 17> down{}, sounding{};
    std::shared_ptr<const std::string> inInst;   // instrument de l'entrée (catalogue)
    std::unique_ptr<audio::engine::PolyphonicSampler> inSmp;   // non utilisé pour l'instant (instruments internes)
    // événements datés des échantillonneurs du bloc courant
    struct BEv { uint32_t at; uint8_t ch, st, d1, d2; };
    std::array<BEv, 2048> bev{};
    size_t nbev = 0;
    std::array<float, Audio::kMaxFrames> L{}, R{};
    bool chordDirty = true;
    char chord[32] = {};
    uint32_t inCount = 0;
    int8_t key = 0;
    bool wasPlaying = false;
    static int tag(int ch, uint8_t n) { return 1000 + ch * 128 + n; }
};

// Smart Controls → jeu des voix échantillonnées. Au-dessus du réglage par défaut on ajoute (vibrato, souffle) ;
// attaque, relâchement et résonance s'allongent ou se raccourcissent autour de la valeur enregistrée.
static void hdExpression(const std::string& inst, const std::string& key, float v, float def, audio::engine::Expression& e) {
    const float up = std::clamp((v - def) / std::max(0.05f, 1 - def), 0.f, 1.f);
    if (key == "atk") e.attackMs = 2 + 900 * up * up;
    else if (key == "rel" || key == "sus") e.releaseScale *= std::pow(4.f, (v - def) / 0.5f);
    else if (key == "breath") e.breath = 0.05f + 0.6f * up;
    else if (key == "musette") { e.musette = std::clamp(v * 1.4f, 0.f, 1.f); e.musetteCents = 6 + 14 * v; }
    else if (key == "vib") {
        if (inst == "accordion") { e.tremDepth = 0.45f * v * v; e.tremHz = 4 + 3 * v; }   // soufflet : trémolo d'amplitude
        else {
            // enregistrements sans vibrato (cuivres) : profondeur absolue ; avec vibrato enregistré : seulement l'ajout
            const bool recorded = inst != "trumpet" && inst != "trombone" && inst != "brass";
            e.vibCents = recorded ? 35 * up : 30 * v;
            e.vibHz = 5 + 1.2f * v;
        }
    }
}

void Audio::bankNote(int slot, const std::shared_ptr<const void>& bankV, int midi, int vel, uint32_t delay, int64_t holdFrames, float gl, float gs, uint8_t gc) {
    auto bank = std::static_pointer_cast<const audio::bank::MappedSoundBank>(bankV);
    if (!bank || !brt_) return;
    if (slot < 0 || slot > kMaxTracks) slot = kMaxTracks;
    auto& S = brt_->slots[size_t(slot)];
    if (!S.smp) {
        S.smp = std::make_unique<audio::engine::PolyphonicSampler>();
        S.smp->setSampleRate(kRate);
    }
    if (S.bank != bank) {
        S.smp->allNotesOff();
        S.smp->setSoundBank(bank.get(), 0);
        S.bank = bank;
    }
    if (S.evs.size() > 4096) return;
    uint8_t n = uint8_t(std::clamp(midi, 0, 127)), v = uint8_t(std::clamp(vel, 1, 127));
    S.evs.push_back({int64_t(delay), n, v, true, gl, gs, gc, std::max<int64_t>(1, holdFrames)});
    S.evs.push_back({int64_t(delay) + std::max<int64_t>(1, holdFrames), n, 0, false});
    S.live = true;
}

void Audio::renderBanks(const Snapshot* s, float* out, uint32_t frames, float* tl, float* (*tbuf)(void*, int), void* ctx) {
    if (!brt_) return;
    int tt = telemTrack_.load();
    for (int slot = 0; slot <= kMaxTracks; ++slot) {
        auto& S = brt_->slots[size_t(slot)];
        if (!S.smp || !S.live) continue;
        float gl = 0.8f, gr = 0.8f;
        float* dst = out;
        S.smp->setExpression(s && slot < kMaxTracks && slot < int(s->tracks.size()) ? s->tracks[size_t(slot)].hx : audio::engine::Expression{});
        if (s && slot < kMaxTracks && slot < int(s->tracks.size())) {
            gl = s->tracks[size_t(slot)].gl;
            gr = s->tracks[size_t(slot)].gr;
            if (s->tracks[size_t(slot)].bus) dst = tbuf(ctx, slot);
        }
        std::sort(S.evs.begin(), S.evs.end(), [](auto& a, auto& b) { return a.at < b.at || (a.at == b.at && !a.on && b.on); });
        uint32_t cur = 0;
        size_t ei = 0;
        float peak = 0;
        while (cur < frames) {
            while (ei < S.evs.size() && S.evs[ei].at <= int64_t(cur)) {
                auto& e = S.evs[ei++];
                if (e.on && e.gl != 0) S.smp->noteOnGlide(e.note, e.vel, e.gl, e.gs, e.gc, e.hold);   // glissement (slide, bend)
                else if (e.on) S.smp->noteOn(e.note, e.vel);
                else S.smp->noteOff(e.note);
            }
            uint32_t next = frames;
            if (ei < S.evs.size() && S.evs[ei].at < int64_t(frames)) next = uint32_t(S.evs[ei].at);
            uint32_t n = next - cur;
            if (n) {
                S.smp->processAudio(std::span<float>(brt_->L.data(), n), std::span<float>(brt_->R.data(), n));
                for (uint32_t i = 0; i < n; ++i) {
                    float l = brt_->L[i] * gl, r = brt_->R[i] * gr;
                    dst[2 * (cur + i)] += l;
                    dst[2 * (cur + i) + 1] += r;
                    peak = std::max(peak, std::max(std::fabs(l), std::fabs(r)));
                }
            }
            cur = next;
        }
        // événements restants : décalés vers le prochain bloc
        S.evs.erase(S.evs.begin(), S.evs.begin() + long(ei));
        for (auto& e : S.evs) e.at -= frames;
        if (slot < kMaxTracks) tl[slot] = std::max(tl[slot], peak);
        if (slot == (tt >= 0 ? tt : kMaxTracks)) {
            auto& f = brt_->telem.writeBuffer();
            S.smp->fillTelemetry(f);
            if (frt_) {   // accord reconnu et armure du lecteur de fichiers MIDI
                std::memcpy(f.detectedChord, frt_->chord, sizeof(f.detectedChord));
                f.keySignature = frt_->key;
            }
            f.peakLeft = peak;
            f.peakRight = peak;
            brt_->telem.publish();
        }
        if (S.evs.empty() && peak == 0) {
            audio::engine::EngineTelemetryFrame f;
            S.smp->fillTelemetry(f);
            if (f.activeCount == 0) S.live = false;
        }
    }
}

Audio::BankTelemetry Audio::bankTelemetry() {
    BankTelemetry r;
    if (!brt_) return r;
    audio::engine::EngineTelemetryFrame f;
    brt_->telem.snapshot(f);
    r.active = int(f.activeCount);
    r.peakL = f.peakLeft;
    r.peakR = f.peakRight;
    for (size_t i = 0; i < 64; ++i) { r.env[i] = f.voices[i].env; r.note[i] = f.voices[i].active ? f.voices[i].note : -1; }
    return r;
}

Audio::MidiSong::MidiSong() = default;
Audio::MidiSong::~MidiSong() = default;

void Audio::fileLoad(std::shared_ptr<MidiSong> song) {
    if (song)
        for (int c = 0; c < 16; ++c)
            if (song->bank[size_t(c)] && !song->smp[size_t(c)]) {
                auto bk = std::static_pointer_cast<const audio::bank::MappedSoundBank>(song->bank[size_t(c)]);
                auto smp = std::make_unique<audio::engine::PolyphonicSampler>();
                smp->setSampleRate(kRate);
                smp->setSoundBank(bk.get(), 0);
                song->smp[size_t(c)] = std::move(smp);
            }
    if (song)
        for (auto& i : song->inst)
            if (const Instrument* in = catalog().inst(i); in && !in->pack.empty()) bank().want(in->pack);
    std::lock_guard<std::mutex> l(fileMu_);
    filePending_ = std::move(song);
    fileSet_ = true;
}

void Audio::setInputInstrument(const std::string& inst) {
    if (const Instrument* in = catalog().inst(inst); in && !in->pack.empty()) bank().want(in->pack);
    auto p = std::make_shared<const std::string>(inst);
    std::lock_guard<std::mutex> l(fileMu_);
    inInstPending_ = std::move(p);
    inInstSet_ = true;
}

void Audio::studentInput(uint8_t st, uint8_t d1, uint8_t d2, bool audible) {
    uiInRing_.push(uint32_t(st) | uint32_t(d1) << 8 | uint32_t(d2) << 16 | (audible ? 1u << 24 : 0u));
}

Audio::FileTelem Audio::fileTelemetry() {
    FileTelem t;
    fileTelem_.snapshot(t);
    std::shared_ptr<MidiSong> old;
    {
        std::lock_guard<std::mutex> l(fileMu_);
        if (!fileSet_) old = std::move(fileOld_);   // ancien morceau rendu par le fil audio : libéré ici
    }
    return t;
}

void Audio::fileNote(int ch, uint8_t n, uint8_t vel, uint32_t delay, const Snapshot* s, float bpm) {
    auto& F = *frt_;
    MidiSong* song = F.song.get();
    if (ch < 16 && song && song->smp[size_t(ch)]) {
        if (F.nbev < F.bev.size()) F.bev[F.nbev++] = {delay, uint8_t(ch), 0x90, n, vel};
    } else {
        static const Snapshot empty{};
        const std::string* inst = ch == FileRt::kIn ? F.inInst.get() : song ? &song->inst[size_t(ch)] : nullptr;
        if (!inst || inst->empty()) return;
        // relance d'une note déjà tenue : relâche la précédente
        for (auto& v : *voices_)
            if (v.kind != VKind::Off && v.live == FileRt::tag(ch, n) && !v.released) { v.released = true; v.live = -1; }
        startNote(s ? *s : empty, -3, *inst, n, vel, 0, 3600, delay, bpm, ch == 9 ? -1 : FileRt::tag(ch, n));
    }
    F.down[size_t(ch)].set(n);
    F.sounding[size_t(ch)].set(n);
    F.chordDirty = true;
}

void Audio::fileOff(int ch, uint8_t n, uint32_t delay) {
    auto& F = *frt_;
    F.down[size_t(ch)].clear(n);
    MidiSong* song = F.song.get();
    if (ch < 16 && song && song->smp[size_t(ch)]) {
        if (F.nbev < F.bev.size()) F.bev[F.nbev++] = {delay, uint8_t(ch), 0x80, n, 0};
        if (!F.sus[size_t(ch)]) F.sounding[size_t(ch)].clear(n);
    } else if (!F.sus[size_t(ch)]) {
        for (auto& v : *voices_)
            if (v.kind != VKind::Off && v.live == FileRt::tag(ch, n) && !v.released) {
                // relâchement différé à l'intérieur du bloc
                v.hold = std::min<int64_t>(v.hold, int64_t(delay) - int64_t(v.delay) + 1);
                if (v.hold <= 0) v.released = true;
                v.live = -1;
            }
        F.sounding[size_t(ch)].clear(n);
    }
    F.chordDirty = true;
}

void Audio::fileAllOff() {
    auto& F = *frt_;
    for (auto& v : *voices_)
        if (v.kind != VKind::Off && v.live >= 1000 && v.live < 1000 + 16 * 128) { v.released = true; v.live = -1; }
    for (int c = 0; c < 16; ++c) {
        F.sus[size_t(c)] = false;
        F.down[size_t(c)] = {};
        F.sounding[size_t(c)] = {};
    }
    if (F.song)
        for (auto& smp : F.song->smp)
            if (smp) smp->allNotesOff();
    F.nbev = 0;
    F.chordDirty = true;
}

void Audio::renderFile(const Snapshot* s, float* out, uint32_t frames, float bpm) {
    if (!frt_) return;
    auto& F = *frt_;
    const bool midiExt = midiExt_.load();
    // morceau / instrument d'entrée : échange sous verrou essayé (aucune libération ici)
    {
        std::unique_lock<std::mutex> l(fileMu_, std::try_to_lock);
        if (l.owns_lock()) {
            if (fileSet_ && !fileOld_) {
                fileAllOff();
                bool same = F.song && filePending_ && F.song->seq == filePending_->seq;
                fileOld_ = std::move(F.song);
                F.song = std::move(filePending_);
                fileSet_ = false;
                if (F.song) F.quest.setGroups(F.song->groups);
                if (!same) { F.pos = 0; F.next = 0; }
                else if (F.song) { F.next = F.song->seq->indexAtSample(uint64_t(F.pos)); F.quest.seek(uint64_t(F.pos)); }
            }
            if (inInstSet_) { F.inInst.swap(inInstPending_); inInstSet_ = false; }
        }
    }
    MidiSong* song = F.song.get();
    const audio::midi::SmfSequence* seq = song ? song->seq.get() : nullptr;
    F.nbev = 0;

    // entrée de l'élève (MIDI In matériel puis clavier / souris)
    auto input = [&](uint32_t m) {
        uint8_t st = uint8_t(m), d1 = uint8_t(m >> 8) & 0x7F, d2 = uint8_t(m >> 16) & 0x7F, t = st & 0xF0;
        const bool audible = (m >> 24) & 1u;   // déjà joué par le piano à l'écran : analyse seulement
        ++F.inCount;
        if (midiExt && midiThru && !audible) pushMidi(frameCount_, st, d1, d2);
        // piste sélectionnée jouée par un plug-in : tout le flux MIDI lui est confié (notes, pédale, pitch-bend…)
        int lt = liveTrack.load(std::memory_order_relaxed);
        bool toPlug = !audible && s && lt >= 0 && lt < int(s->tracks.size()) && lt < kMaxTracks && s->tracks[size_t(lt)].plug;
        if (toPlug) plugMidi(lt, st, d1, d2, 0);
        if (audible || toPlug) {
            if (t == 0x90 && d2 > 0) {
                F.down[FileRt::kIn].set(d1);
                F.sounding[FileRt::kIn].set(d1);
                if (seq && fileWait_) F.quest.noteOn(d1, frameCount_, kRate);
            } else if (t == 0x80 || t == 0x90) {
                F.down[FileRt::kIn].clear(d1);
                F.sounding[FileRt::kIn].clear(d1);
                F.quest.noteOff(d1);
            }
            F.chordDirty = true;
            return;
        }
        if (t == 0x90 && d2 > 0) {
            fileNote(FileRt::kIn, d1, d2, 0, s, bpm);
            if (seq && fileWait_ && F.quest.noteOn(d1, frameCount_, kRate)) { /* pas validé : la lecture repart */ }
        } else if (t == 0x80 || t == 0x90) {
            fileOff(FileRt::kIn, d1, 0);
            F.quest.noteOff(d1);
        } else if (t == 0xB0 && d1 == 64) {
            bool on = d2 >= 64;
            if (F.sus[FileRt::kIn] && !on) {
                F.sus[FileRt::kIn] = false;
                for (int n = 0; n < 128; ++n)
                    if (F.sounding[FileRt::kIn].has(uint8_t(n)) && !F.down[FileRt::kIn].has(uint8_t(n))) fileOff(FileRt::kIn, uint8_t(n), 0);
            }
            F.sus[FileRt::kIn] = on;
        }
    };
    uint32_t m;
    while (midiInRing_.pop(m)) {
        if (recCapture.load(std::memory_order_relaxed) && !recRing_.push({m, pos_.load()})) midiDrops_.fetch_add(1);
        input(m);
    }
    while (uiInRing_.pop(m)) input(m);

    int64_t sk = fileSeek_.exchange(-1);
    if (sk >= 0 && seq) {
        fileAllOff();
        F.pos = double(sk);
        F.next = seq->indexAtSample(uint64_t(sk));
        F.quest.seek(uint64_t(sk));
    }
    bool playing = filePlaying_.load() && seq;
    if (F.wasPlaying && !playing) fileAllOff();
    if (playing && !F.wasPlaying && seq && midiExt) {   // programmes initiaux des canaux externes
        auto prog = seq->initialPrograms();
        for (int c = 0; c < 16; ++c)
            if (song->ext[size_t(c)] && prog[size_t(c)] >= 0) pushMidi(frameCount_, uint8_t(0xC0 | c), uint8_t(prog[size_t(c)]), 0);
    }
    F.wasPlaying = playing;

    bool waiting = false;
    if (playing) {
        const double tempo = std::clamp(double(fileTempo_.load()), 0.30, 1.50);
        const bool wait = fileWait_.load();
        const bool loop = fileLoop_.load();
        const double la = double(fileLoopA_.load()), lb = double(fileLoopB_.load());
        const auto& evs = seq->events;
        uint32_t done = 0;
        int guard = 0;
        while (done < frames && guard++ < 64) {
            double target = F.pos + double(frames - done) * tempo;
            bool wrap = false;
            if (loop && lb > la && F.pos < lb && target >= lb) { target = lb; wrap = true; }
            if (wait) {
                uint64_t lim = F.quest.limit(uint64_t(target), frameCount_ + done);
                if (double(lim) < target) { target = std::max(F.pos, double(lim)); wrap = false; waiting = true; }
            }
            for (; F.next < evs.size() && double(evs[F.next].samplePos) < target; ++F.next) {
                const auto& e = evs[F.next];
                uint32_t d = done + uint32_t(std::clamp((double(e.samplePos) - F.pos) / tempo, 0.0, double(frames - done - 1)));
                int ch = e.channel();
                bool practiced = wait && song->practiceMask && ((song->practiceMask >> std::min<int>(e.track, 63)) & 1ull);
                if (song->ext[size_t(ch)] && midiExt) {
                    if (!practiced) pushMidi(frameCount_ + d, e.status, e.data1, e.data2);
                    continue;
                }
                if (practiced) continue;   // la main travaillée est jouée par l'élève
                if (e.isNoteOn()) fileNote(ch, e.data1, e.data2, d, s, bpm);
                else if (e.isNoteOff()) fileOff(ch, e.data1, d);
                else if ((e.status & 0xF0) == 0xB0) {
                    if (song->smp[size_t(ch)] && F.nbev < F.bev.size()) F.bev[F.nbev++] = {d, uint8_t(ch), e.status, e.data1, e.data2};
                    if (e.data1 == 64) {
                        bool on = e.data2 >= 64;
                        if (F.sus[size_t(ch)] && !on) {
                            F.sus[size_t(ch)] = false;
                            for (int n = 0; n < 128; ++n)
                                if (F.sounding[size_t(ch)].has(uint8_t(n)) && !F.down[size_t(ch)].has(uint8_t(n))) fileOff(ch, uint8_t(n), d);
                        }
                        F.sus[size_t(ch)] = on;
                    } else if (e.data1 == 120 || e.data1 == 123) {
                        for (int n = 0; n < 128; ++n)
                            if (F.sounding[size_t(ch)].has(uint8_t(n))) fileOff(ch, uint8_t(n), d);
                    }
                }
            }
            uint32_t used = waiting ? frames - done : uint32_t(std::clamp(std::ceil((target - F.pos) / tempo), 1.0, double(frames - done)));
            F.pos = target;
            done += used;
            if (wrap) {   // boucle A–B : notes coupées, retour au point A
                fileAllOff();
                F.pos = la;
                F.next = seq->indexAtSample(uint64_t(la));
                F.quest.seek(uint64_t(la));
            }
            if (waiting) break;
        }
        // fin du morceau
        if (!loop && F.next >= evs.size() && !waiting &&
            (evs.empty() || F.pos > double(evs.back().samplePos) + kRate)) {
            filePlaying_ = false;
            F.pos = 0;
            F.next = 0;
            F.quest.seek(0);
        }
    }

    // échantillonneurs .sqbank du morceau : rendu découpé aux instants des événements
    if (song) {
        std::sort(F.bev.begin(), F.bev.begin() + long(F.nbev), [](const FileRt::BEv& a, const FileRt::BEv& b) { return a.at < b.at; });
        for (int c = 0; c < 16; ++c) {
            auto* smp = song->smp[size_t(c)].get();
            if (!smp) continue;
            uint32_t cur = 0;
            size_t ei = 0;
            while (cur < frames) {
                for (; ei < F.nbev && F.bev[ei].at <= cur; ++ei) {
                    const auto& e = F.bev[ei];
                    if (e.ch != c) continue;
                    if (e.st == 0x90) smp->noteOn(e.d1, e.d2);
                    else if (e.st == 0x80) smp->noteOff(e.d1);
                    else smp->controlChange(e.d1, e.d2);
                }
                uint32_t nx = frames;
                for (size_t k = ei; k < F.nbev; ++k)
                    if (F.bev[k].ch == c) { nx = std::min(frames, std::max(cur + 1, F.bev[k].at)); break; }
                uint32_t n = nx - cur;
                smp->processAudio(std::span<float>(F.L.data(), n), std::span<float>(F.R.data(), n));
                for (uint32_t i = 0; i < n; ++i) {
                    out[2 * (cur + i)] += F.L[i] * 0.8f;
                    out[2 * (cur + i) + 1] += F.R[i] * 0.8f;
                }
                cur = nx;
            }
        }
    }

    // analyse harmonique des notes qui sonnent (morceau, hors batterie, + élève)
    audio::quest::NoteMask all;
    for (int c = 0; c < 17; ++c)
        if (c != 9) { all.w[0] |= F.sounding[size_t(c)].w[0]; all.w[1] |= F.sounding[size_t(c)].w[1]; }
    uint64_t tick = seq ? seq->sampleToTick(uint64_t(F.pos)) : 0;
    int8_t key = 0;
    bool minor = false;
    if (seq) {
        key = seq->keyAtTick(tick);
        for (const auto& k : seq->keySigs)
            if (k.tick <= tick) minor = k.minor;
    }
    F.key = key;
    if (F.chordDirty) {
        uint8_t notes[128];
        size_t nn = 0;
        for (int n = 0; n < 128; ++n)
            if (all.has(uint8_t(n))) notes[nn++] = uint8_t(n);
        auto a = audio::theory::analyzeChord(std::span<const uint8_t>(notes, nn), key);
        // note étrangère de la mélodie (passage, broderie) : accord de l'accompagnement sans la note la plus aiguë
        if (!a.valid && nn >= 4) a = audio::theory::analyzeChord(std::span<const uint8_t>(notes, nn - 1), key);
        std::memcpy(F.chord, a.valid ? a.name : "", a.valid ? sizeof(F.chord) : 1);
        F.chord[sizeof(F.chord) - 1] = 0;
        F.chordDirty = false;
    }

    auto& t = fileTelem_.writeBuffer();
    t.sample = uint64_t(F.pos);
    t.tick = tick;
    t.loaded = seq != nullptr;
    t.playing = playing && filePlaying_.load();
    t.waiting = waiting;
    const auto* exp = F.quest.expected();
    t.expected = exp ? *exp : audio::quest::NoteMask{};
    t.held = F.quest.held();
    t.wrong = F.quest.wrongHeld();
    t.sounding = all;
    t.stats = F.quest.stats();
    t.step = uint32_t(F.quest.stepIndex());
    t.steps = uint32_t(F.quest.stepCount());
    std::memcpy(t.chord, F.chord, sizeof(t.chord));
    t.keySig = key;
    t.keyMinor = minor;
    t.inCount = F.inCount;
    fileTelem_.publish();
}

Audio::~Audio() {
    shutdown();
    delete voices_;
}

bool Audio::allocate() {
    bank().index();
    catalog();
    voices_ = new std::vector<Voice>(160);
    brt_ = std::make_unique<BankRt>();
    for (auto& S : brt_->slots) {   // échantillonneurs créés d'avance : pas d'allocation dans le fil audio
        S.smp = std::make_unique<audio::engine::PolyphonicSampler>();
        S.smp->setSampleRate(kRate);
        S.evs.reserve(4100);
    }
    hd::init();                     // sons haute définition inclus dans l'exécutable
    for (auto& in : catalog().instruments)   // voix réelles : le nom ne parle plus de synthèse
        if (auto p = in.name.find(" (voix de synthèse)"); p != std::string::npos && hd::find(in.id)) in.name.erase(p);
    frt_ = std::make_unique<FileRt>();
    prt_ = std::make_unique<std::array<PlugRt, kMaxTracks>>();
    tbuf_.assign(size_t(kMaxTracks) * kMaxFrames * 2, 0.f);
    sendR_.assign(size_t(kMaxFrames) * 2, 0.f);
    sendD_.assign(size_t(kMaxFrames) * 2, 0.f);
    sendA_.assign(size_t(kMaxFrames) * 2, 0.f);
    strips_ = std::make_unique<std::array<strip::Strip, kMaxTracks>>();
    rev_ = std::make_unique<strip::Reverb<4>>();
    amb_ = std::make_unique<strip::Reverb<1>>();
    echo_ = std::make_unique<strip::Echo>();
    for (auto& c : chains_) c = std::make_unique<fx::Chain>();
    return true;
}

bool Audio::init() {
    allocate();
    auto* dev = new ma_device;
    ma_device_config cfg = ma_device_config_init(ma_device_type_playback);
    cfg.playback.format = ma_format_f32;
    cfg.playback.channels = 2;
    cfg.sampleRate = kRate;
    cfg.periodSizeInFrames = 512;
    cfg.dataCallback = dataCallback;
    cfg.pUserData = this;
    if (ma_device_init(nullptr, &cfg, dev) != MA_SUCCESS) {
        // pas de carte son (machine de test…) : périphérique nul pour que l'application fonctionne
        ma_backend nullb = ma_backend_null;
        ma_context* ctx = new ma_context;
        if (ma_context_init(&nullb, 1, nullptr, ctx) != MA_SUCCESS || ma_device_init(ctx, &cfg, dev) != MA_SUCCESS) {
            delete dev;
            return false;
        }
    }
    backend_ = ma_get_backend_name(dev->pContext->backend);
    if (ma_device_start(dev) != MA_SUCCESS) {
        ma_device_uninit(dev);
        delete dev;
        return false;
    }
    device_ = dev;
    ok_ = true;
    bank().want("drums");
    bank().want("piano");
    return true;
}

static void micCallback(ma_device* d, void* out, const void* in, ma_uint32 frames) {
    (void)out;
    static_cast<Audio*>(d->pUserData)->micPush(static_cast<const float*>(in), frames);
}

void Audio::micPush(const float* in, uint32_t frames) {
    if (!in) return;
    size_t w = ringW_.load(std::memory_order_relaxed), n = ring_.size();
    float pk = 0;
    for (uint32_t i = 0; i < frames; ++i) {
        ring_[(w + i) & (n - 1)] = in[i];
        pk = std::max(pk, std::fabs(in[i]));
    }
    ringW_.store(w + frames, std::memory_order_release);
    micLv_ = std::max(pk, micLv_.load() * 0.92f);
    if (rec_) {
        std::lock_guard<std::mutex> l(recMu_);
        recBuf_.insert(recBuf_.end(), in, in + frames);
        recN_ = recBuf_.size();
    }
}

bool Audio::micStart() {
    if (mic_) return true;
    auto* dev = new ma_device;
    ma_device_config cfg = ma_device_config_init(ma_device_type_capture);
    cfg.capture.format = ma_format_f32;
    cfg.capture.channels = 1;
    cfg.sampleRate = kRate;
    cfg.periodSizeInFrames = 512;
    cfg.dataCallback = micCallback;
    cfg.pUserData = this;
    if (ma_device_init(nullptr, &cfg, dev) != MA_SUCCESS) {
        delete dev;
        micErr_ = "Aucun micro disponible (vérifiez qu'un micro est branché et autorisé dans les paramètres de confidentialité).";
        return false;
    }
    if (ma_device_start(dev) != MA_SUCCESS) {
        ma_device_uninit(dev);
        delete dev;
        micErr_ = "Le micro n'a pas pu démarrer.";
        return false;
    }
    micErr_.clear();
    mic_ = dev;
    return true;
}

void Audio::micStop() {
    if (!mic_) return;
    rec_ = false;
    auto* dev = static_cast<ma_device*>(mic_);
    ma_device_uninit(dev);
    delete dev;
    mic_ = nullptr;
    micLv_ = 0;
}

size_t Audio::micRecent(float* dst, size_t n) const {
    size_t w = ringW_.load(std::memory_order_acquire), N = ring_.size();
    n = std::min(n, std::min(N, w));
    for (size_t i = 0; i < n; ++i) dst[i] = ring_[(w - n + i) & (N - 1)];
    return n;
}

void Audio::recStart() {
    std::lock_guard<std::mutex> l(recMu_);
    recBuf_.clear();
    recN_ = 0;
    rec_ = true;
}

std::vector<float> Audio::recStop() {
    rec_ = false;
    std::lock_guard<std::mutex> l(recMu_);
    std::vector<float> r;
    r.swap(recBuf_);
    recN_ = 0;
    return r;
}

// ------------------------------------------------------------------ prises audio (WAV mono 16 bits)
std::string Audio::decodeFileMono(const std::string& path, std::vector<float>& out) {
    out.clear();
    std::string d;
    if (!readFile(path, d) || d.empty()) return "fichier illisible";
    ma_decoder_config cfg = ma_decoder_config_init(ma_format_f32, 1, kRate);
    ma_decoder dec;
    if (ma_decoder_init_memory(d.data(), d.size(), &cfg, &dec) != MA_SUCCESS) return "format non pris en charge (WAV, MP3 ou FLAC attendu)";
    float buf[4096];
    for (;;) {
        ma_uint64 got = 0;
        if (ma_decoder_read_pcm_frames(&dec, buf, 4096, &got) != MA_SUCCESS || got == 0) break;
        out.insert(out.end(), buf, buf + got);
        if (out.size() > size_t(kRate) * 60 * 20) break;   // 20 minutes au plus
    }
    ma_decoder_uninit(&dec);
    return out.empty() ? "aucun échantillon audio" : "";
}

std::string Audio::clipDir() { return joinPath(dataDir(), "audio"); }

std::string Audio::saveClip(const std::vector<float>& pcm) {
    static int seq = 0;
    char name[64];
    std::snprintf(name, sizeof name, "prise-%lld-%d.wav", static_cast<long long>(std::time(nullptr)), ++seq);
    std::string d;
    uint32_t n = uint32_t(pcm.size()), bytes = n * 2;
    auto u32 = [&](uint32_t v) { for (int i = 0; i < 4; ++i) d += char((v >> (8 * i)) & 0xff); };
    auto u16 = [&](uint16_t v) { d += char(v & 0xff); d += char(v >> 8); };
    d += "RIFF"; u32(36 + bytes); d += "WAVEfmt "; u32(16); u16(1); u16(1); u32(kRate); u32(kRate * 2); u16(2); u16(16);
    d += "data"; u32(bytes);
    for (float x : pcm) {
        int v = int(std::lround(std::clamp(x, -1.f, 1.f) * 32767));
        u16(uint16_t(int16_t(v)));
    }
    makeDirs(clipDir());
    writeFile(joinPath(clipDir(), name), d);
    return name;
}

bool Audio::saveClipAs(const std::string& name, const std::vector<float>& pcm) {
    if (name.empty() || name.find('/') != std::string::npos || name.find('\\') != std::string::npos) return false;
    std::string d;
    uint32_t n = uint32_t(pcm.size()), bytes = n * 2;
    auto u32 = [&](uint32_t v) { for (int i = 0; i < 4; ++i) d += char((v >> (8 * i)) & 0xff); };
    auto u16 = [&](uint16_t v) { d += char(v & 0xff); d += char(v >> 8); };
    d += "RIFF"; u32(36 + bytes); d += "WAVEfmt "; u32(16); u16(1); u16(1); u32(kRate); u32(kRate * 2); u16(2); u16(16);
    d += "data"; u32(bytes);
    for (float x : pcm) u16(uint16_t(int16_t(int(std::lround(std::clamp(x, -1.f, 1.f) * 32767)))));
    makeDirs(clipDir());
    return writeFile(joinPath(clipDir(), name), d);
}

void Audio::previewClip(std::shared_ptr<const std::vector<float>> pcm, bool loop) {
    std::lock_guard<std::mutex> l(prevMu_);
    prevPending_ = std::move(pcm);
    prevLoopPending_ = loop;
    prevSet_ = true;
    prevOn_ = prevPending_ != nullptr;
}
void Audio::stopPreview() { previewClip(nullptr); }

std::shared_ptr<const std::vector<float>> Audio::clip(const std::string& name) {
    static std::mutex mu;
    static std::map<std::string, std::shared_ptr<const std::vector<float>>> cache;
    std::lock_guard<std::mutex> l(mu);
    auto it = cache.find(name);
    if (it != cache.end()) return it->second;
    std::string d;
    if (name.find('/') != std::string::npos || name.find('\\') != std::string::npos || !readFile(joinPath(clipDir(), name), d) || d.size() < 44) return nullptr;
    // WAV PCM 16 bits (mono ou stéréo) : on cherche le bloc « data »
    auto rd16 = [&](size_t o) { return uint16_t(uint8_t(d[o]) | (uint8_t(d[o + 1]) << 8)); };
    auto rd32 = [&](size_t o) { return uint32_t(rd16(o)) | (uint32_t(rd16(o + 2)) << 16); };
    int ch = rd16(22);
    size_t o = 12;
    auto v = std::make_shared<std::vector<float>>();
    while (o + 8 <= d.size()) {
        uint32_t sz = rd32(o + 4);
        if (d.compare(o, 4, "data") == 0) {
            size_t n = std::min<size_t>(sz, d.size() - o - 8) / 2 / size_t(std::max(1, ch));
            v->resize(n);
            for (size_t i = 0; i < n; ++i) (*v)[i] = float(int16_t(rd16(o + 8 + i * 2 * size_t(ch)))) / 32768.f;
            break;
        }
        o += 8 + sz + (sz & 1);
    }
    cache[name] = v;
    return v;
}

void Audio::shutdown() {
    micStop();
    if (device_) {
        auto* dev = static_cast<ma_device*>(device_);
        ma_device_uninit(dev);
        delete dev;
        device_ = nullptr;
    }
    ok_ = false;
}

void Audio::update(const Project& p) {
    auto s = std::make_shared<Snapshot>();
    s->bpm = std::max(20.0, p.bpm);
    s->loopOn = p.loopOn && p.loopE > p.loopS + 0.01;
    s->loopS = p.loopS;
    s->loopE = p.loopE;
    s->bar = p.barBeats();
    s->master = p.masterVol;
    for (auto& v : montage::voltas(p))
        if (s->nrep < 8) s->reps[s->nrep++] = {v.s, v.e, v.v1};
    bool anySolo = false;
    for (auto& t : p.tracks) anySolo = anySolo || t.solo;
    double end = 0;
    const auto adj = montage::adjusts(p);   // calques de réglage (transposition, vélocité) non destructifs
    for (size_t ti = 0; ti < p.tracks.size() && ti < size_t(kMaxTracks); ++ti) {
        const Track& t = p.tracks[ti];
        Snapshot::Tr tr;
        tr.inst = t.inst;
        tr.audible = !t.mute && (!anySolo || t.solo);
        float pan = std::clamp(t.pan, -1.f, 1.f);
        if (t.extra.contains("midi") && t.extra["midi"].is_object() && t.extra["midi"].value("out", false) && t.kind != "audio") {
            tr.midiCh = std::clamp(t.extra["midi"].value("ch", 0), 0, 15);
            tr.midiProg = std::clamp(t.extra["midi"].value("prog", -1), -1, 127);
            tr.cc7 = uint8_t(std::clamp(int(std::lround(t.vol / 0.78f * 100)), 0, 127));
            tr.cc10 = uint8_t(std::clamp(int(std::lround((pan + 1) * 63.5f)), 0, 127));
        }
        float g = t.vol * t.vol * 1.6f;
        tr.gl = g * float(std::cos((pan + 1) * kPi / 4));
        tr.gr = g * float(std::sin((pan + 1) * kPi / 4));
        if (banks::isBank(t.inst)) tr.bank = banks::get(banks::bankName(t.inst));
        if (plug::isPluginKey(t.inst)) tr.plug = plugins::forTrack(t.id);
        else if (!tr.bank) tr.bank = hd::find(t.inst);   // son haute définition inclus (échantillons réels)
        if (t.extra.contains("fx")) {
            auto d = std::make_shared<fx::ChainDesc>(fx::fromJson(t.extra["fx"]));
            if (d->active()) { tr.fxHash = d->hash(); tr.fx = std::move(d); }
        }
        // égaliseur et automation
        if (t.extra.contains("eq")) tr.eq = autom::eqFromJson(t.extra["eq"]);
        tr.vol = t.vol;
        tr.pan = pan;
        if (t.extra.contains("auto"))
            for (auto& l : autom::fromJson(t.extra["auto"])) {
                if (!l.on || l.keys.empty()) continue;
                auto tg = autom::parseTarget(l.target);
                if (tg.kind == autom::Target::None) continue;
                if (tg.kind == autom::Target::Vol || tg.kind == autom::Target::Pan) tr.fader = true;
                if (tg.kind >= autom::Target::EqLow && tg.kind <= autom::Target::EqFreq) tr.eqOn = true;
                if (tg.kind == autom::Target::Strip) tr.stripAuto = true;
                tr.lanes.push_back({tg, std::move(l)});
            }
        tr.eqOn = tr.eqOn || tr.eq.on;
        // sons de la 1.6 : track.p (instrument) et track.fx (mixage)
        {
            const Instrument* ins = catalog().inst(t.inst);
            const json* pj = t.extra.contains("p") && t.extra["p"].is_object() ? &t.extra["p"] : nullptr;
            auto pv = [&](const char* k, float& out, float def) {
                out = pj && pj->contains(k) && (*pj)[k].is_number() ? (*pj)[k].get<float>() : def;
            };
            if (ins)
                for (auto& c : ins->ctl) {
                    float v;
                    pv(c.key.c_str(), v, c.def);
                    hdExpression(t.inst, c.key, v, c.def, tr.hx);
                    if (c.key == "bright") { tr.sp.bright = v; tr.sp.brightDef = c.def; }
                    else if (c.key == "trem") tr.sp.trem = v;
                    else if (c.key == "rot") tr.sp.rot = v;
                    else if (c.key == "drive") tr.sp.drive = v;
                    else if (c.key == "res") tr.sp.res = v;
                    else if (c.key == "rel") tr.relScale = std::pow(4.f, (v - c.def) / 0.5f);
                    else if (c.key == "atk") tr.atkScale = std::pow(6.f, (v - c.def) / 0.5f);
                    else if (c.key == "cut" && v < c.def - 0.01f) tr.sp.cut = std::min(tr.sp.cut, 0.35f + 0.65f * v);
                }
            // douceur de l'attaque (tous les instruments internes et sons HD) : 0 → attaque d'origine, 1 → 900 ms
            if (auto it = t.extra.find("soft"); it != t.extra.end() && it->is_number()) {
                const float sv = std::clamp(it->get<float>(), 0.f, 1.f);
                tr.softMs = sv > 0.005f ? 900.f * sv * sv : 0.f;
                if (tr.softMs > 0) tr.hx.attackMs = std::max(tr.hx.attackMs, tr.softMs);
            }
            if (t.extra.contains("fx") && t.extra["fx"].is_object()) {
                const json& f = t.extra["fx"];
                auto num = [&](const char* k, float def) { return f.contains(k) && f[k].is_number() ? std::clamp(f[k].get<float>(), 0.f, 1.f) : def; };
                tr.sp.rev = num("rev", 0);
                tr.sp.del = num("del", 0);
                tr.sp.amb = num("amb", 0);
                tr.sp.comp = num("comp", 0);
                tr.sp.cut = std::min(tr.sp.cut, num("cut", 1));
                if (f.contains("eq") && f["eq"].is_object()) {
                    const json& e = f["eq"];
                    tr.sp.lowcut = e.contains("lowcut") && e["lowcut"].is_number() ? e["lowcut"].get<float>() : 0;
                    // égaliseur au format de la 1.6 (−1…1, ×14 dB) quand la piste n'a pas d'égaliseur natif
                    if (!t.extra.contains("eq") && !tr.eq.on) {
                        auto ev = [&](const char* k, float d) { return e.contains(k) && e[k].is_number() ? e[k].get<float>() : d; };
                        tr.eq.low = ev("low", 0) * 14;
                        tr.eq.mid = ev("mid", 0) * 14;
                        tr.eq.high = ev("high", 0) * 14;
                        tr.eq.freq = 300 * std::pow(20.f, ev("midf", 0.5f));
                        tr.eq.on = std::fabs(tr.eq.low) + std::fabs(tr.eq.mid) + std::fabs(tr.eq.high) > 0.05f;
                        tr.eqOn = tr.eqOn || tr.eq.on;
                    }
                }
            }
        }
        if (tr.fader) tr.gl = tr.gr = 1;   // gain et panoramique appliqués après les effets (fader automatisé)
        tr.ins = plugins::insertsFor(t.id);
        tr.bus = tr.fx || tr.eqOn || tr.fader || tr.sp.active() || tr.sp.sends() || tr.stripAuto || !tr.ins.empty();
        s->tracks.push_back(tr);
        for (auto& r : t.regions)
            if (r.extra.contains("wav") && r.extra["wav"].is_string())
                if (auto pcm = clip(r.extra["wav"].get<std::string>())) {
                    double sb = r.extra.contains("bpm") && r.extra["bpm"].is_number() ? r.extra["bpm"].get<double>() : 0;
                    auto cp = montage::clipPitch(r);   // hauteur du clip : bande magnétique ou temps conservé
                    s->aregs.push_back({r.s, r.len, int(ti), pcm, sb, r.loop && r.ll > 0.01 && r.ll < r.len - 1e-6 ? r.ll : 0,
                                        std::pow(2.0, cp.semis / 12.0), cp.lockTempo});
                    end = std::max(end, r.s + r.len);
                }
        const Instrument* in = catalog().inst(t.inst);
        if (in && !in->pack.empty()) bank().want(in->pack);
        int pedSus = pedal::Off;
        bool pedSoft = false;
        if (t.extra.contains("pedal") && t.extra["pedal"].is_object()) {
            pedSus = std::clamp(t.extra["pedal"].value("sus", 0), 0, 3);
            pedSoft = t.extra["pedal"].value("soft", false);
        }
        for (auto& r : t.regions) {
            end = std::max(end, r.s + r.len);
            double inner = r.loop && r.ll > 0.01 ? r.ll : r.len;
            std::vector<Note> rn = regionNotes(p, r);
            // pédales de piano de la piste : sustain (notes prolongées jusqu'au relevé) et una corda (nuance adoucie)
            if (pedSus != pedal::Off) {
                double inner0 = r.loop && r.ll > 0.01 ? std::min(r.ll, r.len) : r.len;
                pedal::applySustain(rn, pedSus, p.barBeats(), inner0);
            }
            if (pedSoft)
                for (auto& n : rn) n.v = pedal::softVelocity(n.v);
            // voix de chœur : notes liées par des glissements doux et un léger fondu (désactivable : extra.legato = false)
            if (legato::isVoice(t.inst) && !(t.extra.contains("legato") && t.extra["legato"].is_boolean() && !t.extra["legato"].get<bool>())) {
                legato::Params lp;
                lp.bpm = p.bpm;
                legato::bind(rn, lp);
            }
            const int hand = montage::handMode(t);   // clé de Sol / clé de Fa seule (solo par portée)
            const bool pitched = !isDrummer(r) && !(in && in->drum);   // calques de réglage : pas de transposition des percussions
            for (double off = 0; off < r.len - 1e-9; off += inner) {
                for (auto& n : rn) {
                    double st = off + n.t;
                    if (n.t >= inner - 1e-9 || st >= r.len - 1e-9 || !montage::handPlays(hand, n.m)) continue;
                    double d = std::min(n.d, r.len - st);
                    int mm = n.m, vv = n.v;
                    if (!adj.empty()) montage::applyAdjust(adj, t.id, r.s + st, pitched, mm, vv);
                    s->evs.push_back({r.s + st, d, mm, vv, int(ti), n.gl, n.gs, n.gc});
                }
                if (!r.loop) break;
            }
        }
    }
    std::sort(s->evs.begin(), s->evs.end(), [](auto& a, auto& b) { return a.b < b.b; });
    s->end = end;
    std::lock_guard<std::mutex> l(snapMu_);
    snap_ = std::move(s);
}

std::vector<float> Audio::renderProject(const Project& src, const RenderJob& job) {
    std::vector<float> out;
    if (job.end <= job.start) return out;
    Project p = src;
    p.loopOn = false;
    if (job.solo >= 0)
        for (size_t i = 0; i < p.tracks.size(); ++i) { p.tracks[i].solo = int(i) == job.solo; p.tracks[i].mute = p.tracks[i].mute && int(i) != job.solo; }
    // échantillons nécessaires chargés avant le rendu (sinon notes muettes)
    {
        std::vector<std::string> packs = {"drums"};
        for (auto& t : p.tracks)
            if (const Instrument* in = catalog().inst(t.inst); in && !in->pack.empty()) packs.push_back(in->pack);
        for (int it = 0; it < 1500; ++it) {
            bool all = true;
            for (auto& k : packs) all = bank().want(k) && all;
            if (all) break;
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
    }
    Audio a;
    a.allocate();
    a.ok_ = true;
    a.offline_ = true;
    a.update(p);
    // plug-ins : l'export les prend en exclusivité (le temps réel rend du silence pendant ce temps)
    std::vector<std::shared_ptr<plug::Instance>> held;
    if (a.snap_)
        for (auto& t : a.snap_->tracks)
        {
            if (t.plug && std::find(held.begin(), held.end(), t.plug) == held.end()) { held.push_back(t.plug); t.plug->beginExclusive(); }
            for (auto& x : t.ins)
                if (x.inst && std::find(held.begin(), held.end(), x.inst) == held.end()) { held.push_back(x.inst); x.inst->beginExclusive(); }
        }
    struct Release {
        std::vector<std::shared_ptr<plug::Instance>>& h;
        ~Release() {
            std::vector<float> l(256), r(256);
            for (auto& x : h) {   // toutes notes coupées avant de rendre la main
                plug::Ev off[2] = {{0, 0xB0, 123, 0}, {0, 0xB0, 120, 0}};
                x->process(off, 2, l.data(), r.data(), 256, true);
                x->endExclusive();
            }
        }
    } rel{held};
    a.seekTo_ = job.start;
    a.playing_ = true;
    const double spb = 60.0 / std::max(20.0, p.bpm) * kRate;
    const size_t mainN = size_t(montage::playedLength(montage::voltas(p), job.start, job.end) * spb);   // reprises comprises
    const size_t tailN = job.tail ? size_t(job.tailMax * kRate) : 0;
    out.reserve((mainN + tailN) * 2);
    std::vector<float> blk(512 * 2);
    size_t done = 0, quiet = 0;
    while (done < mainN + tailN) {
        if (job.cancel && job.cancel->load()) return {};
        uint32_t n = uint32_t(std::min<size_t>(512, (done < mainN ? mainN : mainN + tailN) - done));
        if (done == mainN) a.playing_ = false;   // fin : plus de nouvelles notes, la résonance continue
        a.render(blk.data(), n);
        out.insert(out.end(), blk.begin(), blk.begin() + n * 2);
        done += n;
        if (done > mainN) {
            float pk = 0;
            for (uint32_t i = 0; i < n * 2; ++i) pk = std::max(pk, std::fabs(blk[i]));
            quiet = pk < 1e-4f ? quiet + n : 0;
            if (quiet > size_t(kRate) / 2) break;   // ½ s de silence : fin de la résonance
        }
        if (job.progress) job.progress->store(float(done) / float(mainN + tailN / 4 + 1));
    }
    if (job.tail == 2 && out.size() > mainN * 2) {
        // reboucler : la résonance s'ajoute au début, la durée reste celle de la boucle
        size_t extra = out.size() / 2 - mainN;
        for (size_t i = 0; i < extra * 2 && i < mainN * 2; ++i) out[i] += out[mainN * 2 + i];
        out.resize(mainN * 2);
    }
    if (job.progress) job.progress->store(1.f);
    return out;
}

void Audio::play() {
    if (!ok_) return;
    playing_ = true;
}
void Audio::stop() {
    playing_ = false;
}
void Audio::seek(double beat) { seekTo_ = std::max(0.0, beat); }

void Audio::audition(const std::string& inst, int midi, int vel, double seconds, int trackIndex) {
    std::shared_ptr<const void> bk;
    if (banks::isBank(inst)) bk = banks::get(banks::bankName(inst));
    else if (const Instrument* in = catalog().inst(inst); in && !in->pack.empty()) bank().want(in->pack);
    std::lock_guard<std::mutex> l(pendMu_);
    if (pending_.size() < 64) pending_.push_back({inst, midi, vel, seconds, trackIndex, 0, bk});
}

void Audio::liveOn(const std::string& inst, int midi, int vel, int trackIndex) {
    std::shared_ptr<const void> bk;
    if (banks::isBank(inst)) bk = banks::get(banks::bankName(inst));
    else if (const Instrument* in = catalog().inst(inst); in && !in->pack.empty()) bank().want(in->pack);
    std::lock_guard<std::mutex> l(pendMu_);
    if (pending_.size() < 64) pending_.push_back({inst, midi, vel, 0, trackIndex, 1, bk});
}

void Audio::liveOff(int midi) {
    std::lock_guard<std::mutex> l(pendMu_);
    if (pending_.size() < 64) pending_.push_back({"", midi, 0, 0, -1, 2, nullptr});
}

void Audio::panic() {
    std::lock_guard<std::mutex> l(pendMu_);
    if (pending_.size() < 64) pending_.push_back({"", -1, 0, 0, -1, 3, nullptr});
}

void Audio::playSeq(std::vector<SeqEv> evs, double bpm, double len, const std::string& inst, int countIn, bool loop) {
    auto q = std::make_shared<Seq>();
    std::sort(evs.begin(), evs.end(), [](auto& a, auto& b) { return a.b < b.b; });
    for (int i = 0; i < countIn; ++i) {  // décompte : clics avant le premier temps
        SeqEv c;
        c.b = i - countIn;
        c.kind = i == 0 ? 2 : 1;
        evs.insert(evs.begin() + i, c);
    }
    q->evs = std::move(evs);
    q->bpm = std::max(20.0, bpm);
    q->len = len;
    q->pos = -countIn;
    q->inst = inst;
    q->loop = loop;
    const Instrument* in = catalog().inst(inst);
    if (in && !in->pack.empty()) bank().want(in->pack);
    std::lock_guard<std::mutex> l(seqMu_);
    seqPending_ = q;
    seqStop_ = false;
    seqOn_ = true;
    seqBeat_ = -countIn;
    seqId_++;
}

void Audio::stopSeq() {
    std::lock_guard<std::mutex> l(seqMu_);
    seqPending_.reset();
    seqStop_ = true;
    seqOn_ = false;
}

void Audio::click(bool accent, uint32_t delay) {
    for (auto& v : *voices_)
        if (v.kind == VKind::Off) {
            v = Voice{};
            v.kind = VKind::Click;
            v.delay = delay;
            v.freq = accent ? 1760 : 1175;
            v.gain = accent ? 0.35f : 0.22f;
            v.env = 1;
            v.dec = 0.9985f;
            return;
        }
}

void Audio::startNote(const Snapshot& s, int track, const std::string& inst, int midi, int vel, double durBeats,
                      double durSeconds, uint32_t delay, float bpm, int liveTag, float gl, float gs, uint8_t gc) {
    if (banks::isBank(inst) || plug::isPluginKey(inst)) return;   // banque ou plug-in absent : silence plutôt qu'un son de remplacement
    if (const auto& hb = hd::find(inst)) {   // son haute définition (glissements compris) : échantillonneur de la piste ou des aperçus
        double sec = durSeconds > 0 ? durSeconds : durBeats * 60.0 / bpm;
        bankNote(track >= 0 && track < kMaxTracks ? track : kMaxTracks, hb, midi, vel, delay, int64_t(sec * kRate), gl, gs, gc);
        return;
    }
    Voice* slot = nullptr;
    for (auto& v : *voices_)
        if (v.kind == VKind::Off) { slot = &v; break; }
    if (!slot) {  // vole la voix la plus avancée dans son relâchement
        float best = 2;
        for (auto& v : *voices_)
            if (v.released && v.env < best) { best = v.env; slot = &v; }
        if (!slot) slot = &(*voices_)[0];
    }
    float relScale = 1, atkScale = 1, softMs = 0;
    if (track >= 0 && track < int(s.tracks.size())) {
        relScale = s.tracks[size_t(track)].relScale;
        atkScale = s.tracks[size_t(track)].atkScale;
        softMs = s.tracks[size_t(track)].softMs;
    }
    // Pédale / relâche / attaque de la piste (1.6) : temps multipliés (coefficients exponentiels)
    auto tune = [&](Voice& vv) {
        if (relScale != 1 && vv.rel < 1) vv.rel = std::pow(vv.rel, 1.f / relScale);
        if (atkScale != 1 && vv.att < 1) vv.att = vv.att / atkScale;
        if (softMs > 0.5f) { vv.sr = 0; vv.sStep = 1.f / (softMs * 0.001f * float(kRate)); }
    };
    Voice v;
    v.live = liveTag;
    v.track = track;
    v.delay = delay;
    double sec = durSeconds > 0 ? durSeconds : durBeats * 60.0 / bpm;
    v.hold = int64_t(sec * kRate);
    v.gl = gl;
    v.gs = gs;
    v.gc = gc;
    v.gTot = std::max<int64_t>(1, v.hold);
    float vel01 = std::clamp(vel / 127.f, 0.05f, 1.f);
    const Instrument* in = catalog().inst(inst);
    if (in && in->drum) {
        float pitch;
        const char* name = drumName(midi, inst, &pitch);
        const Zone* z = bank().drum(name, vel, rr_++);
        if (!z) return;
        v.kind = VKind::Sample;
        v.pcm = z->pcm.data();
        v.len = z->pcm.size();
        v.step = pitch;
        v.gl = 0;   // pas de glissement sur la batterie
        v.gain = 0.9f * vel01;
        v.env = 1;
        v.hold = int64_t(v.len);  // la batterie sonne jusqu'au bout
        v.live = -1;
        v.rel = 0.9990f;
        tune(v);
        *slot = v;
        return;
    }
    const Zone* z = in && !in->pack.empty() ? bank().nearest(in->pack, midi, vel) : nullptr;
    if (z) {
        v.kind = VKind::Sample;
        v.pcm = z->pcm.data();
        v.len = z->pcm.size();
        v.step = std::pow(2.0, (midi - z->key) / 12.0);
        v.gain = 0.85f * (0.35f + 0.65f * vel01);
        v.env = 1;
        if (z->b > z->a + 0.05f) {  // son tenu : boucle tant que la note est tenue
            v.loopA = z->a * kRate;
            v.loopB = std::min(double(v.len - 2), double(z->b) * kRate);
        }
        v.rel = in->cat == "Clavier" || in->cat == "Guitare" || in->cat == "Basse" ? 0.9993f : 0.9996f;
        v.step0 = v.step;
        tune(v);
        *slot = v;
        return;
    }
    // synthèse
    v.kind = VKind::Synth;
    v.syn = synthFor(inst);
    v.freq = 440.0 * std::pow(2.0, (midi - 69) / 12.0);
    v.gain = 0.28f * (0.35f + 0.65f * vel01);
    v.env = 0;
    v.att = v.syn == Syn::Pad || v.syn == Syn::Choir ? 0.00008f : 0.02f;
    v.rel = v.syn == Syn::Pad || v.syn == Syn::Choir ? 0.99993f : 0.9993f;
    switch (v.syn) {
        case Syn::Pluck: v.dec = 0.99985f; break;
        case Syn::Bell: case Syn::Mallet: v.dec = 0.99992f; break;
        case Syn::Steel: v.dec = 0.999965f; v.gain *= 0.8f; break;
        case Syn::EPiano: v.dec = 0.99996f; break;
        case Syn::Sub: v.dec = 0.99997f; v.gain *= 1.6f; break;
        default: v.dec = 1; break;
    }
    if (v.syn == Syn::Modal) {   // cloche : partiels inharmoniques, chacun sa durée ; pas d'étouffoir (résonne après la note)
        int n = 0;
        const bell::Partial* tb = bell::table(inst == "tubular" ? bell::Tubular : bell::Church, n);
        v.bKind = uint8_t(inst == "tubular" ? bell::Tubular : bell::Church);
        v.bN = uint8_t(std::min(n, bell::kMaxPartials));
        float sum = 0;
        for (int k = 0; k < v.bN; ++k) {
            const double fk = v.freq * tb[k].ratio;
            v.bA[k] = fk < 18000 ? bell::startAmp(tb[k], vel01) : 0.f;
            v.bD[k] = float(std::exp(-1.0 / (double(bell::decaySeconds(tb[k], v.freq)) * kRate)));
            v.bP[k] = 0.137 * k;   // phases décalées : pas de pic à l'attaque
            sum += v.bA[k];
        }
        for (int k = 0; k < v.bN; ++k) v.bA[k] /= std::max(1.f, sum * 0.55f);
        v.rng = 0x9E3779B9u ^ uint32_t(midi * 2654435761u) ^ uint32_t(vel * 40503u);
        v.dec = 1;
        v.att = 1;   // attaque immédiate (frappe)
        v.rel = 0.99999f;   // relâchement très lent : la cloche continue de sonner
        v.gain *= 1.15f;
    }
    v.cut = v.syn == Syn::Saw ? 0.18f : v.syn == Syn::Square ? 0.22f : v.syn == Syn::Pad ? 0.07f : 0.12f;
    v.freq0 = v.freq;
    if (v.syn == Syn::Analog) {   // enveloppes propres à la voix ; réglages de piste appliqués aux temps d'attaque et de relâchement
        v.an.start(*analog::find(inst), vel01, float(kRate), 0x2545F491u ^ uint32_t(midi * 2654435761u) ^ uint32_t(rr_++ * 40503u),
                   1.f / std::max(0.05f, atkScale), relScale);
        v.gain = 0.5f;
        v.env = 1;
        v.att = 1;
        v.rel = 1;
        v.dec = 1;
        if (softMs > 0.5f) { v.sr = 0; v.sStep = 1.f / (softMs * 0.001f * float(kRate)); }
        *slot = v;
        return;
    }
    tune(v);
    *slot = v;
}

void Audio::render(float* out, uint32_t frames) {
    if (frames > kMaxFrames) {  // très grandes périodes : en plusieurs morceaux
        for (uint32_t o = 0; o < frames; o += kMaxFrames) render(out + 2 * o, std::min(kMaxFrames, frames - o));
        return;
    }
    std::memset(out, 0, sizeof(float) * frames * 2);
    {
        std::unique_lock<std::mutex> l(snapMu_, std::try_to_lock);
        if (l.owns_lock()) cachedSnap_ = snap_;
    }
    const Snapshot* s = cachedSnap_.get();
    float bpm = s ? float(s->bpm) : 110.f;
    refNs_.store(int64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count()));
    refFrame_.store(frameCount_);
    const bool midiExt = midiExt_.load();

    // prévisualisations
    {
        std::unique_lock<std::mutex> l(pendMu_, std::try_to_lock);
        if (l.owns_lock() && !pending_.empty() && s) {
            for (auto& p : pending_) {
                if (p.op != 2 && p.track >= 0 && p.track < int(s->tracks.size()) && p.track < kMaxTracks && s->tracks[size_t(p.track)].plug) {
                    plugNote(p.track, p.midi, p.vel, 0, p.op == 1 ? int64_t(3600) * kRate : int64_t(p.sec * kRate));
                    continue;
                }
                if (p.bank && p.op != 2) {   // banque .sqbank : échantillonneur de la piste (ou d'aperçu)
                    bankNote(p.track, p.bank, p.midi, p.vel, 0, p.op == 1 ? int64_t(3600) * kRate : int64_t(p.sec * kRate));
                    continue;
                }
                if (p.op == 3) {   // panique
                    for (auto& v : *voices_)
                        if (v.kind != VKind::Off && v.live >= 0) { v.released = true; v.live = -1; }
                    for (int t = 0; t < kMaxTracks; ++t) {
                        auto& P = (*prt_)[size_t(t)];
                        for (size_t i = 0; i < P.n; ++i)
                            if ((P.q[i].st & 0xF0) == 0x80) P.q[i].at = 0;
                        if (P.cur)
                            for (uint8_t c = 0; c < 16; ++c) { P.push(0, uint8_t(0xB0 | c), 64, 0); P.push(0, uint8_t(0xB0 | c), 123, 0); }
                    }
                    continue;
                }
                if (p.op == 0) startNote(*s, p.track, p.inst, p.midi, p.vel, 0, p.sec, 0, bpm);
                else if (p.op == 1) startNote(*s, p.track, p.inst, p.midi, p.vel, 0, 3600, 0, bpm, p.midi);
                else {
                    for (auto& v : *voices_)
                        if (v.kind != VKind::Off && v.live == p.midi && !v.released) { v.released = true; v.live = -1; }
                    for (auto& S : brt_->slots)   // notes tenues des banques
                        for (auto& e : S.evs)
                            if (!e.on && e.note == p.midi && e.at > int64_t(kRate) * 60) e.at = 0;
                    for (auto& P : *prt_)         // notes tenues des plug-ins
                        for (size_t i = 0; i < P.n; ++i)
                            if ((P.q[i].st & 0xF0) == 0x80 && P.q[i].d1 == p.midi && P.q[i].at > int64_t(kRate) * 60) P.q[i].at = 0;
                }
            }
            pending_.clear();
        }
    }

    // séquence indépendante
    {
        std::unique_lock<std::mutex> l(seqMu_, std::try_to_lock);
        if (l.owns_lock()) {
            if (seqPending_) { seq_ = seqPending_; seqPending_.reset(); }
            if (seqStop_) {
                seq_.reset();
                seqStop_ = false;
                for (auto& v : *voices_)
                    if (v.kind != VKind::Off && v.track == -2) v.released = true;
            }
        }
    }
    if (seq_) {
        static const Snapshot empty{};
        const Snapshot& ss = s ? *s : empty;
        Seq& q = *seq_;
        double bps = q.bpm / 60.0 / kRate;
        double end = q.pos + frames * bps;
        while (q.next < q.evs.size() && q.evs[q.next].b < end) {
            const SeqEv& e = q.evs[q.next++];
            uint32_t d = uint32_t(std::max(0.0, (e.b - q.pos) / bps));
            if (e.kind == 1 || e.kind == 2) click(e.kind == 2, d);
            else {
                std::string inst = e.kind == 3 ? "kit-acoustic" : q.inst;
                startNote(ss, -2, inst, e.m, e.v, e.d, 0, d, float(q.bpm), -1, e.gl, e.gs, e.gc);  // piste -2 : séquence (glissements compris)
            }
        }
        q.pos = end;
        seqBeat_ = q.pos;
        if (q.pos >= q.len) {
            if (q.loop) { q.pos -= q.len; q.next = 0; while (q.next < q.evs.size() && q.evs[q.next].b < 0) ++q.next; }
            else { seq_.reset(); seqOn_ = false; }
        }
    }

    double sk = seekTo_.exchange(-1);
    if (sk >= 0) {
        pos_ = sk;
        std::memset(repPass_, 0, sizeof repPass_);
        if (playing_) {   // saut en lecture : les notes de l'ancien endroit s'arrêtent (les tenues du nouvel endroit sont reprises)
            for (auto& v : *voices_)
                if (v.kind != VKind::Off && v.track >= 0) v.released = true;
            if (brt_)
                for (int sl = 0; sl < kMaxTracks; ++sl)
                    if (brt_->slots[size_t(sl)].smp) brt_->slots[size_t(sl)].smp->allNotesOff();
        }
    }
    // notes déjà commencées au point de départ (lecture lancée ou saut en cours de note) : jouées pour leur durée restante
    const bool chase = playing_ && s && (sk >= 0 || !chaseWasPlaying_);
    chaseWasPlaying_ = playing_;
    if (playing_ && !repWasPlaying_) std::memset(repPass_, 0, sizeof repPass_);   // nouvelle lecture : reprises à refaire
    repWasPlaying_ = playing_;
    // transport pour les plug-ins : état au début du bloc
    plug::Transport ptp;
    if (s) {
        ptp.tempo = std::max(1.0, s->bpm);
        double bar = s->bar > 0 ? s->bar : 4;                  // longueur de mesure en noires
        if (std::fabs(bar - std::round(bar)) < 1e-6) { ptp.num = int(std::lround(bar)); ptp.den = 4; }
        else { ptp.num = int(std::lround(bar * 2)); ptp.den = 8; }
        ptp.playing = playing_.load();
        ptp.beat = pos_.load();
        ptp.bar = int(std::floor(ptp.beat / bar + 1e-9));
        ptp.barStart = ptp.bar * bar;
        ptp.loop = s->loopOn;
        ptp.loopS = s->loopS;
        ptp.loopE = s->loopE;
    }

    // séquenceur (segments : position en noires au début de chaque morceau de trames, pour les prises audio)
    struct Seg { uint32_t f0, n; double p0; };
    Seg segs[16];
    int nseg = 0;
    // début de lecture : programme, volume et panoramique de chaque piste routée vers la sortie MIDI
    if (playing_ && s && midiExt && !midiWasPlaying_)
        for (auto& t : s->tracks) {
            if (t.midiCh < 0) continue;
            uint8_t c = uint8_t(t.midiCh);
            if (t.midiProg >= 0) pushMidi(frameCount_, uint8_t(0xC0 | c), uint8_t(t.midiProg), 0);
            pushMidi(frameCount_, uint8_t(0xB0 | c), 7, t.cc7);
            pushMidi(frameCount_, uint8_t(0xB0 | c), 10, t.cc10);
        }
    midiWasPlaying_ = playing_ && s && midiExt;
    if (playing_ && s) {
        double bps = s->bpm / 60.0 / kRate;  // noires par trame
        double pos = pos_.load();
        uint32_t done = 0;
        while (done < frames) {
            uint32_t n = frames - done;
            double segEnd = pos + n * bps;
            bool wrap = false;
            double bnd = segEnd, to = 0;
            int hit = -1;   // -2 : boucle du projet ; ≥ 0 : reprise
            if (s->loopOn && pos < s->loopE && segEnd > s->loopE) { bnd = s->loopE; to = s->loopS; hit = -2; }
            for (int i = 0; i < s->nrep; ++i) {   // 1er passage : retour au début à la fin de la 1re fois ; 2e : saut à la 2e fois
                const auto& rp = s->reps[i];
                double b = repPass_[i] == 0 ? rp.e : repPass_[i] == 1 ? rp.e - rp.v1 : -1;
                if (b > pos + 1e-9 && b < bnd) { bnd = b; to = repPass_[i] == 0 ? rp.s : rp.e; hit = i; }
            }
            if (hit != -1) {
                n = uint32_t(std::max(1.0, std::ceil((bnd - pos) / bps)));
                n = std::min(n, frames - done);
                segEnd = bnd;
                wrap = true;
            }
            auto it = std::lower_bound(s->evs.begin(), s->evs.end(), pos, [](auto& e, double b) { return e.b < b; });
            if (chase && done == 0)
                for (auto c = s->evs.begin(); c != it; ++c) {
                    const double rest = c->b + c->d - pos;
                    if (rest < 0.05 || c->track >= int(s->tracks.size()) || !s->tracks[size_t(c->track)].audible) continue;
                    const auto& trk = s->tracks[size_t(c->track)];
                    if (trk.midiCh >= 0 && midiExt) continue;
                    if (trk.plug) plugNote(c->track, c->m, c->v, 0, int64_t(rest * 60.0 / bpm * kRate));
                    else if (trk.bank) bankNote(c->track, trk.bank, c->m, c->v, 0, int64_t(rest * 60.0 / bpm * kRate));
                    else startNote(*s, c->track, trk.inst, c->m, c->v, rest, 0, 0, bpm);
                }
            for (; it != s->evs.end() && it->b < segEnd; ++it) {
                if (it->track >= int(s->tracks.size()) || !s->tracks[size_t(it->track)].audible) continue;
                uint32_t d = done + uint32_t(std::max(0.0, (it->b - pos) / bps));
                const auto& trk = s->tracks[size_t(it->track)];
                if (trk.midiCh >= 0 && midiExt) {   // instrument externe : note-on / note-off datés
                    uint64_t f0 = frameCount_ + d, f1 = f0 + uint64_t(std::max(1.0, it->d * 60.0 / bpm * kRate - 1));
                    uint32_t tag = ++midiTag_ ? midiTag_ : ++midiTag_;
                    uint8_t c = uint8_t(trk.midiCh), m = uint8_t(std::clamp(it->m, 0, 127));
                    pushMidi(f0, uint8_t(0x90 | c), m, uint8_t(std::clamp(it->v, 1, 127)), tag);
                    pushMidi(f1, uint8_t(0x80 | c), m, 0, tag);
                    continue;
                }
                if (trk.plug) plugNote(it->track, it->m, it->v, d, int64_t(it->d * 60.0 / bpm * kRate));
                else if (trk.bank)   // banque (glissements compris : la voix échantillonnée glisse elle-même)
                    bankNote(it->track, trk.bank, it->m, it->v, d, int64_t(it->d * 60.0 / bpm * kRate), it->gl, it->gs, it->gc);
                else startNote(*s, it->track, trk.inst, it->m, it->v, it->d, 0, d, bpm, -1, it->gl, it->gs, it->gc);
            }
            if (metronome) {
                double b0 = std::ceil(pos - 1e-9);
                for (double b = b0; b < segEnd; b += 1) {
                    uint32_t d = done + uint32_t(std::max(0.0, (b - pos) / bps));
                    click(std::fmod(b, s->bar) < 1e-6, d);
                }
            }
            if (nseg < 16) segs[nseg++] = {done, n, pos};
            if (wrap && hit >= 0) ++repPass_[hit];
            if (wrap && hit == -2)   // la boucle repasse par les reprises qu'elle contient
                for (int i = 0; i < s->nrep; ++i)
                    if (s->reps[i].s >= s->loopS - 1e-9) repPass_[i] = 0;
            pos = wrap ? to : segEnd;
            done += n;
        }
        // fin du morceau : arrêt automatique, sauf pendant un enregistrement (la prise prolonge le morceau)
        const bool taking = recCapture.load(std::memory_order_relaxed) || rec_.load(std::memory_order_relaxed);
        if (!s->loopOn && !taking && pos > std::max(s->end, 1.0) + s->bar) playing_ = false;
        pos_ = pos;
    }

    // lecteur de fichiers MIDI (.mid) et entrée de l'élève
    renderFile(s, out, frames, bpm);

    // pistes avec effets : rendues dans leur propre tampon, puis passées dans la chaîne d'effets
    int nTr = s ? std::min<int>(int(s->tracks.size()), kMaxTracks) : 0;
    auto tbuf = [&](int t) { return tbuf_.data() + size_t(t) * kMaxFrames * 2; };
    for (int t = 0; t < nTr; ++t)
        if (s->tracks[size_t(t)].bus) std::memset(tbuf(t), 0, sizeof(float) * frames * 2);

    // rendu des voix
    float tl[kMaxTracks] = {};
    for (auto& v : *voices_) {
        if (v.kind == VKind::Off) continue;
        float gl = 0.8f, gr = 0.8f;
        float* dst = out;
        if (v.kind != VKind::Click && s && v.track >= 0 && v.track < int(s->tracks.size())) {
            gl = s->tracks[size_t(v.track)].gl;
            gr = s->tracks[size_t(v.track)].gr;
            if (v.track < kMaxTracks && s->tracks[size_t(v.track)].bus) dst = tbuf(v.track);
        }
        float peak = 0;
        for (uint32_t i = 0; i < frames; ++i) {
            if (v.delay > 0) { --v.delay; continue; }
            if (v.gl != 0 && (v.age++ & 31) == 0) {   // glissement de hauteur (sans allocation)
                double r = glide::ratioAt(double(v.age) / double(v.gTot), v.gl, v.gs, v.gc);
                if (v.kind == VKind::Sample) v.step = v.step0 * r;
                else if (v.kind == VKind::Synth) v.freq = v.freq0 * r;
            }
            float x = 0;
            if (v.kind == VKind::Sample) {
                size_t ip = size_t(v.pos);
                if (ip + 1 >= v.len) { v.kind = VKind::Off; break; }
                double fr = v.pos - double(ip);
                x = float(v.pcm[ip] * (1 - fr) + v.pcm[ip + 1] * fr);
                v.pos += v.step;
                if (!v.released && v.loopB > v.loopA && v.pos >= v.loopB) v.pos = v.loopA + (v.pos - v.loopB);
            } else if (v.kind == VKind::Click) {
                v.t += 1.0 / kRate;
                x = float(std::sin(2 * kPi * v.freq * v.t));
                v.env *= v.dec;
                if (v.env < 0.001f) { v.kind = VKind::Off; break; }
                x *= v.env * v.gain;
                out[2 * i] += x;
                out[2 * i + 1] += x;
                continue;
            } else {
                if (v.syn == Syn::Analog) {   // voix stéréo : rendu direct
                    if (v.released && !v.an.released) v.an.release();
                    float aL, aR;
                    if (!v.an.render(v.freq, aL, aR)) { v.kind = VKind::Off; break; }
                    if (!v.released && --v.hold <= 0) v.released = true;
                    if (v.sr < 1) v.sr = std::min(1.f, v.sr + v.sStep);
                    const float g = v.gain * v.sr;
                    dst[2 * i] += aL * g * gl;
                    dst[2 * i + 1] += aR * g * gr;
                    peak = std::max(peak, std::max(std::fabs(aL), std::fabs(aR)) * g);
                    continue;
                }
                double f = v.freq;
                v.t += 1.0 / kRate;
                v.ph += f / kRate;
                if (v.ph >= 1) v.ph -= 1;
                double p = v.ph;
                switch (v.syn) {
                    case Syn::Sine: x = float(std::sin(2 * kPi * p)); break;
                    case Syn::EPiano: x = float(std::sin(2 * kPi * p + 1.6 * v.env * std::sin(2 * kPi * p * 1.0))); break;
                    case Syn::Organ:
                        x = float(0.55 * std::sin(2 * kPi * p) + 0.3 * std::sin(4 * kPi * p) + 0.2 * std::sin(6 * kPi * p) + 0.12 * std::sin(16 * kPi * p));
                        break;
                    case Syn::Pluck: x = float(2 * p - 1) * 0.6f + float(std::sin(2 * kPi * p)) * 0.4f; break;
                    case Syn::Bell: {   // partiels inharmoniques : phases propres (pas de saut au bouclage de la phase principale)
                        v.ph2 += f * 2.76 / kRate;
                        v.ph3 += f * 5.4 / kRate;
                        if (v.ph2 >= 1) v.ph2 -= std::floor(v.ph2);
                        if (v.ph3 >= 1) v.ph3 -= std::floor(v.ph3);
                        x = float(std::sin(2 * kPi * p) + 0.4 * std::sin(2 * kPi * v.ph2) + 0.2 * std::sin(2 * kPi * v.ph3));
                        break;
                    }
                    case Syn::Steel: {
                        // steel pan : fondamentale, octave qui « fleurit » juste après la frappe, douzième, frappe métallique
                        // inharmonique très brève ; les partiels aigus s'éteignent plus vite que la fondamentale
                        v.ph2 += f * 4.07 / kRate;
                        v.ph3 += f * 1.003 / kRate;   // léger battement de la tôle
                        if (v.ph2 >= 1) v.ph2 -= std::floor(v.ph2);
                        if (v.ph3 >= 1) v.ph3 -= std::floor(v.ph3);
                        const double tt = v.t;
                        const double bloom = 1 - 0.6 * std::exp(-tt * 30);
                        x = float(0.62 * std::sin(2 * kPi * p) + 0.38 * std::sin(2 * kPi * v.ph3) +
                                  0.72 * bloom * std::exp(-tt * 1.4) * std::sin(4 * kPi * p) +
                                  0.30 * std::exp(-tt * 4.5) * std::sin(6 * kPi * p) +
                                  0.10 * std::exp(-tt * 9) * std::sin(8 * kPi * p) +
                                  0.28 * std::exp(-tt * 40) * std::sin(2 * kPi * v.ph2)) * 0.62f;
                        break;
                    }
                    case Syn::Modal: {   // cloche : somme des partiels (décroissance exponentielle propre, battements lents)
                        int n = 0;
                        const bell::Partial* tb = bell::table(v.bKind, n);
                        double acc = 0;
                        bool alive = false;
                        for (int k = 0; k < v.bN; ++k) {
                            if (v.bA[k] < 2e-4f) continue;
                            alive = true;
                            v.bP[k] += f * tb[k].ratio / kRate;
                            if (v.bP[k] >= 1) v.bP[k] -= std::floor(v.bP[k]);
                            double a = v.bA[k];
                            if (tb[k].beat > 0) a *= 1.0 - 0.28 * (0.5 + 0.5 * std::sin(2 * kPi * tb[k].beat * v.t + k));
                            acc += a * std::sin(2 * kPi * v.bP[k]);
                            v.bA[k] *= v.bD[k];
                        }
                        // frappe : bruit blanc dérivé (aigu), éteint en ~15 ms
                        if (v.t < 0.06) {
                            v.rng = v.rng * 1664525u + 1013904223u;
                            const float w = float(int32_t(v.rng >> 8) - (1 << 23)) / float(1 << 23);
                            const float hp = w - v.nzPrev;
                            v.nzPrev = w;
                            v.nz += 0.35f * (hp - v.nz);
                            acc += double(v.nz) * (v.bKind == bell::Tubular ? 0.22 : 0.3) * std::exp(-v.t * 70.0);
                        }
                        x = float(acc);
                        if (!alive && v.t > 0.06) { v.released = true; v.env = 0; }   // tous les partiels éteints
                        break;
                    }
                    case Syn::Mallet: x = float(std::sin(2 * kPi * p) + 0.25 * std::sin(2 * kPi * p * 4.0)); break;
                    case Syn::Saw: x = float(2 * p - 1); break;
                    case Syn::Square: x = p < 0.5 ? 0.7f : -0.7f; break;
                    case Syn::Pad: {
                        v.ph2 += f * 1.006 / kRate;
                        if (v.ph2 >= 1) v.ph2 -= 1;
                        x = float((2 * p - 1) + (2 * v.ph2 - 1)) * 0.5f;
                        break;
                    }
                    case Syn::Sub: x = float(std::sin(2 * kPi * p)) * 1.2f; break;
                    case Syn::Analog: break;   // rendu à part (voix stéréo, plus haut)
                    case Syn::Choir: {
                        v.ph2 += f * 0.995 / kRate;
                        if (v.ph2 >= 1) v.ph2 -= 1;
                        x = float((2 * p - 1) + (2 * v.ph2 - 1)) * 0.45f;
                        break;
                    }
                }
                if (v.syn == Syn::Saw || v.syn == Syn::Square || v.syn == Syn::Pad || v.syn == Syn::Choir || v.syn == Syn::Pluck) {
                    v.lp += v.cut * (x - v.lp);
                    x = v.lp;
                }
                if (!v.released && v.env < 1 && v.dec >= 1) v.env = std::min(1.f, v.env + v.att);
                if (v.dec < 1) {
                    if (v.env == 0 && !v.released) v.env = 1;
                    v.env *= v.dec;
                }
            }
            // enveloppe : relâchement à la fin de la note
            if (!v.released && --v.hold <= 0) v.released = true;
            if (v.released) {
                v.env *= v.rel;
                if (v.env < 0.0005f) { v.kind = VKind::Off; break; }
            }
            if (v.sr < 1) v.sr = std::min(1.f, v.sr + v.sStep);
            float y = x * v.gain * v.env * v.sr;
            dst[2 * i] += y * gl;
            dst[2 * i + 1] += y * gr;
            peak = std::max(peak, std::fabs(y));
        }
        if (v.track >= 0 && v.track < kMaxTracks) tl[v.track] = std::max(tl[v.track], peak * std::max(gl, gr));
    }

    // banques .sqbank
    renderBanks(s, out, frames, tl, [](void* c, int t) { return static_cast<Audio*>(c)->tbuf_.data() + size_t(t) * kMaxFrames * 2; }, this);
    // plug-ins
    renderPlugins(s, out, frames, tl, ptp);

    // prises audio (régions enregistrées)
    if (s && nseg) {
        double bps = s->bpm / 60.0 / kRate;
        for (auto& r : s->aregs) {
            if (r.track >= nTr || !s->tracks[size_t(r.track)].audible || !r.pcm) continue;
            const auto& tr = s->tracks[size_t(r.track)];
            float* dst = tr.bus ? tbuf(r.track) : out;
            float peak = 0;
            for (int g = 0; g < nseg; ++g) {
                const Seg& sg = segs[g];
                for (uint32_t k = 0; k < sg.n; ++k) {
                    double b = sg.p0 + k * bps;
                    if (b < r.s || b >= r.s + r.len) continue;
                    double off = b - r.s;
                    if (r.ll > 0) off = std::fmod(off, r.ll);
                    double src = off * 60.0 / (r.srcBpm > 0 ? r.srcBpm : s->bpm) * kRate;
                    float x;
                    if (r.ratio != 1) {
                        if ((r.lock ? src : src * r.ratio) >= double(r.pcm->size())) continue;
                        x = montage::clipSample(*r.pcm, src, r.ratio, r.lock);
                    } else {
                        size_t idx = size_t(src);
                        if (idx >= r.pcm->size()) continue;
                        x = (*r.pcm)[idx];
                        if (r.srcBpm > 0 && idx + 1 < r.pcm->size()) x += ((*r.pcm)[idx + 1] - x) * float(src - double(idx));
                    }
                    dst[2 * (sg.f0 + k)] += x * tr.gl;
                    dst[2 * (sg.f0 + k) + 1] += x * tr.gr;
                    peak = std::max(peak, std::fabs(x));
                }
            }
            tl[r.track] = std::max(tl[r.track], peak * std::max(tr.gl, tr.gr));
        }
    }
    bool anySend = false;
    std::fill(sendR_.begin(), sendR_.begin() + frames * 2, 0.f);
    std::fill(sendD_.begin(), sendD_.begin() + frames * 2, 0.f);
    std::fill(sendA_.begin(), sendA_.begin() + frames * 2, 0.f);
    // bus de piste : tranche (sons de la 1.6) → égaliseur → chaîne d'effets → fader (automation évaluée sur les courbes de Bézier)
    double here = pos_.load();
    for (int t = 0; t < nTr; ++t) {
        const auto& tr = s->tracks[size_t(t)];
        if (!tr.bus) { sendLv_[size_t(t)] = {0, 0, 0}; continue; }
        float* b = tbuf(t);
        double b0 = nseg ? segs[0].p0 : here;
        auto valueAt = [&](autom::Target::Kind k, double beat, float def) {
            for (auto& l : tr.lanes)
                if (l.tgt.kind == k) return autom::eval(l.lane, beat, def);
            return def;
        };
        // moteur sonore : réglages de la tranche suivant leurs courbes (valeur au début du bloc)
        strip::Params sp = tr.sp;
        if (tr.stripAuto)
            for (auto& l : tr.lanes)
                if (l.tgt.kind == autom::Target::Strip)
                    if (float* f = sp.field(l.tgt.knob)) {
                        *f = autom::eval(l.lane, b0, tr.sp.value(l.tgt.knob));
                        if (l.tgt.knob == 0 && tr.sp.bright < 0) sp.brightDef = 0.5f;
                    }
        if (sp.active()) (*strips_)[size_t(t)].process(sp, b, frames, float(kRate));
        if (tr.eqOn) {
            float lo = autom::toReal("eq.low", valueAt(autom::Target::EqLow, b0, autom::toNorm("eq.low", tr.eq.low)));
            float mi = autom::toReal("eq.mid", valueAt(autom::Target::EqMid, b0, autom::toNorm("eq.mid", tr.eq.mid)));
            float hi = autom::toReal("eq.high", valueAt(autom::Target::EqHigh, b0, autom::toNorm("eq.high", tr.eq.high)));
            float fq = autom::toReal("eq.freq", valueAt(autom::Target::EqFreq, b0, autom::toNorm("eq.freq", tr.eq.freq)));
            eqs_[size_t(t)].configure(lo, mi, hi, fq, kRate);
            eqs_[size_t(t)].process(b, frames);
        }
        if (tr.fx) {
            if (chainHash_[size_t(t)] != tr.fxHash) {
                chains_[size_t(t)]->configure(*tr.fx);
                chainHash_[size_t(t)] = tr.fxHash;
            }
            // valeur de la courbe à la FIN du bloc : la chaîne y glisse échantillon par échantillon depuis la
            // valeur de fin du bloc précédent (suivi exact, par morceaux linéaires de ~5 ms)
            chains_[size_t(t)]->restore(*tr.fx);
            double bEnd = nseg ? segs[nseg - 1].p0 + segs[nseg - 1].n * (s->bpm / 60.0 / kRate) : here;
            for (auto& l : tr.lanes) {
                if (l.tgt.kind == autom::Target::Fx && size_t(l.tgt.unit) < tr.fx->pedals.size())
                    chains_[size_t(t)]->setParam(l.tgt.unit, l.tgt.knob, autom::eval(l.lane, bEnd, tr.fx->pedals[size_t(l.tgt.unit)].p[size_t(l.tgt.knob)]));
                else if (l.tgt.kind == autom::Target::Amp)
                    chains_[size_t(t)]->setParam(-1, l.tgt.knob, autom::eval(l.lane, bEnd, tr.fx->amp.p[size_t(l.tgt.knob)]));
            }
            chains_[size_t(t)]->process(b, frames, kRate);
        }
        // effets insérés (console façon FL Studio) : chaîne de plug-ins, chacun dosé (son direct / traité)
        if (!tr.ins.empty() && prt_) {
            auto& P = (*prt_)[size_t(t)];
            for (uint32_t i = 0; i < frames; ++i) { P.L[i] = b[2 * i]; P.R[i] = b[2 * i + 1]; }
            for (auto& x : tr.ins) {
                if (!x.inst) continue;
                const float m = std::clamp(x.mix, 0.f, 1.f);
                if (m < 0.999f) { std::copy_n(P.L.begin(), frames, P.dL.begin()); std::copy_n(P.R.begin(), frames, P.dR.begin()); }
                x.inst->process(nullptr, 0, P.L.data(), P.R.data(), frames, offline_, &ptp);
                for (uint32_t i = 0; i < frames; ++i) {
                    float l = P.L[i], r = P.R[i];
                    if (!std::isfinite(l) || !std::isfinite(r)) { l = r = 0; }   // effet défaillant : pas de NaN
                    if (m < 0.999f) { l = P.dL[i] + (l - P.dL[i]) * m; r = P.dR[i] + (r - P.dR[i]) * m; }
                    P.L[i] = l;
                    P.R[i] = r;
                }
            }
            for (uint32_t i = 0; i < frames; ++i) { b[2 * i] = P.L[i]; b[2 * i + 1] = P.R[i]; }
        }
        if (tr.fader) {
            // rampe linéaire par segment entre les valeurs de début et de fin (pas de saut audible)
            auto gains = [&](double beat, float* gL, float* gR) {
                float v = valueAt(autom::Target::Vol, beat, tr.vol);
                float p = valueAt(autom::Target::Pan, beat, (tr.pan + 1) / 2) * 2 - 1;
                float g = v * v * 1.6f;
                *gL = g * float(std::cos((p + 1) * kPi / 4));
                *gR = g * float(std::sin((p + 1) * kPi / 4));
            };
            Seg one[1] = {{0, frames, here}};
            const Seg* sg = nseg ? segs : one;
            int ns = nseg ? nseg : 1;
            double bps = s->bpm / 60.0 / kRate;
            for (int g = 0; g < ns; ++g) {
                float l0, r0, l1, r1;
                gains(sg[g].p0, &l0, &r0);
                gains(nseg ? sg[g].p0 + sg[g].n * bps : sg[g].p0, &l1, &r1);
                float inv = sg[g].n ? 1.f / float(sg[g].n) : 0.f;
                for (uint32_t k = 0; k < sg[g].n; ++k) {
                    float f = float(k) * inv;
                    uint32_t i = sg[g].f0 + k;
                    b[2 * i] *= l0 + (l1 - l0) * f;
                    b[2 * i + 1] *= r0 + (r1 - r0) * f;
                }
            }
        }
        float pk = 0;
        for (uint32_t i = 0; i < frames * 2; ++i) {
            out[i] += b[i];
            pk = std::max(pk, std::fabs(b[i]));
        }
        tl[t] = tr.fader ? pk : std::max(tl[t], pk);
        // envois (après le fader, comme la 1.6)
        // envois en rampe depuis le bloc précédent (courbes d'automation sans saut audible)
        auto& lv = sendLv_[size_t(t)];
        if (sp.sends() || lv[0] + lv[1] + lv[2] > 1e-4f) {
            const float to[3] = {sp.rev, sp.del, sp.amb};
            const float inv = frames ? 1.f / float(frames) : 0.f;
            for (uint32_t i = 0; i < frames; ++i) {
                float f = float(i + 1) * inv;
                float r = lv[0] + (to[0] - lv[0]) * f, d = lv[1] + (to[1] - lv[1]) * f, a = lv[2] + (to[2] - lv[2]) * f;
                for (int c = 0; c < 2; ++c) {
                    float x = b[2 * i + c];
                    sendR_[2 * i + c] += x * r;
                    sendD_[2 * i + c] += x * d;
                    sendA_[2 * i + c] += x * a;
                }
            }
            lv = {to[0], to[1], to[2]};
            anySend = true;
        }
    }
    // retours des bus d'envoi partagés : réverbération, écho (croche pointée), ambiance
    if (anySend || fxTail_ > 0) {
        fxTail_ = anySend ? int(kRate) * 6 : fxTail_ - int(frames);
        rev_->process(sendR_.data(), out, frames, 0.86f, 0.28f);
        amb_->process(sendA_.data(), out, frames, 0.62f, 0.45f);
        echo_->process(sendD_.data(), out, frames, float(0.75 * 60.0 / (s ? s->bpm : 110)), float(kRate));
    }

    // écoute d'une boucle audio de la bibliothèque
    {
        std::unique_lock<std::mutex> l(prevMu_, std::try_to_lock);
        if (l.owns_lock() && prevSet_) {
            prev_.swap(prevPending_);   // l'ancienne reste vivante dans prevPending_ (libérée côté UI)
            prevLoop_ = prevLoopPending_;
            prevPos_ = 0;
            prevSet_ = false;
        }
        if (l.owns_lock() && prev_) {
            const auto& v = *prev_;
            for (uint32_t i = 0; i < frames; ++i) {
                if (prevPos_ >= v.size()) {
                    if (!prevLoop_ || v.empty()) break;
                    prevPos_ = 0;
                }
                float x = v[prevPos_++] * 0.8f;
                out[2 * i] += x;
                out[2 * i + 1] += x;
            }
            if (prevPos_ >= v.size() && !prevLoop_) prevOn_ = false;
        }
    }

    // master + limiteur doux + vumètres
    float m = s ? s->master : 0.85f;
    float pk[2] = {0, 0};
    for (uint32_t i = 0; i < frames * 2; ++i) {
        float y = out[i] * m;
        y = std::tanh(y * 0.9f) / 0.9f * 0.98f;
        out[i] = y;
        pk[i & 1] = std::max(pk[i & 1], std::fabs(y));
    }
    for (int c = 0; c < 2; ++c) master_[size_t(c)] = std::max(pk[c], master_[size_t(c)].load() * 0.9f);
    for (int t = 0; t < kMaxTracks; ++t) trackLv_[size_t(t)] = std::max(tl[t], trackLv_[size_t(t)].load() * 0.9f);
    frameCount_ += frames;
}

}  // namespace sq

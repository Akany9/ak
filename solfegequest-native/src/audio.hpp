// Moteur audio (miniaudio) : lecture du projet, prévisualisation des notes, métronome, vumètres.
// Le fil audio lit un « instantané » immuable du projet, remplacé à chaque modification.
#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "fx.hpp"
#include "core/automation.hpp"
#include "core/midi_schedule.hpp"
#include "core/quest_mode.hpp"
#include "core/smf_sequencer.hpp"
#include "core/triple_buffer.hpp"
#include "project.hpp"
#include "core/strip.hpp"

namespace audio::engine { class PolyphonicSampler; }
namespace sq::plug { class Instance; struct Transport; }

namespace sq {

struct Snapshot;
class SampleBank;

class Audio {
public:
    static constexpr int kRate = 44100;
    static constexpr int kMaxTracks = 64;
    static constexpr uint32_t kMaxBlock = 8192;   // plus grand bloc rendu d'un coup (= kMaxFrames)

    Audio() = default;
    ~Audio();
    Audio(const Audio&) = delete;
    Audio& operator=(const Audio&) = delete;
    bool init();
    void shutdown();

    // ---------------------------------------------------------------- rendu hors temps réel (export)
    // Instance audio séparée, sans périphérique, rendue sur le fil appelant (le fil temps réel continue).
    // tail : 0 couper à la fin, 1 laisser résonner (jusqu'au silence, maxi tailMax s), 2 reboucler le reste
    // (la résonance est ajoutée au début : boucle parfaite). solo ≥ 0 : seule cette piste (pistes séparées).
    struct RenderJob {
        double start = 0, end = 0;
        int tail = 1;
        double tailMax = 8;
        int solo = -1;
        std::atomic<float>* progress = nullptr;
        const std::atomic<bool>* cancel = nullptr;
    };
    static std::vector<float> renderProject(const Project& p, const RenderJob& job);   // stéréo entrelacé, 44,1 kHz
    bool ok() const { return ok_; }
    std::string backendName() const { return backend_; }

    // à appeler (fil UI) quand le projet change
    void update(const Project& p);

    void play();
    void stop();
    void toggle() { playing_ ? stop() : play(); }
    void seek(double beat);
    bool playing() const { return playing_; }
    double position() const { return pos_.load(); }   // en noires
    std::atomic<bool> metronome{false};

    // Prévisualisation (clic sur une note, clavier…)
    void audition(const std::string& inst, int midi, int vel, double seconds, int trackIndex = -1);
    // Notes tenues (piano flottant) : jouée jusqu'au relâchement
    void liveOn(const std::string& inst, int midi, int vel, int trackIndex = -1);
    void liveOff(int midi);
    void panic();   // toutes notes relâchées (voix tenues, plug-ins : CC 123 et pédale relevée)

    // Séquence indépendante du projet (écoutes des leçons, exercices, partitions, métronome)
    struct SeqEv { double b = 0, d = 1; int m = 60, v = 90; int kind = 0; float gl = 0, gs = 0.5f; uint8_t gc = 0; };  // kind : 0 note, 1 clic, 2 clic accentué, 3 batterie (m = note GM)
    void playSeq(std::vector<SeqEv> evs, double bpm, double len, const std::string& inst = "grand", int countIn = 0, bool loop = false);
    void stopSeq();
    bool seqPlaying() const { return seqOn_.load(); }
    double seqBeat() const { return seqBeat_.load(); }   // temps écoulés (négatif pendant le décompte)
    int seqId() const { return seqId_.load(); }

    // Micro (accordeur, enregistrement) : capture mono 44,1 kHz dans un tampon circulaire
    bool micStart();
    void micStop();
    bool micOn() const { return mic_ != nullptr; }
    std::string micError() const { return micErr_; }
    size_t micRecent(float* dst, size_t n) const;   // n derniers échantillons
    float micLevel() const { return micLv_.load(); }
    void recStart();                                // enregistre la capture (en plus du tampon circulaire)
    std::vector<float> recStop();
    bool recording() const { return rec_.load(); }
    double recSeconds() const { return double(recN_.load()) / kRate; }
    void micPush(const float* in, uint32_t frames);  // appelé par le fil de capture

    // Prises audio (enregistrements) : fichiers WAV mono dans le dossier de données « audio »
    static std::string saveClip(const std::vector<float>& pcm);                 // renvoie le nom du fichier
    // décode un fichier audio (WAV, MP3, FLAC) en mono à kRate ; message d'erreur vide si tout va bien
    static std::string decodeFileMono(const std::string& path, std::vector<float>& out);
    static std::shared_ptr<const std::vector<float>> clip(const std::string& name);
    static std::string clipDir();
    // Écoute d'une boucle audio de la bibliothèque (hors projet) ; une seule à la fois.
    void previewClip(std::shared_ptr<const std::vector<float>> pcm, bool loop = false);
    void stopPreview();
    bool previewing() const { return prevOn_.load(); }
    // Enregistre un WAV mono 16 bits 44,1 kHz sous un nom donné dans le dossier des prises (boucles importées).
    static bool saveClipAs(const std::string& name, const std::vector<float>& pcm);

    // Banques .sqbank (noyau solfege_quest_core) : télémétrie des voix de l'échantillonneur de la piste choisie
    struct BankTelemetry { int active = 0; float peakL = 0, peakR = 0; std::array<float, 64> env{}; std::array<int, 64> note{}; };
    void setTelemetryTrack(int t) { telemTrack_ = t; }
    BankTelemetry bankTelemetry();

    // Niveaux crête (0–1+) pour les vumètres
    float masterLevel(int ch) const { return master_[ch].load(); }
    float trackLevel(int t) const { return t >= 0 && t < kMaxTracks ? trackLv_[size_t(t)].load() : 0.f; }

    void render(float* out, uint32_t frames);  // appelé par le fil audio

    // Lecteur MIDI natif : les pistes dont « Sortie MIDI » est cochée sont envoyées au port externe (fil d'envoi
    // midi_player.cpp) au lieu du moteur interne, tant que setMidiOutActive(true) (un port est ouvert).
    void setMidiOutActive(bool on) { midiExt_ = on; }
    bool popMidi(midisched::Ev& e) { return midiRing_.pop(e); }
    // dernière référence d'horloge publiée par le fil audio : (trame, instant steady_clock en ns)
    void midiClock(uint64_t* frame, int64_t* ns) const { *ns = refNs_.load(); *frame = refFrame_.load(); }
    double midiDropped() const { return double(midiDrops_.load()); }

    // ---------------------------------------------------------------- lecteur de fichiers MIDI (.mid)
    // Préparé côté interface (analyse, instruments par canal, groupes Wait-for-Note), confié au fil audio par
    // un échange sous verrou essayé. Après fileLoad, seul le fil audio touche aux échantillonneurs.
    struct MidiSong {
        std::shared_ptr<const audio::midi::SmfSequence> seq;
        std::array<std::string, 16> inst;                            // instrument interne par canal
        std::array<std::shared_ptr<const void>, 16> bank;            // banque .sqbank par canal (sinon nul)
        std::array<std::unique_ptr<audio::engine::PolyphonicSampler>, 16> smp;
        std::array<bool, 16> ext{};                                  // canal envoyé à la sortie MIDI
        std::vector<audio::quest::StepGroup> groups;                 // pas Wait-for-Note (pistes travaillées)
        uint64_t practiceMask = 0;                                   // pistes travaillées (bit i = piste i)
        MidiSong();
        ~MidiSong();
    };
    void fileLoad(std::shared_ptr<MidiSong> song);                  // nul : décharge
    void filePlay(bool on) { filePlaying_ = on; }
    bool filePlaying() const { return filePlaying_.load(); }
    void fileStop() { filePlaying_ = false; fileSeek(0); }
    void fileSeek(uint64_t sample) { fileSeek_ = int64_t(sample); }
    void fileTempo(float scale) { fileTempo_ = std::clamp(scale, 0.30f, 1.50f); }
    float fileTempo() const { return fileTempo_.load(); }
    void fileLoop(bool on, uint64_t a, uint64_t b) { fileLoopA_ = a; fileLoopB_ = b; fileLoop_ = on; }
    void fileWait(bool on) { fileWait_ = on; }
    bool fileWaitOn() const { return fileWait_.load(); }
    // Entrée de l'élève (clavier à l'écran, AZERTY, souris) : même file que l'entrée MIDI matérielle.
    void studentInput(uint8_t status, uint8_t d1, uint8_t d2, bool alreadyAudible = false);
    midisched::SpscRing<uint32_t, 1024>* midiInRing() { return &midiInRing_; }  // pour MidiInPort::openPort
    // enregistrement (overdub) : messages de l'entrée MIDI matérielle datés en noires, relevés par l'interface
    struct RecEv { uint32_t m = 0; double beat = 0; };
    std::atomic<bool> recCapture{false};
    bool popRec(RecEv& e) { return recRing_.pop(e); }
    void setInputInstrument(const std::string& inst);               // instrument joué par l'entrée de l'élève
    std::atomic<bool> midiThru{false};                               // entrée renvoyée vers la sortie MIDI
    std::atomic<int> liveTrack{-1};                                  // piste sélectionnée (entrée MIDI → son plug-in)

    struct FileTelem {
        uint64_t sample = 0, tick = 0;
        bool loaded = false, playing = false, waiting = false;
        audio::quest::NoteMask expected, held, wrong, sounding;
        audio::quest::QuestStats stats;
        uint32_t step = 0, steps = 0;
        char chord[32] = {};
        int8_t keySig = 0;
        bool keyMinor = false;
        uint32_t inCount = 0;
    };
    FileTelem fileTelemetry();                                       // fil UI (libère aussi l'ancien morceau)

private:
    struct Voice;
    void startNote(const Snapshot& s, int track, const std::string& inst, int midi, int vel, double durBeats,
                   double durSeconds, uint32_t delay, float bpm, int liveTag = -1, float gl = 0, float gs = 0.5f, uint8_t gc = 0);
    void click(bool accent, uint32_t delay);

    std::shared_ptr<const Snapshot> snap_;
    std::mutex snapMu_;
    std::atomic<bool> playing_{false};
    std::atomic<double> pos_{0};
    std::atomic<double> seekTo_{-1};

    struct Pending { std::string inst; int midi, vel; double sec; int track; int op = 0; std::shared_ptr<const void> bank; };  // op : 0 note, 1 appui, 2 relâchement
    std::vector<Pending> pending_;
    std::mutex pendMu_;

    struct Seq { std::vector<SeqEv> evs; double bpm = 90, len = 4, pos = 0; std::string inst; bool loop = false; size_t next = 0; };
    std::shared_ptr<Seq> seqPending_;
    bool seqStop_ = false;
    std::mutex seqMu_;
    std::shared_ptr<Seq> seq_;
    std::atomic<bool> seqOn_{false};
    std::atomic<double> seqBeat_{0};
    std::atomic<int> seqId_{0};

    // écoute d'une boucle audio : passage UI → audio sous verrou essayé (try_lock), sans allocation côté audio
    std::mutex prevMu_;
    std::shared_ptr<const std::vector<float>> prevPending_, prev_;
    bool prevSet_ = false, prevLoopPending_ = false, prevLoop_ = false;
    size_t prevPos_ = 0;
    std::atomic<bool> prevOn_{false};

    void* mic_ = nullptr;
    std::string micErr_;
    std::vector<float> ring_ = std::vector<float>(1 << 16);
    std::atomic<size_t> ringW_{0};
    std::atomic<float> micLv_{0};
    std::atomic<bool> rec_{false};
    std::atomic<size_t> recN_{0};
    std::vector<float> recBuf_;
    std::mutex recMu_;

    std::array<std::unique_ptr<fx::Chain>, kMaxTracks> chains_{};
    std::array<uint64_t, kMaxTracks> chainHash_{};
    std::array<autom::Eq3, kMaxTracks> eqs_{};    // égaliseur 3 bandes par piste
    std::vector<float> tbuf_;          // tampons stéréo par piste (pistes avec effets)
    std::vector<float> sendR_, sendD_, sendA_;   // bus d'envoi (réverbération, écho, ambiance)
    std::unique_ptr<std::array<strip::Strip, 64>> strips_;
    std::array<std::array<float, 3>, kMaxTracks> sendLv_{};   // niveaux d'envoi du bloc précédent (rampe)
    std::unique_ptr<strip::Reverb<4>> rev_;
    std::unique_ptr<strip::Reverb<1>> amb_;
    std::unique_ptr<strip::Echo> echo_;
    int fxTail_ = 0;                   // queue des retours après le dernier envoi
    static constexpr uint32_t kMaxFrames = 8192;

    // plug-ins (CLAP, VST3) par piste : file d'événements datés (tableaux fixes) et tampons de rendu
    struct PlugRt;
    std::unique_ptr<std::array<PlugRt, kMaxTracks>> prt_;
    bool offline_ = false;   // instance de rendu hors temps réel (export)
    void plugNote(int track, int midi, int vel, uint32_t delay, int64_t holdFrames);
    void plugMidi(int track, uint8_t st, uint8_t d1, uint8_t d2, uint32_t delay);
    void renderPlugins(const Snapshot* s, float* out, uint32_t frames, float* tl, const plug::Transport& tp);

    struct BankRt;                       // échantillonneurs par piste (voice_engine.hpp)
    std::unique_ptr<BankRt> brt_;
    std::atomic<int> telemTrack_{-1};
    void bankNote(int slot, const std::shared_ptr<const void>& bank, int midi, int vel, uint32_t delay, int64_t holdFrames, float gl = 0,
                  float gs = 0.5f, uint8_t gc = 0);
    void renderBanks(const Snapshot* s, float* out, uint32_t frames, float* tl, float* (*tbuf)(void*, int), void* ctx);

    std::vector<Voice>* voices_ = nullptr;
    std::shared_ptr<const Snapshot> cachedSnap_;   // instantané lu par le fil audio (propre à l'instance)
    unsigned rr_ = 0;                              // alternance des échantillons de batterie
    bool allocate();
    std::array<std::atomic<float>, 2> master_{};
    std::array<std::atomic<float>, kMaxTracks> trackLv_{};
    void* device_ = nullptr;
    bool ok_ = false;
    std::string backend_;
    uint64_t frameCount_ = 0;

    midisched::SpscRing<midisched::Ev, 8192> midiRing_;
    std::atomic<bool> midiExt_{false};
    std::atomic<uint64_t> refFrame_{0};
    std::atomic<int64_t> refNs_{0};
    std::atomic<uint32_t> midiDrops_{0};
    bool midiWasPlaying_ = false;
    uint8_t repPass_[8] = {};      // reprises (1re / 2e fois) : passage en cours de chacune
    bool repWasPlaying_ = false;
    bool chaseWasPlaying_ = false;   // reprise des notes tenues au départ de la lecture
    uint32_t midiTag_ = 0;
    // lecteur de fichiers MIDI
    struct FileRt;
    std::unique_ptr<FileRt> frt_;
    std::mutex fileMu_;
    std::shared_ptr<MidiSong> filePending_, fileOld_;
    bool fileSet_ = false;
    std::shared_ptr<const std::string> inInstPending_;
    bool inInstSet_ = false;
    std::atomic<bool> filePlaying_{false}, fileLoop_{false}, fileWait_{false};
    std::atomic<float> fileTempo_{1.f};
    std::atomic<int64_t> fileSeek_{-1};
    std::atomic<uint64_t> fileLoopA_{0}, fileLoopB_{0};
    alignas(64) midisched::SpscRing<uint32_t, 1024> midiInRing_;   // MidiInPort (rappel système)
    alignas(64) midisched::SpscRing<uint32_t, 1024> uiInRing_;     // clavier / souris (fil UI)
    alignas(64) midisched::SpscRing<RecEv, 1024> recRing_;        // prise MIDI (fil audio → interface)
    TripleBuffer<FileTelem> fileTelem_;
    void renderFile(const Snapshot* s, float* out, uint32_t frames, float bpm);
    void fileNote(int ch, uint8_t n, uint8_t vel, uint32_t delay, const Snapshot* s, float bpm);
    void fileOff(int ch, uint8_t n, uint32_t delay);
    void fileAllOff();

    void pushMidi(uint64_t frame, uint8_t st, uint8_t d1, uint8_t d2, uint32_t tag = 0) {
        if (!midiRing_.push({frame, st, d1, d2, tag})) midiDrops_.fetch_add(1);
    }
};

Audio& audio();

}  // namespace sq

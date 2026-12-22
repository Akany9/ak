// Hôte de plug-ins tiers : CLAP et VST3, chargés directement depuis leur fichier (.clap, .vst3).
// Les en-têtes d'API (third_party/clap : MIT, third_party/vst3_c_api : BSD-3, Steinberg) ne décrivent que
// l'interface binaire : aucune bibliothèque n'est liée, le plug-in est ouvert à l'exécution (dlopen / LoadLibrary).
//
// Fils :
//   - fil principal (interface) : chargement, activation, paramètres, état, fenêtre d'édition, idle() à chaque image ;
//   - fil audio : process(), sans allocation ni verrou côté hôte (événements et paramètres dans des tableaux fixes).
#pragma once
#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "core/midi_schedule.hpp"

namespace sq::plug {

enum class Format : uint8_t { Clap, Vst3, App, Builtin };   // App : application autonome (.exe) intégrée dans une fenêtre ;
                                                            // Builtin : instrument ou effet intégré (builtin_plugins.hpp)

struct Info {
    Format fmt = Format::Clap;
    std::string path;        // fichier (.clap, .vst3) ou dossier de paquet .vst3
    std::string id;          // CLAP : identifiant ; VST3 : classe (32 car. hexadécimaux)
    std::string name, vendor, version, category;
    bool instrument = true;  // instrument (notes → son) ; sinon effet
};

// Clé d'instrument stockée dans Track::inst : « plug:<format>|<id>|<chemin> »
std::string key(const Info& i);
bool isPluginKey(const std::string& inst);
bool parseKey(const std::string& inst, Info* out);   // format, id et chemin (nom à compléter par sonde)
const char* formatName(Format f);

// Fichiers de plug-ins des dossiers standard (VST3, CLAP) du système et de l'utilisateur ; pas de chargement.
std::vector<std::string> standardDirs();
std::vector<std::string> listFiles(const std::vector<std::string>& dirs);
// Ouvre le fichier et énumère ses classes (instruments et effets). err : raison en cas d'échec.
std::vector<Info> probe(const std::string& path, std::string* err);
// Classes d'un paquet .vst3 lues dans Contents/Resources/moduleinfo.json (SDK ≥ 3.7.5), sans charger le binaire ; vide si absent.
std::vector<Info> probeModuleInfo(const std::string& bundle, std::string* err);
int binaryBits(const std::string& file);          // 64, 32 ou 0 (inconnu) d'après l'en-tête PE / ELF
std::string loadErrorText(unsigned long code);    // erreur de LoadLibrary expliquée (Windows)

struct Param {
    uint32_t id = 0;
    std::string name, module;
    double min = 0, max = 1, def = 0;
    int steps = 0;           // 0 : continu ; sinon nombre de pas
    bool hidden = false, readOnly = false;
};

// Événement MIDI court daté (trame dans le bloc courant)
struct Ev { uint32_t at; uint8_t st, d1, d2; };

// transport du projet au début du bloc (tempo, mesure, position) : arpèges, séquences et effets synchronisés
struct Transport {
    double tempo = 120;            // noires par minute
    int num = 4, den = 4;          // signature
    bool playing = false;
    double beat = 0;               // position en noires
    double barStart = 0;           // début de la mesure courante, en noires
    int bar = 0;                   // numéro de mesure (0 au début)
    bool loop = false;
    double loopS = 0, loopE = 0;   // boucle, en noires
};

class Instance {
public:
    virtual ~Instance() = default;
    const Info& info() const { return info_; }
    const std::string& error() const { return err_; }

    // ---- fil principal
    virtual bool activate(double rate, uint32_t maxFrames) = 0;
    virtual void deactivate() = 0;
    virtual std::vector<Param> params() = 0;
    virtual double param(uint32_t id) = 0;                   // valeur réelle (min..max)
    virtual std::string paramText(uint32_t id, double v) = 0;
    void setParam(uint32_t id, double v);                    // file vers le fil audio (+ contrôleur VST3)
    virtual std::vector<uint8_t> saveState() = 0;
    virtual bool loadState(const std::vector<uint8_t>& s) = 0;
    virtual void idle() {}                                   // rappels demandés par le plug-in, minuteries, descripteurs

    // fenêtre d'édition : parent = HWND (Windows) ou identifiant de fenêtre X11 (Linux)
    virtual bool hasEditor() = 0;
    virtual bool openEditor(void* parent, int* w, int* h) = 0;
    virtual void closeEditor() = 0;
    virtual bool editorResizable() { return false; }
    virtual bool resizeEditor(int* /*w*/, int* /*h*/) { return false; }   // propose la taille, renvoie celle acceptée
    // demande de redimensionnement venue du plug-in (lue par la fenêtre hôte)
    bool takeResizeRequest(int* w, int* h);
    bool editorOpen() const { return editorOpen_; }
    bool takeEditorClosed() { return guiClosed_.exchange(false); }

    // ---- fil audio : L, R remis à zéro puis remplis (instrument) ou traités sur place (effet)
    void process(const Ev* ev, uint32_t nev, float* L, float* R, uint32_t frames, bool offline = false,
                 const Transport* tp = nullptr);
    bool active() const { return active_.load(std::memory_order_acquire); }
    // Rendu hors temps réel (export) : le fil temps réel rend du silence tant que l'export tient le plug-in,
    // et l'export appelle process(..., offline = true).
    void beginExclusive();
    void endExclusive();

    // ---- compteurs (diagnostic, tests)
    std::atomic<uint32_t> blocks{0};

protected:
    friend std::unique_ptr<Instance> load(const Info& i, std::string* err);
    virtual void doProcess(const Ev* ev, uint32_t nev, float* L, float* R, uint32_t frames, bool offline,
                           const Transport& tp) = 0;
    virtual void editParam(uint32_t /*id*/, double /*v*/) {}         // fil principal : contrôleur (VST3)
    void requestResize(int w, int h) { reqW_ = w; reqH_ = h; reqResize_ = true; }
    // modifications de paramètres en attente pour le fil audio
    struct PChange { uint32_t id; double v; };
    midisched::SpscRing<PChange, 512> pin_;
    // changements faits par l'éditeur VST3 (performEdit), poussés depuis le fil principal
    void markActive(bool on);

    Info info_;
    std::string err_;
    bool editorOpen_ = false;
    std::atomic<bool> guiClosed_{false};
    std::atomic<bool> active_{false}, excl_{false};
    std::atomic<int> inProcess_{0};
    std::atomic<int> reqW_{0}, reqH_{0};
    std::atomic<bool> reqResize_{false};
};

std::unique_ptr<Instance> load(const Info& i, std::string* err);

// Base64 (état des plug-ins dans le projet)
std::string b64(const std::vector<uint8_t>& d);
std::vector<uint8_t> unb64(const std::string& s);

}  // namespace sq::plug

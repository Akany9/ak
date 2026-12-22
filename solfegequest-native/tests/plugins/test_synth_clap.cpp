// Plug-in CLAP de test : synthé sinus polyphonique (16 voix), un paramètre « Volume », état, interface
// minimale (fenêtre enfant colorée : X11 sous Linux, Win32 sous Windows). Sert aux tests de l'hôte.
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "../../third_party/clap/clap/clap.h"

#ifdef _WIN32
#include <windows.h>
#else
#include <X11/Xlib.h>
#endif

namespace {

constexpr clap_id kGain = 7;

struct Voice { int key = -1; double ph = 0, f = 0; float env = 0; bool rel = false; };

struct Synth {
    clap_plugin p{};
    const clap_host* host = nullptr;
    double rate = 44100, gain = 0.5;
    Voice v[16];
    // interface
    bool guiCreated = false;
    uint32_t gw = 320, gh = 180;
#ifdef _WIN32
    HWND child = nullptr;
#else
    Display* dpy = nullptr;
    Window child = 0;
#endif
};

Synth* S(const clap_plugin* p) { return static_cast<Synth*>(p->plugin_data); }

const char* const kFeatures[] = {CLAP_PLUGIN_FEATURE_INSTRUMENT, CLAP_PLUGIN_FEATURE_SYNTHESIZER, nullptr};
const clap_plugin_descriptor kDesc = {CLAP_VERSION, "org.solfegequest.test-sine", "Sinus de test", "Solfège Quest (tests)", "", "", "",
                                      "1.0", "Synthé sinus pour les tests de l'hôte", kFeatures};

// ---- paramètres
uint32_t pCount(const clap_plugin*) { return 1; }
bool pInfo(const clap_plugin*, uint32_t i, clap_param_info* info) {
    if (i) return false;
    std::memset(info, 0, sizeof *info);
    info->id = kGain;
    info->flags = CLAP_PARAM_IS_AUTOMATABLE;
    std::strcpy(info->name, "Volume");
    info->min_value = 0;
    info->max_value = 1;
    info->default_value = 0.5;
    return true;
}
bool pValue(const clap_plugin* p, clap_id id, double* v) {
    if (id != kGain) return false;
    *v = S(p)->gain;
    return true;
}
bool pToText(const clap_plugin*, clap_id id, double v, char* out, uint32_t n) {
    if (id != kGain) return false;
    std::snprintf(out, n, "%d %%", int(std::lround(v * 100)));
    return true;
}
bool pFromText(const clap_plugin*, clap_id, const char*, double*) { return false; }
void applyParams(Synth* s, const clap_input_events* in) {
    for (uint32_t i = 0, n = in->size(in); i < n; ++i) {
        auto* h = in->get(in, i);
        if (h->space_id == CLAP_CORE_EVENT_SPACE_ID && h->type == CLAP_EVENT_PARAM_VALUE) {
            auto* e = reinterpret_cast<const clap_event_param_value*>(h);
            if (e->param_id == kGain) s->gain = e->value;
        }
    }
}
void pFlush(const clap_plugin* p, const clap_input_events* in, const clap_output_events*) { applyParams(S(p), in); }
const clap_plugin_params kParams = {pCount, pInfo, pValue, pToText, pFromText, pFlush};

// ---- état
bool stSave(const clap_plugin* p, const clap_ostream* o) { return o->write(o, &S(p)->gain, sizeof(double)) == sizeof(double); }
bool stLoad(const clap_plugin* p, const clap_istream* i) {
    double g;
    if (i->read(i, &g, sizeof g) != sizeof g) return false;
    S(p)->gain = g;
    return true;
}
const clap_plugin_state kState = {stSave, stLoad};

// ---- ports
uint32_t apCount(const clap_plugin*, bool in) { return in ? 0 : 1; }
bool apGet(const clap_plugin*, uint32_t i, bool in, clap_audio_port_info* info) {
    if (in || i) return false;
    std::memset(info, 0, sizeof *info);
    info->id = 0;
    std::strcpy(info->name, "Sortie");
    info->flags = CLAP_AUDIO_PORT_IS_MAIN;
    info->channel_count = 2;
    info->port_type = CLAP_PORT_STEREO;
    info->in_place_pair = CLAP_INVALID_ID;
    return true;
}
const clap_plugin_audio_ports kAPorts = {apCount, apGet};
uint32_t npCount(const clap_plugin*, bool in) { return in ? 1 : 0; }
bool npGet(const clap_plugin*, uint32_t i, bool in, clap_note_port_info* info) {
    if (!in || i) return false;
    std::memset(info, 0, sizeof *info);
    info->supported_dialects = CLAP_NOTE_DIALECT_CLAP | CLAP_NOTE_DIALECT_MIDI;
    info->preferred_dialect = CLAP_NOTE_DIALECT_CLAP;
    std::strcpy(info->name, "Notes");
    return true;
}
const clap_plugin_note_ports kNPorts = {npCount, npGet};

// ---- interface
#ifdef _WIN32
const char* kApi = CLAP_WINDOW_API_WIN32;
#else
const char* kApi = CLAP_WINDOW_API_X11;
#endif
bool gSupported(const clap_plugin*, const char* api, bool floating) { return !floating && !std::strcmp(api, kApi); }
bool gPreferred(const clap_plugin*, const char** api, bool* floating) { *api = kApi; *floating = false; return true; }
bool gCreate(const clap_plugin* p, const char* api, bool floating) {
    if (!gSupported(p, api, floating)) return false;
    S(p)->guiCreated = true;
    return true;
}
void gDestroy(const clap_plugin* p) {
    Synth* s = S(p);
#ifdef _WIN32
    if (s->child) DestroyWindow(s->child);
    s->child = nullptr;
#else
    if (s->dpy) {
        if (s->child) XDestroyWindow(s->dpy, s->child);
        XCloseDisplay(s->dpy);
    }
    s->dpy = nullptr;
    s->child = 0;
#endif
    s->guiCreated = false;
}
bool gScale(const clap_plugin*, double) { return false; }
bool gSize(const clap_plugin* p, uint32_t* w, uint32_t* h) { *w = S(p)->gw; *h = S(p)->gh; return true; }
bool gCanResize(const clap_plugin*) { return true; }
bool gHints(const clap_plugin*, clap_gui_resize_hints*) { return false; }
bool gAdjust(const clap_plugin*, uint32_t* w, uint32_t* h) { if (*w < 100) *w = 100; if (*h < 60) *h = 60; return true; }
bool gSetSize(const clap_plugin* p, uint32_t w, uint32_t h) {
    Synth* s = S(p);
    s->gw = w;
    s->gh = h;
#ifdef _WIN32
    if (s->child) SetWindowPos(s->child, nullptr, 0, 0, int(w), int(h), SWP_NOZORDER | SWP_NOMOVE);
#else
    if (s->dpy && s->child) { XResizeWindow(s->dpy, s->child, w, h); XFlush(s->dpy); }
#endif
    return true;
}
bool gSetParent(const clap_plugin* p, const clap_window* w) {
    Synth* s = S(p);
#ifdef _WIN32
    static bool reg = false;
    if (!reg) {
        WNDCLASSW wc{};
        wc.lpfnWndProc = DefWindowProcW;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = L"SqTestSineGui";
        wc.hbrBackground = CreateSolidBrush(RGB(30, 160, 120));
        RegisterClassW(&wc);
        reg = true;
    }
    s->child = CreateWindowExW(0, L"SqTestSineGui", L"", WS_CHILD | WS_VISIBLE, 0, 0, int(s->gw), int(s->gh), static_cast<HWND>(w->win32), nullptr,
                               GetModuleHandleW(nullptr), nullptr);
    return s->child != nullptr;
#else
    s->dpy = XOpenDisplay(nullptr);
    if (!s->dpy) return false;
    s->child = XCreateSimpleWindow(s->dpy, Window(w->x11), 0, 0, s->gw, s->gh, 0, 0, 0x1EA078);
    XMapWindow(s->dpy, s->child);
    XFlush(s->dpy);
    return true;
#endif
}
bool gTransient(const clap_plugin*, const clap_window*) { return false; }
void gTitle(const clap_plugin*, const char*) {}
bool gShow(const clap_plugin*) { return true; }
bool gHide(const clap_plugin*) { return true; }
const clap_plugin_gui kGui = {gSupported, gPreferred, gCreate, gDestroy, gScale, gSize, gCanResize, gHints, gAdjust, gSetSize, gSetParent,
                              gTransient, gTitle, gShow, gHide};

// ---- plug-in
bool init(const clap_plugin*) { return true; }
void destroy(const clap_plugin* p) {
    if (S(p)->guiCreated) gDestroy(p);
    delete S(p);
}
bool activate(const clap_plugin* p, double sr, uint32_t, uint32_t) { S(p)->rate = sr; return true; }
void deactivate(const clap_plugin*) {}
bool startProc(const clap_plugin*) { return true; }
void stopProc(const clap_plugin*) {}
void reset(const clap_plugin* p) { for (auto& v : S(p)->v) v = Voice{}; }

void noteOn(Synth* s, int key, double vel) {
    Voice* best = &s->v[0];
    for (auto& v : s->v) if (v.key < 0 && v.env <= 0) { best = &v; break; }
    best->key = key;
    best->f = 440.0 * std::pow(2.0, (key - 69) / 12.0);
    best->env = float(vel);
    best->rel = false;
}
void noteOff(Synth* s, int key) {
    for (auto& v : s->v) if (v.key == key && !v.rel) v.rel = true;
}

}  // namespace
// dernier transport reçu (lu par le test de l'hôte) : tempo, position en noires, lecture, numérateur
extern "C" {
CLAP_EXPORT double sq_test_transport[4] = {0, 0, 0, 0};
}
namespace {

clap_process_status process(const clap_plugin* p, const clap_process* pr) {
    Synth* s = S(p);
    if (const clap_event_transport* t = pr->transport) {
        sq_test_transport[0] = t->tempo;
        sq_test_transport[1] = double(t->song_pos_beats) / double(CLAP_BEATTIME_FACTOR);
        sq_test_transport[2] = (t->flags & CLAP_TRANSPORT_IS_PLAYING) ? 1 : 0;
        sq_test_transport[3] = t->tsig_num;
    }
    float* L = pr->audio_outputs[0].data32[0];
    float* R = pr->audio_outputs[0].data32[1];
    const clap_input_events* in = pr->in_events;
    uint32_t nev = in->size(in), ei = 0;
    for (uint32_t i = 0; i < pr->frames_count; ++i) {
        while (ei < nev) {
            auto* h = in->get(in, ei);
            if (h->time > i) break;
            ++ei;
            if (h->space_id != CLAP_CORE_EVENT_SPACE_ID) continue;
            if (h->type == CLAP_EVENT_NOTE_ON) { auto* e = reinterpret_cast<const clap_event_note*>(h); noteOn(s, e->key, e->velocity); }
            else if (h->type == CLAP_EVENT_NOTE_OFF) noteOff(s, reinterpret_cast<const clap_event_note*>(h)->key);
            else if (h->type == CLAP_EVENT_MIDI) {
                auto* e = reinterpret_cast<const clap_event_midi*>(h);
                if ((e->data[0] & 0xF0) == 0x90 && e->data[2]) noteOn(s, e->data[1], e->data[2] / 127.0);
                else if ((e->data[0] & 0xF0) == 0x80 || (e->data[0] & 0xF0) == 0x90) noteOff(s, e->data[1]);
            } else if (h->type == CLAP_EVENT_PARAM_VALUE) {
                auto* e = reinterpret_cast<const clap_event_param_value*>(h);
                if (e->param_id == kGain) s->gain = e->value;
            }
        }
        double x = 0;
        for (auto& v : s->v) {
            if (v.env <= 0) continue;
            v.ph += v.f / s->rate;
            if (v.ph >= 1) v.ph -= 1;
            x += std::sin(6.283185307179586 * v.ph) * v.env;
            if (v.rel) { v.env -= float(1.0 / (0.05 * s->rate)); if (v.env <= 0) { v.env = 0; v.key = -1; } }
        }
        L[i] = R[i] = float(x * s->gain * 0.3);
    }
    return CLAP_PROCESS_CONTINUE;
}
const void* getExt(const clap_plugin*, const char* id) {
    if (!std::strcmp(id, CLAP_EXT_PARAMS)) return &kParams;
    if (!std::strcmp(id, CLAP_EXT_STATE)) return &kState;
    if (!std::strcmp(id, CLAP_EXT_AUDIO_PORTS)) return &kAPorts;
    if (!std::strcmp(id, CLAP_EXT_NOTE_PORTS)) return &kNPorts;
    if (!std::strcmp(id, CLAP_EXT_GUI)) return &kGui;
    return nullptr;
}
void onMain(const clap_plugin*) {}

uint32_t fCount(const clap_plugin_factory*) { return 1; }
const clap_plugin_descriptor* fDesc(const clap_plugin_factory*, uint32_t i) { return i ? nullptr : &kDesc; }
const clap_plugin* fCreate(const clap_plugin_factory*, const clap_host* host, const char* id) {
    if (std::strcmp(id, kDesc.id)) return nullptr;
    auto* s = new Synth;
    s->host = host;
    s->p = {&kDesc, s, init, destroy, activate, deactivate, startProc, stopProc, reset, process, getExt, onMain};
    return &s->p;
}
const clap_plugin_factory kFactory = {fCount, fDesc, fCreate};

bool eInit(const char*) { return true; }
void eDeinit() {}
const void* eFactory(const char* id) { return !std::strcmp(id, CLAP_PLUGIN_FACTORY_ID) ? &kFactory : nullptr; }

}  // namespace

extern "C" CLAP_EXPORT const clap_plugin_entry clap_entry = {CLAP_VERSION, eInit, eDeinit, eFactory};

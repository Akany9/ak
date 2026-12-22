// Plug-in VST3 de test (API C) : synthé sinus, composant et contrôleur réunis dans un seul objet, un paramètre
// « Volume » (id 7), état. Sert aux tests de l'hôte ; pas d'interface graphique (createView renvoie nul).
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>

#include "../../third_party/vst3_c_api/vst3_c_api.h"

#ifdef _WIN32
#define TEST_EXPORT_VAR __declspec(dllexport)
#define EXPORT extern "C" TEST_EXPORT_VAR
#else
#define TEST_EXPORT_VAR __attribute__((visibility("default")))
#define EXPORT extern "C" TEST_EXPORT_VAR
#endif

namespace {

using tresult = Steinberg_tresult;
bool same(const Steinberg_TUID a, const Steinberg_TUID b) { return std::memcmp(a, b, 16) == 0; }
const Steinberg_TUID kCid = SMTG_INLINE_UID(0x5133A11E, 0x0BEE4A1D, 0x9E1F7E57, 0x51E05EED);
constexpr Steinberg_Vst_ParamID kGain = 7;

struct Voice { int key = -1; double ph = 0, f = 0; float env = 0; bool rel = false; };

struct Plug {
    Steinberg_Vst_IComponentVtbl* compVt = nullptr;
    Steinberg_Vst_IAudioProcessorVtbl* procVt = nullptr;
    Steinberg_Vst_IEditControllerVtbl* ctrlVt = nullptr;
    std::atomic<uint32_t> ref{1};
    double rate = 44100, gain = 0.5;
    Voice v[16];
};
Plug* fromComp(void* t) { return static_cast<Plug*>(t); }
Plug* fromProc(void* t) { return reinterpret_cast<Plug*>(static_cast<char*>(t) - offsetof(Plug, procVt)); }
Plug* fromCtrl(void* t) { return reinterpret_cast<Plug*>(static_cast<char*>(t) - offsetof(Plug, ctrlVt)); }

tresult qi(Plug* p, const Steinberg_TUID iid, void** o) {
    if (same(iid, Steinberg_FUnknown_iid) || same(iid, Steinberg_IPluginBase_iid) || same(iid, Steinberg_Vst_IComponent_iid)) *o = &p->compVt;
    else if (same(iid, Steinberg_Vst_IAudioProcessor_iid)) *o = &p->procVt;
    else if (same(iid, Steinberg_Vst_IEditController_iid)) *o = &p->ctrlVt;
    else { *o = nullptr; return Steinberg_kNoInterface; }
    p->ref++;
    return Steinberg_kResultOk;
}
uint32_t addRef(Plug* p) { return ++p->ref; }
uint32_t release(Plug* p) {
    uint32_t r = --p->ref;
    if (!r) delete p;
    return r;
}

// ---- composant
Steinberg_Vst_IComponentVtbl gComp = {
    [](void* t, const Steinberg_TUID iid, void** o) { return qi(fromComp(t), iid, o); },
    [](void* t) { return addRef(fromComp(t)); },
    [](void* t) { return release(fromComp(t)); },
    [](void*, Steinberg_FUnknown*) -> tresult { return Steinberg_kResultOk; },
    [](void*) -> tresult { return Steinberg_kResultOk; },
    [](void*, Steinberg_TUID) -> tresult { return Steinberg_kResultFalse; },
    [](void*, Steinberg_Vst_IoMode) -> tresult { return Steinberg_kResultOk; },
    [](void*, Steinberg_Vst_MediaType type, Steinberg_Vst_BusDirection dir) -> Steinberg_int32 {
        if (type == Steinberg_Vst_MediaTypes_kAudio) return dir == Steinberg_Vst_BusDirections_kOutput ? 1 : 0;
        return dir == Steinberg_Vst_BusDirections_kInput ? 1 : 0;
    },
    [](void*, Steinberg_Vst_MediaType type, Steinberg_Vst_BusDirection dir, Steinberg_int32 i, Steinberg_Vst_BusInfo* b) -> tresult {
        if (i) return Steinberg_kInvalidArgument;
        std::memset(b, 0, sizeof *b);
        b->mediaType = type;
        b->direction = dir;
        b->channelCount = type == Steinberg_Vst_MediaTypes_kAudio ? 2 : 16;
        b->busType = 0;
        b->flags = 1;
        return Steinberg_kResultOk;
    },
    [](void*, Steinberg_Vst_RoutingInfo*, Steinberg_Vst_RoutingInfo*) -> tresult { return Steinberg_kResultFalse; },
    [](void*, Steinberg_Vst_MediaType, Steinberg_Vst_BusDirection, Steinberg_int32, Steinberg_TBool) -> tresult { return Steinberg_kResultOk; },
    [](void* t, Steinberg_TBool) -> tresult { for (auto& v : fromComp(t)->v) v = Voice{}; return Steinberg_kResultOk; },
    [](void* t, Steinberg_IBStream* s) -> tresult {
        double g;
        Steinberg_int32 n = 0;
        if (s->lpVtbl->read(s, &g, sizeof g, &n) != Steinberg_kResultOk || n != sizeof g) return Steinberg_kResultFalse;
        fromComp(t)->gain = g;
        return Steinberg_kResultOk;
    },
    [](void* t, Steinberg_IBStream* s) -> tresult {
        Steinberg_int32 n = 0;
        return s->lpVtbl->write(s, &fromComp(t)->gain, sizeof(double), &n);
    },
};

// dernier transport reçu (lu par le test de l'hôte) : tempo, position en noires, lecture, numérateur
}  // namespace
extern "C" {
TEST_EXPORT_VAR double sq_test_transport[4] = {0, 0, 0, 0};
}
namespace {
// ---- processeur
void noteOn(Plug* p, int key, float vel) {
    Voice* best = &p->v[0];
    for (auto& v : p->v) if (v.key < 0 && v.env <= 0) { best = &v; break; }
    best->key = key;
    best->f = 440.0 * std::pow(2.0, (key - 69) / 12.0);
    best->env = vel;
    best->rel = false;
}
Steinberg_Vst_IAudioProcessorVtbl gProc = {
    [](void* t, const Steinberg_TUID iid, void** o) { return qi(fromProc(t), iid, o); },
    [](void* t) { return addRef(fromProc(t)); },
    [](void* t) { return release(fromProc(t)); },
    [](void*, Steinberg_Vst_SpeakerArrangement*, Steinberg_int32, Steinberg_Vst_SpeakerArrangement* o, Steinberg_int32 n) -> tresult {
        return n == 1 && o[0] == Steinberg_Vst_SpeakerArr_kStereo ? Steinberg_kResultOk : Steinberg_kResultFalse;
    },
    [](void*, Steinberg_Vst_BusDirection, Steinberg_int32, Steinberg_Vst_SpeakerArrangement* a) -> tresult { *a = Steinberg_Vst_SpeakerArr_kStereo; return Steinberg_kResultOk; },
    [](void*, Steinberg_int32 s) -> tresult { return s == Steinberg_Vst_SymbolicSampleSizes_kSample32 ? Steinberg_kResultOk : Steinberg_kResultFalse; },
    [](void*) -> Steinberg_uint32 { return 0; },
    [](void* t, Steinberg_Vst_ProcessSetup* s) -> tresult { fromProc(t)->rate = s->sampleRate; return Steinberg_kResultOk; },
    [](void*, Steinberg_TBool) -> tresult { return Steinberg_kResultOk; },
    [](void* t, Steinberg_Vst_ProcessData* d) -> tresult {
        Plug* p = fromProc(t);
        if (auto* c = d->processContext) {
            sq_test_transport[0] = c->tempo;
            sq_test_transport[1] = c->projectTimeMusic;
            sq_test_transport[2] = (c->state & Steinberg_Vst_ProcessContext_StatesAndFlags_kPlaying) ? 1 : 0;
            sq_test_transport[3] = c->timeSigNumerator;
        }
        if (auto* pc = d->inputParameterChanges) {
            for (Steinberg_int32 i = 0, n = pc->lpVtbl->getParameterCount(pc); i < n; ++i) {
                auto* q = pc->lpVtbl->getParameterData(pc, i);
                if (q->lpVtbl->getParameterId(q) != kGain) continue;
                Steinberg_int32 off;
                double v;
                if (q->lpVtbl->getPoint(q, q->lpVtbl->getPointCount(q) - 1, &off, &v) == Steinberg_kResultOk) p->gain = v;
            }
        }
        if (d->numOutputs < 1 || !d->outputs[0].Steinberg_Vst_AudioBusBuffers_channelBuffers32) return Steinberg_kResultOk;
        float* L = d->outputs[0].Steinberg_Vst_AudioBusBuffers_channelBuffers32[0];
        float* R = d->outputs[0].Steinberg_Vst_AudioBusBuffers_channelBuffers32[1];
        auto* ev = d->inputEvents;
        Steinberg_int32 nev = ev ? ev->lpVtbl->getEventCount(ev) : 0, ei = 0;
        for (Steinberg_int32 i = 0; i < d->numSamples; ++i) {
            Steinberg_Vst_Event e;
            while (ei < nev && ev->lpVtbl->getEvent(ev, ei, &e) == Steinberg_kResultOk && e.sampleOffset <= i) {
                ++ei;
                if (e.type == Steinberg_Vst_Event_EventTypes_kNoteOnEvent) noteOn(p, e.Steinberg_Vst_Event_noteOn.pitch, e.Steinberg_Vst_Event_noteOn.velocity);
                else if (e.type == Steinberg_Vst_Event_EventTypes_kNoteOffEvent)
                    for (auto& v : p->v) if (v.key == e.Steinberg_Vst_Event_noteOff.pitch) v.rel = true;
            }
            double x = 0;
            for (auto& v : p->v) {
                if (v.env <= 0) continue;
                v.ph += v.f / p->rate;
                if (v.ph >= 1) v.ph -= 1;
                x += std::sin(6.283185307179586 * v.ph) * v.env;
                if (v.rel) { v.env -= float(1.0 / (0.05 * p->rate)); if (v.env <= 0) { v.env = 0; v.key = -1; } }
            }
            L[i] = R[i] = float(x * p->gain * 0.3);
        }
        return Steinberg_kResultOk;
    },
    [](void*) -> Steinberg_uint32 { return 0; },
};

// ---- contrôleur
Steinberg_Vst_IEditControllerVtbl gCtrl = {
    [](void* t, const Steinberg_TUID iid, void** o) { return qi(fromCtrl(t), iid, o); },
    [](void* t) { return addRef(fromCtrl(t)); },
    [](void* t) { return release(fromCtrl(t)); },
    [](void*, Steinberg_FUnknown*) -> tresult { return Steinberg_kResultOk; },
    [](void*) -> tresult { return Steinberg_kResultOk; },
    [](void*, Steinberg_IBStream*) -> tresult { return Steinberg_kResultOk; },
    [](void*, Steinberg_IBStream*) -> tresult { return Steinberg_kResultOk; },
    [](void*, Steinberg_IBStream*) -> tresult { return Steinberg_kResultOk; },
    [](void*) -> Steinberg_int32 { return 1; },
    [](void*, Steinberg_int32 i, Steinberg_Vst_ParameterInfo* pi) -> tresult {
        if (i) return Steinberg_kInvalidArgument;
        std::memset(pi, 0, sizeof *pi);
        pi->id = kGain;
        const char16_t* n = u"Volume";
        for (int k = 0; n[k]; ++k) pi->title[k] = n[k];
        pi->defaultNormalizedValue = 0.5;
        pi->flags = Steinberg_Vst_ParameterInfo_ParameterFlags_kCanAutomate;
        return Steinberg_kResultOk;
    },
    [](void*, Steinberg_Vst_ParamID, Steinberg_Vst_ParamValue v, Steinberg_Vst_String128 s) -> tresult {
        char b[32];
        std::snprintf(b, sizeof b, "%d %%", int(std::lround(v * 100)));
        int k = 0;
        for (; b[k]; ++k) s[k] = char16_t(b[k]);
        s[k] = 0;
        return Steinberg_kResultOk;
    },
    [](void*, Steinberg_Vst_ParamID, Steinberg_Vst_TChar*, Steinberg_Vst_ParamValue*) -> tresult { return Steinberg_kResultFalse; },
    [](void*, Steinberg_Vst_ParamID, Steinberg_Vst_ParamValue v) -> Steinberg_Vst_ParamValue { return v; },
    [](void*, Steinberg_Vst_ParamID, Steinberg_Vst_ParamValue v) -> Steinberg_Vst_ParamValue { return v; },
    [](void* t, Steinberg_Vst_ParamID id) -> Steinberg_Vst_ParamValue { return id == kGain ? fromCtrl(t)->gain : 0; },
    [](void* t, Steinberg_Vst_ParamID id, Steinberg_Vst_ParamValue v) -> tresult {
        if (id == kGain) fromCtrl(t)->gain = v;   // objet unique : contrôleur et processeur partagent la valeur
        return Steinberg_kResultOk;
    },
    [](void*, Steinberg_Vst_IComponentHandler*) -> tresult { return Steinberg_kResultOk; },
    [](void*, Steinberg_FIDString) -> Steinberg_IPlugView* { return nullptr; },
};

// ---- fabrique
struct Factory { Steinberg_IPluginFactory2Vtbl* vt; };
Steinberg_IPluginFactory2Vtbl gFact = {
    [](void* t, const Steinberg_TUID iid, void** o) -> tresult {
        if (same(iid, Steinberg_FUnknown_iid) || same(iid, Steinberg_IPluginFactory_iid) || same(iid, Steinberg_IPluginFactory2_iid)) {
            *o = t;
            return Steinberg_kResultOk;
        }
        *o = nullptr;
        return Steinberg_kNoInterface;
    },
    [](void*) -> Steinberg_uint32 { return 1; },
    [](void*) -> Steinberg_uint32 { return 1; },
    [](void*, Steinberg_PFactoryInfo* fi) -> tresult {
        std::memset(fi, 0, sizeof *fi);
        std::strcpy(fi->vendor, "Solfège Quest (tests)");
        return Steinberg_kResultOk;
    },
    [](void*) -> Steinberg_int32 { return 1; },
    [](void*, Steinberg_int32 i, Steinberg_PClassInfo* ci) -> tresult {
        if (i) return Steinberg_kInvalidArgument;
        std::memset(ci, 0, sizeof *ci);
        std::memcpy(ci->cid, kCid, 16);
        ci->cardinality = 0x7FFFFFFF;
        std::strcpy(ci->category, "Audio Module Class");
        std::strcpy(ci->name, "Sinus VST3 de test");
        return Steinberg_kResultOk;
    },
    [](void*, Steinberg_FIDString cid, Steinberg_FIDString iid, void** o) -> tresult {
        *o = nullptr;
        if (!same(cid, kCid)) return Steinberg_kResultFalse;
        auto* p = new Plug;
        p->compVt = &gComp;
        p->procVt = &gProc;
        p->ctrlVt = &gCtrl;
        tresult r = qi(p, iid, o);
        release(p);   // qi a pris sa propre référence
        return r;
    },
    [](void*, Steinberg_int32 i, Steinberg_PClassInfo2* ci) -> tresult {
        if (i) return Steinberg_kInvalidArgument;
        std::memset(ci, 0, sizeof *ci);
        std::memcpy(ci->cid, kCid, 16);
        ci->cardinality = 0x7FFFFFFF;
        std::strcpy(ci->category, "Audio Module Class");
        std::strcpy(ci->name, "Sinus VST3 de test");
        std::strcpy(ci->subCategories, "Instrument|Synth");
        std::strcpy(ci->vendor, "Solfège Quest (tests)");
        std::strcpy(ci->version, "1.0");
        std::strcpy(ci->sdkVersion, "VST 3.7");
        return Steinberg_kResultOk;
    },
};
Factory gFactory{&gFact};

}  // namespace

EXPORT Steinberg_IPluginFactory* GetPluginFactory() { return reinterpret_cast<Steinberg_IPluginFactory*>(&gFactory); }
#ifdef _WIN32
EXPORT bool InitDll() { return true; }
EXPORT bool ExitDll() { return true; }
#else
EXPORT bool ModuleEntry(void*) { return true; }
EXPORT bool ModuleExit() { return true; }
#endif

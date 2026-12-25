// Hôte GLFW + OpenGL 3 (Linux / macOS) — sert aussi aux tests automatiques :
//   SQ_TEST="mode=comp;show=score;float=pianoRoll;select=4;hover=600,700"  actions au 3e cadre
//   SQ_SHOT=capture.ppm  SQ_FRAMES=40                                      capture puis fermeture
#include <GLFW/glfw3.h>

#include <cstdio>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <sstream>
#include <string>
#include <vector>

#include "../third_party/imgui/backends/imgui_impl_glfw.h"
#include "../third_party/imgui/backends/imgui_impl_opengl3.h"
#include "../third_party/imgui/imgui.h"
#include "app.hpp"
#include "catalog.hpp"
#include "busy.hpp"
#include "fx_presets.hpp"
#include "montage_ui.hpp"
#include "plugins.hpp"
#include "core/glide.hpp"
#include "inst_art.hpp"
#include "importers.hpp"
#include "midi_out.hpp"
#include "midi_file_ui.hpp"
#include "edu.hpp"
#include "banks.hpp"
#include "util.hpp"
#include "../third_party/sq_core/src/sqbank_loader.hpp"
#include "../third_party/sq_core/src/ncw_decoder.hpp"
#include "../third_party/sq_core/src/dpcm_rice_codec.hpp"
#include <filesystem>
#include "audio.hpp"
#include "skeuo.hpp"
#include "theme.hpp"
#include "score_export.hpp"

using namespace sq;

struct Click { float x, y; int frame; bool right; float x2 = -1, y2 = -1; int mods = 0; };   // x2/y2 : glisser ; mods : 1 Ctrl, 2 Maj
static std::vector<Click> gClicks;

namespace sq { void applyPatch(Track& t, const Patch& pt); extern int gBrowserTab; void beginClipCurveEdit(App& A, const std::string& tid, const std::string& rid, const std::string& target); }
static void runTest(const std::string& script, ImVec2* hover) {
    std::stringstream ss(script);
    std::string cmd;
    App& a = app();
    while (std::getline(ss, cmd, ';')) {
        auto eq = cmd.find('=');
        std::string k = cmd.substr(0, eq), v = eq == std::string::npos ? "" : cmd.substr(eq + 1);
        if (k == "mode") a.go(v == "comp" ? Mode::Comp : v == "studio" ? Mode::Studio : v == "edu" ? Mode::Edu : Mode::Home);
        for (int i = 0; i < P_Count; ++i) {
            if (v != a.panels.p[i].key) continue;
            if (k == "show") a.panels.show(PanelId(i));
            if (k == "hide") a.panels.p[i].visible = false;
            if (k == "float") a.panels.p[i].wantFloat = true;
        }
        if (k == "drummer") a.mkDrummer();   // nouvelle piste Batteur
        if (k == "drumstyle") {             // style de la région sélectionnée
            if (Region* r = a.doc.P.region(a.doc.selRegion)) {
                auto q = drummerParams(*r); q.style = v; q.c = 0.8; q.l = 0.8;
                a.doc.edit("Style", [&](Project& P) { if (Region* x = P.region(a.doc.selRegion)) setDrummerParams(*x, q); });
            }
        }
        if (k == "instwav") {   // instwav=<instrument> : phrase rendue hors temps réel, flottants stéréo bruts dans SQ_WAV
            sq::Project P;
            P.bpm = 100;
            sq::Track t;
            t.id = "t";
            t.inst = v;
            if (const char* sf = std::getenv("SQ_SOFT")) t.extra["soft"] = std::atof(sf);
            sq::Region r;
            r.id = "r";
            r.len = r.ll = 8;
            if (std::getenv("SQ_SWEEP")) {   // gamme chromatique 44–88, une note toutes les 2 noires
                P.bpm = 120;
                r.len = r.ll = 2 * 23;
                for (int m = 44, i = 0; m <= 88; m += 2, ++i) r.notes.push_back({2.0 * i, 1.2, m, 100});
            } else {
                int ms[] = {60, 62, 64, 67, 72};
                for (int i = 0; i < 5; ++i) r.notes.push_back({double(i), 0.9, ms[i], 100});
                r.notes.push_back({5, 3, 64, 100});
            }
            if (const char* pn = std::getenv("SQ_PATCH"))   // son prêt à jouer (nom partiel)
                for (auto& pt : sq::catalog().patches)
                    if (pt.name.find(pn) != std::string::npos) { sq::applyPatch(t, pt); t.inst = pt.inst; break; }
            if (const char* pd = std::getenv("SQ_PEDAL")) t.extra["pedal"] = {{"sus", std::atoi(pd)}, {"soft", std::getenv("SQ_UNACORDA") != nullptr}};
            if (std::getenv("SQ_STACC"))   // notes piquées (pour entendre la pédale)
                for (auto& n : r.notes) n.d = 0.25;
            if (std::getenv("SQ_GLIDE"))   // glissement d'un ton sur la 2e moitié de chaque note
                for (auto& n : r.notes) { n.gl = 2; n.gs = 0.4f; n.gc = 1; }
            t.regions.push_back(r);
            P.tracks.push_back(t);
            sq::Audio::RenderJob job;
            job.end = r.len;
            job.tail = 1;
            if (const char* st = std::getenv("SQ_START")) job.start = std::atof(st);
            auto pcm = sq::Audio::renderProject(P, job);
            if (const char* o = std::getenv("SQ_WAV"))
                if (FILE* f = std::fopen(o, "wb")) { std::fwrite(pcm.data(), sizeof(float), pcm.size(), f); std::fclose(f); }
        }
        if (k == "stylewav") {   // stylewav=<style> : toutes les boucles du style ensemble, 8 mesures, rendues dans SQ_WAV
            sq::Project P;
            P.name = v;
            for (auto& st : sq::catalog().loopStyles)
                if (st.id == v) P.bpm = st.bpm;
            for (auto& l : sq::catalog().loops) {
                if (l.style != v) continue;
                sq::Track t;
                t.id = sq::newId('t');
                t.name = l.name;
                t.inst = l.inst;
                if (l.vol >= 0) t.vol = l.vol;
                t.pan = l.pan;
                sq::Region r;
                r.id = sq::newId('r');
                r.len = r.ll = 32;
                const double L = l.bars * 4.0;
                for (double o = 0; o < 32 - 1e-9; o += L)
                    for (auto n : l.notes) { n.t += o; r.notes.push_back(n); }
                t.regions.push_back(r);
                P.tracks.push_back(t);
            }
            sq::Audio::RenderJob job;
            job.end = 32;
            job.tail = 2;
            auto pcm = sq::Audio::renderProject(P, job);
            if (const char* o = std::getenv("SQ_WAV"))
                if (FILE* f = std::fopen(o, "wb")) { std::fwrite(pcm.data(), sizeof(float), pcm.size(), f); std::fclose(f); }
        }
        if (k == "demo") {   // demo=-1|0|1 : charge une démonstration ; avec SQ_WAV, la rend entièrement hors temps réel
            a.loadDemo(std::atoi(v.c_str()));
            if (std::getenv("SQ_DUMP"))
                for (auto& t : a.doc.P.tracks) {
                    size_t n = 0;
                    for (auto& r : t.regions) n += r.notes.size();
                    std::fprintf(stderr, "piste %s inst=%s kind=%s vol=%.2f mute=%d régions=%zu notes=%zu extra=%s\n", t.name.c_str(), t.inst.c_str(), t.kind.c_str(), t.vol, int(t.mute),
                                 t.regions.size(), n, t.extra.dump().substr(0, 160).c_str());
                }
            if (const char* so = std::getenv("SQ_SOLO")) {   // SQ_SOLO=i : une seule piste
                size_t i = size_t(std::atoi(so));
                if (i < a.doc.P.tracks.size()) a.doc.P.tracks[i].solo = true;
            }
            if (const char* o = std::getenv("SQ_WAV")) {
                sq::Audio::RenderJob job;
                job.end = a.doc.P.endBeat();
                job.tail = 2;
                auto pcm = sq::Audio::renderProject(a.doc.P, job);
                if (FILE* f = std::fopen(o, "wb")) { std::fwrite(pcm.data(), sizeof(float), pcm.size(), f); std::fclose(f); }
            }
        }
        if (k == "clipkf") a.ed.clipKf = v != "0";
        if (k == "aud") sq::audio().audition(v.empty() ? "grand" : v, 60, 90, 1.5);   // préécoute (comme l'Éducation)
        if (k == "audseq") {   // séquence indépendante (comme l'Éducation)
            std::vector<sq::Audio::SeqEv> evs;
            for (int i = 0; i < 8; ++i) { sq::Audio::SeqEv e; e.b = i * 0.5; e.m = 60 + i; e.v = 90; e.d = 0.5; evs.push_back(e); }
            sq::audio().playSeq(evs, 120, 4, v.empty() ? "grand" : v, 0);
        }
        if (k == "hideall") for (auto& p : a.panels.p) p.visible = false;
        if (k == "reset") a.panels.resetLayout();
        if (k == "select") {  // select=indexPiste
            int ti = std::atoi(v.c_str());
            if (ti < int(a.doc.P.tracks.size()) && !a.doc.P.tracks[size_t(ti)].regions.empty()) {
                a.doc.selTrack = a.doc.P.tracks[size_t(ti)].id;
                a.doc.selRegion = a.doc.P.tracks[size_t(ti)].regions[0].id;
            }
        }
        if (k == "glide") {  // glide=1 : portamento sur les notes de la région sélectionnée (une sur deux), chute sinon
            if (Region* r = a.doc.P.region(a.doc.selRegion))
                for (int i = 0; i < int(r->notes.size()); i += 2)
                    if (!sq::glide::toNext(r->notes, i, 0.55f)) { r->notes[size_t(i)].gl = -3; r->notes[size_t(i)].gc = 3; }
            a.doc.touch();
        }
        if (k == "color") {  // color=indexPiste:#rrggbb
            auto c = v.find(':');
            int ti = std::atoi(v.substr(0, c).c_str());
            std::string hex = v.substr(c + 1);
            a.doc.edit("Couleur", [&](Project& P) { if (ti < int(P.tracks.size())) { P.tracks[size_t(ti)].color = hex; P.tracks[size_t(ti)].colorSet = true; } });
        }
        if (k == "popup") a.openTrackColor(a.doc.P.tracks.empty() ? "" : a.doc.P.tracks[0].id);
        if (k == "hover") {
            auto c = v.find(',');
            *hover = ImVec2(float(std::atof(v.substr(0, c).c_str())), float(std::atof(v.substr(c + 1).c_str())));
        }
        if (k == "click" || k == "rclick") {  // click=x,y[,décalage en cadres]
            float x, y;
            int df = 0;
            std::sscanf(v.c_str(), "%f,%f,%d", &x, &y, &df);
            gClicks.push_back({x, y, df, k == "rclick"});
        }
        if (k == "drag" || k == "cclick" || k == "sclick") {  // drag=x,y,x2,y2[,décalage] ; cclick / sclick = Ctrl / Maj + clic
            Click c{};
            int df = 0;
            if (k == "drag") std::sscanf(v.c_str(), "%f,%f,%f,%f,%d", &c.x, &c.y, &c.x2, &c.y2, &df);
            else std::sscanf(v.c_str(), "%f,%f,%d", &c.x, &c.y, &df);
            c.frame = df;
            c.mods = k == "cclick" ? 1 : k == "sclick" ? 2 : 0;
            gClicks.push_back(c);
        }
        if (k == "scale") theme().setUserScale(float(std::atof(v.c_str())));
        if (k == "play") sq::audio().play();
        if (k == "home") a.homeCard = std::atoi(v.c_str());
        if (k == "piano") a.piano.open = true;
        if (k == "pedal") { int w = std::atoi(v.c_str()); if (w >= 0 && w < 3) a.piano.pedalLatch[w] = true; }   // pédale verrouillée
        if (k == "edutab") a.eduTab = std::atoi(v.c_str());
        if (k == "chapter") a.eduChapter = std::atoi(v.c_str());
        if (k == "lesson") { a.eduChapter = std::atoi(v.c_str()); a.eduLesson = std::atoi(v.substr(v.find(',') + 1).c_str()); }
        if (k == "studio") a.studioPage = std::atoi(v.c_str());
        if (k == "midiout") {   // midiout=index[,ext] : ouvre un port de sortie MIDI (ext : MIDI externe uniquement)
            auto& mo = sq::midiOut();
            mo.ports = mo.port.listPorts();
            mo.port.openPort(unsigned(std::atoi(v.c_str())));
            if (v.find("ext") != std::string::npos) mo.route = sq::MidiRoute::ExternalOnly;
        }
        if (k == "midiall") {   // midiall : toutes les pistes du projet vers la sortie MIDI (lecteur MIDI natif)
            a.doc.edit("midi", [&](sq::Project& P) {
                int c = 0;
                for (auto& t : P.tracks) { t.extra["midi"] = {{"out", true}, {"ch", c}, {"prog", c}}; c = (c + 1) % 16; }
            });
        }
        if (k == "press") { for (auto& t : std::vector<std::string>{v}) { size_t p0 = 0; while (p0 < t.size()) { size_t c = t.find(',', p0); a.pianoPress(std::atoi(t.substr(p0, c - p0).c_str()), true); if (c == std::string::npos) break; p0 = c + 1; } } }
        if (k == "release") { for (int m : std::vector<int>(a.piano.held)) a.pianoPress(m, false); }
        if (k == "omr") sq::openOmr(v);
        if (k == "midiimp") sq::openMidiImport(v);
        if (k == "audioimp") sq::openAudioTranscription(v);
        if (k == "corr") { if (!a.doc.P.tracks.empty() && !a.doc.P.tracks[0].regions.empty()) sq::openCorrection(a.doc.P.tracks[0].regions[0].id); }
        if (k == "bounce") sq::openBounceImport();
        if (k == "imp") sq::importTestAction(a, v);
        if (k == "auto") sq::automationTestAction(a, v);
        if (k == "export" || k == "exportopt") sq::exportTestAction(a, k, v);
        if (k == "prlane") a.ed.prLane = v;
        if (k == "belltest") {   // projet d'écoute : une phrase de cloches (instrument v) en ré mineur
            sq::Project P;
            P.name = "Cloches";
            P.bpm = 60;
            sq::Track t;
            t.id = sq::newId('t');
            t.name = v;
            sq::Patch pt;
            pt.inst = v;
            for (auto& x : sq::catalog().patches) if (x.name == (v == "bells" ? "Cloches — Glas lointain" : "Cloches — Crypte")) pt = x;
            sq::applyPatch(t, pt);
            sq::Region r;
            r.id = sq::newId('r');
            r.s = 0;
            r.len = r.ll = 16;
            const int mel[] = {50, 57, 53, 55, 50, 45, 48, 50};
            for (int i = 0; i < 8; ++i) r.notes.push_back({double(i) * 1.5, 1.4, mel[i] + (v == "tubular" ? 12 : 0), 70 + 6 * (i % 3)});
            r.notes.push_back({12, 4, 38 + (v == "tubular" ? 24 : 12), 110});
            t.regions.push_back(r);
            P.tracks.push_back(t);
            a.doc.setProject(P);
        }
        if (k == "clipcurve")   // édition sur place d'une courbe sur le premier clip de la piste choisie
            if (sq::Track* t = a.doc.P.track(a.doc.selTrack); t && !t->regions.empty()) sq::beginClipCurveEdit(a, t->id, t->regions[0].id, v);
        if (k == "fxpreset") sq::fxpresets::applyPreset(a, a.doc.selTrack, std::atoi(v.c_str()));   // préréglage d'effet sur la piste choisie
        if (k == "browsertab") sq::gBrowserTab = std::atoi(v.c_str());
        if (k == "rhythmtest") {   // région sélectionnée remplacée par un échantillon de rythmes (ligatures)
            const double R[][2] = {{0, .5}, {.5, .5}, {1, .25}, {1.25, .25}, {1.5, .25}, {1.75, .25}, {2, .5}, {2.5, .25}, {2.75, .25},
                                   {3, 1.0 / 3}, {3 + 1.0 / 3, 1.0 / 3}, {3 + 2.0 / 3, 1.0 / 3}, {4, .75}, {4.75, .25}, {5, .25}, {5.25, .5},
                                   {5.75, .25}, {6, .25}, {6.25, .25}, {6.5, .5}, {7, 1}};
            const int M[] = {72, 74, 76, 77, 79, 77, 76, 74, 72, 71, 72, 74, 67, 69, 71, 72, 74, 76, 74, 72, 71};
            a.doc.edit("Test", [&](sq::Project& Q) {
                if (sq::Region* r = Q.region(a.doc.selRegion)) {
                    r->notes.clear();
                    for (int i = 0; i < 21; ++i) r->notes.push_back({R[i][0], R[i][1], M[i], 90});
                }
            });
        }
        if (k == "share") sq::openShare();
        if (k == "help") sq::openHelp();
        if (k == "share") sq::openShare();
        if (k == "autolane" && !a.doc.selTrack.empty()) a.autoLanes_[a.doc.selTrack].push_back(v);
        if (k == "autolanes") for (auto& t : a.doc.P.tracks) a.autoLanes_[t.id].push_back(v);
        if (k == "score") sq::scoreTestAction(a, v);
        if (k == "text") sq::scoreTextTestAction(a, v);
        if (k == "banktest") {  // banktest=<dossier> : banque à partir de WAV générés, vérification bit à bit, piste 4
            using namespace sq;
            std::string dir = v;
            makeDirs(dir);
            auto wav = [&](const std::string& name, int midi, int ch, int bits, float amp) {
                int n = Audio::kRate;  // 1 s (> 4096 trames de préchargement : passe aussi par le codec)
                std::string d;
                auto u32 = [&](uint32_t x) { for (int i = 0; i < 4; ++i) d += char((x >> (8 * i)) & 0xff); };
                auto u16 = [&](uint16_t x) { d += char(x & 0xff); d += char(x >> 8); };
                uint32_t bytes = uint32_t(n * ch * bits / 8);
                d += "RIFF"; u32(36 + bytes); d += "WAVEfmt "; u32(16); u16(1); u16(uint16_t(ch)); u32(Audio::kRate);
                u32(uint32_t(Audio::kRate * ch * bits / 8)); u16(uint16_t(ch * bits / 8)); u16(uint16_t(bits)); d += "data"; u32(bytes);
                double f = 440.0 * std::pow(2.0, (midi - 69) / 12.0);
                for (int i = 0; i < n; ++i)
                    for (int c = 0; c < ch; ++c) {
                        double x = amp * std::sin(2 * 3.14159265 * f * i / Audio::kRate + c) * std::exp(-2.0 * i / n);
                        int32_t q = int32_t(std::lround(x * ((1 << (bits - 1)) - 1)));
                        for (int b = 0; b < bits / 8; ++b) d += char((uint32_t(q) >> (8 * b)) & 0xff);
                    }
                writeFile(joinPath(dir, name), d);
            };
            wav("Guitare_C3_v1.wav", 48, 1, 16, 0.3f);
            wav("Guitare_C3_v2.wav", 48, 2, 24, 0.9f);
            wav("Guitare_G3_v1.wav", 55, 1, 16, 0.3f);
            wav("Guitare_G3_v2.wav", 55, 2, 16, 0.9f);
            wav("Do4_v1.wav", 60, 1, 16, 0.3f);
            wav("Do4_v2.wav", 60, 1, 16, 0.9f);
            wav("notes_diverses.wav", 60, 1, 16, 0.5f);
            int m = 0, l = 0;
            bool p1 = banks::parseName("Guitare_F#2_mf.wav", &m, &l) && m == 42 && l == 4;
            bool p2 = banks::parseName("Sol#3 v3.wav", &m, &l) && m == 56 && l == 3;
            bool p3 = banks::parseName("052.wav", &m, &l) && m == 52;
            std::fprintf(stderr, "BANQUE noms : %s\n", p1 && p2 && p3 ? "OK" : "ÉCHEC");
            std::string err, rep;
            std::string name = banks::importFolder(joinPath(dir, "Do4_v1.wav"), &err, &rep);
            std::fprintf(stderr, "BANQUE import : %s %s\n%s", name.c_str(), err.c_str(), rep.c_str());
            if (auto bk = banks::get(name)) {
                // décodage complet de chaque zone et comparaison avec la source 16 bits
                auto src = [&](const std::string& f) { return ::audio::import::loadAudioFile(std::filesystem::path(joinPath(dir, f))).interleaved; };
                std::vector<std::string> order = {"Do4_v1.wav", "Do4_v2.wav", "Guitare_C3_v1.wav", "Guitare_C3_v2.wav", "Guitare_G3_v1.wav", "Guitare_G3_v2.wav"};
                int okZones = 0;
                for (auto& z : bk->zones()) {
                    std::vector<int16_t> dec;
                    auto pre = bk->getPreloadBuffer(z);
                    dec.assign(pre.begin(), pre.end());
                    for (uint32_t fi = 0; fi < z.compressedFrameCount; ++fi) {
                        std::array<int16_t, ::audio::codec::FRAME_SLOTS> blk{};
                        size_t used = 0;
                        if (!::audio::codec::decodeFrameSelfDelimited(bk->getCompressedFrame(z, fi), blk, used)) break;
                        dec.insert(dec.end(), blk.begin(), blk.end());
                    }
                    dec.resize(size_t(z.totalFrames) * z.channels);
                    for (auto& f : order) {
                        auto s0 = src(f);
                        if (s0.size() == dec.size() && s0 == dec) { ++okZones; break; }
                    }
                }
                std::fprintf(stderr, "BANQUE zones décodées à l'identique : %d / %u\n", okZones, bk->header().zoneCount);
                a.doc.edit("banque", [&](Project& P) { if (P.tracks.size() > 4) P.tracks[4].inst = "sqbank:" + name; });
            }
        }
        if (k == "take") {  // prise simulée (pas de micro ici) : 2 s de la 440 Hz, enregistrée en WAV puis placée en mesure 2
            std::vector<float> pcm(size_t(Audio::kRate * 2));
            for (size_t i = 0; i < pcm.size(); ++i) pcm[i] = 0.5f * float(std::sin(2 * 3.14159265 * 440 * double(i) / Audio::kRate));
            std::string name = Audio::saveClip(pcm);
            a.doc.edit("Enregistrement", [&](Project& P) {
                Track t; t.id = newId('t'); t.name = "Prises audio"; t.kind = "audio";
                Region r; r.id = newId('r'); r.name = "Prise 1"; r.s = 0; r.len = 2 * P.bpm / 60; r.ll = r.len; r.extra["wav"] = name;
                t.regions.push_back(r); P.tracks.push_back(t);
            });
        }
        if (k == "fx") {  // fx=indexPiste : overdrive + delay + réverbération + ampli britannique
            int ti = std::atoi(v.c_str());
            a.doc.edit("fx", [&](Project& P) { if (ti < int(P.tracks.size())) P.tracks[size_t(ti)].extra["fx"] = json::parse(R"({"pedals":[{"type":"drive","on":true,"p":{"drive":0.7}},{"type":"delay","on":true,"p":{}},{"type":"reverb","on":true,"p":{}},{"type":"chorus","on":true,"p":{}},{"type":"phaser","on":true,"p":{}},{"type":"octave","on":true,"p":{}},{"type":"comp","on":true,"p":{}},{"type":"wah","on":true,"p":{"auto":0.5}},{"type":"trem","on":true,"p":{}},{"type":"fuzz","on":false,"p":{}}],"amp":{"on":true,"type":"british","p":{"rev":0.3,"echo":0.2}}})"); });
        }
        if (k.rfind("loop", 0) == 0) loopsTestAction(a, k, v);
        if (k.rfind("sx", 0) == 0) sx::testAction(a, k, v);
        if (k == "importaudio") importAudioTrack(a, v);   // importaudio=chemin : fichier audio → piste
        if (k.rfind("mf", 0) == 0) sq::midiFileTestAction(a, k, v);
        if (k == "edusel") sq::edu::testSelect(v);
        if (k == "step") { a.piano.step = true; }
        if (k == "note") a.pianoPress(std::atoi(v.c_str()), true);
        if (k.rfind("plug", 0) == 0) sq::plugins::testAction(a, k, v);
        if (k.rfind("mtg", 0) == 0) sq::montage_ui::testAction(a, k, v);
    }
}

int main(int argc, char** argv) {
    if (!glfwInit()) return 1;
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 2);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
    int W = std::getenv("SQ_W") ? std::atoi(std::getenv("SQ_W")) : 1440, H = std::getenv("SQ_H") ? std::atoi(std::getenv("SQ_H")) : 900;
    GLFWwindow* win = glfwCreateWindow(W, H, "Music Learning", nullptr, nullptr);
    if (!win) return 1;
    glfwMakeContextCurrent(win);
    glfwSwapInterval(1);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable | ImGuiConfigFlags_NavEnableKeyboard;
    io.IniFilename = nullptr;
    io.ConfigWindowsMoveFromTitleBarOnly = true;
    ImGui_ImplGlfw_InitForOpenGL(win, true);
    ImGui_ImplOpenGL3_Init("#version 150");

    App& a = app();
    a.setTitle = [win](const char* t) { glfwSetWindowTitle(win, t); };
    a.init();
    skeuo::createTexture = [](const unsigned* px, int w, int h) -> ImTextureID {
        GLuint t = 0;
        glGenTextures(1, &t);
        glBindTexture(GL_TEXTURE_2D, t);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
        return ImTextureID(intptr_t(t));
    };
    skeuo::init();
    // solfege_quest [banque.sqbank] [morceau.mid]
    sq::midiFileArgs(std::vector<std::string>(argv + 1, argv + std::max(1, argc)));

    const char* test = std::getenv("SQ_TEST");
    a.splash = !(test || std::getenv("SQ_SHOT") || std::getenv("SQ_WAV")) || std::getenv("SQ_SPLASH");
    if (const char* h = std::getenv("SQ_SPLASH")) a.splashHold = std::atof(h);
    sq::busy::syncMode = test && !std::getenv("SQ_BUSYSHOT");
    const char* shot = std::getenv("SQ_SHOT");
    int frames = std::getenv("SQ_FRAMES") ? std::atoi(std::getenv("SQ_FRAMES")) : 30;
    ImVec2 hover(-1, -1);
    int frame = 0;
    while (!glfwWindowShouldClose(win) && !a.quit) {
        glfwPollEvents();
        if (theme().fontsDirty) {
            theme().buildFonts();
            ImGui_ImplOpenGL3_DestroyFontsTexture();
            ImGui_ImplOpenGL3_CreateFontsTexture();
        }
        a.panels.applyPending();
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        if (hover.x >= 0) io.AddMousePosEvent(hover.x, hover.y);
        for (auto& c : gClicks) {  // déplacement, appui, relâchement sur des cadres successifs
            int t = frame - 3 - c.frame;
            if (t == 1) {
                io.AddMousePosEvent(c.x, c.y);
                if (c.mods & 1) io.AddKeyEvent(ImGuiMod_Ctrl, true);
                if (c.mods & 2) io.AddKeyEvent(ImGuiMod_Shift, true);
            }
            if (t == 2) io.AddMouseButtonEvent(c.right ? 1 : 0, true);
            if (c.x2 >= 0) {   // glisser sur 8 cadres puis relâcher
                if (t >= 3 && t <= 10) io.AddMousePosEvent(c.x + (c.x2 - c.x) * float(t - 2) / 8, c.y + (c.y2 - c.y) * float(t - 2) / 8);
                if (t == 11) io.AddMouseButtonEvent(0, false);
            } else if (t == 3) {
                io.AddMouseButtonEvent(c.right ? 1 : 0, false);
                if (c.mods & 1) io.AddKeyEvent(ImGuiMod_Ctrl, false);
                if (c.mods & 2) io.AddKeyEvent(ImGuiMod_Shift, false);
            }
        }
        ImGui::NewFrame();
        a.frame();
        if (const char* g = std::getenv("SQ_ARTGALLERY")) {   // planche de toutes les icônes d'instruments (vérification visuelle)
            ImDrawList* fg = ImGui::GetForegroundDrawList();
            float sz = float(std::atof(g)) > 0 ? float(std::atof(g)) : 150.f, pad = 18;
            ImVec2 dsz = ImGui::GetIO().DisplaySize;
            fg->AddRectFilled(ImVec2(0, 0), dsz, IM_COL32(28, 28, 32, 255));
            int cols = std::max(1, int((dsz.x - pad) / (sz + pad)));
            for (int k = 0; k < int(sq::art::Kind::Count); ++k) {
                ImVec2 p(pad + float(k % cols) * (sz + pad), pad + float(k / cols) * (sz + pad + 14));
                static const ImU32 tints[6] = {IM_COL32(10, 132, 255, 255), IM_COL32(48, 209, 88, 255), IM_COL32(255, 55, 95, 255),
                                               IM_COL32(255, 159, 10, 255), IM_COL32(191, 90, 242, 255), IM_COL32(100, 210, 255, 255)};
                sq::art::tile(fg, sq::art::Kind(k), p, sz, tints[k % 6]);
                fg->AddText(ImVec2(p.x, p.y + sz + 2), IM_COL32(220, 220, 225, 255), sq::art::kindName(sq::art::Kind(k)));
            }
        }
        ImGui::Render();
        int dw, dh;
        glfwGetFramebufferSize(win, &dw, &dh);
        glViewport(0, 0, dw, dh);
        glClearColor(0.07f, 0.07f, 0.08f, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        ++frame;
        if (test && frame == 3) runTest(test, &hover);
        // second et troisième scripts différés (SQ_TEST2 au cadre SQ_AT2, SQ_TEST3 au cadre SQ_AT3)
        for (int k = 2; k <= 3; ++k) {
            const char* t2 = std::getenv(k == 2 ? "SQ_TEST2" : "SQ_TEST3");
            const char* at = std::getenv(k == 2 ? "SQ_AT2" : "SQ_AT3");
            if (t2 && frame == (at ? std::atoi(at) : 30 * k)) runTest(t2, &hover);
        }
        if (std::getenv("SQ_LEVELS") && frame % 20 == 0)
            std::fprintf(stderr, "niveau cadre %d : pos=%.2f lecture=%d G=%.3f D=%.3f piste0=%.3f piste4=%.3f (%s)\n", frame, sq::audio().position(), sq::audio().playing(),
                         sq::audio().masterLevel(0), sq::audio().masterLevel(1), sq::audio().trackLevel(0), sq::audio().trackLevel(4), sq::audio().backendName().c_str());
        if (shot && frame == frames && std::getenv("SQ_DUMP")) {
            Region* r = a.doc.selRegion.empty() ? nullptr : a.doc.P.region(a.doc.selRegion);
            std::fprintf(stderr, "ETAT pistes=%zu region=%s notes=%zu annulable=%d visibles=%d%d%d%d%d%d flottant(pianoRoll)=%d\n", a.doc.P.tracks.size(),
                         a.doc.selRegion.c_str(), r ? r->notes.size() : 0, a.doc.canUndo(), a.panels.p[0].visible, a.panels.p[1].visible, a.panels.p[2].visible,
                         a.panels.p[3].visible, a.panels.p[4].visible, a.panels.p[5].visible, a.panels.p[1].floating);
            if (!a.doc.P.tracks.empty() && !a.doc.P.tracks.back().regions.empty()) {
                auto& t = a.doc.P.tracks.back();
                std::fprintf(stderr, "DERNIERE PISTE « %s » (%s) bpm=%.0f %d/%d tonalite=%d%s :", t.name.c_str(), t.inst.c_str(), a.doc.P.bpm, a.doc.P.tsNum, a.doc.P.tsDen,
                             a.doc.P.keyRoot, a.doc.P.keyMode.c_str());
                for (auto& n : t.regions[0].notes) std::fprintf(stderr, " %.2f:%d", n.t, n.m);
                std::fprintf(stderr, "\n");
            }
        }
        if (shot && frame == frames) {
            std::vector<unsigned char> px(size_t(dw) * dh * 3);
            glPixelStorei(GL_PACK_ALIGNMENT, 1);
            glReadPixels(0, 0, dw, dh, GL_RGB, GL_UNSIGNED_BYTE, px.data());
            FILE* f = std::fopen(shot, "wb");
            if (f) {
                std::fprintf(f, "P6\n%d %d\n255\n", dw, dh);
                for (int y = dh - 1; y >= 0; --y) std::fwrite(px.data() + size_t(y) * dw * 3, 1, size_t(dw) * 3, f);
                std::fclose(f);
            }
            break;
        }
        glfwSwapBuffers(win);
    }
    a.shutdown();
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    glfwDestroyWindow(win);
    glfwTerminate();
    return 0;
}

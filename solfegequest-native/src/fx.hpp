// Pédalier et amplis de la 1.6 en C++ : 10 pédales (overdrive, fuzz, wah, delay, chorus, phaser, trémolo,
// réverbération, octave, compresseur) et 4 amplis, appliqués piste par piste dans le moteur audio.
// Format du projet identique à la 1.6 : track.fx = { pedals: [{type, on, p:{…}}], amp: {on, type, p:{…}} }.
#pragma once
#include <array>
#include <memory>
#include <string>
#include <vector>

#include "project.hpp"

namespace sq::fx {

struct Knob { const char* id; const char* label; float def; };
struct Def {
    const char* id;
    const char* name;
    const char* sub;
    unsigned col0, col1;   // couleurs du boîtier (RVB)
    std::vector<Knob> knobs;
};
const std::vector<Def>& pedalDefs();
const std::vector<Def>& ampDefs();
const Def* pedalDef(const std::string& id);
const Def* ampDef(const std::string& id);

struct Unit { std::string type; bool on = true; std::array<float, 8> p{}; };
struct ChainDesc {
    std::vector<Unit> pedals;
    Unit amp;
    bool ampOn = false;
    bool active() const;
    uint64_t hash() const;
};
ChainDesc fromJson(const json& trackFx);   // track.extra["fx"]

class Chain {
public:
    Chain();
    ~Chain();
    void configure(const ChainDesc& d);     // garde l'état des effets inchangés
    void process(float* lr, uint32_t frames, double rate);
    void reset();
    // Automation : remplace un réglage (unit = indice de pédale, -1 = ampli) sans allocation.
    void setParam(int unit, int knob, float v);
private:
    struct Impl;
    std::unique_ptr<Impl> m_;
};

}  // namespace sq::fx

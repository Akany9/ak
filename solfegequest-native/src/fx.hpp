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

// p[0..7] : réglages de la pédale ; p[kIntensity] : intensité (dosage son direct / son traité, 1 = effet plein).
inline constexpr int kIntensity = 8;
inline constexpr int kParams = 9;
struct Unit { std::string type; bool on = true; std::array<float, kParams> p{0, 0, 0, 0, 0, 0, 0, 0, 1}; };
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
    // Automation : nouvelle valeur cible d'un réglage (unit = indice de pédale, -1 = ampli ; knob = kIntensity
    // pour l'intensité), sans allocation. process() y glisse linéairement sur le bloc suivant, échantillon par
    // échantillon : pas de marche d'escalier audible, même pour une courbe rapide.
    void setParam(int unit, int knob, float v);
    // Remet les réglages de base (ceux du projet) avant d'appliquer les courbes du bloc : une courbe supprimée
    // ne laisse pas sa dernière valeur. Copie de tableaux seulement (aucune allocation).
    void restore(const ChainDesc& d);
private:
    struct Impl;
    std::unique_ptr<Impl> m_;
};

}  // namespace sq::fx

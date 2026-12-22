// Instruments et effets intégrés (« plug-ins internes ») : mêmes interfaces que les plug-ins VST3 / CLAP
// (plug::Instance), donc mêmes pistes, inserts, états sauvegardés, automatisation des réglages et export.
//   - Synthé 3 oscillateurs (créateur d'instruments virtuels) : 3 oscillateurs, filtre multimode, deux
//     enveloppes, LFO, unisson, glissando, modes poly / mono / legato ;
//   - effets : égaliseur paramétrique, compresseur / limiteur, délai stéréo, réverbération, filtre à LFO,
//     distorsion / bitcrusher, chorus / flanger, outil stéréo.
// Fil audio sans allocation ni verrou : tampons alloués à activate(), réglages reçus par la file de l'instance.
#pragma once
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "plugin_host.hpp"

namespace sq::plug::builtin {

// catalogue (clés « plug:int|<id>|builtin »)
std::vector<Info> list();
bool isBuiltin(const Info& i);
std::unique_ptr<Instance> create(const Info& i, std::string* err);

// présentation des réglages (panneau à potentiomètres)
struct ParamUi {
    const char* key;
    int skew;                     // 0 linéaire, 1 logarithmique (min > 0), 2 cubique (temps)
    int unit;                     // voir builtin_plugins.cpp (Hz, s, dB, %, demi-tons, centièmes, libellés…)
    std::vector<const char*> labels;
};
const ParamUi* paramUi(Instance* inst, uint32_t id);    // nullptr : pas un plug-in interne
double toNorm(const Param& p, const ParamUi& u, double v);
double fromNorm(const Param& p, const ParamUi& u, double n);

// préréglages d'usine : nom → {clé de réglage : valeur}
std::vector<std::pair<std::string, std::vector<std::pair<std::string, double>>>> presets(const std::string& id);
// applique un préréglage (par clés) à une instance interne
void applyPreset(Instance* inst, const std::vector<std::pair<std::string, double>>& kv);
// forme d'onde (aperçu de l'oscillateur k, 0..2) : n points dans [-1, 1]
std::vector<float> oscPreview(Instance* inst, int k, int n);

}  // namespace sq::plug::builtin

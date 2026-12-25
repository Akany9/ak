// Cloches réalistes par synthèse modale (sans échantillon) : une cloche sonne une somme de partiels inharmoniques,
// chacun avec sa propre durée d'extinction ; les partiels graves (« hum », fondamentale) tiennent longtemps, les aigus
// s'éteignent vite, ce qui fait évoluer le timbre après la frappe. Les légères asymétries du bronze dédoublent les
// modes : le son « bat » lentement (warble). La frappe ajoute un bref bruit métallique.
//  - Cloche d'église (accord des fondeurs) : hum (octave grave), fondamentale (note de frappe), tierce MINEURE, quinte,
//    nominale (octave), puis dixième, onzième, douzième, double octave… La tierce mineure fait la couleur grave et triste.
//  - Cloches tubulaires : modes d'un tube libre (rapports ≈ 9 : 25 : 49 : 81 : 121 : 169) ; la hauteur perçue est la
//    « fondamentale virtuelle » des modes 4, 5 et 6 (rapports 2 : 3 : 4).
// Tables constantes, calcul sans allocation : utilisable dans le rappel audio (voir Audio::startNote / render).
#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>

namespace sq::bell {

struct Partial {
    double ratio;   // fréquence / note jouée
    float amp;      // amplitude relative
    float tau;      // durée d'extinction (s, à 440 Hz ; plus longue dans le grave)
    float beat;     // battement (Hz) du mode dédoublé, 0 = aucun
    float bright;   // part qui dépend de la force de frappe (0 = fixe, 1 = entièrement)
};

inline constexpr Partial kChurch[] = {
    {0.5, 0.42f, 8.f, 0.35f, 0.f},     // hum
    {1.0, 0.50f, 7.5f, 0.6f, 0.f},     // fondamentale (note de frappe)
    {1.19, 0.52f, 6.f, 0.9f, 0.1f},    // tierce mineure
    {1.5, 0.16f, 3.f, 0.f, 0.3f},      // quinte
    {2.0, 0.62f, 4.5f, 1.4f, 0.3f},    // nominale
    {2.51, 0.26f, 2.2f, 0.f, 0.6f},    // dixième (tierce majeure supérieure)
    {2.66, 0.20f, 1.8f, 0.7f, 0.6f},   // onzième
    {3.01, 0.17f, 1.5f, 0.f, 0.7f},    // douzième
    {4.03, 0.13f, 0.9f, 0.f, 0.9f},    // double octave
    {5.06, 0.08f, 0.6f, 0.f, 1.f},
    {5.37, 0.07f, 0.5f, 0.f, 1.f},
    {6.42, 0.05f, 0.35f, 0.f, 1.f},
};
inline constexpr Partial kTubular[] = {
    {0.617, 0.10f, 3.f, 0.f, 0.f},
    {1.21, 0.30f, 5.f, 0.3f, 0.f},
    {2.0, 0.80f, 5.f, 0.5f, 0.1f},
    {2.99, 0.62f, 3.6f, 0.f, 0.3f},
    {4.17, 0.45f, 2.4f, 0.4f, 0.5f},
    {5.56, 0.26f, 1.5f, 0.f, 0.8f},
    {7.13, 0.13f, 0.9f, 0.f, 1.f},
    {8.9, 0.06f, 0.5f, 0.f, 1.f},
};
inline constexpr int kMaxPartials = 12;

enum Kind { Church = 0, Tubular = 1 };

inline const Partial* table(int kind, int& n) {
    if (kind == Tubular) { n = int(std::size(kTubular)); return kTubular; }
    n = int(std::size(kChurch));
    return kChurch;
}

// Durée d'extinction réelle : les grosses cloches (graves) résonnent plus longtemps.
inline float decaySeconds(const Partial& p, double freq) {
    const double k = std::clamp(std::pow(440.0 / std::max(20.0, freq), 0.4), 0.5, 1.5);
    return float(p.tau * k);
}

// Amplitude initiale d'un partiel selon la force de frappe (vel01 ∈ [0, 1]) : une frappe forte réveille les aigus.
inline float startAmp(const Partial& p, float vel01) { return p.amp * (1.f - p.bright + p.bright * (0.25f + 0.75f * vel01)); }

}  // namespace sq::bell

// Legato chanté (chœurs, voix) : entre deux notes liées d'une même voix, la première glisse en douceur vers la
// hauteur suivante pendant ses derniers instants (portamento naturel, courbe en S) et déborde un peu sur la
// suivante (fondu enchaîné) ; la suivante entre plus doucement. Résultat : des transitions de voix continues,
// comme un chanteur qui lie ses notes, au lieu d'attaques brutales à chaque changement de hauteur.
// Fonctions pures, sans dépendance à l'interface (testées dans tests/legato.cpp).
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>
#include <vector>

#include "glide.hpp"

namespace sq::legato {

inline bool isVoice(const std::string& inst) { return inst == "choir" || inst == "choirm"; }

struct Params {
    double bpm = 90;
    double slideSec = 0.16;    // durée du glissement (s) — plus longue pour les grands intervalles
    double overlapSec = 0.07;  // débordement sur la note suivante (fondu)
    double maxGapBeats = 0.2;  // au-delà de ce silence, les notes ne sont pas liées (respiration)
    int maxInterval = 9;       // au-delà : pas de glissement (saut d'une voix à une autre), fondu seul
    float nextVel = 0.86f;     // attaque de la note liée adoucie
};

// Applique le legato à une voix (notes d'une région, triées ou non). Les accords (départs simultanés) ne sont
// pas liés : seule une ligne mélodique (une note à la fois) l'est. Les glissements déjà écrits sont conservés.
template <class NoteT>
inline int bind(std::vector<NoteT>& ns, const Params& prm) {
    if (ns.size() < 2) return 0;
    std::sort(ns.begin(), ns.end(), [](const NoteT& a, const NoteT& b) { return a.t < b.t || (a.t == b.t && a.m < b.m); });
    const double bps = std::max(20.0, prm.bpm) / 60.0;   // noires par seconde
    int linked = 0;
    for (size_t i = 0; i + 1 < ns.size(); ++i) {
        NoteT& a = ns[i];
        NoteT& b = ns[i + 1];
        // accord de part et d'autre : pas une ligne mélodique
        if (std::fabs(b.t - a.t) < 1e-6 || (i > 0 && std::fabs(ns[i - 1].t - a.t) < 1e-6) ||
            (i + 2 < ns.size() && std::fabs(ns[i + 2].t - b.t) < 1e-6))
            continue;
        const double gap = b.t - (a.t + a.d);
        if (gap > prm.maxGapBeats || gap < -a.d * 0.5) continue;
        if (a.gl != 0) continue;   // glissement écrit par l'utilisateur : intact
        const int iv = b.m - a.m;
        const double newD = (b.t - a.t) + prm.overlapSec * bps;   // jusqu'au départ suivant + petit fondu
        if (iv != 0 && std::abs(iv) <= prm.maxInterval) {
            const double slide = std::min((prm.slideSec + 0.012 * std::abs(iv)) * bps, (b.t - a.t) * 0.45);
            a.d = newD;
            a.gl = float(iv);
            a.gs = float(std::clamp(1.0 - (slide + prm.overlapSec * bps) / newD, 0.05, 0.97));
            a.gc = glide::Smooth;
        } else {
            a.d = std::max(a.d, newD);
        }
        b.v = std::max(1, int(std::lround(b.v * prm.nextVel)));
        ++linked;
    }
    return linked;
}

}  // namespace sq::legato

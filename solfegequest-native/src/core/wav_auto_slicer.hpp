// Découpage automatique d'un « bounce » WAV (une note après l'autre, séparées par des silences) en zones .sqbank.
//   1. Transitoires : attaque quand l'enveloppe dépasse −42 dBFS ; 2 ms de pré-attaque ; fin quand le signal reste
//      sous −65 dBFS pendant 150 ms ; fondu linéaire de 5 ms en fin de tranche.
//   2. Hauteur : f0 par autocorrélation normalisée sur [50 ms, 250 ms] après l'attaque (70–1200 Hz),
//      note = round(69 + 12·log2(f0/440)).
//   3. Couches de vélocité : par note, les prises sont classées par pic d'amplitude et se partagent [1..127] sans trou.
//      Étendues de notes : à mi-chemin entre deux notes racines voisines, étendues à 0 et à 127 aux extrémités.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <map>
#include <string>
#include <vector>

#include "sqbank_writer.hpp"

namespace audio::slicer {

struct Params {
    double onsetDb = -42.0;
    double releaseDb = -65.0;
    double releaseHoldMs = 150.0;
    double preAttackMs = 2.0;
    double fadeOutMs = 5.0;
    double minSliceMs = 60.0;      // en dessous : clic parasite, ignoré
    double pitchFromMs = 50.0, pitchToMs = 250.0;
    double fMin = 70.0, fMax = 1200.0;
    // notes réellement jouées, dans l'ordre (auto-échantillonnage piloté en MIDI) : si leur nombre égale celui
    // des tranches, elles remplacent la hauteur détectée (banque déterministe, même pour un son peu tonal)
    std::vector<int> expectedNotes;
};

struct Slice {
    size_t begin = 0, end = 0;     // trames [begin, end)
    double f0 = 0;                 // Hz (0 : hauteur introuvable)
    int rootNote = -1;
    float peak = 0;                // pic d'amplitude (0..1)
    int layer = 0;                 // couche de vélocité (0 = la plus douce)
    uint8_t lowNote = 0, highNote = 127, lowVel = 1, highVel = 127;
};

inline double dbToLin(double db) { return std::pow(10.0, db / 20.0); }

// Enveloppe crête par trame (maximum des canaux), en valeurs normalisées [0..1].
inline std::vector<float> peakEnvelope(const std::vector<int16_t>& pcm, int ch) {
    size_t n = pcm.size() / size_t(ch);
    std::vector<float> e(n);
    for (size_t i = 0; i < n; ++i) {
        int m = 0;
        for (int c = 0; c < ch; ++c) m = std::max(m, std::abs(int(pcm[i * size_t(ch) + size_t(c)])));
        e[i] = float(m) / 32768.f;
    }
    return e;
}

// Détection des tranches (attaque → silence prolongé).
inline std::vector<Slice> detectSlices(const std::vector<int16_t>& pcm, int ch, uint32_t rate, const Params& P = {}) {
    std::vector<float> e = peakEnvelope(pcm, ch);
    const float on = float(dbToLin(P.onsetDb)), off = float(dbToLin(P.releaseDb));
    const size_t hold = size_t(P.releaseHoldMs * 1e-3 * rate), pre = size_t(P.preAttackMs * 1e-3 * rate);
    const size_t minLen = size_t(P.minSliceMs * 1e-3 * rate);
    std::vector<Slice> out;
    size_t i = 0, n = e.size();
    while (i < n) {
        while (i < n && e[i] < on) ++i;
        if (i >= n) break;
        Slice s;
        s.begin = i > pre ? i - pre : 0;
        size_t onset = i;
        // fin : premier instant où le signal reste sous le seuil de relâchement pendant « hold » trames
        size_t quietStart = n, run = 0;
        for (size_t k = onset; k < n; ++k) {
            if (e[k] < off) {
                if (run == 0) quietStart = k;
                if (++run >= hold) break;
            } else {
                run = 0;
                quietStart = n;
            }
        }
        s.end = run >= hold ? quietStart : n;
        if (s.end > s.begin && s.end - s.begin >= minLen) out.push_back(s);
        i = run >= hold ? quietStart + hold : n;   // reprise après le silence
    }
    return out;
}

// Fréquence fondamentale par autocorrélation normalisée (premier pic proche du maximum : pas d'erreur d'octave).
inline double detectF0(const std::vector<int16_t>& pcm, int ch, uint32_t rate, size_t onsetFrame, const Params& P = {}) {
    size_t a = onsetFrame + size_t(P.pitchFromMs * 1e-3 * rate), b = onsetFrame + size_t(P.pitchToMs * 1e-3 * rate);
    size_t n = pcm.size() / size_t(ch);
    if (a >= n) return 0;
    b = std::min(b, n);
    if (b <= a + 64) return 0;
    std::vector<double> x(b - a);
    for (size_t i = a; i < b; ++i) {
        double v = 0;
        for (int c = 0; c < ch; ++c) v += pcm[i * size_t(ch) + size_t(c)];
        x[i - a] = v / ch;
    }
    double mean = 0;
    for (double v : x) mean += v;
    mean /= double(x.size());
    for (double& v : x) v -= mean;
    size_t lagMin = size_t(std::floor(rate / P.fMax)), lagMax = std::min(x.size() / 2, size_t(std::ceil(rate / P.fMin)));
    if (lagMax <= lagMin + 2) return 0;
    std::vector<double> r(lagMax + 2, 0.0);
    for (size_t t = lagMin; t <= lagMax + 1 && t < x.size(); ++t) {
        double num = 0, e0 = 0, e1 = 0;
        for (size_t i = 0; i + t < x.size(); ++i) {
            num += x[i] * x[i + t];
            e0 += x[i] * x[i];
            e1 += x[i + t] * x[i + t];
        }
        r[t] = (e0 > 0 && e1 > 0) ? num / std::sqrt(e0 * e1) : 0;
    }
    double best = 0;
    for (size_t t = lagMin + 1; t <= lagMax; ++t) best = std::max(best, r[t]);
    if (best < 0.5) return 0;
    for (size_t t = lagMin + 1; t <= lagMax; ++t)
        if (r[t] >= 0.9 * best && r[t] >= r[t - 1] && r[t] >= r[t + 1]) {
            double den = r[t - 1] - 2 * r[t] + r[t + 1];
            double d = std::fabs(den) > 1e-12 ? 0.5 * (r[t - 1] - r[t + 1]) / den : 0;
            return rate / (double(t) + d);
        }
    return 0;
}

inline int midiOf(double f0) { return f0 > 0 ? int(std::lround(69.0 + 12.0 * std::log2(f0 / 440.0))) : -1; }

// Couches de vélocité et étendues de notes (zones sans trou).
inline void assignMapping(std::vector<Slice>& sl) {
    std::map<int, std::vector<Slice*>> byRoot;
    for (auto& s : sl)
        if (s.rootNote >= 0) byRoot[s.rootNote].push_back(&s);
    for (auto& [root, v] : byRoot) {
        std::sort(v.begin(), v.end(), [](Slice* a, Slice* b) { return a->peak < b->peak; });
        size_t n = v.size();
        for (size_t k = 0; k < n; ++k) {
            v[k]->layer = int(k);
            v[k]->lowVel = uint8_t(k == 0 ? 1 : 1 + 127 * k / n);
            v[k]->highVel = uint8_t(k + 1 == n ? 127 : 127 * (k + 1) / n);
        }
    }
    std::vector<int> roots;
    for (auto& [r, v] : byRoot) roots.push_back(r);
    for (size_t i = 0; i < roots.size(); ++i) {
        int lo = i == 0 ? 0 : (roots[i - 1] + roots[i]) / 2 + 1;
        int hi = i + 1 == roots.size() ? 127 : (roots[i] + roots[i + 1]) / 2;
        for (Slice* s : byRoot[roots[i]]) {
            s->lowNote = uint8_t(std::clamp(lo, 0, 127));
            s->highNote = uint8_t(std::clamp(hi, 0, 127));
        }
    }
}

struct Result {
    std::vector<Slice> slices;
    std::string error, report;
};

// Pipeline complet : WAV entrelacé → tranches → hauteurs → vélocités → banque .sqbank (écriture atomique).
inline Result sliceToBank(const std::vector<int16_t>& pcm, int ch, uint32_t rate, const std::filesystem::path& out, const Params& P = {}) {
    Result R;
    R.slices = detectSlices(pcm, ch, rate, P);
    if (R.slices.empty()) { R.error = "aucune note détectée (seuil d'attaque −42 dBFS)"; return R; }
    const size_t fade = size_t(P.fadeOutMs * 1e-3 * rate);
    std::vector<pack::ZoneInput> zones;
    for (auto& s : R.slices) {
        size_t onset = s.begin + size_t(P.preAttackMs * 1e-3 * rate);
        s.f0 = detectF0(pcm, ch, rate, onset, P);
        s.rootNote = midiOf(s.f0);
        float pk = 0;
        for (size_t i = s.begin * size_t(ch); i < s.end * size_t(ch); ++i) pk = std::max(pk, std::fabs(float(pcm[i]) / 32768.f));
        s.peak = pk;
    }
    if (!P.expectedNotes.empty()) {
        if (P.expectedNotes.size() == R.slices.size()) {
            int diff = 0;
            for (size_t i = 0; i < R.slices.size(); ++i) {
                diff += R.slices[i].rootNote != P.expectedNotes[i];
                R.slices[i].rootNote = std::clamp(P.expectedNotes[i], 0, 127);
            }
            R.report += "notes de référence : " + std::to_string(R.slices.size()) + " tranches = notes jouées (" + std::to_string(diff) +
                        " hauteur(s) détectée(s) différente(s))\n";
        } else
            R.report += "attention : " + std::to_string(R.slices.size()) + " tranches pour " + std::to_string(P.expectedNotes.size()) +
                        " notes jouées — hauteurs détectées utilisées\n";
    }
    // tranches sans hauteur (bruit, souffle) : écartées
    std::vector<Slice> kept;
    for (auto& s : R.slices) {
        if (s.rootNote >= 0 && s.rootNote <= 127) kept.push_back(s);
        else R.report += "tranche ignorée (hauteur introuvable) à " + std::to_string(s.begin / double(rate)) + " s\n";
    }
    R.slices = kept;
    if (R.slices.empty()) { R.error = "aucune hauteur détectée"; return R; }
    assignMapping(R.slices);
    for (auto& s : R.slices) {
        pack::ZoneInput z;
        z.channels = uint8_t(ch);
        z.pcm.assign(pcm.begin() + std::ptrdiff_t(s.begin * size_t(ch)), pcm.begin() + std::ptrdiff_t(s.end * size_t(ch)));
        size_t frames = s.end - s.begin, f = std::min(fade, frames);
        for (size_t i = 0; i < f; ++i) {   // fondu linéaire de fin
            float g = float(f - i) / float(f + 1);
            for (int c = 0; c < ch; ++c) {
                int16_t& v = z.pcm[(frames - f + i) * size_t(ch) + size_t(c)];
                v = int16_t(std::lround(v * g));
            }
        }
        z.rootNote = uint8_t(s.rootNote);
        z.lowNote = s.lowNote;
        z.highNote = s.highNote;
        z.lowVel = s.lowVel;
        z.highVel = s.highVel;
        zones.push_back(std::move(z));
        char line[160];
        std::snprintf(line, sizeof line, "%7.2f s  f0 %7.2f Hz  note %3d  pic %.3f  couche %d  notes %3d–%3d  vélocités %3d–%3d\n", s.begin / double(rate), s.f0,
                      s.rootNote, s.peak, s.layer, s.lowNote, s.highNote, s.lowVel, s.highVel);
        R.report += line;
    }
    R.error = pack::writeBank(zones, rate, out);
    return R;
}

}  // namespace audio::slicer

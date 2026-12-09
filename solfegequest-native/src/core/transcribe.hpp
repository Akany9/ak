// Transcription d'un enregistrement monophonique (voix, instrument mélodique) en notes.
//   - Hauteur image par image : YIN (différence cumulée normalisée, seuil 0,12, interpolation parabolique),
//     fenêtre 2048, pas de 256 échantillons, 50–1500 Hz ; voisement : énergie > −45 dBFS et YIN < 0,25.
//   - Segmentation : une note commence à un passage voisé stable ; elle se termine au silence, à un changement de
//     hauteur > 0,7 demi-ton tenu 3 images, ou à une nouvelle attaque d'énergie (+6 dB) sur la même hauteur.
//   - Hauteur de la note : médiane de ses images (fractionnaire, corrigée ensuite par music_correct.hpp).
//   - Tempo (facultatif) : histogramme des écarts entre attaques, replié sur 60–180 BPM ; quantification à la grille.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include "music_correct.hpp"

namespace audio::transcribe {

struct Frame { double t, midi, rms; bool voiced; };
struct Note { double sec, secs; double pitch; int vel; };

inline std::vector<Frame> pitchTrack(const std::vector<float>& x, double rate, int win = 2048, int hop = 256) {
    std::vector<Frame> fr;
    if (x.size() < size_t(win) + 1) return fr;
    const int maxLag = std::min(win / 2, int(rate / 50)), minLag = std::max(2, int(rate / 1500));
    std::vector<double> d(size_t(maxLag) + 2), cm(size_t(maxLag) + 2);
    for (size_t s = 0; s + size_t(win) < x.size(); s += size_t(hop)) {
        double e = 0;
        for (int i = 0; i < win; ++i) e += double(x[s + size_t(i)]) * x[s + size_t(i)];
        double rms = std::sqrt(e / win);
        Frame f{(s + win / 2) / rate, 0, rms, false};
        if (rms > std::pow(10.0, -45.0 / 20)) {
            int W = win / 2;
            for (int tau = 1; tau <= maxLag; ++tau) {
                double sum = 0;
                for (int i = 0; i < W; ++i) {
                    double df = double(x[s + size_t(i)]) - x[s + size_t(i + tau)];
                    sum += df * df;
                }
                d[size_t(tau)] = sum;
            }
            double run = 0;
            cm[0] = 1;
            for (int tau = 1; tau <= maxLag; ++tau) {
                run += d[size_t(tau)];
                cm[size_t(tau)] = run > 0 ? d[size_t(tau)] * tau / run : 1;
            }
            int best = -1;
            for (int tau = minLag; tau < maxLag; ++tau)
                if (cm[size_t(tau)] < 0.12) {
                    while (tau + 1 < maxLag && cm[size_t(tau + 1)] < cm[size_t(tau)]) ++tau;
                    best = tau;
                    break;
                }
            if (best < 0) {  // pas sous le seuil : minimum global, accepté s'il reste net
                int m = minLag;
                for (int tau = minLag; tau < maxLag; ++tau)
                    if (cm[size_t(tau)] < cm[size_t(m)]) m = tau;
                if (cm[size_t(m)] < 0.25) best = m;
            }
            if (best > 1) {
                double a = cm[size_t(best - 1)], b = cm[size_t(best)], c = cm[size_t(best + 1)];
                double den = a - 2 * b + c, t = best + (std::fabs(den) > 1e-12 ? 0.5 * (a - c) / den : 0);
                double hz = rate / t;
                f.midi = 69 + 12 * std::log2(hz / 440.0);
                f.voiced = true;
            }
        }
        fr.push_back(f);
    }
    // lissage médian sur 5 images (élimine les sauts d'octave isolés)
    std::vector<Frame> sm = fr;
    for (size_t i = 2; i + 2 < fr.size(); ++i) {
        std::vector<double> w;
        for (size_t k = i - 2; k <= i + 2; ++k)
            if (fr[k].voiced) w.push_back(fr[k].midi);
        if (fr[i].voiced && w.size() >= 3) {
            std::nth_element(w.begin(), w.begin() + long(w.size() / 2), w.end());
            sm[i].midi = w[w.size() / 2];
        }
    }
    return sm;
}

inline std::vector<Note> segment(const std::vector<Frame>& fr, double minSec = 0.05) {
    std::vector<Note> out;
    size_t i = 0, n = fr.size();
    auto median = [](std::vector<double> v) { std::nth_element(v.begin(), v.begin() + long(v.size() / 2), v.end()); return v[v.size() / 2]; };
    while (i < n) {
        while (i < n && !fr[i].voiced) ++i;
        if (i >= n) break;
        size_t a = i;
        std::vector<double> ps = {fr[i].midi};
        double peak = fr[i].rms;
        size_t j = i + 1, dev = 0;
        for (; j < n; ++j) {
            if (!fr[j].voiced) break;
            double ref = median(ps);
            if (std::fabs(fr[j].midi - ref) > 0.7) {
                if (++dev >= 3) { j -= 2; break; }
                continue;
            }
            dev = 0;
            // nouvelle attaque sur la même hauteur : l'énergie remonte franchement après un creux
            if (j >= 2 && fr[j].rms > 2.0 * fr[j - 2].rms && fr[j - 2].rms < 0.5 * peak) break;
            ps.push_back(fr[j].midi);
            peak = std::max(peak, fr[j].rms);
        }
        double t0 = fr[a].t, t1 = fr[std::min(j, n - 1)].t;
        if (t1 - t0 >= minSec && ps.size() >= 3) {
            int vel = int(std::clamp(127.0 * std::pow(std::min(1.0, peak * 3.0), 0.6), 25.0, 127.0));
            out.push_back({t0, t1 - t0, median(ps), vel});
        }
        i = std::max(j, a + 1);
    }
    return out;
}

// Tempo estimé à partir des attaques (60–180 BPM) ; 0 si trop peu de notes.
inline double estimateTempo(const std::vector<Note>& notes) {
    if (notes.size() < 4) return 0;
    std::vector<double> hist(121, 0.0);   // 60..180 BPM
    for (size_t i = 0; i < notes.size(); ++i)
        for (size_t k = i + 1; k < notes.size() && k <= i + 4; ++k) {
            double ioi = notes[k].sec - notes[i].sec;
            if (ioi <= 0.08) continue;
            for (int mult : {1, 2, 3, 4}) {   // l'écart vaut 1/4, 1/2, 1… temps : on replie sur la plage
                double bpm = 60.0 / ioi * mult / 2.0;
                while (bpm < 60) bpm *= 2;
                while (bpm > 180) bpm /= 2;
                int b = int(std::lround(bpm)) - 60;
                for (int dB = -2; dB <= 2; ++dB)
                    if (b + dB >= 0 && b + dB <= 120) hist[size_t(b + dB)] += (3 - std::abs(dB)) / double(mult);
            }
        }
    size_t best = size_t(std::max_element(hist.begin(), hist.end()) - hist.begin());
    return 60.0 + double(best);
}

}  // namespace audio::transcribe

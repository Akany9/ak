// Synthèse soustractive « analogique » (création originale, sans dépendance) :
//   • oscillateurs dent de scie / impulsion / triangle anti-repliement (PolyBLEP), jusqu'à 7 voix d'unisson
//     désaccordées et réparties en stéréo, sous-oscillateur, bruit ;
//   • modulation de largeur d'impulsion (PWM), dérive lente de hauteur propre à chaque oscillateur (« vieux circuits ») ;
//   • filtre passe-bas à variables d'état en topologie à retard nul (Zavalishin), 12 ou 24 dB/oct, résonance,
//     saturation douce, suivi de clavier, enveloppe et LFO de filtre ;
//   • enveloppes ADSR exponentielles (amplitude, filtre), vibrato retardé.
// Le rendu ne fait aucune allocation : utilisable dans le rappel audio.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string_view>

namespace analog {

constexpr int kMaxUni = 7;
enum class Wave : uint8_t { Saw, Pulse, Tri };

struct Preset {
    const char* id;
    const char* name;
    Wave w1 = Wave::Saw, w2 = Wave::Saw;
    float mix2 = 0.f;        // niveau de l'oscillateur 2 (0..1)
    float semi2 = 0.f;       // transposition de l'oscillateur 2 (demi-tons)
    float fine2 = 0.f;       // désaccord fin de l'oscillateur 2 (cents)
    int uni = 1;             // voix d'unisson par oscillateur (1..7)
    float detune = 0.f;      // écart d'unisson total (cents)
    float width = 0.5f;      // largeur stéréo de l'unisson (0..1)
    float pw = 0.5f, pwm = 0.f, pwmRate = 0.5f;   // largeur d'impulsion, profondeur et vitesse de PWM
    float sub = 0.f;         // sous-oscillateur carré une octave plus bas
    float noise = 0.f;
    float cutoff = 2000.f;   // Hz (à la note 60, avant enveloppe)
    float reso = 0.1f;       // 0..1 (auto-oscillation vers 1)
    bool pole4 = true;       // 24 dB/oct (sinon 12)
    float keyTrack = 0.5f;   // 0..1 (1 = la coupure suit exactement la hauteur)
    float envAmt = 0.f;      // octaves ajoutées par l'enveloppe de filtre
    float velFilt = 0.3f;    // part de la vélocité sur l'enveloppe de filtre
    float fA = 0.01f, fD = 0.3f, fS = 0.5f, fR = 0.4f;   // enveloppe de filtre (secondes, maintien 0..1)
    float aA = 0.01f, aD = 0.3f, aS = 1.f, aR = 0.4f;    // enveloppe d'amplitude
    float lfoRate = 0.3f, lfoFilt = 0.f;                  // LFO de filtre (Hz, octaves)
    float vib = 0.f, vibRate = 5.5f, vibDelay = 0.4f;     // vibrato (demi-tons), retard (s)
    float drift = 0.15f;     // dérive lente de hauteur (cents)
    float drive = 0.2f;      // saturation avant le filtre
    float gain = 1.f;
};

// Bibliothèque d'instruments analogiques originaux (réglages inspirés des grandes familles de synthés de studio).
inline constexpr Preset kPresets[] = {
    {.id = "an-pad", .name = "Nappe analogique chaude", .mix2 = 0.8f, .fine2 = 7, .uni = 3, .detune = 14, .width = 0.7f,
     .cutoff = 1100, .reso = 0.15f, .envAmt = 0.8f, .fA = 1.2f, .fD = 2.5f, .fS = 0.4f, .fR = 2.2f,
     .aA = 0.9f, .aD = 1.5f, .aS = 0.9f, .aR = 2.4f, .lfoRate = 0.18f, .lfoFilt = 0.25f, .drift = 0.35f, .gain = 0.8f},
    {.id = "an-strings", .name = "Cordes synthé (ensemble)", .mix2 = 0.7f, .semi2 = 12, .fine2 = -4, .uni = 5, .detune = 22,
     .width = 0.95f, .cutoff = 2600, .reso = 0.05f, .pole4 = false, .envAmt = 0.4f, .fA = 0.5f, .fD = 1.5f, .fS = 0.7f, .fR = 1.2f,
     .aA = 0.45f, .aD = 1.f, .aS = 0.95f, .aR = 1.3f, .vib = 0.08f, .vibRate = 5.2f, .vibDelay = 0.6f, .drift = 0.3f, .gain = 0.7f},
    {.id = "an-brass", .name = "Cuivres synthé", .mix2 = 0.9f, .fine2 = 9, .uni = 2, .detune = 8, .width = 0.4f,
     .cutoff = 700, .reso = 0.12f, .envAmt = 3.2f, .velFilt = 0.5f, .fA = 0.07f, .fD = 0.45f, .fS = 0.45f, .fR = 0.35f,
     .aA = 0.03f, .aD = 0.4f, .aS = 0.85f, .aR = 0.35f, .vib = 0.1f, .vibRate = 5.8f, .vibDelay = 0.5f, .gain = 0.85f},
    {.id = "an-pwm", .name = "Nappe PWM", .w1 = Wave::Pulse, .w2 = Wave::Pulse, .mix2 = 0.7f, .fine2 = -6, .uni = 2, .detune = 6,
     .width = 0.8f, .pw = 0.5f, .pwm = 0.38f, .pwmRate = 0.55f, .cutoff = 1800, .reso = 0.1f, .envAmt = 0.6f, .fA = 0.6f, .fD = 2.f,
     .fS = 0.6f, .fR = 1.6f, .aA = 0.6f, .aD = 1.2f, .aS = 0.9f, .aR = 1.8f, .drift = 0.3f, .gain = 0.85f},
    {.id = "an-supersaw", .name = "Supersaw (danse)", .mix2 = 0.6f, .fine2 = 5, .uni = 7, .detune = 38, .width = 1.f,
     .cutoff = 5200, .reso = 0.06f, .pole4 = false, .envAmt = 0.6f, .fA = 0.01f, .fD = 0.8f, .fS = 0.7f, .fR = 0.6f,
     .aA = 0.01f, .aD = 0.5f, .aS = 0.9f, .aR = 0.6f, .drift = 0.1f, .gain = 0.55f},
    {.id = "an-poly", .name = "Polysynthé années 80", .w2 = Wave::Pulse, .mix2 = 0.6f, .fine2 = 6, .uni = 2, .detune = 10,
     .width = 0.6f, .pw = 0.35f, .pwm = 0.12f, .pwmRate = 0.4f, .cutoff = 900, .reso = 0.25f, .envAmt = 2.4f, .velFilt = 0.5f,
     .fA = 0.005f, .fD = 0.7f, .fS = 0.35f, .fR = 0.5f, .aA = 0.005f, .aD = 0.8f, .aS = 0.75f, .aR = 0.5f, .drift = 0.2f, .gain = 0.85f},
    {.id = "an-glass", .name = "Nappe de verre", .w1 = Wave::Tri, .w2 = Wave::Pulse, .mix2 = 0.45f, .semi2 = 12, .fine2 = 3,
     .uni = 2, .detune = 6, .width = 0.8f, .pw = 0.2f, .pwm = 0.1f, .pwmRate = 0.3f, .cutoff = 1500, .reso = 0.55f, .envAmt = 1.6f,
     .fA = 0.002f, .fD = 1.8f, .fS = 0.25f, .fR = 2.f, .aA = 0.01f, .aD = 2.5f, .aS = 0.6f, .aR = 2.5f, .lfoRate = 0.12f,
     .lfoFilt = 0.2f, .drift = 0.2f, .gain = 0.9f},
    {.id = "an-lead", .name = "Lead analogique mono", .w2 = Wave::Pulse, .mix2 = 0.7f, .semi2 = -12, .fine2 = 4, .pw = 0.45f,
     .sub = 0.2f, .cutoff = 1600, .reso = 0.4f, .envAmt = 2.f, .velFilt = 0.4f, .fA = 0.004f, .fD = 0.5f, .fS = 0.55f, .fR = 0.25f,
     .aA = 0.004f, .aD = 0.3f, .aS = 0.9f, .aR = 0.22f, .vib = 0.25f, .vibRate = 5.6f, .vibDelay = 0.35f, .drive = 0.45f, .gain = 0.8f},
    {.id = "an-bass", .name = "Basse analogique ronde", .w2 = Wave::Pulse, .mix2 = 0.5f, .semi2 = -12, .pw = 0.5f, .sub = 0.45f,
     .cutoff = 260, .reso = 0.35f, .keyTrack = 0.3f, .envAmt = 3.f, .velFilt = 0.6f, .fA = 0.002f, .fD = 0.28f, .fS = 0.15f,
     .fR = 0.12f, .aA = 0.002f, .aD = 0.5f, .aS = 0.8f, .aR = 0.1f, .drift = 0.05f, .drive = 0.5f, .gain = 1.f},
    {.id = "an-drone", .name = "Nappe sombre (bourdon)", .mix2 = 0.9f, .semi2 = -12, .fine2 = 11, .uni = 3, .detune = 18,
     .width = 0.9f, .sub = 0.25f, .noise = 0.04f, .cutoff = 420, .reso = 0.3f, .keyTrack = 0.3f, .envAmt = 0.6f, .fA = 3.f,
     .fD = 4.f, .fS = 0.5f, .fR = 3.f, .aA = 2.2f, .aD = 3.f, .aS = 0.9f, .aR = 3.5f, .lfoRate = 0.07f, .lfoFilt = 0.6f,
     .drift = 0.5f, .gain = 0.9f},
    {.id = "an-sweep", .name = "Balayage lent", .w2 = Wave::Pulse, .mix2 = 0.7f, .fine2 = 8, .uni = 3, .detune = 16, .width = 0.85f,
     .pwm = 0.25f, .pwmRate = 0.2f, .cutoff = 500, .reso = 0.55f, .envAmt = 0.4f, .fA = 1.f, .fD = 2.f, .fS = 0.6f, .fR = 2.f,
     .aA = 1.f, .aD = 2.f, .aS = 0.9f, .aR = 2.5f, .lfoRate = 0.06f, .lfoFilt = 2.2f, .drift = 0.3f, .gain = 0.8f},
    {.id = "an-keys", .name = "Clavier analogique (pluck)", .w2 = Wave::Pulse, .mix2 = 0.5f, .semi2 = 12, .fine2 = 3, .uni = 2,
     .detune = 7, .width = 0.6f, .pw = 0.3f, .cutoff = 600, .reso = 0.2f, .envAmt = 3.4f, .velFilt = 0.6f, .fA = 0.001f, .fD = 0.35f,
     .fS = 0.f, .fR = 0.3f, .aA = 0.001f, .aD = 1.1f, .aS = 0.f, .aR = 0.4f, .gain = 0.95f},
    {.id = "an-vox", .name = "Voix synthé (vocoder doux)", .w1 = Wave::Pulse, .mix2 = 0.6f, .fine2 = 6, .uni = 3, .detune = 12,
     .width = 0.75f, .pw = 0.3f, .pwm = 0.2f, .pwmRate = 0.35f, .noise = 0.05f, .cutoff = 1200, .reso = 0.45f, .pole4 = false,
     .keyTrack = 0.7f, .envAmt = 0.5f, .fA = 0.3f, .fD = 1.f, .fS = 0.6f, .fR = 1.f, .aA = 0.35f, .aD = 1.f, .aS = 0.9f, .aR = 1.2f,
     .vib = 0.12f, .vibRate = 5.f, .vibDelay = 0.4f, .drift = 0.25f, .gain = 0.8f},
    {.id = "an-funk", .name = "Synthé funk (G-funk / RnB)", .w1 = Wave::Pulse, .mix2 = 0.f, .pw = 0.5f, .cutoff = 2400, .reso = 0.3f,
     .pole4 = false, .envAmt = 0.6f, .fA = 0.01f, .fD = 0.4f, .fS = 0.8f, .fR = 0.2f, .aA = 0.01f, .aD = 0.3f, .aS = 0.95f, .aR = 0.18f,
     .vib = 0.3f, .vibRate = 6.f, .vibDelay = 0.25f, .drive = 0.3f, .gain = 0.8f},
};

inline const Preset* find(std::string_view id) {
    for (const auto& p : kPresets)
        if (id == p.id) return &p;
    return nullptr;
}

// ------------------------------------------------------------------ briques
inline double polyBlep(double t, double dt) {
    if (t < dt) { t /= dt; return t + t - t * t - 1.0; }
    if (t > 1.0 - dt) { t = (t - 1.0) / dt; return t * t + t + t + 1.0; }
    return 0.0;
}

struct Env {   // ADSR exponentielle (approche d'une cible, comme un condensateur)
    enum Stage : uint8_t { Idle, Att, Dec, Sus, Rel };
    Stage st = Idle;
    float v = 0, aC = 0, dC = 0, rC = 0, s = 1;
    static float coef(float sec, float rate) { return 1.f - std::exp(-1.f / std::max(1e-4f, sec * rate)); }
    void set(float a, float d, float su, float r, float rate) { aC = coef(a / 3.f, rate); dC = coef(d / 3.f, rate); rC = coef(r / 3.f, rate); s = su; }
    void on() { st = Att; }
    void off() { if (st != Idle) st = Rel; }
    float next() {
        switch (st) {
            case Att: v += aC * (1.25f - v); if (v >= 1.f) { v = 1.f; st = Dec; } break;
            case Dec: v += dC * (s - v); if (std::fabs(v - s) < 1e-4f) st = Sus; break;
            case Sus: v = s; break;
            case Rel: v += rC * (0.f - v); if (v < 5e-4f) { v = 0; st = Idle; } break;
            case Idle: break;
        }
        return v;
    }
};

struct Svf {   // passe-bas à variables d'état (ZDF, trapèzes), saturation douce de l'entrée
    float ic1 = 0, ic2 = 0;
    float tick(float x, float g, float k) {
        const float a1 = 1.f / (1.f + g * (g + k));
        const float v3 = std::tanh(x) - ic2;
        const float v1 = a1 * ic1 + g * a1 * v3;
        const float v2 = ic2 + g * v1;
        ic1 = 2.f * v1 - ic1;
        ic2 = 2.f * v2 - ic2;
        return v2;
    }
};

// ------------------------------------------------------------------ voix
struct Voice {
    const Preset* P = nullptr;
    double ph[2][kMaxUni] = {}, subPh = 0;
    float dr[2][kMaxUni] = {}, drT[2][kMaxUni] = {};   // dérive : valeur et cible (cents)
    float pan[kMaxUni] = {};
    Svf fl[2], fl2[2];
    Env amp, flt;
    double t = 0, lfoPh = 0, pwmPh = 0, vibPh = 0;
    float vel = 1, rate = 48000, relScale = 1;
    float g = 0.1f, k = 1.f;
    uint32_t rng = 1;
    int ctr = 0;
    bool released = false;

    float rnd() { rng = rng * 1664525u + 1013904223u; return float(int32_t(rng >> 8) - (1 << 23)) / float(1 << 23); }

    void start(const Preset& p, float velocity01, float sampleRate, uint32_t seed, float atkScale = 1, float relScl = 1) {
        P = &p;
        vel = velocity01;
        rate = sampleRate;
        rng = seed | 1u;
        relScale = relScl;
        amp.set(p.aA * atkScale, p.aD, p.aS, p.aR * relScl, rate);
        flt.set(p.fA * atkScale, p.fD, p.fS, p.fR * relScl, rate);
        amp.on();
        flt.on();
        const int n = std::clamp(p.uni, 1, kMaxUni);
        for (int o = 0; o < 2; ++o)
            for (int u = 0; u < n; ++u) {
                ph[o][u] = double(rnd() * 0.5f + 0.5f);   // phases libres, comme un vrai polysynthé
                dr[o][u] = drT[o][u] = rnd() * p.drift;
            }
        for (int u = 0; u < n; ++u) pan[u] = n == 1 ? 0.f : (float(u) / float(n - 1) * 2.f - 1.f) * p.width;
        t = 0;
        lfoPh = double(rnd() * 0.5f + 0.5f);
        pwmPh = double(rnd() * 0.5f + 0.5f);
        released = false;
        ctr = 0;
    }
    void release() { released = true; amp.off(); flt.off(); }
    bool done() const { return amp.st == Env::Idle; }

    static float osc(Wave w, double& phase, double dt, float pw) {
        phase += dt;
        if (phase >= 1.0) phase -= 1.0;
        const double t = phase;
        switch (w) {
            case Wave::Saw: return float(2.0 * t - 1.0 - polyBlep(t, dt));
            case Wave::Pulse: {
                double t2 = t + (1.0 - double(pw));
                if (t2 >= 1.0) t2 -= 1.0;
                return float((t < pw ? 1.0 : -1.0) + polyBlep(t, dt) - polyBlep(t2, dt));
            }
            case Wave::Tri: return float(t < 0.5 ? 4.0 * t - 1.0 : 3.0 - 4.0 * t);
        }
        return 0.f;
    }

    // une trame stéréo ; freq = hauteur courante (glissements compris) ; renvoie false quand la voix s'est tue
    bool render(double freq, float& outL, float& outR) {
        const Preset& p = *P;
        const double inv = 1.0 / double(rate);
        t += inv;
        const int n = std::clamp(p.uni, 1, kMaxUni);
        // modulations (vibrato retardé, PWM, LFO de filtre)
        vibPh += double(p.vibRate) * inv;
        if (vibPh >= 1) vibPh -= 1;
        pwmPh += double(p.pwmRate) * inv;
        if (pwmPh >= 1) pwmPh -= 1;
        lfoPh += double(p.lfoRate) * inv;
        if (lfoPh >= 1) lfoPh -= 1;
        const double vibAmt = p.vib > 0 ? double(p.vib) * std::min(1.0, std::max(0.0, (t - double(p.vibDelay)) / 0.5)) : 0.0;
        const double f0 = freq * (vibAmt > 0 ? std::exp2(vibAmt * std::sin(6.283185307179586 * vibPh) / 12.0) : 1.0);
        const float pw = std::clamp(p.pw + p.pwm * 0.45f * float(std::sin(6.283185307179586 * pwmPh)), 0.06f, 0.94f);
        const float ae = amp.next(), fe = flt.next();
        if ((ctr++ & 15) == 0) {   // coefficients du filtre toutes les 16 trames (évite tan/exp à chaque trame)
            for (int o = 0; o < 2; ++o)
                for (int u = 0; u < n; ++u) {
                    if (std::fabs(dr[o][u] - drT[o][u]) < 0.02f) drT[o][u] = rnd() * p.drift;
                    dr[o][u] += (drT[o][u] - dr[o][u]) * 0.002f;
                }
            const double key = std::log2(std::max(20.0, freq) / 261.6255653);   // octaves depuis le do central
            const double oct = key * double(p.keyTrack) + double(p.envAmt) * double(fe) * (1.0 - double(p.velFilt) + double(p.velFilt) * double(vel)) +
                               double(p.lfoFilt) * std::sin(6.283185307179586 * lfoPh) + 0.6 * (double(vel) - 0.7);
            const double fc = std::clamp(double(p.cutoff) * std::exp2(oct), 25.0, double(rate) * 0.42);
            g = float(std::tan(3.141592653589793 * fc * inv));
            k = 2.f - 1.96f * std::clamp(p.reso, 0.f, 1.f);
        }
        float L = 0, R = 0;
        for (int o = 0; o < 2; ++o) {
            const float lvl = o == 0 ? 1.f : p.mix2;
            if (lvl <= 0.f) continue;
            const Wave w = o == 0 ? p.w1 : p.w2;
            const double base = o == 0 ? f0 : f0 * std::exp2((double(p.semi2) + double(p.fine2) / 100.0) / 12.0);
            for (int u = 0; u < n; ++u) {
                const double spread = n == 1 ? 0.0 : (double(u) / double(n - 1) - 0.5) * double(p.detune);
                const double fr = base * std::exp2((spread + double(dr[o][u])) / 1200.0);
                const float s = osc(w, ph[o][u], fr * inv, pw) * lvl;
                const float pr = 0.5f + 0.5f * pan[u];
                L += s * (1.f - pr) * 2.f;
                R += s * pr * 2.f;
            }
        }
        const float norm = 0.5f / std::sqrt(float(n));
        L *= norm;
        R *= norm;
        if (p.sub > 0) {
            subPh += f0 * 0.5 * inv;
            if (subPh >= 1) subPh -= 1;
            const float sb = (subPh < 0.5 ? 1.f : -1.f) * p.sub * 0.5f;
            L += sb;
            R += sb;
        }
        if (p.noise > 0) {
            const float nz = rnd() * p.noise;
            L += nz;
            R += nz;
        }
        if (p.drive > 0) {
            const float d = 1.f + 3.f * p.drive;
            L = std::tanh(L * d) / d * (1.f + p.drive);
            R = std::tanh(R * d) / d * (1.f + p.drive);
        }
        float yl = fl[0].tick(L, g, k), yr = fl[1].tick(R, g, k);
        if (p.pole4) { yl = fl2[0].tick(yl, g, 1.4f), yr = fl2[1].tick(yr, g, 1.4f); }
        const float gn = ae * p.gain * (0.45f + 0.55f * vel);
        outL = yl * gn;
        outR = yr * gn;
        return !done();
    }
};

}  // namespace analog

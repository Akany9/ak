// Automation de piste : courbes de keyframes (Bézier cubiques, linéaires ou en paliers) sur le volume,
// le panoramique, l'égaliseur 3 bandes et chaque réglage des pédales / de l'ampli (modulation,
// réverbération, délai…). Valeurs normalisées 0–1 ; positions en noires (temps absolu du projet).
// Format JSON : track.extra["auto"] = [{ "target": "vol", "on": true,
//     "keys": [{ "b": 0, "v": 0.7, "mode": "bezier", "ix": -1, "iy": 0, "ox": 1, "oy": 0 }, …] }, …]
// Les poignées (ix,iy) / (ox,oy) sont des décalages (en noires, en valeur) relatifs à la clé.
// Égaliseur : track.extra["eq"] = { "on": true, "low": dB, "mid": dB, "high": dB, "freq": Hz }.
// Évaluation sans allocation (utilisable dans le fil audio).
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "../../third_party/json.hpp"

namespace sq::autom {

enum class Mode : unsigned char { Bezier, Linear, Hold };

struct Key {
    double b = 0;          // position (noires)
    float v = 0.5f;        // valeur normalisée 0–1
    Mode mode = Mode::Bezier;   // interpolation vers la clé suivante
    float ix = 0, iy = 0;  // poignée entrante (ix ≤ 0)
    float ox = 0, oy = 0;  // poignée sortante (ox ≥ 0)
};

struct Lane {
    std::string target;    // "vol", "pan", "eq.low", "eq.mid", "eq.high", "eq.freq", "fx.<i>.<k>", "amp.<k>" (k = 8 : intensité)
    bool on = true;
    std::vector<Key> keys; // triées par position
    void sort() { std::stable_sort(keys.begin(), keys.end(), [](const Key& a, const Key& b) { return a.b < b.b; }); }
};

// Poignées par défaut : tangente plate, au tiers de l'intervalle voisin.
inline void smoothHandles(Lane& l, size_t i) {
    if (i >= l.keys.size()) return;
    Key& k = l.keys[i];
    double prev = i > 0 ? k.b - l.keys[i - 1].b : 1.0, next = i + 1 < l.keys.size() ? l.keys[i + 1].b - k.b : 1.0;
    k.ix = -float(std::max(0.0, prev) / 3);
    k.ox = float(std::max(0.0, next) / 3);
    k.iy = k.oy = 0;
}

// Segment de Bézier cubique P0..P3 : trouve t tel que x(t)=x (x monotone garanti par le bornage des
// poignées), puis renvoie y(t). Newton sécurisé par dichotomie.
inline float bezierY(double x0, double y0, double x1, double y1, double x2, double y2, double x3, double y3, double x) {
    auto bx = [&](double t) { double u = 1 - t; return u * u * u * x0 + 3 * u * u * t * x1 + 3 * u * t * t * x2 + t * t * t * x3; };
    auto dbx = [&](double t) { double u = 1 - t; return 3 * u * u * (x1 - x0) + 6 * u * t * (x2 - x1) + 3 * t * t * (x3 - x2); };
    double lo = 0, hi = 1, t = (x3 > x0) ? (x - x0) / (x3 - x0) : 0;
    t = std::clamp(t, 0.0, 1.0);
    for (int it = 0; it < 24; ++it) {
        double f = bx(t) - x;
        if (std::fabs(f) < 1e-9) break;
        if (f > 0) hi = t; else lo = t;
        double d = dbx(t);
        double tn = d > 1e-12 ? t - f / d : (lo + hi) / 2;
        t = (tn <= lo || tn >= hi) ? (lo + hi) / 2 : tn;
    }
    double u = 1 - t;
    return float(u * u * u * y0 + 3 * u * u * t * y1 + 3 * u * t * t * y2 + t * t * t * y3);
}

// Valeur de la courbe à la position b (avant la première clé : sa valeur ; après la dernière : idem).
inline float eval(const Lane& l, double b, float fallback) {
    const auto& K = l.keys;
    if (K.empty()) return fallback;
    if (b <= K.front().b) return K.front().v;
    if (b >= K.back().b) return K.back().v;
    auto it = std::upper_bound(K.begin(), K.end(), b, [](double x, const Key& k) { return x < k.b; });
    const Key& a = *(it - 1);
    const Key& c = *it;
    double span = c.b - a.b;
    if (span <= 1e-12) return c.v;
    float r;
    switch (a.mode) {
        case Mode::Hold: r = a.v; break;
        case Mode::Linear: r = float(a.v + (c.v - a.v) * (b - a.b) / span); break;
        default: {
            double ox = std::clamp<double>(a.ox, 0, span), ix = std::clamp<double>(c.ix, -span, 0);
            r = bezierY(a.b, a.v, a.b + ox, a.v + a.oy, c.b + ix, c.v + c.iy, c.b, c.v, b);
        }
    }
    return std::clamp(r, 0.f, 1.f);
}

// ---------------------------------------------------------------- cibles et unités
struct Range { float lo, hi; bool log; const char* unit; };
inline Range rangeOf(const std::string& target) {
    if (target == "vol") return {0, 1, false, "%"};
    if (target == "pan") return {-1, 1, false, ""};
    if (target == "eq.low" || target == "eq.mid" || target == "eq.high") return {-15, 15, false, "dB"};
    if (target == "eq.freq") return {200, 5000, true, "Hz"};
    return {0, 1, false, "%"};
}
inline float toReal(const std::string& target, float n) {
    Range r = rangeOf(target);
    n = std::clamp(n, 0.f, 1.f);
    return r.log ? r.lo * std::pow(r.hi / r.lo, n) : r.lo + (r.hi - r.lo) * n;
}
inline float toNorm(const std::string& target, float x) {
    Range r = rangeOf(target);
    float n = r.log ? std::log(std::max(x, r.lo) / r.lo) / std::log(r.hi / r.lo) : (x - r.lo) / (r.hi - r.lo);
    return std::clamp(n, 0.f, 1.f);
}

// Cible décodée pour le fil audio (sans chaîne de caractères).
struct Target { enum Kind : unsigned char { Vol, Pan, EqLow, EqMid, EqHigh, EqFreq, Fx, Amp, None } kind = None; int unit = 0, knob = 0; };
inline Target parseTarget(const std::string& s) {
    Target t;
    if (s == "vol") t.kind = Target::Vol;
    else if (s == "pan") t.kind = Target::Pan;
    else if (s == "eq.low") t.kind = Target::EqLow;
    else if (s == "eq.mid") t.kind = Target::EqMid;
    else if (s == "eq.high") t.kind = Target::EqHigh;
    else if (s == "eq.freq") t.kind = Target::EqFreq;
    else if (s.rfind("fx.", 0) == 0) {
        int u = -1, k = -1;
        if (std::sscanf(s.c_str() + 3, "%d.%d", &u, &k) == 2 && u >= 0 && k >= 0 && k < 9) { t.kind = Target::Fx; t.unit = u; t.knob = k; }
    } else if (s.rfind("amp.", 0) == 0) {
        int k = -1;
        if (std::sscanf(s.c_str() + 4, "%d", &k) == 1 && k >= 0 && k < 9) { t.kind = Target::Amp; t.knob = k; }
    }
    return t;
}

// ---------------------------------------------------------------- JSON
inline const char* modeName(Mode m) { return m == Mode::Linear ? "linear" : m == Mode::Hold ? "hold" : "bezier"; }
inline Mode modeFrom(const std::string& s) { return s == "linear" ? Mode::Linear : s == "hold" ? Mode::Hold : Mode::Bezier; }

inline nlohmann::json toJson(const std::vector<Lane>& lanes) {
    nlohmann::json a = nlohmann::json::array();
    for (auto& l : lanes) {
        nlohmann::json ks = nlohmann::json::array();
        for (auto& k : l.keys)
            ks.push_back({{"b", k.b}, {"v", k.v}, {"mode", modeName(k.mode)}, {"ix", k.ix}, {"iy", k.iy}, {"ox", k.ox}, {"oy", k.oy}});
        a.push_back({{"target", l.target}, {"on", l.on}, {"keys", ks}});
    }
    return a;
}
inline std::vector<Lane> fromJson(const nlohmann::json& j) {
    std::vector<Lane> out;
    if (!j.is_array()) return out;
    for (auto& e : j) {
        if (!e.is_object()) continue;
        Lane l;
        l.target = e.value("target", std::string());
        if (l.target.empty()) continue;
        l.on = e.value("on", true);
        if (e.contains("keys") && e["keys"].is_array())
            for (auto& k : e["keys"]) {
                if (!k.is_object()) continue;
                Key x;
                x.b = std::max(0.0, k.value("b", 0.0));
                x.v = std::clamp(k.value("v", 0.5f), 0.f, 1.f);
                x.mode = modeFrom(k.value("mode", std::string("bezier")));
                x.ix = std::min(0.f, k.value("ix", 0.f));
                x.iy = k.value("iy", 0.f);
                x.ox = std::max(0.f, k.value("ox", 0.f));
                x.oy = k.value("oy", 0.f);
                l.keys.push_back(x);
            }
        l.sort();
        out.push_back(std::move(l));
    }
    return out;
}

// ---------------------------------------------------------------- égaliseur 3 bandes (RBJ)
struct EqParams { bool on = false; float low = 0, mid = 0, high = 0, freq = 1000; };
inline EqParams eqFromJson(const nlohmann::json& j) {
    EqParams e;
    if (!j.is_object()) return e;
    e.on = j.value("on", false);
    e.low = std::clamp(j.value("low", 0.f), -15.f, 15.f);
    e.mid = std::clamp(j.value("mid", 0.f), -15.f, 15.f);
    e.high = std::clamp(j.value("high", 0.f), -15.f, 15.f);
    e.freq = std::clamp(j.value("freq", 1000.f), 200.f, 5000.f);
    return e;
}

struct Biquad {
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    float z1[2] = {0, 0}, z2[2] = {0, 0};
    float run(float x, int c) {
        float y = b0 * x + z1[c];
        z1[c] = b1 * x - a1 * y + z2[c];
        z2[c] = b2 * x - a2 * y;
        return y;
    }
    // type 0 : plateau grave, 1 : cloche, 2 : plateau aigu
    void set(int type, double f, double dB, double q, double rate) {
        constexpr double kPi = 3.14159265358979323846;
        double A = std::pow(10.0, dB / 40), w = 2 * kPi * std::min(f, rate * 0.45) / rate, cw = std::cos(w), sw = std::sin(w);
        double al = sw / (2 * q), B0, B1, B2, A0, A1, A2;
        if (type == 1) {
            B0 = 1 + al * A; B1 = -2 * cw; B2 = 1 - al * A; A0 = 1 + al / A; A1 = -2 * cw; A2 = 1 - al / A;
        } else {
            double sA = 2 * std::sqrt(A) * al;
            if (type == 0) {
                B0 = A * ((A + 1) - (A - 1) * cw + sA); B1 = 2 * A * ((A - 1) - (A + 1) * cw); B2 = A * ((A + 1) - (A - 1) * cw - sA);
                A0 = (A + 1) + (A - 1) * cw + sA; A1 = -2 * ((A - 1) + (A + 1) * cw); A2 = (A + 1) + (A - 1) * cw - sA;
            } else {
                B0 = A * ((A + 1) + (A - 1) * cw + sA); B1 = -2 * A * ((A - 1) + (A + 1) * cw); B2 = A * ((A + 1) + (A - 1) * cw - sA);
                A0 = (A + 1) - (A - 1) * cw + sA; A1 = 2 * ((A - 1) - (A + 1) * cw); A2 = (A + 1) - (A - 1) * cw - sA;
            }
        }
        b0 = float(B0 / A0); b1 = float(B1 / A0); b2 = float(B2 / A0); a1 = float(A1 / A0); a2 = float(A2 / A0);
    }
};

struct Eq3 {
    Biquad band[3];
    float cur[4] = {1e9f, 1e9f, 1e9f, 1e9f};
    void reset() { for (auto& b : band) { b.z1[0] = b.z1[1] = b.z2[0] = b.z2[1] = 0; } }
    void configure(float low, float mid, float high, float freq, double rate) {
        if (low == cur[0] && mid == cur[1] && high == cur[2] && freq == cur[3]) return;
        band[0].set(0, 120, low, 0.707, rate);
        band[1].set(1, freq, mid, 0.9, rate);
        band[2].set(2, 6000, high, 0.707, rate);
        cur[0] = low; cur[1] = mid; cur[2] = high; cur[3] = freq;
    }
    void process(float* lr, uint32_t n) {
        for (uint32_t i = 0; i < n; ++i)
            for (int c = 0; c < 2; ++c) {
                float x = lr[2 * i + c];
                for (auto& b : band) x = b.run(x, c);
                lr[2 * i + c] = x;
            }
    }
    // Réponse en amplitude (dB) à la fréquence f (pour l'affichage de la courbe).
    double responseDb(double f, double rate) const {
        constexpr double kPi = 3.14159265358979323846;
        double w = 2 * kPi * f / rate, db = 0;
        for (auto& b : band) {
            double cr = std::cos(w), ci = -std::sin(w), c2r = std::cos(2 * w), c2i = -std::sin(2 * w);
            double nr = b.b0 + b.b1 * cr + b.b2 * c2r, ni = b.b1 * ci + b.b2 * c2i;
            double dr = 1 + b.a1 * cr + b.a2 * c2r, di = b.a1 * ci + b.a2 * c2i;
            db += 10 * std::log10((nr * nr + ni * ni) / std::max(1e-30, dr * dr + di * di));
        }
        return db;
    }
};

}  // namespace sq::autom

// Tranche de console de la 1.6 (Strip.apply) et réglages d'instrument (track.p), en C++ sans allocation :
//   coupe-bas → brillance → saturation → trémolo / rotor → filtre (Smart Controls, Transform Pad) → compresseur
// + bus d'envoi partagés : réverbération, écho, ambiance (sendR / sendD / sendA de la 1.6).
// Correspondances reprises de la 1.6 : filtre 200·100^cut Hz, coupe-bas 20·25^x Hz,
// compresseur seuil −34·c dB, ratio 1 + 9·c, gain de compensation 1 + 0,9·c.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace sq::strip {

constexpr float kPi = 3.14159265358979f;

struct Params {
    // instrument (track.p) — < 0 : réglage absent
    float bright = -1, brightDef = 0.5f;
    float trem = 0, rot = 0, drive = 0, res = 0;
    // mixage (track.fx)
    float cut = 1;        // 1 : filtre ouvert
    float lowcut = 0;
    float comp = 0;
    float rev = 0, del = 0, amb = 0;
    bool active() const {
        return (bright >= 0 && std::fabs(bright - brightDef) > 0.01f) || trem > 0.001f || rot > 0.001f || drive > 0.001f ||
               cut < 0.99f || lowcut > 0.001f || comp > 0.001f;
    }
    bool sends() const { return rev > 0.001f || del > 0.001f || amb > 0.001f; }
    // Réglage n° k dans l'ordre des cibles d'automation (autom::kStripIds) :
    // bright, trem, rot, drive, res, cut, lowcut, comp, rev, del, amb.
    static constexpr float Params::* kFields[11] = {&Params::bright, &Params::trem, &Params::rot, &Params::drive, &Params::res, &Params::cut,
                                                    &Params::lowcut, &Params::comp, &Params::rev, &Params::del, &Params::amb};
    float* field(int k) { return k >= 0 && k < 11 ? &(this->*kFields[k]) : nullptr; }
    // Valeur au repos d'un réglage (avant l'automation) ; la brillance absente vaut son défaut.
    float value(int k) const {
        if (k < 0 || k >= 11) return 0;
        if (k == 0 && bright < 0) return brightDef;
        return this->*kFields[k];
    }
};

struct Biquad {
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    float z1[2] = {0, 0}, z2[2] = {0, 0};
    float run(float x, int c) {
        float y = b0 * x + z1[c];
        z1[c] = b1 * x - a1 * y + z2[c];
        z2[c] = b2 * x - a2 * y;
        return y;
    }
    void set(float nb0, float nb1, float nb2, float a0, float na1, float na2) {
        b0 = nb0 / a0; b1 = nb1 / a0; b2 = nb2 / a0; a1 = na1 / a0; a2 = na2 / a0;
    }
    void lowpass(float f, float q, float rate) {
        float w = 2 * kPi * std::clamp(f, 20.f, rate * 0.45f) / rate, al = std::sin(w) / (2 * q), c = std::cos(w);
        set((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + al, -2 * c, 1 - al);
    }
    void highpass(float f, float q, float rate) {
        float w = 2 * kPi * std::clamp(f, 10.f, rate * 0.45f) / rate, al = std::sin(w) / (2 * q), c = std::cos(w);
        set((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al);
    }
    void highShelf(float f, float db, float rate) {
        float A = std::pow(10.f, db / 40), w = 2 * kPi * f / rate, c = std::cos(w), s = std::sin(w);
        float al = s / 2 * std::sqrt(2.f), sa = 2 * std::sqrt(A) * al;
        set(A * ((A + 1) + (A - 1) * c + sa), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - sa),
            (A + 1) - (A - 1) * c + sa, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - sa);
    }
};

// Traitement d'une piste (état propre à la piste ; aucune allocation)
class Strip {
public:
    void process(const Params& p, float* lr, uint32_t n, float rate) {
        // coefficients recalculés à chaque bloc (quelques µs) : suit l'automation et les boutons sans saut
        const bool hp = p.lowcut > 0.001f, br = p.bright >= 0 && std::fabs(p.bright - p.brightDef) > 0.01f, lp = p.cut < 0.99f;
        if (hp) hpf_.highpass(20 * std::pow(25.f, p.lowcut), 0.707f, rate);
        if (br) shelf_.highShelf(3200, (p.bright - p.brightDef) * 22, rate);
        if (lp) lpf_.lowpass(200 * std::pow(100.f, p.cut), 0.707f + p.res * 8, rate);
        const float drv = 1 + p.drive * 12, dnorm = p.drive > 0.001f ? 1 / std::tanh(drv) : 1;
        const float thr = std::pow(10.f, -p.comp * 34 / 20), ratio = 1 + p.comp * 9, makeup = 1 + p.comp * 0.9f;
        const float atk = std::exp(-1 / (0.003f * rate)), relc = std::exp(-1 / (0.25f * rate));
        const float tremInc = 5.5f / rate, rotInc = 6.2f / rate;
        for (uint32_t i = 0; i < n; ++i) {
            float l = lr[2 * i], r = lr[2 * i + 1];
            if (hp) { l = hpf_.run(l, 0); r = hpf_.run(r, 1); }
            if (br) { l = shelf_.run(l, 0); r = shelf_.run(r, 1); }
            if (p.drive > 0.001f) { l = std::tanh(l * drv) * dnorm * 0.9f; r = std::tanh(r * drv) * dnorm * 0.9f; }
            if (p.trem > 0.001f) {
                tph_ += tremInc; if (tph_ >= 1) tph_ -= 1;
                float g = 1 - p.trem * 0.6f * (0.5f + 0.5f * std::sin(2 * kPi * tph_));
                l *= g; r *= g;
            }
            if (p.rot > 0.001f) {   // haut-parleur tournant : amplitude et panoramique en quadrature
                rph_ += rotInc; if (rph_ >= 1) rph_ -= 1;
                float sn = std::sin(2 * kPi * rph_), cs = std::cos(2 * kPi * rph_);
                float d = p.rot * 0.45f;
                float m = (l + r) * 0.5f;
                l = l * (1 - d) + m * d * (1 + sn) * (1 - 0.3f * cs);
                r = r * (1 - d) + m * d * (1 - sn) * (1 - 0.3f * cs);
            }
            if (lp) { l = lpf_.run(l, 0); r = lpf_.run(r, 1); }
            if (p.comp > 0.001f) {
                float x = std::max(std::fabs(l), std::fabs(r));
                env_ = x > env_ ? atk * env_ + (1 - atk) * x : relc * env_ + (1 - relc) * x;
                float g = 1;
                if (env_ > thr) g = std::pow(env_ / thr, 1 / ratio - 1);
                l *= g * makeup; r *= g * makeup;
            }
            lr[2 * i] = l;
            lr[2 * i + 1] = r;
        }
    }
    void reset() { *this = Strip(); }
private:
    Biquad hpf_, shelf_, lpf_;
    float tph_ = 0, rph_ = 0, env_ = 0;
};

// Réverbération (Freeverb simplifié : 4 filtres en peigne + 2 passe-tout par canal), tampons fixes.
template <int Scale>
class Reverb {
public:
    void process(const float* in, float* out, uint32_t n, float room = 0.84f, float damp = 0.3f) {
        for (uint32_t i = 0; i < n; ++i) {
            float x = (in[2 * i] + in[2 * i + 1]) * 0.12f;
            for (int c = 0; c < 2; ++c) {
                float acc = 0;
                for (int k = 0; k < 4; ++k) {
                    Comb& cb = comb_[c][k];
                    float y = cb.buf[cb.i];
                    cb.f = y * (1 - damp) + cb.f * damp;
                    cb.buf[cb.i] = x + cb.f * room;
                    if (++cb.i >= cb.len) cb.i = 0;
                    acc += y;
                }
                for (int k = 0; k < 2; ++k) {
                    All& ap = all_[c][k];
                    float b = ap.buf[ap.i];
                    float y = -acc + b;
                    ap.buf[ap.i] = acc + b * 0.5f;
                    if (++ap.i >= ap.len) ap.i = 0;
                    acc = y;
                }
                out[2 * i + c] += acc;
            }
        }
    }
    Reverb() {
        static const int cl[4] = {1116, 1188, 1277, 1356}, al[2] = {556, 441};
        for (int c = 0; c < 2; ++c) {
            for (int k = 0; k < 4; ++k) comb_[c][k].len = std::min(kComb, (cl[k] + c * 23) * Scale / 4);
            for (int k = 0; k < 2; ++k) all_[c][k].len = std::min(kAll, (al[k] + c * 23) * Scale / 4);
        }
    }
private:
    static constexpr int kComb = 1400 * Scale / 4 + 32, kAll = 600 * Scale / 4 + 32;
    struct Comb { std::array<float, kComb> buf{}; int len = 1, i = 0; float f = 0; };
    struct All { std::array<float, kAll> buf{}; int len = 1, i = 0; };
    Comb comb_[2][4];
    All all_[2][2];
};

// Écho stéréo (croche pointée), tampon fixe de 2 s
class Echo {
public:
    void process(const float* in, float* out, uint32_t n, float seconds, float rate) {
        int d = std::clamp(int(seconds * rate), 1, kLen - 1);
        for (uint32_t i = 0; i < n; ++i) {
            int rd = w_ - d; if (rd < 0) rd += kLen;
            float yl = bl_[size_t(rd)], yr = br_[size_t(rd)];
            fl_ += 0.35f * (yl - fl_);   // répétitions plus sombres
            fr_ += 0.35f * (yr - fr_);
            bl_[size_t(w_)] = in[2 * i] + fr_ * 0.38f;    // ping-pong
            br_[size_t(w_)] = in[2 * i + 1] + fl_ * 0.38f;
            if (++w_ >= kLen) w_ = 0;
            out[2 * i] += yl;
            out[2 * i + 1] += yr;
        }
    }
private:
    static constexpr int kLen = 88200;
    std::array<float, kLen> bl_{}, br_{};
    int w_ = 0;
    float fl_ = 0, fr_ = 0;
};

}  // namespace sq::strip

// Effets audio (voir fx.hpp). Traitement stéréo entrelacé, en place, sans allocation dans le fil audio
// (les tampons des délais sont alloués à la configuration).
#include "fx.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace sq::fx {

static constexpr double kPi = 3.14159265358979323846;

const std::vector<Def>& pedalDefs() {
    static const std::vector<Def> v = {
        {"drive", "Chaleur", "Overdrive", 0xef5a4f, 0x8f1f1f, {{"drive", "Drive", 0.5f}, {"tone", "Ton", 0.5f}, {"level", "Niveau", 0.55f}}},
        {"fuzz", "Fourrure", "Fuzz", 0xf4c542, 0x9a6b00, {{"fuzz", "Fuzz", 0.6f}, {"tone", "Ton", 0.5f}, {"level", "Niveau", 0.5f}}},
        {"wah", "Wah-Wah", "Pédale", 0x3b4a6b, 0x141a2a, {{"pedal", "Pédale", 0.5f}, {"auto", "Auto", 0.f}, {"q", "Résonance", 0.5f}}},
        {"delay", "Écho Tape", "Delay", 0x4aa3a0, 0x1d5654, {{"time", "Temps", 0.35f}, {"fb", "Répétitions", 0.4f}, {"mix", "Mélange", 0.35f}, {"tone", "Ton", 0.5f}}},
        {"chorus", "Ondine", "Chorus", 0x6fa8ff, 0x22508f, {{"rate", "Vitesse", 0.35f}, {"depth", "Profondeur", 0.5f}, {"mix", "Mélange", 0.5f}}},
        {"phaser", "Spirale", "Phaser", 0xb27cff, 0x4f2a8f, {{"rate", "Vitesse", 0.3f}, {"depth", "Profondeur", 0.6f}, {"mix", "Mélange", 0.5f}}},
        {"trem", "Vibrato Tube", "Trémolo", 0x7bd88f, 0x2b6b3b, {{"rate", "Vitesse", 0.45f}, {"depth", "Profondeur", 0.5f}}},
        {"reverb", "Cathédrale", "Réverbération", 0xd8d8e0, 0x6d6d78, {{"size", "Taille", 0.55f}, {"mix", "Mélange", 0.35f}, {"tone", "Ton", 0.5f}}},
        {"octave", "Octaviste", "Octave haute", 0xff9f5a, 0x9a4a12, {{"mix", "Mélange", 0.5f}, {"tone", "Ton", 0.5f}, {"level", "Niveau", 0.6f}}},
        {"comp", "Presse", "Compresseur", 0x5ac8fa, 0x1a5f80, {{"amount", "Compression", 0.5f}, {"level", "Niveau", 0.55f}}},
    };
    return v;
}
const std::vector<Def>& ampDefs() {
    static const std::vector<Knob> k = {{"gain", "Gain", 0.45f}, {"tone", "Ton", 0.5f}, {"dist", "Distorsion", 0.f}, {"echo", "Écho", 0.f}, {"echot", "Temps écho", 0.4f}, {"rev", "Réverb.", 0.2f}};
    static const std::vector<Def> v = {
        {"clean", "Combo Clair", "Clean Combo", 0x2d6da8, 0x0c2c4d, k},
        {"british", "Combo Britannique", "British Combo", 0x1f5a96, 0x082a4d, k},
        {"stack", "Mur de Son", "Hi-Gain Stack", 0x2a2a2e, 0x0c0c0e, k},
        {"bass", "Ampli Basse", "Bass Amp", 0x3a3a40, 0x15151a, k},
    };
    return v;
}
const Def* pedalDef(const std::string& id) {
    for (auto& d : pedalDefs())
        if (id == d.id) return &d;
    return nullptr;
}
const Def* ampDef(const std::string& id) {
    for (auto& d : ampDefs())
        if (id == d.id) return &d;
    return nullptr;
}

static Unit unitFrom(const json& j, const Def* d) {
    Unit u;
    u.type = d ? d->id : "";
    u.on = j.value("on", true);
    json p = j.value("p", json::object());
    if (d)
        for (size_t i = 0; i < d->knobs.size() && i < 8; ++i) {
            float v = d->knobs[i].def;
            if (p.contains(d->knobs[i].id) && p[d->knobs[i].id].is_number()) v = p[d->knobs[i].id].get<float>();
            u.p[i] = std::clamp(v, 0.f, 1.f);
        }
    if (j.contains("intensity") && j["intensity"].is_number()) u.p[kIntensity] = std::clamp(j["intensity"].get<float>(), 0.f, 1.f);
    return u;
}

ChainDesc fromJson(const json& f) {
    ChainDesc c;
    if (!f.is_object()) return c;
    if (f.contains("pedals") && f["pedals"].is_array())
        for (auto& p : f["pedals"]) {
            if (!p.is_object()) continue;
            const Def* d = pedalDef(p.value("type", ""));
            if (d) c.pedals.push_back(unitFrom(p, d));
        }
    if (f.contains("amp") && f["amp"].is_object()) {
        const Def* d = ampDef(f["amp"].value("type", "british"));
        if (!d) d = ampDef("british");
        c.amp = unitFrom(f["amp"], d);
        c.ampOn = f["amp"].value("on", false);
    }
    return c;
}

bool ChainDesc::active() const {
    if (ampOn) return true;
    for (auto& p : pedals)
        if (p.on) return true;
    return false;
}

uint64_t ChainDesc::hash() const {
    uint64_t h = 1469598103934665603ull;
    auto mix = [&](uint64_t x) { h ^= x; h *= 1099511628211ull; };
    for (auto& p : pedals) {
        for (char c : p.type) mix(uint64_t(c));
        mix(p.on);
        for (float v : p.p) mix(uint64_t(v * 10000));
    }
    mix(ampOn);
    for (char c : amp.type) mix(uint64_t(c));
    for (float v : amp.p) mix(uint64_t(v * 10000));
    return h;
}

// ======================================================================== briques DSP
namespace {

struct OnePole {
    float z = 0;
    float lp(float x, float a) { z += a * (x - z); return z; }
};
float coefLP(double hz, double rate) { return float(1 - std::exp(-2 * kPi * hz / rate)); }

struct Delay {
    std::vector<float> b;
    size_t w = 0;
    void init(size_t n) { b.assign(n, 0.f); w = 0; }
    void push(float x) { if (!b.empty()) { b[w] = x; w = (w + 1) % b.size(); } }
    float read(double d) const {  // d échantillons en arrière (interpolé)
        if (b.empty()) return 0;
        double r = double(w) - d;
        while (r < 0) r += double(b.size());
        size_t i0 = size_t(r) % b.size(), i1 = (i0 + 1) % b.size();
        double f = r - std::floor(r);
        return float(b[i0] * (1 - f) + b[i1] * f);
    }
};

struct Svf {  // filtre d'état variable (passe-bande)
    float ic1 = 0, ic2 = 0;
    float bp(float x, double fc, double q, double rate) {
        double g = std::tan(kPi * std::min(fc, rate * 0.45) / rate), k = 1 / q;
        double a1 = 1 / (1 + g * (g + k)), a2 = g * a1, a3 = g * a2;
        double v3 = x - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = float(2 * v1 - ic1);
        ic2 = float(2 * v2 - ic2);
        return float(v1);
    }
};

struct Reverb {  // Freeverb simplifié : 4 filtres en peigne + 2 passe-tout par canal
    struct Comb { std::vector<float> b; size_t i = 0; float st = 0; float run(float x, float fb, float damp) {
        float y = b[i]; st = y * (1 - damp) + st * damp; b[i] = x + st * fb; i = (i + 1) % b.size(); return y; } };
    struct All { std::vector<float> b; size_t i = 0; float run(float x) {
        float y = b[i]; b[i] = x + y * 0.5f; i = (i + 1) % b.size(); return y - x; } };
    Comb c[2][4];
    All a[2][2];
    void init(double rate) {
        static const int cl[4] = {1116, 1188, 1277, 1356}, al[2] = {556, 441};
        double k = rate / 44100.0;
        for (int ch = 0; ch < 2; ++ch) {
            for (int i = 0; i < 4; ++i) c[ch][i].b.assign(size_t((cl[i] + ch * 23) * k), 0.f);
            for (int i = 0; i < 2; ++i) a[ch][i].b.assign(size_t((al[i] + ch * 23) * k), 0.f);
        }
    }
    void run(float inL, float inR, float size, float damp, float* oL, float* oR) {
        float fb = 0.7f + size * 0.26f;
        float in[2] = {inL * 0.3f, inR * 0.3f}, o[2] = {0, 0};
        for (int ch = 0; ch < 2; ++ch) {
            for (int i = 0; i < 4; ++i) o[ch] += c[ch][i].run(in[ch], fb, damp);
            for (int i = 0; i < 2; ++i) o[ch] = a[ch][i].run(o[ch]);
        }
        *oL = o[0];
        *oR = o[1];
    }
};

struct State {
    std::string type;
    OnePole lp[2], hp[2], lp2[2];
    Delay d[2];
    Svf svf[2];
    Reverb rv;
    double ph = 0;
    float env = 0;
    float ap[2][4] = {};
    std::array<float, kParams> cur{};   // réglages réellement appliqués à la fin du bloc précédent (rampes)
    bool curOk = false;
};

}  // namespace

struct Chain::Impl {
    ChainDesc desc;
    std::vector<State> st;   // pédales puis ampli
    double rate = 44100;
    bool ready = false;
    void prepare(State& s, const std::string& type) {
        s = State{};
        s.type = type;
        if (type == "delay") for (auto& d : s.d) d.init(size_t(rate * 1.2));
        if (type == "chorus" || type == "amp") for (auto& d : s.d) d.init(size_t(rate * 1.2));
        if (type == "reverb" || type == "amp") s.rv.init(rate);
    }
};

Chain::Chain() : m_(new Impl) {}
Chain::~Chain() = default;

void Chain::configure(const ChainDesc& d) {
    std::vector<std::string> types;
    for (auto& p : d.pedals) types.push_back(p.type);
    types.push_back("amp");
    bool same = m_->ready && m_->st.size() == types.size();
    for (size_t i = 0; same && i < types.size(); ++i) same = m_->st[i].type == types[i];
    if (!same) {
        m_->st.assign(types.size(), State{});
        for (size_t i = 0; i < types.size(); ++i) m_->prepare(m_->st[i], types[i]);
        m_->ready = true;
    }
    m_->desc = d;
}

void Chain::reset() { m_->ready = false; }

void Chain::setParam(int unit, int knob, float v) {
    if (knob < 0 || knob >= kParams) return;
    v = std::clamp(v, 0.f, 1.f);
    if (unit < 0) m_->desc.amp.p[size_t(knob)] = v;
    else if (size_t(unit) < m_->desc.pedals.size()) m_->desc.pedals[size_t(unit)].p[size_t(knob)] = v;
}

void Chain::restore(const ChainDesc& d) {
    ChainDesc& D = m_->desc;
    if (D.pedals.size() != d.pedals.size()) return;
    for (size_t i = 0; i < d.pedals.size(); ++i) D.pedals[i].p = d.pedals[i].p;
    D.amp.p = d.amp.p;
}

void Chain::process(float* lr, uint32_t n, double rate) {
    if (std::fabs(rate - m_->rate) > 1) { m_->rate = rate; m_->ready = false; configure(m_->desc); }
    const ChainDesc& D = m_->desc;
    for (size_t u = 0; u < D.pedals.size() + 1 && u < m_->st.size(); ++u) {
        bool isAmp = u == D.pedals.size();
        const Unit& U = isAmp ? D.amp : D.pedals[u];
        State& S = m_->st[u];
        if (isAmp ? !D.ampOn : !U.on) { S.curOk = false; continue; }
        // rampe linéaire de chaque réglage, des valeurs du bloc précédent vers les cibles actuelles
        std::array<float, kParams> p = S.curOk ? S.cur : U.p, dp{};
        bool ramp = false;
        for (int k = 0; k < kParams; ++k) {
            dp[size_t(k)] = n ? (U.p[size_t(k)] - p[size_t(k)]) / float(n) : 0.f;
            ramp |= dp[size_t(k)] != 0.f;
        }
        S.cur = U.p;
        S.curOk = true;
        const std::string& t = isAmp ? std::string("amp") : U.type;
        for (uint32_t i = 0; i < n; ++i) {
            float* x = lr + 2 * i;
            const float dry0 = x[0], dry1 = x[1];
            if (t == "drive" || t == "fuzz") {
                bool fz = t == "fuzz";
                float g = fz ? 5 + p[0] * 80 : 1 + p[0] * 28;
                float a = coefLP(700 + p[1] * 7000, rate);
                for (int c = 0; c < 2; ++c) {
                    float y = fz ? std::clamp(g * x[c] + 0.08f, -1.f, 1.f) * 0.7f : std::tanh(g * x[c]) / std::tanh(std::max(1.f, g * 0.6f));
                    x[c] = S.lp[c].lp(y, a) * (0.2f + p[2] * 1.4f);
                }
            } else if (t == "wah") {
                double pos = p[1] > 0.01f ? 0.5 + 0.5 * std::sin(S.ph) : p[0];
                S.ph += 2 * kPi * (0.3 + p[1] * 4) / rate;
                double fc = 350 * std::pow(2200.0 / 350, pos);
                for (int c = 0; c < 2; ++c) x[c] = S.svf[c].bp(x[c], fc, 1 + p[2] * 8, rate) * 1.6f + x[c] * 0.15f;
            } else if (t == "delay") {
                double d = (0.06 + p[0] * 0.84) * rate;
                float a = coefLP(1500 + p[3] * 9000, rate);
                for (int c = 0; c < 2; ++c) {
                    float wet = S.d[c].read(d);
                    S.d[c].push(x[c] + S.lp[c].lp(wet, a) * p[1] * 0.85f);
                    x[c] = x[c] + wet * p[2];
                }
            } else if (t == "chorus") {
                S.ph += 2 * kPi * (0.1 + p[0] * 2.9) / rate;
                for (int c = 0; c < 2; ++c) {
                    double d = (0.007 + 0.005 * p[1] * (1 + std::sin(S.ph + c * kPi / 2))) * rate;
                    S.d[c].push(x[c]);
                    x[c] = x[c] * (1 - p[2] * 0.5f) + S.d[c].read(d) * p[2];
                }
            } else if (t == "phaser") {
                S.ph += 2 * kPi * (0.05 + p[0] * 1.5) / rate;
                double fc = 300 + 1700 * p[1] * (0.5 + 0.5 * std::sin(S.ph));
                float k = float((std::tan(kPi * fc / rate) - 1) / (std::tan(kPi * fc / rate) + 1));
                for (int c = 0; c < 2; ++c) {
                    float y = x[c];
                    for (int st = 0; st < 4; ++st) {
                        float o = k * y + S.ap[c][st];
                        S.ap[c][st] = y - k * o;
                        y = o;
                    }
                    x[c] = x[c] * (1 - p[2] * 0.5f) + y * p[2];
                }
            } else if (t == "trem") {
                S.ph += 2 * kPi * (1 + p[0] * 9) / rate;
                float g = 1 - p[1] * (0.5f + 0.5f * float(std::sin(S.ph)));
                x[0] *= g;
                x[1] *= g;
            } else if (t == "reverb") {
                float l, r;
                S.rv.run(x[0], x[1], p[0], 0.2f + (1 - p[2]) * 0.6f, &l, &r);
                x[0] = x[0] * (1 - p[1] * 0.4f) + l * p[1];
                x[1] = x[1] * (1 - p[1] * 0.4f) + r * p[1];
            } else if (t == "octave") {
                float a = coefLP(800 + p[1] * 6000, rate);
                for (int c = 0; c < 2; ++c) {
                    float r = std::fabs(x[c]) * 2;              // redressement double alternance = octave haute
                    float dc = S.hp[c].lp(r, coefLP(20, rate)); // composante continue retirée
                    float y = S.lp[c].lp(r - dc, a);
                    x[c] = (x[c] * (1 - p[0]) + y * p[0]) * (0.4f + p[2] * 1.2f);
                }
            } else if (t == "comp") {
                float lv = std::max(std::fabs(x[0]), std::fabs(x[1]));
                S.env += (lv > S.env ? 0.01f : 0.0003f) * (lv - S.env);
                float thr = 0.5f - p[0] * 0.42f, ratio = 2 + p[0] * 10;
                float g = S.env > thr ? (thr + (S.env - thr) / ratio) / std::max(1e-6f, S.env) : 1;
                g *= 0.6f + p[1] * 1.6f;
                x[0] *= g;
                x[1] *= g;
            } else if (t == "amp") {
                const std::string& at = D.amp.type;
                float hi = at == "stack" ? 3.f : at == "british" ? 1.6f : at == "bass" ? 1.1f : 0.8f;
                float g = (1 + p[0] * 8 * hi) * (1 + p[2] * 20 * hi);
                float cab = coefLP(at == "bass" ? 2500 : 4800, rate);
                float tone = coefLP(600 + p[1] * 6000, rate);
                for (int c = 0; c < 2; ++c) {
                    float y = std::tanh(g * x[c]) / std::max(0.6f, std::tanh(std::min(g, 3.f)));
                    float low = S.lp2[c].lp(y, tone);
                    y = low + (y - low) * (0.3f + p[1] * 1.1f);
                    y = S.lp[c].lp(y, cab);
                    y -= S.hp[c].lp(y, coefLP(at == "bass" ? 35 : 80, rate));
                    double d = (0.08 + p[4] * 0.6) * rate;
                    float e = S.d[c].read(d);
                    S.d[c].push(y + e * 0.35f);
                    x[c] = (y + e * p[3]) * 0.55f;
                }
                if (p[5] > 0.01f) {
                    float l, r;
                    S.rv.run(x[0], x[1], 0.55f, 0.4f, &l, &r);
                    x[0] += l * p[5];
                    x[1] += r * p[5];
                }
            }
            // intensité : dosage entre le son entrant et le son traité
            const float w = p[size_t(kIntensity)];
            if (w < 1.f) {
                x[0] = dry0 + (x[0] - dry0) * w;
                x[1] = dry1 + (x[1] - dry1) * w;
            }
            if (ramp)
                for (int k = 0; k < kParams; ++k) p[size_t(k)] += dp[size_t(k)];
        }
    }
}

}  // namespace sq::fx

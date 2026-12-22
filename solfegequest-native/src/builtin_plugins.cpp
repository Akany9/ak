// Instruments et effets intégrés (voir builtin_plugins.hpp).
#include "builtin_plugins.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "../third_party/json.hpp"

namespace sq::plug::builtin {

namespace {

constexpr double kPi = 3.14159265358979323846;

// unités d'affichage
enum Unit : int { U_Num, U_Pct, U_Hz, U_Sec, U_Ms, U_dB, U_Semi, U_Cent, U_Lab, U_Ratio, U_Oct, U_Pan, U_Int };

struct PDef {
    const char* key;
    const char* name;
    const char* module;
    double min, max, def;
    int steps;
    int skew;
    int unit;
    std::vector<const char*> labels;
};

PDef P(const char* k, const char* n, const char* m, double lo, double hi, double d, int unit = U_Num, int skew = 0) {
    return {k, n, m, lo, hi, d, 0, skew, unit, {}};
}
PDef L(const char* k, const char* n, const char* m, std::vector<const char*> labels, int d) {
    return {k, n, m, 0, double(labels.size() - 1), double(d), int(labels.size() - 1), 0, U_Lab, std::move(labels)};
}
PDef I(const char* k, const char* n, const char* m, int lo, int hi, int d, int unit = U_Int) {
    return {k, n, m, double(lo), double(hi), double(d), hi - lo, 0, unit, {}};
}

// ------------------------------------------------------------------ base commune
class Native : public Instance {
public:
    explicit Native(std::vector<PDef> defs) : defs_(std::move(defs)) {
        ui_.resize(defs_.size());
        for (size_t i = 0; i < defs_.size(); ++i) ui_[i] = v_[i] = defs_[i].def;
        for (auto& d : defs_) uis_.push_back({d.key, d.skew, d.unit, d.labels});
    }
    bool activate(double rate, uint32_t maxFrames) override {
        rate_ = rate;
        maxFrames_ = maxFrames;
        for (size_t i = 0; i < defs_.size(); ++i) v_[i] = ui_[i];
        onActivate();
        markActive(true);
        return true;
    }
    void deactivate() override { markActive(false); }
    std::vector<Param> params() override {
        std::vector<Param> out;
        for (size_t i = 0; i < defs_.size(); ++i) {
            Param p;
            p.id = uint32_t(i);
            p.name = defs_[i].name;
            p.module = defs_[i].module;
            p.min = defs_[i].min;
            p.max = defs_[i].max;
            p.def = defs_[i].def;
            p.steps = defs_[i].steps;
            out.push_back(p);
        }
        return out;
    }
    double param(uint32_t id) override { return id < ui_.size() ? ui_[id] : 0; }
    std::string paramText(uint32_t id, double v) override {
        if (id >= defs_.size()) return {};
        const PDef& d = defs_[id];
        char b[64];
        switch (d.unit) {
            case U_Pct: std::snprintf(b, sizeof b, "%d %%", int(std::lround(v * 100))); break;
            case U_Hz: if (v >= 1000) std::snprintf(b, sizeof b, "%.2f kHz", v / 1000); else std::snprintf(b, sizeof b, v < 10 ? "%.2f Hz" : "%.0f Hz", v); break;
            case U_Sec: if (v < 1) std::snprintf(b, sizeof b, "%.0f ms", v * 1000); else std::snprintf(b, sizeof b, "%.2f s", v); break;
            case U_Ms: std::snprintf(b, sizeof b, v < 10 ? "%.1f ms" : "%.0f ms", v); break;
            case U_dB: std::snprintf(b, sizeof b, "%+.1f dB", v); break;
            case U_Semi: std::snprintf(b, sizeof b, "%+d dt", int(std::lround(v))); break;
            case U_Cent: std::snprintf(b, sizeof b, "%+d ct", int(std::lround(v))); break;
            case U_Lab: { int k = std::clamp(int(std::lround(v)), 0, int(d.labels.size()) - 1); return d.labels.empty() ? "" : d.labels[size_t(k)]; }
            case U_Ratio: if (v >= 19.9) return "∞ : 1"; std::snprintf(b, sizeof b, "%.1f : 1", v); break;
            case U_Oct: std::snprintf(b, sizeof b, "%+d oct", int(std::lround(v))); break;
            case U_Pan: if (std::fabs(v) < 0.01) return "C"; std::snprintf(b, sizeof b, "%s%d", v < 0 ? "G" : "D", int(std::lround(std::fabs(v) * 100))); break;
            case U_Int: std::snprintf(b, sizeof b, "%d", int(std::lround(v))); break;
            default: std::snprintf(b, sizeof b, "%.2f", v);
        }
        return b;
    }
    std::vector<uint8_t> saveState() override {
        nlohmann::json j = nlohmann::json::object();
        for (size_t i = 0; i < defs_.size(); ++i) j[defs_[i].key] = ui_[i];
        std::string s = nlohmann::json{{"builtin", info_.id}, {"v", j}}.dump();
        return {s.begin(), s.end()};
    }
    bool loadState(const std::vector<uint8_t>& st) override {
        try {
            auto j = nlohmann::json::parse(std::string(st.begin(), st.end()));
            if (!j.contains("v")) return false;
            for (size_t i = 0; i < defs_.size(); ++i)
                if (j["v"].contains(defs_[i].key) && j["v"][defs_[i].key].is_number()) setParam(uint32_t(i), j["v"][defs_[i].key].get<double>());
            return true;
        } catch (...) {
            return false;
        }
    }
    bool hasEditor() override { return false; }
    bool openEditor(void*, int*, int*) override { return false; }
    void closeEditor() override {}

    const ParamUi* ui(uint32_t id) const { return id < uis_.size() ? &uis_[id] : nullptr; }
    void setInfo(const Info& i) { info_ = i; }
    int index(const std::string& key) const {
        for (size_t i = 0; i < defs_.size(); ++i)
            if (key == defs_[i].key) return int(i);
        return -1;
    }
    double uiValue(const char* key) const { int i = index(key); return i >= 0 ? ui_[size_t(i)] : 0; }

protected:
    void editParam(uint32_t id, double v) override {
        if (id < ui_.size()) ui_[id] = std::clamp(v, defs_[id].min, defs_[id].max);
    }
    void doProcess(const Ev* ev, uint32_t nev, float* L, float* R, uint32_t frames, bool, const Transport& tp) override {
        PChange c;
        while (pin_.pop(c))
            if (c.id < defs_.size()) v_[c.id] = std::clamp(c.v, defs_[c.id].min, defs_[c.id].max);
        run(ev, nev, L, R, frames, tp);
    }
    virtual void onActivate() {}
    virtual void run(const Ev* ev, uint32_t nev, float* L, float* R, uint32_t frames, const Transport& tp) = 0;
    double v(int i) const { return v_[size_t(i)]; }
    int vi(int i) const { return int(std::lround(v_[size_t(i)])); }

    std::vector<PDef> defs_;
    std::vector<ParamUi> uis_;
    std::vector<double> ui_;             // fil principal
    std::array<double, 64> v_{};         // fil audio
    double rate_ = 44100;
    uint32_t maxFrames_ = 4096;
};

double dbToLin(double db) { return std::pow(10.0, db / 20.0); }
double divBeats(int k) {   // 1/16, 1/8, 1/8 pointée, 1/4, 1/4 pointée, 1/2, 1 mesure (4/4)
    static const double d[] = {0.25, 0.5, 0.75, 1.0, 1.5, 2.0, 4.0};
    return d[std::clamp(k, 0, 6)];
}

// filtre à variable d'état (TPT, Zavalishin)
struct Svf {
    double ic1 = 0, ic2 = 0, a1 = 0, a2 = 0, a3 = 0, k = 1;
    void set(double fc, double res, double rate) {
        fc = std::clamp(fc, 10.0, rate * 0.45);
        double g = std::tan(kPi * fc / rate);
        k = 2.0 - 1.96 * std::clamp(res, 0.0, 1.0);
        a1 = 1.0 / (1.0 + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }
    // mode : 0 passe-bas, 1 passe-haut, 2 passe-bande, 3 coupe-bande
    double tick(double x, int mode) {
        double v3 = x - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2 * v1 - ic1;
        ic2 = 2 * v2 - ic2;
        switch (mode) {
            case 1: return x - k * v1 - v2;
            case 2: return v1 * k;
            case 3: return x - k * v1;
            default: return v2;
        }
    }
    void reset() { ic1 = ic2 = 0; }
};

// biquad RBJ
struct Biquad {
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1[2] = {0, 0}, z2[2] = {0, 0};
    void peak(double f, double gdb, double q, double rate) {
        double A = std::pow(10, gdb / 40), w = 2 * kPi * f / rate, al = std::sin(w) / (2 * q), c = std::cos(w);
        double a0 = 1 + al / A;
        b0 = (1 + al * A) / a0; b1 = -2 * c / a0; b2 = (1 - al * A) / a0; a1 = -2 * c / a0; a2 = (1 - al / A) / a0;
    }
    void shelf(double f, double gdb, bool high, double rate) {
        double A = std::pow(10, gdb / 40), w = 2 * kPi * f / rate, c = std::cos(w), s = std::sin(w);
        double al = s / 2 * std::sqrt(2.0), sq = 2 * std::sqrt(A) * al;
        double a0;
        if (!high) {
            a0 = (A + 1) + (A - 1) * c + sq;
            b0 = A * ((A + 1) - (A - 1) * c + sq) / a0; b1 = 2 * A * ((A - 1) - (A + 1) * c) / a0; b2 = A * ((A + 1) - (A - 1) * c - sq) / a0;
            a1 = -2 * ((A - 1) + (A + 1) * c) / a0; a2 = ((A + 1) + (A - 1) * c - sq) / a0;
        } else {
            a0 = (A + 1) - (A - 1) * c + sq;
            b0 = A * ((A + 1) + (A - 1) * c + sq) / a0; b1 = -2 * A * ((A - 1) + (A + 1) * c) / a0; b2 = A * ((A + 1) + (A - 1) * c - sq) / a0;
            a1 = 2 * ((A - 1) - (A + 1) * c) / a0; a2 = ((A + 1) - (A - 1) * c - sq) / a0;
        }
    }
    double tick(double x, int ch) {
        double y = b0 * x + z1[ch];
        z1[ch] = b1 * x - a1 * y + z2[ch];
        z2[ch] = b2 * x - a2 * y;
        return y;
    }
};

double polyBlep(double t, double dt) {
    if (t < dt) { t /= dt; return t + t - t * t - 1; }
    if (t > 1 - dt) { t = (t - 1) / dt; return t * t + t + t + 1; }
    return 0;
}

// ======================================================================== Synthé 3 oscillateurs
const std::vector<const char*> kWaves = {"Sinus", "Triangle", "Scie", "Carré", "Bruit"};

std::vector<PDef> synthDefs() {
    std::vector<PDef> d;
    const char* om[3] = {"Oscillateur 1", "Oscillateur 2", "Oscillateur 3"};
    const char* wk[3] = {"w1", "w2", "w3"};
    const char* ok[3] = {"o1", "o2", "o3"};
    const char* sk[3] = {"s1", "s2", "s3"};
    const char* fk[3] = {"f1", "f2", "f3"};
    const char* lk[3] = {"l1", "l2", "l3"};
    const int wd[3] = {2, 3, 0};
    const int od[3] = {0, 0, -1};
    const double ld[3] = {0.8, 0.45, 0.3};
    const double fd[3] = {0, 7, 0};
    for (int k = 0; k < 3; ++k) {
        d.push_back(L(wk[k], "Forme", om[k], kWaves, wd[k]));
        d.push_back(I(ok[k], "Octave", om[k], -3, 3, od[k], U_Oct));
        d.push_back(I(sk[k], "Demi-tons", om[k], -12, 12, 0, U_Semi));
        d.push_back(P(fk[k], "Désaccord", om[k], -50, 50, fd[k], U_Cent));
        d.push_back(P(lk[k], "Niveau", om[k], 0, 1, ld[k], U_Pct));
    }
    d.push_back(P("pw", "Impulsion", "Oscillateur 1", 0.05, 0.95, 0.5, U_Pct));
    d.push_back(L("ft", "Type", "Filtre", {"Passe-bas", "Passe-haut", "Passe-bande"}, 0));
    d.push_back(P("fc", "Coupure", "Filtre", 30, 18000, 2400, U_Hz, 1));
    d.push_back(P("fq", "Résonance", "Filtre", 0, 1, 0.25, U_Pct));
    d.push_back(P("fe", "Enveloppe", "Filtre", -1, 1, 0.35, U_Pct));
    d.push_back(P("fk", "Suivi clavier", "Filtre", 0, 1, 0.3, U_Pct));
    d.push_back(P("fd", "Saturation", "Filtre", 0, 1, 0.0, U_Pct));
    d.push_back(P("aa", "Attaque", "Enveloppe d'amplitude", 0.001, 5, 0.005, U_Sec, 2));
    d.push_back(P("ad", "Déclin", "Enveloppe d'amplitude", 0.001, 5, 0.35, U_Sec, 2));
    d.push_back(P("as", "Maintien", "Enveloppe d'amplitude", 0, 1, 0.75, U_Pct));
    d.push_back(P("ar", "Relâchement", "Enveloppe d'amplitude", 0.001, 8, 0.35, U_Sec, 2));
    d.push_back(P("ea", "Attaque", "Enveloppe du filtre", 0.001, 5, 0.005, U_Sec, 2));
    d.push_back(P("ed", "Déclin", "Enveloppe du filtre", 0.001, 5, 0.45, U_Sec, 2));
    d.push_back(P("es", "Maintien", "Enveloppe du filtre", 0, 1, 0.2, U_Pct));
    d.push_back(P("er", "Relâchement", "Enveloppe du filtre", 0.001, 8, 0.4, U_Sec, 2));
    d.push_back(L("lw", "Forme", "LFO", {"Sinus", "Triangle", "Carré", "Aléatoire"}, 0));
    d.push_back(P("lr", "Vitesse", "LFO", 0.05, 20, 5, U_Hz, 1));
    d.push_back(L("ld", "Destination", "LFO", {"Hauteur", "Filtre", "Volume", "Largeur d'impulsion"}, 0));
    d.push_back(P("la", "Quantité", "LFO", 0, 1, 0, U_Pct));
    d.push_back(I("un", "Unisson", "Voix", 1, 7, 1));
    d.push_back(P("ud", "Désaccord", "Voix", 0, 1, 0.15, U_Pct));
    d.push_back(P("us", "Largeur", "Voix", 0, 1, 0.6, U_Pct));
    d.push_back(P("gl", "Glissando", "Voix", 0, 1, 0, U_Sec, 2));
    d.push_back(L("mo", "Mode", "Voix", {"Poly", "Mono", "Legato"}, 0));
    d.push_back(P("vs", "Vélocité", "Voix", 0, 1, 0.7, U_Pct));
    d.push_back(I("pb", "Pitch bend", "Voix", 0, 12, 2, U_Semi));
    d.push_back(P("vol", "Volume", "Voix", 0, 1, 0.7, U_Pct));
    return d;
}

class Synth3 final : public Native {
public:
    Synth3() : Native(synthDefs()) {
        auto ix = [&](const char* k) { return index(k); };
        for (int k = 0; k < 3; ++k) {
            const char* w[3] = {"w1", "w2", "w3"};
            const char* o[3] = {"o1", "o2", "o3"};
            const char* s[3] = {"s1", "s2", "s3"};
            const char* f[3] = {"f1", "f2", "f3"};
            const char* l[3] = {"l1", "l2", "l3"};
            iW[k] = ix(w[k]); iO[k] = ix(o[k]); iS[k] = ix(s[k]); iF[k] = ix(f[k]); iL[k] = ix(l[k]);
        }
        iPw = ix("pw"); iFt = ix("ft"); iFc = ix("fc"); iFq = ix("fq"); iFe = ix("fe"); iFk = ix("fk"); iFd = ix("fd");
        iAa = ix("aa"); iAd = ix("ad"); iAs = ix("as"); iAr = ix("ar");
        iEa = ix("ea"); iEd = ix("ed"); iEs = ix("es"); iEr = ix("er");
        iLw = ix("lw"); iLr = ix("lr"); iLd = ix("ld"); iLa = ix("la");
        iUn = ix("un"); iUd = ix("ud"); iUs = ix("us"); iGl = ix("gl"); iMo = ix("mo"); iVs = ix("vs"); iPb = ix("pb"); iVol = ix("vol");
    }

    static double wave(int w, double t, double dt, double pw, uint32_t& rng) {
        switch (w) {
            case 0: return std::sin(2 * kPi * t);
            case 1: return 4 * std::fabs(t - 0.5) - 1;
            case 2: return 2 * t - 1 - polyBlep(t, dt);
            case 3: {
                double x = t < pw ? 1.0 : -1.0;
                x += polyBlep(t, dt);
                double t2 = t - pw;
                if (t2 < 0) t2 += 1;
                x -= polyBlep(t2, dt);
                return x;
            }
            default: rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return double(rng) / 2147483648.0 - 1.0;
        }
    }

private:
    static constexpr int kVoices = 16, kUni = 7;
    struct Voice {
        bool on = false, rel = false, held = false;
        int note = 60;
        double vel = 1, freq = 440, from = 440, glideT = 1, glideStep = 0;
        double ph[3][kUni] = {};
        double envA = 0, envF = 0;
        int stA = 0, stF = 0;   // 0 attaque, 1 déclin / maintien, 2 relâchement
        Svf fl[2];
        uint64_t age = 0;
        uint32_t rng = 22222;
    };
    std::array<Voice, kVoices> vo_;
    std::array<int, 16> stack_{};
    int nStack_ = 0;
    bool sustain_ = false;
    double bend_ = 0, lfoPh_ = 0, lfoRnd_ = 0;
    uint32_t lrng_ = 12345;
    uint64_t clock_ = 0;
    double lastFreq_ = 0;

    int iW[3], iO[3], iS[3], iF[3], iL[3];
    int iPw, iFt, iFc, iFq, iFe, iFk, iFd, iAa, iAd, iAs, iAr, iEa, iEd, iEs, iEr, iLw, iLr, iLd, iLa, iUn, iUd, iUs, iGl, iMo, iVs, iPb, iVol;

    static double mtof(double m) { return 440.0 * std::pow(2.0, (m - 69) / 12.0); }

    void onActivate() override {
        for (auto& v : vo_) v = Voice{};
        nStack_ = 0;
    }

    void start(Voice& v, int note, int vel, bool legato) {
        double target = mtof(note);
        double g = v_[size_t(iGl)];
        bool glide = g > 0.001 && lastFreq_ > 0 && (vi(iMo) == 1 || (vi(iMo) == 2 && legato) || vi(iMo) == 0);
        v.from = glide ? (v.on && vi(iMo) != 0 ? v.freq : lastFreq_) : target;
        v.freq = v.from;
        v.glideT = glide ? 0 : 1;
        v.glideStep = glide ? 1.0 / (g * rate_) : 1;
        v.note = note;
        v.vel = 1 - v_[size_t(iVs)] + v_[size_t(iVs)] * vel / 127.0;
        v.held = true;
        v.rel = false;
        if (!(legato && v.on && vi(iMo) == 2)) {   // legato : les enveloppes ne repartent pas
            v.stA = v.stF = 0;
            if (!v.on) { v.envA = v.envF = 0; v.fl[0].reset(); v.fl[1].reset(); }
            for (auto& o : v.ph)
                for (int u = 0; u < kUni; ++u) o[u] = double((v.rng = v.rng * 1664525u + 1013904223u) >> 8) / 16777216.0;
        }
        v.on = true;
        v.age = ++clock_;
        lastFreq_ = target;
    }

    void noteOn(int note, int vel) {
        int mode = vi(iMo);
        if (mode != 0) {
            bool legato = nStack_ > 0;
            if (nStack_ < 16) stack_[size_t(nStack_++)] = note;
            start(vo_[0], note, vel, legato);
            return;
        }
        Voice* best = nullptr;
        for (auto& v : vo_)
            if (!v.on) { best = &v; break; }
        if (!best) {
            best = &vo_[0];
            for (auto& v : vo_)
                if ((v.rel && !best->rel) || (v.rel == best->rel && v.age < best->age)) best = &v;
        }
        start(*best, note, vel, false);
    }

    void noteOff(int note) {
        if (vi(iMo) != 0) {
            int k = 0;
            for (int i = 0; i < nStack_; ++i)
                if (stack_[size_t(i)] != note) stack_[size_t(k++)] = stack_[size_t(i)];
            nStack_ = k;
            Voice& v = vo_[0];
            if (nStack_ > 0 && v.note == note) { start(v, stack_[size_t(nStack_ - 1)], int(v.vel * 127), true); return; }
            if (nStack_ == 0 && v.note == note) { v.held = false; if (!sustain_) { v.rel = true; v.stA = v.stF = 2; } }
            return;
        }
        for (auto& v : vo_)
            if (v.on && v.held && v.note == note) {
                v.held = false;
                if (!sustain_) { v.rel = true; v.stA = v.stF = 2; }
            }
    }

    void handle(const Ev& e) {
        int st = e.st & 0xF0;
        if (st == 0x90 && e.d2 > 0) noteOn(e.d1, e.d2);
        else if (st == 0x80 || (st == 0x90 && e.d2 == 0)) noteOff(e.d1);
        else if (st == 0xE0) bend_ = ((e.d2 << 7 | e.d1) - 8192) / 8192.0;
        else if (st == 0xB0) {
            if (e.d1 == 64) {
                sustain_ = e.d2 >= 64;
                if (!sustain_)
                    for (auto& v : vo_)
                        if (v.on && !v.held && !v.rel) { v.rel = true; v.stA = v.stF = 2; }
            } else if (e.d1 == 120 || e.d1 == 123) {
                for (auto& v : vo_) {
                    if (e.d1 == 120) v.on = false;
                    else if (v.on) { v.held = false; v.rel = true; v.stA = v.stF = 2; }
                }
                nStack_ = 0;
                sustain_ = false;
            }
        }
    }

    static double envStep(double& env, int& st, double a, double d, double s, double r, double rate) {
        switch (st) {
            case 0:
                env += 1.0 / (a * rate + 1);
                if (env >= 1) { env = 1; st = 1; }
                break;
            case 1: env += (s - env) * (1 - std::exp(-4.0 / (d * rate + 1))); break;
            default: env -= env * (1 - std::exp(-5.0 / (r * rate + 1))); if (env < 1e-5) env = 0;
        }
        return env;
    }

    void run(const Ev* ev, uint32_t nev, float* L, float* R, uint32_t frames, const Transport&) override {
        std::memset(L, 0, sizeof(float) * frames);
        std::memset(R, 0, sizeof(float) * frames);
        uint32_t ei = 0;
        const int nU = std::clamp(vi(iUn), 1, kUni);
        const double ud = v_[size_t(iUd)], us = v_[size_t(iUs)];
        const double pw0 = v_[size_t(iPw)];
        const int ft = vi(iFt), lw = vi(iLw), ld = vi(iLd);
        const double la = v_[size_t(iLa)], lr = v_[size_t(iLr)];
        const double vol = v_[size_t(iVol)] * 0.35 / std::sqrt(double(nU));
        double lvl[3], semi[3];
        int wv[3];
        for (int k = 0; k < 3; ++k) {
            lvl[k] = v_[size_t(iL[k])];
            wv[k] = vi(iW[k]);
            semi[k] = vi(iO[k]) * 12 + vi(iS[k]) + v_[size_t(iF[k])] / 100.0;
        }
        double uOff[kUni], uPanL[kUni], uPanR[kUni];
        for (int u = 0; u < nU; ++u) {
            double x = nU > 1 ? double(u) / (nU - 1) * 2 - 1 : 0;
            uOff[u] = x * ud * 0.5;   // demi-tons
            double pan = x * us;
            uPanL[u] = std::cos((pan + 1) * kPi / 4) * std::sqrt(2.0);
            uPanR[u] = std::sin((pan + 1) * kPi / 4) * std::sqrt(2.0);
        }
        const uint32_t kChunk = 32;
        for (uint32_t c0 = 0; c0 < frames; c0 += kChunk) {
            uint32_t c1 = std::min(frames, c0 + kChunk);
            // événements de ce morceau (au début du morceau : précision de 32 trames, < 1 ms)
            while (ei < nev && ev[ei].at < c1) handle(ev[ei++]);
            // LFO (valeur au début du morceau)
            double lfo;
            switch (lw) {
                case 1: lfo = 4 * std::fabs(lfoPh_ - 0.5) - 1; break;
                case 2: lfo = lfoPh_ < 0.5 ? 1 : -1; break;
                case 3: lfo = lfoRnd_; break;
                default: lfo = std::sin(2 * kPi * lfoPh_);
            }
            lfoPh_ += lr * (c1 - c0) / rate_;
            if (lfoPh_ >= 1) { lfoPh_ -= 1; lrng_ = lrng_ * 1664525u + 1013904223u; lfoRnd_ = double(lrng_ >> 8) / 8388608.0 - 1; }
            double pitchMod = ld == 0 ? lfo * la * 1.0 : 0;               // ±1 demi-ton
            double cutMod = ld == 1 ? lfo * la * 3.0 : 0;                 // ±3 octaves
            double ampMod = ld == 2 ? 1 - la * 0.5 * (1 - lfo) : 1;
            double pw = std::clamp(pw0 + (ld == 3 ? lfo * la * 0.4 : 0), 0.05, 0.95);
            double bendSemi = bend_ * vi(iPb);
            for (auto& v : vo_) {
                if (!v.on) continue;
                // glissando
                if (v.glideT < 1) {
                    v.glideT = std::min(1.0, v.glideT + v.glideStep * (c1 - c0));
                    double tf = mtof(v.note);
                    v.freq = v.from * std::pow(tf / v.from, v.glideT);
                } else v.freq = mtof(v.note);
                double baseSemi = 12 * std::log2(v.freq / 440.0) + 69 + bendSemi + pitchMod;
                double dt[3][kUni];
                for (int k = 0; k < 3; ++k)
                    for (int u = 0; u < nU; ++u) dt[k][u] = std::min(0.45, mtof(baseSemi + semi[k] + uOff[u]) / rate_);
                double fcBase = v_[size_t(iFc)] * std::pow(2.0, v_[size_t(iFk)] * (v.note - 60) / 12.0 + cutMod);
                double fe = v_[size_t(iFe)];
                double drive = 1 + v_[size_t(iFd)] * 6;
                for (uint32_t i = c0; i < c1; ++i) {
                    double ea = envStep(v.envA, v.stA, v_[size_t(iAa)], v_[size_t(iAd)], v_[size_t(iAs)], v_[size_t(iAr)], rate_);
                    double ef = envStep(v.envF, v.stF, v_[size_t(iEa)], v_[size_t(iEd)], v_[size_t(iEs)], v_[size_t(iEr)], rate_);
                    if (i == c0 || ((i - c0) & 7) == 0) {
                        double fc = fcBase * std::pow(2.0, fe * ef * 5.0);
                        v.fl[0].set(fc, v_[size_t(iFq)], rate_);
                        v.fl[1].a1 = v.fl[0].a1; v.fl[1].a2 = v.fl[0].a2; v.fl[1].a3 = v.fl[0].a3; v.fl[1].k = v.fl[0].k;
                    }
                    double l = 0, r = 0;
                    for (int u = 0; u < nU; ++u) {
                        double x = 0;
                        for (int k = 0; k < 3; ++k) {
                            if (lvl[k] <= 0) continue;
                            double& p = v.ph[k][u];
                            x += lvl[k] * wave(wv[k], p, dt[k][u], pw, v.rng);
                            p += dt[k][u];
                            if (p >= 1) p -= 1;
                        }
                        l += x * uPanL[u];
                        r += x * uPanR[u];
                    }
                    if (drive > 1.001) { l = std::tanh(l * drive) / std::sqrt(drive); r = std::tanh(r * drive) / std::sqrt(drive); }
                    l = v.fl[0].tick(l, ft);
                    r = v.fl[1].tick(r, ft);
                    double g = ea * v.vel * vol * ampMod;
                    L[i] += float(l * g);
                    R[i] += float(r * g);
                }
                if (v.stA == 2 && v.envA <= 0) v.on = false;
            }
        }
        while (ei < nev) handle(ev[ei++]);
    }
};

// ======================================================================== effets
class FxBase : public Native {
public:
    using Native::Native;
};

// ---- égaliseur paramétrique
class Eq3 final : public FxBase {
public:
    Eq3() : FxBase({P("lf", "Fréquence", "Graves (plateau)", 20, 600, 100, U_Hz, 1), P("lg", "Gain", "Graves (plateau)", -18, 18, 0, U_dB),
                    P("mf", "Fréquence", "Médiums (cloche)", 150, 9000, 1000, U_Hz, 1), P("mg", "Gain", "Médiums (cloche)", -18, 18, 0, U_dB),
                    P("mq", "Largeur (Q)", "Médiums (cloche)", 0.3, 8, 1, U_Num, 1),
                    P("hf", "Fréquence", "Aigus (plateau)", 1500, 18000, 8000, U_Hz, 1), P("hg", "Gain", "Aigus (plateau)", -18, 18, 0, U_dB),
                    P("og", "Sortie", "Sortie", -18, 18, 0, U_dB)}) {}
private:
    Biquad lo_, mid_, hi_;
    void run(const Ev*, uint32_t, float* L, float* R, uint32_t n, const Transport&) override {
        lo_.shelf(v(0), v(1), false, rate_);
        mid_.peak(v(2), v(3), v(4), rate_);
        hi_.shelf(v(5), v(6), true, rate_);
        double g = dbToLin(v(7));
        for (uint32_t i = 0; i < n; ++i) {
            L[i] = float(hi_.tick(mid_.tick(lo_.tick(L[i], 0), 0), 0) * g);
            R[i] = float(hi_.tick(mid_.tick(lo_.tick(R[i], 1), 1), 1) * g);
        }
    }
};

// ---- compresseur / limiteur
class Comp final : public FxBase {
public:
    Comp() : FxBase({L("md", "Mode", "Dynamique", {"Compresseur", "Limiteur"}, 0), P("th", "Seuil", "Dynamique", -60, 0, -18, U_dB),
                     P("ra", "Taux", "Dynamique", 1, 20, 4, U_Ratio, 1), P("at", "Attaque", "Temps", 0.1, 100, 10, U_Ms, 1),
                     P("re", "Relâchement", "Temps", 10, 1500, 140, U_Ms, 1), P("kn", "Genou", "Dynamique", 0, 12, 6, U_dB),
                     P("mk", "Gain de compensation", "Sortie", 0, 24, 0, U_dB), P("mix", "Mélange", "Sortie", 0, 1, 1, U_Pct)}) {}
private:
    double env_ = 0;
    void run(const Ev*, uint32_t, float* L, float* R, uint32_t n, const Transport&) override {
        bool lim = vi(0) == 1;
        double th = v(1), ra = lim ? 1000 : v(2), kn = lim ? 0.5 : v(5);
        double at = std::exp(-1.0 / ((lim ? 0.05 : v(3)) * 0.001 * rate_)), re = std::exp(-1.0 / (v(4) * 0.001 * rate_));
        double mk = dbToLin(v(6)), mix = v(7);
        for (uint32_t i = 0; i < n; ++i) {
            double x = std::max(std::fabs(L[i]), std::fabs(R[i]));
            double c = x > env_ ? at : re;
            env_ = c * env_ + (1 - c) * x;
            double db = 20 * std::log10(std::max(env_, 1e-9)), over = db - th, gr = 0;
            if (over > kn / 2) gr = over * (1 - 1 / ra);
            else if (over > -kn / 2) gr = (1 - 1 / ra) * (over + kn / 2) * (over + kn / 2) / (2 * std::max(kn, 1e-6));
            double g = dbToLin(-gr) * mk;
            double gl = 1 - mix + mix * g;
            L[i] = float(L[i] * gl);
            R[i] = float(R[i] * gl);
            if (lim) {   // plafond dur de sécurité
                double ceil = dbToLin(th) * mk;
                L[i] = float(std::clamp(double(L[i]), -ceil, ceil));
                R[i] = float(std::clamp(double(R[i]), -ceil, ceil));
            }
        }
    }
};

// ---- délai stéréo
class Delay final : public FxBase {
public:
    Delay() : FxBase({L("sy", "Synchro", "Temps", {"Libre", "Tempo"}, 1), P("tm", "Temps libre", "Temps", 1, 2000, 375, U_Ms, 1),
                      L("dv", "Division", "Temps", {"1/16", "1/8", "1/8 pointée", "1/4", "1/4 pointée", "1/2", "1 mesure"}, 2),
                      P("fb", "Réinjection", "Répétitions", 0, 0.95, 0.4, U_Pct), L("pp", "Ping-pong", "Répétitions", {"Non", "Oui"}, 1),
                      P("hc", "Coupe-haut", "Couleur", 800, 20000, 6000, U_Hz, 1), P("lc", "Coupe-bas", "Couleur", 20, 1000, 120, U_Hz, 1),
                      P("mix", "Mélange", "Sortie", 0, 1, 0.3, U_Pct)}) {}
private:
    std::vector<float> bl_, br_;
    size_t w_ = 0;
    double cur_ = 0, lpL_ = 0, lpR_ = 0, hpL_ = 0, hpR_ = 0;
    void onActivate() override {
        bl_.assign(size_t(rate_ * 4) + 8, 0.f);
        br_.assign(bl_.size(), 0.f);
        w_ = 0;
        cur_ = 0;
    }
    void run(const Ev*, uint32_t, float* L, float* R, uint32_t n, const Transport& tp) override {
        if (bl_.empty()) return;
        double ms = vi(0) ? divBeats(vi(2)) * 60000.0 / std::max(20.0, tp.tempo) : v(1);
        double target = std::clamp(ms * 0.001 * rate_, 1.0, double(bl_.size() - 4));
        if (cur_ <= 0) cur_ = target;
        double fb = v(3), mix = v(7);
        bool pp = vi(4) == 1;
        double lpc = 1 - std::exp(-2 * kPi * v(5) / rate_), hpc = 1 - std::exp(-2 * kPi * v(6) / rate_);
        size_t N = bl_.size();
        for (uint32_t i = 0; i < n; ++i) {
            cur_ += (target - cur_) * 0.0005;
            double rp = double(w_) + double(N) - cur_;
            size_t i0 = size_t(rp) % N, i1 = (i0 + 1) % N;
            double f = rp - std::floor(rp);
            double dl = bl_[i0] + (bl_[i1] - bl_[i0]) * f, dr = br_[i0] + (br_[i1] - br_[i0]) * f;
            lpL_ += (dl - lpL_) * lpc; lpR_ += (dr - lpR_) * lpc;
            hpL_ += (lpL_ - hpL_) * hpc; hpR_ += (lpR_ - hpR_) * hpc;
            double yl = lpL_ - hpL_, yr = lpR_ - hpR_;
            double inL = L[i], inR = R[i];
            if (pp) { double m = (inL + inR) * 0.5; bl_[w_] = float(m + yr * fb); br_[w_] = float(yl * fb); }
            else { bl_[w_] = float(inL + yl * fb); br_[w_] = float(inR + yr * fb); }
            w_ = (w_ + 1) % N;
            L[i] = float(inL * (1 - mix * 0.5) + yl * mix);
            R[i] = float(inR * (1 - mix * 0.5) + yr * mix);
        }
    }
};

// ---- réverbération (Freeverb : 8 filtres en peigne + 4 passe-tout par canal)
class Reverb final : public FxBase {
public:
    Reverb() : FxBase({P("sz", "Taille", "Salle", 0, 1, 0.72, U_Pct), P("dp", "Amortissement", "Salle", 0, 1, 0.45, U_Pct),
                       P("pd", "Prédélai", "Salle", 0, 200, 12, U_Ms), P("wd", "Largeur", "Sortie", 0, 1, 1, U_Pct),
                       P("lc", "Coupe-bas", "Sortie", 20, 1000, 150, U_Hz, 1), P("mix", "Mélange", "Sortie", 0, 1, 0.25, U_Pct)}) {}
private:
    struct Comb { std::vector<float> b; size_t i = 0; float st = 0; };
    struct All { std::vector<float> b; size_t i = 0; };
    std::array<Comb, 16> cb_;
    std::array<All, 8> ap_;
    std::vector<float> pre_;
    size_t pw_ = 0;
    double hpL_ = 0, hpR_ = 0;
    void onActivate() override {
        static const int ct[8] = {1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617};
        static const int at[4] = {556, 441, 341, 225};
        double k = rate_ / 44100.0;
        for (int c = 0; c < 2; ++c) {
            for (int j = 0; j < 8; ++j) { cb_[size_t(c * 8 + j)].b.assign(size_t((ct[j] + c * 23) * k) + 1, 0.f); cb_[size_t(c * 8 + j)].i = 0; }
            for (int j = 0; j < 4; ++j) { ap_[size_t(c * 4 + j)].b.assign(size_t((at[j] + c * 23) * k) + 1, 0.f); ap_[size_t(c * 4 + j)].i = 0; }
        }
        pre_.assign(size_t(rate_ * 0.25) + 2, 0.f);
        pw_ = 0;
    }
    void run(const Ev*, uint32_t, float* L, float* R, uint32_t n, const Transport&) override {
        if (pre_.empty()) return;
        float fbk = float(0.7 + 0.28 * v(0)), damp = float(0.05 + 0.6 * v(1));
        size_t pd = std::min(pre_.size() - 1, size_t(v(2) * 0.001 * rate_));
        double wd = v(3), mix = v(5), hpc = 1 - std::exp(-2 * kPi * v(4) / rate_);
        double w1 = wd / 2 + 0.5, w2 = (1 - wd) / 2;
        for (uint32_t i = 0; i < n; ++i) {
            float in = float((L[i] + R[i]) * 0.015);
            pre_[pw_] = in;
            float x = pre_[(pw_ + pre_.size() - pd) % pre_.size()];
            pw_ = (pw_ + 1) % pre_.size();
            float o[2] = {0, 0};
            for (int c = 0; c < 2; ++c) {
                for (int j = 0; j < 8; ++j) {
                    Comb& cb = cb_[size_t(c * 8 + j)];
                    float y = cb.b[cb.i];
                    cb.st = y * (1 - damp) + cb.st * damp;
                    cb.b[cb.i] = x + cb.st * fbk;
                    if (++cb.i >= cb.b.size()) cb.i = 0;
                    o[c] += y;
                }
                for (int j = 0; j < 4; ++j) {
                    All& a = ap_[size_t(c * 4 + j)];
                    float bo = a.b[a.i];
                    float y = -o[c] + bo;
                    a.b[a.i] = o[c] + bo * 0.5f;
                    if (++a.i >= a.b.size()) a.i = 0;
                    o[c] = y;
                }
            }
            hpL_ += (o[0] - hpL_) * hpc;
            hpR_ += (o[1] - hpR_) * hpc;
            double yl = o[0] - hpL_, yr = o[1] - hpR_;
            double wl = yl * w1 + yr * w2, wr = yr * w1 + yl * w2;
            L[i] = float(L[i] * (1 - mix * 0.4) + wl * mix * 3);
            R[i] = float(R[i] * (1 - mix * 0.4) + wr * mix * 3);
        }
    }
};

// ---- filtre à LFO
class Filter final : public FxBase {
public:
    Filter() : FxBase({L("ft", "Type", "Filtre", {"Passe-bas", "Passe-haut", "Passe-bande", "Coupe-bande"}, 0),
                       P("fc", "Coupure", "Filtre", 20, 20000, 1200, U_Hz, 1), P("fq", "Résonance", "Filtre", 0, 1, 0.3, U_Pct),
                       L("ls", "Synchro", "LFO", {"Libre", "1/16", "1/8", "1/8 pointée", "1/4", "1/4 pointée", "1/2", "1 mesure"}, 0),
                       P("lr", "Vitesse", "LFO", 0.05, 20, 1, U_Hz, 1), P("la", "Profondeur", "LFO", 0, 1, 0, U_Pct),
                       P("mix", "Mélange", "Sortie", 0, 1, 1, U_Pct)}) {}
private:
    Svf f_[2];
    double ph_ = 0;
    void run(const Ev*, uint32_t, float* L, float* R, uint32_t n, const Transport& tp) override {
        int mode = vi(0), sy = vi(3);
        double hz = sy ? std::max(20.0, tp.tempo) / 60.0 / divBeats(sy - 1) : v(4);
        if (sy && tp.playing) ph_ = std::fmod(tp.beat / divBeats(sy - 1), 1.0);
        double mix = v(6);
        for (uint32_t c0 = 0; c0 < n; c0 += 16) {
            uint32_t c1 = std::min(n, c0 + 16);
            double fc = v(1) * std::pow(2.0, std::sin(2 * kPi * ph_) * v(5) * 4);
            f_[0].set(fc, v(2), rate_);
            f_[1] = Svf{f_[1].ic1, f_[1].ic2, f_[0].a1, f_[0].a2, f_[0].a3, f_[0].k};
            ph_ = std::fmod(ph_ + hz * (c1 - c0) / rate_, 1.0);
            for (uint32_t i = c0; i < c1; ++i) {
                L[i] = float(L[i] * (1 - mix) + f_[0].tick(L[i], mode) * mix);
                R[i] = float(R[i] * (1 - mix) + f_[1].tick(R[i], mode) * mix);
            }
        }
    }
};

// ---- distorsion / bitcrusher
class Dist final : public FxBase {
public:
    Dist() : FxBase({L("md", "Mode", "Distorsion", {"Douce", "Dure", "Repli", "Bitcrusher"}, 0), P("dr", "Drive", "Distorsion", 0, 1, 0.4, U_Pct),
                     I("bt", "Bits", "Bitcrusher", 2, 16, 8), P("ds", "Sous-échantillonnage", "Bitcrusher", 1, 32, 1, U_Num, 1),
                     P("tn", "Ton", "Sortie", 500, 20000, 9000, U_Hz, 1), P("og", "Sortie", "Sortie", -24, 12, -3, U_dB),
                     P("mix", "Mélange", "Sortie", 0, 1, 1, U_Pct)}) {}
private:
    double hold_[2] = {0, 0}, cnt_ = 0, lp_[2] = {0, 0};
    void run(const Ev*, uint32_t, float* L, float* R, uint32_t n, const Transport&) override {
        int mode = vi(0);
        double g = 1 + v(1) * 30, q = std::pow(2.0, vi(2) - 1), ds = v(3), out = dbToLin(v(5)), mix = v(6);
        double lpc = 1 - std::exp(-2 * kPi * v(4) / rate_);
        for (uint32_t i = 0; i < n; ++i) {
            float* ch[2] = {L, R};
            bool take = false;
            if (mode == 3) { cnt_ += 1; if (cnt_ >= ds) { cnt_ -= ds; take = true; } }
            for (int c = 0; c < 2; ++c) {
                double x = ch[c][i], y;
                switch (mode) {
                    case 1: y = std::clamp(x * g, -1.0, 1.0); break;
                    case 2: { y = x * g; while (y > 1 || y < -1) y = y > 1 ? 2 - y : -2 - y; break; }
                    case 3: if (take) hold_[c] = std::round(x * q) / q; y = hold_[c]; break;
                    default: y = std::tanh(x * g) / std::tanh(std::min(g, 3.0));
                }
                lp_[c] += (y - lp_[c]) * lpc;
                ch[c][i] = float((x * (1 - mix) + lp_[c] * mix) * out);
            }
        }
    }
};

// ---- chorus / flanger
class Chorus final : public FxBase {
public:
    Chorus() : FxBase({L("md", "Mode", "Modulation", {"Chorus", "Flanger"}, 0), P("rt", "Vitesse", "Modulation", 0.05, 10, 0.8, U_Hz, 1),
                       P("dp", "Profondeur", "Modulation", 0, 1, 0.5, U_Pct), P("fb", "Réinjection", "Modulation", -0.95, 0.95, 0, U_Pct),
                       P("mix", "Mélange", "Sortie", 0, 1, 0.5, U_Pct)}) {}
private:
    std::vector<float> b_[2];
    size_t w_ = 0;
    double ph_ = 0;
    void onActivate() override { for (auto& b : b_) b.assign(size_t(rate_ * 0.06) + 4, 0.f); w_ = 0; }
    void run(const Ev*, uint32_t, float* L, float* R, uint32_t n, const Transport&) override {
        if (b_[0].empty()) return;
        bool fl = vi(0) == 1;
        double base = (fl ? 0.002 : 0.012) * rate_, depth = (fl ? 0.0025 : 0.008) * rate_ * v(2), fb = v(3), mix = v(4);
        size_t N = b_[0].size();
        for (uint32_t i = 0; i < n; ++i) {
            float* ch[2] = {L, R};
            for (int c = 0; c < 2; ++c) {
                double d = base + depth * (0.5 + 0.5 * std::sin(2 * kPi * (ph_ + c * 0.25)));
                double rp = double(w_) + double(N) - d;
                size_t i0 = size_t(rp) % N, i1 = (i0 + 1) % N;
                double f = rp - std::floor(rp);
                double y = b_[c][i0] + (b_[c][i1] - b_[c][i0]) * f;
                b_[c][w_] = float(ch[c][i] + y * fb);
                ch[c][i] = float(ch[c][i] * (1 - mix * 0.5) + y * mix);
            }
            w_ = (w_ + 1) % N;
            ph_ = std::fmod(ph_ + v(1) / rate_, 1.0);
        }
    }
};

// ---- outil stéréo
class Stereo final : public FxBase {
public:
    Stereo() : FxBase({P("wd", "Largeur", "Image", 0, 2, 1, U_Pct), P("pn", "Panoramique", "Image", -1, 1, 0, U_Pan),
                       L("ph", "Inverser la phase", "Image", {"Non", "Gauche", "Droite"}, 0), L("sw", "Échanger G / D", "Image", {"Non", "Oui"}, 0),
                       P("gn", "Gain", "Sortie", -24, 12, 0, U_dB)}) {}
private:
    void run(const Ev*, uint32_t, float* L, float* R, uint32_t n, const Transport&) override {
        double wd = v(0), pn = v(1), g = dbToLin(v(4));
        double gl = std::cos((pn + 1) * kPi / 4) * std::sqrt(2.0) * g, gr = std::sin((pn + 1) * kPi / 4) * std::sqrt(2.0) * g;
        int ph = vi(2);
        bool sw = vi(3) == 1;
        for (uint32_t i = 0; i < n; ++i) {
            double l = L[i], r = R[i];
            if (sw) std::swap(l, r);
            if (ph == 1) l = -l;
            if (ph == 2) r = -r;
            double m = (l + r) * 0.5, s = (l - r) * 0.5 * wd;
            L[i] = float((m + s) * gl);
            R[i] = float((m - s) * gr);
        }
    }
};

struct Entry { const char* id; const char* name; const char* cat; bool inst; std::unique_ptr<Native> (*make)(); };
const std::vector<Entry>& entries() {
    static const std::vector<Entry> e = {
        {"synth3", "Synthé 3 oscillateurs", "Synthétiseur", true, [] { return std::unique_ptr<Native>(new Synth3()); }},
        {"eq3", "Égaliseur paramétrique", "Égaliseur", false, [] { return std::unique_ptr<Native>(new Eq3()); }},
        {"comp", "Compresseur / Limiteur", "Dynamique", false, [] { return std::unique_ptr<Native>(new Comp()); }},
        {"delay", "Délai stéréo", "Délai", false, [] { return std::unique_ptr<Native>(new Delay()); }},
        {"reverb", "Réverbération", "Réverbération", false, [] { return std::unique_ptr<Native>(new Reverb()); }},
        {"filter", "Filtre à LFO", "Filtre", false, [] { return std::unique_ptr<Native>(new Filter()); }},
        {"dist", "Distorsion / Bitcrusher", "Distorsion", false, [] { return std::unique_ptr<Native>(new Dist()); }},
        {"chorus", "Chorus / Flanger", "Modulation", false, [] { return std::unique_ptr<Native>(new Chorus()); }},
        {"stereo", "Outil stéréo", "Utilitaire", false, [] { return std::unique_ptr<Native>(new Stereo()); }},
    };
    return e;
}

}  // namespace

std::vector<Info> list() {
    std::vector<Info> out;
    for (auto& e : entries()) {
        Info i;
        i.fmt = Format::Builtin;
        i.id = e.id;
        i.path = "builtin";
        i.name = e.name;
        i.vendor = "Music Learning";
        i.version = "1.0";
        i.category = e.cat;
        i.instrument = e.inst;
        out.push_back(i);
    }
    return out;
}

bool isBuiltin(const Info& i) { return i.fmt == Format::Builtin; }

std::unique_ptr<Instance> create(const Info& i, std::string* err) {
    for (auto& e : entries())
        if (i.id == e.id) {
            auto n = e.make();
            for (auto& x : list())
                if (x.id == i.id) n->setInfo(x);
            return n;
        }
    if (err) *err = "instrument intégré inconnu : " + i.id;
    return nullptr;
}

const ParamUi* paramUi(Instance* inst, uint32_t id) {
    auto* n = dynamic_cast<Native*>(inst);
    return n ? n->ui(id) : nullptr;
}

double toNorm(const Param& p, const ParamUi& u, double v) {
    double t = (v - p.min) / std::max(1e-12, p.max - p.min);
    if (u.skew == 1 && p.min > 0) t = std::log(v / p.min) / std::log(p.max / p.min);
    else if (u.skew == 2) t = std::cbrt(std::clamp(t, 0.0, 1.0));
    return std::clamp(t, 0.0, 1.0);
}
double fromNorm(const Param& p, const ParamUi& u, double n) {
    n = std::clamp(n, 0.0, 1.0);
    double v;
    if (u.skew == 1 && p.min > 0) v = p.min * std::pow(p.max / p.min, n);
    else if (u.skew == 2) v = p.min + (p.max - p.min) * n * n * n;
    else v = p.min + (p.max - p.min) * n;
    if (p.steps > 0) v = p.min + std::round((v - p.min) / (p.max - p.min) * p.steps) * (p.max - p.min) / p.steps;
    return v;
}

std::vector<std::pair<std::string, std::vector<std::pair<std::string, double>>>> presets(const std::string& id) {
    using KV = std::vector<std::pair<std::string, double>>;
    if (id == "synth3")
        return {
            {"Init (scie)", {{"w1", 2}, {"w2", 3}, {"l2", 0.45}, {"w3", 0}, {"l3", 0.3}, {"fc", 2400}, {"fq", 0.25}, {"fe", 0.35}, {"un", 1}, {"mo", 0}, {"gl", 0}}},
            {"Lead supersaw", {{"w1", 2}, {"w2", 2}, {"f2", 12}, {"l2", 0.7}, {"w3", 2}, {"o3", 1}, {"l3", 0.25}, {"un", 7}, {"ud", 0.35}, {"us", 0.9}, {"fc", 5200}, {"fq", 0.2}, {"fe", 0.25}, {"ar", 0.3}, {"mo", 0}}},
            {"Basse sub", {{"w1", 0}, {"o1", -1}, {"l1", 0.9}, {"w2", 3}, {"o2", -1}, {"l2", 0.35}, {"l3", 0}, {"fc", 420}, {"fq", 0.15}, {"fe", 0.4}, {"ed", 0.2}, {"es", 0}, {"aa", 0.002}, {"ar", 0.12}, {"mo", 2}, {"gl", 0.04}, {"un", 1}}},
            {"Basse acide", {{"w1", 2}, {"o1", -1}, {"l1", 0.9}, {"l2", 0}, {"l3", 0}, {"fc", 300}, {"fq", 0.85}, {"fe", 0.75}, {"ed", 0.18}, {"es", 0}, {"fd", 0.4}, {"mo", 2}, {"gl", 0.06}, {"ar", 0.08}}},
            {"Pad doux", {{"w1", 2}, {"w2", 1}, {"f2", -8}, {"l2", 0.6}, {"w3", 0}, {"o3", 1}, {"l3", 0.2}, {"un", 5}, {"ud", 0.25}, {"us", 1}, {"fc", 1500}, {"fq", 0.1}, {"fe", 0.2}, {"ea", 1.2}, {"ed", 2}, {"es", 0.6}, {"aa", 0.9}, {"ad", 1.5}, {"as", 0.85}, {"ar", 2.5}, {"lw", 0}, {"lr", 0.3}, {"ld", 1}, {"la", 0.3}}},
            {"Pluck", {{"w1", 3}, {"w2", 2}, {"f2", 5}, {"l2", 0.5}, {"l3", 0}, {"fc", 900}, {"fq", 0.3}, {"fe", 0.8}, {"ea", 0.001}, {"ed", 0.25}, {"es", 0}, {"aa", 0.001}, {"ad", 0.4}, {"as", 0}, {"ar", 0.3}, {"un", 3}, {"ud", 0.12}}},
            {"Cuivres", {{"w1", 2}, {"w2", 2}, {"f2", 6}, {"l2", 0.8}, {"l3", 0}, {"fc", 900}, {"fq", 0.15}, {"fe", 0.55}, {"ea", 0.08}, {"ed", 0.6}, {"es", 0.45}, {"aa", 0.04}, {"as", 0.9}, {"ar", 0.25}, {"lw", 0}, {"lr", 5.5}, {"ld", 0}, {"la", 0.12}}},
            {"Orgue", {{"w1", 0}, {"l1", 0.8}, {"w2", 0}, {"o2", 1}, {"l2", 0.5}, {"w3", 0}, {"o3", 2}, {"s3", 7}, {"l3", 0.35}, {"fc", 12000}, {"fe", 0}, {"aa", 0.005}, {"as", 1}, {"ar", 0.06}, {"lw", 0}, {"lr", 6.5}, {"ld", 2}, {"la", 0.15}}},
            {"Cloche", {{"w1", 0}, {"l1", 0.7}, {"w2", 0}, {"o2", 2}, {"s2", 3}, {"f2", 14}, {"l2", 0.45}, {"w3", 1}, {"o3", 1}, {"s3", 7}, {"l3", 0.3}, {"fc", 9000}, {"fe", 0}, {"aa", 0.001}, {"ad", 2.2}, {"as", 0}, {"ar", 2.2}}},
            {"Lead carré mono", {{"w1", 3}, {"pw", 0.3}, {"w2", 3}, {"f2", 9}, {"l2", 0.6}, {"l3", 0}, {"fc", 3200}, {"fq", 0.35}, {"fe", 0.3}, {"mo", 1}, {"gl", 0.08}, {"lw", 1}, {"lr", 5}, {"ld", 3}, {"la", 0.35}}},
        };
    if (id == "reverb") return {{"Petite pièce", KV{{"sz", 0.4}, {"dp", 0.6}, {"pd", 5}, {"mix", 0.2}}}, {"Salle", KV{{"sz", 0.75}, {"dp", 0.45}, {"pd", 15}, {"mix", 0.3}}}, {"Cathédrale", KV{{"sz", 0.97}, {"dp", 0.25}, {"pd", 40}, {"mix", 0.4}}}};
    if (id == "delay") return {{"Croche pointée", KV{{"sy", 1}, {"dv", 2}, {"fb", 0.4}, {"pp", 1}, {"mix", 0.3}}}, {"Slapback", KV{{"sy", 0}, {"tm", 110}, {"fb", 0.1}, {"pp", 0}, {"mix", 0.3}}}, {"Dub", KV{{"sy", 1}, {"dv", 3}, {"fb", 0.75}, {"hc", 2500}, {"mix", 0.4}}}};
    if (id == "comp") return {{"Bus doux", KV{{"md", 0}, {"th", -14}, {"ra", 2}, {"at", 20}, {"re", 200}, {"mk", 2}}}, {"Voix", KV{{"md", 0}, {"th", -20}, {"ra", 4}, {"at", 5}, {"re", 120}, {"mk", 5}}}, {"Limiteur maître", KV{{"md", 1}, {"th", -1}, {"re", 80}}}};
    if (id == "filter") return {{"Balayage lent", KV{{"ft", 0}, {"fc", 800}, {"fq", 0.5}, {"ls", 7}, {"la", 0.6}}}, {"Wobble 1/8", KV{{"ft", 0}, {"fc", 600}, {"fq", 0.7}, {"ls", 2}, {"la", 0.7}}}, {"Téléphone", KV{{"ft", 2}, {"fc", 1500}, {"fq", 0.4}, {"la", 0}}}};
    if (id == "dist") return {{"Saturation légère", KV{{"md", 0}, {"dr", 0.2}, {"og", -1}}}, {"Fuzz", KV{{"md", 1}, {"dr", 0.8}, {"tn", 4000}, {"og", -8}}}, {"Lo-fi 8 bits", KV{{"md", 3}, {"bt", 8}, {"ds", 4}, {"og", -3}}}};
    if (id == "chorus") return {{"Chorus large", KV{{"md", 0}, {"rt", 0.6}, {"dp", 0.6}, {"mix", 0.5}}}, {"Flanger jet", KV{{"md", 1}, {"rt", 0.2}, {"dp", 0.9}, {"fb", 0.7}, {"mix", 0.5}}}};
    if (id == "eq3") return {{"Plat", KV{{"lg", 0}, {"mg", 0}, {"hg", 0}}}, {"Chaleur", KV{{"lf", 120}, {"lg", 3}, {"mf", 2500}, {"mg", -2}, {"hg", -1}}}, {"Brillance", KV{{"lg", -1}, {"hf", 9000}, {"hg", 4}}}};
    if (id == "stereo") return {{"Élargir", KV{{"wd", 1.5}}}, {"Mono", KV{{"wd", 0}}}};
    return {};
}

void applyPreset(Instance* inst, const std::vector<std::pair<std::string, double>>& kv) {
    auto* n = dynamic_cast<Native*>(inst);
    if (!n) return;
    // valeurs par défaut d'abord : un préréglage décrit un son complet
    auto ps = n->params();
    for (auto& p : ps) n->setParam(p.id, p.def);
    for (auto& [k, val] : kv) {
        int i = n->index(k);
        if (i >= 0) n->setParam(uint32_t(i), val);
    }
}

std::vector<float> oscPreview(Instance* inst, int k, int count) {
    std::vector<float> out(size_t(std::max(2, count)), 0.f);
    auto* n = dynamic_cast<Native*>(inst);
    if (!n || n->info().id != "synth3") return out;
    const char* wk[3] = {"w1", "w2", "w3"};
    int w = int(std::lround(n->uiValue(wk[std::clamp(k, 0, 2)])));
    double pw = n->uiValue("pw");
    uint32_t rng = 777;
    for (size_t i = 0; i < out.size(); ++i) {
        double t = double(i) / double(out.size() - 1) * 2.0;   // deux périodes
        t -= std::floor(t);
        out[i] = float(std::clamp(Synth3::wave(w, t, 0.0, pw, rng), -1.0, 1.0));
    }
    return out;
}

}  // namespace sq::plug::builtin

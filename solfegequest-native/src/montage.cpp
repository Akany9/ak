// Montage façon Premiere Pro / After Effects (voir montage.hpp).
#include "montage.hpp"

#include <algorithm>
#include <cmath>
#include <map>

namespace sq::montage {

namespace {
constexpr double kEps = 1e-9;
constexpr double kPi = 3.14159265358979323846;
}

// ======================================================================== marqueurs
std::vector<Marker> markers(const Project& P) {
    std::vector<Marker> out;
    if (!P.extra.contains("markers") || !P.extra["markers"].is_array()) return out;
    for (auto& j : P.extra["markers"])
        if (j.is_object() && j.contains("t") && j["t"].is_number())
            out.push_back({j["t"].get<double>(), std::clamp(j.value("c", 0), 0, kMarkerColors - 1), j.value("n", "")});
    std::sort(out.begin(), out.end(), [](auto& a, auto& b) { return a.t < b.t; });
    return out;
}

void setMarkers(Project& P, std::vector<Marker> m) {
    std::sort(m.begin(), m.end(), [](auto& a, auto& b) { return a.t < b.t; });
    json arr = json::array();
    double last = -1;
    for (auto& x : m) {
        if (x.t < 0 || std::fabs(x.t - last) < 1e-6) continue;
        last = x.t;
        json j = {{"t", x.t}, {"c", x.c}};
        if (!x.n.empty()) j["n"] = x.n;
        arr.push_back(j);
    }
    if (arr.empty()) P.extra.erase("markers");
    else P.extra["markers"] = arr;
}

void addMarker(Project& P, double beat, int color, const std::string& name) {
    auto m = markers(P);
    m.push_back({std::max(0.0, beat), color, name});
    setMarkers(P, m);
}

bool removeMarkerNear(Project& P, double beat, double tol) {
    auto m = markers(P);
    auto it = std::min_element(m.begin(), m.end(), [&](auto& a, auto& b) { return std::fabs(a.t - beat) < std::fabs(b.t - beat); });
    if (it == m.end() || std::fabs(it->t - beat) > tol) return false;
    m.erase(it);
    setMarkers(P, m);
    return true;
}

double nextMarker(const Project& P, double beat, int dir) {
    double best = -1;
    for (auto& x : markers(P)) {
        if (dir > 0 && x.t > beat + 1e-6) return x.t;
        if (dir < 0 && x.t < beat - 1e-6) best = x.t;
    }
    return best;
}

// ======================================================================== calques de réglage
std::vector<Adjust> adjusts(const Project& P) {
    std::vector<Adjust> v;
    auto it = P.extra.find("adjust");
    if (it == P.extra.end() || !it->is_array()) return v;
    for (auto& j : *it)
        if (j.is_object())
            v.push_back({j.value("s", 0.0), j.value("e", 0.0), j.value("semis", 0), j.value("vel", 1.0), j.value("tid", std::string()), j.value("on", true)});
    return v;
}

void setAdjusts(Project& P, std::vector<Adjust> v) {
    std::sort(v.begin(), v.end(), [](auto& x, auto& y) { return x.s < y.s; });
    nlohmann::json a = nlohmann::json::array();
    for (auto& x : v)
        if (x.e > x.s + kEps)
            a.push_back({{"s", x.s}, {"e", x.e}, {"semis", std::clamp(x.semis, -24, 24)}, {"vel", std::clamp(x.vel, 0.1, 2.0)}, {"tid", x.tid}, {"on", x.on}});
    if (a.empty()) P.extra.erase("adjust");
    else P.extra["adjust"] = a;
}

void applyAdjust(const std::vector<Adjust>& v, const std::string& tid, double beat, bool pitched, int& m, int& vel) {
    for (auto& x : v) {
        if (!x.on || beat < x.s - kEps || beat >= x.e - kEps || (!x.tid.empty() && x.tid != tid)) continue;
        if (pitched) m = std::clamp(m + x.semis, 0, 127);
        vel = std::clamp(int(std::lround(vel * x.vel)), 1, 127);
    }
}

// ======================================================================== reprises (1re / 2e fois)
std::vector<Volta> voltas(const Project& P) {
    std::vector<Volta> v;
    auto it = P.extra.find("voltas");
    if (it == P.extra.end() || !it->is_array()) return v;
    for (auto& j : *it)
        if (j.is_object()) v.push_back({j.value("s", 0.0), j.value("e", 0.0), j.value("v1", 0.0)});
    return v;
}

void setVoltas(Project& P, std::vector<Volta> v) {
    std::sort(v.begin(), v.end(), [](auto& x, auto& y) { return x.s < y.s; });
    std::vector<Volta> ok;
    for (auto& x : v) {
        if (x.s < 0 || x.v1 <= kEps || x.e - x.v1 <= x.s + kEps) continue;
        if (!ok.empty() && x.s < ok.back().e + ok.back().v1 - kEps) continue;   // la 2e fois précédente n'est pas finie
        ok.push_back(x);
    }
    if (ok.empty()) { P.extra.erase("voltas"); return; }
    nlohmann::json a = nlohmann::json::array();
    for (auto& x : ok) a.push_back({{"s", x.s}, {"e", x.e}, {"v1", x.v1}});
    P.extra["voltas"] = a;
}

bool addVolta(Project& P, double s0, double e0, double v1) {
    auto v = voltas(P);
    size_t n = v.size();
    v.push_back({s0, e0, v1});
    setVoltas(P, v);
    return voltas(P).size() == n + 1;
}

bool removeVoltaAt(Project& P, double beat) {
    auto v = voltas(P);
    auto it = std::find_if(v.begin(), v.end(), [&](auto& x) { return beat >= x.s - kEps && beat < x.e + x.v1 + kEps; });
    if (it == v.end()) return false;
    v.erase(it);
    setVoltas(P, v);
    return true;
}

std::vector<PlaySeg> playOrder(const std::vector<Volta>& v, double from, double end) {
    std::vector<PlaySeg> out;
    std::vector<int> pass(v.size(), 0);
    double pos = from;
    for (int guard = 0; pos < end - kEps && guard < 1000; ++guard) {
        double bnd = end, to = -1;
        size_t hit = v.size();
        for (size_t i = 0; i < v.size(); ++i) {
            double b = pass[i] == 0 ? v[i].e : pass[i] == 1 ? v[i].e - v[i].v1 : -1;
            if (b > pos + kEps && b < bnd) { bnd = b; to = pass[i] == 0 ? v[i].s : v[i].e; hit = i; }
        }
        out.push_back({pos, bnd});
        if (hit == v.size()) break;
        ++pass[hit];
        pos = to;
    }
    return out;
}

double playedLength(const std::vector<Volta>& v, double from, double end) {
    double t = 0;
    for (auto& g : playOrder(v, from, end)) t += g.b - g.a;
    return t;
}

void quantizeTake(double& t, double& d, double grid, double strength) {
    if (grid <= 0) return;
    strength = std::clamp(strength, 0.0, 1.0);
    double q = std::round(t / grid) * grid;
    t = std::max(0.0, t + (q - t) * strength);
    double qd = std::max(grid, std::round(d / grid) * grid);
    d = std::max(0.03, d + (qd - d) * strength);
}

// ======================================================================== montage temporel
void rippleInsert(Project& P, double at, double beats) {
    if (beats <= 0) return;
    for (auto& t : P.tracks)
        for (auto& r : t.regions) {
            if (r.s >= at - kEps) { r.s += beats; continue; }
            if (r.s + r.len <= at + kEps) continue;
            // la région traverse le point d'insertion : les notes suivantes glissent, la région s'allonge
            if (r.extra.contains("wav") || isDrummer(r)) { r.len += beats; continue; }
            double loc = at - r.s;
            for (auto& n : r.notes)
                if (n.t >= loc - kEps) n.t += beats;
            r.len += beats;
            if (!r.loop || r.ll >= r.len - beats - 1e-6) r.ll = r.len;
        }
    auto m = markers(P);
    for (auto& x : m)
        if (x.t >= at - kEps) x.t += beats;
    setMarkers(P, m);
    if (P.loopS >= at - kEps) P.loopS += beats;
    if (P.loopE >= at - kEps) P.loopE += beats;
    auto vv = voltas(P);
    for (auto& x : vv) {
        double v1s = x.e - x.v1;
        if (x.s >= at - kEps) x.s += beats;
        if (v1s >= at - kEps) v1s += beats;
        if (x.e >= at - kEps) x.e += beats;
        x.v1 = x.e - v1s;
    }
    setVoltas(P, vv);
    auto aa = adjusts(P);
    for (auto& x : aa) {
        if (x.s >= at - kEps) x.s += beats;
        if (x.e >= at - kEps) x.e += beats;
    }
    setAdjusts(P, aa);
}

void rippleDelete(Project& P, double a, double b) {
    if (b <= a + kEps) return;
    const double w = b - a;
    for (auto& t : P.tracks) {
        std::vector<Region> keep;
        for (auto& r : t.regions) {
            double rs = r.s, re = r.s + r.len;
            if (rs >= a - kEps && re <= b + kEps) continue;              // entièrement dans la plage : retirée
            if (rs >= b - kEps) { r.s -= w; keep.push_back(r); continue; }   // après : glisse
            if (re <= a + kEps) { keep.push_back(r); continue; }         // avant : inchangée
            // chevauchement : notes de la plage retirées, notes suivantes ramenées, région raccourcie
            double la = std::max(0.0, a - rs), lb = std::min(r.len, b - rs);
            if (!r.extra.contains("wav") && !isDrummer(r)) {
                std::vector<Note> nn;
                for (auto n : r.notes) {
                    if (n.t >= la - kEps && n.t < lb - kEps) continue;
                    if (n.t >= lb - kEps) n.t -= (lb - la);
                    else if (n.t + n.d > la) n.d = std::max(0.0625, la - n.t);
                    nn.push_back(n);
                }
                r.notes = std::move(nn);
            }
            if (rs < a) r.len -= (lb - la);
            else { r.s = a; r.len = re - b; for (auto& n : r.notes) n.t = std::max(0.0, n.t); }
            r.len = std::max(0.25, r.len);
            r.ll = r.loop ? std::min(r.ll, r.len) : r.len;
            keep.push_back(r);
        }
        t.regions = std::move(keep);
    }
    std::vector<Marker> m2;
    for (auto x : markers(P)) {
        if (x.t >= a - kEps && x.t < b - kEps) continue;
        if (x.t >= b - kEps) x.t -= w;
        m2.push_back(x);
    }
    setMarkers(P, m2);
    auto mv = [&](double& x) { x = x >= b ? x - w : x > a ? a : x; };
    mv(P.loopS);
    mv(P.loopE);
    if (P.loopE <= P.loopS + kEps) P.loopE = P.loopS + P.barBeats();
    auto vv = voltas(P);
    for (auto& x : vv) {   // une reprise touchée par la coupe est réajustée (supprimée si elle devient invalide)
        double v1s = x.e - x.v1;
        mv(x.s);
        mv(v1s);
        mv(x.e);
        x.v1 = x.e - v1s;
    }
    setVoltas(P, vv);
    auto aa = adjusts(P);
    for (auto& x : aa) { mv(x.s); mv(x.e); }
    setAdjusts(P, aa);
}

int razorNotes(Region& r, double local) {
    int n = 0;
    std::vector<Note> add;
    for (auto& x : r.notes)
        if (x.t < local - 1e-6 && x.t + x.d > local + 1e-6) {
            Note b = x;
            b.t = local;
            b.d = x.t + x.d - local;
            b.gl = 0;
            x.d = local - x.t;
            add.push_back(b);
            ++n;
        }
    r.notes.insert(r.notes.end(), add.begin(), add.end());
    return n;
}

// ======================================================================== expressions
std::vector<int> targetsOf(const Region& r, const std::vector<int>& sel) {
    std::vector<int> v;
    for (int i : sel)
        if (i >= 0 && i < int(r.notes.size())) v.push_back(i);
    if (v.empty())
        for (int i = 0; i < int(r.notes.size()); ++i) v.push_back(i);
    return v;
}

namespace {
// accords : notes regroupées par instant d'attaque (tolérance d'une triple-croche)
std::vector<std::vector<int>> chords(const Region& r, const std::vector<int>& idx) {
    std::vector<int> v = targetsOf(r, idx);
    std::sort(v.begin(), v.end(), [&](int a, int b) { return r.notes[size_t(a)].t < r.notes[size_t(b)].t; });
    std::vector<std::vector<int>> g;
    for (int i : v) {
        if (g.empty() || r.notes[size_t(i)].t - r.notes[size_t(g.back()[0])].t > 0.03) g.push_back({});
        g.back().push_back(i);
    }
    return g;
}
}  // namespace

void legato(Region& r, const std::vector<int>& idx) {
    auto g = chords(r, idx);
    for (size_t k = 0; k < g.size(); ++k) {
        double end = k + 1 < g.size() ? r.notes[size_t(g[k + 1][0])].t : -1;
        for (int i : g[k]) {
            Note& n = r.notes[size_t(i)];
            if (end > n.t) n.d = end - n.t;
        }
    }
}

void staccato(Region& r, const std::vector<int>& idx) {
    for (int i : targetsOf(r, idx)) r.notes[size_t(i)].d = std::max(0.0625, r.notes[size_t(i)].d * 0.5);
}

void arpeggiate(Region& r, const std::vector<int>& idx, double step, int mode) {
    for (auto& c : chords(r, idx)) {
        if (c.size() < 2) continue;
        std::sort(c.begin(), c.end(), [&](int a, int b) { return r.notes[size_t(a)].m < r.notes[size_t(b)].m; });
        std::vector<int> order = c;
        if (mode == 1) std::reverse(order.begin(), order.end());
        if (mode == 2) for (size_t k = c.size() - 1; k-- > 1;) order.push_back(c[k]);
        const double t0 = r.notes[size_t(c[0])].t;
        double total = 0;
        for (int i : c) total = std::max(total, r.notes[size_t(i)].d);
        // les notes en trop (aller-retour) : copies ajoutées
        std::vector<Note> extra;
        for (size_t k = 0; k < order.size(); ++k) {
            double st = t0 + double(k) * step;
            if (st >= t0 + total - 1e-6) break;
            Note n = r.notes[size_t(order[k])];
            n.t = st;
            n.d = std::min(step, t0 + total - st);
            if (k < c.size()) r.notes[size_t(order[k])] = n;
            else extra.push_back(n);
        }
        r.notes.insert(r.notes.end(), extra.begin(), extra.end());
    }
}

void strum(Region& r, const std::vector<int>& idx, double spread) {
    for (auto& c : chords(r, idx)) {
        std::sort(c.begin(), c.end(), [&](int a, int b) { return r.notes[size_t(a)].m < r.notes[size_t(b)].m; });
        for (size_t k = 0; k < c.size(); ++k) {
            Note& n = r.notes[size_t(c[k])];
            double dt = spread * double(k);
            n.t += dt;
            n.d = std::max(0.0625, n.d - dt);
        }
    }
}

void invert(Region& r, const std::vector<int>& idx) {
    auto v = targetsOf(r, idx);
    if (v.empty()) return;
    int first = v[0];
    for (int i : v)
        if (r.notes[size_t(i)].t < r.notes[size_t(first)].t) first = i;
    int axis = r.notes[size_t(first)].m;
    for (int i : v) r.notes[size_t(i)].m = std::clamp(2 * axis - r.notes[size_t(i)].m, 0, 127);
}

void retrograde(Region& r, const std::vector<int>& idx) {
    auto v = targetsOf(r, idx);
    if (v.empty()) return;
    double a = 1e18, b = -1e18;
    for (int i : v) { a = std::min(a, r.notes[size_t(i)].t); b = std::max(b, r.notes[size_t(i)].t + r.notes[size_t(i)].d); }
    for (int i : v) {
        Note& n = r.notes[size_t(i)];
        n.t = a + (b - (n.t + n.d));
    }
}

void velocityRamp(Region& r, const std::vector<int>& idx, int v0, int v1) {
    auto v = targetsOf(r, idx);
    if (v.empty()) return;
    double a = 1e18, b = -1e18;
    for (int i : v) { a = std::min(a, r.notes[size_t(i)].t); b = std::max(b, r.notes[size_t(i)].t); }
    for (int i : v) {
        double f = b > a ? (r.notes[size_t(i)].t - a) / (b - a) : 1;
        r.notes[size_t(i)].v = std::clamp(int(std::lround(v0 + (v1 - v0) * f)), 1, 127);
    }
}

void humanize(Region& r, const std::vector<int>& idx, double timing, double vel, uint32_t seed) {
    uint32_t s = seed ? seed : 1;
    auto rnd = [&] { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return double(s) / 4294967296.0 - 0.5; };   // [-0.5, 0.5)
    for (int i : targetsOf(r, idx)) {
        Note& n = r.notes[size_t(i)];
        n.t = std::max(0.0, n.t + rnd() * 2 * timing);
        n.v = std::clamp(int(std::lround(n.v + rnd() * 2 * vel)), 1, 127);
    }
}

int snapToMarkers(Region& r, const std::vector<int>& idx, const std::vector<Marker>& m, double regionStart, double tol) {
    int n = 0;
    for (int i : targetsOf(r, idx)) {
        Note& x = r.notes[size_t(i)];
        double best = 1e18, at = 0;
        for (auto& k : m) {
            double d = std::fabs(regionStart + x.t - k.t);
            if (d < best) { best = d; at = k.t - regionStart; }
        }
        if (best <= tol && at >= 0 && std::fabs(at - x.t) > 1e-9) { x.t = at; ++n; }
    }
    return n;
}

int splitHands(const Region& r, int idx, int split) { return r.notes[size_t(idx)].m >= split ? 0 : 1; }

int handMode(const Track& t) { return t.extra.contains("hand") && t.extra["hand"].is_number_integer() ? std::clamp(t.extra["hand"].get<int>(), 0, 2) : 0; }
bool handPlays(int mode, int midi, int split) { return mode == 0 || (mode == 1 ? midi >= split : midi < split); }

// ======================================================================== motifs liés
std::string linkOf(const Region& r) { return r.extra.contains("link") && r.extra["link"].is_string() ? r.extra["link"].get<std::string>() : ""; }

std::string duplicateLinked(Project& P, const std::string& rid, const std::string& newRid, const std::string& linkId) {
    Track* ow = nullptr;
    Region* x = P.region(rid, &ow);
    if (!x || !ow) return "";
    std::string link = linkOf(*x);
    if (link.empty()) {
        link = linkId;
        x->extra["link"] = link;
        if (x->name.empty()) x->name = "Motif";
    }
    Region c = *x;
    c.id = newRid;
    c.s = x->s + x->len;
    ow->regions.push_back(c);
    return link;
}

int propagateLinked(Project& P, const std::string& srcRid) {
    Region* src = P.region(srcRid);
    if (!src) return 0;
    std::string link = linkOf(*src);
    if (link.empty()) return 0;
    Region copy = *src;
    int n = 0;
    for (auto& t : P.tracks)
        for (auto& r : t.regions) {
            if (r.id == srcRid || linkOf(r) != link) continue;
            bool same = r.notes.size() == copy.notes.size() && std::fabs(r.ll - copy.ll) < 1e-9 && r.name == copy.name;
            for (size_t i = 0; same && i < r.notes.size(); ++i) {
                const Note &a = r.notes[i], &b = copy.notes[i];
                same = a.t == b.t && a.d == b.d && a.m == b.m && a.v == b.v && a.gl == b.gl && a.gs == b.gs && a.gc == b.gc;
            }
            if (same) continue;
            r.notes = copy.notes;
            r.name = copy.name;
            if (r.loop && copy.loop) r.ll = copy.ll;
            ++n;
        }
    return n;
}

void makeUnique(Project& P, const std::string& rid) {
    if (Region* r = P.region(rid)) {
        r->extra.erase("link");
        if (!r->name.empty()) r->name += " (variante)";
    }
}

int linkCount(const Project& P, const std::string& link) {
    if (link.empty()) return 0;
    int n = 0;
    for (auto& t : P.tracks)
        for (auto& r : t.regions) n += linkOf(r) == link;
    return n;
}

// ======================================================================== clips audio
ClipPitch clipPitch(const Region& r) {
    ClipPitch c;
    if (r.extra.contains("semis") && r.extra["semis"].is_number()) c.semis = std::clamp(r.extra["semis"].get<double>(), -24.0, 24.0);
    if (r.extra.contains("lockTempo") && r.extra["lockTempo"].is_boolean()) c.lockTempo = r.extra["lockTempo"].get<bool>();
    return c;
}

float clipSample(const std::vector<float>& pcm, double T, double ratio, bool lock, int W) {
    auto at = [&](double x) -> float {
        if (x < 0) return 0.f;
        size_t i = size_t(x);
        if (i + 1 >= pcm.size()) return i < pcm.size() ? pcm[i] : 0.f;
        float f = float(x - double(i));
        return pcm[i] + (pcm[i + 1] - pcm[i]) * f;
    };
    if (std::fabs(ratio - 1) < 1e-9) return at(T);
    if (!lock) return at(T * ratio);
    // deux grains décalés d'une demi-fenêtre ; chaque grain relit la source à la vitesse « ratio »
    // depuis son instant de départ : position = T + phase·W·(ratio − 1), fenêtre de Hann (somme constante).
    float y = 0;
    for (int k = 0; k < 2; ++k) {
        double ph = T / W + 0.5 * k;
        ph -= std::floor(ph);
        double w = std::sin(kPi * ph);
        y += float(w * w) * at(T + ph * W * (ratio - 1));
    }
    return y;
}

}  // namespace sq::montage

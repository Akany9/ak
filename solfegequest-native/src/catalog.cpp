#include "catalog.hpp"

#include <algorithm>

#include "assets.hpp"
#include "icons.hpp"

namespace sq {

Catalog& catalog() {
    static Catalog c;
    return c;
}

const Instrument* Catalog::inst(const std::string& id) const {
    for (auto& i : instruments)
        if (i.id == id) return &i;
    return nullptr;
}

int Catalog::totalLessons() const {
    int n = 0;
    for (auto& c : chapters) n += c.lessons;
    return n;
}

const char* Catalog::chapterIcon(const std::string& n) {
    if (n == "activity") return ICON_ACTIVITY;
    if (n == "clock") return ICON_CLOCK;
    if (n == "hash") return ICON_HASH;
    if (n == "trending-up") return ICON_TRENDING;
    if (n == "arrow-up-right") return ICON_ARROW_UR;
    if (n == "layers") return ICON_CHORDS;
    if (n == "volume-2") return ICON_VOLUME;
    if (n == "book-open") return ICON_BOOK;
    if (n == "headphones") return ICON_HEADPHONES;
    if (n == "compass") return ICON_COMPASS;
    return ICON_MUSIC;
}

const char* Catalog::icon(const std::string& instId) const {
    const Instrument* i = inst(instId);
    if (!i) return ICON_MUSIC;
    if (i->drum) return ICON_DRUM;
    const std::string& c = i->cat;
    if (c == "Clavier") return ICON_PIANO;
    if (c == "Guitare") return ICON_GUITAR;
    if (c == "Basse") return ICON_BARS;
    if (c == "Cordes") return ICON_VIOLIN;
    if (c == "Vents") return ICON_WIND;
    if (c == "Synthé") return ICON_WAVE;
    if (c == "Voix") return ICON_MIC;
    if (c == "Percussions") return ICON_DRUM;
    if (c == "Monde") return ICON_GLOBE;
    return ICON_MUSIC;
}

void Catalog::load() {
    instruments.reserve(1024);   // les banques importées s'ajoutent sans déplacer les instruments (lus par le fil audio)
    json d;
    try {
        d = json::parse(asset(Asset::Data).view());
    } catch (...) {
        return;
    }
    for (auto& j : d["ins"]) {
        Instrument i;
        i.id = j.value("id", "");
        i.name = j.value("n", i.id);
        i.cat = j.value("cat", "Autres");
        i.drum = j.value("drum", false);
        if (j.contains("pack") && j["pack"].is_string()) i.pack = j["pack"];
        if (j.contains("ctl") && j["ctl"].is_array())
            for (auto& c : j["ctl"])
                if (c.is_array() && c.size() >= 3 && c[0].is_string()) i.ctl.push_back({c[0].get<std::string>(), c[1].get<std::string>(), c[2].get<float>()});
        if (i.id == "sampler" || i.id == "sf2") continue;  // nécessitent un fichier externe
        instruments.push_back(i);
        if (std::find(categories.begin(), categories.end(), i.cat) == categories.end()) categories.push_back(i.cat);
    }
    if (d.contains("patches"))
        for (auto& j : d["patches"]) {
            Patch pt;
            pt.cat = j.value("c", "");
            pt.name = j.value("n", "");
            pt.inst = j.value("inst", "");
            pt.p = j.contains("p") ? j["p"] : json::object();
            pt.fx = j.contains("fx") ? j["fx"] : json::object();
            if (inst(pt.inst)) patches.push_back(pt);
        }
    // guitares électriques : sons de styles (ampli, pédales, égaliseur), à combiner avec les slides du piano roll
    {
        auto amp = [](const char* type, float gain, float tone, float dist, float rev, float echo = 0, float echot = 0.4f) {
            return json{{"on", true}, {"type", type}, {"p", {{"gain", gain}, {"tone", tone}, {"dist", dist}, {"rev", rev}, {"echo", echo}, {"echot", echot}}}};
        };
        auto ped = [](const char* type, json p) { return json{{"type", type}, {"on", true}, {"p", p}}; };
        auto eq = [](float low, float mid, float high) { return json{{"low", low}, {"mid", mid}, {"midf", 0.5}, {"high", high}, {"lowcut", 0.1}}; };
        struct G { const char* n; const char* inst; json p, fx; };
        const G gs[] = {
            {"Électrique — Merseybeat 60s (type Beatles)", "eclean", {{"bright", 0.6}},
             {{"amp", amp("british", 0.3f, 0.6f, 0, 0.2f)}, {"comp", 0.25}, {"eq", eq(0, 0.12f, 0.08f)}}},
            {"Électrique — Jangle 12 cordes (type The Hollies)", "eclean", {{"bright", 0.75}},
             {{"amp", amp("clean", 0.35f, 0.7f, 0, 0.25f)},
              {"pedals", {ped("octave", {{"mix", 0.32}, {"tone", 0.6}, {"level", 0.6}}), ped("chorus", {{"rate", 0.2}, {"depth", 0.3}, {"mix", 0.35}})}},
              {"comp", 0.3}}},
            {"Électrique — Rock'n'roll crunch (type Rolling Stones)", "edrive", {{"drive", 0.35}, {"bright", 0.55}},
             {{"amp", amp("british", 0.6f, 0.55f, 0.2f, 0.12f)}, {"pedals", {ped("drive", {{"drive", 0.35}, {"tone", 0.55}, {"level", 0.55}})}}}},
            {"Électrique — Thrash métal (type Metallica)", "edrive", {{"drive", 0.9}, {"bright", 0.45}},
             {{"amp", amp("stack", 0.85f, 0.45f, 0.7f, 0.05f)},
              {"pedals", {ped("drive", {{"drive", 0.2}, {"tone", 0.7}, {"level", 0.6}}), ped("comp", {{"amount", 0.45}, {"level", 0.55}})}},
              {"eq", eq(0.2f, -0.35f, 0.15f)}}},
            {"Électrique — Soul / Motown", "eclean", {{"bright", 0.55}},
             {{"amp", amp("clean", 0.3f, 0.55f, 0, 0.2f)}, {"pedals", {ped("trem", {{"rate", 0.5}, {"depth", 0.35}})}}, {"comp", 0.3}}},
            {"Électrique — Jazz (archtop chaud)", "eclean", {{"bright", 0.25}},
             {{"amp", amp("clean", 0.3f, 0.3f, 0, 0.18f)}, {"eq", eq(0.15f, 0, -0.3f)}}},
            {"Électrique — Rumba (catalane / congolaise)", "eclean", {{"bright", 0.65}},
             {{"amp", amp("clean", 0.35f, 0.65f, 0, 0.3f, 0.2f, 0.3f)}, {"pedals", {ped("chorus", {{"rate", 0.3}, {"depth", 0.25}, {"mix", 0.3}})}}}},
            {"Électrique — Cuba (son, tres électrique)", "eclean", {{"bright", 0.7}},
             {{"amp", amp("clean", 0.4f, 0.7f, 0, 0.22f)},
              {"pedals", {ped("octave", {{"mix", 0.45}, {"tone", 0.6}, {"level", 0.6}}), ped("chorus", {{"rate", 0.25}, {"depth", 0.2}, {"mix", 0.25}})}}}},
            {"Électrique — Tango (nuevo)", "eclean", {{"bright", 0.4}},
             {{"amp", amp("clean", 0.3f, 0.45f, 0, 0.35f)}, {"pedals", {ped("delay", {{"time", 0.3}, {"fb", 0.25}, {"mix", 0.15}, {"tone", 0.45}})}}}},
        };
        for (auto& g : gs) {
            Patch pt;
            pt.cat = "guitare";
            pt.name = g.n;
            pt.inst = g.inst;
            pt.p = g.p;
            pt.fx = g.fx;
            if (inst(pt.inst)) patches.push_back(pt);
        }
    }
    if (d.contains("loopStyles"))
        for (auto& j : d["loopStyles"])
            loopStyles.push_back({j.value("id", ""), j.value("n", ""), j.value("from", ""), j.value("mode", "maj"), j.value("info", ""), j.value("bpm", 110.0)});
    for (auto& j : d["loops"]) {
        Loop l;
        l.id = j.value("id", "");
        l.name = j.value("n", "");
        l.cat = j.value("cat", "");
        l.inst = j.value("inst", "grand");
        l.mode = j.value("mode", "maj");
        l.bars = j.value("bars", 4);
        for (auto& n : j["notes"]) l.notes.push_back({n.value("t", 0.0), n.value("d", 1.0), n.value("m", 60), n.value("v", 92)});
        l.style = j.value("style", "");
        l.tags = j.value("tags", "");
        l.bpm = j.value("bpm", 0.0);
        l.vol = j.value("vol", -1.0f);
        l.hasPan = j.contains("pan");
        l.pan = j.value("pan", 0.0f);
        if (j.contains("p") && j["p"].is_object()) l.p = j["p"];
        loops.push_back(std::move(l));
    }
    for (auto& j : d["progs"]) {
        Progression p;
        p.id = j.value("id", "");
        p.name = j.value("n", "");
        p.mode = j.value("mode", "maj");
        if (j.contains("raw")) {
            p.sub = j["raw"].value("sub", "");
            if (j["raw"].contains("deg"))
                for (auto& x : j["raw"]["deg"]) p.degrees.push_back(x.get<int>());
            p.sev = j["raw"].value("sev", false);
            p.domV = j["raw"].value("domV", false);
            p.dom = j["raw"].value("dom", false);
        }
        if (!p.degrees.empty()) progs.push_back(p);
    }
    for (auto& j : d["eduChapters"]) {
        Chapter c{j.value("id", ""), j.value("n", ""), j.value("d", ""), j.value("ic", "music"), int(j["lessons"].size()), {}};
        for (auto& l : j["lessons"]) c.list.push_back({l.value("id", ""), l.value("n", ""), l.value("min", 0)});
        chapters.push_back(std::move(c));
    }
    if (d.contains("gloss"))
        for (auto& g : d["gloss"])
            if (g.is_array() && g.size() >= 3)
                gloss.push_back({g[0].get<std::string>(), g[1].get<std::string>(), g[2].get<std::string>(), g.size() > 3 && g[3].is_string() ? g[3].get<std::string>() : ""});
    demo = d["demo"];
}

const std::vector<PatchCat>& patchCats() {
    static const std::vector<PatchCat> v = {{"piano", "Pianos & claviers", "piano"}, {"cordes", "Cordes", "feather"}, {"guitare", "Guitares", "guitar"},
                                            {"basse", "Basses", "bars"},           {"synthe", "Synthés", "cpu"},  {"vents", "Vents", "wind"},
                                            {"monde", "Monde & percussions", "globe"}, {"voix", "Voix & chœurs", "mic"}, {"batt", "Batteries", "drum"}};
    return v;
}

}  // namespace sq

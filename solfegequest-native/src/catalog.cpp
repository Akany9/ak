#include "catalog.hpp"

#include <array>
#include <string_view>

#include "core/analog.hpp"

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
    // cloches réalistes (synthèse modale, core/bell.hpp ; cloches tubulaires enregistrées si les sons HD sont inclus),
    // instruments africains enregistrés (sons HD), synthétiseurs analogiques (core/analog.hpp)
    std::vector<std::array<const char*, 3>> extra = {{"bells", "Cloche d'église", "Percussions"},
                                                     {"tubular", "Cloches tubulaires", "Percussions"},
                                                     {"timpani", "Timbales", "Percussions"},
                                                     {"balafon", "Balafon (Afrique de l'Ouest)", "Monde"},
                                                     {"mbira", "Mbira (Zimbabwe)", "Monde"},
                                                     {"dantranh", "Dan tranh (cithare vietnamienne)", "Monde"},
                                                     {"ejazz", "Guitare jazz (archtop)", "Guitare"},
                                                     {"ukulele", "Ukulélé / cavaquinho", "Guitare"}};
    for (const auto& a : analog::kPresets) extra.push_back({a.id, a.name, "Synthé"});
    for (auto [id, nm, cat] : extra) {
        Instrument i;
        i.id = id;
        i.name = nm;
        i.cat = cat;
        if (std::string_view(cat) == "Synthé")   // Smart Controls des synthés analogiques : temps d'enveloppe, brillance
            i.ctl = {{"atk", "Attaque", 0.5f}, {"rel", "Relâche", 0.5f}, {"cut", "Brillance", 1.f}};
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
    // banque « Sombre » (créations originales) : cloches sombres, leads, arpèges, nappes, vents et claviers nocturnes,
    // obtenus par réglage des instruments intégrés (filtres fermés, longues réverbérations, échos, modulations lentes)
    {
        auto ped = [](const char* type, json p) { return json{{"type", type}, {"on", true}, {"p", p}}; };
        auto eq = [](float low, float mid, float high, float lowcut = 0.f) { return json{{"low", low}, {"mid", mid}, {"midf", 0.4}, {"high", high}, {"lowcut", lowcut}}; };
        struct G { const char* n; const char* inst; json p, fx; };
        const G gs[] = {
            // cloches
            {"Cloches — Crypte", "tubular", json::object(), {{"rev", 0.6}, {"del", 0.18}, {"eq", eq(0.12f, -0.05f, -0.25f)}}},
            {"Cloches — Verre noir", "vibes", {{"trem", 0.15}, {"sus", 0.8}}, {{"rev", 0.55}, {"del", 0.3}, {"pedals", {ped("chorus", {{"rate", 0.12}, {"depth", 0.45}, {"mix", 0.35}})}}}},
            {"Cloches — Glas lointain", "bells", json::object(), {{"rev", 0.72}, {"amb", 0.45}, {"eq", eq(0.15f, 0, -0.4f, 0.05f)}}},
            {"Cloches — Carillon de bronze", "bells", json::object(), {{"rev", 0.45}, {"amb", 0.2}}},
            {"Cloches — Tubulaires d'orchestre", "tubular", json::object(), {{"rev", 0.4}}},
            {"Cloches — Boîte à musique hantée", "kalimba", {{"sus", 0.75}}, {{"rev", 0.5}, {"del", 0.35}, {"pedals", {ped("trem", {{"rate", 0.18}, {"depth", 0.3}})}}}},
            {"Cloches — Lune d'acier", "epiano", {{"bright", 0.7}, {"rel", 0.8}, {"trem", 0.1}}, {{"rev", 0.6}, {"del", 0.28}, {"pedals", {ped("phaser", {{"rate", 0.08}, {"depth", 0.5}, {"mix", 0.35}})}}}},
            // leads
            {"Lead — Sirène de minuit", "lead", {{"cut", 0.38}, {"res", 0.55}, {"det", 0.4}, {"vib", 0.35}, {"rel", 0.5}}, {{"rev", 0.4}, {"del", 0.32}}},
            {"Lead — Lame froide", "sqlead", {{"cut", 0.45}, {"pw", 0.25}, {"vib", 0.2}}, {{"rev", 0.3}, {"del", 0.25}, {"pedals", {ped("drive", {{"drive", 0.25}, {"tone", 0.35}, {"level", 0.5}})}}}},
            {"Lead — Spectre", "lead", {{"cut", 0.3}, {"res", 0.3}, {"det", 0.65}, {"vib", 0.5}, {"rel", 0.7}}, {{"rev", 0.65}, {"pedals", {ped("chorus", {{"rate", 0.2}, {"depth", 0.5}, {"mix", 0.4}})}}}},
            // arpèges
            {"Arpège — Pluie d'encre", "pluck", {{"cut", 0.35}, {"dec", 0.45}}, {{"rev", 0.45}, {"del", 0.45}}},
            {"Arpège — Horloge brisée", "pluck", {{"cut", 0.55}, {"dec", 0.25}}, {{"rev", 0.35}, {"del", 0.5}, {"pedals", {ped("phaser", {{"rate", 0.3}, {"depth", 0.6}, {"mix", 0.4}})}}}},
            {"Arpège — Harpe des ombres", "harp", {{"bright", 0.3}, {"sus", 0.6}}, {{"rev", 0.55}, {"del", 0.3}, {"eq", eq(0.1f, -0.15f, -0.25f)}}},
            // nappes
            {"Nappe — Brume d'hiver", "pad", {{"atk", 0.7}, {"cut", 0.3}, {"rel", 0.85}}, {{"rev", 0.7}, {"amb", 0.3}, {"pedals", {ped("chorus", {{"rate", 0.1}, {"depth", 0.55}, {"mix", 0.45}})}}}},
            {"Nappe — Cathédrale engloutie", "sweep", {{"lfo", 0.15}, {"cut", 0.3}, {"atk", 0.65}}, {{"rev", 0.85}, {"amb", 0.4}, {"eq", eq(0.2f, -0.1f, -0.4f)}}},
            {"Nappe — Abîme", "tosc", {{"cut", 0.22}, {"res", 0.35}, {"atk", 0.75}, {"rel", 0.9}}, {{"rev", 0.75}, {"del", 0.2}, {"pedals", {ped("phaser", {{"rate", 0.05}, {"depth", 0.7}, {"mix", 0.4}})}}}},
            {"Nappe — Chœur fantôme", "choir", {{"vowel", 0.2}, {"size", 0.85}, {"vib", 0.3}, {"breath", 0.5}, {"atk", 0.7}, {"rel", 0.8}}, {{"rev", 0.8}, {"amb", 0.35}}},
            {"Nappe — Cordes sous la glace", "strings", {{"atk", 0.6}, {"cut", 0.35}, {"vib", 0.25}}, {{"rev", 0.7}, {"eq", eq(0.1f, -0.2f, -0.35f)}}},
            // vents et claviers nocturnes
            {"Vents — Souffle du marais", "flute", {{"vib", 0.25}, {"breath", 0.8}}, {{"rev", 0.6}, {"del", 0.25}, {"eq", eq(0.1f, 0, -0.3f)}}},
            {"Vents — Cor du brouillard", "horn", {{"bright", 0.2}}, {{"rev", 0.7}, {"amb", 0.3}}},
            {"Claviers — Orgue des profondeurs", "pipeorg", {{"bright", 0.25}}, {{"rev", 0.8}, {"eq", eq(0.3f, -0.1f, -0.3f)}}},
            {"Claviers — Piano nocturne", "epiano", {{"bright", 0.2}, {"rel", 0.7}, {"trem", 0.25}}, {{"rev", 0.5}, {"del", 0.18}, {"comp", 0.2}}},
            {"Basse — Grondement", "bsynth", {{"cut", 0.25}, {"res", 0.4}, {"env", 0.3}}, {{"rev", 0.1}, {"pedals", {ped("drive", {{"drive", 0.3}, {"tone", 0.3}, {"level", 0.55}})}}}},
        };
        for (auto& g : gs) {
            Patch pt;
            pt.cat = "sombre";
            pt.name = g.n;
            pt.inst = g.inst;
            pt.p = g.p;
            pt.fx = g.fx;
            if (inst(pt.inst)) patches.push_back(pt);
        }
    }
    // Synthés analogiques et styles : réglages de mixage relevés dans la pratique des studios (prises directes, amplis,
    // compression, réverbérations à plaque ou de pièce, échos à bande), appliqués aux instruments intégrés.
    // Créations originales : aucun son ni preset de produit commercial n'est copié.
    {
        auto amp = [](const char* type, float gain, float tone, float dist, float rev, float echo = 0, float echot = 0.4f) {
            return json{{"on", true}, {"type", type}, {"p", {{"gain", gain}, {"tone", tone}, {"dist", dist}, {"rev", rev}, {"echo", echo}, {"echot", echot}}}};
        };
        auto ped = [](const char* type, json p) { return json{{"type", type}, {"on", true}, {"p", p}}; };
        auto eq = [](float low, float mid, float high, float lowcut = 0.1f, float midf = 0.5f) {
            return json{{"low", low}, {"mid", mid}, {"midf", midf}, {"high", high}, {"lowcut", lowcut}};
        };
        struct G { const char* c; const char* n; const char* inst; json p, fx; };
        const G gs[] = {
            // ---------------------------------------------------------------- synthés analogiques
            {"analog", "Nappe — Polysynthé chaud (chorus stéréo)", "an-pad", json::object(),
             {{"rev", 0.45}, {"pedals", {ped("chorus", {{"rate", 0.25}, {"depth", 0.5}, {"mix", 0.45}})}}, {"eq", eq(0.05f, -0.1f, 0.05f, 0.15f)}}},
            {"analog", "Cordes synthé — Disco de Philadelphie", "an-strings", json::object(),
             {{"rev", 0.4}, {"pedals", {ped("chorus", {{"rate", 0.45}, {"depth", 0.55}, {"mix", 0.5}})}}, {"eq", eq(-0.1f, 0, 0.15f, 0.25f)}}},
            {"analog", "Cordes synthé — Ensemble des années 70 (phaser)", "an-strings", {{"atk", 0.6}},
             {{"rev", 0.45}, {"pedals", {ped("phaser", {{"rate", 0.12}, {"depth", 0.55}, {"mix", 0.4}}), ped("chorus", {{"rate", 0.5}, {"depth", 0.5}, {"mix", 0.4}})}}}},
            {"analog", "Cuivres synthé — Fanfare des années 80", "an-brass", json::object(),
             {{"rev", 0.3}, {"comp", 0.3}, {"pedals", {ped("chorus", {{"rate", 0.3}, {"depth", 0.3}, {"mix", 0.3}})}}}},
            {"analog", "PWM — Nappe soul", "an-pwm", json::object(), {{"rev", 0.4}, {"del", 0.12}}},
            {"analog", "Supersaw — Danse / trance", "an-supersaw", json::object(),
             {{"rev", 0.35}, {"del", 0.22}, {"comp", 0.35}, {"eq", eq(-0.1f, -0.05f, 0.2f, 0.3f)}}},
            {"analog", "Polysynthé — Accords synthwave", "an-poly", json::object(),
             {{"rev", 0.4}, {"del", 0.25}, {"pedals", {ped("chorus", {{"rate", 0.3}, {"depth", 0.45}, {"mix", 0.4}})}}}},
            {"analog", "Nappe de verre — Ambient", "an-glass", json::object(), {{"rev", 0.7}, {"del", 0.35}, {"amb", 0.25}}},
            {"analog", "Lead — Mono analogique (solo)", "an-lead", json::object(),
             {{"rev", 0.25}, {"del", 0.28}, {"pedals", {ped("drive", {{"drive", 0.2}, {"tone", 0.55}, {"level", 0.55}})}}}},
            {"analog", "Lead — G-funk sifflé", "an-funk", json::object(), {{"rev", 0.3}, {"del", 0.2}}},
            {"analog", "Basse — Analogique ronde (funk)", "an-bass", json::object(), {{"comp", 0.4}, {"eq", eq(0.2f, -0.1f, 0, 0)}}},
            {"analog", "Basse — Acid (résonante)", "an-bass", {{"cut", 0.8}},
             {{"comp", 0.3}, {"pedals", {ped("drive", {{"drive", 0.45}, {"tone", 0.6}, {"level", 0.5}})}}, {"del", 0.12}}},
            {"analog", "Bourdon — Musique de film sombre", "an-drone", json::object(), {{"rev", 0.75}, {"amb", 0.35}, {"eq", eq(0.15f, -0.15f, -0.2f, 0.05f)}}},
            {"analog", "Balayage — Filtre lent", "an-sweep", json::object(),
             {{"rev", 0.55}, {"pedals", {ped("phaser", {{"rate", 0.06}, {"depth", 0.4}, {"mix", 0.3}})}}}},
            {"analog", "Clavier — Pluck synthwave", "an-keys", json::object(), {{"rev", 0.35}, {"del", 0.4}}},
            {"analog", "Voix synthé — Néo-soul", "an-vox", json::object(), {{"rev", 0.5}, {"pedals", {ped("chorus", {{"rate", 0.2}, {"depth", 0.4}, {"mix", 0.35}})}}}},
            // ---------------------------------------------------------------- guitares du monde
            {"styles", "Guitare — Highlife (Ghana, cristalline)", "eclean", {{"bright", 0.75}},
             {{"amp", amp("clean", 0.35f, 0.72f, 0, 0.18f, 0.15f, 0.25f)}, {"comp", 0.3}, {"eq", eq(-0.15f, 0.1f, 0.2f, 0.25f, 0.6f)}}},
            {"styles", "Guitare — Soukous / sebene (Congo, aiguë)", "eclean", {{"bright", 0.8}},
             {{"amp", amp("clean", 0.4f, 0.78f, 0, 0.15f, 0.22f, 0.2f)},
              {"pedals", {ped("chorus", {{"rate", 0.35}, {"depth", 0.25}, {"mix", 0.3}})}}, {"comp", 0.35}, {"eq", eq(-0.2f, 0.15f, 0.2f, 0.3f, 0.65f)}}},
            {"styles", "Guitare — Afrobeat (étouffée, percussive)", "muted", json::object(),
             {{"amp", amp("clean", 0.4f, 0.7f, 0, 0.08f)}, {"comp", 0.5}, {"eq", eq(-0.25f, 0.2f, 0.15f, 0.35f, 0.6f)}}},
            {"styles", "Guitare — Mbalax / désert (sahélienne)", "eclean", {{"bright", 0.6}},
             {{"amp", amp("british", 0.45f, 0.6f, 0.1f, 0.25f, 0.2f, 0.35f)}, {"pedals", {ped("delay", {{"time", 0.35}, {"fb", 0.3}, {"mix", 0.2}, {"tone", 0.45}})}}}},
            {"styles", "Tres cubain — Son montuno (octaves doublées)", "nylon", {{"bright", 0.8}},
             {{"pedals", {ped("octave", {{"mix", 0.5}, {"tone", 0.7}, {"level", 0.6}})}}, {"comp", 0.25}, {"rev", 0.2}, {"eq", eq(-0.1f, 0.15f, 0.2f, 0.2f, 0.6f)}}},
            {"styles", "Guitare — Bossa nova (nylon intime)", "nylon", {{"bright", 0.4}}, {{"rev", 0.18}, {"comp", 0.15}, {"eq", eq(0.05f, -0.05f, -0.05f)}}},
            {"styles", "Violão — Samba / choro (nylon brillant)", "nylon", {{"bright", 0.65}}, {{"rev", 0.22}, {"comp", 0.25}}},
            {"styles", "Cavaquinho — Samba / pagode", "ukulele", json::object(), {{"rev", 0.2}, {"comp", 0.3}, {"eq", eq(-0.2f, 0.1f, 0.2f, 0.3f)}}},
            {"styles", "Ukulélé — Chaleureux", "ukulele", json::object(), {{"rev", 0.25}}},
            {"styles", "Guitare — Kompa / zouk (chorus)", "eclean", {{"bright", 0.65}},
             {{"amp", amp("clean", 0.35f, 0.65f, 0, 0.2f)}, {"pedals", {ped("chorus", {{"rate", 0.3}, {"depth", 0.45}, {"mix", 0.4}})}}, {"comp", 0.3}}},
            {"styles", "Guitare — Reggae (skank)", "eclean", {{"bright", 0.6}},
             {{"amp", amp("clean", 0.35f, 0.6f, 0, 0.2f, 0.25f, 0.375f)}, {"comp", 0.4}, {"eq", eq(-0.3f, 0.15f, 0.1f, 0.4f)}}},
            {"styles", "Guitare — Flamenco / rumba catalane", "nylon", {{"bright", 0.75}}, {{"rev", 0.25}, {"comp", 0.3}}},
            // ---------------------------------------------------------------- soul, jazz, RnB, rock
            {"styles", "Jazz — Archtop micro manche (Wes, Grant)", "ejazz", json::object(),
             {{"amp", amp("clean", 0.3f, 0.35f, 0, 0.15f)}, {"eq", eq(0.1f, 0.05f, -0.3f)}, {"rev", 0.15}}},
            {"styles", "Jazz — Soul jazz (orgue + guitare)", "ejazz", json::object(),
             {{"amp", amp("clean", 0.35f, 0.45f, 0, 0.22f)}, {"comp", 0.2}, {"eq", eq(0.05f, 0.1f, -0.15f)}}},
            {"styles", "Soul — Guitare Motown (claire, tremolo)", "eclean", {{"bright", 0.6}},
             {{"amp", amp("clean", 0.3f, 0.6f, 0, 0.25f)}, {"pedals", {ped("trem", {{"rate", 0.55}, {"depth", 0.3}})}}, {"comp", 0.35}}},
            {"styles", "RnB — Guitare néo-soul (chorus, accords neuvièmes)", "ejazz", json::object(),
             {{"amp", amp("clean", 0.3f, 0.5f, 0, 0.25f)}, {"pedals", {ped("chorus", {{"rate", 0.22}, {"depth", 0.4}, {"mix", 0.35}})}}, {"comp", 0.3}}},
            {"styles", "RnB — Piano électrique (trémolo stéréo)", "epiano", {{"trem", 0.45}, {"bright", 0.45}},
             {{"rev", 0.3}, {"comp", 0.3}, {"pedals", {ped("chorus", {{"rate", 0.2}, {"depth", 0.3}, {"mix", 0.25}})}}}},
            {"styles", "Funk — Guitare scratch (wah)", "muted", json::object(),
             {{"amp", amp("clean", 0.4f, 0.7f, 0, 0.1f)}, {"pedals", {ped("wah", {{"pedal", 0.6}, {"auto", 0.55}, {"q", 0.6}})}}, {"comp", 0.5}}},
            {"styles", "Rock 60s — Jangle 12 cordes (type The Hollies)", "eclean", {{"bright", 0.8}},
             {{"amp", amp("clean", 0.35f, 0.75f, 0, 0.22f)},
              {"pedals", {ped("comp", {{"amount", 0.55}, {"level", 0.55}}), ped("octave", {{"mix", 0.35}, {"tone", 0.65}, {"level", 0.6}})}}}},
            {"styles", "Rock 60s — Riff en accord ouvert (type Rolling Stones)", "edrive", {{"drive", 0.3}, {"bright", 0.6}},
             {{"amp", amp("british", 0.55f, 0.6f, 0.18f, 0.12f)}, {"eq", eq(0, 0.15f, 0.05f, 0.15f, 0.55f)}}},
            {"styles", "Rock — Fuzz psychédélique 1967", "edrive", {{"drive", 0.5}},
             {{"amp", amp("british", 0.6f, 0.5f, 0.3f, 0.2f)}, {"pedals", {ped("fuzz", {{"fuzz", 0.65}, {"tone", 0.55}, {"level", 0.5}})}}}},
            {"styles", "Blues — Crunch de combo (micro manche)", "edrive", {{"drive", 0.25}, {"bright", 0.45}},
             {{"amp", amp("british", 0.5f, 0.45f, 0.12f, 0.22f)}, {"comp", 0.15}}},
            // ---------------------------------------------------------------- Afrique, Caraïbes, Asie : instruments enregistrés
            {"styles", "Balafon — Mandingue (bois chaud)", "balafon", json::object(), {{"rev", 0.25}, {"amb", 0.15}}},
            {"styles", "Mbira — Zimbabwe (résonance)", "mbira", json::object(), {{"rev", 0.3}, {"amb", 0.2}}},
            {"styles", "Kalimba — Berceuse", "kalimba", json::object(), {{"rev", 0.4}, {"del", 0.2}}},
            {"styles", "Dan tranh — Vietnam (cithare)", "dantranh", json::object(), {{"rev", 0.35}, {"amb", 0.15}}},
            {"styles", "Percussions — Afro-cubaines (congas, bongos, clave)", "kit-perc", json::object(), {{"rev", 0.2}, {"amb", 0.2}}},
        };
        for (auto& g : gs) {
            Patch pt;
            pt.cat = g.c;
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
        for (auto& n : j["notes"]) {
            Note x{n.value("t", 0.0), n.value("d", 1.0), n.value("m", 60), n.value("v", 92)};
            x.gl = std::clamp(n.value("gl", 0.f), -24.f, 24.f);   // glissements (log drum, flûte, basse glissée)
            x.gs = std::clamp(n.value("gs", 0.5f), 0.f, 1.f);
            x.gc = uint8_t(std::clamp(n.value("gc", 0), 0, 3));
            l.notes.push_back(x);
        }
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
                                            {"monde", "Monde & percussions", "globe"}, {"voix", "Voix & chœurs", "mic"}, {"batt", "Batteries", "drum"},
                                            {"sombre", "Sombre (cloches, leads, nappes)", "moon"},
                                            {"analog", "Synthés analogiques", "cpu"},
                                            {"styles", "Styles : Afrique, Caraïbes, Brésil, soul, jazz, RnB, rock", "globe"}};
    return v;
}

}  // namespace sq

// Catalogue chargé depuis assets/data.json : instruments, boucles, progressions d'accords,
// projet de démonstration, chapitres du cours.
#pragma once
#include <string>
#include <vector>

#include "project.hpp"

namespace sq {

struct InstCtl { std::string key, label; float def = 0.5f; };   // réglage d'instrument (Smart Controls)

struct Instrument {
    std::string id, name, cat, pack;
    bool drum = false;
    std::vector<InstCtl> ctl;
};

struct Patch { std::string cat, name, inst; json p, fx; };   // son prêt à jouer (PATCHES de la 1.6)
struct PatchCat { const char* id; const char* name; const char* icon; };
const std::vector<PatchCat>& patchCats();

struct Loop {
    std::string id, name, cat, inst, mode;
    int bars = 4;
    std::vector<Note> notes;
    // boucles de style (1.6 : rythmes du monde) : style, tempo du style, réglages de la piste créée
    std::string style, tags;
    double bpm = 0;
    float vol = -1, pan = 0;   // vol < 0 : volume par défaut
    bool hasPan = false;
    json p;                    // réglages de son (Smart Controls) propres à la boucle
};

struct LoopStyle { std::string id, name, from, mode, info; double bpm = 110; };

struct Progression {
    std::string id, name, sub, mode;
    std::vector<int> degrees;  // degrés de la gamme (0 = I)
    bool sev = false, domV = false, dom = false;   // septièmes, V majeur (mineur harmonique), blues (7ᵉ de dominante)
};

struct Lesson { std::string id, name; int minutes = 0; };

struct Chapter {
    std::string id, name, desc, icon;  // icon : nom d'icône de la 1.6 (voir chapterIcon)
    int lessons = 0;
    std::vector<Lesson> list;
};

struct GlossEntry { std::string cat, term, desc, extra; };

struct Catalog {
    std::vector<Instrument> instruments;
    std::vector<std::string> categories;  // ordre d'affichage
    std::vector<Loop> loops;
    std::vector<LoopStyle> loopStyles;
    std::vector<Progression> progs;
    std::vector<Patch> patches;
    std::vector<Chapter> chapters;
    std::vector<GlossEntry> gloss;
    int totalLessons() const;
    static const char* chapterIcon(const std::string& lucide);  // nom d'icône de la 1.6 → icône embarquée
    json demo;

    const Instrument* inst(const std::string& id) const;
    const char* icon(const std::string& instId) const;  // icône (police d'icônes) par catégorie
    void load();
};

Catalog& catalog();

}  // namespace sq

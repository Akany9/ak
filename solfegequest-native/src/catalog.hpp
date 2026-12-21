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
};

struct Progression {
    std::string id, name, sub, mode;
    std::vector<int> degrees;  // degrés de la gamme (0 = I)
    bool sev = false, domV = false, dom = false;   // septièmes, V majeur (mineur harmonique), blues (7ᵉ de dominante)
};

struct Lesson { std::string id, name; int minutes = 0; };

struct Chapter {
    std::string id, name, desc, icon;  // icon : nom Lucide (voir chapterIcon)
    int lessons = 0;
    std::vector<Lesson> list;
};

struct GlossEntry { std::string cat, term, desc, extra; };

struct Catalog {
    std::vector<Instrument> instruments;
    std::vector<std::string> categories;  // ordre d'affichage
    std::vector<Loop> loops;
    std::vector<Progression> progs;
    std::vector<Patch> patches;
    std::vector<Chapter> chapters;
    std::vector<GlossEntry> gloss;
    int totalLessons() const;
    static const char* chapterIcon(const std::string& lucide);  // nom Lucide → icône embarquée
    json demo;

    const Instrument* inst(const std::string& id) const;
    const char* icon(const std::string& instId) const;  // icône (police d'icônes) par catégorie
    void load();
};

Catalog& catalog();

}  // namespace sq

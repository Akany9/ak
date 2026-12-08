// Éducation musicale (version 1.6 portée en C++) : leçons interactives, exercices, outils, partitions,
// progression (leçons terminées, points d'expérience, niveau).
#pragma once
#include <set>
#include <string>

#include "project.hpp"

namespace sq {
class App;
namespace edu {

const json& data();                     // assets/edu.json (leçons en blocs, morceaux, données des outils)

struct Progress {
    int xp = 0;
    std::set<std::string> done, quizOk;
    std::map<std::string, int> best;    // meilleure série par exercice
    json cfg = json::object();          // réglages des exercices
    void load();
    void save();
    int level() const;
    std::pair<int, int> range() const;  // XP du niveau courant → suivant
    void addXP(int n, const std::string& why = "");
    int chapterDone(size_t ch) const;
    int totalDone() const;
};
Progress& prog();

// pages (dessinées dans la zone de contenu de l'Éducation)
void chapterPage(App& a, int ch, int* lesson);       // liste des leçons d'un chapitre
void lessonPage(App& a, int ch, int* lesson);         // une leçon
void exercisesTab(App& a);
void toolsTab(App& a);
void piecesTab(App& a);
void toolWidget(App& a, const std::string& id);       // aussi utilisé par le Studio (accordeur)
std::string firstUnfinished(int* ch, int* lesson);    // prochaine leçon à faire
void testSelect(const std::string& v);                // banc d'essai : « d:read », « t:circle », « p:3 »

}  // namespace edu
}  // namespace sq

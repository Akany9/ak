// Partitions des pistes : notes → notation (langage de portée de nota), export MusicXML, images SVG (vectoriel)
// et PNG, fenêtre « Exporter les partitions » (Comp.exportScoreDialog de la 1.6), import MusicXML.
#pragma once
#include <string>
#include <vector>

#include "notation.hpp"
#include "project.hpp"

namespace sq {
class App;

namespace sx {

bool hasScore(const Project& P, const Track& t);                           // piste d'instrument mélodique avec des notes
int projectKs(const Project& P);                                           // armure de la tonalité du projet
// notes (temps absolus, en noires) → langage de portée, mesures complètes de bar0 à bar1 (exclu)
std::string notesToDsl(const std::vector<Note>& notes, const Project& P, int bar0, int bar1, int ks, const std::string& clef);
std::vector<Note> trackNotes(const Project& P, const Track& t, const Region* only, int* bar0, int* bar1);
nota::Score trackScore(const Project& P, const Track& t, const Region* only = nullptr);

struct Part { std::string name; nota::Score sc; };
std::string musicXml(const Project& P, const std::vector<Part>& parts, const std::string& title);
// import : parties (pistes) d'un fichier MusicXML partwise ; message d'erreur vide si tout va bien
struct XmlTrack { std::string name; std::vector<Note> notes; };
std::string readMusicXml(const std::string& xml, std::vector<XmlTrack>& out, double* bpm, int* tsN, int* tsD, int* fifths);

struct ImageOpt {
    float width = 900;       // largeur en points
    int bg = 0;              // 0 papier crème, 1 blanc, 2 transparent
    int scale = 2;           // PNG : facteur
    bool title = true;       // titre et tempo en haut
};
std::string svg(const Project& P, const std::vector<Part>& parts, const ImageOpt& o, const std::string& title);
std::string png(const Project& P, const std::vector<Part>& parts, const ImageOpt& o, const std::string& title);   // octets PNG

// éditeur de partition (menu « Partition » du panneau) : nouvelle partition, opérations sur la mesure du curseur
enum class BarOp { InsertBefore, InsertAfter, Duplicate, Clear, Delete };
void barOp(App& a, const std::string& regionId, int bar, BarOp op);
void scoreMenu(App& a, const std::string& regionId, double caret);   // bouton + menu déroulant
void newScoreDialog(App& a);

void openDialog(App& a);
void dialog(App& a);
void importMusicXmlFile(App& a, const std::string& path);
void testAction(App& a, const std::string& k, const std::string& v);   // banc d'essai : sxsvg=, sxpng=, sxxml=, sxread=

}  // namespace sx
}  // namespace sq

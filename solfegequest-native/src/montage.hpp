// Montage façon Premiere Pro / After Effects appliqué à la partition : marqueurs, points d'entrée / sortie,
// insertion et suppression avec raccord (ripple), ciseau de notes, « expressions » musicales (legato, arpège,
// renversement, rétrograde, nuances), mains (clé de Sol / clé de Fa), motifs liés, hauteur des clips audio.
// Logique pure (sans interface) : testée par tests/montage.cpp.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "project.hpp"

namespace sq::montage {

// ---- reprises avec 1re / 2e fois (P.extra["voltas"] = [{s, e, v1}])
//   |: s … [1. e − v1 … e :|] [2. e …   lecture : s → e, retour à s, s → e − v1, saut à e, la suite
struct Volta { double s = 0, e = 0, v1 = 0; };
std::vector<Volta> voltas(const Project& P);
void setVoltas(Project& P, std::vector<Volta> v);          // triées ; invalides ou chevauchantes retirées
bool addVolta(Project& P, double s, double e, double v1);  // false si invalide ou chevauche une autre
bool removeVoltaAt(Project& P, double beat);               // celle qui contient beat (2e fois comprise)
struct PlaySeg { double a = 0, b = 0; };
std::vector<PlaySeg> playOrder(const std::vector<Volta>& v, double from, double end);   // ordre réel de lecture
double playedLength(const std::vector<Volta>& v, double from, double end);

// ---- enregistrement en overdub : quantification à la volée
// grid ≤ 0 : brut ; strength 0..1 (1 = calé net) ; la durée est arrondie à la grille (au moins un pas)
void quantizeTake(double& t, double& d, double grid, double strength);

// ---- calques de réglage (P.extra["adjust"] = [{s, e, semis, vel, tid, on}]) : modificateur non destructif
// sur une plage, comme un calque d'effet After Effects. tid vide : toutes les pistes ; vel : facteur (1 = inchangé).
struct Adjust { double s = 0, e = 0; int semis = 0; double vel = 1; std::string tid; bool on = true; };
std::vector<Adjust> adjusts(const Project& P);
void setAdjusts(Project& P, std::vector<Adjust> v);
void applyAdjust(const std::vector<Adjust>& v, const std::string& tid, double beat, bool pitched, int& m, int& vel);

// ---- marqueurs (P.extra["markers"] = [{t, c, n}])
struct Marker { double t = 0; int c = 0; std::string n; };
constexpr int kMarkerColors = 6;
std::vector<Marker> markers(const Project& P);
void setMarkers(Project& P, std::vector<Marker> m);       // triés, doublons (même temps) retirés
void addMarker(Project& P, double beat, int color = 0, const std::string& name = "");
bool removeMarkerNear(Project& P, double beat, double tol);
double nextMarker(const Project& P, double beat, int dir);  // -1 si aucun

// ---- montage temporel (toutes les pistes ; marqueurs et boucle suivent)
void rippleInsert(Project& P, double at, double beats);    // insère un silence, tout ce qui suit glisse
void rippleDelete(Project& P, double a, double b);         // retire [a, b) et resserre (« suppression avec raccord »)
int razorNotes(Region& r, double local);                   // coupe les notes traversant ce point ; renvoie le nombre de coupes

// ---- expressions musicales (sur des indices de notes ; vide = toute la région)
std::vector<int> targetsOf(const Region& r, const std::vector<int>& sel);
void legato(Region& r, const std::vector<int>& idx);                 // chaque note tient jusqu'à la suivante
void staccato(Region& r, const std::vector<int>& idx);               // durée divisée par deux
void arpeggiate(Region& r, const std::vector<int>& idx, double step, int mode);   // mode : 0 montant, 1 descendant, 2 aller-retour
void strum(Region& r, const std::vector<int>& idx, double spread);   // accord légèrement égrené
void invert(Region& r, const std::vector<int>& idx);                 // renversement des intervalles autour de la première note
void retrograde(Region& r, const std::vector<int>& idx);             // lecture à l'envers (rétrograde)
void velocityRamp(Region& r, const std::vector<int>& idx, int v0, int v1);   // crescendo / diminuendo
void humanize(Region& r, const std::vector<int>& idx, double timing, double vel, uint32_t seed);
int snapToMarkers(Region& r, const std::vector<int>& idx, const std::vector<Marker>& m, double regionStart, double tol);
int splitHands(const Region& r, int idx, int split = 60);           // 0 : clé de Sol (main droite), 1 : clé de Fa

// ---- mains : Track.extra["hand"] = 0 les deux, 1 clé de Sol seule, 2 clé de Fa seule
int handMode(const Track& t);
bool handPlays(int mode, int midi, int split = 60);

// ---- motifs liés (précomposition) : Region.extra["link"] partagé ; modifier une instance met les autres à jour
std::string linkOf(const Region& r);
std::string duplicateLinked(Project& P, const std::string& rid, const std::string& newRid, const std::string& linkId);
int propagateLinked(Project& P, const std::string& srcRid);          // copie notes / longueur de boucle vers les autres instances
void makeUnique(Project& P, const std::string& rid);
int linkCount(const Project& P, const std::string& link);

// ---- clips audio : hauteur (demi-tons, cents compris) et « conserver le tempo »
struct ClipPitch { double semis = 0; bool lockTempo = true; };
ClipPitch clipPitch(const Region& r);
// Lecture d'un échantillon à la position T (en échantillons source, temps conservé) transposé de ratio = 2^(demi-tons/12).
// lock = false : bande magnétique (vitesse et hauteur liées) ; lock = true : décalage granulaire à deux grains (fenêtre W).
float clipSample(const std::vector<float>& pcm, double T, double ratio, bool lock, int W = 2048);

}  // namespace sq::montage

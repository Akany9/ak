// Monde : la simulation complète (tick fixe de 20 Hz). Chaque module du document (§ 7) est un fichier source qui
// implémente une partie des méthodes ci-dessous. L'hôte (bgfx) ne lit que les
// tableaux plats exportés par api.cpp (include/g1/api.h) ; il n'appelle jamais ces méthodes directement.
#pragma once
#include <string>
#include <vector>
#include "core.hpp"
#include "maths.hpp"
#include "rng.hpp"
#include "script.hpp"
#include "physique.hpp"
#include <memory>
#include "vehicules.hpp"
#include "conteneurs.hpp"
#include <wr/inventory_rig.hpp>
#include <wr/sling_blend.hpp>
#include <wr/weapon_handling.hpp>

namespace g1 {
class IaEscouade;   // ia_escouade.hpp : wr_combat branché sur le Monde
class Divisions;    // divisions.hpp : itinéraires, marche, ravitaillement par division
class Strategie;    // strategie.hpp : secteurs, radar, frappes, coalitions

struct Donnees {   // phase de chargement (donnees.cpp, seul fichier qui analyse du JSON)
  std::vector<Materiau> materiaux; std::vector<Arme> armes; std::vector<Munition> munitions; std::vector<VehiculeCfg> vehicules; std::vector<Marchandise> marchandises; std::array<CanalRadio, NB_CANAUX> canaux; std::vector<FactionCfg> factions; ScenarioCfg scenario; Reglages reglages;
  std::vector<std::string> avertissements; CatalogueConteneurs conteneurs;
  int arme(const std::string& id) const;
  int faction(const std::string& id) const;
};
bool chargerDonnees(Donnees& d, const char* materiaux, const char* armes, const char* scenario, const char* reglages, std::string& erreur, const char* vehicules = nullptr, const char* marchandises = nullptr, const char* radios = nullptr, const char* conteneurs = nullptr);   // vehicules : facultatif ; sans lui, la partie n'en a pas

struct Touche { double t = 0; double x = 0, y = 0, z = 0; int unite = -1, structure = -1, convoi = -1; int partie = 0; bool terrain = false; int boite = -1, civil = -1, vehicule = -1; };   // partie : 1 tête, 2 torse, 3 bras, 4 jambes   // résultat d'un lancer de rayon

float dureeMain(int quoi), priseMain(int quoi);                                    // portes.cpp : durée du geste, instant où la main tient le battant
class Monde {
 public:
  explicit Monde(const Donnees& d);
  ~Monde();
  bool chargerScript(const std::string& source, const std::string& nom, std::string& erreur);
  // --- boucle
  void avancer(double dtReel);   // accumulateur : appelle tick() à 20 Hz, borne la spirale de la mort à 8 ticks
  void tick();
  // --- entrées du joueur (TPS)
  struct Entree { float avant = 0, cote = 0, lacetCam = 0, tangageCam = 0; double camX = 0, camY = 0, camZ = 0; bool sprint = false, accroupi = false, tir = false, visee = false, recharger = false, grenade = false, franchir = false, cac = false, couche = false, frein = false, klaxon = false; } entree; bool cacTenu = false;
  bool decreter(int faction, int decret, bool actif);         // refusé au Voyageur (§ 7 module 4.7)
  bool terraformer(int outil, double x, double z, float rayon, float force, bool dev);
  bool ordonner(int escouade, int type, bool discret, bool avecPoint, double x, double z);   // ordre du joueur ; refus : événement « refus »
  void definirBudget(int faction, int poste, float part);
  void definirEchelle(Mode m);
  void reponseDiplomatique(int a, int b, int accord, const std::string& texte);   // retour du niveau 2 (LLM) de l'IA
  bool chargerHeightmap16(const uint16_t* px, int n, float altMin, float altMax); // pipeline SRTM / GEBCO (§ 5)

  // --- requêtes
  double hauteur(double x, double z) const;
  bool lancer(double ox, double oy, double oz, double dx, double dy, double dz, double maxT, int ignorer, Touche& t) const;
  bool pointVise(double& x, double& z) const;                  // ce que montre la caméra du joueur, à 600 m au plus ; devant le mur si c'est un bâtiment
  int celluleIndex(double x, double z) const;
  std::string evenements();   // JSON depuis le dernier appel, puis vidé (comme pg_events de r88)

  // --- état (lu par api.cpp)
  const Donnees& D; Rng rng; double temps = 0, heure = 6, accum = 0, echelle = 1; Mode mode = Mode::Tactique; uint64_t ticks = 0;
  int acte = 1; Statut statut; float suspicion = 0; int joueur = -1;
  double origineX = 0, origineZ = 0;            // origine flottante (monde = local + origine)
  int n = 0; double cell = 8, taille = 2048; std::vector<float> h; std::vector<Cellule> cellules;   // (n+1)² hauteurs, n² cellules
  std::vector<uint8_t> splat;                   // splatmap RGBA8 par cellule (herbe, terre, roche, neige)
  std::vector<float> connaissance;              // brouillard : âge (h) de la dernière information confirmée, par cellule
  std::vector<Structure> structures; std::vector<Unite> unites; std::vector<Projectile> projectiles; std::vector<Convoi> convois;
  std::vector<Noeud> noeuds; std::vector<Arete> aretes; std::vector<Faction> factions;
  std::vector<float> relations; std::vector<uint8_t> guerre;   // matrices nf × nf
  float prix[NB_BIENS] = {1, 1, 1, 1, 1, 1}, prixNoir[NB_BIENS] = {1, 1, 1, 1, 1, 1};
  std::vector<int> tuilesActives; bool terrainModifie = true; int revisionTerrain = 0;
  size_t prochainEvenement = 0;
  std::string journal;   // événements JSON en attente
  std::unique_ptr<IPhysicsWorld> physique; void synchroniserPhysique(bool terrain); Boite boiteDe(const Structure& s) const;
  std::unique_ptr<IaEscouade> ia;               // nul : tickIA ("ia": "simple")
  std::unique_ptr<Parc> parc; mutable int sansVehicule = -1;   // sansVehicule : que lancer() ignore (le tireur est dedans)
  std::unique_ptr<Conteneurs> conteneurs;       // vide sans catalogue
  struct { int cible = -1; float t = 0; } autodirecteur;   // SA-7 du joueur : aéronef accroché, depuis t s
  std::unique_ptr<Strategie> strat; std::unique_ptr<Divisions> divisions; int prochainConvoi = 1;
  std::unique_ptr<Script> script; std::vector<std::pair<std::string, std::string>> aDiffuser; bool diffusion = false;
  std::string narratif = "arrivee"; int meteo = 0; float meteoIntensite = 0; int nbDetaillees = 0, nbMacro = 0;

  // --- modules (un fichier par module)
  void genererTerritoire();                            // territoire.cpp  (4.1)
  void genererVille();                                 // infrastructures.cpp (4.2)
  void construireGraphe();
  std::vector<int> chemin(int depart, int arrivee, int faction = -1) const;   // faction : évite les secteurs où elle ne passe pas
  int noeudProche(double x, double z) const;
  void services();
  void tickEconomie();                                 // economie.cpp (4.3, 4.4)
  void soulever(int faction, const std::vector<int>& logements);   // cellule armée au pied d'un de ces immeubles
  void tickSociete();                                  // societe.cpp (4.5, 4.10)
  void tickDiplomatie();                               // diplomatie.cpp (4.6, 4.8)
  void negocier(int a, int b, float rapport);
  void tickCombat(double dt);                          // combat.cpp (4.7)
  void tickProjectiles(double dt);
  void tickIA(Unite& u, double dt);
  void ravitailler(Unite& u); double porteeVue() const;   // cartouches aux avant-postes ; m, selon l'heure et la météo
  void tickJoueur(Unite& u, double dt);
  void tickMacro(Unite& u, double dt);   // SimLOD
  float hausse = 0; float chute(const Arme& a, float metres) const; float dispersion(const Unite& u) const;   // visée du joueur
  void tirer(Unite& u, float lacet, float tangage); void jetArriere(Unite& u, const Arme& a, float lacet); bool amiDerriere(const Unite& u, float souffle, double lacet) const;
  // équipement du joueur (inventaire.cpp) ; objet : wr::inv::ItemKind en cours d'emploi, arme : emplacement qu'on sort, t : s restantes, main : emplacement tenu
  struct Sac { wr::inv::SoldierLoadout l; std::array<int, 4> reserve{}; std::array<bool, 4> enraye{}; std::array<wr::inv::WeaponUpgradeLevels, 4> amel{}; int main = 0, objet = 0, arme = -1, tache = 0, quoi = 0, engin = 0; float t = 0, duree = 0, pv = 100; } sac;
  void equiper(); bool utiliser(int objet); bool changerArme(int emplacement); bool ramasser(); void tickSac(double dt); void vivre(double heures); float allure() const; bool mainsLibres(const Unite& u) const;
  // atelier (atelier.cpp) ; sac.tache : 1 fabrique la recette `quoi`, 2 améliore l'arme en main (`quoi` : wr::inv::UpgradeKind) ; sac.engin : 0 grenade réglementaire, 1 Molotov, 2 fumigène
  bool fabriquer(int recette); bool ameliorer(int quoi); static int piecesReparation(float usure); bool presAtelier(const Unite& u) const; void finirTache(); bool choisirEngin(int e); bool fouillerPoches(Unite& mort); bool commencerTache(int tache, int quoi, float duree);
  int chargeurDe(const Unite& u) const; float rechargeDe(const Unite& u) const;
  std::vector<Nappe> nappes; void poserNappe(double x, double y, double z, const Arme& a, int faction, int tireur); void tickNappes(double dt); bool enfume(double ax, double ay, double az, double bx, double by, double bz) const;   // vrai : plus d'un mètre et demi de fumée entre les deux points
  void bruler(Unite& u, float degats, int tireur);
  static double hauteurCorps(const Unite& u); static double hauteurCanon(const Unite& u); float libreDevant(const Unite& u, float max = 2.6f) const;   /* m entre l'axe du corps et le premier mur ou battant, dans la direction du canon */ void tickPose(Unite& u, double dt);
  void appliquer(wr::inv::ItemKind k); void ranger(); void sortir(int emplacement); void peser(); bool refuserSac(const char* raison); static bool vivantU(const Unite& u) { return u.etat != EtatUnite::Mort; }
  void doter(int u, bool chef);   // arme de poing réglementaire : chefs, mitrailleurs, tireurs de roquettes
  float poidsArme(int a) const; float dureeChange(const Unite& u, int vers, float base) const;   // kg ; s, selon ce qu'il est en train de vivre
  std::vector<ArmeSol> armesSol; int prochaineArme = 0; void poserArme(const Unite& u, int arme, int munitions, int reserve, float usure, bool enraye, const wr::inv::WeaponUpgradeLevels& amel); bool lacherArme(Unite& u); bool reprendreAuSol(Unite& u, int id); ArmeSol* armeAuSol(int id); bool ramasserAuSol(double portee);   // armes_sol.cpp
  void echangerArme(Unite& u); void fouiller(Unite& u, Unite& mort); struct { long pansements = 0, degaines = 0, fouilles = 0, lachees = 0, reprises = 0; } gestes;
  bool feuMacro(Unite& u); long renforts = 0;
  bool muretPres(double x, double z, double y, float portee, double& nx, double& nz) const;   // obstacle bas (de 0,85 m à 1,45 m) à cette distance au plus ; n : vers l'extérieur, de face
  bool abriter(Unite& u, double dt);                         // accroupi contre lui, le dos à 40 cm de sa face ; faux : il n'y en a plus. Rend u.mur, u.muret
  bool franchir(Unite& u, double dx, double dz);              // enjambe l'appui de fenêtre qu'il a juste devant lui, dans ce sens ; faux : rien à enjamber, ou pas maintenant
  void avancerSaut(Unite& u, double dt); bool mainsPrises(const Unite& u) const; long sauts = 0;
  // corps à corps : attaquerCac cherche la cible et choisit le geste ; parerCac : la victime repousse, juste avant un coup
  bool hostiles(const Unite& a, const Unite& b) const; bool cacLibre(const Unite& u) const; int cacCible(const Unite& u, int& geste) const; bool attaquerCac(Unite& a); bool parerCac(Unite& v); bool demarrerCac(Unite& a, Unite& v, int geste); void coupRecu(Unite& u, int nature, int partie, double x, double y, double z, double dx, double dy, double dz, double force) const; void jugerMorts(); int menaceCac(const Unite& v) const; bool atteint(const Unite& a, const Unite& v, float t) const; void avancerCac(Unite& u, double dt); void separer(double dt); bool gisant(const Unite& u, double* o) const; static double ecartGisant(const double* g, double x, double z, double& nx, double& nz); bool surGisant(const Unite& u) const; void frapperCac(Unite& a, Unite& v, bool dernier); struct { long attaques = 0, parades = 0, etouffes = 0, manques = 0, tues = 0; } cacs;
  std::vector<Unite> civils; int civilsTues = 0; void blesserCivil(int id, float degats, int tireur, int faction);   // civils.cpp ; hors de `unites` : ni camp, ni arme
  void amenager(); const Interieur* interieurDe(double x, double z, int& salle, double y = -1e9) const; double sol(double x, double z, double y) const; float etage(double x, double z, double y) const; static int volee(const Interieur& r, const Structure& s, double x, double z, double y, double* le = nullptr);   /* sol : ce qui porte à cet endroit pour qui est à la hauteur y ; etage : hauteur de ce plancher au-dessus du terrain ; volee : celle où l'on se trouve, −1 sinon */ Boite boitePan(const Structure& s, const Pan& p) const; int structureDe(int boite) const;   // interieurs.cpp
  static void versLocal(const Structure& s, double x, double z, double& lx, double& lz); static void versMonde(const Structure& s, double lx, double lz, double& x, double& z);
  int marchesDe(double x, double z, double y, float* o) const;                       // interieurs.cpp : nombre de marches de la volée à ses pieds, 0 si aucune
  // portes.cpp : battants
  bool refermePorte(const Unite& u) const; void devantPorte(const Unite& u, float& vx, float& vz) const;   // il referme une porte de bâtiment, et ce geste le mène ; il freine devant celle qui n'est pas encore ouverte des bâtiments ouverts
  std::vector<Porte> portes; double piedPorte(const Porte& p) const { const Interieur& r = interieurs[size_t(p.interieur)]; return structures[size_t(r.structure)].y + r.portes[size_t(p.passage)].y; } bool memeEtage(const Porte& p, double y) const { return std::fabs(piedPorte(p) - y) < 1.4; } Boite boiteBattant(const Porte& p, int g) const; void poignee(const Porte& p, int g, double& x, double& y, double& z) const; int porteDeBoite(int boite) const, porteProche(const Unite& u) const; void saisirPorte(Unite& u, int k, int quoi), heurterPorte(Unite& u, int k, double cx, double cz), tickPortes(double dt); bool pousserPorte();
  std::vector<Interieur> interieurs; std::vector<int> proprietaires; std::vector<Boite> boites;   // boites : structures, puis murs (proprietaires : structure de chacun)
  bool armerGrenade(Unite& u, double x, double z); void lancerGrenade(Unite& u); void tickGrenade(Projectile& p, double h); int armeGrenade(const Unite& u) const;   // −1 : aucune
  void poser(Structure& s) const; double solRoute(double x, double z) const; void rouvrirPont(int s);
  void degatsStructure(int s, float degats, int faction, double x, double z);
  bool faucher(Unite& u, int partie, double dx, double dy, double dz, double elan); void projeter(Unite& u, double vx, double vy, double vz); void souffler(Unite& u, double x, double y, double z, double tnt); void avancerProjection(Unite& u, double dt);   // corps lancés
  bool abriSouffle_ = false;   // dernier homme visité par souffleSurHomme : un mur le protège
  float souffleSurHomme(const Unite& u, double x, double y, double z, const Arme& a); void explosion(double x, double y, double z, const Arme& a, int faction, int tireur);
  void tickLogistique(double dtJeu);                   // logistique.cpp (4.11)
  void tickCapture(double dt);
  void tickBrouillard();
  void tickStreaming();                                // monde.cpp (§ 3)
  void tickOrigine();
  void tickChronologie();
  void tickActes();
  void ralentir(const char* raison);                   // § 3 : retour à 1:1 sur événement critique
  void emettre(const std::string& json);
  void crimeDeGuerre(int faction, int structure);
  int creerUnite(int faction, double x, double z, int arme, bool humain);
  float sol(double x, double z) const { return (float)hauteur(x, z); }
};

float utiliteArmistice(const Monde& m, int a, int b);   // diplomatie.cpp : Utility AI (vue du destinataire b)

void calculerSplat(Monde& m);                           // territoire.cpp : splatmap 4 couches
}  // namespace g1

// Cœur de simulation « Game 1 » — structures POD partagées par tous les modules (document de conception, § 7 :
// « modèle de données partagé »). AUCUNE dépendance graphique : ce fichier sert tel quel à l'hôte bgfx, au
// simulateur sans rendu et aux tests. Même principe que gameplay_cpp/ de PES Hub r88.
//
// Conventions : mètres, secondes, radians. Repère main droite y vers le haut (x est, z sud), identique au
// rendu bgfx de r88. Les positions du monde sont en double ; elles sont exportées en float RELATIVES à l'origine flottante.
#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <vector>
#include <wr/weapon_upgrades.hpp>
#include "vehicules.hpp"

namespace g1 {

// ------------------------------------------------------------------------------------------------ constantes déclarées
constexpr double TICK = 1.0 / 20.0;          // § 8 : 20 ticks / seconde, indépendant de l'affichage
constexpr double SOUS_PAS_BALISTIQUE = 1.0 / 120.0;   // projectiles : sous-pas de 1/120 s (comme le ballon de r88)
constexpr double ORIGINE_SEUIL = 1000.0;     // § 3 : recentrage de l'origine flottante au-delà de 1 000 m
constexpr double TUILE = 512.0;              // § 3 : tuiles de streaming de 512 × 512 m
constexpr double RAYON_STREAMING = 2000.0;   // § 3 : tuiles actives dans un rayon de 2 km
constexpr int AGE_MIN_RECRUTEMENT = 18;      // § 2 : recrutement STRICTEMENT réservé aux adultes (> 18 ans révolus)
constexpr int MAX_FACTIONS = 8;

// ------------------------------------------------------------------------------------------------ énumérations
enum class Zone : uint8_t { Aucune, ResidentielFaible, ResidentielMoyen, ResidentielDense, Bidonville, Commercial, Industriel,
                            Ressource, Militaire, Agricole, NB };
enum class Biome : uint8_t { Prairie, Foret, Roche, Sable, Eau, Urbain, Marais, NB };
enum class Role : uint8_t { Residentiel, Hopital, Usine, Pont, QG, AvantPoste, Mine, Radio, Banque, Ruine, Stade, Depot, Caserne, Aerodrome, BaseNavale, Radar, NB };
enum class EtatUnite : uint8_t { Patrouille, Engagement, Couverture, Repli, Mort, Joueur };
enum class Statut : uint8_t { Voyageur, Agent, Commandant };          // § 7 module 4.7 : trois statuts d'incarnation
enum class Mode : uint8_t { Tactique, Exploration, Strategique };      // § 3 : compression temporelle
enum Decret : int { EtatUrgence, CouvreFeu, Conscription, Nationalisation, LibertePresse, PlancheABillets, TravailForce, NB_DECRETS };
enum Poste : int { Education, Defense, Sante, Infrastructures, ServiceDette, NB_POSTES };
enum Bien : int { Nourriture, Carburant, Munitions, Minerai, Petrole, Biens, NB_BIENS };
enum Heatmap : int { HPib, HChomage, HPollution, HDensite, HRessource, HControle, HIncertitude, HMoral, HRavitaillement, NB_HEATMAPS };

// ------------------------------------------------------------------------------------------------ données (JSON, lues une fois)
struct Materiau { std::string nom; float epaisseurMm = 200, resistance = 1, pvParM3 = 50; };
enum class Effet : uint8_t { Rien, Balle, AP, APHE, APDS, APFSDS, HEAT, HESH, HE, API, HEI, Missile, Fumigene };   // ce que fait une munition de bord à l'arrivée ; Rien : arme d'infanterie, règles d'origine
struct Charge { std::string nom; int n = 0; std::vector<int> bande; };                                          // une sorte de munition au choix du tireur ; bande : variantes d'arme tirées l'une après l'autre
struct Munition { std::string id, nom, modele, source; };
struct Arme {
  std::string id, nom; float v0 = 750, masseG = 10, traineeK = 0.0012f;   // trainée : a = −k |v| v
  float cadenceRpm = 500, dispersionMoa = 4, degats = 40, penetrationMm = 8, portee = 400;
  int chargeur = 30; float rechargement = 2.5f, usureParTir = 0.0004f, enrayementBase = 0.0005f;
  bool poing = false, explosif = false; float rayonExplosion = 0, impulsion = 0, delai = 0, souffle = 0, poidsKg = 0;   // souffle : portée du jet arrière, m ; poidsKg : arme chargée (0 : poids ordinaire)
  bool unique = false, antiaerien = false; int plombs = 1; std::string calibre; float bruit = 0, feu = 0, fumee = 0, nappe = 0;   // bruit : m où le coup s'entend (0 : repli) ; feu, fumee : rayon de la nappe laissée ; nappe : durée, s ; tube jeté après un coup ; autodirecteur : rien à viser au sol ; projectiles par cartouche
  // munitions de bord (vehicules_1987.json) : chaque couple arme et munition est une arme à part entière, qui garde cadence et dispersion du canon
  Effet effet = Effet::Rien; int munition = -1; std::vector<Charge> charges; float calibreMm = 0, tntKg = 0, souffleM = 0, eclatsM = 0.1f, eclatsV = 0, eclatsM50 = 0; double eclatsN = 0; uint8_t courbe = 0, guidage = 0;   // souffleM : m où les vitres et la tôle cèdent encore ; eclatsM : √kg, masse de Mott ; guidage : 1 infrarouge, 2 radio
  float pousseeS = 0, vFin = 0, freinT = 0, freinX = 1, armementS = 0, dureeS = 0, virageG = 0; bool bombe = false, traceur = false;   // freinT, freinX : ailettes de freinage, délai et facteur ; armementS : la fusée ne s'arme qu'après ; dureeS : autodestruction
  // rayonExplosion : anti-structure (ex. lance-roquettes) ; delai > 0 : grenade, éclate après ce temps (s) et non au choc
};
struct FactionCfg {
  std::string id, nom, type; uint32_t couleur = 0xffffff;
  double tresor = 1e6, dette = 0, masseMonetaire = 1e7, impot = 0.2;
  std::array<float, NB_POSTES> budget{0.2f, 0.4f, 0.15f, 0.2f, 0.05f};   // part des recettes
  std::string doctrine = "usure"; float agressivite = 0.5f, prudence = 0.5f, corruption = 0.1f;
  float moral = 0.6f, stabilite = 0.6f; bool ia = true; std::string arme, doctrineStrategique; std::array<int, 3> frappes{}; std::string grenade, poing; int grenades = 2;   // frappes : salves d'artillerie, missiles, CBRN disponibles
    // arme à délai portée par chaque homme ; vide : aucune
};
struct StructureCfg { Role role = Role::Residentiel; double x = 0, z = 0; float l = 10, h = 10, p = 10, lacet = 0; int materiau = 0, faction = -1; float interieur = 0; bool butin = false; };   // interieur : chance (0 à 1) d'avoir un rez-de-chaussée praticable
struct QuartierCfg { double x0, z0, x1, z1; Zone zone; float densite = 0.6f, hauteurMin = 8, hauteurMax = 20; int materiau = 0; float ruine = 0; int faction = -1; float interieur = 0; int civils = 0; };
struct EscouadeCfg { int faction = 0; double x = 0, z = 0; int nb = 4; std::string arme; double objX = 0, objZ = 0; std::vector<std::array<double, 2>> ronde; float releve = 0; std::string bataillon; bool discret = false; int etage = 0; float adresse = -1; };   // adresse : au tir, 0 recrue à 1 tireur d'élite, −1 tirée au sort ; etage : niveau où elle commence, dans un bâtiment ouvert ; ronde : points suivis en boucle par deux hommes, relevés toutes les `releve` s (0 : jamais) ; bataillon : escouades de même nom, commandées ensemble vers l'objectif de la première
struct EvenementCfg { double heure = 0; std::string type, cible; float valeur = 0; std::string texte; };   // séquenceur (« logiciel de montage »)
struct ScenarioCfg {
  std::string id, nom, epoque, script; uint64_t graine = 1;
  double taille = 2048, cellule = 8;      // côté du monde (m) et pas de la grille
  float altMin = 30, altMax = 60, rugosite = 0.5f, niveauEau = -1;
  std::vector<std::array<double, 5>> aplanir;   // x0 z0 x1 z1 altitude (zones urbaines)
  std::vector<QuartierCfg> quartiers; std::vector<StructureCfg> structures;
  std::vector<std::array<double, 4>> routes;     // segments x0 z0 x1 z1 (graphe routier)
  std::vector<EscouadeCfg> escouades; std::vector<EvenementCfg> chronologie;
  struct Relation { int a, b; float valeur; bool guerre; }; std::vector<Relation> relations; struct Traite { int a, b; uint8_t type; }; std::vector<Traite> traites;   // type : wr::strat::TreatyFlags
  int factionJoueur = 0; Statut statut = Statut::Voyageur; double joueurX = 0, joueurZ = 0; std::string armeJoueur, poingJoueur;
  std::vector<VehiculeScenario> vehicules; int trafic = 0, stationnes = 0;   // lus seulement si la partie a un catalogue de véhicules
  double capitalActeII = 5e5; double heureDepart = 6;
};
struct DoctrineCfg { std::string id; float production = 1, radar = 1, resistance = 1, dispersion = 1; };   // facteurs ; resistance divise les chocs de moral, dispersion multiplie l'écart des frappes
struct ReglagesStrategie {   // DÉCLARÉS, justifiés dans data/reglages.json (« strategie »)
  float ravitaillement = 0.35f, degats = 0.4f, presence = 0.2f, hausse = 0.02f, baisse = 0.05f, insurrection = 0.35f, productionPleine = 0.6f, garnisonMin = 0.25f, garnisonPleine = 0.85f;
  float chocObus = 0.004f, chocLogement = 0.01f, chocInfra = 0.08f, moralCapture = 0.45f, stockPlein = 800;
  float radar = 2000, radio = 1500, signaturePieton = 1.2f, signatureConvoi = 4, vueConvoi = 1.5f, erreurRadar = 35, pisteDuree = 60, alerteAlliee = 150;
  float tensionGuerre = 5, tensionBaisse = 0.3f, tensionMissile = 20, tensionCbrn = 60, retombeeHeures = 48, retombeeRayon = 220, retombeeDegats = 3;
  float violationDelai = 30, patrouilleRayon = 700, caserne = 0.15f, pontHeures = 12, pontBiens = 100, pontSecurite = 150, provisoireMinutes = 5, provisoireBiens = 30, provisoireMax = 130, provisoireNombre = 2, etatMajorDelai = 30, etatMajorHeures = 6; std::vector<DoctrineCfg> doctrines;
};
struct Reglages {   // valeurs DÉCLARÉES (absentes du document), chacune justifiée dans data/reglages.json
  float marche = 1.6f, course = 3.6f, sprint = 5.6f, accel = 9.f, gravite = 9.81f;
  float perception = 180, perceptionNuit = 60, champVision = 2.2f, delaiPerception = 0.5f;
  float suppressionSeuil = 0.6f, captureRayon = 25, captureTemps = 10, ravitaillementRayon = 15;
  float convoiVitesse = 12, convoiCharge = 400, inflationInertie = 0.92f, fmiSeuil = -2e5f, fmiPret = 1e6f;
  float suspicionMontee = 0.08f, suspicionDescente = 0.03f, sanctionsDuree = 720;
  float bulleTps = 350, chunk = 64, rayonAction = 900, grenadeGeste = 0.8f; std::string physique = "r88", ia = "simple", combat; ReglagesStrategie strategie;   // SimLOD et streaming (document d'architecture r88, § 2)
};

// ------------------------------------------------------------------------------------------------ état (temps réel)
struct Cellule { Zone zone = Zone::Aucune; Biome biome = Biome::Prairie; uint8_t verrou = 0; int8_t proprio = -1;
  float humidite = 0.5f, usure = 0, ressource = 0, densite = 0, pib = 0, chomage = 0.1f, pollution = 0; };
struct Structure { StructureCfg c; float pv = 1, pvMax = 1, chaleur = 0.25f; uint8_t etat = 0; int arete = -1; double y = 0; float stock[NB_BIENS] = {}; float capture = 0; int captureFaction = -1; int interieur = -1; bool provisoire = false; };   // provisoire : pont flottant du génie (genie.cpp)
struct Pan { float x = 0, z = 0, hx = 0, hz = 0, y0 = 0, y1 = 0; bool sol = false; };     // repère de la structure ; y au-dessus de son sol ; sol : plancher ou marche, il porte et n'arrête pas les corps
struct Passage { float x = 0, z = 0, dx = 0, dz = 0, largeur = 0; int a = -1, b = -1; float y = 0; };   // de la salle a (−1 : dehors) vers la salle b
struct Escalier { int salle = -1; float x = 0, z = 0, ux = 0, uz = 0, wx = 0, wz = 0, course = 0; };   // volées droites superposées, le long d'un mur de `salle` : pied (contre le mur), sens de la montée, sens qui s'éloigne du mur
struct Interieur { int structure = -1; float plafond = 3; std::vector<Pan> murs, salles; std::vector<Passage> portes, fenetres; int niveaux = 1; Escalier esc;   // salles : étage par étage, même plan à chacun ; plafond : celui du dernier étage praticable
  int parNiveau() const { return int(salles.size()) / niveaux; } bool monte(int salle) const { return niveaux > 1 && salle % parNiveau() == esc.salle; } Pan libre(int salle) const; };   // libre : la salle sans la bande de l'escalier
struct Porte { int interieur = -1, passage = -1, boite = -1; float x = 0, v = 0, but = 0, force = 1; double wx = 0, wz = 0; };   // x : ouverture, −1 à 1 (vers +(dx, dz) du passage) ; boite : premier de ses deux battants ; wx, wz : milieu, monde
struct Unite {
  int id = 0, faction = 0, escouade = -1, arme = 0; double x = 0, y = 0, z = 0; float vx = 0, vz = 0, lacet = 0, tangage = 0;
  float elan = 0, pv = 100, jambe = 0, bras = 0, suppression = 0, usure = 0, garde = 0, chaleur = 0.85f; int munitions = 30, reserve = 120;   // chaleur : signature thermique (FLIR) ; elan : s pendant lesquelles il se redresse encore
  float cadence = 0, recharge = 0, percevoir = 0; int cible = -1; EtatUnite etat = EtatUnite::Patrouille; bool humain = false, couvert = false, enraye = false;
  double objX = 0, objZ = 0, abriX = 0, abriZ = 0;
  std::vector<int> route; int routeEtape = 0; double routeX = 1e30, routeZ = 1e30;   // itinéraire routier (A*) vers l'objectif
  int grenades = 0; float lancer = 0; double lancerX = 0, lancerZ = 0;   // lancer > 0 : bras armé (s avant de lâcher) ; < 0 : temps de repos
  float stress = 0, mur = 0; uint8_t alerte = 0; bool adosse = false; uint8_t muret = 0; int8_t coin = 0; float guet = 0;   // recopiés de l'IA d'escouade ; mur : cap qui lui tourne le dos ; muret : accroupi contre un obstacle bas, 1 le mur à sa droite, 2 à sa gauche ; adossé : coin, de quel côté le mur s'arrête (1 sa gauche, -1 sa droite, 0 il continue) ; guet : s depuis qu'il se penche pour regarder à l'angle (0 : non)
  // geste de la main sur un battant : 1 ouvre, 2 ferme, 3 pousse de l'épaule ; k : la porte, ou le véhicule si piece ≥ 0 ; cote : d'où il vient ; vantail : celui de la main ; porte : celle qu'il est en train de franchir
  struct Main { uint8_t quoi = 0, vantail = 0; bool fait = false, suit = false; float cap = 0;   /* 4 : la semelle ; suit : une portière refermée du dehors, le geste mène le corps ; cap : où il fait face */ int k = -1, piece = -1; float t = 0, cote = 0, patience = 0; } main; struct Seuil { int k = -1; float cote = 0; } porte;
  struct Saut { float t = 0, avant = 0; bool course = false; double ax = 0, az = 0, x = 0, z = 0, bx = 0, bz = 0; } saut;   // franchissement : t de 0 (aucun) à 1 ; départ, aplomb de l'obstacle, arrivée ; avant : m du départ à l'obstacle
  // corps à corps (corps_a_corps.cpp) : geste wr::melee::Move, 0 : aucun ; t : s ; x, z, cap : la scène, commune aux deux hommes ; ax, az, lacet : d'où il part ; porte : le dernier coup est parti
  struct Cac { uint8_t geste = 0; bool victime = false, porte = false, libre = false, touche = false, manque = false; int autre = -1; float t = 0, t0 = 0, cap = 0, lacet = 0; double x = 0, z = 0, ax = 0, az = 0; } cac; float cacRepos = 0, esquive = 0, esquiveCap = 0; int menace = -1;   // libre : l'autre n'est pas encore pris, rien ne lui arrive avant le contact ; touche : à cet instant le poing l'atteindrait ; manque : il a frappé dans le vide ; t0 : instant de la scène où celui-ci y est entré ; menace : celui qui l'attaque ; esquive : s de recul restantes
  // le dernier coup reçu : d'où il vient, où il a porté ; un corps qui tombe part de là. nature : 1 balle, 2 poing, 3 souffle, 4 véhicule, 5 il s'affaisse ; partie : 1 tête, 2 torse, 3 bras, 4 jambe ; x, y, z depuis ses pieds ; dx, dy, dz : sens, unitaire ; force : N·s ; mou : mort près du joueur, l'affichage laisse tomber son corps
  struct Coup { uint8_t nature = 0, partie = 0; bool mou = false, juge = false; float x = 0, y = 0, z = 0, dx = 0, dy = 0, dz = 0, force = 0; int64_t tick = -1000; } coup;
  bool depouille = false, fouille = false;  // mort dont l'arme a été ramassée ; dont les poches ont été vidées
  int charge = -1;                          // conteneur dans les bras d'un soldat de l'IA (−1 : aucun)
  int vehicule = -1, siege = 0; float monte = 0, renverse = 0;   // à bord : véhicule et siège ; monte : s avant d'être installé ; renverse : s au sol après un choc
  struct Projection { uint8_t genre = 0; float t = 0, duree = 0, haut = 0, cap = 0, v = 0; } proj;   // corps lancé par un souffle ou un véhicule : 1 projeté, 2 bousculé sans tomber ; t : s ; duree : s en l'air ; haut : m ; cap : où il part ; v : m/s à plat
  // geste autour d'un véhicule (wr::veh::Move) : t < 0, il en fait le tour jusqu'à la portière ; dx, dy, dz : d'où il part, dans le repère du véhicule ; depot : −1, ou véhicule × 8 + place où l'IA a laissé son arme (0 à 3 : coffre ; 4 + n : siège n)
  struct GesteVeh { uint8_t quoi = 0; bool prise = false; int vehicule = -1, siege = -1, soute = -1, place = -1; float t = 0, duree = 0, lacet = 0; double dx = 0, dy = 0, dz = 0, wx = 0, wz = 0; bool neuf = true; } gv; int depot = -1;
  uint8_t port = 0; float portT = 0, portA = 0, portG = 0, portL = 0, portCalme = 0; int cache = -1, portC = -1;   // ia_port.cpp. port : 0 arme en main, 1 à la bretelle, 2 cachée ; portT : s avant de pouvoir tirer ; cache : caisse × 8 + case où il a laissé son arme longue ; portC : caisse vers laquelle il va
  bool couche = false; float pose = 0, poseCap = 0;      // couché ; pose : 0 debout ou accroupi, 1 à plat ventre (transition)
  wr::inv::WeaponUpgradeLevels amel; int engin = -1;   // améliorations de l'arme en main ; engin : ce qu'il lance à la place de sa grenade (−1 : rien)
  // équipement d'un soldat de l'IA : l'arme qu'il n'a pas en main, ses pansements, le geste en cours (1 se panse, 2 change d'arme, 3 fouille un mort)
  struct Poche { int arme = -1, munitions = 0, reserve = 0; float usure = 0; bool enraye = false, enPoing = false, lache = false /* il vient de laisser tomber son arme longue et tire son arme de poing */; uint8_t pansements = 2, geste = 0; wr::inv::WeaponUpgradeLevels amel; float t = 0, pv = 0; int corps = -1, sol = -1 /* l'arme à terre qu'il ramasse */; } poche;
  float radio = 0;                          // s : le chef d'escouade parle dans son combiné (affichage)
  bool macro = false; float macroTir = 0;   // SimLOD : hors de la bulle TPS, simulation 2D vectorielle
};
struct Projectile { double x, y, z, vx, vy, vz; float penetration, degats, vie; int tireur, faction, arme; bool actif; uint8_t signale = 0; int vehicule = -1, cible = -1; float age = 0; };   // vehicule : tiré d'un engin ; cible : aéronef que poursuit un missile ; signale : grenade au sol, annoncée à l'IA au premier choc puis à l'arrêt
struct ArmeSol { int id = 0, qui = -1, arme = 0, munitions = 0, reserve = 0; double x = 0, y = 0, z = 0; float usure = 0, cap = 0; bool enraye = false; wr::inv::WeaponUpgradeLevels amel; uint64_t tick = 0; };   // une arme tombée d'une main ; qui : l'unité qui l'a lâchée
struct Nappe { double x = 0, y = 0, z = 0; float rayon = 3, t = 0, duree = 10, degats = 0; bool feu = false; int faction = -1, tireur = -1; };   // flaque en feu ou nuage de fumée, posé au sol
struct Convoi { int id = 0, faction = 0, origine = -1, destination = -1; std::vector<int> chemin; int etape = 0; double x = 0, z = 0; float lacet = 0, pv = 300; int bien = Munitions; float quantite = 0; uint8_t etat = 0; };
struct Groupe { float pop = 0, satisfaction = 0.5f, radicalisation = 0.1f; };   // strate sociale (classe × orientation)
struct Faction {
  FactionCfg c; double tresor, dette, masse, masseAvant; float inflation = 0.02f, taux = 0.05f, prixIndice = 1;
  float moral, stabilite, risque = 0, corruption; double pib = 0, recettes = 0, depenses = 0;
  float stock[NB_BIENS] = {}; std::array<std::array<Groupe, 4>, 3> strates{};   // 3 classes × 4 orientations
  bool decrets[NB_DECRETS] = {}; float sanctions = 0; bool fmi = false; int nbStructures = 0; float effectifs = 0; int unitesVivantes = 0;
};
struct Arete { int a, b; double longueur; bool coupee = false; int pont = -1; };
struct Noeud { double x, z; };

}  // namespace g1

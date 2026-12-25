/* Interface C du cœur de simulation « Game 1 » (même forme que pg/api.h de PES Hub r88).
   Phase de chargement : g1_load() reçoit les textes JSON (lus une seule fois).
   Phase temps réel : g1_input / g1_step, puis lecture de l'état par pointeurs vers des tableaux de flottants (aucune
   analyse de texte). Seuls les événements sont sérialisés (JSON), à la demande. Toutes les positions exportées sont
   RELATIVES à l'origine flottante (g1_etat()[8..9]) : l'hôte ajoute l'origine s'il a besoin de coordonnées monde.
   Consommateurs : natif/src (bgfx) et coeur/sim (sans rendu). */
#pragma once
#ifdef __cplusplus
extern "C" {
#endif
#if defined(_WIN32) && defined(G1_DLL)
#define G1_API __declspec(dllexport)
#else
#define G1_API __attribute__((visibility("default")))
#endif

/* unité, colonnes 67 à 78 : main sur un battant (porte de bâtiment ou ouvrant de véhicule) : 1 ouvre, 2 ferme, 3 pousse de l'épaule, 4 et 5 ouvre et referme la portière en montant ou en descendant ; s avant le contact ; 1 : elle tient encore ; poignée x y z ; sens de la poussée ; sens des doigts */
#define G1_STRIDE_UNITE 91      /* x y z lacet tangage vitesse pv faction etat arme munitions jambe bras humain couvert id macro(SimLOD) chaleur(FLIR) recharge(s) lancer(s, > 0 : bras armé)
                                   stress(0..1) alerte(0 calme, 1 doute ou recherche, 2 combat) adosse(1 : debout, dos à un mur ; 2, 3 : accroupi contre un muret, le mur à sa droite ou à sa gauche) mur(cap qui tourne le dos au mur)
                                   saut(0 : aucun, sinon avancement jusqu'à 1) saut_cap saut_avant(m du départ à l'obstacle) saut_course(1 : lancé) radio(1 : combiné en main) ; 29 arme de poing en main ; 30 geste : 1 se panse, 2 mange, 3 change d'arme, 4 fouille un mort ; corps à corps : 31 geste (wr::melee::Move, + 8 pour la victime ; un mort garde le sien)
                                   32 temps(s) 33 34 35 scène commune aux deux hommes : x z cap ; 36 change d'arme : s restantes (0 : non) ; 37 chargeur vide ou arme enrayée ; 38 usure de l'arme en main (0 à 1) ; 39 arme portée au dos ou à l'étui (−1 : aucune) ; 40 couché (0 à 1, transition comprise) ; 41 véhicule (−1 : à pied) 42 place dans ce véhicule 43 geste d'atelier en cours (1) ; 47 caisse portée à bras : son rang dans g1_conteneurs + 1 (0 : aucune) ; 48 part du chargeur en place (0 à 1) ; 49 part de celui qui le remplacera (la réserve peut manquer) ; 50 caisse qu'il ramasse (avancement, 0 à 1) ou repose (−1 à 0), 51 son rang + 1, 52 durée de ce geste, s 53 où (0 au sol, 1 coffre ou benne, 2 siège) 54:xyz du bord où passe la caisse 57 cap de l'homme ; 58 59 poids de l'arme en main et de celle du dos (kg) ; 60 bretelle à dégrafage rapide ; 61 corps lancé (1 projeté, 2 bousculé) 62 temps(s) 63 durée du vol(s) 64 hauteur(m) 65 cap ; 66 port de l'arme : 0 en main, 1 à la bretelle, 2 cachée, 3 son arme longue vient de tomber, celle de poing sort de l'étui ; 67 à 78 main sur un battant ; 79 adossé : côté où le mur s'arrête (1 sa gauche, -1 sa droite, 0 : non) 80 s depuis qu'il se penche à cet angle (0 : non) ; 81 à 89 le dernier coup reçu : nature (0 aucun, 1 balle, 2 poing, 3 souffle, 4 véhicule, 5 il s'affaisse ; pour un mort : son corps tombe comme un corps mou) partie (1 tête 2 torse 3 bras 4 jambe) xyz du contact depuis ses pieds, sens, force (N·s ; lancé : sa vitesse à plat, m/s) ; 90 il frappe un homme encore libre : 1, 2 si son poing l'atteint (0 : scène à deux) */
#define G1_STRIDE_STRUCTURE 14  /* x y z l h p lacet etat role pv/pvMax faction materiau chaleur(FLIR) plafond(m, 0 : plein) */
#define G1_STRIDE_MUR 11        /* x y z (centre) l h p lacet materiau structure genre pied : bâtiments ouverts ; genre : 0 mur, 1 plancher ou marche, 2 garde-corps ; pied : au-dessus du sol du bâtiment ; battants de leurs portes (materiau −1 ; bord libre, donc poignée, vers +l) */
#define G1_STRIDE_ARME_SOL 11   /* arme tombée d'une main : id x y z cap(de l'homme) arme part_du_chargeur(0 à 1) unité qui l'a lâchée âge(s) usure poids(kg) */
#define G1_STRIDE_PROJECTILE 10  /* x y z vx vy vz explosif (2 : grenade) arme munition (−1 : arme à main) âge(s) */
#define G1_STRIDE_CIVIL 24      /* x y z lacet vitesse etat (0 marche, 1 occupé, 2 doute, 3 fuite, 4 mort, 5 recule face au danger, 6 figé, 7 caché, 8 va prévenir une patrouille, 9 court à une voiture ou la conduit) chaleur(FLIR) ; 7 à 11 corps lancé, comme 61 à 65 d'une unité ; 12 à 20 le coup, comme 81 à 89 ; 21 mains en l'air ; 22 blessure de jambe ; 23 panique 0 à 1 */
#define G1_STRIDE_CONVOI 8      /* x y z lacet faction bien quantite etat */
#define G1_STRIDE_FACTION 24    /* tresor dette masse inflation taux prixIndice moral stabilite risque pib recettes depenses
                                   sanctions fmi unites effectifs stocks[6] couleur structures */
#define G1_STRIDE_ROUTE 5       /* x0 z0 x1 z1 coupee */
#define G1_STRIDE_ESCOUADE 18   /* id x y z chef ordre etat cibleX cibleZ vivants effectif moral contact commandable detaillee discrete distance arme */
#define G1_TAILLE_ETAT 40       /* voir g1_etat() */

G1_API void* g1_alloc(int n);
G1_API void g1_free(void* p);
G1_API int g1_load(const char* materiaux, const char* armes, const char* scenario, const char* reglages);
G1_API const char* g1_error(void);
G1_API const char* g1_warnings(void);          /* JSON : tableau de chaînes */
/* script Lua du scénario (sol2, module r88) : exécuté après g1_load, puis hooks on_scenario_init / on_hour / on_event.
   Renvoie 0 en cas d'erreur (message dans g1_error). */
G1_API int g1_script(const char* source, const char* nom);
G1_API const char* g1_script_nom(void);        /* fichier Lua déclaré par le scénario (champ « script »), relatif à data/scripts */
G1_API const char* g1_narratif(void);          /* état courant de la machine à états narrative */
G1_API void g1_step(float dtReel);             /* accumulateur → ticks fixes de 1/20 s */
G1_API void g1_tick(void);                     /* un tick exactement (tests, serveur sans rendu) */
G1_API int g1_ticks(void); G1_API float g1_avance(void);   /* ticks faits depuis le chargement ; part (0 à 1) du suivant déjà écoulée : l'affichage va de l'avant-dernier état au dernier sans à-coup */
/* entrée TPS : axes (−1..1) relatifs à la caméra, angles de la caméra (rad), position de la caméra (repère local),
   boutons : bit0 sprint, bit1 accroupi, bit2 tir, bit3 visée, bit4 recharger, bit5 lancer une grenade, bit6 franchir, bit7 corps à corps, bit8 à plat ventre, bit9 frein à main (hélicoptère : monter), bit10 klaxon */
G1_API void g1_input(float avant, float cote, float lacetCam, float tangageCam, float camX, float camY, float camZ, unsigned boutons);
G1_API void g1_mode(int mode);                 /* 0 tactique (1:1), 1 exploration (×10), 2 stratégique (1 s = 1 h) */
G1_API int g1_decret(int faction, int decret, int actif);
G1_API void g1_budget(int faction, int poste, float part);
G1_API int g1_terraformer(int outil, float x, float z, float rayon, float force, int dev);   /* x, z : repère local */
G1_API void g1_reponse_diplomatique(int de, int vers, int accord, const char* texte);
G1_API int g1_heightmap16(const void* pixels, int cote, float altMin, float altMax);

/* escouades de la faction du joueur. ordre : 0 aucun (objectif de l'état-major), 1 tenir, 2 fixer par le feu, 3 déborder par la gauche,
   4 par la droite, 5 avancer, 6 se replier, 8 me suivre, 9 poser un pont provisoire (elle rejoint la rive et tient, 5 min de jeu) ; donné : 0 rend l'escouade à l'état-major. etat : 0 aucun, 1 en transmission,
   2 en cours, 3 en place, 4 rompu, 5 sans réponse. Point facultatif (repère local) sauf pour avancer ; sans lui : tenir sur place, se replier
   vers l'avant-poste le plus proche, fixer ou déborder l'ennemi signalé. Le Commandant joint toutes ses escouades (radio, 0,3 à 0,8 s ; de vive
   voix à moins de 15 m), l'Agent celles à portée de voix. Renvoie 0 si l'ordre est refusé (événement « refus »). */
G1_API int g1_escouades_count(void); G1_API const float* g1_escouades(void);
#define G1_INVENTAIRE 64         /* 4 emplacements (longue A, longue B, poing, libre) × 5 : arme (-1 : vide) chargeur réserve état (0 à 1) sangle rapide ; puis 20 emplacement en main, 21 caisses de cartouches,
                                    22 bandages, 23 trousses, 24 rations, 25 faim (1 : rassasié), 26 poids (kg), 27 objet en cours (0 : aucun), 28 arme qu'on sort (-1), 29 avancement (0 à 1), 30 allure (0 à 1), 31 ce que lance G (0 grenade, 1 Molotov, 2 fumigène) ;
                                    32 à 40 tissu, alcool, mélange fumigène, poudre, vivres, Molotov, fumigènes, cartouches 7,62 x 39, cartouches 9 x 19 ; 41 pièces d'arme ; 42 atelier (0 rien, 1 fabrique, 2 améliore) 43 recette ou amélioration en cours ;
                                    44 à 47 paliers de l'arme en main (chargeur, recul, recharge, dégâts) ; 48 atelier à portée ; 49 recettes possibles (bits) ; 50 contenance du chargeur ; 51 couché */
G1_API const float* g1_inventaire(void);
G1_API int g1_utiliser(int objet);               /* 1 caisse de cartouches, 2 bandage, 3 trousse (accroupi), 4 ration, 14 et 15 cartouches fabriquées ; 0 : refusé, raison dans les événements */
G1_API int g1_changer_arme(int emplacement);     /* 0 à 2 */
G1_API int g1_corps_a_corps(void);               /* ce que ferait la touche (g1_input, bit 128) : 0 rien, 1 et 2 de face, 3 par derrière, 4 étranglement, 6 parer */
G1_API int g1_fabriquer(int recette);            /* 0 à 6, wr/crafting.hpp ; accroupi ; 0 : refusé, raison dans les événements */
G1_API int g1_ameliorer(int quoi);               /* 0 chargeur, 1 recul, 2 recharge, 3 dégâts, 4 remise en état (usure, arme passée au feu) ; près d'un QG, avant-poste, dépôt ou caserne ami */
G1_API int g1_engin(int e);                      /* ce que lance G : 0 grenade, 1 Molotov, 2 fumigène */
#define G1_STRIDE_NAPPE 7        /* x y z rayon feu(1)/fumée(0) âge(s) reste(s) */
G1_API int g1_nappes_count(void); G1_API const float* g1_nappes(void);
G1_API int g1_ramasser(void);                    /* l'arme d'un mort ou tombée par terre, à moins de 2 m */
G1_API const char* g1_arme_nom(int i);
G1_API int g1_ordre(int escouade, int ordre, int discret, int avecPoint, float x, float z);
G1_API const float* g1_point_vise(void);       /* x, z (repère local), 1 si la caméra montre quelque chose */

/* terrain */
G1_API int g1_terrain_n(void);                 /* n cellules par côté ; (n+1)² hauteurs */
G1_API float g1_terrain_cellule(void);
G1_API float g1_terrain_taille(void);
G1_API float g1_niveau_eau(void);            /* altitude de l'eau (m), −1 : pas d'eau */
G1_API int g1_terrain_revision(void);          /* change à chaque modification du relief */
G1_API const float* g1_terrain_hauteurs(void);
G1_API const unsigned char* g1_splatmap(void);   /* n² × 4 octets : poids herbe, terre, roche, neige (somme ≈ 255) */
G1_API const float* g1_cellules(void);         /* n² × 4 : biome, zone, propriétaire, ressource */
G1_API const float* g1_heatmap(int type);      /* n² valeurs 0..1 : 0 PIB, 1 chômage, 2 pollution, 3 densité, 4 ressources, 5 contrôle, 6 incertitude,
                                                  7 moral des secteurs, 8 ravitaillement des secteurs */

/* véhicules : donner le catalogue (vehicules_1987.json) avant g1_load ; sans lui, la partie n'en a pas */
G1_API void g1_tenue_vehicule(const char* id, const char* json);   /* data/tenue/<id>.json, avant g1_load */
G1_API void g1_catalogue_vehicules(const char* json); G1_API int g1_vehicules_modeles(void); G1_API const char* g1_vehicule_modele_id(int i); G1_API const char* g1_vehicule_modele_nom(int i);
#define G1_VEHICULE_FICHE 100    /* genre (0 roues, 1 chenilles, 2 deux-roues, 3 bateau, 4 avion, 5 hélicoptère, 6 remorque, 7 affût) L l h zAvant voie rayon vmax(km/h) trMax réservoir essieux hcg course masse diesel moteurArrière tôle sièges kW garde ; 20 à 27 z des essieux ; 28 + 3k siège k (x y z) */
G1_API const float* g1_vehicule_fiche(int i);
#define G1_STRIDE_VEHICULE 57    /* modèle x y z qw qx qy qz vitesse(m/s) tr/min rapport puissance marche essence température moteur caisse feu(s) épave saleté r g b 23:pièces détachées 24:ouvertes 25:vitres cassées 26:siège dont la portière bouge 27:t
                                    28:azimut site recul 31:arme munitions 33:braquage 34:bits (1 klaxon 2 phares 4 frein à main 8 freine) fuite faction conducteur 38:vx vy vz 41:déformé attelé pilote loin bruit(m) id équipage km 49:volant (rad, positif à droite : horaire pour le conducteur) 50:radio (0 éteinte, 1 à 5 canal) 51:volume 52 à 55:rotation des aiguilles vitesse, compte-tours, essence, eau (rad depuis le repos, sens horaire) 56:témoin de réserve */
G1_API int g1_vehicules_count(void); G1_API const float* g1_vehicules(void);
G1_API const float* g1_vehicule_roues(int v);        /* 16 × 4 : enfoncement(m) angle glisse bits (1 crevée 2 perdue 4 au sol) */
G1_API const float* g1_vehicule_deformation(int v);  /* 72 × 3 : déplacement des nœuds, x (gauche, milieu, droite) puis y (bas, milieu, haut) puis z (8 rangs, avant vers arrière) */
#define G1_DEGATS 248
G1_API const float* g1_vehicule_degats(int v);       /* 0:tôle noircie 1:flammes du chargement 2:s avant qu'il saute 3:vitres fêlées (bits) 4:fumée du moteur 5:impacts de balle à dessiner 6:impacts reçus ; 8 à 13:avant arrière gauche droite toit dessous, 0 intact 1 embouti 2 écrasé ; 16 + 7k:impact k, x y z, normale, rayon (repère du véhicule) ; 240:boîte de ce qui reste de la caisse, x0 y0 z0 x1 y1 z1 246:morceaux partis (bits : tourelle, rotor, anticouple, aile gauche, aile droite, queue, nez) */
/* armement de bord. g1_munition_fiche : calibre(mm) masse(kg) TNT(kg) effet (1 balle 2 perforant 3 perforant explosif 4 sous-calibré 5 flèche 6 charge creuse 7 écrasement 8 explosif 9 perforant incendiaire 10 explosif incendiaire 11 missile 12 fumigène) traceuse bombe poussée(s) guidage freinée portée(m)
   g1_vehicule_emports : nombre, puis par point : munition, porteur (0 pylône 1 rail 2 rail double 3 bout d'aile 4 UB-16 5 UB-32 6 Matra), restants, emport complet, x y z (sous l'aile, repère du véhicule)
   g1_vehicule_viseur (joueur) : 0 rien 1 point d'impact calculé ; x y z ; durée(s) ; bombe ; accrochage 0 à 1 (−1 : pas d'autodirecteur) ; cible x y z ; facteur de charge ; incidence(rad) ; tremblement ; vitesse(m/s) ; hauteur(m) ; masse(kg) ; arme choisie ; nombre d'armes ; coups de la sorte choisie ; coups en tout ; rechargement(s) ; axe de l'arme x y z */
G1_API int g1_munitions_count(void); G1_API const char* g1_munition_modele(int i); G1_API const char* g1_munition_nom(int i); G1_API const float* g1_munition_fiche(int i);
G1_API const float* g1_vehicule_emports(int v); G1_API const float* g1_vehicule_viseur(void); G1_API const char* g1_vehicule_arme_dite(int v); G1_API int g1_vehicule_charge(int sens);
G1_API int g1_convoi_modele(int i);                  /* modèle du camion d'un convoi, -1 : pas de catalogue */
#define G1_DEBRIS 28
#define G1_NB_DEBRIS 96
G1_API const float* g1_vehicule_eclats(int cfg);    /* 8 × 6 : boîtes où la tôle éclate, x0 y0 z0 x1 y1 z1 */
G1_API const float* g1_debris(void);                 /* G1_NB_DEBRIS × G1_DEBRIS pièces arrachées : véhicule (−1 : libre), pièce (0 à 7 tôle, 8 + morceau, 16 + roue, 32 + éclat), âge, x y z, quaternion (w x y z), son centre dans le véhicule, boîte où la caisse se taille, vitesse ; 20:vitesse x y z 23:rotation x y z 26:numéro de naissance */
G1_API const float* g1_vehicule_trains(int v);       /* 16 × 8 : centre de la roue x y z (repère du véhicule), pincement, carrossage relatif à la caisse, débattement (0 à 1), charge (N), genre de suspension ; pour poser roues et bras */
G1_API const float* g1_vehicule_rangement(int v);    /* sièges, kg max, kg ; 3 + 3k siège k : arme (-1) chargeur occupé ; 15 + 3k coffre k : arme chargeur kg */
/* autoradio : 0 allumer/éteindre, 1 et -1 canal suivant/précédent, 11 à 15 touche directe, 2 et -2 volume ; radios.json à donner avant g1_load */
G1_API void g1_catalogue_radios(const char* json); G1_API int g1_vehicule_radio(int action); G1_API const char* g1_radio_nom(int canal); G1_API float g1_radio_mhz(int canal); G1_API int g1_radio_pistes(int canal); G1_API const char* g1_radio_piste(int canal, int i);
/* coffres et gestes. g1_vehicule_ranger : nature 0 siège, 1 coffre principal, 2 rangement fixe (galerie, coffre latéral, caisse intérieure).
   g1_armes_rangees : véhicule, nature, place, arme, munitions, état, x y z (dessous de l'arme couchée), axe du canon ×3, axe du viseur ×3, visible (+ 2 : noircie par le feu).
   g1_unites_gestes, une ligne par unité : geste (wr::veh::Move), t (s ; < 0 : il fait le tour), posture (wr::veh::Seat), angle du volant, siège x y z, lacet du véhicule, départ x y z (repère du véhicule), lacet de départ, véhicule, cible de la main x y z, volant : centre x y z, axe vers le conducteur x y z (nul : guidon), rayon (0 : aucun), genre du véhicule ; 24:rayon du boudin ou de la poignée, angle de prise (rad, au-dessus de l'horizontale) ; guidon, déjà braqué : 16 à 18 est la poignée gauche, 26:la droite x y z, 29:sens de la gauche vers son bout x y z, 32:de la droite x y z
   g1_vehicule_soutes : nombre, puis par rangement : archétype (wr::inv::TrunkArchetype), fixe, exposé, angle, visible, places, accès ×3, foyer ×3 */
#define G1_STRIDE_RANGEE 16
G1_API int g1_vehicule_soute_proche(int* laquelle);   /* véhicule dont le joueur atteint un rangement, −1 : aucun ; laquelle : 0 principal, 1 fixe */
G1_API int g1_vehicule_echange(int deposer);           /* pose l'arme en main, ou reprend la première arme rangée */
G1_API int g1_armes_rangees_count(void); G1_API const float* g1_armes_rangees(void); G1_API const float* g1_vehicule_soutes(int v);
#define G1_STRIDE_GESTE 64   /* 45 : 1 = une portière à battant à côté de lui ; 46 à 48 un point de sa garniture, 49 à 51 vers l'habitacle, elle suit le battant ; 52 à 63 la main à la portière, comme 67 à 78 d'une unité ; 43 : 1 = il referme une portière du dehors, le corps fait face au cap 44 ; 36 : 1 = il passe par une portière à battant ; 37 à 39 le milieu de l'ouverture, 40 à 42 la place dehors, derrière le battant */
G1_API const float* g1_unites_gestes(void); G1_API const float* g1_civils_gestes(void);   /* les mêmes colonnes, pour les passants qui prennent une voiture */
/* garage : quoi 0 teinte, 1 seconde teinte, 2 finition (0 à 5), 3 plaque, 4 inscription, 5 blindage de fortune, 6 moteur réglé */
G1_API double g1_vehicule_valeur(int v); G1_API int g1_vehicule_vendre(void); G1_API int g1_vehicule_acheter(const char* id); G1_API int g1_vehicule_personnaliser(int quoi, int valeur, const char* texte); G1_API const char* g1_vehicule_plaque(int v);
/* cargaisons : commodities_1987.json à donner avant g1_load ; quoi : 0 vendre 1 acheter 2 utiliser 3 livrer 4 transborder 5 jeter ; marchandise 1 à 12 */
G1_API void g1_catalogue_marchandises(const char* json); G1_API int g1_marchandises(void); G1_API const char* g1_marchandise_nom(int id); G1_API float g1_marchandise_prix(int id); G1_API int g1_cargaison(int quoi, int marchandise, int quantite); G1_API int g1_cargaison_soudoyer(void); G1_API float g1_bourse(void);
G1_API const float* g1_vehicule_cargaison(int v);    /* kg, kg max, valeur ici, litres du fût entamé ; 4 + 2k lot k : marchandise quantité */
G1_API int g1_vehicule_proche(void); G1_API int g1_vehicule_interagir(void); G1_API int g1_vehicule_siege(int sens); G1_API int g1_vehicule_arme(void); G1_API int g1_vehicule_phares(void); G1_API int g1_vehicule_atteler(void);
G1_API int g1_vehicule_ranger(int emplacement, int nature, int place, int deposer);   /* nature : 0 siège (de l'intérieur), 1 coffre, 2 rangement fixe */
/* ouvrants, rangés comme les pièces (2 capot, 3 coffre, 4 à 7 portières avant g d, arrière g d ; écoutilles et verrières sur les mêmes rangs) */
#define G1_OUVRANT 13            /* genre (0 absent, 1 tourne, 2 glisse) pivot xyz axe xyz course poignée xyz porté par la tourelle, ouverture 0 à 1 */
G1_API const float* g1_vehicule_ouvrants(int v);     /* 8 × G1_OUVRANT */
G1_API int g1_porte(void);                           /* ouvre ou referme la porte de bâtiment qu'on a devant soi ; 0 : aucune, ou les mains prises */
G1_API int g1_porte_proche(void);                    /* −1 : aucune ; 0 fermée, 1 ouverte */
G1_API int g1_vehicule_ouvrir(int piece);            /* -1 : celui qu'on a sous la main ; ouvre ou ferme */
G1_API int g1_vehicule_ouvrant_proche(void);         /* véhicule × 8 + pièce, -1 : aucun ; pour l'invite à l'écran */
/* commandes d'habitacle, rangs de `enum Bouton` (0 clé 1 feux 2 feux de route 3 clignotant 4 essuie-glace 5 lave-glace 6 starter 7 allume-cigare 8 détresse 9 dégivrage 10 brouillard 11 ventilateur 12 levier de vitesses 13 frein à main 14-17 manivelles 18-21 poignées intérieures 22-25 poignées extérieures ; portes avant g d, arrière g d) */
#define G1_BOUTONS 26
#define G1_COMMANDE 13           /* genre (0 absente, 1 tourne, 2 coulisse) pivot xyz axe xyz course centre xyz porteuse (-1 ou pièce ouvrante) position -1 à 1 : angle ou recul = position × course */
G1_API const float* g1_vehicule_commandes(int v);    /* G1_BOUTONS × G1_COMMANDE */
G1_API int g1_vehicule_bouton(int bouton, int sens); /* sens : 0 bascule, -1 et 1 */
G1_API int g1_vehicule_bouton_vise(float ox, float oy, float oz, float dx, float dy, float dz);   /* rayon de l'œil, repère de rendu ; -1 : rien */
G1_API const float* g1_vehicule_habitacle(int v);    /* 0-3 glaces (0 fermée, 1 baissée) 4 clignotant gauche allumé 5 droit 6 essuie-glace (0 à 1, aller-retour) 7 feux de route 8 dégivrage 9 brouillard 10 ventilateur 11-18 poignées tirées, par pièce */
/* apparence, propre à chaque véhicule : couleurs 0xRRVVBB (c2 = -1 : inchangée) ; décalque : {"image": "x.png" ou "texte:MOT", "piece": "caisse", "p": [x,y,z], "n": [..], "haut": [..], "taille": [l,h], "opacite": 1, "usure": 0, "miroir": false} */
G1_API int g1_vehicule_peindre(int v, int c1, int c2); G1_API int g1_vehicule_decalquer(int v, const char* json); G1_API int g1_vehicule_decalque_effacer(int v, int rang);   /* rang -1 : tous */
G1_API const char* g1_vehicule_decalque(int v, int rang); G1_API const float* g1_vehicule_apparence(int v);   /* version, r g b, seconde r g b (-1 : celle du modèle), rugosité, rugosité du vernis, réflectance, réflectance du vernis, épaisseur du vernis, métal, paillettes, verre : rugosité réflectance poussière, nombre de décalques */
G1_API int g1_vehicule_creer(const char* id, float x, float z, float lacet); G1_API void g1_vehicule_essai(int v, int quoi, float force);   /* essais et captures : 0 explose, 1 brûle, 2 choc avant, 3 choc latéral, 4 ouvre la pièce `force`, 5 phares, 6 brise la vitre `force`, 7 mis en vol à `force` mètres, 8 un tir de l'arme `force`, 9 tourelle à `force` rad, 11 pièces arrachées sans explosion */
G1_API int g1_autodirecteur(void);                   /* missile du joueur : 0 rien, 1 accroche, 2 verrouillé */

/* entités */
G1_API int g1_structures_count(void);  G1_API const float* g1_structures(void); G1_API int g1_civils_count(void);  G1_API const float* g1_civils(void);  G1_API int g1_armes_sol_count(void); G1_API const float* g1_armes_sol(void);
G1_API int g1_murs_count(void);  G1_API const float* g1_murs(void);
G1_API int g1_marches(float x, float y, float z, float* sur6);   /* escalier sous ses pieds ou tout près : nombre de marches (0 : aucun), puis giron, hauteur d'une marche, distance depuis la première, hauteur au-dessus du palier du bas, sens de la montée x z */
G1_API int g1_cac_autre(int unite);   /* celui avec qui il est au corps à corps, ou −1 */
G1_API float g1_canon_libre(int unite);   /* m devant l'axe du corps avant un mur ou un battant, dans la direction du canon ; 2,6 au plus */
G1_API float g1_libre(float x0, float y0, float z0, float x1, float y1, float z1);   /* part du segment (0 à 1) sans terrain ni mur : recul de la caméra */
G1_API int g1_unites_count(void);      G1_API const float* g1_unites(void);
G1_API int g1_projectiles_count(void); G1_API const float* g1_projectiles(void);
G1_API int g1_convois_count(void);     G1_API const float* g1_convois(void);
G1_API int g1_routes_count(void);      G1_API const float* g1_routes(void);
G1_API int g1_factions_count(void);    G1_API const float* g1_factions(void);
G1_API const char* g1_faction_nom(int i);
G1_API const char* g1_faction_id(int i);
/* visée du joueur : hausse (m, 0 : aucune) ajoutée à son tir ; angle de chute (rad) d'une arme à une distance, frottement de l'air compris ; dispersion du moment (rad, écart type) */
G1_API void g1_hausse(float metres); G1_API float g1_chute(int arme, float metres); G1_API float g1_dispersion(void); G1_API float g1_impulsion(int arme);   /* kg·m/s à la bouche */
G1_API int g1_armes_count(void); G1_API const char* g1_arme_id(int i); G1_API int g1_arme_chargeur(int i);   /* cartouches quand elle est pleine */
G1_API const float* g1_relations(void);        /* nf × nf : relation (−100..100) ; puis nf × nf : guerre (0/1) */
/* couche stratégique (secteurs, contacts, frappes, coalitions) */
#define G1_STRIDE_SECTEUR 14    /* x z proprietaire (-1 : personne) infra (bits : 1 caserne, 2 usine, 4 aérodrome, 8 dépôt, 16 radar, 32 base navale) moral ravitaillement
                                   degats conteste insurrection relie source amis hostiles production ; pour les secteurs ennemis, le jeu ne montre que ce qu'il veut */
G1_API float g1_loyaute(int faction);            /* loyauté du clan de cette faction, 0 à 1 ; sous 0,35 il bascule */
#define G1_STRIDE_PISTE 8       /* x z rayon etat (1 écho radar inconnu, 2 identifié) faction (-1 : inconnue) nb (0 : inconnu) age (s) id */
#define G1_STRIDE_ZONE 5        /* x z rayon nature (0 à 2 : frappe en route, 3 : retombées) reste (s réelles ; h de jeu pour les retombées) */
G1_API int g1_secteurs_count(void);    G1_API const float* g1_secteurs(void);
G1_API const unsigned char* g1_secteurs_carte(void);   /* n² : secteur de chaque cellule */
G1_API int g1_pistes_count(void);      G1_API const float* g1_pistes(void);   /* ce que sait la faction du joueur, alliés compris */
G1_API int g1_zones_count(void);       G1_API const float* g1_zones(void);
G1_API const float* g1_strategie(void);        /* tension (0 à 100), moral mondial, salves d'artillerie, missiles, CBRN, patrouilles alliées, coût de la couche (µs, pire tick récent) */
G1_API const unsigned char* g1_traites(void);  /* nf × nf : bits 1 alliance, 2 passage, 4 embargo (de la ligne contre la colonne) */
G1_API int g1_traite(int faction, int type, int actif);   /* proposition du Commandant : 1 alliance, 2 passage, 4 embargo ; 0 si refusée (événement « refus ») */
G1_API int g1_frappe(int type, float x, float z);         /* Commandant : 0 artillerie, 1 missile de croisière, 2 CBRN ; repère local */
#define G1_STRIDE_PONT 9        /* x z etat (0 intact, 1 abîmé, 2 coupé) solidité (0 à 1 ; rouvert à 0,6) faction au travail (-1 : personne)
                                   arret (0 aucun, 1 pas de rive ravitaillée, 2 ennemi proche, 3 pas de matériel, 4 interdit, 5 personne sur le chantier) heures avant réouverture (0 : ouvert) interdit
                                   provisoire (1 : pont flottant ; rangés après les autres, sans g1_reparation) */
G1_API int g1_ponts_count(void);       G1_API const float* g1_ponts(void);
G1_API int g1_reparation(int pont, int autoriser);        /* Commandant : laisser ou non son camp et ses alliés réparer ce pont (autorisé au départ) */
G1_API const float* g1_strates(int faction);   /* 12 × 3 : population, satisfaction, radicalisation */
G1_API const float* g1_decrets(int faction);   /* NB_DECRETS (0/1) puis budget[5] */
G1_API int g1_tuiles_count(void);      G1_API const float* g1_tuiles(void);   /* centres (x, z) des tuiles actives */
/* état global : 0 heure, 1 temps (s), 2 mode, 3 échelle, 4 acte, 5 statut, 6 suspicion, 7 joueur, 8 origineX, 9 origineZ,
   10 munitions, 11 réserve, 12 rechargement, 13 enrayé, 14 pv, 15 usure, 16 faction joueur, 17 nb tuiles,
   18..23 prix légaux, 24..29 prix marché noir, 30 ticks (mod 2^24), 31 révision terrain,
   32 météo (0 clair, 1 pluie, 2 brouillard, 3 pluie + brouillard, 4 neige), 33 intensité, 34 unités détaillées (bulle TPS),
   35 unités en SimLOD, 36 taille d'un chunk (m), 37 rayon d'action (m),
   38 grenades, 39 geste de lancer (s restantes) */
G1_API const float* g1_etat(void);
G1_API const char* g1_events(void);            /* événements depuis le dernier appel (JSON), puis vidés */
#define G1_STRIDE_DIVISION 18   /* id x z branche (0 infanterie, 5 artillerie, 6 ravitaillement ; 1 à 4 à venir) faction etat (0 arrêt, 1 en marche, 2 au contact, 3 bloquée) effectif
                                   vitesse signature ravitaillement carburant munitions moral escouade (numéro de g1_ordre, -1) points du tracé étapes durée restante (s de jeu) attaque */
G1_API int g1_divisions_count(void); G1_API const float* g1_divisions(void);   /* les siennes et celles des alliés ; l'adversaire n'est connu que par g1_pistes */
G1_API const float* g1_itineraire(int division, int* points);   /* 4 par point : x z (repère local) durée depuis le précédent (s de jeu) étape posée par le joueur */
G1_API int g1_deplacer(int division, float x, float z, int ajouter, int attaque);   /* Commandant. ajouter : à la suite des étapes déjà posées ; attaque : poursuivre au contact */
G1_API void g1_annuler_itineraire(int division);
/* conteneurs (caisses, coffres, casiers, râteliers) : conteneurs_1987.json à donner avant g1_load ; sans lui, la partie n'en a pas. Repère : x vers la gauche du conteneur, y haut, z vers celui qui l'ouvre */
G1_API void g1_catalogue_conteneurs(const char* json); G1_API int g1_conteneur_modeles(void); G1_API const char* g1_conteneur_modele_id(int i); G1_API const char* g1_conteneur_modele_nom(int i);
#define G1_ANCRE 13              /* position xyz avant xyz haut xyz ; appui par axe (-1 bas, 0 milieu, 1 haut du contenu ; 2 : axe du canon) ; 1 : posée sur le plateau */
#define G1_CONTENEUR_FICHE (16 + 6 * G1_ANCRE)   /* archétype (0 couvercle, 1 porte, 2 ouvert, 3 coffre-fort) L h l masse 5:charnière xyz axe xyz course(rad) 12:levée du plateau xyz 15:nombre d'ancres, puis les ancres */
G1_API const float* g1_conteneur_fiche(int i);
G1_API int g1_conteneur_objets(void); G1_API const char* g1_conteneur_objet_id(int i); G1_API const char* g1_conteneur_objet_nom(int i); G1_API int g1_conteneur_objet_pile(int i);   /* id : nom du modèle ; pile : lui ajouter _full (> 66 %), _half ou _low (< 33 %) */
#define G1_STRIDE_CONTENEUR 42   /* modèle x y z lacet ouverture(0 à 1) où (0 sol, 1 porté, 2 coffre ou benne, 3 siège, 4 perdu) véhicule faction kg contenu_visible ouvert ; puis 6 × 5 : genre (0 vide, 1 arme, 2 objet) numéro nombre plein cartouches dans l'arme */
G1_API int g1_conteneurs_count(void); G1_API const float* g1_conteneurs(void);
G1_API int g1_conteneur_proche(int* place);      /* celui qu'on a sous la main, -1 : aucun ; place : ce que montre la caméra dedans, -1 : rien */
G1_API int g1_conteneur_porte(void);             /* celui que le joueur porte, -1 : aucun */
G1_API int g1_conteneur_ouvrir(void); G1_API int g1_conteneur_prendre(void); G1_API int g1_conteneur_deposer(void);
G1_API int g1_conteneur_porter(void);            /* soulève, pose, charge dans le coffre (derrière) ou sur un siège (à côté), décharge ; 0 : refusé, raison dans les événements */
G1_API int g1_conteneur_creer(const char* id, const char* camp, float x, float z, float lacet); G1_API void g1_conteneur_etat(int i, int ouvert);   /* essais et captures */
G1_API unsigned g1_hash(void);                 /* empreinte de l'état (déterminisme) */

#ifdef __cplusplus
}
#endif

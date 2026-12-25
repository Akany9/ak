# Game 1 — monde ouvert stratégique & RPG (moteur C++/bgfx, architecture r88)

Mise en œuvre de deux documents :

- le *Document de conception technique & créative v2* (« Monde ouvert stratégique & RPG ») : le jeu ;
- le document *Architecture technique — Évolution du moteur r88 (stratégie militaire & TPS)* : le moteur. Voir
  la section « Document d'architecture r88 » plus bas.

L'ensemble suit l'architecture du moteur **PES Hub r88** : un **cœur de simulation C++20 sans rendu**, déterministe,
et un hôte natif, `natif/`, qui l'affiche : **bgfx** (OpenGL / Vulkan / Direct3D 11-12 / Metal) + **SDL3** + **Dear ImGui**.

```
                ┌───────────────────── coeur/ (C++20, aucune dépendance graphique) ─────────────────────┐
 data/*.json ──►│ donnees.cpp → Monde (tick fixe 20 Hz) : territoire · infrastructures/A* · économie ·  │
                │ société · diplomatie · combat TPS balistique · logistique · séquenceur · 5 actes      │
                │ api.cpp : API C plate g1_* (tableaux float, événements JSON)                          │
                └──────────────┬──────────────────────────────────────────────┬────────────────────────┘
                               ▼                                              ▼
            natif/ : g1_natif (SDL3 + bgfx + ImGui)            sim/ : g1_sim (sans rendu, équilibrage)
```

Le prototype three.js / WebAssembly qui a servi au début du projet a été retiré : le jeu est natif.

**Déterminisme vérifié** : à graine égale, le cœur compilé par GCC et par Clang produit la **même empreinte d'état au
bit près**, en combat comme après 30 jours de simulation stratégique (`coeur/tests/determinisme.sh`). Deux règles le
permettent : aucune fonction `sin/cos/atan2` de la bibliothèque du système (`include/g1/maths.hpp`, uniquement
`+ − × ÷ √`), et aucun tirage aléatoire dans les arguments d'un appel (leur ordre d'évaluation n'est pas spécifié).

Captures : [TPS](docs/captures/natif_tps.png) · [FLIR](docs/captures/natif_flir.png). Compilé et lancé sous Linux
(bgfx OpenGL 4.3, Mesa, Xvfb) avec `--capture`.

## Démarrer

```sh
# 1. cœur : simulateur et tests
coeur/construire.sh
coeur/tests/determinisme.sh               # même empreinte avec GCC et Clang (11 parties)

# 2. hôte natif (récupère SDL3, bgfx.cmake et Dear ImGui ; voir natif/CMakeLists.txt pour réutiliser les sources de r88)
cmake -G Ninja -S natif -B build_natif -DCMAKE_BUILD_TYPE=Release && ninja -C build_natif g1_natif
build_natif/g1_natif --scenario berlin_1945            # F : vision thermique FLIR, O : contours d'escouade
build_natif/g1_natif --scenario frontiere_1987         # couche stratégique : cinq camps, joueur Commandant
build_natif/g1_natif --scenario cuba_1958 --headless 720   # AppState Headless : 30 jours sans fenêtre ni GPU
build_natif/g1_natif --editeur                         # AppState Editor : sculpture du terrain (vue carte)
build_natif/g1_natif --scenario gris_maison --reporter mafia --nu   # terrain gradué : regarder l’IA (docs/TERRAIN_GRIS.md)

# cœur par CMake ; Jolt Physics (MIT) est téléchargé et compilé avec lui
cmake -G Ninja -S coeur -B build_coeur && ninja -C build_coeur && build_coeur/g1_tests coeur/data

# banc sans rendu (« Headless Server Run », équilibrage)
coeur/build/g1_sim coeur/data cuba_1958.json 720 2 --evenements    # 30 jours en vue stratégique
```

Commandes : `ZQSD`/`WASD` (touches physiques), souris, clic gauche tirer, clic droit épauler, `Maj` sprint, `C`
accroupi, `R` recharger, `G` grenade, `Espace` enjamber l'appui de fenêtre devant soi, `Z` (`W` en AZERTY) à plat ventre, `H` choisir grenade, Molotov ou fumigène, `I` sac, atelier et améliorations, `X` corps à corps (et parer, juste avant le coup), **flèches : menu en croix** (une pression choisit, tenir équipe ou utilise), `E` ramasser l'arme d'un mort, `I` équipement, **molette : zoom continu** de la vue TPS jusqu'à la carte stratégique, `M` carte,
`Échap` libérer la souris.

Escouades : `Tab` choisir, `1` tenir, `2` avancer, `3` / `4` déborder par la gauche / la droite, `5` fixer par le feu, `6` se replier,
`7` me suivre, `8` nettoyer le bâtiment visé, `9` poser un pont provisoire, `0` rendre à l'état-major, `V` tir à vue seulement. L'endroit est celui du viseur, ou de la souris sur la carte.

## Modules Warender (`warender/`)

`wr_anim` (clips unifiés PES / MGS2 / Watch Dogs 2, graphe à trois couches) et `wr_ai` (scores d'utilité d'escouade) : modules C++20
autonomes, à copier dans le dépôt du moteur Warender. `wr_combat`, l'IA de combat, est branchée sur le cœur ; `wr_soldats` anime les personnages du rendu natif. Voir `warender/LISEZMOI.md`.

## Armes, visée et image

73 modèles faits sous Blender, visée en première et troisième personne avec six lunettes, effets d'écran : sources, touches et limites dans [`docs/ARMES_ET_VISEE.md`](docs/ARMES_ET_VISEE.md).

Corps à corps ajusté au corps d’en face, collisions entre hommes, flou des membres : [`docs/CORPS_A_CORPS.md`](docs/CORPS_A_CORPS.md).

Fabriquer, améliorer son arme, feu, fumée, bruit des tirs, position couchée : [`docs/ATELIER_ET_POSTURES.md`](docs/ATELIER_ET_POSTURES.md).

Véhicules : coffres, gestes, conduite, garage : [`docs/VEHICULES.md`](docs/VEHICULES.md).

## Assets 3D (Cities: Skylines → glTF)

`outils/crp2glb` convertit les paquets d'assets Cities: Skylines (`.crp`, format « Colossal Raw Package » décodé par
rétro-ingénierie : maillages Unity, textures DDS DXT1/DXT3/DXT5, repère main gauche → main droite) en `.glb`, et
`outils/importer_assets.sh <dossier .crp>` produit `assets/*.glb` + `assets/manifeste.json`. Ils
sont destinés à remplacer les volumes provisoires : bâtiments par rôle (clé `decor` des scénarios), arbres, véhicules des
convois.

Les assets du Workshop appartiennent à leurs auteurs : ni les `.crp` ni les `.glb` ne sont versionnés (voir
`assets/LISEZMOI.md`). **Le chargement des `.glb` n'est pas encore fait.**

## Le document de conception, module par module

| Document | Où | Ce qui est simulé |
|---|---|---|
| § 1 boucle Explorer → Décider → Agir → Constater | tout le cœur | les actions TPS modifient la grille de données (pont détruit → graphe routier, usine → production, hôpital → sanctions) |
| § 2 archétypes, 5 actes | `monde.cpp` (`tickActes`), `scenarios/*.json` | Voyageur / Agent / Commandant ; actes pilotés par l'état des factions |
| § 2 précautions éthiques | `societe.cpp`, `combat.cpp` | strates = **adultes uniquement** (`AGE_MIN_RECRUTEMENT`, `static_assert`) ; frappe d'une zone résidentielle non militarisée ou d'un hôpital → crime de guerre, sanctions, mandat d'arrêt, blocus financier ; régimes répressifs coûteux |
| § 3 double échelle, zoom continu | `natif/src/main.cpp` | TPS ⇄ carte sans chargement |
| § 3 compression temporelle | `monde.cpp` | 1:1 · ×10 · 1 s = 1 h ; **retour automatique au temps réel** sur événement critique |
| § 3 streaming 512 m / 2 km, origine flottante 1 000 m | `monde.cpp`, `rendu_monde.cpp` | tuiles actives calculées par le cœur ; positions exportées relatives à l'origine |
| § 4 low-poly PBR, splatting, instanciation | `natif/shaders/*.sc` | facettes plates, roche selon la pente, lignes de niveau, cartes de chaleur |
| § 5 pipeline SRTM / GEBCO | `territoire.cpp` (`g1_heightmap16`) | import d'un MNT 16 bits (API seulement, pas encore de panneau) |
| § 6 destruction pré-fracturée liée aux données | `combat.cpp` (`degatsStructure`) | intact → endommagé → gravats ; valeur foncière, ponts, usines |
| § 6 blessures localisées, inertie | `combat.cpp` | jambe → boiterie, bras → précision et rechargement ; accélération bornée |
| 4.1 territoire, terraformation | `territoire.cpp` | pinceaux monter / creuser / aplanir / lisser ; zonage verrouillé ; coût au m³ ; ressources détruites |
| 4.2 infrastructures, services | `infrastructures.cpp` | quartiers, rues, graphe routier, A*, couverture santé / ordre / emploi |
| 4.3 macro-économie | `economie.cpp` | budget par poste, impôt, exportations, planche à billets → inflation, banque centrale (Taylor), FMI, cours |
| 4.4 économie parallèle | `economie.cpp` | prix du marché noir (pénurie, sanctions, inflation), recettes des trafics |
| 4.5 / 4.10 société, décrets | `societe.cpp` | 3 classes × 4 orientations ; 7 décrets ; fuite des cerveaux ; insurrections ; travail forcé → embargo ONU |
| 4.6 / 4.8 diplomatie, IA à deux niveaux | `diplomatie.cpp` | niveau 1 déterministe ; niveau 2 : négociation par Utility AI et modèles de texte (le document d'architecture exclut tout modèle génératif au runtime ; voir plus bas) |
| 4.7 monde jouable, suspicion, brouillard | `combat.cpp`, `logistique.cpp` | jauge de suspicion de l'Agent ; brouillard d'information (unités, tours radio) |
| 4.11 logistique physicalisée | `logistique.cpp` | production → QG → **convois** → avant-postes ; convoi détruit = troupes à sec ; renforts |
| « Logiciel de montage » | `data/scripts/*.lua` (et `chronologie` JSON) | crises, renforts, chocs de prix, guerres, météo, changements de statut, machine à états narrative |

Scénarios fournis : **Berlin 1945** (Seconde Guerre mondiale, Europe — l'exemple de la note de cadrage) et
**Cuba 1958** (« de la guérilla à l'État »). Un scénario est un fichier JSON : relief, zones aplanies, factions,
relations, quartiers, structures, routes, escouades, joueur, chronologie.

## Couche stratégique

Mécaniques inspirées de *Conflict of Nations*, sans ses minuteries ni son modèle économique. Règles pures dans `warender/include/wr/strategic_sector.hpp`,
branchement dans `coeur/src/strategie.cpp`, réglages dans `coeur/data/reglages.json` (« strategie », tous **DÉCLARÉS**). Cadence : 0,5 Hz pour les
contacts, les patrouilles et la neutralité, 0,2 Hz pour le reste.

| Mécanique | Effet dans la simulation |
|---|---|
| Secteurs et moral local | la carte est partagée autour des points forts ; le moral fait la production et plafonne celui de la garnison, qui décroche plus tôt ; sous 0,35, des insurgés |
| Infrastructures | caserne (renforts), usine, aérodrome, base navale, dépôt, radar : ce sont des bâtiments de la carte. Dépôt détruit : stock perdu. Route ou pont coupé : secteur isolé, moral en baisse |
| Radar et brouillard | un écho est un « ? » avec son cercle d'erreur ; il faut le voir pour l'identifier. Les escouades reçoivent l'indice, pas la vérité ; la vue carte ne montre que les ennemis identifiés |
| Doctrines et escalade | masse, précision, défense ; artillerie, missile, CBRN. La tension monte, le moral mondial baisse, l'adversaire riposte. CBRN : alliances rompues, embargo, retombées |
| Coalitions | alliance (radar et sources de ravitaillement partagés, patrouilles de secours), droit de passage, embargo ; entrer chez un neutre déclenche une sommation, puis la rupture |

**Ponts et convois.** Un pont coupé est réparé par un camp qui en ravitaille une rive, sans ennemi à moins de 150 m, contre des biens (ou leur achat, sauf embargo) :
12 h de jeu pour 100 m, soit une quinzaine de secondes en vue stratégique, mais 12 heures réelles en vue tactique. Le bombarder fait reculer les travaux. Le Commandant peut
interdire une réparation (panneau « Théâtre », « Ponts »). Un convoi bloqué attend au bord et repart dès qu'une route se rouvre ; si sa destination est perdue, il livre ailleurs.

**Pont provisoire** (`coeur/src/genie.cpp`). Une escouade pose un pont flottant en **5 minutes de jeu** : touche `9` en visant un pont coupé (il se place dans son axe) ou la rivière
(franchissement le plus court, 130 m au plus). En vue tactique, ce sont 5 minutes réelles, sous le feu s'il le faut : il faut quatre hommes à moins de 30 m de la rive et non cloués par le tir ;
à deux, c'est deux fois plus long ; sans personne, le chantier s'arrête et peut être repris. Il porte les hommes et les camions, un obus suffit à le couper, il est démonté quand l'ancien pont rouvre.
Deux par camp, 30 biens chacun. L'IA en pose aussi, pour relier un secteur isolé ou débloquer un convoi. Durée, coût, longueur : `provisoire_*` dans `reglages.json`.

Dans le jeu : panneau « Théâtre » et vue carte (`M`). Frapper : choisir l'arme, puis cliquer sur la carte. Cartes de chaleur « Moral des secteurs » et « Ravitaillement des secteurs ».
Lua : `r88.treaty(a, b, "alliance"|"passage"|"embargo", actif)`, `r88.strike(faction, 0..2, x, z)`, `r88.tension()`, `r88.sector_morale(x, z)`.
Scénario `frontiere_1987.json` : uchronie, camps et lieux fictifs. Tests : `coeur/tests/test_strategie.cpp`, lancés par `coeur/construire.sh`.

**Limites** : ni véhicules de combat, ni avions (les usines produisent des munitions) ; seul le relief masque un radar ; seuls les ponts se réparent ;
l'IA n'évite pas les retombées, et répare un pont sans se demander à qui il servira.

**Divisions et itinéraires** (`warender/include/wr/strategic_divisions.hpp`, `coeur/src/divisions.cpp`). Une division est une vue
commandable de ce que le jeu simule déjà : l'infanterie est une escouade, le ravitaillement un convoi, le bombardement la batterie du
dépôt le mieux fourni. Sur la carte (`M`) : clic pour choisir, clic pour tracer, `Maj` + clic pour l'étape suivante (16 au plus),
`Alt` + clic pour continuer malgré le contact, clic droit pour annuler. Le tracé, les étapes et la durée restante sont affichés.

- Réseau : routes et ponts du jeu, plus les passages à travers champs entre carrefours voisins, sans eau ni bâtiment. Le chemin est le plus
  **rapide** ; les secteurs en ruine et une division mal ravitaillée le ralentissent. Un pays neutre sans droit de passage est refusé.
  Un pont provisoire porte tout sauf les chars (`HeavyBridge`).
- Le calcul n'a lieu qu'à l'ordre et quand le réseau change (pont coupé, rouvert ou posé). Sans passage, la division s'arrête, le dit, et repart seule.
- Au contact, elle se bat sur place et reprend après 10 s de calme. En temps accéléré la colonne avance à la vitesse annoncée, et le contact ramène au temps réel.
- Ravitaillement : celui du secteur tenu le plus proche, moins la distance. Un convoi détruit retire 40 % à ceux qui l'attendaient : moins de
  cartouches rendues au dépôt, moral plafonné, donc repli plus tôt. Un convoi peut être détourné par des étapes ou vers un autre dépôt.
- Bombardement : 1 500 m de portée (DÉCLARÉ, à l'échelle d'une carte de 2 km), et le joueur doit avoir repéré la cible (éclaireur, écho
  radar de moins de 30 s, ou bâtiment). À l'impact, stress immédiat des soldats proches et moral du secteur en baisse.

Vitesses à travers champs, chocs et seuils sont DÉCLARÉS. Pas encore faits : blindés, mécanisés, aviation, marine (types et règles de passage
présents, aucune unité en jeu). Pour le joueur, l'esquive des radars se fait à la main, par les étapes.
Contrôles : `g1_natif --itineraire x z` (répétable) et `g1_sim … --itineraires`.

**États-majors de l'IA** (`warender/include/wr/strategic_intent.hpp`, `coeur/src/etat_major.cpp`). Chaque camp choisit d'attaquer ou de se
défendre, puis trace les itinéraires qui vont avec. Une décision toutes les 30 s réelles, ou toutes les 6 h de jeu si le temps est compressé
(`etat_major_delai`, `etat_major_heures` ; `etat_major_delai` à 0 l'arrête).

- Posture : hommes contre ennemis **connus** (pistes radar et éclaireurs, jamais la vérité), ravitaillement, cartouches, moral, agressivité et
  prudence du camp, secteurs menacés. Une marge évite de changer d'avis pour un homme.
- Attaque : le secteur ennemi voisin le plus intéressant, à 1,5 contre 1 au moins, un tiers des hommes restant en arrière. Les escouades se
  rassemblent à 260 m, chacune de son côté, puis partent à l'assaut ensemble ; repli si la moitié tombe. Le tracé contourne de 200 m les ennemis connus.
- Défense : renfort au secteur où l'ennemi est vu, garde des frontières vides, retour au dépôt sans cartouches, et reprise de ce qui a été perdu.
- Jamais commandés : le joueur, les escouades à qui il a donné un ordre, les rondes, les patrouilles alliées, les sapeurs. Le camp du joueur
  suit son état-major tant qu'il n'est pas Commandant. Le joueur n'entend que son camp et ses alliés.
- Vue stratégique : elle suspendait tout combat. Désormais une division en marche au contact se bat par attrition, les points forts se prennent au
  temps de jeu, et les renforts forment de vraies escouades. Un allié ne « prend » plus le poste de son allié.

**Hiérarchie du monde** (`warender/include/wr/world_hierarchy.hpp`, `coeur/src/hierarchie.cpp`). Région > province > ville > QG > clan, sans échelle.
Branchement provisoire, en attendant la vraie carte : une province est un secteur, un clan une faction, une région les provinces d'un même clan au départ.

- QG pris ou rasé : son clan perd 0,15 de loyauté, le moral de sa province et des voisines baisse, ses soldats sur place prennent 0,25 de stress.
- Relais radio : dans la province d'un QG debout et à côté, le délai d'un ordre est réduit de 40 %.
- Loyauté : elle suit le moral des provinces et la stabilité de la faction. Sous 0,35, le clan bascule : plus d'offensive, garnisons qui
  décrochent plus tôt, insurrections depuis la province la plus à bout (si le scénario a une faction insurgée).

**Équipement du joueur** (`warender/include/wr/inventory_rig.hpp`, `quick_cross_menu.hpp`, `coeur/src/inventaire.cpp`). Durées, masses et effets DÉCLARÉS.

- Deux armes longues et une arme de poing, chacune avec ses cartouches et son usure. Sortir l'arme de poing prend 0,55 s, une arme longue 1,2 s.
- Poche : en marchant. Sacoche : ralentit. Sac à dos : accroupi et immobile, une blessure interrompt. Un objet interrompu n'est pas perdu.
- Bandage +25 PV, trousse 100 PV, ration contre la faim (au pire -15 % d'allure, jamais mortelle), caisse = deux chargeurs. Poids : -25 % au plus.
- Au dépôt ami, le sac se remplit selon le ravitaillement du secteur, donc selon les convois ; les caisses sont prises sur son stock.
- Croix : gauche/droite les armes, haut/bas soin, ration, grenade, radio (escouade suivante). Le jeu ne s'arrête pas.
- Pas encore : fabrication, accessoires d'arme. Le geste de soin et de repas est DÉCLARÉ (bras gauche par IK), pas tiré d'un clip.

**Équipement des soldats de l'IA** (`decide_kit` dans `inventory_rig.hpp`, `IaEscouade::equiper`). Seuils DÉCLARÉS, aucune décision tirée au sort.

- Deux pansements chacun : au calme sous 65 % de santé ou avec un membre touché ; au combat sous 50 %, à couvert seulement. Un ennemi vu, un coup reçu ou une grenade à fuir interrompt le geste, sans perdre le pansement.
- Arme de poing (champ `"poing"` d'une faction) pour les chefs, les mitrailleurs et les tireurs de roquettes : sortie si l'arme longue est vide, ou à moins de 15 m quand recharger prendrait plus de temps.
- À sec : le soldat prend les cartouches ou l'arme d'un mort à moins de 25 m, sinon il va à l'avant-poste, où pansements et cartouches sont refaits sur le stock.
- Limites : ni faim ni poids ; loin du joueur (simulation en gros), aucun de ces gestes.

## Document d'architecture r88 — mise en œuvre

| Exigence du document | Où | État |
|---|---|---|
| Cœur C++20 headless, sans dépendance GPU | `coeur/` | fait : `g1_sim`, et `g1_natif --headless` (AppState) |
| Déterminisme pur, graine globale, aléa isolé | `maths.hpp`, `rng.hpp`, Lua à graines figées | fait : **empreinte identique avec GCC et Clang**, Lua compris (`coeur/tests/determinisme.sh`) |
| Configuration intégrale par JSON | `coeur/data/*.json` | fait (physique, SimLOD, chunks, armes, factions…) |
| **Zero AI Content** (pas de modèle génératif au runtime) | `diplomatie.cpp` | fait : Utility AI + modèles de texte ; IA d'escouade `wr_combat` (`"ia": "wr"` ; `"simple"` : l'ancienne FSM) ; bruit à graine. **Le connecteur LLM de la version précédente a été retiré** |
| Chantier 1 : streaming par chunks de 64 m | `monde.cpp`, `reglages.json` | fait (rayon d'action réglable) ; rendu par chunks de 32 × 32 cellules |
| Chantier 2 : SimLOD | `combat.cpp` (`tickMacro`) | fait : hors de la bulle TPS (350 m), simulation 2D vectorielle et attrition, réinstanciation 3D en entrant dans la bulle |
| Chantier 3 : FSM narrative scriptée en Lua (sol2) | `script.cpp`, `data/scripts/*.lua` | fait : module `r88` (`spawn_squad`, `set_weather`, `set_state`…), hooks `on_scenario_init` / `on_hour` / `on_event` ; erreurs Lua rattrapées |
| Chantier 4 : physique / navigation | `physique.hpp` | `IPhysicsWorld` + adaptateurs **Jolt** (défaut : véhicules, débris, rayons ; 391 / 400 rayons identiques à r88 à 5 cm près), **r88** (référence des tests, rayons seuls), **Havok** (squelette non compilé : SDK propriétaire absent). Navigation : graphe de zones + A* ; **Recast/Detour pas encore intégré** |
| Rendu bgfx, shaderc | `natif/` | fait (OpenGL vérifié ; Vulkan / D3D / Metal compilés selon la plate-forme) |
| Contour d'escouade à travers les murs (stencil + extrusion) | `vs_perso_contour.sc` | fait : escouade en bleu, ennemis repérés (brouillard d'information) en rouge |
| Vision thermique FLIR (Ironbow, bruit capteur, vignettage) | `fs_thermal.sc` | fait : signatures thermiques simulées par le cœur (tir, cadavres qui refroidissent, incendies, moteurs) |
| Briques Lean : SceneGraph à poignées générationnelles, frustum culling Gribb-Hartmann, AppState, Lua | `natif/src/scene`, `render`, `sim` | fait |
| Terrain : heightfield, pinceau smoothstep, splatmap RGBA8 4 couches, chunks à mise à jour dynamique | `territoire.cpp`, `fs_terrain.sc` | fait (couches procédurales, pas encore de textures d'artiste) |
| Animation squelettique maison (mélange d'allures, IK à deux os, visée, gestes, morts) | `warender/src/wr_soldats.cpp`, `rendu_persos.cpp`, `vs_perso.sc` | fait : soldats et civils de Warender Studio, clips Watch Dogs 2, maniement des armes de Ghost Recon Advanced Warfighter 2 (recharger, sortir, ranger), peau par instances, 3 niveaux de détail ; sans les fichiers locaux, un mannequin articulé (`outils/creer_soldats.sh`) |
| Hot-reload des shaders, modèles Blender (.glb) | — | pas encore |

**Écarts assumés** : le document de conception vise Unity/C#/Havok ; ici, conformément à la demande, tout est en
C++ sur l'architecture r88. L'adaptateur physique par défaut reste celui du cœur, parce que c'est lui qui garantit
l'empreinte identique d'une machine à l'autre. Recast/Detour n'est pas encore intégré : le graphe routier et A* restent
derrière `Monde::chemin`.
Les valeurs de jeu absentes du document sont marquées **DÉCLARÉ** et justifiées dans `coeur/data/reglages.json`.
Les bâtiments sont des volumes provisoires. Habits et visages viennent de Warender Studio, casques, équipement et armes sont construits par le code : silhouettes
simplifiées, teintes DÉCLARÉES (`assets/soldats.json`). `--vitrine` montre tous les personnages devant le joueur.
Il reste à faire côté rendu : végétation (l'ancien prototype en avait), modèles de bâtiments importés, import d'un MNT et
choix de l'outil de terrassement depuis l'interface.

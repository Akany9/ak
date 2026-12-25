# wr_anim et wr_ai

Deux modules C++20 pour Warender (TYRANNY), sans dépendance au reste de ce dépôt hormis `nlohmann/json`. L'arborescence suit celle de `fl/warender` : `include/wr`, `src`, `tests`, `tools`.

- **`wr_anim`** : schéma de clip commun à PES 2019, MGS2 et Watch Dogs 2, et graphe à trois couches.
- **`wr_ai`** : scores Couvrir, Flanquer, Supprimer, Avancer, et répartition des rôles d'une escouade.
- **`wr_combat`** : IA de combat, du duel au bataillon, et civils. Elle remplace les quatre scores de `wr_ai`, gardés pour comparaison ; ne pas brancher les deux.

Aucune donnée de jeu n'est versionnée ici.

```sh
cmake -G Ninja -S warender -B build_wr && ninja -C build_wr && (cd build_wr && ctest)
build_wr/wr_anim_unifier donnees/gameplay/clips_jeu.json clips_unifies.json --appuis appuis_pivotinfo
```

`--tout` garde les 7 253 clips ; par défaut, seule la locomotion est gardée (lignes 2179 à 2542 d'Animetable et les cinq boucles). `--ajouter f.json` fusionne des clips MGS2 ou WD2 déjà au schéma.

## Schéma d'un clip (`wr_anim.clips/1`)

```json
{ "nom": "wd2_vault_bas", "famille": "vault", "source": "WD2", "couche": "contextuelle",
  "masque": ["jambes", "bassin", "torse", "bras_g", "bras_d", "tete"],
  "images": 45, "fps": 30, "boucle": false, "miroir": false, "allure_entree": 3, "allure_sortie": 3,
  "root_motion":   { "dx": 0, "dz": 2.4, "lacet": 0, "vitesse": 3.7 },
  "cancel_window": { "ouverture": 30, "fermeture": 44, "origine": "DECLARE" },
  "sortie":        { "image": 36, "origine": "DECLARE" },
  "foot_lock":     { "origine": "MESURE", "fenetres": [[0, 6, 1], [38, 44, 0]] } }
```

| Champ | Sens | Pour PES |
|---|---|---|
| `source` | `PES`, `MGS2`, `WD2` | `PES` |
| `couche` | `locomotion`, `tactique`, `contextuelle` ; la plus haute passe d'abord | `locomotion` |
| `masque` | tout le corps, ou haut seul (jamais le bas seul) | tout le corps |
| `cancel_window` | images où une autre action peut couper le clip ; absente : jamais avant `sortie` | première image de `cancel`, sinon `blend_start`, jusqu'à la fin |
| `sortie` | image où le clip rend la main à Animetable | `blend_start` |
| `foot_lock` | `[début, fin, pied]`, bornes incluses, 0 gauche, 1 droit | PivotInfo et PivothitInfo ; pieds échangés en miroir |
| `origine` | `EXTRAIT`, `MESURE`, `DECLARE`, `ABSENT` | `EXTRAIT` |

`table` donne les lignes d'Animetable (18 noms de clips ou `null`), `boucles` les clips des allures 0 à 4. Un fichier invalide est refusé en entier.

## Règles du graphe

1. Une boucle ou un clip de locomotion est coupé à n'importe quelle image par une action.
2. Une action n'est coupée que dans sa fenêtre, quelle que soit la couche de la suivante. Un geste du haut hors fenêtre protège aussi le corps.
3. Demandes du même pas (`arbitrer`) : contextuelle, puis tactique. L'ordre d'appel ne compte pas.
4. Un clip « haut seul » se superpose aux jambes sans toucher à leur image.
5. À l'image de sortie, l'action rend la main à la cellule (allure, angle) : départ, arrêt, virage ou boucle. Fondu borné entre 0,12 et 0,18 s.
6. Les postures tenues (visée, couverture) sont des boucles : le jeu les termine par `relacherHaut` / `relacherCorps`.

7. La règle de fondu est choisie dans `fondus` (`wr_declares.json`) d'après la couche ou la famille du clip quitté et du clip joué. Elle fixe la courbe, la durée si besoin, et la reprise sur le pied posé : après un franchissement fini sur le pied droit, la course repart à son appui droit. Sans appui connu, la boucle repart à l'image 0.
8. Entre deux allures, les deux boucles voisines se mélangent à la même phase. Hors de la plage des allures, la cadence s'ajuste (0,7 à 1,25).
9. `periode` : images d'un tour de boucle. Les boucles PES répètent leur première image à la fin (écart MESURÉ : 0 mm), leur période est donc `images − 1`.

## Du graphe à la pose (`Animateur`)

```cpp
graphe.tick(dt, commande);
buste.tick(dt, {vitesse, lacetVitesse, acceleration, graphe.poidsBoucles(), graphe.poidsHaut()}, reglagesBuste);
animateur.pas(dt, graphe, {x, z, cap}, &buste, reglagesPied);
animateur.pose();   // 20 rotations locales et bassin, ordre d'anim_clips.bin
```

- **Mélange** des rotations locales. Le ventre du calque haut garde son orientation dans le repère du personnage : la visée ne suit pas les hanches du coureur.
- **Fondu interrompu** : l'écart avec la dernière pose est mémorisé puis résorbé.
- **Verrou de pied** : règle de `Match::verrouillerAppuis` (gameplay_cpp), plus trois changements : le bassin baisse de 6 cm au plus quand la jambe est trop courte, le verrou cède en 0,1 s dans un virage rapide au lieu de céder d'un coup, et le pli du genou suit la jambe. Avec la formule d'origine, un pied ramené loin devant une jambe presque tendue pouvait plier le genou à l'envers.

Le jeu fournit la position et le cap. Le motion warping et le relief du sol ne sont pas traités : le verrou agit à l'horizontale, à la hauteur du clip.

Mesures sur les vraies données (`wr_anim_essai`, 60 images par seconde) :

| Essai | Sans | Avec |
|---|---|---|
| Glissement d'un pied posé, ligne droite, 1,1 à 6,9 m/s, pire cas | 110 mm | 0 mm |
| Départs, virages et arrêts tirés au hasard, médiane | 42 mm | 0 mm |
| Idem, 95 % des appuis sous | 214 mm | 111 mm |
| Idem, pire cas | 388 mm | 312 mm |
| Saut en une image, fondu interrompu, pire cas | 616 mm | 50 mm |

**Limite** : dans les virages rapides le verrou cède exprès, et le pied libéré rattrape le clip en quelques images, jusqu'à 18 m/s par rapport au bassin contre 10 sans verrou. À regarder en jeu.

Les rotations d'`anim_clips.bin` redonnent les positions d'`os_clips.bin` à 0,6 mm près en moyenne ; 3 clips de football sur 7 260 ne correspondent pas (plus de 5 mm), aucun n'est employé ici.

## Buste procédural (`Buste`)

Penche le buste vers l'intérieur du virage et dans les accélérations, par ressort sans dépassement. À doser avec `poidsBoucles()` et `poidsHaut()` :

- **MESURÉ sur PES** : à 90°, les clips de virage penchent déjà de 11 à 28°, contre 5° au plus dans les boucles de course. L'effet ne s'ajoute donc qu'aux boucles.
- **MESURÉ sur MGS2** : les poses tenues ne sont pas figées (la main droite bouge de 27 mm en visée et de 14 mm au mur). `souffle` reste à 0 pour ces clips ; il sert aux poses vraiment fixes.
- Une arme tenue supprime le tangage, pour que la visée ne pique pas. Le roulis reste.

L'angle (35 % de l'équilibre, 10° au plus) et le temps de réponse (0,12 s) sont DÉCLARÉS, pas encore réglés en jeu.

## Appuis automatiques

`detecterAppuis` sert aux sources sans PivotInfo : cheville à moins de 0,10 m du point le plus bas du clip et sous 1,8 m/s, pendant 3 images au moins. Comparaison aux 2 886 fenêtres de PES, avec les critères de `comparer_appuis.cpp` :

| Clips | Images détectées | Bon pied seul | Pied opposé seul | Fenêtres trouvées |
|---|---|---|---|---|
| moitié de réglage | 85,9 % | 74,7 % | 1,7 % | 1 366 / 1 461 |
| autre moitié | 86,7 % | 74,4 % | 1,2 % | 1 336 / 1 425 |
| tous | 86,3 % | 74,6 % | 1,4 % | 2 702 / 2 886 |

Un appui détecté hors fenêtre n'est pas compté. Ces seuils n'ont été mesurés que sur PES : trop larges pour les mouvements lents de MGS2, qui ont leur propre seuil de vitesse (ci-dessous).

## Extraction des clips MGS2 et WD2

```sh
build_wr/wr_mgs2_clips MGS2.mdf warender/data/wr_mgs2_choix.json mgs2_clips.json mgs2_poses.bin --declares warender/data/wr_declares.json --squelette squelette.glb mgs2_anim.bin
build_wr/wr_anim_unifier donnees/gameplay/clips_jeu.json clips_unifies.json --ajouter mgs2_clips.json
```

`mgs2_clips.json` est au schéma, avec en plus `provenance` et `root` (x, z, lacet par image, comme `clips_jeu.json`). `mgs2_poses.bin` a la disposition d'`os_clips.bin` (« PGOS » v2, 15 points, mm, bassin sur place). Ces fichiers contiennent des données de jeu : **ne pas les versionner**.

| Clip | Mouvement de `raiden.mar` | Images | Déplacement | Glissement d'un pied posé | But d'IK manqué |
|---|---|---|---|---|---|
| `mgs2_visee_debout` (haut seul) | 2 | 45, boucle | 0 | 0 mm | main gauche 5 mm |
| `mgs2_mur_attente` | 55 | 50, boucle | 0 | 1 mm | pieds 6 mm |
| `mgs2_mur_glisse_g` | 57 | 24, boucle | +0,576 m en x | 29 mm | pieds 3 mm |
| `mgs2_mur_glisse_d` | 58 | 24, boucle | −0,576 m en x | 18 mm | pieds 11 mm |

Aussi extraits, pour l'angle d'un mur : se pencher, tenir, rentrer (61, 62, 65 à gauche ; 63, 64, 66 à droite) ; sortir en se retournant et revenir (97, 98 à gauche ; 95, 96 à droite).

- **EXTRAIT** : squelette de 21 os (`.kmy`), clés de rotation et de racine (`.mar`). Les 716 mouvements de Raiden et Snake se lisent : durées des 15 036 pistes exactes, quaternions unitaires.
- **MESURÉ** : unité de la racine (128 mm, par la hauteur des pieds), appuis, longueurs du squelette cible (`os_clips.bin`).
- **DÉDUIT** : 60 images par seconde dans la source ; une image sur deux est gardée. À 30, la course ne ferait que 90 pas par minute.
- **DÉCLARÉ** : le rôle de chaque mouvement (ils n'ont pas de nom), les boucles des glissements (non marquées dans le fichier ; raccord à 5 et 7 mm), le seuil d'appui de 0,6 m/s. Celui du football, 1,8 m/s, prenait un pied qui glisse pour un pied posé.

Recalage : directions de la source, longueurs de la cible, chevilles placées par IK deux os, main gauche gardée à sa place sur l'arme. Avec `--squelette`, `mgs2_anim.bin` donne aussi les rotations des 20 os (« PGAN » v2, comme `anim_clips.bin`) : orientation et torsion prises sur MGS2, et les positions en sont recalculées. Doigts et orientation fine des mains : à vérifier sur le maillage.

**Watch Dogs 2 : catalogue et mouvements.**

```sh
build_wr/wr_wd2_extrait --catalogue noms.txt wd2_catalogue.json san_francisco_preload.fat san_francisco_preload.dat
build_wr/wr_wd2_clips warender/data/wr_wd2_choix.json noms.txt squelette.glb wd2_clips.json wd2_poses.bin wd2_anim.bin san_francisco_preload.fat san_francisco_preload.dat --declares warender/data/wr_declares.json
```

`noms.txt` est la liste des chemins `.mab` relevés dans les archives. Le catalogue donne 24 franchissements : allure d'entrée et de sortie, longueur de 100 ou 200 cm, descente de 300 cm, figure, durée (1,9 à 4,4 s), et `clip`, le nom sous lequel `wr_wd2_clips` écrit le mouvement. `choisirFranchissement` retient le geste adapté ; avec `jouables`, seulement parmi les clips présents dans la banque.

`wr_wd2_clips` convertit les franchissements et 16 clips choisis (marche, trot, course, recharges, grenades, abri, blessure, morts, radio, escalades). Chaque clip porte `root`, ses appuis, sa provenance et, pour un franchissement, `obstacle` : où il se trouve par rapport au départ. Rien de ce qu'il écrit n'est à versionner.

- **EXTRAIT** : 12 871 `.mab` sur 12 871 se lisent (clés, rotations, translations, racine) ; les os portent le CRC32 de leur nom ; le squelette vient d'un modèle `.xbg`. Durée, présence et sens des noms.
- **MESURÉ** : appuis, d'après l'orteil de la source ; glissement de la cheville pendant un appui : 1 à 167 mm avant le verrou des pieds, le plus fort sur les plongeons et les sprints ; but d'IK manqué de 8 mm au plus.
- **DÉDUIT** : « 100cm-long » pris comme longueur de l'obstacle ; sans allure de sortie dans le nom, celle d'entrée ; l'obstacle à l'origine du clip.
- **DÉCLARÉ** : sprint = allure 4, jog = 3 ; descente à partir de 1,5 m ; seuil d'appui de 0,8 m/s ; famille, couche et masque des 16 clips.
- **ABSENT** : fenêtre d'annulation. Les deux dernières sections des `.mab` (marqueurs) ne sont pas interprétées, les clips additifs (`_add`) pas convertis, les doigts pas repris.

`wr_wd2_extrait` lit aussi les index `.fat` v11, retrouve un fichier par son chemin et décompresse LZ4LW : aucun refus sur les 44 006 fichiers compressés de `san_francisco_preload` et `common`.

**Ghost Recon Advanced Warfighter 2 : maniement des armes.**

```sh
build_wr/wr_graw_clips graw.bin quick.bundle
```

23 gestes debout, pour six familles d'armes : recharger chargeur vide, recharger chargeur entamé, sortir, ranger. La liste, les instants et la correspondance avec nos armes sont dans `include/wr/weapon_handling.hpp`. `graw.bin` ne contient pas le squelette de GRAW, seulement les écarts à la garde et la main gauche dans le repère de l'arme ; `g1_cuire_soldats --graw` les applique à la garde du jeu. Rien de tout cela n'est à versionner.

| Famille | Gestes GRAW 2 | Nos armes |
|---|---|---|
| fusil, chargeur droit | `rx4` | M16A2 |
| fusil, chargeur basculé | `m14` | AK-74, M1 et tout autre fusil |
| pistolet-mitrailleur | `mp5` | MP 40, Thompson, PPSh-41 |
| mitrailleuse | `saw` | M60, PKM, MG 42, DP-28 |
| lance-roquettes | `rpg7` | RPG-7, Panzerfaust, Bazooka |
| arme de poing | `beretta` | tous les pistolets |

- **EXTRAIT** : archive `.bundle` (16 octets, taille de l'index à +8, puis dossiers et fichiers avec leur position absolue) ; animations `.diesel` (blocs type, référence, taille ; nœuds avec matrice de repos ; clés datées) ; instants où la main prend le chargeur, où il entre, où la culasse claque (`ghost_machine_*.xml`).
- **MESURÉ** : repère de GRAW (droite +x, avant +y, haut +z, en cm) ; bras droit : aucun manque sur les recharges, jusqu'à 16 cm quand il va au dos ou à l'étui.
- **DÉDUIT** : au-delà de 7 cm de la poignée, la main droite tient l'arme ailleurs ; l'arme suit alors sa propre trajectoire. La main gauche suit l'arme à moins de 22 cm, le corps à plus de 38 cm.
- **DÉCLARÉ** : la correspondance des armes. Les fusils à verrou n'ont pas d'équivalent : geste du M14. Le clip est étiré à la durée de recharge du jeu, qui n'a pas changé ; dégainer s'affiche en 0,55 s.
- **ABSENT** : le chargeur n'est pas dessiné dans la main ni retiré de l'arme ; variantes accroupies et couchées ; recul et petits gestes d'attente.

## IA de combat (`wr_combat`)

| Niveau | Décide | Rythme |
|---|---|---|
| Bataillon (`Bataillon`, ou le joueur par `ordonner`) | un ordre par escouade : fixer, déborder, progresser, réserve, repli | 0,5 Hz |
| Escouade (`Escouade`) | binômes appui / manœuvre, bonds alternés, côté du débordement le plus abrité | 2,5 Hz |
| Soldat (`Soldat`) | abri, tir, déplacement, recharge, décrochage | 10, 5 ou 2 Hz selon la distance à la caméra |

```cpp
Combat combat(terrain, reglages, graine);          // terrain : vue(), abris(), chemin() fournis par Jolt et la navigation
int esc = combat.escouade(camp, places, regard);   // un seul homme : duel
combat.ordonner(esc, {TypeOrdre::DeborderGauche, Posture::Agressive, cible}, positionCommandant);
combat.pas(dt);                                    // puis lire combat.S[i].intention et versGraphe(combat.S[i])
combat.tirEntendu(i); combat.balleProche(i, distance, origine); combat.blesse(i, degats, origine);
```

Le jeu écrit `pos`, `regard`, `vitesse`, `sante`, `munitions`, `accroupi` et `mur` (s depuis lesquelles le décor coupe la ligne de son canon : il ne tire plus et change de place), et exécute l'intention. `joueur = true` : l'agent est perçu et prévenu, jamais commandé.

1. **Croyance.** Un soldat n'agit que sur ce qu'il a vu, entendu ou appris. Un ennemi perdu de vue garde sa dernière position, avec un rayon d'incertitude qui grandit. Test : déplacer l'ennemi caché ne change aucune décision, au bit près.
2. **Transmission.** Cri à 30 m, radio en 0,3 à 0,8 s. Un guetteur tué avant la fin du message n'alerte personne. Le bataillon ne connaît que les comptes rendus des chefs.
3. **Stress et moral.** Les balles proches clouent au sol, même à pleine santé. Deux seuils, relevés dans GRAW 2 : cloué au-dessus de 35/60, relevé sous 30/60. Pertes vues, chef tué, isolement et tenaille usent le moral, jusqu'au décrochage. Une escouade éprouvée cesse de suivre un ordre d'attaque : elle tient, puis se replie.
4. **Géométrie.** Un abri est retenu si des lancers de rayon montrent qu'il protège, et de préférence qu'il permet de tirer. Entre trois itinéraires, le moins exposé l'emporte sur le plus court. Un allié dans la ligne de feu retient le tir.
5. **Exécution.** Pas de tir en courant ni avant que les épaules soient tournées vers la cible. La dispersion monte avec la vitesse et le stress. `versGraphe` donne vitesse et angle à la couche PES ; `viser`, `accroupi` et `geste` disent quel clip de la couche tactique demander.
6. **Civils (`Foule`).** Marche, place occupée (banc, mur, téléphone, discussion), doute, fuite. Délai de réaction de 0,2 à 0,45 s. Règles écrites ici, rien n'est importé de Watch Dogs 2.

### Rondes, corps découverts, pièces

```cpp
int r = combat.patrouille({a, b}, {{{0, 0, 0}, {}}, {{0, 0, 20}, {}, 2, 3}}, TypeRonde::Boucle);   // position, cap (nul : sens d'arrivée), attente, nombre de regards
combat.relever(r, {c, d}, reposDesAnciens);
int p = combat.piece(contour, {{porte, versLInterieur, largeur}});
combat.nettoyer(esc, {p}, positionCommandant);     // puis lire combat.pieces[p].etat
combat.blesse(i, degats, origine, true);           // mort silencieuse ; S[i].cache = true si le corps est dissimulé
```

- **Ronde.** Boucle, aller-retour ou aller simple, au pas, le second en file. À chaque arrêt : face au cap, puis 45° à gauche et à droite si `regards` le demande. Après une alerte, la ronde reprend.
- **Relève.** Elle attend la garde au départ de la ronde. Les deux se font face 2 s, puis échangent. Si personne ne vient (une fois et demie la durée d'un tour), elle remonte la ronde à l'envers. `Ronde::absent` signale qu'elle n'a trouvé personne.
- **Corps.** Une mort silencieuse et hors de vue n'est connue de personne. Celui qui voit le corps prévient (cri et radio) et va l'examiner. Le plus proche le couvre, les autres s'arrêtent tournés vers l'extérieur. Ils fouillent ensuite 40 s, sans jamais reprendre un endroit déjà vu, et restent sur le qui-vive 120 s. En plein combat, un mort n'arrête personne.
- **Pièce.** Placement de part et d'autre de la porte, entrée à 0,5 s d'écart, en croix, coins proches puis longs murs. Un seul homme va voir les recoins cachés, les autres le couvrent. `Claire` : chaque point au sol a été vu et tenu. Un point lâché du regard, voisin d'un point inconnu, est à revoir. `Incomplete` : temps écoulé, il reste des points jamais vus.

### Explosifs, camps neutres, sommeil

- **Explosif.** `explosif(ou, rayon, delai)` : seuls ceux qui voient l'engin, et ceux qu'ils préviennent à la voix, réagissent. Ils gagnent un abri s'il est atteignable à temps, sinon courent hors du rayon.
- **Lancer.** `S[i].grenades` écrit par le jeu, `intention.grenade` en retour : sur un ennemi confirmé, perdu de vue depuis 1,5 à 10 s, à 13 à 30 m, sans allié à moins de 13 m, si la cloche passe. Une grenade par escouade toutes les 20 s.
- **Camps.** `hostiles` (matrice écrite par le jeu) : un camp neutre est ignoré, une trêve arrête le feu. Vide : tout autre camp est ennemi.
- **Sommeil.** `actif = false` : loin de la caméra, l'homme ne perçoit rien et n'est pas perçu. À décider par escouade entière.
- **Petites escouades.** À deux ou trois, un homme appuie pendant que l'autre bouge.

### Dans le jeu (`coeur`)

`coeur/src/ia_escouade.cpp` branche `wr_combat` sur le `Monde`, avec la physique r88 ou Jolt. Choix dans `coeur/data/reglages.json` : `"ia": "wr"` (défaut) ou `"simple"` (l'ancienne IA, empreinte inchangée) ; `"combat"` remplace des valeurs de `wr_declares.json`.

- L'objectif stratégique de chaque escouade devient un ordre, redonné quand une attaque brisée s'est reprise.
- L'agent sous couverture n'est l'ennemi de personne tant qu'il n'est pas démasqué.
- Navigation à pied (`navigation.cpp`) : grille de 2 m, puis réseau routier au-delà de 200 m. Un pont détruit est contourné.
- Sans cartouches, ou grièvement blessé et hors du combat, l'homme rejoint un avant-poste ami.
- Ronde : `"ronde": [[x, z], …]` dans une escouade du scénario (deux premiers hommes). Exemple autour du quartier général de Berlin.
- **Ordres du joueur** (`g1_ordre`, `g1_escouades`) : tenir, avancer, déborder par la gauche ou la droite, fixer par le feu, se replier, me suivre, rendre à l'état-major. Ils passent avant l'objectif stratégique et sont repris 15 s après une attaque brisée.
  - Le Commandant joint toutes ses escouades : de vive voix à moins de 15 m, sinon par radio (0,3 à 0,8 s). L'Agent ne commande que celles à moins de 30 m, le Voyageur aucune. Règles DÉCLARÉES.
  - Si le chef tombe avant d'entendre l'ordre, l'escouade ne répond pas. Un ordre rompu (pertes, moral) est annoncé.
  - Désigner un point pour déborder ou fixer signale un ennemi à cet endroit.
  - En sommeil, l'ordre est exécuté aussi. En vue stratégique, il part au retour en vue tactique : le combat y est figé.
- **Stratégie** (`strategic_sector.hpp`, `coeur/src/strategie.cpp`) : le moral du secteur plafonne celui de la garnison ; un écho radar arrive à l'escouade comme un indice flou (`signaler` avec un rayon), jamais comme un ennemi vu. Voir le README, « Couche stratégique ».
- **Grenades** : `delai` dans `armes.json`, `grenade` et `grenades` par faction dans le scénario. Elles rebondissent, s'arrêtent et éclatent au bout du délai ; un mur arrête les éclats. L'IA les fuit dès qu'elles touchent le sol. À Berlin, elle n'en lance pas : on s'y bat à plus de 45 m, de part et d'autre du fleuve. En combat rapproché, 3 lancers en 6 parties de 2 min.
- Même empreinte avec GCC et avec Clang (11 parties comparées, dont 3 avec des ordres, avec la physique r88).

Berlin, 10 minutes, 57 hommes tous détaillés, moyenne de 6 parties :

| IA | Morts Armée rouge | Morts Wehrmacht | Temps par tick, moyenne / pire |
|---|---|---|---|
| `wr` | 11,3 sur 28 | 10,0 sur 29 | 0,16 / 8,8 ms |
| `simple` | 1,7 sur 28 | 13,8 sur 29 | 0,19 / 4,2 ms |

**Bâtiments ouverts** (`coeur/src/interieurs.cpp`). `interieurs` par quartier (part des bâtiments, 0 à 1) ou `interieur` par structure, dans le scénario : 1 à 9 salles au rez-de-chaussée, une ou deux portes sur la rue, des fenêtres, un étage plein au-dessus. Restent pleins ceux de plus de 40 m ou de moins de 7 m de côté, ceux de moins de 4 m de haut, sur un sol inégal, ou sans façade dégagée. À Berlin, 111 sur 709 s'ouvrent. Toutes les dimensions sont DÉCLARÉES. Les unités entrent, se postent aux fenêtres, et meurent si le bâtiment s'effondre. L'ordre `Nettoyer` (touche `8`) les fait passer salle par salle ; une escouade de l'IA le décide seule quand un ennemi confirmé s'y est caché à moins de 35 m. Au banc : 5 bâtiments sur 6 vidés de deux défenseurs, 9 pertes sur 36 hommes.

**Relève, bataillons, civils.** Dans le scénario : `releve` (s) à côté de `ronde`, `bataillon` (même nom = même chef, objectif de la première escouade), `civils` par quartier. Une escouade prise en main par le joueur quitte son bataillon et le rejoint quand il la rend. Les civils vont d'une façade à l'autre et fuient les tirs ; l'IA retient son tir si l'un d'eux est dans la ligne. Chaque civil tué coûte 2 points de moral et 3 de relation au camp responsable (DÉCLARÉ). `quartier_1945.json` réunit le tout : deux bataillons, 67 hommes, 40 civils. Au banc, en 8 min : 22 et 29 morts, 7 types d'ordre utilisés, 6 civils tués. Pire tick mesuré ici : 4,8 ms (machine de calcul partagée, pas la vôtre).

### Ce qui vient des jeux

Les fichiers ont été lus, les règles réécrites : aucun script n'est copié.

| Source lue | Repris | Écarté |
|---|---|---|
| Crysis, 511 scripts Lua et XML de `Scripts/AI` | examen du corps (approche à 2 m, coups d'œil, 1 à 2 s accroupi), un seul y va, fouille à 25 m avec 1 à 3 s d'observation, champ de vision 80° et 160° | l'agent reçoit la cachette la plus proche du **vrai** tueur (`HBaseIdle`) : contraire à la règle 1 |
| GRAW 2, graphes XML et noms et constantes des `.dxe` compilés | trois types de ronde, seuils de stress à hystérésis | le reste du code compilé n'a pas été reconstitué |
| MGS2, 593 parcours de garde de 65 zones (`.hzx`) | un point = position, cap, attente, point regardé ; arrêt de 2 s ; 38 % des points sont un simple changement de cap sur place, le plus souvent de 45° | la logique des gardes est dans l'exécutable : non lue |
| Watch Dogs 2, arbres de comportement de `san_francisco_preload` (125 000 nœuds, 240 types ; une partie des noms de paramètres retrouvée) | fuite devant une grenade et attente de 2 s après l'éclatement ; trot vers un bruit au-delà de 8 m, marche ensuite | tickets de tir (nombre de tireurs limité pour ménager le joueur) ; arrestation, piratage, véhicules. Valeurs de « personnalité » : voir plus bas |
| Watch Dogs 2, `CPatrolDescription` (événements de `patch2`) : 22 rondes, dont 17 en zone de combat | rien pour l'instant. MESURÉ sur les 17 : 3 à 12 points, étape médiane de 8,3 m (2,3 à 35,8), 33 à 119 m de long. Deux types : l'un se referme souvent sur un côté court, l'autre non ; boucle et aller-retour, sans doute (DÉDUIT) | tracés non copiés. Deux champs par point (0 ou 3, et 0,5 à 1) dont le sens n'est pas établi |

Personnalité des ennemis de Watch Dogs 2 : les arbres demandent 23 réglages par leur nom (`EmergencyShootingDistance`, `preShootingAimingTimeFact`, délais des cris, des recherches et des enquêtes), mais leurs valeurs sont absentes des sept archives reçues (`common`, `patch`, `patch2`, `san_francisco`, `san_francisco_common`, `san_francisco_hires`, `san_francisco_preload` : 417 413 fichiers lus, aucun refusé). Nos valeurs restent DÉCLARÉES.

L'unité d'attente de MGS2 (1/60 s) est DÉDUITE. La relève et le nettoyage de pièce n'existent dans aucun des scripts lus : ils sont écrits ici. Watch Dogs 2 confirme trois choix déjà faits : aller à la dernière position connue et non à la vraie, tenir un abri qui permet de tirer, faire feu sur place quand l'ennemi est trop près pour courir à couvert.

### Mesures

Banc (`wr_combat_essai <wr_declares.json> duel|escouade|bataillon|piece`), ville tirée au hasard et symétrique :

| | Duel | 8 contre 8 | 512 contre 512 |
|---|---|---|---|
| Parties | 2 000 | 300 | 2, arrêtées à 200 s |
| Victoires camp A / camp B / aucune | 1 023 / 946 / 31 | 126 / 107 / 67 | aucune ; pertes 354 / 391 |
| Durée moyenne | 15 s | 98 s | 200 s |
| Tirs au but | 20 % | 10 % | 16 % |
| Balles sur un allié | 0 | 16 sur 99 690 | 28 sur 18 256 |
| Temps de l'IA par image, moyenne / 99 % / pire | moins de 0,01 ms | 0,003 / 0,015 / 2,5 ms | 0,34 / 1,04 / 2,2 ms |

Temps relevés sur la machine de compilation, plusieurs bancs en parallèle, lancers de rayon du banc compris. Le banc fait tirer les hommes dans l'ordre de la liste : le premier gagne 51 % des duels, quel que soit son camp (14 000 duels en inversant l'ordre). En bataillon : 141 rayons et 5 itinéraires par image en moyenne.

Assaut d'un bâtiment de deux pièces, 6 contre 2 défenseurs actifs, 200 parties :

| Ordre | Défenseurs éliminés | Pertes par assaut | Balles sur un allié |
|---|---|---|---|
| `Nettoyer` | 199 sur 200 | 0,74 | 0 |
| `Bonds` (simple avance) | 158 sur 200 | 1,14 | 1 |

**Limites.** Contour de pièce convexe : découper une pièce en L. Une porte par entrée, ni grenade lancée ni porte à ouvrir. Le banc remplace Jolt et le jeu par des boîtes et des balles simples : l'équilibrage se fera en jeu. Le temps de la navigation n'est pas compté. Les hommes fuient les grenades mais n'en lancent pas. Pas encore de fumigènes, de véhicules ni d'étages.

## Tempéraments, relations, blessures (`personality.hpp`)

- **`PersonalityProfile`** : cinq curseurs de 0 à 1 (`bravery`, `aggression`, `cover_affinity`, `panic_threshold`, `alert_radius`), huit archétypes et un neutre ; un tirage semé écarte chacun de son archétype. Le neutre garde l'ancien comportement.
- **Relations** : `Combat::relation(a, b)` donne allié, neutre ou hostile. L'alerte passe aux escouades alliées voisines (`cri_voisin` 25 m, `cri_pause` 6 s) ; un officier appelle du renfort (`renfort_rayon` 130 m, `renfort_pause` 25 s).
- **Blessures** (`injury_state`, `gait_scale`) : il boite, rampe si la jambe ne porte plus, dégaine si le bras ne tient plus l'arme longue. L'arme longue reste à sa sangle, elle ne tombe pas au sol.
- **Agent sous couverture** : mettre un garde en joue fait monter un doute de 0 à 1 ; il fait face, recule, puis donne l'alerte. À 9 m : 1,5 s (MESURÉ au test). Arme baissée à temps, le doute retombe.

## Passants (`wr_foule.cpp`, `coeur/src/civils.cpp`)

- Trottoirs et passages, vitrines, discussions à deux, attente des voitures, abri sous la pluie. Quatre niveaux de panique ; la peur se transmet de proche en proche (12 à 18 m) en s'usant.
- États affichés : doute, recul, figé, mains en l'air, recroquevillé, fuite. Gestes : clips de Watch Dogs 2.
- MESURÉ (banc sans rendu, 1 200 civils) : 0,6 ms par pas au calme, 1,0 ms sous les tirs. 94 à 98 % des marcheurs hors de la chaussée, passages exclus.
- Élan (`elanDe`, `coeur/src/combat.cpp`) : un civil ou un soldat de l'IA accélère comme les acteurs des clips de départ (MESURÉ : 2,4 m/s² au pas, 3,7 pour un civil affolé, 5,4 pour un sprint, 2,8 en se relevant), moins vite s'il doit d'abord se retourner. Le joueur garde les 9 m/s² de `reglages.json`.
- Une sentinelle ne se retourne plus sur un vague pressentiment (`eveil` sous 0,3) : même seuil que pour l'alerte.
- Témoins (`EtatCivil::Previent`) : qui a entendu le tir à moins de 45 m ou a eu très peur se met à l'abri, se calme, puis, selon son courage et son souci des autres, court prévenir un soldat au calme (en patrouille ou de garde). À pied : en Angola en 1987, un passant n'a pas de téléphone sous la main. Deux témoins au plus pour un même homme, jamais quelqu'un qui est déjà sur place. Il s'arrête à 2,6 m, raconte environ 2,6 s (l'homme de garde s'arrête à 7 m, se tourne vers lui et écoute), et l'escouade reçoit un indice non confirmé dont le rayon grandit avec l'âge du souvenir (4 m + 0,1 m par seconde). DÉCLARÉ. Pas de clip de récit : il garde le geste de discussion.
- S'éviter (`ecarterCivils`) : ils se voient venir à 3 m et 0,8 s et passent chacun de son côté ; au contact (0,46 m) la vitesse vers l'autre s'annule en S. MESURÉ, quartier de 45 s avec fusillade, couples à moins de 0,30 m : 38 pas avant, 0 après.
- Pas fait : fuir en prenant une voiture.

## Rôles (`npc_roles.hpp`)

`NpcRoleMeta` (6 octets) est séparé de l'apparence : 42 rôles, 14 armés. Un rôle de mineur ne peut pas être combattant : le compilateur refuse la table sinon.

## Scores de `wr_ai`

Chaque facteur est entre 0 et 1 ; un facteur nul annule l'action.

- `danger = 1 − (1 − exposition)(1 − suppression)(1 − 0,6 (1 − santé))`
- **Couvrir** = danger × qualité de l'abri × proximité de l'abri
- **Flanquer** = chemin caché × angle à gagner × (1 − suppression) × (0,5 + 0,5 santé) × (1 si un allié supprime, sinon 0,35)
- **Supprimer** = ligne de mire × munitions × portée × (1 − 0,5 danger) × (1 si un allié bouge, sinon 0,6)
- **Avancer** = max(éloignement, 1 − ligne de mire) × (1 − danger) × (0,5 + 0,5 proximité d'un allié)

`deciderEscouade` garde une action au moins 0,8 s, sauf mise à couvert d'urgence, et limite les flanqueurs à un tiers de l'escouade. Le jeu fournit les mesures (`Situation`) : lancers de rayon et navigation ne sont pas dans ce module.

## Valeurs déclarées

`data/wr_declares.json`, relu à chaud par `chargerDeclares`, `chargerReglagesBuste`, `chargerReglagesPied` et `chargerPoids`. Les poids de l'IA n'ont pas été réglés en jeu.

## Personnages affichés (`wr_soldats`)

`Soldat::pas` lit position, cap, visée, état et rend 21 matrices (20 os et l'arme) ; rien ne revient à la simulation.
- Allures mélangées selon la vitesse, foulées en phase (nombre de foulées et pied d'appui MESURÉS sur les chevilles), recul en lecture inverse, hanches tournées vers la marche et buste vers la cible.
- Par-dessus : visée avec tangage, position accroupie, rechargement, grenade, impact, morts avec déplacement ; main gauche ramenée sur l'arme par IK.
- **Rien de linéaire** : une courbe droite n'existe plus dans `BlendCurve`, ni dans `Voie::poids`, ni entre deux pas du cœur (`tick_blend.hpp`, Hermite), ni dans les fondus d'écran. `wr_declares.json` refuse `lineaire`.
- **Marche** : celle des acteurs, telle quelle. Avec arme sous 2 m/s et mains libres, ce sont les clips du joueur de Watch Dogs 2 (`wd2_joueur_marche`, `wd2_marche_fusil`, `wd2_joueur_marche_libre`, marqués « male » dans le jeu : jeu commun du joueur, DÉDUIT) ; les passants (`EntreeSoldat::civil`) gardent la leur, trot et course sont inchangés. Un genou presque tendu ne peut plus passer derrière en virage (`plierDevant`, avant l'IK du pied) : MESURÉ, la marche droite est identique au bit près, 0,3 à 1,3 % des images d'un slalom à plus de 2 m/s changent. Des butées de genou et de cheville posées par-dessus (version `2c62136`) la dénaturaient : retirées. `osEtGenoux` affiche les angles des clips (genou jusqu'à -20°, cheville de -67 à 109°, MESURÉ) sans les corriger ; seule la longueur des os est imposée.
- **Moins de 20 images par seconde** : l'écran saute des pas du cœur ; `tick_blend.hpp` en tient compte. Avant, une marche à 1,5 m/s se montrait entre 0,4 et 2,8 m/s à 15 images par seconde (MESURÉ).
- **Ramper** : `mgs2_rampe_avant` et `mgs2_rampe_arriere` (mouvements 8 et 9 de `raiden.mar`), à la place du glissement sur le ventre. L'avance est MESURÉE sur la main au sol : le corps va de 0,13 à 1,16 m/s à chaque traction, la main posée glisse de moins de 1 cm par image. L'arme reste au poing droit. À l'arrêt, un homme couché tient toujours son arme en joue ; un coude qui passerait sous le sol s'ouvre vers le dehors. Contrôle `reptation` (seul et vite : `QUE=rampe`).
- **Fondus selon la circonstance** (`contextual_blend.hpp`) : posture de départ, posture d'arrivée, angle et stress désignent une règle (durée, courbe) ; `compute_circumstantial_duration`
  la raccourcit en alerte (× 0,85), sous le feu (× 0,75), en course (× 0,80), jamais sous 0,08 s. Un fondu coupé repart de sa valeur, sans saut.
- **Jambes PES 2019, buste WD2, mur MGS2** (options `--pes` et `--mgs2` de `g1_cuire_soldats` ; sans elles, tout vient de WD2). Allure du quadrant le plus proche, hanches tournées de 45° au plus :
  mélanger deux quadrants fait patiner (MESURÉ). La **visée MGS2 n'est pas employée** : ses mains sont à 6 cm l'une de l'autre, bras tendus (MESURÉ), c'est une prise de pistolet, et le jeu n'a que des armes longues.
- Le pied posé est verrouillé au sol (IK) ; le buste penche dans les virages et respire. Soldat adossé : `adosse` et `mur`, fournis par le cœur ; jambes, tronc et tête de MGS2, bras de WD2. De côté, il glisse le long du mur avec `mgs2_mur_glisse_g` / `_d`, calés sur sa vitesse (0,75 m/s MESURÉ dans le clip) : jambes et bassin d'abord, tronc, puis la tête, chacun son temps ; le pied d'appui patine de 0,02 à 0,04 m/s (`glisser`, tests). Les fondus de ces clips ont leurs tables, par partie du corps (`contextual_blend.hpp`) : `CORNER` pour l'angle, `WALL_SLIDE` pour la glissade ; alerte et stress les accélèrent (`corner_pace`). L'IA s'en sert à l'angle d'un bâtiment : entre deux rafales elle revient derrière l'angle, s'adosse, et s'en écarte de 40 cm.
- Fuite : le départ est un vrai clip de panique (`wd2_civil_panique_depart_*` debout, `wd2_peur_fuite_*` recroquevillé), choisi par le demi-tour à faire et par le plus court côté, mené par la distance parcourue et non par le temps. Il passe la main à la foulée au dernier vrai appui du clip (MESURÉ au chargement : après, certains clips figent les jambes et glissent).
- `absorber` : si la pose voulue casse (changement de clip ou d'état), l'écart du bassin, des jambes et du tronc, vitesse comprise, s'éteint en douceur. Rien ne casse : la couche ne fait rien.
- Mélange d'allures : les jambes suivent la vitesse tout de suite, le tronc puis les bras avec un retard (demi-vie 0,07 et 0,10 s, DÉCLARÉ).
- En biais, une direction qui hésite autour de 45° ne fait plus basculer les jambes entre marche avant et pas de côté : marge de 19° et 0,45 s au moins entre deux bascules (DÉCLARÉ) ; les hanches prennent l'écart.
- Tassé, il garde ses appuis et ne fait pas de petits pas ; un pied qui se décolle ne rejoint pas sa place en rasant le sol.
- La tête : amplitude du cou par rapport au buste, et inclinaison absolue (43° debout, davantage si le buste est penché). Aussi dans les véhicules.
- Clips de portes de Watch Dogs 2 (`data/wr_wd2_portes.json`) : `wd2_semelle` sert à claquer une portière ; `wd2_porte_g` et `wd2_enfonce_g` mènent le buste et le bras devant une porte de bâtiment, la cinématique inverse pose la main sur le battant. Les variantes de droite ne servent pas : la main droite tient l'arme.
- Franchissement (`anim_scheduler.hpp`) : un appui de fenêtre de 1 m. `VAULT_STAND` et `VAULT_RUN` sont MESURÉS sur deux clips `vaultover` de Watch Dogs 2 (images 50 à 88 et 38 à 70) : le corps part à 1,40 m, retombe à 1,56 m, la main gauche se pose sur l'appui, le bras droit garde l'arme (masque `FullBody` moins le bras droit). Le clip est étiré pour tomber juste quelle que soit la distance de départ. Cuisson : `--franchir <clips.json> <anim.bin>`.
- Corps à corps (`melee.hpp`, cœur : `corps_a_corps.cpp`) : cinq paires de clips de Watch Dogs 2 (`data/wr_wd2_cac.json`), attaquant et victime dans la même scène. MESURÉS sur les clips : instants des coups, durées, trajets. DÉCLARÉS : portées, dégâts, chance de parer, fenêtre du joueur.
  - Choix : de face, deux coups (40 points, puis à terre) ou un seul si la victime est affaiblie ; par derrière, un coup si elle vous sait là, un étranglement silencieux sinon. Un homme qui voit venir l'attaque peut la repousser ; le joueur le fait avec `X` dans les 0,45 s qui précèdent un coup.
  - Refus : pas de place pour jouer la scène (mur, pente). Si l'attaquant tombe, sa victime se dégage. Pendant le geste, ni tir ni rechargement ; l'arme passe dans le dos, l'arme de poing à l'étui.
  - L'IA va au contact dans deux cas : dans le dos d'un homme qui ne se doute de rien (moins de 8 m, au pas), ou arme vide sur un ennemi à moins de 4,5 m. En fusillade ouverte c'est rare.
  - Perception : à moins de 4 m mais dans son dos, un homme sent venir quelqu'un au pas en deux secondes environ, cinq s'il est accroupi ; à la course, aussitôt.
- Arbitre `can_preempt` : mort > franchissement > haut du corps > pivots > marche. Le cœur et l'affichage partagent cette règle : ni tir ni rechargement avant la fenêtre d'annulation (pied reposé). La note de conception faisait attendre cette fenêtre même aux demandes plus prioritaires, en contradiction avec son tableau : le tableau est suivi.
- `world_hierarchy.hpp` (`wr::strat`) : région > province > ville > QG > clan, sans aucune distance. Brancher une autre carte = fournir (x, z) → `province_id`.
- Mains (`wr_soldats`) : deux phalanges par doigt, prises sur le squelette du corps ; `finger_angles(HandPose)` donne les angles (DÉCLARÉS). Affichage seul : les clips gardent 20 os.
- Poignets : `Poignet` = flexion, déviation, torsion, mesurées par rapport à la charnière du coude, bornées par `LimitesPoignet`. La torsion se répartit sur l'avant-bras (2 relais par bras). Personnages cuits avant : à recuire (`outils/creer_soldats.sh`), sinon les mains restent d'un bloc.
- `inventory_rig.hpp` (`wr::inv`) : contenants, temps d'accès, poids, faim, et `decide_kit` (soin et changement d'arme d'un soldat de l'IA). `quick_cross_menu.hpp` (`wr::ui`) : menu en croix sans affichage (l'hôte dessine).
- `body_masks.hpp` : neuf parties, mains séparées, et `resolve_hands` (pose de chaque main ; cadre 1987, sans téléphone portable). `CigaretteHold` et `Pointing` sont déclarés, jamais demandés.
- Comparer : panneau « Animation » du jeu, ou `--sans-table` (tous les fondus à 0,16 s).
- Test `wr_soldats_test [assets/personnages]` : glisse du pied d'appui, hauteur des chevilles, continuité des mains, formats abîmés. Sans argument, le mannequin seul.
- MESURÉ : `wd2_recharge_fusil` et `wd2_recharge_abri_d` ont la scène entière avec le haut en +z (les autres : +y) ; `redresser` les remet debout à la lecture.
- Pas encore repris de `Animateur` : verrou des pieds au sol et adaptation à la pente.

- **Marche** : cycles de Watch Dogs 2, calés sur la vitesse réelle. Le cœur tourne à 20 images par seconde ; `tick_blend.hpp` lisse la position et l'angle entre deux pas, ce qui supprime la saccade.
- **Corps, mains, rechargement, cou, sangle** : voir `docs/ARMES_ET_VISEE.md` (`body_hull.hpp`, `weapon_grip.hpp`, `reload_plan.hpp`).

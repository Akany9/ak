# wr_anim et wr_ai

Deux modules C++20 pour Warender (TYRANNY), sans dépendance au reste de ce dépôt hormis `nlohmann/json`. L'arborescence suit celle de `fl/warender` : `include/wr`, `src`, `tests`, `tools`.

- **`wr_anim`** : schéma de clip commun à PES 2019, MGS2 et Watch Dogs 2, et graphe à trois couches.
- **`wr_ai`** : scores Couvrir, Flanquer, Supprimer, Avancer, et répartition des rôles d'une escouade.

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

Le graphe donne les clips, images et poids. Le mélange des os, l'IK du verrou de pied et le motion warping restent au moteur.

## Appuis automatiques

`detecterAppuis` sert aux sources sans PivotInfo : cheville à moins de 0,10 m du point le plus bas du clip et sous 1,8 m/s, pendant 3 images au moins. Comparaison aux 2 886 fenêtres de PES, avec les critères de `comparer_appuis.cpp` :

| Clips | Images détectées | Bon pied seul | Pied opposé seul | Fenêtres trouvées |
|---|---|---|---|---|
| moitié de réglage | 85,9 % | 74,7 % | 1,7 % | 1 366 / 1 461 |
| autre moitié | 86,7 % | 74,4 % | 1,2 % | 1 336 / 1 425 |
| tous | 86,3 % | 74,6 % | 1,4 % | 2 702 / 2 886 |

Un appui détecté hors fenêtre n'est pas compté. Ces seuils n'ont été mesurés que sur PES : à contrôler à l'œil sur les premiers clips MGS2 et WD2.

## Scores de `wr_ai`

Chaque facteur est entre 0 et 1 ; un facteur nul annule l'action.

- `danger = 1 − (1 − exposition)(1 − suppression)(1 − 0,6 (1 − santé))`
- **Couvrir** = danger × qualité de l'abri × proximité de l'abri
- **Flanquer** = chemin caché × angle à gagner × (1 − suppression) × (0,5 + 0,5 santé) × (1 si un allié supprime, sinon 0,35)
- **Supprimer** = ligne de mire × munitions × portée × (1 − 0,5 danger) × (1 si un allié bouge, sinon 0,6)
- **Avancer** = max(éloignement, 1 − ligne de mire) × (1 − danger) × (0,5 + 0,5 proximité d'un allié)

`deciderEscouade` garde une action au moins 0,8 s, sauf mise à couvert d'urgence, et limite les flanqueurs à un tiers de l'escouade. Le jeu fournit les mesures (`Situation`) : lancers de rayon et navigation ne sont pas dans ce module.

## Valeurs déclarées

`data/wr_declares.json`, relu à chaud par `chargerDeclares` et `chargerPoids`. Les poids de l'IA n'ont pas été réglés en jeu.

# Atelier, améliorations, feu, fumée, bruit, à plat ventre

Règles pures : `warender/include/wr/crafting.hpp`, `weapon_upgrades.hpp`, `inventory_rig.hpp`. Application : `coeur/src/atelier.cpp`. Panneau : `natif/src/interface.cpp`.

## Fabriquer (`I`, onglet « Atelier »)

Accroupi, sac ouvert, en temps réel. Tirer, se lever, sauter ou être touché interrompt ; les ingrédients ne partent qu'à la fin. Ce qui manque est en rouge.

| Recette | Ingrédients | Durée |
|---|---|---|
| Bandage | 1 tissu, 1 alcool | 2,5 s |
| Trousse de soins | 1 bandage, 2 tissus, 2 alcools | 6 s |
| Cocktail Molotov | 1 tissu, 2 alcools | 3 s |
| Grenade fumigène | 2 mélanges fumigènes, 2 pièces d'arme | 3,5 s |
| Ration | 2 vivres | 4 s |
| Cartouches 7,62 x 39 | 2 poudres et étuis, 4 pièces | 5 s |
| Cartouches 9 x 19 | 1 poudre et étuis, 3 pièces | 4 s |

S'y ajoute le temps d'ouvrir le sac à dos. Les cartouches fabriquées ne servent qu'aux armes de ce calibre. Les ingrédients viennent des morts (`E`) et des dépôts amis. Quantités et durées : DÉCLARÉES.

## Améliorer (`I`, onglet « Améliorations »)

Près d'un QG, d'un avant-poste, d'un dépôt ou d'une caserne ami. Quatre paliers par qualité (0 à 3), payés 15, 30 puis 50 pièces : dégâts +5 %, recul −10 %, rechargement −8 %, chargeur +10 % par palier. L'amélioration suit l'arme, y compris si on la perd.

## Feu et fumée

`H` choisit ce que lance `G` : grenade, Molotov, fumigène.

- **Molotov** : nappe de 3 m pendant 12 s, 15 points toutes les 0,5 s (EXTRAIT de Crysis : `CarDestroy`, `Burn`). L'IA s'en écarte.
- **Fumigène** : nuage de 7 m pendant 35 s. Plus d'un mètre et demi de fumée sur la ligne de vue la coupe pour l'IA ; pour le joueur, c'est l'image qui cache. Il gonfle en 4 s et se dissipe sur la fin.

## Bruit des armes

Chaque arme porte sa distance d'écoute (`bruit`, en mètres, dans `armes.json`) : 110 + 3 × racine de l'énergie à la bouche, DÉCLARÉ. Skorpion 160 m, AKM 240 m, SVD 280 m, lance-roquettes 350 m. L'IA et les civils s'en servent.

## À plat ventre (`Z`, soit `W` sur un clavier AZERTY)

0,9 s pour se coucher ou se relever. Cible de 0,45 m de haut au lieu de 1,8, bouche de l'arme à 0,32 m, dispersion réduite de 40 % à l'arrêt, repéré quatre fois moins vite qu'un homme debout, 0,7 m/s en rampant (clips de MGS2). Sauter ou courir relève. Un soldat cloué en terrain nu se couche.

La pose est calculée, pas tirée d'un clip : aucun clip local ne montre un homme couché.

## Limites

- Le corps couché ne suit pas la pente du terrain.
- Les gestes de fabrication n'ont pas d'animation propre : on voit l'homme accroupi.
- Le feu ne se propage pas aux bâtiments ni à la végétation.

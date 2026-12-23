# Assets (modèles 3D)

Ce dossier reçoit les modèles convertis par `outils/importer_assets.sh` depuis des paquets Cities: Skylines (`.crp`) :

```sh
outils/importer_assets.sh "/chemin/vers/le/dossier/255710"     # dossier Drive synchronisé contenant les .crp
```

- `*.glb` : modèles glTF (géométrie, couleur de base avec alpha, carte normale) — **non versionnés** ;
- `manifeste.json` : nom, catégorie (`batiment`, `vehicule`, `arbre`, `prop`), n° Workshop, dimensions ;
- `import.log` : paquets ignorés (thèmes de carte, routes, paquets sans maillage).

Les assets du Steam Workshop appartiennent à leurs auteurs : ils restent sur la machine de l'utilisateur et ne sont pas
publiés dans ce dépôt. Pour une diffusion du jeu, il faut l'accord de chaque auteur (n° Workshop dans le manifeste :
`https://steamcommunity.com/sharedfiles/filedetails/?id=<workshop>`) ou des modèles propres (Blender → `.glb`, même
emplacement, même manifeste).

Le moteur fonctionne sans ce dossier : les rendus retombent sur les volumes low-poly provisoires.

## Soldats et civils

`soldats.json` (versionné) décrit chaque personnage : visage, habits du Studio, teintes, casque, équipement, et quels modèles porte chaque faction.
`outils/creer_soldats.sh` les fabrique avec Warender Studio dans `personnages/` (**non versionné** : dérivé de données d'EA, de Konami et d'Ubisoft) :

```sh
outils/creer_soldats.sh <wr_studio> <donnees du Studio> <build natif>/g1_cuire_soldats squelette.glb clips.json anim.bin
```

`clips.json` et `anim.bin` sortent de `wr_wd2_clips` (voir `warender/LISEZMOI.md`). Le corps à corps s'ajoute avec `--cac <clips.json> <anim.bin>`, sortis du même outil avec `warender/data/wr_wd2_cac.json` ; sans lui, le jeu garde les règles mais les soldats n'ont pas les gestes. Le maniement des armes s'ajoute avec `--graw <graw.bin>`, sorti de `wr_graw_clips` ; sans lui, toutes les armes se rechargent avec le même geste. Compter environ 10 Mo par personnage.

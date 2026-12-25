# Terrain gris, coups de main et tournages

Un kilomètre carré plat et gradué pour voir travailler l'IA native. Un scénario ne pose que les lieux, les gens, les engins
et les objectifs : **aucun geste n'est écrit d'avance**. La caméra d'observateur regarde, elle ne commande rien.

## La carte (`coeur/data/scenarios/terrain_gris.json`, `"grille": true`)

- Sol : carreaux de 1 m, traits plus forts à 5 et 10 m, axes en couleur, cotes en mètres (x en rouge, z en bleu).
- Murs : carreaux de 0,5 m et repère de hauteur ; murs étalons de 0,5 à 20 m, cubes de 1, 2, 3 et 5 m.
- Immeubles et maisons : tous les étages sont praticables, jusqu'à cinq niveaux ; voir « Les étages ».

Un scénario qui commence par `"base": "terrain_gris"` ne redonne que les clés qu'il change.

| Scénario | Ce qu'on y pose |
|---|---|
| `gris_maison` | cinq braqueurs dans leur immeuble, quatre maisons dont deux avec coffre-fort (`"butin": true`), une patrouille |
| `gris_braquage` | six braqueurs, un dépôt et sa ronde, un QG gardé au deuxième étage |
| `gris_infiltration` | le matin, six hommes discrets contre un QG de cinq niveaux : ronde, rez-de-chaussée, étages |
| `gris_immeuble` | six hommes contre un immeuble de quatre niveaux tenu par cinq autres, répartis dans les étages |
| `gris_escouades` | escouades contre escouades |
| `gris_port` | l'arme en main, à la bretelle, dans la caisse |
| `gris_parc` | véhicules civils et militaires alignés tous les 10 m, avions, circulation |

## Les étages

- Niveaux de 3 m (DÉCLARÉ), cinq au plus ; au-dessus, le bâtiment reste plein. Même plan à chaque niveau, portes sur la rue au
  rez-de-chaussée seulement, fenêtres partout. Escalier droit de 1,2 m de large et 14 marches, garde-corps, trémie dans la dalle.
- Tout est dans le cœur : planchers, marches et murs arrêtent les balles, la vue et les éclats, à l'écran comme dans Jolt.
- L'IA monte et descend, fouille étage par étage, se regroupe au pied de l'escalier, ne lance pas de grenade d'un étage à l'autre,
  se poste aux fenêtres du haut. Caisses et butin peuvent être à l'étage, jamais dans l'escalier ni devant.
- Une escouade commence à l'étage avec `"etage": n` (0 : rez-de-chaussée).
- F8 ou `--coupe 6` : les bâtiments ouverts en coupe à 6 m ; F8 passe d'un étage au suivant, puis les remontre entiers.

Vérifié par `g1_tests_etages` (ctest `etages`).

## Ce que l'IA décide

- `ia_equipee.cpp` — prendre les voitures de son camp, choisir la cible (valeur du butin, gardes, rondes, distance), partager les
  places, ranger les fusils au coffre si la cible est peu gardée ou les garder avec soi, descendre, piller, rentrer. Une équipée
  reste simulée finement même hors de la bulle de 350 m.
- `ia_port.cpp` — arme en main, à la bretelle, au coffre ou dans une caisse du QG ; la reprendre à l'alerte. Une arme cachée rend
  moins suspect : une voiture banale n'est identifiée que de près.
- `ia_traque.cpp` — un ou deux hommes d'une escouade discrète contournent une sentinelle isolée et l'éliminent au corps à corps.

Distances, durées et poids : **DÉCLARÉS**. Vérifié par `g1_tests_equipee` (ctest `equipee`).

## Regarder et filmer

```
g1_natif --scenario gris_maison --reporter mafia --nu                    # suivre un camp (sans nom de camp connu : tous)
g1_natif --scenario gris_maison --reporter mafia --nu --avant 88 --duree 40 --ips 24 --film sortie.mp4
```

`--avant` joue la partie sans image jusqu'au début du film ; `--film` demande `ffmpeg`. F7 : caméra d'observateur.
F6 ou `--tenues-origine` : tenues d'origine du Studio, sans l'équipement de guerre ajouté (cuites par `outils/creer_soldats.sh`).
Les films contiennent des modèles et des mouvements de jeux tiers : usage privé, jamais dans le dépôt.

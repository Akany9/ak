# Véhicules (1987) : coffres, gestes, conduite, garage

107 engins. Chiffres **DÉCLARÉS** (choisis pour le jeu) sauf mention : ancres, axes et angles sont **MESURÉS** sur les maillages, les images clés des gestes sur les clips relus.

## Coffres et rangements fixes

Onze archétypes (`wr/vehicle_storage.hpp`, `outils/blender/coffres.py`), un seul code (`coeur/src/soutes.cpp`).

| Ouvrants | Fixes (`is_fixed`, angle 0 : l'échange commence aussitôt) |
|---|---|
| SedanTrunk, HatchbackOrSUV, PickupBed, VanDoubleDoor, HeavyCargoBox, ArmoredHatch, SaddleOrRack | FixedOpenBed, FixedSideLocker, FixedRoofRack, FixedInternalBox |

- Chaque rangement a jusqu'à quatre ancres (`storage_trunk_01` à `_04`, `storage_fixed_01` à `_04`), un point d'accès (`interact_trunk`, `interact_fixed_storage`) et un foyer d'incendie (`fx_cargo_fire`).
- Une arme rangée est un objet posé sur son ancre. Elle se dessine seulement si on peut la voir : couvercle ouvert, ou rangement à l'air libre. À l'air libre, elle prend aussi les balles, et un barrage la remarque.
- Une charge déplace le centre de gravité ; sur une galerie, la caisse penche davantage.
- L'IA : une escouade qui suit le joueur range son arme de rechange, monte avec lui, descend et la reprend.

## Gestes

`wr/vehicle_anim.hpp`, `warender/src/wr_soldats_vehicules.cpp`. Dix-huit clips de Watch Dogs 2 (noms dans `warender/data/wr_wd2_vehicules.json`, données jamais versionnées) : monter, descendre, casser la vitre, moto, bateau, glisser d'un siège à l'autre, conduire.
Les mains tiennent la jante du volant ou le guidon mesurés sur le modèle. À fournir en local : `outils/creer_soldats.sh ... --vehicules <clips.json> <anim.bin>`.

**Aucun clip de coffre n'a été trouvé** (358 candidats mesurés) : ranger une arme est un geste calculé, buste penché et mains guidées vers la poignée puis l'ancre.

## Conduite

Roues suspendues une à une, pneus, masse, voie, empattement, centre de gravité, vitesse maximale de la fiche. Réglage entre Watch Dogs 2 (obéit vite) et GTA IV (la caisse vit) : environ 0,75 g de côté en berline, roulis de 2 à 5°, 17 à 19 m pour s'arrêter depuis 60 km/h.
Les freins se répartissent selon la charge de chaque roue, l'arrière retenu avant l'avant. Chocs, tôle enfoncée, pièces arrachées, vitres : `vehicule_degats.cpp`.

## Garage

`coeur/src/garage.cpp`. Valeur = base (`valeur_1987`) × état × rareté, plus l'équipement ; un engin utile à la guerre vaut plus quand elle s'étend. Reprise à 70 %, achat à 115 %.
Atelier : deux teintes, finition, plaque, inscription, blindage de fortune, moteur réglé.

## Touches

`N` monter ou descendre, `Maj+N` changer de place, `U` ouvrir ou fermer, `J` poser l'arme en main, `Maj+J` reprendre, `I` puis « Garage ».

## Contrôler les maillages

```bash
export MAILLAGES=maillages ARMES_PHOTOS=photos
for k in 0 1 2 3; do python outils/blender/controle/cache.py $k & done; wait
python outils/blender/controle/coffres.py 0        # 0 à 3 : ancres, archétype, angle
python outils/blender/controle/roues.py            # ce qui traverse le volume d'une roue
python outils/blender/controle/propre.py 0/1       # faces dégénérées, doubles
python outils/blender/controle/troncatures.py 0/1  # bords libres
python outils/blender/controle/fusionner.py        # reporte les mesures dans vehicules_1987.json
```

Tests : `coeur/tests/test_vehicules.cpp`, `warender/tests/wr_soldats_test.cpp`.

## Limites

- **Le jeu natif ne dessine pas encore les carrosseries.** Les armes rangées, les gestes et les invites y sont, mais le véhicule lui-même est invisible.
- Rien n'a été vérifié sur un vrai GPU, sous Windows, ni avec une vraie manette.
- Coccinelle et boîtes à gants : armes de poing seulement. Sur trois camions, la deuxième arme du rangement fixe repose sur la première.

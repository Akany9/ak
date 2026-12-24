# Armement des véhicules et effets

Prototype privé. Marques : **EXTRAIT** (lu dans un fichier), **PUBLIÉ** (source ci-dessous), **DÉDUIT** (calculé), **DÉCLARÉ** (réglé à la main).

## Ce que fait le cœur (`coeur/`, C++20 déterministe)

- `data/vehicules_1987.json` : 64 munitions, les armes de bord et les emports de chaque appareil.
- `balistique.hpp` : traînée selon le Mach, densité de l'air avec l'altitude, perforation selon la vitesse à l'impact et l'angle, souffle (loi d'échelle de Hopkinson-Cranz), éclats.
- `vehicule_armes.cpp` : tubes, bandes, cadence, rechargement, dispersion, recul, roquettes, missiles à autodirecteur infrarouge ou filoguidés, bombes lisses et freinées, point d'impact calculé.
- `vehicule_physique.cpp` : portance, décrochage, traînée, poussée, masse des emports et du carburant ; rotor, effet de sol.
- Jolt fait les collisions et les lancers de rayon ; tout le reste est en C++ déterministe.

Mesuré par `coeur/tests/test_armement.cpp` (44 vérifications) :

| Mesure | Valeur |
|---|---|
| MiG-21 chargé, décollage | 737 m à 342 km/h (publié : 830 m) |
| Mi-24, vitesse maximale | 301 km/h |
| 3BM4 (115 mm) à 2 000 m | 1 402 m/s, 223 mm d'acier |
| FAB-250 lâchée de 250 m | à 4 m du point calculé |
| Obus de 155 mm, homme debout | tué dans 100 % des cas à 5 m, 27 % à 12 m |

Touches à bord : clic gauche tirer, `P` arme suivante, `R` munition suivante.

## Effets (`natif/src/effets.cpp`)

Il n'y a plus d'explosion générique. `outils/effets_crysis.py` lit 63 effets (908 émetteurs) et leurs images dans une copie locale de Crysis ; `effets.cpp` les joue avec les règles d'émission de CryEngine 2.

| Cas | Effet d'origine |
|---|---|
| Grenade : terre, béton, tôle, eau | `Grenade_SCAR.*` |
| Roquette, charge creuse : terre, béton, tôle, eau | `rocket.*` |
| Canon de 20 à 30 mm | `tank30.*` |
| Éclatement en l'air | `AA_flak.airburst` |
| Mortier ; obus de char et d'artillerie | `mortar.soil` ; `mine.harbor_mortars` avec la terre de `mine.soil_explosion` |
| Bombes | `airstrike_medium` et sa version lourde |
| Char, camion, jeep, hélicoptère, avion, bateau, réservoir | un effet propre à chacun |
| Départs de coup, sillages, tuyères, souffle de rotor | un effet propre à chaque famille |

Le cœur dit ce que la charge a touché (`surface` : 0 terre, 1 béton, 2 tôle, 3 eau, 4 air) et avec quelle arme ; la taille suit la racine cubique de la masse d'explosif.

```
python3 -I outils/effets_crysis.py <dossier des XML> assets/effets/effets.wref GameData.pak Textures.pak
```

Sans `Textures.pak`, les flammes et fumées sont dessinées par `fs_particule.sc`. Sans `effets.wref`, il n'y a pas d'effet.

## Image

Scène en 16 bits flottants → rotors et particules → réfractions (onde de choc, air chaud) → halo sur cinq réductions → assemblage avec flou de mouvement.

- **Flou de mouvement** : pose de 1/96 s, pour la caméra et pour les huit engins les plus proches selon leur vitesse et leur rotation.
- **Pales et hélices** : disque calculé à partir du nombre de pales et du régime réel, pose de 1/50 s.
- **Réacteur** : air chaud dès que le moteur tourne, flamme de postcombustion au-delà de 75 % des gaz sur les appareils qui en ont une.

Contrôles : `--boum <m> --tnt <kg> --effet <n> --surface <n> --recette <nom> --delai <images>`, `--sans-flou`, `--sans-halo`.

## Limites

- Aucune animation de personnage de Crysis : les fichiers fournis n'ont pas de clip `.caf`, seulement les réglages.
- Le souffle du réacteur est visuel, il ne pousse personne. Aucun cratère dans le terrain.
- Absents : boîte à mitraille de 90 mm, Malioutka, P-15, bombes de l'An-26.
- La rentrée du train est visuelle ; celui des hélicoptères est fixe. Un panier de roquettes entamé s'affiche plein.
- Jamais essayé sur Windows ni sur une vraie carte graphique : le coût des effets n'est pas mesuré.

## Sources

[T-62](https://thesovietarmourblog.blogspot.com/2015/12/t-62.html) · [D-10](https://en.wikipedia.org/wiki/D-10_tank_gun) · [U-5TS](https://en.wikipedia.org/wiki/U-5TS) · [105 × 617](https://en.wikipedia.org/wiki/105%C3%97617mmR) · [munitions, Steel Beasts](https://www.steelbeasts.com/sbwiki/index.php/Ammunition_Data) · [Eland 90](https://www.61mech.org.za/equipment/eland-90) · [2A28](https://en.wikipedia.org/wiki/2A28_Grom) · [14,5 mm](https://en.wikipedia.org/wiki/14.5_%C3%97_114_mm) · [S-5](https://en.wikipedia.org/wiki/S-5_rocket) · [S-8](https://en.wikipedia.org/wiki/S-8_(rocket)) · [SNEB](https://mail.saairforce.co.za/the-airforce/weapons/12/68mm-sneb-rocket) · [BM-21](https://man.fas.org/dod-101/sys/land/row/bm-21.htm) · [bombes soviétiques](https://en.wikipedia.org/wiki/Soviet_and_Russian_aerial_bombs) · [FAB-500](https://en.wikipedia.org/wiki/FAB-500) · [Mi-24](https://man.fas.org/dod-101/sys/ac/row/mi-24.htm) · [souffle, Swisdak](https://apps.dtic.mil/sti/pdfs/ADA526744.pdf) (document refusé au téléchargement ; coefficients contrôlés par continuité) · [particules CryEngine](https://www.cryengine.com/docs/static/engines/cryengine-5/categories/23756813/pages/23306603)

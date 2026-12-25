# Véhicules (1987) : coffres, gestes, conduite, garage

Munitions, bombes, explosions, réacteurs : [`ARMEMENT_VEHICULES.md`](ARMEMENT_VEHICULES.md).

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

## Physique : qui fait quoi

| Jolt Physics v5.3.0, pas fixe de 1/60 s (`parc_jolt.cpp`, `physique_jolt.cpp`) | C++ déterministe du jeu |
|---|---|
| collisions, roues, suspensions, attelages, pièces arrachées, lancers de rayon | tôle, pièces, vitres, moteur, feu, cargaison, usure, argent |

Entre les deux, une file fixe de 8 chocs (`wr/crash_budget.hpp`), remplie pendant le pas et vidée en une passe juste après. Aucune allocation ni aucun tirage dans les rappels de Jolt.
Couches : décor, volume des ponts (rayons seuls), tablier, véhicule, débris, débris lourd. Tout débris heurte le décor, les véhicules et les autres débris, sauf l'engin d'où il sort et ses pièces sœurs tant qu'ils se recouvrent. Une roue de véhicule ignore les débris de moins de 60 kg.
Même partie au bit près avec GCC et Clang, chocs compris (`tests/determinisme.sh`, et la suite véhicules comparée à la main). Windows n'a pas été essayé.

## Conduite

Mesuré en berline : 0,75 g de côté, 3 à 5° de roulis, 20 m pour s'arrêter depuis 60 km/h. Plusieurs véhicules restent 5 à 35 % sous leur vitesse de pointe de fiche (504 : 136 pour 155 km/h ; Ratel : 69 pour 105).
Sept suspensions (`vehicule_trains.cpp`) donnent à Jolt ses ressorts, amortisseurs, barres et centres de roulis. Types DÉDUITS, chiffres DÉCLARÉS. Freiner et tourner se partagent la même prise.

## Déformation

`vehicule_souple.cpp`. Au-dessus de 3,5 m/s, la tôle cède : 72 nœuds s'enfoncent de ce que la force du choc impose, partagée entre les deux véhicules. En dessous, ou pour un blindé, Jolt règle seul un choc rigide. Un même choc ne compte de nouveau qu'après 0,15 s.

| Contre un mur à 50 km/h | Avant enfoncé de (moyenne des nœuds) |
|---|---|
| Peugeot 504, Coccinelle, Land Rover, Mercedes 1113 | 41 à 45 cm |
| Hiace | 36 cm |
| Casspir | 1 cm |

**Éjecté par le pare-brise** (idée de GTA IV, formules à nous, DÉCLARÉ) : choc de front, 11 m/s perdus au moins (certain à 19), pas de ceinture en 1987 ; l'homme de devant garde 80 % de l'élan et tombe en corps articulé. Un mur au-dessus du capot, un blindé ou un choc plus lent le laissent à bord.

Coût des conséquences, machine de développement : 0,04 ms au pire à 2 voitures, 0,15 à 0,32 ms à 10. Tick complet avec un choc entre deux voitures : 0,2 à 0,4 ms. **Pas mesuré sur un Ryzen 5 5600H.**

## Armes contre carrosserie

`wr/vehicle_panel_detach.hpp`, `vehicule_degats.cpp`. Chaque pièce a une tenue, usée selon la famille d'arme : pistolet et PM × 0,35, fusil × 1, fusil à pompe × 1,65, explosif × 3,5. Sous 45 % elle bâille, à zéro elle part (vitesse du véhicule + 4,5 m/s vers le dehors).
Portière de 504 : intacte après 12 coups de pistolet, partie au 8e coup d'AKM, au 2e coup de fusil à pompe. Vitre : un petit calibre l'étoile, le suivant la casse. Pneu : deux balles au plus. Portière partie ou ouverte : plus de protection. 32 derniers impacts gardés pour le rendu ; 48 débris au plus, le plus ancien est repris.

## Chargement en feu

`wr/cargo_fire_chain.hpp`. Fûts et explosifs prennent feu, puis sautent une seule fois après 4,5 s (moins d'une seconde si une charge explosive touche des explosifs). Ensuite :
- cartouches et marchandises sèches : intactes ; fûts, explosifs, roquettes et grenades rangées : perdus ;
- armes à feu : noircies, état réduit de 35 à 70 points, jamais sous 12 % ; elles s'enrayent davantage ;
- l'épave se fouille quand le feu est éteint. À l'atelier, 1 à 7 pièces remettent l'arme en état ; une caisse de pièces en donne 12.

Pour le rendu : `g1_vehicule_degats` (tôle noircie, flammes, fumée, zones, impacts), `g1_debris`, `g1_vehicule_deformation`, `g1_vehicule_trains`.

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

## Affichage dans le jeu natif

`natif/src/rendu_vehicules.cpp` lit `assets/vehicules/vehicules.wrvh` (107 véhicules, non versionné) : trois niveaux de détail, ouvrants, roues et fourche, volant, tôle pliée, impacts, verre, phares, incendie. Les poses sont interpolées entre deux pas de 20 Hz. Ombres du soleil à la forme du véhicule : deux cascades (`fs_ombre.sc`).

**Mains du conducteur** (`warender/src/wr_soldats_vehicules.cpp`) :
- MESURÉ sur le maillage du véhicule (`outils/blender/commandes.py`, clés `prise`) : centre, rayon et épaisseur de la jante, angle libre de branches, axe et rayon des deux poignées ; sur le maillage du soldat : épaisseur de la paume et des doigts.
- DÉCLARÉ : la prise. Quatre doigts fermés d'un même mouvement, pouce opposé (vers le haut de la jante), poignet droit. Le maillage ne règle que la fermeture jusqu'au contact.
- Les mains tournent avec le volant, puis le reprennent l'une après l'autre : jamais deux mains levées.

Contrôle à l'image : `--vehicule id,avant,côté,lacet --monter --premiere --conduire gaz côté --images n --capture f.png`.

## Limites

- Bâtiments sans ombre portée ; rétroviseurs : reflet approché (ciel, horizon, sol), pas l'image de ce qui est derrière ; pas encore d'image PNG à coller sur la carrosserie.
- Ce n'est pas BeamNG entier : hors choc la caisse est rigide, et la transmission, les bras ou les pneus ne sont pas faits de nœuds.
- Rien n'a été vérifié sur un vrai GPU, sous Windows, ni avec une vraie manette.
- Coccinelle et boîtes à gants : armes de poing seulement. Sur trois camions, la deuxième arme du rangement fixe repose sur la première.

## Hitbox : volumes de touche

Chaque véhicule porte ses `volumes`, **mesurés** sur le maillage par `outils/volumes_vehicules.py` (hors ligne) et rangés dans `coeur/data/vehicules_1987.json`. Un volume est un morceau convexe entre 21 paires de plans parallèles (mm). La coque, la tourelle, le canon, chaque chenille et chaque ouvrant sont découpés séparément, en 2 à 5 tranches là où le volume perdu baisse le plus.

- **Balles et obus** (`Parc::rayon`) : ils passent là où il n'y a pas de tôle (au-dessus du capot, à côté du nez, sous la poutre de queue). L'angle et la face de blindage se lisent dans le repère de l'ensemble touché : une tourelle tournée présente bien sa face avant à qui se trouve devant elle.
- **Tourelle, canon, portières, capot et coffre** suivent leur mouvement. Une portière ouverte arrête une balle.
- **Piétons** (`heurte`, `repousser`) : ils butent sur la vraie forme.
- **Jolt** : les engins indéformables reçoivent ces enveloppes. Les voitures gardent leurs deux boîtes, sur lesquelles l'écrasement a été calibré.
- **Roues** : des cylindres, calculés par le cœur. Rotors et hélices ne sont pas dans les volumes.

## Éclatement

`exploser` arrache des morceaux (`arracher`, bits de `arrachees`) ; chances, vitesses et masses sont DÉCLARÉES.

| Engin | Ce qui part |
|---|---|
| char, blindé à tourelle de plus de 5 t | tourelle et canon (70 % sur chenilles, 45 % sur roues) |
| avion | ailes 70 % chacune, queue 85 %, nez 50 % |
| hélicoptère | rotor toujours, queue 80 % |
| voiture, camion | portières, capot, coffre, pare-chocs, roues (aussi sur un choc violent) |

- Une aile, une queue ou un nez est la vraie caisse, taillée à une boîte (`boiteDe`) : l'emplanture vient de la largeur MESURÉE du fuselage, la coupe de la queue et du nez d'une part DÉCLARÉE de la longueur. Le shader déchire le bord.
- Volumes de touche, forme Jolt et image perdent le même morceau : une balle passe où il était.
- Au sol, un débris de 60 kg ou plus arrête les balles et les hommes. En vol, tout débris rapide blesse, selon sa masse et sa vitesse (DÉCLARÉ).
- Un avion qui roule renverse aussi les hommes ; ils passent toujours sous une aile haute.
- Limites : les ailes ne se plient pas avant de rompre ; une tôle est rigide, elle ne se tord pas en vol ; `g1_debris` : 96 × 28 valeurs, le plus ancien débris cède sa place.

### Débris

- **Forme** : les coques convexes MESURÉES de la pièce (portière, capot, coffre, pare-chocs, tourelle et canon, aile, queue, nez) ; un rotor est un moyeu et ses pales, une roue un cylindre.
- **Masse** : surface × poids au mètre carré (22 kg/m² pour une portière, 13 pour un capot, DÉCLARÉ) ou part de l'engin. L'inertie suit la forme.
- **Matière** (DÉCLARÉ) : la tôle glisse et tinte (frottement 0,45, rebond 0,32), la gomme accroche et rebondit (0,85 et 0,55), une tourelle ne rebondit presque pas.
- **Air** : à chaque pas de 1/60 s, chaque face freine selon son aire et sa vitesse. Un capot lancé à plat plane et bat ; une tourelle tombe droit.
- **Explosion** : chaque panneau part vers son dehors, et jusqu'à huit éclats de tôle, recoupés dans le vrai maillage au chargement, s'envolent avec lui.
- **Image** : poses interpolées entre deux pas du cœur ; flou de mouvement selon la vitesse et la rotation de chaque pièce, qui déborde sur le fond.
- **Contrôle** : `--essai 11 0 --delai n` arrache les pièces sans explosion ; `--sans-effets` cache la fumée et le feu ; `--sans-flou` compare.

### Braises

La carcasse rougeoie seulement dans ses creux, sous une croûte de cendre, rouge sombre à orangé. La lueur monte en 4 s, baisse quand le feu tombe, et se devine à peine en plein soleil.

## Monter et descendre par la portière

- **Quelle portière** (`Parc::porteDuSiege`) : au rang avant, la portière avant de son côté ; derrière, la portière arrière si le véhicule en a une ; sinon la plus proche. Portière avant arrachée : il n'ouvre pas celle de derrière. Avant, seule la distance comptait : l'UAZ-469 et la Peugeot 404 ouvraient la porte arrière pour le siège avant.
- **Par où passe le corps** (`Parc::passage`) : place d'attente derrière l'arc que balaie le battant, puis l'ouverture, puis le siège. Les points viennent des charnières et poignées de chaque modèle ; écarts DÉCLARÉS (48 cm du flanc, 30 cm derrière la tranche, aux deux tiers de l'ouverture). Portes coulissantes, blindés, avions : ancien trajet.
- **L'arme** : prise en main avant l'embarquement, une main la tient, l'autre ouvre puis referme. L'IA la garde, la pose au coffre ou sur un siège libre, selon le danger, la durée du trajet et si elle conduit.
- **Mesuré** (vrais personnages, clips WD2) : aucun os ne traverse le battant ouvert dans les huit cas de test (charnière devant ou derrière, gauche et droite, entrée et sortie) ; hanches à 2,1 m/s au plus (3,1 avant que le clip de sortie soit ralenti au passage du seuil, `Timing::brake`), tête inclinée de 44° au plus (69° avant). UAZ-469 et 504, trois places.
- **Refermer du dehors** (`Parc::refermer`, un geste à part : la fin des clips de sortie refermait dans le dos). Trois façons, choisies par la situation : calme et derrière le battant, il le prend par la tranche, le tire et se tourne avec lui jusqu'à faire face à la voiture ; déjà devant la tôle, il la pousse à plat en avançant ; mains prises, pressé ou en alerte, il contourne le battant et le claque de la semelle. Visé, sous le feu, ou si le joueur part, vise ou tire : la portière reste ouverte. Le battant ne bouge qu'au contact.
- **La semelle** (`Soldat::semelle`, `semellePieds`) : l'élan vient du clip WD2 `wd2_semelle`, membre par membre selon la table `KICK` (poids, jambes, dos, bras, tête) ; la poussée est une cinématique inverse : pied d'appui planté, hanches au-dessus de lui, semelle à plat sur la tôle, genou jamais bloqué. L'arme reste basse.
- **Testé** (504, UAZ, Land Rover ; gauche et droite ; main et semelle) : écart de face de 33° au plus pendant que le battant tourne, battant jamais traversé, aucun arrêt sans raison.
- **Limites** : quand la porte se referme de l'intérieur, un bout de main peut dépasser une image ; les portières coulissantes et les blindés gardent l'ancienne fermeture. Écoutilles et bennes : pas de geste, il s'assoit d'un coup.

## Tenue de route, un fichier par véhicule

`coeur/data/tenue/<id>.json` (64 engins à roues, valeurs DÉCLARÉES), dans l'esprit du `handling.dat` de GTA : hauteur et avancée du centre de masse, amortissement en compression et en détente, adhérence latérale et ce qu'il en reste en glisse, angle de dérive, répartition du freinage et de la traction, force de frein. Un champ inconnu ou hors bornes fait refuser le fichier. MESURÉ sur la 504 à 60 km/h : arrêt en 22 m, 0,85 g en virage ; pneus dégradés, 0,57 g.

## Les passants qui fuient en voiture

`coeur/src/civils_voiture.cpp`, `Foule::versVoiture` dans `warender/src/wr_foule.cpp`. Idée reprise de GTA IV ; rien n'en est extrait.

Un passant en fuite qui sait conduire (un peu plus d'un sur deux, tiré une fois pour toutes) regarde les voitures garées à moins de 26 m. Il écarte celles qui sont du côté du danger, celles où le danger serait avant lui, celles qu'un autre vise déjà. Le jeu ne lui propose que des voitures en état : civiles, vides, au bord d'une rue, portière du conducteur dégagée, ni en feu, ni à plat, ni prises par le joueur. S'il n'y en a pas, il fuit à pied comme avant.

- **À la portière.** Il contourne la caisse, puis c'est le geste importé des soldats (`Parc::entree`) : poignée, siège, portière refermée. Aucune animation n'est fabriquée. Démarreur : 1,5 s.
- **La route.** Il prend sa rue dans le sens qui l'éloigne, avec un demi-tour s'il le faut (en plusieurs fois si la rue est étroite : il voit le mur, recule en contre-braquant, repart), puis à chaque croisement la rue qui l'éloigne le plus. Il lève le pied quand les roues sont braquées ou que l'arrière décroche. Passé 160 m, il se calme et roule comme les autres.
- **S'il perd la voiture.** Volée, en feu, ou coincée plusieurs fois de suite : il ressort et court. Le voleur entre à gauche, lui sort à droite.
- **S'il est tué.** Le mort est compté une fois, la voiture finit sur son erre, on peut la reprendre. Un occupant mort, soldat ou passant, reste assis et s'affaisse ; avant, son corps passait à travers le toit.

Côté données : `Vehicule::civil` est le numéro du passant (−1 : personne) ; il n'est jamais dans `occupants`, qui ne compte que des unités. L'affichage lit `g1_civils_gestes()`, mêmes colonnes que `g1_unites_gestes()`.

Distances, délais et proportions : DÉCLARÉS. Limites : un seul passant par voiture ; une fois au volant il ne s'arrête plus de rouler, sauf s'il est chassé ; les deux-roues ne sont pas pris.

## Bras et jambes dans l'habitacle

`Parc::garniture` (`coeur/src/ouvrants.cpp`) donne la face intérieure de la portière à côté du siège, là où le battant est vraiment (colonnes 45 à 51 de `g1_unites_gestes`, `g1_civils_gestes`). `Soldat::resterDedans` (`warender/src/wr_soldats_vehicules.cpp`) s'en sert pour tous, soldats, joueur et passants, au volant ou passagers :

- **Main et pied** : ramenés du bon côté de la garniture s'ils la passent.
- **Coude et genou** : tournés autour de la ligne épaule-poignet ou hanche-cheville, du plus petit angle qui les rentre. La main ne lâche ni le tirant ni le volant. Le côté choisi est gardé jusqu'au bout.
- **Voiture très étroite** (Coccinelle, 2CV fourgonnette) : c'est l'épaule qui touche ; le buste penche vers le milieu, 13° au plus, la tête reste droite.
- **Portière ouverte** : rien n'est corrigé tant que le membre ne touche pas le battant.

Les passants posent aussi la main sur la portière qu'ils ouvrent et referment (colonnes 52 à 63), comme les soldats.

MESURÉ (test `coude`, corps `kaki_1`, portière gauche, au volant) : coude 11,6 cm au-delà de la garniture avant, 7 cm en deçà après ; 27 cm au-delà avant dans le cas Coccinelle. Épaisseur de portière (7 cm) et rayons des membres : DÉCLARÉS. Limites : la garniture est un plan, pas la forme exacte de la portière ; portières coulissantes et tourelles ne sont pas concernées. Dans la Coccinelle, un bout de chaussure dépasse encore au passage de roue avant, une fois au volant (déjà le cas avant).

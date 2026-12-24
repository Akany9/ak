# Conteneurs militaires (1987)

Huit conteneurs que l'on ouvre, vide, remplit, porte et charge dans un véhicule. Toutes les cotes, masses, durées et garnitures sont **DÉCLARÉES** : aucune dotation réelle n'est affirmée.

| Conteneur | Archétype | Ancres | Triangles (près / 12 m / 40 m) | Masse vide |
|---|---|---|---|---|
| `caisse_armes` | TopLidChest | 4 fusils à plat | 9 564 / 3 672 / 780 | 24 kg |
| `boite_munitions` | TopLidChest | 2 tas | 4 005 / 1 596 / 500 | 3,2 kg |
| `caisse_explosifs` | TopLidChest | 6 alvéoles | 5 600 / 2 136 / 442 | 7,5 kg |
| `caisse_rpg7` | TopLidChest | 1 lanceur, 4 roquettes | 9 876 / 4 068 / 1 024 | 19 kg |
| `cantine` | TopLidChest | 4 au fond, 2 sur le plateau | 8 213 / 3 392 / 834 | 13 kg |
| `casier` | HingedDoorSingle | 6 | 5 410 / 2 036 / 494 | 38 kg |
| `ratelier` | OpenShelfOrRack | 6 fusils debout | 5 052 / 1 976 / 316 | 21 kg |
| `coffre_fort` | SafeVault | 6 | 7 380 / 2 412 / 796 | 310 kg |

## Fabriquer

```bash
sh outils/blender/photos.sh photos
ARMES_PHOTOS=photos python outils/blender/conteneurs.py -- --sortie assets/conteneurs/conteneurs.wrar --fiches coeur/data/conteneurs_1987.json --blend conteneurs.blend --glb glb
```

- `volumes.py` : pièces de menuiserie et de tôlerie, trois niveaux de détail construits exprès (chanfreins, rivets et inscriptions au premier seulement). `conteneurs.py` : les modèles. `garnitures.py` : ce qu'ils renferment, par camp, et où on les trouve.
- `conteneurs.wrar` a le format des armes (WRAR v2). Pièce 0 : la boîte ; 1 : le couvercle ou la porte ; 2 : le plateau de la cantine. 512², BC1/BC5/BC4, avec mips.
- Dans le `.blend`, la propriété `ouverture` (0 à 1) de `<id>_corps` ouvre le couvercle. Les empties `loot_anchor_01` à `loot_anchor_06` y sont suivis du nom du conteneur, car Blender n'accepte pas deux objets du même nom ; dans chaque `.glb`, le nom est exact.
- Ancre : position, `avant` (canon), `haut`, et `appui`, qui dit quel point du contenu vient dessus (−1 bas, 0 milieu, 1 haut ; 2 : axe du canon).

## Affichage

`rendu_conteneurs.cpp`. La boîte se dessine jusqu'à 220 m. Le contenu n'est envoyé que si l'ouverture dépasse 0,05 (ou sur un râtelier) et à moins de 45 m ; les armes sont celles d'`armes.wrar`, dans les mêmes lots que celles des soldats. Les cartouches ne sont jamais modélisées une à une : un seul maillage par tas, `ammo_stack_full` (plus de 66 %), `_half`, `_low` (moins de 33 %), et de même `ammo_belt_*` pour les bandes.

Contrôle visuel : `g1_natif --scenario frontiere_1987 --conteneurs 1` (Est), `2` (Ouest), `-1` (fermés).

## Jeu

`coeur/src/conteneurs.cpp`, appelé seulement si l'hôte a donné le catalogue (`g1_catalogue_conteneurs`) avant `g1_load`. Rien n'apparaît avant 1965.

| Touche | Geste |
|---|---|
| U | ouvrir, fermer (coffre-fort d'un autre camp : 5 s pour forcer la serrure) |
| E | prendre ce que montre la caméra : 0,7 s au râtelier, 1,2 s dans une caisse |
| Y | déposer l'arme en main |
| B | porter, poser ; derrière un véhicule, charger au coffre ou dans la benne ; à côté, poser sur un siège passager ; les mains vides, décharger |

- En caisse, une arme n'est pas chargée et a deux chargeurs à côté ; au râtelier ou au casier, elle est prête.
- On porte jusqu'à 45 kg, plus lentement et sans pouvoir tirer. Coffre-fort et casier se font glisser dans un véhicule tout proche (8 s).
- Coffre et benne : largeur, longueur, hauteur et charge utile comptent. Siège : un petit conteneur sur un siège, un long sur toute la banquette arrière ; la place est alors refusée aux passagers. Véhicule détruit : chargement perdu.
- Barrage : arme, munitions ou explosifs trouvés dans un conteneur font tomber la couverture. Fouiller chez les autres sous les yeux d'un garde rend suspect.
- Emplacement : contre les murs des salles si le bâtiment s'ouvre, contre sa façade sinon. Le tirage est séparé de celui de la partie.

## Les soldats de l'IA

`coeur/src/ia_conteneurs.cpp`, avec l'IA `"wr"` seulement. Distances et durées **DÉCLARÉES**.

- **Se servir** : moins de deux chargeurs, plus d'arme utilisable, blessé sans soins, sans grenade ou sans roquette, un homme va à la caisse la plus proche (30 m, 60 m à sec), chez les siens, chez un allié ou chez l'ennemi. S'il prend une arme, il laisse la sienne à la place. Une caisse à portée passe avant le ravitaillement d'office ; à sec sous le feu, l'ancien reste.
- **Voler la caisse entière** : jusqu'à 45 kg, à une faction en guerre ou à personne. Portée à bras jusqu'à la base la plus proche, ou chargée dans un véhicule de son camp s'il est plus près. Elle change de camp à l'arrivée.
- **Voler le contenu** : caisse trop lourde (coffre-fort forcé en 5 s, casier, râtelier) ou presque vide. Sac de 4 cases et 20 kg. À la base, les armes vont dans les places libres des conteneurs, les cartouches au stock du bâtiment, l'argent au trésor.
- **Dans un véhicule** : coffre, benne et siège, s'il est arrêté et sans personne à bord.
- **Coup de main** : une fois toutes les 150 s au plus par faction, un ou deux hommes d'une escouade d'au moins quatre, au calme, vont jusqu'à 900 m. Il faut une caisse avec un garde au plus à 60 m, et un chemin que ni hommes ni blindés ne tiennent. Simplification : l'IA connaît ces positions sans les avoir repérées.
- Un ennemi en vue ou une blessure, et la caisse tombe où elle est ; les siens peuvent venir la rechercher. Voleur abattu : son sac se fouille avec E, une chose à la fois.
- Le chef d'escouade, les rondes et les hommes sous les ordres du joueur ne volent pas. Deux voleurs au plus par escouade.
- Un bâtiment capturé l'est avec ses caisses.

## Porter à bras, à l'écran

`Soldat::pas` (warender) reçoit les dimensions de la caisse et rend sa matrice (`Pieces::caisseM`). Gestes **DÉCLARÉS**, aucun clip local ne les montre.

- Moins de 0,95 m de large : une main sous chaque bout. Au-delà : les deux paumes dessous.
- **Mains à plat** (`plaquer`) : portée par-dessous, la caisse repose sur des mains ouvertes, 11 cm vers l'intérieur. Calcul en direct, sans rayon ni pose toute faite : distance signée à la boîte, six pas de dichotomie par phalange, longueurs et épaisseurs MESURÉES de ce corps, 14° au plus hors du plan de la paume (DÉCLARÉ). Le pouce va à la face la plus proche. Dix fois par seconde, environ 0,04 ms par main (MESURÉ). Plus de 20 kg : la pulpe s'écrase 2 mm de plus.
- Caisse posée, il recule la pointe du pied avant devant elle avant d'épauler, et le bassin recule de moitié : le dos reste droit.
- Le tronc fait contrepoids (voir ARMES_ET_VISEE, « Le dos et le bassin »).
- La caisse suit le bassin (pas, accroupissement), jamais plus bas que n'atteignent les bras du modèle ; le dos se redresse, l'arme passe à l'épaule par sa bretelle (`docs/ARMES_ET_VISEE.md`).
- Ramasser et poser : le geste suit une table de fondus, `warender/include/wr/lift_blend.hpp`. Une ligne par poids (5, 20, 45 kg, interpolées), une colonne par partie du corps : hanches, dos, tête, chaque main, caisse, pas, cambrure.
  - Aucune partie ne va à vitesse constante : profil à secousse minimale (Flash et Hogan, 1985), vitesse en cloche, nulle aux deux bouts, avec un pic plus tôt ou plus tard selon la table.
  - Ordre : le regard, puis les hanches et les bras, la main droite un peu avant la gauche. Un pied avance, l'autre talon se lève. Lourd : il s'installe plus bas, pousse des jambes, redresse le dos ensuite, se cambre puis se tasse.
  - **Il se prépare d'abord** (`Conteneurs::appreter`) : il range son arme, se place à 36 cm du grand côté libre le plus proche (DÉCLARÉ) et s'y tourne, à vitesse en cloche. Au calme, environ 1,6 s avec un fusil ; rien s'il a les mains libres et qu'il est en place. Ensuite seulement il se baisse.
  - **La caisse attend les deux mains** : elle reste à sa vraie place au sol, de travers s'il le faut, jusqu'à ce que les paumes la tiennent (`LIFT_GRIP`) ; il la redresse contre lui en la levant. Le pied avant s'arrête devant elle.
  - Durée du geste seul, comptée par la simulation (DÉCLARÉE) : prendre 1,3 s plus 0,025 s par kg, poser 1 s plus 0,012 s par kg. Il finit de se rétablir après, plus vite s'il marche ou tire. Coupé en route, il repart d'où il est. Lâchée sous le feu, elle tombe sans geste.
  - Instants DÉCLARÉS, réglés à l'œil : aucune capture de mouvement.
- Le joueur se tourne vers la caisse qu'il ramasse, puis elle suit son regard ; en vue subjective, l'œil descend avec la tête.
- Même pose pour le joueur : en vue subjective, il voit la caisse et ses mains en baissant les yeux.
- **Charger dans un véhicule, en sortir** (`LOAD_BLEND`, `UNLOAD_BLEND`) : l'homme va au bord du coffre, de la benne ou de la portière, en face de la place de la caisse, et se tourne vers elle. Pour charger, il l'amène d'abord à hauteur, puis l'avance par-dessus le rebord et la pousse ; pour décharger, il la saisit au bord, la tire à lui, puis la prend contre sa poitrine. Plus le plancher est haut, moins il se baisse (tête à 71, 84 et 96 % de sa hauteur pour 0,45, 0,65 et 1,25 m). Le plancher est celui mesuré sur chaque modèle (`outils/blender/coffres.py`). Même geste pour l'IA.
- Durée : 1,9 s + 0,02 s par kg (DÉCLARÉ). Le hayon se referme 1,2 s après, quand il s'est relevé.
- `g1_unites`, champs 53 à 57 : où (0 sol, 1 coffre ou benne, 2 siège), point du bord où passe la caisse, cap de l'homme.
- `g1_unites`, champ 47 : rang de la caisse portée + 1 ; 50 : avancement du geste (0,001 : il se prépare ; de 0,01 à 1, il ramasse ; négatif, il repose) ; 51 : rang + 1 de cette caisse ; 52 : durée du geste, préparation non comprise, s.
- `wr_soldats_test` : paumes à moins de 5 cm des cinq caisses portables, sans y entrer de plus de 2 cm, poignets dans leurs limites, sans à-coup.

- **Prise en main** : la caisse reste devant les genoux tant qu'elle est basse. Les mains arrivent ouvertes, écartées des faces de 17 cm, puis se referment dessus.

## Limites

- L'hôte `natif` n'affiche pas les véhicules : on y voit l'homme et la caisse, pas la voiture. Le film du geste a été tourné avec un affichage provisoire, hors du dépôt, sur les modèles sortis d'`outils/blender/vehicules.py`.
- Dans `frontiere_1987`, aucun bâtiment ne s'ouvre : les conteneurs sont tous contre les façades. Il faut `"interieur"` sur les structures, et la caserne (50 m) dépasse la taille permise (40 m).
- Les balles traversent les conteneurs, les explosifs n'explosent pas quand on tire dessus.
- Un voleur qui sort de la zone détaillée (350 m autour du joueur, ou près d'un combat) pose sa caisse. Les civils ne volent pas. L'IA charge un camion mais ne le conduit pas pour autant jusqu'à la base.
- Au treuil (coffre-fort, casier, 8 s), personne ne porte la caisse : pas de geste.
- Dans un break à trois rangs, la caisse prend la place du dernier.
- Un hayon levé peut effleurer la tête de l'homme : rien ne l'en écarte.
- Ni boutique ni marché noir : écartés à la demande de l'auteur.

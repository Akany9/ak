# Corps à corps, collisions entre hommes, flou des membres

## Les coups touchent
Les gestes sont de vrais clips à deux (`wr/melee.hpp`), jamais redessinés. L'affichage les ajuste au corps d'en face, dans `warender/src/wr_soldats_coups.cpp` :
- **Placement** : les deux hommes rejoignent leur place dans la scène en 0,32 s, en deux pas posés, élan puis freinage.
- **Contact** : à l'instant du coup (`STRIKES`, MESURÉ sur les clips), les jointures arrivent à la surface du corps de l'autre, avec ses mesures à lui. L'écart se répartit : buste (0,26 rad au plus), bassin s'il manque de la longueur, clavicule, bras, puis flexion du poignet (20° au plus). Les pieds restent posés, la tête garde son regard.
- **Traversée interdite** : une main s'arrête du côté par où elle arrive ; elle ne ressort pas de l'autre côté du cou.
- **Poignet d'abord** : s'il touche avant les jointures, la main glisse le long du corps jusqu'à l'endroit où les deux portent, 10 cm au plus (DÉCLARÉ).
- **Arme** : lâchée, elle glisse par le flanc droit jusqu'au dos en 0,34 s.
- **Arme de la victime** : à la bretelle, en train d'y passer, en main, ou deux armes à la fois, elle reste sur le corps pendant toute la scène et après la mort. Deux armes longues se croisent dans le dos. Test : `armeVictime`.

MESURÉ sur les corps du jeu, à plat et avec 25 cm de dénivelé : jointures à 0,1 à 2 cm de la surface en général, 2,3 cm au pire (geste 3, sur une pente) ; une main entre de 1,6 cm au plus.

## L'attaquant vient au contact
`coeur/src/corps_a_corps.cpp` : parti de trop loin, l'attaquant court le reste du chemin (4 m/s, DÉCLARÉ) et la scène commence quand il arrive. L'autre ne glisse pas.

## Collisions entre hommes
`Monde::separer`, `coeur/src/combat.cpp`, pour l'IA comme pour le joueur, déterministe :
- 0,50 m d'axe en axe ; en foule serrée contre un mur, on descend à 0,37 m (MESURÉ).
- Ils se voient venir à 0,7 s et se décalent avant de se croiser ; un ennemi, au dernier moment. Le joueur garde sa trajectoire, c'est l'autre qui s'écarte.
- Un homme à couvert, couché, à une porte ou au corps à corps ne bouge pas : l'autre le contourne.
- Personne n'est poussé dans un mur, dans l'eau ni hors d'un pont.

Les morts et les hommes à bord d'un véhicule n'ont pas de collision. Les corps à terre se traversent encore.

## Flou de mouvement des membres
Avant-bras et jambes qui vont 2,2 m/s plus vite que le bassin laissent une traînée légère (60 % de leur vitesse, DÉCLARÉ), à moins de 18 m, dix membres au plus par image.
- F9, ou la case « flou de mouvement » : coupe tout le flou. Case « flou des membres » ou `--sans-flou-membres` : coupe seulement celui-là. `--sans-flou` : tout, au lancement.

Tests : `coups` dans `warender/tests/wr_soldats_test.cpp`, `coeur/tests/test_collisions.cpp`.

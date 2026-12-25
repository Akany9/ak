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

## Un coup ne porte que s'il touche
Coups de poing (geste 1, 2, 3) : la victime reste libre jusqu'à l'instant du coup. Le cœur regarde alors si le poing arrive sur elle (`atteint`, `strikes_free`).
- **Touchée** : elle encaisse. Si le coup est le dernier, son corps devient mou et part du point touché.
- **Hors de portée** : rien. Pas d'animation, pas de dégâts ; le poing passe dans le vide et l'attaquant met 0,35 s à se reprendre, puis 1 s avant de recommencer (DÉCLARÉ).
- **L'IA esquive** : 0,30 s avant le coup, si elle le voit venir, elle peut reculer de 0,35 s à 2,6 m/s (70 % au plus, DÉCLARÉ). Le joueur esquive en s'éloignant.
- **Étranglement et repoussée** restent des scènes à deux : l'un tient l'autre du début à la fin.

## Corps mous (ragdoll)
`natif/src/ragdoll.cpp`, avec Jolt, à 120 pas par seconde. C'est de l'affichage : rien n'en revient à la simulation, qui reste déterministe.
- **Quand** : à la mort (balle, poing, souffle, véhicule, hémorragie) à moins de 70 m du joueur, et quand un véhicule ou un souffle renverse un vivant. Au-delà de 70 m, les clips de mort servent encore.
- **D'où part la chute** : le cœur donne le point de contact, la direction et l'élan du coup fatal (`Unite::Coup`). Une balle dans la tête coupe tous les muscles ; dans le corps, les jambes tiennent encore un instant ; dans la jambe, c'est elle qui cède. Une voiture fauche ce qui est sous le haut de son capot. L'élan d'une balle est multiplié par 14 pour que la chute se lise (DÉCLARÉ) : une vraie balle pousse très peu.
- **Anatomie** : 16 segments aux masses de Winter (85 kg), enveloppes tirées du corps affiché. Genoux et coudes sont des charnières à sens unique, 136° au plus ; les autres articulations ont les amplitudes d'un adulte (DÉCLARÉ).
- **Arme** : lâchée, elle tombe à part et ne pousse pas les corps. Un vivant renversé garde la sienne.
- **Un vivant renversé** : la face posée au sol choisit son relèvement parmi les vrais clips de Watch Dogs 2 (`getup.hpp`, `releveur.hpp`, liste dans `warender/data/wr_wd2_releve.json`). Le corps physique rejoint la pose de départ du clip, puis le clip joue en entier.
- **Il se défend en tombant** (`reflexes.hpp`) : il raidit ses muscles, fait des pas pour se rattraper, tend les mains vers le sol, se tient là où il est touché, puis lâche. Un coup mortel à la tête coupe tout.
- **Poids et IMC** (`body_build.hpp`) : la masse et la part de graisse viennent du tour de taille du modèle ; un homme lourd plie moins, bouge moins vite et se rattrape moins bien. Le cœur, lui, tire une corpulence moyenne de l'identifiant (il ne connaît pas le modèle) : l'écart est une limite connue.
- **Coup non mortel** (`hit_reaction.hpp`) : la partie touchée part dans le sens de la balle par ressorts, les pieds restent en place. Les calques additifs du jeu ne sont pas lus : leur codage n'est pas établi.
- **Limites** : 24 corps en mouvement à la fois, 256 gardés. Le cœur place le corps à terre d'après une table mesurée (`fallen.hpp`) : elle peut différer du corps affiché d'environ 0,2 m, davantage après un choc avec une voiture.
- **Bousculé** à faible vitesse : il recule de deux ou trois pas ; il n'y a pas de clip dédié dans les données.

MESURÉ (`g1_test_ragdoll assets/personnages`, neuf corps, sept coups, quatre chutes dont on se relève) : ni genou ni coude à l'envers, 3,1 cm d'écart au plus aux articulations, 4,8 cm au plus dans le sol.

## Collisions entre hommes
`Monde::separer`, `coeur/src/combat.cpp`, pour l'IA comme pour le joueur, déterministe :
- 0,50 m d'axe en axe ; en foule serrée contre un mur, on descend à 0,37 m (MESURÉ).
- Ils se voient venir à 0,7 s et se décalent avant de se croiser ; un ennemi, au dernier moment. Le joueur garde sa trajectoire, c'est l'autre qui s'écarte.
- Un homme à couvert, couché, à une porte ou au corps à corps ne bouge pas : l'autre le contourne.
- Personne n'est poussé dans un mur, dans l'eau ni hors d'un pont.

Les hommes à bord d'un véhicule n'ont pas de collision.

## Corps à terre
Le cœur sait où gisent la tête, le bassin et les pieds de chaque mort (`warender/include/wr/fallen.hpp`). On contourne un corps si l'écart est petit ; sinon on l'enjambe, à 4,9 m/s au plus, et l'affichage lève chaque pied au-dessus des membres vus à l'écran.

## Flou de mouvement des membres
Avant-bras et jambes qui vont 2,2 m/s plus vite que le bassin laissent une traînée légère (60 % de leur vitesse, DÉCLARÉ), à moins de 18 m, dix membres au plus par image.
- F9, ou la case « flou de mouvement » : coupe tout le flou. Case « flou des membres » ou `--sans-flou-membres` : coupe seulement celui-là. `--sans-flou` : tout, au lancement.

Tests : `coups` dans `warender/tests/wr_soldats_test.cpp`, `coeur/tests/test_collisions.cpp`.

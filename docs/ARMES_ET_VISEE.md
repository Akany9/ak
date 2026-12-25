# Armes, visée et image

Prototype privé. Les profils viennent de manuels et de documents publics : ils servent à la **silhouette et aux cotes extérieures** des modèles du jeu, pas à fabriquer quoi que ce soit.

![Planche des modèles](captures/armes_planche.jpg)

![Lunettes](captures/lunettes.jpg)

## Modèles (`outils/blender/`)

93 modèles : 58 armes et lanceurs, 6 lunettes, 4 grenades, 5 étuis, 17 cartouches, 3 lames-chargeurs. Chacun est écrit par une recette (`arsenal.py`), habillé de détails et d'inscriptions (`details_armes.py`), puis cuit en trois niveaux de détail dans `assets/armes/armes.wrar`.

```sh
sh outils/blender/photos.sh photos                    # matières CC0
ARMES_PHOTOS=photos python outils/blender/armes.py -- --sortie assets/armes/armes.wrar --blend armes.blend     # avec le module bpy
# ou, sans les photographies (certaines ne sont plus en ligne), en reprenant les matières déjà faites :
python outils/blender/armes.py -- --processus 4 --matieres ancien.wrar --matieres-blend ancien.blend --sortie assets/armes/armes.wrar --blend armes.blend
```

**Budget de triangles, DÉCLARÉ** (aucun document du projet n'en fixe) : `BUDGET` dans `armes.py`, vérifié à la fabrication pour le niveau 0.

| | niveau 0 (moins de 12 m) | niveau 1 (12 à 40 m) | niveau 2 |
|---|---|---|---|
| armes longues, mitrailleuses, lanceurs | 20 000 | 3 000 | 1 000 |
| armes de poing, lunettes, grenades, étuis, cartouches, lames | 12 000 | 2 000 | 600 |

MESURÉ sur le fichier livré : 704 735 triangles au niveau 0 pour les 93 modèles, 122 841 au niveau 1, 35 061 au niveau 2 ; une cartouche de fusil ou de pistolet en fait 304, puis 60 ; 20 948 sommets au plus par pièce (limite du format : 65 535).

**Sketchfab** a servi de référence visuelle (vignettes publiques) et d'ordre de grandeur, jamais de source de maillage : par exemple [AKM de kennethtzh](https://sketchfab.com/3d-models/none-8b6ce77441f8446786e0680d61d327db) (16 231 faces) et [Kar98k de dsamuta](https://sketchfab.com/3d-models/none-e88c90c8e203401fa28e8f4ef03e657f) (10 699 faces). Les pièces ajoutées d'après ces vues (`affiner`, `equiper` dans `arsenal.py`) sont DÉCLARÉES.

Dans le `.blend`, chaque arme a sa collection ; ses niveaux 1 et 2 sont dans des sous-collections masquées.

`diesel.py` et `graw.py` lisent les maillages de Ghost Recon pour comparaison ; ils ne servent pas aux modèles livrés, et rien de ces maillages n'est versionné.

| Document | Sert à |
|---|---|
| FSTC-CS-07-35-66, DIA DST-1110H-163-76 | armes légères de l'Est : profils et cotes |
| FM 100-2-3, OPFOR Worldwide Equipment Guide 1999 | SVD avec PSO-1, RPG-7V |
| TM-E 30-451 (1945) | armes allemandes, grenade à manche 24 |
| TM 43-0001-29, FM 23-30 (1969) | M67 (2,5 po de diamètre, 3,53 po), Mk 2 (2,25 po, 4,5 po), allumeurs |
| manuels M1911A1, M1, M1 Carbine, BAR, M60, M79, M72, notice Remington 870 | armes américaines |

**Écart mesuré** (avant la reprise des détails, non remesuré depuis) entre silhouette et document (surface hors profil, %) : Type 56 5,2 · AKM 5,4 · vz. 58 4,2 · SKS 6,0 · Mosin M44 6,9 · AK-74 7,3 · AKMS 7,6 · Mosin 91/30 8,7 · SVD 9,2 · DP-28 9,3 · RPD 12,6 · Makarov 14,0 · PKM 16,1. Le TT-33 (36 %) n'est pas une mesure exploitable.

**DÉCLARÉ, sans dessin officiel retrouvé** : F-1, PGO-7, SUIT, Hensoldt, ZF39, lunette de chasse, SS77, Webley, M20 et M9 (bazooka), Carl Gustaf, RPG-2, M16A2, fusils à canons juxtaposés, fusil de chasse, Thompson, SA-7. Pour la Sten, un croquis seulement.

**Matières CC0** : Poly Haven (`walnut_veneer_02`, `brown_leather`), ambientCG (Metal007, 009, 027, 038, 046B, Wood066, Plastic006, Rust004, Fabric019, PaintedMetal004, Scratches003, Fingerprints002).

`fs_arme.sc` éclaire en PBR (GGX, métal, rugosité, occlusion). L'usure de l'arme dans le cœur (0 à 1) met le métal à nu sur les arêtes, puis la rouille et la crasse ; les verres ont un reflet antireflet violet ou vert.

## Pièces mobiles

Culasse qui recule, verrou manœuvré après le coup, chargeur retiré et porté par la main, roquette absente quand le tube est vide, douilles éjectées qui rebondissent, arme au dos avec sangle simulée (14 points, moins de 25 m). La sangle suit l'épaule et la poitrine, avec un peu de retard.

## Mettre l'arme à l'épaule, l'en reprendre

Table de fondus `warender/include/wr/sling_blend.hpp`, la même pour le joueur et pour l'IA. Une ligne par poids (2,8, 4,2, 9,5 kg, interpolées), une colonne par partie : arme, main droite, main gauche, bretelle, buste, épaule, tête.

- **Le geste** : la tête s'efface, la main droite mène l'arme par le flanc droit, canon en l'air ; la gauche prend la bretelle dans la paume, la lève devant le visage, la passe par-dessus la tête, la pose sur l'épaule opposée, puis la tire sur la poitrine. À l'écran 1,5 s pour la mettre et autant pour l'enlever (4,2 kg, DÉCLARÉ) ; le cœur garde ses propres durées. La droite glisse de la poignée à la crosse, pousse l'arme dans le dos et ne lâche qu'une fois l'arme arrivée : elle ne pivote jamais seule. Pour la reprendre, l'inverse : la main droite tient la crosse avant que l'arme bouge. Exception : vers l'arme de poing, elle lâche plus tôt pour dégainer.
- **Vitesse** : en cloche sur chaque trajet (secousse minimale), jamais constante. Lourde, l'arme part tard, après un élan du buste dans l'autre sens ; l'homme se tasse quand elle arrive.
- **Circonstances**, qui se composent (`style_of`) : au calme × 1,25 ; sous le feu × 0,8, plus bas et plus brusque ; en courant × 1,12 ; accroupi × 1,08 ; couché × 1,35, la bretelle rase la tête. Poids : × 0,94 à 2,8 kg, × 1,24 à 9,5 kg.
- **Durée du cœur** : `Monde::dureeChange` applique ces facteurs au changement d'arme (1,2 s, 0,75 s avec bretelle rapide, 0,55 s pour l'arme de poing). L'homme est donc réellement plus lent ou plus vif, pas seulement à l'écran.
- **Deux armes longues** : la première est sur l'épaule quand il va chercher la seconde. **Arme de poing** : la main droite dégaine pendant que la gauche finit de passer le fusil.
- **Caisse** : le geste se presse pour être fini quand les mains arrivent aux poignées ; après la pose, il attend que les mains soient libres. Tirer, recharger ou lancer le hâte.
- **Coupé en route**, il repart de là où est l'arme.
- **Corps** : les clips avec et sans arme en main ne tiennent pas le corps pareil ; bassin, dos et jambes passent de l'un à l'autre en 0,35 s, avec les bras (`Soldat::changerCorps`). Accroupi sans arme en main, il garde l'accroupi du soldat ; seul le civil qui a peur se recroqueville.
- **Départs et arrêts** : sept clips PES et leur miroir (EXTRAITS ; `g1_cuire_soldats --passages mouvements.wrmv clips_jeu.json anim_clips.bin` les ajoute à un fichier existant, `--pes` les inclut).
  - L'image suit la **distance** : parcourue au départ, restante à l'arrêt. Le clip, son miroir et l'instant sont ceux où les pieds sont déjà à peu près à la même place et vont du même côté.
  - Le bassin est relevé à la cuisson quand une cheville passait sous le sol (jusqu'à 11 cm sur l'arrêt de course). Ralentir sans s'arrêter annule l'arrêt. Arrêté, un pied trop loin se lève et fait un petit pas, l'un après l'autre.
  - MESURÉ : le glissement du pied d'appui baisse d'un tiers sur l'ensemble (9,9 contre 14,9 m sur 24 essais), 23 cm au pire sur un départ de course, car la simulation accélère plus fort (9 m/s²) que l'acteur.
  - **En se tournant** (45, 90, 135, 180°, au pas et en course ; huit clips et leur miroir, EXTRAITS, nommés `pes_pivot_*`) : pendant le pivot, le clip mène le cap affiché, le regard et les épaules passent devant. Le cœur, lui, ne change pas : c'est l'affichage qui prend jusqu'à 0,4 s (0,67 s au pas) à rejoindre son cap.
  - Pas de pivot s'il vise, tire, lance, porte une caisse, ou part de côté : le cap du jeu est alors suivi tout de suite. S'il change d'avis en route, il se retourne à 18 rad/s au plus (DÉCLARÉ).
  - **Se tourner sur place** (`tourner_`, `verrouiller`) : élan, vitesse en cloche, freinage jusqu'à l'arrêt ; la tête part, puis la poitrine et les clavicules, puis le bassin, chacun dans ses limites ; les pieds font de petits pas, jamais les deux à la fois, et le bassin passe au-dessus de celui qui porte. À l'arme, un petit écart se prend par le buste seul. 9 rad/s au plus quand un clip mène (DÉCLARÉ). MESURÉ sur `kaki_1` : le bassin tourne au plus à 274 °/s sur place (2 809 avant), le dos se tord de 34° au plus, le cou de 44°. En vue subjective le cap suit la souris sans retard.
  - **Escaliers** (`warender/src/wr_soldats_marches.cpp`) : aucun jeu ouvert n'a de clip de montée marche par marche ; le pas est calculé. Le cœur donne la volée (`g1_marches`), le pied se pose au milieu d'une vraie marche, une à la fois au pas, deux en courant ; tout suit la distance parcourue, pas le temps. Le cœur y limite l'allure à 0,8, 1,6 et 2,0 m/s à l'horizontale (DÉCLARÉ). MESURÉ : pied posé immobile, semelle à moins de 6 mm de la marche. Limite : sans arme, le balancement des bras ne suit pas encore les pieds.
  - **Petits déplacements** : si l'élan ne vient pas, le clip de départ est abandonné (mené par la distance, il restait figé, penché) ; à l'arrêt, un pied puis l'autre reviennent sous le bassin.
  - **Portes de bâtiment** : au pas, il freine à longueur de bras et ouvre à la poignée ; à plus de 2,8 m/s il l'enfonce de l'épaule. Le joueur qui la referme se retourne et s'en approche seul, tant qu'il ne touche à rien.
  - **Canon devant un mur** (`etroit_`, `epauler`, `Monde::libreDevant`) : le cœur mesure la place libre devant lui (2,6 m au plus) ; quand elle manque pour cette arme, il cesse de viser et passe le fusil en travers de la poitrine, canon en haut à gauche, puis vise de nouveau dès que la place revient. Le joueur ne peut pas tirer à moins de 0,85 m d'un mur (0,55 m au pistolet, DÉCLARÉ). MESURÉ au Kar98k, à 0,36 m du mur : canon 9 cm devant au pire.
  - **Course mains vides** : clips PES du corps entier (`pes_avant_2` à `4`) ; le trot tactique sous un buste de fuyard faisait le « canard ». Les bras devancent les pieds de 45 à 61° de foulée dans ces captures (MESURÉ) : c'est le mouvement réel. Arme en main, le buste ne penche pas au-delà de 25° (`limiterPenche`). Dans l'escalier, chaque bras suit le pied opposé.
  - MESURÉ : pendant le pivot le pied d'appui glisse deux fois moins (9,5 contre 18,5 m sur 48 départs).
  - **Demi-tours lancés** (au-delà de 112°, à plus de 1,8 m/s ; six clips `pes_volte_*` et leur miroir, EXTRAITS) : le cœur freine puis repart à accélération constante ; l'image suit la distance au point où il rebrousse, restante puis parcourue. Il freine d'abord dans sa foulée, et entre dans le clip quand ses pieds concordent.
  - Quand le regard se détourne en pleine course, le cap affiché attend 0,11 s au plus (DÉCLARÉ) pour savoir si c'est un demi-tour. Visée, tir, caisse, accroupi, repli face à l'ennemi ou arrêt : jamais de demi-tour.
  - MESURÉ sur 64 demi-tours : 0,2 m parcouru à reculons contre 14,2 ; le pied d'appui glisse de 17 % de moins (il en reste à l'entrée du clip et à la reprise de la course).
  - **Virages lancés** (55 à 112°, à plus de 1,8 m/s ; quatre clips `pes_virage_*` à 90° et leur miroir, EXTRAITS) : même mécanique, calée sur la mi-virage par la longueur de l'arc. Le pied d'appui peut tomber jusqu'à 1 m avant ou après la mi-virage (DÉCLARÉ), là où ses pieds concordent. Un changement franc seulement : une courbe douce garde la foulée.
  - MESURÉ sur 80 virages : glissement réduit de 15 % (110° nettement, 70° presque rien), main 0,085 m par image contre 0,205. Les clips à 45° ont été essayés puis retirés : ils patinaient deux fois plus que la foulée normale à 5,4 m/s.
  - Pas faits : rotations sur place (les clips existent), virages et demi-tours au pas, départs de côté et en arrière (foulée recalée seulement).
- **Pieds qui ne glissent plus** (`Soldat::verrouiller`) : les mesures ci-dessus, faites avant, comptaient des pieds à 6 cm du sol ; celles-ci ne comptent que la semelle à moins de 2 cm.
  - Hybride : virages de 55° et plus, demi-tours, départs et arrêts restent des clips PES ; la ligne droite et les courbes douces gardent les foulées Watch Dogs 2 (filmées aux vitesses du jeu), corrigées par le calcul.
  - Le verrou tient la **semelle** (talon, puis avant du pied quand le talon se lève), la cheville roule au-dessus. Il lâche au-delà de 0,28 m plus 2 cm par m/s, à l'échelle du corps, ou quand la jambe ne suffit plus ; relâchement en 0,07 s de demi-vie (0,045 essayé : plus de glisse). Le pied qui repasse devant garde 3,5 cm sous lui (DÉCLARÉS).
  - Au chargement, chaque foulée est relevée ou baissée pour que son pied d'appui soit au sol (`leve`, 0 à 5 cm), et sa cadence suit la vitesse réelle de ce pied (`appui`, 0,92 à 1,09 de la vitesse annoncée) et l'échelle du corps (MESURÉS).
  - En pente : chaque pied suit le terrain (`EntreeSoldat::pente`), le bassin descend de 0,35 m au plus, la semelle s'incline de 32° au plus. À plat sur un plancher : la pente vaut zéro si le personnage n'est pas sur le terrain.
  - Civil en fuite : dans son clip la vitesse du pied posé saute toutes les 4 images ; il garde ses bras et prend les jambes des vrais clips de trot et de course du soldat.
  - MESURÉ, ancien code contre nouveau, même mesure : ligne droite 1,82 contre 0,10 m/s en moyenne sur 8 allures (trot 3,53 contre 0,06) ; départs et arrêts 12,6 contre 5,3 m ; départs en tournant 9,4 contre 5,1 m ; demi-tours 61 contre 9 m ; virages 80 contre 22 m. Pente de 20° : 0,1 m/s au trot, 0,7 au pire, au sprint en montée.
  - Restent : le virage PES glisse un peu plus que la foulée tenue seule (22 contre 18 m), gardé pour son mouvement ; chaussure rigide, sans pli des orteils ; pas de marches ni de trottoirs.
  - Panneau « Animation » : pied tenu ou libre, écart, foulée, pente, bassin, clip en cours, et quatre réglages.
- La sangle simulée est la même des mains au dos ; la main gauche la tient (`Pieces::passe`, `tient`, `mainM`).

Toutes les valeurs sont DÉCLARÉES : aucun clip local ne montre ce geste. Quand une arme est au dos, il remplace les clips « ranger » et « sortir » de GRAW 2. Contrôle sur les vrais personnages, en local : `wr_soldats_test assets/personnages`. Limite : pendant un échange, les deux armes se recouvrent un instant dans le dos.

## Tenir l'arme, d'après les maillages

`warender/include/wr/weapon_grip.hpp`, `src/wr_prises.cpp`. Pour chaque arme et chaque corps, les mains sont posées par la mesure :

- **Arme** : poignée ou col de crosse, queue de détente, fût (et la plage où la main peut glisser), plaque de couche, boîte du chargeur, tous MESURÉS sur les triangles.
- **Main** : la paume avance jusqu'à la surface, puis chaque doigt se plie jusqu'à la toucher. L'index est allongé contre le pontet et n'entre sur la détente que pour tirer.
- **Main gauche** : trois façons de prendre le fût (en joue, en marchant, au repos), EXTRAITES de Watch Dogs 2, mélangées selon d'où vient l'avant-bras.
- **Épaule** : la plaque de couche se cale dans le creux de l'épaule, l'arme monte vers l'œil, le cou ne fait que le reste.
- **Au repos** : arme basse, crosse près de l'épaule droite, canon vers le bas à gauche, coudes tombants (« low ready » de FM 3-22.9, angles exacts DÉCLARÉS).
- **Coût** : une fraction de seconde par couple arme et corps, dans un fil à part (`RenduPersos::prise`). En attendant, l'ancienne tenue sert.

## Recharger, cartouche par cartouche

`warender/include/wr/reload_plan.hpp` : un plan de gestes par type de magasin. Lame-chargeur, clip du Garand, cartouches à l'unité, magasin tubulaire, canons basculants, barillet. Le compte est celui des munitions du cœur : on met ce qui manque. Les armes à chargeur amovible gardent les clips de GRAW 2 ; la main y est recalée sur la boîte réelle du chargeur.

- **Doigts** (`tenir`) : ils se ferment sur les dimensions MESURÉES de la cartouche, de la lame garnie ou du chargeur, avec l'épaisseur mesurée des doigts de ce corps. La main se décale par arme pour que pouce et index tombent sur la cartouche (`accorder`).
- **À l'écran** : la lame, les cartouches et les étuis vides sont de vrais objets portés par la main ; les canons basculent autour de leur axe. Le canon du Webley, fondu dans la carcasse, est séparé au chargement.

## Le cou

`Soldat::cervicales` : la rotation de la tête se partage entre le bas du cou et les deux premières vertèbres, reste dans une amplitude confortable, et suit un ressort amorti. Pendant le rechargement, le haut du dos commence le mouvement. Avant : 41° d'inclinaison sur une seule articulation et 702°/s. Maintenant, sur les onze corps : 22° répartis, 175°/s au plus.

## La sangle et le corps

- **Hitbox** (`body_hull.hpp`) : torse en tranches, tête, membres, MESURÉS sur chaque corps. Le dessus des épaules est un relief tous les 1,5 cm : la sangle s'y pose, à 15 mm du tissu au pire. L'ancienne enveloppe coupait l'épaule 3 à 6 cm trop bas.
- **Main** : le ruban (28 mm sur 2 mm, DÉCLARÉ) passe à plat contre la paume et le poing se ferme dessus.
- **Bretelles d'équipement** : elles étaient fixées d'un bloc à la poitrine. Elles sont retendues sur le vêtement au chargement et le suivent.

## Des os humains

`articulation`, `butee` (`wr_soldats.cpp`) : après chaque pose, le bras est comparé aux amplitudes d'un adulte et le coude tourne autour de l'axe épaule-main jusqu'à une place permise. Butées (`LimitesBras`) : épaule en arrière 50°, croisée 45°, rotation interne 95°, externe 90° ; coude 155°, genou 150°. Dos tordu de 45° au plus. Valeurs DÉDUITES de l'anatomie courante, sans mesure ni source précise.

`wr_soldats_test` le contrôle sur les onze corps, avec un seul fusil (Kar98k) et huit situations : repos, en joue, marche, course, bretelle, bretelle en marchant, échange, accroupi en joue. Il refuse plus de 1° au-delà d’une butée, à toute image (0° MESURÉ partout). **Limite** : contrôlé avec cette seule arme et ces seules situations.

## Le dos et le bassin

Calculés à chaque image, par-dessus les clips. Parts et amplitudes DÉCLARÉES.

- **Dos** (`Soldat::dresser`) : les clips cassent tout à la taille. Ici les hanches prennent 35 % de la flexion, le reste se partage entre ventre et poitrine ; la poitrine ne part presque plus en arrière du bassin et les deux ne penchent plus en sens contraire. En visée, le tronc fait la moitié de l'angle, les bras le reste. Debout, rien ne l'oblige à se pencher : sa flexion est réduite au tiers. Il ne vise qu'une fois l'arme revenue en main.
- **Bassin** (`Soldat::vivreBassin`) : le poids passe d'une jambe à l'autre par pauses inégales, 3 cm environ, vitesse en cloche ; plus court et plus vif aux aguets, plus discret en visée. Il respire et accompagne le geste de la bretelle et le pas vers la caisse. Pieds immobiles (IK).
- **Arme reprise du dos** : elle arrive à sa vraie place, puis c'est le poignet qui se place autour d'elle ; sur le dos, elle est poussée hors de l'enveloppe mesurée du corps.
- **Clavicule** : au-delà de 35° le bras monte avec elle, 30 % de l'angle, 28° au plus. Ressort critique (`Soldat::Ressort`).
- **Contrepoids** : caisse en main, le tronc recule d'un bloc sur les hanches, 5° à 25 kg et plus.

## Choisir le chemin de l'arme vers le dos

Dans `Soldat::pas` (`choisir`, `chemin`). La table de fondus ne donne que le rythme ; le chemin, c'est lui qui le décide, au départ du geste et de nouveau si sa posture change. Il essaie 17 chemins (écart au flanc, hauteur, ou par-dessus l'épaule) contre son propre corps.

- **Interdits** : ceux qu'aucune place du coude ne permet (butées des os), ceux où la main ou le canon entrerait de plus de 3 cm dans le corps.
- **Notés**, parmi les autres : portée du bras, poids levé au-dessus de l'épaule, longueur, à-coups, dos au mur, plus une préférence propre à chacun. Notes DÉCLARÉES.
- Si tous étaient interdits, il prendrait le moins mauvais ; les butées et l'enveloppe du corps s'appliquent quand même à l'image finale.
- **La main** part de là où elle pend et va droit à la crosse, sans passer devant le ventre ; paume, poignet et avant-bras sont repoussés hors du torse. Le coude tourne vite, mais l'os a le dernier mot (`degager`).
- MESURÉ sur les onze corps, Kar98k, six situations : rien dans le torse, 0° au-delà d'une butée, 3 à 5 chemins différents.


## Sources de tenue

| Geste | Source |
| --- | --- |
| Garand : clip, pouce, talon de la main sur le levier ; positions de tir, coudes, cou | [FM 23-5, 1943](https://www.ibiblio.org/hyperwar/NHC/NewPDFs/USArmy/US%20Army%20Field%20Manuals/USArmy,%20Basic%20FM%20U.S.%20Rifle%20Cal.%20.30%20M1%20FM%2023-5%201943-07-30.pdf), § 27, 28 et 63 |
| Lame-chargeur, verrou | [FM 23-10, M1903](https://www.ibiblio.org/hyperwar/USA/ref/FM/PDFs/FM23-10.pdf), § 13 |
| M16 et M4 | [FM 3-22.9](https://archive.org/download/MManuals/Fm23-9RifleMarksmanshipM16a1M16a2-3M16a4AndM4Carbine2003.pdf) |
| Arme de poing à deux mains | [FM 3-23.35](https://archive.org/download/MManuals/Fm3-23.35CombatTrainingWithPistols.pdf) |
| Lance-roquettes légers, coudes serrés | [Light antiarmor weapons](https://archive.org/download/MManuals/UsArmyLightAntiarmorWeapons2001.pdf) |

**Sans manuel d'origine trouvé, donc estimé** : AK, RPG-7, Mauser et autres armes soviétiques ou allemandes (repris des gestes américains équivalents), fusil à pompe, canons basculants, revolver, et **toutes les durées**. Amplitudes du cou : DÉDUITES de l'anatomie, sans mesure.

## Chargeurs et cartouches

`chargeurs.py` : une cartouche modélisée par calibre, des chargeurs **creux** ouverts en haut, et pour chaque arme la liste des places, **du fond vers la bouche**. Le moteur garnit les places d'après les munitions : plein, les balles affleurent à la bouche ; presque vide, il n'en reste qu'au fond.

- **Écart voulu avec le réel** : un vrai ressort pousse toujours les cartouches vers la bouche. Ici le niveau descend, pour se lire d'un coup d'œil.
- Le chargeur se dessine à part (`RenduArmes::chargeur`). Pendant la recharge, l'ancien montre ce qui reste, le nouveau ce qu'il apportera (`g1_unites` 48 et 49). Vide, il est lâché et reste 30 s au sol ; entamé, il retourne à la poche.
- Cartouches dessinées à moins de 12 m, les 12 du dessus au plus (DÉCLARÉ).
- **Magasin fixe** (Kar98k, Gewehr 98, Mosin, Lee-Enfield, SKS, Garand, fusil de chasse, fusils à pompe et juxtaposés, M79, Webley) : rien ne se détache, la main apporte une lame-chargeur ou des cartouches.
- PKM, SS77, M60 : boîte ouverte, cartouches visibles aussi sur l'arme ; le bout de bande qui monte vers l'arme reste garni, même boîte vide. PPSh : cinq cartouches dans le col du tambour.
- **Pas de cartouches visibles** : RPD, MG 42, MG 42/59, DP-28 (tambours fermés).
- Le nombre de places suit ce qui tient dans le modèle, souvent moins que la contenance (BAR 6 pour 20, SVD 6 pour 10) : l'affichage est alors proportionnel.
- Cotes des cartouches PUBLIÉES (C.I.P., SAAMI, arrondies). Calibres par arme, rangement, lames et trous témoins : DÉCLARÉS.

Dans le `.blend`, chaque cartouche est un objet attaché à son chargeur ; la propriété `balles` de l'objet `<arme>_chargeur` (ou `<arme>_recharge` pour un magasin fixe) règle combien il en reste.

`armes.wrar` passe en **version 2** (cartouche, lame, places, après les points d'attache) ; le moteur lit encore la version 1. Contrôle visuel dans le jeu : `--premiere --chargeurs 1` (pages 1 à 4).

## S'orienter : canon, tronc, pieds
`Soldat::tourner_`, `pencher`, `epauler` (`wr_soldats.cpp`). Affichage seul : les balles suivent toujours le cap du cœur.
- **Le canon mène.** En joue, il a son mouvement à lui : il part tout de suite, freine pour s'arrêter juste, et devance une cible qui file. Tronc et bras prennent jusqu'à 54° (DÉCLARÉ).
- **Les pieds suivent.** Sous 30°, ils restent plantés 0,7 s, puis se recalent à petits pas ; au-delà, ils partent aussitôt.
- **En virage, tout le corps penche** vers l'intérieur : 55 % de l'angle d'équilibre, 15° au plus (DÉCLARÉ), moins en joue ou accroupi. Les pieds restent sur la trajectoire, la tête se redresse à demi. Les clips de virage PES penchent déjà seuls : rien ne s'y ajoute.
- MESURÉ, avant et après : corriger 10° prenait 0,83 s, maintenant 0,10 ; retard sur une cible à 40°/s, 30° puis 0,7° ; inclinaison du buste à 5 m/s et 60°/s, 3° puis 17° ; dépassement de la cible, 0,3° au plus. En contrepartie le pied d'appui glisse un peu plus en virage : 0,24 contre 0,19 m/s.
- **Par ses yeux** (première personne), la poitrine et l'arme suivent le regard ; le bassin traîne jusqu'à 30° puis rattrape, les pieds font leurs petits pas.

Tests : `viser` et `parSesYeux` dans `warender/tests/wr_soldats_test.cpp`.

## Sans saccade
- **Relecture des clips** (`Mouvements::lire`) : entre deux images enregistrées, une courbe (Catmull-Rom) et non une droite. Mêmes poses, mais la vitesse ne casse plus 30 fois par seconde : saut de 0,75 m/s au bassin avant, 0,03 après (MESURÉ). Vaut pour tous les clips du corps.
- **Bassin en course** (`verrouiller`) : il descendait d'un coup pour que la jambe atteigne le pied posé, puis rebondissait. C'est maintenant un ressort amorti, 5 cm au plus à plat (DÉCLARÉ). À-coup au pire : 82 m/s² avant, 38 après (MESURÉ) ; ce qui reste vient surtout des clips.
- **Fin d'appui** : au bout de sa jambe, le pied se décolle au lieu de racler, et ne se repose pas avant d'être passé devant. Glisse du pied posé, en joue (MESURÉ) : de côté à 1,5 m/s, 0,22 puis 0,01 m/s ; à reculons à 3,2 m/s, 0,40 puis 0,10. Course en pente de 20° : 0,73 puis 0,24.

Test : `regulier`.

## Visée

| Touche | Effet |
|---|---|
| `T` | première ou troisième personne |
| clic droit | épauler |
| `L` | monter, changer ou retirer la lunette (montages de `weapons_1987.json`) |
| molette, lunette à l'œil | tambour de hausse |
| `Maj` en visant | retenir son souffle (5 s) |
| `K` | image nette, cinéma, caméscope 1987 |

- **Première personne** : l'œil se place dans la vraie ligne de mire du modèle (cran et guidon mesurés sur le maillage) ou dans l'oculaire. Le champ de l'image ronde est celui de la lunette : à 1000 m, un millième du réticule vaut un mètre.
- **Troisième personne** : zoom partiel par-dessus l'épaule, même réticule estompé.
- **Sans lunette** : l'écart de la croix est la dispersion réelle du prochain coup.
- **Hausse** : elle change vraiment le tir. SVD à 600 m : 4,28 m trop bas sans hausse, 5,5 cm au tambour 600 (test automatique).
- Balancement selon posture, stress, blessure, vitesse ; ombre de la pupille qui glisse au recul ; reflet d'une lunette pointée sur vous.

| Lunette | Grossissement, champ | Réticule |
|---|---|---|
| PSO-1 | 4 ×, 6° (publiés) | chevrons 1100 à 1300 m, dérive au millième, télémètre pour 1,7 m |
| PGO-7V | 2,7 ×, 13° (DÉCLARÉ) | distances calculées par la balistique du jeu, télémètre pour 2,7 m |
| SUIT L2A1 | 4 ×, 8° (DÉCLARÉ) | aiguille renversée, pointe au tritium |
| Hensoldt | 4 ×, 6° (DÉCLARÉ) | croix graduée au millième |
| ZF39 | 4 ×, 6° (DÉCLARÉ) | trois barres et pointe |
| Chasse 4 × 32 | 4 ×, 6,5° (DÉCLARÉ) | croisillon à branches épaisses |

## Image (`ecran.cpp`, `fs_visee.sc`, `effets.cpp`)

| Source | Ce qui en vient |
|---|---|
| **Just Cause 4**, EXTRAIT (`*.effc`, `*.vfxc`, `*.wtunec`) | explosions, feux de bouche, flammes et fumées ; pour chaque effet : secousse de caméra (amplitude, fréquence, durée, portée), éclat plein écran, lumière ; pour chaque famille d'armes : secousse au tir (fusil 25 Hz 0,2 s, pompe 2,5 Hz 0,5 s, précision 6 Hz 0,5 s, lanceur 1 Hz 0,55 s). Une unité d'amplitude vaut 2,2° pour une explosion et 9° pour une arme : DÉCLARÉ, les fichiers ne donnent pas l'unité |
| **Crysis**, EXTRAIT (`Libs/MaterialEffects/Flowgraphs`) | blessure : flou radial 6 s, rouge 4 s ; mort : perte des couleurs 4 s |
| **Ghost Recon**, EXTRAIT (`e_explosion_high.xml`) | lumière d'explosion : couleur 255 188 155, portée 15 m, courbe d'une seconde ; elle éclaire sol, murs, hommes et armes |
| **Ghost Recon**, DÉCLARÉ | étalonnage chaud et poussiéreux, halo des lumières : ses shaders d'image n'étaient pas dans les fichiers lus |
| **Bodycam**, inspiration DÉCLARÉE | grand-angle en barillet, bords irisés, coups de caméra à chaque pas, arme qui traîne derrière le regard, bruit d'image |

En 1987 il n'y a pas de caméra de police : l'effet est celui d'un **caméscope de reportage** (lignes, neige, blancs brûlés, date incrustée). Les secousses bougent l'image, jamais le tir.

## Le tir de l'IA (`coeur/src/ia_tir.cpp`)

La décision de tirer reste à `wr_combat` ; ce fichier dit ce que le canon peut toucher, où viser, et de combien la main se trompe. Banc : `g1_tests_tir`.

- **Mur ou voie libre.** La ligne est lancée depuis le **canon** (1,45 m debout, 1,05 m accroupi), pas depuis les yeux : on peut voir par-dessus un mur sans pouvoir tirer. Elle est revérifiée au moment de presser la détente. Décor, véhicule, camarade ou civil au milieu : il ne tire pas.
- **Se dégager.** Un mur coupe la ligne alors qu'il voit sa cible : il cherche le plus petit pas de côté (0,4 à 2 m) d'où le canon la voit, sans traverser de mur ni prendre la place d'un autre, et y reste. S'il n'y en a pas, il change d'abri.
- **Où viser.** Huit points du corps, tête, torse, épaules, jambes. Pour chacun, la chance de toucher à cette distance, avec cette arme et cette main, multipliée par ce que la balle enlève à ce qui reste de vie ; le meilleur point **découvert** est choisi. La tête sort en tête dès qu'elle est jouable ; de loin, ou contre un blessé, le torse est plus sûr. Derrière un parapet, seule la tête dépasse : c'est elle qu'il vise.
- **L'erreur.** Un mouvement lent de la main autour du but, qui se resserre pendant qu'il vise, pas un tirage à chaque balle. Elle grandit avec le stress, le mouvement, un bras blessé et une cible qui passe vite. Le recul fait monter la rafale ; quand l'arme sort du but, il la ramène avant de continuer, d'où des rafales courtes de loin.
- **Le niveau.** `"adresse"` d'une escouade dans le scénario, de 0 (recrue) à 1 (tireur d'élite), à 0,1 près d'un homme à l'autre ; sans elle, 0,25 à 0,75 selon l'homme.

MESURÉ au banc, AKM, cible debout et immobile, terrain nu (balles qui touchent, dont tête) :

| Adresse | 12 m | 35 m | 80 m |
|---|---|---|---|
| 0,1 | 76 %, 32 % | 37 %, 20 % | 15 %, 6 % |
| 0,5 | 81 %, 68 % | 80 %, 43 % | 39 %, 20 % |
| 0,9 | 97 %, 93 % | 81 %, 76 % | 70 %, 47 % |

En partie (`quartier_1945`, 4 min, 100 m en moyenne) le taux de touche n'a pas changé : 22 % avant et après. Tous les réglages de la main sont DÉCLARÉS. La zone « tête » du cœur est une tranche de cylindre de 70 cm de large : plus généreuse qu'une vraie tête.

Pas fait : tirer exprès à travers le bois mince, et les tireurs des véhicules, qui gardent leur propre visée.

## Limites

- Position couchée : elle n'existe pas dans le cœur.
- SA-7 : modélisé, mais il refuse de tirer, faute d'avions dans le jeu.
- Statistiques des armes ajoutées : DÉCLARÉES d'après des valeurs publiques, `weapons_1987-v2.json` n'ayant pas été reçu.
- Grossissement par lunette : l'image entière est zoomée ; il n'y a pas de second rendu autour du tube.
- Essayé seulement sous Linux avec un rendu logiciel : ni Windows, ni carte graphique, ni souris réelle.

## Images de durée inégale (`warender/include/wr/tick_blend.hpp`)

Le cœur avance 20 fois par seconde, l'écran montre ce qu'il peut. Quatre règles, pour que rien ne tremble quand une image dure plus longtemps qu'une autre :

- **La caméra vient après le pas du cœur**, et attend le corps là où il sera dessiné (`RenduMonde::devancer`). Avant, elle montrait la place de l'image précédente : une image de 33 ms au milieu d'images de 16 ms faisait reculer le joueur de 13 cm à l'écran. Les tirs partent de la caméra que le joueur a vue.
- **Les véhicules et les débris** suivent l'horloge du cœur (`CourbePas`), plus un chronomètre à eux : ce qu'on voit ne dépend que de l'instant montré.
- **Le corps** rejoint sa place par la solution exacte du lissage (`suivre`) : son retard ne dépend plus de la durée de l'image.
- **La durée d'image mesurée** est moyennée en régime établi, gardée telle quelle quand une image saute (`Cadence`). Seuils DÉCLARÉS.

MESURÉ dans le jeu, une image sur neuf durant le double, 99 % des images en dessous de : recul du joueur à l'écran en course 12,75 cm → 0,00 ; à-coup de vitesse d'une voiture 2,16 → 0,15 m/s. Dans une bataille à 45 images irrégulières, à-coup du corps en course 1,26 → 0,00 m/s. À cadence parfaitement régulière, presque rien ne change. Limite : pendant un corps à corps, un saut ou une portière, la caméra suit à la dernière vitesse vue, pas au calcul exact ; un écran réel n'a pas été essayé.

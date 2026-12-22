# Music Learning 1.7.0 — version native C++20 / Dear ImGui

Application de bureau **entièrement en C++** : aucun navigateur, aucun Chromium, aucun HTML. Une fenêtre Win32 + Direct3D 11,
interface Dear ImGui (branche *docking*), audio miniaudio (WASAPI). `MusicLearning.exe` est autonome (≈ 8 Mo) :
échantillons, polices et données sont embarqués en ressources.


## Version 1.7.0

- **Automation par piste** (keyframes et courbes de Bézier du moteur sonore) : couloirs sous chaque piste (touche U),
  cibles instrument et mixage (brillance, trémolo, rotary, drive, résonance, filtre, coupe-bas, compression, réverbération,
  écho, ambiance). Clics façon After Effects et FL Studio : Easy Ease (F9), linéaire / maintien (Ctrl+clic), poignées,
  tension de segment, rectangle de sélection, copier / coller.
- **Glissements de notes** (bend, portamento) dans le piano roll : outil Glissement, poignées de début et d'arrivée,
  préréglages (vers la note suivante, montées, chutes, attaque glissée), 5 formes de courbe, touche G. Rendu par le moteur
  audio et dans l'export.
- **Glissements d'accords** (conduite des voix) dans le panneau Accords ; couloir vélocité / expression sous le piano roll.
- **Export** façon rendu FL Studio (Ctrl+R) : WAV 16/24/32 bits, FLAC, pistes séparées, MIDI, fin coupée / résonnante /
  rebouclée. **Projet & partage** et **Aide rapide** (F1).
- **Studio** : chaînes prêtes à jouer et chaîne du signal (pédalier) ; boîte à rythmes à 4 motifs A–D, swing, pinceau,
  aléatoire, pads au clavier et REC pads ; accordeur avec accordages (guitare, Ré grave, basse, ukulélé, violon) et diapason.
- **Interface** : verre liquide, curseurs à remplissage, champs et onglets en verre, régions à bandeau de titre et
  tranches de console teintées (inspiration Logic Pro, FL Studio).

## Version 1.6.2 : l'interface de la 1.6.0, en C++ natif

Tout reprend la **v1.6.0** (thème sombre façon GarageBand, accueil en carrousel), sauf deux points :

- **Échelle de la version 2.0** : réglable par écran et mémorisée (Composition à 85 % par défaut), de 70 % à 140 % par pas de 5 %.
  Commande « − 85 % + » dans la barre du haut (en bas à droite sur l'accueil) ; clic sur le pourcentage = 100 % ;
  Ctrl+Alt+= / Ctrl+Alt+− / Ctrl+Alt+0. L'échelle réglée dans la 2.0 est reprise au premier lancement.
- **Choix de la couleur des pistes (Composition)** : clic sur la barre de couleur à gauche d'une piste, ou clic droit
  → « Couleur de la piste… ». Palette de 14 couleurs, « Aucune (gris neutre) », « Couleur automatique » (palette de la 1.6),
  couleur personnalisée. Annulable (Ctrl+Z) et enregistrée dans le projet.

Ce qui reprend la 1.6 :

- **Couleur d'accent par écran** : bleu (accueil, Studio), rose-rouge (Composition), vert (Éducation) ; boutons plats.
- **Barre du haut** : « ‹ Accueil », icône et titre de l'écran, pastille du projet (ou niveau et XP en Éducation),
  sélecteur ÉDUCATION / STUDIO / COMPOSITION, échelle, clavier numérique.
- **Transport** : boutons au centre et écran noir MESURE · TEMPS · TEMPO · TONALITÉ · MESURE (tempo : glisser ;
  tonalité et chiffrage : cliquer) ; annuler / rétablir et « Enregistrer » à droite.
- **Accueil** : carrousel de cartes plates (tuile d'icône grise, titre, description, « Entrer › », raccourcis),
  « Reprendre le projet », « Clavier numérique ».
- **Composition** : bibliothèque à gauche, pistes en haut, éditeurs en onglets en bas (Piano roll, Partition, Mixeur, Accords).
  Pistes colorées comme en 1.6 : carré d'icône et barre de la couleur de la piste, M / S / R, volume couleur d'accent,
  régions pleines de la couleur de la piste ; notes du piano roll nommées.
- **Éducation** : onglets Cours / Exercices / Outils / Partitions / Glossaire ; programme en barre latérale,
  carte « Commencer », grille des chapitres, page de chapitre avec ses leçons ; glossaire complet (recherche, catégories).
- **Studio** : barre latérale SOURCE / MIXAGE / OUTILS ; Instruments ; console (tranches sombres, panoramique, fader,
  vumètre, muet / solo) avec deux vumètres à aiguille.


## Version 1.6.9 : lecteur MIDI natif, analyse harmonique et mode Wait-for-Note

**Studio › Lecteur MIDI** (ou `MusicLearning [banque.sqbank] [morceau.mid]` en ligne de commande).

- **Parseur SMF format 0/1** (`src/core/smf_sequencer.hpp`, `audio::midi::SmfSequence`) : statut courant, méta-événements tempo (0x51), chiffrage (0x58), armure (0x59), noms de pistes, fichiers RIFF RMID. Chaque événement est daté à l'échantillon près (tempo variable).
- **Séquenceur dans le moteur audio** (`Audio::renderFile`, `src/audio.cpp`) :
  - pas d'allocation ni de verrou bloquant dans le fil audio ; le morceau est confié par un verrou essayé, et l'ancien est libéré côté interface ;
  - tempo de 30 à 150 % ;
  - boucle A–B à la mesure près : toutes les notes sont coupées en fin de boucle, puis la lecture repart au point A (recherche dichotomique `indexAtSample`) ;
  - pédale de sustain (CC 64) pour les voix internes et pour l'échantillonneur `.sqbank` (`PolyphonicSampler::controlChange`) ;
  - un instrument par canal (catalogue, banque `.sqbank` ou sortie MIDI externe).
- **Entrée MIDI matérielle** (`src/midi_in.hpp/.cpp`, `audio::driver::MidiInPort`) :
  - Windows : winmm, `CALLBACK_FUNCTION` ;
  - Linux : ALSA rawmidi, plus `SQ_MIDI_IN_DEVICE` ;
  - les messages 0x80 / 0x90 / 0xB0 / 0xE0 sont poussés tels quels dans une file SPSC de 1 024 messages, lue par le fil audio ;
  - sélecteur dans la page et dans le menu MIDI de la barre du haut ; renvoi MIDI Thru en option.
- **Analyse** (`src/core/midi_theory_analyzer.hpp`, `audio::theory`) :
  - orthographe enharmonique selon l'armure, altérations valables pour la mesure ;
  - reconnaissance d'accords avec renversements (C, Am/E, F#dim7, Bbmaj7/D…) ;
  - l'accord reconnu et l'armure sont publiés dans `EngineTelemetryFrame::detectedChord` / `keySignature`, et dans la télémétrie du lecteur (triple tampon aligné sur 64 octets, `src/core/triple_buffer.hpp`).
- **Double portée gravée** (`src/ui_grand_staff.hpp`) :
  - quantification à la double-croche ; découpage aux barres de mesure ; valeurs usuelles (pointées comprises) reliées par des liaisons ;
  - accords avec décalage des secondes, hampes, ligatures par temps (pente bornée à ±0,25), crochets, points ;
  - clés, armure et chiffrage en glyphes Bravura ;
  - rendu limité à la fenêtre visible.
- **Mode Wait-for-Note** (`src/core/quest_mode.hpp`) :
  - la lecture s'arrête à chaque attaque de la main travaillée (notes regroupées à 35 ms) jusqu'à ce que l'élève tienne exactement les bonnes notes (clavier MIDI, piano à l'écran ou AZERTY) ;
  - couleurs : bleu pour la note attendue, vert pour la note validée, rouge pour la fausse note ;
  - mesures : notes justes, fausses notes, précision, temps de réaction moyen.
- Tests : `tests/midi_theory.cpp` couvre :
  - SMF format 1 (tempo, armure, ordre des événements) ;
  - orthographe et accords ;
  - déblocage Wait-for-Note à 35 ms ;
  - sustain ;
  - analyse du flux MIDI ;
  - `MidiInPort` jusqu'à la file SPSC ;
  - triple tampon sur deux fils.

  Tous les tests passent aussi sous `-DSQ_SANITIZE=ON` (TSan/UBSan).

Correspondance avec la demande : la classe audio s'appelle `Audio` (et non `MiniaudioHost`) et tourne à 44,1 kHz ; l'application démarre dans `main_glfw.cpp` / `main_win32.cpp`.

## Version 1.6.8 : boucles personnelles et importées

Bibliothèque › **Boucles** : deux boutons et trois onglets, **Catalogue**, **Mes boucles**, **Importées**
(`src/loops_ui.cpp`, `src/core/user_loops.hpp`, stockage `<données>/loops/library.json`).

- **Créer une boucle** : depuis la région sélectionnée (notes ou prise audio, longueur arrondie à la mesure), ou
  **boucle vide** (nom, catégorie, instrument, 1/2/4/8 mesures) ouverte sur une nouvelle piste à écrire dans le
  piano roll. La région reste liée : quand elle change, « ↻ » apparaît pour mettre la boucle à jour.
- **Importer une boucle** : **WAV** (boucle audio ; tempo lu dans le nom du fichier, « funk_96bpm », sinon déduit
  de la durée et du nombre de mesures ; rééchantillonnée en 44,1 kHz), **MIDI** (pistes fusionnées, recalées sur
  la première mesure jouée, batterie et instrument General MIDI reconnus) ou **.sqloop** (boucle partagée).
  Fenêtre d'aperçu : nom, catégorie, instrument ou tempo d'origine, mesures, **Écouter**, « Ajouter aussi au projet ».
- Chaque boucle : clic = écoute en boucle, « + » = nouvelle piste à la tête de lecture ; clic droit : mettre à jour
  depuis la région liée, remplacer par la région sélectionnée, renommer, catégorie, **exporter en .sqloop**, supprimer.
  Filtre par catégorie et recherche.
- Les boucles audio suivent le tempo du projet (lecture accélérée ou ralentie, interpolée) et une région audio
  « bouclée » se répète sur toute sa longueur.
- Test `user_loops` (JSON, .sqloop, tempo dans le nom, mesures, rééchantillonnage, MIDI → boucle).

## Version 1.6.7 : intensité des effets, automatisable sans à-coups

- **Intensité** sur chaque pédale et sur l'ampli (réglette sous les boutons, double-clic = 100 %) : dosage entre le
  son entrant et le son traité, pour tous les effets, y compris ceux qui n'ont pas de bouton « Mélange »
  (overdrive, fuzz, wah, trémolo, compresseur). Enregistrée dans le projet (`"intensity"`).
- **Courbes de Bézier sur l'intensité** : dans le panneau Automation, chaque effet propose « Intensité » en tête de
  ses réglages (cible `fx.<i>.8`, `amp.8`).
- **Rampes échantillon par échantillon** : la courbe est lue en fin de bloc audio et chaque réglage d'effet y glisse
  linéairement (plus de marches d'escalier de 5 à 10 ms, même sur une montée rapide du drive ou du mélange) ;
  un réglage tourné à la main est lissé de la même façon. Supprimer une courbe rend aussitôt la valeur du projet.
- Test `fx_chain` : intensité 0 = son direct exact pour les 10 pédales, 50 % = moitié exacte, rampe sans saut.

## Version 1.6.6 : écrire la partition en texte

Panneau **« Texte de partition »** (Composition, Maj+F6 ; `src/core/score_markdown.hpp`, `src/score_text_ui.cpp`) :
on écrit à gauche, la partition se dessine à droite **pendant la frappe**, y compris la note dont la parenthèse
n'est pas encore fermée (en bleu, « croche ? ») ; **Tab** complète le rythme (`(cro` → `(croche)`).

```
---
titre: Au clair de la lune
tempo: 100
mesure: 4/4
tonalité: do majeur
clé: sol
---
## Mélodie (Piano à queue)
do4(noire) do do ré | mi(blanche) ré | do(noire) mi ré ré | do(ronde) |
```

- **Clé choisie au préalable** (sol, fa, ut 3e, ut 4e) : elle place la portée et la première note (la plus proche
  de la ligne du milieu). « clé: » dans l'en-tête ou `## Basse (Contrebasse, clé de fa)` la remplacent.
- **Octave** : `do4` (do central), `'` monte, `,` descend ; sans indication, **la note la plus proche de la
  précédente** (à une quarte près, comme on lit sur la portée).
- **Rythme entre parenthèses**, conservé pour les notes suivantes : `(noire)`, `(croche pointée)`, `(double croche)`,
  `(blanche double pointée)`, abréviations `(n) (c.) (dc)` ou chiffres `(4) (8.) (16)`.
- **Altérations** `# b =` (♯ ♭ ♮) ; l'armure de la tonalité s'applique et une altération vaut jusqu'à la barre.
- **Silences** : `pause` (mesure entière), `demi-pause`, `soupir`, `demi-soupir`, `quart-de-soupir`, `-(croche)`.
- **Accords** `[do mi sol](blanche)`, **liaisons** `do(blanche)~ do(croche)`, **nolets** `triolet{do ré mi}(croche)`,
  `quintolet{…}`, `sextolet{…}`, **reprises** `|: … :|` et `{…}x2`, **nuances** `@p @mf @f`, accent `>`, staccato `!`.
- **Mesures vérifiées** à chaque `|` (barre rouge et remarque « Mesure 3 : 2,5 temps au lieu de 3 ») ; la première
  mesure peut être une anacrouse. Erreurs localisées (ligne:colonne, clic = aller au texte).
- **Lien texte ↔ partition** : la note sous le curseur est surlignée ; clic sur une note = curseur dans le texte ;
  chaque note écrite est jouée. « Synchroniser » met à jour la région (tempo, mesure, tonalité, une piste par
  section `##`, instrument par son nom) avec une seule annulation par saisie ; « Lire la partition » écrit le texte
  d'une région (notes jouées arrondies aux croches / triolets, liaisons aux barres, armure respectée).

## Version 1.6.5 : composition complète, automation, imports, MIDI externe, auto-échantillonneur

**Partition › saisie rythmique** (`src/core/rhythm_input.hpp`, panneau Partition) :

- Palette de valeurs dessinée en notation (ronde → triple croche), bascule **notes / silences**, point et double point,
  **triolet**, **liaison** (prolonge la note précédente de même hauteur), ♯ / ♭.
- **Note à note** : aperçu fantôme sous la souris (hauteur, valeur, position « mesure 2, temps 3 »), clic = poser,
  Maj+clic = accord, clic droit = effacer. Clavier quand la partition est active : 2–7 valeurs, A–G hauteurs (octave
  la plus proche, armure du projet), 0 silence, `.` point, T triolet, L liaison, ←/→ curseur, ↑/↓ demi-ton (Ctrl : octave),
  ⌫ efface la note avant le curseur. Un curseur bleu clignotant indique où va la saisie suivante.
- **Motif rythmique** : 25 motifs prêts (croche pointée-double, lombard, triolets, sextolet, quintolet, habanera, tresillo,
  charleston, syncope…) ou motif écrit : `4 8 8 r4 4. 8 t8 t8 t8 16~8` (r silence, t triolet, q quintolet, x sextolet,
  ~ liaison). Hauteurs à poser dessus : `do4 ré mi`, `C#5 Bb3`, `60`, accords `[do mi sol]`, `_` = même note (vide :
  hauteur de la souris). Modes **Remplacer** / **Insérer** (décale la suite) / **Superposer**, « Gamme » (ajuste à la
  tonalité du projet), « Allonger » (agrandit la région). Aperçu complet du motif avant de cliquer, écoute à la pose,
  Inser = poser au curseur.
- Les silences sont maintenant **dessinés** dans les vides de chaque mesure (pause de mesure, demi-pause, soupir…,
  alignés sur les temps), les nolets portent leur chiffre, les doubles points et triples croches sont affichés.

**Automation** (`src/core/automation.hpp`, panneau « Automation », Maj+F9) :

- Courbes de **keyframes** par piste : volume, panoramique, **égaliseur 3 bandes** (grave, médium, fréquence du médium,
  aigu) et **chaque réglage des pédales et de l'ampli** de la piste (chorus / phaser / trémolo / wah = modulation,
  réverbération taille / mélange / ton, délai, drive…).
- Interpolation par clé : **Bézier cubique** (poignées réglables, tangente continue ; Alt : poignées indépendantes),
  linéaire ou palier. Double-clic : ajouter ; glisser : déplacer (magnétisme, Maj : libre) ; clic droit : supprimer.
  Valeurs affichées en unités réelles (dB, Hz, gauche/droite, %), autres courbes de la piste en filigrane.
- Moteur audio : bus de piste égaliseur → pédales → fader ; courbes évaluées par bloc, gain et panoramique en rampe
  linéaire par échantillon, **aucune allocation dans le fil audio**. Les faders du mixeur suivent la courbe (« AUTO »).
- Égaliseur de piste (filtres RBJ) avec courbe de réponse en direct, enregistré dans le projet (`track.extra.eq`).

**Imports** (bouton « Importer » de la Composition) : fichiers **MIDI** (pistes, instruments GM, nouveau projet ou ajout),
**audio** transcrit en notes, **partitions PDF / images** avec reconnaissance optique (portées, clés, armure, têtes,
hampes, ligatures, points, silences, mesures) et **correction automatique des fausses notes** (tonalité détectée,
ajustement contextuel par programmation dynamique).

**MIDI externe** (`src/midi_out.cpp`) : sélecteur de port dans la barre du haut (Windows : winmm ; Linux : ALSA rawmidi),
« Moteur interne + MIDI externe » ou « MIDI externe uniquement », canal, CC123. Le piano et le clavier AZERTY jouent sur le port.

**Auto-échantillonneur** : `sqbank_packer --capture-midi <port> <sortie.sqbank> [basse] [haute] [pas] [couches]` joue chaque
note sur l'instrument MIDI externe (2 s tenue + 1,2 s relâchement), enregistre la sortie (boucle WASAPI sous Windows),
normalise à −1 dBFS, découpe et fabrique une banque `.sqbank` v2. `--list-midi` liste les ports ;
`--gen-midi` et `--auto-slice <wav> <sortie.sqbank>` restent disponibles.

## Version 1.6.4 : noyau audio « solfege_quest_core » et banques de sons .sqbank

Le noyau fourni (`third_party/sq_core`, en-têtes seuls, inchangé) est intégré au moteur audio :

- **`sqbank_loader.hpp`** : banques `.sqbank` v2 projetées en mémoire (mmap / MapViewOfFile), zones note × vélocité.
- **`voice_engine.hpp`** : un `PolyphonicSampler` de 64 voix par piste dont l'instrument est une banque
  (`sqbank:<nom>`), commandé à l'échantillon près par le séquenceur, le clavier numérique et les aperçus ;
  le son passe ensuite dans le pédalier et l'ampli de la piste.
- **`dpcm_rice_codec.hpp`** : utilisé pour **fabriquer** les banques (`src/banks.cpp`) — 4096 trames de préchargement
  par zone, puis trames de 512 emplacements compressées et auto-délimitées.
- **`ncw_decoder.hpp`** : import des échantillons WAV (16/24/32 bits) et NCW non chiffrés.
- **`voice_telemetry.hpp`** : triple tampon sans attente ; Studio › Instruments affiche les 64 voix en direct.
- Tests du noyau : `make test-core` (décodage NCW bit à bit, atlas UI, télémétrie).

**Studio › Instruments › Banques de sons** : « Importer un dossier d'échantillons… » (la note est lue dans le nom :
`Guitare_C3.wav`, `Do3_v2.wav`, `F#2_mf.wav`, `052.wav` ; couches de vélocité v1… ou pp…ff), « Ouvrir une banque .sqbank… »,
« Essayer », « Utiliser sur la piste ». Les banques sont rangées dans `<données>/banks` et apparaissent aussi dans la
bibliothèque (catégorie « Banques importées »).

Bibliothèques Kontakt (ex. Session Guitarist) : leurs échantillons sont dans des conteneurs `.nkx` chiffrés, lisibles
uniquement par Kontakt avec la licence ; ils ne sont ni extraits ni inclus. Pour les utiliser, enregistrez les notes
voulues en WAV depuis Kontakt (une note par fichier, nommée avec sa hauteur), puis importez le dossier.

## Version 1.6.3 : tout le contenu de la 1.6, en C++

- **Leçons interactives** (`src/edu.cpp`) : les 75 leçons de la 1.6, extraites telles quelles (`assets/edu.json`, par
  `tools/extract_edu.js`) et rendues en C++ : texte enrichi, définitions, tableaux, encadrés, portées, écoutes, rythmes avec
  pulsation, quiz, figures, claviers, gammes, accords, tablatures, diagrammes de guitare, exercices et outils intégrés.
  Leçons terminées, points d'expérience et niveaux (comme la 1.6 : quiz +3 XP, leçon +10 XP, exercices +1 à +3 XP),
  enregistrés dans `education.json`.
- **Notation** (`src/notation.cpp`) : le langage de portée de la 1.6 (`treble 4/4 K+1 | C4:q E4 G4 |]`) — 7 clés, armures,
  chiffrages, altérations accidentelles, points, liaisons, n-olets, ligatures, articulations, nuances, paroles,
  accords, reprises et voltas, grand-portée — dessiné avec Bravura, et joué par le moteur audio.
- **Exercices** : les 16 exercices de la 1.6 (lecture de notes en 5 clés, dictée rythmique, figures, durées, armures,
  degrés, intervalles écrits et à l'oreille, accords écrits et à l'oreille, vocabulaire, tempo, mesure à compléter,
  majeur/mineur, chiffrage à l'oreille, dictée mélodique), avec leurs réglages, séries et records.
- **Outils** : métronome (tempo tapé, subdivisions), cercle des quintes, laboratoires de gammes, d'accords et d'intervalles,
  clavier de référence, table des tempi, bibliothèque de rythmes, accords de guitare, **accordeur au micro**.
- **Partitions** : les 12 morceaux, lecture avec suivi des notes, tempo réglable, anecdotes, « Ouvrir dans la Composition ».
- **Studio** :
  - **Pédalier & amplis** (`src/fx.cpp`) : 10 pédales (overdrive, fuzz, wah, delay, chorus, phaser, trémolo,
    réverbération, octave, compresseur) et 4 amplis, par piste, dans l'ordre du signal ; même format de projet que la 1.6.
  - **Enregistrement** : micro (miniaudio), décompte, prises en WAV jouées avec le projet, forme d'onde dans la Composition,
    prises incluses dans le `.sqproj`.
  - **Boîte à rythmes** : 9 sons × 16 pas, accents, 6 kits, 8 motifs, écoute en boucle, ajout au projet.
  - **Accordeur** : détection de hauteur (YIN simplifié).

Non repris de la 1.6 (dépendaient du navigateur) : plug-ins. L'import PDF avec reconnaissance et le MIDI externe sont revenus en 1.6.5.

La disposition est enregistrée dans `workspace-1.6.json` (celle de la 2.0 n'est pas reprise).

## Construire

- Windows x64 depuis Linux/WSL (MinGW-w64) : `./build.sh` → `dist/MusicLearning.exe`
- Version Linux (GLFW + OpenGL 3, sert aux tests) : `./build.sh --linux` → `dist/solfegequest`
- CMake (noyau, outils, tests, application Linux) : `cmake -S . -B build/cm -DSQ_BUILD_UI=ON && cmake --build build/cm && (cd build/cm && ctest)`
  — 12 tests : ncw_roundtrip, ui_atlas, telemetry, auto_slicer, auto_sampler, music, omr, automation, rhythm_input, score_markdown, fx_chain, user_loops ;
  `-DSQ_SANITIZE=ON` les compile sous ThreadSanitizer + UBSan.
- Test du format de projet : `g++ -std=c++20 tests/test_project.cpp src/project.cpp src/util.cpp build/l/miniz.o -o build/t && build/t assets/data.json`

Dépendances (toutes dans `third_party/`, licences libres) : Dear ImGui 1.91.5-docking (MIT), miniaudio 0.11.21 (MIT-0 / domaine public),
nlohmann/json 3.11.3 (MIT), miniz 3.0.2 (MIT).

## Skeuomorphisme « à la Apple » (`src/skeuo.cpp`)

Matières générées par le programme (aucune image externe, raccord sans couture) et widgets en relief,
dans l'esprit de GarageBand / Logic / iOS 6 :

- **Lin sombre** en fond de fenêtre ; **aluminium brossé** graphite pour les barres, avec **vis** apparentes.
- **Boutons brillants** en relief (reflet sur la moitié haute, arête éclairée, texte gravé, enfoncement au clic) ;
  boutons de transport **ronds**, bascules de panneaux bleues quand elles sont actives ; **contrôle segmenté** creusé.
- **Écran LCD** bleu nuit rétroéclairé (verre, trame, reflet, texte lumineux) ; **vumètres à LED** (blanc → ambre).
- **Console** : tranches en aluminium vissées, **étiquette papier** avec le nom de la piste, **potentiomètre** usiné
  (glisser vertical, double-clic : centre), **fader à capuchon** strié, **joues en bois** aux extrémités.
- **Piano roll** : clavier ivoire et ébène brillante ; **Partition** sur papier crème avec ombre portée.
- **Accueil** et **Éducation** : cartes en **cuir surpiqué**, tuiles d'icônes **brillantes façon iOS 6**.
- Le panneau **Pistes** reste volontairement sobre (régions et en-têtes neutres).

## Composition : panneaux façon FL Studio

| Panneau | Touche | Contenu |
|---|---|---|
| Pistes | F5 | pistes, régions (déplacer, redimensionner, boucler, dupliquer), règle, tête de lecture |
| Accords | F6 | progressions dans la tonalité du projet → pistes d'accords + basse |
| Piano roll | F7 | crayon / sélection / gomme, grille, durée ; **aperçu de la note à poser** (hauteur, rythme, mesure, temps) |
| Partition | Maj+F7 | portée gravée (Bravura), saisie au clic avec **note fantôme** et bulle explicative |
| Bibliothèque | F8 | 52 instruments par catégorie, 150 boucles |
| Mixeur | F9 | volume, panoramique, muet, solo, vumètres, sortie générale |

- **Barre d'affichage** (sous le transport) : un bouton par panneau (actif = gris clair), plus *Tout ancrer*, *Tout flottant*, *Réinitialiser l'agencement*.
- Chaque panneau : **visible / masqué** indépendamment, **ancré ou flottant** (bouton dans son en-tête, ou glisser son onglet), redimensionnable.
- Bouton d'un panneau ouvert mais caché derrière une fenêtre ou un onglet : il est **ramené au premier plan** au lieu d'être fermé.
- Tout masqué → bandeau « Restaurer la vue par défaut ».
- **Disposition mémorisée** dans `%LOCALAPPDATA%\SolfegeQuest\native\workspace.json` **et** dans le `.sqproj` (champ `ui`) : un projet rouvert retrouve ses fenêtres.

## Couleur de piste facultative

- Par défaut **aucune couleur** (gris neutre) ; les couleurs automatiques des anciens projets redeviennent neutres.
- Clic droit sur l'en-tête › *Couleur de la piste…* ou clic sur la **pastille** de l'en-tête : bordeaux, carmin, ambre, sauge,
  turquoise, ardoise, prune, blanc cassé, *Aucune couleur*, ou couleur personnalisée.
- Rendu : liseré dans l'en-tête, teinte des régions, notes du piano roll, haut des tranches du mixeur, pastille dans l'en-tête des panneaux.
- Enregistré dans la piste (`color`, `colorSet`) → inclus dans le `.sqproj` et dans **Annuler / Rétablir** (Ctrl+Z / Ctrl+Maj+Z).

## Touches macOS 27 « Golden Gate »

- **Barre d'outils unifiée** : barre du haut et transport forment un seul bloc, sans couture.
- **Barre latérale bord à bord** dans Studio (Instruments), du bord gauche jusqu'en bas.
- **Rayon d'angle uniforme** (`Theme::kRadius`) pour les fenêtres, panneaux, menus et cartes.
- **Menus contextuels épurés** : plus d'icônes devant les commandes.
- **Partout** : cartes de l'accueil et de l'Éducation en verre teinté, icônes d'application « en couches », bords plus contrastés, seul le panneau actif est souligné en bleu.
- **Icônes recentrées** : chaque icône est placée selon son dessin réel (`drawLabel`) — au centre exact quand elle est seule, au centre optique du texte quand elle l'accompagne.
- **Verre** limité au piano flottant et à la barre latérale du Studio : bord lumineux, réfraction régulière, contraste net. Réglage **teinté / clair** (bouton goutte), mémorisé dans workspace.json. La composition reste sans verre.

## Piano flottant (`src/piano.cpp`)

Bouton clavier en haut à droite (ou **Ctrl+K**), disponible dans tous les modes. Fenêtre flottante, déplaçable par la poignée et redimensionnable ; le nombre d'octaves suit la largeur.

- Joue le son de la piste sélectionnée (piano à queue sinon). Les notes sont **tenues** tant que la touche est enfoncée ; on peut glisser la souris d'une touche à l'autre.
- Clavier d'ordinateur : QWERTY `A S D F G H J K L ;` (blanches) et `W E T Y U O P` (noires) ; AZERTY détecté automatiquement sous Windows : `Q S D F G H J K L M` et `Z E T Y U O P`. Octave : `Z`/`X` (AZERTY : `W`/`X`), vélocité : `C`/`V`. Inactif pendant une saisie de texte.
- **Saisie** : chaque note jouée est écrite dans la région sélectionnée, avec la durée réglée dans le piano roll ; les notes jouées ensemble forment un accord, la position avance au relâchement. Annulable (Ctrl+Z).

## Projets

- Format `.sqproj` identique à l'ancienne version (zip + `project.json`) : les projets existants s'ouvrent ; les champs
  que cette version ne gère pas encore (effets, automation, batteur…) sont **conservés** à l'enregistrement.
- Ctrl+N / Ctrl+O / Ctrl+S (Maj : enregistrer sous) ; sauvegarde automatique dans `%LOCALAPPDATA%\SolfegeQuest\native\autosave.json`.
- Échelle de l'interface par écran (− 85 % +, Ctrl+Alt+= / − / 0), adaptée au DPI de l'écran.

## État du portage (honnête)

| Volet | État |
|---|---|
| Composition | **fait** : panneaux ci-dessus, lecture audio (échantillons réels pour piano, guitares, cordes, vents, basse, orgue, batterie ; synthèses pour les autres), boucle, métronome, tempo, tonalité, mesure |
| Accueil | **fait** : carrousel façon GarageBand, raccourcis vers les panneaux |
| Studio | partiel : console de mixage et choix des instruments ; **à porter** : pédalier, amplis, effets, enregistreur micro, accordeur, boîte à rythmes |
| Éducation | partiel : programme des 11 chapitres ; **à porter** : contenu des 75 leçons, 16 exercices, outils, glossaire |
| Exports | **à porter** : WAV, MP3, MIDI, MusicXML, SVG/PNG de partition |

## Ressources (`assets/`) et outils

- `tools/extract_assets.py` : extrait de l'ancienne application web (`../solfegequest-app`) les échantillons MP3 (`samples.bin`),
  les polices (Inter, Fraunces, Bravura) et les données (`data.json` : instruments, boucles, progressions, projet de démo, chapitres).
- `tools/make_icons.py` : icônes Iconoir (MIT) + dessins maison géométriques (`tools/icons_custom`) → `src/icons.hpp` + `src/icons_svg.inc`.
- `tools/make_symbols.py` : ♭ ♮ ♯ et flèches (DejaVu Sans) → `Symbols.ttf`.

## Limites

- L'exe Windows a été **compilé** et inspecté (sous-système GUI, DLL système uniquement, ressources, version 2.0.0) mais **pas exécuté sous Windows** :
  Wine plante au démarrage dans l'environnement de construction. Tout le code commun (interface, audio, projet) a été exécuté et testé sur la
  version Linux (captures, clics simulés, lecture audio sur périphérique nul, aller-retour `.sqproj`).
- Nécessite Windows 8.1 ou plus récent (Direct3D 11, `d3dcompiler_47.dll`). Non signé : SmartScreen peut demander confirmation.

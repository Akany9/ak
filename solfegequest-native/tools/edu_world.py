#!/usr/bin/env python3
"""Chapitre d'Éducation « Rythmes, gammes et styles du monde » → assets/edu.json et assets/data.json (eduChapters).

Textes originaux rédigés pour Music Learning. Les notions (clave, ligne standard 12/8, tala, modes, accords de jazz,
chaîne de synthèse soustractive, réglages de mixage) sont de la théorie générale enseignée dans les manuels libres
et les cours universitaires cités en fin de leçon ; aucun passage n'en est recopié.

    python3 tools/edu_world.py assets/edu.json assets/data.json
"""
import json
import sys

SRC = ("<b>Pour aller plus loin</b> (ressources libres) : <i>Open Music Theory</i> (Gotham, Gullings, Hamm, Hughes, Jarvis, "
       "Lavengood, Peterson, CC BY-SA 4.0) ; <i>Fundamentals of Music Theory</i> (Université d’Édimbourg, CC BY-SA 4.0) ; "
       "Godfried Toussaint, <i>The Geometry of Musical Rhythm</i> ; Kofi Agawu, <i>The African Imagination in Music</i>.")


def P(x): return {'t': 'p', 'x': x}
def H(x): return {'t': 'h', 'x': x}
def KEY(*x): return {'t': 'key', 'x': list(x)}
def NOTE(x, k='tip'): return {'t': 'note', 'k': k, 'x': x}
def STAFF(s, cap): return {'t': 'staff', 's': s, 'cap': cap}
def PULSE(*items): return {'t': 'pulse', 'items': [list(i) for i in items]}
def LISTEN(*items): return {'t': 'listen', 'items': [list(i) for i in items]}
def SCALE(root, typ, title, cap='', bpm=100): return {'t': 'scale', 'root': root, 'type': typ, 'title': title, 'bpm': bpm, 'cap': cap}
def CHORDS(*items, cap=''): return {'t': 'chords', 'items': [list(i) for i in items], 'cap': cap}
def TABLE(head, rows, cap=''): return {'t': 'table', 'head': head, 'rows': rows, 'cap': cap}
def UL(*x): return {'t': 'ul', 'x': list(x)}
def DEFS(*items): return {'t': 'defs', 'items': [list(i) for i in items]}
def QUIZ(q, o, a, why): return {'t': 'quiz', 'q': q, 'o': o, 'a': a, 'why': why}


LESSONS = [
    {'id': 'w1', 'n': 'Clave, tresillo et habanera', 'min': 9, 'b': [
        P("Une grande partie des musiques d’Afrique, des Caraïbes et d’Amérique latine s’organise autour d’une <b>ligne-guide</b> : "
          "un court motif frappé en boucle (sur des claves, une cloche, un bord de caisse) sur lequel tous les musiciens se calent. "
          "Ce motif n’est pas un accompagnement : c’est la <b>boussole rythmique</b> du morceau."),
        H("Le tresillo : 3 + 3 + 2"),
        P("Divisez une mesure à 4/4 en huit croches et frappez la 1ʳᵉ, la 4ᵉ et la 7ᵉ : vous obtenez le <b>tresillo</b> "
          "(« petit trois » en espagnol). Il est présent du Congo à Cuba, de la Nouvelle-Orléans au reggaeton."),
        STAFF("perc 4/4 | x:q. x:q. x:q | x:q. x:q. x:q |]", "Le tresillo : deux noires pointées et une noire (3 + 3 + 2 croches)."),
        PULSE(["Tresillo + pulsation", "perc 4/4 | x:q. x:q. x:q | x:q. x:q. x:q | x:q. x:q. x:q | x:w |]", 96, "3 + 3 + 2"]),
        H("La clave de son (3-2 et 2-3)"),
        P("La <b>clave</b> s’étale sur deux mesures. Le côté « 3 » reprend le tresillo, le côté « 2 » frappe les temps 2 et 3. "
          "Selon la mélodie, on joue la clave <b>3-2</b> ou <b>2-3</b> : on dit que la musique est « en clave » quand mélodie, "
          "basse et percussions respectent ce sens."),
        STAFF("perc 4/4 | x:q. x:q. x:q | r:q x:q x:q r:q |]", "Clave de son 3-2 : le côté « 3 » (tresillo) puis le côté « 2 » (temps 2 et 3)."),
        STAFF("perc 4/4 | r:q x:q x:q r:q | x:q. x:q. x:q |]", "La même clave en 2-3 : on commence par le côté « 2 »."),
        STAFF("perc 4/4 | x:q. x:h x:e | r:q x:q x:q r:q |]", "Clave de rumba : la 3ᵉ frappe du côté « 3 » est retardée d’une croche, ce qui tend le rythme."),
        H("Habanera et clave de bossa nova"),
        STAFF("perc 2/4 | x:e. x:s x:e x:e | x:e. x:s x:e x:e |]", "La <b>habanera</b> (Cuba, XIXᵉ siècle), ancêtre du tango argentin."),
        STAFF("perc 4/4 | x:q. x:q. x:q | r:q x:q. x:q. r:e |]", "Clave de <b>bossa nova</b> : 3 + 3 + 4 + 3 + 3 croches sur deux mesures."),
        NOTE("Dans la Composition, ouvrez la <b>Bibliothèque</b> → <b>Boucles</b> → style <b>Son cubain</b> ou <b>Bossa nova</b> : "
             "la piste « Clave 3-2 et maracas » joue exactement la clave ci-dessus, avec la basse tumbao et le tres."),
        KEY("Le <b>tresillo</b> = 3 + 3 + 2 croches.", "La <b>clave</b> dure deux mesures : un côté « 3 », un côté « 2 ».",
            "Tout l’orchestre se cale sur le sens de la clave (3-2 ou 2-3)."),
        QUIZ("Combien de croches séparent les frappes du tresillo ?", ["2 + 2 + 4", "3 + 3 + 2", "4 + 2 + 2", "3 + 2 + 3"], 1,
             "Le tresillo regroupe les huit croches en <b>3 + 3 + 2</b>."),
        QUIZ("Dans une clave de son 3-2, sur quels temps tombe le côté « 2 » ?", ["1 et 3", "2 et 4", "2 et 3", "1 et 2"], 2,
             "Le côté « 2 » frappe les <b>temps 2 et 3</b> de la seconde mesure."),
        QUIZ("Qu’est-ce qui distingue la clave de rumba de la clave de son ?", ["Elle est plus lente", "La 3ᵉ frappe du côté « 3 » est retardée",
             "Elle n’a que deux frappes", "Elle se joue en 3/4"], 1, "Dans la clave de rumba, la dernière frappe du côté « 3 » arrive une croche plus tard."),
        NOTE(SRC),
    ]},
    {'id': 'w2', 'n': 'Le 12/8 africain et la ligne standard', 'min': 9, 'b': [
        P("En Afrique de l’Ouest (traditions ewe, yoruba, akan) et dans leurs héritages cubains (bembé, abakuá) ou brésiliens, beaucoup "
          "de musiques reposent sur un cycle de <b>douze pulsations rapides</b>, que l’on écrit le plus souvent en <b>12/8</b>. "
          "Le danseur sent souvent <b>quatre grands temps</b> (quatre noires pointées) pendant que la cloche dessine un motif asymétrique."),
        H("La ligne standard à sept frappes"),
        STAFF("perc 12/8 | x:q x:q x:e x:q x:q x:q x:e |]", "La « ligne standard » (cloche gankogui, agogo) : 2 + 2 + 1 + 2 + 2 + 2 + 1 croches."),
        PULSE(["Ligne standard + pulsation", "perc 12/8 | x:q x:q x:e x:q x:q x:q x:e | x:q x:q x:e x:q x:q x:q x:e | x:q x:q x:e x:q x:q x:q x:e |]", 100,
               "écoutez les quatre grands temps"]),
        P("Ce motif a une propriété remarquable : il a la même structure d’intervalles que la <b>gamme majeure</b> (2 2 1 2 2 2 1). "
          "Les théoriciens du rythme l’ont souvent remarqué : sept frappes réparties le plus régulièrement possible parmi douze cases."),
        H("Trois contre deux : la polyrythmie"),
        P("Sur un même cycle de six croches, on peut frapper <b>deux</b> noires pointées ou <b>trois</b> noires : les deux "
          "divisions coexistent. C’est la base de la <b>polyrythmie</b> africaine et de l’hémiole occidentale."),
        STAFF("perc 6/8 | x:q. x:q. | x:q x:q x:q |]", "Deux temps pointés (6/8) puis trois noires sur la même durée (hémiole)."),
        TABLE(["Pulsations", "1", "2", "3", "4", "5", "6", "7", "8", "9", "10", "11", "12"],
              [["Cloche", "●", "", "●", "", "●", "●", "", "●", "", "●", "", "●"],
               ["Hochet", "●", "●", "●", "●", "●", "●", "●", "●", "●", "●", "●", "●"],
               ["Grands temps", "●", "", "", "●", "", "", "●", "", "", "●", "", ""]],
              "La cloche, le hochet qui marque chaque pulsation et les quatre temps du danseur."),
        NOTE("Boucles prêtes à jouer : style <b>Bembé (12/8)</b> (cloche, hochet, tambours, balafon enregistré, chœur) et "
             "<b>Highlife</b> (cloche en clave, guitares imbriquées)."),
        KEY("Le cycle africain courant compte <b>12 pulsations</b> (12/8).", "La <b>ligne standard</b> a 7 frappes : 2 2 1 2 2 2 1.",
            "<b>Trois contre deux</b> : deux divisions du temps jouées en même temps."),
        QUIZ("Combien de frappes compte la ligne standard du 12/8 ?", ["5", "6", "7", "8"], 2, "Sept frappes, groupées 2 2 1 2 2 2 1."),
        QUIZ("Quelle gamme a la même suite d’intervalles que la ligne standard ?", ["La pentatonique", "La gamme majeure", "La gamme par tons", "La gamme chromatique"], 1,
             "Tons et demi-tons de la gamme majeure : 2 2 1 2 2 2 1 demi-tons."),
        NOTE(SRC),
    ]},
    {'id': 'w3', 'n': 'Grooves : swing, backbeat, one drop', 'min': 8, 'b': [
        H("Le swing : des croches inégales"),
        P("En jazz, en blues et en soul, deux croches écrites se jouent le plus souvent <b>inégales</b> : la première plus longue, "
          "la seconde plus courte, proches d’un <b>triolet</b> noire-croche. C’est le <b>swing</b> (ou <b>shuffle</b> quand il est appuyé)."),
        STAFF("perc 4/4 | x:e x:e x:e x:e x:e x:e x:e x:e |]", "Écrit : des croches égales…"),
        STAFF("perc 4/4 | {3 x:q x:e } {3 x:q x:e } {3 x:q x:e } {3 x:q x:e } |]", "… joué « swing » : chaque temps divisé en triolet long-court."),
        H("Le backbeat"),
        P("Le rock, la soul et le RnB accentuent les <b>temps 2 et 4</b> à la caisse claire : c’est le <b>backbeat</b>. "
          "La soul de Detroit (Motown) frappe parfois la caisse claire sur <b>les quatre temps</b>, doublée d’un tambourin."),
        PULSE(["Backbeat (2 et 4)", "perc 4/4 | x:q >x:q x:q >x:q | x:q >x:q x:q >x:q |]", 100, "accent sur 2 et 4"]),
        H("Le one drop (reggae)"),
        P("Le reggae inverse le schéma : grosse caisse et bord de caisse frappent <b>ensemble sur le 3ᵉ temps seulement</b> ; "
          "la guitare « skank » répond sur 2 et 4 et l’orgue fait des « bulles » sur les contretemps."),
        STAFF("perc 4/4 | r:h x:q r:q | r:h x:q r:q |]", "One drop : le 1ᵉʳ temps est laissé vide, tout tombe sur le 3ᵉ."),
        DEFS(["Ghost notes", "Notes très douces de caisse claire entre les temps, qui « remplissent » le groove (funk, RnB, néo-soul)."],
             ["Laid-back", "Jouer très légèrement après le temps : typique de la néo-soul, où la caisse claire semble « traîner »."],
             ["Pocket", "Le « poche » : la stabilité du groove partagée par la basse et la batterie."]),
        NOTE("Écoutez les styles <b>Soul / Motown</b>, <b>RnB néo-soul</b> (charleston traînant), <b>Jazz swing</b> et <b>Reggae (one drop)</b> "
             "dans l’onglet Boucles."),
        KEY("<b>Swing</b> : croches inégales, proches du triolet.", "<b>Backbeat</b> : accents sur 2 et 4.", "<b>One drop</b> : tout sur le 3ᵉ temps."),
        QUIZ("Dans le reggae « one drop », où tombe la grosse caisse ?", ["Sur 1 et 3", "Sur les 4 temps", "Sur le 3ᵉ temps", "Sur 2 et 4"], 2,
             "Grosse caisse et rimshot ensemble sur le <b>3ᵉ temps</b>, le 1ᵉʳ est laissé vide."),
        QUIZ("À quoi ressemble une paire de croches swing ?", ["Deux doubles croches", "Un triolet noire-croche", "Une croche pointée-double", "Deux noires"], 1,
             "Le swing se rapproche d’un <b>triolet</b> : une noire (2/3 du temps) et une croche (1/3)."),
        NOTE(SRC),
    ]},
    {'id': 'w4', 'n': 'Gammes du monde', 'min': 10, 'b': [
        P("La gamme majeure n’est qu’une possibilité parmi beaucoup d’autres. Chaque tradition choisit ses notes ; voici quelques gammes "
          "que l’on retrouve dans les boucles et les instruments du logiciel. Elles sont ici ramenées au <b>tempérament égal</b> "
          "du piano, ce qui simplifie certaines traditions (gamelan, musiques arabes et indiennes utilisent d’autres intervalles)."),
        SCALE("Do", "pmaj", "pentatonique majeure", "Cinq notes sans demi-ton : Chine (gong, shang, jue, zhi, yu), Afrique de l’Ouest, folk, "
              "et une approche du slendro javanais."),
        SCALE("La", "pmin", "pentatonique mineure", "La gamme des solos de blues et de rock, très présente au Sahel."),
        SCALE("La", "in", "gamme in (Japon)", "Pentatonique avec demi-tons (miyako-bushi) : koto, shamisen, chansons traditionnelles."),
        SCALE("Mi", "hijaz", "hijaz (phrygien dominant)", "Seconde augmentée entre la 2ᵉ et la 3ᵉ note : Maghreb, Moyen-Orient, Balkans, flamenco."),
        SCALE("Ré", "dor", "dorien", "Mineur à sixte majeure : jazz modal, afrobeat, funk, musiques celtiques."),
        SCALE("Do", "blues", "blues", "Pentatonique mineure + quinte diminuée (« blue note »)."),
        SCALE("Sol", "bebop", "bebop de dominante", "Mixolydien + septième majeure de passage : les lignes de bebop tombent ainsi sur les temps."),
        TABLE(["Gamme", "Intervalles (demi-tons)", "Où l’entendre ?"],
              [["Pentatonique majeure", "2 2 3 2 3", "Chine, Afrique de l’Ouest, gamelan (slendro, approché)"],
               ["Gamme in", "1 4 2 1 4", "Japon"],
               ["Hijaz", "1 3 1 2 1 2 2", "Maghreb, Moyen-Orient, flamenco"],
               ["Dorien", "2 1 2 2 2 1 2", "Afrobeat, jazz modal, funk"],
               ["Blues", "3 2 1 1 3 2", "Blues, rock, soul"]]),
        NOTE("Les styles <b>Japon (gamme in)</b>, <b>Chine (pentatonique)</b>, <b>Gamelan</b> et <b>Inde (tintal)</b> de l’onglet Boucles "
             "utilisent ces gammes, jouées sur la cithare dan tranh, le balafon, la mbira et la kalimba enregistrés."),
        QUIZ("Combien de notes compte une gamme pentatonique ?", ["4", "5", "6", "7"], 1, "« Penta » = cinq."),
        QUIZ("Quel intervalle caractérise la gamme hijaz ?", ["Une seconde augmentée", "Une quarte augmentée", "Une septième majeure", "Aucun demi-ton"], 0,
             "Entre la 2ᵉ et la 3ᵉ note (fa et sol♯ sur mi), il y a une <b>seconde augmentée</b> (trois demi-tons)."),
        QUIZ("Quelle gamme est utilisée par les koto et shamisen japonais ?", ["La gamme in", "La gamme par tons", "La gamme bebop", "La mineure harmonique"], 0,
             "La <b>gamme in</b> (miyako-bushi) : pentatonique avec deux demi-tons."),
        NOTE(SRC),
    ]},
    {'id': 'w5', 'n': 'Accords du jazz, de la soul et du RnB', 'min': 10, 'b': [
        P("La pop se contente souvent d’accords de trois sons. Le jazz, la soul, la bossa nova et le RnB empilent une tierce de plus "
          "(<b>septième</b>), voire deux (<b>neuvième</b>) : les couleurs deviennent plus douces, plus tendues ou plus « urbaines »."),
        CHORDS(["Do", "maj7"], ["Ré", "m7"], ["Sol", "7"], ["Si", "m7♭5"], cap="Les quatre accords de septième les plus courants."),
        CHORDS(["Do", "maj9"], ["La", "m9"], ["Sol", "9"], ["Mi", "7♯9"], cap="Accords de neuvième : couleur néo-soul, bossa nova ; le 7♯9 est l’accord du funk et du rock psychédélique."),
        H("La cadence ii–V–I"),
        P("Le cœur de l’harmonie jazz est l’enchaînement <b>ii – V – I</b> (ré m7 → sol 7 → do maj7 en do majeur). "
          "La septième d’un accord descend d’un demi-ton vers la tierce du suivant : c’est ce qui donne ce glissement si fluide."),
        LISTEN(["ii – V – I en do", "treble 4/4 | [D4 F4 A4 C5]:w | [D4 F4 G4 B4]:w | [E4 G4 B4 C5]:w |]", 72],
               ["Néo-soul (neuvièmes)", "treble 4/4 | [A3 C4 E4 G4 B4]:w | [D4 F4 A4 C5 E5]:w | [F3 A3 C4 E4 G4]:w | [E3 G#3 B3 D4 F4]:w |]", 66]),
        UL("<b>Soul / gospel</b> : accords pleins, mouvements de basse chromatiques, quatrièmes et sixtes ajoutées.",
           "<b>Bossa nova</b> : maj7, m7 et 9 en renversements serrés, jouées au pouce et aux doigts.",
           "<b>RnB néo-soul</b> : neuvièmes et onzièmes, accords « suspendus » qui ne se résolvent pas."),
        NOTE("Dans la Composition, la vue <b>Accords</b> propose des progressions de jazz ; cochez « Glisser entre les accords » pour lier les voix."),
        QUIZ("Quelle est la cadence typique du jazz ?", ["I – IV – V", "ii – V – I", "I – vi – IV – V", "i – VII – VI"], 1,
             "<b>ii – V – I</b> : ré m7, sol 7, do maj7 en do majeur."),
        QUIZ("Combien de notes contient un accord de neuvième ?", ["3", "4", "5", "6"], 2, "Fondamentale, tierce, quinte, septième, neuvième : <b>5</b> notes."),
        NOTE(SRC),
    ]},
    {'id': 'w6', 'n': 'Cycles : tala indien et gamelan', 'min': 8, 'b': [
        P("Certaines traditions ne pensent pas en mesures mais en <b>cycles</b> : un nombre fixe de temps qui revient sans cesse, "
          "ponctué par des repères sonores."),
        H("Le tintal (Inde du Nord)"),
        P("Le <b>tintal</b> compte <b>seize temps</b> (4 + 4 + 4 + 4). Le joueur de tabla récite et joue des <b>bols</b>, syllabes qui "
          "désignent chaque frappe. Le 1ᵉʳ temps (<b>sam</b>) est le point d’arrivée ; le 9ᵉ (<b>khali</b>, « vide ») se joue sans la "
          "résonance grave et se marque d’un geste de la main ouverte."),
        TABLE(["Section", "Temps 1", "2", "3", "4"],
              [["1 (sam)", "dha", "dhin", "dhin", "dha"], ["2", "dha", "dhin", "dhin", "dha"], ["3 (khali)", "dha", "tin", "tin", "ta"], ["4", "ta", "dhin", "dhin", "dha"]],
              "Le theka (formule de base) du tintal."),
        STAFF("perc 4/4 | >x:q x:q x:q x:q | >x:q x:q x:q x:q | x:q x:q x:q x:q | >x:q x:q x:q x:q |]", "Seize temps : accents sur les sections 1, 2 et 4, khali sur la 3ᵉ."),
        H("Le gamelan (Java, Bali)"),
        P("Dans le gamelan, la phrase (<b>gongan</b>) se termine toujours par le grand <b>gong</b>. Les petits gongs (kenong, kempul) "
          "en marquent les subdivisions. À Bali, deux musiciens jouent les <b>kotekan</b> : deux parties imbriquées (polos et sangsih) "
          "qui, ensemble, forment une ligne très rapide qu’aucun ne joue seul."),
        NOTE("Boucles : style <b>Inde (tintal)</b> (tabla figuré par darbouka et congas, bourdon de tanpura) et <b>Gamelan</b> "
             "(balungan, kotekan polos et sangsih sur deux pistes, gong)."),
        QUIZ("Combien de temps compte le tintal ?", ["8", "12", "16", "10"], 2, "Seize temps : 4 + 4 + 4 + 4."),
        QUIZ("Comment s’appelle le 9ᵉ temps du tintal, joué sans résonance grave ?", ["Sam", "Khali", "Theka", "Bol"], 1, "Le <b>khali</b> (« vide »)."),
        QUIZ("Que sont les kotekan balinais ?", ["Des gongs graves", "Deux parties imbriquées", "Un tambour", "Une gamme"], 1,
             "Deux musiciens jouent en alternance pour former une seule ligne très rapide."),
        NOTE(SRC),
    ]},
    {'id': 'w7', 'n': 'Le son du studio : synthés, guitares et mixage', 'min': 10, 'b': [
        H("La synthèse soustractive (synthés analogiques)"),
        P("Les synthétiseurs analogiques des années 1970–1980 suivent tous la même chaîne : des <b>oscillateurs</b> produisent un son riche, "
          "un <b>filtre</b> en retire des harmoniques, un <b>amplificateur</b> en dessine le volume. Des <b>enveloppes</b> et des <b>LFO</b> "
          "font bouger ces réglages dans le temps."),
        DEFS(["Oscillateur", "Dent de scie (brillante, cordes et cuivres), impulsion (creuse, « PWM » quand sa largeur bouge), triangle (douce)."],
             ["Unisson / désaccord", "Plusieurs oscillateurs légèrement désaccordés et répartis en stéréo : nappes larges, « supersaw »."],
             ["Filtre passe-bas", "La <b>coupure</b> règle la brillance, la <b>résonance</b> accentue les harmoniques autour de la coupure."],
             ["ADSR", "Attaque, déclin, maintien, relâchement : le profil du son dans le temps (nappe lente, cuivre rapide, pluck sans maintien)."],
             ["LFO", "Oscillateur très lent qui module la hauteur (vibrato), le filtre (balayage) ou la largeur d’impulsion."]),
        NOTE("Essayez la catégorie <b>Synthés analogiques</b> du navigateur de sons : nappe chaude, cordes synthé, cuivres, PWM, supersaw, "
             "basse ronde, lead mono… Le moteur suit exactement cette chaîne (oscillateurs anti-repliement, filtre résonant, enveloppes)."),
        H("Guitares : quelques réglages de studio"),
        TABLE(["Style", "Micro / son", "Effets typiques"],
              [["Highlife, soukous", "simple bobinage, son clair et aigu", "léger chorus, écho court, compression"],
               ["Jazz", "micro manche, tonalité adoucie", "presque rien, petite pièce"],
               ["Soul, Motown", "son clair, attaque nette", "trémolo, réverbération à plaque"],
               ["Rock des années 60", "crunch d’ampli poussé", "fuzz, réverbération à ressort"],
               ["Reggae", "son clair, basses coupées", "compression, écho à bande"]]),
        H("Le mixage en quatre gestes"),
        UL("<b>Égaliser</b> : couper le grave inutile (guitares, voix), laisser la place à la basse et à la grosse caisse.",
           "<b>Compresser</b> : resserrer les écarts de volume (basse, voix, guitares rythmiques).",
           "<b>Placer</b> : panoramique gauche–droite, profondeur par la réverbération.",
           "<b>Équilibrer</b> : régler les volumes en écoutant l’ensemble, pas chaque piste isolée."),
        QUIZ("Dans un synthé soustractif, quel module retire des harmoniques ?", ["L’oscillateur", "Le filtre", "Le LFO", "L’enveloppe"], 1,
             "Le <b>filtre</b> (passe-bas le plus souvent)."),
        QUIZ("Que signifie le « R » de ADSR ?", ["Résonance", "Relâchement", "Rythme", "Réverbération"], 1, "<b>Relâchement</b> (release) : la fin du son après la note."),
        NOTE(SRC),
    ]},
]

CHAPTER = {'id': 'monde', 'n': 'Rythmes, gammes et styles du monde', 'ic': 'compass', 'c': '#3a8f6a',
           'd': 'Clave et tresillo, 12/8 africain, swing et one drop, gammes du monde, accords du jazz et du RnB, tala indien, '
                'gamelan et sons de studio.', 'lessons': LESSONS}


def main():
    edu_p = sys.argv[1] if len(sys.argv) > 1 else 'assets/edu.json'
    data_p = sys.argv[2] if len(sys.argv) > 2 else 'assets/data.json'
    with open(edu_p, encoding='utf-8') as f:
        edu = json.load(f)
    edu['chapters'] = [c for c in edu['chapters'] if c['id'] != CHAPTER['id']] + [CHAPTER]
    with open(edu_p, 'w', encoding='utf-8') as f:
        json.dump(edu, f, ensure_ascii=False, separators=(',', ':'))
    with open(data_p, encoding='utf-8') as f:
        d = json.load(f)
    mirror = {k: CHAPTER[k] for k in ('id', 'n', 'ic', 'd')}
    mirror['lessons'] = [{'id': l['id'], 'n': l['n'], 'min': l['min']} for l in LESSONS]
    d['eduChapters'] = [c for c in d['eduChapters'] if c['id'] != CHAPTER['id']] + [mirror]
    with open(data_p, 'w', encoding='utf-8') as f:
        json.dump(d, f, ensure_ascii=False, separators=(',', ':'))
    print(f'chapitre « {CHAPTER["n"]} » : {len(LESSONS)} leçons')


if __name__ == '__main__':
    main()

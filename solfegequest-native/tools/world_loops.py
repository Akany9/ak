#!/usr/bin/env python3
"""Boucles de styles du monde (Afrique, Caraïbes, Amérique latine, Asie, soul, jazz, RnB, rock) → assets/data.json.

Écriture originale à partir des formules rythmiques de référence décrites dans les ouvrages et cours d'ethnomusicologie
et de théorie (clave de son 3-2, cloche standard 12/8 du bembé, tumbao, montuno, one drop, theka du tintal, kotekan…).
Aucune transcription d'enregistrement : motifs génériques, harmonies courantes.
Tonalités de référence : do majeur (mode « maj ») ou la mineur (mode « min ») ; la Composition transpose.
Relancer le script remplace les boucles qu'il a déjà écrites (identifiants « W… »).

    python3 tools/world_loops.py assets/data.json
"""
import json
import sys

# ------------------------------------------------------------------ briques
VEL = {'X': 118, 'x': 100, 'o': 80, 'g': 46, '-': 64}


def N(t, d, m, v):
    return {'t': round(t, 4), 'd': round(d, 4), 'm': int(m), 'v': int(v)}


def grid(pat, m, steps=4, dur=0.18, off=0.0, vel=None):
    """motif « x.o.g. » : une case par double croche (steps=4) ou par croche de triolet (steps=3)"""
    vv = dict(VEL, **(vel or {}))
    out, i = [], 0
    for ch in pat.replace('|', '').replace(' ', ''):
        if ch in vv:
            out.append(N(off + i / steps, dur, m, vv[ch]))
        i += 1
    return out


def rep(notes, times, length):
    return [dict(n, t=round(n['t'] + k * length, 4)) for k in range(times) for n in notes]


def line(items, start=0.0, v=88, legato=0.92):
    """mélodie : [(durée en temps, hauteur | [accord] | None), …]"""
    out, t = [], start
    for it in items:
        d, m = it[0], it[1]
        vel = it[2] if len(it) > 2 else v
        if m is not None:
            for x in (m if isinstance(m, list) else [m]):
                out.append(N(t, d * legato, x, vel))
        t += d
    return out


def hits(times, m, d=0.25, v=90):
    return [N(t, d, x, v) for t in times for x in (m if isinstance(m, list) else [m])]


C4 = 60
NOTE = {'C': 0, 'D': 2, 'E': 4, 'F': 5, 'G': 7, 'A': 9, 'B': 11}


def n(s):
    """« C4 », « Bb3 », « F#5 » → MIDI"""
    k = NOTE[s[0]]
    i = 1
    while i < len(s) and s[i] in '#b':
        k += 1 if s[i] == '#' else -1
        i += 1
    return 12 * (int(s[i:]) + 1) + k


def ch(*names):
    return [n(x) for x in names]


STYLES, LOOPS = [], []


def style(sid, name, frm, bpm, mode, info):
    STYLES.append({'id': sid, 'n': name, 'from': frm, 'bpm': bpm, 'mode': mode, 'info': info})
    return sid


def loop(sid, name, cat, inst, bars, notes, vol=0.55, pan=0.0):
    st = next(s for s in STYLES if s['id'] == sid)
    notes = sorted(notes, key=lambda x: (x['t'], x['m']))
    tag = f"{sid} {st['n'].lower()} {st['from'].lower()} {cat.lower()} {name.lower()} "
    LOOPS.append({'n': f"{name} — {st['n']}", 'cat': cat, 'inst': inst, 'bars': bars, 'mode': st['mode'], 'bpm': st['bpm'],
                  'style': sid, 'vol': vol, 'pan': pan, 'tags': tag, 'notes': notes})


# =================================================================== AFRIQUE
s = style('afrobeat', 'Afrobeat', 'Nigeria (Lagos)', 112, 'min',
          "Lagos, fin des années 1960 : batterie très syncopée et foisonnante, shekeré et cloche, basse en ostinato, "
          "deux guitares imbriquées (l'une étouffée en doubles croches, l'autre en accords), orgue et section de cuivres "
          "en riffs ; harmonie statique sur un ou deux accords (mode dorien).")
loop(s, 'Batterie', 'Batterie', 'kit-acoustic', 2,
     rep(grid('x..o..x.o.x..o..', 36) + grid('....x.......x.g.', 38) +
         grid('xoxoxoxoxoxoxoxo', 42, dur=0.1, vel={'x': 84, 'o': 58}) + grid('..............x.', 46, dur=0.2), 2, 4), 0.62)
loop(s, 'Shekeré et cloche', 'Percussions', 'kit-perc', 2,
     rep(grid('x.oox.oox.oox.oo', 70, dur=0.12) + grid('x.x..x.x.x..x.x.', 67, dur=0.15, vel={'x': 88}), 2, 4) +
     rep(grid('..o.x...o.o.x...', 63) + grid('x.......x.......', 64), 2, 4), 0.55, 0.15)
bass = line([(0.75, n('A2')), (0.25, n('A2')), (0.5, None), (0.5, n('C3')), (0.5, n('D3')), (0.25, None), (0.25, n('E3')),
             (0.5, n('G3')), (0.5, n('E3')),
             (0.75, n('A2')), (0.25, n('A2')), (0.5, None), (0.5, n('C3')), (0.5, n('D3')), (0.5, n('C3')), (0.5, n('G2')), (0.5, n('B2'))], v=96)
loop(s, 'Basse ostinato', 'Basse', 'ebass', 2, bass, 0.6)
mute = []
for b in range(8):
    for k, m in enumerate([n('A4'), n('E4'), n('G4'), n('E4')]):
        mute.append(N(b + k * 0.25, 0.12, m, 92 if k == 0 else 70))
loop(s, 'Guitare ténor étouffée', 'Guitare', 'muted', 2, mute, 0.5, -0.3)
loop(s, 'Guitare accords', 'Guitare', 'eclean', 2,
     hits([0.5, 1.75, 2.5, 3.5], ch('A3', 'C4', 'E4', 'G4'), 0.2, 84) + hits([4.5, 5.75, 6.5, 7.5], ch('B3', 'D4', 'F#4', 'A4'), 0.2, 84),
     0.45, 0.3)
loop(s, 'Orgue', 'Clavier', 'organ', 2, hits([0, 1.5, 3], ch('A3', 'C4', 'E4', 'G4'), 0.4, 80) + hits([4, 5.5, 7], ch('D4', 'F#4', 'A4', 'C5'), 0.4, 80), 0.42, -0.15)
loop(s, 'Cuivres riff', 'Vents', 'brass', 4,
     line([(0.5, n('E4')), (0.5, n('G4')), (0.25, n('A4')), (0.75, None), (0.5, n('G4')), (0.5, n('E4')), (1.0, None),
           (0.5, n('D4')), (0.5, n('E4')), (0.5, n('G4')), (0.5, n('E4')), (2.0, None),
           (0.5, n('E4')), (0.5, n('G4')), (0.25, n('A4')), (0.75, None), (0.5, n('C5')), (0.5, n('A4')), (1.0, None),
           (0.75, n('B4')), (0.25, n('A4')), (1.0, n('G4')), (2.0, None)], v=96, legato=0.8), 0.48, 0.2)

s = style('highlife', 'Highlife', 'Ghana', 122, 'maj',
          "Accra et Kumasi, depuis les années 1920 : guitares claires en arpèges croisés (palm-wine), cloche en motif "
          "de clave, congas, basse bondissante et cuivres ; harmonies majeures I–IV–V très chantantes.")
loop(s, 'Batterie', 'Batterie', 'kit-acoustic', 2,
     rep(grid('x.....x.x.......', 36) + grid('....x.......x...', 38) + grid('x.x.x.x.x.x.x.x.', 42, dur=0.1, vel={'x': 70}), 2, 4), 0.55)
loop(s, 'Cloche et congas', 'Percussions', 'kit-perc', 2,
     rep(grid('x..x..x...x.x...', 56, dur=0.15, vel={'x': 84}) + grid('....o.o.....o.oo', 63) + grid('x.......x.......', 64) +
         grid('o.o.o.o.o.o.o.o.', 70, dur=0.1, vel={'o': 60}), 2, 4), 0.52, 0.12)
prog = [ch('C3'), ch('F2'), ch('G2'), ch('C3')]
loop(s, 'Basse', 'Basse', 'ebass', 4,
     sum([line([(1, r[0]), (0.5, r[0] + 7), (0.5, r[0] + 12), (1, r[0] + 4 if i != 2 else r[0] + 5), (1, r[0] + 7)], start=4 * i, v=92)
          for i, r in enumerate(prog)], []), 0.58)
arp = []
chords = [ch('C4', 'E4', 'G4', 'C5'), ch('C4', 'F4', 'A4', 'C5'), ch('B3', 'D4', 'G4', 'B4'), ch('C4', 'E4', 'G4', 'C5')]
for b, c in enumerate(chords):
    order = [c[3], c[1], c[2], c[0], c[3], c[2], c[1], c[2]]
    for k, m in enumerate(order):
        arp.append(N(4 * b + k * 0.5, 0.45, m + 12 if k in (0, 4) else m, 88 if k % 2 == 0 else 70))
loop(s, 'Guitare arpèges', 'Guitare', 'eclean', 4, arp, 0.48, -0.3)
loop(s, 'Guitare palm-wine (nylon)', 'Guitare', 'nylon', 4,
     sum([hits([4 * i + 0.5, 4 * i + 1.5, 4 * i + 2.25, 4 * i + 3.5], c[:3], 0.3, 76) for i, c in enumerate(chords)], []), 0.42, 0.3)
loop(s, 'Trompette', 'Vents', 'trumpet', 4,
     line([(0.5, n('G4')), (0.5, n('A4')), (0.5, n('C5')), (0.5, n('A4')), (1, n('G4')), (1, None),
           (0.5, n('A4')), (0.5, n('C5')), (0.5, n('D5')), (0.5, n('C5')), (1, n('A4')), (1, None),
           (0.5, n('B4')), (0.5, n('D5')), (0.5, n('B4')), (0.5, n('G4')), (1, n('A4')), (1, n('B4')),
           (2, n('C5')), (2, None)], v=92, legato=0.85), 0.42, 0.18)

s = style('bembe', 'Bembé (12/8)', 'Afrique de l\'Ouest · Cuba', 110, 'min',
          "Rythme ternaire à douze pulsations hérité des traditions yoruba et ewe : la cloche joue la « ligne standard » "
          "à sept frappes (x.x.xx.x.x.x), le hochet marque toutes les pulsations, les tambours dialoguent par-dessus. "
          "Chaque temps de la mesure à 4 temps contient trois croches de triolet.")
bell = 'x.x.xx.x.x.x'
loop(s, 'Cloche ligne standard', 'Percussions', 'kit-perc', 2,
     rep(grid(bell, 67, steps=3, dur=0.15, vel={'x': 96}) + grid('oggoggoggogg', 70, steps=3, dur=0.1, vel={'o': 78, 'g': 50}), 2, 4) +
     rep(grid('o..o.oo..o.o', 63, steps=3) + grid('x.....x.....', 64, steps=3) + grid('..g..g..g..g', 62, steps=3), 2, 4), 0.58)
loop(s, 'Tambours graves', 'Batterie', 'kit-acoustic', 2,
     rep(grid('x.....x..x..', 36, steps=3) + grid('...o.....o..', 41, steps=3, vel={'o': 72}), 2, 4), 0.5)
bal = []
seq = [n('A4'), n('C5'), n('E5'), n('C5'), n('D5'), n('C5'), n('A4'), n('G4'), n('A4'), n('E4'), n('G4'), n('A4')]
for b in range(8):
    for k, m in enumerate(seq):
        if (b + k) % 5 == 4:
            continue
        bal.append(N((b * 12 + k) / 3, 0.25, m, 92 if k % 3 == 0 else 72))   # b : mesure (12 croches de triolet)
bal = [x for x in bal if x['t'] < 8]
loop(s, 'Balafon', 'Monde', 'balafon', 2, bal, 0.5, -0.2)
loop(s, 'Basse ostinato', 'Basse', 'upbass', 2,
     line([(1, n('A2')), (2 / 3, n('E2')), (1 / 3, n('G2')), (1, n('A2')), (1, n('C3')),
           (1, n('A2')), (2 / 3, n('E2')), (1 / 3, n('G2')), (2, n('A2'))], v=94), 0.55)
loop(s, 'Chœur réponse', 'Voix', 'choir', 4,
     line([(1, n('E4')), (1, n('E4')), (2 / 3, n('D4')), (1 / 3, n('C4')), (1, n('A3')), (4, None),
           (1, n('C4')), (1, n('D4')), (1, n('E4')), (1, n('A3'))], v=84), 0.45)

s = style('amapiano', 'Amapiano', 'Afrique du Sud', 112, 'min',
          "Johannesburg et Pretoria, milieu des années 2010 : « log drum » (basse percussive glissée), shakers en doubles "
          "croches, grosse caisse sobre, claps et rimshots syncopés, accords de piano jazzy (septièmes, neuvièmes) et nappes.")
loop(s, 'Batterie', 'Batterie', 'kit-acoustic', 2,
     rep(grid('x...x...x...x...', 36, vel={'x': 92}) + grid('......o.....o..o', 37) + grid('....x.......x...', 39, vel={'x': 80}) +
         grid('..o...o...o...o.', 46, dur=0.12, vel={'o': 56}), 2, 4), 0.55)
loop(s, 'Shakers', 'Percussions', 'kit-perc', 2,
     rep(grid('xoooxoooxoooxooo', 84, dur=0.1, vel={'x': 82, 'o': 54}) + grid('...o.....o...o..', 76, dur=0.1, vel={'o': 66}), 2, 4), 0.48, 0.2)
log = []
pat = [(0, n('A1'), 0.7), (0.75, n('A1'), 0.4), (1.5, n('C2'), 0.5), (2.5, n('E2'), 0.4), (3.0, n('D2'), 0.6),
       (4, n('F1'), 0.7), (4.75, n('F1'), 0.4), (5.5, n('A1'), 0.5), (6.5, n('C2'), 0.4), (7.0, n('G1'), 0.7)]
for t, m, d in pat:
    log.append(dict(N(t, d, m, 110), gl=-2 if d >= 0.6 else 0, gs=0.55, gc=1) if d >= 0.6 else N(t, d, m, 104))
loop(s, 'Log drum (basse glissée)', 'Basse', 'an-bass', 2, log, 0.62)
loop(s, 'Piano accords', 'Clavier', 'grand', 2,
     hits([0.5, 1.75, 3.5], ch('C4', 'E4', 'G4', 'B4'), 0.6, 76) + hits([4.5, 5.75, 7.5], ch('C4', 'F4', 'A4', 'E5'), 0.6, 76), 0.48, -0.1)
loop(s, 'Nappe', 'Synthé', 'an-pad', 2, hits([0], ch('A3', 'C4', 'E4', 'G4'), 3.9, 70) + hits([4], ch('F3', 'A3', 'C4', 'E4'), 3.9, 70), 0.4, 0.15)

# =================================================================== CARAÏBES · AMÉRIQUE LATINE
s = style('son', 'Son cubain', 'Cuba (Santiago, La Havane)', 96, 'maj',
          "Racine de la salsa : clave de son 3-2 (frappes sur 1, 2+ et 4 puis sur 2 et 3), bongos en « martillo », congas "
          "en tumbao (claqué sur 2, ouvertes sur 4 et 4+), güiro, maracas, basse anticipée (2+ et 4) et tres en montuno.")
clave = grid('x..x..x.....x...|....x...x.......', 75, dur=0.12, vel={'x': 100})
loop(s, 'Clave 3-2 et maracas', 'Percussions', 'kit-perc', 2,
     clave + rep(grid('xoxoxoxoxoxoxoxo', 70, dur=0.08, vel={'x': 70, 'o': 48}), 2, 4) +
     rep(grid('x.o.x.o.x.o.x.o.', 73, dur=0.2, vel={'x': 72, 'o': 52}), 2, 4), 0.55, 0.1)
loop(s, 'Bongos martillo et congas', 'Percussions', 'kit-perc', 2,
     rep(grid('x.o.g.o.x.o.g.oo', 60, dur=0.1) + grid('....x...........', 62, vel={'x': 104}) + grid('............x.x.', 64), 2, 4), 0.52, -0.12)
tumbao = []
for i, (r, f) in enumerate([(n('C3'), n('G2')), (n('F2'), n('C3')), (n('G2'), n('D3')), (n('C3'), n('G2'))]):
    tumbao += [N(4 * i + 1.5, 2.3, r, 96), N(4 * i + 3, 0.9, f, 86)]
loop(s, 'Basse tumbao', 'Basse', 'upbass', 4, tumbao, 0.58)
mont = []
for b, c in enumerate([ch('C4', 'E4', 'G4'), ch('C4', 'F4', 'A4'), ch('B3', 'D4', 'G4'), ch('C4', 'E4', 'G4')]):
    for t, idx in [(0, 0), (0.5, 2), (1.5, 1), (2, 0), (2.5, 2), (3.5, 1)]:
        mont += [N(4 * b + t, 0.4, c[idx], 88), N(4 * b + t, 0.4, c[idx] + 12, 74)]
loop(s, 'Tres montuno (octaves)', 'Guitare', 'nylon', 4, mont, 0.5, 0.28)
loop(s, 'Piano montuno', 'Clavier', 'grand', 4,
     sum([hits([4 * i + t for t in (0.5, 1.5, 2.0, 3.0, 3.5)], c, 0.35, 80) for i, c in enumerate(
         [ch('E4', 'G4', 'C5'), ch('F4', 'A4', 'C5'), ch('D4', 'G4', 'B4'), ch('E4', 'G4', 'C5')])], []), 0.48, -0.25)
loop(s, 'Trompette', 'Vents', 'trumpet', 4,
     line([(1.5, None), (0.5, n('G4')), (0.5, n('C5')), (0.5, n('E5')), (1, n('D5')), (0.5, n('C5')), (0.5, n('A4')), (1, n('C5')), (2, None),
           (0.5, n('B4')), (0.5, n('D5')), (1, n('G5')), (0.5, n('F5')), (0.5, n('D5')), (1, n('E5')), (3, None)], v=94, legato=0.85), 0.42, 0.2)

s = style('bossa', 'Bossa nova', 'Brésil (Rio de Janeiro)', 128, 'maj',
          "Rio, fin des années 1950 : guitare nylon au pouce sur les temps (basse) et accords syncopés aux doigts, "
          "batterie aux balais avec le rim en clave de bossa, accords de septième et neuvième, chant intime.")
bchords = [(ch('C3'), ch('E3', 'B3', 'D4', 'G4')), (ch('D3'), ch('F3', 'C4', 'E4', 'A4')), (ch('G2'), ch('F3', 'B3', 'E4', 'A4')),
           (ch('C3'), ch('E3', 'B3', 'D4', 'G4'))]
gtr = []
for b, (root, up) in enumerate(bchords):
    gtr += hits([4 * b, 4 * b + 1.5, 4 * b + 2, 4 * b + 3.5], root, 0.9, 84)
    gtr += hits([4 * b, 4 * b + 0.75, 4 * b + 1.5, 4 * b + 2.5, 4 * b + 3.25], up, 0.55, 70)
loop(s, 'Guitare nylon (batida)', 'Guitare', 'nylon', 4, gtr, 0.55)
loop(s, 'Batterie (rim en clave)', 'Batterie', 'kit-jazz', 2,
     rep(grid('x.....xxx.....xx', 36, vel={'x': 70}), 2, 4) + grid('x..x..x...x..x..|..x..x...x..x...', 37, dur=0.1, vel={'x': 78}) +
     rep(grid('oooooooooooooooo', 42, dur=0.08, vel={'o': 48}), 2, 4), 0.5)
loop(s, 'Basse', 'Basse', 'upbass', 4,
     sum([line([(1.5, r[0]), (0.5, r[0] + 7), (1.5, r[0] + 7), (0.5, r[0])], start=4 * i, v=86) for i, (r, _) in enumerate(bchords)], []), 0.52)
loop(s, 'Shaker', 'Percussions', 'kit-perc', 1, grid('xoooxoooxoooxooo', 70, dur=0.08, vel={'x': 66, 'o': 42}), 0.38, 0.2)
loop(s, 'Flûte', 'Vents', 'flute', 4,
     line([(1, n('E5')), (0.5, n('D5')), (0.5, n('E5')), (1, n('G5')), (1, n('E5')), (1.5, n('D5')), (0.5, n('C5')), (2, n('A4')),
           (1, n('B4')), (0.5, n('A4')), (0.5, n('B4')), (1, n('D5')), (1, n('C5')), (4, None)], v=78), 0.42, 0.15)

s = style('reggae', 'Reggae (one drop)', 'Jamaïque (Kingston)', 76, 'min',
          "Kingston, fin des années 1960 : « one drop » (grosse caisse et rim ensemble sur le 3ᵉ temps seulement), "
          "charleston en croches ternaires, guitare « skank » sur 2 et 4, orgue en « bubble », basse ronde et chantante.")
loop(s, 'Batterie one drop', 'Batterie', 'kit-acoustic', 1,
     grid('........x.......', 36) + grid('........x.......', 37) + grid('x.ox.ox.ox.o', 42, steps=3, dur=0.1, vel={'x': 70, 'o': 46}), 0.55)
loop(s, 'Guitare skank', 'Guitare', 'eclean', 2,
     hits([1, 3], ch('A3', 'C4', 'E4'), 0.15, 90) + hits([5, 7], ch('D4', 'F4', 'A4'), 0.15, 90), 0.42, 0.3)
loop(s, 'Orgue bubble', 'Clavier', 'organ', 2,
     hits([0.5, 1.5, 2.5, 3.5], ch('A3', 'C4', 'E4'), 0.2, 64) +
     hits([4.5, 5.5, 6.5, 7.5], ch('D4', 'F4', 'A4'), 0.2, 64), 0.38, -0.25)
loop(s, 'Basse', 'Basse', 'ebass', 2,
     line([(1, n('A2')), (0.5, None), (0.5, n('C3')), (0.5, n('E3')), (0.5, n('D3')), (1, n('C3')),
           (1, n('D2')), (0.5, None), (0.5, n('F2')), (0.5, n('A2')), (0.5, n('G2')), (1, n('E2'))], v=96), 0.6)

s = style('kompa', 'Kompa', 'Haïti', 118, 'maj',
          "Port-au-Prince, années 1950 : cloche régulière (gong), tom basse et caisse claire en balancement, guitare "
          "solo claire à chorus en arpèges, basse très liée, claviers et cuivres.")
loop(s, 'Batterie et cloche', 'Batterie', 'kit-acoustic', 2,
     rep(grid('x..x..x.x..x..x.', 36, vel={'x': 88}) + grid('....x.......x...', 38) + grid('x.x.x.x.x.x.x.x.', 56, dur=0.12, vel={'x': 70}) +
         grid('...o..o....o..o.', 43, vel={'o': 66}), 2, 4), 0.55)
loop(s, 'Guitare solo (arpèges)', 'Guitare', 'eclean', 4,
     sum([[N(4 * b + k * 0.5, 0.4, m, 86 if k % 2 == 0 else 66) for k, m in enumerate([c[0], c[2], c[1] + 12, c[2], c[0] + 12, c[2], c[1], c[2]])]
          for b, c in enumerate([ch('C4', 'E4', 'G4'), ch('D4', 'F4', 'A4'), ch('B3', 'D4', 'G4'), ch('C4', 'E4', 'G4')])], []), 0.45, -0.25)
loop(s, 'Basse', 'Basse', 'ebass', 4,
     sum([line([(1.5, r), (0.5, r + 7), (1, r + 12), (1, r + 7)], start=4 * i, v=90) for i, r in enumerate([n('C2'), n('D2'), n('G2'), n('C2')])], []), 0.56)
loop(s, 'Synthé cuivres', 'Synthé', 'an-brass', 4,
     sum([hits([4 * i + 0.5, 4 * i + 2.5], c, 0.6, 80) for i, c in enumerate([ch('E4', 'G4', 'C5'), ch('F4', 'A4', 'D5'), ch('D4', 'G4', 'B4'), ch('E4', 'G4', 'C5')])], []),
     0.4, 0.2)

# =================================================================== SOUL · JAZZ · RnB · ROCK
s = style('motown', 'Soul / Motown', 'États-Unis (Detroit)', 120, 'maj',
          "Detroit, années 1960 : caisse claire sur les quatre temps doublée d'un tambourin, basse électrique très "
          "mélodique, guitare claire en contretemps, piano, cordes et cuivres en réponses.")
loop(s, 'Batterie et tambourin', 'Batterie', 'kit-acoustic', 2,
     rep(grid('x.x...x.x.x...x.', 36, vel={'x': 90}) + grid('x...x...x...x...', 38, vel={'x': 92}) + grid('x.x.x.x.x.x.x.x.', 42, dur=0.1, vel={'x': 64}) +
         grid('x...x...x...x...', 54, dur=0.15, vel={'x': 80}), 2, 4), 0.58)
mot = [n('C3'), n('A2'), n('F2'), n('G2')]
loop(s, 'Basse mélodique', 'Basse', 'ebass', 4,
     sum([line([(0.75, r), (0.25, r), (0.5, r + 7), (0.5, r + 9), (0.75, r + 12), (0.25, r + 7), (0.5, r + 4), (0.5, r + 2)], start=4 * i, v=94)
          for i, r in enumerate(mot)], []), 0.6)
loop(s, 'Guitare contretemps', 'Guitare', 'eclean', 4,
     sum([hits([4 * i + 1, 4 * i + 3], c, 0.2, 86) for i, c in enumerate([ch('E4', 'G4', 'C5'), ch('E4', 'A4', 'C5'), ch('F4', 'A4', 'C5'), ch('D4', 'G4', 'B4')])], []),
     0.42, 0.3)
loop(s, 'Piano', 'Clavier', 'grand', 4,
     sum([hits([4 * i, 4 * i + 1, 4 * i + 2, 4 * i + 3], c, 0.5, 72) for i, c in enumerate([ch('E4', 'G4', 'C5'), ch('E4', 'A4', 'C5'), ch('F4', 'A4', 'C5'), ch('D4', 'G4', 'B4')])], []),
     0.42, -0.25)
loop(s, 'Cordes', 'Cordes', 'strings', 4,
     line([(4, ch('G4', 'C5', 'E5')), (4, ch('A4', 'C5', 'E5')), (4, ch('A4', 'C5', 'F5')), (4, ch('G4', 'B4', 'D5'))], v=70, legato=0.98), 0.42, 0.15)
loop(s, 'Cuivres', 'Vents', 'brass', 4,
     line([(3, None), (0.5, ch('E4', 'G4')), (0.5, ch('G4', 'C5')), (3, None), (1, ch('A4', 'C5')),
           (3, None), (0.5, ch('A4', 'C5')), (0.5, ch('C5', 'F5')), (2, None), (1, ch('B4', 'D5')), (1, ch('G4', 'B4'))], v=92, legato=0.8), 0.42, 0.2)

s = style('neosoul', 'RnB néo-soul', 'États-Unis (années 1990–2000)', 84, 'min',
          "Philadelphie, New York, Los Angeles : batterie « décalée » (charleston traînant, caisse claire en retard), "
          "piano électrique en accords de neuvième et onzième, basse qui glisse, guitare jazz en petites réponses.")
loop(s, 'Batterie traînante', 'Batterie', 'kit-acoustic', 2,
     rep(grid('x......x..x.....', 36, vel={'x': 88}) + [N(1.04, 0.2, 38, 92), N(3.04, 0.2, 38, 94)] +
         [N(k / 3 + (0.035 if k % 3 == 2 else 0), 0.08, 42, 62 if k % 3 == 0 else 40) for k in range(12) if k % 3 != 1], 2, 4), 0.55)
loop(s, 'Piano électrique (neuvièmes)', 'Clavier', 'epiano', 4,
     line([(4, ch('A3', 'C4', 'E4', 'G4', 'B4')), (4, ch('D3', 'F3', 'A3', 'C4', 'E4')), (4, ch('F3', 'A3', 'C4', 'E4', 'G4')),
           (2, ch('E3', 'G#3', 'B3', 'D4', 'F4')), (2, ch('E3', 'G#3', 'D4', 'F#4'))], v=72, legato=0.95), 0.5, -0.1)
loop(s, 'Basse glissée', 'Basse', 'ebass', 4,
     [dict(N(0, 1.5, n('A1'), 96)), N(1.75, 0.25, n('A1'), 70), dict(N(2.5, 1.4, n('E2'), 88), gl=-5, gs=0.8, gc=1),
      N(4, 1.5, n('D2'), 96), N(5.75, 0.25, n('D2'), 70), N(6.5, 1.4, n('A2'), 88),
      N(8, 1.5, n('F1'), 96), N(10.5, 1.4, n('C2'), 88), N(12, 1.5, n('E1'), 96), dict(N(14, 1.9, n('E2'), 90), gl=-12, gs=0.85, gc=1)], 0.6)
loop(s, 'Guitare jazz (réponses)', 'Guitare', 'ejazz', 4,
     line([(3, None), (0.25, n('E5')), (0.25, n('G5')), (0.5, n('A5')), (3.5, None), (0.5, ch('C5', 'E5')),
           (3, None), (0.25, n('G5')), (0.25, n('E5')), (0.5, n('D5')), (2.5, None), (0.5, ch('B4', 'D5')), (1, ch('G#4', 'D5'))], v=78), 0.4, 0.3)
loop(s, 'Voix synthé (nappe)', 'Synthé', 'an-vox', 4,
     line([(4, ch('E4', 'G4', 'B4')), (4, ch('F4', 'A4', 'C5')), (4, ch('E4', 'G4', 'C5')), (4, ch('E4', 'G#4', 'B4'))], v=62, legato=0.98), 0.35, 0.15)

s = style('swing', 'Jazz swing', 'États-Unis (Kansas City, New York)', 150, 'maj',
          "Ère du swing et du bebop : cymbale ride « ding, ding-a-ding », charleston au pied sur 2 et 4, contrebasse "
          "en walking (une note par temps), piano en accords « shell » décalés, guitare rythmique à quatre temps.")
ride = []
for b in range(8):
    ride.append(N(b, 0.3, 51, 84 if b % 2 == 0 else 74))
    if b % 2 == 1:
        ride.append(N(b + 2 / 3, 0.2, 51, 60))
loop(s, 'Batterie ride', 'Batterie', 'kit-jazz', 2, ride + hits([1, 3, 5, 7], 44, 0.1, 74) + hits([0, 2, 4, 6], 36, 0.2, 40) +
     [N(3 + 2 / 3, 0.1, 38, 46), N(7 + 2 / 3, 0.1, 38, 56)], 0.55)
walk = [n('D3'), n('F3'), n('A3'), n('C4'), n('B2'), n('D3'), n('F3'), n('G#2'), n('C3'), n('E3'), n('G3'), n('B3'), n('A2'), n('C#3'), n('E3'), n('G3')]
loop(s, 'Contrebasse walking (ii–V–I–VI)', 'Basse', 'upbass', 4, [N(k, 0.85, m, 92 if k % 2 == 0 else 84) for k, m in enumerate(walk)], 0.6)
loop(s, 'Piano comping', 'Clavier', 'grand', 4,
     hits([1 + 2 / 3], ch('F3', 'C4', 'E4'), 0.4, 74) + hits([3], ch('F3', 'C4', 'E4'), 0.3, 66) +
     hits([4 + 2 / 3], ch('F3', 'B3', 'E4'), 0.4, 74) + hits([7], ch('F3', 'B3', 'D4'), 0.3, 66) +
     hits([9 + 2 / 3], ch('E3', 'B3', 'D4'), 0.5, 74) + hits([12], ch('E3', 'G3', 'C#4'), 0.4, 70) + hits([14 + 2 / 3], ch('G3', 'C#4', 'F4'), 0.5, 70), 0.45, -0.2)
loop(s, 'Guitare quatre temps', 'Guitare', 'ejazz', 4,
     sum([hits([4 * i + k for k in range(4)], c, 0.35, 70) for i, c in enumerate(
         [ch('D3', 'C4', 'F4'), ch('G2', 'F3', 'B3'), ch('C3', 'B3', 'E4'), ch('A2', 'G3', 'C#4')])], []), 0.38, 0.3)

s = style('rock60', 'Rock des années 60', 'Royaume-Uni · États-Unis', 126, 'maj',
          "British Invasion et rock garage : batterie droite (caisse claire sur 2 et 4), basse au médiator, guitare "
          "saturée en riffs d'accords, guitare claire « jangle » en arpèges, orgue combo.")
loop(s, 'Batterie', 'Batterie', 'kit-acoustic', 2,
     rep(grid('x.....x.x.x.....', 36) + grid('....x.......x...', 38) + grid('x.x.x.x.x.x.x.x.', 42, dur=0.1, vel={'x': 76}), 2, 4) + [N(0, 1.5, 49, 96)], 0.6)
riff = []
for b, (r, nxt) in enumerate([(n('C3'), n('F3')), (n('C3'), n('G3')), (n('F3'), n('C3')), (n('G3'), n('C3'))]):
    riff += hits([4 * b, 4 * b + 1.5, 4 * b + 2.5], [r, r + 7, r + 12], 0.4, 96) + hits([4 * b + 3, 4 * b + 3.5], [nxt, nxt + 7], 0.3, 88)
loop(s, 'Guitare saturée (riff)', 'Guitare', 'edrive', 4, riff, 0.5, -0.3)
jang = []
for b, c in enumerate([ch('C4', 'E4', 'G4', 'C5'), ch('B3', 'D4', 'G4', 'B4'), ch('C4', 'F4', 'A4', 'C5'), ch('B3', 'D4', 'G4', 'D5')]):
    for k, idx in enumerate([0, 1, 2, 3, 2, 1, 3, 2]):
        jang.append(N(4 * b + k * 0.5, 0.6, c[idx], 84 if k % 2 == 0 else 68))
loop(s, 'Guitare jangle (arpèges)', 'Guitare', 'eclean', 4, jang, 0.45, 0.3)
loop(s, 'Basse au médiator', 'Basse', 'ebass', 4,
     sum([[N(4 * i + k * 0.5, 0.42, r, 92 if k % 2 == 0 else 78) for k in range(8)] for i, r in enumerate([n('C2'), n('G1'), n('F1'), n('G1')])], []), 0.58)
loop(s, 'Orgue combo', 'Clavier', 'organ', 4,
     line([(4, ch('E4', 'G4', 'C5')), (4, ch('D4', 'G4', 'B4')), (4, ch('F4', 'A4', 'C5')), (4, ch('D4', 'G4', 'B4'))], v=64, legato=0.97), 0.35, -0.15)

# =================================================================== ASIE
s = style('gamelan', 'Gamelan', 'Indonésie (Java · Bali)', 92, 'maj',
          "Orchestre de métallophones et de gongs : le balungan (squelette mélodique) au saron, les bonang et les "
          "kotekan balinais imbriquent deux parties complémentaires (polos et sangsih), le kendang (tambour) guide, "
          "le grand gong ferme chaque cycle. Gamme pentatonique proche du slendro, ramenée ici au tempérament égal.")
bal5 = [n('C5'), n('D5'), n('E5'), n('G5'), n('E5'), n('D5'), n('C5'), n('A4'), n('G4'), n('A4'), n('C5'), n('D5'), n('E5'), n('D5'), n('C5'), n('G4')]
loop(s, 'Saron (balungan)', 'Percussions', 'vibes', 4, [N(k, 0.9, m, 90) for k, m in enumerate(bal5)], 0.5)
polos, sangsih = [], []
for k, m in enumerate(bal5):
    # kotekan : quatre doubles croches par temps, la partie polos sur les cases paires, sangsih sur les impaires
    up = {n('C5'): n('D5'), n('D5'): n('E5'), n('E5'): n('G5'), n('G5'): n('A5'), n('A4'): n('C5'), n('G4'): n('A4')}[m]
    for j in range(4):
        (polos if j % 2 == 0 else sangsih).append(N(k + j * 0.25, 0.22, m + 12 if j % 2 == 0 else up + 12, 86 if j == 0 else 70))
loop(s, 'Kotekan polos', 'Monde', 'celesta', 4, polos, 0.4, -0.35)
loop(s, 'Kotekan sangsih', 'Monde', 'kalimba', 4, sangsih, 0.4, 0.35)
loop(s, 'Gong et kempul', 'Percussions', 'tubular', 4, [N(15, 1.0, n('C3'), 104), N(7, 1.0, n('G3'), 82), N(3, 0.8, n('A3'), 70), N(11, 0.8, n('A3'), 70)], 0.5)
loop(s, 'Kendang (tambour)', 'Percussions', 'kit-perc', 2,
     rep(grid('x..o.ox.o..xo.o.', 45) + grid('..g.....g.....g.', 65), 2, 4), 0.45, 0.1)

s = style('japon', 'Japon (gamme in)', 'Japon', 72, 'min',
          "Musique traditionnelle et populaire japonaise : gamme pentatonique « in » (miyako-bushi : demi-tons après la "
          "tonique et la quinte), koto en arpèges, flûte de bambou aux notes tenues et ornées, taiko solennels.")
# gamme in sur la : la, si bémol, ré, mi, fa
inS = [n('A3'), n('Bb3'), n('D4'), n('E4'), n('F4'), n('A4'), n('Bb4'), n('D5'), n('E5')]
koto = []
for b in range(4):
    shape = [0, 2, 3, 5, 4, 3, 2, 1] if b % 2 == 0 else [0, 3, 4, 6, 5, 3, 1, 0]
    for k, i in enumerate(shape):
        koto.append(N(4 * b + k * 0.5, 0.45, inS[i] + (12 if b == 2 and k < 4 else 0), 84 if k % 4 == 0 else 66))
loop(s, 'Koto (cithare)', 'Monde', 'dantranh', 4, koto, 0.5, -0.15)
loop(s, 'Flûte de bambou', 'Vents', 'flute', 4,
     [dict(N(0, 2.8, n('E5'), 78), gl=1, gs=0.12, gc=0)] + line([(1, None), (0.5, n('F5')), (0.5, n('E5')), (2, n('D5')), (1, n('Bb4')), (1, n('A4')),
                                                              (3, n('A4')), (1, None), (4, None)], start=3, v=74, legato=0.97), 0.42, 0.15)
loop(s, 'Taiko', 'Percussions', 'kit-perc', 2,
     grid('x.......x...x...|x.......x.x.x.x.', 41, vel={'x': 112}) + grid('....o.......o...|....o...........', 43) + [N(7, 0.6, 48, 100)], 0.5)

s = style('chine', 'Chine (pentatonique)', 'Chine', 84, 'maj',
          "Musique chinoise traditionnelle et populaire : gamme pentatonique (gong, shang, jue, zhi, yu = do ré mi sol la), "
          "guzheng en arpèges et glissandos, erhu chantant, pipa en trémolos, claquettes de bois.")
pent = [n('C4'), n('D4'), n('E4'), n('G4'), n('A4'), n('C5'), n('D5'), n('E5'), n('G5'), n('A5')]
zh = []
for b in range(4):
    for k in range(8):
        i = [0, 2, 4, 5, 7, 5, 4, 2][k] + (1 if b % 2 else 0)
        zh.append(N(4 * b + k * 0.5, 0.45, pent[i], 80 if k == 0 else 64))
loop(s, 'Guzheng (arpèges)', 'Monde', 'dantranh', 4, zh, 0.48, -0.2)
loop(s, 'Erhu (mélodie)', 'Monde', 'erhu', 4,
     line([(1.5, n('E5')), (0.5, n('G5')), (1, n('A5')), (1, n('G5')), (1.5, n('E5')), (0.5, n('D5')), (2, n('C5')),
           (1, n('D5')), (1, n('E5')), (1, n('G5')), (1, n('E5')), (3, n('D5')), (1, None)], v=82, legato=0.98), 0.45, 0.15)
loop(s, 'Pipa (trémolo)', 'Monde', 'pipa', 4,
     [N(4 * b + k * 0.125, 0.11, [n('C5'), n('A4'), n('D5'), n('G4')][b], 64 + (k % 2) * 12) for b in range(4) for k in range(16)], 0.36, 0.3)
loop(s, 'Claquettes de bois', 'Percussions', 'kit-perc', 2,
     rep(grid('x...x.o.x...x.o.', 76) + grid('..........o.....', 77), 2, 4), 0.4)

s = style('inde', 'Inde (tintal)', 'Inde du Nord', 90, 'maj',
          "Musique hindoustanie : cycle de seize temps du tintal (4+4+4+4) joué au tabla — dha dhin dhin dha | dha dhin "
          "dhin dha | dha tin tin ta | ta dhin dhin dha — avec le khali (vide) au 9ᵉ temps, bourdon de tanpura sur sa et pa. "
          "Approche : tabla figuré par darbouka et congas, sitar par une cithare pincée.")
theka = ['dha', 'dhin', 'dhin', 'dha', 'dha', 'dhin', 'dhin', 'dha', 'dha', 'tin', 'tin', 'ta', 'ta', 'dhin', 'dhin', 'dha']
tab = []
for k, bol in enumerate(theka):
    acc = 104 if k in (0, 4, 12) else 92 if k == 8 else 80
    if bol in ('dha', 'dhin'):
        tab.append(N(k, 0.4, 64, acc))   # bayan (grave)
    tab.append(N(k, 0.25, 63 if bol in ('dha', 'ta') else 62, acc - 6))   # dayan (aigu)
    if k % 2 == 1:
        tab.append(N(k + 0.5, 0.15, 62, 54))
loop(s, 'Tabla (theka)', 'Percussions', 'kit-perc', 4, tab, 0.55)
loop(s, 'Tanpura (bourdon)', 'Synthé', 'an-drone', 4,
     sum([[N(4 * b, 1.0, n('G3'), 66), N(4 * b + 1, 1.0, n('C4'), 70), N(4 * b + 2, 1.0, n('C4'), 70), N(4 * b + 3, 1.0, n('C3'), 74)] for b in range(4)], []), 0.42)
loop(s, 'Sitar (approche)', 'Monde', 'kora', 4,
     [dict(N(0, 1.5, n('E4'), 84), gl=1, gs=0.2, gc=0)] +
     line([(0.5, n('F4')), (1, n('G4')), (1, n('A4')), (0.5, n('B4')), (0.5, n('C5')), (1, n('B4')), (1, n('A4')), (1, n('G4')),
           (2, n('E4')), (1, n('D4')), (1, n('E4')), (2, n('C4')), (1, None)], start=1.5, v=82), 0.45, 0.2)


# ------------------------------------------------------------------ écriture
def main():
    path = sys.argv[1] if len(sys.argv) > 1 else 'assets/data.json'
    with open(path, encoding='utf-8') as f:
        d = json.load(f)
    ids = {s['id'] for s in STYLES}
    d['loopStyles'] = [s for s in d['loopStyles'] if s['id'] not in ids] + STYLES
    d['loops'] = [l for l in d['loops'] if not str(l.get('id', '')).startswith('W')]
    for i, l in enumerate(LOOPS):
        for x in l['notes']:
            assert 0 <= x['t'] < l['bars'] * 4 + 1e-6 and 0 <= x['m'] <= 127 and x['d'] > 0, (l['n'], x)
        d['loops'].append(dict({'id': f'W{i + 1}'}, **l))
    with open(path, 'w', encoding='utf-8') as f:
        json.dump(d, f, ensure_ascii=False, separators=(',', ':'))
    print(f'{len(STYLES)} styles, {len(LOOPS)} boucles écrites dans {path}')


if __name__ == '__main__':
    main()

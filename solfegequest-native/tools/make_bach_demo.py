#!/usr/bin/env python3
"""Projet de démonstration : J.-S. Bach, « Jesus bleibet meine Freude » (BWV 147, n° 10).

Lit un fichier MIDI à 4 voix du mouvement (choral, triolets, 2e voix, basse ; mesure 9/8), en déduit
l'harmonie temps par temps, réalise un chœur SATB et orchestre le tout (cordes, bois, cuivres, continuo),
puis réécrit la clé « demo » de assets/data.json.

    python3 tools/make_bach_demo.py <fichier.mid> [assets/data.json]

Le MIDI source (usage personnel uniquement) n'est pas versionné. 9/8 est noté 3/4 en triolets :
un temps de l'application (noire) = une noire pointée du 9/8.
"""
import json
import sys

# ---------------------------------------------------------------- lecture MIDI (SMF 0/1) ---------------


def read_midi(path):
    data = open(path, 'rb').read()
    assert data[:4] == b'MThd', 'pas un fichier MIDI'
    ntrk = int.from_bytes(data[10:12], 'big')
    tpq = int.from_bytes(data[12:14], 'big')
    pos = 8 + int.from_bytes(data[4:8], 'big')
    tracks = []
    for _ in range(ntrk):
        assert data[pos:pos + 4] == b'MTrk'
        ln = int.from_bytes(data[pos + 4:pos + 8], 'big')
        p, end = pos + 8, pos + 8 + ln
        pos = end
        now, run, on, notes = 0, 0, {}, []

        def vlq():
            nonlocal p
            v = 0
            while True:
                b = data[p]
                p += 1
                v = (v << 7) | (b & 0x7F)
                if not b & 0x80:
                    return v
        while p < end:
            now += vlq()
            st = data[p]
            if st & 0x80:
                p += 1
                if st < 0xF0:
                    run = st
            else:
                st = run
            if st == 0xFF:
                p += 1
                ln_ = vlq()          # (lire la longueur avant d'avancer : vlq() déplace p)
                p += ln_
                continue
            if st in (0xF0, 0xF7):
                ln_ = vlq()
                p += ln_
                continue
            hi = st & 0xF0
            if hi in (0xC0, 0xD0):
                p += 1
                continue
            a, b = data[p], data[p + 1]
            p += 2
            if hi == 0x90 and b > 0:
                on[a] = (now, b)
            elif hi in (0x80, 0x90) and a in on:
                s, v = on.pop(a)
                notes.append((s, now - s, a, v))
        tracks.append(sorted(notes))
    return tpq, tracks


# ---------------------------------------------------------------- harmonie ------------------------------

TYPES = {'': (0, 4, 7), 'm': (0, 3, 7), 'dim': (0, 3, 6), '7': (0, 4, 7, 10)}


def chord_at(weights, bass_pc):
    best, bs = None, -1e9
    for root in range(12):
        for ty, iv in TYPES.items():
            pcs = {(root + i) % 12 for i in iv}
            sc = sum(w for pc, w in weights.items() if pc in pcs) - 1.3 * sum(w for pc, w in weights.items() if pc not in pcs)
            sc += 0.8 if bass_pc == root else 0
            sc -= 1.2 * sum(1 for pc in pcs if weights.get(pc, 0) < 0.3)   # note de l'accord absente de la musique
            sc -= 0.4 if ty in ('dim', '7') else 0     # préférer les accords simples
            if sc > bs:
                bs, best = sc, (root, ty, pcs)
    return best


def realize(chords, sop, bass, lo_a=55, hi_a=74, lo_t=48, hi_t=67):
    """Alto et ténor : notes de l'accord, mouvement conjoint, accord complet, ténor < alto < soprano."""
    pa, pt = 64, 57
    out = []
    for i, (root, ty, pcs) in enumerate(chords):
        s, b = sop[i], bass[i]
        best, bc = None, 1e9
        cand_a = [m for m in range(lo_a, hi_a + 1) if m % 12 in pcs and m < s]
        cand_t = [m for m in range(lo_t, hi_t + 1) if m % 12 in pcs and m > b]
        for a in cand_a:
            for t in cand_t:
                if not (t < a and a - t <= 12 and s - a <= 12):
                    continue
                have = {s % 12, a % 12, t % 12, b % 12}
                c = abs(a - pa) + abs(t - pt)
                c += 9 * len({root, (root + (3 if ty in ('m', 'dim') else 4)) % 12} - have)   # fondamentale + tierce
                if ty == '7' and (root + 10) % 12 not in have:
                    c += 3
                third = (root + (3 if ty in ('m', 'dim') else 4)) % 12
                c += 4 * (sum(1 for x in (s, a, t, b) if x % 12 == third) > 1)                 # tierce doublée
                if c < bc:
                    bc, best = c, (a, t)
        if best is None:
            best = (pa, pt)
        pa, pt = best
        out.append(best)
    return out


# ---------------------------------------------------------------- projet --------------------------------

FX = {"rev": 0, "del": 0, "amb": 0, "comp": 0, "eq": {"low": 0, "mid": 0, "midf": 0.5, "high": 0, "lowcut": 0},
      "cut": None, "amp": {"on": False, "type": "british", "p": {}}, "pedals": []}


def main():
    src = sys.argv[1]
    out = sys.argv[2] if len(sys.argv) > 2 else 'assets/data.json'
    tpq, tr = read_midi(src)
    beat = tpq * 1.5                                     # noire pointée du 9/8 = un temps
    def conv(lst):
        return [(s / beat, d / beat, m, v) for s, d, m, v in lst]
    choral, triol, v2, bass = conv(tr[1]), conv(tr[2]), conv(tr[3]), conv(tr[4])
    total = int(round(max(s + d for s, d, _, _ in triol + bass)))

    # harmonie : poids des notes qui sonnent pendant chaque temps
    def sounding(lst, t0, t1):
        return [(s, d, m) for s, d, m, _ in lst if s < t1 - 1e-6 and s + d > t0 + 1e-6]
    chords, sop_ref, bass_ref = [], [], []
    for b in range(total):
        w = {}
        def add(lst, k):
            for s, d, m in sounding(lst, b, b + 1):
                on_beat = abs(s - b) < 0.05
                w[m % 12] = w.get(m % 12, 0) + k * (1.6 if on_beat else 1.0) * min(d, 1.0)
        add(bass, 3.0)
        add(choral, 2.0)
        add(v2, 1.0)
        add(triol, 0.8)
        bs = sounding(bass, b, b + 1)
        bp = bs[0][2] if bs else (bass_ref[-1] if bass_ref else 43)
        chords.append(chord_at(w, bp % 12))
        ss = sounding(choral, b, b + 1)
        sop_ref.append(max((m for _, _, m in ss), default=76))
        bass_ref.append(bp)
    inner = realize(chords, sop_ref, bass_ref)

    # phrases du choral (regroupement des notes séparées par < 2 temps)
    phrases = []
    for s, d, m, v in choral:
        if phrases and s - phrases[-1][1] < 2.01:
            phrases[-1][1] = max(phrases[-1][1], s + d)
        else:
            phrases.append([s, s + d])
    phrases = [(int(a), int(round(b + 0.49))) for a, b in phrases]
    verses = []                                          # deux phrases rapprochées = un vers du choral
    for a, b in phrases:
        if verses and a - verses[-1][1] <= 6:
            verses[-1] = (verses[-1][0], b)
        else:
            verses.append((a, b))

    def in_choral(t):
        return any(a <= t < b for a, b in phrases)

    def held(voice_idx, lo, hi, vel, only_choral):
        """Voix intérieure tenue : notes répétées liées, temps par temps."""
        notes = []
        for b in range(lo, hi):
            if only_choral and not in_choral(b):
                continue
            m = inner[b][voice_idx]
            if notes and notes[-1]['m'] == m and abs(notes[-1]['t'] + notes[-1]['d'] - b) < 1e-6:
                notes[-1]['d'] += 1
            else:
                notes.append({'t': b, 'd': 1, 'm': m, 'v': vel})
        return notes

    def mk(lst, vel=None, tr=0, only=None, art=1.0, sc=1.0):
        res = []
        for s, d, m, v in lst:
            if only is not None and not only(s):
                continue
            res.append({'t': round(s, 4), 'd': round(max(0.08, d * art), 4), 'm': m + tr,
                        'v': int(min(127, max(20, (vel if vel else v) * sc)))})
        return res

    def chord_notes(vel, art, lo=0, hi=None, top=True):
        res = []
        for b in range(lo, hi if hi is not None else total):
            a, t = inner[b]
            for m in ((a, t) if top else (t,)):
                res.append({'t': b, 'd': art, 'm': m, 'v': vel})
        return res

    # dynamique : ritournelle mf, choral f
    def dyn(lst, k_rit=0.85, k_ch=1.0):
        for n in lst:
            n['v'] = int(min(127, n['v'] * (k_ch if in_choral(n['t']) else k_rit)))
        return lst

    uid = [0]
    def nid(p):
        uid[0] += 1
        return f"{p}bwv{uid[0]:02d}"

    def region(name, notes, s=0, e=None):
        e = total if e is None else e
        ns = [dict(n, t=round(n['t'] - s, 4)) for n in notes if s <= n['t'] < e]
        return {'id': nid('r'), 's': s, 'len': e - s, 'name': name, 'loop': False, 'll': e - s, 'notes': ns}

    def sections(notes, choral_only=False):
        regs, edges = [], [0]
        for a, b in verses:
            edges += [a, b]
        edges.append(total)
        for i in range(len(edges) - 1):
            s, e = edges[i], edges[i + 1]
            if e <= s:
                continue
            ch = i % 2 == 1
            if choral_only and not ch:
                continue
            nm = f"Choral {i // 2 + 1}" if ch else ("Ritournelle" if s == 0 else ("Postlude" if e == total else "Interlude"))
            r = region(nm, notes, s, e)
            if r['notes']:
                regs.append(r)
        return regs

    def track(name, inst, color, regions, vol, pan, p=None, fx=None, patch=''):
        f = json.loads(json.dumps(FX))
        f.update(fx or {})
        return {'id': nid('t'), 'name': name, 'kind': 'inst', 'inst': inst, 'p': p or {}, 'vol': vol, 'pan': pan,
                'mute': False, 'solo': False, 'arm': False, 'color': color, 'fx': f, 'regions': regions,
                'auto': {}, 'patch': patch}

    sop = mk(choral, vel=92)
    alto = held(0, 0, total, 80, True)
    ten = held(1, 0, total, 78, True)
    bas_v = mk(bass, vel=84, only=in_choral)
    tracks = [
        track('Soprano', 'choir', '#c8b49a', sections(sop, True), 0.80, -0.30, {'vowel': 0.5}, {'rev': 0.42}, 'Chœur — Ooh'),
        track('Alto', 'choir', '#b9a58c', sections(alto, True), 0.70, -0.12, {'vowel': 0.5}, {'rev': 0.42}, 'Chœur — Ooh'),
        track('Ténor', 'choirm', '#a6937c', sections(ten, True), 0.70, 0.12, {}, {'rev': 0.42}, 'Chœur d’hommes — Aah'),
        track('Basse (voix)', 'choirm', '#94836e', sections(bas_v, True), 0.72, 0.30, {}, {'rev': 0.42}, 'Chœur d’hommes — Aah'),
        track('Trompette', 'trumpet', '#d6a060', sections(mk(choral, vel=86), True), 0.62, 0.05, {'bright': 0.45}, {'rev': 0.3}, 'Trompette'),
        track('Cor d’harmonie', 'horn', '#b88a52', sections(held(0, 0, total, 70, True), True), 0.50, 0.28, {}, {'rev': 0.35}),
        track('Flûte · triolets', 'flute', '#8ea4c8', sections(dyn(mk(triol, vel=76, art=0.92))), 0.55, -0.08,
              {'vib': 0.3, 'breath': 0.3}, {'rev': 0.3}),
        track('Violons I · triolets', 'violin', '#7f93b8', sections(dyn(mk(triol, vel=84, art=0.95))), 0.74, -0.45,
              {'vib': 0.45}, {'rev': 0.3}, 'Violon solo'),
        track('Violons II', 'violin', '#6f83a8', sections(dyn(mk(v2, vel=74, art=0.95))), 0.62, -0.25, {'vib': 0.4}, {'rev': 0.3}),
        track('Clarinette', 'clarinet', '#6a7f9a', sections(dyn(mk(v2, vel=62, art=0.9), 0.0, 1.0)), 0.42, 0.10, {}, {'rev': 0.3}),
        track('Altos · cordes', 'strings', '#8a7fa8', sections(dyn(held(1, 0, total, 66, False))), 0.50, 0.15,
              {'atk': 0.3, 'cut': 0.5, 'vib': 0.3}, {'rev': 0.32}),
        track('Violoncelles', 'cello', '#7a6a8f', sections(dyn(mk(bass, vel=86, art=0.9))), 0.72, 0.35, {'vib': 0.35}, {'rev': 0.28}, 'Violoncelle solo'),
        track('Contrebasse', 'cbass', '#665a78', sections(dyn(mk(bass, vel=80, art=0.85, tr=-12))), 0.58, 0.45, {}, {'rev': 0.25}),
        track('Basson', 'bassoon', '#8a7356', sections(dyn(mk(bass, vel=70, art=0.8), 0.6, 1.0)), 0.48, 0.22, {}, {'rev': 0.28}),
        track('Orgue · continuo', 'pipeorg', '#9a9a9a', sections(dyn(mk(bass, vel=70, art=1.0) + chord_notes(58, 1.0))), 0.40, 0.0,
              {'bright': 0.45}, {'rev': 0.5}, 'Orgue d’église'),
        track('Clavecin · continuo', 'harpsichord', '#b0a080', sections(dyn(mk(bass, vel=78, art=0.5) + chord_notes(70, 0.45))), 0.45, -0.20,
              {'bright': 0.6}, {'amb': 0.3}, 'Clavecin'),
    ]
    for t in tracks:
        for r in t['regions']:
            r['notes'].sort(key=lambda n: (n['t'], n['m']))

    demo = {'v': 2, 'name': 'Jesus bleibet meine Freude', 'bpm': 80, 'ts': [3, 4], 'key': {'root': 7, 'mode': 'maj'},
            'swing': 0, 'master': {'vol': 0.8}, 'loop': {'on': False, 's': 0, 'e': 24}, 'marks': [], 'tracks': tracks,
            'composer': 'J.-S. Bach', 'work': 'Cantate BWV 147, n° 10 (1723)'}
    d = json.load(open(out, encoding='utf-8'))
    d['demo'] = demo
    with open(out, 'w', encoding='utf-8') as f:
        json.dump(d, f, ensure_ascii=False, separators=(',', ':'))
    n = sum(len(r['notes']) for t in tracks for r in t['regions'])
    if '-v' in sys.argv:
        names = 'C C# D D# E F F# G G# A A# B'.split()
        for b in range(0, total, 3):
            print(b // 3, ' '.join(names[c[0]] + c[1] for c in chords[b:b + 3]), inner[b:b + 3], sop_ref[b:b + 3], bass_ref[b:b + 3])
    print(f"{len(tracks)} pistes, {n} notes, {total} temps ({total // 3} mesures 9/8), phrases {phrases}")


if __name__ == '__main__':
    main()

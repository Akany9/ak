#!/usr/bin/env python3
"""Fabrique les banques de sons haute définition (.sqbank) à partir de bibliothèques d'échantillons libres.

  python3 tools/hdsounds/build.py <dossier des sources> <dossier de sortie> [instrument…]

Les sources (tools/hdsounds/fetch.sh) ne sont pas versionnées : elles pèsent plusieurs Go.
Chaque instrument d'instruments.py est fait d'une ou plusieurs parties :
  - « dir » : dossier d'enregistrements nommés par note (A#3, Db4…) et nuance (pp…ff, v1…, vl1…) ;
    la hauteur lue dans le nom est vérifiée par détection de fréquence (les bibliothèques ne numérotent
    pas toutes les octaves de la même façon) ; un seul tirage (round-robin) par note et nuance ;
  - « sfz » : programme SFZ (zones, nuances) ; « mix » : les régions jouées ensemble (micros de batterie)
    sont mélangées en un seul échantillon.
Traitement : 44,1 kHz, silence de tête coupé, queue coupée sous −60 dB (durée maximale selon la hauteur),
boucle sans couture pour les instruments tenus (corrélation puis fondu enchaîné), niveau commun aux banques
(nuances relatives conservées). Puis hdpack écrit <sortie>/<id>.sqbank ; <sortie>/index.json décrit les banques.
"""
import json
import math
import os
import pathlib
import re
import subprocess
import sys

import numpy as np

HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import sfz  # noqa: E402
from instruments import INSTRUMENTS, CREDITS  # noqa: E402

RATE = 44100
NOTE_RE = re.compile(r'^([A-Ga-g])(#|b|s)?(-?\d)$')
DYN = {'pppp': 0, 'ppp': 1, 'pp': 2, 'p': 3, 'mp': 4, 'mf': 5, 'f': 6, 'ff': 7, 'fff': 8,
       'quiet': 3, 'soft': 3, 'med': 5, 'medium': 5, 'loud': 7, 'hard': 7}
SEMI = {'c': 0, 'd': 2, 'e': 4, 'f': 5, 'g': 7, 'a': 9, 'b': 11}
HDPACK = None


# ------------------------------------------------------------------ noms de fichiers
def note_of(tok):
    m = NOTE_RE.match(tok)
    if not m:
        return None
    n = SEMI[m.group(1).lower()] + {'#': 1, 's': 1, 'b': -1}.get(m.group(2) or '', 0)
    return n + (int(m.group(3)) + 1) * 12     # C4 = 60 ; corrigé ensuite par l'écoute


def parse_name(name):
    """nom de fichier → (note, rang de nuance ou None, tirage)"""
    toks = [t for t in re.split(r'[_\-\s.]+', os.path.splitext(name)[0]) if t]
    note = dyn = None
    rr = 0
    for i, t in enumerate(toks):
        lt = t.lower()
        n = note_of(t)
        if n is not None and note is None:
            note = n
        elif lt in DYN:
            dyn = DYN[lt]
        elif re.fullmatch(r'(pp|p|mp|mf|f|ff|fff)\d', lt):      # « f1 », « mf2 » : nuance + tirage
            dyn, rr = DYN[lt[:-1]], int(lt[-1])
        elif re.fullmatch(r'v[l]?\d{1,2}', lt):
            dyn = int(re.sub(r'\D', '', lt))
        elif re.fullmatch(r'(rr|var)\d+', lt):
            rr = int(re.sub(r'\D', '', lt))
        elif re.fullmatch(r'\d{1,2}', lt) and i == len(toks) - 1 and note is not None:
            rr = int(lt)
    return note, dyn, rr


# ------------------------------------------------------------------ audio
_chcache = {}


def channels(path):
    if path not in _chcache:
        out = subprocess.run(['ffprobe', '-v', 'error', '-select_streams', 'a:0', '-show_entries', 'stream=channels',
                              '-of', 'csv=p=0', str(path)], capture_output=True, text=True).stdout.strip()
        _chcache[path] = int(out or 1)
    return _chcache[path]


def decode(path, mono=False, offset=0):
    ch = 1 if mono else min(2, channels(path))
    cmd = ['ffmpeg', '-v', 'error', '-i', str(path), '-f', 'f32le', '-acodec', 'pcm_f32le', '-ar', str(RATE),
           '-ac', str(ch), '-']
    raw = subprocess.run(cmd, check=True, capture_output=True).stdout
    x = np.frombuffer(raw, dtype=np.float32).reshape(-1, ch).copy()
    return x[offset:] if offset else x


def detect_f0(x):
    """fréquence fondamentale (Hz), méthode YIN simplifiée ; None si incertaine"""
    m = x.mean(axis=1)
    peak = np.max(np.abs(m)) + 1e-9
    on = int(np.argmax(np.abs(m) > peak * 0.1))
    seg = m[on + int(0.08 * RATE): on + int(0.08 * RATE) + 8192]
    if seg.size < 4096:
        seg = m[on: on + 8192]
    if seg.size < 2048:
        return None
    seg = seg - seg.mean()
    W = seg.size // 2
    taumax = min(W, int(RATE / 25))
    x0 = seg[:W]
    d = np.array([0.0] + [float(np.dot(x0 - seg[t:t + W], x0 - seg[t:t + W])) for t in range(1, taumax)])
    cm = np.ones(taumax)
    cm[1:] = d[1:] * np.arange(1, taumax) / np.maximum(np.cumsum(d[1:]), 1e-12)
    cand = np.where(cm[2:] < 0.15)[0]
    if cand.size == 0:
        tau = int(np.argmin(cm[2:])) + 2
        if cm[tau] > 0.4:
            return None
    else:
        tau = int(cand[0]) + 2
        while tau + 1 < taumax and cm[tau + 1] < cm[tau]:
            tau += 1
    t = tau
    if 1 <= tau < taumax - 1:
        a, b, c = cm[tau - 1], cm[tau], cm[tau + 1]
        den = a - 2 * b + c
        if abs(den) > 1e-12:
            t = tau + 0.5 * (a - c) / den
    return RATE / t


def octave_shift(pairs):
    diffs = []
    for path, note in pairs[:: max(1, len(pairs) // 8)][:8]:
        try:
            f = detect_f0(decode(path, True))
        except subprocess.CalledProcessError:
            continue
        if f:
            diffs.append(round((69 + 12 * math.log2(f / 440.0) - note) / 12) * 12)
    if not diffs:
        return 0
    vals, counts = np.unique(diffs, return_counts=True)
    return int(vals[np.argmax(counts)])


def trim(x, ref, max_sec, fade_ms, onset=0.02):
    a = np.max(np.abs(x), axis=1)
    pk = a.max() + 1e-12
    on = max(0, int(np.argmax(a > pk * onset)) - int(0.002 * RATE))   # onset : seuil du début (souffle retiré)
    blk = 1024
    nb = (a.size + blk - 1) // blk
    env = np.array([a[i * blk:(i + 1) * blk].max() for i in range(nb)])
    above = np.where(env > ref * 10 ** (-60 / 20))[0]
    end = min(a.size, (int(above[-1]) + 1) * blk) if above.size else a.size
    end = max(on + 64, min(end, on + int(max_sec * RATE)))
    y = x[on:end].copy()
    f = min(int(fade_ms * 0.001 * RATE), y.shape[0] // 4)
    if f > 0:
        y[-f:] *= (np.linspace(1, 0, f, dtype=np.float32) ** 2)[:, None]
    return y


def make_loop(y, min_len=0.6, max_len=2.5, xfade=0.12):
    """boucle sans couture dans la partie tenue : (y tronqué, début, fin), ou (y, 0, 0)"""
    n = y.shape[0]
    m = y.mean(axis=1)
    e = int(n * 0.9)
    W = 512
    if e + W > n:
        e = n - W
    lo = max(int(n * 0.3), e - int(max_len * RATE), W)
    hi = e - int(min_len * RATE)
    if hi <= lo + 64:
        return y, 0, 0
    ref = m[e - W:e + W]
    nref = np.linalg.norm(ref) + 1e-12

    def score(s):
        seg = m[s - W:s + W]
        return float(np.dot(seg, ref) / (np.linalg.norm(seg) * nref + 1e-12))
    best, s = max((score(t), t) for t in range(lo, hi, 16))
    for t in range(s - 16, s + 17):
        if lo <= t < hi:
            c = score(t)
            if c > best:
                best, s = c, t
    L = min(int(xfade * RATE), (e - s) // 2, s)
    if L < 64:
        return y, 0, 0
    w = (np.sin(np.linspace(0, math.pi / 2, L, dtype=np.float32)) ** 2)[:, None]
    out = y[:e].copy()
    out[e - L:e] = y[e - L:e] * (1 - w) + y[s - L:s] * w
    return out, s, e


# ------------------------------------------------------------------ zones demandées
# zone : {'lo','hi','root','vlo','vhi','srcs':[(chemin, gain linéaire, décalage)], 'loop':(s,e) ou None}
def pick_layers(n, keep):
    if keep is None or n <= keep:
        return list(range(n))
    return sorted({round(i * (n - 1) / (keep - 1)) for i in range(keep)})


def zones_dir(spec, root, mono):
    files = []
    for pat in spec['glob'] if isinstance(spec['glob'], list) else [spec['glob']]:
        for p in sorted((root / spec['dir']).glob(pat)):
            if p.suffix.lower() not in ('.wav', '.flac', '.aif', '.aiff', '.ogg'):
                continue
            if 'exclude' in spec and re.search(spec['exclude'], p.name):
                continue
            note, dyn, rr = parse_name(p.name)
            if note is not None:
                files.append((p, note, dyn, rr))
    if not files:
        raise SystemExit(f'aucun fichier dans {spec["dir"]}')
    pick = {}
    for p, note, dyn, rr in files:
        k = (note, dyn)
        if k not in pick or rr < pick[k][1]:
            pick[k] = (p, rr)
    shift = spec['shift'] if 'shift' in spec else octave_shift([(p, n) for (n, d), (p, rr) in sorted(pick.items(), key=lambda kv: kv[0][0])])
    dyns = sorted({d for (n, d) in pick if d is not None})
    keep = [dyns[i] for i in pick_layers(len(dyns), spec.get('maxLayers'))] if dyns else []
    if 'layers' in spec:
        keep = [dyns[i] for i in spec['layers'] if i < len(dyns)]
    nl = max(1, len(keep))
    print(f'    {spec["dir"]} : {len(pick)} fichiers, octave {shift:+d}, nuances {dyns} → {keep}')
    layers = {}
    for (n, d), (p, rr) in pick.items():
        if dyns and d not in keep:
            continue
        note = n + shift + spec.get('transpose', 0)
        if 'range' in spec and not (spec['range'][0] <= note <= spec['range'][1]):
            continue
        layers.setdefault(keep.index(d) if dyns else 0, []).append((note, p))
    keys = spec.get('keys', (0, 127))
    ext = spec.get('extend', 12)
    zones = []
    for li, lst in layers.items():
        lst.sort()
        vlo, vhi = (1 + (127 * li) // nl, (127 * (li + 1)) // nl) if nl > 1 else (1, 127)
        for k, (note, p) in enumerate(lst):
            lo = max(keys[0], note - ext) if k == 0 else (lst[k - 1][0] + note) // 2 + 1
            hi = min(keys[1], note + ext) if k == len(lst) - 1 else (note + lst[k + 1][0]) // 2
            zones.append({'lo': min(lo, note), 'hi': max(hi, note), 'root': note, 'vlo': vlo, 'vhi': vhi,
                          'srcs': [(p, spec.get('gain', 1.0), 0)], 'layered': nl > 1})
    return zones


def zones_map(spec, root):
    """batterie / percussions : une touche = un instrument, nuances de la plus douce à la plus forte
    spec['map'] = [(note, dossier, [motif de fichier par nuance…]), …] (premier fichier trié de chaque motif)"""
    zones = []
    for note, d, pats in spec['map']:
        files = []
        for pat in pats:
            hits = sorted((root / spec.get('base', '') / d).glob(pat))
            if hits:
                files.append(hits[0])
        if not files:
            print(f'    (aucun fichier pour {note} : {d} {pats})')
            continue
        n = len(files)
        for li, f in enumerate(files):
            vlo, vhi = (1 + (127 * li) // n, (127 * (li + 1)) // n) if n > 1 else (1, 127)
            zones.append({'lo': note, 'hi': note, 'root': note, 'vlo': vlo, 'vhi': vhi,
                          'srcs': [(f, spec.get('gain', 1.0), 0)], 'layered': n > 1})
    print(f'    {len(spec["map"])} touches, {len(zones)} zones')
    return zones


def zones_sfz(spec, root):
    regs = sfz.parse(root / spec['sfz'])
    regs = [r for r in regs if os.path.exists(r['sample'])]
    if 'filter' in spec:
        regs = [r for r in regs if re.search(spec['filter'], r['sample'])]
    if 'keys' in spec:
        regs = [r for r in regs if spec['keys'][0] <= r['root'] <= spec['keys'][1] or spec['keys'][0] <= r['lo'] <= spec['keys'][1]]
    zones = []
    g = spec.get('gain', 1.0)
    if spec.get('mix'):   # batterie : toutes les régions jouées ensemble sur une touche, mélangées
        for key in sorted({k for r in regs for k in range(r['lo'], r['hi'] + 1)}):
            here = [r for r in regs if r['lo'] <= key <= r['hi']]
            bounds = sorted({r['vhi'] for r in here})
            idx = pick_layers(len(bounds), spec.get('maxLayers', 8))
            tops = [bounds[i] for i in idx]
            prev = 0
            for t in tops:
                mid = (max(prev + 1, 1) + t) // 2
                srcs = [(r['sample'], g * 10 ** (r['volume'] / 20), r['offset'])
                        for r in here if r['vlo'] <= mid <= r['vhi']]
                if srcs:
                    zones.append({'lo': key, 'hi': key, 'root': key, 'vlo': prev + 1, 'vhi': 127 if t == tops[-1] else t,
                                  'srcs': srcs, 'layered': len(tops) > 1})
                prev = t
        return zones
    groups = {}
    for r in regs:
        groups.setdefault((r['lo'], r['hi'], r['root']), []).append(r)
    for (lo, hi, rt), lst in sorted(groups.items()):
        lst.sort(key=lambda r: r['vhi'])
        idx = pick_layers(len(lst), spec.get('maxLayers'))
        chosen = [lst[i] for i in idx]
        prev = 0
        for i, r in enumerate(chosen):
            vhi = 127 if i == len(chosen) - 1 else r['vhi']
            zones.append({'lo': lo, 'hi': hi, 'root': rt + spec.get('transpose', 0), 'vlo': prev + 1, 'vhi': vhi,
                          'srcs': [(r['sample'], g * 10 ** (r['volume'] / 20), r['offset'])],
                          'layered': len(chosen) > 1, 'tune': r['tune']})
            if spec.get('transpose'):
                zones[-1]['lo'] += spec['transpose']
                zones[-1]['hi'] += spec['transpose']
            prev = vhi
    if 'fill' in spec:   # étend les zones extrêmes de chaque nuance jusqu'aux bornes demandées (transposition)
        for v in {z['vhi'] for z in zones}:
            lay = [z for z in zones if z['vhi'] == v]
            min(lay, key=lambda z: z['lo'])['lo'] = min(spec['fill'][0], min(z['lo'] for z in lay))
            max(lay, key=lambda z: z['hi'])['hi'] = max(spec['fill'][1], max(z['hi'] for z in lay))
    return zones


# ------------------------------------------------------------------ fabrication
def build_instrument(iid, cfg, src_root, out_dir, cache):
    mono = cfg.get('mono', False)
    zones = []
    for spec in cfg['parts']:
        zones += zones_sfz(spec, src_root) if 'sfz' in spec else zones_map(spec, src_root) if 'map' in spec else zones_dir(spec, src_root, mono)
    if not zones:
        raise SystemExit(f'{iid} : aucune zone')
    # décodage, mélange des sources d'une zone
    audio = []
    gpeak = 1e-9
    for z in zones:
        parts = [decode(p, mono, off) * g for p, g, off in z['srcs']]
        ch = max(a.shape[1] for a in parts)
        n = max(a.shape[0] for a in parts)
        x = np.zeros((n, ch), dtype=np.float32)
        for a in parts:
            x[:a.shape[0]] += a if a.shape[1] == ch else np.repeat(a, ch, axis=1)
        if z.get('tune'):   # accord fin (cents) par rééchantillonnage linéaire
            r = 2 ** (z['tune'] / 1200)
            t = np.arange(0, n - 1, r)
            x = np.stack([np.interp(t, np.arange(n), x[:, c]) for c in range(ch)], axis=1).astype(np.float32)
        audio.append(x)
        gpeak = max(gpeak, float(np.max(np.abs(x))))
    # niveau : sonie des 400 premières ms de la nuance la plus forte (médiane), crête limitée à 0,95
    def loud(x):
        a = np.max(np.abs(x), axis=1)
        on = int(np.argmax(a > a.max() * 0.05))
        seg = x[on:on + int(0.4 * RATE)]
        return float(np.sqrt(np.mean(seg.astype(np.float64) ** 2)))
    ev = cfg.get('even', 0)
    if ev > 0:   # égalisation partielle du niveau d'une note à l'autre, nuance par nuance
        for v in {z['vhi'] for z in zones}:
            ids = [i for i, z in enumerate(zones) if z['vhi'] == v]
            lv = {i: loud(audio[i]) for i in ids}
            med = float(np.median(list(lv.values())))
            for i in ids:
                audio[i] = audio[i] * float(np.clip((med / max(lv[i], 1e-6)) ** ev, 0.25, 4.0))
        gpeak = max(float(np.max(np.abs(x))) for x in audio)
    top = [loud(x) for z, x in zip(zones, audio) if z['vhi'] == 127] or [loud(x) for x in audio]
    gain = min(cfg.get('rms', 0.15) / max(float(np.median(top)), 1e-6), 0.95 / gpeak)
    target = gpeak * gain
    max_lo, max_hi = cfg.get('maxSec', (10, 4))
    out_z = []
    total = 0
    for i, (z, x) in enumerate(zip(zones, audio)):
        t = min(1.0, max(0.0, (z['root'] - 21) / 87))
        y = trim(x * gain, target, max_lo + (max_hi - max_lo) * t, cfg.get('fade', 40), cfg.get('onset', 0.02))
        ls = le = 0
        if cfg.get('loop'):
            y, ls, le = make_loop(y)
        pcm = (np.clip(y, -1, 1) * 32767).astype('<i2')
        rawp = cache / f'{iid}_{i}.s16'
        pcm.tofile(rawp)
        total += y.shape[0]
        out_z.append({'raw': str(rawp), 'ch': int(y.shape[1]), 'root': int(np.clip(z['root'], 0, 127)),
                      'lo': int(np.clip(z['lo'], 0, 127)), 'hi': int(np.clip(z['hi'], 0, 127)),
                      'vlo': int(z['vlo']), 'vhi': int(z['vhi']), 'loopS': int(ls), 'loopE': int(le),
                      'rel': int(cfg.get('release', 250)), 'vm': 1 if z['layered'] else 2})
    man = cache / f'{iid}.json'
    man.write_text(json.dumps({'rate': RATE, 'zones': out_z}))
    out = out_dir / f'{iid}.sqbank'
    subprocess.run([str(HDPACK), str(man), str(out)], check=True, stdout=subprocess.DEVNULL)
    for z in out_z:
        os.remove(z['raw'])
    print(f'  → {out.name} : {len(out_z)} zones, {total / RATE:.0f} s d\'audio, {out.stat().st_size / 1e6:.1f} Mo')


def main():
    global HDPACK
    if len(sys.argv) < 3:
        print(__doc__)
        sys.exit(2)
    src, out = pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2])
    only = set(sys.argv[3:])
    out.mkdir(parents=True, exist_ok=True)
    cache = out / 'tmp'
    cache.mkdir(exist_ok=True)
    HDPACK = pathlib.Path(os.environ.get('HDPACK', HERE.parent.parent / 'build' / 'hdpack'))
    if not HDPACK.exists():
        subprocess.run(['g++', '-std=c++20', '-O2', '-I', str(HERE.parent.parent / 'third_party/sq_core/src'),
                        str(HERE / 'hdpack.cpp'), '-o', str(HDPACK)], check=True)
    idx_path = out / 'index.json'
    index = json.loads(idx_path.read_text()) if idx_path.exists() else {}
    for iid, cfg in INSTRUMENTS.items():
        if only and iid not in only:
            continue
        print(f'{iid} : {cfg["name"]}')
        build_instrument(iid, cfg, src, out, cache)
        index[iid] = {'name': cfg['name'], 'src': cfg['src']}
        idx_path.write_text(json.dumps(index, ensure_ascii=False, indent=1))
    (out / 'credits.txt').write_text(CREDITS)


if __name__ == '__main__':
    main()

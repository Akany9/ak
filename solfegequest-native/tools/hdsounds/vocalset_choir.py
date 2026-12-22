#!/usr/bin/env python3
"""Fabrique des échantillons de chœur (pupitres) à partir des chanteurs réels de VocalSet (CC BY 4.0).

    vocalset_choir.py <dossier VocalSet décompressé> <dossier de sortie>

Pour chaque enregistrement (sons tenus, gammes lentes et droites ; voyelle « a ») : suivi de hauteur image par image,
découpe des notes tenues (≥ 0,45 s, hauteur stable à ±45 cents), classées par chanteur, nuance (pp / slow_piano → p,
straight → mf, forte / slow_forte → f) et voix (femmes / hommes). Pour chaque note cible (tous les tons), 6 à 8
chanteurs différents sont ramenés à la hauteur exacte (en gardant 30 % de leur justesse propre, comme un vrai pupitre),
prolongés à partir de leur propre tenue (fondus enchaînés, sans boucle fixe), placés dans l'espace stéréo avec leur
propre attaque, additionnés puis passés dans une petite salle. Sorties : <sortie>/<pupitre>/Choir_<nuance>_<note>.wav

Source : Wilkins, Seetharaman, Wahl, Pardo (2018). VocalSet: A Singing Voice Dataset (1.2). Zenodo.
https://doi.org/10.5281/zenodo.1442513 — CC BY 4.0. Les échantillons produits sont une œuvre dérivée, même licence.
"""
import math
import pathlib
import subprocess
import sys

import numpy as np

RATE = 44100
AR = 16000          # analyse de hauteur
HOP = 160           # 10 ms
WIN = 1024
NAMES = ['C', 'Cs', 'D', 'Ds', 'E', 'F', 'Fs', 'G', 'Gs', 'A', 'As', 'B']
DYN_OF = {'pp': 'p', 'slow_piano': 'p', 'straight': 'mf', 'forte': 'f', 'slow_forte': 'f'}
# pupitres : (sexe des chanteurs, notes cibles)
PARTS = {
    'mixte': [('m', range(43, 52, 2)), ('m', range(53, 60, 2)), ('f', range(59, 67, 2)), ('f', range(67, 84, 2))],
    'hommes': [('m', range(40, 52, 2)), ('m', range(52, 70, 2))],
}


def load(path, rate):
    raw = subprocess.run(['ffmpeg', '-v', 'error', '-i', str(path), '-ac', '1', '-ar', str(rate), '-f', 'f32le', '-'],
                         capture_output=True, check=True).stdout
    return np.frombuffer(raw, dtype=np.float32).astype(np.float64)


def track(x):
    """hauteur (MIDI fractionnaire, nan si incertaine) et énergie par image de 10 ms — YIN vectorisé"""
    n = max(0, (x.size - WIN) // HOP)
    if n == 0:
        return np.zeros(0), np.zeros(0)
    idx = np.arange(WIN)[None, :] + HOP * np.arange(n)[:, None]
    fr = x[idx]
    fr = fr - fr.mean(axis=1, keepdims=True)
    W = WIN // 2
    a = np.fft.rfft(fr[:, :W], 2 * WIN)
    b = np.fft.rfft(fr, 2 * WIN)
    r = np.fft.irfft(np.conj(a) * b, 2 * WIN)[:, :W]
    sq = np.cumsum(np.concatenate([np.zeros((n, 1)), fr ** 2], axis=1), axis=1)
    e0 = sq[:, W:W + 1]
    et = sq[:, W:W + W] - sq[:, 0:W]
    d = e0 + et - 2 * r
    d[:, 0] = 0
    cm = np.ones_like(d)
    cs = np.cumsum(d[:, 1:], axis=1)
    cm[:, 1:] = d[:, 1:] * np.arange(1, W) / np.maximum(cs, 1e-12)
    lo = int(AR / 1100)
    sub = cm[:, lo:]
    below = sub < 0.12
    first = np.where(below.any(axis=1), below.argmax(axis=1), -1)
    f0 = np.full(n, np.nan)
    for i in np.where(first >= 0)[0]:
        t = first[i] + lo
        while t + 1 < W and cm[i, t + 1] < cm[i, t]:
            t += 1
        if 1 <= t < W - 1:
            p, q, s = cm[i, t - 1], cm[i, t], cm[i, t + 1]
            den = p - 2 * q + s
            tt = t + (0.5 * (p - s) / den if abs(den) > 1e-12 else 0)
        else:
            tt = t
        f0[i] = AR / tt
    rms = np.sqrt(np.mean(fr ** 2, axis=1))
    midi = 69 + 12 * np.log2(f0 / 440)
    midi[rms < rms.max() * 0.05] = np.nan
    return midi, rms


def segments(midi, min_len=45, tol=0.45):
    """suites d'images à hauteur stable → [(début, fin, hauteur médiane)] en images"""
    out, i, n = [], 0, midi.size
    while i < n:
        if np.isnan(midi[i]):
            i += 1
            continue
        j = i
        ref = midi[i]
        while j < n and not np.isnan(midi[j]) and abs(midi[j] - ref) < tol:
            ref = 0.9 * ref + 0.1 * midi[j]   # suit une dérive lente, pas un saut de note
            j += 1
        if j - i >= min_len:
            out.append((i, j, float(np.median(midi[i + 10:j - 5] if j - i > 20 else midi[i:j]))))
        i = max(j, i + 1)
    return out


def inventory(root):
    """parcourt VocalSet → liste de notes tenues {chanteur, sexe, nuance, fichier, t0, t1, hauteur}"""
    notes = []
    files = [p for p in sorted(root.rglob('*.wav'))
             if any(c in p.parts for c in ('long_tones', 'scales')) and p.parent.name in DYN_OF
             and p.stem.endswith('_a')]
    for k, p in enumerate(files):
        singer = p.stem.split('_')[0]
        if not singer[:1] in 'fm':
            continue
        try:
            x = load(p, AR)
        except subprocess.CalledProcessError:
            continue
        midi, _ = track(x)
        for i, j, m in segments(midi):
            notes.append(dict(singer=singer, sex=singer[0], dyn=DYN_OF[p.parent.name], file=p,
                              t0=i * HOP / AR, t1=(j * HOP + WIN // 2) / AR, midi=m))
        if k % 40 == 0:
            print(f'  analyse {k + 1}/{len(files)} : {len(notes)} notes tenues', flush=True)
    return notes


_cache = {}


def audio(p):
    if p not in _cache:
        if len(_cache) > 64:
            _cache.clear()
        _cache[p] = load(p, RATE)
    return _cache[p]


def extend(y, length, rng, xf=0.1):
    """prolonge une tenue jusqu'à « length » échantillons en enchaînant des morceaux de sa propre partie stable"""
    if y.size >= length:
        return y[:length].copy()
    att = int(0.25 * RATE)
    body = y[min(att, y.size // 3):]
    n = int(xf * RATE)
    out = y.copy()
    while out.size < length:
        span = body.size - n
        c = min(span, int(rng.uniform(0.35, 0.8) * RATE)) if span > n else body.size
        s0 = int(rng.integers(0, max(1, body.size - c)))
        chunk = body[s0:s0 + c]
        if chunk.size <= n or out.size <= n:
            out = np.concatenate([out, chunk])
            continue
        t = np.linspace(0, math.pi / 2, n)
        out[-n:] = out[-n:] * np.cos(t) + chunk[:n] * np.sin(t)
        out = np.concatenate([out, chunk[n:]])
    return out[:length]


def repitch(y, ratio):
    idx = np.arange(0, y.size - 1, ratio)
    return np.interp(idx, np.arange(y.size), y)


def hall(L, R, rng):
    """petite salle : réponse impulsionnelle de bruit décroissant (0,9 s), un peu différente à gauche et à droite"""
    n = int(0.9 * RATE)
    t = np.arange(n) / RATE
    outs = []
    for ch in (L, R):
        ir = rng.standard_normal(n) * np.exp(-t / 0.22)
        ir[:int(0.012 * RATE)] = 0
        ir /= np.sqrt(np.sum(ir ** 2))
        wet = np.fft.irfft(np.fft.rfft(ch, ch.size + n) * np.fft.rfft(ir, ch.size + n), ch.size + n)[:ch.size]
        outs.append(ch + 0.22 * wet)
    return outs


def build_note(pool, target, rng, length):
    by = {}
    for nt in pool:
        if abs(nt['midi'] - target) <= 2.2:
            by.setdefault(nt['singer'], []).append(nt)
    if not by:
        return None, 0
    singers = sorted(by, key=lambda s: min(abs(n['midi'] - target) for n in by[s]))[:8]
    L = np.zeros(length)
    R = np.zeros(length)
    for k, s in enumerate(singers):
        cands = sorted(by[s], key=lambda n: (abs(n['midi'] - target), -(n['t1'] - n['t0'])))[:3]
        nt = cands[int(rng.integers(0, len(cands)))]
        x = audio(nt['file'])
        a = max(0, int((nt['t0'] - 0.04) * RATE))
        y = x[a:int(nt['t1'] * RATE)]
        if y.size < int(0.3 * RATE):
            continue
        # justesse propre du chanteur (écart au demi-ton le plus proche) : on n'en garde que 25 %, pour la vie
        # de l'ensemble sans fausser l'accord ; l'écart à la note cible est entièrement corrigé
        own = float(np.clip(nt['midi'] - round(nt['midi']), -0.3, 0.3))
        ratio = 2 ** ((target + 0.25 * own - nt['midi']) / 12)
        y = repitch(y, ratio)
        y = extend(y, length - int(0.04 * RATE), rng)
        rms = np.sqrt(np.mean(y[int(0.3 * RATE):int(1.5 * RATE)] ** 2)) + 1e-9
        y = y / rms
        d = int(rng.uniform(0, 0.035) * RATE)
        pan = (k / max(1, len(singers) - 1) - 0.5) * 1.3 if len(singers) > 1 else 0
        pan += rng.uniform(-0.1, 0.1)
        g = rng.uniform(0.85, 1.0)
        seg = y[:length - d]
        L[d:d + seg.size] += seg * g * math.cos((pan + 1) * math.pi / 4)
        R[d:d + seg.size] += seg * g * math.sin((pan + 1) * math.pi / 4)
    fade = int(0.2 * RATE)
    for ch in (L, R):
        ch[-fade:] *= np.linspace(1, 0, fade)
    L, R = hall(L, R, rng)
    pk = max(np.max(np.abs(L)), np.max(np.abs(R))) + 1e-9
    return np.stack([L, R], axis=1) / pk * 0.89, len(singers)


def write_wav(path, y):
    pcm = (np.clip(y, -1, 1) * 32767).astype('<i2')
    subprocess.run(['ffmpeg', '-v', 'error', '-y', '-f', 's16le', '-ar', str(RATE), '-ac', '2', '-i', '-', str(path)],
                   input=pcm.tobytes(), check=True)


def main():
    root, out = pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2])
    rng = np.random.default_rng(1442513)
    notes = inventory(root)
    print(f'{len(notes)} notes tenues, {len({n["singer"] for n in notes})} chanteurs')
    for part, ranges in PARTS.items():
        d = out / part
        d.mkdir(parents=True, exist_ok=True)
        for sex, rg in ranges:
            for target in rg:
                for dyn in ('p', 'mf', 'f'):
                    pool = [n for n in notes if n['sex'] == sex and n['dyn'] == dyn]
                    y, k = build_note(pool, target, rng, int(4.5 * RATE))
                    if y is None:
                        continue
                    name = f'Choir_{dyn}_{NAMES[target % 12]}{target // 12 - 1}.wav'
                    write_wav(d / name, y)
                    print(f'  {part} {name} : {k} chanteurs', flush=True)


if __name__ == '__main__':
    main()

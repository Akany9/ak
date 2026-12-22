"""Lecteur SFZ minimal pour fabriquer les banques HD : en-têtes <control>/<global>/<master>/<group>/<region>,
#define, #include (chemins relatifs au fichier racine), default_path, héritage des opcodes.

Ne garde que ce que l'échantillonneur de Solfège Quest sait jouer : régions déclenchées à l'attaque, premier
tirage (seq_position=1, lorand=0), conditions de contrôleurs évaluées avec les valeurs par défaut (set_ccN).
"""
import pathlib
import re

NOTE = {'c': 0, 'd': 2, 'e': 4, 'f': 5, 'g': 7, 'a': 9, 'b': 11}


def key_of(v):
    v = v.strip().lower()
    if re.fullmatch(r'-?\d+', v):
        return int(v)
    m = re.fullmatch(r'([a-g])(#|b)?(-?\d)', v)
    if not m:
        return None
    n = NOTE[m.group(1)] + (1 if m.group(2) == '#' else -1 if m.group(2) == 'b' else 0)
    return n + (int(m.group(3)) + 1) * 12      # SFZ : c4 = 60


def _load(path, root, defs, depth=0):
    """texte SFZ avec #include développés et #define appliqués dans l'ordre de lecture (même en milieu de ligne)"""
    try:
        text = pathlib.Path(path).read_text(errors='replace')
    except OSError:
        return ''
    text = re.sub(r'/\*.*?\*/', ' ', text, flags=re.S)
    text = re.sub(r'//[^\n]*', '', text)
    out = []
    for piece in re.split(r'(#include\s+"[^"\n]+"?|#define\s+\$\w+\s+[^\s]+)', text):
        m = re.match(r'#define\s+(\$\w+)\s+([^\s]+)', piece)
        if m:
            defs[m.group(1)] = m.group(2).strip()
            continue
        m = re.match(r'#include\s+"([^"\n]+)"?', piece)
        if m:
            if depth < 16:
                out.append(' ' + _load(root / m.group(1), root, defs, depth + 1) + ' ')
            continue
        for k in sorted(defs, key=len, reverse=True):
            if k in piece:
                piece = piece.replace(k, defs[k])
        out.append(piece)
    return ''.join(out)


def parse(path):
    path = pathlib.Path(path)
    text = _load(path, path.parent, {})
    parts = re.split(r'<(\w+)>', text)
    control, glob, master, group = {}, {}, {}, {}
    regions = []
    opre = re.compile(r'([A-Za-z_][\w]*)=')

    def ops(body):
        d = {}
        ms = list(opre.finditer(body))
        for i, m in enumerate(ms):
            end = ms[i + 1].start() if i + 1 < len(ms) else len(body)
            d[m.group(1)] = body[m.end():end].strip()
        return d

    for i in range(1, len(parts), 2):
        hdr, body = parts[i].lower(), parts[i + 1]
        d = ops(body)
        if hdr == 'control':
            control.update(d)
        elif hdr == 'global':
            glob, master, group = d, {}, {}
        elif hdr == 'master':
            master, group = d, {}
        elif hdr == 'group':
            group = d
        elif hdr == 'region':
            r = {}
            r.update(glob)
            r.update(master)
            r.update(group)
            r.update(d)
            regions.append(r)
    cc = {}
    for k, v in control.items():
        m = re.fullmatch(r'set_cc(\d+)', k)
        if m:
            try:
                cc[int(m.group(1))] = float(v)
            except ValueError:
                pass
    base = path.parent / control.get('default_path', '')
    res = []
    for r in regions:
        if 'sample' not in r:
            continue
        if r.get('trigger', 'attack') not in ('attack', 'first'):
            continue
        if int(float(r.get('seq_position', 1))) != 1:
            continue
        if float(r.get('lorand', 0)) > 0:
            continue
        ok = True
        for k, v in r.items():
            m = re.fullmatch(r'(lo|hi)cc(\d+)', k)
            if m:
                val = cc.get(int(m.group(2)), 0)
                lim = float(v)
                if (m.group(1) == 'lo' and val < lim) or (m.group(1) == 'hi' and val > lim):
                    ok = False
        if 'sw_last' in r and key_of(r['sw_last']) != key_of(r.get('sw_default', r['sw_last'])):
            ok = False      # autre articulation (commutateur de touches) que celle par défaut
        if 'sw_down' in r:
            ok = False
        if not ok:
            continue
        key = key_of(r['key']) if 'key' in r else None
        lo = key_of(r.get('lokey', '0')) if key is None else key
        hi = key_of(r.get('hikey', '127')) if key is None else key
        kc = key_of(r.get('pitch_keycenter', str(key if key is not None else 60)))
        if lo is None or hi is None:
            continue
        if kc is None:
            kc = lo
        smp = r['sample'].replace('\\', '/')
        res.append({
            'sample': str((base / smp).resolve()),
            'lo': lo, 'hi': hi, 'root': kc,
            'vlo': int(float(r.get('lovel', 1))), 'vhi': int(float(r.get('hivel', 127))),
            'volume': float(r.get('volume', 0) or 0),
            'tune': float(r.get('tune', 0) or 0),
            'offset': int(float(r.get('offset', 0) or 0)),
            'release': float(r.get('ampeg_release', 0) or 0),
            'loop': r.get('loop_mode', '') in ('loop_continuous', 'loop_sustain'),
            'loop_start': int(float(r.get('loop_start', r.get('loopstart', 0)) or 0)),
            'loop_end': int(float(r.get('loop_end', r.get('loopend', 0)) or 0)),
        })
    return res

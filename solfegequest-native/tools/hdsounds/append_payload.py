#!/usr/bin/env python3
"""Ajoute les banques HD à la fin d'un exécutable (ou crée une charge utile seule).

  python3 tools/hdsounds/append_payload.py <exécutable ou -> <dossier des banques> <sortie>

« - » : charge utile seule (pour SQ_HDSOUNDS pendant le développement).
Structure (voir src/hdsounds.hpp) : [exécutable][banques alignées sur 4096 o][index JSON]
[pied 32 o : "SQHDPAK1", u64 décalage index, u64 taille index, u64 0]. Décalages absolus dans le fichier.
Une charge utile déjà présente dans l'exécutable source est retirée d'abord.
"""
import json
import pathlib
import shutil
import struct
import sys

ALIGN = 4096


def strip_payload(data_len, f):
    if data_len < 32:
        return data_len
    f.seek(data_len - 32)
    foot = f.read(32)
    if foot[:8] != b'SQHDPAK1':
        return data_len
    io, _ = struct.unpack('<QQ', foot[8:24])
    f.seek(io)
    idx = json.loads(f.read(data_len - 32 - io))
    start = idx.get('start', min(b['off'] for b in idx['banks']))
    return start


def main():
    if len(sys.argv) != 4:
        print(__doc__)
        sys.exit(2)
    exe, banks, out = sys.argv[1], pathlib.Path(sys.argv[2]), pathlib.Path(sys.argv[3])
    index = json.loads((banks / 'index.json').read_text())
    credits = (banks / 'credits.txt').read_text() if (banks / 'credits.txt').exists() else ''
    tmp = out.with_suffix(out.suffix + '.tmp')
    with open(tmp, 'wb') as o:
        if exe != '-':
            with open(exe, 'rb') as f:
                f.seek(0, 2)
                n = strip_payload(f.tell(), f)
                f.seek(0)
                left = n
                while left:
                    b = f.read(min(left, 1 << 20))
                    o.write(b)
                    left -= len(b)
        start = o.tell()
        entries = []
        for iid, meta in index.items():
            p = banks / f'{iid}.sqbank'
            if not p.exists():
                continue
            pad = (-o.tell()) % ALIGN
            o.write(b'\0' * pad)
            off = o.tell()
            with open(p, 'rb') as f:
                shutil.copyfileobj(f, o, 1 << 20)
            entries.append({'id': iid, 'name': meta['name'], 'src': meta.get('src', ''), 'off': off,
                            'size': o.tell() - off})
        idx = json.dumps({'banks': entries, 'credits': credits, 'start': start}, ensure_ascii=False).encode()
        io = o.tell()
        o.write(idx)
        o.write(b'SQHDPAK1' + struct.pack('<QQQ', io, len(idx), 0))
    tmp.replace(out)
    if exe != '-':
        out.chmod(0o755)
    print(f'{out} : {len(entries)} banques, {out.stat().st_size / 1e6:.0f} Mo')


if __name__ == '__main__':
    main()

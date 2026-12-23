#!/usr/bin/env python3
"""Emblèmes de marque : télécharge les tracés, les vectorise en contours simples et écrit assets/vehicules/logos.json (jamais versé au dépôt : ce sont des marques déposées).
   python3 logos.py [dossier de travail]      — il faut opencv et, pour les SVG, le Chromium de playwright (node). Sans ce fichier, emblemes.py retombe sur ses dessins simplifiés."""
import json
import math
import os
import subprocess
import sys
import urllib.request

import cv2
import numpy as np

ICI = os.path.dirname(os.path.abspath(__file__))
W, L, K = 'https://cdn.worldvectorlogo.com/logos/', 'https://cdn.jsdelivr.net/npm/simple-icons@5.0.0/icons/', 'https://images.seeklogo.com/logo-png/'
sombre = lambda r, v, b: (r + v + b) / 3 < 110
clair = lambda r, v, b: (r + v + b) / 3 > 150
# nom : (adresse, cadre utile x0 y0 x1 y1 en fraction, ce qui est chromé, fond noir sous la silhouette, demi-hauteur réelle en m)
SOURCES = {
    'peugeot': (W + 'peugeot-3.svg', (.34, 0, .64, .655), sombre, True, .062),               # lion au trait, 1975-1998
    'citroen': (W + 'citroen-2.svg', (.86, 0, 1, 1), sombre, False, .050),
    'mercedes': (L + 'mercedes.svg', None, sombre, False, .062), 'vw': (L + 'volkswagen.svg', None, sombre, False, .042),
    'nissan': (W + 'nissan.svg', None, sombre, True, .050),
    'datsun': (W + 'datsun.svg', None, lambda r, v, b: (r + v + b) / 3 > 140, True, .046), 'mazda': (W + 'mazda-2.svg', None, lambda r, v, b: b > r + 40, False, .021),
    'mitsubishi': (W + 'mitsubishi.svg', None, lambda r, v, b: r > b + 80, False, .040), 'jeep': (W + 'jeep-1.svg', None, lambda r, v, b: r + v + b < 480, False, .055),
    'landrover': (W + 'land-rover-1.svg', None, lambda r, v, b: r > 190 and b < 236, True, .030), 'uaz': (W + 'uaz.svg', None, lambda r, v, b: (r + v + b) / 3 < 225, True, .036),
    'lada': (L + 'lada.svg', None, sombre, False, .034), 'gaz': (W + 'gaz-1.svg', None, lambda r, v, b: (r + v + b) / 3 > 170, True, .105),
    'kamaz': (W + 'kamaz-1.svg', None, lambda r, v, b: r > 180 and b < 120, True, .15), 'zil': ('https://logotyp.us/file/zil.svg', None, sombre, False, .040),
    'ural': (K + '14/2/uralaz-logo-png_seeklogo-146273.png', (.11, .40, .89, .60), clair, False, .045), 'berliet': ('https://logos-world.net/wp-content/uploads/2023/07/Berliet-Logo.png', None, sombre, False, .090),
    'saviem': (K + '43/2/saviem-renault-logo-png_seeklogo-435408.png', (.605, .28, .907, .72), sombre, False, .040), 'ikarus': (W + 'ikarus.svg', None, clair, True, .085),
    'honda': (W + 'honda.svg', (.2, .2, .8, .62), lambda r, v, b: r > b + 60, False, .050), 'yamaha': (L + 'yamahamotorcorporation.svg', None, sombre, False, .036), 'vespa': (W + 'vespa-1.svg', None, lambda r, v, b: b > r + 60, False, .030),
    'umz': (K + '18/2/motorcycles-ural-logo-png_seeklogo-187022.png', None, clair, True, .042)}


def bande(P, e):
    """Trait d'épaisseur e le long d'une ligne brisée ouverte, onglets aux angles."""
    P = np.asarray(P, float)
    D = np.diff(P, axis=0)
    N = np.stack([-D[:, 1], D[:, 0]], 1) / np.linalg.norm(D, axis=1)[:, None]
    M = [N[0]] + [(a + b) / (1 + a @ b) for a, b in zip(N[:-1], N[1:])] + [N[-1]]
    return [[round(float(v), 4) for v in p] for p in [*(P + np.array(M) * e / 2), *(P - np.array(M) * e / 2)[::-1]]]


def anneau(cx, cy, a, b, e, n=48):
    c = lambda k: [[round(cx + (a - k) * math.cos(2 * math.pi * i / n), 4), round(cy + (b - k) * math.sin(2 * math.pi * i / n), 4)] for i in range(n)]
    return [c(0), c(e)]


# losange de Renault dessiné par Vasarely (1972) : deux équerres de trois filets, imbriquées
LOSANGE = [[bande([(s * (.10 - .02 * i), s * (.97 - .24 * i)), (s * (-.60 + .15 * i), s * (-.03 + .0 * i)), (s * (-.02 + .0 * i), s * (-.97 + .24 * i))], .075)] for s in (1, -1) for i in range(3)]
DESSINES = {'renault': dict(r=.062, l=.66, relief=LOSANGE, fond=[[[[0, 1.05], [-.68, 0], [0, -1.05], [.68, 0]]]]),
            'toyota': dict(r=.042, l=1.5, relief=[anneau(0, 0, 1.5, 1, .15), anneau(0, .42, .95, .46, .13), anneau(0, -.02, .42, .93, .13)], fond=[anneau(0, 0, 1.5, 1, .1)[:1]])}   # trois ellipses : la marque ne les adopte qu'en octobre 1989


def image(nom, dos):
    url = SOURCES[nom][0]
    f = os.path.join(dos, nom + os.path.splitext(url)[1])
    if not os.path.exists(f):
        with urllib.request.urlopen(urllib.request.Request(url, headers={'User-Agent': 'Mozilla/5.0'}), timeout=40) as r, open(f, 'wb') as s:
            s.write(r.read())
    if f.endswith('.svg'):                                            # image fidèle, dégradés compris
        g = f[:-4] + '_svg.png'
        if not os.path.exists(g):
            js = "const{chromium}=require('playwright');(async()=>{const b=await chromium.launch(),p=await b.newPage({viewport:{width:1600,height:1600},javaScriptEnabled:false});await p.setContent('<body style=\"margin:0;background:#fff\"><img style=\"width:1600px;height:1600px;object-fit:contain\" src=\"data:image/svg+xml;base64,'+require('fs').readFileSync(process.argv[1]).toString('base64')+'\">');await p.waitForTimeout(150);await p.screenshot({path:process.argv[2]});await b.close()})()"
            subprocess.run(['node', '-e', js, f, g], check=True)
        f = g
    a = cv2.imread(f, cv2.IMREAD_UNCHANGED)
    if a.ndim == 2:
        a = cv2.cvtColor(a, cv2.COLOR_GRAY2BGR)
    if a.shape[2] == 4:
        k = a[:, :, 3:] / 255.
        a = (a[:, :, :3] * k + 255 * (1 - k)).astype(np.uint8)
    return a


def rogner(a):
    m = (a.min(2) < 235)
    y, x = np.where(m.any(1))[0], np.where(m.any(0))[0]
    return a[y[0]:y[-1] + 1, x[0]:x[-1] + 1]


def contours(m, h, tol, nom=''):
    """Régions pleines d'un masque : [[extérieur, trou, …], …], centrées, y vers le haut, demi-hauteur 1."""
    C, H = cv2.findContours(m, cv2.RETR_CCOMP, cv2.CHAIN_APPROX_NONE)
    R = {}
    for i, c in enumerate(C):
        if cv2.contourArea(c) < (h * .012) ** 2 or nom == 'jeep' and cv2.contourArea(c) < 420:
            continue
        p = cv2.approxPolyDP(c, tol, True)[:, 0].astype(float)
        if len(p) < 3:
            continue
        q = [[round((x - m.shape[1] / 2) / (h / 2), 4), round((h / 2 - y) / (h / 2), 4)] for x, y in p]
        if H[0][i][3] < 0:
            R.setdefault(i, [None])[0] = q
        else:
            R.setdefault(int(H[0][i][3]), [None]).append(q)
    return [r for r in R.values() if r[0]]


if __name__ == '__main__':
    dos = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else 'logos_sources')
    os.makedirs(dos, exist_ok=True)
    R = dict(DESSINES)
    for nom, (url, cadre, encre, fond, r) in SOURCES.items():
        try:
            a = image(nom, dos)
        except Exception as e:
            print('absent', nom, e)
            continue
        a = rogner(a)
        if cadre:
            h, w = a.shape[:2]
            a = a[int(cadre[1] * h):int(cadre[3] * h), int(cadre[0] * w):int(cadre[2] * w)]
        k = 900 / max(a.shape[:2])
        a = cv2.resize(a, None, fx=k, fy=k, interpolation=cv2.INTER_CUBIC)
        a = cv2.copyMakeBorder(a, 8, 8, 8, 8, cv2.BORDER_REPLICATE if cadre else cv2.BORDER_CONSTANT, value=(255, 255, 255))
        if k > 2:                                                     # petite image : bords lissés avant le seuil
            a = cv2.GaussianBlur(a, (0, 0), k * .9)
        m = np.vectorize(lambda b, v, r_: encre(int(r_), int(v), int(b)))(a[:, :, 0], a[:, :, 1], a[:, :, 2]).astype(np.uint8)
        plein = np.zeros_like(m)                                      # silhouette : tout ce qui n'est pas le blanc du dehors
        f = (a.min(2) < 200).astype(np.uint8)
        C, _ = cv2.findContours(f, cv2.RETR_EXTERNAL, cv2.CHAIN_APPROX_NONE)
        cv2.drawContours(plein, C, -1, 1, -1)
        m = cv2.morphologyEx(m * (plein if fond else 1), cv2.MORPH_OPEN, np.ones((3, 3), np.uint8))
        y, x = np.where((plein if fond else m).any(1))[0], np.where((plein if fond else m).any(0))[0]
        t = (slice(max(0, y[0] - 2), y[-1] + 3), slice(max(0, x[0] - 2), x[-1] + 3))
        m, plein = m[t].copy(), plein[t].copy()
        h = m.shape[0]
        tol = 1.1
        R[nom] = dict(r=r, l=round(m.shape[1] / h, 3), relief=contours(m, h, tol, nom), fond=contours(plein, h, tol) if fond else [])
        print(nom, m.shape, sum(len(c) for q in R[nom]['relief'] for c in q), 'points')
    if 'saviem' in R:                                                 # le nom suivi du losange
        q = R['saviem']
        q['relief'] = [[[[x - .95, y] for x, y in c] for c in g] for g in q['relief']] + [[[[x * 1.05 + q['l'] + .10, y * 1.05] for x, y in c] for c in g] for g in LOSANGE]
        q['l'] = q['l'] + .95
    s = os.path.join(ICI, '..', '..', 'assets', 'vehicules', 'logos.json')
    os.makedirs(os.path.dirname(s), exist_ok=True)
    json.dump(R, open(s, 'w'), separators=(',', ':'))
    A = []                                                            # planche de contrôle
    for nom, q in R.items():
        t = np.full((260, 330, 3), 200, np.uint8)
        k = min(115, 155 / q['l'])
        for cle, col in (('fond', (40, 40, 40)), ('relief', (250, 250, 250) if q['fond'] else (30, 30, 30))):
            for reg in q[cle]:
                cv2.fillPoly(t, [np.int32([[165 + x * k, 125 - y * k] for x, y in c]) for c in reg], col, cv2.LINE_AA)
        cv2.putText(t, nom, (5, 255), 0, .6, (200, 0, 0), 1)
        A.append(t)
    while len(A) % 6:
        A.append(np.full((260, 330, 3), 255, np.uint8))
    cv2.imwrite(os.path.join(dos, 'planche.png'), np.vstack([np.hstack(A[i:i + 6]) for i in range(0, len(A), 6)]))

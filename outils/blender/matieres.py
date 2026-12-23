# Matières des armes : couleur, relief, rugosité, métal. Photos scannées CC0 (Poly Haven, ambientCG : voir photos.sh) quand elles sont là, ramenées aux teintes d'armes ; sinon calcul (bruits raccordables). Aucune image de jeu. Teintes DÉCLARÉES.
import os

import numpy as np
from formes import GENRE, MATIERES

N = 512


def bruit(graine, bas, haut, sx=1.0, sy=1.0):
    """Bruit filtré par bande (cycles par tuile), raccordable, moyenne 0, écart type 1 ; sx, sy étirent."""
    g = np.random.default_rng(graine).standard_normal((N, N))
    fx, fy = np.meshgrid(np.fft.fftfreq(N) * N * sx, np.fft.fftfreq(N) * N * sy)
    r = np.hypot(fx, fy)
    f = np.exp(-(r / haut) ** 2) * (1 - np.exp(-(r / max(bas, 1e-3)) ** 2)) / np.maximum(r, 1) ** 0.5
    x = np.fft.ifft2(np.fft.fft2(g) * f).real
    return (x - x.mean()) / x.std()


def marche(x, a, b):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def teinte(h, *paires):
    """h de 0 à 1 → dégradé entre des couleurs 0xrrggbb."""
    c = np.array([[(p >> 16) & 255, (p >> 8) & 255, p & 255] for p in paires], float) / 255
    k = np.clip(h, 0, 1) * (len(c) - 1)
    i = np.clip(k.astype(int), 0, len(c) - 2)
    f = (k - i)[..., None]
    return c[i] * (1 - f) + c[i + 1] * f


def rayures(graine, seuil=2.4):
    a = bruit(graine, 6, 220, 0.04, 1)
    b = bruit(graine + 1, 6, 220, 1, 0.05)
    return marche(np.maximum(a, b), seuil, seuil + 0.9)


def bois(graine, c, pore, contraste=0.34):
    y = np.mgrid[0:N, 0:N][0] / N
    d = bruit(graine, 0, 1.6, 0.15, 1) * 0.02
    veine = 0.5 + 0.5 * np.sin(2 * np.pi * (y * 13 + d * 13 + bruit(graine + 3, 0, 9, 0.05, 1) * 0.12))
    fibre = bruit(graine + 1, 8, 260, 0.03, 1)
    trou = marche(bruit(graine + 2, 20, 256, 0.06, 1), 1.5, 2.6) * pore
    h = 0.5 + (veine - 0.5) * contraste + fibre * 0.09 + bruit(graine + 5, 0, 3) * 0.08
    col = teinte(h, *c) * (1 - 0.55 * trou[..., None])
    return col, fibre * 0.12 - trou * 1.0, 0.46 + 0.05 * fibre + 0.2 * trou - 0.08 * veine, 0.0


def photo(nom, sorte):
    """Image carrée raccordable, valeurs 0 à 1, première ligne en bas ; None si absente."""
    d = os.environ.get('ARMES_PHOTOS', '')
    f = os.path.join(d, '%s_%s.jpg' % (nom, sorte))
    if not d or not os.path.exists(f):
        return None
    from PIL import Image
    return np.asarray(Image.open(f).convert('RGB').resize((N, N), Image.LANCZOS), float)[::-1] / 255


def centre(x, k=1.0):
    """Écart relatif à la moyenne, écart type ramené à 1 puis multiplié par k."""
    return (x - x.mean()) / (x.std() + 1e-6) * k


def scan(nom, teintes, contraste, rugosite, d_rug, force=1.0, part=0.0, echelle=1):
    """Scan → (couleur recalée sur le dégradé `teintes`, relief sous forme de normale xy, rugosité). part : fraction de la couleur d'origine gardée ; echelle : répétitions entières."""
    c, n, r = [photo(nom, s) for s in ('diff', 'nor_gl', 'rough')]
    if c is None:
        return None
    if echelle > 1:
        f = lambda x: np.tile(x[::echelle, ::echelle], (echelle, echelle, 1)) if x is not None else None
        c, n, r = f(c), f(n), f(r)
    l = c @ [0.3, 0.59, 0.11]
    q = teinte(0.5 + np.clip(centre(l), -3, 3) * contraste, *teintes)
    q = q * (1 - part) + part * c * (q.mean((0, 1)) / np.maximum(c.mean((0, 1)), 1e-3))
    xy = 0.5 + (n[..., :2] - 0.5) * force
    return q, xy, np.clip(rugosite + np.clip(centre(r[..., 0]), -3, 3) * d_rug, 0.05, 0.95)


SCANS = {  # matière : scan, teintes, contraste, rugosité moyenne et écart, relief, part de couleur d'origine, métal
    'bruni': ('Metal027', (0x15171C, 0x24272D, 0x363940), 0.13, 0.36, 0.045, 0.8, 0.0, 0.9),
    'phosphate': ('Metal038', (0x282A28, 0x3A3C39, 0x51524D), 0.15, 0.6, 0.04, 1.0, 0.0, 0.65),
    'noyer': ('walnut_veneer_02', (0x24130A, 0x55341E, 0x855A36), 0.2, 0.47, 0.05, 1.3, 0.2, 0.0),
    'stratifie': ('Wood066', (0x47200F, 0x7E431D, 0xA96A33), 0.17, 0.27, 0.05, 0.6, 0.25, 0.0),
    'cuir': ('brown_leather', (0x20120A, 0x432715, 0x6A4326), 0.17, 0.55, 0.07, 1.2, 0.2, 0.0),
    'toile': ('Fabric019', (0x33301C, 0x545033, 0x77704C), 0.16, 0.9, 0.03, 1.3, 0.0, 0.0),
    'acier_nu': ('Metal009', (0x707073, 0x8E8E90, 0xABABAA), 0.13, 0.32, 0.05, 1.0, 0.0, 1.0),
    'laiton': ('Metal007', (0x7D5E2B, 0xB18D47, 0xD6B56C), 0.17, 0.3, 0.06, 0.7, 0.25, 1.0),
    'polymere': ('Plastic006', (0x131312, 0x1D1D1C, 0x2C2C2A), 0.14, 0.58, 0.05, 1.0, 0.0, 0.0),
    'rouille': ('Rust004', (0x2A130A, 0x5A2D16, 0x8A4D26), 0.18, 0.86, 0.04, 1.3, 0.4, 0.0),
    'olive': ('Metal046B', (0x32371F, 0x414829, 0x525A36), 0.08, 0.6, 0.05, 0.7, 0.0, 0.0),
}


def usure():
    """R : rayures fines ; V : écaillage ; B : traces de doigts."""
    a, b, c = photo('Scratches003', 'opa'), photo('PaintedMetal004', 'metal'), photo('Fingerprints002', 'opa')
    if a is None or b is None or c is None:
        return np.stack([rayures(9001), marche(bruit(9003, 4, 60), 0.6, 1.4), np.clip(0.5 + 0.25 * bruit(9004, 2, 30), 0, 1)], -1)
    return np.stack([np.clip(a[..., 0] * 1.7, 0, 1), b[..., 0], c[..., 0]], -1)


def matiere(nom):
    if nom == 'usure':
        return usure(), np.full((N, N, 2), 0.5), np.full((N, N), 0.5), 0.0
    if nom in SCANS:
        s, t, k, ru, dr, fo, pa, me = SCANS[nom]
        x = scan(s, t, k, ru, dr, fo, pa, 2 if nom == 'phosphate' else 1)
        if x is not None:
            c, n, r = x
            if nom == 'stratifie':                               # lits collés du contreplaqué de bouleau
                y = np.mgrid[0:N, 0:N][0] / N
                lit = 0.5 + 0.5 * np.tanh(4 * np.sin(2 * np.pi * y * 26))
                c = c * (0.88 + 0.16 * lit[..., None])
            return c, n, r, me
    return calculee(nom)


def calculee(nom):
    g = 100 * (MATIERES.index(nom) + 1)
    grain, large = bruit(g, 60, 256), bruit(g + 1, 0, 5)
    if nom == 'bruni':
        r = rayures(g + 2)
        return teinte(0.5 + large * 0.13 + grain * 0.05, 0x1D2026, 0x2B2E34, 0x3D3F43) * (1 - r[..., None]) + r[..., None] * 0.42, grain * 0.03 - r * 0.25, 0.36 + large * 0.05 + grain * 0.03 + r * 0.08, 0.85
    if nom == 'phosphate':
        r = rayures(g + 2, 2.7)
        return teinte(0.5 + large * 0.12 + grain * 0.13, 0x2B2D2B, 0x3C3E3B, 0x52534E) * (1 - r[..., None]) + r[..., None] * 0.45, grain * 0.12 - r * 0.3, 0.62 + grain * 0.05 + large * 0.03 - r * 0.2, 0.6
    if nom == 'noyer':
        return bois(g, (0x2E1A0E, 0x54331B, 0x7A4E2B), 1.0)
    if nom == 'stratifie':                                       # contreplaqué de bouleau verni des AK : lits clairs et sombres
        c, h, r, m = bois(g, (0x4A2212, 0x733B1C, 0x96572C), 0.5, 0.2)
        y = np.mgrid[0:N, 0:N][0] / N
        lit = 0.5 + 0.5 * np.tanh(4 * np.sin(2 * np.pi * (y * 22 + bruit(g + 7, 0, 3, 0.4, 1) * 0.04)))
        return c * (0.9 + 0.12 * lit[..., None]), h * 0.5, r - 0.17, m
    if nom == 'bakelite':
        t = bruit(g + 2, 2, 24)
        return teinte(0.5 + t * 0.07 + grain * 0.04, 0x3A150B, 0x55200F, 0x743018), grain * 0.05, 0.3 + large * 0.05, 0.0
    if nom == 'marquage':                                        # lettres frappées : fond mat éclairci
        return teinte(0.5 + grain * 0.2, 0x8E8C82, 0xB4B2A6, 0xC9C7BA), grain * 0.1, 0.72 + grain * 0.05, 0.0
    if nom.endswith('_quad'):                                    # quadrillage taillé : pyramides au pas de 1,5 mm
        c, h, r, m = calculee({'noyer_quad': 'noyer', 'poly_quad': 'polymere', 'bakelite_quad': 'bakelite'}[nom])
        c = matiere({'noyer_quad': 'noyer', 'poly_quad': 'polymere', 'bakelite_quad': 'bakelite'}[nom])[0]
        y, x = np.mgrid[0:N, 0:N] / N * 116 * np.pi
        q = np.abs(np.sin(x + y)) * np.abs(np.sin(x - y))
        return c * (0.62 + 0.5 * q[..., None]), h * 0.3 + q * 1.7, r + 0.1 - 0.1 * q, m
    if nom == 'polymere':
        return teinte(0.5 + grain * 0.12 + large * 0.1, 0x141413, 0x1E1E1D, 0x2B2B29), grain * 0.2, 0.6 + grain * 0.06, 0.0
    if nom == 'olive':
        e = marche(bruit(g + 2, 3, 40), 2.2, 2.6)
        return teinte(0.5 + large * 0.16 + grain * 0.06, 0x2D3220, 0x3E4429, 0x535738) * (1 - e[..., None]) + e[..., None] * 0.2, grain * 0.12 - e * 0.9, 0.55 + large * 0.05 + grain * 0.03, 0.0
    if nom == 'toile':
        y, x = np.mgrid[0:N, 0:N] / N * 2 * np.pi
        f = 64
        t = np.maximum(np.sin(x * f) * np.sign(np.sin(y * f / 2)), np.cos(y * f) * 0.8)
        return teinte(0.5 + t * 0.2 + large * 0.1, 0x33301C, 0x545033, 0x77704C), t * 0.8 + grain * 0.1, np.full((N, N), 0.9), 0.0
    if nom == 'cuir':
        pl = -np.abs(bruit(g + 2, 10, 50))
        return teinte(0.6 + pl * 0.25 + large * 0.12, 0x20120A, 0x432715, 0x6A4326), pl * 0.7 + grain * 0.1, 0.55 - pl * 0.1, 0.0
    if nom == 'acier_nu':
        s = bruit(g + 2, 20, 256, 1, 0.03)
        return teinte(0.5 + s * 0.08 + large * 0.08, 0x77777A, 0x949496, 0xAFAFAE), s * 0.1, 0.3 + s * 0.04 + large * 0.03, 1.0
    if nom == 'laiton':
        return teinte(0.5 + large * 0.15 + grain * 0.05, 0x8D6C31, 0xBA954B, 0xD6B468), grain * 0.05, 0.28 + large * 0.06, 1.0
    if nom == 'noir':
        return np.full((N, N, 3), 0.012), grain * 0.05, np.full((N, N), 0.85), 0.0
    if nom == 'jaune':
        return teinte(0.5 + grain * 0.15 + large * 0.1, 0x9A7A14, 0xC79E22, 0xDDB63A), grain * 0.1, 0.6 + grain * 0.04, 0.0
    if nom == 'caoutchouc':
        return teinte(0.5 + grain * 0.12 + large * 0.1, 0x0E0E0E, 0x181817, 0x242423), grain * 0.25, 0.82 + grain * 0.04, 0.0
    if nom == 'rouille':
        return teinte(0.5 + large * 0.16 + grain * 0.1, 0x2A130A, 0x5A2D16, 0x8A4D26), grain * 0.3, 0.86 + grain * 0.03, 0.0
    return teinte(0.5 + large * 0.1, 0x101A24, 0x182636, 0x24364A), grain * 0.0, np.full((N, N), 0.06), 0.0   # verre traité


def normale(h, force=2.2):
    """Relief → composantes x, y de la normale (0 à 1)."""
    dx = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) * force / 2
    dy = (np.roll(h, -1, 0) - np.roll(h, 1, 0)) * force / 2
    q = np.sqrt(1 + dx * dx + dy * dy)
    return np.stack([0.5 - 0.5 * dx / q, 0.5 - 0.5 * dy / q], -1)


def mips(x):
    r = [x]
    while r[-1].shape[0] > 1:
        a = r[-1]
        r.append((a[::2, ::2] + a[1::2, ::2] + a[::2, 1::2] + a[1::2, 1::2]) / 4)
    return r


def carres(x):
    h = x.shape[0]
    if h < 4:
        x = np.tile(x, (4 // h, 4 // h, 1))
        h = 4
    return x.reshape(h // 4, 4, h // 4, 4, -1).swapaxes(1, 2).reshape(-1, 16, x.shape[-1])


def bc1(x):
    b = carres(np.clip(x, 0, 1))
    d = b - b.mean(1, keepdims=True)
    cov = np.einsum('nki,nkj->nij', d, d)
    v = np.ones((len(b), 3))
    for _ in range(6):
        v = np.einsum('nij,nj->ni', cov, v) + 1e-9
        v /= np.linalg.norm(v, axis=1, keepdims=True)
    t = np.einsum('nki,ni->nk', d, v)
    m = b.mean(1)
    q = lambda c: ((np.clip(c, 0, 1) * [31, 63, 31] + 0.5).astype(np.uint32) * [2048, 32, 1]).sum(1).astype(np.uint32)
    a, z = q(m + v * t.max(1)[:, None]), q(m + v * t.min(1)[:, None])
    a, z = np.maximum(a, z), np.minimum(a, z)
    dec = lambda c: np.stack([(c >> 11) / 31, (c >> 5 & 63) / 63, (c & 31) / 31], -1)
    A, Z = dec(a), dec(z)
    P = np.stack([A, Z, (2 * A + Z) / 3, (A + 2 * Z) / 3], 1)
    i = ((b[:, :, None] - P[:, None]) ** 2).sum(-1).argmin(-1).astype(np.uint32)
    i[a == z] = 0
    s = np.zeros(len(b), [('a', '<u2'), ('b', '<u2'), ('i', '<u4')])
    s['a'], s['b'], s['i'] = a, z, (i << (2 * np.arange(16, dtype=np.uint32))).sum(1)
    return s.tobytes()


def bc4(x):
    b = (carres(x[..., None])[..., 0] * 255 + 0.5).clip(0, 255).astype(int)
    a, z = b.max(1), b.min(1)
    a = np.where(a == z, np.minimum(a + 1, 255), a)
    z = np.where(a == z, a - 1, z)
    k = np.rint((a[:, None] - b) * 7 / (a - z)[:, None]).astype(int).clip(0, 7)   # 0 : a … 7 : z
    i = np.where(k == 0, 0, np.where(k == 7, 1, k + 1)).astype(np.uint64)
    m = (i << (3 * np.arange(16, dtype=np.uint64))).sum(1)
    s = np.zeros((len(b), 8), np.uint8)
    s[:, 0], s[:, 1] = a, z
    for o in range(6):
        s[:, 2 + o] = (m >> np.uint64(8 * o)) & np.uint64(255)
    return s


def bc5(x):
    return np.concatenate([bc4(x[..., 0]), bc4(x[..., 1])], 1).tobytes()


def comprimer(couches):
    """[(couleur 0..1, normale xy 0..1, rugosité, métal)] → octets BC1, BC5 (normale), BC4 (rugosité), couche par couche avec niveaux."""
    C, H, R = [], [], []
    for c, n, r, *_ in couches:
        C += [bc1(q) for q in mips(c)]
        H += [bc5(q) for q in mips(n)]
        R += [bc4(q[..., 0]).tobytes() for q in mips(np.clip(r, 0.05, 1)[..., None])]
    return b''.join(C), b''.join(H), b''.join(R)


def toutes():
    r = []
    for n in MATIERES:
        c, h, ru, me = matiere(n)
        r.append((np.clip(c, 0, 1), h if h.ndim == 3 else normale(h), np.clip(ru, 0.05, 1), me, GENRE.get(n, 5)))
    return r

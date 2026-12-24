# Inscriptions imprimées : aucune lettre en relief. Chaque caractère est un petit carreau posé sur la tôle, dont le dessin vient d'une couche de la planche de matières (champ de distance : net de près, usé avec la peinture).
# Polices : Liberation Sans Bold (OFL), et la même en pochoir pour les engins militaires. Langues : portugais et anglais.
import numpy as np

CASES = 10                                                            # planche de 10 × 10
LETTRES = 'ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789ÁÂÃÇÉÊÍÓÔÕÚ.,-/%²°+:'
POCHOIR = 'ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789'
POLICE = '/usr/share/fonts/truetype/liberation/LiberationSans-Bold.ttf'
H, SERRE, BANDE = 0.54, 0.86, 0.12                                    # hauteur de capitale, chasse et demi-bande du champ, en part de case
ENCRES = {'marquage': 0, 'plastique': 1, 'chassis': 1, 'feu_rouge': 2, 'peinture2': 3, 'feu_orange': 4, 'chrome': 5}   # blanc, noir, rouge, seconde couleur du véhicule, jaune, argent
_f = {}


def _police(t):
    from PIL import ImageFont
    if t not in _f:
        _f[t] = ImageFont.truetype(POLICE, t)
    return _f[t]


def chasse(k):
    return _police(1000).getlength(k) / 729 * SERRE                   # capitale : 0,729 cadratin


def planche(N):
    """Champ de distance signé des caractères, 0,5 au bord."""
    from PIL import Image, ImageDraw
    P = np.zeros((N, N))
    n = N / CASES
    K = 6
    for i, k in enumerate(LETTRES + POCHOIR):
        g = int(np.ceil(n)) * K
        t = int(round(H * n * K / 0.729))
        f = _police(t)
        im = Image.new('L', (int(g / SERRE), g), 0)
        d = ImageDraw.Draw(im)
        d.text((im.width / 2, g * (0.5 + H / 2)), k, fill=255, anchor='ms', font=f)
        if i >= len(LETTRES) and k in 'ABDOPQR04689':                 # ponts du pochoir
            d.rectangle([im.width / 2 - g * .022, 0, im.width / 2 + g * .022, g], fill=0)
        a = np.asarray(im.resize((g, g))) > 127
        b = np.zeros_like(a)
        b[1:-1, 1:-1] = (a[1:-1, 1:-1] != a[:-2, 1:-1]) | (a[1:-1, 1:-1] != a[1:-1, :-2])
        B = np.argwhere(b).astype(np.float32) / K
        l, c = divmod(i, CASES)
        y0, x0 = int(l * n), int(c * n)
        Y, X = np.mgrid[y0:int((l + 1) * n), x0:int((c + 1) * n)]
        y, x = Y + .5 - l * n, X + .5 - c * n
        q = np.sqrt(((y[..., None] - B[:, 0]) ** 2 + (x[..., None] - B[:, 1]) ** 2).min(-1))
        dans = a[np.clip((y * K).astype(int), 0, g - 1), np.clip((x * K).astype(int), 0, g - 1)]
        P[Y, X] = np.clip(.5 + np.where(dans, q, -q) / (2 * BANDE * n), 0, 1)
    P[int(9 * n):, int(9 * n):] = 1                                   # dernière case : aplat
    return P


def carreaux(mot, h, pochoir=False):
    """Mot → [(x centre, y centre, demi-côté, u0, v0)] en m, centré ; plusieurs lignes possibles."""
    R, L = [], mot.split('\n')
    for j, l in enumerate(L):
        w = [chasse(k) if k != ' ' else .42 for k in l]
        x = -sum(w) / 2
        for k, e in zip(l, w):
            if k != ' ':
                i = len(LETTRES) + POCHOIR.index(k) if pochoir and k in POCHOIR else LETTRES.find(k)
                assert i >= 0, 'caractère absent de la planche : %r dans %r' % (k, mot)
                R.append(((x + e / 2) * h, ((len(L) - 1) / 2 - j) * 1.45 * h, .5 * h / H, (i % CASES) / CASES, (i // CASES) / CASES, min(.5 / H, e / 2) * h, min(.5 / H, .72) * h))
            x += e
    return R


def imprimer(E, S, pochoir, civil=False):
    """Pose tous les mots demandés, caractère par caractère, sur la tôle qui se trouve dessous."""
    for mot, c, u, v, h, mat, niv, piece in E.__dict__.pop('textes', []):
        if civil and h > .017 and piece != 'logo':                    # civils : plus de gros textes
            continue
        n = np.cross(u, v)
        n = n / np.linalg.norm(n)
        encre = ENCRES.get(mat, 0)
        for x, y, r, u0, v0, ru, rv in carreaux(mot.upper(), h, pochoir and h > .045):
            m = 2 if r < .12 else 4
            P, F, U, nom, bon, D = [], [], [], {}, True, []
            for a in range(m + 1):
                for b in range(m + 1):
                    p = c + u * (x - ru + 2 * ru * a / m) + v * (y - rv + 2 * rv * b / m)
                    t = [g for g in (S.rayon(p + n * k, -n) for k in (.03, .13)) if g is not None and abs(np.dot(g[0] - p, n)) < .12]
                    g = min(t, key=lambda g: abs(np.dot(g[0] - p, n))) if t else None   # la tôle la plus proche du plan demandé
                    if g is not None:
                        bon = bon and not g[2].startswith('v_')
                        nom[g[2]] = nom.get(g[2], 0) + 1
                    P.append(p)
                    D.append(np.dot(g[0] - p, n) if g is not None else np.nan)
            D = np.array(D)
            if np.isnan(D).all():                                    # rien sous la lettre : on la cherche plus loin (tourelle bombée), sinon elle n'existe pas
                g = S.rayon(c + u * x + v * y + n * .15, -n)
                if g is None or np.dot(g[0] - (c + u * x + v * y), n) < -.9 or g[2].startswith('v_'):
                    continue
                D[:] = np.dot(g[0] - (c + u * x + v * y), n)
                nom[g[2]] = 1
            med = float(np.nanmedian(D))
            D = np.where(np.isnan(D) | (abs(D - med) > .5 * r), med, D)   # un coin tombé dans une fente ou sur un rivet suit le reste de la lettre
            if m == 2:                                               # petit caractère : une facette rigide, posée sur la tôle bombée sans y plonger
                A = np.array([[1, a - 1, b - 1] for a in range(3) for b in range(3)], float)
                Q = A @ np.linalg.lstsq(A, D, rcond=None)[0]
                D = Q + min(float((D - Q).max()), .5 * r)
            P = [p + n * (d + .0018) for p, d in zip(P, D)]
            nom = max(nom, key=nom.get) if nom else None
            if not bon:
                continue
            e = .002 / CASES                                          # jamais dans la case voisine
            fa, fb = (lambda a: .5 + (a / m - .5) * ru / r), (lambda b: .5 - (b / m - .5) * rv / r)      # carré rogné à la chasse : deux lettres voisines ne se recouvrent jamais dans le même plan
            co = lambda a, b: (2 * encre + u0 + e + (1 / CASES - 2 * e) * fa(a), v0 + e + (1 / CASES - 2 * e) * fb(b))
            for a in range(m):
                for b in range(m):
                    q = [(a, b), (a + 1, b), (a + 1, b + 1), (a, b + 1)]
                    F.append(tuple(i * (m + 1) + j for i, j in q))
                    U.append([co(i, j) for i, j in q])
            w = np.cross(P[F[0][1]] - P[F[0][0]], P[F[0][2]] - P[F[0][0]])
            if np.dot(w, n) < 0:
                F, U = [f[::-1] for f in F], [k[::-1] for k in U]
            E.p('logo' if piece == 'logo' else nom or piece, 'marquage', niv).poser(P, F, uv=U)

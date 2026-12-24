# Boîte à outils de carrosserie : nappes, tôles pliées, solides, extraction. Mètres ; repère du jeu : x gauche, y haut, z avant, origine au sol au milieu des essieux.
import bisect
import functools
import math

import numpy as np

MATIERES = ['peinture', 'peinture2', 'chassis', 'chrome', 'pneu', 'jante', 'verre', 'phare', 'feu_rouge', 'feu_orange', 'plastique', 'skai', 'garniture', 'bois', 'bache', 'acier', 'fonte', 'cadran', 'plaque', 'marquage', 'interieur', 'terre', 'rouille', 'usure', 'echappement', 'mousse', 'moquette', 'gaine', 'ebonite', 'cadran2', 'symboles', 'cadran3']
M = {n: i for i, n in enumerate(MATIERES)}
TUILE = {'peinture': 1.0, 'peinture2': 1.0, 'chassis': 0.8, 'skai': 0.5, 'garniture': 0.5, 'bois': 0.9, 'bache': 0.5, 'acier': 0.5, 'fonte': 0.5, 'interieur': 0.8, 'jante': 0.5, 'feu_rouge': 0.11, 'feu_orange': 0.11, 'echappement': 0.4, 'mousse': 0.35, 'moquette': 0.6, 'gaine': 0.16, 'ebonite': 0.16}
CAISSE, INTERIEUR, ROUE_AV, ROUE_AR, VOLANT, MAILLON, GALET, BARBOTIN, POULIE = 0, 17, 20, 21, 22, 23, 24, 25, 26
PIECES = dict(caisse=0, pc_av=1, pc_ar=2, capot=3, coffre=4, porte_avg=5, porte_avd=6, porte_arg=7, porte_ard=8, v_pb=9, v_lun=10, v_g=11, v_d=12, ph_g=13, ph_d=14, fe_g=15, fe_d=16, interieur=17, roue_av=20, roue_ar=21, volant=22, maillon=23, galet=24, barbotin=25, poulie=26,
              tourelle=30, canon=34, rotor=40, anticouple=41, helice0=42, helice1=43, helice2=44, helice3=45, a_vit=50, a_tr=51, a_ess=52, a_temp=53, fourche=56, gyro=58, secours=60, logo=61, logo_v=62, t_res=63, radio_ecran=64, radio_aig=65, radio_vol=66, radio_1=67, radio_2=68, radio_3=69, radio_4=70, radio_5=71, v_avg=72, v_avd=73, v_arg=74, v_ard=75, a_alt=76, a_var=77, a_cap=78, a_hor=79, voy_huile=80, voy_batterie=81, voy_eau=82, voy_frein=83, voy_route=84, voy_clignotant=85, voy_feux=86, voy_prechauffage=87, voy_air=88, pli_avd=89, pli_ard=90, v_pavd=91, v_pard=92, b_cle=93, b_feux=94, b_route=95, b_cligno=96, b_essuie=97, b_lave=98, b_starter=99, b_allume=100, b_detresse=101, b_lunette=102, b_brouillard=103, b_ventilateur=104, b_vitesse=105, b_frein=106, b_glace_avg=107, b_glace_avd=108, b_glace_arg=109, b_glace_ard=110, b_tire_avg=111, b_tire_avd=112, b_tire_arg=113, b_tire_ard=114, b_poig_avg=115, b_poig_avd=116, b_poig_arg=117, b_poig_ard=118, jambe_av=119, jambe_g=120, jambe_d=121)                 # logo : pièce à part, que le jeu montre ou cach


def V(*a):
    return np.array(a, float)


def rect2(x0, x1, y0, y1, r=0.0):
    """Contour rectangulaire, coins ronds de rayon r, pour percer()."""
    r = min(r, (x1 - x0) / 2 - 1e-5, (y1 - y0) / 2 - 1e-5)
    if r <= 0:
        return [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]
    return [(cx + r * math.cos(math.radians(a0 + k)), cy + r * math.sin(math.radians(a0 + k))) for cx, cy, a0 in ((x1 - r, y0 + r, -90), (x1 - r, y1 - r, 0), (x0 + r, y1 - r, 90), (x0 + r, y0 + r, 180)) for k in (0, 30, 60, 90)]


def rond2(r, n=24):
    return [(r * math.cos(2 * math.pi * k / n), r * math.sin(2 * math.pi * k / n)) for k in range(n)]


def interp(P, x):
    P = np.asarray(P, float)
    return np.interp(x, P[:, 0], P[:, 1])


@functools.lru_cache(4096)
def _pentes(P):
    X, Y = [float(p[0]) for p in P], [float(p[1]) for p in P]
    h = [b - a for a, b in zip(X, X[1:])]
    d = [(b - a) / max(k, 1e-9) for a, b, k in zip(Y, Y[1:], h)]
    return X, Y, h, [d[0]] + [2 * a * b / (a + b) if a * b > 0 else 0. for a, b in zip(d, d[1:])] + [d[-1]]


def douce(P, x):
    """Interpolation d'Hermite monotone : courbe lisse par les points relevés sur le plan."""
    if isinstance(x, (int, float)) and len(P) > 2:                    # une seule valeur : même formule, pentes gardées en mémoire
        X, Y, h, m = _pentes(tuple((p[0], p[1]) for p in P))
        i = min(max(bisect.bisect_right(X, x) - 1, 0), len(h) - 1)
        t = min(max((x - X[i]) / max(h[i], 1e-9), 0.), 1.)
        return np.float64((2 * t ** 3 - 3 * t ** 2 + 1) * Y[i] + (t ** 3 - 2 * t ** 2 + t) * h[i] * m[i] + (-2 * t ** 3 + 3 * t ** 2) * Y[i + 1] + (t ** 3 - t ** 2) * h[i] * m[i + 1])
    P = np.asarray(P, float)
    x = np.asarray(x, float)
    X, Y = P[:, 0], P[:, 1]
    if len(X) < 3:
        return np.interp(x, X, Y)
    h, d = np.diff(X), np.diff(Y) / np.maximum(np.diff(X), 1e-9)
    m = np.concatenate([[d[0]], np.where(d[:-1] * d[1:] > 0, 2 * d[:-1] * d[1:] / np.where(d[:-1] + d[1:] == 0, 1, d[:-1] + d[1:]), 0), [d[-1]]])
    i = np.clip(np.searchsorted(X, x, side='right') - 1, 0, len(h) - 1)
    t = np.clip((x - X[i]) / np.maximum(h[i], 1e-9), 0, 1)
    return (2 * t ** 3 - 3 * t ** 2 + 1) * Y[i] + (t ** 3 - 2 * t ** 2 + t) * h[i] * m[i] + (-2 * t ** 3 + 3 * t ** 2) * Y[i + 1] + (t ** 3 - t ** 2) * h[i] * m[i + 1]


def cotes(r, n, fleche=0.0022):
    """Nombre de côtés d'un rond de rayon r pour que la corde s'écarte de moins de 2 mm de l'arc."""
    return max(n, min(48, 2 * math.ceil(math.pi / (2 * math.acos(max(0.2, 1 - fleche / max(r, 1e-4)))))))


def affiner(G, ferme=(False, False), tol=0.0005, coin=33.0, maxi=5):
    """Grille plus serrée là où la forme tourne : courbes d'Hermite par les points relevés, la corde à moins de `tol` de l'arc ; au-delà de `coin` degrés, c'est une arête voulue et elle reste vive. Rend la grille et, par rang, l'intervalle d'origine et l'abscisse."""
    G = np.asarray(G, float)
    R = []
    for ax in (0, 1):
        A = np.moveaxis(G, ax, 0)
        n = len(A)
        k = n if ferme[ax] else n - 1
        if n < 3:
            R.append((np.arange(k), np.arange(n, dtype=float)))
            continue
        D = np.roll(A, -1, 0) - A                                     # D[i] : du point i au suivant
        h = np.linalg.norm(D, axis=-1, keepdims=True)
        S = D / np.maximum(h, 1e-9)
        Dp, hp, Sp = np.roll(D, 1, 0), np.roll(h, 1, 0), np.roll(S, 1, 0)
        lisse = (S * Sp).sum(-1, keepdims=True) > math.cos(math.radians(coin))
        if not ferme[ax]:
            lisse[0] = lisse[-1] = False
        lisse &= (h > 1e-7) & (hp > 1e-7)
        M = (Sp * hp + S * h) / np.maximum(hp + h, 1e-9)              # la tôle longue commande : un plat reste plat à côté d'un arrondi
        M /= np.maximum(np.linalg.norm(M, axis=-1, keepdims=True), 1e-9)
        m0, m1 = np.where(lisse, M, S), np.roll(np.where(lisse, M, Sp), -1, 0)
        fl = (np.linalg.norm(m0 - S, axis=-1) + np.linalg.norm(m1 - S, axis=-1)) * h[..., 0] / 8
        c = np.clip(np.ceil(np.sqrt(fl.reshape(n, -1).max(1) / tol)), 1, maxi).astype(int)[:k]
        B, I, X = [], [], []
        for i in range(k):
            for q in range(c[i]):
                t = q / c[i]
                p = A[i] if q == 0 else (2 * t ** 3 - 3 * t ** 2 + 1) * A[i] + (t ** 3 - 2 * t ** 2 + t) * h[i] * m0[i] + (3 * t ** 2 - 2 * t ** 3) * A[(i + 1) % n] + (t ** 3 - t ** 2) * h[i] * m1[i]
                B.append(p)
                I.append(i)
                X.append(i + t)
        if not ferme[ax]:
            B.append(A[-1])
            X.append(n - 1.0)
        G = np.moveaxis(np.array(B), 0, ax)
        R.append((np.array(I), np.array(X)))
    return G, R[0], R[1]


class Engin:
    def __init__(self, ident):
        self.id = ident
        self.L = {}                                                  # pièce → [sommets, faces, matières, niveaux, uv]
        self.pivots, self.axes = {}, {}
        self.piece, self.mat, self.niv = 'caisse', 'peinture', 2     # niv : dernier niveau de détail où la forme subsiste (0 de près seulement)
        self.chenille = []                                           # tracé fermé (z, y) du train
        self.couleurs = [0xD8D4C8]

    def p(self, piece, mat=None, niv=None):
        self.piece = piece
        return self.m(mat, niv)

    def m(self, mat=None, niv=None):
        if mat:
            self.mat = mat
        if niv is not None:
            self.niv = niv
        return self

    def pivot(self, piece, p, axe=(1, 0, 0)):
        self.pivots[piece], self.axes[piece] = tuple(p), tuple(axe)

    def poser(self, S, F, ref=None, uv=None, plein=False, sym=False, mat=None):
        """Ajoute des faces ; ref : point que les normales fuient (nappes) ; plein : solide fermé, orienté par son volume ; sym : ajoute l'image dans le miroir gauche-droite."""
        S = np.asarray(S, float).reshape(-1, 3)
        F = [tuple(f) for f in F]
        if not len(F):
            return
        if ref is not None or plein:
            c = np.asarray(ref, float) if ref is not None else S.mean(0)
            q = 0.0
            for f in F:
                a = S[list(f)]
                n = np.cross(a[1] - a[0], a[2] - a[0]) + (np.cross(a[2] - a[0], a[3] - a[0]) if len(f) > 3 else 0)
                q += float(np.dot(n, a.mean(0) - c))
            if q < 0:
                F = [f[::-1] for f in F]
                uv = [u[::-1] for u in uv] if uv else uv
        P = self.L.setdefault(self.piece, [[], [], [], [], [], 0])
        for miroir in ((False, True) if sym else (False,)):
            d = P[5]
            T = S * (-1, 1, 1) if miroir else S
            P[0].append(T)
            P[5] += len(T)
            for k, f in enumerate(F):
                g = f[::-1] if miroir else f
                P[1].append(tuple(d + i for i in g))
                P[2].append(M[mat[k] if mat else self.mat])
                P[3].append(self.niv)
                P[4].append((uv[k][::-1] if miroir else uv[k]) if uv else None)

    # --- nappes ---
    def nappe(self, G, ref=None, ferme=(False, False), garder=None, mat=None, sym=False, retour=0.0, jeu=0.0, uv=None, fin=True):
        """Grille de points (n, m, 3), affinée là où elle tourne (fin). retour : bord rabattu vers ref (tôle pliée) ; jeu : le panneau rentre de `jeu` sur son pourtour (joint de portière)."""
        G = np.array(G, float)
        n0, m0 = G.shape[:2]
        G, (Ii, Xi), (Ij, Xj) = affiner(G, ferme) if fin else (G, (np.arange(n0), np.arange(n0 + 1.0)), (np.arange(m0), np.arange(m0 + 1.0)))
        Xi, Xj = np.r_[Xi, n0] / max(1, n0 - 1), np.r_[Xj, m0] / max(1, m0 - 1)
        n, m = G.shape[:2]
        if jeu:
            for ax, i, k in ((0, 0, 1), (0, n - 1, n - 2), (1, 0, 1), (1, m - 1, m - 2)):
                A = np.moveaxis(G, ax, 0)
                d = A[k] - A[i]
                l = np.linalg.norm(d, axis=-1, keepdims=True)
                A[i] += d / np.maximum(l, 1e-6) * np.minimum(jeu, l * 0.4)
        F, mt, u = [], [], []
        for i in range(n if ferme[0] else n - 1):
            for j in range(m if ferme[1] else m - 1):
                if garder is not None and not garder(int(Ii[i]), int(Ij[j])):
                    continue
                a, b = (i + 1) % n, (j + 1) % m
                F.append((i * m + j, a * m + j, a * m + b, i * m + b))
                mt.append(mat(int(Ii[i]), int(Ij[j])) if callable(mat) else (mat or self.mat))
                if uv:
                    u.append([(Xi[i], Xj[j]), (Xi[i + 1], Xj[j]), (Xi[i + 1], Xj[j + 1]), (Xi[i], Xj[j + 1])])
        self.poser(G.reshape(-1, 3), F, ref=ref, sym=sym, mat=mt, uv=u or None)
        if retour:
            B = np.concatenate([G[:, 0], G[-1, 1:], G[-2::-1, -1], G[0, -2:0:-1]])
            du = np.gradient(G, axis=0) if n > 1 else 0
            N = np.cross(du, np.gradient(G, axis=1))
            NB = np.concatenate([N[:, 0], N[-1, 1:], N[-2::-1, -1], N[0, -2:0:-1]])
            NB /= np.maximum(np.linalg.norm(NB, axis=1, keepdims=True), 1e-9)
            if ref is not None and ((B - np.asarray(ref)) * NB).sum() < 0:
                NB = -NB
            k = len(B)
            c = B.mean(0)
            self.poser(np.concatenate([B, B - NB * retour]), [(i, (i + 1) % k, k + (i + 1) % k, k + i) for i in range(k)], ref=c, sym=sym)
        return G

    def percer(self, contours, o, u, v, prof=.022, ep=(-.07, .05), pieces=None, fond=True, recul=.09, mat=None, sym=False):
        """Découpe de vraies ouvertures dans la tôle déjà posée. contours : polygones convexes [(a, b)…] dans le plan (o, u, v) ; la tranche est repliée vers l'intérieur sur `prof` ; fond : radiateur ou compartiment sombre, `recul` derrière."""
        self.hauteurs = (0.0, 0.0)
        for sg in ((1, -1) if sym else (1,)):
            m = np.array((sg, 1, 1.0))
            O, U_, W = np.asarray(o, float) * m, np.asarray(u, float), np.asarray(v, float)
            U_ = U_ / np.linalg.norm(U_)
            W = W - U_ * (W @ U_)                                     # repère droit même si v n'est donné qu'à peu près
            W /= np.linalg.norm(W)
            N = np.cross(U_, W)
            if sg < 0:
                U_, W, N = U_ * m, W * m, N * m
            C = []
            for c in contours:
                c = np.asarray(c, float)
                a = (c[:, 0] * np.roll(c[:, 1], -1) - np.roll(c[:, 0], -1) * c[:, 1]).sum()
                C.append(c if a > 0 else c[::-1])
            b0, b1 = np.min([c.min(0) for c in C], 0), np.max([c.max(0) for c in C], 0)
            tri, couleur = [], None
            for nom in (pieces or [k for k in ('caisse', 'capot', 'coffre', 'tourelle', 'porte_avg', 'porte_avd', 'porte_arg', 'porte_ard') if k in self.L]):
                if nom not in self.L:
                    continue
                L = self.L[nom]
                S = np.concatenate(L[0]) - O
                P = np.stack([S @ U_, S @ W, S @ N], 1)
                F_, M_, N_, T_, neuf, base = [], [], [], [], [], L[5]
                for f, mt, nv, uv in zip(L[1], L[2], L[3], L[4]):
                    q = P[list(f)]
                    lo, hi = q.min(0), q.max(0)
                    if hi[0] <= b0[0] or lo[0] >= b1[0] or hi[1] <= b0[1] or lo[1] >= b1[1] or hi[2] < ep[0] or lo[2] > ep[1] or len(f) < 3:
                        F_.append(f); M_.append(mt); N_.append(nv); T_.append(uv)
                        continue
                    n = np.cross(q[1] - q[0], q[2] - q[0]) + (np.cross(q[2] - q[0], q[3] - q[0]) if len(q) > 3 else 0)
                    if abs(n[2]) < .2 * (np.linalg.norm(n) + 1e-15):
                        F_.append(f); M_.append(mt); N_.append(nv); T_.append(uv)
                        continue
                    H = np.concatenate([q, np.array(uv, float)], 1) if uv else q
                    tri.append((q, mt, nom))
                    restes, coupe = [H], False
                    for c in C:
                        suite = []
                        for h in restes:
                            dedans, dehors = h, []
                            for i in range(len(c)):
                                p0, e = c[i], c[(i + 1) % len(c)] - c[i]
                                s = e[0] * (dedans[:, 1] - p0[1]) - e[1] * (dedans[:, 0] - p0[0])   # > 0 : du côté du trou
                                if (s <= 1e-9).all():
                                    dehors.append(dedans)
                                    dedans = dedans[:0]
                                    break
                                if (s >= -1e-9).all():
                                    continue
                                A, B = [], []
                                for k in range(len(dedans)):
                                    x, y = dedans[k], dedans[(k + 1) % len(dedans)]
                                    sx, sy = s[k], s[(k + 1) % len(dedans)]
                                    (A if sx >= 0 else B).append(x)
                                    if (sx > 0 > sy) or (sx < 0 < sy):
                                        w = x + (y - x) * sx / (sx - sy)
                                        A.append(w); B.append(w)
                                if len(B) > 2:
                                    dehors.append(np.array(B))
                                dedans = np.array(A)
                                if len(dedans) < 3:
                                    dedans = h[:0]
                                    break
                            if len(dedans):
                                coupe = True
                                suite += dehors
                            else:
                                suite.append(h)
                        restes = suite
                    if not coupe:
                        F_.append(f); M_.append(mt); N_.append(nv); T_.append(uv)
                        continue
                    for h in restes:
                        d = np.linalg.norm(np.roll(h[:, :3], -1, 0) - h[:, :3], axis=1)
                        h = h[d > 1e-6]
                        if len(h) < 3:
                            continue
                        F_.append(tuple(range(base, base + len(h)))); M_.append(mt); N_.append(nv)
                        T_.append([tuple(t) for t in h[:, 3:]] if uv else None)
                        neuf.append(O + h[:, :1] * U_ + h[:, 1:2] * W + h[:, 2:3] * N)
                        base += len(h)
                L[1], L[2], L[3], L[4] = F_, M_, N_, T_
                if neuf:
                    L[0].append(np.concatenate(neuf))
                    L[5] = base
            if not tri:
                continue
            def haut(a, b):                                           # tôle la plus avancée sous ce point
                r = None
                for q, mt, nom in tri:
                    for i in range(1, len(q) - 1):
                        A, B, D = q[0], q[i], q[i + 1]
                        k = (B[0] - A[0]) * (D[1] - A[1]) - (D[0] - A[0]) * (B[1] - A[1])
                        if abs(k) < 1e-14:
                            continue
                        s = ((a - A[0]) * (D[1] - A[1]) - (D[0] - A[0]) * (b - A[1])) / k
                        t = ((B[0] - A[0]) * (b - A[1]) - (a - A[0]) * (B[1] - A[1])) / k
                        if s >= -1e-4 and t >= -1e-4 and s + t <= 1.0002:
                            z = A[2] + s * (B[2] - A[2]) + t * (D[2] - A[2])
                            if r is None or z > r[0]:
                                r = (z, mt, nom)
                return r
            garde, zs = (self.piece, self.mat, self.niv), []
            for c in C:
                Q = [c[i] + (c[(i + 1) % len(c)] - c[i]) * t for i in range(len(c)) for t in np.arange(max(1, math.ceil(np.linalg.norm(c[(i + 1) % len(c)] - c[i]) / .05))) / max(1, math.ceil(np.linalg.norm(c[(i + 1) % len(c)] - c[i]) / .05))]
                h = [haut(*p) for p in Q]
                ok = [k[0] for k in h if k]
                if not ok:
                    continue
                zs.append(min(ok))
                self.hauteurs = (min(ok), max(ok))                    # relief de la tôle au bord du dernier trou
                h0 = max((k for k in h if k), key=lambda k: k[0])
                g = lambda p, z: O + p[0] * U_ + p[1] * W + z * N
                n = len(Q)
                Z = [k[0] if k else float(np.median(ok)) for k in h]
                ray = .004
                A = [g(p, z) for p, z in zip(Q, Z)]
                cg = np.mean(Q, 0)
                R = [p + (cg - p) * min(.35, ray / max(np.linalg.norm(cg - p), 1e-6)) for p in Q]
                B = [g(p, z - ray) for p, z in zip(R, Z)]             # lèvre emboutie : la tôle roule vers l'intérieur
                D = [g(p, z - prof) for p, z in zip(R, Z)]
                f = [(i, (i + 1) % n, n + (i + 1) % n, n + i) for i in range(n)] + [(n + i, n + (i + 1) % n, 2 * n + (i + 1) % n, 2 * n + i) for i in range(n)]
                if sg < 0:
                    f = [k[::-1] for k in f]
                self.p(h0[2], mat or MATIERES[h0[1]], 1).poser(np.array(A + B + D), f)
            if fond and zs:
                z = min(zs) - recul
                P = [O + a * U_ + b * W + z * N for a, b in ((b0[0] - .05, b0[1] - .04), (b1[0] + .05, b0[1] - .04), (b1[0] + .05, b1[1] + .04), (b0[0] - .05, b1[1] + .04))]
                self.p('caisse', 'plastique', 1).poser(P, [(0, 1, 2, 3) if sg > 0 else (3, 2, 1, 0)])
            self.piece, self.mat, self.niv = garde
        return self

    def doublure(self, G, ep, ref, mat, sym=False, garder=None):
        """Face intérieure d'une nappe, décalée de `ep`."""
        G = np.asarray(G, float)
        N = np.cross(np.gradient(G, axis=0), np.gradient(G, axis=1))
        N /= np.maximum(np.linalg.norm(N, axis=-1, keepdims=True), 1e-9)
        if ((G - np.asarray(ref)) * N).sum() < 0:
            N = -N
        a = self.mat
        self.mat = mat
        H = G - N * ep
        c = H.reshape(-1, 3).mean(0) + N.reshape(-1, 3).mean(0) * 5    # ces faces regardent vers l'intérieur
        self.nappe(H, ref=c, sym=sym, garder=garder, fin=False)
        self.mat = a

    # --- solides ---
    def ballot(self, c, d, graine=0, n=20, dur=0.5, tourne=None, sym=False):
        """Ballot, sac, valise souple : pavé aux coins ronds, affaissé, plissé ; dur : 0,5 sac, 0,2 valise."""
        g = np.random.default_rng(graine)
        ph = g.random(6) * 6.28
        T, F = np.linspace(-math.pi / 2, math.pi / 2, 11), np.linspace(0, 2 * math.pi, n, endpoint=False)
        k = lambda v: np.sign(v) * np.abs(v) ** dur
        h = np.asarray(d, float) / 2
        G = np.array([[(k(math.cos(t)) * k(math.cos(f)), k(math.sin(t)), k(math.cos(t)) * k(math.sin(f))) for f in F] for t in T])
        w = 0.05 * (np.sin(3 * F + ph[0])[None] * np.cos(2 * T + ph[1])[:, None] + 0.6 * np.sin(5 * F + ph[2])[None] * np.cos(3 * T + ph[3])[:, None]) * (dur / 0.5) * np.cos(T)[:, None]
        G = G * (1 + w[..., None]) * h
        G[..., 1] -= 0.10 * h[1] * (dur / 0.5) * (G[..., 0] ** 2 / h[0] ** 2 + G[..., 2] ** 2 / h[2] ** 2) * (G[..., 1] > 0)
        if tourne is not None:
            G = G @ np.asarray(tourne).T
        self.nappe(G + np.asarray(c, float), ferme=(False, True), ref=c, sym=sym, fin=False)

    def boite(self, c, d, b=0.0, sym=False, tourne=None, mat=None):
        """Pavé centré en c, dimensions d, arêtes abattues de b ; tourne : matrice 3 × 3."""
        c, h = np.asarray(c, float), np.asarray(d, float) / 2
        b = min(b or min(0.005, min(h) * 0.24 if min(h) > 0.006 else 0), min(h) * 0.9)          # aucune arête n'est un rasoir : c'est elle qui accroche la lumière et l'usure
        S, idx = [], {}
        for s in np.ndindex(2, 2, 2):
            sg = np.array(s) * 2 - 1
            for ax in range(3) if b else (0,):
                p = h * sg - (b * sg * (np.arange(3) != ax) if b else 0)
                idx[(*s, ax)] = len(S)
                S.append(p)
        S = np.array(S)
        if tourne is not None:
            S = S @ np.asarray(tourne).T
        F = []
        for ax in range(3):
            u, w = (ax + 1) % 3, (ax + 2) % 3
            for s in (0, 1):
                q = []
                for a, e in ((0, 0), (1, 0), (1, 1), (0, 1)):
                    k = [0, 0, 0]
                    k[ax], k[u], k[w] = s, a, e
                    q.append(idx[(*k, ax if b else 0)])
                F.append(q if s else q[::-1])
            if b:
                for a, e in np.ndindex(2, 2):                         # chanfreins le long de l'axe ax
                    k0, k1 = [0, 0, 0], [0, 0, 0]
                    k0[u] = k1[u] = a
                    k0[w] = k1[w] = e
                    k1[ax] = 1
                    q = [idx[(*k0, u)], idx[(*k1, u)], idx[(*k1, w)], idx[(*k0, w)]]
                    F.append(q if a != e else q[::-1])
        if b:
            for s in np.ndindex(2, 2, 2):
                q = [idx[(*s, 0)], idx[(*s, 1)], idx[(*s, 2)]]
                F.append(q if sum(s) % 2 else q[::-1])
        self.poser(S + c, F, sym=sym, mat=[mat or self.mat] * len(F))

    def tour(self, a, b, profil, n=16, sym=False, uvs=False, phase=0.0, demi=None, mats=None):
        """Révolution autour de l'axe a → b ; profil : [(distance le long de l'axe, rayon)] ; demi : (angle0, angle1) pour un secteur."""
        a, b = np.asarray(a, float), np.asarray(b, float)
        n = n if demi or phase or n < 7 else cotes(max(r for _, r in profil), n)
        w = (b - a) / max(1e-9, np.linalg.norm(b - a))
        u = np.cross(w, (0, 1, 0) if abs(w[1]) < 0.9 else (1, 0, 0))
        u /= np.linalg.norm(u)
        v = np.cross(w, u)
        t0, t1 = demi or (0, 2 * math.pi)
        T = phase + t0 + (t1 - t0) * np.arange(n + (1 if demi else 0)) / n
        C = np.cos(T)[:, None] * u + np.sin(T)[:, None] * v
        G = np.stack([a + w * z + C * r for z, r in profil], 1)
        k, m = G.shape[:2]
        S, F, mt = G.reshape(-1, 3), [], []
        for i in range(n):
            for j in range(m - 1):
                e = (i + 1) % k
                r0, r1 = profil[j][1], profil[j + 1][1]
                f = (i * m + j, e * m + j, e * m + j + 1, i * m + j + 1)
                if r0 < 1e-6:
                    f = (i * m + j, e * m + j + 1, i * m + j + 1)
                elif r1 < 1e-6:
                    f = (i * m + j, e * m + j, i * m + j + 1)
                F.append(f)
                mt.append(mats[j] if mats else self.mat)
        self.poser(S, F, sym=sym, mat=mt)

    def cyl(self, a, b, r, r2=None, n=12, sym=False, bouts=True):
        l = float(np.linalg.norm(np.asarray(b, float) - np.asarray(a, float)))
        r2 = r if r2 is None else r2
        self.tour(a, b, ([(0, 0)] if bouts else []) + [(0, r), (l, r2)] + ([(l, 0)] if bouts else []), n, sym=sym)

    def tube(self, P, r, n=6, sym=False, ferme=False, bouts=True):
        """Tube de rayon r (ou liste) le long d'un tracé."""
        n = max(10 if n > 6 else 0, cotes(float(np.max(r)), n)) if n > 4 else n      # sous dix côtés, la normale lissée casse et le tube paraît facetté
        P = np.asarray(P, float)
        k = len(P)
        T = np.array([P[(i + 1) % k] - P[i - 1] for i in range(k)]) if ferme else np.gradient(P, axis=0)
        T /= np.maximum(np.linalg.norm(T, axis=1, keepdims=True), 1e-9)
        u = np.cross(T[0], (0, 1, 0) if abs(T[0][1]) < 0.9 else (1, 0, 0))
        R = np.broadcast_to(np.asarray(r, float), (k,))
        G = []
        for i in range(k):
            u = u - T[i] * np.dot(u, T[i])
            u /= max(1e-9, np.linalg.norm(u))
            v = np.cross(T[i], u)
            a = 2 * math.pi * np.arange(n) / n
            G.append(P[i] + R[i] * (np.cos(a)[:, None] * u + np.sin(a)[:, None] * v))
        S = np.concatenate(G)
        F = [(i * n + j, i * n + (j + 1) % n, ((i + 1) % k) * n + (j + 1) % n, ((i + 1) % k) * n + j) for i in range(k if ferme else k - 1) for j in range(n)]
        if bouts and not ferme:
            F += [tuple(range(n))[::-1], tuple((k - 1) * n + j for j in range(n))]
        self.poser(S, F, sym=sym)

    def plaque(self, C, ep, axe=0, pos=0.0, b=0.0, sym=False):
        """Contour plan fermé et convexe ou presque, épaissi : axe 0 → contour (z, y) à x = pos ; 1 → (x, z) à y ; 2 → (x, y) à z."""
        C = np.asarray(C, float)
        n = len(C)
        q = {0: lambda c, e: np.stack([np.full(n, pos + e), c[:, 1], c[:, 0]], 1), 1: lambda c, e: np.stack([c[:, 0], np.full(n, pos + e), c[:, 1]], 1), 2: lambda c, e: np.stack([c[:, 0], c[:, 1], np.full(n, pos + e)], 1)}[axe]
        g = C.mean(0)
        r = lambda k: g + (C - g) * (1 - k / np.maximum(1e-6, np.linalg.norm(C - g, axis=1, keepdims=True))) if k else C
        A = [q(r(b), -ep / 2), q(C, -ep / 2 + b), q(C, ep / 2 - b), q(r(b), ep / 2)] if b else [q(C, -ep / 2), q(C, ep / 2)]
        k = len(A)
        F = [(i * n + j, i * n + (j + 1) % n, (i + 1) * n + (j + 1) % n, (i + 1) * n + j) for i in range(k - 1) for j in range(n)]
        F += [tuple(range(n))[::-1], tuple((k - 1) * n + j for j in range(n))]
        self.poser(np.concatenate(A), F, plein=True, sym=sym)

    def coque(self, St, sym=True, bouts=(True, True)):
        """Caisse blindée : sections [(z, [(x, y), …])], du bas du flanc vers le toit, demi-section gauche ; tôles planes, arêtes vives."""
        G = np.array([[(x, y, z) for x, y in s] for z, s in St], float)
        n, m = G.shape[:2]
        D = np.concatenate([G, G[:, ::-1] * (-1, 1, 1)], 1)
        F = [(i * 2 * m + j, (i + 1) * 2 * m + j, (i + 1) * 2 * m + (j + 1) % (2 * m), i * 2 * m + (j + 1) % (2 * m)) for i in range(n - 1) for j in range(2 * m)]
        for i, g in ((0, bouts[0]), (n - 1, bouts[1])):
            if g:
                for j in range(m - 1):
                    F.append((i * 2 * m + j, i * 2 * m + j + 1, i * 2 * m + 2 * m - 2 - j, i * 2 * m + 2 * m - 1 - j) if not i else (i * 2 * m + 2 * m - 1 - j, i * 2 * m + 2 * m - 2 - j, i * 2 * m + j + 1, i * 2 * m + j))
        self.poser(D.reshape(-1, 3), F, plein=True)

    def rect(self, c, u, v, mat=None, uv=True):
        """Rectangle centré en c, demi-côtés vectoriels u et v ; uv 0 à 1."""
        c, u, v = (np.asarray(x, float) for x in (c, u, v))
        self.poser([c - u - v, c + u - v, c + u + v, c - u + v], [(0, 1, 2, 3)], uv=[[(0, 0), (1, 0), (1, 1), (0, 1)]] if uv else None, mat=[mat or self.mat])


def triangles(E, niveau):
    """Pièce par pièce : sommets soudés, triangles, matière et uv par coin."""
    R = {}
    for nom, (S, F, mt, nv, uv, _) in E.L.items():
        S = np.concatenate(S)
        T, m, U = [], [], []
        for f, k, v, u in zip(F, mt, nv, uv):
            if v < niveau:
                continue
            for i in range(1, len(f) - 1):
                T.append((f[0], f[i], f[i + 1]))
                m.append(k)
                U.append((u[0], u[i], u[i + 1]) if u else ((np.nan,) * 2,) * 3)
        if T:
            T = np.array(T)
            _, a, inv = np.unique(np.round(S * 5000).astype(np.int64), axis=0, return_index=True, return_inverse=True)
            T = inv.reshape(-1)[T]
            S2 = S[a]
            aire = np.linalg.norm(np.cross(S2[T[:, 1]] - S2[T[:, 0]], S2[T[:, 2]] - S2[T[:, 0]]), axis=1)
            ok = aire > 1e-8
            if ok.any():
                R[nom] = (S2, T[ok], np.array(m)[ok], np.array(U, float)[ok])
    return R


EXPLICITES = ('cadran', 'cadran2', 'cadran3', 'symboles', 'plaque', 'pneu', 'phare', 'marquage')           # couches dont l'image est posée à la main, pas répétée au mètre


def habiller(E, pieces=None):
    """Images posées à la main : bande de roulement et flanc enroulés sur chaque pneu, optique centrée sur chaque phare, aplat pour le marquage sans lettres."""
    p_, f_, q_ = M['pneu'], M['phare'], M['marquage']
    for nom, L in E.L.items():
        if pieces and nom not in pieces:
            continue
        if not any(k in (p_, f_, q_) for k in L[2]):
            continue
        S = np.concatenate(L[0])
        bornes = np.cumsum([len(x) for x in L[0]])
        lots = {}
        for i, (f, k) in enumerate(zip(L[1], L[2])):
            if k in (p_, f_, q_) and L[4][i] is None:
                if k == q_:
                    L[4][i] = [(.95, .95)] * len(f)
                else:
                    lots.setdefault((int(np.searchsorted(bornes, f[0], side='right')), k), []).append(i)
        for (b, k), I in lots.items():
            J = np.unique([v for i in I for v in L[1][i]])
            P = S[J]
            a, e = P.min(0), np.ptp(P, axis=0)
            ax = int(e.argmin())
            u, v = [(2, 1), (0, 2), (0, 1)][ax]
            if k == f_:
                for i in I:
                    L[4][i] = [((S[q][u] - a[u]) / max(e[u], 1e-6), (S[q][v] - a[v]) / max(e[v], 1e-6)) for q in L[1][i]]
                continue
            c, R, l = a + e / 2, max(e) / 2, e[ax] / 2
            if len(J) < 100 or abs(e[u] - e[v]) > .1 * R:             # crampon : gomme unie de la bande centrale
                for i in I:
                    L[4][i] = [(S[q][u] * 1.3, .485 + .03 * ((S[q][v] - a[v]) / max(e[v], 1e-6))) for q in L[1][i]]
                continue
            Q = P - c
            r = np.hypot(Q[:, u], Q[:, v])
            r0 = r.min()
            bande = R - (R - r0) * .14
            K = max(2, round(4 * R / .36))
            for i in I:
                q = S[list(L[1][i])] - c
                t = np.arctan2(q[:, u], q[:, v])
                t = t[0] + (t - t[0] + np.pi) % (2 * np.pi) - np.pi
                rr = np.hypot(q[:, u], q[:, v])
                if rr.mean() > bande:
                    w = .5 + .2 * np.clip(q[:, ax] / l, -1, 1)
                else:
                    h = np.clip((bande - rr) / (bande - r0), 0, 1)
                    w = .7 + .3 * h if q[:, ax].mean() > 0 else .3 - .3 * h
                L[4][i] = [(-x * K / (2 * np.pi), y) for x, y in zip(t, w)]


def sommets(S, T, m, U, lisse=38.0):
    """Coins → sommets : position, normale lissée sous l'angle, uv, arête saillante, matière ; doublons fondus."""
    P = S[T]
    N = np.cross(P[:, 1] - P[:, 0], P[:, 2] - P[:, 0])
    aire = np.linalg.norm(N, axis=1)
    n = N / np.maximum(aire, 1e-12)[:, None]
    coin = T.reshape(-1)
    face = np.repeat(np.arange(len(T)), 3)
    o = np.argsort(coin, kind='stable')
    c, f = coin[o], face[o]
    deb = np.r_[0, np.where(np.diff(c))[0] + 1]
    nb = np.diff(np.r_[deb, len(c)])
    g = np.repeat(np.arange(len(deb)), nb)
    rep = nb[g]
    i0 = np.repeat(np.arange(len(c)), rep)
    i1 = np.arange(len(i0)) - np.repeat(np.cumsum(rep) - rep, rep) + deb[g][i0]
    d = (n[f[i0]] * n[f[i1]]).sum(1)
    garde = d > math.cos(math.radians(lisse))
    A = np.zeros((len(c), 3))
    np.add.at(A, i0[garde], n[f[i1[garde]]] * (aire[f[i1[garde]]] ** 1.5)[:, None])
    l = np.linalg.norm(A, axis=1, keepdims=True)
    A = np.where(l > 1e-15, A / np.maximum(l, 1e-15), n[f])
    # arête : convexité maximale autour du sommet
    ce = P.mean(1)
    conv = ((ce[f[i1]] - ce[f[i0]]) * n[f[i0]]).sum(1) < -1e-6
    ang = np.where(conv, np.arccos(np.clip(d, -1, 1)), 0)
    e = np.zeros(len(deb))
    np.maximum.at(e, g[i0], ang)
    e = np.clip((e[g] - 0.5) / 0.6, 0, 1)
    NC, EC = np.zeros((len(c), 3)), np.zeros(len(c))
    NC[o], EC[o] = A, e
    PC = P.reshape(-1, 3)
    nf = np.abs(n)[face]
    ax = nf.argmax(1)
    tu = np.array([TUILE.get(x, 1.0) for x in MATIERES])[m][face]
    uv = np.where((ax == 0)[:, None], PC[:, [2, 1]], np.where((ax == 1)[:, None], PC[:, [0, 2]], PC[:, [0, 1]])) / tu[:, None]
    UU = U.reshape(-1, 2)
    uv = np.where(np.isnan(UU), uv, UU)
    X = np.concatenate([PC, NC, uv, EC[:, None], m[face][:, None].astype(float)], 1)
    _, a, inv = np.unique(np.round(X * np.array([5000] * 3 + [60] * 3 + [2000] * 2 + [30, 1])), axis=0, return_index=True, return_inverse=True)
    return X[a], inv.reshape(-1, 3)


def accorder(X, rayon=0.0075, angle=38.0):
    """Normales communes aux panneaux voisins : la lumière file du capot à l'aile et de la portière à l'aile sans casser au joint. X : pièce → sommets."""
    from mathutils.kdtree import KDTree
    L = [(n, np.where(np.isin(x[:, 9], (M['peinture'], M['peinture2'])))[0]) for n, x in X.items()]
    L = [(n, i) for n, i in L if len(i)]
    if not L:
        return
    P = np.concatenate([X[n][i, :3] for n, i in L])
    N = np.concatenate([X[n][i, 3:6] for n, i in L])
    pc = np.concatenate([np.full(len(i), k) for k, (_, i) in enumerate(L)])
    t = KDTree(len(P))
    for k, p in enumerate(P):
        t.insert(p, k)
    t.balance()
    c, R = math.cos(math.radians(angle)), N.copy()
    for k in range(len(P)):
        v = [j for _, j, _ in t.find_range(P[k], rayon)]
        if len(v) < 2 or (pc[v] == pc[k]).all():
            continue
        v = np.array(v)
        a = N[v[(N[v] * N[k]).sum(1) > c]].sum(0)
        l = np.linalg.norm(a)
        if l > 1e-6:
            R[k] = a / l
    d = 0
    for n, i in L:
        X[n][i, 3:6] = R[d:d + len(i)]
        d += len(i)

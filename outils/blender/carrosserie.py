# Carrosseries : une forme fermée tirée des lignes relevées sur les plans (abscisse d comptée depuis le pare-chocs avant, hauteur y), puis découpée en panneaux, vitres et portières.
import math

import habitacles
import numpy as np
import commandes  # noqa: E402
from tole import V, Engin, douce, interp, rect2, rond2  # noqa: F401

GALBE = [(0, 0.95), (0.15, 0.978), (0.45, 1.0), (0.75, 0.995), (0.9, 0.98), (1, 0.945)]
DROIT = [(0, 0.985), (0.1, 1.0), (0.93, 1.0), (1, 0.975)]


class Caisse:
    """s : relevé du plan. Clés : roues (d avant, d arrière, longueur), haut, bas, larg, vert, genres, toit… (voir modeles.py)."""

    def __init__(s, E, c, r):
        s.E, s.c, s.r = E, c, r
        s.L, s.l, s.h = c['dim']
        ess = c['essieux'] or [0]
        s.moy = sum(ess) / len(ess)
        s.zav = E.zav = s.moy + c['avant']
        s.zess = [s.moy - e for e in ess]
        d0, d1, Lp = r['roues']
        av = c['avant']
        s.fin = r.get('fin_d', r['roues'][2] if r.get('cabine') else s.L)                                    # d réel où s'arrête la caisse (cabines)
        s.X = [0, d0, d1, Lp] if len(ess) > 1 and not r.get('cabine') else [0, d0, Lp]
        s.Y = [0, av, av + (ess[-1] if not r.get('essieu_ar') else r['essieu_ar']), s.fin] if len(s.X) == 4 else [0, av, s.fin]
        pc = r.get('pc', 0.0 if r.get('cabine') else 0.085)            # la tôle commence derrière le pare-chocs
        s.Y[0], s.Y[-1] = pc, s.Y[-1] - (0 if r.get('fin_d') or r.get('arriere') == 'aucun' else pc)
        s.ky = r.get('ky', (s.h - r.get('sur_toit', 0)) / max(p[1] for p in r['toit'])) if r.get('toit') else r.get('ky', 1.0)
        s.w = s.l / 2 * r.get('klarg', 1.0)
        s.Ra = c['rayon'] * r.get('passage', 1.17)
        s.galbe = r.get('galbe', GALBE)
        s.rond, s.rondar = r.get('rond', 0.10), r.get('rondar', r.get('rond', 0.10))
        s.ref = V(0, s.h * 0.45, s.moy - 0.0 + s.zav - s.fin / 2 - s.moy)
        s.construire()

    # d du plan → z du véhicule ; hauteurs à l'échelle
    def z(s, d):
        return s.zav - np.interp(d, s.X, s.Y)

    def dz(s, z):
        return np.interp(s.zav - z, s.Y, s.X)

    def yl(s, P, d):
        return douce(P, d) * s.ky

    def demi(s, d):
        return s.w * douce(s.r.get('larg', [(0, 0.9), (0.35, 0.97), (0.9, 1), (3.2, 1), (4.0, 0.96), (4.5, 0.88)]), d)

    def epaule(s, d):
        return s.yl(s.r['haut'], d) - interp(s.r.get('chute', [(0, 0.03), (1, 0.03)]), d)

    def bas(s, d):
        return s.yl(s.r['bas'], d)

    def flanc(s, d, y):
        """Demi-largeur du flanc à l'abscisse d (plan), hauteur y (réelle)."""
        b, e = s.bas(d), s.epaule(d)
        return s.demi(d) * douce(s.galbe, np.clip((y - b) / np.maximum(e - b, 1e-3), 0, 1))

    def nez(s, t, arriere=False):
        return douce(s.r.get('poupe' if arriere else 'nez', [(0, 0.04), (0.3, 0.0), (0.8, 0.0), (1, 0.03)]), t)

    def roues_d(s):
        k = [s.zess[0], s.zess[-1]] if len(s.zess) > 1 and not s.r.get('cabine') else [s.zess[0]]
        if 'depart' in s.r:
            k = k[1:]                                                 # l'avant est bâti à part (avants.py)
        return [] if s.r.get('sans_passages') else k

    def construire(s):
        r, E = s.r, s.E
        T = np.array(r.get('rangs', [0, 0.1, 0.25, 0.42, 0.6, 0.76, 0.88, 0.96, 1.0]))
        T = np.sort(np.concatenate([T, (T[1:] + T[:-1]) / 2]))          # un rang sur deux est calculé : le galbe reste lisse
        Lp = r['roues'][2]
        # stations : avant, passages de roues, portières, capot, coffre, arrière
        d0 = r.get('depart', s.rond)
        cles = [d0, Lp - s.rondar]
        for zr in s.roues_d():
            for k in range(17):
                cles.append(float(s.dz(zr + s.Ra * math.cos(math.pi * k / 16))))
        for p in r.get('portes', ()):
            cles += [p[0], p[1]]
        for k in ('capot', 'coffre'):
            if k in r:
                cles += list(r[k][:2])
        for k in r.get('coupes', ()):
            cles.append(k)
        if r.get('vert') and 'cabine_d' not in r:                    # la tôle s'arrête au pied du verre
            cles += [r['vert'][0][0] + .02, r['vert'][-1][0] - .02]
        cles = [k for k in cles if d0 - 1e-6 <= k <= Lp - s.rondar + 1e-6]
        D = []
        for k in sorted(cles):
            if not D or k - D[-1] > 0.012:
                D.append(k)
        plein = [D[0]]
        for a in D[1:]:
            n = int((a - plein[-1]) / r.get('pas', 0.30) * 0.6)
            a0 = plein[-1]
            plein += [a0 + (a - a0) * (i + 1) / (n + 1) for i in range(n + 1)]
        D = s.D = np.array(plein)
        n, m = len(D), len(T)
        yb0, ye = s.bas(D), s.epaule(D)
        yb = yb0.copy()
        s.arche = np.zeros(n, int)
        for q, zr in enumerate(s.roues_d()):
            dz = s.z(D) - zr
            g = np.abs(dz) <= s.Ra * 1.0005
            arc = s.c['rayon'] * r.get('haut_roue', 1.0) + np.sqrt(np.maximum(0, s.Ra ** 2 - dz ** 2)) * r.get('aplati', 1.0)
            yb = np.where(g, np.maximum(yb, np.minimum(arc, ye - 0.035)), yb)
            s.arche[g] = q + 1
        G = np.zeros((n, m, 3))
        for j, t in enumerate(T):
            y = yb + (ye - yb) * t
            tr = np.clip((y - yb0) / np.maximum(ye - yb0, 1e-3), 0, 1)
            G[:, j, 0] = s.demi(D) * douce(s.galbe, tr)
            G[:, j, 1] = y
            fa, fr = np.clip(1 - (D - s.rond) / 0.45, 0, 1) ** 2 * ('depart' not in r), np.clip(1 - (Lp - s.rondar - D) / 0.45, 0, 1) ** 2
            G[:, j, 2] = s.z(D) - s.nez(tr) * fa + s.nez(tr, True) * fr
        if r.get('bourrelet'):
            for zr in s.roues_d():
                e = np.hypot(G[:, :, 2] - zr, G[:, :, 1] - s.c['rayon']) - s.Ra
                G[:, :, 0] += r['bourrelet'] * np.exp(-(np.clip(e, 0, 9) / 0.05) ** 2) * (np.abs(G[:, :, 2] - zr) < s.Ra * 1.5)
        s.G, s.T, s.yb, s.ye = G, T, yb, ye
        s.section(G)
        ref = s.ref
        portes = [(int(np.abs(D - p[0]).argmin()), int(np.abs(D - p[1]).argmin()), p[2], p) for p in r.get('portes', ())]
        s.portes = portes
        niche = r.get('benne')
        for cote, sg in (('g', 1), ('d', -1)):
            K = G * (sg, 1, 1)
            dans = lambda i: next((p for p in portes if p[0] <= i < p[1] and (len(p[3]) < 4 or cote in p[3][3])), None)
            E.p('caisse', 'peinture', 2).nappe(K, ref=ref, garder=lambda i, j: dans(i) is None)
            for a, b, nom, p in portes:
                if len(p) > 3 and cote not in p[3]:
                    continue
                pn = 'porte_' + nom + cote if nom else 'caisse'
                E.p(pn, 'peinture', 2)
                j0 = 2 * (r.get('seuil', 0) if len(p) < 5 else p[4])
                if j0:
                    E.p('caisse').nappe(K[a:b + 1, :j0 + 1], ref=ref)
                    E.p(pn)
                P = K[a:b + 1, j0:]
                E.nappe(P, ref=ref, jeu=0.003, retour=0.025)
                E.m('garniture', 1).doublure(P, 0.045, ref, 'garniture')
                if nom:
                    E.pivot(pn, (sg * s.demi(D[a]) * 0.97, 0.8 * s.ye[a], float(s.z(D[a]))), (0, 1, 0))
                    s.poignee(pn, sg, p, a, b)
                if r.get('interieur', True):                          # seuil et chambranle visibles porte ouverte
                    E.p('caisse', 'chassis', 0)
                    for q in (a, b):
                        A = K[q, j0:]
                        E.nappe(np.stack([A - (sg * 0.004, 0, 0), A - (sg * 0.10, 0, 0)]), ref=ref + (0, 0, 9 if q == a else -9))
            if s.r.get('interieur', True) and not r.get('nu'):
                E.p('caisse', 'garniture', 1).doublure(K, 0.05, ref, 'garniture', garder=lambda i, j: dans(i) is None and r.get('hab', (1.1, 3.6))[0] <= D[i] <= r.get('hab', (1.1, 3.6))[1] and j >= 4)
            # passages de roues : lèvre et puits
            for q in range(1, 1 + len(s.roues_d())):
                g = np.where(s.arche == q)[0]
                if len(g) < 3:
                    continue
                g = np.arange(max(0, g[0] - 0), min(n - 1, g[-1]) + 1)
                e = K[g, 0]
                fond = np.maximum(0.12, np.abs(e[:, 0]) - r.get('puits', 0.32))
                f2 = np.stack([sg * fond, e[:, 1] + 0.01, e[:, 2]], 1)
                lv = r.get('levre', 0.012)
                c = V(0, s.c['rayon'], 0)
                E.p('caisse', 'peinture', 1).nappe(np.stack([e + (sg * lv, 0.022, 0), e + (sg * lv, 0.0, 0), e - (sg * 0.02, 0, 0)]), ref=V(0, 0.6, e[:, 2].mean()))
                E.m('chassis', 1).nappe(np.stack([e - (sg * 0.02, 0, 0), f2]), ref=V(0, 3.0, e[:, 2].mean()))
                E.poser(np.concatenate([f2, f2 * (1, 0, 1) + (0, s.bas(D[g[0]]) - 0.03, 0)]), [(i, i + 1, len(g) + i + 1, len(g) + i) for i in range(len(g) - 1)], ref=V(0, 0.5, e[:, 2].mean()))
            # bas de caisse replié
            E.p('caisse', 'chassis', 1).nappe(np.stack([K[:, 0], K[:, 0] - (sg * 0.05, 0.0, 0)]), ref=ref, garder=lambda i, j: s.arche[j] == 0 or s.arche[j + 1] == 0)
            for a, b, nom, p in ():
                pass
        s.faces(ref)
        s.dessus(ref, niche)
        if r.get('vert'):
            s.pavillon(ref)
        s.dessous()

    def section(s, G):
        """Dessus (capot, coffre) et congé d'épaule : l'aile tourne vers le capot sur un vrai rayon, pas sur une arête."""
        r, D = s.r, s.D
        bg = r.get('bossage')                                          # (u où il naît, largeur du flanc, hauteur, d avant, d arrière)
        U = [1, 0.988, 0.975, 0.962, 0.945, 0.92, 0.86, 0.6, 0.3, 0] if not bg else [1, 0.988, 0.975, 0.962, 0.945, 0.92, 0.86, bg[0] + bg[1] + .02, bg[0] + bg[1], bg[0] + bg[1] / 2, bg[0], bg[0] - .02, bg[0] / 2, 0]
        U = s.U = np.array([-u for u in U] + U[-2::-1])
        xs, ye, yh = G[:, -1, 0].copy(), s.ye, s.yl(r['haut'], D)
        b = r.get('bombe_capot', 0.5)
        haut = lambda u: ye[:, None] + (yh - ye)[:, None] * (1 - np.abs(u) ** (2 / b))
        H = np.zeros((len(D), len(U), 3))
        H[:, :, 0], H[:, :, 1], H[:, :, 2] = U * xs[:, None], haut(np.broadcast_to(U, (len(D), len(U)))), G[:, -1, 2][:, None]
        re = np.minimum(r.get('conge', 0.05), np.minimum((ye - s.yb) * 0.45, xs * 0.2))[:, None]
        C = np.stack([xs, ye], 1)
        ub = 1 - re[:, 0] / xs
        B = np.stack([xs * ub, haut(ub[:, None])[:, 0]], 1)
        ta = np.clip((ye - re[:, 0] - s.yb) / (ye - s.yb), 0, 1)
        A = np.array([[np.interp(t, s.T, G[i, :, 0]), ye[i] - re[i, 0]] for i, t in enumerate(ta)])
        bz = lambda t: (1 - t)[..., None] ** 2 * A[:, None] + (2 * t * (1 - t))[..., None] * C[:, None] + t[..., None] ** 2 * B[:, None]
        q = (ye[:, None] - G[:, :, 1]) / re
        G[:, :, :2] = np.where((q < 1)[..., None], bz(0.5 * (1 - np.clip(q, 0, 1))), G[:, :, :2])
        q = (xs[:, None] - np.abs(H[:, :, 0])) / re
        p = bz(0.5 + 0.5 * np.clip(q, 0, 1))
        p[..., 0] *= np.sign(U)
        H[:, :, :2] = np.where((q < 1)[..., None], p, H[:, :, :2])
        if bg:
            pl = np.clip((bg[0] + bg[1] - np.abs(U)) / bg[1], 0, 1)
            lo = np.clip((D - bg[3]) / 0.55, 0, 1) * np.clip((bg[4] - D) / 0.25 + 1, 0, 1)
            H[:, :, 1] += (bg[2] * (lo * lo * (3 - 2 * lo)))[:, None] * (pl * pl * (3 - 2 * pl))
        s.H = H

    def poignee(s, pn, sg, p, a, b):
        yy = s.ye[b] - s.r.get('y_poignee', 0.14)
        d = s.D[b] - 0.17
        x = float(s.flanc(d, yy))
        E = s.E
        g = s.r.get('mat_poignee', 'chrome')
        b_ = commandes.debut(E)
        E.p(pn, g, 0).boite((sg * (x + 0.022), yy, float(s.z(d))), (0.012, 0.022, 0.13), 0.004)
        for k in (-0.055, 0.055):
            E.boite((sg * (x + 0.008), yy, float(s.z(d)) + k), (0.03, 0.018, 0.018), 0.003)
        commandes.fin(E, b_, 'poig_' + pn[-3:], 'r', (sg * (x + .004), yy, float(s.z(d)) + .055), (0, -sg, 0), .20)
        E.tour((sg * (x - 0.002), yy - 0.035, float(s.z(d)) - 0.03), (sg * (x + 0.006), yy - 0.035, float(s.z(d)) - 0.03), [(0, 0.009), (0.006, 0.009), (0.006, 0)], 10)

    def av(s, x, y, hors=0.0, arriere=False):
        """Point de la face avant (ou arrière) à x, y, décalé vers l'extérieur."""
        d = 0.0 if not arriere else s.r['roues'][2]
        ds = s.rond if not arriere else d - s.rondar
        b, e = float(s.bas(ds)), float(s.epaule(ds))
        t = np.clip((y - b) / max(e - b, 1e-3), 0, 1)
        xm = float(s.demi(ds)) * douce(s.galbe, t)
        u = np.clip(abs(x) / xm, 0, 1)
        R = float(abs(s.z(ds) - s.z(d)))
        k = s.r.get('plan_ar' if arriere else 'plan_av', 3.0)
        z = float(s.z(d)) - (1 if not arriere else -1) * (R * u ** k + float(s.nez(t, arriere)))
        return V(x, y, z + (hors if not arriere else -hors))

    def faces(s, ref):
        r, E = s.r, s.E
        U = np.array([-1, -0.94, -0.84, -0.66, -0.4, 0, 0.4, 0.66, 0.84, 0.94, 1])
        for ar in (False, True):
            i = -1 if ar else 0
            if ar and r.get('arriere') == 'aucun':
                continue
            B = s.G[i]
            if not ar and 'depart' in r:                              # auvent : cloison plane entre le moteur et la cabine
                H = np.array([[(u * B[j, 0], B[j, 1], B[j, 2]) for j in range(len(s.T))] for u in U])
                bas_ = B[-1, 1] - .20 if r.get('vert') and s.c['sieges'] and r.get('interieur', True) else -9       # plus bas s'ouvrent les caves à pieds : c'est le tablier de l'habitacle qui ferme
                haute = lambda a, b: min(B[b, 1], B[b + 1, 1]) > bas_ - .02
                E.p('caisse', 'peinture', 2).nappe(H, ref=ref, garder=haute)
                E.m('garniture', 1).nappe(H * (.98, 1, 1) - (0, 0, .03), ref=H.reshape(-1, 3).mean(0) + (0, 0, 5), garder=haute)
                E.p('caisse', 'peinture', 2).poser(np.concatenate([H[:, -1], s.H[0]]), [tuple(range(len(U))) + tuple(len(U) + k for k in range(len(s.U) - 1, -1, -1))], ref=ref)
                continue
            H = np.array([[s.av(u * B[j, 0], B[j, 1], 0, ar) for j in range(len(s.T))] for u in U])
            H[0], H[-1] = B * (-1, 1, 1), B
            hayon = ar and r.get('hayon')
            j0 = r.get('j_hayon', 2)
            if 'y_hayon' in r:                                        # hayon court au-dessus d'un capot moteur
                j0 = min(range(len(s.T)), key=lambda j: abs(B[j, 1] - r['y_hayon'] * s.ky))
            q_ = 2 if r.get('hayon_etroit') else 1                    # porte entre les feux
            dansh = lambda a, b: hayon and q_ <= a < len(U) - 1 - q_ and b >= j0
            if ar and r.get('benne') and not hayon:                   # pick-up : la face arrière bascule entre les deux feux, à partir du plancher
                yf = r['benne'][2] * s.ky
                j0 = min((j for j in range(len(s.T) - 1) if B[j, 1] > yf + .02), default=len(s.T) - 2)
                dansh = lambda a, b: 3 <= a < 7 and b >= j0
                E.p('coffre', 'peinture', 2).nappe(H[3:8, j0:], ref=ref, jeu=0.003, retour=0.025)
                s.ridelle_ = float(B[j0, 1]), H[3:8, -1].copy()
            E.p('caisse', 'peinture', 2).nappe(H, ref=ref, garder=lambda a, b: not dansh(a, b))
            if hayon:
                E.p('coffre', 'peinture', 2).nappe(H[q_:-q_, j0:], ref=ref, jeu=0.003, retour=0.025)
                E.m('garniture', 1).doublure(H[q_:-q_, j0:], 0.022 if hayon == 'bas' else 0.04, ref, 'garniture')
                if r.get('hayon_cote'):                           # hayon qui porte la roue de secours : charnière verticale, la roue garde sa hauteur
                    E.pivot('coffre', H[q_, (j0 + len(s.T)) // 2] + (.012, 0, 0), (0, 1, 0))
                else:
                  E.pivot('coffre', H[len(U) // 2, j0] if hayon == 'bas' else H[len(U) // 2, -1] if hayon != 'battant' else H[1, 4], (1, 0, 0) if hayon != 'battant' else (0, 1, 0))
            if r.get('interieur', True) and ar and not r.get('vert_seul'):
                E.p('caisse', 'garniture', 0).doublure(H, 0.05, ref, 'garniture', garder=lambda a, b: not dansh(a, b))

    def bombe(s):
        """Cintre du pare-brise, borné par le nez des cabines avancées : le verre ne dépasse jamais la face avant."""
        b = s.r.get('bombe_pb', .10)
        if 'depart' in s.r or b <= 0:
            return b
        return float(max(.02, min(b, s.av(0, float(s.G[0, -1, 1]))[2] - float(s.z(s.r['vert'][0][0])) - .030)))

    def dessus(s, ref, benne):
        r, E, D = s.r, s.E, s.D
        U, H, xs, yh, bk = s.U, s.H, s.G[:, -1, 0], s.yl(r['haut'], D), int(np.searchsorted(s.U, -0.87))
        # le pied du pare-brise et de la lunette est cintré : les tôles qui y aboutissent suivent sa courbe, au lieu de passer sous le verre
        if r.get('vert'):
            for av_, d_, be in ((True, r['vert'][0][0], s.bombe()), (False, r['vert'][-1][0], r.get('bombe_lun', .10))):
                if not be or av_ and 'depart' in r or not av_ and (benne or r.get('caisson') or r.get('lunette') in ('aucune', 'pleine') or r.get('hayon')):
                    continue
                zp, X = float(s.z(d_)), float(s.flanc(d_, 9.0)) * r.get('base', .97)
                sg = 1 if av_ else -1
                bout = float(H[0 if av_ else -1, len(U) // 2, 2])
                R_ = min(max(.45, 3 * be), abs(bout - zp) - .01)
                if R_ < be * 1.1:                                      # cabine avancée, nez trop court pour cintrer : la tôle est retenue au pied du verre
                    if av_:
                        c_ = zp + be * np.clip(1 - np.abs(H[:, :, 0] / X) ** 2.4, 0, 1) - .004
                        y0, m_ = s.yl(r['haut'], s.dz(H[:, :, 2])), (H[:, :, 2] < c_) & (H[:, :, 2] > zp - .12)
                        nz = np.array([s.av(u * xs[0], float(s.G[0, -1, 1]))[2] for u in U]) - .012      # la face avant, elle, est déjà cintrée
                        H = H.copy()
                        H[:, :, 2] = np.where(m_, np.maximum(H[:, :, 2], np.minimum(c_, nz)), H[:, :, 2])
                        H[:, :, 1] += s.yl(r['haut'], s.dz(H[:, :, 2])) - y0
                    continue
                g = (H[:, :, 2] - zp) * sg
                w = np.where(g < .03, np.clip((g + .30) / .30, 0, 1), np.clip(1 - (g - .03) / (R_ - .03), 0, 1))
                b = sg * be * np.clip(1 - np.abs(H[:, :, 0] / X) ** 2.4, 0, 1) * w
                b[0] = b[-1] = 0
                y0 = s.yl(r['haut'], s.dz(H[:, :, 2]))
                H = H.copy()
                H[:, :, 2] += b
                H[:, :, 1] += s.yl(r['haut'], s.dz(H[:, :, 2])) - y0
        # bouts : la bande qui rejoint les faces avant et arrière
        cab = r.get('cabine_d', (r['vert'][0][0] + 0.02, r['vert'][-1][0] - 0.02) if r.get('vert') else (9e9, 9e9))
        zones = [('capot', r.get('capot'), 'capot'), ('coffre', r.get('coffre'), 'coffre')]
        def ou(i, k):
            dm = (D[i] + D[i + 1]) / 2
            if cab[0] < dm < cab[0] + 0.22 and r.get('vert') and not (bk <= k < len(U) - 1 - bk):
                return 'caisse'                                       # l'épaule continue sous le pied du pare-brise : pas de jour
            if dm > cab[1] and r.get('caisson'):                      # fourgonnette : aucune tôle de dessus, la caisse rapportée coiffe tout
                return 'rien'
            if cab[0] < dm < cab[1] or (benne and benne[0] < dm < benne[1]):
                return 'rien'
            for nom, z, pc in zones:
                if z and z[0] - 1e-3 < dm < z[1] + 1e-3 and bk <= k < len(U) - 1 - bk:
                    return pc
            return 'caisse'
        def battant(i, k):                                            # l'appui de glace appartient à la portière : il s'ouvre avec elle
            q = next((p for p in s.portes if p[0] <= i < p[1] and p[2]), None)
            cg = 'd' if k < bk else 'g' if k >= len(U) - 1 - bk else ''
            return 'porte_' + q[2] + cg if q and cg and (len(q[3]) < 4 or cg in q[3][3]) else None
        E.p('caisse', 'peinture', 2).nappe(H, ref=ref, garder=lambda i, k: ou(i, k) == 'caisse' and not battant(i, k))
        for pn in sorted({battant(i, k) for i in range(len(D) - 1) for k in range(len(U) - 1)} - {None}):
            if any(ou(i, k) == 'caisse' and battant(i, k) == pn for i in range(len(D) - 1) for k in range(len(U) - 1)):
                E.p(pn, 'peinture', 2).nappe(H, ref=ref, garder=lambda i, k: ou(i, k) == 'caisse' and battant(i, k) == pn)
        for nom, z, pc in zones:
            if not z or (pc == 'capot' and 'depart' in r):            # capot rapporté : il vient d'avants.py
                continue
            I = [i for i in range(len(D) - 1) if z[0] - 1e-3 < (D[i] + D[i + 1]) / 2 < z[1] + 1e-3]
            if not I:
                continue
            P = H[I[0]:I[-1] + 2, bk:len(U) - bk]
            if r.get('nervure') and pc == 'capot':
                P = P.copy()
                P[1:, 1:-1, 1] += r['nervure'] * s.ky
            E.p(pc, 'peinture', 2).nappe(P, ref=ref, jeu=0.003, retour=0.022)
            E.m('chassis', 1).doublure(P, 0.02, ref, 'chassis')
            q = P[-1] if pc == 'capot' else P[0]
            E.pivot(pc, q[len(q) // 2], (1, 0, 0))
        for i, ar in ((0, False), (len(D) - 1, True)):
            if not ar and 'depart' in r:
                continue
            if ar and (r.get('arriere') == 'aucun' or (benne and benne[1] > D[-1] - 0.01)):
                continue
            yt = H[i, :, 1]
            F = np.array([s.av(u * xs[i], float(s.G[i, -1, 1]), 0, ar) for u in U])
            F[0], F[-1] = H[i, 0], H[i, -1]
            B = []                                                    # arête du capot : quart d'ellipse tangent à la face puis au dessus
            for t in np.linspace(0, math.pi / 2, 7):
                q = F.copy()
                q[:, 0] += (H[i][:, 0] - F[:, 0]) * (1 - math.cos(t))
                q[:, 1] += (H[i][:, 1] - F[:, 1]) * math.sin(t)
                q[:, 2] += (H[i][:, 2] - F[:, 2]) * (1 - math.cos(t))
                B.append(q)
            E.p('coffre' if ar and r.get('hayon') and r['hayon'] != 'bas' else 'caisse', 'peinture', 2).nappe(np.stack(B), ref=ref)
        if benne:
            z0, z1, yf = float(s.z(benne[0])), float(s.z(min(benne[1], D[-1]))), benne[2] * s.ky
            I = [i for i in range(len(D)) if benne[0] - 0.02 <= D[i] <= benne[1] + 0.02]
            for sg in (1, -1):
                h = s.G[I, -1] * (sg, 1, 1)
                e = 0.045
                E.p('caisse', 'peinture', 1).nappe(np.stack([h, h + (0, 0.012, 0), h + (-sg * e, 0.012, 0), h - (sg * e, 0.02, 0), np.stack([h[:, 0] - sg * e, np.full(len(I), yf), h[:, 2]], 1)]), ref=V(sg * s.w, 0, (z0 + z1) / 2))
                E.m('chassis', 1).boite((sg * s.c['voie'] / 2, yf + 0.08, s.zess[-1]), (0.24, 0.2, s.Ra * 1.9), 0.03)
            x = float(s.G[I[0], -1, 0]) - 0.045
            E.m(r.get('mat_benne', 'peinture'), 1).boite((0, yf - 0.01, (z0 + z1) / 2), (2 * x, 0.02, z0 - z1))
            for k in range(9):
                E.m(None, 0).boite((-x + 2 * x * (k + 0.5) / 9, yf + 0.006, (z0 + z1) / 2), (0.05, 0.012, z0 - z1 - 0.05), 0.004)
            E.m('peinture', 1).boite((0, (yf + s.ye[I[0]]) / 2, z0 - 0.02), (2 * x, float(s.ye[I[0]]) - yf, 0.035), 0.005)
            yc, dos = getattr(s, 'ridelle_', (yf, None))              # montants fixes qui portent les feux ; la ridelle bascule entre eux
            xr = .66 * float(s.G[-1, -1, 0]) if dos is not None else x - .21
            po, yh = x + .01 - xr, float(s.ye[I[-1]])
            E.p('caisse', 'peinture', 2).boite((xr + po / 2, (yf + yh) / 2, z1 + 0.015), (po - .004, yh - yf, 0.035), 0.008, sym=True)
            if yc > yf + .03:
                E.boite((0, (yf + yc) / 2 - .004, z1 + 0.015), (2 * xr, yc - yf - .008, 0.035), 0.004)
            E.p('coffre', 'peinture', 2).boite((0, (yc + yh) / 2, z1 + 0.015), (2 * xr - .006, yh - yc, 0.035), 0.008)
            if dos is not None:                                       # chant supérieur : relie la tôle du dehors à celle du dedans
                E.nappe(np.stack([dos, np.stack([dos[:, 0], np.full(5, yh), np.full(5, z1 + .02)], 1)]), ref=V(0, 0, z1))
                E.pivot('coffre', (0, yc, float(dos[:, 2].mean())), (1, 0, 0))
            else:
                E.pivot('coffre', (0, yf, z1), (1, 0, 0))

    def pavillon(s, ref):
        """Habitacle vitré : montants, vitres, pare-brise, lunette, toit ; anneau continu, lignes du plan."""
        r, E = s.r, s.E
        vert, genres = r['vert'], r['genres']
        Lp = r['roues'][2]
        mt = r.get('mat_toit', 'peinture')
        rg, gal, bo = r.get('base', 0.97), r.get('gal', 0.78), r.get('bombe_vitre', 0.02)
        ct = r.get('chute_toit', 0.05) * s.ky
        vb, vh = r.get('allege', 0.03), r.get('haut_vitre', 0.94)
        xb = lambda d: float(s.flanc(d, 9.0)) * rg
        xt = lambda d: s.w * gal * float(interp(r.get('larg_toit', [(0, 1), (9, 1)]), d))
        yb = lambda d: float(s.epaule(d)) - 0.004
        yt = lambda d: float(s.yl(r['toit'], d)) - ct
        def cote(i, a, b, sg):
            d0 = vert[i][0] + (vert[i][1] - vert[i][0]) * b
            d1 = vert[i + 1][0] + (vert[i + 1][1] - vert[i + 1][0]) * b
            d = d0 + (d1 - d0) * a
            db, dt = vert[i][0] + (vert[i + 1][0] - vert[i][0]) * a, vert[i][1] + (vert[i + 1][1] - vert[i][1]) * a
            return V(sg * (xb(db) + (xt(dt) - xb(db)) * b ** r.get('courbure', 1.0) + bo * 4 * b * (1 - b)), yb(db) + (yt(dt) - yb(db)) * b, float(s.z(d)))
        s.cote = cote
        def confiner(P, jeu=0.035):
            """Ramène l'habitacle dans la tôle : largeur du flanc ou du vitrage, hauteur sous pavillon."""
            P = np.asarray(P, float).copy()
            d = s.dz(P[:, 2])
            m = (d > vert[0][0] - 0.02) & (d < vert[-1][0]) & (np.abs(s.zav - P[:, 2] - s.fin / 2) < s.fin / 2)
            if not m.any():
                return P
            dm = d[m]
            y = P[m, 1]
            h = np.array([yt(min(max(q, vert[0][1]), vert[-1][1])) for q in dm])
            b0 = np.array([yb(q) for q in dm])
            t = np.clip((y - b0) / np.maximum(h - b0, 0.05), 0, 1)
            lb = np.array([float(s.flanc(q, min(v, e))) for q, v, e in zip(dm, y, b0)])
            lh = np.array([xt(q) for q in dm])
            L = np.where(y < b0, lb, lb * rg + (lh - lb * rg) * t) - jeu
            P[m, 0] = np.clip(P[m, 0], -L, L)
            P[m, 1] = np.minimum(y, np.where((dm > vert[0][1]) & (dm < vert[-1][1]), h + 0.02, 9))
            return P
        E.confiner = confiner
        N = len(genres)
        cadre = r.get('mat_cadre', 'plastique')
        I = [i for i in range(len(s.D)) if vert[0][0] - 0.10 <= s.D[i] <= vert[-1][0] + 0.10]
        for cg, sg in (('g', 1), ('d', -1)) if len(I) > 1 else ():     # ceinture : du haut du flanc au pied des vitres
            for i in I[:-1]:
                dm = (s.D[i] + s.D[i + 1]) / 2
                po = next((p for p in r.get('portes', ()) if p[0] <= dm <= p[1] and p[2] and (len(p) < 4 or cg in p[3])), None)
                a, b = s.G[i:i + 2, -1] * (sg, 1, 1), np.array([V(sg * (xb(d) - 0.004), yb(d) + 0.012, z) for d, z in zip(s.D[i:i + 2], s.G[i:i + 2, -1, 2])])
                E.p('porte_' + po[2] + cg if po else 'caisse', 'peinture', 2).nappe(np.stack([a, (a + b) / 2 + (0, 0.004, 0), b, b - (sg * 0.02, 0.02, 0)], 1), ref=ref)
        for cg, sg in (('g', 1), ('d', -1)):
            for i, g in enumerate(genres):
                g = g[1] if isinstance(g, tuple) and sg < 0 else g[0] if isinstance(g, tuple) else g
                dm = (vert[i][0] + vert[i + 1][0]) / 2
                po = next((p for p in r.get('portes', ()) if p[0] - 0.02 <= dm <= p[1] + 0.02 and (len(p) < 4 or cg in p[3])), None)
                pn = 'porte_' + po[2] + cg if po and po[2] else 'caisse'
                f = lambda a, b, i=i, sg=sg: cote(i, a, b, sg)
                E.p(pn, mt if not po or r.get('porte2') else 'peinture', 2)
                if g[0] == 'v':
                    l = float(np.linalg.norm(f(1, 0.5) - f(0, 0.5)))
                    a0 = min(0.45, r.get('mt', 0.014) / l)
                    s.fenetre(f, (a0, vb, 1 - a0, vh), r.get('rayon_vitre', 0.03), pn if g != 'vf' else 'caisse', 'v_' + cg, cadre, ref)
                elif g != 'o':                                        # 'o' : ouvert
                    G = np.array([[f(a, b) for b in np.linspace(0, 1, 9)] for a in (np.linspace(0, 1, max(2, int(abs(vert[i + 1][1] - vert[i][1]) / .03) + 1)) if r.get('toit_releve') else (0, 1))])
                    E.nappe(G, ref=ref)
                    E.m('garniture', 1).doublure(G, 0.03, ref, 'garniture')
        # pare-brise et lunette
        for ar in (False, True):
            i, a = (N - 1, 1.0) if ar else (0, 0.0)
            if ar and r.get('lunette') == 'aucune':
                continue
            be = -r.get('bombe_lun', 0.10) if ar else s.bombe()
            def f(u, b, i=i, a=a, be=be):
                p, q = cote(i, a, b, 1), cote(i, a, b, -1)
                e = 1 - abs(2 * u - 1) ** 2.4
                w = vert[i + int(a)]                                   # la vitre bombe : son haut suit la pente du toit, sa base celle du capot
                ym = float(s.yl(r['toit'], float(s.dz(float(s.z(w[1])) + be * e)))) - yt(w[1])
                yy = float(s.yl(r['haut'], float(s.dz(float(s.z(w[0])) + be * e)))) - yb(w[0])
                et = 1 - abs(2 * u - 1) ** r.get('rond_toit', 7.0)
                return p + (q - p) * u + (0, ym * b * et + yy * (1 - b) * e * (r.get('suit_lun', 1) if be < 0 else 1), be * e)
            E.p('caisse', mt, 2)
            pieces = r.get('lunettes', [(0.0, 1.0)]) if ar else r.get('pare_brise', [(0.0, 1.0)])
            hay = ar and r.get('hayon') and r.get('hayon') != 'bas'
            E.p('coffre' if hay else 'caisse')
            for u0, u1 in pieces:
                mg = r.get('marge_lun', 0.028) if ar else 0.028
                e = mg if u0 == 0 else 0.012
                e2 = mg if u1 == 1 else 0.012
                g = lambda x, y, u0=u0, u1=u1, f=f: f(u0 + (u1 - u0) * x, y)
                k = u1 - u0
                if ar and r.get('lunette') == 'pleine':
                    G = np.array([[g(x, y) for y in np.linspace(0, 1, 5)] for x in np.linspace(0, 1, 9)])
                    E.nappe(G, ref=ref)
                    E.doublure(G, 0.03, ref, 'garniture')
                else:
                    s.fenetre(g, (e / k, r.get('allege_lun', 0.07) if ar else r.get('allege_pb', 0.05), 1 - e2 / k, r.get('haut_lun', 0.9) if ar else r.get('haut_pb', 0.93)), r.get('rayon_baie', 0.06), E.piece, 'v_lun' if ar else 'v_pb', cadre, ref, 5)
            if not (ar and r.get('lunette') == 'pleine'):              # bavette sous la baie : ferme le raccord avec l'auvent ou la malle
                X = np.linspace(0, 1, 25)
                E.p('coffre' if hay else 'caisse', mt, 1).nappe(np.array([[f(u, 0.0) + (0, dy, 0) for dy in (0.002, -0.03, -0.075)] for u in X]), ref=ref)
            if hay and r.get('hayon') != 'battant':                     # le hayon emporte sa vitre et pend au toit : charnière sur son bord haut
                P = np.concatenate(E.L['coffre'][0])
                P = P[P[:, 1] > P[:, 1].max() - .02]
                E.pivot('coffre', (0, float(P[:, 1].max()), float(P[:, 2].mean())), (1, 0, 0))
            if not ar:
                s.fpb = f
            else:
                s.flun = f
        # toit : du haut du pare-brise au haut de la lunette
        U = 0.5 - 0.5 * np.cos(np.linspace(0, math.pi, 21))
        dt = [v[1] for v in vert]
        ouv = s.flun if r.get('lunette') != 'aucune' else (lambda u, b: V(0, 0, float(s.z(dt[-1]))))
        Zf, Zl = np.array([s.fpb(u, 1.0)[2] for u in U]), np.array([ouv(u, 1.0)[2] for u in U])
        R = []                                                        # les rangs passent en fondu de la courbe du pare-brise à celle de la lunette
        for t in np.linspace(0, 1, max(6, int((dt[-1] - dt[0]) / (.03 if r.get('toit_releve') else .18)) + 3)):
            rang = []
            for u, z in zip(U, Zf + (Zl - Zf) * t):
                d = float(s.dz(z))
                dc = min(max(d, dt[0]), dt[-1])
                rang.append(V(xt(dc) * (1 - 2 * u), yt(dc) + (float(s.yl(r['toit'], d)) - yt(dc)) * (1 - abs(2 * u - 1) ** r.get('rond_toit', 7.0)), z))
            R.append(rang)
        R = np.array(R)
        s.R = R
        if r.get('toit_ouvert'):
            return
        E.p('caisse', mt, 2).nappe(R, ref=ref)
        E.m('interieur', 1).doublure(R, 0.03, ref, 'interieur')
        if r.get('nervures_toit'):
            for u in np.linspace(0.12, 0.88, r['nervures_toit']):
                P = [R[i][0] * (1 - u) + R[i][-1] * u for i in range(1, len(R) - 1)]
                P = [V(p[0], max(p[1], yt(float(s.dz(p[2]))) + (float(s.yl(r['toit'], float(s.dz(p[2])))) - yt(float(s.dz(p[2])))) * (1 - abs(2 * u - 1) ** r.get('rond_toit', 7.0))) + 0.004, p[2]) for p in P]
                E.m(mt, 0).tube(P, 0.012, 4)
        if r.get('gouttiere', True):
            for sg in (0, -1):
                E.p('caisse', r.get('mat_gouttiere', 'chrome'), 0).tube(np.concatenate([[s.fpb(0.0 if sg == 0 else 1.0, b) + (0.006 if sg == 0 else -0.006, 0, 0) for b in (0.02, 0.5, 0.98)], R[1:-1, sg] + (0.006 if sg == 0 else -0.006, 0.0, 0)]), 0.0045, 6)

    def fenetre(s, f, cadre, rayon, piece, vitre, joint, ref, anneaux=3):
        """Tôle percée d'une baie aux coins ronds, joint, vitre en retrait. f(a, b) : nappe paramétrée ; cadre : (a0, b0, a1, b1)."""
        E = s.E
        la, lb = max(1e-3, np.linalg.norm(f(1, 0.5) - f(0, 0.5))), max(1e-3, np.linalg.norm(f(0.5, 1) - f(0.5, 0)))
        a0, b0, a1, b1 = cadre
        pas = [int(np.clip(l / 0.055, 3, 24)) for l in (lb * (b1 - b0), la * (a1 - a0)) * 2]
        def arrondi(m, ry):
            x0, y0, x1, y1 = a0 + m / la, b0 + m / lb, a1 - m / la, b1 - m / lb
            ra, rb = min(ry / la, (x1 - x0) * 0.45), min(ry / lb, (y1 - y0) * 0.45)
            C = []
            for cx, cy, t0 in ((x1 - ra, y0 + rb, -90), (x1 - ra, y1 - rb, 0), (x0 + ra, y1 - rb, 90), (x0 + ra, y0 + rb, 180)):
                for k in range(7):
                    t = math.radians(t0 + 15 * k)
                    C.append((cx + ra * math.cos(t), cy + rb * math.sin(t)))
                C.append(None)
            R = []                                                    # points intermédiaires sur les longs côtés
            C2 = [c for c in C]
            for i, c in enumerate(C2):
                if c is not None:
                    R.append(c)
                    continue
                p, q = C2[i - 1], C2[(i + 1) % len(C2)]
                m_ = pas[i // 8]
                R += [(p[0] + (q[0] - p[0]) * k / (m_ + 1), p[1] + (q[1] - p[1]) * k / (m_ + 1)) for k in range(1, m_ + 1)]
            return R
        A = arrondi(0, rayon)
        Ext = []
        coins, q = {}, 0
        for (cx, cy), m_ in zip(((1, 0), (1, 1), (0, 1), (0, 0)), (pas[0], pas[1], pas[2], pas[3])):
            coins[q + 3] = (cx, cy)                                   # le milieu de chaque arrondi va exactement au coin : pas de jour
            q += 7 + m_
        for i, (x, y) in enumerate(A):                                # projeté sur le bord de la nappe
            if i in coins:
                Ext.append(coins[i])
                continue
            u, v = (x - (a0 + a1) / 2) / ((a1 - a0) / 2), (y - (b0 + b1) / 2) / ((b1 - b0) / 2)
            k = max(abs(u), abs(v), 1e-6)
            Ext.append((0.5 + 0.5 * np.clip(u / k, -1, 1), 0.5 + 0.5 * np.clip(v / k, -1, 1)))
        def ext(p):
            return min(max(p, 0), 1)
        n = len(A)
        P0 = np.array([f(ext(x), ext(y)) for x, y in Ext])
        P1 = np.array([f(x, y) for x, y in A])
        Nn = np.cross(f(0.6, 0.5) - f(0.4, 0.5), f(0.5, 0.6) - f(0.5, 0.4))
        Nn /= max(1e-9, np.linalg.norm(Nn))
        if np.dot(f(0.5, 0.5) - ref, Nn) < 0:
            Nn = -Nn
        anneau = [(i, (i + 1) % n, n + (i + 1) % n, n + i) for i in range(n)]
        mat = E.mat
        Pm = np.array([f((ext(a) + x) / 2, (ext(b) + y) / 2) for (a, b), (x, y) in zip(Ext, A)])
        E.p(piece, mat, 2).poser(np.concatenate([P0, Pm, P1]), anneau + [tuple(n + i for i in q) for q in anneau], ref=ref)
        E.m('garniture', 1).poser(np.concatenate([P0, P1]) - Nn * 0.03, anneau, ref=P1.mean(0) + Nn * 9)
        B = np.array([f(x, y) for x, y in arrondi(0.014, max(0.01, rayon - 0.014))])
        if s.r.get('jonc'):                                           # jonc inox pincé dans le joint
            J = [np.array([f(x, y) for x, y in arrondi(m, rayon)]) + Nn * h for m, h in ((-0.008, 0.001), (-0.005, 0.006), (0.001, 0.007), (0.004, 0.003))]
            E.m(s.r['jonc'], 1).poser(np.concatenate(J), [(k * n + i, k * n + (i + 1) % n, (k + 1) * n + (i + 1) % n, (k + 1) * n + i) for k in range(3) for i in range(n)], ref=ref)
        E.m(joint, 1).poser(np.concatenate([P1 + Nn * 0.003, B + Nn * 0.004]), anneau, ref=ref)
        E.poser(np.concatenate([B + Nn * 0.004, B - Nn * 0.03]), anneau, ref=P1.mean(0) * 2 - B.mean(0) + Nn * 0)
        cx, cy = (a0 + a1) / 2, (b0 + b1) / 2
        S, F = [], []
        C = arrondi(0.012, max(0.01, rayon - 0.012))
        for q in range(anneaux):
            k = 1 - q / anneaux
            S += [f(cx + (x - cx) * k, cy + (y - cy) * k) - Nn * 0.006 for x, y in C]
            if q:
                F += [((q - 1) * n + i, (q - 1) * n + (i + 1) % n, q * n + (i + 1) % n, q * n + i) for i in range(n)]
        S.append(f(cx, cy) - Nn * 0.006)
        F += [((anneaux - 1) * n + i, (anneaux - 1) * n + (i + 1) % n, len(S) - 1) for i in range(n)]
        if vitre not in E.pivots:
            E.pivot(vitre, P1.mean(0), (0, 1, 0))
        E.p(vitre, 'verre', 2).poser(np.array(S), F, ref=ref)
        E.p(piece, mat, 2)

    def dessous(s):
        r, E, D = s.r, s.E, s.D
        yb = s.bas(D) + r.get('fond', 0.05)
        x = np.minimum(s.demi(D) * 0.93, 9)
        for q, zr in enumerate(s.roues_d()):
            x = np.where(np.abs(s.z(D) - zr) < s.Ra * 1.02, np.minimum(x, s.demi(D) - r.get('puits', 0.32)), x)
        G = np.stack([np.stack([k * x, yb, s.G[:, 0, 2]], 1) for k in (1, 0, -1)], 1)
        E.p('caisse', 'chassis', 1).nappe(G, ref=V(0, 5, s.ref[2]))
        if r.get('interieur', True):
            h = r.get('hab', (1.1, 3.6))
            I = [i for i in range(len(D)) if h[0] - 0.1 <= D[i] <= h[1] + 0.1]
            if len(I) > 1:
                P = G[I].copy()
                P[:, :, 1] = r['plancher'] * s.ky if 'plancher' in r else P[:, :, 1] + 0.06
                lx = s.demi(D[I]) * 0.95
                for zr in s.roues_d():                                # le plancher se resserre entre les roues
                    lx = np.where(np.abs(s.z(D[I]) - zr) < s.Ra * 1.05, np.minimum(lx, s.c['voie'] / 2 - s.c['rayon'] * 0.28 - 0.05), lx)
                P[:, 0, 0], P[:, 2, 0] = lx, -lx
                E.p('interieur', 'moquette' if habitacles.famille(E.id, '') == 'moderne' and s.c['categorie'] != 'Gbaka' else 'plastique', 1).nappe(P, ref=V(0, -9, 0))
                s.sol = float(P[0, 0, 1])

    # --- accessoires ---
    def parechocs(s, ar=False, y=0.45, hh=0.12, ep=0.06, mat='chrome', hors=0.03, retour=0.35, butoirs=True, large=1.0):
        E = s.E
        Lp = s.r['roues'][2]
        d = Lp if ar else 0
        ds = Lp - s.rondar if ar else s.rond
        W = float(s.demi(ds)) * large
        sg = -1 if ar else 1
        y *= s.ky
        C = []
        for u in np.linspace(-1, 1, 13):
            p = s.av(u * W * 0.985, y, hors, ar)
            C.append((p[0], p[2]))
        dr = ds + (retour if not ar else -retour)
        xr = float(s.flanc(dr, y)) + 0.018
        zr = float(s.z(dr))
        C = [(-xr, zr), (-(xr + W) / 2 - 0.012, C[0][1] - sg * 0.02)] + C[1:-1] + [((xr + W) / 2 + 0.012, C[-1][1] - sg * 0.02), (xr, zr)]
        C = np.array(C)
        for _ in range(3):                                            # retours cintrés (coupe des coins de Chaikin)
            C = np.concatenate([C[:1], np.stack([C[:-1] * 0.75 + C[1:] * 0.25, C[:-1] * 0.25 + C[1:] * 0.75], 1).reshape(-1, 2), C[-1:]])
        C = C[np.sort(np.unique(np.r_[0, np.arange(0, len(C), 3), len(C) - 1]))]
        T = np.gradient(C, axis=0)
        T /= np.maximum(np.linalg.norm(T, axis=1, keepdims=True), 1e-9)
        N = np.stack([T[:, 1], -T[:, 0]], 1) * (1 if ar else -1)
        if (N[len(N) // 2][1] * sg) < 0:
            N = -N
        S = [(0, -0.5)] + [(math.cos(t) ** 0.6, 0.5 * math.copysign(abs(math.sin(t)) ** 0.7, math.sin(t))) for t in np.linspace(-1.45, 1.45, 11)] + [(0, 0.5)]
        G = np.array([[(C[i, 0] + N[i, 0] * a * ep, y + b * hh, C[i, 1] + N[i, 1] * a * ep) for a, b in S] for i in range(len(C))])
        pc = 'pc_ar' if ar else 'pc_av'
        E.p(pc, mat, 2).nappe(G, ref=V(0, y, float(s.z(d)) - sg * 0.8))
        E.m('chassis', 1).nappe(G[:, [0, -1]], ref=V(0, y, float(s.z(d)) + sg * 3))
        E.pivot(pc, (0, y, float(s.z(d))), (1, 0, 0))
        for k in (-0.45, 0.45):
            p = s.av(k * W, y, 0, ar)
            E.m('chassis', 0).boite((p[0], y, p[2] - sg * 0.06), (0.05, 0.05, 0.2))
            if butoirs:
                E.m('plastique' if butoirs == 'noir' else mat, 0).boite((p[0], y, p[2] + sg * (hors + ep)), (0.045, hh * 1.35, 0.03), 0.01)
        return y

    def phare(s, x, y, forme='rond', t=0.09, h=None, mat='phare', piece=None, ar=False, cercle='chrome', prof=0.02, une=False):
        """Projecteur ou feu : cuvelage, cercle, verre bombé ; t : rayon ou demi-largeur, h : demi-hauteur."""
        E = s.E
        sg = -1 if ar else 1
        y *= s.ky
        for q, cg in ((1, 'g'), (-1, 'd')):
            if une and q < 0:
                continue
            p = s.av(q * x, y, 0, ar)
            pn = piece or ('fe_' if ar else 'ph_') + cg
            if forme == 'rond':                                       # la cuvelage traverse la tôle, percée à son diamètre : l'optique n'est jamais noyée
                E.percer([rond2(t * 1.12)], p, (sg, 0, 0), (0, 1, 0), prof=.03, ep=(-.12, .12), fond=False)
                p = p + (0, 0, sg * max(0.0, E.hauteurs[1] - .012))
                E.p('caisse', cercle, 1).tour(p - (0, 0, sg * 0.03), p + (0, 0, sg * 1), [(E.hauteurs[0] - E.hauteurs[1] - .01, t * 1.14), (0.03 + prof, t * 1.14), (0.036 + prof, t * 1.08), (0.03 + prof, t)], 18)
                E.p(pn, mat, 2).tour(p - (0, 0, sg * 0.03), p + (0, 0, sg * 1), [(0.024 + prof, t * 1.02), (0.036 + prof, t * 0.75), (0.043 + prof, t * 0.4), (0.045 + prof, 0)], 16)
            else:
                hh = h or t
                C = []
                rr = min(t, hh) * s.r.get('coin_phare', 0.22)
                biais = s.r.get('biais', 0.0) if not ar and mat == 'phare' else 0.0
                for cx, cy, t0 in ((t - rr, -hh + rr, -90), (t - rr, hh - rr, 0), (-t + rr, hh - rr, 90), (-t + rr, -hh + rr, 180)):
                    for k in range(5):
                        a = math.radians(t0 + 22.5 * k)
                        C.append((cx + rr * math.cos(a), cy + rr * math.sin(a)))
                n = len(C)
                def an(e, hors):
                    return np.array([s.av(q * x + a * e, y + (b if b > 0 else b * (1 - biais * a * q / t)) * e, hors, ar) for a, b in C])
                A = [an(1.09, 0.0), an(1.09, prof), an(1.02, prof + 0.004), an(1.0, prof - 0.004)]
                E.p('caisse', cercle, 1).poser(np.concatenate(A), [(k * n + i, k * n + (i + 1) % n, (k + 1) * n + (i + 1) % n, (k + 1) * n + i) for k in range(3) for i in range(n)], ref=p - (0, 0, sg * 0.3))
                def bomb(a, b):                                       # verre bombé, coins arrondis, un seul carreau lisse
                    e = 1 - 0.035 * (a * b) ** 6
                    a, b = a * t * e, b * hh * e
                    return s.av(q * x + a, y + (b if b > 0 else b * (1 - biais * a * q / t)), prof - 0.004 + 0.020 * (1 - (a / t) ** 4) ** 0.5 * (1 - (b / hh) ** 4) ** 0.5, ar)
                K = np.sin(np.linspace(-math.pi / 2, math.pi / 2, 13))
                E.p(pn, mat, 2).nappe(np.array([[bomb(a, b) for b in K] for a in K]), ref=p - (0, 0, sg * 0.3), fin=False)
            if pn not in E.pivots:
                E.pivot(pn, p)

    def calandre(s, x, y0, y1, n=6, mat='chrome', fond='plastique', vertical=False, cadre=None, prof=0.012, ar=False, x0=0.0, fin_=0.0055):
        """Calandre : une ouverture découpée dans la tôle, le radiateur sombre au fond, des lames logées DANS l'ouverture, en retrait de la tôle."""
        E = s.E
        y0, y1 = y0 * s.ky, y1 * s.ky
        sg = -1 if ar else 1
        X = np.linspace(-x, x, 9) + x0
        F = lambda a, b, h: s.av(a, b, h, ar)
        o = V(0, 0, float(F(x0, (y0 + y1) / 2, 0)[2]))
        E.percer([rect2(sg * x0 - x, sg * x0 + x, y0, y1, .012)], o, (sg, 0, 0), (0, 1, 0), prof=.045, ep=(-.30, .08), recul=.05)
        e = max(fin_ * .8, .0022)
        E.p('caisse')
        def lame(P0, P1):                                             # lame plate de 25 mm de fond, chant avant à 7 mm sous la tôle
            u = np.array([0, 1, 0]) if not vertical else np.array([1, 0, 0])
            E.m(mat, 0).nappe([[p + u * w - (0, 0, sg * d) for w, d in ((e, .034), (e, .009), (0, .007), (-e, .009), (-e, .034))] for p in P0], ref=np.mean(P0, 0) - (0, 0, sg * .03), fin=False)
        if vertical:
            for a in np.linspace(-x, x, n + 2)[1:-1] + x0:
                lame([F(a, b, 0) for b in np.linspace(y0, y1, 3)], None)
        else:
            for b in np.linspace(y0, y1, n + 2)[1:-1]:
                lame([F(a, b, 0) for a in X], None)
        if cadre:
            C = [F(a, y0, .002) for a in X] + [F(X[-1], (y0 + y1) / 2, .002)] + [F(a, y1, .002) for a in X[::-1]] + [F(X[0], (y0 + y1) / 2, .002)]
            E.m(cadre, 1).tube(C, 0.006, 5, ferme=True)
        if not ar:
            E.cal = (x0, (y0 + y1) / 2, float(F(x0, (y0 + y1) / 2, 0)[2]), (y1 - y0) / 2)

    def plaque_min(s, y, ar=False, x=0.0, hors=0.02, l=0.52, h=0.11):
        p = s.av(x, y * s.ky, hors, ar)
        sg = -1 if ar else 1
        s.E.p('pc_ar' if ar and s.r.get('plaque_pc') else 'pc_av' if not ar and s.r.get('plaque_pc') else 'caisse', 'plaque', 1)
        s.E.rect(p, (sg * l / 2, 0, 0), (0, h / 2, 0), 'plaque')
        s.E.m('chassis', 0).boite(p - (0, 0, sg * 0.008), (l + 0.012, h + 0.012, 0.008))

    def retro(s, d, y=0.10, x=0.12, h=(0.17, 0.11), mat='chrome', bras=True, deux=True):
        E = s.E
        for sg, cg in ((1, 'g'), (-1, 'd')) if deux else ((1, 'g'),):
            po = next((p for p in s.r.get('portes', ()) if p[0] - 0.05 <= d <= p[1] and p[2] and (len(p) < 4 or cg in p[3])), None)
            yy = float(s.epaule(d))
            p = V(sg * (float(s.flanc(d, yy)) - 0.01), yy + 0.01, float(s.z(d)))
            q = p + (sg * x, y, 0.02)
            E.p('porte_' + po[2] + cg if po else 'caisse', mat, 1)
            if bras:
                E.tube([p, p + (sg * x * 0.5, y * 0.75, 0.01), q - (sg * 0.03, 0, 0)], 0.006, 5)
            A = [(t, u) for t, u in ((math.copysign(abs(math.cos(a)) ** 0.45, math.cos(a)), math.copysign(abs(math.sin(a)) ** 0.45, math.sin(a))) for a in np.linspace(0, 2 * math.pi, 28, endpoint=False))]
            E.nappe(np.array([[q + (t * h[0] / 2 * k, u * h[1] / 2 * k, z) for t, u in A] for k, z in ((0.93, -0.019), (0.985, -0.020), (1.0, -0.014), (0.98, 0.006), (0.86, 0.024), (0.62, 0.036), (0.30, 0.042), (0.01, 0.043))]), ferme=(False, True), ref=q)
            E.m('chrome', 0).nappe(np.array([[q + (t * h[0] / 2 * k, u * h[1] / 2 * k, -0.0165) for t, u in A] for k in (0.95, 0.01)]), ferme=(False, True), ref=q + (0, 0, 1))

    def essuie(s, n=2):
        """Essuie-glaces au repos : axe à la base, bras presque couché, balai en appui sur la vitre."""
        E = s.E
        for k in range(n):
            u = 0.30 + 0.36 * k if n == 2 else 0.5
            a = s.fpb(u, 0.01) + (0, 0.0, 0.022)
            b = s.fpb(u + 0.17, 0.10) + (0, 0.010, 0.014)
            E.p('caisse', 'plastique', 0).cyl(a - (0, 0.015, 0.0), a + (0, 0.012, 0.006), 0.012, n=10)
            E.tube([a + (0, 0.008, 0.004), (a * 2 + b) / 3 + (0, 0.012, 0.010), b], 0.0045, 6)
            for h, q in ((0.006, 0.0035), (0.011, 0.005)):
                E.tube([s.fpb(u + 0.17 + t, 0.085 + 0.16 * abs(t) * (1 if t > 0 else -0.25)) + (0, 0.4 * h, h) for t in (-0.15, -0.07, 0, 0.07, 0.15)], q, 5)
        z = s.r.get('auvent')
        if z:                                                         # grille d'aération devant le pare-brise
            X, be = float(s.flanc(s.r['vert'][0][0], 9.0)) * s.r.get('base', .97), s.bombe()
            c0, cr = float(s.z(z)) + be, lambda x: be * abs(x / X) ** 2.4       # les fentes suivent le pied du verre
            y = float(s.yl(s.r['haut'], float(s.dz(c0))))
            E.percer([rect2((i - 12.5) * .030 - .0105, (i - 12.5) * .030 + .0105, -.024 + cr((i - 12.5) * .030), .024 + cr((i - 12.5) * .030), .004) for i in range(26)], (0, y, c0), (1, 0, 0), (0, 0, -1), prof=.012, ep=(-.05, .08), recul=.05)

    def bas_caisse(s, d0, d1, y0, y1, retrait=-0.004, mat='chassis', jonc='chrome'):
        """Bas de caisse sombre sous les portières, souligné d'un jonc."""
        k = [float(s.dz(z)) for z in (s.roues_d()[0] - s.Ra * 1.02, s.roues_d()[-1] + s.Ra * 1.02)]
        X = np.linspace(d0 or k[0], d1 or k[1], 12)
        for sg in (1, -1):
            e = lambda d, y, h: V(sg * (float(s.flanc(d, y1)) - h), y, float(s.z(d)))
            s.E.p('caisse', mat, 2).nappe(np.array([[e(d, y1 + 0.004, retrait + 0.02), e(d, y1 - 0.004, retrait), e(d, (y0 + y1) / 2, retrait - 0.004), e(d, y0 + 0.015, retrait + 0.008), e(d, y0, retrait + 0.05), e(d, y0 + 0.01, 0.35)] for d in X]), ref=s.ref)
            if jonc:
                s.E.m(jonc, 1).tube([e(d, y1, retrait - 0.004) for d in X], 0.0075, 6)

    def baguette(s, y, d0, d1, mat='chrome', r=0.008):
        """Jonc rapporté sur le flanc, coupé aux portières."""
        E = s.E
        c = sorted({d0, d1, *[q for p in s.r.get('portes', ()) for q in p[:2] if d0 < q < d1]})
        for a, b in zip(c, c[1:]):
            for sg, cg in ((1, 'g'), (-1, 'd')):
                po = next((p for p in s.r.get('portes', ()) if p[0] - 0.01 <= (a + b) / 2 <= p[1] and p[2] and (len(p) < 4 or cg in p[3])), None)
                E.p('porte_' + po[2] + cg if po else 'caisse', mat, 0)
                X, T = np.linspace(a + 0.008, b - 0.008, max(2, int((b - a) / 0.05) + 2)), [[]]
                for d in X:                                           # interrompu au droit des passages de roue
                    z = float(s.z(d))
                    if any(math.hypot(z - e, y * s.ky - s.c['rayon']) < s.Ra + 0.03 for e in s.zess):
                        T.append([])
                    else:
                        T[-1].append(V(sg * (float(s.flanc(d, y * s.ky)) + 0.003), y * s.ky, z))
                for t in T:
                    if len(t) > 1:
                        E.tube(t, r, 6)

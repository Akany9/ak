"""Planches de bord propres à chaque modèle, d'après les brochures et photos d'époque (voir ASSETS_SOURCES.md). Outil hors ligne.
Repère d'une planche : u vers le passager depuis l'axe du conducteur (vers la droite de l'image, volant à gauche), v vers le haut depuis le dessus, h vers les sièges depuis la façade ; mètres."""
import math

import numpy as np
import commandes  # noqa: E402

import habitacles as hb
from tole import V

CASES2 = {'arc_2cv': (0, .75, .5, 1), 'arc_j40': (.5, .75, 1, 1), 'ess_temp': (0, .5, .25, .75), 'mb_air': (.25, .5, .5, .75), 'voy_mb': (.5, .5, 1, .75), 'mb_vit': (0, 0, .5, .5), 'mb_multi': (.5, .25, .75, .5), 'voy_col': (.75, .25, 1, .5), 'radio': (.5, .125, .75, .25), 'temoins': (.5, 0, .75, .125), 'essence_v': (.75, 0, 1, .25)}
SYMBOLES = ('huile', 'batterie', 'eau', 'frein', 'route', 'clignotant', 'detresse', 'reserve', 'feux', 'essuie', 'lave', 'ventilateur', 'lunette', 'brouillard', 'starter', 'allume', 'pare_brise', 'eclairage', 'benne', 'air', 'differentiel', 'remorque', 'prechauffage', 'klaxon', 'chauffage', 'contact', 'vitre', 'crabot')   # tout voyant, tout interrupteur doit porter l'un d'eux
NOMS = dict(huile='pression d’huile', batterie='charge de la batterie', eau='température d’eau', frein='frein', route='feux de route', clignotant='clignotants', detresse='feux de détresse', reserve='réserve de carburant', feux='éclairage', essuie='essuie-glace', lave='lave-glace', ventilateur='ventilateur', lunette='dégivrage de lunette', brouillard='feu de brouillard', starter='starter', allume='allume-cigare', pare_brise='dégivrage du pare-brise', eclairage='éclairage du tableau', benne='benne levée', air='pression d’air', differentiel='blocage de différentiel', remorque='clignotants de remorque', prechauffage='préchauffage', klaxon='avertisseur', chauffage='chaud / froid', contact='contact', vitre='lève-vitre', crabot='quatre roues motrices')
CASES3 = {'multi_mb': (0, .25, .25, .5), 'montre_num': (.25, .375, .5, .5), 'inclinometre': (.5, .25, .75, .5)}
COURSES = {'arc_2cv': (-1.02, 2.04, 120), 'arc_j40': (-1.31, 2.62, 140), 'mb_vit': (-2.2, 4.4, 120), 'mb_air': (-2.2, 4.4, 25), 'essence_ru': (-.9, 1.8, 1), 'temperature_ru': (-.9, 1.8, 1), 'essence': (-.9, 1.8, 1), 'temperature': (-.9, 1.8, 1)}   # aiguille : angle de départ, course, valeur en bout


class Poste:
    def __init__(s, E, x, y, z, zf, g, bout, lv, pente, dy, dz):
        s.E, s.x, s.y, s.z, s.zf, s.g, s.bout, s.lv, s.pente, s.dy, s.dz = E, x, y, z, zf, g, bout, lv, pente, dy, dz

    def a(s, u, v, h=0.0):                                            # point de la façade
        q = s.x - s.g * u
        return V(q, s.y + v, s.zf(max(-s.bout, min(s.bout, q))) - h)

    def pave(s, u, v, l, H, e=.012, mat='plastique', h=0.0, b=.004, incl=0.0, niv=0):
        s.E.p('interieur', mat, niv).boite(s.a(u, v, h), (l, H, e), b, tourne=hb.rx(incl))

    def filet(s, u0, u1, v, H, mat='chrome', h=.003):                 # baguette qui suit le galbe
        s.E.p('interieur', mat, 0).nappe([[s.a(u, v + k * H / 2, h + (.003 if abs(k) < 1 else 0)) for k in (-1, -.8, .8, 1)] for u in np.linspace(u0, u1, 9)], ref=s.a((u0 + u1) / 2, v, -1), fin=False)

    def air(s, u, v, l, H, n=5, droit=False, h=.004):
        hb.aerateur(s.E, s.a(u, v, h), l, H, n, None, droit)
        s.note('aérateur')

    def air_rond(s, u, v, r, h=.0, jonc='chrome'):
        s.note('aérateur')
        E, q, n = s.E, s.a(u, v, h), V(0, 0, -1)
        E.p('interieur', jonc, 0).tour(q, q + n, [(0, r * 1.14), (.007, r * 1.12), (.010, r), (.004, r * .96)], 28)
        E.m('plastique', 0).tour(q, q + n, [(.004, r), (.0045, 0)], 24)
        for t in (0, math.pi / 2):
            E.boite(q + n * .008, (r * 1.9, .0035, .010), .001, tourne=np.array([[math.cos(t), -math.sin(t), 0], [math.sin(t), math.cos(t), 0], [0, 0, 1]]))
        E.tour(q, q + n, [(.006, r * .26), (.016, r * .22), (.018, 0)], 16)

    def note(s, nom):
        s.E.inventaire.append(nom)

    def symbole(s, nom, q, M, c, n):                                  # pictogramme posé au point q
        k = SYMBOLES.index(nom)
        x, y = (k % 8) / 8, 1 - (k // 8 + 1) / 8
        s.E.m('symboles', 0).poser([q + M @ V(-i * c / 2, j * c / 2, 0) for i, j in ((-1, -1), (1, -1), (1, 1), (-1, 1))], [(0, 1, 2, 3)], ref=q - n, uv=[[(x, y), (x + .125, y), (x + .125, y + .125), (x, y + .125)]])

    def bouton(s, u, v, quoi, r=.012, h=.0):                          # bouton à tirer ou à tourner, pictogramme sur la tête
        E, q, n = s.E, s.a(u, v, h), V(0, 0, -1)
        b_ = commandes.debut(E)
        E.p('interieur', 'plastique', 0).tour(q, q + n, [(0, r * 1.25), (.003, r * 1.2), (.004, r * .6), (.010, r * .6), (.012, r), (.020, r * .96), (.0215, r * .8), (.0215, 0)], 20)
        s.symbole(quoi, q + n * .0218, np.eye(3), r * 1.25, n)
        commandes.fin(E, b_, quoi, 'g', q, n, .012)
        s.note(NOMS[quoi])

    def touche(s, u, v, quoi, l=.024, H=.018, h=.003):                # bascule à pictogramme
        E, M = s.E, hb.rx(.12)
        E.p('interieur', 'plastique', 0).boite(s.a(u, v, h), (l + .005, H + .005, .008), .0015)
        b_ = commandes.debut(E)
        E.boite(s.a(u, v, h + .005), (l, H, .008), .002, tourne=M)
        n = M @ V(0, 0, -1)
        s.symbole(quoi, s.a(u, v, h + .005) + n * .0043, M, min(l, H) * .92, n)
        commandes.fin(E, b_, quoi, 'r', s.a(u, v, h + .002), (1, 0, 0), -.22)
        s.note(NOMS[quoi])

    def cle(s, u, v, h=.0):
        q = s.a(u, v, h)
        s.E.p('interieur', 'chrome', 0).tour(q, q + (0, 0, -1), [(0, .015), (.008, .014), (.010, .010), (.010, 0)], 18)
        b_ = commandes.debut(s.E)
        s.E.m('acier', 0).boite(q + (0, 0, -.022), (.0025, .022, .026), .001)
        commandes.fin(s.E, b_, 'cle', 'r', q, (0, 0, 1), 1.2)
        s.note('clé de contact')

    def cendrier(s, u, v, l=.09, H=.034, h=.002):
        s.pave(u, v, l + .006, H + .006, .006, 'plastique', h, .003)
        s.pave(u, v, l, H, .010, 'plastique', h + .004, .004)
        s.pave(u, v + H * .32, l * .5, .005, .008, 'chrome', h + .009, .0015)
        s.note('cendrier')

    def vide_poches(s, u, v, l, H):                                   # bac ouvert : fond noir en retrait, rebord
        for k, (du, dv, a, b) in enumerate(((0, H / 2, l, .006), (0, -H / 2, l, .008), (l / 2, 0, .006, H), (-l / 2, 0, .006, H))):
            s.pave(u + du, v + dv, a, b, .020, 'plastique', .008, .002)
        s.pave(u, v, l, H, .003, 'ebonite', .001, .001)
        s.note('vide-poches')

    def poignee(s, u, v, l=.24, mat='plastique', r=.010):
        o = s.a(u, v, .0)
        s.E.p('interieur', mat, 1).tube([o + (l / 2, 0, .01), o + (l / 2 - .012, .004, -.045), o + (-l / 2 + .012, .004, -.045), o + (-l / 2, 0, .01)], r, 10)
        s.note('poignée du passager')

    def gants(s, u, v, l, H, mat='plastique', serrure=True, h=.002):  # boîte à gants : jour autour, abattant bombé, serrure
        s.pave(u, v, l + .008, H + .008, .006, 'plastique', h - .001, .003)
        s.pave(u, v, l, H, .012, mat, h + .003, .005, 0, 1)
        s.note('boîte à gants')
        if serrure:
            q = s.a(u, v + H * .28, h + .008)
            s.E.p('interieur', 'chrome', 0).tour(q, q + (0, 0, -1), [(0, .012), (.005, .012), (.007, .009), (.007, 0)], 14)

    def curseurs(s, u, v, l=.14, H=.045, n=2, mat='plastique', droits=False):   # chauffage : glissières et tirettes
        s.note('chauffage et ventilation, à tirettes')
        s.pave(u, v, l, H, .012, mat, .003, .003)
        for k in range(n):
            t = (k + .5) / n - .5
            if droits:
                s.pave(u + t * l, v, .004, H * .8, .004, 'plastique', .010, .0008)
                s.pave(u + t * l, v + H * (.2 - .3 * (k % 2)), .015, .008, .014, 'chrome', .014, .002)
            else:
                s.pave(u, v + t * H, l * .8, .004, .004, 'plastique', .010, .0008)
                s.pave(u + l * (.2 - .3 * (k % 2)), v + t * H, .008, .015, .014, 'chrome', .014, .002)

    def radio(s, u, v, h=.0, face='chrome'):
        if not s.E.radio_:                                            # sans poste : le cache d'origine
            s.pave(u, v, .178, .048, .006, 'plastique', h, .003)
            s.note('emplacement radio, cache')
            return
        hb.autoradio(s.E, s.a(u, v, h), None, face)
        s.note('autoradio')

    # --- combiné : repère local centré sous la casquette, incliné vers le conducteur
    def combine(s, incl=.12, dh=.0):
        M = hb.rx(incl)
        o = V(s.x, s.y + s.lv + s.dy, s.z + s.dz - dh)
        n = M @ V(0, 0, -1)
        s.M, s.incl, s.n = M, incl, n
        s.c = lambda a, b, h=0.0: o + M @ V(-a, b, 0) + n * h         # a vers la droite du conducteur
        return s.c

    def fond(s, l, H, mat='plastique', e=.010, b=.004, a=0, v=0):
        s.E.p('interieur', mat, 1).boite(s.c(a, v, -.006), (l, H, e), b, tourne=s.M)

    def casquette(s, l, H, prof=.09, carre=.45, mat='mousse', av=.030, socle=True):
        """Visière : arche presque carrée qui déborde le combiné ; av : débord vers le conducteur."""
        E, o = s.E, V(s.x, s.y + s.lv + s.dy, s.z + s.dz)
        P = []
        for t in np.linspace(0, math.pi, 21):
            c, q = math.copysign(abs(math.cos(t)) ** carre, math.cos(t)), math.sin(t) ** carre
            P.append([(o[0] + (l / 2) * c * k, o[1] - H * .5 + (H * k + .30 * s.pente * prof * (dz < 0)) * q, o[2] + dz) for dz, k in ((prof + s.lv, 1.0), (-av * .85, 1.03), (-av, 1.015), (-av * .95, .965), (.006, .94))])
        E.p('interieur', mat, 1).nappe(np.array(P), ref=tuple(o + V(0, 0, .02)), fin=False)
        if socle:
            E.p('interieur', mat, 1).boite(o + V(0, -H * .5 - (.012 + s.lv) / 2 + .006, prof / 2 - av / 2), (l * 1.0, .018 + s.lv, prof + av), .005)

    def cadran(s, a, b, r, piece, face=None, a0=None, jonc='plastique', long=.82, couleur='marquage'):
        c = COURSES.get(face)
        s.note('cadran : ' + (face or {'a_vit': 'vitesse', 'a_tr': 'compte-tours', 'a_ess': 'essence', 'a_temp': 'température'}.get(piece, piece)))
        a0 = a0 if a0 is not None else c[0] if c else -.9 if piece in ('a_ess', 'a_temp') else -2.2
        hb.cadran(s.E, s.c(a, b), r, s.incl, piece, a0, long, couleur, face, jonc)
        if piece:
            s.course(piece, *(c or ((a0, 1.8, 1) if piece in ('a_ess', 'a_temp') else (a0, 4.4, 180 if piece == 'a_vit' else 60))))

    def course(s, piece, a0, etendue, fin):
        s.E.courses[piece] = (a0, etendue, fin)

    def image(s, a, b, l, H, case, h=.0015):                          # morceau de la seconde planche de cadrans
        x0, y0, x1, y1 = (CASES2.get(case) or CASES3[case])
        s.E.p('interieur', 'cadran2' if case in CASES2 else 'symboles', 0).poser([s.c(a + i * l / 2, b + j * H / 2, h) for i, j in ((-1, -1), (1, -1), (1, 1), (-1, 1))], [(0, 1, 2, 3)], ref=s.c(0, 0, -1), uv=[[(x0, y0), (x1, y0), (x1, y1), (x0, y1)]])

    def cadre(s, a, b, l, H, mat='chrome', e=.005):                   # entourage rectangulaire d'une fenêtre
        for i, j, p, q in ((0, 1, l + 2 * e, e), (0, -1, l + 2 * e, e), (1, 0, e, H), (-1, 0, e, H)):
            s.E.p('interieur', mat, 0).boite(s.c(a + i * (l + e) / 2, b + j * (H + e) / 2, .003), (p, q, .008), .0012, tourne=s.M)

    def aiguille(s, piece, a, b, r, a0, etendue, fin, larg=.0022, h=.006, couleur='feu_orange', debut=-.15):
        E, o = s.E, s.c(a, b, h)
        u = s.M @ V(-math.sin(a0), math.cos(a0), 0)
        w = np.cross(s.n, u)
        with hb.uni(E):
            E.p(piece, couleur, 0).poser([o + u * r * debut - w * larg, o + u * r * debut + w * larg, o + u * r + w * larg * .4, o + u * r - w * larg * .4], [(0, 1, 2, 3)], ref=s.c(a, b, -1))
        E.pivot(piece, o, s.n)
        E.p('interieur', 'plastique', 0).tour(o - s.n * .003, o + s.n, [(0, .006), (.005, .0055), (.007, 0)], 12)
        s.course(piece, a0, etendue, fin)

    def ess_temp(s, a, b, r, jonc='plastique'):                       # essence à droite, eau à gauche dans un seul cadran
        s.cadran(a, b, r, None, 'ess_temp', jonc=jonc)
        s.aiguille('a_temp', a - r * .10, b - r * .05, r * .62, -2.05, .95, 1)
        s.aiguille('a_ess', a + r * .10, b - r * .05, r * .62, 2.05, -.95, 1)

    def reserve(s, a, b, c=.010):                                     # pièce à part : le jeu l'allume
        q = s.c(a, b, .0022)
        s.E.p('t_res')
        s.symbole('reserve', q, s.M, c, s.n)
        s.E.pivot('t_res', q)
        s.note('voyant : ' + NOMS['reserve'])

    def temoin(s, a, b, quoi, c=.010):
        import tole
        nom = 'voy_' + quoi if 'voy_' + quoi in tole.PIECES else 'interieur'      # voyant à part : le jeu l'allume
        s.E.p(nom)
        s.symbole(quoi, s.c(a, b, .0022), s.M, c, s.n)
        if nom != 'interieur' and nom not in s.E.pivots:
            s.E.pivot(nom, s.c(a, b, .0022))
        s.E.p('interieur')
        s.note('voyant : ' + NOMS[quoi])


# ---------------------------------------------------------------------------------------------- corps de planche
def galbe(E, large, z, y, profils, plan=.05, chute=.012):
    """profils : [(matière, [(dz, dy)…])…] ; la façade de référence est celle du premier."""
    zf = None
    for m, P in profils:
        f = hb._balai(E, P, large, z, y, m, plan=plan, chute=chute)
        zf = zf or f
    return zf


def bourrelet(prof, r=.018):                                          # dessus moussé, bord arrondi
    return [(prof, -.030), (prof * .55, -.002), (.05, .006), (.012, .004), (-r * .6, -.006), (-r, -.020), (-r * .8, -.034), (.004, -.040)]


FACADE = [(.004, -.038), (.004, -.100), (-.004, -.112), (-.006, -.160), (.030, -.180), (.055, -.21)]


def corps_moderne(E, large, z, y, prof, dessus='mousse', bas='plastique'):
    return galbe(E, large, z, y, [(dessus, bourrelet(prof)), (bas, FACADE)])


def corps_tole(E, large, z, y, prof, coussin=True):                   # tôle peinte à la couleur de la caisse
    return galbe(E, large, z, y, [('peinture', [(prof, -.01), (.05, .0), (.012, -.002), (.0, -.014), (.0, -.130), (.012, -.150), (.05, -.165)])] + ([('mousse', [(.055, .000), (.030, .016), (-.006, .014), (-.018, -.002), (-.010, -.020), (.004, -.024)])] if coussin else []), .02, .004)


def console(E, y, z, sol, hauteur=.12, l=.21, mat='plastique'):
    import garnissage
    garnissage.console(E, y, z, sol, hauteur, l, mat)


# ---------------------------------------------------------------------------------------------- modèles
def p504(P):                                                          # brochure France 1983 : combiné rectangulaire, longue grille au sommet, montre carrée, chauffage éclairé, bacs ouverts
    E, c = P.E, P.combine()
    P.casquette(.400, .130, carre=.30)
    P.fond(.375, .118)
    P.cadran(0, -.004, .050, 'a_vit', couleur='feu_orange')
    P.cadran(-.108, -.006, .040, 'a_temp', couleur='feu_orange')
    P.cadran(.108, -.006, .040, 'a_ess', couleur='feu_orange')
    for a, q in ((-.162, 'route'), (-.055, 'clignotant'), (.055, 'clignotant'), (.162, 'huile')):
        P.temoin(a, .046, q)
    P.temoin(-.162, -.046, 'batterie')
    P.reserve(.162, -.046)
    P.touche(-.222, -.062, 'detresse')
    P.touche(.222, -.062, 'lunette')
    P.touche(.222, -.092, 'brouillard')
    d = P.x / P.g                                                     # u du milieu de la voiture
    hb.aerateur(E, (0, P.y + .001, P.z + .080), .30, .045, 15, hb.rx(math.pi / 2 - .06), True)
    P.note('aérateur')
    P.air(d, -.062, .200, .022, 1)
    P.curseurs(d - .030, -.128, .115, .042, 3)
    P.pave(d - .030, -.098, .100, .008, .008, 'feu_orange', .003, .002)     # réglette éclairée du chauffage
    P.bouton(d + .055, -.128, 'allume')
    P.cendrier(d - .01, -.160, .085, .018)
    P.pave(d + .185, -.066, .062, .058, .012, 'plastique', .004, .004)
    hb.cadran(E, P.a(d + .185, -.066, .011), .021, 0, None, face='horloge', jonc='plastique')
    P.note('cadran : horloge')
    P.vide_poches(d + .30, -.130, .24, .055)
    if P.bout + d > .52:
        P.air(P.bout + d - .09, -.062, .085, .022, 1)
    if P.x * P.g < P.bout - .10:
        P.air(-(P.bout - P.x * P.g - .055), -.085, .075, .034, 2)
    console(E, P.y - .175, P.z, P.sol, .10)
    P.radio(d, -.215, .008)


def p505(P):                                                          # brochure France 1982, GR : eau, vitesse, essence ; montre à affichage rouge ; deux bouches jumelles ; bloc à glissières
    E, c = P.E, P.combine()
    P.casquette(.400, .135, carre=.36, av=.026)
    P.fond(.375, .120)
    P.cadran(-.110, .0, .042, 'a_temp', couleur='feu_orange')
    P.cadran(0, -.002, .050, 'a_vit', couleur='feu_orange')
    P.cadran(.110, .0, .042, 'a_ess', couleur='feu_orange')
    for k, q in enumerate(('route', 'feux')):                         # deux colonnes de voyants de part et d'autre
        P.temoin(-.172, .010 - .022 * k, q, .016)
    for k, q in enumerate(('huile', 'frein', 'batterie')):
        P.temoin(.172, .022 - .022 * k, q, .016)
    for a in (-.055, .055):
        P.temoin(a, .046, 'clignotant')
    P.reserve(.110, -.050)
    d = P.x / P.g
    for k in (-1, 1):
        P.air(d + k * .052, -.066, .092, .044, 5, True)
    P.pave(d, -.022, .070, .020, .008, 'plastique', .012, .003)
    x, dy, dz, lv = P.x, P.dy, P.dz, P.lv
    P.x, P.dy, P.dz, P.lv = 0, -.022, -.026, 0
    P.combine(0)
    P.image(0, 0, .050, .014, 'montre_num')
    P.x, P.dy, P.dz, P.lv = x, dy, dz, lv
    P.note('montre à affichage')
    P.filet(d + .11, P.bout + d - .04, -.098, .005, 'chrome')
    P.air(P.bout + d - .07, -.066, .085, .044, 5, True)
    P.pave(d, -.150, .205, .070, .016, 'plastique', .006, .012, 0, 1)
    for k in (-1, 1):
        P.curseurs(d + k * .080, -.150, .036, .056, 2, droits=True)
    P.cendrier(d, -.150, .046, .044, .012)
    P.touche(d - .042, -.136, 'detresse', .020, .016, .012)
    P.touche(d + .042, -.136, 'lunette', .020, .016, .012)
    P.touche(d - .042, -.162, 'brouillard', .020, .016, .012)
    P.gants(d + .34, -.140, .33, .075)
    console(E, P.y - .190, P.z, P.sol, .09)
    P.radio(d, -.228, .008)


def p404(P):                                                          # brochure 1973 : trois cadrans dans une platine claire, grille ronde à chaque bout, capitonnage bas, vitesses au volant
    E, c = P.E, P.combine(.10)
    P.fond(.360, .112, 'chrome', .012, .016)
    P.fond(.350, .102, 'jante', .0132, .006)
    P.ess_temp(-.118, 0, .043, 'chrome')
    P.cadran(0, .0, .047, 'a_vit', jonc='chrome')
    P.cadran(.118, 0, .043, None, 'horloge', jonc='chrome')
    for a, b, q in ((-.060, .036, 'huile'), (.060, .036, 'batterie'), (.060, .010, 'clignotant')):
        P.temoin(a, b, q, .012)
    P.reserve(-.060, .010, .012)
    P.casquette(.385, .130, carre=.30, av=.022)
    d = P.x / P.g
    P.air_rond(P.bout + d - .085, -.070, .036)
    if P.x * P.g < P.bout - .24:
        P.air_rond(-(P.bout - P.x * P.g - .070), -.070, .032)
    P.cendrier(d - .06, -.062, .090, .024)
    P.curseurs(d - .06, -.105, .100, .032, 2)
    P.gants(d + .17, -.080, .27, .085, 'mousse')
    U = np.linspace(-(P.bout - P.x * P.g) + .02, P.bout + d - .02, 15)
    for a, b in zip(U, U[1:]):                                        # capitonnage : boudins verticaux, façon sellerie
        E.p('interieur', 'skai', 1).nappe([[P.a(a + (b - a) * t, v, h + .010 * math.sin(math.pi * t) ** .5 * (0 < v + .19)) for v, h in ((-.128, .0), (-.132, .012), (-.160, .017), (-.186, .010), (-.192, -.01))] for t in np.linspace(0, 1, 6)], ref=P.a((a + b) / 2, -.16, -.2), fin=False)
    P.radio(d - .02, -.159, .022)
    E.levier_volant = True


def corolla(P):                                                       # brochure Suisse 1980, 1300 Deluxe : eau, essence, vitesse, montre ; feux de détresse, radio, bouches jumelles, allume-cigare, chauffage
    E, d = P.E, P.x / P.g
    P.combine()
    P.casquette(.400, .125, carre=.24, mat='skai')
    P.fond(.375, .112)
    P.cadran(.045, -.002, .048, 'a_vit')
    P.cadran(-.140, .012, .034, 'a_temp')
    P.cadran(-.064, .012, .034, 'a_ess')
    P.cadran(.140, .004, .036, None, 'horloge')
    for k, q in enumerate(('batterie', 'frein', 'huile')):
        P.temoin(-.155 + .030 * k, -.042, q, .012)
    P.reserve(-.055, -.042, .012)
    P.pave(d, -.060, .215, .100, .030, 'plastique', .006, .006, 0, 1)
    P.pave(d, -.024, .190, .018, .004, 'jante', .021, .002)
    P.touche(d - .06, -.024, 'detresse', .030, .014, .022)
    P.radio(d, -.066, .022)
    for k in (-1, 1):
        P.air(d + k * .053, -.122, .098, .034, 6, True, .022)
    P.bouton(d - .125, -.160, 'allume')
    P.curseurs(d + .010, -.160, .165, .034, 2)
    P.filet(d + .15, P.bout + d - .14, -.066, .034, 'skai', -.001)
    P.air(P.bout + d - .085, -.066, .080, .034, 6, True, .008)
    if P.x * P.g < P.bout - .10:
        P.air(-(P.bout - P.x * P.g - .055), -.072, .060, .062, 5)
    P.gants(d + .33, -.140, .33, .075, 'skai', False)
    P.pave(d + .33, -.118, .060, .012, .012, 'plastique', .012, .003)
    P.vide_poches(d, -.255, .165, .078)
    console(E, P.y - .310, P.z + .01, P.sol, .05, .19)


def datsun(P):                                                        # brochure Pays-Bas 1976 : colonne BRAKE CHG OIL BEAM, essence verticale, vitesse, montre ; bouche ronde ; trois boutons, radio, allume-cigare
    E, d = P.E, P.x / P.g
    P.combine(.10)
    P.casquette(.400, .120, carre=.22, av=.026)
    P.fond(.385, .106)
    for a, l in ((-.122, .090), (0, .118), (.125, .108)):
        P.cadre(a, .002, l, .092, 'plastique', .006)
    P.image(-.146, .004, .030, .080, 'voy_col', .002)
    P.image(-.102, .004, .040, .080, 'essence_v', .002)
    P.note('voyants : freins, charge, huile, route')
    P.note('jauge verticale d’essence')
    P.aiguille('a_ess', -.118, .002, .028, 2.15, -1.10, 1)
    P.cadran(0, .0, .043, 'a_vit')
    P.cadran(.125, .0, .041, None, 'horloge')
    P.reserve(-.074, -.036)
    P.filet(d - .09, P.bout + d - .03, -.062, .060, 'jante')
    P.touche(d - .055, -.062, 'pare_brise', .022, .030, .008)
    P.curseurs(d + .005, -.062, .060, .040, 1)
    P.air(d + .10, -.062, .064, .046, 5, False, .008)
    if P.x * P.g < P.bout - .10:
        P.air_rond(-(P.bout - P.x * P.g - .050), -.080, .036, .004)
    P.bouton(-.175, -.150, 'feux', .014)
    P.bouton(-.125, -.146, 'essuie', .014)
    P.bouton(d - .140, -.146, 'lave', .014)
    P.radio(d - .01, -.146, .006)
    P.bouton(d + .115, -.142, 'allume', .014)
    P.gants(d + .33, -.140, .26, .060)
    console(E, P.y - .19, P.z + .01, P.sol, .10, .16)


def w123(P):                                                          # photo d'usine : essence, eau et huile à gauche, vitesse, montre ; bouches rondes en étoile ; console à trois molettes
    E, d = P.E, P.x / P.g
    P.combine()
    P.casquette(.400, .130, carre=.42, av=.040)
    P.fond(.375, .118)
    P.cadran(0, .002, .052, 'a_vit', couleur='feu_orange')
    P.cadran(-.112, -.002, .043, None, 'multi_mb')
    P.aiguille('a_ess', -.112, -.002, .034, -.62, 1.24, 1, .0014)
    P.aiguille('a_temp', -.112, -.002, .034, -2.62, 1.05, 1, .0014)
    P.cadran(.112, -.002, .043, None, 'horloge')
    for k, q in enumerate(('clignotant', 'route', 'batterie', 'frein', 'clignotant')):
        P.temoin(-.052 + .026 * k, -.054, q)
    P.reserve(-.112, .048)
    for u in (d - .045, d + .065, P.bout + d - .070):
        P.air_rond(u, -.066, .037, .002)
    if P.x * P.g < P.bout - .10:
        P.air_rond(-(P.bout - P.x * P.g - .050), -.072, .032, .002)
    P.gants(d + .285, -.070, .30, .060, 'mousse', False)
    P.filet(d - .10, P.bout + d - .03, -.120, .020, 'plastique')
    P.curseurs(d + .01, -.120, .070, .012, 1)
    console(E, P.y - .140, P.z - .01, P.sol, .21, .24)
    P.touche(d - .070, -.163, 'vitre', .022, .018, .012)
    P.touche(d - .035, -.163, 'vitre', .022, .018, .012)
    P.touche(d + .050, -.163, 'lunette', .022, .018, .012)
    for k, r, q in ((-.072, .022, 'chauffage'), (0, .020, 'ventilateur'), (.072, .022, 'chauffage')):       # molettes : chaud et froid de chaque côté, soufflerie au milieu
        o, n = P.a(d + k, -.208, .008), V(0, 0, -1)
        E.p('interieur', 'plastique', 0).tour(o, o + n, [(.0, r), (.006, r * .9), (.007, r * .55), (.020, r * .5), (.021, 0)], 24)
        P.symbole(q, o + V(0, r * .74, -.0072), np.eye(3), r * .42, n)
        E.m('marquage', 0).boite(o + (0, r * .30, -.0215), (.002, r * .4, .001), .0002)
        P.note(NOMS[q] + ', molette')
    P.radio(d, -.268, .006)


def niva(P):                                                          # brochure 2121, 1978 : БЕНЗИН et МАСЛО à gauche, compte-tours, vitesse, eau à droite ; pas de voltmètre
    E, d = P.E, P.x / P.g
    P.combine(.14)
    P.casquette(.410, .140, carre=.26, av=.034)
    P.fond(.390, .128, 'mousse')
    P.cadran(-.058, .0, .048, 'a_tr')
    P.cadran(.062, .0, .048, 'a_vit')
    P.cadran(-.152, .032, .028, 'a_ess', 'essence_ru')
    P.cadran(-.152, -.032, .028, None, 'huile_ru')
    P.cadran(.154, .026, .028, 'a_temp', 'temperature_ru')
    P.temoin(.140, -.028, 'frein', .013)
    P.temoin(.166, -.028, 'starter', .013)
    P.temoin(.062, -.054, 'route')
    P.temoin(-.058, -.054, 'batterie')
    P.reserve(-.108, .050)
    P.air(d, -.066, .150, .044, 9, True)
    P.curseurs(d, -.120, .150, .040, 3)
    for k, q in enumerate(('feux', 'essuie', 'ventilateur')):
        P.touche(-.12 + .035 * k, -.158, q)
    P.gants(d + .30, -.130, .28, .075)
    console(E, P.y - .17, P.z + .01, P.sol, .12, .20)
    P.radio(d, -.212, .004)


def deuxcv(P):                                                        # brochure Allemagne 1981 : combiné en demi-lune crème sur la colonne, essence à gauche, charge à droite, deux bascules, cendrier, levier-parapluie
    E, d = P.E, P.x / P.g
    c = P.combine(.16)
    P.E.p('interieur', 'plastique', 1).boite(c(0, 0, -.030), (.250, .105, .06), .016, tourne=P.M)
    P.combine(.16, .002)
    P.image(0, .004, .200, .078, 'arc_2cv', .002)
    P.cadre(0, .004, .200, .078, 'chrome', .006)
    P.note('demi-lune : vitesse, essence, charge, grille des vitesses')
    P.aiguille('a_vit', 0, -.030, .054, *COURSES['arc_2cv'], larg=.0014, debut=.40)
    P.aiguille('a_ess', -.071, -.032, .016, -.95, 1.9, 1, .0010)
    P.reserve(-.044, -.026, .008)
    P.pave(.225, -.060, .045, .105, .020, 'plastique', .012, .005)
    P.touche(.225, -.036, 'detresse', .024, .016, .024)
    P.touche(.225, -.066, 'lunette', .024, .016, .024)
    P.cendrier(d + .16, -.050, .130, .036, .0)
    P.filet(-(P.bout - P.x * P.g) + .03, P.bout + d - .03, -.014, .005, 'chrome')
    crosse(P, d - .035, -.13)


def crosse(P, u, v):
    """Levier de vitesses au tableau : tige horizontale, coude, boule."""
    E, q = P.E, P.a(u, v, 0)
    E.p('interieur', 'plastique', 0).tour(q + (0, 0, .02), q + (0, 0, -1), [(0, .026), (.022, .026), (.028, .018), (.030, .010)], 16)
    E.m('chrome', 1).tube([q, q + (0, 0, -.120), q + (0, .008, -.150), q + (0, .036, -.166)], [.0075, .0075, .007, .0065], 10)
    hb.pommeau(E, q + (0, .046, -.168), V(0, 1, -.15), False, .024)
    P.E.levier_bord = True
    P.note('levier de vitesses au tableau')


def r4(P):                                                            # légende d'usine de 1976 : contacteurs 2 à 4, volets 5 et 15, cendrier 13, tirette de capot 14, voltmètre 21, levier 23, commandes d'air 24 et 25
    E, d = P.E, P.x / P.g
    P.combine(.06)
    P.fond(.250, .086)
    P.cadre(0, 0, .225, .076, 'plastique', .005)
    P.image(0, -.006, .150, .058, 'arc_2cv', .002)
    P.note('compteur en demi-lune, essence, voltmètre')
    P.aiguille('a_vit', 0, -.032, .040, *COURSES['arc_2cv'], larg=.0013, debut=.40)
    P.aiguille('a_ess', -.053, -.0325, .012, -.95, 1.9, 1, .0009)
    for a, q in ((-.095, 'huile'), (-.070, 'clignotant'), (.070, 'route'), (.095, 'detresse')):
        P.temoin(a, .028, q, .012)
    P.reserve(-.095, -.010, .012)
    P.casquette(.262, .092, .06, .22, 'plastique', .014)
    for k, q in enumerate(('essuie', 'ventilateur', 'lunette')):
        P.touche(-.215 + .032 * k, -.095, q, .024, .030)
    P.cendrier(d - .02, -.050, .090, .036, .012)
    P.air(P.bout + d - .20, -.045, .13, .032, 4, False, .012)
    P.vide_poches(P.bout + d - .22, -.120, .33, .062)
    for u, n in ((d + .06, 'tirette du capot'), (d + .12, 'air chaud, air froid'), (d + .18, 'répartiteur d’air')):
        q = P.a(u, -.176, -.01)
        E.p('interieur', 'acier', 0).tube([q, q + (0, 0, -.030)], .003, 7)
        E.m('plastique', 0).boite(q + (0, 0, -.034), (.026, .012, .010), .004)
        P.note(n)
    crosse(P, d - .02, -.108)


def j40(P):                                                           # photos d'un FJ40 (Legacy Overland) et brochure Japon 1979 : tôle couleur caisse, demi-lune, deux boudins, plaque et poignée du passager
    E, d = P.E, P.x / P.g
    P.combine(.06)
    P.fond(.262, .062, 'plastique', .012, .012, 0, -.054)
    o_ = CASES2['arc_j40']                                            # l'image suit l'arc, sans coins noirs
    B = [(.112 * math.cos(t), -.030 + .102 * math.sin(t)) for t in np.linspace(0, math.pi, 25)]
    E.p('interieur', 'cadran2', 0).poser([P.c(p, q, .0012) for p, q in B], [tuple(range(25))], ref=P.c(0, 0, -1), uv=[[(o_[0] + (.5 + p / .224) * .5, o_[1] + (q + .030) / .104 * .25) for p, q in B]])
    P.note('compteur en demi-lune')
    E.p('interieur', 'chrome', 0).tube([P.c(.115 * math.cos(t), -.030 + .105 * math.sin(t), .004) for t in np.linspace(0, math.pi, 25)], .0045, 7)
    P.aiguille('a_vit', 0, -.020, .076, *COURSES['arc_j40'], larg=.002)
    for k, (f, pc) in enumerate((('temperature', 'a_temp'), ('huile', None), ('charge', None), ('essence', 'a_ess'))):
        P.cadran(-.075 + .050 * k, -.054, .0190, pc, f)
    P.reserve(.114, -.054)
    P.temoin(-.114, -.054, 'route')
    P.bouton(-.175, -.085, 'feux', h=.002)
    P.bouton(.170, -.085, 'essuie', h=.002)
    P.bouton(.205, -.105, 'starter', h=.002)
    P.curseurs(d + .04, -.075, .120, .050, 3)
    P.gants(d + .30, -.085, .24, .085, 'peinture')
    P.poignee(d + .33, -.020, .24)
    hb._balai(E, [(.02, -.150), (-.016, -.150), (-.030, -.162), (-.028, -.184), (-.010, -.194), (.02, -.194)], P.bout * 2 * .985, P.z, P.y, 'skai', plan=.02, chute=.004)
    if P.radio_:
        P.radio(d, -.225, .0)


def camion_mb(P):                                                     # photos de cabines Kurzhauber (Logistik heute) : vitesse, compte-tours, combiné huile-eau-gazole-air ; douze cases de voyants ; radio suspendue
    E, d = P.E, P.x / P.g
    P.combine(.10)
    E.p('interieur', 'peinture', 1).boite(P.c(-.012, .006, -.030), (.480, .215, .060), .045, tourne=P.M)     # bossage arrondi venu d'emboutissage
    P.combine(.10, .004)
    P.cadran(-.105, -.030, .057, 'a_vit', 'mb_vit', jonc='chrome', couleur='feu_orange')
    P.cadran(.012, -.006, .040, 'a_tr', 'mb_air', jonc='chrome', couleur='feu_orange')
    P.cadran(.122, -.034, .050, None, 'mb_multi', jonc='chrome')
    P.aiguille('a_ess', .122, -.034, .040, 3.63, -.98, 1, .0014)
    P.aiguille('a_temp', .122, -.034, .040, 2.09, -1.05, 1, .0014)
    E.p('interieur', 'plastique', 0).boite(P.c(.012, .064, 0), (.180, .062, .010), .003, tourne=P.M)
    V_ = ('frein', 'benne', 'air', None, None, None, 'clignotant', 'remorque', 'batterie', 'route', 'differentiel', None)
    for k, q in enumerate(V_):                                        # deux rangs de six ; les cases libres restent des caches noirs
        a, b = P.c(-.062 + .0295 * (k % 6), .078 - .028 * (k // 6), .006), None
        if q:
            E.p('interieur')
            P.symbole(q, a, P.M, .0265, P.n)
            P.note('voyant : ' + NOMS[q])
        else:
            E.p('interieur', 'plastique', 0).boite(a, (.0265, .0255, .004), .001, tourne=P.M)
    P.reserve(.075, .022, .012)
    for a, b, q in ((-.205, .040, 'feux'), (-.205, .004, 'essuie'), (-.205, -.032, 'lave'), (-.205, -.068, 'ventilateur'), (.196, .020, 'eclairage')):
        o = P.c(a, b, 0)
        E.p('interieur', 'plastique', 0).tour(o, o + P.n, [(0, .0145), (.010, .0135), (.012, .012), (.012, 0)], 18)
        P.symbole(q, o + P.n * .0123, P.M, .015, P.n)
        P.note(NOMS[q])
    o = P.c(.200, -.068, 0)
    E.p('interieur', 'chrome', 0).tour(o, o + P.n, [(0, .014), (.010, .013), (.012, .009), (.012, 0)], 14)
    E.m('acier', 0).boite(o + P.n * .024, (.0025, .022, .026), .001, tourne=P.M)
    P.note('clé de contact')
    P.air(.300, -.045, .090, .040, 4)
    P.curseurs(.335, -.115, .045, .080, 1, droits=True)
    P.gants(min(P.bout + d - .20, .68), -.085, .30, .095, 'peinture')
    if P.radio_:
        P.radio(-.05, -.225, .02)
        P.pave(-.05, -.190, .19, .012, .05, 'plastique', -.005, .002)


def vw(P):                                                            # Coccinelle : tôle peinte, un seul compteur avec l'essence dedans, radio, boîte à gants, poignée
    E, d = P.E, P.x / P.g
    P.combine(.08)
    P.fond(.140, .140, 'peinture', .014, .040)
    P.cadran(0, 0, .058, 'a_vit', jonc='chrome')
    P.aiguille('a_ess', 0, -.030, .018, -.9, 1.8, 1, .0014, .0045, 'feu_rouge')
    P.note('essence dans le compteur')
    P.reserve(.026, -.036, .008)
    P.temoin(-.026, -.036, 'huile', .008)
    P.bouton(-.095, -.075, 'feux')
    P.bouton(.095, -.075, 'essuie')
    P.touche(.095, -.112, 'detresse')
    P.radio(d - .02, -.075, .004)
    P.gants(d + .27, -.080, .30, .085, 'peinture')
    P.poignee(d + .30, -.010, .22)


def combi(P):                                                         # brochure Kombi 80 : trois puits dans une platine noire, bouche ronde, deux boutons sous le combiné, cendrier
    E, d = P.E, P.x / P.g
    P.combine(.14)
    P.casquette(.420, .125, carre=.26, av=.022)
    P.fond(.400, .115)
    P.cadran(-.115, 0, .043, 'a_ess', 'essence')
    P.cadran(0, 0, .050, 'a_vit')
    P.cadran(.115, 0, .043, None, 'horloge')
    P.reserve(-.062, .042)
    P.temoin(.062, .042, 'huile')
    P.temoin(-.062, -.042, 'batterie')
    P.temoin(.062, -.042, 'route')
    if P.x * P.g < P.bout - .10:
        P.air_rond(-(P.bout - P.x * P.g - .055), -.080, .036, jonc='plastique')
    P.bouton(-.10, -.150, 'feux')
    P.bouton(.10, -.150, 'essuie')
    P.curseurs(.262, -.085, .036, .085, 2, droits=True)
    P.radio(d + .11, -.085, .003)
    P.cendrier(d + .10, -.145, .090, .040)
    P.gants(P.bout + d - .22, -.090, .30, .080, 'plastique', False)


def jeep(P):                                                          # CJ-7, sans photo : tableau plat, compteur central avec essence et eau, huile et volts (de mémoire)
    E, d = P.E, P.x / P.g
    P.combine(.04)
    P.fond(.330, .140, 'plastique', .010, .006)
    P.cadran(0, .0, .062, 'a_vit', jonc='chrome')
    P.aiguille('a_ess', -.020, -.030, .017, -.8, 1.6, 1, .0012, .0045)
    P.aiguille('a_temp', .020, -.030, .017, -.8, 1.6, 1, .0012, .0045)
    P.note('essence et eau dans le compteur')
    P.cadran(-.115, .0, .030, None, 'huile', jonc='chrome')
    P.cadran(.115, .0, .030, None, 'charge', jonc='chrome')
    P.reserve(-.070, -.052)
    P.temoin(.070, -.052, 'route')
    P.bouton(-.215, -.075, 'feux')
    P.bouton(.205, -.075, 'essuie')
    P.curseurs(d + .04, -.085, .13, .048, 3)
    P.gants(d + .33, -.080, .28, .090, 'peinture')
    P.poignee(d + .33, .0, .24)


def wrangler(P):                                                      # YJ 1987, sans photo : vitesse et compte-tours devant le conducteur, quatre petits au centre (de mémoire)
    E, d = P.E, P.x / P.g
    P.combine(.08)
    P.casquette(.300, .125, .07, .25, 'plastique', .018)
    P.fond(.285, .112)
    P.cadran(-.068, 0, .050, 'a_tr')
    P.cadran(.068, 0, .050, 'a_vit')
    P.reserve(0, -.044)
    P.temoin(0, .044, 'route')
    P.pave(d - .01, -.068, .250, .070, .012, 'plastique', .004, .005, 0, 1)
    dy, dz, lv, x = P.dy, P.dz, P.lv, P.x
    P.x, P.dy, P.dz, P.lv = 0 + P.g * .01, -.068, -.012, 0
    P.combine(0)
    for k, (f, pc) in enumerate((('essence', 'a_ess'), ('temperature', 'a_temp'), ('huile', None), ('charge', None))):
        P.cadran(-.090 + .060 * k, 0, .024, pc, f)
    P.x, P.dy, P.dz, P.lv = x, dy, dz, lv
    P.curseurs(d, -.130, .15, .038, 2)
    P.radio(d, -.190, .002)
    P.gants(d + .33, -.090, .27, .110)


def pajero(P):                                                        # brochure Australie 1987 : deux cadrans et une colonne de voyants entre eux ; trio au centre : huile, inclinomètre, volts ; bouches jumelles ; radio en console
    E, d = P.E, P.x / P.g
    P.combine()
    P.casquette(.360, .130, carre=.22)
    P.fond(.335, .118)
    P.cadran(-.094, 0, .050, 'a_tr', couleur='feu_orange')
    P.cadran(.094, 0, .050, 'a_vit', couleur='feu_orange')
    for k, q in enumerate(('route', 'batterie', 'huile', 'frein')):
        P.temoin(-.010, .036 - .024 * k, q, .016)
    P.temoin(.012, .036, 'crabot', .016)
    P.temoin(.012, .012, 'clignotant', .016)
    P.reserve(.012, -.012, .016)
    x, dy, dz, lv = P.x, P.dy, P.dz, P.lv
    E.p('interieur', 'mousse', 1).boite((0, P.y + .030, P.z + .055), (.270, .080, .110), .014)
    P.x, P.dy, P.dz, P.lv = 0, .032, -.004, 0
    P.combine(.10)
    P.cadran(-.082, 0, .030, None, 'huile')
    P.cadran(0, 0, .032, None, 'inclinometre')
    P.cadran(.082, 0, .030, None, 'charge')
    P.x, P.dy, P.dz, P.lv = x, dy, dz, lv
    for k in (-1, 1):
        P.air(d + k * .060, -.066, .095, .040, 6, True)
    P.air(P.bout + d - .06, -.070, .08, .040, 5)
    P.gants(d + .33, -.140, .30, .070, serrure=False)
    P.poignee(d + .33, -.030, .24, 'mousse', .012)
    console(E, P.y - .110, P.z - .005, P.sol, .20, .23)
    P.curseurs(d, -.140, .17, .036, 2)
    P.cendrier(d - .02, -.185, .10, .030, .010)
    P.bouton(d + .075, -.185, 'allume', h=.010)
    P.radio(d, -.238, .008)


def hilux(P):                                                         # brochure Grande-Bretagne 1984 : combiné rectangulaire, bouches jumelles, chauffage à curseurs, boîte à gants à bouton tournant, console bac, allume-cigare et radio
    E, d = P.E, P.x / P.g
    P.combine()
    P.casquette(.390, .122, carre=.24)
    P.fond(.366, .110)
    P.cadran(-.050, 0, .048, 'a_vit')
    P.cadran(.056, .024, .027, 'a_temp')
    P.cadran(.056, -.030, .027, 'a_ess')
    P.cadran(.128, 0, .040, None, 'horloge')
    P.image(-.146, 0, .032, .080, 'voy_col')
    P.note('voyants : freins, charge, huile, route')
    P.reserve(.090, -.044)
    for k in (-1, 1):
        P.air(d + k * .054, -.064, .098, .044, 5)
    P.curseurs(d + .030, -.120, .145, .038, 2)
    P.touche(d - .085, -.120, 'ventilateur', .030, .030)
    P.air(P.bout + d - .07, -.064, .090, .044, 5)
    if P.x * P.g < P.bout - .10:
        P.air(-(P.bout - P.x * P.g - .055), -.074, .070, .060, 5)
    P.gants(d + .34, -.130, .32, .060, serrure=False)
    q = P.a(d + .30, -.130, .010)                                     # gros bouton tournant à barrette
    E.p('interieur', 'plastique', 0).tour(q, q + (0, 0, -1), [(0, .020), (.006, .019), (.007, 0)], 22)
    E.boite(q + (0, 0, -.012), (.007, .032, .012), .002)
    P.touche(-.17, -.140, 'feux')
    console(E, P.y - .170, P.z + .005, P.sol, .12, .20)
    P.vide_poches(d - .030, -.205, .110, .036)
    P.bouton(d + .062, -.205, 'allume', h=.010)
    P.radio(d, -.258, .004)


def sobre(P):                                                         # faute de photo : le strict nécessaire de l'époque, chaque élément nommé, rien de décoratif
    E, d = P.E, P.x / P.g
    P.combine()
    P.casquette(.390, .122, carre=.24)
    P.fond(.366, .110)
    P.cadran(-.056, 0, .048, 'a_vit')
    P.ess_temp(.066, 0, .044)
    for k, q in enumerate(('route', 'huile', 'batterie')):
        P.temoin(-.146, .024 - .024 * k, q, .015)
    P.reserve(.140, .0, .015)
    P.air(d, -.066, .16, .040, 9, True)
    P.curseurs(d, -.116, .16, .040, 2)
    P.gants(d + .34, -.125, .30, .070)
    P.touche(-.16, -.140, 'feux')
    P.touche(-.125, -.140, 'essuie')
    P.radio(d, -.168, .004)


def militaire(P):                                                     # tôle peinte : vitesse, ampèremètre, carburant, huile, eau ; compte-tours sur les diesels ; quatre commandes (de mémoire, sans photo)
    E, d = P.E, P.x / P.g
    diesel = P.id not in ('uaz_469', 'ambulance_uaz452', 'gaz_66', 'zil_130')
    P.combine(.04)
    P.fond(.400, .150, 'plastique', .014, .006)
    for a in (-1, 1):
        for b in (-1, 1):
            q = P.c(a * .190, b * .064, .001)
            E.p('interieur', 'acier', 0).tour(q, q + P.n, [(0, .006), (.003, .0055), (.004, 0)], 8)
    P.cadran(-.105 if diesel else -.095, .004, .054, 'a_vit')
    if diesel:
        P.cadran(.130, .004, .046, 'a_tr')
        L = ((-.012, .036), (.048, .036), (-.012, -.030), (.048, -.030))
    else:
        L = ((.020, .036), (.085, .036), (.020, -.032), (.085, -.032))
    for (a, b), f, pc in zip(L, ('charge', 'essence', 'huile', 'temperature'), (None, 'a_ess', None, 'a_temp')):
        P.cadran(a, b, .0265, pc, f)
    P.reserve(L[1][0] + .004, .003, .012)
    P.temoin(-.168, -.050, 'route', .012)
    P.temoin(-.168, .052, 'clignotant', .012)
    if not diesel:
        P.temoin(.150, -.030, 'huile', .012)
    for k, q in enumerate(('feux', 'essuie', 'ventilateur')):
        if .255 + .045 * k < P.bout + d - .06:
            P.bouton(.255 + .045 * k, -.070, q)
    P.cle(.255, -.118)
    m = min(P.bout + d - .20, d + .32)
    if m > .45:
        P.poignee(m, -.020, .26)
    if P.radio_:
        P.radio(d, -.190, .0)


# identifiants, corps, dessin, (dy, dz) du centre du combiné, volant, branches de couleur
MB = dict(corps='tole', f=camion_mb, c=(-.060, -.052), volant='mb')
SOV = dict(corps='tole', f=militaire, c=(-.072, -.018), volant='sov', coussin=False)
SOBRE = dict(corps='moderne', f=sobre, c=(-.052, -.034), volant='nippon')
MODELES = {
    **{i: dict(corps='moderne', f=p504, c=(-.052, -.034), volant='p504') for i in ('taxi_peugeot_504', 'police_peugeot_504', 'ambulance_peugeot_504', 'peugeot_504_pickup')},
    'taxi_peugeot_505': dict(corps='moderne', f=p505, c=(-.052, -.036), volant='p505'),
    'peugeot_404': dict(corps='moderne', f=p404, c=(-.056, -.028), volant='p404'),
    'taxi_corolla_e70': dict(corps='moderne', f=corolla, c=(-.052, -.034), volant='nippon', dessus='skai', bas='skai', peau='skai'),
    'datsun_120y': dict(corps='moderne', f=datsun, c=(-.054, -.032), volant='datsun'),
    'vip_mercedes_w123': dict(corps='moderne', f=w123, c=(-.050, -.036), volant='w123'),
    'lada_niva': dict(corps='moderne', f=niva, c=(-.052, -.036), volant='niva'),
    'citroen_2cv_van': dict(corps='tablette', f=deuxcv, c=(-.066, -.080), volant='mono'),
    'renault_4_f6': dict(corps='moderne', f=r4, c=(-.080, -.022), volant='r4', bas='plastique'),
    'toyota_landcruiser_j40': dict(corps='tole', f=j40, c=(-.066, -.014), volant='j40'),
    **{i: MB for i in ('mercedes_1113', 'firetruck_mb', 'fuel_tanker_truck', 'bus_mb_of1113')},
    'vw_beetle': dict(corps='tole', f=vw, c=(-.070, -.012), volant='vw', coussin=False),
    'vw_combi_t2': dict(corps='moderne', f=combi, c=(-.050, -.030), volant='kombi'),
    'jeep_cj7': dict(corps='tole', f=jeep, c=(-.076, -.014), volant='jeep'),
    'jeep_wrangler_yj': dict(corps='moderne', f=wrangler, c=(-.060, -.026), volant='jeep'),
    'mitsubishi_pajero_mk1': dict(corps='moderne', f=pajero, c=(-.052, -.034), volant='nippon'),
    'toyota_technical': dict(corps='moderne', f=hilux, c=(-.052, -.034), volant='hilux'),
    **{i: SOBRE for i in ('nissan_patrol_160', 'gbaka_hiace', 'nissan_urvan', 'mazda_e2000', 'peugeot_j9', 'peugeot_j7', 'renault_estafette', 'renault_12', 'gbaka_mb508d', 'police_van_mb508d')},
    **{i: SOV for i in ('uaz_469', 'ambulance_uaz452', 'gaz_66', 'ural_4320', 'bm21_grad', 'zil_130', 'samil_20', 'samil_50', 'unimog_u1300')}}


def corps(E, m, large, z, y, prof):
    if m['corps'] == 'moderne':
        return corps_moderne(E, large, z, y, prof, m.get('dessus', 'mousse'), m.get('bas', 'plastique'))
    if m['corps'] == 'tole':
        return corps_tole(E, large, z, y, prof, m.get('coussin', True))
    return galbe(E, large, z, y, [('plastique', [(prof, -.01), (.05, .0), (.0, -.002), (-.008, -.012), (.0, -.024), (.05, -.030)]), ('plastique', [(.10, -.03), (.10, -.10), (.02, -.118), (-.010, -.112), (-.014, -.124), (.02, -.134), (.12, -.14)])], .01, .0)


# ---------------------------------------------------------------------------------------------- volants
def branche(E, g, c, ax, L, m, niv=1, bombe=.006):
    """Branche en nappe : L = [(x, y, demi-largeur, hauteur)…], dessus bombé et dessous."""
    G = []
    for k, (x, y, w, h) in enumerate(L):
        a, b = L[max(0, k - 1)], L[min(len(L) - 1, k + 1)]
        d = V(b[0] - a[0], b[1] - a[1])
        d = V(-d[1], d[0]) / (np.linalg.norm(d) or 1)
        G.append([g(x + d[0] * w * e, y + d[1] * w * e, h + q) for e, q in ((-1, -bombe * 1.6), (-.94, -.001), (-.5, bombe * .8), (0, bombe), (.5, bombe * .8), (.94, -.001), (1, -bombe * 1.6))])
    E.m(m, niv).nappe(G, ref=c - ax, fin=False)
    E.nappe([[q[0] - ax * .001, q[-1] - ax * .001] for q in G], ref=c + ax, fin=False)


def coussin_volant(E, g, c, ax, T, h0, h1, m, n=5):
    """Moyeu moussé : contour T arrondi, flancs, dessus bombé."""
    T = V(*[V(*q) for q in T])
    R = []
    for i in range(len(T)):                                           # coins adoucis
        a, b, d = T[i - 1], T[i], T[(i + 1) % len(T)]
        r = min(.016, np.linalg.norm(a - b) * .3, np.linalg.norm(d - b) * .3)
        p, q = b + (a - b) / np.linalg.norm(a - b) * r, b + (d - b) / np.linalg.norm(d - b) * r
        R += [(1 - t) ** 2 * p + 2 * t * (1 - t) * b + t * t * q for t in np.linspace(0, 1, 5)]
    R = np.array(R + R[:1])
    o = R[:-1].mean(0)
    E.m(m, 1).nappe(np.array([[g(*(o + (q - o) * k), h) for q in R] for k, h in ((1, h0 - .012), (1, h0 + (h1 - h0) * .55), (.965, h0 + (h1 - h0) * .86), (.90, h1), (.45, h1 + .002), (.01, h1 + .0025))]), ref=c - ax * .2, fin=False)


def branches(E, genre, g, c, ax, r, rb, M):
    """Rayons et moyeu d'après le modèle ; rend la hauteur de l'emblème et sa place."""
    m = 'mousse'
    if genre in ('p504', 'w123', 'p505'):
        W = genre == 'w123'
        for s in (1, -1):                                             # quatre branches
            if genre != 'p505':
                branche(E, g, c, ax, [(s * .060, .028, .018, .010), (s * r * .62, .034, .014, .007), (s * rb * .97, rb * .20, .016, .0)], m)
            branche(E, g, c, ax, [(s * .050, -.028, .020, .010), (s * r * .52, -r * .34, .017, .006), (s * rb * .72, -rb * .69, .020, .0)], m)
            if genre == 'p505':
                branche(E, g, c, ax, [(s * .050, .010, .024, .010), (s * r * .60, .004, .020, .006), (s * rb * .985, -.004, .024, .0)], m)
        T = [(-.092, .052), (.092, .052), (.080, -.054), (-.080, -.054)] if W else [(-.086, .046), (.086, .046), (.052, -.050), (-.052, -.050)] if genre == 'p504' else [(-.072, .048), (.072, .048), (.094, -.046), (-.094, -.046)]
        coussin_volant(E, g, c, ax, T, .004, .028, m)
        if genre == 'p504':
            for k in range(7):                                        # nervures de part et d'autre du bouton
                y_ = .034 - .011 * k
                for s in (1, -1):
                    E.m(m, 0).tube([g(s * (.060 - .012 * k * .6 + .012), y_, .026), g(s * (.050 - .006 * k), y_, .0295)], .0014, 4)
        return g(0, 0, .0300)
    if genre in ('hilux', 'kombi'):                                   # coussin haut et branches tombantes ; coussin en amande du Kombi
        for k in (1, -1):
            if genre == 'hilux':
                branche(E, g, c, ax, [(k * .040, -.024, .020, .012), (k * r * .48, -r * .20, .017, .008), (k * rb * .90, -rb * .42, .018, .0)], m)
            else:
                branche(E, g, c, ax, [(k * .11, -.012, .016, .008), (k * rb * .97, -rb * .22, .012, .0)], m)
        T = [(-.080, .042), (.080, .042), (.074, -.030), (-.074, -.030)] if genre == 'hilux' else [(-.135, .006), (-.06, .024), (.06, .024), (.135, .006), (.06, -.036), (-.06, -.036)]
        coussin_volant(E, g, c, ax, T, .004, .030, m)
        return g(0, .004, .0320)
    if genre in ('nippon', 'r4', 'niva'):                             # deux branches tombantes
        fine = genre == 'r4'
        for s in (1, -1):
            branche(E, g, c, ax, [(s * .030, -.006, .020 if not fine else .012, .012), (s * r * .45, -r * (.20 if genre != 'niva' else .10), .019 if not fine else .011, .008), (s * rb * .86, -rb * (.50 if genre != 'niva' else .30), .017 if not fine else .012, .0)], m)
            if genre == 'nippon':
                E.m('plastique', 0).boite(g(s * r * .60, -r * .31, .013), (.044, .015, .006), .003, tourne=M @ np.array([[math.cos(-s * .53), -math.sin(-s * .53), 0], [math.sin(-s * .53), math.cos(-s * .53), 0], [0, 0, 1]]))
        T = {'nippon': [(-.062, .044), (.062, .044), (.082, -.040), (-.082, -.040)], 'r4': [(-.028, .030), (.028, .030), (.036, -.028), (-.036, -.028)], 'niva': [(-.060, .034), (.060, .034), (.050, -.044), (-.050, -.044)]}[genre]
        coussin_volant(E, g, c, ax, T, .004, .026, m)
        return g(0, .002, .0280)
    if genre == 'datsun':                                             # long coussin en travers, embouts clairs
        for s in (1, -1):
            branche(E, g, c, ax, [(s * .10, -.006, .020, .006), (s * rb * .98, -.004, .018, .0)], m)
            coussin_volant(E, g, c, ax, [(s * .128, .026), (s * .150, .020), (s * .150, -.026), (s * .128, -.032)][::s], .004, .028, 'jante')
        coussin_volant(E, g, c, ax, [(-.127, .027), (0, .036), (.127, .027), (.127, -.033), (0, -.026), (-.127, -.033)], .004, .030, m)
        return g(0, .004, .0320)
    if genre == 'mono':                                               # monobranche Citroën
        branche(E, g, c, ax, [(0, .034, .030, .012), (0, -.010, .034, .016), (0, -r * .45, .028, .012), (0, -r * .78, .024, .006), (0, -rb * .99, .036, .0)], m)
        for k in range(8):
            E.m(m, 0).tube([g(-.020, .022 - .006 * k, .0225), g(.020, .022 - .006 * k, .0225)], .0011, 4)
        return g(0, -.045, .0215)
    if genre == 'p404':                                               # deux branches noires, demi-cercle d'avertisseur
        for s in (1, -1):
            branche(E, g, c, ax, [(s * .02, .0, .026, .014), (s * r * .5, .010, .015, .008), (s * rb * .985, .022, .010, .0)], 'plastique')
        R = r * .66
        E.m('chrome', 0).tube([g(R * math.cos(t), R * math.sin(t), .018) for t in np.linspace(0, 2 * math.pi, 41)[:-1]], .0032, 7, ferme=True)
        coussin_volant(E, g, c, ax, [(-.044, .030), (.044, .030), (.022, -.036), (-.022, -.036)], .006, .028, 'plastique')
        return g(0, .0, .0300)
    if genre in ('j40', 'jeep', 'sov', 'mb'):                         # trois branches ; une vers le bas laisse la vue libre
        A = {'j40': (150, 30, 270), 'jeep': (180, 0, 270), 'sov': (168, 12, 270), 'mb': (155, 25, 270)}[genre]
        for a in np.radians(A):
            u = V(math.cos(a), math.sin(a))
            w = {'j40': (.022, .017, .015), 'jeep': (.017, .015, .014), 'sov': (.013, .010, .010), 'mb': (.015, .010, .013)}[genre]
            branche(E, g, c, ax, [(*(u * .025), w[0], .014), (*(u * r * .5), w[1], .008), (*(u * rb * .97), w[2], .0)], 'mousse' if genre in ('j40', 'jeep') else 'ebonite', 1, .007)
            if genre == 'j40':
                E.m('jante', 0).boite(g(*(u * r * .62), .013), (.042, .013, .005), .002, tourne=M @ np.array([[u[0], -u[1], 0], [u[1], u[0], 0], [0, 0, 1]]))
        if genre == 'j40':
            t6 = [(.060 * math.cos(t), .054 * math.sin(t)) for t in np.radians((60, 0, -60, -120, 180, 120))]
            coussin_volant(E, g, c, ax, t6[::-1], .004, .030, 'mousse')
            return g(0, 0, .032)
        k = {'mb': 1.0, 'sov': .92, 'jeep': 1.05}[genre]
        E.m('plastique', 1).tour(c - ax * .015, c + ax, [(0, .044 * k), (.022, .046 * k), (.036, .042 * k), (.040, .034 * k), (.039, .031 * k), (.041, .028 * k), (.042, 0)], 32)
        if genre == 'mb':
            E.m('chrome', 0).tour(c + ax * .0235, c + ax, [(0, .0365), (.0015, .0355), (.0015, .0335)], 32)
        return g(0, 0, .0275)
    if genre == 'vw':
        for s in (1, -1):
            branche(E, g, c, ax, [(s * .02, -.002, .022, .012), (s * r * .5, -.012, .016, .008), (s * rb * .985, -.020, .014, .0)], 'plastique')
        coussin_volant(E, g, c, ax, [(-.050, .026), (.050, .026), (.058, -.034), (-.058, -.034)], .004, .026, 'plastique')
        return g(0, 0, .028)


JANTE = {'hilux': ('gaine', .0125), 'kombi': ('ebonite', .0110), 'p504': ('gaine', .0135), 'p505': ('gaine', .0145), 'w123': ('gaine', .0145), 'nippon': ('gaine', .0125), 'datsun': ('ebonite', .0110), 'niva': ('ebonite', .0115), 'mono': ('gaine', .0130), 'r4': ('ebonite', .0110), 'p404': ('ebonite', .0100), 'j40': ('ebonite', .0120), 'jeep': ('gaine', .0135), 'sov': ('ebonite', .0120), 'mb': ('ebonite', .0135), 'vw': ('ebonite', .0110)}

PREUVES = {'p504': 'brochure Peugeot 504, France 1983', 'p505': 'brochure Peugeot 505, France 1982', 'p404': 'brochure Peugeot 404, Pays-Bas 1973', 'corolla': 'brochure Corolla E70, Suisse 1980', 'datsun': 'brochure Datsun 120Y, Pays-Bas 1976', 'w123': 'photo d’usine, article Hagerty', 'niva': 'brochure Lada 2121, 1978', 'deuxcv': 'brochure Citroën, Allemagne 1981', 'r4': 'légende d’usine, brochure Renault 4 de 1976', 'j40': 'photos Legacy Overland, brochure Japon 1979', 'camion_mb': 'photos de cabines, Logistik heute', 'combi': 'brochure Kombi 80, Brésil', 'pajero': 'brochure Pajero NE, Australie 1987', 'hilux': 'brochure Hilux, Grande-Bretagne 1984'}   # les autres : DÉDUIT, aucune photo trouvée

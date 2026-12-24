#!/usr/bin/env python3
"""Recettes de particules : lit les bibliothèques de Crysis (Libs/Particles/*.xml) et les matériaux de réfraction que l'utilisateur possède, écrit assets/effets/effets.wref et, à côté, effets.dds : l'atlas des images d'origine (boules de feu animées, fumées, étincelles…). Rien de tout cela n'est jamais commité : données du jeu.
Usage : python3 -I outils/effets_crysis.py <dossier des XML> <sortie.wref> [GameData.pak [Textures.pak]]
Sans Textures.pak, ou pour une image absente, la famille de la texture choisit un dessin calculé par fs_particule.sc. L'atlas est monté par ImageMagick.
Lecture d'un paramètre : base, part de hasard, (courbe selon l'âge de l'émetteur), (courbe selon l'âge de la particule) ; une clef s'écrit t,v,drapeaux ; un nombre omis vaut 0 dans une clef, la valeur par défaut ailleurs."""
import sys, re, os, struct, subprocess, tempfile, zipfile, xml.etree.ElementTree as ET

# nom dans le jeu : (bibliothèque, effet de Crysis, charge en kg de TNT à laquelle l'effet d'origine correspond — DÉCLARÉE d'après l'arme de Crysis — ou 0 si l'effet ne suit pas une charge)
EFFETS = {
    'grenade_sol': ('explosions', 'Grenade_SCAR.soil', .1), 'grenade_beton': ('explosions', 'Grenade_SCAR.concrete', .1), 'grenade_metal': ('explosions', 'Grenade_SCAR.metal', .1), 'grenade_eau': ('explosions', 'Grenade_SCAR.water', .1), 'grenade_air': ('explosions', 'grenade_air.explosion', .1),
    'roquette_sol': ('explosions', 'rocket.soil', 7), 'roquette_beton': ('explosions', 'rocket.concrete', 2.5), 'roquette_metal': ('explosions', 'rocket.metal', 2.5), 'roquette_eau': ('explosions', 'rocket.water', 2.5),
    'obus30_sol': ('explosions', 'tank30.soil', .05), 'obus30_beton': ('explosions', 'tank30.concrete', .05), 'obus30_metal': ('explosions', 'tank30.metal', .05), 'flak_air': ('explosions', 'AA_flak.airburst', .3),
    'mortier_sol': ('explosions', 'mortar.soil', 1.5), 'obus_sol': ('explosions', 'mine.harbor_mortars', 7), 'mine_sol': ('explosions', 'mine.soil_explosion', 5), 'claymore': ('explosions', 'mine.claymore', .7), 'c4': ('explosions', 'C4_explosion.c4', 1.5),
    'bombe_moyenne': ('explosions', 'harbor_airstirke.airstrike_medium', 90), 'bombe_lourde': ('explosions', 'harbor_airstirke.airstrike_large', 210), 'impact_sec': ('weapon_fx', 'tank.soil', 0), 'fumigene': ('explosions', 'Smoke_grenade.smoke', 0),
    'char': ('explosions', 'tank_explosion.chinese_tank', 0), 'soute': ('explosions', 'tank_explosion.cookoff', 0), 'camion': ('explosions', 'truck_explosion.chinese_truck', 0), 'jeep': ('explosions', 'jeep_explosion.a', 0), 'voiture': ('explosions', 'CIV_explosion.a', 0), 'helicoptere': ('explosions', 'helicopter_explosion.a', 0), 'avion': ('explosions', 'jet_explosion.explosion', 0), 'bateau': ('explosions', 'hovercraft.explosion', 0), 'reservoir': ('explosions', 'small_fuel_tank.tank', 0),
    'canon': ('muzzleflash', 'Tank.Cannon_tp', 0), 'canon_auto': ('muzzleflash', 'Tank.AAcannon_tp', 0), 'canon_30': ('muzzleflash', 'Tank.apccannon_tp', 0), 'coaxiale': ('muzzleflash', 'MachineGun.coax_tp', 0), 'mitrailleuse_lourde': ('muzzleflash', 'MachineGun.US50cal_tp', 0), 'mitrailleuse_heli': ('muzzleflash', 'MachineGun.heli_tp', 0),
    'depart_missile': ('muzzleflash', 'Rocketlauncher.Sidewinder_tp', 0), 'depart_roquette': ('muzzleflash', 'Rocketlauncher.Hellfire_tp', 0), 'depart_filoguide': ('muzzleflash', 'Rocketlauncher.TOW_tp', 0), 'depart_epaule': ('muzzleflash', 'Rocketlauncher.LAW_tp', 0),
    'fusil': ('muzzleflash', 'AssaultRifle.FY71_tp', 0), 'pistolet': ('muzzleflash', 'Pistol.SOCOM_tp', 0), 'pompe': ('muzzleflash', 'Shotgun.Shotgun_tp', 0), 'precision': ('muzzleflash', 'SniperRifle.DSG_tp', 0), 'mitrailleuse': ('muzzleflash', 'MachineGun.hurricane_tp', 0), 'mitraillette': ('muzzleflash', 'AssaultRifle.SMG_tp', 0), 'lance_grenade': ('muzzleflash', 'AssaultRifle.grenade_tp', 0),
    'sillage_roquette': ('smoke_and_fire', 'weapon_stinger.FFAR', 0), 'sillage_missile': ('smoke_and_fire', 'weapon_stinger.sidewinder', 0), 'sillage_epaule': ('smoke_and_fire', 'weapon_Rocket.Trail', 0), 'sillage_filoguide': ('smoke_and_fire', 'Tank_round.tow', 0),
    'reacteur': ('vehicle_fx', 'US_fighter.exhaust', 0), 'turbine': ('vehicle_fx', 'vehicle_exhaust.chopper_running', 0), 'poussiere_reacteur': ('vehicle_fx', 'vehicles_surface_fx.air_soil_dust', 0), 'eau_souffle': ('vehicle_fx', 'vehicles_surface_fx.air_water_splashes', 0), 'decollage': ('vehicle_fx', 'US_fighter.wheels_liftoff', 0),
    'feu_moyen': ('smoke_and_fire', 'Vehicle_fires.medium', 0), 'feu_grand': ('smoke_and_fire', 'Vehicle_fires.large', 0), 'moteur_blanc': ('smoke_and_fire', 'Jeep.engine_white', 0), 'moteur_noir': ('smoke_and_fire', 'Jeep.engine_black', 0), 'moteur_feu': ('smoke_and_fire', 'Jeep.engine_fire', 0), 'feu_sol': ('smoke_and_fire', 'VS2_Fire.smallfire_base', 0),
}
SORTES = [('ONDE', r'shock_?wave|shock_ring|ring\d|spalsh_impact_ring'), ('MOTTE', r'stone|debris|rock_|dirt_chunk|leaf|leaves|wood_|splinter|paper'), ('ETINCELLE', r'spark|/31\.|incendiary|tracer|cinder|ember'), ('TUYERE', r'exhaust0|exhaust1'), ('BOUCHE', r'glow|flare|muzzle|explosion_add|flash|light|corona|star'), ('FLAMME', r'fire|flame|explo|boom|grenadeexplo'), ('GERBE', r'blast_fall|sand_explosion|splash|water|dirt|snow_sheet|mud'), ('FUMEE', r'.')]
CODE = {'FLAMME': 0, 'FUMEE': 1, 'ETINCELLE': 2, 'BOUCHE': 3, 'ONDE': 4, 'MOTTE': 5, 'GERBE': 6, 'TUYERE': 7}


def decoupe(s, sep):   # coupe hors parenthèses
    o, n, r = '', 0, []
    for c in s:
        n += (c == '(') - (c == ')')
        if c == sep and n == 0: r.append(o); o = ''
        else: o += c
    return r + [o]


def nombre(s, d):
    s = s.strip()
    try: return float(s) if s else d
    except ValueError: return d


def courbe(s):   # « t,v,drapeaux;t,v » → [(t, v)]
    s = s.strip()
    if not s: return []
    s = s[1:-1] if s[0] == '(' else s
    r = []
    for k in s.split(';'):
        q = k.split(','); r.append((nombre(q[0], 0), nombre(q[1], 0) if len(q) > 1 else 0))
    return r[:8]


def valeur(a, nom, defaut):   # base, hasard, courbe d'émetteur, courbe d'âge
    q = decoupe(a.get(nom, ''), ','); q += [''] * (4 - len(q))
    return nombre(q[0], defaut), nombre(q[1], 0), courbe(q[2]), courbe(q[3])


def teinte(a):
    q = decoupe(a.get('Color', ''), ','); q += [''] * (4 - len(q)); c = [1, 1, 1]; v = 0
    t = q[0].strip()
    if t.startswith('('): c = [nombre(x, 1) for x in (t[1:-1].split(',') + ['', '', ''])[:3]]
    elif t: c = [nombre(t, 1)] * 3
    v = nombre(q[1], 0)

    def cles(s):
        s = s.strip()
        if not s: return []
        r = []
        for k in decoupe(s[1:-1], ';'):
            w = decoupe(k, ','); u = w[1].strip() if len(w) > 1 else ''
            r.append((nombre(w[0], 0), [nombre(x, 0) for x in (u[1:-1].split(',') + ['', '', ''])[:3]] if u.startswith('(') else [nombre(u, 0)] * 3))
        return r[:8]
    return c, v, cles(q[2]), cles(q[3])


def triplet(a, nom):
    q = (a.get(nom, '') + ',,').split(','); return [nombre(x, 0) for x in q[:3]]


def plat(cles, n=1): return ' '.join([str(len(cles))] + [' '.join('%g' % x for x in ([t] + (v if n == 3 else [v]))) for t, v in cles])


COTE, MARGE = 4096, 16
IMAGES = {}   # nom d'origine sans extension → rang


def nom_image(t): return re.sub(r'\.\w+$', '', t.lower().replace('\\', '/'))


def atlas(pak, dst):   # des plus hautes aux plus basses, chacune posée au plus bas ; coins multiples de 16 pour quatre réductions sans bavure
    z = zipfile.ZipFile(pak); la = {nom_image(n): n for n in z.namelist() if n.lower().endswith('.dds')}; pieces = []
    with tempfile.TemporaryDirectory() as d:
        for nom, i in IMAGES.items():
            if nom not in la: continue
            b = z.read(la[nom]); h, w = struct.unpack_from('<II', b, 12); f = os.path.join(d, '%d.dds' % i); open(f, 'wb').write(b)
            e = 2 if w * h > 1 << 20 and 'smoke_animated' in nom else 1; pieces.append((h // e, w // e, i, f, b[84:88]))
        pieces.sort(reverse=True); ciel = [0] * (COTE // MARGE); place = {}; cmd = ['convert', '-size', '%dx%d' % (COTE, COTE), 'xc:none', '-compose', 'Copy']
        for h, w, i, f, four in pieces:
            W, H = -(-w // MARGE) * MARGE + MARGE, -(-h // MARGE) * MARGE + MARGE
            n = W // MARGE; y, k = min((max(ciel[k:k + n]), k) for k in range(len(ciel) - n + 1)); x = k * MARGE   # au plus bas, puis à gauche
            assert y + H <= COTE, 'atlas plein'
            ciel[k:k + n] = [y + H] * n
            place[i] = (x, y, w, h); cmd += ['(', f + '[0]', '-resize', '%dx%d!' % (w, h)] + (['-alpha', 'off', '-alpha', 'on'] if four == b'DXT1' else []) + [')', '-geometry', '+%d+%d' % (x, y), '-composite']
        subprocess.run(cmd + ['-define', 'dds:compression=dxt5', '-define', 'dds:mipmaps=4', '-define', 'dds:cluster-fit=false', dst], check=True)
    return place


def ligne(q, parent, refr):
    p = q.find('Params'); a = p.attrib if p is not None else {}
    vrai = lambda k: a.get(k, '') in ('true', '1')
    tex = a.get('Texture', '').lower(); geo = a.get('Geometry', '').lower(); mat = os.path.basename(a.get('Material', '')).lower().replace('.mtl', '')
    flou = refr.get(mat, 0) if mat.startswith('refraction') else 0
    sorte = 'MOTTE' if geo else next(s for s, r in SORTES if re.search(r, os.path.basename(tex.replace('grenadeexplo1/', 'grenadeexplo1_').replace('fire/', 'fire_')) if tex else 'glow'))
    alpha = valeur(a, 'Alpha', 1); taille = valeur(a, 'Size', 1)
    if geo: taille = (.22 if 'vehicles' in geo else .07, taille[1], taille[2], taille[3])   # objet 3D d'origine : sa taille est un facteur d'échelle ; demi-taille DÉCLARÉE
    elif 'stones' in tex and len(sys.argv) < 5: taille = (taille[0] * .35,) + taille[1:]   # la pierre n'occupe qu'une part de l'image, DÉCLARÉ
    muet = (not tex and not geo) or alpha[0] == 0 or a.get('Enabled') in ('0', 'false') or a.get('ForceGeneration') is not None or taille[0] <= .011
    if muet and not list(q.findall('Childs/Particles')) and nombre(decoupe(a.get('LightSourceIntensity', '0'), ',')[0], 0) <= 0: return None
    vie = valeur(a, 'ParticleLifeTime', 1); em = valeur(a, 'EmitterLifeTime', 0); c, cv, ce, cp = teinte(a)
    T = [(r'exhaust02|blue', (.42, .55, 1)), (r'exhaust', (1, .62, .32)), (r'black', (.13, .125, .12)), (r'brown', (.42, .33, .25)), (r'blast_fall_ice|snow|water|splash|foam', (.92, .95, .97)), (r'dirt|blast_fall|stone', (.50, .41, .31)), (r'dust|sand', (.78, .68, .52)), (r'gren2|grey|clouda', (.55, .54, .52))]   # teinte propre de l'image d'origine, DÉCLARÉE à l'œil
    k = next((v for r, v in T if re.search(r, os.path.basename(tex))), (1, 1, 1)) if tex and len(sys.argv) < 5 and sorte not in ('FLAMME', 'BOUCHE', 'ETINCELLE') else (1, 1, 1); c = [a_ * b_ for a_, b_ in zip(c, k)]
    drap = sum(1 << i for i, b in enumerate([vrai('SecondGeneration'), vrai('Continuous'), a.get('BlendType') == 'Additive' or a.get('BlendType') == 'ColorBased', muet, a.get('Facing') == 'Velocity', vrai('FocusGravityDir'), vrai('CollideTerrain') or vrai('CollideStaticObjects'), vrai('MoveRelEmitter') or vrai('BindToEmitter'), vrai('SpawnOnParentCollision'), 'metal' in q.get('Name', '').lower() or 'vehicles' in geo, bool(re.search('ground|dust|dirt|soil|sand', q.get('Name', '').lower()))]) if b)
    o = [str(parent), str(drap), str(CODE[sorte]), '%g' % flou]
    for nom, d in (('Count', 1), ('EmitterLifeTime', 0), ('SpawnDelay', 0), ('ParticleLifeTime', 1), ('Alpha', 1), ('Size', 1), ('Stretch', 0), ('Speed', 0), ('AirResistance', 0), ('GravityScale', 0), ('FocusAngle', 0), ('EmitAngle', 0)):
        v = taille if nom == 'Size' else valeur(a, nom, d); o += ['%g %g' % v[:2], plat(v[2]), plat(v[3])]
    o += [' '.join('%g' % x for x in c + [cv]), plat(ce, 3), plat(cp, 3)]
    o += ['%g' % nombre(a.get('FocusAzimuth', '').split(',')[0], 0)] + ['%g' % x for x in triplet(a, 'PositionOffset') + triplet(a, 'RandomOffset')]
    o += ['%g' % nombre(a.get(k, '').split(',')[0], 0) for k in ('PosRandomOffset', 'InheritVelocity', 'EmissiveLighting', 'EmissiveHDRDynamic', 'LightSourceIntensity', 'LightSourceRadius', 'TailLength')] + ['%g' % (abs(triplet(a, 'RandomRotationRate')[2]) or abs(triplet(a, 'RotationRate')[2]))]
    im = IMAGES.setdefault(nom_image(tex), len(IMAGES)) if tex and not geo and not flou and sorte != 'TUYERE' and not re.search(r'/glow(1|_light|_tiled)?(\.|$)', nom_image(tex)) else -1; p = (a.get('TextureTiling', '') + ',' * 7).split(',')   # la flamme de tuyère (dont l’image est un anneau vu de dos) et un simple dégradé lumineux sont calculés : la compression le marquerait de points ; puis colonnes, rangées, première case, variantes, images animées, images par seconde (0 : sur la vie), en boucle
    o += [str(im)] + ['%g' % x for x in (nombre(p[0], 1), nombre(p[1], 1), nombre(p[2], 0), max(1, nombre(p[3], 1)), max(1, nombre(p[4], 1)), nombre(p[5], 0), 1 if p[6] == 'true' else 0, valeur(a, 'DiffuseLighting', 1)[0], {'Additive': 1, 'ColorBased': 2}.get(a.get('BlendType'), 0))]
    return ' '.join(o)


def main():
    src, dst = sys.argv[1:3]; refr = {}
    if len(sys.argv) > 3:
        z = zipfile.ZipFile(sys.argv[3])
        for n in z.namelist():
            m = re.match(r'materials/particle/(refraction\w*)\.mtl$', n, re.I)
            if m: g = re.search(rb'RefrBumpScale="([\d.eE+-]+)"', z.read(n)); refr[m[1].lower()] = float(g[1]) if g else 1.0
    biblio = {}; L = []; manque = []
    for nom, (lib, eff, tnt) in EFFETS.items():
        if lib not in biblio:
            p = os.path.join(src, 'Libs__Particles__%s.xml' % lib); biblio[lib] = {q.get('Name', '').lower(): q for q in ET.parse(p).getroot().iter('Particles')}
        q = biblio[lib].get(eff.lower())
        if q is None: manque.append(eff); continue
        E = []

        def parcourt(q, parent):
            l = ligne(q, parent, refr)
            if l is None: return
            E.append(l); moi = len(E) - 1
            for f in q.findall('Childs/Particles'): parcourt(f, moi)
        parcourt(q, -1)
        if nom == 'reacteur':   # l'air chaud sort même sans postcombustion
            chaud = [l.split(' ') for l in E if l.split(' ')[3] != '0']; L.append('E air_chaud 0 %d' % len(chaud)); L += [' '.join(['-1', str(int(l[1]) & ~1)] + l[2:]) for l in chaud]
        L.append('E %s %g %d' % (nom, tnt, len(E))); L += E
    pose = atlas(sys.argv[4], os.path.splitext(dst)[0] + '.dds') if len(sys.argv) > 4 else {}; L = ['WREF 2', 'I %d %d' % (len(IMAGES), COTE)] + ['%d %d %d %d' % pose.get(i, (0, 0, 0, 0)) for i in range(len(IMAGES))] + L
    os.makedirs(os.path.dirname(os.path.abspath(dst)), exist_ok=True); open(dst, 'w').write('\n'.join(L) + '\n')
    print(len(EFFETS) - len(manque), 'effets,', sum(1 for l in L if l[0] not in 'EWI') - len(IMAGES), 'émetteurs,', len(pose), 'images sur', len(IMAGES), '; réfractions', len(refr), '; absents :', manque or 'aucun')


main()

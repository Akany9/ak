"""Effets de Just Cause 4 → assets/effets/effets.wref (recettes) et effets.dds (planche BC7). Hors ligne, jamais livré ; rien de ce qu'il écrit n'est versionné.
usage : effets_jc4.py <dossier des fichiers extraits> [assets]      (fichiers à plat : chemin d'origine, « / » → « __ »)
EXTRAIT : tout ce qui vient des .vfxc (format nommé), des .effc (format compilé : place des grandeurs MESURÉE en comparant les 47 effets livrés dans les deux formats), des .ddsc et des .wtunec.
DÉCLARÉ : quelle recette sert à quelle munition, et l'équivalent TNT qui la met à l'échelle (EFFETS)."""
import glob, math, os, re, struct, sys, io
import numpy as np
F = sys.argv[1]; SORTIE = (sys.argv[2] if len(sys.argv) > 2 else os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'assets')) + '/effets'
W = 'effects/jc_weapons/'; D = 'effects/destruction/'; V = 'effects/jc_vehicles/'; G = W + 'hand_grenade/hg_explosion_'; P = W + 'planted_explosive/plant_explosion_'; T = W + 'tank_explosive/tank_explosive_'; R = W + 'rpg_launcher/rpg_explosion_'; M = W + 'muzzle_flash/'
# nom du jeu : (kg de TNT de la recette telle quelle, axe, fichiers) ; axe : 0 la verticale de l'effet suit la direction donnée, 1 son avant (−z), 2 son arrière (+z)
EFFETS = {
 'grenade_sol': (.1, 0, [G + 'dirt.effc']), 'grenade_beton': (.1, 0, [G + 'concrete.effc']), 'grenade_metal': (.1, 0, [G + 'metal.vfxc']), 'grenade_eau': (.1, 0, [G + 'water.effc']), 'grenade_air': (.1, 0, [G + 'air.vfxc']), 'grenade_herbe': (.1, 0, [G + 'grass.effc']),
 'roquette_sol': (2.5, 0, [R + 'dirt.vfxc']), 'roquette_beton': (2.5, 0, [R + 'default.vfxc']), 'roquette_metal': (2.5, 0, [R + 'metal.vfxc']), 'roquette_eau': (2.5, 0, [R + 'water.vfxc']),
 'obus_sol': (7, 0, [T + 'dirt.vfxc']), 'obus_beton': (7, 0, [T + 'concrete.vfxc']), 'obus_metal': (7, 0, [T + 'metal.vfxc']), 'mine_sol': (5, 0, [P + 'dirt.effc']), 'claymore': (1.2, 0, [P + 'dirt.effc']), 'c4': (1.5, 0, [P + 'concrete.effc']), 'flak_air': (.8, 0, [P + 'air.vfxc']),
 'missile': (12, 0, [W + 'missile/missile_explosion_default.vfxc']), 'missile_eau': (12, 0, [W + 'missile/missile_explosion_water.vfxc']), 'bombe_moyenne': (40, 0, [D + 'explosion_base_missile.vfxc', T + 'dirt.vfxc', D + 'fuel/explosion_fuel_l_postfx.effc']), 'bombe_lourde': (120, 0, [D + 'fuel/explosion_fuel_xl_01.vfxc', P + 'dirt.effc', D + 'fuel/explosion_fuel_xl_postfx.effc']), 'bombe_eau': (90, 0, [W + 'bomber/bomber_explosion_water.vfxc']),
 'char': (0, 0, [V + 'damage/exp_car_01.vfxc', D + 'propane/explosion_propane_m_01.vfxc', D + 'propane/explosion_propane_m_postfx.effc']), 'camion': (0, 0, [V + 'damage/exp_car_01.vfxc', D + 'fuel/explosion_fuel_l_01.vfxc', D + 'fuel/explosion_fuel_l_postfx.effc']), 'voiture': (0, 0, [V + 'damage/exp_car_01.vfxc', V + 'damage/exp_car_01_postfx.effc']),
 'helicoptere': (0, 0, [V + 'damage/exp_helicopter_assault.vfxc', V + 'damage/exp_helicopter_assault_postfx.effc']), 'avion': (0, 0, [V + 'damage/exp_plane_02.vfxc', D + 'fuel/explosion_fuel_l_postfx.effc']), 'bateau': (0, 0, [V + 'damage/exp_boat_01.vfxc', D + 'fuel/explosion_fuel_l_postfx.effc']), 'reservoir': (0, 0, [D + 'fuel/explosion_fuel_medium_01.vfxc', D + 'fuel/explosion_fuel_medium_postfx.effc']),
 'fusil': (0, 1, [M + 'rico_rifle_muzzleflash.effc', M + 'rico_smg_muzzleflash.effc']), 'pistolet': (0, 1, [M + 'rico_smg_muzzleflash.effc']), 'mitraillette': (0, 1, [M + 'rico_smg_muzzleflash.effc']), 'pompe': (0, 1, [M + 'rico_shotgun_muzzleflash.effc']), 'precision': (0, 1, [M + 'rico_sniper_muzzleflash.effc']), 'mitrailleuse': (0, 1, [M + 'rico_minigun_muzzleflash.effc']), 'lance_grenade': (0, 1, [M + 'rico_grenade_launcher_muzzleflash.effc']), 'depart_epaule': (0, 1, [M + 'rico_rpg_muzzleflash.effc']),
 'mitrailleuse_lourde': (0, 1, [M + 'rico_50cal_muzzleflash.effc']), 'coaxiale': (0, 1, [M + 'ai_minigun_muzzleflash.effc']), 'mitrailleuse_heli': (0, 1, [M + 'helicopter_minigun_muzzleflash.effc']), 'canon_auto': (0, 1, [M + 'aa_gun_muzzleflash.effc']), 'canon': (0, 1, [W + 'defense_cannon/defense_cannon_muzzle.vfxc']), 'depart_missile': (0, 1, [M + 'turret_missile_muzzleflash.effc']), 'depart_helico': (0, 1, [W + 'missile/missile_launch_helicopter.effc']), 'mortier': (0, 1, [M + 'rico_m176_stupka_muzzleflash.effc']),
 'sillage_roquette': (0, 2, [W + 'rpg_launcher/rpg_trail.vfxc']), 'sillage_missile': (0, 2, [W + 'missile/missile_trail_sm.vfxc']),
 'reacteur': (0, 2, [V + 'exhaust/jet_exhaust_base_micro.vfxc']), 'turbine': (0, 2, [V + 'exhaust/helicopter_base.effc']), 'helice': (0, 2, [V + 'exhaust/prop_plane_base.vfxc']), 'eau_souffle': (0, 0, [V + 'traversal_air/rotor_wash_water.effc']), 'poussiere_reacteur': (0, 0, [V + 'wheels/trail/dust_trail_dirt.vfxc']),
 'moteur_feu': (0, 0, [V + 'damage/dmg_fire_engine.vfxc']), 'moteur_blanc': (0, 0, [V + 'damage/dmg_smoke_engine.vfxc']), 'moteur_noir': (0, 0, [V + 'damage/dmg_smoke_engine_heavy_helicopter.vfxc']), 'feu_moyen': (0, 0, ['effects/fire/generic_fire_spherical_2m.vfxc']), 'feu_grand': (0, 0, ['effects/world_at_war/waw_wreck_fire_01.vfxc']), 'feu_sol': (0, 0, ['effects/fire/generic_fire_02.vfxc']), 'fumigene': (0, 0, ['effects/smoke/smoke_generic_01.vfxc']), 'trainee': (0, 0, ['effects/trails/car_explode_trail_01_sm.vfxc']), 'impact_sec': (0, 0, [V + 'damage/dmg_break_smoke.vfxc']),
}

def h32(t):   # lookup3, le nom des fichiers et des types
  k = t.encode(); m = 0xffffffff; n = len(k); a = b = c = (0xdeadbeef + n) & m; o = 0; r = lambda x, s: ((x << s) | (x >> (32 - s))) & m; w = lambda q: int.from_bytes(k[q:q + 4].ljust(4, b'\0'), 'little')
  while n > 12:
    a = (a + w(o)) & m; b = (b + w(o + 4)) & m; c = (c + w(o + 8)) & m
    a = (a - c) & m ^ r(c, 4); c = (c + b) & m; b = (b - a) & m ^ r(a, 6); a = (a + c) & m; c = (c - b) & m ^ r(b, 8); b = (b + a) & m; a = (a - c) & m ^ r(c, 16); c = (c + b) & m; b = (b - a) & m ^ r(a, 19); a = (a + c) & m; c = (c - b) & m ^ r(b, 4); b = (b + a) & m; o += 12; n -= 12
  if not n: return c
  a = (a + w(o)) & m; b = (b + w(o + 4)) & m; c = (c + w(o + 8)) & m
  c = ((c ^ b) - r(b, 14)) & m; a = ((a ^ c) - r(c, 11)) & m; b = ((b ^ a) - r(a, 25)) & m; c = ((c ^ b) - r(b, 16)) & m; a = ((a ^ c) - r(c, 4)) & m; b = ((b ^ a) - r(a, 14)) & m; return ((c ^ b) - r(b, 24)) & m

class ADF:   # conteneur 4 de l'Avalanche Engine : les types sont décrits dans le fichier
  SCAL = {0x0ca2821d: '<B', 0x580d0a62: '<b', 0x86d152bd: '<H', 0xd13fcf93: '<h', 0x075e4e4f: '<I', 0x192fe633: '<i', 0x7515a207: '<f', 0xa139e01f: '<Q', 0xaf41354f: '<q', 0xc609f663: '<d'}
  def __init__(s, b):
    s.b = b; q = struct.unpack_from('<4s11I', b, 0); ni, oi, nt, ot, nh, oh, nn, on = q[2:10]; o = on + nn; s.noms = []; s.T = {}; s.h = {}
    for l in b[on:on + nn]: s.noms.append(b[o:o + l].decode('latin1')); o += l + 1
    o = oh
    for _ in range(nh): e = b.index(b'\0', o); s.h[struct.unpack_from('<I', b, e + 1)[0]] = b[o:e].decode('latin1'); o = e + 9
    o = ot
    for _ in range(nt):
      k, sz, al, h, n, fl, sub, _, cnt = struct.unpack_from('<IIIIQIIII', b, o); o += 40; t = dict(k=k, sz=sz, n=s.noms[n], sub=sub, cnt=cnt, m=[]); s.T[h] = t
      for _ in range(cnt if k == 1 else 0): n2, th, _, of, _, _ = struct.unpack_from('<QIIIIQ', b, o); o += 32; t['m'].append((s.noms[n2], th, of & 0xffffff))
      if k == 8: o += 12 * cnt
    _, s.th, s.base, _, _ = struct.unpack_from('<IIIIQ', b, oi)
  def taille(s, h): return struct.calcsize(s.SCAL[h]) if h in s.SCAL else 16 if h == 3741223149 else s.T[h]['sz']
  def lire(s, h, o):
    u = lambda f: struct.unpack_from(f, s.b, s.base + o)
    if h in s.SCAL: return u(s.SCAL[h])[0]
    if h == 3741223149: q, t = u('<QI'); return None if not t or t not in s.T else dict(s.lire(t, q & 0xffffffff), _=s.T[t]['n'])
    t = s.T[h]; k = t['k']
    if k == 1: return {n: s.lire(th, o + of) for n, th, of in t['m']}
    if k == 3: q, n = u('<QI'); q &= 0xffffffff; e = s.taille(t['sub']) if n else 0; return [s.lire(t['sub'], q + i * e) for i in range(n)]
    if k == 4: e = s.taille(t['sub']); return [s.lire(t['sub'], o + i * e) for i in range(t['cnt'] or t['sz'] // e)]
    if k == 9: v = u('<I')[0]; return s.h.get(v, v)
    return u({1: '<B', 2: '<H', 4: '<I', 8: '<Q'}[t['sz']])[0] if k in (2, 7, 8) else None
  def racine(s): return s.lire(s.th, 0)
def ouvrir(n):
  p = F + '/' + n.replace('/', '__'); return ADF(open(p, 'rb').read()) if os.path.exists(p) else None

NOMS = {h32(x[:-5].replace('__', '/') + '.ddsc'): x[:-5].replace('__', '/') + '.ddsc' for x in os.listdir(F) if x.endswith('.ddsc')}
GRILLE = {}   # planche → (colonnes, rangs) : écrit dans chaque .effc qui l'emploie, sinon dans son nom
# ---- émetteur commun aux deux formats. Courbes : valeurs régulièrement espacées sur la vie de l'émetteur (NE premières) ou de la particule
NE = 'debit debitH vie vieH taille tailleH eclat eclatH opac opacH angle angleH rot rotH vn vnH rayon rayonH lacet lacetH site siteH vx vxH vy vyH vz vzH herite px py pz haut hautH'.split()
NP = 'pTaille pR pG pB pI pOpac pPoids pAir etire sx sy ox oy ajout refr emis ips'.split()
NC = 'r g b ax ay az axH ayH azH hdr pres presF loin loinF fondu relief contre seuil eclatE rebond'.split()
UN = {'pTaille', 'pR', 'pG', 'pB', 'pI', 'pOpac', 'sx', 'sy', 'debit', 'vie', 'taille', 'eclat', 'opac', 'r', 'g', 'b', 'hdr', 'presF', 'loinF'}
def neuf(): return dict({k: [1. if k in UN else 0.] for k in NE + NP + NC}, parent=-1, drap=0, face=0, fondu_=0, forme=0, image=None, i0=0, i1=0, fin=0, reprise=0, debut=0., duree=.1, maxi=1, retour=[], rampe=0)
BOUCLE, LOCAL, REFRACTION, EMISSIF, CHOC, MUET, IPS_VIE, FONDU, VERS_VITESSE, AIR_AGE, EROSION = (1 << i for i in range(11))

def vfxc(n):
  a = ouvrir(n); r = a.racine(); L = []; par = [0 if h == 405340991 else 1 if h == 1714665427 else -1 for h in r['NamedParameters']]   # 405340991 : vitesse en m/s ; 1714665427 : gaz de 0 à 1 (DÉDUIT des seuils 0-75 et 0-1 des tuyères)
  def ajouter(e, parent):
    s = e['SplineData']; x = neuf(); L.append(x); moi = len(L) - 1
    def c(v): n_ = int(v['NumSegments']); i = int(v['Idx_Or_Val']); return [v['Idx_Or_Val']] if n_ == 0 else s[i:i + n_ + 1]
    def mets(*q):
      for k, v in q: x[k] = c(v) if isinstance(v, dict) else [float(v)]
    xyz = lambda v, *k: mets(*zip(k, (v['X'], v['Y'], v['Z'])))
    f = e['Flags']; x.update(parent=parent, face=e['Facing'], fondu_=e['TrimBlendMode'], image=e['AlbedoTextureHash'], i0=e['AnimationStartFrameMin'], i1=e['AnimationStartFrameMax'], fin=e['AnimationEndFrame'], reprise=e['AnimationRestartFrame'], debut=e['EmitterStartTime'], duree=e['EmitterLifetime'], maxi=e['MaxParticles'])
    x['drap'] = (f >> 1 & 1) * BOUCLE | (f >> 4 & 1) * LOCAL | (f >> 6 & 1) * REFRACTION | (f >> 8 & 1) * EMISSIF | (f >> 9 & 1) * MUET | (f >> 11 & 1) * VERS_VITESSE | (f >> 7 & 1) * EROSION | bool(e['LockFPSToLifetime']) * IPS_VIE | bool(e['BlendTextureFrames']) * FONDU; x['rampe'] = e['EmissiveGradientTextureHash'] if f >> 8 & 1 else 0
    mets(('debit', e['EmitRate']), ('vie', e['ParticleLifetime']), ('vieH', e['ParticleLifetimeSpread']), ('taille', e['InitialSize']), ('tailleH', e['InitialSizeSpread']), ('eclat', e['InitialBrightness']), ('eclatH', e['InitialBrightnessSpread']), ('opac', e['InitialOpacity']), ('opacH', e['InitialOpacitySpread']), ('angle', e['InitialRotation']), ('angleH', e['InitialRotationSpread']), ('rot', e['InitialAngularVelocity']), ('rotH', e['InitialAngularVelocitySpread']), ('etire', e['VelocityStretch']), ('sx', e['SizeMultiplier']['X']), ('sy', e['SizeMultiplier']['Y']), ('ox', e['ParticleOffset']['X']), ('oy', e['ParticleOffset']['Y']), ('ajout', e['Additivity']), ('refr', e['RefractionStrength']), ('emis', e['EmissiveInputScale'] if f >> 8 & 1 else e['ErosionThreshold']), ('ips', e['AnimationFPS']), ('hdr', e['HDRScale']), ('pres', e['NearFadeStart']), ('presF', e['NearFadeRangeRcp']), ('loin', e['FarFadeStart']), ('loinF', e['FarFadeRangeRcp']), ('fondu', e['DepthFade']), ('relief', e['NormalsOutwardBend']), ('contre', e['Backlighting']), ('seuil', e['EmissiveThreshold']), ('eclatE', e['EmissiveBrightness']))
    xyz(e['InitialColor'], 'r', 'g', 'b'); xyz(e['InitialVelocity'], 'vx', 'vy', 'vz'); xyz(e['InitialVelocitySpread'], 'vxH', 'vyH', 'vzH'); x['taille'] = [v * (c(e['SizeScale'])[0] if isinstance(e['SizeScale'], dict) else e['SizeScale']) for v in x['taille']]
    q = e['EmissionShape']
    if q:
      x['forme'] = {'Sphere': 0, 'Cylinder': 1, 'Box': 2}.get(q['_'][17:], 0); mets(('vn', q['InitialNormalVelocity']), ('vnH', q['InitialNormalVelocitySpread']))
      if x['forme'] < 2 and 'Radius' in q: mets(('rayon', q['Radius']), ('rayonH', q['RadiusSpread']), ('lacet', q['Yaw']), ('lacetH', q['YawSpread']))
      if x['forme'] == 0 and 'Pitch' in q: mets(('site', q['Pitch']), ('siteH', q['PitchSpread']))
      if x['forme'] == 1: mets(('haut', q['Height']), ('hautH', q.get('HeightSpread', 0)))
      if x['forme'] == 2: b, h = q['BoxSize'], q['BoxSizeSpread']; mets(('rayon', b['X']), ('rayonH', h['X']), ('haut', b['Y']), ('hautH', h['Y']), ('site', b['Z']), ('siteH', h['Z']))
    for m in e['ParticleModifiers']:
      if not m: continue
      t = m['_'][21:]
      if t == 'Common': xyz(m['Color'], 'pR', 'pG', 'pB'); mets(('pTaille', m['Size']), ('pI', m['ColorIntensity']), ('pOpac', m['Opacity']), ('pPoids', m['Gravity']))
      elif t == 'Damping': mets(('pAir', m['Strength'])); x['drap'] |= AIR_AGE * bool(m['UseEmitterLifetime'])
      elif t == 'LocalOffset': xyz(m['Position'], 'px', 'py', 'pz'); xyz(m['Rotation'], 'ax', 'ay', 'az')
      elif t == 'InheritVelocityEmitter': mets(('herite', m['Multiplier']))
      elif t == 'DepthCollision': x['drap'] |= CHOC; mets(('rebond', m['BounceAmount']))
      elif t == 'EmitterFeedback' and m['ParameterIndex'] < len(par) and par[m['ParameterIndex']] >= 0 and not m['GlobalVariable']: x['retour'].append((m['ChangeValue'], par[m['ParameterIndex']], m['MinIn'], m['MaxIn'], m['MinOut'], m['MaxOut']))
      elif t == 'VariableDisableEmitter' and not (c(m['Min'])[0] <= 0 <= c(m['Max'])[0]) == bool(m['EnabledInRange']) and (m['ParameterIndex'] >= len(par) or par[m['ParameterIndex']] < 0): x['drap'] |= MUET   # condition que le jeu ne fournit pas : elle vaut 0
    for k in e['Trail']['Emitters'] or []: ajouter(k, moi)
  for e in r['Emitters']: ajouter(e, -1)
  return L, dict(secousse=[], ecran=[], lumiere=[])

def bezier(T, nb):   # courbe compilée : tronçons cubiques, points de contrôle en 64es
  o = []
  for i in range(nb):
    u = i / (nb - 1); t = next((t for t in T if u <= t[1] + 1e-6), T[-1]); k = min(1, max(0, (u - t[0]) / max(1e-6, t[1] - t[0]))); a, b, c, d = t[2]; o.append(((1 - k) ** 3 * a + 3 * (1 - k) ** 2 * k * b + 3 * (1 - k) * k * k * c + k ** 3 * d) / 64)
  return o
def effc(n, seulementCamera=False):
  a = ouvrir(n); r = a.racine(); r = r.get('EffectRTSystem', r); P = r['Params']; TL = r['Timelines']; L = []; cam = dict(secousse=[], ecran=[], lumiere=[]); f = lambda i: P[i & 0x7fff] if (i & 0x7fff) < len(P) else 0.
  def tl(i, nb, comp=0): return bezier([(t['StartX'][comp], t['EndX'][comp] or 1, [v - 256 if v > 127 else v for v in t['ControlPointsY'][4 * comp:4 * comp + 4]]) for t in TL[i:i + nb]], 13)
  def conn(p): return {c & 0xffff: tl(c >> 16 & 0x7ff, c >> 27) for c in p['TimelineConnections'] if c >> 27 and (c >> 16 & 0x7ff) + (c >> 27) <= len(TL)}
  for t in r['EmitterTemplates']:
    p = [f(i) for i in t['EmitterParams']]; p += [0.] * (43 - len(p)); deb = f(t['StartTime'] & 0xffff); dur = f(t['EmitterLifetimeIndex'] & 0xffff); E = [[v] for v in p]; C = t['EmitterTimelineConnections']
    for i in range(0, len(C) - 1, 3):
      ix, nb = C[i] & 0xffff, C[i] >> 16
      if nb and ix + nb <= len(TL):
        for k, q in enumerate(x for w in C[i + 1:i + 3] for x in (w >> 16, w & 0xffff)):
          if q < len(p): E[q] = [p[q] * v for v in tl(ix, nb, k)]
    for k in t['AliveInstantiators']:
      I = r['Instantiators'][k]; h = I['TypeHash']; q = [f(i) for i in I['Parameters']['FloatParamIndices']]; J = I['Parameters']['Int32Params']; K = conn(I['Parameters'])
      if h == 522936798: cam['secousse'].append([deb, dur] + q[:6]); continue
      if h == 596852081: cam['ecran'].append([deb, dur] + q[1:5] + [q[13], q[14], q[24]] + K.get(4, [1.] * 13)); continue
      if h == 2199516487: cam['lumiere'].append([deb, p[2], q[0], q[1] * p[20], q[2] * p[22], q[3] * p[24], q[4] * max(1, p[28])] + K.get(4, [1.] * 13)); continue
      if seulementCamera or h in (1562615418, 1338734832, 2639527258) or not I['RenderInfos'] or len(q) < 28: continue
      D_ = I['RenderInfos'][0]['RenderBlockData']; img = D_[0] if D_ else 0; img = h32(img) if isinstance(img, str) else img
      if len(D_) < 28 or not isinstance(D_[17], int): continue
      x = neuf(); L.append(x); fl = D_[17]; reel = lambda i: struct.unpack('<f', struct.pack('<I', D_[i] & 0xffffffff))[0] if isinstance(D_[i], int) else 0.
      x.update(image=img, face={1: 4, 2: 5, 3: 6, 5: 1, 6: 6}.get(J[14], 2 if J[12] else 0), fondu_=(1 if fl & 1 else 4 if fl & 2 else 2) | (8 if fl & 0x40 else 0), debut=deb, duree=dur, maxi=t['MaxParticles'], fin=J[4] - 1, i1=J[4] - 1 if q[16] == 0 and J[1] == 0 or J[1] == 2 else 0, reprise=0 if J[1] == 2 or J[10] == 0 else J[4] - 1)
      if q[16] <= 1.01 and J[4] > 1 and J[1] == 2: x['drap'] |= IPS_VIE; x['i1'] = 0   # 1 image/s sur 64 images : la planche est étalée sur la vie, comme les mêmes fumées des .vfxc (LockFPSToLifetime)
      x['drap'] |= (fl >> 1 & 1) * REFRACTION | (fl >> 6 & 1) * FONDU | 0
      if J[14] == 0 and J[12]: x['drap'] |= VERS_VITESSE
      for i, nm in enumerate(['debit', 'debitH', 'vie', 'vieH', 'taille', 'tailleH', 'vn', 'vnH', None, None, None, None, 'angle', 'angleH', None, None, None, None, 'rot', 'rotH', None, None, None, None, None, None, 'opac', 'opacH', 'eclat', 'eclatH', 'vx', 'vxH', 'vy', 'vyH', 'vz', 'vzH', 'herite', 'rayon', 'rayonH', 'lacet', 'lacetH', 'site', 'siteH']):
        if nm: x[nm] = E[i]
      x['ax'], x['ay'], x['axH'], x['ayH'] = [p[8]], [p[10]], [p[9]], [p[11]]; x['r'], x['g'], x['b'] = [p[20]], [p[22]], [p[24]]
      GRILLE[img] = (round(1 / max(q[14], 1e-3)), round(1 / max(q[15], 1e-3))); s = lambda i, base: [base * v for v in K[i]] if i in K else [base]
      x.update(refr=s(1, q[1]) if fl & 2 else [0.], ajout=[1.] if fl & 1 else [0.], ips=s(16, q[16]), etire=s(17, q[17]), sx=s(18, q[18]), sy=s(19, q[19]), ox=s(20, q[20]), oy=s(21, q[21]), loin=[q[6]], loinF=[q[7]], pres=[q[8]], presF=[q[9]], relief=[q[24]], hdr=[reel(7) or 1.], fondu=[.5])
      if isinstance(D_[27], str) or D_[27] not in (0, 0xdeadbeef): x['drap'] |= EMISSIF; x['rampe'] = h32(D_[27]) if isinstance(D_[27], str) else D_[27]; x['eclatE'] = [reel(25)]; x['emis'] = s(28, q[28])
      for m in t['ParticleModifiers']:
        m = r['Modifiers'][m]; g = [f(i) for i in m['Parameters']['FloatParamIndices']]; K2 = conn(m['Parameters']); s2 = lambda i: [g[i] * v for v in K2[i]] if i in K2 else [g[i]]; h = m['TypeHash']
        if h == 162311680: x['pTaille'] = s2(0)
        elif h in (70349614, 2059111585): x['pR'], x['pG'], x['pB'], x['pOpac'], x['pI'] = (s2(i) for i in range(5))
        elif h == 817151873: x['pPoids'] = s2(0)
        elif h == 3266250652: x['pAir'] = [-v for v in s2(0)]; x['drap'] |= AIR_AGE * bool(m['Parameters']['Int32Params'][:1] == [1])
        elif h == 3793416313: x['drap'] |= CHOC; x['rebond'] = [g[3]]
  return L, cam

# ---- images : les blocs BC7 du jeu sont recopiés tels quels, sans recompression ; ce qui n'est pas en BC7 est encodé ici (mode 6)
def ddsc(n):
  b = open(F + '/' + n.replace('/', '__'), 'rb').read(); _, _, _, f, w, h = struct.unpack_from('<HBBIHH', b, 4); return f, w, h, b[128:]
def bc7(px):   # RGBA float 0-255, côtés multiples de 4
  h, w = px.shape[:2]; B = px.reshape(h // 4, 4, w // 4, 4, 4).transpose(0, 2, 1, 3, 4).reshape(-1, 16, 4); lo, hi = B.min(1), B.max(1); d = hi - lo; axe = d.argmax(1); I = np.arange(len(B)); sens = np.where(np.einsum('nij,ni->nj', B - B.mean(1, keepdims=True), (B - B.mean(1, keepdims=True))[I, :, axe]) < 0, True, False); a, b = np.where(sens, hi, lo), np.where(sens, lo, hi)
  qa, qb = np.clip(np.round((a - 1) / 2), 0, 127).astype(int), np.clip(np.round(b / 2), 0, 127).astype(int); A, C = qa * 2 + 1, qb * 2 + 0; v = (C - A).astype(float); t = np.einsum('nij,nj->ni', B - A[:, None], v) / np.maximum(1, (v * v).sum(1))[:, None]; ix = np.clip(np.round(t * 15), 0, 15).astype(int); inv = ix[:, 0] > 7; ix[inv] = 15 - ix[inv]; pa, pb = np.where(inv, 0, 1), np.where(inv, 1, 0); qa[inv], qb[inv] = qb[inv].copy(), qa[inv].copy(); s = bytearray()
  for n in range(len(B)):
    k = 64; o = 7
    for c in range(4): k |= int(qa[n, c]) << o | int(qb[n, c]) << (o + 7); o += 14
    k |= int(pa[n]) << 63 | int(pb[n]) << 64; o = 65; k |= int(ix[n, 0]) << o; o += 3
    for i in range(1, 16): k |= int(ix[n, i]) << o; o += 4
    s += k.to_bytes(16, 'little')
  return bytes(s)
def decoder(f, w, h, b):
  from PIL import Image
  t = b'DDS ' + struct.pack('<7I', 124, 0x1007, h, w, w * h, 0, 1) + b'\0' * 44 + struct.pack('<2I4s5I', 32, 4, b'DX10', 0, 0, 0, 0, 0) + struct.pack('<5I', 0x1000, 0, 0, 0, 0) + struct.pack('<5I', f, 3, 0, 1, 0); return np.asarray(Image.open(io.BytesIO(t + b)).convert('RGBA')).astype(float)
def niveaux(n, nb):   # blocs BC7 par niveau, (rangs, colonnes, 16)
  f, w, h, b = ddsc(n); o = []; q = 0; taille = {71: 8, 72: 8, 80: 8, 81: 8}.get(f, 16)
  while max(w, h) > 2048 or min(w, h) < 16: q += ((w + 3) // 4) * ((h + 3) // 4) * taille; w //= 2; h //= 2
  if f in (98, 99) and w % 32 == 0 and h % 32 == 0:
    for k in range(nb): bw, bh = (w >> k) // 4, (h >> k) // 4; m = bw * bh * 16; o.append(np.frombuffer(b[q:q + m], np.uint8).reshape(bh, bw, 16)); q += m
    return w, h, o
  px = decoder(f, w, h, b[q:])
  while min(w, h) < 32: px = px.repeat(2, 0).repeat(2, 1); w *= 2; h *= 2
  w2, h2 = w - w % 32 or 32, h - h % 32 or 32; px = px[:h2, :w2]
  for k in range(nb): o.append(np.frombuffer(bc7(px), np.uint8).reshape(px.shape[0] // 4, px.shape[1] // 4, 16)); px = px.reshape(px.shape[0] // 2, 2, px.shape[1] // 2, 2, 4).mean((1, 3))
  return w2, h2, o

def reduire(v, m=16):   # au plus m valeurs régulières ; une constante n'en garde qu'une
  v = [float(x) if math.isfinite(x) else 0. for x in v]
  if max(v) - min(v) < 1e-5 * max(1, abs(v[0])): return v[:1]
  return v if len(v) <= m else list(np.interp(np.linspace(0, 1, m), np.linspace(0, 1, len(v)), v))
def main():
  os.makedirs(SORTIE, exist_ok=True); rec = {}; manque = {}
  for p in glob.glob(F + '/effects__*.effc'):   # découpage des planches, d'après tous les effets compilés
    try: effc(os.path.basename(p).replace('__', '/'))
    except Exception: pass
  for nom, (tnt, axe, fichiers) in EFFETS.items():
    L, cam = [], dict(secousse=[], ecran=[], lumiere=[])
    for f in fichiers:
      if not os.path.exists(F + '/' + f.replace('/', '__')): print('absent :', nom, f); continue
      e, c = (vfxc if f.endswith('.vfxc') else effc)(f); d = len(L); L += [dict(x, parent=x['parent'] + d if x['parent'] >= 0 else -1) for x in e]
      for k in cam: cam[k] += c[k]
    rec[nom] = (tnt, axe, L, cam)
  imgs = sorted({x['image'] for r in rec.values() for x in r[2] if not x['drap'] & MUET}, key=lambda h: NOMS.get(h, '')); ici = [h for h in imgs if h in NOMS]
  for nom, r in rec.items():
    for x in r[2]:
      if x['image'] not in NOMS and not x['drap'] & MUET: manque.setdefault(x['image'], set()).add(nom)
  NB = 4; N = {h: niveaux(NOMS[h], NB) for h in ici}; larg = 8192; X = Y = haut = 0; place = {}
  for h in sorted(ici, key=lambda h: -N[h][1]):
    w, q, _ = N[h]
    if X + w > larg: X = 0; Y += haut; haut = 0
    place[h] = (X, Y, w, q); X += w; haut = max(haut, q)
  tot = Y + haut; mip = [np.zeros(((tot >> k) // 4, (larg >> k) // 4, 16), np.uint8) for k in range(NB)]
  for h, (x, y, w, q) in place.items():
    for k in range(NB): b = N[h][2][k]; mip[k][(y >> k) // 4:(y >> k) // 4 + b.shape[0], (x >> k) // 4:(x >> k) // 4 + b.shape[1]] = b
  open(SORTIE + '/effets.dds', 'wb').write(b'DDS ' + struct.pack('<7I', 124, 0xa1007, tot, larg, larg * tot, 0, NB) + b'\0' * 44 + struct.pack('<2I4s5I', 32, 4, b'DX10', 0, 0, 0, 0, 0) + struct.pack('<5I', 0x401008, 0, 0, 0, 0) + struct.pack('<5I', 98, 3, 0, 1, 0) + b''.join(m.tobytes() for m in mip))
  num = {h: i for i, h in enumerate(ici)}; g = lambda v: f'{v:.5g}'; S = ['WREF 3', f'I {len(ici)} {larg} {tot}']
  for h in ici:
    c = GRILLE.get(h)
    if not c: m = re.search(r'_(\d)x(\d)_', NOMS[h]); c = (int(m[1]), int(m[2])) if m else (1, 1)
    S.append(' '.join(map(str, place[h] + c)))
  rampes = sorted({x['rampe'] for r in rec.values() for x in r[2] if x['rampe'] in NOMS}); S.append(f'R {len(rampes)}')
  for h in rampes: f, w, q, b = ddsc(NOMS[h]); c = decoder(f, w, q, b)[1]; S.append(' '.join(g(v / 255) for i in range(32) for v in c[min(w - 1, round(i * (w - 1) / 31)), :3]))
  for nom, (tnt, axe, L, cam) in rec.items():
    S.append(f'E {nom} {tnt} {axe} {len(L)} {len(cam["secousse"])} {len(cam["ecran"])} {len(cam["lumiere"])}')
    for x in L:
      if axe == 1 and x['b'][0] < .5 * x['r'][0] and max(x['ajout']) <= 0: x['ajout'] = [1.]   # DÉDUIT : halo d'un feu de bouche, il luit et ne s'éclaire pas
      S.append(' '.join(map(str, [x['parent'], x['drap'] | ('_dea' in str(NOMS.get(x['image'], ''))) * 2048, x['face'], x['fondu_'], x['forme'], num.get(x['image'], -1), x['i0'], x['i1'], x['fin'], x['reprise'], g(x['debut']), g(x['duree']), x['maxi'], rampes.index(x['rampe']) if x['rampe'] in rampes else -1])))
      S.append(' '.join(' '.join([str(len(v))] + [g(q) for q in v]) for v in (reduire(x[k]) for k in NE + NP))); S.append(' '.join(g(x[k][0]) for k in NC)); S.append(' '.join([str(len(x['retour']))] + [g(v) for q in x['retour'] for v in q]))
    for k in ('secousse', 'ecran', 'lumiere'): S += [' '.join(g(v) for v in q) for q in cam[k]]
  open(SORTIE + '/effets.wref', 'w').write('\n'.join(S) + '\n'); print(f'{len(rec)} recettes, {sum(len(r[2]) for r in rec.values())} émetteurs, {len(ici)} images, planche {larg}×{tot}'); absents = [n for n in manque]
  for h in absents: print('image absente', hex(h), ', '.join(sorted(manque[h])))
if __name__ == '__main__': main()

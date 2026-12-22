"""Instruments du catalogue remplacés par des enregistrements réels (voir build.py).

Chemins relatifs au dossier des sources (fetch.sh). Clés de chaque instrument :
  name, src (crédit court), parts (liste de parties « dir » ou « sfz »), mono, loop (instrument tenu),
  release (ms après le relâchement), maxSec (durée maximale grave → aigu), peak (niveau crête commun).
Les instruments sans enregistrement libre de qualité suffisante (synthétiseurs, batteries électroniques,
pipa, erhu, kora, chœurs, célesta, steel-drum, guitare folk) gardent leur son actuel.
"""

VSCO = 'VSCO-2-CE'
VCSL = 'VCSL'
FP = 'freepats'

S_VSCO = 'VSCO 2 Community Edition (Versilian Studios, CC0)'
S_VCSL = 'Versilian Community Sample Library (Versilian Studios, CC0)'
S_SAL = 'Salamander Grand Piano V3, Alexander Holm (CC BY 3.0)'
S_RH = 'jRhodes3c, Jeff Learman (CC BY 4.0)'
S_MEAT = 'Meatbass, Karoryfer Samples (CC0)'
S_VIRT = 'Virtuosity Drums, Karoryfer Samples (CC0)'
S_FP = 'FreePats project (CC0)'
S_VS = 'VocalSet, Wilkins, Seetharaman, Wahl, Pardo 2018 (CC BY 4.0)'
CHOIR = dict(loop=True, release=450, maxSec=(4.4, 4.4), even=0.35)

STR = dict(loop=True, release=320, maxSec=(9, 7), even=0.4)
WIND = dict(loop=True, release=180, maxSec=(7, 6), even=0.65)

INSTRUMENTS = {
    # ---------------------------------------------------------------- claviers
    'grand': dict(name='Piano de concert', src=S_SAL, release=420, maxSec=(12, 4), peak=0.72,
                  parts=[dict(sfz='SalamanderGrandPiano/Salamander Grand Piano V3.sfz', maxLayers=7)]),
    'upright': dict(name='Piano droit', src=S_VCSL, release=380, maxSec=(12, 4), peak=0.7,
                    parts=[dict(dir=f'{VCSL}/Chordophones/Zithers/Upright Piano, Yamaha/Sustains', glob='*.wav')]),
    'epiano': dict(name='Piano électrique', src=S_RH, release=320, maxSec=(7, 4), rms=0.11,
                   parts=[dict(sfz='jlearman.jRhodes3c/jRhodes3c-looped-flac-sfz/_jRhodes-stereo-looped.sfz')]),
    'harpsichord': dict(name='Clavecin', src=S_VCSL, release=260, maxSec=(7, 3), peak=0.62,
                        parts=[dict(dir=f'{VCSL}/Chordophones/Zithers/Harpsichord, French/Sustains', glob='*.wav')]),
    'pipeorg': dict(name="Orgue d'église", src=S_VCSL, loop=True, release=450, maxSec=(8, 8), peak=0.6,
                    parts=[dict(dir=f'{VCSL}/Aerophones/Edge-blown Aerophones/Pipe Organ/Loud', glob='*.wav')]),
    'accordion': dict(name='Accordéon', src=S_FP, loop=True, release=140, maxSec=(6, 6), peak=0.6,
                      parts=[dict(sfz=f'{FP}/Button Accordion HN SFZ+FLAC-20240329/PRESET Button Accordion HN tuned.sfz')]),
    # ---------------------------------------------------------------- percussions mélodiques
    'vibes': dict(name='Vibraphone', src=S_VCSL, release=1400, maxSec=(7, 5), peak=0.62,
                  parts=[dict(dir=f'{VCSL}/Idiophones/Struck Idiophones/Vibraphone/Soft Mallets', glob='*.wav')]),
    'marimba': dict(name='Marimba', src=S_VCSL, release=1200, maxSec=(4, 2.5), peak=0.66,
                    parts=[dict(dir=f'{VCSL}/Idiophones/Struck Idiophones/Marimba', glob='*.wav')]),
    'kalimba': dict(name='Kalimba', src=S_VCSL, release=1500, maxSec=(5, 4), peak=0.66,
                    parts=[dict(dir=f'{VCSL}/Idiophones/Plucked Idiophones/Kalimba, Kenya', glob='*.wav')]),
    # ---------------------------------------------------------------- cordes
    'strings': dict(name='Ensemble à cordes', src=S_VSCO, **STR,
                    parts=[dict(dir=f'{VSCO}/Strings/Cello Section/susvib', glob='*.wav', keys=(0, 52)),
                           dict(dir=f'{VSCO}/Strings/Viola Section/susvib', glob='*.wav', keys=(53, 59), range=(48, 66)),
                           dict(dir=f'{VSCO}/Strings/Violin Section/susVib', glob='*.wav', keys=(60, 127), range=(55, 110))]),
    'violin': dict(name='Violon', src=S_VSCO, **STR,
                   parts=[dict(dir=f'{VSCO}/Strings/Solo Violin/Arco Vib', glob='*.wav')]),
    'cello': dict(name='Violoncelle', src=S_VSCO, **STR,
                  parts=[dict(dir=f'{VSCO}/Strings/Cello Section/susvib', glob='*.wav')]),
    'cbass': dict(name='Contrebasse', src=S_VSCO, **STR,
                  parts=[dict(dir=f'{VSCO}/Strings/Solo Contrabass/SusVib', glob='*.wav')]),
    'upbass': dict(name='Contrebasse pizzicato', src=S_MEAT, release=380, maxSec=(5, 3), peak=0.7,
                   parts=[dict(sfz='karoryfer.meatbass/Programs/04_pizz.sfz', maxLayers=5, keys=(0, 67))]),
    'harp': dict(name='Harpe', src=S_VCSL, release=2000, maxSec=(8, 4), peak=0.66,
                 parts=[dict(dir=f'{VCSL}/Chordophones/Composite Chordophones/Concert Harp', glob='*.wav')]),
    # ---------------------------------------------------------------- vents
    # saxophone : prises sans vibrato (2 nuances), le vibrato vient du Smart Control ; souffle d'entrée retiré,
    # niveau presque égalisé d'une note à l'autre (les prises varient du simple au double)
    'sax': dict(name='Saxophone ténor', src=S_VCSL, loop=True, release=160, maxSec=(7, 6), even=0.9, onset=0.12,
                parts=[dict(dir=f'{VCSL}/Aerophones/Reed Aerophones/Tenor Saxophone/Non-Vibrato', glob='*.wav')]),
    # chœurs : pupitres fabriqués par vocalset_choir.py (sources/choir-vocalset)
    'choir': dict(name='Chœur', src=S_VS, **CHOIR, parts=[dict(dir='choir-vocalset/mixte', glob='*.wav', shift=0)]),
    'choirm': dict(name="Chœur d'hommes", src=S_VS, **CHOIR, parts=[dict(dir='choir-vocalset/hommes', glob='*.wav', shift=0)]),
    'flute': dict(name='Flûte', src=S_VSCO, **WIND,
                  parts=[dict(dir=f'{VSCO}/Woodwinds/Flute/susvib', glob='*.wav')]),
    'clarinet': dict(name='Clarinette', src=S_VSCO, **WIND,
                     parts=[dict(dir=f'{VSCO}/Woodwinds/Clarinet/susLong', glob='*.wav')]),
    'bassoon': dict(name='Basson', src=S_VSCO, **WIND,
                    parts=[dict(dir=f'{VSCO}/Woodwinds/Bassoon/sus', glob='*.wav')]),
    'trumpet': dict(name='Trompette', src=S_VSCO, **WIND,
                    parts=[dict(dir=f'{VSCO}/Brass/Trumpet/sus', glob='*.wav')]),
    'trombone': dict(name='Trombone', src=S_VSCO, **WIND,
                     parts=[dict(dir=f'{VSCO}/Brass/Tenor Trombone/sus', glob='*.wav')]),
    'horn': dict(name='Cor', src=S_VSCO, **WIND,
                 parts=[dict(dir=f'{VSCO}/Brass/F Horn/sus', glob='*.wav')]),
    'brass': dict(name='Cuivres', src=S_VSCO, **WIND,
                  parts=[dict(dir=f'{VSCO}/Brass/Tenor Trombone/sus', glob='*.wav', keys=(0, 57)),
                         dict(dir=f'{VSCO}/Brass/Trumpet/sus', glob='*.wav', keys=(58, 127), range=(52, 100))]),
    # ---------------------------------------------------------------- guitares et basses
    'folk': dict(name='Guitare folk', src='Meta Steel Guitar, Meta Open Sound (CC0)', release=600, maxSec=(8, 5),
                 parts=[dict(sfz='meta-open-sound/systems/instruments/meta-steel-guitar/meta-steel-guitar.sfz', maxLayers=3, fill=(36, 88))]),
    'nylon': dict(name='Guitare classique', src=S_FP, release=700, maxSec=(7, 4), peak=0.68,
                  parts=[dict(sfz=f'{FP}/SpanishClassicalGuitar-SFZ+FLAC-20190618/SpanishClassicalGuitar-20190618.sfz')]),
    'eclean': dict(name='Guitare électrique claire', src=S_FP, release=500, maxSec=(7, 4), peak=0.66,
                   parts=[dict(sfz=f'{FP}/EGuitarFSBS-clean SFZ+FLAC-20260807/EGuitarFSBS-clean bridge 20260807.sfz', maxLayers=4)]),
    'edrive': dict(name='Guitare saturée', src=S_FP, release=300, maxSec=(6, 4), peak=0.6,
                   parts=[dict(sfz=f'{FP}/EGuitarFSBS-dist2 SFZ+FLAC-20220911/EGuitarFSBS-dist2 bridge 20220911.sfz', maxLayers=3)]),
    'ebass': dict(name='Basse électrique', src='Black And Blue Basses, Karoryfer Samples (CC0)', release=220, maxSec=(5, 3),
                  parts=[dict(sfz='karoryfer.black-and-blue-basses/Programs/05-darkblack_pluck.sfz', maxLayers=4, transpose=-12, fill=(21, 72))]),  # notée à l'octave
    # ---------------------------------------------------------------- batterie
    'kit-acoustic': dict(name='Batterie acoustique', src=S_VIRT, release=2500, maxSec=(5, 5), peak=0.8,
                         parts=[dict(sfz='virtuosity_drums/Programs/01-basic-kit.sfz', mix=True, maxLayers=6)]),
}

CREDITS = """Sons haute définition de Solfège Quest — enregistrements réels, licences libres.

Piano de concert : Salamander Grand Piano V3 (Yamaha C5), échantillons d'Alexander Holm,
  licence Creative Commons Attribution 3.0 (CC BY 3.0) — https://creativecommons.org/licenses/by/3.0/
Piano électrique : jRhodes3c, échantillons de Jeff Learman, licence CC BY 4.0 —
  https://creativecommons.org/licenses/by/4.0/
Cordes, bois, cuivres : VSCO 2 Community Edition, Versilian Studios LLC, CC0 1.0 (domaine public)
Piano droit, clavecin, orgue d'église, vibraphone, marimba, kalimba, harpe, saxophone ténor :
  Versilian Community Sample Library (VCSL), Versilian Studios LLC, CC0 1.0
Contrebasse pizzicato : Meatbass, Karoryfer Samples, CC0 1.0
Basse électrique : Black And Blue Basses, Karoryfer Samples, CC0 1.0
Chœurs : pupitres réalisés pour Solfège Quest à partir des chanteurs réels de VocalSet — Wilkins, J., Seetharaman, P.,
  Wahl, A., Pardo, B. (2018). VocalSet: A Singing Voice Dataset (1.2), Zenodo, https://doi.org/10.5281/zenodo.1442513,
  licence CC BY 4.0. Notes tenues découpées, réaccordées, prolongées et additionnées (6 à 8 chanteurs par note).
Guitare folk : Meta Steel Guitar, Meta Open Sound (facebookincubator/Meta-open-sound), CC0 1.0
Batterie acoustique : Virtuosity Drums, Karoryfer Samples, CC0 1.0
Guitare classique, guitares électriques, accordéon : projet FreePats
  (freepats.zenvoid.org), CC0 1.0

Les échantillons ont été rééchantillonnés en 44,1 kHz, recadrés, mis à niveau et bouclés pour Solfège Quest.
"""

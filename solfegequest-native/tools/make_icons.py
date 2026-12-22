#!/usr/bin/env python3
"""Icônes SVG Iconoir (licence MIT, trait fin 1,5) + dessins maison géométriques (tools/icons_custom, même grammaire :
boîte 24 × 24, trait 1,5, extrémités rondes, primitives Bauhaus) → src/icons.hpp (codes) + src/icons_svg.inc (sources).

Les icônes ne passent pas par une police : leurs tracés SVG sont embarqués et rendus par src/svgicons.cpp
(vectoriel pour les grandes tailles, rastérisé à la taille exacte du texte pour les icônes en ligne).

  npm pack iconoir@7.11.0 && tar xzf iconoir-7.11.0.tgz && python3 tools/make_icons.py package
"""
import pathlib
import re
import sys

R = pathlib.Path(__file__).resolve().parent.parent
icons_dir = pathlib.Path(sys.argv[1]) / 'icons' / 'regular'
custom_dir = R / 'tools' / 'icons_custom'

# « c: » = dessin maison (instruments et formes musicales absents d'Iconoir)
ICONS = {
    'MUSIC': 'music-double-note', 'MUSIC2': 'music-note', 'DRUM': 'c:drum', 'PIANO': 'c:piano', 'GUITAR': 'c:guitar', 'BARS': 'c:bars',
    'VIOLIN': 'c:violin', 'WIND': 'wind', 'WAVE': 'sine-wave', 'MIC': 'microphone', 'GLOBE': 'globe', 'HOME': 'home-simple-door',
    'CHEVRON_LEFT': 'nav-arrow-left', 'CHEVRON_RIGHT': 'nav-arrow-right', 'CHEVRON_DOWN': 'nav-arrow-down', 'CHEVRON_UP': 'nav-arrow-up',
    'PLAY': 'play', 'PAUSE': 'pause', 'STOP': 'square', 'SKIP_BACK': 'skip-prev', 'RECORD': 'c:record', 'REPEAT': 'repeat',
    'METRONOME': 'c:metronome', 'UNDO': 'undo', 'REDO': 'redo', 'PLUS': 'plus', 'MINUS': 'minus', 'X': 'xmark',
    'TRASH': 'trash', 'COPY': 'copy', 'PENCIL': 'edit-pencil', 'PALETTE': 'palette', 'DROPLET': 'droplet',
    'BROWSER': 'book-stack', 'PLAYLIST': 'playlist', 'MIXER': 'c:mixer', 'SLIDERS': 'c:sliders',
    'KEYBOARD': 'c:piano', 'SCORE': 'c:score', 'CHORDS': 'c:chords', 'GRID': 'view-grid', 'PIN': 'pin',
    'UNPIN': 'pin-slash', 'DETACH': 'open-in-window', 'DOCK': 'mac-dock', 'RESET': 'refresh', 'SAVE': 'floppy-disk',
    'OPEN': 'folder', 'NEW': 'page-plus', 'GRAD': 'graduation-cap', 'BOOK': 'open-book', 'TARGET': 'c:target',
    'ZOOM_IN': 'zoom-in', 'ZOOM_OUT': 'zoom-out', 'MAGNET': 'magnet', 'ERASER': 'erase', 'POINTER': 'cursor-pointer',
    'VOLUME': 'sound-high', 'HEADPHONES': 'headset', 'INFO': 'info-circle', 'BAN': 'prohibition', 'CHECK': 'check',
    'LAYOUT': 'layout-left', 'EYE': 'eye', 'EYE_OFF': 'eye-closed', 'TUNER': 'dashboard-speed', 'SPEAKER': 'c:speaker',
    'MORE': 'more-horiz', 'MAXIMIZE': 'maximize', 'MINIMIZE': 'collapse', 'LOOP': 'refresh-double', 'ZAP': 'flash',
    'STEP': 'walking', 'KEYS': 'c:keys',
    'ACTIVITY': 'activity', 'CLOCK': 'clock', 'HASH': 'hashtag', 'TRENDING': 'graph-up', 'ARROW_UR': 'arrow-up-right',
    'COMPASS': 'compass', 'AWARD': 'medal', 'LIST': 'list', 'FOLDER': 'folder', 'SHARE': 'share-ios', 'HELP': 'help-circle',
    'PLUG': 'ev-plug', 'SEARCH': 'search', 'SPARK': 'sparks', 'PANEL_LEFT': 'sidebar-collapse', 'CIRCLE_PLAY': 'c:circle-play',
}
BASE = 0xEA00
lines = ['// Généré par tools/make_icons.py — icônes Iconoir (licence MIT) et dessins maison, au format SVG. Ne pas modifier à la main.',
         '#pragma once', f'#define ICON_MIN 0x{BASE:04x}', f'#define ICON_MAX 0x{BASE + len(ICONS) - 1:04x}']
LICENSE = (pathlib.Path(sys.argv[1]) / 'LICENSE').read_text().strip()
inc = ['// Généré par tools/make_icons.py — sources SVG : Iconoir (https://iconoir.com) et tools/icons_custom (dessins originaux).',
       '/* Licence d\'Iconoir :'] + ['   ' + l if l else '' for l in LICENSE.splitlines()] + ['*/']
for i, (k, name) in enumerate(ICONS.items()):
    cp = BASE + i
    u = chr(cp).encode('utf-8')
    lines.append(f'#define ICON_{k} "' + ''.join(f'\\x{b:02x}' for b in u) + '"')
    svg = (custom_dir / f'{name[2:]}.svg').read_text() if name.startswith('c:') else (icons_dir / f'{name}.svg').read_text()
    body = re.sub(r'<!--.*?-->', '', svg, flags=re.S)
    body = re.sub(r'^[\s\S]*?<svg[^>]*>', '', body).replace('</svg>', '')
    body = ' '.join(body.split())
    inc.append(f'{{0x{cp:04x}, R"svg({body})svg"}},  // {name}')
(R / 'src/icons.hpp').write_text('\n'.join(lines) + '\n')
(R / 'src/icons_svg.inc').write_text('\n'.join(inc) + '\n')
print(len(ICONS), 'icônes SVG')

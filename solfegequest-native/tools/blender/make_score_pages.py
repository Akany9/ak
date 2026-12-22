#!/usr/bin/env python3
"""Pages de partitions pour les illustrations : assemble les gravures PNG produites par l'application
(SQ_TEST="sxpiece=<n>:textures/scores/piece<n>.png", moteur de notation de SolfègeQuest, morceaux du domaine
public de la bibliothèque) en pages portrait, sous forme de masque d'encre (blanc = encre) pour Blender."""
import pathlib
from PIL import Image, ImageOps

D = pathlib.Path(__file__).resolve().parent / "textures" / "scores"
W, H, M = 1500, 2016, 110          # page au format des feuilles (≈ 1 : 1,345), marges


def ink(i):
    im = Image.open(D / f"piece{i}.png").convert("L")
    bb = ImageOps.invert(im).getbbox()           # rogne le blanc autour de la gravure
    im = im.crop((0, max(0, bb[1] - 20), im.width, min(im.height, bb[3] + 20)))   # pleine largeur : même corps partout
    return ImageOps.invert(im)


def page(name, pieces, gap=90):
    pg = Image.new("L", (W, H), 0)
    y = M
    for i in pieces:
        im = ink(i)
        w = W - 2 * M
        im = im.resize((w, round(im.height * w / im.width)), Image.LANCZOS)
        if y + im.height > H - M:                 # ne coupe jamais un système : morceau suivant
            continue
        pg.paste(im, (M, y))
        y += im.height + gap
    pg.save(D / f"page_{name}.png")
    print(name, pieces)


page("menuet", [8, 6, 2, 1])     # Petzold, Menuet en sol, puis ce qui tient (Beethoven, comptines)
page("ode", [0, 1, 2])            # Beethoven, Ode à la joie + Frère Jacques + Au clair de la lune
page("elise", [7, 6, 3, 1])       # Beethoven, Lettre à Élise + 5e symphonie + Ah ! vous dirai-je, maman

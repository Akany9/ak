# Emballe le rendu de l'icône (app_icon.py) pour l'écran de chargement (assets/logo.bin, format SQIA à une case)
# et fabrique l'icône Windows (res/app.ico, 16 à 256 px).
# Usage : python pack_logo.py <app_icon.png> <assets/logo.bin> <res/app.ico> [taille de case]
import struct
import sys
import zlib

from PIL import Image

src, out_bin, out_ico = sys.argv[1], sys.argv[2], sys.argv[3]
cell = int(sys.argv[4]) if len(sys.argv) > 4 else 512
im = Image.open(src).convert("RGBA")
# l'ombre du « shadow catcher » couvre tout le cadre : on l'estompe vers les bords (pas de carré visible)
from PIL import ImageChops, ImageDraw, ImageFilter
W = im.size[0]
m = Image.new("L", im.size, 0)
ImageDraw.Draw(m).rounded_rectangle([W * 0.03, W * 0.03, W * 0.97, W * 0.985], radius=W * 0.24, fill=255)
m = m.filter(ImageFilter.GaussianBlur(W * 0.012))
im.putalpha(ImageChops.multiply(im.getchannel("A"), m))
logo = im.resize((cell, cell), Image.LANCZOS)
z = zlib.compress(logo.tobytes(), 9)
with open(out_bin, "wb") as f:
    f.write(b"SQIA" + struct.pack("<HHHHI", 1, cell, 1, 0, len(z)) + z)
im.save(out_ico, sizes=[(s, s) for s in (16, 24, 32, 48, 64, 128, 256)])
print("logo", cell, "px,", len(z) // 1024, "Ko ; icône :", out_ico)

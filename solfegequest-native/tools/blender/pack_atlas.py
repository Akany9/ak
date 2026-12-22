# Emballe les rendus Blender en un atlas RGBA compressé (zlib) lu par l'application (src/inst_art.cpp).
# Format : "SQIA", u16 nombre, u16 taille de case, u16 colonnes, u16 réservé, u32 taille compressée, données zlib (RGBA 8 bits)
import ast
import os
import re
import struct
import sys
import zlib

from PIL import Image, ImageChops

# ordre des cases = ORDER de inst_icons.py, ou de home_icons.py avec « --order home » (lu sans importer bpy)
args = [a for a in sys.argv[1:] if not a.startswith("--order")]
script = "home_icons.py" if "--order" in sys.argv and sys.argv[sys.argv.index("--order") + 1] == "home" else "inst_icons.py"
if script == "home_icons.py":
    args.remove("home")
_src = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), script), encoding="utf-8").read()
ORDER = ast.literal_eval(re.search(r"^ORDER = (\[.*?\])", _src, re.S | re.M).group(1))

src, out = args[0], args[1]
cell = int(args[2]) if len(args) > 2 else 256
cols = 6
rows = (len(ORDER) + cols - 1) // cols
atlas = Image.new("RGBA", (cols * cell, rows * cell), (0, 0, 0, 0))
# fondu des bords : l'ombre du « shadow catcher » déborde parfois du cadre et dessinerait un rectangle
feather = max(4, cell // 9)
edge = Image.new("L", (cell, cell), 0)
ep = edge.load()
for y in range(cell):
    for x in range(cell):
        d = min(x, y, cell - 1 - x, cell - 1 - y) / feather
        t = min(1.0, d)
        ep[x, y] = round(255 * t * t * (3 - 2 * t))
for i, n in enumerate(ORDER):
    im = Image.open(os.path.join(src, n + ".png")).convert("RGBA").resize((cell, cell), Image.LANCZOS)
    r, g, b, al = im.split()
    im = Image.merge("RGBA", (r, g, b, ImageChops.multiply(al, edge)))
    atlas.paste(im, ((i % cols) * cell, (i // cols) * cell))
raw = atlas.tobytes()
z = zlib.compress(raw, 9)
with open(out, "wb") as f:
    f.write(b"SQIA" + struct.pack("<HHHHI", len(ORDER), cell, cols, 0, len(z)) + z)
print(out, len(z), "octets")

# Emballe les rendus Blender en un atlas RGBA compressé (zlib) lu par l'application (src/inst_art.cpp).
# Format : "SQIA", u16 nombre, u16 taille de case, u16 colonnes, u16 réservé, u32 taille compressée, données zlib (RGBA 8 bits)
import ast
import os
import re
import struct
import sys
import zlib

from PIL import Image

# ordre des cases = ORDER de inst_icons.py (lu sans importer bpy)
_src = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "inst_icons.py"), encoding="utf-8").read()
ORDER = ast.literal_eval(re.search(r"^ORDER = (\[.*?\])", _src, re.S | re.M).group(1))

src, out = sys.argv[1], sys.argv[2]
cell = int(sys.argv[3]) if len(sys.argv) > 3 else 256
cols = 6
rows = (len(ORDER) + cols - 1) // cols
atlas = Image.new("RGBA", (cols * cell, rows * cell), (0, 0, 0, 0))
for i, n in enumerate(ORDER):
    im = Image.open(os.path.join(src, n + ".png")).convert("RGBA").resize((cell, cell), Image.LANCZOS)
    atlas.paste(im, ((i % cols) * cell, (i // cols) * cell))
raw = atlas.tobytes()
z = zlib.compress(raw, 9)
with open(out, "wb") as f:
    f.write(b"SQIA" + struct.pack("<HHHHI", len(ORDER), cell, cols, 0, len(z)) + z)
print(out, len(z), "octets")

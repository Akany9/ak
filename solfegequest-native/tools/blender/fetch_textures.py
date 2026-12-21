# Télécharge les textures de bois CC0 (Poly Haven, domaine public) utilisées par inst_icons.py : couleur, rugosité,
# relief (1K). Elles ne servent qu'au rendu des icônes ; seules les images rendues sont embarquées dans l'application.
# Usage : python fetch_textures.py [dossier]   (par défaut : textures/ à côté de ce script)
import json
import os
import sys
import urllib.request

IDS = ["cherry_veneer", "oak_veneer_01", "lacquered_cherry_wood", "fine_grained_wood", "ash_veneer"]
out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "textures")
os.makedirs(out, exist_ok=True)
for i in IDS:
    files = json.load(urllib.request.urlopen("https://api.polyhaven.com/files/" + i))
    for key, suf in (("Diffuse", "diff"), ("Rough", "rough"), ("nor_gl", "nor")):
        if key in files:
            dst = os.path.join(out, "%s_%s.jpg" % (i, suf))
            if not os.path.exists(dst):
                urllib.request.urlretrieve(files[key]["1k"]["jpg"]["url"], dst)
    print("texture :", i)

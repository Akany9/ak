# Télécharge les textures PBR CC0 (Poly Haven, domaine public) utilisées par inst_icons.py et home_icons.py :
# couleur, rugosité, relief, métal (1K) — bois, cuir, simili-cuir (tolex), toile de jute, polaire, tôle. Elles ne servent qu'au rendu des icônes ; seules les images rendues sont embarquées dans l'application.
# Usage : python fetch_textures.py [dossier]   (par défaut : textures/ à côté de ce script)
import json
import os
import sys
import urllib.request

# le serveur de fichiers refuse l'en-tête par défaut de urllib : client générique
_op = urllib.request.build_opener()
_op.addheaders = [("User-Agent", "Mozilla/5.0 (texture-fetch)")]
urllib.request.install_opener(_op)

IDS = ["cherry_veneer", "oak_veneer_01", "lacquered_cherry_wood", "fine_grained_wood", "ash_veneer",
       "leather_white", "fabric_leather_02", "hessian_230", "polar_fleece", "metal_plate_02", "book_pattern"]
# papier : ambientCG (CC0), archives 1K-JPG
ACG = ["Paper001", "Paper004", "Paper006"]
out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "textures")
os.makedirs(out, exist_ok=True)
for i in IDS:
    files = json.load(urllib.request.urlopen("https://api.polyhaven.com/files/" + i))
    for key, suf in (("Diffuse", "diff"), ("col1", "diff"), ("Rough", "rough"), ("nor_gl", "nor"), ("Metal", "metal")):
        if key in files:
            dst = os.path.join(out, "%s_%s.jpg" % (i, suf))
            if not os.path.exists(dst):
                urllib.request.urlretrieve(files[key]["1k"]["jpg"]["url"], dst)
    print("texture :", i)

import io  # noqa: E402
import zipfile  # noqa: E402

for a in ACG:
    if os.path.exists(os.path.join(out, a + "_diff.jpg")):
        continue
    data = urllib.request.urlopen("https://ambientcg.com/get?file=%s_1K-JPG.zip" % a).read()
    with zipfile.ZipFile(io.BytesIO(data)) as z:
        for zi in z.namelist():
            base = os.path.basename(zi)
            for tag, suf in (("_Color.jpg", "diff"), ("_Roughness.jpg", "rough"), ("_NormalGL.jpg", "nor")):
                if base.endswith(tag):
                    with open(os.path.join(out, "%s_%s.jpg" % (a, suf)), "wb") as f:
                        f.write(z.read(zi))
    print("texture :", a)

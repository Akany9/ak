#!/bin/sh
# Télécharge les matières photographiées des armes et des conteneurs : licence CC0 (Poly Haven, ambientCG). Usage : photos.sh <dossier> ; puis ARMES_PHOTOS=<dossier>.
set -e
d="$1"; mkdir -p "$d/zip"
for n in walnut_veneer_02 brown_leather green_metal_rust raw_plank_wall; do for t in diff nor_gl rough; do [ -s "$d/${n}_$t.jpg" ] || curl -sSf "https://dl.polyhaven.org/file/ph-assets/Textures/jpg/1k/$n/${n}_${t}_1k.jpg" -o "$d/${n}_$t.jpg" || echo "absente en ligne : $n $t" >&2; done; done
for n in Metal027 Metal038 Metal046B Metal009 Metal007 Wood066 Plastic006 Rust004 Fabric019 Leather026 Leather037 Carpet016 PaintedMetal004 Scratches003 Fingerprints002 Wood092 Wood049 PaintedWood005 PaintedMetal002 PaintedMetal012 Cardboard004; do
  [ -s "$d/zip/$n.zip" ] || curl -sSfL "https://ambientcg.com/get?file=${n}_1K-JPG.zip" -o "$d/zip/$n.zip" || { echo "absente en ligne : $n" >&2; continue; }
  unzip -qo "$d/zip/$n.zip" -d "$d/zip/$n"
  for p in Color:diff NormalGL:nor_gl Roughness:rough Metalness:metal Opacity:opa; do cp "$d/zip/$n/"*_"${p%%:*}.jpg" "$d/${n}_${p##*:}.jpg" 2>/dev/null || true; done
done

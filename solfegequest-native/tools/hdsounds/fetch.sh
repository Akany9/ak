#!/usr/bin/env bash
# Télécharge les enregistrements libres (CC0 / CC BY) qui servent à fabriquer les banques HD.
#   tools/hdsounds/fetch.sh <dossier-sources>
# puis : python3 tools/hdsounds/build.py <dossier-sources> <dossier-banques>
#        make win HDBANKS=<dossier-banques>
# Nécessite git, curl, ffmpeg et python3 avec py7zr et numpy (pip install py7zr numpy).
set -euo pipefail
S=${1:?dossier des sources}
HERE=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$S/freepats"
cd "$S"
for r in sgossner/VSCO-2-CE sgossner/VCSL sfzinstruments/SalamanderGrandPiano sfzinstruments/jlearman.jRhodes3c \
         sfzinstruments/karoryfer.meatbass sfzinstruments/karoryfer.black-and-blue-basses sfzinstruments/virtuosity_drums; do
    d=${r#*/}
    [ -d "$d" ] || git clone --depth 1 "https://github.com/$r" "$d"
done
G=https://github.com/freepats
for u in "$G/button-accordion-HN/releases/download/2024-03-29/ButtonAccordionHN-SFZ+FLAC-20240329.7z" \
         "$G/electric-guitar-FSBS-clean/releases/download/2026-08-07/EGuitarFSBS-clean-SFZ+FLAC-20260807.7z" \
         "$G/electric-guitar-FSBS-dist2/releases/download/2022-09-11/EGuitarFSBS-dist2-SFZ+FLAC-20220911.7z" \
         "$G/electric-guitar-FSBS-jazz/releases/download/2026-08-07/EGuitarFSBS-jazz-SFZ+FLAC-20260807.7z" \
         "$G/ukulele1/releases/download/2026-08-11/Ukulele-SFZ+FLAC-20260811.7z" \
         "$G/world-percussion/releases/download/2020-09-05/WorldPercussion-SFZ+FLAC-20200905.7z" \
         "https://freepats.zenvoid.org/Guitar/SpanishClassicalGuitar/SpanishClassicalGuitar-SFZ+FLAC-20190618.7z"; do
    f="freepats/$(basename "$u")"
    [ -f "$f" ] || curl -fL --retry 4 -o "$f" "$u"
    # quelques archives récentes contiennent un fichier WAV que py7zr ne sait pas décompresser : non utilisé, ignoré
    python3 -c "import py7zr,sys; py7zr.SevenZipFile(sys.argv[1]).extractall(sys.argv[2])" "$f" freepats || true
done
# guitare folk : Meta Steel Guitar (CC0), seul le dossier de l'instrument
if [ ! -d meta-open-sound ]; then
    git clone --depth 1 --filter=blob:none --sparse https://github.com/facebookincubator/Meta-open-sound meta-open-sound
    git -C meta-open-sound sparse-checkout set systems/instruments/meta-steel-guitar
fi
# chœurs : VocalSet (CC BY 4.0, Zenodo 10.5281/zenodo.1442513, ~2 Go), puis fabrication des pupitres
if [ ! -d vocalset/FULL ]; then
    mkdir -p vocalset
    curl -fL --retry 4 -o vocalset/VocalSet11.zip "https://zenodo.org/records/1442513/files/VocalSet11.zip?download=1"
    python3 -c "import zipfile,sys; zipfile.ZipFile(sys.argv[1]).extractall(sys.argv[2])" vocalset/VocalSet11.zip vocalset
    rm -f vocalset/VocalSet11.zip
fi
[ -d choir-vocalset ] || python3 -I "$HERE/vocalset_choir.py" vocalset/FULL choir-vocalset
echo "Sources prêtes dans $S"

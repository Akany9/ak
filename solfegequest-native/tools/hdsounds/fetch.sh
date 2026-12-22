#!/usr/bin/env bash
# Télécharge les enregistrements libres (CC0 / CC BY) qui servent à fabriquer les banques HD.
#   tools/hdsounds/fetch.sh <dossier-sources>
# puis : python3 tools/hdsounds/build.py <dossier-sources> <dossier-banques>
#        make win HDBANKS=<dossier-banques>
# Nécessite git, curl, python3 avec py7zr (pip install py7zr), ffmpeg et numpy pour build.py.
set -euo pipefail
S=${1:?dossier des sources}
mkdir -p "$S/freepats"
cd "$S"
for r in sgossner/VSCO-2-CE sgossner/VCSL sfzinstruments/SalamanderGrandPiano sfzinstruments/jlearman.jRhodes3c \
         sfzinstruments/karoryfer.meatbass sfzinstruments/virtuosity_drums; do
    d=${r#*/}
    [ -d "$d" ] || git clone --depth 1 "https://github.com/$r" "$d"
done
G=https://github.com/freepats
for u in "$G/button-accordion-HN/releases/download/2024-03-29/ButtonAccordionHN-SFZ+FLAC-20240329.7z" \
         "$G/electric-bass-YR/releases/download/2019-09-30/FingerBassYR-SFZ+FLAC-20190930.7z" \
         "$G/electric-guitar-FSBS-clean/releases/download/2026-08-07/EGuitarFSBS-clean-SFZ+FLAC-20260807.7z" \
         "$G/electric-guitar-FSBS-dist2/releases/download/2022-09-11/EGuitarFSBS-dist2-SFZ+FLAC-20220911.7z" \
         "https://freepats.zenvoid.org/Guitar/SpanishClassicalGuitar/SpanishClassicalGuitar-SFZ+FLAC-20190618.7z"; do
    f="freepats/$(basename "$u")"
    [ -f "$f" ] || curl -fL --retry 4 -o "$f" "$u"
    python3 -c "import py7zr,sys; py7zr.SevenZipFile(sys.argv[1]).extractall(sys.argv[2])" "$f" freepats
done
echo "Sources prêtes dans $S"

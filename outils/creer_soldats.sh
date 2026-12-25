#!/bin/sh
# Fabrique les soldats et les civils articulés du jeu avec Warender Studio, d'après les recettes d'assets/soldats.json.
#   outils/creer_soldats.sh <wr_studio> <donnees du Studio> <g1_cuire_soldats> <squelette.glb> <clips.json> <anim.bin> [sortie = assets/personnages] [--pes <clips_jeu.json> <anim_clips.bin>] [--mgs2 <mgs2_clips.json> <mgs2_anim.bin>] [--franchir <clips.json> <anim.bin>] [--cac <clips.json> <anim.bin>] [--vehicules <clips.json> <anim.bin>] [--explosions <clips.json> <anim.bin>] [--graw <graw.bin>]
# 1. le Studio exporte chaque corps habillé (.wrchar, 3 niveaux de détail, textures) ; 2. g1_cuire_soldats réduit le squelette aux 20 os du jeu,
# ferme les mains, compose le visage, teint les tenues, ajoute casque et équipement, et écrit <modele>.wrpm et mouvements.wrmv.
# Tout le résultat reste LOCAL (assets/personnages est ignoré par git) : il dérive des données d'EA, de Konami et d'Ubisoft.
# Sans écran : lancer Xvfb et exporter DISPLAY.
set -e
[ $# -ge 6 ] || { sed -n '3p' "$0"; exit 2; }
R=$(cd "$(dirname "$0")/.." && pwd); abs() { echo "$(cd "$(dirname "$1")" && pwd)/$(basename "$1")"; }
STUDIO=$(abs "$1"); D=$(abs "$2"); CUIRE=$(abs "$3"); SQ=$(abs "$4"); CL=$(abs "$5"); AN=$(abs "$6"); shift 6; OUT=$R/assets/personnages; case ${1:-} in ""|--*) ;; *) OUT=$1; shift;; esac
DEPART=$(pwd); mkdir -p "$OUT/export"; OUT=$(abs "$OUT"); export SDL_VIDEO_DRIVER=${SDL_VIDEO_DRIVER:-x11} STUDIO D OUT
"$CUIRE" --commandes "$R/assets/soldats.json" "$D" > "$OUT/export/commandes.txt"   # une ligne par modèle : nom, puis options du Studio
cd "$(dirname "$STUDIO")"
xargs -P "${PARALLELE:-4}" -L 1 sh -c 'n=$1; shift; E="$OUT/export/$n"; [ -s "$E.lod2.glb" ] && exit 0
  "$STUDIO" --mode personnage --charpack "$D/createur/neutre.wrcharpack" --donnees "$D" --garde-robe "$D/fc26/studio_garde_robe" --garde-robe "$D/fc26/studio_cheveux" \
    --garde-robe "$D/fc26/studio_barbes" "$@" --affichage sans-interface --images 6 --export-wrchar "$E.wrchar" --capture "$E.png" > "$E.log" 2>&1
  [ -s "$E.lod2.glb" ] && echo "exporté : $n" || { echo "ÉCHEC   : $n (voir $E.log)"; exit 1; }' _ < "$OUT/export/commandes.txt"
for a; do shift; case $a in --*) set -- "$@" "$a";; *) set -- "$@" "$(cd "$DEPART" && abs "$a")";; esac; done   # chemins relatifs au dossier de départ
"$CUIRE" "$R/assets/soldats.json" "$D" "$OUT/export" "$SQ" "$CL" "$AN" "$OUT" "$@"
"$CUIRE" "$R/assets/soldats.json" "$D" "$OUT/export" "$SQ" "$CL" "$AN" "$OUT/origine" --origine   # tenues d’origine : bascule --tenues-origine, touche F6 ou panneau « Affichage »

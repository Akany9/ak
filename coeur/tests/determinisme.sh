#!/bin/sh
# Même graine, même partie : l'empreinte de fin doit être identique quel que soit le compilateur (GCC ou Clang) et l'optimisation.
# Un écart signale un calcul qui dépend de la machine : fonction de la libm, ordre d'évaluation, donnée non initialisée.
set -e
cd "$(dirname "$0")/.."
command -v clang++ >/dev/null || { echo "clang++ absent : comparaison impossible"; exit 1; }
[ -x build/g1_sim ] || { echo "build/g1_sim absent : lancer construire.sh"; exit 1; }
D=build/clang; mkdir -p $D; N=$(nproc)
ls third_party/lua/*.c | xargs -P "$N" -I{} sh -c 'clang -O1 "-Dluai_makeseed(L)=0" "-Dl_randomizePivot()=0" -c {} -o '$D'/$(basename {} .c).o'
ls src/*.cpp ../warender/src/wr_combat.cpp ../warender/src/wr_combat_taches.cpp sim/g1_sim.cpp | xargs -P "$N" -I{} sh -c \
  'clang++ -std=c++20 -O1 -DJSON_NOEXCEPTION -DSOL_NO_EXCEPTIONS=1 -Iinclude -Ithird_party -Ithird_party/lua -I../warender/include -c {} -o '$D'/$(basename {} .cpp).cpp.o'
clang++ $D/*.o -o $D/g1_sim
printf '%s\n' "berlin_1945.json 0.17 0" "cuba_1958.json 0.1 0" "berlin_1945.json 240 2" "cuba_1958.json 720 2" "cuba_1958.json 0.2 0 --ordres" \
  "berlin_1945.json 0.2 0 --ordres" "tests/assaut_batiment.json 0.2 0 --ordres" "quartier_1945.json 0.13 0" "frontiere_1987.json 0.15 0" "frontiere_1987.json 240 2" | xargs -P "$N" -I{} sh -c '
  e() { "$1" data {} | grep -o "empreinte [0-9a-f]*"; }; a=$(e build/g1_sim); b=$(e build/clang/g1_sim)
  if [ -n "$a" ] && [ "$a" = "$b" ]; then echo "identique  : {} ($a)"; else echo "DIFFÉRENTE : {} (GCC $a, Clang $b)"; exit 1; fi'

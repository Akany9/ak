#!/bin/sh
# Même graine, même partie : l'empreinte de fin doit être identique quel que soit le compilateur (GCC ou Clang) et l'optimisation.
# Un écart signale un calcul qui dépend de la machine : fonction de la libm, ordre d'évaluation, donnée non initialisée.
set -e
cd "$(dirname "$0")/.."
command -v clang++ >/dev/null || { echo "clang++ absent : comparaison impossible"; exit 1; }
[ -x build/g1_sim ] || { echo "build/g1_sim absent : lancer construire.sh"; exit 1; }
JOLT_SRC="${JOLT_SRC:-build/jolt/src}"; JOLT_DEFS="-DJPH_CROSS_PLATFORM_DETERMINISTIC -DJPH_OBJECT_STREAM -DNDEBUG -msse4.2 -mpopcnt -ffp-contract=off -I$JOLT_SRC"
D=build/clang; mkdir -p $D/jolt; N=$(nproc)
ls third_party/lua/*.c | xargs -P "$N" -I{} sh -c 'clang -O1 "-Dluai_makeseed(L)=0" "-Dl_randomizePivot()=0" -c {} -o '$D'/$(basename {} .c).o'
ls src/*.cpp ../warender/src/wr_combat.cpp ../warender/src/wr_foule.cpp ../warender/src/wr_combat_taches.cpp sim/g1_sim.cpp | xargs -P "$N" -I{} sh -c \
  'case {} in *jolt*) J="'"$JOLT_DEFS"'" ;; *) J= ;; esac; clang++ -std=c++20 -O1 $J -DJSON_NOEXCEPTION -DSOL_NO_EXCEPTIONS=1 -Iinclude -Ithird_party -Ithird_party/lua -I../warender/include -c {} -o '$D'/$(basename {} .cpp).cpp.o'
[ -f $D/libJolt.a ] || { find "$JOLT_SRC/Jolt" -name '*.cpp' | xargs -P "$N" -I{} sh -c "clang++ -std=c++17 -O2 $JOLT_DEFS -c {} -o $D/jolt/\$(echo {} | tr / _).o"; ar rcs $D/libJolt.a $D/jolt/*.o; }
rm -f $D/test_strategie.o; clang++ $D/*.o $D/libJolt.a -pthread -o $D/g1_sim
clang++ -std=c++20 -O1 -DJSON_NOEXCEPTION -DSOL_NO_EXCEPTIONS=1 -Iinclude -Ithird_party -Ithird_party/lua -I../warender/include -c tests/test_strategie.cpp -o $D/test_strategie.o
clang++ $D/test_strategie.o $(ls $D/*.o | grep -v "g1_sim\|test_strategie") $D/libJolt.a -pthread -o $D/g1_tests_strategie
# ponts, convois, frappes, traités : mêmes valeurs affichées, hors temps de calcul
if [ -x build/g1_tests_strategie ]; then t() { "$1" data | grep -v "coût de la couche"; }; t build/g1_tests_strategie > $D/a.txt; t $D/g1_tests_strategie > $D/b.txt; if cmp -s $D/a.txt $D/b.txt; then echo "identique  : vérifications stratégiques"; else echo "DIFFÉRENTE : vérifications stratégiques"; diff $D/a.txt $D/b.txt; exit 1; fi; fi
printf '%s\n' "berlin_1945.json 0.17 0" "cuba_1958.json 0.1 0" "berlin_1945.json 240 2" "cuba_1958.json 720 2" "cuba_1958.json 0.2 0 --ordres" \
  "berlin_1945.json 0.2 0 --ordres" "tests/assaut_batiment.json 0.2 0 --ordres" "quartier_1945.json 0.13 0" "frontiere_1987.json 0.15 0" "frontiere_1987.json 240 2" "frontiere_1987.json 48 2 --pont" "frontiere_1987.json 0.12 0 --pont" "frontiere_1987.json 0.12 0 --itineraires" "frontiere_1987.json 240 2 --itineraires" | xargs -P "$N" -I{} sh -c '
  e() { "$1" data {} | grep -o "empreinte [0-9a-f]*"; }; a=$(e build/g1_sim); b=$(e build/clang/g1_sim)
  if [ -n "$a" ] && [ "$a" = "$b" ]; then echo "identique  : {} ($a)"; else echo "DIFFÉRENTE : {} (GCC $a, Clang $b)"; exit 1; fi'

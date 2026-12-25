#!/bin/sh
# Construit les cibles du cœur de simulation et lance les tests (même principe que gameplay_cpp/construire.sh de r88).
#   build/g1_sim, build/g1_tests     natif Linux                      gcc / g++ (C++20)
#   build/g1_sim.exe                 natif Windows                    x86_64-w64-mingw32 (si présent)
# Jolt Physics v5.3.0 (MIT) : téléchargé et compilé une fois dans build/jolt ; JOLT_SRC=<dossier> pour partir de sources déjà là.
# Lua : graines internes figées (luai_makeseed, pivot de table.sort) pour un comportement identique sur toutes les cibles.
set -e
cd "$(dirname "$0")"
mkdir -p build/lua_nat build/obj
LUA_DEFS="-Dluai_makeseed(L)=0 -Dl_randomizePivot()=0"
FLAGS="-std=c++20 -O2 -DJSON_NOEXCEPTION -DSOL_NO_EXCEPTIONS=1 -Iinclude -Ithird_party -Ithird_party/lua -I../warender/include"
JOLT_SRC="${JOLT_SRC:-build/jolt/src}"
JOLT_DEFS="-DJPH_CROSS_PLATFORM_DETERMINISTIC -DJPH_OBJECT_STREAM -DNDEBUG -msse4.2 -mpopcnt -mfpmath=sse -ffp-contract=off -I$JOLT_SRC"   # mêmes définitions pour la bibliothèque et pour ceux qui s'en servent
[ -d "$JOLT_SRC/Jolt" ] || git clone --quiet --depth 1 --branch v5.3.0 https://github.com/jrouwe/JoltPhysics "$JOLT_SRC"
if [ ! -f build/jolt/libJolt.a ]; then mkdir -p build/jolt/obj; find "$JOLT_SRC/Jolt" -name '*.cpp' | xargs -P "$(nproc)" -I{} sh -c "g++ -std=c++17 -O2 $JOLT_DEFS -c {} -o build/jolt/obj/\$(echo {} | tr / _).o"; ar rcs build/jolt/libJolt.a build/jolt/obj/*.o; fi
SRC="src/*.cpp ../warender/src/wr_combat.cpp ../warender/src/wr_foule.cpp ../warender/src/wr_combat_taches.cpp"   # IA de combat, partagée avec le moteur
# ---- natif
for f in third_party/lua/*.c; do o=build/lua_nat/$(basename $f .c).o; [ "$o" -nt "$f" ] || gcc -O2 -Dluai_makeseed\(L\)=0 -Dl_randomizePivot\(\)=0 -c $f -o $o; done
ls $SRC sim/g1_sim.cpp tests/test_main.cpp tests/test_strategie.cpp tests/test_conteneurs.cpp tests/test_conteneurs_ia.cpp tests/test_vehicules.cpp tests/test_armement.cpp tests/test_tir.cpp | xargs -P "$(nproc)" -I{} sh -c "g++ $FLAGS \$(case {} in *jolt*) echo $JOLT_DEFS ;; esac) -c {} -o build/obj/\$(basename {} .cpp).o"   # un fichier par cœur
COMMUN="$(ls build/lua_nat/*.o; for f in $SRC; do echo build/obj/$(basename $f .cpp).o; done) build/jolt/libJolt.a -pthread"
g++ build/obj/g1_sim.o $COMMUN -o build/g1_sim
g++ build/obj/test_main.o $COMMUN -o build/g1_tests
g++ build/obj/test_strategie.o $COMMUN -o build/g1_tests_strategie
g++ build/obj/test_conteneurs.o $COMMUN -o build/g1_tests_conteneurs
g++ build/obj/test_conteneurs_ia.o $COMMUN -o build/g1_tests_conteneurs_ia
g++ build/obj/test_vehicules.o $COMMUN -o build/g1_tests_vehicules
g++ build/obj/test_armement.o $COMMUN -o build/g1_tests_armement
g++ build/obj/test_tir.o $COMMUN -o build/g1_tests_tir
./build/g1_tests_strategie data & p=$!
./build/g1_tests_vehicules data & r=$!
./build/g1_tests_armement data & s=$!
./build/g1_tests_conteneurs data
./build/g1_tests_tir data
./build/g1_tests_conteneurs_ia data
./build/g1_tests data
wait $p
wait $r
wait $s
if command -v x86_64-w64-mingw32-g++ >/dev/null; then
  mkdir -p build/jolt/win; [ -f build/jolt/libJolt_win.a ] || { find "$JOLT_SRC/Jolt" -name '*.cpp' | xargs -P "$(nproc)" -I{} sh -c "x86_64-w64-mingw32-g++ -std=c++17 -O2 $JOLT_DEFS -c {} -o build/jolt/win/\$(echo {} | tr / _).o"; ar rcs build/jolt/libJolt_win.a build/jolt/win/*.o; }
  x86_64-w64-mingw32-g++ $FLAGS $JOLT_DEFS -static -static-libgcc -static-libstdc++ $SRC sim/g1_sim.cpp third_party/lua/*.c build/jolt/libJolt_win.a -o build/g1_sim.exe
fi
ls -la build/g1_sim build/g1_tests

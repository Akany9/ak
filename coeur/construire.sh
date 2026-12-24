#!/bin/sh
# Construit les cibles du cœur de simulation et lance les tests (même principe que gameplay_cpp/construire.sh de r88).
#   build/g1_sim, build/g1_tests     natif Linux                      gcc / g++ (C++20)
#   build/g1_sim.exe                 natif Windows                    x86_64-w64-mingw32 (si présent)
# Lua : graines internes figées (luai_makeseed, pivot de table.sort) pour un comportement identique sur toutes les cibles.
set -e
cd "$(dirname "$0")"
mkdir -p build/lua_nat build/obj
LUA_DEFS="-Dluai_makeseed(L)=0 -Dl_randomizePivot()=0"
FLAGS="-std=c++20 -O2 -DJSON_NOEXCEPTION -DSOL_NO_EXCEPTIONS=1 -Iinclude -Ithird_party -Ithird_party/lua -I../warender/include"
SRC="src/*.cpp ../warender/src/wr_combat.cpp ../warender/src/wr_combat_taches.cpp"   # IA de combat, partagée avec le moteur
# ---- natif
for f in third_party/lua/*.c; do o=build/lua_nat/$(basename $f .c).o; [ "$o" -nt "$f" ] || gcc -O2 -Dluai_makeseed\(L\)=0 -Dl_randomizePivot\(\)=0 -c $f -o $o; done
ls $SRC sim/g1_sim.cpp tests/test_main.cpp tests/test_strategie.cpp tests/test_conteneurs.cpp tests/test_conteneurs_ia.cpp tests/test_vehicules.cpp | xargs -P "$(nproc)" -I{} sh -c "g++ $FLAGS -c {} -o build/obj/\$(basename {} .cpp).o"   # un fichier par cœur
COMMUN=$(ls build/lua_nat/*.o; for f in $SRC; do echo build/obj/$(basename $f .cpp).o; done)
g++ build/obj/g1_sim.o $COMMUN -o build/g1_sim
g++ build/obj/test_main.o $COMMUN -o build/g1_tests
g++ build/obj/test_strategie.o $COMMUN -o build/g1_tests_strategie
g++ build/obj/test_conteneurs.o $COMMUN -o build/g1_tests_conteneurs
g++ build/obj/test_conteneurs_ia.o $COMMUN -o build/g1_tests_conteneurs_ia
g++ build/obj/test_vehicules.o $COMMUN -o build/g1_tests_vehicules
./build/g1_tests_strategie data & p=$!
./build/g1_tests_vehicules data & r=$!
./build/g1_tests_conteneurs data
./build/g1_tests_conteneurs_ia data
./build/g1_tests data
wait $p
wait $r
if command -v x86_64-w64-mingw32-g++ >/dev/null; then
  x86_64-w64-mingw32-g++ $FLAGS -static -static-libgcc -static-libstdc++ $SRC sim/g1_sim.cpp third_party/lua/*.c -o build/g1_sim.exe
fi
ls -la build/g1_sim build/g1_tests

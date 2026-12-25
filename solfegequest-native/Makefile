# Music Learning (C++20 / Dear ImGui) — make linux | make win   (make -j8 recommandé)
IMGUI   := third_party/imgui
SRC     := app comp_panels panels theme project catalog audio util assets skeuo svgicons piano screens notation edu fx studio banks importers omr midi_out midi_player automation_ui loops_ui score_text_ui midi_in midi_file_ui drummer_ui glass smart_ui export_ui project_ui inst_art plugin_host builtin_plugins plugins_ui plugin_window_win32 plugin_window_glfw hdsounds score_export montage montage_ui demos67 splash busy fx_presets demo565 demo_knights
IMSRC   := imgui imgui_draw imgui_tables imgui_widgets
FLAGS   := -std=c++20 -O2 -Wall -Wno-unused-function -Wno-missing-field-initializers -Wno-format-truncation -Wno-unused-result \
           -DIMGUI_DEFINE_MATH_OPERATORS -DIMGUI_ENABLE_FREETYPE -I$(IMGUI) -Ithird_party/sq_core/src -Isrc/core \
           -Ithird_party/freetype/include
# FreeType compilé dans l'exécutable (voir third_party/freetype/sq_freetype_sources.txt)
FTSRC   := $(shell cat third_party/freetype/sq_freetype_sources.txt)
FTFLAGS := -O2 -w -DFT2_BUILD_LIBRARY '-DFT_CONFIG_MODULES_H="sq_ftmodule.h"' '-DFT_CONFIG_OPTIONS_H="sq_ftoption.h"' \
           -Ithird_party/freetype -Ithird_party/freetype/include
HDRS    := src/*.hpp src/core/*.hpp third_party/sq_core/src/*.hpp
# Sons haute définition : HDBANKS=<dossier des banques> (tools/hdsounds/build.py) les ajoute à la fin de l'exécutable
HDBANKS ?=
HDAPPEND = @if [ -n "$(HDBANKS)" ]; then python3 tools/hdsounds/append_payload.py $@ $(HDBANKS) $@; fi

# ---- Linux (GLFW + OpenGL 3) : sert aux tests
LCXX    := g++
LOBJ    := $(SRC:%=build/l/%.o) $(IMSRC:%=build/l/im_%.o) build/l/main_glfw.o build/l/im_glfw.o build/l/im_gl3.o build/l/miniz.o \
           build/l/im_freetype.o $(addprefix build/l/ft_,$(notdir $(FTSRC:.c=.o)))
linux: dist/solfegequest
dist/solfegequest: $(LOBJ)
	@mkdir -p dist
	$(LCXX) $^ -lglfw -lGL -ldl -lpthread -lm -o $@
	$(HDAPPEND)
build/l/%.o: src/%.cpp $(HDRS)
	@mkdir -p build/l
	$(LCXX) $(FLAGS) -DSQ_ASSET_DIR='"$(CURDIR)/assets"' -c $< -o $@
build/l/assets.o: src/assets.cpp assets/*
	@mkdir -p build/l
	$(LCXX) $(FLAGS) -DSQ_ASSET_DIR='"$(CURDIR)/assets"' -c $< -o $@
build/l/im_%.o: $(IMGUI)/%.cpp
	@mkdir -p build/l
	$(LCXX) $(FLAGS) -c $< -o $@
build/l/im_glfw.o: $(IMGUI)/backends/imgui_impl_glfw.cpp
	$(LCXX) $(FLAGS) -c $< -o $@
build/l/im_gl3.o: $(IMGUI)/backends/imgui_impl_opengl3.cpp
	$(LCXX) $(FLAGS) -c $< -o $@
build/l/miniz.o: third_party/miniz/miniz.c
	@mkdir -p build/l
	gcc -O2 -c $< -o $@

# ---- Windows x64 (Win32 + Direct3D 11), compilation croisée MinGW-w64
CROSS   ?= x86_64-w64-mingw32
WCXX    := $(CROSS)-g++
WFLAGS  := $(FLAGS) -DUNICODE -D_UNICODE -DNOMINMAX -DWIN32_LEAN_AND_MEAN
WOBJ    := $(SRC:%=build/w/%.o) $(IMSRC:%=build/w/im_%.o) build/w/main_win32.o build/w/im_win32.o build/w/im_dx11.o build/w/miniz.o build/w/res.o \
           build/w/im_freetype.o $(addprefix build/w/ft_,$(notdir $(FTSRC:.c=.o)))
win: dist/MusicLearning.exe
dist/MusicLearning.exe: $(WOBJ)
	@mkdir -p dist
	$(WCXX) -municode -mwindows -static -static-libgcc -static-libstdc++ -s $^ \
	  -ld3d11 -ld3dcompiler -ldxgi -ldwmapi -lgdi32 -lole32 -lshell32 -lcomdlg32 -luuid -lwinmm -o $@
	$(HDAPPEND)
build/w/%.o: src/%.cpp $(HDRS)
	@mkdir -p build/w
	$(WCXX) $(WFLAGS) -c $< -o $@
build/w/im_%.o: $(IMGUI)/%.cpp
	@mkdir -p build/w
	$(WCXX) $(WFLAGS) -c $< -o $@
build/w/im_win32.o: $(IMGUI)/backends/imgui_impl_win32.cpp
	$(WCXX) $(WFLAGS) -c $< -o $@
build/w/im_dx11.o: $(IMGUI)/backends/imgui_impl_dx11.cpp
	$(WCXX) $(WFLAGS) -c $< -o $@
build/w/miniz.o: third_party/miniz/miniz.c
	@mkdir -p build/w
	$(CROSS)-gcc -O2 -c $< -o $@
build/w/res.o: res/app.rc src/resource_ids.h assets/* res/app.ico res/app.manifest
	@mkdir -p build/w
	$(CROSS)-windres --codepage=65001 -I src -O coff $< -o $@

build/l/im_freetype.o: $(IMGUI)/misc/freetype/imgui_freetype.cpp
	@mkdir -p build/l
	$(LCXX) $(FLAGS) -c $< -o $@
build/w/im_freetype.o: $(IMGUI)/misc/freetype/imgui_freetype.cpp
	@mkdir -p build/w
	$(WCXX) $(WFLAGS) -c $< -o $@
vpath %.c $(sort $(dir $(FTSRC:%=third_party/freetype/%)))
build/l/ft_%.o: %.c
	@mkdir -p build/l
	gcc $(FTFLAGS) -c $< -o $@
build/w/ft_%.o: %.c
	@mkdir -p build/w
	$(CROSS)-gcc $(FTFLAGS) -c $< -o $@

clean:
	rm -rf build dist
.PHONY: linux win clean

# Tests du noyau audio « solfege_quest_core » (third_party/sq_core) : décodeur NCW, atlas UI, télémétrie
test-core:
	@mkdir -p build/t
	@for t in ncw_roundtrip ui_atlas telemetry; do \
	  g++ -std=c++20 -O2 -Wall -Wextra -Wno-unused-parameter -UNDEBUG -Ithird_party/sq_core/src third_party/sq_core/tests/$$t.cpp -o build/t/$$t -pthread && ./build/t/$$t | tail -1 || exit 1; \
	done
.PHONY: test-core

# Music Learning (version native C++20) — construction CMake.
#
#   Noyau + tests seuls, sous sanitizers :
#     cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug -DSQ_SANITIZE=ON -DSQ_BUILD_UI=OFF
#     cmake --build build -j --target test_ncw_roundtrip test_ui_atlas test_telemetry test_auto_slicer
#     ctest --test-dir build --output-on-failure
#   Application complète (Linux : GLFW + OpenGL 3 ; Windows : Win32 + Direct3D 11) :
#     cmake -S . -B build-ui -DSQ_BUILD_UI=ON && cmake --build build-ui -j
#
# Le Makefile historique (make linux / make win) reste disponible pour la compilation croisée MinGW.
cmake_minimum_required(VERSION 3.16)
project(solfege_quest CXX C)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(SQ_SANITIZE "Active TSan/UBSan sur les tests du noyau" OFF)
option(SQ_BUILD_UI "Construit l'application avec son interface graphique" ON)

if(MSVC)
  add_compile_options(/W4 /utf-8)
else()
  add_compile_options(-Wall -Wextra -Wno-unused-parameter)
endif()

# ---------------------------------------------------------------- noyau audio (en-têtes seuls)
add_library(sq_audio_engine INTERFACE)
target_include_directories(sq_audio_engine INTERFACE third_party/sq_core/src src/core)
target_compile_features(sq_audio_engine INTERFACE cxx_std_20)
if(UNIX)
  find_package(Threads REQUIRED)
  target_link_libraries(sq_audio_engine INTERFACE Threads::Threads)
endif()

# ---------------------------------------------------------------- outil d'empaquetage .sqbank
if(EXISTS ${CMAKE_SOURCE_DIR}/tools/sqbank_packer.cpp)
  add_executable(sqbank_packer tools/sqbank_packer.cpp src/midi_out.cpp)
  target_link_libraries(sqbank_packer PRIVATE sq_audio_engine)
  if(WIN32)
    target_link_libraries(sqbank_packer PRIVATE winmm ole32)   # MIDI Out (winmm), WASAPI (COM)
  else()
    target_link_libraries(sqbank_packer PRIVATE ${CMAKE_DL_LIBS} m)
  endif()
endif()

# ---------------------------------------------------------------- tests
enable_testing()
# miniz (inflate/deflate) pour les tests qui lisent des PDF et des PNG
add_library(sq_miniz STATIC third_party/miniz/miniz.c)
set_source_files_properties(third_party/miniz/miniz.c PROPERTIES LANGUAGE C COMPILE_OPTIONS "-w")
set(SQ_TESTS ncw_roundtrip ui_atlas telemetry)
foreach(extra auto_slicer auto_sampler music omr automation rhythm_input score_markdown fx_chain user_loops midi_schedule midi_theory drummer audio_export accomp glide pedal legato analog)
  if(EXISTS ${CMAKE_SOURCE_DIR}/tests/${extra}.cpp)
    list(APPEND SQ_TESTS ${extra})
  endif()
endforeach()
foreach(t IN LISTS SQ_TESTS)
  if(EXISTS ${CMAKE_SOURCE_DIR}/tests/${t}.cpp)
    add_executable(test_${t} tests/${t}.cpp)
  else()
    add_executable(test_${t} third_party/sq_core/tests/${t}.cpp)
  endif()
  if(t STREQUAL "fx_chain")
    target_sources(test_${t} PRIVATE src/fx.cpp)
  endif()
  if(t STREQUAL "midi_theory")
    target_sources(test_${t} PRIVATE src/midi_in.cpp)
    find_package(Threads REQUIRED)
    target_link_libraries(test_${t} PRIVATE Threads::Threads)
    if(WIN32)
      target_link_libraries(test_${t} PRIVATE winmm)
    endif()
  endif()
  target_link_libraries(test_${t} PRIVATE sq_audio_engine sq_miniz)
  target_compile_options(test_${t} PRIVATE -UNDEBUG)
  add_test(NAME ${t} COMMAND test_${t})
  set_tests_properties(${t} PROPERTIES TIMEOUT 300)
  if(SQ_SANITIZE AND NOT MSVC)
    target_compile_options(test_${t} PRIVATE -fsanitize=thread,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer -g)
    target_link_options(test_${t} PRIVATE -fsanitize=thread,undefined)
  endif()
endforeach()

# ---------------------------------------------------------------- hôte de plug-ins (CLAP, VST3) et plug-ins de test
set(SQ_PLUGDIR ${CMAKE_BINARY_DIR}/testplugins)
add_library(sq_test_sine_clap MODULE tests/plugins/test_synth_clap.cpp)
set_target_properties(sq_test_sine_clap PROPERTIES PREFIX "" SUFFIX ".clap" OUTPUT_NAME "sq_test_sine"
  LIBRARY_OUTPUT_DIRECTORY ${SQ_PLUGDIR} CXX_VISIBILITY_PRESET hidden)
if(WIN32)
  set(SQ_VST3_ARCH x86_64-win)
  set(SQ_VST3_SUFFIX ".vst3")
else()
  set(SQ_VST3_ARCH x86_64-linux)
  set(SQ_VST3_SUFFIX ".so")
  find_package(X11)
  if(X11_FOUND)
    target_link_libraries(sq_test_sine_clap PRIVATE ${X11_LIBRARIES})
  endif()
endif()
add_library(sq_test_sine_vst3 MODULE tests/plugins/test_synth_vst3.cpp)
set_target_properties(sq_test_sine_vst3 PROPERTIES PREFIX "" SUFFIX ${SQ_VST3_SUFFIX} OUTPUT_NAME "sq_test_sine"
  LIBRARY_OUTPUT_DIRECTORY ${SQ_PLUGDIR}/sq_test_sine.vst3/Contents/${SQ_VST3_ARCH} CXX_VISIBILITY_PRESET hidden)
add_executable(test_plugin_host tests/plugin_host.cpp src/plugin_host.cpp src/builtin_plugins.cpp)
target_link_libraries(test_plugin_host PRIVATE sq_audio_engine ${CMAKE_DL_LIBS})
target_include_directories(test_plugin_host PRIVATE src)
target_compile_definitions(test_plugin_host PRIVATE SQ_TEST_CLAP="${SQ_PLUGDIR}/sq_test_sine.clap"
  SQ_TEST_VST3="${SQ_PLUGDIR}/sq_test_sine.vst3" SQ_TEST_PLUGDIR="${SQ_PLUGDIR}")
target_compile_options(test_plugin_host PRIVATE -UNDEBUG)
add_dependencies(test_plugin_host sq_test_sine_clap sq_test_sine_vst3)
add_test(NAME plugin_host COMMAND test_plugin_host)

# montage façon Premiere / After Effects (logique pure)
add_executable(test_montage tests/montage.cpp src/montage.cpp src/project.cpp src/util.cpp)
target_link_libraries(test_montage PRIVATE sq_audio_engine sq_miniz)
target_include_directories(test_montage PRIVATE src)
target_compile_options(test_montage PRIVATE -UNDEBUG)
add_test(NAME montage COMMAND test_montage)

# sons haute définition inclus (charge utile en fin d'exécutable)
add_executable(test_hd_payload tests/hd_payload.cpp src/hdsounds.cpp)
target_link_libraries(test_hd_payload PRIVATE sq_audio_engine)
target_include_directories(test_hd_payload PRIVATE src)
target_compile_options(test_hd_payload PRIVATE -UNDEBUG)
add_test(NAME hd_payload COMMAND test_hd_payload)
set_tests_properties(plugin_host PROPERTIES TIMEOUT 120)
if(SQ_SANITIZE AND NOT MSVC)
  target_compile_options(test_plugin_host PRIVATE -fsanitize=thread,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer -g)
  target_link_options(test_plugin_host PRIVATE -fsanitize=thread,undefined)
endif()

# ---------------------------------------------------------------- application
if(SQ_BUILD_UI)
  set(IMGUI third_party/imgui)
  # FreeType (hinting des polices), compilé dans l'exécutable : TrueType + CFF, rendu lissé, auto-hinter
  file(READ third_party/freetype/sq_freetype_sources.txt SQ_FT_LIST)
  string(REGEX REPLACE "[ \n]+" ";" SQ_FT_LIST "${SQ_FT_LIST}")
  list(FILTER SQ_FT_LIST EXCLUDE REGEX "^$")
  list(TRANSFORM SQ_FT_LIST PREPEND third_party/freetype/)
  add_library(sq_freetype STATIC ${SQ_FT_LIST})
  set_target_properties(sq_freetype PROPERTIES LINKER_LANGUAGE C)
  target_compile_options(sq_freetype PRIVATE -w)
  target_compile_definitions(sq_freetype PRIVATE FT2_BUILD_LIBRARY
    "FT_CONFIG_MODULES_H=\"sq_ftmodule.h\"" "FT_CONFIG_OPTIONS_H=\"sq_ftoption.h\"")
  target_include_directories(sq_freetype PUBLIC third_party/freetype/include PRIVATE third_party/freetype)
  file(GLOB SQ_APP_CPP CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/src/*.cpp)
  list(FILTER SQ_APP_CPP EXCLUDE REGEX "main_(glfw|win32)\\.cpp$")
  set(SQ_APP_SOURCES ${SQ_APP_CPP}
    ${IMGUI}/imgui.cpp ${IMGUI}/imgui_draw.cpp ${IMGUI}/imgui_tables.cpp ${IMGUI}/imgui_widgets.cpp
    ${IMGUI}/misc/freetype/imgui_freetype.cpp third_party/miniz/miniz.c)
  if(WIN32)
    add_executable(SolfegeQuest WIN32 ${SQ_APP_SOURCES} src/main_win32.cpp
      ${IMGUI}/backends/imgui_impl_win32.cpp ${IMGUI}/backends/imgui_impl_dx11.cpp res/app.rc)
    target_link_libraries(SolfegeQuest PRIVATE d3d11 d3dcompiler dxgi dwmapi gdi32 ole32 shell32 comdlg32 uuid winmm)
  else()
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(GLFW REQUIRED glfw3)
    find_package(OpenGL REQUIRED)
    add_executable(SolfegeQuest ${SQ_APP_SOURCES} src/main_glfw.cpp
      ${IMGUI}/backends/imgui_impl_glfw.cpp ${IMGUI}/backends/imgui_impl_opengl3.cpp)
    target_include_directories(SolfegeQuest PRIVATE ${GLFW_INCLUDE_DIRS})
    target_link_libraries(SolfegeQuest PRIVATE ${GLFW_LIBRARIES} OpenGL::GL ${CMAKE_DL_LIBS})
    # ressources embarquées par .incbin : chemin des fichiers
    set_source_files_properties(src/assets.cpp PROPERTIES COMPILE_DEFINITIONS "SQ_ASSET_DIR=\"${CMAKE_SOURCE_DIR}/assets\""
                                OBJECT_DEPENDS "${CMAKE_SOURCE_DIR}/assets/edu.json;${CMAKE_SOURCE_DIR}/assets/data.json;${CMAKE_SOURCE_DIR}/assets/instart.bin;${CMAKE_SOURCE_DIR}/assets/homeart.bin;${CMAKE_SOURCE_DIR}/assets/logo.bin;${CMAKE_SOURCE_DIR}/assets/bwv565.json;${CMAKE_SOURCE_DIR}/assets/knights.json")
  endif()
  target_include_directories(SolfegeQuest PRIVATE ${IMGUI} ${IMGUI}/backends third_party src)
  target_compile_definitions(SolfegeQuest PRIVATE IMGUI_DEFINE_MATH_OPERATORS IMGUI_ENABLE_FREETYPE)
  target_link_libraries(SolfegeQuest PRIVATE sq_audio_engine sq_freetype)
endif()

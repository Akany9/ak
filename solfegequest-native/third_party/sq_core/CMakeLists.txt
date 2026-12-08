cmake_minimum_required(VERSION 3.16)
project(solfege_quest_core CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(SQ_SANITIZE "Active TSan/UBSan sur les cibles de test" OFF)

if(MSVC)
  add_compile_options(/W4 /utf-8)
else()
  add_compile_options(-Wall -Wextra -Wno-unused-parameter)
endif()

# Noyau: header-only, aucune dependance graphique ni reseau.
add_library(sq_audio_engine INTERFACE)
target_include_directories(sq_audio_engine INTERFACE src)
target_compile_features(sq_audio_engine INTERFACE cxx_std_20)
if(UNIX)
  target_link_libraries(sq_audio_engine INTERFACE pthread)
endif()

enable_testing()

foreach(t IN ITEMS ncw_roundtrip ui_atlas telemetry)
  add_executable(test_${t} tests/${t}.cpp)
  target_link_libraries(test_${t} PRIVATE sq_audio_engine)
  target_compile_options(test_${t} PRIVATE -UNDEBUG)
  add_test(NAME ${t} COMMAND test_${t})
  set_tests_properties(${t} PROPERTIES TIMEOUT 120)
  if(SQ_SANITIZE AND NOT MSVC)
    target_compile_options(test_${t} PRIVATE -fsanitize=thread,undefined -g)
    target_link_options(test_${t} PRIVATE -fsanitize=thread,undefined)
  endif()
endforeach()

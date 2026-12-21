# The game itself, built from code translated from the user's own disc.
#
# Nothing here builds unless RETRICKY_BUILD_GAME is ON, because it needs the
# translated C files, which only exist on a machine that has run:
#   1. rtinstall extract <disc image> game-data
#   2. python tools/lifter/lift.py --xbe game-data/default.xbe --work build/lift
#
# Produces the `retricky` executable: the translated code, linked with the
# runtime through game/main/lifted_code_bridge.c.

set(RETRICKY_RECOMP_DIR "${PROJECT_SOURCE_DIR}/game/recomp/generated"
    CACHE PATH "Folder holding the C files written by tools/lifter/lift.py")

file(GLOB RECOMP_SOURCES CONFIGURE_DEPENDS "${RETRICKY_RECOMP_DIR}/*.c")
if(NOT RECOMP_SOURCES)
    message(FATAL_ERROR
        "RETRICKY_BUILD_GAME is ON but there are no translated C files in ${RETRICKY_RECOMP_DIR}. "
        "Run tools/lifter/lift.py first (see game/CMakeLists.txt).")
endif()

# The translated code. It is machine-generated: warnings in it are not ours to
# fix, and its files are large.
add_library(retricky_game_recomp STATIC ${RECOMP_SOURCES})
target_include_directories(retricky_game_recomp PRIVATE "${RETRICKY_RECOMP_DIR}")
if(MSVC)
    target_compile_options(retricky_game_recomp PRIVATE /w /bigobj)
else()
    target_compile_options(retricky_game_recomp PRIVATE -w)
    target_link_libraries(retricky_game_recomp PUBLIC m)
endif()

include(Sdl3)
include(EmbedFiles)

# The shaders, compiled from game/shaders by tools/shaders/compile_shaders.py.
file(GLOB RETRICKY_COMPILED_SHADERS CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/shaders/compiled/*")
retricky_embed_files("${CMAKE_CURRENT_BINARY_DIR}/generated/compiled_shaders.h"
    ${RETRICKY_COMPILED_SHADERS})
# The vertex shader's source too, compiled while the game runs alongside the
# shaders written for the game's own (see main/program_shader_cache.h).
retricky_embed_files("${CMAKE_CURRENT_BINARY_DIR}/generated/shader_sources.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/shaders/screen.vert.hlsl")

add_executable(retricky
    main/combiner_shader.cpp
    main/game_cheats.cpp
    main/game_input.cpp
    main/game_window.cpp
    main/gpu_drawer.cpp
    main/main.cpp
    main/lifted_code_bridge.c
    main/program_shader.cpp
    main/program_shader_cache.cpp
    main/replaced_functions.cpp
    main/replaced_direct3d.cpp
    main/replaced_directsound.cpp
    main/software_drawer.cpp
    main/texture_decoder.cpp
    main/vertex_program.cpp
    main/xbox_texture.cpp)
# Only Windows has a shader compiler built in (see main/shader_compiler.h).
# It is loaded while the game runs, so nothing more is linked.
if(WIN32)
    target_sources(retricky PRIVATE main/shader_compiler_windows.cpp)
else()
    target_sources(retricky PRIVATE main/shader_compiler_none.cpp)
endif()
target_link_libraries(retricky PRIVATE
    retricky_game_recomp retricky::kernel retricky::settings SDL3::SDL3-static)
# SYSTEM: the bridge includes the generated header, whose warnings are not ours.
target_include_directories(retricky SYSTEM PRIVATE "${RETRICKY_RECOMP_DIR}")
target_include_directories(retricky PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
retricky_set_warnings(retricky)

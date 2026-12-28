# The game itself: the `retricky` executable. There are two ways to build it.
#
# RETRICKY_BUILD_GAME: for developers. The code translated from the disc is
# part of the program. This needs the translated C files, which only exist on a
# machine that has run:
#   1. rtinstall extract <disc image> game-data
#   2. python tools/lifter/lift.py --xbe game-data/default.xbe --work build/lift
# The result holds the game's own code and must never be shared.
#
# RETRICKY_BUILD_RELEASE_GAME: for releases. Nothing from the disc is needed or
# included. The program loads the translated code from a library that is built
# on the player's PC (see library/game_code_interface.h).

if(RETRICKY_BUILD_GAME)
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
        # /Ob1: the helpers marked inline are what matters here, and letting the
        # compiler pick more to inline takes it very long in files this large.
        target_compile_options(retricky_game_recomp PRIVATE /w /bigobj /Ob1)
    else()
        target_compile_options(retricky_game_recomp PRIVATE -w)
        target_link_libraries(retricky_game_recomp PUBLIC m)
    endif()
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
# SMAA's two lookup pictures, for smooth edges (see third_party/smaa).
retricky_embed_files("${CMAKE_CURRENT_BINARY_DIR}/generated/smaa_textures.h"
    "${PROJECT_SOURCE_DIR}/third_party/smaa/smaa_area.bin"
    "${PROJECT_SOURCE_DIR}/third_party/smaa/smaa_search.bin")

add_executable(retricky
    main/always_boost.cpp
    main/always_tricky.cpp
    main/benchmark.cpp
    main/button_prompts.cpp
    main/cheat_title.cpp
    main/combiner_shader.cpp
    main/controller_pictures.cpp
    main/controller_sheets.cpp
    main/custom_map_packages.cpp
    main/custom_map_records.cpp
    main/custom_maps.cpp
    main/custom_texture_choices.cpp
    main/custom_texture_packages.cpp
    main/custom_texture_pictures.cpp
    main/custom_textures.cpp
    main/frame_blender.cpp
    main/game_archive.cpp
    main/game_cheats.cpp
    main/game_input.cpp
    main/game_menus.cpp
    main/game_pictures.cpp
    main/game_window.cpp
    main/gpu_drawer.cpp
    main/gpu_timer.cpp
    main/json.cpp
    main/main.cpp
    main/menu_list.cpp
    main/mod_texts.cpp
    main/live_settings.cpp
    main/hd_textures.cpp
    main/own_pictures.cpp
    main/program_shader.cpp
    main/program_shader_cache.cpp
    main/light_visibility.cpp
    main/r3_menu.cpp
    main/race_hud.cpp
    main/hud_parts.cpp
    main/intro_videos.cpp
    main/race_menus.cpp
    main/race_riders.cpp
    main/replaced_functions.cpp
    main/replaced_direct3d.cpp
    main/replaced_directsound.cpp
    main/rider_stats.cpp
    main/settings_menu.cpp
    main/shoulder_grabs.cpp
    main/software_drawer.cpp
    main/texture_bank.cpp
    main/texture_decoder.cpp
    main/title_filler.cpp
    main/title_picture.cpp
    main/vertex_program.cpp
    main/vertex_store.cpp
    main/wrapped_functions.cpp
    main/xbox_texture.cpp)
# Only Windows has a shader compiler built in (see main/shader_compiler.h).
# It is loaded while the game runs, so nothing more is linked. Only Windows
# tells how full the graphics card's memory is, too (see main/card_memory.h).
# The .rc file gives the program its icon.
if(WIN32)
    target_sources(retricky PRIVATE
        retricky.rc
        main/card_memory_windows.cpp
        main/shader_compiler_windows.cpp)
    target_link_libraries(retricky PRIVATE dxgi)
else()
    target_sources(retricky PRIVATE
        main/card_memory_none.cpp
        main/shader_compiler_none.cpp)
endif()

if(MSVC)
    target_sources(retricky PRIVATE "${PROJECT_SOURCE_DIR}/cmake/utf-8.manifest")
endif()

if(RETRICKY_BUILD_GAME)
    target_sources(retricky PRIVATE main/game_code_linked.cpp main/lifted_code_bridge.c)
    target_link_libraries(retricky PRIVATE retricky_game_recomp)
    # SYSTEM: the bridge includes the generated header, whose warnings are not ours.
    target_include_directories(retricky SYSTEM PRIVATE "${RETRICKY_RECOMP_DIR}")
else()
    # The names of the functions ReTricky supplies to the game code. The same
    # list goes into the library when it is built from the disc.
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    file(GLOB GAME_CODE_LIBRARY_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/library/*")
    add_custom_command(
        OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/replaced_function_list.h"
        COMMAND Python3::Interpreter "${PROJECT_SOURCE_DIR}/tools/lifter/build_game_code.py"
            write-list "${CMAKE_CURRENT_BINARY_DIR}/generated/replaced_function_list.h"
        DEPENDS
            "${PROJECT_SOURCE_DIR}/tools/lifter/build_game_code.py"
            "${PROJECT_SOURCE_DIR}/tools/lifter/lift.py"
            "${CMAKE_CURRENT_SOURCE_DIR}/main/lifted_code_bridge.c"
            "${PROJECT_SOURCE_DIR}/runtime/kernel/include/retricky/kernel/guest_registers.h"
            "${PROJECT_SOURCE_DIR}/runtime/kernel/include/retricky/kernel/lifted_code_hooks.h"
            ${GAME_CODE_LIBRARY_SOURCES}
        VERBATIM)
    target_sources(retricky PRIVATE
        main/game_code_loader.cpp
        "${CMAKE_CURRENT_BINARY_DIR}/generated/replaced_function_list.h")
    target_include_directories(retricky PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/library")
endif()

target_link_libraries(retricky PRIVATE
    retricky::input retricky::kernel retricky::settings retricky::textures
    SDL3::SDL3-static)
target_include_directories(retricky PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
retricky_set_warnings(retricky)

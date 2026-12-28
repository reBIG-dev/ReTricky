# ReTricky top-level build.
# See docs/building/README.md for how to configure and build on each platform.

cmake_minimum_required(VERSION 3.24)

project(ReTricky
    VERSION 1.1 # As players see it: 1.0, 1.1 for fixes, 2.0 for something big.
    DESCRIPTION "Everything that makes SSX Tricky great, rebuilt independently for modern PCs."
    LANGUAGES C CXX)

if(NOT PROJECT_VERSION_PATCH)
    set(PROJECT_VERSION_PATCH 0) # A version may have two numbers: 1.1 is 1.1.0.
endif()

# Language standards: C++20 for our code, C11 for generated game code.
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

# The game's physics must come out as on the Xbox. Clang for Apple silicon joins a
# multiplication and an addition into one step, which rounds differently.
if(APPLE)
    add_compile_options(-ffp-contract=off)
endif()

# Lets editors and clang-tidy find include paths.
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(RETRICKY_BUILD_TESTS "Build the unit tests" ON)
option(RETRICKY_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)
option(RETRICKY_BUILD_GAME "Build the game from translated code (needs tools/lifter/lift.py to have run)" OFF)
option(RETRICKY_BUILD_RELEASE_GAME "Build the game without any code from the disc, for releases (see game/CMakeLists.txt)" OFF)
option(RETRICKY_BUILD_LAUNCHER "Build the launcher (downloads SDL3, RmlUi and FreeType)" OFF)
option(RETRICKY_SELF_UPDATE "Let the launcher download and install new releases (for published releases only)" OFF)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(CompilerWarnings)

if(RETRICKY_BUILD_RELEASE_GAME)
    include(HideBuildFolder)
endif()

add_subdirectory(runtime)
add_subdirectory(modding)
add_subdirectory(settings)
add_subdirectory(ipc)
add_subdirectory(integrations/discord)
add_subdirectory(textures)
add_subdirectory(tools)

if(RETRICKY_BUILD_GAME AND RETRICKY_BUILD_RELEASE_GAME)
    message(FATAL_ERROR "Choose RETRICKY_BUILD_GAME or RETRICKY_BUILD_RELEASE_GAME, not both")
endif()

if(RETRICKY_BUILD_GAME OR RETRICKY_BUILD_RELEASE_GAME OR RETRICKY_BUILD_LAUNCHER)
    add_subdirectory(input)
endif()

if(RETRICKY_BUILD_GAME OR RETRICKY_BUILD_RELEASE_GAME)
    add_subdirectory(game)
endif()

if(RETRICKY_BUILD_LAUNCHER)
    add_subdirectory(launcher)
endif()

if(RETRICKY_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

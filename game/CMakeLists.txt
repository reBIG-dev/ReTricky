# The game itself, built from code translated from the user's own disc.
#
# Nothing here builds unless RETRICKY_BUILD_GAME is ON, because it needs the
# translated C files, which only exist on a machine that has run:
#   1. rtinstall extract <disc image> game-data
#   2. python tools/lifter/lift.py --xbe game-data/default.xbe --work build/lift
#
# For now (milestone 1.3) this compiles the translated code into a library, to
# prove it builds with each compiler. Linking it into a runnable game needs the
# runtime from milestone 1.4.

set(RETRICKY_RECOMP_DIR "${PROJECT_SOURCE_DIR}/game/recomp/generated"
    CACHE PATH "Folder holding the C files written by tools/lifter/lift.py")

file(GLOB RECOMP_SOURCES CONFIGURE_DEPENDS "${RETRICKY_RECOMP_DIR}/*.c")
if(NOT RECOMP_SOURCES)
    message(FATAL_ERROR
        "RETRICKY_BUILD_GAME is ON but there are no translated C files in ${RETRICKY_RECOMP_DIR}. "
        "Run tools/lifter/lift.py first (see game/CMakeLists.txt).")
endif()

add_library(retricky_game_recomp STATIC ${RECOMP_SOURCES})
target_include_directories(retricky_game_recomp PRIVATE "${RETRICKY_RECOMP_DIR}")

# The translated code is machine-generated: warnings in it are not ours to fix,
# and its files are large.
if(MSVC)
    target_compile_options(retricky_game_recomp PRIVATE /w /bigobj)
else()
    target_compile_options(retricky_game_recomp PRIVATE -w)
endif()

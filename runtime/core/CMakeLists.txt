# retricky_core: basic facts about the build and the platform it runs on,
# SHA-256 hashing, logging, crash reports, settings files and the game's
# (guest) memory.

configure_file(
    src/version.h.in
    "${CMAKE_CURRENT_BINARY_DIR}/generated/retricky/core/version.h"
    @ONLY)

add_library(retricky_core
    src/build_info.cpp
    src/crash_handler.cpp
    src/guest_memory.cpp
    src/log.cpp
    src/settings_file.cpp
    src/sha1.cpp
    src/sha256.cpp)

add_library(retricky::core ALIAS retricky_core)

target_include_directories(retricky_core
    PUBLIC
        include
        "${CMAKE_CURRENT_BINARY_DIR}/generated")

retricky_set_warnings(retricky_core)

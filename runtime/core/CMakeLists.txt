# retricky_core: basic facts about the build and the platform it runs on,
# and SHA-256 hashing.
# Later milestones add guest memory, logging and timing here.

configure_file(
    src/version.h.in
    "${CMAKE_CURRENT_BINARY_DIR}/generated/retricky/core/version.h"
    @ONLY)

add_library(retricky_core
    src/build_info.cpp
    src/sha256.cpp)

add_library(retricky::core ALIAS retricky_core)

target_include_directories(retricky_core
    PUBLIC
        include
        "${CMAKE_CURRENT_BINARY_DIR}/generated")

retricky_set_warnings(retricky_core)

# SDL3 (zlib licence, approved in D-004): the game window, and later input,
# sound and the GPU.
#
# The source is downloaded from SDL's official release, checked against the hash
# below and built as part of ReTricky, so every platform uses the same version.
# To build without internet, download the archive yourself and pass
#   -DFETCHCONTENT_SOURCE_DIR_SDL3=<folder you unpacked it to>

include(FetchContent)

set(RETRICKY_SDL3_VERSION 3.4.22)

# Only the parts ReTricky needs: a static library, no tests or examples.
set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
set(SDL_TESTS OFF CACHE BOOL "" FORCE)
set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
set(SDL_INSTALL OFF CACHE BOOL "" FORCE)

FetchContent_Declare(SDL3
    URL "https://github.com/libsdl-org/SDL/releases/download/release-${RETRICKY_SDL3_VERSION}/SDL3-${RETRICKY_SDL3_VERSION}.tar.gz"
    URL_HASH SHA256=60311d7eb782ba4db8dcf29c01c25e04071973a464a31dd96016dcdbe3ec9427
    DOWNLOAD_EXTRACT_TIMESTAMP ON
    # Three changes of ReTricky's own. Not run for a folder you unpacked yourself.
    PATCH_COMMAND "${CMAKE_COMMAND}" -P "${CMAKE_CURRENT_LIST_DIR}/KeepPicturesOnTheCard.cmake"
        COMMAND "${CMAKE_COMMAND}" -P "${CMAKE_CURRENT_LIST_DIR}/ReuseSamplers.cmake"
        COMMAND "${CMAKE_COMMAND}" -P "${CMAKE_CURRENT_LIST_DIR}/ExactShaderMaths.cmake"
    SYSTEM)
# SDL prints a long list of its settings while configuring; keep it quiet.
# Warnings and errors still show.
set(RETRICKY_SAVED_LOG_LEVEL "${CMAKE_MESSAGE_LOG_LEVEL}")
set(CMAKE_MESSAGE_LOG_LEVEL WARNING)
FetchContent_MakeAvailable(SDL3)
set(CMAKE_MESSAGE_LOG_LEVEL "${RETRICKY_SAVED_LOG_LEVEL}")

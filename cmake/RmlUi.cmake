# RmlUi (MIT, approved in D-005) and FreeType (FreeType Licence, approved
# 2026-12-21): the launcher's screens and its text.
#
# Both are downloaded and built as part of ReTricky when the launcher is built,
# so every platform uses the same versions. FreeType comes from its official
# release, checked against the hash below; RmlUi from its Git repository at
# the commit of its 6.3 release. To build without internet, download them
# yourself and pass
#   -DFETCHCONTENT_SOURCE_DIR_FREETYPE=<folder you unpacked FreeType to>
#   -DFETCHCONTENT_SOURCE_DIR_RMLUI=<folder holding RmlUi 6.3>

include(FetchContent)

set(RETRICKY_FREETYPE_VERSION 2.13.3)

# FreeType on its own: no compressed or PNG fonts, no text shaping.
set(FT_DISABLE_ZLIB ON CACHE BOOL "" FORCE)
set(FT_DISABLE_BZIP2 ON CACHE BOOL "" FORCE)
set(FT_DISABLE_PNG ON CACHE BOOL "" FORCE)
set(FT_DISABLE_HARFBUZZ ON CACHE BOOL "" FORCE)
set(FT_DISABLE_BROTLI ON CACHE BOOL "" FORCE)
set(SKIP_INSTALL_ALL ON CACHE BOOL "" FORCE)

FetchContent_Declare(FreeType
    URL "https://download.savannah.gnu.org/releases/freetype/freetype-${RETRICKY_FREETYPE_VERSION}.tar.xz"
        "https://sourceforge.net/projects/freetype/files/freetype2/${RETRICKY_FREETYPE_VERSION}/freetype-${RETRICKY_FREETYPE_VERSION}.tar.xz/download"
    URL_HASH SHA256=0550350666d427c74daeb85d5ac7bb353acba5f76956395995311a9c6f063289
    DOWNLOAD_NAME "freetype-${RETRICKY_FREETYPE_VERSION}.tar.xz"
    DOWNLOAD_EXTRACT_TIMESTAMP ON
    SYSTEM)

# RmlUi as a static library with FreeType for its text; no samples or tests.
set(RMLUI_FONT_ENGINE "freetype" CACHE STRING "" FORCE)
set(RMLUI_SAMPLES OFF CACHE BOOL "" FORCE)
set(RMLUI_LUA_BINDINGS OFF CACHE BOOL "" FORCE)
set(RMLUI_PRECOMPILED_HEADERS OFF CACHE BOOL "" FORCE)
set(RMLUI_THIRDPARTY_CONTAINERS ON CACHE BOOL "" FORCE)

FetchContent_Declare(RmlUi
    GIT_REPOSITORY "https://github.com/mikke89/RmlUi.git"
    GIT_TAG ba95ffe8bfb6370efb2cdcca927eaad4710c5413 # The 6.3 release.
    SYSTEM)

# Both print their settings while configuring; keep them quiet. Warnings and
# errors still show.
set(RETRICKY_SAVED_LOG_LEVEL "${CMAKE_MESSAGE_LOG_LEVEL}")
set(CMAKE_MESSAGE_LOG_LEVEL WARNING)
# Static libraries only, for these two (the setting is put back after).
set(RETRICKY_SAVED_SHARED_LIBS "${BUILD_SHARED_LIBS}")
set(BUILD_SHARED_LIBS OFF)

FetchContent_MakeAvailable(FreeType)
# RmlUi looks for FreeType by this name; give it the one just built.
if(NOT TARGET Freetype::Freetype)
    add_library(Freetype::Freetype ALIAS freetype)
endif()
FetchContent_MakeAvailable(RmlUi)

set(BUILD_SHARED_LIBS "${RETRICKY_SAVED_SHARED_LIBS}")
set(CMAKE_MESSAGE_LOG_LEVEL "${RETRICKY_SAVED_LOG_LEVEL}")

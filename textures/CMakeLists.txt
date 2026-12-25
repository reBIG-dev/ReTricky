# retricky_textures: HD textures. The launcher imports a pack that the player has
# downloaded, and the game reads the imported files. No pack is part of
# ReTricky, only lists of which file stands for which of the game's textures
# (assets/texture-packs).

include(EmbedFiles)
retricky_embed_files("${CMAKE_CURRENT_BINARY_DIR}/generated/texture_pack_lists.h"
    "${PROJECT_SOURCE_DIR}/assets/texture-packs/bl4ckh4nd.txt")

find_package(Threads REQUIRED)

add_library(retricky_textures
    src/bc7.cpp
    src/texture_file.cpp
    src/texture_pack.cpp)

add_library(retricky::textures ALIAS retricky_textures)

target_include_directories(retricky_textures PUBLIC include)
target_include_directories(retricky_textures PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
target_link_libraries(retricky_textures PRIVATE Threads::Threads)

retricky_set_warnings(retricky_textures)

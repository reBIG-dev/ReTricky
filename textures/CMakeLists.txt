# retricky_textures: HD textures. The launcher finds the packs that the player has put in
# mods/texturepacks, and the game reads their pictures. No pack is part of ReTricky,
# only a list of which file stands for which of the game's textures
# (assets/texture-packs).

include(EmbedFiles)
retricky_embed_files("${CMAKE_CURRENT_BINARY_DIR}/generated/texture_pack_lists.h"
    "${PROJECT_SOURCE_DIR}/assets/texture-packs/bl4ckh4nd.txt")

add_library(retricky_textures
    src/bc7.cpp
    src/texture_file.cpp
    src/texture_pack.cpp)

add_library(retricky::textures ALIAS retricky_textures)

target_include_directories(retricky_textures PUBLIC include)
target_include_directories(retricky_textures PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")

retricky_set_warnings(retricky_textures)

# retricky_modding: the player's mods. Finds the maps, outfits, boards and menu pictures in
# the mods folder, and keeps which of them are on. The launcher shows and changes that on
# its Mods screen, and the game uses what is on.

add_library(retricky_modding
    src/custom_map_packages.cpp
    src/custom_texture_packages.cpp
    src/json.cpp
    src/mod_choices.cpp
    src/mod_texts.cpp)

add_library(retricky::modding ALIAS retricky_modding)

target_include_directories(retricky_modding PUBLIC include)
target_link_libraries(retricky_modding PUBLIC retricky::core)

retricky_set_warnings(retricky_modding)

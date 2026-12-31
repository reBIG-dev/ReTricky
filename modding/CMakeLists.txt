# retricky_modding: what the launcher and the game share about the player's mods: which of
# them are on, which title screens take turns, and what is inside UI mods.

add_library(retricky_modding
    src/json.cpp
    src/mod_choices.cpp
    src/mod_texts.cpp
    src/ui_mods.cpp)

add_library(retricky::modding ALIAS retricky_modding)

target_include_directories(retricky_modding PUBLIC include)
target_link_libraries(retricky_modding PUBLIC retricky::core)

retricky_set_warnings(retricky_modding)

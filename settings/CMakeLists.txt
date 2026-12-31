# retricky_settings: the game's settings (user-data/game.toml), shared by the
# game, which reads them, and the launcher, which edits them.

add_library(retricky_settings
    src/camera_presets.cpp
    src/controls.cpp
    src/game_settings.cpp
    src/players_files.cpp
    src/presets.cpp
    src/setting_list.cpp)

add_library(retricky::settings ALIAS retricky_settings)

target_include_directories(retricky_settings PUBLIC include)
target_link_libraries(retricky_settings PUBLIC retricky::core PRIVATE retricky::modding retricky::textures)

retricky_set_warnings(retricky_settings)

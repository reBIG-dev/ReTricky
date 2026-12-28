# retricky_input: keys and controller buttons by name, and waiting for the
# player to press one. Also opens folders for the settings screens, and knows
# where ReTricky's files are. Shared by the game, its settings menu and the launcher.

include(Sdl3)

add_library(retricky_input
    src/binding_capture.cpp
    src/button_icons.cpp
    src/input_names.cpp
    src/open_folder.cpp
    src/program_folders.cpp)

add_library(retricky::input ALIAS retricky_input)

target_include_directories(retricky_input PUBLIC include)
target_link_libraries(retricky_input PUBLIC retricky::settings SDL3::SDL3-static)

retricky_set_warnings(retricky_input)

# The launcher: the game's settings screen and a Play button.
#
# Built when RETRICKY_BUILD_LAUNCHER is ON (build-game.bat turns it on). It
# downloads RmlUi and FreeType (cmake/RmlUi.cmake) and uses SDL3, like the
# game.

include(Sdl3)
include(RmlUi)

add_executable(retricky-launcher
    game_starter.cpp
    launcher_art.cpp
    launcher_fonts.cpp
    launcher_screens.cpp
    main.cpp
    rml_sdl_renderer.cpp
    rml_sdl_system.cpp)
# A window program on Windows: no console window opens with it.
set_target_properties(retricky-launcher PROPERTIES WIN32_EXECUTABLE ON)
target_link_libraries(retricky-launcher PRIVATE
    retricky::settings RmlUi::RmlUi SDL3::SDL3-static)
retricky_set_warnings(retricky-launcher)

# The screens and the logo go in a "launcher" folder beside the program.
add_custom_command(TARGET retricky-launcher POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:retricky-launcher>/launcher"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/ui/launcher.rml"
        "${CMAKE_CURRENT_SOURCE_DIR}/ui/launcher.rcss"
        "${PROJECT_SOURCE_DIR}/assets/branding/retricky-logo.png"
        "$<TARGET_FILE_DIR:retricky-launcher>/launcher")

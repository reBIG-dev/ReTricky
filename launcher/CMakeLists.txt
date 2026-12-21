# The launcher: the game's settings screen and a Play button.
#
# Built when RETRICKY_BUILD_LAUNCHER is ON (build-game.bat turns it on). It
# downloads RmlUi and FreeType (cmake/RmlUi.cmake) and uses SDL3, like the
# game.

include(Sdl3)
include(RmlUi)

add_executable(retricky-launcher
    disk_importer.cpp
    game_starter.cpp
    launcher_art.cpp
    launcher_fonts.cpp
    launcher_input.cpp
    launcher_screens.cpp
    main.cpp
    rml_sdl_renderer.cpp
    rml_sdl_system.cpp
    site_links.cpp
    updater.cpp)
# A window program on Windows: no console window opens with it. The .rc file
# gives the program the ReTricky snowflake icon in Explorer.
set_target_properties(retricky-launcher PROPERTIES WIN32_EXECUTABLE ON)
if(WIN32)
    target_sources(retricky-launcher PRIVATE retricky-launcher.rc)
endif()
target_link_libraries(retricky-launcher PRIVATE
    retricky::settings retricky::iso RmlUi::RmlUi Freetype::Freetype SDL3::SDL3-static)
retricky_set_warnings(retricky-launcher)

# The screens and the logo go in a "launcher" folder beside the program. This
# runs on every build, so a change to the screens alone is copied too.
add_custom_target(retricky-launcher-screens ALL
    COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:retricky-launcher>/launcher"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/ui/launcher.rml"
        "${CMAKE_CURRENT_SOURCE_DIR}/ui/launcher.rcss"
        "${CMAKE_CURRENT_SOURCE_DIR}/ui/links.txt"
        "${PROJECT_SOURCE_DIR}/assets/branding/retricky-logo.png"
        "${PROJECT_SOURCE_DIR}/assets/branding/retricky-icon.png"
        "${PROJECT_SOURCE_DIR}/assets/fonts/menu-font.ttf"
        "$<TARGET_FILE_DIR:retricky-launcher>/launcher")
add_dependencies(retricky-launcher retricky-launcher-screens)

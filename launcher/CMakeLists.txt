# The launcher: the game's settings screen and a Play button.
#
# Built when RETRICKY_BUILD_LAUNCHER is ON (build-game.bat turns it on). It
# downloads RmlUi and FreeType (cmake/RmlUi.cmake) and uses SDL3, like the
# game.

include(Sdl3)
include(RmlUi)

add_executable(retricky-launcher
    bar_colours.cpp
    community_content.cpp
    community_feed.cpp
    community_screen.cpp
    disk_importer.cpp
    game_builder.cpp
    game_presence.cpp
    game_starter.cpp
    hub_account.cpp
    install_only.cpp
    jpeg_picture.cpp
    json_value.cpp
    launcher_art.cpp
    launcher_fonts.cpp
    launcher_input.cpp
    launcher_mods_screen.cpp
    launcher_screens.cpp
    main.cpp
    mod_finder.cpp
    mod_folders.cpp
    mod_installer.cpp
    mod_list.cpp
    mod_places.cpp
    release_info.cpp
    release_notes.cpp
    rml_sdl_renderer.cpp
    rml_sdl_system.cpp
    setting_previews.cpp
    site_links.cpp
    system_programs.cpp
    top_bar.cpp
    whats_new.cpp)
# Only published releases can update themselves. In other builds there is
# nothing to update to, and the launcher has no code that downloads programs.
if(RETRICKY_SELF_UPDATE)
    target_sources(retricky-launcher PRIVATE updater.cpp)
    if(APPLE)
        target_sources(retricky-launcher PRIVATE update_files_mac.cpp)
    else()
        target_sources(retricky-launcher PRIVATE update_files.cpp)
    endif()
    # Another address is only for trying an update out (docs/building/releases.md).
    set(RETRICKY_LATEST_RELEASE_ADDRESS
        "https://api.github.com/repos/reBIG-dev/ReTricky/releases/latest"
        CACHE STRING "Where the launcher asks for the latest release")
    set_source_files_properties(updater.cpp PROPERTIES COMPILE_DEFINITIONS
        "RETRICKY_LATEST_RELEASE_ADDRESS=\"${RETRICKY_LATEST_RELEASE_ADDRESS}\"")
else()
    target_sources(retricky-launcher PRIVATE updater_none.cpp)
endif()

# A window program on Windows: no console window opens with it. The .rc file
# gives the program the ReTricky snowflake icon in Explorer, and its name and
# version in the file's Properties.
set_target_properties(retricky-launcher PROPERTIES WIN32_EXECUTABLE ON)
if(WIN32)
    target_sources(retricky-launcher PRIVATE retricky-launcher.rc)
endif()

if(MSVC)
    target_sources(retricky-launcher PRIVATE "${PROJECT_SOURCE_DIR}/cmake/utf-8.manifest")
endif()

target_link_libraries(retricky-launcher PRIVATE
    retricky::discord retricky::input retricky::ipc retricky::iso retricky::modding
    retricky::settings
    RmlUi::RmlUi Freetype::Freetype SDL3::SDL3-static)
retricky_set_warnings(retricky-launcher)

# The screens, their pictures and the logo go in a "launcher" folder beside the program. This
# runs on every build, so a change to the screens alone is copied too.
add_custom_target(retricky-launcher-screens ALL
    COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:retricky-launcher>/launcher"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/ui/launcher.rml"
        "${CMAKE_CURRENT_SOURCE_DIR}/ui/launcher.rcss"
        "${CMAKE_CURRENT_SOURCE_DIR}/ui/links.txt"
        "${CMAKE_CURRENT_SOURCE_DIR}/ui/community.txt"
        "${CMAKE_CURRENT_SOURCE_DIR}/ui/whats-new.txt"
        "${PROJECT_SOURCE_DIR}/assets/branding/retricky-logo.png"
        "${PROJECT_SOURCE_DIR}/assets/branding/retricky-icon.png"
        "$<TARGET_FILE_DIR:retricky-launcher>/launcher"
    COMMAND "${CMAKE_COMMAND}" -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/ui/icons"
        "$<TARGET_FILE_DIR:retricky-launcher>/launcher/icons"
    COMMAND "${CMAKE_COMMAND}" -E copy_directory
        "${PROJECT_SOURCE_DIR}/assets/backgrounds"
        "$<TARGET_FILE_DIR:retricky-launcher>/launcher/backgrounds"
    COMMAND "${CMAKE_COMMAND}" -E copy_directory
        "${PROJECT_SOURCE_DIR}/assets/previews"
        "$<TARGET_FILE_DIR:retricky-launcher>/launcher/previews")
add_dependencies(retricky-launcher retricky-launcher-screens)

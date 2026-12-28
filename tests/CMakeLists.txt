# Unit tests. Each test file builds into its own small program and is
# registered with CTest, so `ctest` runs them all.
#
# These tests never need the game disc. Tests that do are added in
# tests/integration later and carry the CTest label "game".

include(EmbedFiles)

# retricky_add_unit_test(<name> <source> LIBRARIES <libs...>)
function(retricky_add_unit_test name source)
    cmake_parse_arguments(ARG "" "" "LIBRARIES" ${ARGN})
    add_executable(${name} ${source})
    target_include_directories(${name} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/support")
    target_link_libraries(${name} PRIVATE ${ARG_LIBRARIES})
    retricky_set_warnings(${name})
    add_test(NAME ${name} COMMAND ${name})
    set_tests_properties(${name} PROPERTIES LABELS "unit")
endfunction()

retricky_add_unit_test(core_build_info_test unit/core/build_info_test.cpp
    LIBRARIES retricky::core)

retricky_add_unit_test(core_sha256_test unit/core/sha256_test.cpp
    LIBRARIES retricky::core)

retricky_add_unit_test(core_sha1_test unit/core/sha1_test.cpp
    LIBRARIES retricky::core)

retricky_add_unit_test(iso_disc_image_test unit/iso/disc_image_test.cpp
    LIBRARIES retricky::iso)

retricky_add_unit_test(xbe_file_test unit/xbe/xbe_file_test.cpp
    LIBRARIES retricky::xbe)

retricky_add_unit_test(core_log_test unit/core/log_test.cpp
    LIBRARIES retricky::core)

retricky_add_unit_test(core_settings_file_test unit/core/settings_file_test.cpp
    LIBRARIES retricky::core)

retricky_add_unit_test(settings_game_settings_test unit/settings/game_settings_test.cpp
    LIBRARIES retricky::settings)

retricky_add_unit_test(settings_presets_test unit/settings/presets_test.cpp
    LIBRARIES retricky::settings)

retricky_add_unit_test(settings_players_files_test unit/settings/players_files_test.cpp
    LIBRARIES retricky::settings)

retricky_add_unit_test(settings_setting_list_test unit/settings/setting_list_test.cpp
    LIBRARIES retricky::settings)

retricky_add_unit_test(settings_controls_test unit/settings/controls_test.cpp
    LIBRARIES retricky::settings)

retricky_add_unit_test(textures_texture_pack_test unit/textures/texture_pack_test.cpp
    LIBRARIES retricky::textures)

retricky_add_unit_test(launcher_site_links_test unit/launcher/site_links_test.cpp
    LIBRARIES retricky::core)
target_sources(launcher_site_links_test PRIVATE "${PROJECT_SOURCE_DIR}/launcher/site_links.cpp")
target_include_directories(launcher_site_links_test PRIVATE "${PROJECT_SOURCE_DIR}/launcher")

retricky_add_unit_test(launcher_whats_new_test unit/launcher/whats_new_test.cpp
    LIBRARIES retricky::core)
target_sources(launcher_whats_new_test PRIVATE "${PROJECT_SOURCE_DIR}/launcher/whats_new.cpp")
target_include_directories(launcher_whats_new_test PRIVATE "${PROJECT_SOURCE_DIR}/launcher")

retricky_add_unit_test(launcher_setting_previews_test unit/launcher/setting_previews_test.cpp
    LIBRARIES retricky::settings)
target_sources(launcher_setting_previews_test PRIVATE
    "${PROJECT_SOURCE_DIR}/launcher/setting_previews.cpp")
target_include_directories(launcher_setting_previews_test PRIVATE "${PROJECT_SOURCE_DIR}/launcher")
target_compile_definitions(launcher_setting_previews_test PRIVATE
    PREVIEWS_FOLDER="${PROJECT_SOURCE_DIR}/assets/previews")

retricky_add_unit_test(launcher_release_info_test unit/launcher/release_info_test.cpp
    LIBRARIES retricky::core)
target_sources(launcher_release_info_test PRIVATE "${PROJECT_SOURCE_DIR}/launcher/release_info.cpp")
target_include_directories(launcher_release_info_test PRIVATE "${PROJECT_SOURCE_DIR}/launcher")

retricky_add_unit_test(launcher_mod_folders_test unit/launcher/mod_folders_test.cpp)
target_sources(launcher_mod_folders_test PRIVATE "${PROJECT_SOURCE_DIR}/launcher/mod_folders.cpp")
target_include_directories(launcher_mod_folders_test PRIVATE "${PROJECT_SOURCE_DIR}/launcher")

retricky_add_unit_test(launcher_update_files_test unit/launcher/update_files_test.cpp)
target_sources(launcher_update_files_test PRIVATE "${PROJECT_SOURCE_DIR}/launcher/update_files.cpp")
target_include_directories(launcher_update_files_test PRIVATE "${PROJECT_SOURCE_DIR}/launcher")

# These use SDL, which only comes with the game and the launcher.
if(TARGET retricky_input)
    retricky_add_unit_test(input_input_names_test unit/input/input_names_test.cpp
        LIBRARIES retricky::input)

    retricky_add_unit_test(input_binding_capture_test unit/input/binding_capture_test.cpp
        LIBRARIES retricky::input)

    retricky_add_unit_test(input_button_icons_test unit/input/button_icons_test.cpp
        LIBRARIES retricky::input)

    retricky_add_unit_test(input_open_folder_test unit/input/open_folder_test.cpp
        LIBRARIES retricky::input)

    retricky_add_unit_test(launcher_bar_colours_test unit/launcher/bar_colours_test.cpp
        LIBRARIES SDL3::SDL3)
    target_sources(launcher_bar_colours_test PRIVATE
        "${PROJECT_SOURCE_DIR}/launcher/bar_colours.cpp")
    target_include_directories(launcher_bar_colours_test PRIVATE "${PROJECT_SOURCE_DIR}/launcher")

    retricky_add_unit_test(game_input_test unit/game/game_input_test.cpp
        LIBRARIES retricky::input)
    target_sources(game_input_test PRIVATE "${PROJECT_SOURCE_DIR}/game/main/game_input.cpp")
    target_include_directories(game_input_test PRIVATE "${PROJECT_SOURCE_DIR}/game/main")

    retricky_add_unit_test(game_controller_pictures_test unit/game/controller_pictures_test.cpp
        LIBRARIES retricky::input)
    target_sources(game_controller_pictures_test PRIVATE
        "${PROJECT_SOURCE_DIR}/game/main/controller_pictures.cpp")
    target_include_directories(game_controller_pictures_test PRIVATE
        "${PROJECT_SOURCE_DIR}/game/main")

    retricky_add_unit_test(game_controller_sheets_test unit/game/controller_sheets_test.cpp
        LIBRARIES retricky::core retricky::input)
    target_sources(game_controller_sheets_test PRIVATE
        "${PROJECT_SOURCE_DIR}/game/main/controller_pictures.cpp"
        "${PROJECT_SOURCE_DIR}/game/main/controller_sheets.cpp"
        "${PROJECT_SOURCE_DIR}/game/main/game_archive.cpp"
        "${PROJECT_SOURCE_DIR}/game/main/game_pictures.cpp"
        "${PROJECT_SOURCE_DIR}/game/main/texture_decoder.cpp"
        "${PROJECT_SOURCE_DIR}/game/main/xbox_texture.cpp")
    target_include_directories(game_controller_sheets_test PRIVATE
        "${PROJECT_SOURCE_DIR}/game/main")

    retricky_add_unit_test(game_title_picture_test unit/game/title_picture_test.cpp
        LIBRARIES retricky::core retricky::settings SDL3::SDL3)
    target_sources(game_title_picture_test PRIVATE
        "${PROJECT_SOURCE_DIR}/game/main/texture_decoder.cpp"
        "${PROJECT_SOURCE_DIR}/game/main/title_picture.cpp")
    target_include_directories(game_title_picture_test PRIVATE "${PROJECT_SOURCE_DIR}/game/main")

    retricky_add_unit_test(game_hd_textures_test unit/game/hd_textures_test.cpp
        LIBRARIES retricky::core retricky::textures SDL3::SDL3)
    target_sources(game_hd_textures_test PRIVATE "${PROJECT_SOURCE_DIR}/game/main/hd_textures.cpp")
    target_include_directories(game_hd_textures_test PRIVATE "${PROJECT_SOURCE_DIR}/game/main")

    retricky_add_unit_test(game_own_pictures_test unit/game/own_pictures_test.cpp
        LIBRARIES retricky::core SDL3::SDL3)
    target_sources(game_own_pictures_test PRIVATE
        "${PROJECT_SOURCE_DIR}/game/main/game_archive.cpp"
        "${PROJECT_SOURCE_DIR}/game/main/game_pictures.cpp"
        "${PROJECT_SOURCE_DIR}/game/main/own_pictures.cpp"
        "${PROJECT_SOURCE_DIR}/game/main/xbox_texture.cpp")
    target_include_directories(game_own_pictures_test PRIVATE "${PROJECT_SOURCE_DIR}/game/main")

    retricky_add_unit_test(game_cheat_title_test unit/game/cheat_title_test.cpp
        LIBRARIES retricky::core SDL3::SDL3)
    target_sources(game_cheat_title_test PRIVATE
        "${PROJECT_SOURCE_DIR}/game/main/cheat_title.cpp"
        "${PROJECT_SOURCE_DIR}/game/main/game_archive.cpp"
        "${PROJECT_SOURCE_DIR}/game/main/game_pictures.cpp"
        "${PROJECT_SOURCE_DIR}/game/main/xbox_texture.cpp")
    target_include_directories(game_cheat_title_test PRIVATE "${PROJECT_SOURCE_DIR}/game/main")
    if(WIN32) # These draw with SDL's Direct3D 12 drawer.
        retricky_add_unit_test(game_many_textures_test unit/game/many_textures_test.cpp
            LIBRARIES SDL3::SDL3 d3dcompiler)

        retricky_add_unit_test(game_corner_beside_camera_test
            unit/game/corner_beside_camera_test.cpp LIBRARIES SDL3::SDL3 d3dcompiler)
        target_sources(game_corner_beside_camera_test PRIVATE
            "${PROJECT_SOURCE_DIR}/game/main/program_shader.cpp"
            "${PROJECT_SOURCE_DIR}/game/main/vertex_program.cpp")
        target_include_directories(game_corner_beside_camera_test PRIVATE
            "${PROJECT_SOURCE_DIR}/game/main")
    endif()
endif()

retricky_add_unit_test(core_guest_memory_test unit/core/guest_memory_test.cpp
    LIBRARIES retricky::core)

retricky_add_unit_test(kernel_test unit/kernel/kernel_test.cpp
    LIBRARIES retricky::kernel)

retricky_add_unit_test(kernel_address_allocator_test unit/kernel/address_allocator_test.cpp
    LIBRARIES retricky::kernel)

retricky_add_unit_test(kernel_file_system_test unit/kernel/file_system_test.cpp
    LIBRARIES retricky::kernel)

# The vertex program runner lives with the game's code; its test builds that
# one source file directly.
retricky_add_unit_test(game_vertex_program_test unit/game/vertex_program_test.cpp)
target_sources(game_vertex_program_test PRIVATE "${PROJECT_SOURCE_DIR}/game/main/vertex_program.cpp")
target_include_directories(game_vertex_program_test PRIVATE "${PROJECT_SOURCE_DIR}/game/main")

retricky_add_unit_test(game_program_shader_test unit/game/program_shader_test.cpp)
target_sources(game_program_shader_test PRIVATE
    "${PROJECT_SOURCE_DIR}/game/main/program_shader.cpp"
    "${PROJECT_SOURCE_DIR}/game/main/vertex_program.cpp")
target_include_directories(game_program_shader_test PRIVATE "${PROJECT_SOURCE_DIR}/game/main")

retricky_add_unit_test(game_combiner_shader_test unit/game/combiner_shader_test.cpp)
target_sources(game_combiner_shader_test PRIVATE "${PROJECT_SOURCE_DIR}/game/main/combiner_shader.cpp")
target_include_directories(game_combiner_shader_test PRIVATE "${PROJECT_SOURCE_DIR}/game/main")

retricky_add_unit_test(game_xbox_texture_test unit/game/xbox_texture_test.cpp)
target_sources(game_xbox_texture_test PRIVATE "${PROJECT_SOURCE_DIR}/game/main/xbox_texture.cpp")
target_include_directories(game_xbox_texture_test PRIVATE "${PROJECT_SOURCE_DIR}/game/main")

retricky_add_unit_test(game_archive_test unit/game/game_archive_test.cpp)
target_sources(game_archive_test PRIVATE "${PROJECT_SOURCE_DIR}/game/main/game_archive.cpp")
target_include_directories(game_archive_test PRIVATE "${PROJECT_SOURCE_DIR}/game/main")

retricky_add_unit_test(game_custom_map_packages_test unit/game/custom_map_packages_test.cpp
    LIBRARIES retricky::core)
target_sources(game_custom_map_packages_test PRIVATE
    "${PROJECT_SOURCE_DIR}/game/main/custom_map_packages.cpp"
    "${PROJECT_SOURCE_DIR}/game/main/json.cpp"
    "${PROJECT_SOURCE_DIR}/game/main/mod_texts.cpp")
target_include_directories(game_custom_map_packages_test PRIVATE "${PROJECT_SOURCE_DIR}/game/main")

retricky_add_unit_test(game_custom_map_records_test unit/game/custom_map_records_test.cpp
    LIBRARIES retricky::core)
target_sources(game_custom_map_records_test PRIVATE
    "${PROJECT_SOURCE_DIR}/game/main/custom_map_records.cpp"
    "${PROJECT_SOURCE_DIR}/game/main/json.cpp"
    "${PROJECT_SOURCE_DIR}/game/main/mod_texts.cpp")
target_include_directories(game_custom_map_records_test PRIVATE "${PROJECT_SOURCE_DIR}/game/main")

retricky_add_unit_test(game_json_test unit/game/json_test.cpp)
target_sources(game_json_test PRIVATE
    "${PROJECT_SOURCE_DIR}/game/main/json.cpp"
    "${PROJECT_SOURCE_DIR}/game/main/mod_texts.cpp")
target_include_directories(game_json_test PRIVATE "${PROJECT_SOURCE_DIR}/game/main")

retricky_add_unit_test(game_texture_bank_test unit/game/texture_bank_test.cpp)
target_sources(game_texture_bank_test PRIVATE
    "${PROJECT_SOURCE_DIR}/game/main/texture_bank.cpp"
    "${PROJECT_SOURCE_DIR}/game/main/texture_decoder.cpp"
    "${PROJECT_SOURCE_DIR}/game/main/xbox_texture.cpp")
target_include_directories(game_texture_bank_test PRIVATE "${PROJECT_SOURCE_DIR}/game/main")

retricky_add_unit_test(game_custom_texture_packages_test unit/game/custom_texture_packages_test.cpp
    LIBRARIES retricky::core)
target_sources(game_custom_texture_packages_test PRIVATE
    "${PROJECT_SOURCE_DIR}/game/main/custom_texture_packages.cpp"
    "${PROJECT_SOURCE_DIR}/game/main/json.cpp"
    "${PROJECT_SOURCE_DIR}/game/main/mod_texts.cpp")
target_include_directories(game_custom_texture_packages_test PRIVATE "${PROJECT_SOURCE_DIR}/game/main")

retricky_add_unit_test(game_custom_texture_choices_test unit/game/custom_texture_choices_test.cpp
    LIBRARIES retricky::core)
target_sources(game_custom_texture_choices_test PRIVATE
    "${PROJECT_SOURCE_DIR}/game/main/custom_texture_choices.cpp"
    "${PROJECT_SOURCE_DIR}/game/main/custom_texture_packages.cpp"
    "${PROJECT_SOURCE_DIR}/game/main/json.cpp"
    "${PROJECT_SOURCE_DIR}/game/main/mod_texts.cpp")
target_include_directories(game_custom_texture_choices_test PRIVATE "${PROJECT_SOURCE_DIR}/game/main")

retricky_add_unit_test(game_menu_list_test unit/game/menu_list_test.cpp)
target_sources(game_menu_list_test PRIVATE
    "${PROJECT_SOURCE_DIR}/game/main/menu_list.cpp")
target_include_directories(game_menu_list_test PRIVATE "${PROJECT_SOURCE_DIR}/game/main")

retricky_add_unit_test(game_frame_blender_test unit/game/frame_blender_test.cpp)
target_sources(game_frame_blender_test PRIVATE "${PROJECT_SOURCE_DIR}/game/main/frame_blender.cpp")
target_include_directories(game_frame_blender_test PRIVATE "${PROJECT_SOURCE_DIR}/game/main")

retricky_add_unit_test(game_picture_pace_test unit/game/picture_pace_test.cpp)
target_include_directories(game_picture_pace_test PRIVATE "${PROJECT_SOURCE_DIR}/game/main")

retricky_add_unit_test(game_steady_frame_rate_test unit/game/steady_frame_rate_test.cpp)
target_include_directories(game_steady_frame_rate_test PRIVATE "${PROJECT_SOURCE_DIR}/game/main")

retricky_add_unit_test(game_button_prompts_test unit/game/button_prompts_test.cpp)
target_sources(game_button_prompts_test PRIVATE
    "${PROJECT_SOURCE_DIR}/game/main/button_prompts.cpp")
target_include_directories(game_button_prompts_test PRIVATE "${PROJECT_SOURCE_DIR}/game/main")

retricky_add_unit_test(game_light_visibility_test unit/game/light_visibility_test.cpp)
target_sources(game_light_visibility_test PRIVATE "${PROJECT_SOURCE_DIR}/game/main/light_visibility.cpp")
target_include_directories(game_light_visibility_test PRIVATE "${PROJECT_SOURCE_DIR}/game/main")

retricky_add_unit_test(game_race_hud_test unit/game/race_hud_test.cpp)
target_sources(game_race_hud_test PRIVATE "${PROJECT_SOURCE_DIR}/game/main/race_hud.cpp")
target_include_directories(game_race_hud_test PRIVATE "${PROJECT_SOURCE_DIR}/game/main")

retricky_add_unit_test(game_vertex_store_test unit/game/vertex_store_test.cpp)
target_sources(game_vertex_store_test PRIVATE "${PROJECT_SOURCE_DIR}/game/main/vertex_store.cpp")
target_include_directories(game_vertex_store_test PRIVATE "${PROJECT_SOURCE_DIR}/game/main")

retricky_add_unit_test(game_large_picture_check_test unit/game/large_picture_check_test.cpp)
target_include_directories(game_large_picture_check_test PRIVATE "${PROJECT_SOURCE_DIR}/game/main")

# These four stand in for the kernel themselves, so they only take its headers.
retricky_add_unit_test(game_shoulder_grabs_test unit/game/shoulder_grabs_test.cpp
    LIBRARIES retricky::core retricky::xbe)
target_sources(game_shoulder_grabs_test PRIVATE "${PROJECT_SOURCE_DIR}/game/main/shoulder_grabs.cpp")
target_include_directories(game_shoulder_grabs_test PRIVATE
    "${PROJECT_SOURCE_DIR}/game/main"
    "${PROJECT_SOURCE_DIR}/runtime/kernel/include")

retricky_add_unit_test(game_intro_videos_test unit/game/intro_videos_test.cpp
    LIBRARIES retricky::core retricky::xbe)
target_sources(game_intro_videos_test PRIVATE "${PROJECT_SOURCE_DIR}/game/main/intro_videos.cpp")
target_include_directories(game_intro_videos_test PRIVATE
    "${PROJECT_SOURCE_DIR}/game/main"
    "${PROJECT_SOURCE_DIR}/runtime/kernel/include")

retricky_add_unit_test(game_frame_counter_test unit/game/frame_counter_test.cpp
    LIBRARIES retricky::core)
target_include_directories(game_frame_counter_test PRIVATE "${PROJECT_SOURCE_DIR}/game/main")

retricky_add_unit_test(game_race_menus_test unit/game/race_menus_test.cpp
    LIBRARIES retricky::core retricky::xbe)
target_sources(game_race_menus_test PRIVATE "${PROJECT_SOURCE_DIR}/game/main/race_menus.cpp")
target_include_directories(game_race_menus_test PRIVATE
    "${PROJECT_SOURCE_DIR}/game/main"
    "${PROJECT_SOURCE_DIR}/runtime/kernel/include")

retricky_add_unit_test(game_hud_parts_test unit/game/hud_parts_test.cpp
    LIBRARIES retricky::core retricky::xbe)
target_sources(game_hud_parts_test PRIVATE "${PROJECT_SOURCE_DIR}/game/main/hud_parts.cpp")
target_include_directories(game_hud_parts_test PRIVATE
    "${PROJECT_SOURCE_DIR}/game/main"
    "${PROJECT_SOURCE_DIR}/runtime/kernel/include")

retricky_add_unit_test(game_always_boost_test unit/game/always_boost_test.cpp
    LIBRARIES retricky::core retricky::xbe)
target_sources(game_always_boost_test PRIVATE
    "${PROJECT_SOURCE_DIR}/game/main/always_boost.cpp"
    "${PROJECT_SOURCE_DIR}/game/main/race_riders.cpp")
target_include_directories(game_always_boost_test PRIVATE
    "${PROJECT_SOURCE_DIR}/game/main"
    "${PROJECT_SOURCE_DIR}/runtime/kernel/include")

retricky_add_unit_test(game_always_tricky_test unit/game/always_tricky_test.cpp
    LIBRARIES retricky::core retricky::xbe)
target_sources(game_always_tricky_test PRIVATE
    "${PROJECT_SOURCE_DIR}/game/main/always_tricky.cpp"
    "${PROJECT_SOURCE_DIR}/game/main/race_riders.cpp")
target_include_directories(game_always_tricky_test PRIVATE
    "${PROJECT_SOURCE_DIR}/game/main"
    "${PROJECT_SOURCE_DIR}/runtime/kernel/include")

retricky_add_unit_test(game_game_cheats_test unit/game/game_cheats_test.cpp
    LIBRARIES retricky::core retricky::xbe)
target_sources(game_game_cheats_test PRIVATE "${PROJECT_SOURCE_DIR}/game/main/game_cheats.cpp")
target_include_directories(game_game_cheats_test PRIVATE
    "${PROJECT_SOURCE_DIR}/game/main"
    "${PROJECT_SOURCE_DIR}/runtime/kernel/include")

retricky_add_unit_test(game_rider_stats_test unit/game/rider_stats_test.cpp
    LIBRARIES retricky::core retricky::xbe)
target_sources(game_rider_stats_test PRIVATE
    "${PROJECT_SOURCE_DIR}/game/main/race_riders.cpp"
    "${PROJECT_SOURCE_DIR}/game/main/rider_stats.cpp")
target_include_directories(game_rider_stats_test PRIVATE
    "${PROJECT_SOURCE_DIR}/game/main"
    "${PROJECT_SOURCE_DIR}/runtime/kernel/include")

# Unit tests. Each test file builds into its own small program and is
# registered with CTest, so `ctest` runs them all.
#
# These tests never need the game disc. Tests that do are added in
# tests/integration later and carry the CTest label "game".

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

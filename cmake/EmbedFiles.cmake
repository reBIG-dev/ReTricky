# Turns files into a C++ header, so they are built into the program.
#
# retricky_embed_files(<header> <file>...) writes <header> with one array per
# file, named after the file with dots and dashes made underscores (so
# screen.vert.spv becomes screen_vert_spv). Used for the compiled shaders in
# game/shaders/compiled. CMake configures again when any of the files change.

function(retricky_embed_files header)
    set(content "// Made by cmake/EmbedFiles.cmake from the files named below. Do not edit.\n")
    string(APPEND content "#pragma once\n\n#include <cstdint>\n")
    foreach(file IN LISTS ARGN)
        get_filename_component(name "${file}" NAME)
        string(MAKE_C_IDENTIFIER "${name}" identifier)
        file(READ "${file}" bytes HEX)
        string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," bytes "${bytes}")
        string(APPEND content "\n// ${name}\ninline constexpr std::uint8_t ${identifier}[] = {${bytes}};\n")
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${file}")
    endforeach()
    # Only rewritten when the contents change, so nothing is rebuilt needlessly.
    file(CONFIGURE OUTPUT "${header}" CONTENT "${content}" @ONLY)
endfunction()

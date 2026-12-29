# Keeps the folder ReTricky is built in out of the programs of a release.
#
# Without this, the programs hold the full path of their .pdb file and of every
# source file with an assertion in it, SDL3's too. Such a path can have a name in
# it that nobody else should see. tools/release/pack_release.py checks the result.

if(MSVC)
    cmake_path(NATIVE_PATH CMAKE_SOURCE_DIR RETRICKY_NATIVE_SOURCE_DIR)
    add_compile_options("/d1trimfile:${RETRICKY_NATIVE_SOURCE_DIR}")
    add_link_options("/PDBALTPATH:%_PDB%")
else()
    add_compile_options("-ffile-prefix-map=${CMAKE_SOURCE_DIR}=.")
endif()

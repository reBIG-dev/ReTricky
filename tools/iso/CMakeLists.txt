# retricky_iso: reads original Xbox disc images, identifies the game,
# and extracts its files. Used by the rtinstall tool and, later, the launcher.

add_library(retricky_iso
    src/disc_image.cpp
    src/known_discs.cpp
    src/extract.cpp)

add_library(retricky::iso ALIAS retricky_iso)

target_include_directories(retricky_iso PUBLIC include)
target_link_libraries(retricky_iso PUBLIC retricky::core)

retricky_set_warnings(retricky_iso)

# retricky_discord: shows on Discord what the player is doing (Rich Presence), through the
# Discord program on the same computer. Only the launcher uses it.

find_package(Threads REQUIRED)

add_library(retricky_discord
    src/messages.cpp
    src/presence.cpp)
if(WIN32)
    target_sources(retricky_discord PRIVATE src/connection_windows.cpp)
else()
    target_sources(retricky_discord PRIVATE src/connection_unix.cpp)
endif()

add_library(retricky::discord ALIAS retricky_discord)

target_include_directories(retricky_discord PUBLIC include)
target_link_libraries(retricky_discord PRIVATE Threads::Threads)

retricky_set_warnings(retricky_discord)

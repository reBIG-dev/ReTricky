# retricky_ipc: what the running game tells the launcher.

add_library(retricky_ipc src/now_playing.cpp)

add_library(retricky::ipc ALIAS retricky_ipc)

target_include_directories(retricky_ipc PUBLIC include)
target_link_libraries(retricky_ipc PRIVATE retricky::core)

retricky_set_warnings(retricky_ipc)

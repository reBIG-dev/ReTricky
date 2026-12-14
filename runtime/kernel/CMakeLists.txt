# retricky_kernel: stands in for the Xbox kernel. Loads the game's XBE into
# guest memory, connects its kernel imports and runs the kernel functions it calls.
# See docs/phase0/04, section 3.1.

add_library(retricky_kernel
    src/kernel.cpp
    src/kernel_exports.cpp
    src/lifted_code_hooks.cpp
    src/xbe_loader.cpp)

add_library(retricky::kernel ALIAS retricky_kernel)

target_include_directories(retricky_kernel PUBLIC include)
target_link_libraries(retricky_kernel PUBLIC retricky::core retricky::xbe)

retricky_set_warnings(retricky_kernel)

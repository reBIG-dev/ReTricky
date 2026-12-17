# retricky_kernel: stands in for the Xbox kernel. Loads the game's XBE into
# guest memory, connects its kernel imports and runs the kernel functions it calls.
# See docs/phase0/04, section 3.1.

add_library(retricky_kernel
    src/address_allocator.cpp
    src/console_settings.cpp
    src/crypto.cpp
    src/file_system.cpp
    src/files.cpp
    src/guest_cpu.cpp
    src/host_thread.cpp
    src/kernel.cpp
    src/kernel_exports.cpp
    src/lifted_code_hooks.cpp
    src/memory.cpp
    src/misc.cpp
    src/objects.cpp
    src/sync.cpp
    src/thread_report.cpp
    src/threads.cpp
    src/time_keeping.cpp
    src/timers_dpcs.cpp
    src/xbe_loader.cpp)

add_library(retricky::kernel ALIAS retricky_kernel)

target_include_directories(retricky_kernel PUBLIC include)
find_package(Threads REQUIRED)
target_link_libraries(retricky_kernel PUBLIC retricky::core retricky::xbe PRIVATE Threads::Threads)

retricky_set_warnings(retricky_kernel)

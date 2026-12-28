/* How retricky.exe and the game code library work together.
 *
 * A finished game has two parts:
 *
 *   retricky.exe     ReTricky's own code only. It can be shared.
 *   game-code.dll    The code translated from the player's own disc, built on
 *                    their PC by tools/lifter/build_game_code.py. It must
 *                    never be shared. (game-code.so on Linux.)
 *
 * retricky.exe loads the library when it starts (game/main/game_code_loader.cpp)
 * and calls its one exported function, retricky_connect_game_code. Each side
 * hands the other a table of functions there.
 *
 * Changing anything in this file changes what both parts expect of each other.
 * The version in the generated function list (see build_game_code.py) changes
 * with it, so an older library is refused and built again.
 *
 * Developer builds with RETRICKY_BUILD_GAME put both parts in one program and
 * do not use this. */
#ifndef RETRICKY_GAME_CODE_INTERFACE_H
#define RETRICKY_GAME_CODE_INTERFACE_H

#include "retricky/kernel/guest_registers.h"
#include "retricky/kernel/lifted_code_hooks.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* What retricky.exe does for the game code. */
typedef struct RetrickyHostFunctions {
    /* See lifted_code_hooks.h. */
    RetrickyGuestFunction (*lookup_kernel_function)(uint32_t address);
    void (*report_bad_call)(uint32_t address, int is_code);
    uint32_t (*port_in)(uint32_t port, int width);
    void (*port_out)(uint32_t port, uint32_t value, int width);
    void (*guest_cpu_preempt)(uint32_t address);
    void (*debug_service)(uint32_t service, uint32_t argument);
    /* See game/main/rider_stats.cpp. */
    uint32_t (*rider_stat)(uint32_t address, uint32_t most);
    float (*rider_speed)(uint32_t rider, float speed);
    /* See game/main/race_menus.h. */
    void (*pause_menu_drawn)(uint32_t menu);
    int (*pause_menu_left)(uint32_t menu);
    /* See game/main/intro_videos.h. */
    void (*before_first_screen)(void);
    /* See rider_stats.h. */
    void (*rider_put_at_start)(void);
    /* See game/main/wrapped_functions.h. */
    void (*run_wrapped_function)(uint32_t address, RetrickyGuestFunction original);
    /* The game functions ReTricky supplies itself, in the order of
     * RETRICKY_REPLACED_FUNCTIONS in the generated function list. */
    const RetrickyGuestFunction* replaced_functions;
} RetrickyHostFunctions;

/* What the game code does for retricky.exe. See guest_registers.h for the
 * first seven and lifted_code_bridge.c for the last two. */
typedef struct RetrickyGameCode {
    void (*read_registers)(RetrickyRegisters* registers);
    void (*write_registers)(const RetrickyRegisters* registers);
    int (*run_guest_thread)(uint32_t address, uint32_t esp, uint32_t fs_base);
    void (*exit_guest_thread)(void);
    uint32_t (*call_guest_function)(uint32_t address, const uint32_t* arguments, int count);
    void (*set_thread_context)(uint32_t esp, uint32_t fs_base);
    void (*set_preempt_request)(int requested);
    void (*set_guest_layout)(void* host_base, uint32_t code_start, uint32_t code_end);
    void (*describe_cpu)(char* text, size_t size);
} RetrickyGameCode;

/* The library's exported function. version is the version retricky.exe was
 * built for. Returns NULL if the library is of another version. The host's
 * table must stay where it is for as long as the program runs. */
#define RETRICKY_CONNECT_GAME_CODE "retricky_connect_game_code"
typedef const RetrickyGameCode* (*RetrickyConnectGameCode)(const char* version,
                                                           const RetrickyHostFunctions* host);

#ifdef __cplusplus
}
#endif

#endif

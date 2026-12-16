/* Runtime functions the translated game code calls into.
 *
 * The generated code expects a few functions with fixed names (recomp_*,
 * xbox_*). game/main/lifted_code_bridge.c defines those and forwards each one
 * to the matching function here, so this side never needs the generated headers. */
#ifndef RETRICKY_KERNEL_LIFTED_CODE_HOOKS_H
#define RETRICKY_KERNEL_LIFTED_CODE_HOOKS_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef void (*RetrickyGuestFunction)(void);

/* The stand-in for a kernel function address, or NULL. */
RetrickyGuestFunction retricky_lookup_kernel_function(uint32_t address);

/* The game made an indirect call that cannot be followed: to an address with
 * no translated code (is_code = 1) or to something that is not code at all,
 * such as a null pointer (is_code = 0). Stops the game with a clear message. */
void retricky_report_bad_call(uint32_t address, int is_code);

/* x86 "in" and "out" instructions, which talk to hardware. width is 1, 2 or 4. */
uint32_t retricky_port_in(uint32_t port, int width);
void retricky_port_out(uint32_t port, uint32_t value, int width);

/* Called from loops in the translated code while another game thread is
 * waiting for the CPU: lets it run if this thread's time slice is over.
 * address is the loop's address in the game. */
void retricky_guest_cpu_preempt(uint32_t address);

/* The kernel debugger trap (int 2Dh), which the game's debug printing uses. */
void retricky_debug_service(uint32_t service, uint32_t argument);

#ifdef __cplusplus
}
#endif

#endif

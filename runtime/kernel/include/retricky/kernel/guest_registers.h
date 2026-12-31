/* Access to the translated game code: its CPU registers, and running it.
 *
 * The translated code keeps the Xbox CPU's registers in global variables that
 * are defined next to it (game/main/lifted_code_bridge.c). The runtime reaches
 * them, and starts translated functions, only through the functions below, so
 * it never depends on the generated headers. The unit tests provide their own
 * versions.
 *
 * This is a C header because the bridge is written in C. */
#ifndef RETRICKY_KERNEL_GUEST_REGISTERS_H
#define RETRICKY_KERNEL_GUEST_REGISTERS_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The registers a kernel call reads or writes: arguments arrive on the stack
 * (esp) or, for "fastcall" functions, in ecx and edx; results go back in eax,
 * and in edx too for 64-bit results. The others are only read, by functions
 * that look at what the calling game code was working on. */
typedef struct RetrickyRegisters {
    uint32_t eax;
    uint32_t ecx;
    uint32_t edx;
    uint32_t esp;
    uint32_t esi;
    uint32_t edi;
    uint32_t ebx;
    uint32_t ebp;
} RetrickyRegisters;

void retricky_read_registers(RetrickyRegisters* registers);
void retricky_write_registers(const RetrickyRegisters* registers);

/* Runs the translated function at a guest address on the calling host thread,
 * as a new game thread: esp is the stack pointer to start with (arguments and
 * a return address already pushed) and fs_base the address of the thread's
 * processor control block. Returns when the function returns or the thread
 * calls retricky_exit_guest_thread(). Returns 0 if there is no translated
 * function at that address. */
int retricky_run_guest_thread(uint32_t address, uint32_t esp, uint32_t fs_base);

/* Ends the current game thread at once, returning from retricky_run_guest_thread().
 * Only call this from code that holds no resources that need cleaning up. */
void retricky_exit_guest_thread(void);

/* Calls the translated function at a guest address from runtime code, on the
 * calling thread's current game stack, as a stdcall function with count 32-bit
 * arguments. The stack pointer is the same afterwards. Returns the function's
 * eax, or 0 if there is no translated function at that address (which is
 * reported as a fatal error). */
uint32_t retricky_call_guest_function(uint32_t address, const uint32_t* arguments, int count);

/* Gives a host thread that is not running game code (a kernel service
 * thread) a game stack and processor control block, so it can then use
 * retricky_call_guest_function(). */
void retricky_set_thread_context(uint32_t esp, uint32_t fs_base);

/* Asks (1) or stops asking (0) the translated code to check, at its next
 * loop, whether it should let another game thread run. */
void retricky_set_preempt_request(int requested);

#ifdef __cplusplus
}
#endif

#endif

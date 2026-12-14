/* Access to the translated game code's CPU registers.
 *
 * The translated code keeps the Xbox CPU's registers in global variables that
 * are defined next to it (game/main/lifted_code_bridge.c). The runtime reads
 * and writes them only through these two functions, so it never depends on the
 * generated headers. The unit tests provide their own versions.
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
 * and in edx too for 64-bit results. */
typedef struct RetrickyRegisters {
    uint32_t eax;
    uint32_t ecx;
    uint32_t edx;
    uint32_t esp;
} RetrickyRegisters;

void retricky_read_registers(RetrickyRegisters* registers);
void retricky_write_registers(const RetrickyRegisters* registers);

#ifdef __cplusplus
}
#endif

#endif

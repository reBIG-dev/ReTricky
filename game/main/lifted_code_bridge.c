/* Connects the translated game code to the ReTricky runtime.
 *
 * The translated code (game/recomp/generated, made by tools/lifter/lift.py)
 * keeps the Xbox CPU's registers in global variables and calls a few runtime
 * functions by fixed names. This file defines those variables and functions.
 * Each function just forwards to the runtime (runtime/kernel), so the runtime
 * itself never depends on the generated headers.
 *
 * Registers are thread-local: every game thread has its own set, as each Xbox
 * thread had its own CPU state. */
/* The generated header declares everything this file defines (the MMX register
 * type included) only for generated code, so ask for that... */
#define RECOMP_GENERATED_CODE
#include "recomp_types.h"
/* ...but without its short register names (eax meaning g_eax, and so on). */
#undef eax
#undef ecx
#undef edx
#undef esp
#undef ebx
#undef esi
#undef edi

#include "retricky/kernel/guest_registers.h"
#include "retricky/kernel/lifted_code_hooks.h"

/* See race_menus.h, which is C++. */
void retricky_pause_menu_drawn(uint32_t menu);
int retricky_pause_menu_left(uint32_t menu);
/* See intro_videos.h, the same. */
void retricky_before_first_screen(void);
/* See rider_stats.h, the same. */
void retricky_rider_put_at_start(void);

#include <setjmp.h>
#include <stdio.h>

/* ---- CPU state used by the translated code ---- */

RECOMP_TLS uint32_t g_eax, g_ecx, g_edx, g_esp;
RECOMP_TLS uint32_t g_ebx, g_esi, g_edi, g_ebp;
RECOMP_TLS uint32_t g_eflags;
RECOMP_TLS int g_df;
RECOMP_TLS uint32_t g_fs_base;
RECOMP_TLS uint32_t g_seh_ebp;

/* x87 floating-point unit */
RECOMP_TLS double g_fp_stack[8];
RECOMP_TLS int g_fp_top;
RECOMP_TLS uint16_t g_fp_control_word = 0x037F; /* The value the CPU starts with. */
RECOMP_TLS int g_fp_cmp;
RECOMP_TLS uint16_t g_fp_cc;

/* SSE and MMX */
RECOMP_TLS uint32_t g_mxcsr = 0x1F80; /* The value the CPU starts with. */
RECOMP_TLS RecompXmm g_xmm0, g_xmm1, g_xmm2, g_xmm3, g_xmm4, g_xmm5, g_xmm6, g_xmm7;
RECOMP_TLS RecompMmx g_mm0, g_mm1, g_mm2, g_mm3, g_mm4, g_mm5, g_mm6, g_mm7;

/* ---- Memory layout, set once before the game starts ---- */

ptrdiff_t g_xbox_mem_offset;
uint32_t g_xbox_code_lo;
uint32_t g_xbox_code_hi;

/* Set by the runtime when another game thread is waiting for the CPU. The
 * translated code checks it at every loop when built with --back-edge-yield. */
int32_t g_xbox_guest_cpu_preempt;

/* The last indirect calls made, for crash reports. */
volatile uint32_t g_icall_trace[ICALL_TRACE_SIZE];
volatile uint32_t g_icall_trace_idx;
volatile uint64_t g_icall_count;

/* ---- Functions the translated code calls ---- */

recomp_func_t recomp_lookup_kernel(uint32_t xbox_va) {
    return (recomp_func_t)retricky_lookup_kernel_function(xbox_va);
}

/* The game's functions that draw the pause menu and look at what is pressed in it,
 * both methods: ecx is the menu. */
#define DRAW_PAUSE_MENU 0x000D1760u
#define PRESS_IN_PAUSE_MENU 0x000D1C90u

static void draw_pause_menu(void) {
    uint32_t menu = g_ecx;
    recomp_lookup(DRAW_PAUSE_MENU)();
    retricky_pause_menu_drawn(menu);
}

static void press_in_pause_menu(void) {
    if (retricky_pause_menu_left(g_ecx)) {
        g_esp += 4; /* The return address. */
    } else {
        recomp_lookup(PRESS_IN_PAUSE_MENU)();
    }
}

/* The game's function that shows its first screen or video. */
#define SHOW_FIRST_SCREEN 0x0007C970u

static void show_first_screen(void) {
    retricky_before_first_screen();
    recomp_lookup(SHOW_FIRST_SCREEN)();
}

/* The game's method of a rider that puts it at the start, before a race and after
 * "Restart". */
#define PUT_RIDER_AT_START 0x00034E80u

static void put_rider_at_start(void) {
    retricky_rider_put_at_start();
    recomp_lookup(PUT_RIDER_AT_START)();
}

/* Functions to run instead of a translated one, when the game calls it through a
 * pointer. */
recomp_func_t recomp_lookup_manual(uint32_t xbox_va) {
    switch (xbox_va) {
    case DRAW_PAUSE_MENU:
        return draw_pause_menu;
    case PRESS_IN_PAUSE_MENU:
        return press_in_pause_menu;
    case SHOW_FIRST_SCREEN:
        return show_first_screen;
    case PUT_RIDER_AT_START:
        return put_rider_at_start;
    default:
        return NULL;
    }
}

void recomp_icall_fail_log(uint32_t va) {
    retricky_report_bad_call(va, 1);
}

void recomp_icall_not_code_log(uint32_t va) {
    retricky_report_bad_call(va, 0);
}

uint32_t xbox_PortIn(uint32_t port, int width) {
    return retricky_port_in(port, width);
}

void xbox_PortOut(uint32_t port, uint32_t value, int width) {
    retricky_port_out(port, value, width);
}

void recomp_debug_service(uint32_t service, uint32_t arg_va) {
    retricky_debug_service(service, arg_va);
}

void xbox_GuestCpuPreempt(uint32_t va) {
    retricky_guest_cpu_preempt(va);
}

/* ---- Register access for the runtime (guest_registers.h) ---- */

void retricky_read_registers(RetrickyRegisters* registers) {
    registers->eax = g_eax;
    registers->ecx = g_ecx;
    registers->edx = g_edx;
    registers->esp = g_esp;
    registers->esi = g_esi;
    registers->edi = g_edi;
    registers->ebx = g_ebx;
    registers->ebp = g_ebp;
}

void retricky_write_registers(const RetrickyRegisters* registers) {
    g_eax = registers->eax;
    g_ecx = registers->ecx;
    g_edx = registers->edx;
    g_esp = registers->esp;
}

/* ---- Running game threads (guest_registers.h) ---- */

/* Where retricky_exit_guest_thread() jumps back to, one per game thread. */
static RECOMP_TLS jmp_buf t_thread_exit;

int retricky_run_guest_thread(uint32_t address, uint32_t esp, uint32_t fs_base) {
    recomp_func_t function = recomp_lookup(address);
    if (function == NULL) {
        return 0;
    }
    g_fs_base = fs_base;
    g_esp = esp;
    if (setjmp(t_thread_exit) == 0) {
        function();
    }
    return 1;
}

void retricky_exit_guest_thread(void) {
    longjmp(t_thread_exit, 1);
}

uint32_t retricky_call_guest_function(uint32_t address, const uint32_t* arguments, int count) {
    recomp_func_t function = recomp_lookup(address);
    uint32_t saved_esp = g_esp;
    int i;
    if (function == NULL) {
        retricky_report_bad_call(address, 1);
        return 0;
    }

    for (i = count - 1; i >= 0; --i) {
        g_esp -= 4;
        MEM32(g_esp) = arguments[i];
    }

    g_esp -= 4;
    MEM32(g_esp) = 0; /* Return address */
    function();
    g_esp = saved_esp;
    return g_eax;
}

void retricky_set_thread_context(uint32_t esp, uint32_t fs_base) {
    g_esp = esp;
    g_fs_base = fs_base;
}

void retricky_set_preempt_request(int requested) {
    g_xbox_guest_cpu_preempt = requested;
}

/* ---- Setting up, used by main.cpp ---- */

void retricky_set_guest_layout(void* host_base, uint32_t code_start, uint32_t code_end) {
    g_xbox_mem_offset = (ptrdiff_t)host_base;
    g_xbox_code_lo = code_start;
    g_xbox_code_hi = code_end;
    recomp_dispatch_init(); /* Faster lookups for indirect calls; optional. */
}

/* Writes this thread's registers and the last indirect calls into text, for
 * crash reports. */
void retricky_describe_cpu(char* text, size_t size) {
    int written = snprintf(text, size,
                           "Game CPU registers (this thread):\n"
                           "  eax %08X  ebx %08X  ecx %08X  edx %08X\n"
                           "  esi %08X  edi %08X  ebp %08X  esp %08X\n"
                           "  fs base (processor control block) %08X\n"
                           "Last indirect calls (newest last):\n ",
                           (unsigned)g_eax, (unsigned)g_ebx, (unsigned)g_ecx, (unsigned)g_edx,
                           (unsigned)g_esi, (unsigned)g_edi, (unsigned)g_ebp, (unsigned)g_esp,
                           (unsigned)g_fs_base);
    uint32_t i;

    for (i = 0; i < ICALL_TRACE_SIZE && written > 0 && (size_t)written < size; ++i) {
        uint32_t index = (g_icall_trace_idx + i) & (ICALL_TRACE_SIZE - 1);
        written += snprintf(text + written, size - (size_t)written, " %08X",
                            (unsigned)g_icall_trace[index]);
    }
}

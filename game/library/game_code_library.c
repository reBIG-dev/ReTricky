/* The game code library's side of game_code_interface.h.
 *
 * Built together with the translated code and lifted_code_bridge.c into
 * game-code.dll. The translated code calls ReTricky's functions by name; here
 * each of those names passes the call on through the table retricky.exe gave. */
#include "game_code_interface.h"

/* Generated: RETRICKY_GAME_CODE_VERSION and RETRICKY_REPLACED_FUNCTIONS. */
#include "replaced_function_list.h"

#include <string.h>

#ifdef _WIN32
#define EXPORTED __declspec(dllexport)
#else
#define EXPORTED __attribute__((visibility("default")))
#endif

static const RetrickyHostFunctions* g_host;

/* ---- ReTricky's functions, by the names the game code uses ---- */

RetrickyGuestFunction retricky_lookup_kernel_function(uint32_t address) {
    return g_host->lookup_kernel_function(address);
}

void retricky_report_bad_call(uint32_t address, int is_code) {
    g_host->report_bad_call(address, is_code);
}

uint32_t retricky_port_in(uint32_t port, int width) {
    return g_host->port_in(port, width);
}

void retricky_port_out(uint32_t port, uint32_t value, int width) {
    g_host->port_out(port, value, width);
}

void retricky_guest_cpu_preempt(uint32_t address) {
    g_host->guest_cpu_preempt(address);
}

void retricky_debug_service(uint32_t service, uint32_t argument) {
    g_host->debug_service(service, argument);
}

uint32_t retricky_rider_stat(uint32_t address, uint32_t most) {
    return g_host->rider_stat(address, most);
}

float retricky_rider_speed(uint32_t rider, float speed) {
    return g_host->rider_speed(rider, speed);
}

void retricky_pause_menu_drawn(uint32_t menu) {
    g_host->pause_menu_drawn(menu);
}

int retricky_pause_menu_left(uint32_t menu) {
    return g_host->pause_menu_left(menu);
}

void retricky_before_first_screen(void) {
    g_host->before_first_screen();
}

void retricky_rider_put_at_start(void) {
    g_host->rider_put_at_start();
}

void retricky_run_wrapped_function(uint32_t address, RetrickyGuestFunction original) {
    g_host->run_wrapped_function(address, original);
}

/* The functions ReTricky supplies instead of the game's own: one number for
 * each, its place in the table, and one function that calls it. */
enum {
#define PLACE_IN_TABLE(name) place_of_##name,
    RETRICKY_REPLACED_FUNCTIONS(PLACE_IN_TABLE)
#undef PLACE_IN_TABLE
};

#define PASS_ON(name)                                                                              \
    void name(void) {                                                                              \
        g_host->replaced_functions[place_of_##name]();                                             \
    }
RETRICKY_REPLACED_FUNCTIONS(PASS_ON)
#undef PASS_ON

/* ---- Connecting ---- */

/* In lifted_code_bridge.c. */
void retricky_set_guest_layout(void* host_base, uint32_t code_start, uint32_t code_end);
void retricky_describe_cpu(char* text, size_t size);

EXPORTED const RetrickyGameCode* retricky_connect_game_code(const char* version,
                                                            const RetrickyHostFunctions* host) {
    static const RetrickyGameCode gameCode = {
        retricky_read_registers,      retricky_write_registers,     retricky_run_guest_thread,
        retricky_exit_guest_thread,   retricky_call_guest_function, retricky_set_thread_context,
        retricky_set_preempt_request, retricky_set_guest_layout,    retricky_describe_cpu,
    };
    if (strcmp(version, RETRICKY_GAME_CODE_VERSION) != 0) {
        return NULL;
    }
    g_host = host;
    return &gameCode;
}

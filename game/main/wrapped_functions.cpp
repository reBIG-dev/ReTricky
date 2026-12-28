// See wrapped_functions.h.

#include "wrapped_functions.h"

#include "custom_maps.h"

extern "C" void retricky_run_wrapped_function(std::uint32_t address,
                                              RetrickyGuestFunction original) {
    if (!custom_maps::runInstead(address, original)) {
        original();
    }
}

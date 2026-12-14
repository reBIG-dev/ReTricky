// Loads an XBE into guest memory, as the Xbox kernel does when a game starts.
#pragma once

#include "retricky/core/guest_memory.h"
#include "retricky/xbe/xbe_file.h"

#include <cstdint>

namespace retricky::kernel {

struct LoadedImage {
    std::uint32_t entryPoint = 0;
    // The lowest and highest+1 addresses of the executable sections. The
    // translated code only allows indirect calls into this range.
    std::uint32_t codeStart = 0;
    std::uint32_t codeEnd = 0;
};

// Copies the headers and every section to the addresses the XBE asks for.
// Memory a section reserves beyond its data in the file is left as zeros.
//
// All sections are loaded up front, including ones the game would normally
// load later with XeLoadSection. That is safe because SSX Tricky's sections do
// not overlap; XeLoadSection then has nothing left to do.
LoadedImage loadXbe(const xbe::XbeFile& xbe, core::GuestMemory& memory);

} // namespace retricky::kernel

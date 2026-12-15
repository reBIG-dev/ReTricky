// Kernel-internal parts of the file functions (files.cpp).
#pragma once

#include <cstdint>

namespace retricky::kernel {

// Called when the game closes the last handle to a kernel object: closes the
// host file behind it, if it is a file, and deletes it if the game asked for that.
void releaseFileObject(std::uint32_t object);

} // namespace retricky::kernel

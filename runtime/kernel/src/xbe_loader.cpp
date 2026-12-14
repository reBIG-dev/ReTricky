#include "retricky/kernel/xbe_loader.h"

#include "retricky/core/log.h"

#include <algorithm>
#include <span>

namespace retricky::kernel {

namespace {

void copyFromFile(const xbe::XbeFile& xbe, std::uint32_t fileOffset, std::uint32_t size,
                  std::uint32_t address, core::GuestMemory& memory) {
    const auto* start = reinterpret_cast<const std::byte*>(xbe.bytes().data() + fileOffset);
    memory.writeBytes(address, std::span(start, size));
}

} // namespace

LoadedImage loadXbe(const xbe::XbeFile& xbe, core::GuestMemory& memory) {
    // The game reads its own headers (for example the certificate), so they are
    // loaded at the base address just like on the console.
    memory.commit(xbe.baseAddress(), xbe.headerSize());
    copyFromFile(xbe, 0, xbe.headerSize(), xbe.baseAddress(), memory);

    LoadedImage image;
    image.entryPoint = xbe.entryPoint();
    image.codeStart = UINT32_MAX;

    for (const xbe::Section& section : xbe.sections()) {
        memory.commit(section.virtualAddress, section.virtualSize);
        const std::uint32_t bytesFromFile = std::min(section.fileSize, section.virtualSize);
        copyFromFile(xbe, section.fileOffset, bytesFromFile, section.virtualAddress, memory);

        if (section.executable) {
            image.codeStart = std::min(image.codeStart, section.virtualAddress);
            image.codeEnd = std::max(image.codeEnd, section.virtualAddress + section.virtualSize);
        }
        core::logDebug("loader", "Loaded section " + section.name + " at " +
                                     core::hex32(section.virtualAddress) + ", " +
                                     std::to_string(section.virtualSize) + " bytes");
    }

    if (image.codeEnd == 0) {
        image.codeStart = 0;
    }
    return image;
}

} // namespace retricky::kernel

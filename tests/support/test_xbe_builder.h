// Builds a small, made-up Xbox executable (XBE) for tests.
//
// It has the real header layout (see xbe_file.h) but contains no real code:
// one executable section, one read-only section holding the kernel import
// table, and one library version entry.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace test_xbe {

struct Options {
    bool debugBuild = false;
    std::uint32_t titleId = 0x12345678;
    std::string titleName = "Test Game";
    std::vector<std::uint32_t> kernelImports = {1, 49, 187};
};

// Virtual addresses and file layout used by the builder.
inline constexpr std::uint32_t kBase = 0x10000;
inline constexpr std::uint32_t kHeaderSize = 0x1000;
inline constexpr std::uint32_t kTextAddress = 0x11000;
inline constexpr std::uint32_t kDataAddress = 0x12000;
inline constexpr std::uint32_t kEntryPoint = kTextAddress + 0x10;

inline std::vector<char> build(const Options& options = {}) {
    std::vector<char> bytes(0x3000, '\0');
    auto put32 = [&bytes](std::uint32_t offset, std::uint32_t value) {
        for (int i = 0; i < 4; ++i) {
            bytes[offset + std::uint32_t(i)] = static_cast<char>(value >> (8 * i));
        }
    };
    auto put16 = [&bytes](std::uint32_t offset, std::uint16_t value) {
        bytes[offset] = static_cast<char>(value & 0xff);
        bytes[offset + 1] = static_cast<char>(value >> 8);
    };
    auto putText = [&bytes](std::uint32_t offset, const std::string& text) {
        for (std::size_t i = 0; i < text.size(); ++i) {
            bytes[offset + i] = text[i];
        }
    };

    const std::uint32_t certificate = 0x200;
    const std::uint32_t sectionHeaders = 0x400;
    const std::uint32_t sectionNames = 0x500;
    const std::uint32_t libraries = 0x600;

    putText(0, "XBEH");
    put32(0x104, kBase);
    put32(0x108, kHeaderSize);
    put32(0x118, kBase + certificate);
    put32(0x11C, 2);
    put32(0x120, kBase + sectionHeaders);
    put32(0x128, kEntryPoint ^ (options.debugBuild ? 0x94859D4B : 0xA8FC57AB));
    put32(0x158, kDataAddress ^ (options.debugBuild ? 0xEFB1F152 : 0x5B6D40B6));
    put32(0x160, 1);
    put32(0x164, kBase + libraries);

    put32(certificate + 0x08, options.titleId);
    for (std::size_t i = 0; i < options.titleName.size(); ++i) {
        put16(certificate + 0x0C + std::uint32_t(i) * 2,
              static_cast<std::uint16_t>(options.titleName[i]));
    }
    put32(certificate + 0xA0, 1);
    put32(certificate + 0xAC, 3);

    // Section 0: .text, executable. Section 1: .rdata, holds the kernel imports.
    putText(sectionNames, ".text");
    putText(sectionNames + 8, ".rdata");
    const std::uint32_t text = sectionHeaders;
    put32(text + 0, 0x4 | 0x2);
    put32(text + 4, kTextAddress);
    put32(text + 8, 0x1000);
    put32(text + 12, 0x1000);
    put32(text + 16, 0x1000);
    put32(text + 20, kBase + sectionNames);
    const std::uint32_t rdata = sectionHeaders + 56;
    put32(rdata + 0, 0x2);
    put32(rdata + 4, kDataAddress);
    put32(rdata + 8, 0x1000);
    put32(rdata + 12, 0x2000);
    put32(rdata + 16, 0x1000);
    put32(rdata + 20, kBase + sectionNames + 8);

    putText(libraries, "D3D8");
    put16(libraries + 8, 1);
    put16(libraries + 10, 0);
    put16(libraries + 12, 3925);

    for (std::size_t i = 0; i < options.kernelImports.size(); ++i) {
        put32(0x2000 + std::uint32_t(i) * 4, 0x80000000 | options.kernelImports[i]);
    }
    return bytes;
}

} // namespace test_xbe

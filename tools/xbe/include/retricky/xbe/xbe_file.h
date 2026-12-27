// Reads the layout of an Xbox executable (XBE), such as the game's default.xbe.
//
// The install pipeline needs this to know where the code and data are, which
// Xbox kernel functions the game calls, and which versions of Microsoft's Xbox
// libraries were built into it. Nothing is executed or modified here.
//
// XBE layout in brief (all values little-endian):
//   0x000  "XBEH" magic
//   0x104  base address the image is loaded at (0x10000 for retail games)
//   0x118  address of the certificate (title ID, name, region, version)
//   0x11C  number of sections, 0x120 address of the section headers
//   0x10C  size of the whole image in memory
//   0x128  entry point, XOR-encoded with a retail or debug key
//   0x12C  address of the thread-local storage directory (0 if none)
//   0x158  kernel import table address, XOR-encoded the same way
//   0x160  number of library versions, 0x164 their address
// "Address" means a virtual address; subtract the base address to get the
// position in the file for anything inside the headers.
#pragma once

#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

namespace retricky::xbe {

class XbeError : public std::runtime_error {
  public:
    using std::runtime_error::runtime_error;
};

struct Section {
    std::string name;
    std::uint32_t virtualAddress = 0;
    std::uint32_t virtualSize = 0;
    std::uint32_t fileOffset = 0;
    std::uint32_t fileSize = 0;
    bool writable = false;
    bool executable = false;
};

struct LibraryVersion {
    std::string name; // e.g. "D3D8"
    std::uint16_t major = 0;
    std::uint16_t minor = 0;
    std::uint16_t build = 0;
};

struct Certificate {
    std::uint32_t titleId = 0;
    std::string titleName;
    std::uint32_t gameRegion = 0; // Bit flags: 1 = North America, 2 = Japan, 4 = rest of world
    std::uint32_t version = 0;
};

enum class BuildKind { Retail, Debug };

class XbeFile {
  public:
    // Parses an XBE held in memory. Throws XbeError if it is not a valid XBE.
    explicit XbeFile(std::vector<char> bytes);

    std::uint32_t baseAddress() const {
        return baseAddress_;
    }

    // Size of the headers, which are loaded at baseAddress() along with the sections.
    std::uint32_t headerSize() const {
        return headerSize_;
    }

    // Size of the loaded image, from the base address to the end of the last section.
    std::uint32_t imageSize() const {
        return imageSize_;
    }

    // Virtual address of the thread-local storage directory, or 0 if the game has none.
    std::uint32_t tlsDirectoryAddress() const {
        return tlsDirectoryAddress_;
    }

    // The whole file, for loading the headers and section data into memory.
    const std::vector<char>& bytes() const {
        return bytes_;
    }

    std::uint32_t entryPoint() const {
        return entryPoint_;
    }

    BuildKind buildKind() const {
        return buildKind_;
    }

    const Certificate& certificate() const {
        return certificate_;
    }

    const std::vector<Section>& sections() const {
        return sections_;
    }

    const std::vector<LibraryVersion>& libraries() const {
        return libraries_;
    }

    // Kernel functions the game imports, by ordinal number, in table order.
    const std::vector<std::uint32_t>& kernelImports() const {
        return kernelImports_;
    }

    // Virtual address of the kernel import table. Before the game starts, each
    // entry is replaced with the address of the matching kernel function or variable.
    std::uint32_t kernelImportTableAddress() const {
        return kernelImportTableAddress_;
    }

    // The section containing a virtual address, or nullptr.
    const Section* sectionAt(std::uint32_t virtualAddress) const;

    // Title ID as the 8 hexadecimal digits usually shown, e.g. "45410004".
    std::string titleIdText() const;

  private:
    std::uint32_t read32(std::uint64_t fileOffset) const;
    std::uint16_t read16(std::uint64_t fileOffset) const;
    std::uint32_t headerOffset(std::uint32_t virtualAddress) const;
    std::uint32_t fileOffsetOf(std::uint32_t virtualAddress) const;

    void readCertificate();
    void readSections();
    void readLibraries();
    void decodeEntryPointAndImports();

    std::vector<char> bytes_;
    std::uint32_t baseAddress_ = 0;
    std::uint32_t headerSize_ = 0;
    std::uint32_t imageSize_ = 0;
    std::uint32_t tlsDirectoryAddress_ = 0;
    std::uint32_t entryPoint_ = 0;
    BuildKind buildKind_ = BuildKind::Retail;
    Certificate certificate_;
    std::vector<Section> sections_;
    std::vector<LibraryVersion> libraries_;
    std::vector<std::uint32_t> kernelImports_;
    std::uint32_t kernelImportTableAddress_ = 0;
};

} // namespace retricky::xbe

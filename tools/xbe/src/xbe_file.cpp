#include "retricky/xbe/xbe_file.h"

#include <cstdio>
#include <cstring>

namespace retricky::xbe {

namespace {

// Header field positions (see the layout summary in xbe_file.h).
constexpr std::uint32_t kBaseAddressField = 0x104;
constexpr std::uint32_t kHeaderSizeField = 0x108;
constexpr std::uint32_t kImageSizeField = 0x10C;
constexpr std::uint32_t kCertificateField = 0x118;
constexpr std::uint32_t kSectionCountField = 0x11C;
constexpr std::uint32_t kSectionHeadersField = 0x120;
constexpr std::uint32_t kEntryPointField = 0x128;
constexpr std::uint32_t kTlsDirectoryField = 0x12C;
constexpr std::uint32_t kKernelImportsField = 0x158;
constexpr std::uint32_t kLibraryCountField = 0x160;
constexpr std::uint32_t kLibraryVersionsField = 0x164;

// The entry point and kernel import address are XOR-encoded with one of these keys.
constexpr std::uint32_t kRetailEntryKey = 0xA8FC57AB;
constexpr std::uint32_t kDebugEntryKey = 0x94859D4B;
constexpr std::uint32_t kRetailImportKey = 0x5B6D40B6;
constexpr std::uint32_t kDebugImportKey = 0xEFB1F152;

// Certificate field positions, relative to the certificate.
constexpr std::uint32_t kTitleIdField = 0x08;
constexpr std::uint32_t kTitleNameField = 0x0C;
constexpr std::uint32_t kTitleNameCharacters = 40; // UTF-16 characters
constexpr std::uint32_t kGameRegionField = 0xA0;
constexpr std::uint32_t kVersionField = 0xAC;

constexpr std::uint32_t kSectionHeaderSize = 56;
constexpr std::uint32_t kSectionWritableFlag = 0x1;
constexpr std::uint32_t kSectionExecutableFlag = 0x4;
constexpr std::uint32_t kLibraryVersionSize = 16;

// Kernel imports are stored as 0x80000000 | ordinal, ending with zero.
constexpr std::uint32_t kImportByOrdinalFlag = 0x80000000;
constexpr std::size_t kMaxKernelImports = 400; // The Xbox kernel exports about 370 functions

} // namespace

XbeFile::XbeFile(std::vector<char> bytes) : bytes_(std::move(bytes)) {
    if (bytes_.size() < 0x178 || std::memcmp(bytes_.data(), "XBEH", 4) != 0) {
        throw XbeError("Not an Xbox executable (the file does not start with XBEH)");
    }
    baseAddress_ = read32(kBaseAddressField);
    headerSize_ = read32(kHeaderSizeField);
    imageSize_ = read32(kImageSizeField);
    tlsDirectoryAddress_ = read32(kTlsDirectoryField);
    if (headerSize_ > bytes_.size()) {
        throw XbeError("The XBE headers are larger than the file; it may be truncated");
    }

    readCertificate();
    readSections();
    readLibraries();
    decodeEntryPointAndImports();
}

const Section* XbeFile::sectionAt(std::uint32_t virtualAddress) const {
    for (const Section& section : sections_) {
        if (virtualAddress >= section.virtualAddress &&
            virtualAddress - section.virtualAddress < section.virtualSize) {
            return &section;
        }
    }
    return nullptr;
}

std::string XbeFile::titleIdText() const {
    char text[9];
    std::snprintf(text, sizeof(text), "%08X", certificate_.titleId);
    return text;
}

std::uint32_t XbeFile::read32(std::uint64_t fileOffset) const {
    if (fileOffset + 4 > bytes_.size()) {
        throw XbeError("The XBE is shorter than its headers say; it may be truncated");
    }
    const auto* b = reinterpret_cast<const unsigned char*>(bytes_.data() + fileOffset);
    return std::uint32_t(b[0]) | (std::uint32_t(b[1]) << 8) | (std::uint32_t(b[2]) << 16) |
           (std::uint32_t(b[3]) << 24);
}

std::uint16_t XbeFile::read16(std::uint64_t fileOffset) const {
    if (fileOffset + 2 > bytes_.size()) {
        throw XbeError("The XBE is shorter than its headers say; it may be truncated");
    }
    const auto* b = reinterpret_cast<const unsigned char*>(bytes_.data() + fileOffset);
    return static_cast<std::uint16_t>(b[0] | (b[1] << 8));
}

// Converts a virtual address that points into the headers to a file position.
std::uint32_t XbeFile::headerOffset(std::uint32_t virtualAddress) const {
    if (virtualAddress < baseAddress_ || virtualAddress - baseAddress_ >= headerSize_) {
        throw XbeError("An XBE header points outside the headers; the file may be corrupt");
    }
    return virtualAddress - baseAddress_;
}

// Converts a virtual address inside any section to a file position.
std::uint32_t XbeFile::fileOffsetOf(std::uint32_t virtualAddress) const {
    for (const Section& section : sections_) {
        if (virtualAddress >= section.virtualAddress &&
            virtualAddress - section.virtualAddress < section.fileSize) {
            return section.fileOffset + (virtualAddress - section.virtualAddress);
        }
    }
    throw XbeError("An XBE address is not inside any section; the file may be corrupt");
}

void XbeFile::readCertificate() {
    const std::uint32_t certificate = headerOffset(read32(kCertificateField));
    certificate_.titleId = read32(certificate + kTitleIdField);
    certificate_.gameRegion = read32(certificate + kGameRegionField);
    certificate_.version = read32(certificate + kVersionField);

    // The title is UTF-16. Game titles are plain ASCII, so other characters become '?'.
    for (std::uint32_t i = 0; i < kTitleNameCharacters; ++i) {
        const std::uint16_t character = read16(certificate + kTitleNameField + i * 2);
        if (character == 0) {
            break;
        }
        certificate_.titleName += character < 0x80 ? static_cast<char>(character) : '?';
    }
}

void XbeFile::readSections() {
    const std::uint32_t count = read32(kSectionCountField);
    const std::uint32_t headers = headerOffset(read32(kSectionHeadersField));

    for (std::uint32_t i = 0; i < count; ++i) {
        const std::uint32_t header = headers + i * kSectionHeaderSize;
        const std::uint32_t flags = read32(header);

        Section section;
        section.virtualAddress = read32(header + 4);
        section.virtualSize = read32(header + 8);
        section.fileOffset = read32(header + 12);
        section.fileSize = read32(header + 16);
        section.writable = (flags & kSectionWritableFlag) != 0;
        section.executable = (flags & kSectionExecutableFlag) != 0;

        if (std::uint64_t(section.fileOffset) + section.fileSize > bytes_.size()) {
            throw XbeError("XBE section " + std::to_string(i) +
                           " extends past the end of the file; it may be truncated");
        }

        const std::uint32_t name = headerOffset(read32(header + 20));
        while (name + section.name.size() < headerSize_ && bytes_[name + section.name.size()]) {
            section.name += bytes_[name + section.name.size()];
        }
        sections_.push_back(section);
    }
}

void XbeFile::readLibraries() {
    const std::uint32_t count = read32(kLibraryCountField);
    if (count == 0) {
        return;
    }
    const std::uint32_t table = headerOffset(read32(kLibraryVersionsField));

    for (std::uint32_t i = 0; i < count; ++i) {
        const std::uint32_t entry = table + i * kLibraryVersionSize;
        if (entry + kLibraryVersionSize > headerSize_) {
            throw XbeError("The XBE library list runs past the headers");
        }
        LibraryVersion library;
        for (std::uint32_t c = 0; c < 8 && bytes_[entry + c] != 0; ++c) {
            library.name += bytes_[entry + c];
        }
        library.major = read16(entry + 8);
        library.minor = read16(entry + 10);
        library.build = read16(entry + 12);
        libraries_.push_back(library);
    }
}

void XbeFile::decodeEntryPointAndImports() {
    const std::uint32_t encodedEntry = read32(kEntryPointField);
    const std::uint32_t encodedImports = read32(kKernelImportsField);

    // Try the retail key first: the decoded entry point must land in an executable section.
    const Section* retailSection = sectionAt(encodedEntry ^ kRetailEntryKey);
    if (retailSection != nullptr && retailSection->executable) {
        buildKind_ = BuildKind::Retail;
        entryPoint_ = encodedEntry ^ kRetailEntryKey;
    } else {
        const Section* debugSection = sectionAt(encodedEntry ^ kDebugEntryKey);
        if (debugSection == nullptr || !debugSection->executable) {
            throw XbeError("The XBE entry point could not be decoded");
        }
        buildKind_ = BuildKind::Debug;
        entryPoint_ = encodedEntry ^ kDebugEntryKey;
    }

    const std::uint32_t importKey =
        buildKind_ == BuildKind::Retail ? kRetailImportKey : kDebugImportKey;
    kernelImportTableAddress_ = encodedImports ^ importKey;
    std::uint32_t position = fileOffsetOf(kernelImportTableAddress_);

    while (true) {
        const std::uint32_t value = read32(position);
        if (value == 0) {
            break;
        }
        if ((value & kImportByOrdinalFlag) == 0) {
            throw XbeError("An XBE kernel import is not by ordinal; the file may be corrupt");
        }
        kernelImports_.push_back(value & ~kImportByOrdinalFlag);
        if (kernelImports_.size() > kMaxKernelImports) {
            throw XbeError("The XBE kernel import table has no end; the file may be corrupt");
        }
        position += 4;
    }
}

} // namespace retricky::xbe

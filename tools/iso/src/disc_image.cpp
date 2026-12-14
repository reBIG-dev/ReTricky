#include "retricky/iso/disc_image.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstring>

namespace retricky::iso {

namespace {

constexpr char kVolumeMagic[] = "MICROSOFT*XBOX*MEDIA";
constexpr std::size_t kVolumeMagicLength = sizeof(kVolumeMagic) - 1;
constexpr std::uint32_t kVolumeDescriptorSector = 32;

// Where the game partition starts in the image formats we know about.
constexpr std::array<std::uint64_t, 4> kPartitionOffsets = {
    0x00000000, // XISO: the image is only the game partition
    0x18300000, // Redump image of an XGD1 disc (original Xbox games such as SSX Tricky)
    0x0FD90000, // Redump image of an XGD2 disc
    0x02080000, // Redump image of an XGD3 disc
};

// Directory entries are padded with this byte at the end of each sector.
constexpr std::uint16_t kPaddingMarker = 0xFFFF;
constexpr std::uint8_t kDirectoryAttribute = 0x10;

// A disc with directories nested this deep is treated as corrupt.
constexpr int kMaxDirectoryDepth = 32;

std::uint16_t readLittleEndian16(const char* bytes) {
    const auto* b = reinterpret_cast<const unsigned char*>(bytes);
    return static_cast<std::uint16_t>(b[0] | (b[1] << 8));
}

std::uint32_t readLittleEndian32(const char* bytes) {
    const auto* b = reinterpret_cast<const unsigned char*>(bytes);
    return std::uint32_t(b[0]) | (std::uint32_t(b[1]) << 8) | (std::uint32_t(b[2]) << 16) |
           (std::uint32_t(b[3]) << 24);
}

std::string toLower(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}

} // namespace

DiscImage::DiscImage(const std::filesystem::path& imagePath) : imagePath_(imagePath) {
    std::error_code error;
    imageSize_ = std::filesystem::file_size(imagePath, error);
    if (error) {
        throw DiscError("Cannot read the disc image " + imagePath.string() + ": " +
                        error.message());
    }

    stream_.open(imagePath, std::ios::binary);
    if (!stream_) {
        throw DiscError("Cannot open the disc image " + imagePath.string());
    }

    findPartition();

    std::array<char, 8> root{};
    readBytes(partitionOffset_ + std::uint64_t(kVolumeDescriptorSector) * kSectorSize +
                  kVolumeMagicLength,
              root.data(), root.size());
    const std::uint32_t rootSector = readLittleEndian32(root.data());
    const std::uint32_t rootSize = readLittleEndian32(root.data() + 4);

    readDirectory(rootSector, rootSize, "", 0);

    std::sort(files_.begin(), files_.end(),
              [](const DiscFile& a, const DiscFile& b) { return a.path < b.path; });
}

const DiscFile* DiscImage::find(const std::string& path) const {
    const std::string wanted = toLower(path);
    for (const DiscFile& file : files_) {
        if (toLower(file.path) == wanted) {
            return &file;
        }
    }
    return nullptr;
}

void DiscImage::readFile(const DiscFile& file,
                         const std::function<void(const char* data, std::size_t size)>& consumer,
                         std::size_t chunkSize) {
    if (file.isDirectory) {
        throw DiscError(file.path + " is a directory, not a file");
    }

    std::vector<char> chunk(chunkSize);
    std::uint64_t offset = partitionOffset_ + std::uint64_t(file.sector) * kSectorSize;
    std::uint64_t remaining = file.size;

    while (remaining > 0) {
        const std::size_t take =
            remaining < chunkSize ? static_cast<std::size_t>(remaining) : chunkSize;
        readBytes(offset, chunk.data(), take);
        consumer(chunk.data(), take);
        offset += take;
        remaining -= take;
    }
}

std::vector<char> DiscImage::readWholeFile(const DiscFile& file) {
    std::vector<char> contents;
    contents.reserve(file.size);
    readFile(file, [&contents](const char* data, std::size_t size) {
        contents.insert(contents.end(), data, data + size);
    });
    return contents;
}

void DiscImage::findPartition() {
    for (std::uint64_t offset : kPartitionOffsets) {
        const std::uint64_t magicOffset =
            offset + std::uint64_t(kVolumeDescriptorSector) * kSectorSize;
        if (magicOffset + kVolumeMagicLength > imageSize_) {
            continue;
        }
        std::array<char, kVolumeMagicLength> magic{};
        readBytes(magicOffset, magic.data(), magic.size());
        if (std::memcmp(magic.data(), kVolumeMagic, kVolumeMagicLength) == 0) {
            partitionOffset_ = offset;
            return;
        }
    }
    throw DiscError(imagePath_.string() +
                    " is not an Xbox disc image (no XDVDFS file system was found)");
}

void DiscImage::readDirectory(std::uint32_t sector, std::uint32_t size,
                              const std::string& parentPath, int depth) {
    if (size == 0) {
        return; // An empty directory has no table.
    }
    if (depth > kMaxDirectoryDepth) {
        throw DiscError("Directories are nested too deeply; the disc image may be corrupt");
    }

    std::vector<char> table(size);
    readBytes(partitionOffset_ + std::uint64_t(sector) * kSectorSize, table.data(), size);

    // Walk the binary tree. Offsets are in 4-byte units from the start of the table.
    std::vector<std::uint32_t> pending = {0};
    std::vector<bool> visited(size / 4 + 1, false);

    while (!pending.empty()) {
        const std::uint32_t entryOffset = pending.back();
        pending.pop_back();

        constexpr std::uint32_t kHeaderSize = 14;
        if (entryOffset + kHeaderSize > size || visited[entryOffset / 4]) {
            continue;
        }
        visited[entryOffset / 4] = true;

        const char* entry = table.data() + entryOffset;
        const std::uint16_t left = readLittleEndian16(entry);
        const std::uint16_t right = readLittleEndian16(entry + 2);
        if (left == kPaddingMarker && right == kPaddingMarker) {
            continue;
        }

        const std::uint32_t dataSector = readLittleEndian32(entry + 4);
        const std::uint32_t dataSize = readLittleEndian32(entry + 8);
        const auto attributes = static_cast<std::uint8_t>(entry[12]);
        const auto nameLength = static_cast<std::uint8_t>(entry[13]);
        if (entryOffset + kHeaderSize + nameLength > size) {
            throw DiscError("A directory entry runs past the end of its directory");
        }

        DiscFile file;
        file.path = parentPath + std::string(entry + kHeaderSize, nameLength);
        file.sector = dataSector;
        file.size = dataSize;
        file.isDirectory = (attributes & kDirectoryAttribute) != 0;
        files_.push_back(file);

        if (file.isDirectory) {
            readDirectory(dataSector, dataSize, file.path + "/", depth + 1);
        }
        if (left != 0) {
            pending.push_back(std::uint32_t(left) * 4);
        }
        if (right != 0) {
            pending.push_back(std::uint32_t(right) * 4);
        }
    }
}

void DiscImage::readBytes(std::uint64_t offset, char* destination, std::size_t size) {
    if (offset + size > imageSize_) {
        throw DiscError("The disc image is shorter than expected; it may be incomplete");
    }
    stream_.clear();
    stream_.seekg(static_cast<std::streamoff>(offset));
    stream_.read(destination, static_cast<std::streamsize>(size));
    if (!stream_) {
        throw DiscError("Reading the disc image failed at byte " + std::to_string(offset));
    }
}

} // namespace retricky::iso

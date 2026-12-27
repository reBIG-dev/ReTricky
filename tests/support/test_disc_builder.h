// Builds small, made-up Xbox disc images for tests.
//
// The images use the real XDVDFS layout but contain only test data that the
// tests write themselves; no game data is involved. See disc_image.h for a
// description of the format.
#pragma once

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace test_disc {

struct File {
    std::string name; // Name inside its directory, e.g. "default.xbe"
    std::string contents;
};

struct Directory {
    std::string name; // Empty for the root directory
    std::vector<File> files;
    std::vector<Directory> subdirectories;
};

class Builder {
  public:
    static constexpr std::uint32_t kSectorSize = 2048;

    // partitionOffset: 0 for an XISO, or a Redump partition offset.
    explicit Builder(std::uint64_t partitionOffset = 0) : partitionOffset_(partitionOffset) {}

    // Writes the image to `path`. Returns false if the file could not be written.
    bool write(const Directory& root, const std::filesystem::path& path) {
        partition_.assign(std::size_t(33) * kSectorSize, '\0');
        const auto [rootSector, rootSize] = addDirectory(root);

        // Volume descriptor in sector 32: magic, root sector, root size.
        const std::string magic = "MICROSOFT*XBOX*MEDIA";
        const std::size_t descriptor = std::size_t(32) * kSectorSize;
        partition_.replace(descriptor, magic.size(), magic);
        putLittleEndian32(descriptor + magic.size(), rootSector);
        putLittleEndian32(descriptor + magic.size() + 4, rootSize);

        std::ofstream output(path, std::ios::binary);
        const std::string padding(static_cast<std::size_t>(partitionOffset_), '\0');
        output.write(padding.data(), static_cast<std::streamsize>(padding.size()));
        output.write(partition_.data(), static_cast<std::streamsize>(partition_.size()));
        return static_cast<bool>(output);
    }

  private:
    struct Placed {
        std::uint32_t sector;
        std::uint32_t size;
    };

    // Appends `bytes` at the next free sector and returns where they went.
    Placed place(const std::string& bytes) {
        const auto sector = static_cast<std::uint32_t>(partition_.size() / kSectorSize);
        partition_ += bytes;
        const std::size_t remainder = partition_.size() % kSectorSize;
        if (remainder != 0) {
            partition_.append(kSectorSize - remainder, '\0');
        }
        return {sector, static_cast<std::uint32_t>(bytes.size())};
    }

    Placed addDirectory(const Directory& directory) {
        struct Entry {
            std::string name;
            Placed data;
            bool isDirectory;
        };
        std::vector<Entry> entries;
        for (const File& file : directory.files) {
            entries.push_back({file.name, place(file.contents), false});
        }
        for (const Directory& sub : directory.subdirectories) {
            entries.push_back({sub.name, addDirectory(sub), true});
        }

        // Link the entries as a chain of right children: a valid binary tree.
        std::string table;
        for (std::size_t i = 0; i < entries.size(); ++i) {
            const std::size_t start = table.size();
            const std::size_t length = 14 + entries[i].name.size();
            const std::size_t next = (start + length + 3) / 4 * 4;
            const bool last = i + 1 == entries.size();
            appendLittleEndian16(table, 0);
            appendLittleEndian16(table, last ? 0 : static_cast<std::uint16_t>(next / 4));
            appendLittleEndian32(table, entries[i].data.sector);
            appendLittleEndian32(table, entries[i].data.size);
            table += static_cast<char>(entries[i].isDirectory ? 0x10 : 0x20);
            table += static_cast<char>(entries[i].name.size());
            table += entries[i].name;
            table.append(next - table.size(), '\xff');
        }

        return place(table);
    }

    void putLittleEndian32(std::size_t offset, std::uint32_t value) {
        for (int i = 0; i < 4; ++i) {
            partition_[offset + std::size_t(i)] = static_cast<char>(value >> (8 * i));
        }
    }

    static void appendLittleEndian16(std::string& out, std::uint16_t value) {
        out += static_cast<char>(value & 0xff);
        out += static_cast<char>(value >> 8);
    }

    static void appendLittleEndian32(std::string& out, std::uint32_t value) {
        for (int i = 0; i < 4; ++i) {
            out += static_cast<char>(value >> (8 * i));
        }
    }

    std::uint64_t partitionOffset_;
    std::string partition_;
};

} // namespace test_disc

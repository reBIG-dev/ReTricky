// Reads files from an original Xbox disc image.
//
// Xbox game discs store the game in an XDVDFS file system. A disc image can be:
//   - a full "Redump" style image, where the game partition starts part-way in, or
//   - an "XISO", which holds only the game partition.
// DiscImage finds the partition in either case.
//
// XDVDFS in brief:
//   - Sectors are 2048 bytes.
//   - Sector 32 of the partition holds the volume descriptor: a magic string,
//     then the sector and size of the root directory.
//   - A directory is a binary tree of entries. Each entry holds the offsets
//     (in 4-byte units) of its left and right neighbours in the tree, the
//     sector and size of its data, attribute flags, and its name.
#pragma once

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <stdexcept>
#include <string>
#include <vector>

namespace retricky::iso {

// Thrown when the image cannot be read or is not a valid Xbox disc image.
class DiscError : public std::runtime_error {
  public:
    using std::runtime_error::runtime_error;
};

struct DiscFile {
    std::string path;         // Relative path with '/' separators, e.g. "data/char/x.big"
    std::uint32_t sector = 0; // First sector, counted from the start of the partition
    std::uint32_t size = 0;   // Size in bytes (for directories: size of the directory table)
    bool isDirectory = false;
};

class DiscImage {
  public:
    static constexpr std::uint32_t kSectorSize = 2048;

    // Opens the image and finds the game partition. Throws DiscError on failure.
    explicit DiscImage(const std::filesystem::path& imagePath);

    // Where the game partition starts in the image, in bytes.
    std::uint64_t partitionOffset() const {
        return partitionOffset_;
    }

    // Every file and directory on the disc, sorted by path.
    const std::vector<DiscFile>& files() const {
        return files_;
    }

    // Finds a file by path. The comparison ignores letter case, as the Xbox does.
    // Returns nullptr if there is no such file.
    const DiscFile* find(const std::string& path) const;

    // Reads a file's contents in pieces of at most `chunkSize` bytes and passes
    // each piece to `consumer`. Throws DiscError if the image is too short.
    void readFile(const DiscFile& file,
                  const std::function<void(const char* data, std::size_t size)>& consumer,
                  std::size_t chunkSize = 1 << 20);

    // Reads a whole file into memory. Intended for small files such as default.xbe.
    std::vector<char> readWholeFile(const DiscFile& file);

  private:
    void findPartition();
    void readDirectory(std::uint32_t sector, std::uint32_t size, const std::string& parentPath,
                       int depth);
    void readBytes(std::uint64_t offset, char* destination, std::size_t size);

    std::filesystem::path imagePath_;
    std::ifstream stream_;
    std::uint64_t imageSize_ = 0;
    std::uint64_t partitionOffset_ = 0;
    std::vector<DiscFile> files_;
};

} // namespace retricky::iso

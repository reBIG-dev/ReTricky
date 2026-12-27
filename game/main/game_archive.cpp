// See game_archive.h.

#include "game_archive.h"

#include <cstddef>
#include <string>

namespace game_archive {

namespace {

// Reads bytes from front to back. Reading past the end gives zeros and sets
// failed().
class Reader {
  public:
    explicit Reader(std::span<const std::uint8_t> bytes) : bytes_(bytes) {}

    std::uint32_t byte() {
        if (position_ >= bytes_.size()) {
            failed_ = true;
            return 0;
        }
        return bytes_[position_++];
    }

    std::uint32_t bigEndian(int size) {
        std::uint32_t value = 0;
        for (int i = 0; i < size; ++i) {
            value = (value << 8) | byte();
        }
        return value;
    }

    bool failed() const {
        return failed_;
    }

  private:
    std::span<const std::uint8_t> bytes_;
    std::size_t position_ = 0;
    bool failed_ = false;
};

// One command of a packed file.
struct Command {
    std::uint32_t newBytes = 0;    // Copied from the packed file...
    std::uint32_t repeatBytes = 0; // ...then this many from the unpacked one,
    std::uint32_t distance = 0;    // starting this far back from its end.
    bool last = false;
};

Command readCommand(Reader& reader) {
    const std::uint32_t first = reader.byte();
    if (first < 0x80) {
        const std::uint32_t second = reader.byte();
        return {first & 3, ((first >> 2) & 7) + 3, ((first & 0x60) << 3) + second + 1};
    }

    if (first < 0xC0) {
        const std::uint32_t second = reader.byte();
        const std::uint32_t third = reader.byte();
        return {second >> 6, (first & 0x3F) + 4, ((second & 0x3F) << 8) + third + 1};
    }

    if (first < 0xE0) {
        const std::uint32_t second = reader.byte();
        const std::uint32_t third = reader.byte();
        const std::uint32_t fourth = reader.byte();
        return {first & 3, ((first & 0x0C) << 6) + fourth + 5,
                ((first & 0x10) << 12) + (second << 8) + third + 1};
    }

    if (first < 0xFC) {
        return {((first & 0x1F) << 2) + 4, 0, 0};
    }

    return {first & 3, 0, 0, true};
}

} // namespace

std::optional<Bytes> unpack(std::span<const std::uint8_t> packed) {
    Reader reader(packed);
    if (reader.bigEndian(2) != 0x10FB) {
        return std::nullopt;
    }

    const std::size_t size = reader.bigEndian(3);
    Bytes unpacked;
    unpacked.reserve(size);
    for (Command command; !command.last;) {
        command = readCommand(reader);

        for (std::uint32_t i = 0; i < command.newBytes; ++i) {
            unpacked.push_back(static_cast<std::uint8_t>(reader.byte()));
        }

        if (reader.failed() || command.distance > unpacked.size() ||
            unpacked.size() + command.repeatBytes > size) {
            return std::nullopt;
        }

        // One at a time: the bytes repeated can include ones just added.
        for (std::uint32_t i = 0; i < command.repeatBytes; ++i) {
            unpacked.push_back(unpacked[unpacked.size() - command.distance]);
        }
    }

    if (unpacked.size() != size) {
        return std::nullopt;
    }

    return unpacked;
}

std::optional<Bytes> readFile(std::span<const std::uint8_t> archive, std::string_view name) {
    Reader reader(archive);
    if (reader.bigEndian(2) != 0xC0FB) {
        return std::nullopt;
    }

    reader.bigEndian(2); // The size of the list.
    const std::uint32_t fileCount = reader.bigEndian(2);
    for (std::uint32_t i = 0; i < fileCount && !reader.failed(); ++i) {
        const std::size_t start = reader.bigEndian(3);
        const std::size_t size = reader.bigEndian(3);
        std::string fileName;

        while (const std::uint32_t letter = reader.byte()) {
            fileName.push_back(static_cast<char>(letter));
        }

        if (fileName != name) {
            continue;
        }

        if (reader.failed() || start > archive.size() || size > archive.size() - start) {
            return std::nullopt;
        }

        const std::span<const std::uint8_t> file = archive.subspan(start, size);
        if (size >= 2 && file[0] == 0x10 && file[1] == 0xFB) {
            return unpack(file);
        }

        return Bytes(file.begin(), file.end());
    }

    return std::nullopt;
}

} // namespace game_archive

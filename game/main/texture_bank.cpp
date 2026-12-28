// See texture_bank.h.

#include "texture_bank.h"

#include "texture_decoder.h"
#include "xbox_texture.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace texture_bank {
namespace {

using game_window::TextureImage;

constexpr std::uint32_t kLargestSide = 8192;

struct PictureInFile {
    xbox_texture::Description description; // Its size is that of whole blocks of pixels.
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::uint64_t pixels = 0; // Where they start.
};

template <std::size_t kSize>
std::optional<std::array<std::uint8_t, kSize>> readBytes(std::ifstream& file,
                                                         std::uint64_t position) {
    std::array<std::uint8_t, kSize> bytes{};
    file.seekg(static_cast<std::streamoff>(position));
    file.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(kSize));
    return file ? std::optional(bytes) : std::nullopt;
}

std::uint32_t numberAt(std::span<const std::uint8_t> bytes, std::size_t position,
                       std::size_t size) {
    std::uint32_t number = 0;
    for (std::size_t i = 0; i < size; ++i) {
        number |= std::uint32_t{bytes[position + i]} << (8 * i);
    }
    return number;
}

// The Xbox's number for a format of the banks, or 0.
std::uint32_t colourFormatOf(std::uint8_t formatInBank) {
    constexpr std::uint32_t kDxt1 = 0x0C;
    constexpr std::uint32_t kDxt3 = 0x0E;
    constexpr std::uint32_t kDxt5 = 0x0F;
    constexpr std::uint32_t kRowsOf32Bits = 0x12;
    switch (formatInBank) {
    case 0x60:
        return kDxt1;
    case 0x61:
        return kDxt3;
    case 0x62:
        return kDxt5;
    case 0x7D:
        return kRowsOf32Bits;
    default:
        return 0;
    }
}

std::optional<PictureInFile> findPicture(std::ifstream& file, std::uint64_t fileSize, int index) {
    constexpr std::uint32_t kMark = 0x58504853; // "SHPX"
    constexpr std::uint32_t kListStart = 16;
    constexpr std::uint32_t kListEntrySize = 8;
    constexpr std::uint32_t kPictureStartSize = 16;

    const auto start = readBytes<kListStart>(file, 0);
    if (!start || numberAt(*start, 0, 4) != kMark || index < 0 ||
        static_cast<std::uint32_t>(index) >= numberAt(*start, 8, 4)) {
        return std::nullopt;
    }
    const auto entry = readBytes<kListEntrySize>(
        file, kListStart + std::uint64_t{kListEntrySize} * static_cast<std::uint32_t>(index));
    if (!entry) {
        return std::nullopt;
    }
    const std::uint64_t place = numberAt(*entry, 4, 4);
    const auto header = readBytes<kPictureStartSize>(file, place);
    if (!header) {
        return std::nullopt;
    }

    PictureInFile picture;
    picture.width = numberAt(*header, 4, 2);
    picture.height = numberAt(*header, 6, 2);
    picture.pixels = place + kPictureStartSize;

    xbox_texture::Description& description = picture.description;
    description.colourFormat = colourFormatOf((*header)[0]);
    if (description.colourFormat == 0 || picture.width == 0 || picture.height == 0 ||
        picture.width > kLargestSide || picture.height > kLargestSide) {
        return std::nullopt;
    }

    description.compressed = (*header)[0] != 0x7D;
    description.width = picture.width;
    description.height = picture.height;
    if (description.compressed) {
        description.width = (picture.width + 3) / 4 * 4;
        description.height = (picture.height + 3) / 4 * 4;
    } else {
        description.bytesPerPixel = 4;
        description.pitch = 4 * picture.width;
    }
    const bool isWhole = picture.pixels + description.dataSize() <= fileSize;
    return isWhole ? std::optional(picture) : std::nullopt;
}

std::vector<std::uint32_t> readPixels(const std::filesystem::path& path,
                                      const PictureInFile& picture) {
    const xbox_texture::Description& description = picture.description;
    std::vector<std::uint8_t> data(description.dataSize());
    std::ifstream file(path, std::ios::binary);
    file.seekg(static_cast<std::streamoff>(picture.pixels));
    file.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(data.size()));
    std::vector<std::uint32_t> pixels = xbox_texture::decode(description, data);

    // Without the rest of the last blocks.
    if (description.width != picture.width) {
        for (std::uint32_t y = 0; y < picture.height; ++y) {
            const auto row = pixels.begin() + std::ptrdiff_t{y} * description.width;
            std::copy(row, row + picture.width, pixels.begin() + std::ptrdiff_t{y} * picture.width);
        }
    }
    pixels.resize(std::size_t{picture.width} * picture.height);
    return pixels;
}

struct Size {
    std::uint32_t width;
    std::uint32_t height;
};

std::vector<std::uint32_t> halved(const std::vector<std::uint32_t>& pixels, Size size) {
    // Two numbers of a pixel at a time, with room above each to add four of them up.
    constexpr std::uint32_t kEverySecond = 0x00FF00FF;
    constexpr std::uint32_t kRounding = 0x00020002;

    const Size half = {std::max(size.width / 2, 1u), std::max(size.height / 2, 1u)};
    std::vector<std::uint32_t> smaller;
    smaller.reserve(std::size_t{half.width} * half.height);
    for (std::uint32_t y = 0; y < half.height; ++y) {
        const std::uint32_t* upper = pixels.data() + std::size_t{2 * y} * size.width;
        const std::uint32_t* lower = 2 * y + 1 < size.height ? upper + size.width : upper;
        for (std::uint32_t x = 0; x < half.width; ++x) {
            const std::uint32_t left = 2 * x;
            const std::uint32_t right = std::min(left + 1, size.width - 1);
            std::uint32_t first = kRounding;
            std::uint32_t second = kRounding;
            for (const std::uint32_t pixel :
                 {upper[left], upper[right], lower[left], lower[right]}) {
                first += pixel & kEverySecond;
                second += pixel >> 8 & kEverySecond;
            }
            smaller.push_back((first >> 2 & kEverySecond) | (second >> 2 & kEverySecond) << 8);
        }
    }
    return smaller;
}

} // namespace

std::shared_ptr<const TextureImage> readPicture(const std::filesystem::path& path, int index) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) {
        return nullptr;
    }
    const auto fileSize = static_cast<std::uint64_t>(file.tellg());
    const std::optional<PictureInFile> picture = findPicture(file, fileSize, index);
    if (!picture) {
        return nullptr;
    }

    auto image = std::make_shared<TextureImage>();
    image->width = picture->width;
    image->height = picture->height;
    image->levels =
        static_cast<std::uint32_t>(std::bit_width(std::max(picture->width, picture->height)));
    image->redrawn = true;
    image->decoded = texture_decoder::runLater([image, path, found = *picture] {
        image->pixels = readPixels(path, found);
        addSmallerLevels(*image);
    });
    return image;
}

void addSmallerLevels(TextureImage& image) {
    Size size = {image.width, image.height};
    image.smallerLevels.clear();
    while (size.width > 1 || size.height > 1) {
        const std::vector<std::uint32_t>& before =
            image.smallerLevels.empty() ? image.pixels : image.smallerLevels.back();
        std::vector<std::uint32_t> smaller = halved(before, size);
        image.smallerLevels.push_back(std::move(smaller));
        size = {std::max(size.width / 2, 1u), std::max(size.height / 2, 1u)};
    }
}

} // namespace texture_bank

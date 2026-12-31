#include "jpeg_picture.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace retricky::launcher {

namespace {

constexpr int kMostPixels = 4096; // In each direction.

// A JPEG keeps a picture as squares of 8 x 8 values, called blocks here.
constexpr int kSide = 8;
using Block = std::array<int, kSide * kSide>;

// The values of a block are stored in this order: slanted lines from the top left.
constexpr std::array<int, 64> kStoredOrder = {
    0,  1,  8,  16, 9,  2,  3,  10, 17, 24, 32, 25, 18, 11, 4,  5,  12, 19, 26, 33, 40, 48,
    41, 34, 27, 20, 13, 6,  7,  14, 21, 28, 35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23,
    30, 37, 44, 51, 58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63};

// Codes of 1 to 16 bits, each standing for a value (Huffman coding).
struct CodeTable {
    std::array<int, 17> amount = {}; // How many codes there are of each length.
    std::vector<std::uint8_t> values;
};

// Brightness, or one of the two colour differences.
struct Channel {
    int id = 0;
    int across = 1; // Blocks in each part of the picture.
    int down = 1;
    std::size_t quantities = 0; // Which tables it uses.
    std::size_t firstCodes = 0;
    std::size_t otherCodes = 0;
    int previous = 0; // The last block's first value: the next one is stored as a difference.
    int width = 0;    // Of its own values, which are fewer if across or down is smaller.
    int height = 0;
    std::vector<std::uint8_t> samples;
};

class Reader {
  public:
    explicit Reader(const std::vector<std::uint8_t>& file) : file_(file) {}

    std::optional<JpegPicture> read();

  private:
    int byteAt(std::size_t place) const {
        return place < file_.size() ? file_[place] : 0;
    }
    int pairAt(std::size_t place) const {
        return byteAt(place) * 256 + byteAt(place + 1);
    }

    // The parts before the picture itself. Each returns false if it cannot be read.
    bool readQuantities(std::size_t at, std::size_t end);
    bool readCodes(std::size_t at, std::size_t end);
    bool readFrame(std::size_t at, std::size_t end);
    bool readScanStart(std::size_t at, std::size_t end);

    // The picture itself.
    int nextBit();
    int nextBits(int count);
    int nextCoded(const CodeTable& table);
    int nextNumber(int bits);
    bool readBlock(Channel& channel, Block& block);
    bool readBlocks();
    void skipRestart();
    JpegPicture toPicture() const;

    const std::vector<std::uint8_t>& file_;
    std::array<std::array<int, 64>, 4> quantities_ = {};
    std::array<CodeTable, 4> firstCodes_;
    std::array<CodeTable, 4> otherCodes_;
    std::vector<Channel> channels_;
    int width_ = 0;
    int height_ = 0;
    int mostAcross_ = 1;
    int mostDown_ = 1;
    int restartEvery_ = 0; // Parts between two restarts, or 0 for none.

    std::size_t at_ = 0; // In the picture's bits.
    int bits_ = 0;
    int bitsLeft_ = 0;
    bool damaged_ = false;
};

bool Reader::readQuantities(std::size_t at, std::size_t end) {
    while (at < end) {
        const int kind = byteAt(at++);
        const bool wide = (kind >> 4) != 0;
        const auto table = static_cast<std::size_t>(kind & 15);
        if (table >= quantities_.size() || at + (wide ? 128 : 64) > end) {
            return false;
        }

        for (const int place : kStoredOrder) {
            quantities_[table][static_cast<std::size_t>(place)] = wide ? pairAt(at) : byteAt(at);
            at += wide ? 2 : 1;
        }
    }
    return true;
}

bool Reader::readCodes(std::size_t at, std::size_t end) {
    while (at < end) {
        const int kind = byteAt(at++);
        const auto place = static_cast<std::size_t>(kind & 15);
        if (place >= firstCodes_.size() || at + 16 > end) {
            return false;
        }

        CodeTable table;
        std::size_t total = 0;
        for (std::size_t length = 1; length <= 16; ++length) {
            table.amount[length] = byteAt(at++);
            total += static_cast<std::size_t>(table.amount[length]);
        }
        if (total > 256 || at + total > end) {
            return false;
        }

        for (std::size_t i = 0; i < total; ++i) {
            table.values.push_back(file_[at++]);
        }
        ((kind >> 4) == 0 ? firstCodes_ : otherCodes_)[place] = std::move(table);
    }
    return true;
}

bool Reader::readFrame(std::size_t at, std::size_t end) {
    const int count = byteAt(at + 5);
    height_ = pairAt(at + 1);
    width_ = pairAt(at + 3);
    const bool readable = byteAt(at) == 8 && (count == 1 || count == 3) && width_ > 0 &&
                          height_ > 0 && width_ <= kMostPixels && height_ <= kMostPixels;
    if (!readable || !channels_.empty() || at + 6 + static_cast<std::size_t>(count) * 3 > end) {
        return false;
    }

    at += 6;
    for (int i = 0; i < count; ++i, at += 3) {
        Channel channel;
        channel.id = byteAt(at);
        channel.across = byteAt(at + 1) >> 4;
        channel.down = byteAt(at + 1) & 15;
        channel.quantities = static_cast<std::size_t>(byteAt(at + 2));
        if (channel.across < 1 || channel.across > 4 || channel.down < 1 || channel.down > 4 ||
            channel.quantities >= quantities_.size()) {
            return false;
        }

        // A grey picture has nothing to share its parts with.
        if (count == 1) {
            channel.across = 1;
            channel.down = 1;
        }
        mostAcross_ = std::max(mostAcross_, channel.across);
        mostDown_ = std::max(mostDown_, channel.down);
        channels_.push_back(channel);
    }
    return true;
}

bool Reader::readScanStart(std::size_t at, std::size_t end) {
    const auto count = static_cast<std::size_t>(byteAt(at++));
    if (channels_.empty() || count != channels_.size() || at + count * 2 > end) {
        return false;
    }

    for (Channel& channel : channels_) {
        channel.firstCodes = static_cast<std::size_t>(byteAt(at + 1) >> 4);
        channel.otherCodes = static_cast<std::size_t>(byteAt(at + 1) & 15);
        if (byteAt(at) != channel.id || channel.firstCodes >= firstCodes_.size() ||
            channel.otherCodes >= otherCodes_.size()) {
            return false;
        }
        at += 2;
    }
    return true;
}

int Reader::nextBit() {
    if (bitsLeft_ == 0) {
        // FF starts a marker, which ends the bits. FF 00 is a plain FF.
        if (at_ >= file_.size() || (file_[at_] == 0xFF && byteAt(at_ + 1) != 0)) {
            damaged_ = true;
            return 0;
        }
        bits_ = file_[at_];
        at_ += bits_ == 0xFF ? 2 : 1;
        bitsLeft_ = 8;
    }
    --bitsLeft_;
    return (bits_ >> bitsLeft_) & 1;
}

int Reader::nextBits(int count) {
    int value = 0;
    for (int i = 0; i < count; ++i) {
        value = value * 2 + nextBit();
    }
    return value;
}

// The value that the next code stands for. Codes of one length follow each other, and
// longer ones go on from there.
int Reader::nextCoded(const CodeTable& table) {
    int code = 0;
    int first = 0; // The first code of this length, and its place in the values.
    int place = 0;
    for (std::size_t length = 1; length <= 16 && !damaged_; ++length) {
        code = code * 2 + nextBit();
        const int amount = table.amount[length];
        if (code - first < amount) {
            return table.values[static_cast<std::size_t>(place + code - first)];
        }
        place += amount;
        first = (first + amount) * 2;
    }
    damaged_ = true;
    return 0;
}

// A number stored in so many bits: the lower half of what fits stands for negative ones.
int Reader::nextNumber(int bits) {
    const int value = nextBits(bits);
    return bits > 0 && value < (1 << (bits - 1)) ? value - (1 << bits) + 1 : value;
}

bool Reader::readBlock(Channel& channel, Block& block) {
    const std::array<int, 64>& quantities = quantities_[channel.quantities];
    block.fill(0);
    const int firstBits = nextCoded(firstCodes_[channel.firstCodes]);
    if (firstBits > 11) {
        return false;
    }
    channel.previous += nextNumber(firstBits);
    block[0] = std::clamp(channel.previous, -32768, 32767) * quantities[0];

    for (std::size_t i = 1; i < 64 && !damaged_; ++i) {
        // How many zeros come first, and the bits of the number after them.
        const int code = nextCoded(otherCodes_[channel.otherCodes]);
        const int zeros = code >> 4;
        const int bits = code & 15;
        if (bits == 0 && zeros != 15) {
            break; // Only zeros from here on.
        }

        i += static_cast<std::size_t>(zeros);
        if (i >= 64) {
            return false;
        }
        const auto place = static_cast<std::size_t>(kStoredOrder[i]);
        block[place] = nextNumber(bits) * quantities[place];
    }
    return !damaged_;
}

// Turns the waves a block is stored as into brightness from 0 to 255, first along its rows
// and then along its columns.
std::array<std::uint8_t, 64> fromWaves(const Block& block) {
    static const std::array<float, 64> kWaves = [] {
        std::array<float, 64> waves = {};
        for (std::size_t x = 0; x < kSide; ++x) {
            for (std::size_t wave = 0; wave < kSide; ++wave) {
                const float height = wave == 0 ? std::numbers::sqrt2_v<float> / 4 : 0.5f;
                const float angle = static_cast<float>((2 * x + 1) * wave) *
                                    std::numbers::pi_v<float> / (2 * kSide);
                waves[x * kSide + wave] = height * std::cos(angle);
            }
        }
        return waves;
    }();

    std::array<float, 64> rows = {};
    for (std::size_t y = 0; y < kSide; ++y) {
        for (std::size_t x = 0; x < kSide; ++x) {
            for (std::size_t wave = 0; wave < kSide; ++wave) {
                rows[y * kSide + x] +=
                    static_cast<float>(block[y * kSide + wave]) * kWaves[x * kSide + wave];
            }
        }
    }

    std::array<std::uint8_t, 64> samples = {};
    for (std::size_t y = 0; y < kSide; ++y) {
        for (std::size_t x = 0; x < kSide; ++x) {
            float sum = 128.5f;
            for (std::size_t wave = 0; wave < kSide; ++wave) {
                sum += rows[wave * kSide + x] * kWaves[y * kSide + wave];
            }
            samples[y * kSide + x] = static_cast<std::uint8_t>(std::clamp(sum, 0.0f, 255.0f));
        }
    }
    return samples;
}

// Some pictures have places from which reading can start again.
void Reader::skipRestart() {
    bitsLeft_ = 0;
    if (byteAt(at_) == 0xFF && byteAt(at_ + 1) >= 0xD0 && byteAt(at_ + 1) <= 0xD7) {
        at_ += 2;
    }
    for (Channel& channel : channels_) {
        channel.previous = 0;
    }
}

bool Reader::readBlocks() {
    // The picture is stored in parts, each with some blocks of every channel.
    const int partsAcross = (width_ + mostAcross_ * kSide - 1) / (mostAcross_ * kSide);
    const int partsDown = (height_ + mostDown_ * kSide - 1) / (mostDown_ * kSide);
    for (Channel& channel : channels_) {
        channel.width = partsAcross * channel.across * kSide;
        channel.height = partsDown * channel.down * kSide;
        channel.samples.resize(static_cast<std::size_t>(channel.width) *
                               static_cast<std::size_t>(channel.height));
    }

    Block block = {};
    for (int part = 0; part < partsAcross * partsDown; ++part) {
        if (restartEvery_ > 0 && part > 0 && part % restartEvery_ == 0) {
            skipRestart();
        }

        for (Channel& channel : channels_) {
            for (int i = 0; i < channel.across * channel.down; ++i) {
                if (!readBlock(channel, block)) {
                    return false;
                }

                const std::array<std::uint8_t, 64> samples = fromWaves(block);
                const int left = (part % partsAcross * channel.across + i % channel.across) * kSide;
                const int top = (part / partsAcross * channel.down + i / channel.across) * kSide;
                for (int y = 0; y < kSide; ++y) {
                    std::copy_n(samples.begin() + y * kSide, kSide,
                                channel.samples.begin() + (top + y) * channel.width + left);
                }
            }
        }
    }
    return true;
}

JpegPicture Reader::toPicture() const {
    JpegPicture picture;
    picture.width = width_;
    picture.height = height_;
    picture.pixels.reserve(static_cast<std::size_t>(width_) * static_cast<std::size_t>(height_) *
                           3);

    const auto valueAt = [this](const Channel& channel, int x, int y) {
        const int column = x * channel.across / mostAcross_;
        const int row = y * channel.down / mostDown_;
        return static_cast<float>(
            channel.samples[static_cast<std::size_t>(row * channel.width + column)]);
    };
    const auto add = [&picture](float value) {
        picture.pixels.push_back(static_cast<std::uint8_t>(std::clamp(value + 0.5f, 0.0f, 255.0f)));
    };

    for (int y = 0; y < height_; ++y) {
        for (int x = 0; x < width_; ++x) {
            const float brightness = valueAt(channels_[0], x, y);
            const bool grey = channels_.size() == 1;
            const float blue = grey ? 0 : valueAt(channels_[1], x, y) - 128;
            const float red = grey ? 0 : valueAt(channels_[2], x, y) - 128;
            add(brightness + 1.402f * red);
            add(brightness - 0.344136f * blue - 0.714136f * red);
            add(brightness + 1.772f * blue);
        }
    }
    return picture;
}

std::optional<JpegPicture> Reader::read() {
    if (pairAt(0) != 0xFFD8) {
        return std::nullopt;
    }

    // Marked parts follow each other: FF, the kind, the length and what is in it.
    std::size_t at = 2;
    while (at + 4 <= file_.size() && file_[at] == 0xFF) {
        const int kind = byteAt(at + 1);
        const int length = pairAt(at + 2);
        const std::size_t start = at + 4;
        const std::size_t end = at + 2 + static_cast<std::size_t>(length);
        if (length < 2 || end > file_.size()) {
            return std::nullopt;
        }

        bool readable = true;
        if (kind == 0xDB) {
            readable = readQuantities(start, end);
        } else if (kind == 0xC4) {
            readable = readCodes(start, end);
        } else if (kind == 0xC0 || kind == 0xC1) {
            readable = readFrame(start, end);
        } else if (kind == 0xC2) {
            readable = false; // A progressive JPEG.
        } else if (kind == 0xDD) {
            restartEvery_ = pairAt(start);
        } else if (kind == 0xDA) {
            at_ = end;
            return readScanStart(start, end) && readBlocks() ? std::optional(toPicture())
                                                             : std::nullopt;
        }

        if (!readable) {
            return std::nullopt;
        }
        at = end;
    }
    return std::nullopt;
}

} // namespace

std::optional<JpegPicture> readJpeg(const std::vector<std::uint8_t>& file) {
    return Reader(file).read();
}

} // namespace retricky::launcher

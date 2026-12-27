#include "retricky/textures/bc7.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <limits>
#include <utility>

namespace retricky::textures {

namespace {

constexpr std::size_t kPixels = kBlockSide * kBlockSide;
constexpr std::size_t kChannels = 4;
constexpr std::size_t kAlpha = 3;

using Colour = std::array<int, kChannels>;

// ---- What the format fixes ----

// How a block is laid out. Its first bits say which of the eight modes it uses.
struct Mode {
    std::size_t subsets;   // Groups of pixels, each with two end colours of its own.
    int partitionBits;     // Which pixels are in which group.
    int rotationBits;      // Whether alpha has changed places with another channel.
    int indexChoiceBits;   // Which of the two sets of indices is for the colours.
    int colourBits;        // For each channel of an end colour.
    int alphaBits;         // The same for alpha; 0 if the block is solid.
    bool sharedBitPerEnd;  // One more bit for all channels of an end colour...
    bool sharedBitPerPair; // ...or of both end colours of a group.
    int indexBits;         // Where each pixel is between its end colours.
    int secondIndexBits;   // The same for alpha, if it has indices of its own.
};
constexpr std::array<Mode, 8> kModes = {{{3, 4, 0, 0, 4, 0, true, false, 3, 0},
                                         {2, 6, 0, 0, 6, 0, false, true, 3, 0},
                                         {3, 6, 0, 0, 5, 0, false, false, 2, 0},
                                         {2, 6, 0, 0, 7, 0, true, false, 2, 0},
                                         {1, 0, 2, 1, 5, 6, false, false, 2, 3},
                                         {1, 0, 2, 0, 7, 8, false, false, 2, 2},
                                         {1, 0, 0, 0, 7, 7, true, false, 4, 0},
                                         {2, 6, 0, 0, 5, 5, true, false, 2, 0}}};

// The partitions into two groups: a bit for each pixel.
constexpr std::array<std::uint16_t, 64> kTwoGroups = {
    0xCCCC, 0x8888, 0xEEEE, 0xECC8, 0xC880, 0xFEEC, 0xFEC8, 0xEC80, 0xC800, 0xFFEC, 0xFE80,
    0xE800, 0xFFE8, 0xFF00, 0xFFF0, 0xF000, 0xF710, 0x008E, 0x7100, 0x08CE, 0x008C, 0x7310,
    0x3100, 0x8CCE, 0x088C, 0x3110, 0x6666, 0x366C, 0x17E8, 0x0FF0, 0x718E, 0x399C, 0xAAAA,
    0xF0F0, 0x5A5A, 0x33CC, 0x3C3C, 0x55AA, 0x9696, 0xA55A, 0x73CE, 0x13C8, 0x324C, 0x3BDC,
    0x6996, 0xC33C, 0x9966, 0x0660, 0x0272, 0x04E4, 0x4E40, 0x2720, 0xC936, 0x936C, 0x39C6,
    0x639C, 0x9336, 0x9CC6, 0x817E, 0xE718, 0xCCF0, 0x0FCC, 0x7744, 0xEE22};

// Into three groups: two bits for each pixel.
constexpr std::array<std::uint32_t, 64> kThreeGroups = {
    0xAA685050, 0x6A5A5040, 0x5A5A4200, 0x5450A0A8, 0xA5A50000, 0xA0A05050, 0x5555A0A0, 0x5A5A5050,
    0xAA550000, 0xAA555500, 0xAAAA5500, 0x90909090, 0x94949494, 0xA4A4A4A4, 0xA9A59450, 0x2A0A4250,
    0xA5945040, 0x0A425054, 0xA5A5A500, 0x55A0A0A0, 0xA8A85454, 0x6A6A4040, 0xA4A45000, 0x1A1A0500,
    0x0050A4A4, 0xAAA59090, 0x14696914, 0x69691400, 0xA08585A0, 0xAA821414, 0x50A4A450, 0x6A5A0200,
    0xA9A58000, 0x5090A0A8, 0xA8A09050, 0x24242424, 0x00AA5500, 0x24924924, 0x24499224, 0x50A50A50,
    0x500AA550, 0xAAAA4444, 0x66660000, 0xA5A0A5A0, 0x50A050A0, 0x69286928, 0x44AAAA44, 0x66666600,
    0xAA444444, 0x54A854A8, 0x95809580, 0x96969600, 0xA85454A8, 0x80959580, 0xAA141414, 0x96960000,
    0xAAAA1414, 0xA05050A0, 0xA0A5A5A0, 0x96000000, 0x40804080, 0xA9A8A9A8, 0xAAAAAA44, 0x2A4A5254};

// One pixel of each group is stored with a bit less, as that bit is always 0.
// In the first group it is pixel 0. For the others it is given here: the
// second of two groups, and the second and third of three.
constexpr std::array<std::uint8_t, 64> kSecondOfTwo = {
    15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 2,  8, 2, 2, 8,
    8,  15, 2,  8,  2,  2,  8,  8,  2,  2,  15, 15, 6,  8,  2,  8,  15, 15, 2, 8, 2, 2,
    2,  15, 15, 6,  6,  2,  6,  8,  15, 15, 2,  2,  15, 15, 15, 15, 15, 2,  2, 15};
constexpr std::array<std::uint8_t, 64> kSecondOfThree = {
    3,  3,  15, 15, 8, 3,  15, 15, 8,  8,  6, 6,  6, 5,  3, 3,  3,  3,  8,  15, 3,  3,
    6,  10, 5,  8,  8, 6,  8,  5,  15, 15, 8, 15, 3, 5,  6, 10, 8,  15, 15, 3,  15, 5,
    15, 15, 15, 15, 3, 15, 5,  5,  5,  8,  5, 10, 5, 10, 8, 13, 15, 12, 3,  3};
constexpr std::array<std::uint8_t, 64> kThirdOfThree = {
    15, 8, 8, 3,  15, 15, 3,  8,  15, 15, 15, 15, 15, 15, 15, 8,  15, 8,  15, 3,  15, 8,
    15, 8, 3, 15, 6,  10, 15, 15, 10, 8,  15, 3,  15, 10, 10, 8,  9,  10, 6,  15, 8,  15,
    3,  6, 6, 8,  15, 3,  15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 3,  15, 15, 8};

// How much of the second end colour an index stands for, out of 64.
constexpr int kWholeWeight = 64;
constexpr std::array<int, 4> kWeights2 = {0, 21, 43, 64};
constexpr std::array<int, 8> kWeights3 = {0, 9, 18, 27, 37, 46, 55, 64};
constexpr std::array<int, 16> kWeights4 = {0,  4,  9,  13, 17, 21, 26, 30,
                                           34, 38, 43, 47, 51, 55, 60, 64};

int weight(int indexBits, std::size_t index) {
    return indexBits == 2 ? kWeights2[index] : indexBits == 3 ? kWeights3[index] : kWeights4[index];
}

int between(int first, int second, int secondWeight) {
    return (first * (kWholeWeight - secondWeight) + second * secondWeight + kWholeWeight / 2) /
           kWholeWeight;
}

std::size_t groupOf(const Mode& mode, std::size_t partition, std::size_t pixel) {
    switch (mode.subsets) {
    case 2:
        return (kTwoGroups[partition] >> pixel) & 1;
    case 3:
        return (kThreeGroups[partition] >> (2 * pixel)) & 3;
    default:
        return 0;
    }
}

bool storedWithOneBitLess(const Mode& mode, std::size_t partition, std::size_t pixel) {
    return pixel == 0 || (mode.subsets == 2 && pixel == kSecondOfTwo[partition]) ||
           (mode.subsets == 3 &&
            (pixel == kSecondOfThree[partition] || pixel == kThirdOfThree[partition]));
}

std::uint32_t packed(const Colour& colour) {
    std::uint32_t pixel = 0;
    for (std::size_t channel = 0; channel < kChannels; ++channel) {
        pixel |= static_cast<std::uint32_t>(colour[channel]) << (8 * channel);
    }
    return pixel;
}

// Widens a channel of 4 to 8 bits to 8.
int widened(int value, int bits) {
    value <<= 8 - bits;
    return value | (value >> bits);
}

// ---- Reading a block ----

class BitReader {
  public:
    explicit BitReader(const Block& block) : block_(block) {}

    int read(int bits) {
        int value = 0;
        for (int i = 0; i < bits; ++i, ++position_) {
            value |= ((block_[position_ / 8] >> (position_ % 8)) & 1) << i;
        }
        return value;
    }

  private:
    const Block& block_;
    std::size_t position_ = 0;
};

// ---- Writing a block ----

class BitWriter {
  public:
    void write(int value, int bits) {
        for (int i = 0; i < bits; ++i, ++position_) {
            block_[position_ / 8] |=
                static_cast<std::uint8_t>(((value >> i) & 1) << (position_ % 8));
        }
    }

    const Block& block() const {
        return block_;
    }

  private:
    Block block_{};
    std::size_t position_ = 0;
};

using Vector = std::array<float, kChannels>;

float dot(const Vector& a, const Vector& b) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3];
}

struct Ends {
    Vector first{};
    Vector second{};
};

// Where the pixels lie, roughly: the line through their middle along which
// they differ most, from the first of them to the last.
Ends endsAlongPixels(const std::array<Vector, kPixels>& pixels) {
    Vector middle{};
    for (const Vector& pixel : pixels) {
        for (std::size_t i = 0; i < kChannels; ++i) {
            middle[i] += pixel[i] / kPixels;
        }
    }

    std::array<Vector, kChannels> spread{}; // How much each two channels differ together.
    for (const Vector& pixel : pixels) {
        for (std::size_t i = 0; i < kChannels; ++i) {
            for (std::size_t j = 0; j < kChannels; ++j) {
                spread[i][j] += (pixel[i] - middle[i]) * (pixel[j] - middle[j]);
            }
        }
    }

    // Multiplying by it again and again turns any direction towards that one.
    std::size_t widest = 0;
    for (std::size_t i = 1; i < kChannels; ++i) {
        widest = spread[i][i] > spread[widest][widest] ? i : widest;
    }

    Vector direction = spread[widest];
    for (int round = 0; round < 4; ++round) {
        Vector next{};
        for (std::size_t i = 0; i < kChannels; ++i) {
            next[i] = dot(spread[i], direction);
        }

        const float length = std::sqrt(dot(next, next));
        if (length < 1e-6f) {
            return {middle, middle}; // All of one colour.
        }

        for (std::size_t i = 0; i < kChannels; ++i) {
            direction[i] = next[i] / length;
        }
    }

    float lowest = std::numeric_limits<float>::max();
    float highest = std::numeric_limits<float>::lowest();
    for (const Vector& pixel : pixels) {
        const float place = dot(pixel, direction) - dot(middle, direction);
        lowest = std::min(lowest, place);
        highest = std::max(highest, place);
    }

    Ends ends;
    for (std::size_t i = 0; i < kChannels; ++i) {
        ends.first[i] = middle[i] + lowest * direction[i];
        ends.second[i] = middle[i] + highest * direction[i];
    }

    return ends;
}

// An end colour as mode 6 stores it: 7 bits for each channel, and one more
// that they share.
struct StoredEnd {
    Colour high{};
    int shared = 0;

    Colour colour() const {
        Colour result{};
        for (std::size_t i = 0; i < kChannels; ++i) {
            result[i] = high[i] * 2 + shared;
        }
        return result;
    }
};

StoredEnd nearestStored(const Vector& wanted) {
    StoredEnd best;
    float bestMiss = std::numeric_limits<float>::max();
    for (int shared = 0; shared < 2; ++shared) {
        StoredEnd stored;
        stored.shared = shared;

        float miss = 0;
        for (std::size_t i = 0; i < kChannels; ++i) {
            const float high = (wanted[i] - static_cast<float>(shared)) / 2;
            stored.high[i] = std::clamp(static_cast<int>(std::lround(high)), 0, 127);
            const float off = static_cast<float>(stored.high[i] * 2 + shared) - wanted[i];
            miss += off * off;
        }

        if (miss < bestMiss) {
            bestMiss = miss;
            best = stored;
        }
    }

    return best;
}

struct Attempt {
    StoredEnd first;
    StoredEnd second;
    std::array<std::size_t, kPixels> indices{};
    float miss = std::numeric_limits<float>::max();
};

// The best index for each pixel with these end colours.
Attempt withEnds(const std::array<Vector, kPixels>& pixels, const Ends& ends) {
    Attempt attempt;
    attempt.first = nearestStored(ends.first);
    attempt.second = nearestStored(ends.second);
    attempt.miss = 0;

    const Colour first = attempt.first.colour();
    const Colour second = attempt.second.colour();
    std::array<Vector, kWeights4.size()> steps{};
    Vector along{};
    for (std::size_t i = 0; i < kChannels; ++i) {
        along[i] = static_cast<float>(second[i] - first[i]);

        for (std::size_t step = 0; step < steps.size(); ++step) {
            steps[step][i] = static_cast<float>(between(first[i], second[i], kWeights4[step]));
        }
    }

    const float length = dot(along, along);
    constexpr int kLast = static_cast<int>(kWeights4.size()) - 1;
    for (std::size_t pixel = 0; pixel < kPixels; ++pixel) {
        Vector offset{};
        for (std::size_t i = 0; i < kChannels; ++i) {
            offset[i] = pixels[pixel][i] - steps[0][i];
        }

        // The steps are nearly even, so the best is this one or beside it.
        const float place = length > 0 ? dot(offset, along) / length : 0;
        const int guess = static_cast<int>(std::lround(std::clamp(place, 0.0f, 1.0f) * kLast));
        float least = std::numeric_limits<float>::max();
        for (int index = std::max(guess - 1, 0); index <= std::min(guess + 1, kLast); ++index) {
            const auto step = static_cast<std::size_t>(index);
            float miss = 0;
            for (std::size_t i = 0; i < kChannels; ++i) {
                const float off = steps[step][i] - pixels[pixel][i];
                miss += off * off;
            }

            if (miss < least) {
                least = miss;
                attempt.indices[pixel] = step;
            }
        }

        attempt.miss += least;
    }

    return attempt;
}

// The end colours that fit these indices best (least squares).
Ends endsForIndices(const std::array<Vector, kPixels>& pixels, const Attempt& attempt) {
    float firstFirst = 0;
    float firstSecond = 0;
    float secondSecond = 0;
    Vector firstPixels{};
    Vector secondPixels{};
    for (std::size_t pixel = 0; pixel < kPixels; ++pixel) {
        const float second = static_cast<float>(kWeights4[attempt.indices[pixel]]) /
                             static_cast<float>(kWholeWeight);
        const float first = 1 - second;
        firstFirst += first * first;
        firstSecond += first * second;
        secondSecond += second * second;

        for (std::size_t i = 0; i < kChannels; ++i) {
            firstPixels[i] += first * pixels[pixel][i];
            secondPixels[i] += second * pixels[pixel][i];
        }
    }

    const float scale = firstFirst * secondSecond - firstSecond * firstSecond;
    if (scale < 1e-4f) { // All pixels have the same index.
        Ends same;
        for (std::size_t i = 0; i < kChannels; ++i) {
            same.first[i] = same.second[i] = (firstPixels[i] + secondPixels[i]) / kPixels;
        }

        return same;
    }

    Ends ends;
    for (std::size_t i = 0; i < kChannels; ++i) {
        ends.first[i] = std::clamp(
            (firstPixels[i] * secondSecond - secondPixels[i] * firstSecond) / scale, 0.0f, 255.0f);
        ends.second[i] = std::clamp(
            (secondPixels[i] * firstFirst - firstPixels[i] * firstSecond) / scale, 0.0f, 255.0f);
    }

    return ends;
}

std::uint32_t blocksAcross(std::uint32_t pixels) {
    return (pixels + kBlockSide - 1) / kBlockSide;
}

} // namespace

BlockPixels decodeBlock(const Block& block) {
    BlockPixels result{};
    if (block[0] == 0) {
        return result; // Not a mode: such blocks are see-through black.
    }
    BitReader bits(block);
    const int modeNumber = std::countr_zero(block[0]);
    bits.read(modeNumber + 1);
    const Mode& mode = kModes[static_cast<std::size_t>(modeNumber)];
    const auto partition = static_cast<std::size_t>(bits.read(mode.partitionBits));
    const int rotation = bits.read(mode.rotationBits);
    const bool coloursUseSecondIndices = bits.read(mode.indexChoiceBits) != 0;

    // The end colours: all of their red, then green, blue and alpha.
    std::array<Colour, 6> ends{};
    const std::size_t endCount = 2 * mode.subsets;
    for (std::size_t channel = 0; channel < kChannels; ++channel) {
        for (std::size_t end = 0; end < endCount; ++end) {
            ends[end][channel] = bits.read(channel == kAlpha ? mode.alphaBits : mode.colourBits);
        }
    }

    const int sharedBits = mode.sharedBitPerEnd || mode.sharedBitPerPair ? 1 : 0;
    int shared = 0;
    for (std::size_t end = 0; end < endCount; ++end) {
        if (mode.sharedBitPerEnd || (mode.sharedBitPerPair && end % 2 == 0)) {
            shared = bits.read(1);
        }

        for (std::size_t channel = 0; channel < kChannels; ++channel) {
            const int stored = channel == kAlpha ? mode.alphaBits : mode.colourBits;
            ends[end][channel] = stored == 0 ? 255
                                             : widened(ends[end][channel] << sharedBits | shared,
                                                       stored + sharedBits);
        }
    }

    std::array<std::size_t, kPixels> firstIndices{};
    std::array<std::size_t, kPixels> secondIndices{};
    for (std::size_t pixel = 0; pixel < kPixels; ++pixel) {
        const int less = storedWithOneBitLess(mode, partition, pixel) ? 1 : 0;
        firstIndices[pixel] = static_cast<std::size_t>(bits.read(mode.indexBits - less));
    }
    if (mode.secondIndexBits != 0) {
        for (std::size_t pixel = 0; pixel < kPixels; ++pixel) {
            const int less = pixel == 0 ? 1 : 0;
            secondIndices[pixel] = static_cast<std::size_t>(bits.read(mode.secondIndexBits - less));
        }
    }

    for (std::size_t pixel = 0; pixel < kPixels; ++pixel) {
        const std::size_t group = groupOf(mode, partition, pixel);
        const int first = weight(mode.indexBits, firstIndices[pixel]);
        const int second =
            mode.secondIndexBits != 0 ? weight(mode.secondIndexBits, secondIndices[pixel]) : first;

        const int colourWeight = coloursUseSecondIndices ? second : first;
        const int alphaWeight = coloursUseSecondIndices ? first : second;
        Colour colour{};
        for (std::size_t channel = 0; channel < kChannels; ++channel) {
            colour[channel] = between(ends[2 * group][channel], ends[2 * group + 1][channel],
                                      channel == kAlpha ? alphaWeight : colourWeight);
        }

        if (rotation != 0) {
            std::swap(colour[static_cast<std::size_t>(rotation - 1)], colour[kAlpha]);
        }

        result[pixel] = packed(colour);
    }

    return result;
}

Block encodeBlock(const BlockPixels& pixels) {
    std::array<Vector, kPixels> wanted{};
    for (std::size_t pixel = 0; pixel < kPixels; ++pixel) {
        for (std::size_t channel = 0; channel < kChannels; ++channel) {
            wanted[pixel][channel] = static_cast<float>((pixels[pixel] >> (8 * channel)) & 0xFF);
        }
    }

    Attempt best = withEnds(wanted, endsAlongPixels(wanted));
    for (int round = 0; round < 2; ++round) {
        const Attempt better = withEnds(wanted, endsForIndices(wanted, best));
        if (better.miss >= best.miss) {
            break;
        }

        best = better;
    }

    // The first index is stored without its highest bit, which must be 0: turn
    // the line round if it is not.
    constexpr std::size_t kLast = kWeights4.size() - 1;
    if (best.indices[0] > kLast / 2) {
        std::swap(best.first, best.second);

        for (std::size_t& index : best.indices) {
            index = kLast - index;
        }
    }

    constexpr int kMode = 6;
    const Mode& mode = kModes[kMode];
    BitWriter bits;
    bits.write(1 << kMode, kMode + 1);
    for (std::size_t channel = 0; channel < kChannels; ++channel) {
        bits.write(best.first.high[channel], mode.colourBits);
        bits.write(best.second.high[channel], mode.colourBits);
    }
    bits.write(best.first.shared, 1);
    bits.write(best.second.shared, 1);
    for (std::size_t pixel = 0; pixel < kPixels; ++pixel) {
        bits.write(static_cast<int>(best.indices[pixel]), mode.indexBits - (pixel == 0 ? 1 : 0));
    }
    return bits.block();
}

std::size_t compressedSize(std::uint32_t width, std::uint32_t height) {
    return std::size_t{blocksAcross(width)} * blocksAcross(height) * kBlockBytes;
}

std::vector<std::uint32_t> decode(std::span<const std::uint8_t> blocks, std::uint32_t width,
                                  std::uint32_t height) {
    std::vector<std::uint32_t> pixels(std::size_t{width} * height);
    std::size_t start = 0;
    for (std::uint32_t top = 0; top < height; top += kBlockSide) {
        for (std::uint32_t left = 0; left < width; left += kBlockSide, start += kBlockBytes) {
            Block block;
            std::copy_n(blocks.begin() + static_cast<std::ptrdiff_t>(start), kBlockBytes,
                        block.begin());

            const BlockPixels decoded = decodeBlock(block);
            for (std::uint32_t y = 0; y < std::min(kBlockSide, height - top); ++y) {
                for (std::uint32_t x = 0; x < std::min(kBlockSide, width - left); ++x) {
                    pixels[std::size_t{top + y} * width + left + x] = decoded[y * kBlockSide + x];
                }
            }
        }
    }

    return pixels;
}

std::vector<std::uint8_t> encode(std::span<const std::uint32_t> pixels, std::uint32_t width,
                                 std::uint32_t height) {
    std::vector<std::uint8_t> blocks;
    blocks.reserve(compressedSize(width, height));
    for (std::uint32_t top = 0; top < height; top += kBlockSide) {
        for (std::uint32_t left = 0; left < width; left += kBlockSide) {
            BlockPixels wanted{};
            for (std::uint32_t y = 0; y < kBlockSide; ++y) {
                for (std::uint32_t x = 0; x < kBlockSide; ++x) {
                    // Past the picture's edge its last pixel carries on.
                    const std::size_t row = std::min(top + y, height - 1);
                    wanted[y * kBlockSide + x] =
                        pixels[row * width + std::min(left + x, width - 1)];
                }
            }

            const Block block = encodeBlock(wanted);
            blocks.insert(blocks.end(), block.begin(), block.end());
        }
    }

    return blocks;
}

} // namespace retricky::textures

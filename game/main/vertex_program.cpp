// The game's vertex shaders, run on the PC's processor. See vertex_program.h.
//
// Each instruction is four 32-bit words; the first is unused. The fields
// below were worked out by reading the game's own programs, every one of
// which ends the way all Xbox vertex shaders do: the position is divided by
// w and moved into the viewport using constants -38 and -37.

#include "vertex_program.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace vertex_program {

namespace {

// Chip command words: a header gives the method (which register to write)
// and how many data words follow. The program instructions are written to
// methods 0x0B00 to 0x0B7C, 32 words (8 instructions) at a time.
constexpr std::uint32_t kMethodMask = 0x1FFC;
constexpr std::uint32_t kProgramMethodFirst = 0x0B00;
constexpr std::uint32_t kProgramMethodEnd = 0x0B80;
constexpr int kWordsPerInstruction = 4;

// The operations.
enum MacOperation : int {
    kMacNone = 0,
    kMacMove = 1,
    kMacMultiply = 2,
    kMacAdd = 3,
    kMacMultiplyAdd = 4,
    kMacDot3 = 5,
    kMacDotHomogeneous = 6,
    kMacDot4 = 7,
    kMacDistance = 8,
    kMacMinimum = 9,
    kMacMaximum = 10,
    kMacSetLessThan = 11,
    kMacSetGreaterOrEqual = 12,
    kMacLoadAddress = 13,
};

enum IluOperation : int {
    kIluNone = 0,
    kIluMove = 1,
    kIluReciprocal = 2,
    kIluReciprocalClamped = 3,
    kIluReciprocalSquareRoot = 4,
    kIluExponent = 5,
    kIluLogarithm = 6,
    kIluLighting = 7,
};

// Where a source reads from.
enum SourceKind : int {
    kFromTemporary = 1,
    kFromInput = 2,
    kFromConstant = 3,
};

// Temporary register 12 is the output position.
constexpr int kPositionTemporary = 12;

// When an instruction does both operations, the ILU result goes to r1.
constexpr int kIluTemporaryWithMac = 1;

int field(std::uint32_t word, int firstBit, int bitCount) {
    return static_cast<int>((word >> firstBit) & ((1u << bitCount) - 1u));
}

bool flag(std::uint32_t word, int bit) {
    return ((word >> bit) & 1u) != 0;
}

Instruction decode(std::uint32_t word1, std::uint32_t word2, std::uint32_t word3) {
    Instruction instruction;
    instruction.iluOperation = field(word1, 25, 3);
    instruction.macOperation = field(word1, 21, 4);
    instruction.constant = field(word1, 13, 8);
    instruction.input = field(word1, 9, 4);

    Instruction::Source& a = instruction.a;
    a.negate = flag(word1, 8);
    a.swizzle = {field(word1, 6, 2), field(word1, 4, 2), field(word1, 2, 2), field(word1, 0, 2)};
    a.temporaryRegister = field(word2, 28, 4);
    a.kind = field(word2, 26, 2);

    Instruction::Source& b = instruction.b;
    b.negate = flag(word2, 25);
    b.swizzle = {field(word2, 23, 2), field(word2, 21, 2), field(word2, 19, 2),
                 field(word2, 17, 2)};
    b.temporaryRegister = field(word2, 13, 4);
    b.kind = field(word2, 11, 2);

    Instruction::Source& c = instruction.c;
    c.negate = flag(word2, 10);
    c.swizzle = {field(word2, 8, 2), field(word2, 6, 2), field(word2, 4, 2), field(word2, 2, 2)};
    c.temporaryRegister = (field(word2, 0, 2) << 2) | field(word3, 30, 2);
    c.kind = field(word3, 28, 2);

    instruction.temporaryMask = field(word3, 24, 4);
    instruction.temporary = field(word3, 20, 4);
    instruction.iluTemporaryMask = field(word3, 16, 4);
    instruction.outputMask = field(word3, 12, 4);
    instruction.outputIsRegister = flag(word3, 11);
    instruction.outputAddress = field(word3, 3, 8);
    instruction.outputFromIlu = flag(word3, 2);
    instruction.relativeConstant = flag(word3, 1);
    instruction.last = flag(word3, 0);
    return instruction;
}

// Everything one run of a program can read and write.
struct Machine {
    const Inputs& inputs;
    Constants& constants;
    Outputs& outputs;
    std::array<Vector, kTemporaryCount> temporaries = {};
    int address = 0; // a0.x, set by the load-address operation.

    Vector& temporary(int number) {
        if (number == kPositionTemporary) {
            return outputs[kPosition];
        }
        return temporaries[static_cast<std::size_t>(std::clamp(number, 0, kTemporaryCount - 1))];
    }

    int constantIndex(const Instruction& instruction) const {
        const int index = instruction.constant + (instruction.relativeConstant ? address : 0);
        return std::clamp(index, 0, kConstantCount - 1);
    }

    Vector read(const Instruction& instruction, const Instruction::Source& source) {
        Vector value;
        switch (source.kind) {
        case kFromTemporary:
            value = temporary(source.temporaryRegister);
            break;
        case kFromInput:
            value = inputs[static_cast<std::size_t>(instruction.input)];
            break;
        case kFromConstant:
            value = constants[static_cast<std::size_t>(constantIndex(instruction))];
            break;
        default:
            break;
        }
        Vector result;
        for (int component = 0; component < 4; ++component) {
            const float read = value[source.swizzle[static_cast<std::size_t>(component)]];
            result[component] = source.negate ? -read : read;
        }
        return result;
    }
};

float dot3(const Vector& a, const Vector& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

Vector all(float value) {
    return {value, value, value, value};
}

Vector runMac(int operation, const Vector& a, const Vector& b, const Vector& c, int& address) {
    Vector result;
    switch (operation) {
    case kMacMove:
        return a;
    case kMacMultiply:
        return {a.x * b.x, a.y * b.y, a.z * b.z, a.w * b.w};
    case kMacAdd:
        return {a.x + c.x, a.y + c.y, a.z + c.z, a.w + c.w};
    case kMacMultiplyAdd:
        return {a.x * b.x + c.x, a.y * b.y + c.y, a.z * b.z + c.z, a.w * b.w + c.w};
    case kMacDot3:
        return all(dot3(a, b));
    case kMacDotHomogeneous:
        return all(dot3(a, b) + b.w);
    case kMacDot4:
        return all(dot3(a, b) + a.w * b.w);
    case kMacDistance:
        return {1.0f, a.y * b.y, a.z, b.w};
    case kMacMinimum:
        for (int i = 0; i < 4; ++i) {
            result[i] = std::min(a[i], b[i]);
        }
        return result;
    case kMacMaximum:
        for (int i = 0; i < 4; ++i) {
            result[i] = std::max(a[i], b[i]);
        }
        return result;
    case kMacSetLessThan:
        for (int i = 0; i < 4; ++i) {
            result[i] = a[i] < b[i] ? 1.0f : 0.0f;
        }
        return result;
    case kMacSetGreaterOrEqual:
        for (int i = 0; i < 4; ++i) {
            result[i] = a[i] >= b[i] ? 1.0f : 0.0f;
        }
        return result;
    case kMacLoadAddress:
        address = static_cast<int>(std::floor(a.x));
        return result;
    default:
        return result;
    }
}

Vector runIlu(int operation, const Vector& c) {
    const float x = c.x; // Scalar operations read the first swizzled component.
    switch (operation) {
    case kIluMove:
        return c;
    case kIluReciprocal:
        return all(1.0f / x);
    case kIluReciprocalClamped: {
        // Keeps the result finite, so a position with w = 0 stays drawable.
        constexpr float kSmallest = 5.42101e-20f;
        constexpr float kLargest = 1.884467e19f;
        float reciprocal = 1.0f / x;
        const float size = std::clamp(std::fabs(reciprocal), kSmallest, kLargest);
        reciprocal = std::signbit(reciprocal) ? -size : size;
        return all(reciprocal);
    }
    case kIluReciprocalSquareRoot:
        return all(1.0f / std::sqrt(std::fabs(x)));
    case kIluExponent: {
        const float whole = std::floor(x);
        return {std::exp2(whole), x - whole, std::exp2(x), 1.0f};
    }
    case kIluLogarithm: {
        const float size = std::fabs(x);
        if (size == 0.0f) {
            const float minusInfinity = -std::numeric_limits<float>::infinity();
            return {minusInfinity, 1.0f, minusInfinity, 1.0f};
        }
        const float exponent = std::floor(std::log2(size));
        return {exponent, size / std::exp2(exponent), std::log2(size), 1.0f};
    }
    case kIluLighting: {
        // c.x = normal . light, c.y = normal . half vector, c.w = power.
        constexpr float kPowerLimit = 127.9961f;
        const float power = std::clamp(c.w, -kPowerLimit, kPowerLimit);
        const float specular = c.x > 0.0f ? std::pow(std::max(c.y, 0.0f), power) : 0.0f;
        return {1.0f, std::max(c.x, 0.0f), specular, 1.0f};
    }
    default:
        return {};
    }
}

void writeMasked(Vector& target, const Vector& value, int mask) {
    if (mask & 8) {
        target.x = value.x;
    }
    if (mask & 4) {
        target.y = value.y;
    }
    if (mask & 2) {
        target.z = value.z;
    }
    if (mask & 1) {
        target.w = value.w;
    }
}

} // namespace

Program Program::fromCommands(std::span<const std::uint32_t> words) {
    Program program;
    std::size_t position = 0;
    std::vector<std::uint32_t> programWords;
    while (position < words.size()) {
        const std::uint32_t header = words[position++];
        const std::uint32_t count = (header >> 18) & 0x7FF;
        const std::uint32_t method = header & kMethodMask;
        if (count == 0 || position + count > words.size()) {
            break;
        }
        if (method >= kProgramMethodFirst && method < kProgramMethodEnd) {
            programWords.insert(programWords.end(), words.begin() + static_cast<long>(position),
                                words.begin() + static_cast<long>(position + count));
        }
        position += count;
    }

    for (std::size_t first = 0; first + kWordsPerInstruction <= programWords.size();
         first += kWordsPerInstruction) {
        const Instruction instruction =
            decode(programWords[first + 1], programWords[first + 2], programWords[first + 3]);
        program.instructions_.push_back(instruction);
        if (instruction.last) {
            break;
        }
    }
    return program;
}

void Program::run(const Inputs& inputs, Constants& constants, Outputs& outputs) const {
    Machine machine{inputs, constants, outputs};
    for (const Instruction& instruction : instructions_) {
        // Both operations read their sources before anything is written.
        const Vector a = machine.read(instruction, instruction.a);
        const Vector b = machine.read(instruction, instruction.b);
        const Vector c = machine.read(instruction, instruction.c);

        const Vector macResult = runMac(instruction.macOperation, a, b, c, machine.address);
        const Vector iluResult = runIlu(instruction.iluOperation, c);

        if (instruction.macOperation != kMacNone && instruction.macOperation != kMacLoadAddress) {
            writeMasked(machine.temporary(instruction.temporary), macResult,
                        instruction.temporaryMask);
        }
        if (instruction.iluOperation != kIluNone) {
            const int temporary =
                instruction.macOperation != kMacNone ? kIluTemporaryWithMac : instruction.temporary;
            writeMasked(machine.temporary(temporary), iluResult, instruction.iluTemporaryMask);
        }

        if (instruction.outputMask != 0) {
            const Vector& result = instruction.outputFromIlu ? iluResult : macResult;
            if (instruction.outputIsRegister) {
                if (instruction.outputAddress < kOutputCount) {
                    writeMasked(outputs[static_cast<std::size_t>(instruction.outputAddress)],
                                result, instruction.outputMask);
                }
            } else if (instruction.outputAddress < kConstantCount) {
                writeMasked(constants[static_cast<std::size_t>(instruction.outputAddress)], result,
                            instruction.outputMask);
            }
        }
        if (instruction.last) {
            break;
        }
    }
}

} // namespace vertex_program

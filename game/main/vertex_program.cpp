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

// ---- Running a group of vertices together ----

using Lanes = std::array<float, kGroupSize>; // One value per vertex of a group.

// Which sources an instruction reads. The MAC operation reads a, b and c as
// its operations need; the ILU operation reads only c.
bool readsA(const Instruction& instruction) {
    return instruction.macOperation != kMacNone;
}

bool readsB(const Instruction& instruction) {
    switch (instruction.macOperation) {
    case kMacNone:
    case kMacMove:
    case kMacAdd:
    case kMacLoadAddress:
        return false;
    default:
        return true;
    }
}

bool readsC(const Instruction& instruction) {
    return instruction.macOperation == kMacAdd || instruction.macOperation == kMacMultiplyAdd ||
           instruction.iluOperation != kIluNone;
}

// Everything one run of a program for a group can read and write. It is
// large, so each thread keeps one rather than making it anew for each group.
struct GroupMachine {
    const GroupInputs* inputs = nullptr;
    const Constants* constants = nullptr;
    GroupOutputs* outputs = nullptr;
    std::size_t count = 0;
    std::array<GroupVector, kTemporaryCount> temporaries;
    std::array<int, kGroupSize> address; // a0.x of each vertex.

    // An instruction's sources and results.
    GroupVector a, b, c, macResult, iluResult;

    GroupVector& temporary(int number) {
        if (number == kPositionTemporary) {
            return (*outputs)[kPosition];
        }
        return temporaries[static_cast<std::size_t>(std::clamp(number, 0, kTemporaryCount - 1))];
    }

    // Reads a source for every vertex of the group into result, swizzled and
    // negated as the source says.
    void read(const Instruction& instruction, const Instruction::Source& source,
              GroupVector& result) {
        for (std::size_t component = 0; component < 4; ++component) {
            const std::size_t from = static_cast<std::size_t>(source.swizzle[component]);
            Lanes& out = result.components[component];
            switch (source.kind) {
            case kFromTemporary:
                std::copy_n(temporary(source.temporaryRegister).components[from].begin(), count,
                            out.begin());
                break;
            case kFromInput:
                std::copy_n(
                    (*inputs)[static_cast<std::size_t>(instruction.input)].components[from].begin(),
                    count, out.begin());
                break;
            case kFromConstant:
                if (instruction.relativeConstant) {
                    // Each vertex may have its own address register.
                    for (std::size_t lane = 0; lane < count; ++lane) {
                        const int index =
                            std::clamp(instruction.constant + address[lane], 0, kConstantCount - 1);
                        out[lane] =
                            (*constants)[static_cast<std::size_t>(index)][static_cast<int>(from)];
                    }
                } else {
                    const int index = std::clamp(instruction.constant, 0, kConstantCount - 1);
                    const float value =
                        (*constants)[static_cast<std::size_t>(index)][static_cast<int>(from)];
                    std::fill_n(out.begin(), count, value);
                }
                break;
            default:
                std::fill_n(out.begin(), count, 0.0f);
                break;
            }
            if (source.negate) {
                for (std::size_t lane = 0; lane < count; ++lane) {
                    out[lane] = -out[lane];
                }
            }
        }
    }
};

// The MAC operation for every vertex of a group.
void runMacGroup(int operation, const GroupVector& a, const GroupVector& b, const GroupVector& c,
                 std::size_t count, std::array<int, kGroupSize>& address, GroupVector& result) {
    // The same sum on each component, for every vertex.
    auto eachComponent = [&](auto sum) {
        for (std::size_t i = 0; i < 4; ++i) {
            const Lanes& ai = a.components[i];
            const Lanes& bi = b.components[i];
            const Lanes& ci = c.components[i];
            Lanes& out = result.components[i];
            for (std::size_t lane = 0; lane < count; ++lane) {
                out[lane] = sum(ai[lane], bi[lane], ci[lane]);
            }
        }
    };
    // One number per vertex, written to all four components.
    auto everyComponent = [&](auto sum) {
        for (std::size_t lane = 0; lane < count; ++lane) {
            const float value = sum(lane);
            for (std::size_t i = 0; i < 4; ++i) {
                result.components[i][lane] = value;
            }
        }
    };
    const Lanes& ax = a.components[0];
    const Lanes& ay = a.components[1];
    const Lanes& az = a.components[2];
    const Lanes& aw = a.components[3];
    const Lanes& bx = b.components[0];
    const Lanes& by = b.components[1];
    const Lanes& bz = b.components[2];
    const Lanes& bw = b.components[3];

    switch (operation) {
    case kMacMove:
        result = a;
        break;
    case kMacMultiply:
        eachComponent([](float x, float y, float) { return x * y; });
        break;
    case kMacAdd:
        eachComponent([](float x, float, float z) { return x + z; });
        break;
    case kMacMultiplyAdd:
        eachComponent([](float x, float y, float z) { return x * y + z; });
        break;
    case kMacDot3:
        everyComponent(
            [&](std::size_t i) { return ax[i] * bx[i] + ay[i] * by[i] + az[i] * bz[i]; });
        break;
    case kMacDotHomogeneous:
        everyComponent(
            [&](std::size_t i) { return ax[i] * bx[i] + ay[i] * by[i] + az[i] * bz[i] + bw[i]; });
        break;
    case kMacDot4:
        everyComponent([&](std::size_t i) {
            return ax[i] * bx[i] + ay[i] * by[i] + az[i] * bz[i] + aw[i] * bw[i];
        });
        break;
    case kMacDistance:
        for (std::size_t i = 0; i < count; ++i) {
            result.components[0][i] = 1.0f;
            result.components[1][i] = ay[i] * by[i];
            result.components[2][i] = az[i];
            result.components[3][i] = bw[i];
        }
        break;
    case kMacMinimum:
        eachComponent([](float x, float y, float) { return std::min(x, y); });
        break;
    case kMacMaximum:
        eachComponent([](float x, float y, float) { return std::max(x, y); });
        break;
    case kMacSetLessThan:
        eachComponent([](float x, float y, float) { return x < y ? 1.0f : 0.0f; });
        break;
    case kMacSetGreaterOrEqual:
        eachComponent([](float x, float y, float) { return x >= y ? 1.0f : 0.0f; });
        break;
    case kMacLoadAddress:
        for (std::size_t i = 0; i < count; ++i) {
            address[i] = static_cast<int>(std::floor(ax[i]));
        }
        result = {};
        break;
    default:
        result = {};
        break;
    }
}

// The ILU operation for every vertex of a group. These are rare (about one
// per program), so each vertex simply goes through the one-vertex version.
void runIluGroup(int operation, const GroupVector& c, std::size_t count, GroupVector& result) {
    for (std::size_t lane = 0; lane < count; ++lane) {
        const Vector value = runIlu(operation, {c.components[0][lane], c.components[1][lane],
                                                c.components[2][lane], c.components[3][lane]});
        for (int i = 0; i < 4; ++i) {
            result.components[static_cast<std::size_t>(i)][lane] = value[i];
        }
    }
}

void writeMaskedGroup(GroupVector& target, const GroupVector& value, int mask, std::size_t count) {
    // Mask bits: x = 8, y = 4, z = 2, w = 1.
    for (std::size_t i = 0; i < 4; ++i) {
        if (mask & (8 >> i)) {
            std::copy_n(value.components[i].begin(), count, target.components[i].begin());
        }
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
        program.instructionWords_.insert(
            program.instructionWords_.end(), programWords.begin() + static_cast<long>(first),
            programWords.begin() + static_cast<long>(first + kWordsPerInstruction));
        if (instruction.outputMask != 0 && !instruction.outputIsRegister) {
            program.writesConstants_ = true;
        }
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

void Program::runGroup(std::size_t count, const GroupInputs& inputs, const Constants& constants,
                       GroupOutputs& outputs) const {
    static thread_local GroupMachine machine;
    machine.inputs = &inputs;
    machine.constants = &constants;
    machine.outputs = &outputs;
    machine.count = count;
    machine.temporaries = {};
    machine.address = {};

    for (const Instruction& instruction : instructions_) {
        // Both operations read their sources before anything is written.
        if (readsA(instruction)) {
            machine.read(instruction, instruction.a, machine.a);
        }
        if (readsB(instruction)) {
            machine.read(instruction, instruction.b, machine.b);
        }
        if (readsC(instruction)) {
            machine.read(instruction, instruction.c, machine.c);
        }

        // An operation that is not used gives zeros, should the output take
        // its result.
        if (instruction.macOperation == kMacNone) {
            machine.macResult = {};
        } else {
            runMacGroup(instruction.macOperation, machine.a, machine.b, machine.c, count,
                        machine.address, machine.macResult);
            if (instruction.macOperation != kMacLoadAddress) {
                writeMaskedGroup(machine.temporary(instruction.temporary), machine.macResult,
                                 instruction.temporaryMask, count);
            }
        }
        if (instruction.iluOperation == kIluNone) {
            machine.iluResult = {};
        } else {
            runIluGroup(instruction.iluOperation, machine.c, count, machine.iluResult);
            const int temporary =
                instruction.macOperation != kMacNone ? kIluTemporaryWithMac : instruction.temporary;
            writeMaskedGroup(machine.temporary(temporary), machine.iluResult,
                             instruction.iluTemporaryMask, count);
        }

        if (instruction.outputMask != 0 && instruction.outputIsRegister &&
            instruction.outputAddress < kOutputCount) {
            const GroupVector& result =
                instruction.outputFromIlu ? machine.iluResult : machine.macResult;
            writeMaskedGroup(outputs[static_cast<std::size_t>(instruction.outputAddress)], result,
                             instruction.outputMask, count);
        }
        if (instruction.last) {
            break;
        }
    }
}

} // namespace vertex_program

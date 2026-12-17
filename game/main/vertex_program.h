// The game's vertex shaders, run on the PC's processor.
//
// A vertex shader on the Xbox is a short program for the graphics chip that
// turns each vertex the game supplies into a position on screen, colours and
// texture coordinates. ReTricky reads these programs out of the game's shader
// objects and runs them itself, one vertex at a time, so the result matches
// the Xbox exactly. See docs/graphics/3d-drawing.md.

#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <vector>

namespace vertex_program {

struct Vector {
    float x = 0;
    float y = 0;
    float z = 0;
    float w = 0;

    float& operator[](int component) {
        return component == 0 ? x : component == 1 ? y : component == 2 ? z : w;
    }
    float operator[](int component) const {
        return component == 0 ? x : component == 1 ? y : component == 2 ? z : w;
    }
};

// The chip's registers, as the programs see them.
constexpr int kInputCount = 16;     // v0 to v15: the vertex's attributes.
constexpr int kTemporaryCount = 12; // r0 to r11 (r12 is the output position).
constexpr int kConstantCount = 192; // c[-96] to c[95]; stored from index 0.
constexpr int kConstantBias = 96;   // Direct3D's register number + 96 = index.
constexpr int kOutputCount = 13;

// Output registers, by the chip's numbering.
enum Output : int {
    kPosition = 0,
    kDiffuse = 3,
    kSpecular = 4,
    kFog = 5,
    kPointSize = 6,
    kBackDiffuse = 7,
    kBackSpecular = 8,
    kTexture0 = 9,
    kTexture1 = 10,
    kTexture2 = 11,
    kTexture3 = 12,
};

// The operations an instruction can do.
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

using Inputs = std::array<Vector, kInputCount>;
using Outputs = std::array<Vector, kOutputCount>;
using Constants = std::array<Vector, kConstantCount>;

// One instruction, split into its fields. Each instruction can do one
// "MAC" operation (move, multiply, add, dot products...) and one "ILU"
// operation (reciprocal, square root, exponent...) at the same time.
struct Instruction {
    struct Source {
        int kind = 0;              // 1 = temporary register, 2 = input, 3 = constant.
        int temporaryRegister = 0; // Used by kind 1. Inputs and constants use
                                   // the instruction's shared numbers below.
        bool negate = false;
        std::array<int, 4> swizzle = {0, 1, 2, 3}; // Component read for x, y, z, w.
    };

    int macOperation = 0;
    int iluOperation = 0;
    int input = 0;                 // Input register read by any source of kind 2.
    int constant = 0;              // Constant index read by any source of kind 3.
    bool relativeConstant = false; // Add the address register to the constant.
    Source a, b, c;

    int temporary = 0;        // Temporary register written.
    int temporaryMask = 0;    // Its components written (x = 8, y = 4, z = 2, w = 1).
    int iluTemporaryMask = 0; // Components written by the ILU operation.
    int outputMask = 0;       // Components written to the output or constant below.
    int outputAddress = 0;
    bool outputIsRegister = false; // True: an output register. False: a constant.
    bool outputFromIlu = false;    // Which operation's result goes to the output.
    bool last = false;
};

// Splits an instruction's last three words (the first is unused) into fields.
Instruction decode(std::uint32_t word1, std::uint32_t word2, std::uint32_t word3);

// Which sources an instruction reads. The MAC operation reads a, b and c as
// its operation needs; the ILU operation reads only c.
bool readsA(const Instruction& instruction);
bool readsB(const Instruction& instruction);
bool readsC(const Instruction& instruction);

// Running a program for a group of vertices together, one instruction at a
// time for all of them, is many times faster than running the whole program
// for one vertex after another: each instruction is looked at once per group,
// and the processor can do the same sum for several vertices in one step.
constexpr std::size_t kGroupSize = 64;

// One register for a group of vertices: each component (x, y, z, w) holds
// one value per vertex.
struct GroupVector {
    std::array<std::array<float, kGroupSize>, 4> components;
};
using GroupInputs = std::array<GroupVector, kInputCount>;
using GroupOutputs = std::array<GroupVector, kOutputCount>;

class Program {
  public:
    // Reads a program from the chip commands Direct3D keeps in a vertex shader
    // object. Returns an empty program if the commands hold none.
    static Program fromCommands(std::span<const std::uint32_t> words);

    bool empty() const {
        return instructions_.empty();
    }
    std::size_t size() const {
        return instructions_.size();
    }

    // Runs the program for one vertex. Programs can write constants, so the
    // constants are not const.
    void run(const Inputs& inputs, Constants& constants, Outputs& outputs) const;

    // True if the program writes constants. Such a program must be run one
    // vertex at a time with run(), as each vertex can change what the next
    // one reads.
    bool writesConstants() const {
        return writesConstants_;
    }

    // The program's instructions as the chip takes them, four words each, for
    // running it on the GPU (game/shaders/program.vert.hlsl).
    const std::vector<std::uint32_t>& instructionWords() const {
        return instructionWords_;
    }

    // Runs the program for the first count vertices of a group (count is at
    // most kGroupSize). Only for programs that do not write constants.
    void runGroup(std::size_t count, const GroupInputs& inputs, const Constants& constants,
                  GroupOutputs& outputs) const;

  private:
    std::vector<Instruction> instructions_;
    std::vector<std::uint32_t> instructionWords_;
    bool writesConstants_ = false;
};

} // namespace vertex_program

// GPU shaders written for one game vertex program each. See program_shader.h.
//
// The shader has three parts:
//   - the start (kStart below): the data and uniforms, which are exactly
//     those of game/shaders/program.vert.hlsl, and the helper functions both
//     shaders share (reading attributes and constants, the longer ILU
//     operations);
//   - runProgram, written here from the program's instructions;
//   - the end (kEnd): main, which turns the output registers into what the
//     rest of the drawing needs, as program.vert.hlsl does.
// The helpers and main must stay in step with program.vert.hlsl, and the
// operations with vertex_program.cpp.

#include "program_shader.h"

#include "vertex_program.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <string>
#include <vector>

namespace vertex_program {

namespace {

constexpr const char* kStart = R"(
// Written by ReTricky for one of the game's vertex programs.

#ifndef RETRICKY_DRAW_SPACE
#define RETRICKY_DRAW_SPACE space1
#endif

ByteAddressBuffer frameData : register(t0, space0);

cbuffer Draw : register(b0, RETRICKY_DRAW_SPACE)
{
    uint programStart;
    uint instructionCount;
    uint constantsStart;
    uint drawsPoints;
    float4 screen;
    float4 textureScaleU;
    float4 textureScaleV;
    uint4 attributes[16];
    float4 attributeValues[16];
};

struct Output
{
    float4 diffuse : TEXCOORD0;
    float4 specular : TEXCOORD1;
    float4 texture0 : TEXCOORD2;
    float4 texture1 : TEXCOORD3;
    float4 texture2 : TEXCOORD4;
    float4 texture3 : TEXCOORD5;
    float4 fog : TEXCOORD6; // x: the fog distance the program gave (oFog).
    float4 position : SV_Position;
};

uint loadWord(uint address)
{
    uint aligned = address & ~3u;
    uint shift = (address & 3u) * 8u;
    uint low = frameData.Load(aligned);
    if (shift == 0u) {
        return low;
    }
    uint high = frameData.Load(aligned + 4u);
    return (low >> shift) | (high << (32u - shift));
}

uint loadByte(uint address)
{
    return loadWord(address) & 0xFFu;
}

float loadShort(uint address)
{
    int value = int(loadWord(address) << 16) >> 16;
    return float(value);
}

float signedBits(uint value, uint firstBit, uint bitCount)
{
    uint raw = (value >> firstBit) & ((1u << bitCount) - 1u);
    uint signBit = 1u << (bitCount - 1u);
    int number = int(raw ^ signBit) - int(signBit);
    return max(-1.0, float(number) / float(signBit - 1u));
}

// The number types an attribute can hold, as Direct3D numbers them.
static const uint kColourBytes = 0;     // Bytes B, G, R, A, each 0..255 -> 0..1.
static const uint kNormalisedShort = 1; // 16-bit, -32767..32767 -> -1..1.
static const uint kFloat = 2;
static const uint kBytes = 4;           // 0..255 -> 0..1.
static const uint kShort = 5;           // 16-bit whole numbers.
static const uint kPackedNormal = 6;    // x, y, z in 11, 11 and 10 bits of one word.

// One component of an attribute, or fallback if the type is not known.
float attributeComponent(uint type, uint address, uint i, float fallback)
{
    if (type == kColourBytes) {
        // Swap the first and third bytes to get R, G, B, A.
        uint byteNumber = (i == 0u) ? 2u : (i == 2u) ? 0u : i;
        return float(loadByte(address + byteNumber)) / 255.0;
    }
    if (type == kNormalisedShort) {
        return max(-1.0, loadShort(address + 2u * i) / 32767.0);
    }
    if (type == kFloat) {
        return asfloat(loadWord(address + 4u * i));
    }
    if (type == kBytes) {
        return float(loadByte(address + i)) / 255.0;
    }
    if (type == kShort) {
        return loadShort(address + 2u * i);
    }
    return fallback;
}

// The same as readAttribute in program.vert.hlsl, written without a loop:
// the Windows shader compiler cannot compile that loop.
float4 readAttribute(uint number, uint vertexNumber)
{
    uint4 attribute = attributes[number];
    if (attribute.w == 0u) {
        return attributeValues[number];
    }
    uint address = attribute.x + vertexNumber * attribute.y;
    if (attribute.z == kPackedNormal) {
        uint packed = loadWord(address);
        return float4(signedBits(packed, 0u, 11u), signedBits(packed, 11u, 11u),
                      signedBits(packed, 22u, 10u), 1.0);
    }
    float4 value = float4(0, 0, 0, 1);
    if (attribute.w > 0u) {
        value.x = attributeComponent(attribute.z, address, 0u, value.x);
    }
    if (attribute.w > 1u) {
        value.y = attributeComponent(attribute.z, address, 1u, value.y);
    }
    if (attribute.w > 2u) {
        value.z = attributeComponent(attribute.z, address, 2u, value.z);
    }
    if (attribute.w > 3u) {
        value.w = attributeComponent(attribute.z, address, 3u, value.w);
    }
    return value;
}

// readAttribute for an attribute whose number type and component count are
// known when the shader is written: with those as plain numbers, the
// compiler leaves out the code for every other type.
float4 readAttributeAs(uint number, uint vertexNumber, uint type, uint components)
{
    if (components == 0u) {
        return attributeValues[number];
    }
    uint address = attributes[number].x + vertexNumber * attributes[number].y;
    if (type == kPackedNormal) {
        uint packed = loadWord(address);
        return float4(signedBits(packed, 0u, 11u), signedBits(packed, 11u, 11u),
                      signedBits(packed, 22u, 10u), 1.0);
    }
    float4 value = float4(0, 0, 0, 1);
    if (components > 0u) {
        value.x = attributeComponent(type, address, 0u, value.x);
    }
    if (components > 1u) {
        value.y = attributeComponent(type, address, 1u, value.y);
    }
    if (components > 2u) {
        value.z = attributeComponent(type, address, 2u, value.z);
    }
    if (components > 3u) {
        value.w = attributeComponent(type, address, 3u, value.w);
    }
    return value;
}

float4 readConstant(int index)
{
    index = clamp(index, 0, 191);
    return asfloat(frameData.Load4(constantsStart + uint(index) * 16u));
}

static const float kLargest = 1.884467e19;

float4 reciprocalClamped(float x)
{
    float reciprocal = 1.0 / x;
    float size = clamp(abs(reciprocal), 5.42101e-20, kLargest);
    return ((asuint(reciprocal) >> 31) != 0u ? -size : size).xxxx;
}

float4 exponent(float x)
{
    float whole = floor(x);
    return float4(exp2(whole), x - whole, exp2(x), 1.0);
}

float4 logarithm(float x)
{
    float size = abs(x);
    if (size == 0.0) {
        float minusInfinity = -asfloat(0x7F800000u);
        return float4(minusInfinity, 1.0, minusInfinity, 1.0);
    }
    float whole = floor(log2(size));
    return float4(whole, size / exp2(whole), log2(size), 1.0);
}

float4 lighting(float4 c)
{
    float power = clamp(c.w, -127.9961, 127.9961);
    float specular = c.x > 0.0 ? pow(max(c.y, 0.0), power) : 0.0;
    return float4(1.0, max(c.x, 0.0), specular, 1.0);
}

struct Registers
{
    float4 outputs[13];
};
)";

constexpr const char* kEnd = R"(
// The 3D scene is stretched across wide screens; see program.vert.hlsl.
float stretchedX(float x, float z, float w)
{
    if (w == 1.0 && z >= 0.0) {
        return x;
    }
    return (x - 320.0) * screen.w + 320.0;
}

// Keeps a corner level with the camera in its place; see program.vert.hlsl.
float wToMultiplyBy(float w)
{
    if (abs(w) >= 1.0 / kLargest) {
        return w;
    }
    return (asuint(w) >> 31) != 0u ? -1.0 / kLargest : 1.0 / kLargest;
}

// Points are drawn as squares; see program.vert.hlsl.
static const float kWidestPoint = 64.0;

float2 pointCorner(uint vertexNumber)
{
    return float2(vertexNumber & 1u, (vertexNumber >> 1u) & 1u);
}

float2 movedToCorner(float2 position, float2 corner, float size)
{
    float shown = clamp(size, 0.0, kWidestPoint);
    return position + (corner - 0.5) * float2(shown / screen.w, shown);
}

#ifndef RETRICKY_NO_ENTRY_POINT
Output main(uint cornerNumber : SV_VertexID)
{
    Registers registers = runProgram(drawsPoints != 0u ? cornerNumber >> 2u : cornerNumber);
    float4 position = registers.outputs[0];
    if (drawsPoints != 0u) {
        float2 corner = pointCorner(cornerNumber);
        position.xy = movedToCorner(position.xy, corner, registers.outputs[6].x);
        registers.outputs[12] = float4(corner, 0, 1); // Texture 3.
    }
    float w = wToMultiplyBy(position.w);
    float2 clip = float2((stretchedX(position.x, position.z, w) + screen.z) / screen.x * 2.0 - 1.0,
                         1.0 - position.y / screen.y * 2.0);

    Output output;
    output.position = float4(clip * w, position.z * w, w);
    output.diffuse = saturate(registers.outputs[3]);
    output.specular = saturate(registers.outputs[4]);
    output.texture0 = registers.outputs[9] * float4(textureScaleU.x, textureScaleV.x, 1, 1);
    output.texture1 = registers.outputs[10] * float4(textureScaleU.y, textureScaleV.y, 1, 1);
    output.texture2 = registers.outputs[11] * float4(textureScaleU.z, textureScaleV.z, 1, 1);
    output.texture3 = registers.outputs[12] * float4(textureScaleU.w, textureScaleV.w, 1, 1);
    output.fog = registers.outputs[5];
    return output;
}
#endif
)";

// The register a temporary register number names. r12 is the output
// position, and numbers past r12 read r11, as in vertex_program.cpp.
std::string temporaryName(int number) {
    if (number == kPositionTemporary) {
        return "o0";
    }
    return "r" + std::to_string(std::clamp(number, 0, kTemporaryCount - 1));
}

// ".xyzw"-style text for the components a write mask (x = 8, y = 4, z = 2,
// w = 1) names.
std::string maskComponents(int mask) {
    std::string components = ".";
    const char* names = "xyzw";
    for (int i = 0; i < 4; ++i) {
        if (mask & (8 >> i)) {
            components += names[i];
        }
    }
    return components;
}

// The expression for one source: the register, swizzled and negated.
std::string sourceExpression(const Instruction& instruction, const Instruction::Source& source) {
    std::string value;
    switch (source.kind) {
    case kFromTemporary:
        value = temporaryName(source.temporaryRegister);
        break;
    case kFromInput:
        value = "v" + std::to_string(instruction.input);
        break;
    case kFromConstant:
        value = "readConstant(" + std::to_string(instruction.constant) +
                (instruction.relativeConstant ? " + a0)" : ")");
        break;
    default:
        // Reads nothing, but negating still gives -0, which matters to a
        // reciprocal (1 / -0 is minus infinity).
        value = "float4(0, 0, 0, 0)";
        break;
    }

    const char* names = "xyzw";
    std::string swizzle = ".";
    for (int component : source.swizzle) {
        swizzle += names[component];
    }

    return std::string(source.negate ? "-" : "") + value + swizzle;
}

// The MAC operation's result, written from sources a, b and c.
std::string macExpression(int operation) {
    switch (operation) {
    case kMacMove:
        return "a";
    case kMacMultiply:
        return "a * b";
    case kMacAdd:
        return "a + c";
    case kMacMultiplyAdd:
        return "a * b + c";
    case kMacDot3:
        return "dot(a.xyz, b.xyz).xxxx";
    case kMacDotHomogeneous:
        return "(dot(a.xyz, b.xyz) + b.w).xxxx";
    case kMacDot4:
        return "dot(a, b).xxxx";
    case kMacDistance:
        return "float4(1.0, a.y * b.y, a.z, b.w)";
    case kMacMinimum:
        return "min(a, b)";
    case kMacMaximum:
        return "max(a, b)";
    case kMacSetLessThan:
        return "float4(a < b)";
    case kMacSetGreaterOrEqual:
        return "float4(a >= b)";
    default:
        return "float4(0, 0, 0, 0)"; // None and load address.
    }
}

// The ILU operation's result, written from source c.
std::string iluExpression(int operation) {
    switch (operation) {
    case kIluMove:
        return "c";
    case kIluReciprocal:
        return "(1.0 / c.x).xxxx";
    case kIluReciprocalClamped:
        return "reciprocalClamped(c.x)";
    case kIluReciprocalSquareRoot:
        return "(1.0 / sqrt(abs(c.x))).xxxx";
    case kIluExponent:
        return "exponent(c.x)";
    case kIluLogarithm:
        return "logarithm(c.x)";
    case kIluLighting:
        return "lighting(c)";
    default:
        return "float4(0, 0, 0, 0)";
    }
}

// The statements for one instruction, in a block of their own.
std::string instructionStatements(const Instruction& instruction, std::size_t number) {
    std::string text = "    {   // Instruction " + std::to_string(number) + "\n";
    auto line = [&text](const std::string& statement) { text += "        " + statement + "\n"; };

    // Both operations read their sources before anything is written.
    if (readsA(instruction)) {
        line("float4 a = " + sourceExpression(instruction, instruction.a) + ";");
    }
    if (readsB(instruction)) {
        line("float4 b = " + sourceExpression(instruction, instruction.b) + ";");
    }
    if (readsC(instruction)) {
        line("float4 c = " + sourceExpression(instruction, instruction.c) + ";");
    }
    line("float4 mac = " + macExpression(instruction.macOperation) + ";");
    line("float4 ilu = " + iluExpression(instruction.iluOperation) + ";");
    if (instruction.macOperation == kMacLoadAddress) {
        line("a0 = int(floor(a.x));");
    }

    const bool macWrites =
        instruction.macOperation != kMacNone && instruction.macOperation != kMacLoadAddress;
    if (macWrites && instruction.temporaryMask != 0) {
        const std::string components = maskComponents(instruction.temporaryMask);
        line(temporaryName(instruction.temporary) + components + " = mac" + components + ";");
    }

    if (instruction.iluOperation != kIluNone && instruction.iluTemporaryMask != 0) {
        const int target =
            instruction.macOperation != kMacNone ? kIluTemporaryWithMac : instruction.temporary;
        const std::string components = maskComponents(instruction.iluTemporaryMask);
        line(temporaryName(target) + components + " = ilu" + components + ";");
    }

    if (instruction.outputMask != 0 && instruction.outputIsRegister &&
        instruction.outputAddress < kOutputCount) {
        const std::string components = maskComponents(instruction.outputMask);
        line("o" + std::to_string(instruction.outputAddress) + components + " = " +
             (instruction.outputFromIlu ? "ilu" : "mac") + components + ";");
    }

    text += "    }\n";
    return text;
}

// The program's instructions up to the last one. Empty if it writes a
// constant.
std::vector<Instruction> decodeProgram(std::span<const std::uint32_t> instructionWords) {
    constexpr std::size_t kWordsPerInstruction = 4;
    std::vector<Instruction> instructions;

    for (std::size_t first = 0; first + kWordsPerInstruction <= instructionWords.size();
         first += kWordsPerInstruction) {
        const Instruction instruction = decode(
            instructionWords[first + 1], instructionWords[first + 2], instructionWords[first + 3]);
        if (instruction.outputMask != 0 && !instruction.outputIsRegister) {
            return {}; // Writes a constant.
        }

        instructions.push_back(instruction);
        if (instruction.last) {
            break;
        }
    }

    return instructions;
}

std::uint32_t inputsReadBy(const std::vector<Instruction>& instructions) {
    std::uint32_t mask = 0;
    for (const Instruction& instruction : instructions) {
        const bool readsInput = (readsA(instruction) && instruction.a.kind == kFromInput) ||
                                (readsB(instruction) && instruction.b.kind == kFromInput) ||
                                (readsC(instruction) && instruction.c.kind == kFromInput);
        if (readsInput) {
            mask |= 1u << instruction.input;
        }
    }
    return mask;
}

} // namespace

std::uint32_t inputsRead(std::span<const std::uint32_t> instructionWords) {
    return inputsReadBy(decodeProgram(instructionWords));
}

std::string hlslShaderFor(std::span<const std::uint32_t> instructionWords,
                          std::span<const std::uint32_t> attributeFormats) {
    const std::vector<Instruction> instructions = decodeProgram(instructionWords);
    if (instructions.empty()) {
        return {};
    }

    // Only the inputs the program reads are read from the vertex data.
    const std::uint32_t inputMask = inputsReadBy(instructions);
    std::string text = kStart;
    text += "\nRegisters runProgram(uint vertexNumber)\n{\n";
    for (std::uint32_t input = 0; input < static_cast<std::uint32_t>(kInputCount); ++input) {
        if ((inputMask & (1u << input)) == 0) {
            continue;
        }

        const std::string number = std::to_string(input) + "u";
        if (attributeFormats.size() > input) {
            const std::uint32_t format = attributeFormats[input];
            text += "    float4 v" + std::to_string(input) + " = readAttributeAs(" + number +
                    ", vertexNumber, " + std::to_string(format >> 8) + "u, " +
                    std::to_string(format & 0xFF) + "u);\n";
        } else {
            text += "    float4 v" + std::to_string(input) + " = readAttribute(" + number +
                    ", vertexNumber);\n";
        }
    }

    // The temporaries start at zero. The zero is worked out from a uniform
    // rather than from the number itself: otherwise the compiler
    // works out sums on registers the program never wrote while compiling,
    // and its shortcuts there can turn -0 into 0 and flip the sign of an
    // infinity, where the processor and program.vert.hlsl would not.
    text += "    float4 zero = asfloat((drawsPoints >> 1u).xxxx); // drawsPoints is 0 or 1.\n";

    for (int temporary = 0; temporary < kTemporaryCount; ++temporary) {
        text += "    float4 r" + std::to_string(temporary) + " = zero;\n";
    }

    // What the outputs hold if the program does not write them, as in
    // program.vert.hlsl: diffuse white, specular black, texture coordinates
    // (0, 0, 0, 1), everything else zero (the zero above, as the position
    // can be read as temporary r12).
    for (int output = 0; output < kOutputCount; ++output) {
        const char* start = "zero"; // r12, read as a temporary, is output 0.
        if (output == kDiffuse) {
            start = "float4(1, 1, 1, 1)";
        } else if (output == kSpecular || output >= kTexture0) {
            start = "float4(0, 0, 0, 1)";
        }

        text += "    float4 o" + std::to_string(output) + " = " + start + ";\n";
    }

    text += "    int a0 = 0;\n";
    text += "\n";

    for (std::size_t i = 0; i < instructions.size(); ++i) {
        text += instructionStatements(instructions[i], i);
    }

    text += "\n    Registers registers;\n";
    for (int output = 0; output < kOutputCount; ++output) {
        text += "    registers.outputs[" + std::to_string(output) + "] = o" +
                std::to_string(output) + ";\n";
    }
    text += "    return registers;\n}\n";
    text += kEnd;
    return text;
}

} // namespace vertex_program

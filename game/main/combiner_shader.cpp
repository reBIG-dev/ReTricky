// GPU pixel shaders written for one game pixel shader each. See
// combiner_shader.h.
//
// The shader has three parts:
//   - the start (kStart below): the textures and uniforms, which are exactly
//     those of game/shaders/screen.frag.hlsl;
//   - combine, written here from the pixel shader's settings;
//   - the end (kEnd): main, with the alpha test, as in screen.frag.hlsl.
// Each step must give the same result as the matching step of
// screen.frag.hlsl, which explains what the settings mean.

#include "combiner_shader.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <string>

namespace combiner_shader {

namespace {

constexpr const char* kStart = R"(
// Written by ReTricky for one of the game's pixel shaders.

Texture2D<float4> texture0 : register(t0, space2);
Texture2D<float4> texture1 : register(t1, space2);
Texture2D<float4> texture2 : register(t2, space2);
Texture2D<float4> texture3 : register(t3, space2);
SamplerState sampler0 : register(s0, space2);
SamplerState sampler1 : register(s1, space2);
SamplerState sampler2 : register(s2, space2);
SamplerState sampler3 : register(s3, space2);

cbuffer Combiners : register(b0, space3)
{
    uint4 rgbInputs[2];
    uint4 alphaInputs[2];
    uint4 rgbOutputs[2];
    uint4 alphaOutputs[2];
    float4 constant0[8];
    float4 constant1[8];
    uint4 setup;
    float4 finalConstant0;
    float4 finalConstant1;
    float4 fogColour;
    uint4 options; // y: the fog mode, z: the alpha test, w: its reference.
    float4 fogRange;
};

struct Input
{
    float4 diffuse : TEXCOORD0;
    float4 specular : TEXCOORD1;
    float4 texture0 : TEXCOORD2;
    float4 texture1 : TEXCOORD3;
    float4 texture2 : TEXCOORD4;
    float4 texture3 : TEXCOORD5;
    float4 fog : TEXCOORD6; // x: the fog distance.
};

// How much of the drawn colour stays at a fog distance: 1 = no fog, 0 = only
// the fog colour. As Direct3D works it out from its fog render states (see
// "Fog" in docs/graphics/3d-drawing.md); fogRange holds start, end,
// density and 1 / (end - start).
float fogAmount(float distance)
{
    switch (options.y)
    {
    case 1: return saturate(distance); // The vertex program worked it out.
    case 2: return saturate((fogRange.y - distance) * fogRange.w);
    case 3: return saturate(exp(-fogRange.z * distance));
    case 4: return saturate(exp(-(fogRange.z * distance) * (fogRange.z * distance)));
    default: return 1.0; // No fog.
    }
}

float2 projected(float4 coordinates)
{
    return coordinates.w != 0.0 ? coordinates.xy / coordinates.w : coordinates.xy;
}

bool passes(uint test, float alpha, float reference)
{
    switch (test)
    {
    case 1: return false;
    case 2: return alpha < reference;
    case 3: return alpha == reference;
    case 4: return alpha <= reference;
    case 5: return alpha > reference;
    case 6: return alpha != reference;
    case 7: return alpha >= reference;
    default: return true;
    }
}
)";

constexpr const char* kEndWithoutAlphaTest = R"(
float4 main(Input input) : SV_Target0
{
    return combine(input);
}
)";

constexpr const char* kEndWithAlphaTest = R"(
float4 main(Input input) : SV_Target0
{
    float4 colour = combine(input);
    // The chip compares alpha as a number from 0 to 255.
    if (!passes(options.z, round(saturate(colour.a) * 255.0), float(options.w)))
    {
        discard;
    }
    return colour;
}
)";

// Where each part is in the settings (as in gpu_drawer.cpp).
constexpr std::size_t kAlphaInputs = 0;
constexpr std::size_t kFinalInputsAToD = 8;
constexpr std::size_t kFinalInputsEToG = 9;
constexpr std::size_t kConstant0 = 10;
constexpr std::size_t kConstant1 = 18;
constexpr std::size_t kAlphaOutputs = 26;
constexpr std::size_t kRgbInputs = 34;
constexpr std::size_t kFinalConstant0 = 43;
constexpr std::size_t kFinalConstant1 = 44;
constexpr std::size_t kRgbOutputs = 45;
constexpr std::size_t kCombinerCount = 53;
constexpr std::size_t kTextureModes = 54;

// The shader's variable for each combiner register, by its number.
constexpr std::array<const char*, 16> kRegisterNames = {
    "zero", "c0", "c1", "fog", "v0", "v1", "unused6", "unused7",
    "t0",   "t1", "t2", "t3",  "r0", "r1", "v1r0",    "ef"};

std::string registerName(std::uint32_t number) {
    return kRegisterNames[number & 0xF];
}

// One input: bits 0-3 the register, bit 4 its alpha (or, for alpha inputs
// without it, its blue), bits 5-7 the mapping.
std::string inputExpression(std::uint32_t input, bool forAlpha) {
    const std::string name = registerName(input);
    std::string picked = name;
    if ((input & 0x10) != 0) {
        picked = name + ".aaaa";
    } else if (forAlpha) {
        picked = name + ".bbbb";
    }

    switch ((input >> 5) & 0x7) {
    case 0: // Unsigned.
        return "max(" + picked + ", 0.0)";
    case 1: // Unsigned invert.
        return "(1.0 - saturate(" + picked + "))";
    case 2: // Expand normal.
        return "(2.0 * max(" + picked + ", 0.0) - 1.0)";
    case 3: // Expand negate.
        return "(-2.0 * max(" + picked + ", 0.0) + 1.0)";
    case 4: // Half bias normal.
        return "(max(" + picked + ", 0.0) - 0.5)";
    case 5: // Half bias negate.
        return "(-max(" + picked + ", 0.0) + 0.5)";
    case 6: // Signed identity.
        return picked;
    default: // Signed negate.
        return "(-" + picked + ")";
    }
}

// A stage's output scaled as its flags say, then clamped.
std::string scaled(const std::string& value, std::uint32_t flags) {
    std::string result = value;
    switch ((flags >> 3) & 0x7) {
    case 1: // Bias.
        result = "(" + value + " - 0.5)";
        break;
    case 2: // Shift left 1.
        result = "(" + value + " * 2.0)";
        break;
    case 3: // Shift left 1 with bias.
        result = "((" + value + " - 0.5) * 2.0)";
        break;
    case 4: // Shift left 2.
        result = "(" + value + " * 4.0)";
        break;
    case 6: // Shift right 1.
        result = "(" + value + " * 0.5)";
        break;
    default:
        break;
    }

    return "clamp(" + result + ", -1.0, 1.0)";
}

// The value of texture stage n, by its mode (5 bits per stage).
std::string textureExpression(std::uint32_t modes, int stage) {
    const std::string number = std::to_string(stage);
    const std::uint32_t mode = (modes >> (5 * stage)) & 0x1F;
    if (mode == 1 || mode == 2) { // Projected 2D or 3D.
        return "texture" + number + ".Sample(sampler" + number + ", projected(input.texture" +
               number + "))";
    }
    if (mode == 4) { // Pass-through: the coordinates themselves.
        return "saturate(input.texture" + number + ")";
    }
    return "float4(0, 0, 0, 0)"; // None, or a mode not supported yet.
}

// The statements for one combiner stage, in a block of their own. Every
// input is read before anything is written, as the chip does.
std::string stageStatements(std::span<const std::uint32_t> definition, std::uint32_t stage) {
    const std::uint32_t countFlags = definition[kCombinerCount] >> 8;
    const bool muxOnMostSignificantBit = (countFlags & 0x1) != 0;
    const bool uniqueConstant0 = (countFlags & 0x10) != 0;
    const bool uniqueConstant1 = (countFlags & 0x100) != 0;
    const std::uint32_t rgbInputs = definition[kRgbInputs + stage];
    const std::uint32_t rgbOutputs = definition[kRgbOutputs + stage];
    const std::uint32_t rgbFlags = rgbOutputs >> 12;
    const std::uint32_t alphaInputs = definition[kAlphaInputs + stage];
    const std::uint32_t alphaOutputs = definition[kAlphaOutputs + stage];
    const std::uint32_t alphaFlags = alphaOutputs >> 12;

    std::string text = "    {   // Stage " + std::to_string(stage) + "\n";
    auto line = [&text](const std::string& statement) { text += "        " + statement + "\n"; };

    line("c0 = constant0[" + std::to_string(uniqueConstant0 ? stage : 0) + "];");
    line("c1 = constant1[" + std::to_string(uniqueConstant1 ? stage : 0) + "];");
    if ((rgbFlags & 0x4) != 0 || (alphaFlags & 0x4) != 0) {
        line(muxOnMostSignificantBit ? "bool muxPicksCd = r0.a >= 0.5;"
                                     : "bool muxPicksCd = (uint(r0.a * 255.0) & 1) != 0;");
    }

    // Colour (RGB) part, read.
    line("float4 a = " + inputExpression(rgbInputs >> 24, false) + ";");
    line("float4 b = " + inputExpression((rgbInputs >> 16) & 0xFF, false) + ";");
    line("float4 c = " + inputExpression((rgbInputs >> 8) & 0xFF, false) + ";");
    line("float4 d = " + inputExpression(rgbInputs & 0xFF, false) + ";");
    // Alpha part, read.
    line("float4 alphaA = " + inputExpression(alphaInputs >> 24, true) + ";");
    line("float4 alphaB = " + inputExpression((alphaInputs >> 16) & 0xFF, true) + ";");
    line("float4 alphaC = " + inputExpression((alphaInputs >> 8) & 0xFF, true) + ";");
    line("float4 alphaD = " + inputExpression(alphaInputs & 0xFF, true) + ";");

    // Colour part, worked out and written.
    line(std::string("float4 ab = ") +
         ((rgbFlags & 0x2) != 0 ? "dot(a.rgb, b.rgb).xxxx" : "a * b") + ";");
    line(std::string("float4 cd = ") +
         ((rgbFlags & 0x1) != 0 ? "dot(c.rgb, d.rgb).xxxx" : "c * d") + ";");
    line(std::string("float4 sum = ") +
         ((rgbFlags & 0x4) != 0 ? "muxPicksCd ? cd : ab" : "ab + cd") + ";");
    line("ab = " + scaled("ab", rgbFlags) + ";");
    line("cd = " + scaled("cd", rgbFlags) + ";");
    line("sum = " + scaled("sum", rgbFlags) + ";");
    const std::uint32_t abTarget = (rgbOutputs >> 4) & 0xF;
    const std::uint32_t cdTarget = rgbOutputs & 0xF;
    const std::uint32_t sumTarget = (rgbOutputs >> 8) & 0xF;

    // Register 0 is zero: writes to it are dropped.
    if (abTarget != 0) {
        line(registerName(abTarget) + ".rgb = ab.rgb;");
    }

    if (cdTarget != 0) {
        line(registerName(cdTarget) + ".rgb = cd.rgb;");
    }

    if (sumTarget != 0) {
        line(registerName(sumTarget) + ".rgb = sum.rgb;");
    }

    // Optionally, the blue of a product also goes to that register's alpha.
    if ((rgbFlags & 0x80) != 0 && abTarget != 0) {
        line(registerName(abTarget) + ".a = ab.b;");
    }

    if ((rgbFlags & 0x40) != 0 && cdTarget != 0) {
        line(registerName(cdTarget) + ".a = cd.b;");
    }

    // Alpha part, worked out and written.
    line("float4 alphaAb = alphaA * alphaB;");
    line("float4 alphaCd = alphaC * alphaD;");
    line(std::string("float4 alphaSum = ") +
         ((alphaFlags & 0x4) != 0 ? "muxPicksCd ? alphaCd : alphaAb" : "alphaAb + alphaCd") + ";");
    const std::uint32_t alphaAbTarget = (alphaOutputs >> 4) & 0xF;
    const std::uint32_t alphaCdTarget = alphaOutputs & 0xF;
    const std::uint32_t alphaSumTarget = (alphaOutputs >> 8) & 0xF;

    if (alphaAbTarget != 0) {
        line(registerName(alphaAbTarget) + ".a = " + scaled("alphaAb", alphaFlags) + ".a;");
    }

    if (alphaCdTarget != 0) {
        line(registerName(alphaCdTarget) + ".a = " + scaled("alphaCd", alphaFlags) + ".a;");
    }

    if (alphaSumTarget != 0) {
        line(registerName(alphaSumTarget) + ".a = " + scaled("alphaSum", alphaFlags) + ".a;");
    }

    text += "    }\n";
    return text;
}

// The final stage: A * B + (1 - A) * C + D for the colour, G for the alpha.
std::string finalStatements(std::span<const std::uint32_t> definition) {
    const std::uint32_t abcd = definition[kFinalInputsAToD];
    const std::uint32_t efg = definition[kFinalInputsEToG];
    if (abcd == 0 && efg == 0) {
        return "    return saturate(r0);\n";
    }

    std::string text;
    auto line = [&text](const std::string& statement) { text += "    " + statement + "\n"; };
    line("c0 = finalConstant0;");
    line("c1 = finalConstant1;");
    line(std::string("float4 finalSpecular = ") +
         ((efg & 0x40) != 0 ? "1.0 - saturate(v1)" : "v1") + ";");
    line(std::string("float4 finalSpare0 = ") + ((efg & 0x20) != 0 ? "1.0 - saturate(r0)" : "r0") +
         ";");
    line(std::string("v1r0 = ") +
         ((efg & 0x80) != 0 ? "saturate(finalSpecular + finalSpare0)"
                            : "finalSpecular + finalSpare0") +
         ";");
    line("float4 e = saturate(" + inputExpression(efg >> 24, false) + ");");
    line("float4 f = saturate(" + inputExpression((efg >> 16) & 0xFF, false) + ");");
    line("ef = e * f;");
    line("float4 finalA = saturate(" + inputExpression(abcd >> 24, false) + ");");
    line("float4 finalB = saturate(" + inputExpression((abcd >> 16) & 0xFF, false) + ");");
    line("float4 finalC = saturate(" + inputExpression((abcd >> 8) & 0xFF, false) + ");");
    line("float4 finalD = saturate(" + inputExpression(abcd & 0xFF, false) + ");");
    line("float4 finalG = saturate(" + inputExpression((efg >> 8) & 0xFF, true) + ");");
    line("float3 colour = finalA.rgb * finalB.rgb + (1.0 - finalA.rgb) * finalC.rgb + "
         "finalD.rgb;");
    line("return float4(saturate(colour), finalG.a);");
    return text;
}

} // namespace

bool isConstantWord(std::size_t word) {
    return (word >= kConstant0 && word < kConstant1 + 8) || word == kFinalConstant0 ||
           word == kFinalConstant1;
}

std::string hlslShaderFor(std::span<const std::uint32_t> definition, bool alphaTest) {
    const char* const end = alphaTest ? kEndWithAlphaTest : kEndWithoutAlphaTest;
    std::string text = kStart;
    text += "\nfloat4 combine(Input input)\n{\n";
    if (definition.size() < kDefinitionWords) {
        // No pixel shader: texture 0, sampled with its u and v, times the
        // diffuse colour.
        text += "    float4 t0 = " + textureExpression(1, 0) + ";\n";
        text += "    return input.diffuse * t0;\n}\n";
        return text + end;
    }

    // The registers' starting values.
    const std::uint32_t modes = definition[kTextureModes];
    text += "    float4 zero = float4(0, 0, 0, 0);\n";
    text += "    float4 c0 = zero;\n";
    text += "    float4 c1 = zero;\n";
    text += "    float4 fog = float4(fogColour.rgb, fogAmount(input.fog.x));\n";
    text += "    float4 v0 = input.diffuse;\n";
    text += "    float4 v1 = input.specular;\n";
    text += "    float4 unused6 = zero;\n";
    text += "    float4 unused7 = zero;\n";

    for (int stage = 0; stage < 4; ++stage) {
        text += "    float4 t" + std::to_string(stage) + " = " + textureExpression(modes, stage) +
                ";\n";
    }

    text += "    float4 r0 = float4(0, 0, 0, t0.a); // R0's alpha starts as texture 0's.\n";
    text += "    float4 r1 = zero;\n";
    text += "    float4 v1r0 = zero;\n";
    text += "    float4 ef = zero;\n\n";

    const std::uint32_t stageCount = std::min<std::uint32_t>(definition[kCombinerCount] & 0xFF, 8);
    for (std::uint32_t stage = 0; stage < stageCount; ++stage) {
        text += stageStatements(definition, stage);
    }
    text += "\n" + finalStatements(definition) + "}\n";
    return text + end;
}

} // namespace combiner_shader

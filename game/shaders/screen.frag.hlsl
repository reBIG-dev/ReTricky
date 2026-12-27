// Pixel shader for everything ReTricky draws for the game.
//
// The Xbox has no pixel shader programs. Its "pixel shaders" are settings for
// the graphics chip's register combiners: up to 8 stages, each combining two
// products (A*B and C*D) of chosen inputs, then a final stage. This shader
// carries out those settings, which the game made with CreatePixelShader and
// ReTricky passes in the Combiners uniforms. See docs/graphics/3d-drawing.md.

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
    // One 32-bit word per stage, four stages to a uint4: stage n is
    // words[n / 4][n % 4]. The words are the game's own.
    uint4 rgbInputs[2];
    uint4 alphaInputs[2];
    uint4 rgbOutputs[2];
    uint4 alphaOutputs[2];
    float4 constant0[8]; // C0 and C1 of each stage.
    float4 constant1[8];
    uint4 setup; // Final inputs A-D, final inputs E-G, stage count and flags, texture modes.
    float4 finalConstant0;
    float4 finalConstant1;
    float4 fogColour;

    // x: 1 = no pixel shader set: texture 0 times the diffuse colour.
    // y: the fog mode: 0 = no fog, 1 = from the vertex program, 2 = linear,
    //    3 = exponential, 4 = exponential squared (see fogAmount).
    // z: the alpha test: 0 = none, else 1 (never) to 8 (always) as in
    //    passes(), against the reference in w (0 to 255).
    uint4 options;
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


// Combiner registers.
static const uint kZero = 0x0;
static const uint kConstant0 = 0x1;
static const uint kConstant1 = 0x2;
static const uint kFog = 0x3;
static const uint kDiffuse = 0x4;            // V0
static const uint kSpecular = 0x5;           // V1
static const uint kTexture0 = 0x8;           // T0 to T3: 0x8 to 0xB
static const uint kSpare0 = 0xC;             // R0: the result
static const uint kSpecularPlusSpare0 = 0xE; // Final stage only
static const uint kEfProduct = 0xF;          // Final stage only

uint stageWord(uint4 words[2], uint stage)
{
    // Picks the component without indexing it, which the Windows shader
    // compiler (used for some pipelines, see program_shader_cache.h) needs.
    uint4 four = words[stage / 4];
    uint component = stage % 4;
    return component == 0 ? four.x : component == 1 ? four.y : component == 2 ? four.z : four.w;
}

// Texture stage modes (5 bits per stage in setup.w).
float4 textureStage(uint stage, float4 coordinates)
{
    uint mode = (setup.w >> (5 * stage)) & 0x1F;
    if (mode == 1 || mode == 2) // Projected 2D or 3D.
    {
        float2 uv = coordinates.w != 0.0 ? coordinates.xy / coordinates.w : coordinates.xy;
        if (stage == 0) return texture0.Sample(sampler0, uv);
        if (stage == 1) return texture1.Sample(sampler1, uv);
        if (stage == 2) return texture2.Sample(sampler2, uv);
        return texture3.Sample(sampler3, uv);
    }

    if (mode == 4) // Pass-through: the coordinates themselves.
    {
        return saturate(coordinates);
    }

    return float4(0, 0, 0, 0); // None, or a mode not supported yet.
}

// The combiner registers, numbered as above. They are kept as separate
// variables, not an array: the inputs and outputs are picked by numbers only
// known while drawing, and a GPU keeps an array indexed that way in slow
// memory instead of in registers.
struct Registers
{
    float4 zero;                // 0x0
    float4 constant0;           // 0x1
    float4 constant1;           // 0x2
    float4 fog;                 // 0x3
    float4 diffuse;             // 0x4
    float4 specular;            // 0x5
    float4 unused6;             // 0x6
    float4 unused7;             // 0x7
    float4 texture0;            // 0x8
    float4 texture1;            // 0x9
    float4 texture2;            // 0xA
    float4 texture3;            // 0xB
    float4 spare0;              // 0xC
    float4 spare1;              // 0xD
    float4 specularPlusSpare0;  // 0xE
    float4 efProduct;           // 0xF
};

float4 readRegister(Registers registers, uint number)
{
    switch (number)
    {
    case 0x0: return registers.zero;
    case 0x1: return registers.constant0;
    case 0x2: return registers.constant1;
    case 0x3: return registers.fog;
    case 0x4: return registers.diffuse;
    case 0x5: return registers.specular;
    case 0x6: return registers.unused6;
    case 0x7: return registers.unused7;
    case 0x8: return registers.texture0;
    case 0x9: return registers.texture1;
    case 0xA: return registers.texture2;
    case 0xB: return registers.texture3;
    case 0xC: return registers.spare0;
    case 0xD: return registers.spare1;
    case 0xE: return registers.specularPlusSpare0;
    default: return registers.efProduct;
    }
}

// Reads one input: bits 0-3 register, bit 4 alpha (or blue, for alpha
// inputs), bits 5-7 mapping.
float4 readInput(Registers registers, uint input, bool forAlpha)
{
    float4 value = readRegister(registers, input & 0xF);
    bool alphaChannel = (input & 0x10) != 0;
    float4 picked;
    if (forAlpha)
    {
        picked = alphaChannel ? value.aaaa : value.bbbb;
    }
    else
    {
        picked = alphaChannel ? value.aaaa : value;
    }

    switch ((input >> 5) & 0x7)
    {
    case 0: return max(picked, 0.0);             // Unsigned.
    case 1: return 1.0 - saturate(picked);       // Unsigned invert.
    case 2: return 2.0 * max(picked, 0.0) - 1.0; // Expand normal.
    case 3: return -2.0 * max(picked, 0.0) + 1.0; // Expand negate.
    case 4: return max(picked, 0.0) - 0.5;       // Half bias normal.
    case 5: return -max(picked, 0.0) + 0.5;      // Half bias negate.
    case 6: return picked;                       // Signed identity.
    default: return -picked;                     // Signed negate.
    }
}

float4 scaleOutput(float4 value, uint flags)
{
    switch ((flags >> 3) & 0x7)
    {
    case 1: value = value - 0.5; break;         // Bias.
    case 2: value = value * 2.0; break;         // Shift left 1.
    case 3: value = (value - 0.5) * 2.0; break; // Shift left 1 with bias.
    case 4: value = value * 4.0; break;         // Shift left 2.
    case 6: value = value * 0.5; break;         // Shift right 1.
    default: break;
    }

    return clamp(value, -1.0, 1.0);
}

// Writes the colour (RGB) or the alpha of a register, keeping the other part.
void writeRegister(inout Registers registers, uint number, float4 value, bool alpha)
{
    float4 old = readRegister(registers, number);
    float4 merged = alpha ? float4(old.rgb, value.a) : float4(value.rgb, old.a);
    switch (number)
    {
    case 0x0: break; // Discarded.
    case 0x1: registers.constant0 = merged; break;
    case 0x2: registers.constant1 = merged; break;
    case 0x3: registers.fog = merged; break;
    case 0x4: registers.diffuse = merged; break;
    case 0x5: registers.specular = merged; break;
    case 0x6: registers.unused6 = merged; break;
    case 0x7: registers.unused7 = merged; break;
    case 0x8: registers.texture0 = merged; break;
    case 0x9: registers.texture1 = merged; break;
    case 0xA: registers.texture2 = merged; break;
    case 0xB: registers.texture3 = merged; break;
    case 0xC: registers.spare0 = merged; break;
    case 0xD: registers.spare1 = merged; break;
    case 0xE: registers.specularPlusSpare0 = merged; break;
    case 0xF: registers.efProduct = merged; break;
    }
}

// The colour the game's pixel shader makes for one pixel.
float4 combine(Input input)
{
    float4 t0 = textureStage(0, input.texture0);

    if (options.x == 1)
    {
        return input.diffuse * t0;
    }

    Registers registers = (Registers)0;
    registers.fog = float4(fogColour.rgb, fogAmount(input.fog.x));
    registers.diffuse = input.diffuse;
    registers.specular = input.specular;
    registers.texture0 = t0;
    registers.texture1 = textureStage(1, input.texture1);
    registers.texture2 = textureStage(2, input.texture2);
    registers.texture3 = textureStage(3, input.texture3);
    registers.spare0.a = t0.a; // The chip starts R0's alpha as texture 0's alpha.

    uint stageCount = min(setup.z & 0xFF, 8);
    uint countFlags = setup.z >> 8;
    bool muxOnMostSignificantBit = (countFlags & 0x1) != 0;
    bool uniqueConstant0 = (countFlags & 0x10) != 0;
    bool uniqueConstant1 = (countFlags & 0x100) != 0;

    for (uint stage = 0; stage < stageCount; ++stage)
    {
        registers.constant0 = constant0[uniqueConstant0 ? stage : 0];
        registers.constant1 = constant1[uniqueConstant1 ? stage : 0];
        Registers before = registers; // Every input reads the registers as they were.
        bool muxPicksCd = muxOnMostSignificantBit ? before.spare0.a >= 0.5
                                                  : (uint(before.spare0.a * 255.0) & 1) != 0;

        // Colour (RGB) part.
        uint inputs = stageWord(rgbInputs, stage);
        uint outputs = stageWord(rgbOutputs, stage);
        uint flags = outputs >> 12;
        float4 a = readInput(before, inputs >> 24, false);
        float4 b = readInput(before, (inputs >> 16) & 0xFF, false);
        float4 c = readInput(before, (inputs >> 8) & 0xFF, false);
        float4 d = readInput(before, inputs & 0xFF, false);
        float4 ab = (flags & 0x2) != 0 ? dot(a.rgb, b.rgb).xxxx : a * b;
        float4 cd = (flags & 0x1) != 0 ? dot(c.rgb, d.rgb).xxxx : c * d;
        float4 sum = (flags & 0x4) != 0 ? (muxPicksCd ? cd : ab) : ab + cd;
        ab = scaleOutput(ab, flags);
        cd = scaleOutput(cd, flags);
        sum = scaleOutput(sum, flags);
        uint abTarget = (outputs >> 4) & 0xF;
        uint cdTarget = outputs & 0xF;
        writeRegister(registers, abTarget, ab, false);
        writeRegister(registers, cdTarget, cd, false);
        writeRegister(registers, (outputs >> 8) & 0xF, sum, false);

        // Optionally, the blue of a product also goes to that register's alpha.
        if ((flags & 0x80) != 0)
        {
            writeRegister(registers, abTarget, ab.bbbb, true);
        }

        if ((flags & 0x40) != 0)
        {
            writeRegister(registers, cdTarget, cd.bbbb, true);
        }

        // Alpha part.
        inputs = stageWord(alphaInputs, stage);
        outputs = stageWord(alphaOutputs, stage);
        flags = outputs >> 12;
        a = readInput(before, inputs >> 24, true);
        b = readInput(before, (inputs >> 16) & 0xFF, true);
        c = readInput(before, (inputs >> 8) & 0xFF, true);
        d = readInput(before, inputs & 0xFF, true);
        ab = a * b;
        cd = c * d;
        sum = (flags & 0x4) != 0 ? (muxPicksCd ? cd : ab) : ab + cd;
        writeRegister(registers, (outputs >> 4) & 0xF, scaleOutput(ab, flags), true);
        writeRegister(registers, outputs & 0xF, scaleOutput(cd, flags), true);
        writeRegister(registers, (outputs >> 8) & 0xF, scaleOutput(sum, flags), true);
    }

    // The final stage: A * B + (1 - A) * C + D for the colour, G for the alpha.
    uint finalAbcd = setup.x;
    uint finalEfg = setup.y;
    if (finalAbcd == 0 && finalEfg == 0)
    {
        return saturate(registers.spare0);
    }

    registers.constant0 = finalConstant0;
    registers.constant1 = finalConstant1;
    float4 specular = registers.specular;
    float4 spare0 = registers.spare0;
    if ((finalEfg & 0x40) != 0)
    {
        specular = 1.0 - saturate(specular);
    }

    if ((finalEfg & 0x20) != 0)
    {
        spare0 = 1.0 - saturate(spare0);
    }

    float4 specularPlusSpare0 = specular + spare0;
    if ((finalEfg & 0x80) != 0)
    {
        specularPlusSpare0 = saturate(specularPlusSpare0);
    }

    registers.specularPlusSpare0 = specularPlusSpare0;
    float4 e = saturate(readInput(registers, finalEfg >> 24, false));
    float4 f = saturate(readInput(registers, (finalEfg >> 16) & 0xFF, false));
    registers.efProduct = e * f;

    float4 finalA = saturate(readInput(registers, finalAbcd >> 24, false));
    float4 finalB = saturate(readInput(registers, (finalAbcd >> 16) & 0xFF, false));
    float4 finalC = saturate(readInput(registers, (finalAbcd >> 8) & 0xFF, false));
    float4 finalD = saturate(readInput(registers, finalAbcd & 0xFF, false));
    float4 finalG = saturate(readInput(registers, (finalEfg >> 8) & 0xFF, true));
    float3 colour = finalA.rgb * finalB.rgb + (1.0 - finalA.rgb) * finalC.rgb + finalD.rgb;
    return float4(saturate(colour), finalG.a);
}

// Whether alpha passes the alpha test against the reference.
bool passes(uint test, float alpha, float reference)
{
    switch (test)
    {
    case 1: return false;              // Never.
    case 2: return alpha < reference;
    case 3: return alpha == reference;
    case 4: return alpha <= reference;
    case 5: return alpha > reference;
    case 6: return alpha != reference;
    case 7: return alpha >= reference;
    default: return true;              // Always, or no test.
    }
}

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

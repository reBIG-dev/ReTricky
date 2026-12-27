// Vertex shader that runs the game's own vertex shader programs.
//
// On the Xbox, each 3D draw runs a short program on the graphics chip for
// every vertex (see docs/graphics/3d-drawing.md). This shader does the same
// on the PC's GPU: it reads the vertex's attributes straight from a copy of
// the game's vertex data, then steps through the program's instructions one
// by one, exactly as game/main/vertex_program.cpp does on the processor. The
// two must give the same results; that file explains the instruction format.
//
// Everything a draw needs is in one buffer for the whole frame (frameData):
// the programs' instructions, each draw's constants and its vertex data. The
// uniforms say where this draw's parts start.

// The frame's data, read as 32-bit words at byte addresses.
ByteAddressBuffer frameData : register(t0, space0);

// One attribute (input register v0 to v15) of the draw's vertices.
//   x: byte address in frameData of this attribute for vertex number 0
//   y: bytes from one vertex to the next (the stride)
//   z: number type (see readAttribute)
//   w: number of components; 0 if the attribute is not read from the
//      vertices, and its value comes from attributeValues instead
cbuffer Draw : register(b0, space1)
{
    uint programStart;     // Byte address of the first instruction.
    uint instructionCount;
    uint constantsStart;   // Byte address of the draw's 192 constants.
    uint drawsPoints;      // 1 if the draw is a list of points (see pointCorner).
    float4 screen;         // The picture's width and height in game pixels, the
                           // margin left of the game's 640 x 480 (see pictureWidth),
                           // and how much to stretch the 3D scene (see sceneStretch).
    float4 textureScaleU;  // Texture coordinate scale per stage, for textures
    float4 textureScaleV;  // whose coordinates are in texels.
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

// ---- Reading vertex data ----

// Four bytes from any byte address (the buffer can only be read at addresses
// that are multiples of 4).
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
    int value = int(loadWord(address) << 16) >> 16; // Sign-extended.
    return float(value);
}

// A signed number of bitCount bits starting at firstBit, scaled to -1..1.
float signedBits(uint value, uint firstBit, uint bitCount)
{
    uint raw = (value >> firstBit) & ((1u << bitCount) - 1u);
    uint signBit = 1u << (bitCount - 1u);
    int number = int(raw ^ signBit) - int(signBit);
    return max(-1.0, float(number) / float(signBit - 1u));
}

// The number types an attribute can hold, as Direct3D numbers them.
static const uint kColourBytes = 0;    // Bytes B, G, R, A, each 0..255 -> 0..1.
static const uint kNormalisedShort = 1; // 16-bit, -32767..32767 -> -1..1.
static const uint kFloat = 2;
static const uint kBytes = 4;          // 0..255 -> 0..1.
static const uint kShort = 5;          // 16-bit whole numbers.
static const uint kPackedNormal = 6;   // x, y, z in 11, 11 and 10 bits of one word.

float4 readAttribute(uint number, uint vertexNumber)
{
    uint4 attribute = attributes[number];
    if (attribute.w == 0u) {
        return attributeValues[number];
    }

    uint address = attribute.x + vertexNumber * attribute.y;
    float4 value = float4(0, 0, 0, 1);
    if (attribute.z == kPackedNormal) {
        uint packed = loadWord(address);
        return float4(signedBits(packed, 0u, 11u), signedBits(packed, 11u, 11u),
                      signedBits(packed, 22u, 10u), 1.0);
    }

    for (uint i = 0u; i < min(attribute.w, 4u); ++i) {
        if (attribute.z == kColourBytes) {
            // Swap the first and third bytes to get R, G, B, A.
            uint byte = (i == 0u) ? 2u : (i == 2u) ? 0u : i;
            value[i] = float(loadByte(address + byte)) / 255.0;
        } else if (attribute.z == kNormalisedShort) {
            value[i] = max(-1.0, loadShort(address + 2u * i) / 32767.0);
        } else if (attribute.z == kFloat) {
            value[i] = asfloat(loadWord(address + 4u * i));
        } else if (attribute.z == kBytes) {
            value[i] = float(loadByte(address + i)) / 255.0;
        } else if (attribute.z == kShort) {
            value[i] = loadShort(address + 2u * i);
        }
    }

    return value;
}

// ---- Running the program ----

// Register counts and numbers, as in vertex_program.h.
static const int kTemporaryCount = 12;
static const int kPositionTemporary = 12; // r12 is the output position.
static const int kConstantCount = 192;
static const int kOutputCount = 13;
static const int kIluTemporaryWithMac = 1;

// The operations.
static const uint kMacNone = 0;
static const uint kMacMove = 1;
static const uint kMacMultiply = 2;
static const uint kMacAdd = 3;
static const uint kMacMultiplyAdd = 4;
static const uint kMacDot3 = 5;
static const uint kMacDotHomogeneous = 6;
static const uint kMacDot4 = 7;
static const uint kMacDistance = 8;
static const uint kMacMinimum = 9;
static const uint kMacMaximum = 10;
static const uint kMacSetLessThan = 11;
static const uint kMacSetGreaterOrEqual = 12;
static const uint kMacLoadAddress = 13;

static const uint kIluNone = 0;
static const uint kIluMove = 1;
static const uint kIluReciprocal = 2;
static const uint kIluReciprocalClamped = 3;
static const uint kIluReciprocalSquareRoot = 4;
static const uint kIluExponent = 5;
static const uint kIluLogarithm = 6;
static const uint kIluLighting = 7;

// Where a source reads from.
static const uint kFromTemporary = 1;
static const uint kFromInput = 2;
static const uint kFromConstant = 3;

uint field(uint word, uint firstBit, uint bitCount)
{
    return (word >> firstBit) & ((1u << bitCount) - 1u);
}

// The registers of one run of a program.
static float4 inputs[16];
static float4 temporaries[kTemporaryCount];
static float4 outputs[kOutputCount];
static int addressRegister; // a0.x

float4 readTemporary(uint number)
{
    if (number == kPositionTemporary) {
        return outputs[0];
    }
    return temporaries[min(number, uint(kTemporaryCount - 1))];
}

void writeMasked(inout float4 target, float4 value, uint mask)
{
    // Mask bits: x = 8, y = 4, z = 2, w = 1.
    if (mask & 8u) { target.x = value.x; }
    if (mask & 4u) { target.y = value.y; }
    if (mask & 2u) { target.z = value.z; }
    if (mask & 1u) { target.w = value.w; }
}

void writeTemporary(uint number, float4 value, uint mask)
{
    if (number == kPositionTemporary) {
        writeMasked(outputs[0], value, mask);
    } else {
        uint index = min(number, uint(kTemporaryCount - 1));
        float4 target = temporaries[index];
        writeMasked(target, value, mask);
        temporaries[index] = target;
    }
}

float4 readConstant(int index)
{
    index = clamp(index, 0, kConstantCount - 1);
    return asfloat(frameData.Load4(constantsStart + uint(index) * 16u));
}

// Reads one source: kind, register, swizzle (2 bits per component, x first)
// and negation, as decoded in vertex_program.cpp.
float4 readSource(uint kind, uint temporary, uint swizzle, bool negate, uint input,
                  int constant)
{
    float4 value = float4(0, 0, 0, 0);
    if (kind == kFromTemporary) {
        value = readTemporary(temporary);
    } else if (kind == kFromInput) {
        value = inputs[input];
    } else if (kind == kFromConstant) {
        value = readConstant(constant);
    }

    float4 result = float4(value[(swizzle >> 6) & 3u], value[(swizzle >> 4) & 3u],
                           value[(swizzle >> 2) & 3u], value[swizzle & 3u]);
    return negate ? -result : result;
}

float4 runMac(uint operation, float4 a, float4 b, float4 c)
{
    switch (operation) {
    case kMacMove: return a;
    case kMacMultiply: return a * b;
    case kMacAdd: return a + c;
    case kMacMultiplyAdd: return a * b + c;
    case kMacDot3: return dot(a.xyz, b.xyz).xxxx;
    case kMacDotHomogeneous: return (dot(a.xyz, b.xyz) + b.w).xxxx;
    case kMacDot4: return dot(a, b).xxxx;
    case kMacDistance: return float4(1.0, a.y * b.y, a.z, b.w);
    case kMacMinimum: return min(a, b);
    case kMacMaximum: return max(a, b);
    case kMacSetLessThan: return float4(a < b);
    case kMacSetGreaterOrEqual: return float4(a >= b);
    case kMacLoadAddress:
        addressRegister = int(floor(a.x));
        return float4(0, 0, 0, 0);
    default: return float4(0, 0, 0, 0);
    }
}

float4 runIlu(uint operation, float4 c)
{
    float x = c.x; // Scalar operations read the first swizzled component.
    switch (operation) {
    case kIluMove: return c;
    case kIluReciprocal: return (1.0 / x).xxxx;
    case kIluReciprocalClamped: {
        // Keeps the result finite, so a position with w = 0 stays drawable.
        float reciprocal = 1.0 / x;
        float size = clamp(abs(reciprocal), 5.42101e-20, 1.884467e19);
        return (reciprocal < 0.0 ? -size : size).xxxx;
    }
    case kIluReciprocalSquareRoot: return (1.0 / sqrt(abs(x))).xxxx;
    case kIluExponent: {
        float whole = floor(x);
        return float4(exp2(whole), x - whole, exp2(x), 1.0);
    }
    case kIluLogarithm: {
        float size = abs(x);
        if (size == 0.0) {
            float minusInfinity = -asfloat(0x7F800000u);
            return float4(minusInfinity, 1.0, minusInfinity, 1.0);
        }

        float exponent = floor(log2(size));
        return float4(exponent, size / exp2(exponent), log2(size), 1.0);
    }
    case kIluLighting: {
        // c.x = normal . light, c.y = normal . half vector, c.w = power.
        float power = clamp(c.w, -127.9961, 127.9961);
        float specular = c.x > 0.0 ? pow(max(c.y, 0.0), power) : 0.0;
        return float4(1.0, max(c.x, 0.0), specular, 1.0);
    }
    default: return float4(0, 0, 0, 0);
    }
}

void runProgram()
{
    for (uint i = 0u; i < instructionCount; ++i) {
        // Four words per instruction; the first is unused.
        uint4 words = frameData.Load4(programStart + i * 16u);
        uint word1 = words.y;
        uint word2 = words.z;
        uint word3 = words.w;

        uint iluOperation = field(word1, 25u, 3u);
        uint macOperation = field(word1, 21u, 4u);
        int constant = int(field(word1, 13u, 8u));
        uint input = field(word1, 9u, 4u);
        if (field(word3, 1u, 1u) != 0u) {
            constant += addressRegister; // Relative constant.
        }

        // Both operations read their sources before anything is written.
        float4 a = readSource(field(word2, 26u, 2u), field(word2, 28u, 4u), field(word1, 0u, 8u),
                              field(word1, 8u, 1u) != 0u, input, constant);
        float4 b = readSource(field(word2, 11u, 2u), field(word2, 13u, 4u), field(word2, 17u, 8u),
                              field(word2, 25u, 1u) != 0u, input, constant);
        uint cTemporary = (field(word2, 0u, 2u) << 2) | field(word3, 30u, 2u);
        float4 c = readSource(field(word3, 28u, 2u), cTemporary, field(word2, 2u, 8u),
                              field(word2, 10u, 1u) != 0u, input, constant);

        float4 macResult = runMac(macOperation, a, b, c);
        float4 iluResult = runIlu(iluOperation, c);

        uint temporary = field(word3, 20u, 4u);
        if (macOperation != kMacNone && macOperation != kMacLoadAddress) {
            writeTemporary(temporary, macResult, field(word3, 24u, 4u));
        }
        if (iluOperation != kIluNone) {
            uint iluTemporary = macOperation != kMacNone ? uint(kIluTemporaryWithMac) : temporary;
            writeTemporary(iluTemporary, iluResult, field(word3, 16u, 4u));
        }

        uint outputMask = field(word3, 12u, 4u);
        uint outputAddress = field(word3, 3u, 8u);
        bool outputIsRegister = field(word3, 11u, 1u) != 0u;
        if (outputMask != 0u && outputIsRegister && outputAddress < uint(kOutputCount)) {
            float4 result = field(word3, 2u, 1u) != 0u ? iluResult : macResult;
            float4 target = outputs[outputAddress];
            writeMasked(target, result, outputMask);
            outputs[outputAddress] = target;
        }

        if (field(word3, 0u, 1u) != 0u) {
            break; // The last instruction.
        }
    }
}

// ---- The vertex shader ----

// On wide screens the game squeezes its 3D scene into its 640 pixels (see
// sceneStretch in game_window.h); this stretches it back out from the middle.
// Menus and the HUD are drawn with w = 1 and keep their shape. A corner of the
// scene can have w = 1 too, but only so close to the camera that its depth is
// below 0.
float stretchedX(float x, float z, float w)
{
    if (w == 1.0 && z >= 0.0) {
        return x;
    }

    return (x - 320.0) * screen.w + 320.0;
}

// The distance to divide by, w, is exactly 0 for a corner level with the camera.
// The program divides by it all the same: its reciprocal is at most kLargest.
// Multiplying back by 0 would lose where the corner is, and graphics cards then
// draw it in the middle of the screen: a long wedge for a single picture.
// Multiplying by the smallest w that the reciprocal can stand for gives the
// corner's place exactly.
static const float kLargest = 1.884467e19; // As in runIlu, above.

float wToMultiplyBy(float w)
{
    if (abs(w) >= 1.0 / kLargest) {
        return w;
    }
    // The sign bit, as 0 and -0 are equal but have different reciprocals.
    return (asuint(w) >> 31) != 0u ? -1.0 / kLargest : 1.0 / kLargest;
}

// A list of points (the falling snow and other particles) draws each point as
// a square facing the screen, as wide as the program says, with texture 3
// across it. The vertex number then names a corner of a square: 4 x the
// point's own number, plus 1 for the right side and 2 for the bottom.
static const float kWidestPoint = 64.0; // The most the Xbox's chip draws.

float2 pointCorner(uint vertexNumber)
{
    return float2(vertexNumber & 1u, (vertexNumber >> 1u) & 1u);
}

// Moves a point's position to one of its corners. The scene is stretched
// sideways on wide screens; points stay square.
float2 movedToCorner(float2 position, float2 corner, float size)
{
    float shown = clamp(size, 0.0, kWidestPoint);
    return position + (corner - 0.5) * float2(shown / screen.w, shown);
}

Output main(uint cornerNumber : SV_VertexID)
{
    uint vertexNumber = drawsPoints != 0u ? cornerNumber >> 2u : cornerNumber;
    for (uint i = 0u; i < 16u; ++i) {
        inputs[i] = readAttribute(i, vertexNumber);
    }

    for (int t = 0; t < kTemporaryCount; ++t) {
        temporaries[t] = float4(0, 0, 0, 0);
    }

    // What the outputs hold if the program does not write them.
    for (int o = 0; o < kOutputCount; ++o) {
        outputs[o] = float4(0, 0, 0, 0);
    }

    outputs[3] = float4(1, 1, 1, 1); // Diffuse.
    outputs[4] = float4(0, 0, 0, 1); // Specular.
    for (int s = 9; s <= 12; ++s) {
        outputs[s] = float4(0, 0, 0, 1); // Texture coordinates.
    }

    addressRegister = 0;

    runProgram();

    // The program leaves the position in pixels with depth from 0 to 1,
    // already divided by w. Multiplying back by w gives the GPU the clip-space
    // position it needs, so it can clip triangles that reach behind the camera
    // and keep textures and colours in perspective.
    float4 position = outputs[0];
    if (drawsPoints != 0u) {
        float2 corner = pointCorner(cornerNumber);
        position.xy = movedToCorner(position.xy, corner, outputs[6].x);
        outputs[12] = float4(corner, 0, 1); // Texture 3.
    }

    float w = wToMultiplyBy(position.w);
    float2 clip = float2((stretchedX(position.x, position.z, w) + screen.z) / screen.x * 2.0 - 1.0,
                         1.0 - position.y / screen.y * 2.0);

    Output output;
    output.position = float4(clip * w, position.z * w, w);
    output.diffuse = saturate(outputs[3]);
    output.specular = saturate(outputs[4]);
    output.texture0 = outputs[9] * float4(textureScaleU.x, textureScaleV.x, 1, 1);
    output.texture1 = outputs[10] * float4(textureScaleU.y, textureScaleV.y, 1, 1);
    output.texture2 = outputs[11] * float4(textureScaleU.z, textureScaleV.z, 1, 1);
    output.texture3 = outputs[12] * float4(textureScaleU.w, textureScaleV.w, 1, 1);
    output.fog = outputs[5];
    return output;
}

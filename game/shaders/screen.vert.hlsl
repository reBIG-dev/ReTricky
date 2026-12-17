// Vertex shader for everything ReTricky draws for the game.
//
// The vertices arrive already worked out on the processor, the way the Xbox
// graphics chip would have left them: x and y in pixels, z as depth from 0 to
// 1, and 1/w for perspective. This turns them into the GPU's clip space.

cbuffer Screen : register(b0, space1)
{
    float2 screenSize; // The game's picture size in pixels (640 x 480).
    float2 unused;
};

struct Input
{
    float4 position : TEXCOORD0; // x, y in pixels, z depth, 1/w.
    float4 colour : TEXCOORD1;   // Red, green, blue, alpha from 0 to 1.
    float2 texture0 : TEXCOORD2;
};

struct Output
{
    float4 colour : TEXCOORD0;
    float2 texture0 : TEXCOORD1;
    float4 position : SV_Position;
};

Output main(Input input)
{
    Output output;
    float2 clip = float2(input.position.x / screenSize.x * 2.0 - 1.0,
                         1.0 - input.position.y / screenSize.y * 2.0);

    // Multiplying everything by w (1 / rhw) gives the GPU back the w it needs
    // to interpolate colours and textures with the right perspective.
    float w = input.position.w > 0.0 ? 1.0 / input.position.w : 1.0;
    output.position = float4(clip * w, input.position.z * w, w);
    output.colour = input.colour;
    output.texture0 = input.texture0;
    return output;
}

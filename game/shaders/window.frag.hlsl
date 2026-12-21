// Pixel shader for showing the finished game picture in the window, through
// the game's gamma ramp. The Xbox applied the ramp as it sent the picture to
// the TV: each colour channel's brightness (0 to 255) is looked up in it. The
// game uses it to brighten the whole picture (see setGammaRamp in
// game/main/game_window.h).

Texture2D<float4> picture : register(t0, space2);
SamplerState pictureSampler : register(s0, space2);

cbuffer Gamma : register(b0, space3)
{
    // For each brightness drawn, the red, green and blue shown, from 0 to 1.
    float4 ramp[256];
};

struct Input
{
    float2 texture : TEXCOORD0;
};

float4 main(Input input) : SV_Target0
{
    float3 colour = saturate(picture.Sample(pictureSampler, input.texture).rgb);
    uint3 brightness = (uint3)round(colour * 255.0);
    return float4(ramp[brightness.r].r, ramp[brightness.g].g, ramp[brightness.b].b, 1.0);
}

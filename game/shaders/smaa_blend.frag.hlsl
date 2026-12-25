// Smooth edges (SMAA), step 3 of 3: blends each pixel with its neighbours by
// the weights worked out. See smaa.hlsli.

#define SMAA_PIXEL_SHADER 1
#include "smaa.hlsli"

Texture2D picture : register(t0, space2);
SamplerState pictureSampler : register(s0, space2);
Texture2D weights : register(t1, space2);
SamplerState weightsSampler : register(s1, space2);

struct Input
{
    float2 texture : TEXCOORD0;
    float4 offset : TEXCOORD1;
};

float4 main(Input input) : SV_Target0
{
    return SMAANeighborhoodBlendingPS(input.texture, input.offset, picture, pictureSampler,
                                      weights, weightsSampler);
}

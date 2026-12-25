// Smooth edges (SMAA), step 2 of 3: works out how much of each pixel's
// neighbours to blend in along the edges found, using SMAA's two lookup
// textures (area and search). See smaa.hlsli.

#define SMAA_PIXEL_SHADER 1
#include "smaa.hlsli"

Texture2D edges : register(t0, space2);
SamplerState edgesSampler : register(s0, space2);
Texture2D area : register(t1, space2);
SamplerState areaSampler : register(s1, space2);
Texture2D search : register(t2, space2);
SamplerState searchSampler : register(s2, space2);

struct Input
{
    float2 texture : TEXCOORD0;
    float2 pixel : TEXCOORD1;
    float4 offset0 : TEXCOORD2;
    float4 offset1 : TEXCOORD3;
    float4 offset2 : TEXCOORD4;
};

float4 main(Input input) : SV_Target0
{
    float4 offset[3] = {input.offset0, input.offset1, input.offset2};
    // No subsamples: the picture is drawn once a frame, without multisampling.
    return SMAABlendingWeightCalculationPS(input.texture, input.pixel, offset, edges, edgesSampler,
                                           area, areaSampler, search, searchSampler,
                                           float4(0.0, 0.0, 0.0, 0.0));
}

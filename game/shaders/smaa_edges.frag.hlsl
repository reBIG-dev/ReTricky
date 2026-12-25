// Smooth edges (SMAA), step 1 of 3: finds the edges in the picture by its
// brightness. Pixels without an edge are not drawn, so the edges texture is
// cleared first. See smaa.hlsli.

#define SMAA_PIXEL_SHADER 1
#include "smaa.hlsli"

Texture2D picture : register(t0, space2);
SamplerState pictureSampler : register(s0, space2);

struct Input
{
    float2 texture : TEXCOORD0;
    float4 offset0 : TEXCOORD1;
    float4 offset1 : TEXCOORD2;
    float4 offset2 : TEXCOORD3;
};

float4 main(Input input) : SV_Target0
{
    float4 offset[3] = {input.offset0, input.offset1, input.offset2};
    return float4(SMAALumaEdgeDetectionPS(input.texture, offset, picture, pictureSampler), 0.0,
                  0.0);
}

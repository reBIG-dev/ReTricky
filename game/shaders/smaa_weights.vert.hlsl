// Smooth edges (SMAA), step 2 of 3: works out how much of each pixel's
// neighbours to blend in along the edges found. See smaa.hlsli.

#define SMAA_VERTEX_SHADER 1
#include "smaa.hlsli"

struct Output
{
    float2 texture : TEXCOORD0;
    float2 pixel : TEXCOORD1;
    float4 offset0 : TEXCOORD2;
    float4 offset1 : TEXCOORD3;
    float4 offset2 : TEXCOORD4;
    float4 position : SV_Position;
};

Output main(uint vertex : SV_VertexID)
{
    float2 corner = fullScreenCorner(vertex);
    float2 pixel;
    float4 offset[3];
    SMAABlendingWeightCalculationVS(corner, pixel, offset);
    Output output;
    output.texture = corner;
    output.pixel = pixel;
    output.offset0 = offset[0];
    output.offset1 = offset[1];
    output.offset2 = offset[2];
    output.position = fullScreenPosition(corner);
    return output;
}

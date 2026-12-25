// Smooth edges (SMAA), step 3 of 3: blends each pixel with its neighbours by
// the weights worked out. See smaa.hlsli.

#define SMAA_VERTEX_SHADER 1
#include "smaa.hlsli"

struct Output
{
    float2 texture : TEXCOORD0;
    float4 offset : TEXCOORD1;
    float4 position : SV_Position;
};

Output main(uint vertex : SV_VertexID)
{
    float2 corner = fullScreenCorner(vertex);
    float4 offset;
    SMAANeighborhoodBlendingVS(corner, offset);
    Output output;
    output.texture = corner;
    output.offset = offset;
    output.position = fullScreenPosition(corner);
    return output;
}

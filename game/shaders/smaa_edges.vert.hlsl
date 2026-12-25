// Smooth edges (SMAA), step 1 of 3: finds the edges in the picture. See
// smaa.hlsli.

#define SMAA_VERTEX_SHADER 1
#include "smaa.hlsli"

struct Output
{
    float2 texture : TEXCOORD0;
    float4 offset0 : TEXCOORD1;
    float4 offset1 : TEXCOORD2;
    float4 offset2 : TEXCOORD3;
    float4 position : SV_Position;
};

Output main(uint vertex : SV_VertexID)
{
    float2 corner = fullScreenCorner(vertex);
    float4 offset[3];
    SMAAEdgeDetectionVS(corner, offset);
    Output output;
    output.texture = corner;
    output.offset0 = offset[0];
    output.offset1 = offset[1];
    output.offset2 = offset[2];
    output.position = fullScreenPosition(corner);
    return output;
}

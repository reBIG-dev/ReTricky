// Vertex shader for showing the finished game picture in the window: one
// triangle, larger than the screen, whose middle part covers the viewport. Its
// corners come from the vertex number alone, so no vertex buffer is needed.

struct Output
{
    float2 texture : TEXCOORD0; // Where in the game picture, 0 to 1.
    float4 position : SV_Position;
};

Output main(uint vertex : SV_VertexID)
{
    // Vertices 0, 1 and 2 give (0, 0), (2, 0) and (0, 2).
    float2 corner = float2((vertex << 1) & 2, vertex & 2);
    Output output;
    output.texture = corner;
    output.position = float4(corner.x * 2.0 - 1.0, 1.0 - corner.y * 2.0, 0.0, 1.0);
    return output;
}

// Pixel shader for the game's visibility tests: marks each pixel a test draw
// reaches, in a picture of its own, so ReTricky can count them (see
// "Visibility tests" in docs/graphics/direct3d-replacement.md).

float4 main() : SV_Target0
{
    return float4(1.0, 1.0, 1.0, 1.0);
}

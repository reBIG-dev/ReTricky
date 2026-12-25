// Soft shadows, step 2 of 2: darkens the picture by the blurred shadow
// factor. The picture is multiplied by this shader's alpha as it is drawn.

Texture2D<float4> factors : register(t0, space2);
SamplerState factorSampler : register(s0, space2);

struct Input
{
    float2 texture : TEXCOORD0;
};

float4 main(Input input) : SV_Target0
{
    float factor = factors.Sample(factorSampler, input.texture).r;
    // Most of the picture has no shadow and is left alone.
    if (factor > 1.0 - 0.5 / 255.0)
    {
        discard;
    }
    return float4(0.0, 0.0, 0.0, factor);
}

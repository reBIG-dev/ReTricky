// Soft shadows, step 1 of 2: blurs the shadow factor along one direction
// (drawn once across and once down), with a Gaussian curve. The first time
// it reads the shadow mask itself, which can be larger.

Texture2D<float4> factors : register(t0, space2);
SamplerState factorSampler : register(s0, space2);

cbuffer Blur : register(b0, space3)
{
    float2 step;  // One pixel along the blur's direction, in texture units.
    float spread; // The curve's standard deviation, in pixels.
    int reach;    // Pixels read on each side.
};

struct Input
{
    float2 texture : TEXCOORD0;
};

float4 main(Input input) : SV_Target0
{
    float sum = 0.0;
    float weights = 0.0;
    for (int offset = -reach; offset <= reach; ++offset)
    {
        float weight = exp(-(offset * offset) / (2.0 * spread * spread));
        sum += factors.Sample(factorSampler, input.texture + step * offset).r * weight;
        weights += weight;
    }

    float factor = sum / weights;
    return float4(factor, factor, factor, 1.0);
}

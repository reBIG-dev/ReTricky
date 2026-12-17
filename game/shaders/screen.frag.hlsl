// Pixel shader for everything ReTricky draws for the game, for now: the
// texture multiplied by the vertex colour. Untextured draws use a 1 x 1 white
// texture. The Xbox's register combiners (its pixel shaders) will be added
// here.

Texture2D<float4> texture0 : register(t0, space2);
SamplerState sampler0 : register(s0, space2);

struct Input
{
    float4 colour : TEXCOORD0;
    float2 texture0 : TEXCOORD1;
};

float4 main(Input input) : SV_Target0
{
    return input.colour * texture0.Sample(sampler0, input.texture0);
}

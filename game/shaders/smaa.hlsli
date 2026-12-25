// Shared by the six SMAA shaders (smaa_*.hlsl): sets up SMAA.hlsl
// (third_party/smaa) for SDL's GPU interface and includes it.
//
// SDL gives each texture a sampler of its own (t<n> and s<n>), so a texture
// in SMAA's functions comes with its sampler, named after it. SMAA asks for
// linear filtering and clamping on every sampler; its "point" reads are at
// the middle of a pixel, where linear filtering gives the same value.
//
// Before including this, a shader defines SMAA_VERTEX_SHADER or
// SMAA_PIXEL_SHADER.

#define SMAA_CUSTOM_SL 1
#define SMAA_PRESET_HIGH 1
#define SMAATexture2D(tex) Texture2D tex, SamplerState tex##Sampler
#define SMAATexturePass2D(tex) tex, tex##Sampler
#define SMAASampleLevelZero(tex, coord) tex.SampleLevel(tex##Sampler, coord, 0)
#define SMAASampleLevelZeroPoint(tex, coord) tex.SampleLevel(tex##Sampler, coord, 0)
#define SMAASampleLevelZeroOffset(tex, coord, offset) tex.SampleLevel(tex##Sampler, coord, 0, offset)
#define SMAASample(tex, coord) tex.SampleLevel(tex##Sampler, coord, 0)
#define SMAASamplePoint(tex, coord) tex.SampleLevel(tex##Sampler, coord, 0)
#define SMAASampleOffset(tex, coord, offset) tex.SampleLevel(tex##Sampler, coord, 0, offset)
#define SMAA_FLATTEN [flatten]
#define SMAA_BRANCH [branch]

// The picture's size: 1 / width, 1 / height, width, height (in pixels).
#if defined(SMAA_VERTEX_SHADER)
cbuffer Picture : register(b0, space1)
#else
cbuffer Picture : register(b0, space3)
#endif
{
    float4 pictureMetrics;
};
#define SMAA_RT_METRICS pictureMetrics

#if defined(SMAA_VERTEX_SHADER)
#define SMAA_INCLUDE_VS 1
#define SMAA_INCLUDE_PS 0
#else
#define SMAA_INCLUDE_VS 0
#define SMAA_INCLUDE_PS 1
#endif

#include "../../third_party/smaa/SMAA.hlsl"

// Where in the picture each corner of the full-screen triangle is (vertices
// 0, 1 and 2 give (0, 0), (2, 0) and (0, 2)), as in window.vert.hlsl.
float2 fullScreenCorner(uint vertex)
{
    return float2((vertex << 1) & 2, vertex & 2);
}

float4 fullScreenPosition(float2 corner)
{
    return float4(corner.x * 2.0 - 1.0, 1.0 - corner.y * 2.0, 0.0, 1.0);
}

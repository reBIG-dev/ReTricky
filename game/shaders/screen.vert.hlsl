// Vertex shader for everything ReTricky draws for the game.
//
// The vertices arrive already worked out on the processor, the way the Xbox
// graphics chip would have left them: x and y in pixels, z as depth from 0 to
// 1, and 1/w for perspective. This turns them into the GPU's clip space.

cbuffer Screen : register(b0, space1)
{
    float2 screenSize; // The picture's size in game pixels (640 x 480 at 4:3).
    float leftMargin;  // Game pixels left of the game's 640 x 480 (0 at 4:3).
    float sceneStretch; // How much to stretch the 3D scene (1 at 4:3).
};

struct Input
{
    float4 position : TEXCOORD0; // x, y in pixels, z depth, 1/w.
    float4 diffuse : TEXCOORD1;  // Red, green, blue, alpha from 0 to 1.
    float4 specular : TEXCOORD2;
    float4 texture0 : TEXCOORD3; // Texture coordinates u, v, r, q for stages 0 to 3.
    float4 texture1 : TEXCOORD4;
    float4 texture2 : TEXCOORD5;
    float4 texture3 : TEXCOORD6;
};

struct Output
{
    float4 diffuse : TEXCOORD0;
    float4 specular : TEXCOORD1;
    float4 texture0 : TEXCOORD2;
    float4 texture1 : TEXCOORD3;
    float4 texture2 : TEXCOORD4;
    float4 texture3 : TEXCOORD5;
    float4 fog : TEXCOORD6; // Unused: these draws have no fog.
    float4 position : SV_Position;
};

Output main(Input input)
{
    // Multiplying everything by w (1 / rhw) gives the GPU back the w it needs
    // to interpolate colours and textures with the right perspective.
    float w = input.position.w > 0.0 ? 1.0 / input.position.w : 1.0;

    // On wide screens the game squeezes its 3D scene into its 640 pixels (see
    // sceneStretch in game_window.h); this stretches it back out from the
    // middle. Menus and the HUD are drawn with w = 1 and keep their shape.
    float x = input.position.x;
    if (w != 1.0) {
        x = (x - 320.0) * sceneStretch + 320.0;
    }

    Output output;
    float2 clip = float2((x + leftMargin) / screenSize.x * 2.0 - 1.0,
                         1.0 - input.position.y / screenSize.y * 2.0);
    output.position = float4(clip * w, input.position.z * w, w);
    output.diffuse = input.diffuse;
    output.specular = input.specular;
    output.texture0 = input.texture0;
    output.texture1 = input.texture1;
    output.texture2 = input.texture2;
    output.texture3 = input.texture3;
    output.fog = float4(0, 0, 0, 0);
    return output;
}

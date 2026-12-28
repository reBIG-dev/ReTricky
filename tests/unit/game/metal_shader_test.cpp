// Checks how ReTricky's HLSL shaders are changed to Metal's language (metal_shader.h).
// Whether Metal takes them and draws the same needs a Mac: metal_drawing_test.cpp.

#include "metal_shader.h"

#include "combiner_shader.h"

#include "simple_test.h"

#include <array>
#include <cstdint>
#include <string>

namespace {

bool contains(const std::string& text, const std::string& part) {
    return text.find(part) != std::string::npos;
}

void changesAPixelShader() {
    const std::string metal =
        metal_shader::fromHlsl(combiner_shader::hlslShaderFor({}, false), false);
    CHECK(contains(metal, "fragment float4 main0(Input input [[stage_in]]"));
    CHECK(contains(metal, "float4 diffuse [[user(locn0)]];"));
    CHECK(contains(metal, "constant CombinersUniforms& uniforms [[buffer(0)]]"));
    CHECK(contains(metal, "texture2d<float> picture3 [[texture(3)]]"));
    CHECK(contains(metal, "return input.diffuse * t0;"));
}

void leavesNoHlslBehind() {
    std::array<std::uint32_t, combiner_shader::kDefinitionWords> definition{};
    definition[53] = 2;         // Two stages.
    definition[45] = 0x2 << 12; // Stage 0: a dot product.
    const std::string metal =
        metal_shader::fromHlsl(combiner_shader::hlslShaderFor(definition, true), false);
    CHECK(contains(metal, "splat(dot(a.rgb, b.rgb))"));
    CHECK(contains(metal, "discard_fragment();"));
    for (const char* hlsl : {"discard;", "cbuffer", "register(", "SV_", ").xxxx", "static const"}) {
        CHECK(!contains(metal, hlsl));
    }
}

void numbersTheVertexInputs() {
    const std::string metal = metal_shader::fromHlsl("struct Input\n"
                                                     "{\n"
                                                     "    float4 position : TEXCOORD0;\n"
                                                     "};\n"
                                                     "struct Output\n"
                                                     "{\n"
                                                     "    float4 colour : TEXCOORD0;\n"
                                                     "    float4 position : SV_Position;\n"
                                                     "};\n",
                                                     true);
    CHECK(contains(metal, "float4 position [[attribute(0)]];"));
    CHECK(contains(metal, "float4 colour [[user(locn0)]];"));
    CHECK(contains(metal, "float4 position [[position]];"));
}

} // namespace

int main() {
    RUN_TEST(changesAPixelShader);
    RUN_TEST(leavesNoHlslBehind);
    RUN_TEST(numbersTheVertexInputs);
    return simple_test::finish();
}

// Checks the HLSL written for a game pixel shader (combiner_shader.h).
// Whether the shaders give the right colours needs a GPU; these check what
// is written.

#include "combiner_shader.h"

#include "simple_test.h"

#include <array>
#include <cstdint>
#include <string>

namespace {

bool contains(const std::string& text, const std::string& part) {
    return text.find(part) != std::string::npos;
}

void noPixelShaderIsTextureTimesDiffuse() {
    const std::string shader = combiner_shader::hlslShaderFor({}, false);
    CHECK(contains(shader, "return input.diffuse * t0;"));
    CHECK(contains(shader, "float4 main(Input input) : SV_Target0"));
}

void writesOneBlockPerStage() {
    std::array<std::uint32_t, combiner_shader::kDefinitionWords> definition{};
    definition[53] = 2;    // Two stages.
    definition[45] = 0xC0; // Stage 0: A * B into R0.
    const std::string shader = combiner_shader::hlslShaderFor(definition, false);
    CHECK(contains(shader, "// Stage 0"));
    CHECK(contains(shader, "// Stage 1"));
    CHECK(!contains(shader, "// Stage 2"));
    CHECK(contains(shader, "r0.rgb = ab.rgb;"));
    CHECK(contains(shader, "return saturate(r0);")); // No final stage set.
}

void onlyTheAlphaTestThrowsPixelsAway() {
    std::array<std::uint32_t, combiner_shader::kDefinitionWords> definition{};
    CHECK(!contains(combiner_shader::hlslShaderFor(definition, false), "discard"));
    CHECK(contains(combiner_shader::hlslShaderFor(definition, true), "discard"));
    CHECK(!contains(combiner_shader::hlslShaderFor({}, false), "discard"));
}

void constantColoursAreNotPartOfTheShader() {
    CHECK(combiner_shader::isConstantWord(10));
    CHECK(combiner_shader::isConstantWord(25));
    CHECK(combiner_shader::isConstantWord(43));
    CHECK(combiner_shader::isConstantWord(44));
    CHECK(!combiner_shader::isConstantWord(9));
    CHECK(!combiner_shader::isConstantWord(26));
    CHECK(!combiner_shader::isConstantWord(53));
}

} // namespace

int main() {
    RUN_TEST(noPixelShaderIsTextureTimesDiffuse);
    RUN_TEST(writesOneBlockPerStage);
    RUN_TEST(onlyTheAlphaTestThrowsPixelsAway);
    RUN_TEST(constantColoursAreNotPartOfTheShader);
    return simple_test::finish();
}

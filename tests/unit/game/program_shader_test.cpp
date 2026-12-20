// Checks the HLSL written for a game vertex program (program_shader.h).
// Whether the shaders give the right numbers needs a GPU; these check what
// is written.

#include "program_shader.h"

#include "simple_test.h"

#include <cstdint>
#include <string>
#include <vector>

namespace {

// mul oPos, v0, c[0] then mov oD0, v3 (the last instruction), four words
// each as the draws hold them.
std::vector<std::uint32_t> twoInstructions() {
    return {
        0,
        (2u << 21) | (96u << 13) | (0u << 9) | 0x1B,
        (2u << 26) | (0x1Bu << 17) | (3u << 11),
        (0xFu << 12) | (1u << 11) | (0u << 3),
        0,
        (1u << 21) | (3u << 9) | 0x1B,
        (2u << 26),
        (0xFu << 12) | (1u << 11) | (3u << 3) | 1u,
    };
}

bool contains(const std::string& text, const std::string& part) {
    return text.find(part) != std::string::npos;
}

void writesOneBlockPerInstruction() {
    const std::string shader = vertex_program::hlslShaderFor(twoInstructions());
    CHECK(contains(shader, "Registers runProgram(uint vertexNumber)"));
    CHECK(contains(shader, "// Instruction 0"));
    CHECK(contains(shader, "// Instruction 1"));
    CHECK(!contains(shader, "// Instruction 2"));
    CHECK(contains(shader, "Output main("));
}

void readsOnlyTheInputsUsed() {
    const std::string shader = vertex_program::hlslShaderFor(twoInstructions());
    CHECK(contains(shader, "float4 v0 = readAttribute(0u, vertexNumber);"));
    CHECK(contains(shader, "float4 v3 = readAttribute(3u, vertexNumber);"));
    CHECK(!contains(shader, "float4 v1 = "));
}

void readsGivenFormatsTheFixedWay() {
    // Input 0: three floats (type 2); input 3: four bytes (type 0). Not
    // read: input 1.
    std::vector<std::uint32_t> formats(16, 0);
    formats[0] = (2u << 8) | 3u;
    formats[1] = (2u << 8) | 4u;
    formats[3] = (0u << 8) | 4u;
    const std::string shader = vertex_program::hlslShaderFor(twoInstructions(), formats);
    CHECK(contains(shader, "float4 v0 = readAttributeAs(0u, vertexNumber, 2u, 3u);"));
    CHECK(contains(shader, "float4 v3 = readAttributeAs(3u, vertexNumber, 0u, 4u);"));
    CHECK(!contains(shader, "float4 v1 = "));
}

void listsTheInputsRead() {
    CHECK(vertex_program::inputsRead(twoInstructions()) == ((1u << 0) | (1u << 3)));
}

void stopsAtTheLastInstruction() {
    std::vector<std::uint32_t> words = twoInstructions();
    const std::vector<std::uint32_t> extra(words.begin(), words.begin() + 4);
    words.insert(words.end(), extra.begin(), extra.end()); // After the last one: not run.
    CHECK(!contains(vertex_program::hlslShaderFor(words), "// Instruction 2"));
}

void writingConstantsGivesNoShader() {
    std::vector<std::uint32_t> words = twoInstructions();
    words[7] &= ~(1u << 11); // The second instruction writes a constant instead.
    CHECK(vertex_program::hlslShaderFor(words).empty());
}

} // namespace

int main() {
    RUN_TEST(writesOneBlockPerInstruction);
    RUN_TEST(readsOnlyTheInputsUsed);
    RUN_TEST(readsGivenFormatsTheFixedWay);
    RUN_TEST(listsTheInputsRead);
    RUN_TEST(stopsAtTheLastInstruction);
    RUN_TEST(writingConstantsGivesNoShader);
    return simple_test::finish();
}

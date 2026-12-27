// Checks that running a vertex program for a group of vertices gives the same
// results as running it for one vertex at a time.

#include "vertex_program.h"

#include "simple_test.h"

#include <cmath>
#include <cstdint>
#include <memory>
#include <random>
#include <vector>

using namespace vertex_program;

namespace {

// Chip commands holding a program of random instructions: a header for
// method 0x0B00, then four words per instruction.
std::vector<std::uint32_t> randomProgram(std::mt19937& random, int instructionCount) {
    std::vector<std::uint32_t> words;
    const std::uint32_t wordCount = static_cast<std::uint32_t>(instructionCount) * 4;
    words.push_back((wordCount << 18) | 0x0B00);

    for (int i = 0; i < instructionCount; ++i) {
        std::uint32_t word3 = static_cast<std::uint32_t>(random());
        word3 |= 1u << 11; // Outputs go to output registers, never constants.
        word3 &= ~1u;      // Not the last instruction...
        if (i == instructionCount - 1) {
            word3 |= 1u; // ...except the last one.
        }

        words.push_back(0);
        words.push_back(static_cast<std::uint32_t>(random()));
        words.push_back(static_cast<std::uint32_t>(random()));
        words.push_back(word3);
    }

    return words;
}

bool sameNumber(float a, float b) {
    if (std::isnan(a) || std::isnan(b)) {
        return std::isnan(a) && std::isnan(b);
    }
    if (std::isinf(a) || std::isinf(b)) {
        return a == b;
    }
    return std::fabs(a - b) <= 1e-4f * std::max(1.0f, std::fabs(a));
}

void groupMatchesOneVertexAtATime() {
    std::mt19937 random(12345);
    std::uniform_real_distribution<float> number(-2.0f, 2.0f);
    constexpr int kPrograms = 200;
    constexpr std::size_t kVertices = 37; // Not a whole group, on purpose.

    for (int p = 0; p < kPrograms; ++p) {
        const std::vector<std::uint32_t> words = randomProgram(random, 1 + p % 40);
        const Program program = Program::fromCommands(words);
        CHECK(!program.empty());
        CHECK(!program.writesConstants());

        Constants constants;
        for (Vector& constant : constants) {
            constant = {number(random), number(random), number(random), number(random)};
        }
        std::vector<Inputs> inputs(kVertices);
        auto groupInputs = std::make_unique<GroupInputs>();
        for (std::size_t v = 0; v < kVertices; ++v) {
            for (int i = 0; i < kInputCount; ++i) {
                Vector& input = inputs[v][static_cast<std::size_t>(i)];
                input = {number(random), number(random), number(random), number(random)};
                for (int component = 0; component < 4; ++component) {
                    (*groupInputs)[static_cast<std::size_t>(i)]
                        .components[static_cast<std::size_t>(component)][v] = input[component];
                }
            }
        }

        auto groupOutputs = std::make_unique<GroupOutputs>();
        *groupOutputs = {};
        program.runGroup(kVertices, *groupInputs, constants, *groupOutputs);

        for (std::size_t v = 0; v < kVertices; ++v) {
            Outputs outputs = {};
            Constants copy = constants;
            program.run(inputs[v], copy, outputs);
            for (int o = 0; o < kOutputCount; ++o) {
                for (int component = 0; component < 4; ++component) {
                    const float expected = outputs[static_cast<std::size_t>(o)][component];
                    const float actual = (*groupOutputs)[static_cast<std::size_t>(o)]
                                             .components[static_cast<std::size_t>(component)][v];
                    if (!sameNumber(actual, expected)) {
                        std::fprintf(stderr,
                                     "program %d vertex %zu output %d.%d: %g, expected %g\n", p, v,
                                     o, component, static_cast<double>(actual),
                                     static_cast<double>(expected));
                    }

                    CHECK(sameNumber(actual, expected));
                }
            }
        }
    }
}

} // namespace

int main() {
    RUN_TEST(groupMatchesOneVertexAtATime);
    return simple_test::finish();
}

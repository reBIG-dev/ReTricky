// ReTricky's own HLSL shaders in Metal's language. See metal_shader.h.
//
// In HLSL, every function can use the shader's textures, samplers, buffer and
// uniforms. In Metal only the entry point gets them. So the shader's functions become
// members of a struct, Shader, that holds all of those, and the entry point makes one
// and calls its run function, which is main in the HLSL.
//
// What changes, line by line:
//   cbuffer         a struct of its own; each uniform's name then stands for that
//                   member of it (#define), so the functions keep their text
//   resources       members of Shader (Texture2D, SamplerState, ByteAddressBuffer)
//   static const    constant, before the struct
//   : TEXCOORDn     [[user(locnn)]] or, for vertices from a buffer, [[attribute(n)]]
//   discard         discard_fragment()
//   (number).xxxx   splat(number): in Metal only vectors have components to pick
// The functions HLSL has and Metal does not are in kStart.

#include "metal_shader.h"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <sstream>
#include <string_view>
#include <vector>

namespace metal_shader {

namespace {

constexpr const char* kStart = R"(#include <metal_stdlib>
using namespace metal;

inline float asfloat(uint bits) { return as_type<float>(bits); }
inline float4 asfloat(uint4 bits) { return as_type<float4>(bits); }
inline uint asuint(float number) { return as_type<uint>(number); }
inline float4 splat(float number) { return float4(number); }
inline uint4 splat(uint number) { return uint4(number); }

// HLSL's round goes to the even number halfway, which is rint in Metal.
#define round rint

struct ByteAddressBuffer
{
    const device uint* words;
    uint Load(uint address) const { return words[address >> 2]; }
    uint4 Load4(uint address) const
    {
        uint first = address >> 2;
        return uint4(words[first], words[first + 1], words[first + 2], words[first + 3]);
    }
};

struct Texture
{
    texture2d<float> picture;
    float4 Sample(sampler how, float2 place) const { return picture.sample(how, place); }
};
)";

bool startsWith(std::string_view text, std::string_view start) {
    return text.substr(0, start.size()) == start;
}

bool isNameLetter(char letter) {
    return std::isalnum(static_cast<unsigned char>(letter)) != 0 || letter == '_';
}

void replaceAll(std::string& text, std::string_view from, std::string_view to) {
    for (std::size_t at = text.find(from); at != std::string::npos;
         at = text.find(from, at + to.size())) {
        text.replace(at, from.size(), to);
    }
}

// The name declared on a line: "texture0" in "Texture2D<float4> texture0 : ...", or
// "constant0" in "float4 constant0[8];".
std::string declaredName(const std::string& line) {
    std::size_t end = line.find_first_of(":;[");
    while (end > 0 && !isNameLetter(line[end - 1])) {
        --end;
    }
    std::size_t start = end;
    while (start > 0 && isNameLetter(line[start - 1])) {
        --start;
    }
    return line.substr(start, end - start);
}

// Where the bracket that closes at `closing` was opened.
std::size_t openingBracket(const std::string& text, std::size_t closing) {
    int depth = 0;
    for (std::size_t at = closing + 1; at-- > 0;) {
        if (text[at] == ')') {
            ++depth;
        } else if (text[at] == '(' && --depth == 0) {
            return at;
        }
    }
    return std::string::npos;
}

// "(number).xxxx" and "dot(a, b).xxxx" become splat(...). Other functions with .xxxx
// behind them, such as readConstant, give vectors, for which Metal has it too.
void splatNumbers(std::string& line) {
    constexpr std::string_view kSplat = ".xxxx";
    std::size_t at = line.find(").xxxx");
    while (at != std::string::npos) {
        const std::size_t open = openingBracket(line, at);
        std::size_t start = open;
        while (start != std::string::npos && start > 0 && isNameLetter(line[start - 1])) {
            --start;
        }

        std::size_t next = at + 1;
        if (open != std::string::npos) {
            const std::string function = line.substr(start, open - start);
            if (function.empty() || function == "dot") {
                line.erase(at + 1, kSplat.size());
                line.insert(at + 1, ")");
                line.insert(start, "splat(");
            }
        }
        next = std::max(next, at + 1);
        at = line.find(").xxxx", next);
    }
}

// ": TEXCOORD3;" becomes "[[user(locn3)]];", and ": SV_Position;" "[[position]];".
void changeSemantic(std::string& line, bool isVertexInput) {
    constexpr std::string_view kNumbered = " : TEXCOORD";
    const std::size_t numbered = line.find(kNumbered);
    if (numbered != std::string::npos) {
        const std::size_t digits = numbered + kNumbered.size();
        const std::size_t end = line.find(';', digits);
        const std::string number = line.substr(digits, end - digits);
        line.replace(numbered, end - numbered,
                     isVertexInput ? " [[attribute(" + number + ")]]"
                                   : " [[user(locn" + number + ")]]");
    }
    replaceAll(line, " : SV_Position;", " [[position]];");
}

// What the entry point hands on to the shader's functions.
struct Resources {
    std::string uniforms; // The cbuffer's name, or empty without one.
    std::vector<std::string> textures;
    std::vector<std::string> samplers;
    std::string buffer;
};

std::string entryPoint(const Resources& resources, bool isVertexShader, bool hasInput) {
    std::vector<std::string> parameters;
    std::string filling;
    if (hasInput) {
        parameters.push_back("Input input [[stage_in]]");
    } else {
        parameters.push_back("uint cornerNumber [[vertex_id]]");
    }

    // SDL's Metal driver numbers the uniforms first and the other buffers after them.
    int buffers = 0;
    if (!resources.uniforms.empty()) {
        parameters.push_back("constant " + resources.uniforms + "& uniforms [[buffer(" +
                             std::to_string(buffers++) + ")]]");
        filling += "uniforms, ";
    }

    if (!resources.buffer.empty()) {
        parameters.push_back("const device uint* words [[buffer(" + std::to_string(buffers++) +
                             ")]]");
        filling += "{words}, ";
    }

    for (std::size_t i = 0; i < resources.textures.size(); ++i) {
        const std::string number = std::to_string(i);
        parameters.push_back("texture2d<float> picture" + number + " [[texture(" + number + ")]]");
        filling += "{picture" + number + "}, ";
    }

    for (std::size_t i = 0; i < resources.samplers.size(); ++i) {
        const std::string number = std::to_string(i);
        parameters.push_back("sampler how" + number + " [[sampler(" + number + ")]]");
        filling += "how" + number + ", ";
    }

    std::string text = isVertexShader ? "\nvertex Output " : "\nfragment float4 ";
    text += std::string(kEntryPoint) + "(";
    for (std::size_t i = 0; i < parameters.size(); ++i) {
        text += (i == 0 ? "" : ", ") + parameters[i];
    }

    text += ")\n{\n    Shader shader = {" + filling + "};\n";
    text +=
        std::string("    return shader.run(") + (hasInput ? "input" : "cornerNumber") + ");\n}\n";
    return text;
}

} // namespace

std::string fromHlsl(const std::string& hlsl, bool isVertexShader) {
    // Where the lines being read belong.
    enum class Part { kFunctions, kUniforms, kStruct };
    Part part = Part::kFunctions;
    bool isVertexInput = false; // In a struct: the one with a vertex's numbers.
    bool hasInput = false;

    Resources resources;
    std::string before;   // Before the struct Shader: structs and constants.
    std::string names;    // The #defines for the uniforms.
    std::string members;  // The struct's resources, in the order of entryPoint.
    std::string textures; // Those of them that come later in that order.
    std::string samplers;
    std::string functions;

    std::istringstream lines(hlsl);
    std::string line;
    while (std::getline(lines, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }

        if (part == Part::kUniforms) {
            if (startsWith(line, "    ")) {
                const std::string name = declaredName(line);
                names += "#define " + name + " (uniforms." + name + ")\n";
            }

            before += line + "\n";
            part = line == "};" ? Part::kFunctions : part;
        } else if (part == Part::kStruct) {
            changeSemantic(line, isVertexInput);
            before += line + "\n";
            part = line == "};" ? Part::kFunctions : part;
        } else if (startsWith(line, "cbuffer ")) {
            constexpr std::size_t kNameStart = 8;
            const std::size_t end = line.find(' ', kNameStart);
            resources.uniforms = line.substr(kNameStart, end - kNameStart) + "Uniforms";
            before += "\nstruct " + resources.uniforms + "\n";
            members = "    constant " + resources.uniforms + "& uniforms;\n" + members;
            part = Part::kUniforms;
        } else if (startsWith(line, "struct ")) {
            const bool isInput = line == "struct Input";
            hasInput = hasInput || isInput;
            isVertexInput = isInput && isVertexShader;
            before += "\n" + line + "\n";
            part = Part::kStruct;
        } else if (startsWith(line, "static const ")) {
            before += "constant " + line.substr(std::string_view("static const ").size()) + "\n";
        } else if (startsWith(line, "Texture2D")) {
            resources.textures.push_back(declaredName(line));
            textures += "    Texture " + resources.textures.back() + ";\n";
        } else if (startsWith(line, "SamplerState ")) {
            resources.samplers.push_back(declaredName(line));
            samplers += "    sampler " + resources.samplers.back() + ";\n";
        } else if (startsWith(line, "ByteAddressBuffer ")) {
            resources.buffer = declaredName(line);
            members += "    ByteAddressBuffer " + resources.buffer + ";\n";
        } else {
            replaceAll(line, "Output main(uint cornerNumber : SV_VertexID)",
                       "Output run(uint cornerNumber)");
            replaceAll(line, "Output main(Input input)", "Output run(Input input)");
            replaceAll(line, "float4 main(Input input) : SV_Target0", "float4 run(Input input)");
            replaceAll(line, "discard;", "discard_fragment();");
            splatNumbers(line);
            functions += line + "\n";
        }
    }

    return kStart + before + "\n" + names + "\nstruct Shader\n{\n" + members + textures + samplers +
           functions + "};\n" + entryPoint(resources, isVertexShader, hasInput);
}

} // namespace metal_shader

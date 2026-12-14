// Facts about this build of ReTricky: version, platform and compiler.
// Shown in the launcher's About page and written into bug reports.
#pragma once

#include <string>
#include <string_view>

namespace retricky::core {

struct Version {
    int major = 0;
    int minor = 0;
    int patch = 0;
};

// The ReTricky version this binary was built from.
Version version();

// The same version as text, for example "0.1.0".
std::string_view versionString();

// The operating system this binary was built for: "Windows", "Linux" or "macOS".
std::string_view platformName();

// The CPU architecture: "x86_64", "arm64" or "unknown".
std::string_view architectureName();

// The compiler and its version, for example "GCC 13.2.0".
std::string compilerDescription();

// One line with everything above, for logs and bug reports.
// Example: "ReTricky 0.1.0 (Windows x86_64, MSVC 19.40)"
std::string summary();

} // namespace retricky::core

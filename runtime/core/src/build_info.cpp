#include "retricky/core/build_info.h"

#include "retricky/core/version.h"

#include <string>

namespace retricky::core {

Version version() {
    return Version{RETRICKY_VERSION_MAJOR, RETRICKY_VERSION_MINOR, RETRICKY_VERSION_PATCH};
}

std::string_view versionString() {
    return RETRICKY_VERSION_STRING;
}

std::string_view platformName() {
#if defined(_WIN32)
    return "Windows";
#elif defined(__APPLE__)
    return "macOS";
#elif defined(__linux__)
    return "Linux";
#else
#error "ReTricky supports Windows, Linux and macOS only."
#endif
}

std::string_view architectureName() {
#if defined(_M_X64) || defined(__x86_64__)
    return "x86_64";
#elif defined(_M_ARM64) || defined(__aarch64__)
    return "arm64";
#else
    return "unknown";
#endif
}

std::string compilerDescription() {
#if defined(__clang__)
    return "Clang " + std::to_string(__clang_major__) + "." + std::to_string(__clang_minor__) +
           "." + std::to_string(__clang_patchlevel__);
#elif defined(_MSC_VER)
    return "MSVC " + std::to_string(_MSC_VER / 100) + "." + std::to_string(_MSC_VER % 100);
#elif defined(__GNUC__)
    return "GCC " + std::to_string(__GNUC__) + "." + std::to_string(__GNUC_MINOR__) + "." +
           std::to_string(__GNUC_PATCHLEVEL__);
#else
    return "unknown compiler";
#endif
}

std::string summary() {
    std::string text = "ReTricky ";
    text += versionString();
    text += " (";
    text += platformName();
    text += " ";
    text += architectureName();
    text += ", ";
    text += compilerDescription();
    text += ")";
    return text;
}

} // namespace retricky::core

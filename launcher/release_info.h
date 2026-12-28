// Reads what GitHub says about ReTricky's latest release (see updater.h).
#pragma once

#include "retricky/core/build_info.h"

#include <cstdint>
#include <optional>
#include <string>

namespace retricky::launcher {

// The zip of a release for one system.
struct ReleaseDownload {
    std::string name;
    std::string address;
    std::string sha256; // In lower case.
    std::uint64_t size = 0;
};

struct Release {
    core::Version version;
    std::string name;                        // Such as "ReTricky 1.0".
    std::string page;                        // Its address on GitHub.
    std::string published;                   // When, such as "2026-12-28T23:06:22Z".
    std::string notes;                       // In Markdown (see release_notes.h).
    std::optional<ReleaseDownload> download; // Nothing if it has none for this system.
};

// Reads a release's tag: "v1.1", "v2.0" or "v1.1.2", with or without the v.
// Nothing if it is anything else, such as "v2.0-beta".
std::optional<core::Version> parseVersion(const std::string& tag);

// The version as players see it: "1.1", or "1.1.2" if it has a third number.
std::string versionText(const core::Version& version);

// Whether a is a later version than b. Each number counts on its own, so 1.10
// is later than 1.9.
bool isNewer(const core::Version& a, const core::Version& b);

// Reads GitHub's answer about a release (JSON). systemName is "windows", "linux"
// or "macos": the download is the .zip with that in its name. Nothing if the
// answer is not about a release, or its tag is not a version.
std::optional<Release> readRelease(const std::string& json, const std::string& systemName);

} // namespace retricky::launcher

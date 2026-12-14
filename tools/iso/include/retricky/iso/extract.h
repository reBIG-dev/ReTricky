// Copies every file from a disc image into a folder, and checks them later.
//
// Extraction also writes "manifest.sha256" into the folder. Each line holds a
// file's SHA-256 and its path, in the same format as the `sha256sum` tool, so
// the folder can also be checked by hand with `sha256sum -c manifest.sha256`.
#pragma once

#include "retricky/iso/disc_image.h"

#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace retricky::iso {

inline constexpr const char* kManifestFileName = "manifest.sha256";

struct ExtractProgress {
    std::uint64_t bytesDone = 0;
    std::uint64_t bytesTotal = 0;
    std::string currentFile;
};

using ProgressCallback = std::function<void(const ExtractProgress&)>;

// Extracts all files into `destination`, which is created if needed.
// Throws DiscError on any read or write failure; a failed extraction must not be used.
void extractAll(DiscImage& image, const std::filesystem::path& destination,
                const ProgressCallback& progress = {});

struct VerifyProblem {
    std::string path;
    std::string reason; // "missing", "changed" or "unreadable"
};

// Re-hashes every file listed in the folder's manifest.
// Returns the files that are missing or differ; an empty list means all is well.
// Throws DiscError if the manifest itself is missing or malformed.
std::vector<VerifyProblem> verifyExtracted(const std::filesystem::path& folder);

} // namespace retricky::iso

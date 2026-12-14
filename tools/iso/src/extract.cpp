#include "retricky/iso/extract.h"

#include "retricky/core/sha256.h"

#include <fstream>
#include <sstream>

namespace retricky::iso {

namespace {

// Rejects paths that could write outside the destination folder.
bool isSafeRelativePath(const std::string& path) {
    if (path.empty() || path.front() == '/' || path.front() == '\\' ||
        path.find(':') != std::string::npos) {
        return false;
    }
    std::stringstream parts(path);
    std::string part;
    while (std::getline(parts, part, '/')) {
        if (part.empty() || part == "." || part == ".." || part.find('\\') != std::string::npos) {
            return false;
        }
    }
    return true;
}

std::string hashFile(const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        return {};
    }
    core::Sha256 hasher;
    std::vector<char> buffer(1 << 20);
    while (input) {
        input.read(buffer.data(), static_cast<std::streamsize>(buffer.size()));
        hasher.update(buffer.data(), static_cast<std::size_t>(input.gcount()));
    }
    return core::Sha256::toHex(hasher.finish());
}

} // namespace

void extractAll(DiscImage& image, const std::filesystem::path& destination,
                const ProgressCallback& progress) {
    ExtractProgress status;
    for (const DiscFile& file : image.files()) {
        if (!file.isDirectory) {
            status.bytesTotal += file.size;
        }
    }

    std::filesystem::create_directories(destination);
    std::ofstream manifest(destination / kManifestFileName, std::ios::binary);
    if (!manifest) {
        throw DiscError("Cannot write the manifest in " + destination.string());
    }

    for (const DiscFile& file : image.files()) {
        if (!isSafeRelativePath(file.path)) {
            throw DiscError("The disc contains an unsafe file name: " + file.path);
        }
        const std::filesystem::path target = destination / std::filesystem::path(file.path);

        if (file.isDirectory) {
            std::filesystem::create_directories(target);
            continue;
        }

        std::filesystem::create_directories(target.parent_path());
        std::ofstream output(target, std::ios::binary);
        if (!output) {
            throw DiscError("Cannot create " + target.string());
        }

        status.currentFile = file.path;
        core::Sha256 hasher;
        image.readFile(file, [&](const char* data, std::size_t size) {
            output.write(data, static_cast<std::streamsize>(size));
            hasher.update(data, size);
            status.bytesDone += size;
            if (progress) {
                progress(status);
            }
        });
        output.close();
        if (!output) {
            throw DiscError("Writing " + target.string() + " failed; the disk may be full");
        }

        manifest << core::Sha256::toHex(hasher.finish()) << "  " << file.path << "\n";
    }

    manifest.close();
    if (!manifest) {
        throw DiscError("Writing the manifest in " + destination.string() + " failed");
    }
}

std::vector<VerifyProblem> verifyExtracted(const std::filesystem::path& folder) {
    std::ifstream manifest(folder / kManifestFileName, std::ios::binary);
    if (!manifest) {
        throw DiscError("No " + std::string(kManifestFileName) + " in " + folder.string() +
                        "; the game files need to be extracted again");
    }

    std::vector<VerifyProblem> problems;
    std::string line;
    int lineNumber = 0;
    while (std::getline(manifest, line)) {
        ++lineNumber;
        if (line.empty()) {
            continue;
        }
        // Format: 64 hex characters, two spaces, path.
        if (line.size() < 67 || line[64] != ' ' || line[65] != ' ') {
            throw DiscError("Line " + std::to_string(lineNumber) + " of the manifest is malformed");
        }
        const std::string expectedHash = line.substr(0, 64);
        const std::string path = line.substr(66);
        if (!isSafeRelativePath(path)) {
            throw DiscError("The manifest contains an unsafe file name: " + path);
        }

        const std::filesystem::path file = folder / std::filesystem::path(path);
        if (!std::filesystem::exists(file)) {
            problems.push_back({path, "missing"});
            continue;
        }
        const std::string actualHash = hashFile(file);
        if (actualHash.empty()) {
            problems.push_back({path, "unreadable"});
        } else if (actualHash != expectedHash) {
            problems.push_back({path, "changed"});
        }
    }
    return problems;
}

} // namespace retricky::iso

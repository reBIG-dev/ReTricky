#include "retricky/kernel/file_system.h"

#include <algorithm>
#include <fstream>
#include <system_error>
#include <vector>

namespace retricky::kernel {

namespace {

// Symbolic links can point to other links. More than this many steps means a loop.
constexpr int kMaxLinkSteps = 8;

// The number of hard-disk partitions on the Xbox: 1 is saves, 2 the system
// files, 3 to 5 cache space.
constexpr int kHardDiskPartitions = 5;

// Partition 0 on the console is 512 KiB.
constexpr std::uintmax_t kPartition0Size = 0x80000;

// If path starts with prefix (ignoring case) followed by the end of the path or
// a backslash, returns the rest of the path after the prefix.
std::optional<std::string_view> afterPrefix(std::string_view path, std::string_view prefix) {
    if (path.size() < prefix.size() || toLowerAscii(path.substr(0, prefix.size())) != prefix) {
        return std::nullopt;
    }
    const std::string_view rest = path.substr(prefix.size());
    if (!rest.empty() && rest.front() != '\\') {
        return std::nullopt;
    }
    return rest;
}

// Splits "\a\b\c" into {"a", "b", "c"}, dropping empty parts and "." and
// resolving "..".
std::vector<std::string> splitPath(std::string_view path) {
    std::vector<std::string> parts;

    std::size_t start = 0;
    while (start <= path.size()) {
        std::size_t end = path.find('\\', start);
        if (end == std::string_view::npos) {
            end = path.size();
        }

        const std::string_view part = path.substr(start, end - start);
        if (part == "..") {
            if (!parts.empty()) {
                parts.pop_back();
            }
        } else if (!part.empty() && part != ".") {
            parts.emplace_back(part);
        }

        start = end + 1;
    }

    return parts;
}

// What a replaced file is kept under: its device and the names after it.
std::string replacementKey(const std::string& device, const std::vector<std::string>& names) {
    std::string key = device;
    for (const std::string& name : names) {
        key += "\\" + toLowerAscii(name);
    }
    return key;
}

} // namespace

std::string toLowerAscii(std::string_view text) {
    std::string lower(text);
    for (char& c : lower) {
        if (c >= 'A' && c <= 'Z') {
            c = static_cast<char>(c - 'A' + 'a');
        }
    }
    return lower;
}

bool matchesWildcard(std::string_view name, std::string_view pattern) {
    if (pattern.empty()) {
        return true;
    }
    const std::string lowerName = toLowerAscii(name);
    const std::string lowerPattern = toLowerAscii(pattern);

    // Classic matching with backtracking to the last '*'.
    std::size_t n = 0;
    std::size_t p = 0;
    std::size_t starPattern = std::string::npos;
    std::size_t starName = 0;
    while (n < lowerName.size()) {
        if (p < lowerPattern.size() &&
            (lowerPattern[p] == '?' || lowerPattern[p] == lowerName[n])) {
            ++n;
            ++p;
        } else if (p < lowerPattern.size() && lowerPattern[p] == '*') {
            starPattern = p++;
            starName = n;
        } else if (starPattern != std::string::npos) {
            p = starPattern + 1;
            n = ++starName;
        } else {
            return false;
        }
    }

    while (p < lowerPattern.size() && lowerPattern[p] == '*') {
        ++p;
    }

    return p == lowerPattern.size();
}

std::optional<std::filesystem::path> findIgnoringCase(const std::filesystem::path& folder,
                                                      std::string_view name) {
    // Reading the folder (rather than just trying the name) also gives the
    // name as stored on the host, on hosts that ignore case themselves.
    std::error_code error;
    const std::string wanted = toLowerAscii(name);
    std::optional<std::filesystem::path> found;

    for (const auto& entry : std::filesystem::directory_iterator(folder, error)) {
        const std::string entryName = entry.path().filename().string();
        if (entryName == name) {
            return entry.path();
        }

        if (!found && toLowerAscii(entryName) == wanted) {
            found = entry.path();
        }
    }

    return found;
}

void FileSystem::mount(const std::filesystem::path& gameData,
                       const std::filesystem::path& userData) {
    addDevice("\\Device\\CdRom0", gameData, true);
    for (int partition = 1; partition <= kHardDiskPartitions; ++partition) {
        const std::string name = "partition" + std::to_string(partition);
        const std::filesystem::path folder = userData / "harddisk" / name;
        std::filesystem::create_directories(folder);
        addDevice("\\Device\\Harddisk0\\Partition" + std::to_string(partition), folder, false);
    }
    const std::filesystem::path partition0 = userData / "harddisk" / "partition0.bin";
    if (!std::filesystem::exists(partition0)) {
        std::ofstream(partition0, std::ios::binary); // Starts as zeros, like a new disk.
        std::filesystem::resize_file(partition0, kPartition0Size);
    }
    addRawDevice("\\Device\\Harddisk0\\Partition0", partition0);

    // The kernel links D: to the disc the game was started from.
    createSymbolicLink("\\??\\D:", "\\Device\\CdRom0");
}

void FileSystem::addDevice(std::string_view devicePath, const std::filesystem::path& folder,
                           bool readOnly) {
    devices_[toLowerAscii(devicePath)] = Device{folder, readOnly};
}

void FileSystem::addRawDevice(std::string_view devicePath, const std::filesystem::path& file) {
    devices_[toLowerAscii(devicePath)] = Device{file, false, true};
}

void FileSystem::createSymbolicLink(std::string_view linkName, std::string_view target) {
    symbolicLinks_[toLowerAscii(linkName)] = std::string(target);
}

bool FileSystem::deleteSymbolicLink(std::string_view linkName) {
    return symbolicLinks_.erase(toLowerAscii(linkName)) > 0;
}

std::optional<std::string> FileSystem::symbolicLinkTarget(std::string_view linkName) const {
    const auto found = symbolicLinks_.find(toLowerAscii(linkName));
    if (found == symbolicLinks_.end()) {
        return std::nullopt;
    }
    return found->second;
}

FileSystem::Place FileSystem::findPlace(std::string_view guestPath) const {
    std::string path(guestPath);
    std::replace(path.begin(), path.end(), '/', '\\');

    // Follow symbolic links at the start of the path.
    for (int step = 0; step < kMaxLinkSteps; ++step) {
        bool followed = false;
        for (const auto& [link, target] : symbolicLinks_) {
            if (const auto rest = afterPrefix(path, link)) {
                path = target + std::string(*rest);
                followed = true;
                break;
            }
        }
        if (!followed) {
            break;
        }
    }

    // Find the device, preferring the longest match.
    Place place;
    for (const auto& entry : devices_) {
        if (const auto after = afterPrefix(path, entry.first)) {
            if (place.device == nullptr || entry.first.size() > place.device->first.size()) {
                place.device = &entry;
                place.rest = *after;
            }
        }
    }

    return place;
}

void FileSystem::replaceFile(std::string_view guestPath, const std::filesystem::path& file) {
    const Place place = findPlace(guestPath);
    if (place.device != nullptr) {
        replacements_[replacementKey(place.device->first, splitPath(place.rest))] = file;
    }
}

void FileSystem::removeReplacement(std::string_view guestPath) {
    const Place place = findPlace(guestPath);
    if (place.device != nullptr) {
        replacements_.erase(replacementKey(place.device->first, splitPath(place.rest)));
    }
}

std::optional<ResolvedPath> FileSystem::resolve(std::string_view guestPath) const {
    const auto [device, rest] = findPlace(guestPath);
    if (device == nullptr) {
        return std::nullopt;
    }

    ResolvedPath resolved;
    resolved.devicePath = device->first;
    resolved.readOnly = device->second.readOnly;
    resolved.hostPath = device->second.folder;

    if (device->second.isRaw) {
        if (!rest.empty()) {
            return std::nullopt; // A raw device has no files in it.
        }
        resolved.isRawDevice = true;
        return resolved;
    }

    const std::vector<std::string> parts = splitPath(rest);
    resolved.isDeviceRoot = parts.empty() && rest.empty();
    if (const auto replacement = replacements_.find(replacementKey(device->first, parts));
        replacement != replacements_.end()) {
        resolved.hostPath = replacement->second;
        return resolved;
    }

    bool parentExists = true;
    for (const std::string& part : parts) {
        std::optional<std::filesystem::path> existing;
        if (parentExists) {
            existing = findIgnoringCase(resolved.hostPath, part);
        }
        if (existing) {
            resolved.hostPath = *existing;
        } else {
            resolved.hostPath /= std::filesystem::path(part);
            parentExists = false;
        }
    }
    return resolved;
}

} // namespace retricky::kernel

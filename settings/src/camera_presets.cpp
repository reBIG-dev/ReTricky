#include "retricky/settings/camera_presets.h"

#include "retricky/core/log.h"
#include "retricky/core/settings_file.h"
#include "retricky/modding/mod_choices.h"
#include "retricky/modding/mod_texts.h"
#include "retricky/modding/ui_mods.h"
#include "retricky/settings/game_settings.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <system_error>

namespace retricky::settings {

namespace {

using mod_texts::utf8;

constexpr std::size_t kLongestPresetName = 40;
constexpr std::string_view kCameraSection = "camera";

// Room for thousands of cameras. Anything larger is no preset.
constexpr std::uintmax_t kLargestFile = 1024 * 1024;

// A number a camera can have, and the least and most it can be.
struct NumberSetting {
    const char* name;
    float least;
    float most;
    std::optional<float> PresetCamera::*field;
};

constexpr std::array kNumbers = {
    NumberSetting{"distance", 30, 5000, &PresetCamera::distance},
    NumberSetting{"distance_with_boost", 0, 1000, &PresetCamera::distanceWithBoost},
    NumberSetting{"height", -500, 2000, &PresetCamera::height},
    NumberSetting{"angle", -30, 89, &PresetCamera::angle},
    NumberSetting{"direction", -180, 180, &PresetCamera::direction},
    NumberSetting{"look_height", -500, 2000, &PresetCamera::lookHeight},
    NumberSetting{"tilt", -60, 60, &PresetCamera::tilt},
    NumberSetting{"field_of_view", 20, 130, &PresetCamera::fieldOfView},
    NumberSetting{"turn_smoothing", 1, 100, &PresetCamera::turnSmoothing},
    NumberSetting{"aim_smoothing", 1, 100, &PresetCamera::aimSmoothing},
};

constexpr std::array<const char*, kGameCameras> kGameCameraNames = {"near", "medium", "far",
                                                                    "overhead"};

bool isPresetFile(const std::filesystem::path& file) {
    std::string extension = utf8(file.extension());
    std::transform(extension.begin(), extension.end(), extension.begin(),
                   [](unsigned char letter) { return static_cast<char>(std::tolower(letter)); });
    return extension == ".toml";
}

// Whether a name can be shown as it is. The game's own text functions give "%" and "~" a
// meaning, and the menus' screens "<", "&" and the like.
bool canBeShown(std::string_view name) {
    constexpr std::string_view kSigns = " .,:!?'()+-_/#*=";
    return std::all_of(name.begin(), name.end(), [&](char letter) {
        return (letter >= 'a' && letter <= 'z') || (letter >= 'A' && letter <= 'Z') ||
               (letter >= '0' && letter <= '9') || kSigns.find(letter) != std::string_view::npos;
    });
}

// Reads a name. Returns what is wrong with it, or nothing.
std::string readName(const core::SettingsFile& file, const std::string& setting,
                     std::size_t longest, std::string& name) {
    name = file.text(setting).value_or("");
    if (name.find_first_not_of(' ') == std::string::npos) {
        return setting + " is missing";
    }
    if (name.size() > longest) {
        return setting + " is longer than " + std::to_string(longest) + " letters";
    }
    if (!canBeShown(name)) {
        return setting + " can only have the letters A to Z, numbers and simple signs";
    }
    return {};
}

// Reads one camera. Returns what is wrong with it, or nothing.
std::string readCamera(const core::SettingsFile& file, const std::string& section,
                       PresetCamera& camera) {
    std::string problem = readName(file, section + ".name", kLongestCameraName, camera.name);
    if (!problem.empty()) {
        return problem;
    }

    if (const auto start = file.text(section + ".start_from")) {
        const auto found = std::find(kGameCameraNames.begin(), kGameCameraNames.end(), *start);
        if (found == kGameCameraNames.end()) {
            return section + ".start_from should be \"near\", \"medium\", \"far\" or \"overhead\"";
        }
        camera.startFrom = static_cast<GameCamera>(found - kGameCameraNames.begin());
    }

    for (const NumberSetting& setting : kNumbers) {
        const std::string name = section + "." + setting.name;
        if (!file.text(name)) {
            continue;
        }

        // Written this way round, "not a number" is refused too.
        const std::optional<double> number = file.number(name);
        if (!number || !(*number >= setting.least && *number <= setting.most)) {
            return name + " should be a number from " +
                   std::to_string(static_cast<int>(setting.least)) + " to " +
                   std::to_string(static_cast<int>(setting.most));
        }
        camera.*setting.field = static_cast<float>(*number);
    }
    return {};
}

// The sections of the file that are cameras, in its order.
std::vector<std::string> cameraSections(const core::SettingsFile& file) {
    std::vector<std::string> sections;
    for (const std::string& name : file.names()) {
        const std::string section = name.substr(0, name.find('.'));
        // Each section's settings are together, unless a name is used again further down.
        if (section.starts_with(kCameraSection) && section.size() < name.size() &&
            (sections.empty() || sections.back() != section)) {
            sections.push_back(section);
        }
    }
    return sections;
}

CameraPresetResult refused(std::string problem) {
    return {std::nullopt, std::move(problem)};
}

} // namespace

CameraPresetResult cameraPresetFromText(std::string_view text) {
    // Notepad can put this mark at the start of a file.
    constexpr std::string_view kUtf8Mark = "\xEF\xBB\xBF";
    if (text.starts_with(kUtf8Mark)) {
        text.remove_prefix(kUtf8Mark.size());
    }

    const core::SettingsFile file = core::SettingsFile::fromText(text);
    if (!file.problems().empty()) {
        return refused(file.problems().front());
    }

    CameraPreset preset;
    std::string problem = readName(file, "preset.name", kLongestPresetName, preset.name);
    if (!problem.empty()) {
        return refused(std::move(problem));
    }

    if (file.text("preset.author")) {
        problem = readName(file, "preset.author", kLongestPresetName, preset.author);
        if (!problem.empty()) {
            return refused(std::move(problem));
        }
    }

    std::vector<std::string> sections = cameraSections(file);
    if (sections.empty()) {
        return refused("there is no camera in it, such as [camera1]");
    }

    for (const std::string& section : sections) {
        PresetCamera camera;
        problem = readCamera(file, section, camera);
        if (!problem.empty()) {
            return refused(std::move(problem));
        }
        preset.cameras.push_back(std::move(camera));
    }

    std::sort(sections.begin(), sections.end());
    const auto twice = std::adjacent_find(sections.begin(), sections.end());
    if (twice != sections.end()) {
        return refused("[" + *twice + "] is there twice");
    }
    return {std::move(preset), {}};
}

CameraPresetResult readCameraPreset(const std::filesystem::path& file) {
    std::error_code error;
    const std::uintmax_t size = std::filesystem::file_size(file, error);
    if (error) {
        return refused("it cannot be read");
    }
    if (size > kLargestFile) {
        return refused("it is larger than 1 MB");
    }

    std::ifstream stream(file, std::ios::binary);
    if (!stream) {
        return refused("it cannot be read");
    }
    const std::string text{std::istreambuf_iterator<char>(stream),
                           std::istreambuf_iterator<char>()};
    return cameraPresetFromText(text);
}

std::filesystem::path cameraPresetsFolder(const std::filesystem::path& userData) {
    return userData.parent_path() / "mods" / "ui" / "camera";
}

std::vector<std::string> cameraPresetFilesOf(const std::filesystem::path& userData) {
    std::vector<std::string> names;
    std::error_code error;
    std::filesystem::directory_iterator files(cameraPresetsFolder(userData), error);
    for (; !error && files != std::filesystem::directory_iterator(); files.increment(error)) {
        const std::string name = utf8(files->path().filename());
        if (isPresetFile(files->path()) && isFileName(name)) {
            names.push_back(name);
        }
    }
    std::sort(names.begin(), names.end());

    const std::filesystem::path ui = cameraPresetsFolder(userData).parent_path();
    for (const std::string& name : ui_mods::findIn(ui).cameraPresets) {
        if (isFileInMods(name)) {
            names.push_back(name);
        }
    }
    return names;
}

std::filesystem::path cameraPresetFile(const std::filesystem::path& userData,
                                       const std::string& name) {
    const std::filesystem::path folder = cameraPresetsFolder(userData);
    const bool isInMod = name.find('/') != std::string::npos;
    return (isInMod ? folder.parent_path() : folder) / std::u8string(name.begin(), name.end());
}

bool isCameraPresetOn(const std::filesystem::path& userData, const std::string& name) {
    return mod_choices::Choices(mod_choices::choicesFile(userData))
        .isOn(ModCategory::kCameras, name, {});
}

std::vector<CameraPresetFile> cameraPresetsOf(const std::filesystem::path& userData) {
    std::vector<CameraPresetFile> presets;
    const mod_choices::Choices choices(mod_choices::choicesFile(userData));
    for (const std::string& name : cameraPresetFilesOf(userData)) {
        if (!choices.isOn(ModCategory::kCameras, name, {})) {
            continue;
        }
        const CameraPresetResult result = readCameraPreset(cameraPresetFile(userData, name));
        if (result.preset) {
            presets.push_back({name, result.preset->name});
        } else {
            core::logWarning("camera",
                             "The camera preset " + name + " is left out: " + result.problem);
        }
    }
    return presets;
}

} // namespace retricky::settings

// Camera presets: files of the player's own, or shared by others, with other cameras for
// races. Each is a text file in mods/ui/camera (see docs/game/camera-presets.md), such as:
//
//     [preset]
//     name = "My cameras"
//
//     [camera1]
//     name = "Close Cam"
//     start_from = "near"
//     distance = 120
//
// Anyone can have written such a file, so everything in it is checked. One with a mistake
// is left out, and the log says what is wrong with it.
#pragma once

#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace retricky::settings {

// SSX Tricky's own cameras, in the order of its option "1P Camera".
enum class GameCamera { kNear, kMedium, kFar, kOverhead };
constexpr std::size_t kGameCameras = 4;

// One camera of a preset. What the file leaves out stays as in startFrom. Lengths are in
// the game's units, and angles in degrees.
struct PresetCamera {
    std::string name;
    GameCamera startFrom = GameCamera::kMedium;

    std::optional<float> distance;          // From the rider.
    std::optional<float> distanceWithBoost; // How much further away while boosting.
    std::optional<float> height;            // How far the whole camera is raised.
    std::optional<float> angle;             // Above the rider: 0 is level, 90 straight above.
    std::optional<float> direction;         // 0 is behind the rider, 180 in front.
    std::optional<float> lookHeight;        // How far above the rider's place it looks.
    std::optional<float> tilt;              // Turns the view up or down after that.
    std::optional<float> fieldOfView;       // From the top of the picture to the bottom.
    std::optional<float> turnSmoothing;     // How slowly it goes round with the rider.
    std::optional<float> aimSmoothing;      // How slowly it turns to look at the rider.

    bool operator==(const PresetCamera&) const = default;
};

struct CameraPreset {
    std::string name;
    std::string author; // Empty if the file does not say.
    std::vector<PresetCamera> cameras;
};

// The game keeps room for 25 letters where it writes a camera's name.
constexpr std::size_t kLongestCameraName = 20;

struct CameraPresetResult {
    std::optional<CameraPreset> preset; // Nothing if the file cannot be used.
    std::string problem;                // Why not.
};

CameraPresetResult cameraPresetFromText(std::string_view text);
CameraPresetResult readCameraPreset(const std::filesystem::path& file);

// A preset the player can choose: its file's name, and the name it goes by.
struct CameraPresetFile {
    std::string file;
    std::string name;
};

// Where the presets are: mods/ui/camera, beside the user-data folder.
std::filesystem::path cameraPresetsFolder(const std::filesystem::path& userData);

// The folder in there for the presets that come with ReTricky. The launcher writes them
// again each time it opens. Everything else in mods/ui/camera is the player's.
constexpr const char* kOwnCameraPresets = "ReTricky";

// Where a preset's file is: in the folder itself, or else among ReTricky's own.
std::filesystem::path cameraPresetPath(const std::filesystem::path& folder,
                                       const std::string& file);

// The presets that can be used, by file name: those in the folder, and ReTricky's own. One
// of the player's takes the place of ReTricky's with the same file name.
std::vector<CameraPresetFile> cameraPresetsIn(const std::filesystem::path& folder);

} // namespace retricky::settings

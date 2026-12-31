// Where the parts of a mod go in the mods folder. People pack their mods in many ways, such as with
// the whole path mods/ui/camera/my-cameras, or with the files alone. The folder that holds a
// mod's own files goes where ReTricky looks for its kind: mods/ui/camera/my-cameras.
//
// The rules are in docs/game/mods.md, under "Where a download goes".
#pragma once

#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace retricky::launcher {

struct ModPart {
    std::filesystem::path from;
    // Only these in the folder `from`. If there are none, all of it.
    std::vector<std::filesystem::path> files;
    // Files that lay on the way to it, such as preview.png and a readme. They go along if the
    // part has no file of that name.
    std::vector<std::filesystem::path> extras;
    std::string place; // The folder it goes in, such as "ui/camera".
    std::string name;  // What its own folder there is called, if that is free.
};

// The parts of an unpacked mod. kind: the folder for its kind, such as "ui". id: its name where the
// archive has none. What fits no rule is one part, mods/<kind>/<id>. There is always one at least.
std::vector<ModPart> partsOfMod(const std::filesystem::path& unpacked, const std::string& kind,
                                const std::string& id);

// Moves the part into the mods folder, and never over something that is there: then it gets another
// name. Returns where it is in the mods folder, such as "ui/camera/my-cameras", or nothing if it
// could not be moved.
std::optional<std::string> putInMods(const ModPart& part, const std::filesystem::path& mods,
                                     const std::string& id);

// Where the mods from the Community page went, by their ids. Kept in a text file.
class ModPlaces {
  public:
    explicit ModPlaces(std::filesystem::path file);

    // The first place of the mod that is still there, or "".
    std::string find(const std::string& id, const std::filesystem::path& mods) const;
    // Returns whether it could be written.
    bool set(const std::string& id, std::vector<std::string> places);

  private:
    std::filesystem::path file_;
    std::map<std::string, std::vector<std::string>> places_;
};

// A camera preset that lay too deep, as test versions of 1.1 unpacked it: its old and its new
// folder in mods/ui.
struct MovedPreset {
    std::string mod;
    std::string from; // Such as "my-mod/camera/my-cameras".
    std::string to;   // Such as "camera/my-cameras".
};

// Moves the presets of mods that hold only a folder camera, with only one folder in it, to
// mods/ui/camera. All others stay where they are, and so does one whose name is taken.
std::vector<MovedPreset> moveNestedPresets(const std::filesystem::path& mods);

} // namespace retricky::launcher

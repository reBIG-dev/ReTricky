// Which package the player has chosen for each of the riders' outfits and boards. Kept in
// a file beside the game's saves.
#pragma once

#include "retricky/modding/custom_texture_packages.h"

#include <filesystem>
#include <map>
#include <optional>
#include <string>

namespace custom_texture_choices {

class Choices {
  public:
    // Reads the file, if there is one.
    explicit Choices(std::filesystem::path file);

    // The folder's name of the package for each place. A choice stays when its package is
    // taken away, for when it comes back.
    const std::map<custom_texture_packages::Place, std::string>& all() const {
        return folders_;
    }

    // Chooses a package for this place, or nothing for the game's own, and writes the file.
    // Returns whether that worked; the log says so if not.
    bool choose(const custom_texture_packages::Place& place,
                const std::optional<std::string>& folder);
    // The same for several places at once.
    bool choose(const std::map<custom_texture_packages::Place, std::string>& folders);

  private:
    void read();
    bool write() const;

    std::filesystem::path file_;
    std::map<custom_texture_packages::Place, std::string> folders_;
};

} // namespace custom_texture_choices

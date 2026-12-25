// Imports the HD texture pack by Bl4ckH4nd from a folder the player picks, in
// the background so the launcher keeps drawing. The pack does not come with
// ReTricky: players download it from its maker. What is imported goes into
// user-data/textures/bl4ckh4nd, where the game finds it (see
// textures/include/retricky/textures/texture_pack.h).
#pragma once

#include "retricky/textures/texture_pack.h"

#include <atomic>
#include <cstddef>
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>

namespace retricky::launcher {

class TextureImporter {
  public:
    // userData: the player's folder.
    explicit TextureImporter(const std::filesystem::path& userData);
    // Gives up an import that is still going: what was imported before stays.
    ~TextureImporter();

    TextureImporter(const TextureImporter&) = delete;
    TextureImporter& operator=(const TextureImporter&) = delete;

    // Starts importing the pack in a folder. Does nothing if an import is
    // running.
    void start(const std::filesystem::path& packFolder);

    bool working() const {
        return working_;
    }
    // How far the import has got, from 0 to 100.
    int percent() const;
    // What is imported, what is happening, or what went wrong, for the screen.
    std::string message() const;

  private:
    void run(const std::filesystem::path& packFolder);
    void setMessage(const std::string& text);

    std::filesystem::path importedFolder_;
    std::thread worker_;
    std::atomic<bool> working_ = false;
    textures::ImportProgress progress_;
    mutable std::mutex messageLock_;
    std::string message_;
};

} // namespace retricky::launcher

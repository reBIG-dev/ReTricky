#include "texture_importer.h"

#include <algorithm>
#include <exception>
#include <system_error>
#include <vector>

namespace retricky::launcher {

namespace {

std::size_t texturesIn(const std::filesystem::path& folder) {
    std::error_code error;
    std::filesystem::directory_iterator files(folder, error);
    if (error) {
        return 0; // Nothing imported yet.
    }
    return static_cast<std::size_t>(
        std::count_if(begin(files), end(files), [](const std::filesystem::directory_entry& file) {
            return textures::hashInFileName(file.path()) != 0;
        }));
}

std::string importedMessage(std::size_t count) {
    return count == 0 ? "No HD textures imported yet."
                      : std::to_string(count) + " HD textures are imported.";
}

} // namespace

TextureImporter::TextureImporter(const std::filesystem::path& userData)
    : importedFolder_(userData / "textures" / "bl4ckh4nd"),
      message_(importedMessage(texturesIn(importedFolder_))) {}

TextureImporter::~TextureImporter() {
    progress_.stop = true;
    if (worker_.joinable()) {
        worker_.join();
    }
}

void TextureImporter::start(const std::filesystem::path& packFolder) {
    if (working_) {
        return;
    }
    if (worker_.joinable()) {
        worker_.join();
    }
    progress_.done = 0;
    progress_.total = 0;
    setMessage("Importing the HD textures...");
    working_ = true;
    worker_ = std::thread([this, packFolder] {
        run(packFolder);
        working_ = false;
    });
}

int TextureImporter::percent() const {
    const std::size_t total = progress_.total;
    return total == 0 ? 0 : static_cast<int>(progress_.done * 100 / total);
}

std::string TextureImporter::message() const {
    const std::lock_guard<std::mutex> lock(messageLock_);
    return message_;
}

void TextureImporter::setMessage(const std::string& text) {
    const std::lock_guard<std::mutex> lock(messageLock_);
    message_ = text;
}

void TextureImporter::run(const std::filesystem::path& packFolder) {
    try {
        const std::vector<textures::PackEntry> list = textures::bl4ckh4ndList();
        const textures::ImportResult result =
            textures::importPack(list, packFolder, importedFolder_, progress_);
        if (!result.problem.empty()) {
            setMessage(result.problem);
            return;
        }

        std::string message = importedMessage(result.imported);
        if (result.missing != 0) {
            message += " " + std::to_string(result.missing) + " are not in that folder.";
        }

        if (result.unreadable != 0) {
            message += " " + std::to_string(result.unreadable) + " could not be read.";
        }

        setMessage(message);
    } catch (const std::exception& problem) {
        setMessage(std::string("The HD textures could not be imported: ") + problem.what());
    }
}

} // namespace retricky::launcher

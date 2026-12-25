// The pictures and letters of the game's menus and race HUD, as they are in the
// player's own game files.
//
// Each has a name, such as rider-profiles/mac-1, by which a player can find it
// and put a picture of their own in its place (see own_pictures.h).
#pragma once

#include "game_window.h"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace game_pictures {

// Where a picture is in the game's files.
struct Source {
    std::string name;    // ReTricky's own name for it, with its folder.
    std::string file;    // Such as data/textures/rp_mac.xsh.
    std::string packed;  // The file inside that one, if it is a .big archive.
    std::string texture; // Its 4-letter name in the file. Empty for a font.
};

// Every picture and font. Two that look the same are listed once.
std::vector<Source> all();

// The large letters, those of titles such as the ones in the menus.
Source largeLetters();

// Where a letter is in the picture of a font, and how it is placed in a line.
struct Letter {
    int character = 0;
    int width = 0;
    int height = 0;
    int x = 0; // Its top left corner in the picture.
    int y = 0;
    int advance = 0; // From the start of this letter to that of the next.
    int left = 0;    // From the start of the letter to its picture.
    int top = 0;     // From the top of the line to its picture.
};

struct Font {
    std::vector<Letter> letters;
    float pictureSize = 0; // Width and height.
};

struct Picture {
    game_window::TextureImage image;
    // The hash of the texture the game makes of it (see content_hash.h).
    std::uint64_t contentHash = 0;
};

// Reads pictures. Keeps the file read last, as one file holds several.
class Reader {
  public:
    explicit Reader(std::filesystem::path gameData) : gameData_(std::move(gameData)) {}

    // Nothing if the picture is not in the game's files.
    std::optional<Picture> read(const Source& source);

    // The letters of a font. Nothing if it is not in the game's files.
    std::optional<Font> readFont(const Source& source);

  private:
    void open(const Source& source);

    std::filesystem::path gameData_;
    std::string openFile_;
    std::vector<std::uint8_t> bytes_;
};

} // namespace game_pictures

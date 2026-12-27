// ffn-to-ttf: turns one of the game's FNTF fonts into a TrueType file.
//
// Usage: ffn-to-ttf <font.ffn> <font.ttf> [family name]
//   For example: ffn-to-ttf game-data/data/fonts/menu.ffn build/menu.ttf
//   The letters belong to the game: never commit or share the result.

#include "game_font.h"

#include <cstdio>
#include <fstream>
#include <string>

int main(int argc, char** argv) {
    if (argc < 3) {
        std::fprintf(stderr, "Usage: ffn-to-ttf <font.ffn> <font.ttf> [family name]\n");
        return 2;
    }

    const std::optional<retricky::fonts::BitmapFont> font = retricky::fonts::readGameFont(argv[1]);
    if (!font) {
        std::fprintf(stderr, "%s is not an FNTF font.\n", argv[1]);
        return 1;
    }

    const std::string family = argc > 3 ? argv[3] : "ReTricky Menu";
    const std::vector<std::uint8_t> trueType =
        retricky::fonts::trueTypeFromBitmapFont(*font, family);
    std::ofstream out(argv[2], std::ios::binary);
    out.write(reinterpret_cast<const char*>(trueType.data()),
              static_cast<std::streamsize>(trueType.size()));
    if (!out) {
        std::fprintf(stderr, "Could not write %s.\n", argv[2]);
        return 1;
    }

    std::printf("%zu letters written to %s.\n", font->letters.size(), argv[2]);
    return 0;
}

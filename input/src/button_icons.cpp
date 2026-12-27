#include "retricky/input/button_icons.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <string_view>
#include <utility>
#include <vector>

namespace retricky::input {

namespace {

using settings::Control;

// Where each button, and the whole controller, is on the game's sheet: the
// texture "hud1" in data/textures/hudtrick.xsh, 256 pixels wide and high.
struct PlaceOnSheet {
    const char* name;
    SDL_Rect area;
};
constexpr std::array kPlaces = {
    PlaceOnSheet{"a", {56, 230, 18, 22}},
    PlaceOnSheet{"b", {80, 230, 19, 22}},
    PlaceOnSheet{"x", {31, 230, 19, 22}},
    PlaceOnSheet{"y", {5, 230, 19, 22}},
    PlaceOnSheet{"white", {197, 236, 12, 17}},
    PlaceOnSheet{"black", {221, 189, 12, 17}},
    PlaceOnSheet{"left_trigger", {137, 185, 21, 28}},
    PlaceOnSheet{"right_trigger", {160, 185, 19, 28}},
    PlaceOnSheet{"start", {237, 187, 16, 13}},
    PlaceOnSheet{"back", {195, 220, 16, 13}},
    PlaceOnSheet{"dpad_up", {181, 185, 31, 23}},
    PlaceOnSheet{"dpad_down", {107, 229, 31, 24}},
    PlaceOnSheet{"dpad_left", {168, 225, 22, 29}},
    PlaceOnSheet{"dpad_right", {142, 225, 22, 29}},
    PlaceOnSheet{"left_stick", {97, 180, 34, 35}},
    PlaceOnSheet{"right_stick", {56, 181, 34, 35}},
    PlaceOnSheet{"left_stick_click", {97, 180, 34, 35}},
    PlaceOnSheet{"right_stick_click", {56, 181, 34, 35}},
    PlaceOnSheet{"controller", {0, 0, 219, 172}},
};
constexpr int kSheetSize = 256;

struct NamedFile {
    const char* name;
    const char* file;
};

// Pictures in a profile's folder that are called after that controller's own
// buttons.
struct FolderNames {
    const char* folder;
    std::vector<NamedFile> files;
};
const std::vector<FolderNames>& folderNames() {
    static const std::vector<FolderNames> kNames = {
        {"xboxOG_alt",
         {{"a", "A.png"},
          {"b", "B.png"},
          {"x", "X.png"},
          {"y", "Y.png"},
          {"left_trigger", "LT.png"},
          {"right_trigger", "RT.png"}}},
        {"xbox360",
         {{"a", "A.png"},
          {"b", "B.png"},
          {"x", "X.png"},
          {"y", "Y.png"},
          {"white", "LB.png"},
          {"black", "RB.png"},
          {"left_trigger", "LT.png"},
          {"right_trigger", "RT.png"}}},
        {"ps2",
         {{"a", "cross.png"},
          {"b", "circle.png"},
          {"x", "square.png"},
          {"y", "triangle.png"},
          {"white", "L1.png"},
          {"black", "R1.png"},
          {"left_trigger", "L2.png"},
          {"right_trigger", "R2.png"},
          {"back", "select.png"},
          {"left_stick_click", "L3.png"},
          {"right_stick_click", "R3.png"}}},

        // The rest have other letters in some places (see shownControls in
        // settings/src/controls.cpp).
        {"gamecubeOG",
         {{"b", "x.png"},
          {"x", "b.png"},
          {"white", "left_shoulder.png"},
          {"black", "right_shoulder.png"},
          {"back", "select.png"},
          {"right_stick", "c_stick.png"},
          {"right_stick_up", "c_stick_up.png"},
          {"right_stick_down", "c_stick_down.png"},
          {"right_stick_left", "c_stick_left.png"},
          {"right_stick_right", "c_stick_right.png"}}},
        {"gamecubeALT",
         {{"b", "x.png"},
          {"x", "b.png"},
          {"white", "left_shoulder.png"},
          {"black", "right_shoulder.png"},
          {"back", "select.png"},
          {"right_stick", "c_stick.png"},
          {"right_stick_up", "c_stick_up.png"},
          {"right_stick_down", "c_stick_down.png"},
          {"right_stick_left", "c_stick_left.png"},
          {"right_stick_right", "c_stick_right.png"}}},
        {"switch",
         {{"a", "b.png"},
          {"b", "a.png"},
          {"x", "y.png"},
          {"y", "x.png"},
          {"white", "L.png"},
          {"black", "R.png"},
          {"left_trigger", "ZL.png"},
          {"right_trigger", "ZR.png"},
          {"start", "plus.png"},
          {"back", "minus.png"}}},
    };

    return kNames;
}

// The file with a button's picture in a profile's folder.
std::string fileIn(const std::string& folder, const std::string& name) {
    for (const FolderNames& candidate : folderNames()) {
        if (folder != candidate.folder) {
            continue;
        }
        for (const NamedFile& file : candidate.files) {
            if (name == file.name) {
                return file.file;
            }
        }
    }
    return name + ".png";
}

std::uint32_t read32(const std::vector<char>& bytes, std::size_t at) {
    std::uint32_t value = 0;
    for (std::size_t i = 0; i < 4 && at + i < bytes.size(); ++i) {
        value |= std::uint32_t{static_cast<std::uint8_t>(bytes[at + i])} << (8 * i);
    }
    return value;
}

// Reads a texture out of one of the game's texture files (.xsh): "SHPX", the
// file's size, the number of textures and a version, then each texture's name
// and place. A texture has 16 bytes about it before its pixels. Only the kind
// the sheet has is read: 32 bits a pixel, line by line.
SDL_Surface* readTexture(const std::vector<char>& file, std::string_view name) {
    constexpr std::size_t kHeaderSize = 16;
    constexpr std::uint32_t kPlain32Bit = 0x7D;
    constexpr std::size_t kPixelBytes = std::size_t{4} * kSheetSize * kSheetSize;

    const std::string_view text(file.data(), file.size());
    if (text.substr(0, 4) != "SHPX") {
        return nullptr;
    }

    const std::uint32_t count = read32(file, 8);
    for (std::size_t i = 0; i < count; ++i) {
        const std::size_t entry = kHeaderSize + 8 * i;
        if (entry + 8 > file.size()) {
            return nullptr;
        }

        if (text.substr(entry, 4) != name) {
            continue;
        }

        const std::size_t start = read32(file, entry + 4);
        const std::uint32_t size = read32(file, start + 4); // Width, then height.
        if ((read32(file, start) & 0xFF) != kPlain32Bit ||
            size != (std::uint32_t{kSheetSize} << 16 | kSheetSize) ||
            start + kHeaderSize + kPixelBytes > file.size()) {
            return nullptr;
        }

        SDL_Surface* sheet = SDL_CreateSurface(kSheetSize, kSheetSize, SDL_PIXELFORMAT_BGRA32);
        for (int y = 0; sheet != nullptr && y < kSheetSize; ++y) {
            constexpr std::size_t kLine = std::size_t{4} * kSheetSize;
            std::copy_n(file.data() + start + kHeaderSize + static_cast<std::size_t>(y) * kLine,
                        kLine, static_cast<char*>(sheet->pixels) + y * sheet->pitch);
        }

        return sheet;
    }

    return nullptr;
}

// The part of a picture that is not see-through, so that a button's size does
// not depend on how much room was left around it.
SDL_Rect drawnPart(SDL_Surface* picture) {
    SDL_Rect part{};
    for (int y = 0; y < picture->h; ++y) {
        for (int x = 0; x < picture->w; ++x) {
            Uint8 alpha = 0;
            SDL_ReadSurfacePixel(picture, x, y, nullptr, nullptr, nullptr, &alpha);
            if (alpha > 0) {
                const SDL_Rect pixel = {x, y, 1, 1};
                SDL_GetRectUnion(&part, &pixel, &part);
            }
        }
    }
    return part;
}

} // namespace

std::string iconName(Control control) {
    switch (control) {
    case Control::kLeftStickUp:
    case Control::kLeftStickDown:
    case Control::kLeftStickLeft:
    case Control::kLeftStickRight:
        return "left_stick";
    case Control::kRightStickUp:
    case Control::kRightStickDown:
    case Control::kRightStickLeft:
    case Control::kRightStickRight:
        return "right_stick";
    default:
        return settings::describe(control).settingName;
    }
}

ButtonIcons::ButtonIcons(std::filesystem::path gameData, std::filesystem::path icons)
    : gameData_(std::move(gameData)), icons_(std::move(icons)) {}

SDL_Surface* ButtonIcons::picture(const std::string& profile, const std::string& name) {
    Surface& kept = pictures_[profile + "/" + name];
    if (kept) {
        return kept.get();
    }
    if (SDL_Surface* own = ownPicture(profile, name)) {
        return own;
    }
    kept = fromFile("xbox", name);
    if (!kept) {
        kept = fromGame(name);
    }
    return kept.get();
}

std::string ButtonIcons::nameFor(const std::string& profile, Control control) {
    const std::string name = settings::describe(control).settingName;
    return ownPicture(profile, name) != nullptr ? name : iconName(control);
}

SDL_Surface* ButtonIcons::ownPicture(const std::string& profile, const std::string& name) {
    const auto [kept, isNew] = ownPictures_.try_emplace(profile + "/" + name);
    if (isNew) {
        kept->second = fromFile(profile, name);
        // Places on the pictures of the whole controller are measured, so they stay as they are.
        const bool isButton = name != "controller" && name != "basic_controls";
        if (kept->second && isButton) {
            kept->second = withoutBorder(std::move(kept->second));
        }
    }
    return kept->second.get();
}

ButtonIcons::Surface ButtonIcons::fromFile(const std::string& profile,
                                           const std::string& name) const {
    const std::string folder =
        settings::controllerProfiles()[settings::profileNumber(profile)].icons;
    Surface picture = load(icons_ / folder / fileIn(folder, name));
    const std::string console = settings::consoleOf(profile);
    if (!picture && console != profile) {
        picture = fromFile(console, name); // The same controller's other pictures.
    }
    return picture;
}

ButtonIcons::Surface ButtonIcons::withoutBorder(Surface picture) {
    const SDL_Rect part = drawnPart(picture.get());
    if (SDL_RectEmpty(&part) || (part.w == picture->w && part.h == picture->h)) {
        return picture;
    }
    Surface cut(SDL_CreateSurface(part.w, part.h, picture->format));
    if (!cut) {
        return picture;
    }
    SDL_SetSurfaceBlendMode(picture.get(), SDL_BLENDMODE_NONE);
    SDL_BlitSurface(picture.get(), &part, cut.get(), nullptr);
    return cut;
}

ButtonIcons::Surface ButtonIcons::load(const std::filesystem::path& path) {
    std::error_code problem;
    if (!std::filesystem::exists(path, problem)) {
        return nullptr;
    }
    const std::u8string utf8 = path.u8string(); // As SDL wants it.
    const Surface loaded(SDL_LoadPNG(std::string(utf8.begin(), utf8.end()).c_str()));
    return Surface(loaded ? SDL_ConvertSurface(loaded.get(), SDL_PIXELFORMAT_RGBA32) : nullptr);
}

ButtonIcons::Surface ButtonIcons::fromGame(const std::string& name) {
    if (!gameSheet_) {
        std::ifstream file(gameData_ / "data" / "textures" / "hudtrick.xsh", std::ios::binary);
        const std::vector<char> bytes{std::istreambuf_iterator<char>(file),
                                      std::istreambuf_iterator<char>()};
        gameSheet_.reset(readTexture(bytes, "hud1"));
    }

    const auto place =
        std::find_if(kPlaces.begin(), kPlaces.end(),
                     [&name](const PlaceOnSheet& candidate) { return name == candidate.name; });
    if (!gameSheet_ || place == kPlaces.end()) {
        return nullptr;
    }

    Surface picture(SDL_CreateSurface(place->area.w, place->area.h, SDL_PIXELFORMAT_RGBA32));
    if (picture) {
        SDL_SetSurfaceBlendMode(gameSheet_.get(), SDL_BLENDMODE_NONE);
        SDL_BlitSurface(gameSheet_.get(), &place->area, picture.get(), nullptr);
    }

    return picture;
}

std::filesystem::path iconsFolder() {
    const std::string beside = SDL_GetBasePath();
    return std::filesystem::path(std::u8string(beside.begin(), beside.end())) / "icons";
}

void drawFitted(SDL_Surface* picture, SDL_Surface* target, const SDL_Rect& area) {
    const float scale = std::min(static_cast<float>(area.w) / static_cast<float>(picture->w),
                                 static_cast<float>(area.h) / static_cast<float>(picture->h));
    SDL_Rect place{};
    place.w = std::max(1, static_cast<int>(static_cast<float>(picture->w) * scale));
    place.h = std::max(1, static_cast<int>(static_cast<float>(picture->h) * scale));
    place.x = area.x + (area.w - place.w) / 2;
    place.y = area.y + (area.h - place.h) / 2;

    // Halved first until it is less than twice too large: made much smaller
    // in one go, a picture loses its thin lines.
    SDL_Surface* halved = nullptr;
    while (picture->w >= 2 * place.w && picture->h >= 2 * place.h) {
        SDL_Surface* half =
            SDL_ScaleSurface(picture, picture->w / 2, picture->h / 2, SDL_SCALEMODE_LINEAR);
        SDL_DestroySurface(halved);
        if (half == nullptr) {
            return;
        }
        halved = half;
        picture = half;
    }
    SDL_SetSurfaceBlendMode(picture, SDL_BLENDMODE_BLEND);
    SDL_BlitSurfaceScaled(picture, nullptr, target, &place, SDL_SCALEMODE_LINEAR);
    SDL_DestroySurface(halved);
}

} // namespace retricky::input

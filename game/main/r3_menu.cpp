// See r3_menu.h.

#include "r3_menu.h"

#include "game_input.h"
#include "game_menus.h"
#include "game_pictures.h"
#include "own_pictures.h"

#include "retricky/core/log.h"
#include "retricky/input/button_icons.h"
#include "retricky/modding/mod_texts.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <array>
#include <bit>
#include <optional>
#include <string>
#include <utility>

namespace r3_menu {
namespace {

using game_menus::at;
using game_menus::callFromTable;
using game_menus::callMethod;
using game_menus::memory;
using game_menus::OwnText;
using mod_texts::utf8;
using Clock = std::chrono::steady_clock;
using Image = std::shared_ptr<const game_window::TextureImage>;
using Surface = std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)>;

// The game's methods that this calls.
constexpr std::uint32_t kFirstPrompt = 0x000A3940; // Of a list: (0)
constexpr std::uint32_t kSizePicture = 0x000A41C0; // Of a picture: (width, height, shape)
constexpr std::uint32_t kSetPrompt = 0x000A4410;   // Of a prompt: (shape, number of its text)

constexpr std::uint32_t kMenuSounds = 0x9C; // In the menus.
constexpr std::uint32_t kMoveSound = 0xF1;  // In a menu's list of lines.

// The button prompts.
constexpr std::uint32_t kFirstOfPrompts = 0xF8; // In the list of prompts.
constexpr std::uint32_t kPromptBit = 0x4;       // In a prompt, and the next.
constexpr std::uint32_t kNextPrompt = 0xC;
constexpr std::uint32_t kPromptText = 0xF0;
constexpr std::uint32_t kPromptPicture = 0xF4;
constexpr std::uint32_t kSetPromptColour = 0x24; // A method's place in its table.
constexpr std::uint32_t kAlignRight = 0xF4;      // In the prompt's text.
constexpr std::uint32_t kMostPrompts = 64;
constexpr std::uint32_t kLeftStickShape = 72;
constexpr float kPromptPictureSize = 22.0f;

struct Letters {
    game_pictures::Font font;
    std::uint64_t contentHash = 0;
    Image picture;
};

std::filesystem::path picturesFolder;
std::filesystem::path gameDataFolder;
// The menu that shows the prompt with R3, for each player, or 0.
std::array<std::uint32_t, game_menus::kPlayers> menuWithPrompt{};

void warn(const std::string& text) {
    retricky::core::logWarning("r3-menu", text);
}

std::uint32_t findPrompt(std::uint32_t menu, std::uint32_t bit) {
    const std::uint32_t list = at(menu, game_menus::kPrompts);
    if (list == 0) {
        return 0;
    }

    std::uint32_t prompt = callMethod(kFirstPrompt, list + kFirstOfPrompts, {0});
    for (std::uint32_t i = 0; prompt != 0 && i < kMostPrompts; ++i) {
        if (at(prompt, kPromptBit) == bit) {
            return prompt;
        }
        prompt = at(prompt, kNextPrompt);
    }
    return 0;
}

Image makePromptSheet() {
    // The sheet is 256 pixels wide and high in the game, and larger here. The place is
    // that of the left stick on it.
    constexpr int kLarger = 4;
    constexpr int kSize = 256 * kLarger;
    constexpr SDL_Rect kPlace = {97 * kLarger, 178 * kLarger, 34 * kLarger, 34 * kLarger};
    constexpr std::uint32_t kSmallestWidth = 128;

    const Surface button(SDL_LoadPNG(utf8(picturesFolder / "r3.png").c_str()), SDL_DestroySurface);
    const Surface whole(SDL_CreateSurface(kSize, kSize, SDL_PIXELFORMAT_RGBA32),
                        SDL_DestroySurface);
    if (!button || !whole) {
        warn("The picture of R3 could not be read");
        return nullptr;
    }
    retricky::input::drawFitted(button.get(), whole.get(), kPlace);
    return std::make_shared<const game_window::TextureImage>(
        own_pictures::withSmallerLevels(*whole, kSmallestWidth));
}

std::optional<Letters> readLetters() {
    game_pictures::Reader reader(gameDataFolder);
    const game_pictures::Source source = game_pictures::largeLetters();
    std::optional<game_pictures::Picture> picture = reader.read(source);
    std::optional<game_pictures::Font> font = reader.readFont(source);
    if (!picture || !font) {
        warn("The game's large letters cannot be read, so the list has no titles");
        return std::nullopt;
    }
    return Letters{std::move(*font), picture->contentHash,
                   std::make_shared<const game_window::TextureImage>(std::move(picture->image))};
}

} // namespace

void setFolders(const std::filesystem::path& pictures, const std::filesystem::path& gameData) {
    picturesFolder = pictures;
    gameDataFolder = gameData;
}

// ---- The button prompts ----

bool setUpPrompt(std::uint32_t menu, std::string_view words) {
    const std::uint32_t prompt = findPrompt(menu, kR3Prompt);
    if (prompt == 0) {
        return false;
    }
    menuWithPrompt[game_menus::playerOf(menu).value_or(0)] = menu;

    constexpr std::size_t kMostLetters = 19;
    game_menus::writeOwnText(OwnText::kPrompt, words.substr(0, kMostLetters));
    callMethod(kSetPrompt, prompt, {kLeftStickShape, static_cast<std::uint32_t>(OwnText::kPrompt)});
    if (const std::uint32_t picture = at(prompt, kPromptPicture)) {
        const auto size = std::bit_cast<std::uint32_t>(kPromptPictureSize);
        callMethod(kSizePicture, picture, {size, size, kLeftStickShape});
    }

    // White and lined up at the right, as the game finishes its own.
    static game_menus::TextInGame colour;
    for (std::uint32_t i = 0; i < 4; ++i) {
        game_menus::writeFloat(colour.address() + 4 * i, 1.0f);
    }
    callFromTable(prompt, kSetPromptColour, colour.address());
    if (const std::uint32_t text = at(prompt, kPromptText)) {
        memory().write8(text + kAlignRight, 1);
    }
    return true;
}

void hidePrompt(std::uint32_t menu) {
    if (const std::optional<std::size_t> player = game_menus::playerOf(menu)) {
        menuWithPrompt[*player] = 0;
    } else {
        menuWithPrompt.fill(0);
    }
}

void menuRuns(std::uint32_t menu) {
    const std::uint32_t shownBy = menuWithPrompt[game_menus::playerOf(menu).value_or(0)];
    if (shownBy != 0 && shownBy != menu) {
        hidePrompt(menu);
    }
}

void showPrompts(std::uint32_t menu, std::uint32_t prompts) {
    callMethod(game_menus::kShowPrompts, menu, {prompts});
}

bool promptIsShown() {
    return std::ranges::any_of(menuWithPrompt, [](std::uint32_t menu) { return menu != 0; });
}

Image promptSheet() {
    if (!promptIsShown()) {
        return nullptr;
    }
    static const Image sheet = makePromptSheet();
    return sheet;
}

// ---- What the player presses ----

Held readHeld() {
    constexpr std::uint8_t kPressed = 30;
    constexpr std::int16_t kStickPushed = 16000;
    Held held;
    for (std::uint32_t port = 0; port < game_input::kPorts; ++port) {
        const game_input::Pad pad = game_input::readPad(port);
        held.open |= (pad.buttons & game_input::kRightStickClick) != 0;
        held.select |= pad.analogButtons[game_input::kA] > kPressed;
        held.back |= pad.analogButtons[game_input::kB] > kPressed;
        held.up |= (pad.buttons & game_input::kDpadUp) != 0 || pad.leftStickY > kStickPushed;
        held.down |= (pad.buttons & game_input::kDpadDown) != 0 || pad.leftStickY < -kStickPushed;
    }
    return held;
}

void Repeating::ignoreUntilReleased() {
    held_ = true;
    next_ = Clock::time_point::max();
}

bool Repeating::counts(bool held) {
    constexpr auto kBeforeRepeating = std::chrono::milliseconds(400);
    constexpr auto kBetweenRepeats = std::chrono::milliseconds(120);
    const Clock::time_point now = Clock::now();
    const bool pressed = held && !held_;
    const bool repeats = held && held_ && now >= next_;
    held_ = held;
    if (pressed || repeats) {
        next_ = now + (pressed ? kBeforeRepeating : kBetweenRepeats);
    }
    return pressed || repeats;
}

// ---- The list ----

void playMoveSound(std::uint32_t menu) {
    constexpr std::uint32_t kPlay = 0x24; // A method's place in its table.
    const std::uint32_t list = at(menu, game_menus::kTitleList);
    if (list != 0) {
        const auto sound = static_cast<std::int8_t>(memory().read8(list + kMoveSound));
        callFromTable(at(game_menus::inGame(game_menus::kMenus), kMenuSounds), kPlay,
                      static_cast<std::uint32_t>(static_cast<std::int32_t>(sound)));
    }
}

void drawList(menu_list::View view, std::uint32_t line, int& firstRow) {
    static const std::optional<Letters> letters = readLetters();
    static const Image arrow = readPicture(picturesFolder / "arrow.png");
    static const Image track = readPicture(picturesFolder / "track.png");
    static const Image slider = readPicture(picturesFolder / "slider.png");

    menu_list::Pictures pictures{arrow, track, slider, nullptr};
    if (letters) {
        // ReTricky's letters or the player's own, if there are any (see own_pictures.h).
        pictures.letters = own_pictures::replacementFor(letters->contentHash);
        if (!pictures.letters) {
            pictures.letters = letters->picture;
        }
    }
    view.first = firstRow;
    view.letterSize = game_menus::readFloat(line + game_menus::kLetterSize);
    firstRow = menu_list::draw(view, letters ? letters->font : game_pictures::Font{}, pictures);
}

Image readPicture(const std::filesystem::path& file) {
    const Surface loaded(SDL_LoadPNG(utf8(file).c_str()), SDL_DestroySurface);
    const Surface picture(loaded ? SDL_ConvertSurface(loaded.get(), SDL_PIXELFORMAT_RGBA32)
                                 : nullptr,
                          SDL_DestroySurface);
    if (!picture) {
        warn(utf8(file) + " could not be read: " + SDL_GetError());
        return nullptr;
    }
    return std::make_shared<const game_window::TextureImage>(
        own_pictures::withSmallerLevels(*picture, 1));
}

} // namespace r3_menu

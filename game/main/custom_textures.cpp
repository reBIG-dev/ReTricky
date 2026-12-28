// See custom_textures.h.
//
// The outfit and the board screen are menus of the same kind as Select Venue (see
// game_menus.h). Each has a line of text for every outfit or board of the rider, with the
// one in view on top. With two players, each has a screen of their own.

#include "custom_textures.h"

#include "custom_texture_choices.h"
#include "custom_texture_pictures.h"
#include "game_call.h"
#include "game_menus.h"
#include "r3_menu.h"

#include "retricky/core/log.h"
#include "retricky/modding/custom_texture_packages.h"
#include "retricky/modding/mod_texts.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace custom_textures {
namespace {

using custom_texture_choices::Choices;
using custom_texture_packages::Item;
using custom_texture_packages::Kind;
using custom_texture_packages::Package;
using custom_texture_packages::Place;
using game_menus::at;
using game_menus::kLineLeft;
using game_menus::kLineText;
using game_menus::lineInView;
using game_menus::memory;
using game_menus::playerOf;
using game_menus::readFloat;
using game_menus::widthOf;
using game_menus::writeFloat;

constexpr std::uint32_t kOutfitMethods = 0x00198358;
constexpr std::uint32_t kBoardMethods = 0x001986B0;

// ---- What is known ----
// Used by the game's threads only, one of which runs at a time.

// The line that shows a package's name, and what the game had there.
struct ShownName {
    std::uint32_t menu = 0;
    std::uint32_t line = 0; // 0: the game's own name is shown.
    const Package* package = nullptr;
    std::uint32_t gameText = 0;
    float gameWidth = 0;
    float gameLeft = 0; // Where the game puts its name.
    float ownLeft = 0;  // Where the package's name goes, for the same middle.
};

// Of each player.
struct Screen {
    ShownName name;
    game_menus::TextInGame nameText;
    r3_menu::Held heldBefore;
    std::uint32_t waitsForRelease = 0; // The menu whose list was closed by a button still held.
};

struct OpenList {
    std::size_t player = 0;
    std::uint32_t menu = 0;
    std::uint32_t line = 0;
    Place place;
    std::vector<const Package*> packages; // The first is null: the game's own.
    std::size_t marked = 0;
    int firstRow = 0;
    float middle = 320;   // Of the titles.
    bool isDrawn = false; // In this frame.
    r3_menu::Repeating up;
    r3_menu::Repeating down;
};

std::vector<Package> packages;
std::optional<Choices> choices;
mod_choices::Rotation takeTurns; // The packages that take turns on the riders.
std::array<Screen, game_menus::kPlayers> screens;
std::optional<OpenList> list;

void log(const std::string& text) {
    retricky::core::logInfo("custom-textures", text);
}

// ---- The outfit or board in view ----

std::optional<Kind> kindOf(std::uint32_t menu) {
    switch (memory().read32(menu)) {
    case kOutfitMethods:
        return Kind::kOutfit;
    case kBoardMethods:
        return Kind::kBoard;
    default:
        return std::nullopt;
    }
}

// The rider that the player of this menu has chosen.
std::optional<int> riderOf(std::uint32_t menu) {
    // In the object of all menus.
    constexpr std::uint32_t kChosenPlaces = 0x75; // One byte each, two apart.
    constexpr std::uint32_t kCharacters = 0x1C;
    constexpr std::uint32_t kPlaces = 12;
    constexpr std::uint32_t kRider = 0x9C; // In a character.

    const std::uint32_t menus = game_menus::inGame(game_menus::kMenus);
    const std::optional<std::size_t> player = playerOf(menu);
    if (menus == 0 || !player) {
        return std::nullopt;
    }

    const std::uint32_t chosen =
        memory().read8(menus + kChosenPlaces + 2 * static_cast<std::uint32_t>(*player));
    constexpr std::uint32_t kNone = 0x80; // Negative.
    if (chosen >= kNone) {
        return std::nullopt;
    }

    const std::uint32_t character = at(menus, kCharacters + 4 * (chosen % kPlaces));
    const std::uint32_t rider = at(character, kRider);
    const bool isKnown = character != 0 && rider < custom_texture_packages::kRiders;
    return isKnown ? std::optional(static_cast<int>(rider)) : std::nullopt;
}

std::optional<Place> placeInView(std::uint32_t menu) {
    const std::optional<Kind> kind = kindOf(menu);
    const std::optional<int> rider = riderOf(menu);
    if (!kind || !rider) {
        return std::nullopt;
    }

    const int count = *kind == Kind::kOutfit ? custom_texture_packages::kOutfits
                                             : custom_texture_packages::kBoards;
    const std::optional<int> number = game_menus::numberOf(lineInView(menu), count);
    return number ? std::optional(Place{*kind, *rider, *number + 1}) : std::nullopt;
}

bool hasPackagesFor(Kind kind, int rider) {
    return std::ranges::any_of(packages, [&](const Package& package) {
        return std::ranges::any_of(package.items, [&](const Item& item) {
            return item.kind == kind && item.rider == rider;
        });
    });
}

// "outfit" or "board".
std::string wordFor(Kind kind) {
    return kind == Kind::kOutfit ? "outfit" : "board";
}

std::string describe(const Place& place) {
    return std::string(custom_texture_packages::riderName(place.rider)) + "'s " +
           wordFor(place.kind) + " " + std::to_string(place.number);
}

// ---- The packages in use ----

const Package* chosenFor(const Place& place) {
    if (!choices) {
        return nullptr;
    }
    const auto choice = choices->all().find(place);
    if (choice == choices->all().end()) {
        return nullptr;
    }
    const auto package = std::ranges::find_if(packages, [&](const Package& known) {
        return known.folder == choice->second && isFor(known, place);
    });
    return package != packages.end() ? &*package : nullptr;
}

void addItemsFor(const Place& place, const Package* package, std::vector<const Item*>& items) {
    if (package == nullptr) {
        return;
    }
    for (const Item& item : package->items) {
        if (isFor(item, place)) {
            items.push_back(&item);
        }
    }
}

// Every picture for the menus, what is chosen for all outfits and boards, and what is
// marked in the list instead of what is chosen there.
void useWhatIsChosen() {
    std::vector<const Item*> items;
    for (const Package& package : packages) {
        for (const Item& item : package.items) {
            if (item.kind == Kind::kMenus) {
                items.push_back(&item);
            }
        }
    }

    if (choices) {
        for (const auto& [place, folder] : choices->all()) {
            if (!list || list->place != place) {
                addItemsFor(place, chosenFor(place), items);
            }
        }
    }
    if (list) {
        addItemsFor(list->place, list->packages[list->marked], items);
    }
    custom_texture_pictures::use(items);
}

// Those that take turns are chosen for the outfits and boards they were made for: for each,
// the one after what was chosen before.
void chooseNext() {
    if (takeTurns.mods.empty()) {
        return;
    }

    std::map<Place, std::string> next;
    const auto chooseFor = [&next](const Place& place) {
        mod_choices::Rotation ofPlace = takeTurns;
        std::erase_if(ofPlace.mods, [&place](const std::string& folder) {
            return std::ranges::none_of(packages, [&](const Package& package) {
                return package.folder == folder && isMadeFor(package, place);
            });
        });
        if (ofPlace.mods.empty()) {
            return;
        }

        const auto before = choices->all().find(place);
        ofPlace.last = before != choices->all().end() ? before->second : "";
        next[place] = nextInRotation(ofPlace);
        log("Rotation: " + describe(place) + " is \"" + next[place] + "\" this time");
    };

    for (int rider = 0; rider < static_cast<int>(custom_texture_packages::kRiders); ++rider) {
        for (int outfit = 1; outfit <= custom_texture_packages::kOutfits; ++outfit) {
            chooseFor({Kind::kOutfit, rider, outfit});
        }
        for (int board = 1; board <= custom_texture_packages::kBoards; ++board) {
            chooseFor({Kind::kBoard, rider, board});
        }
    }
    if (!next.empty()) {
        choices->choose(next);
    }
}

// The choices are beside the game's saves, whose folder is known once the game has started.
void readChoices() {
    if (choices || packages.empty()) {
        return;
    }
    if (auto file = retricky::kernel::hostPath("\\??\\U:\\custom_texture_choices.json")) {
        choices.emplace(std::move(*file));
        chooseNext();
        useWhatIsChosen();
    }
}

// ---- The name of the package chosen, on the screen ----

// The same middle as that of the game's name.
void centreName(ShownName& name, std::uint32_t text) {
    const float width = widthOf(name.line, text);
    name.ownLeft = width > 0 && name.gameWidth > 0 ? name.gameLeft + (name.gameWidth - width) / 2
                                                   : name.gameLeft;
    writeFloat(name.line + kLineLeft, name.ownLeft);
}

void showGamesName(Screen& screen) {
    const ShownName name = std::exchange(screen.name, {});
    if (name.line == 0) {
        return;
    }
    if (at(name.line, kLineText) == screen.nameText.address()) {
        game_menus::setText(name.line, name.gameText);
    }
    if (readFloat(name.line + kLineLeft) == name.ownLeft) {
        writeFloat(name.line + kLineLeft, name.gameLeft);
    }
}

// Each frame, as the game can write its own name or put it in its place at any time.
void showChosenName(std::uint32_t menu, Screen& screen) {
    const std::optional<Place> place = placeInView(menu);
    const Package* package = place ? chosenFor(*place) : nullptr;
    const std::uint32_t line = lineInView(menu);

    ShownName& name = screen.name;
    if (name.line != 0 && (name.line != line || name.package != package)) {
        showGamesName(screen);
    }
    if (package == nullptr || line == 0) {
        return;
    }

    const std::uint32_t ownText = screen.nameText.address();
    const std::uint32_t shown = at(line, kLineText);
    if (name.line == line && shown == ownText) {
        if (readFloat(line + kLineLeft) != name.ownLeft) {
            name.gameLeft = readFloat(line + kLineLeft);
            centreName(name, ownText);
        }
        return;
    }

    if (shown == ownText) {
        return; // Left from before another screen: what the game had there is not known.
    }
    name = {menu, line, package, shown, widthOf(line, shown), readFloat(line + kLineLeft), 0};
    screen.nameText.write(nameFor(*package, *place));
    game_menus::setText(line, ownText);
    centreName(name, ownText);
}

// ---- The list ----

std::string titleOf(const Package* package, const Place& place) {
    return package != nullptr ? nameFor(*package, place) : "Original";
}

void openList(std::uint32_t menu, const Place& place, std::size_t player) {
    showGamesName(screens[player]); // The list is drawn around the middle of that.

    list.emplace();
    list->player = player;
    list->menu = menu;
    list->line = lineInView(menu);
    list->place = place;
    for (const Package& package : packages) {
        if (isFor(package, place)) {
            list->packages.push_back(&package);
        }
    }
    std::ranges::stable_sort(list->packages, {}, [&place](const Package* package) {
        return mod_texts::inSmallLetters(nameFor(*package, place));
    });
    list->packages.insert(list->packages.begin(), nullptr);

    const auto chosen = std::ranges::find(list->packages, chosenFor(place));
    list->marked = chosen != list->packages.end()
                       ? static_cast<std::size_t>(chosen - list->packages.begin())
                       : 0;
    list->up.ignoreUntilReleased();
    list->down.ignoreUntilReleased();
    r3_menu::showPrompts(menu, r3_menu::kListPrompts);
}

void closeList(bool keepMarked) {
    const OpenList closed = std::move(*list);
    list.reset();
    if (keepMarked && choices) {
        const Package* package = closed.packages[closed.marked];
        choices->choose(closed.place, package ? std::optional(package->folder) : std::nullopt);
        log("\"" + titleOf(package, closed.place) + "\" is picked for " + describe(closed.place));
    }
    useWhatIsChosen();
}

void moveInList(std::size_t by) {
    if (list->packages.size() > 1) {
        list->marked = (list->marked + by) % list->packages.size();
        r3_menu::playMoveSound(list->menu);
        useWhatIsChosen();
    }
}

void useList(Screen& screen, const r3_menu::Held& held, const r3_menu::Held& before) {
    if (list->up.counts(held.up)) {
        moveInList(list->packages.size() - 1);
    } else if (list->down.counts(held.down)) {
        moveInList(1);
    }

    const bool selects = held.select && !before.select;
    if (selects || (held.back && !before.back) || (held.open && !before.open)) {
        const std::uint32_t menu = list->menu;
        closeList(selects);
        screen.waitsForRelease = menu;
        r3_menu::showPrompts(menu, r3_menu::kMenuPrompts);
        showChosenName(menu, screen);
    }
}

// What is below the titles, about the one that is marked.
std::vector<std::string> notesFor(const Package* package) {
    const std::string kind = wordFor(list->place.kind);
    if (list->packages.size() == 1) {
        return {std::string("No ") + (list->place.kind == Kind::kOutfit ? "skins" : "boards") +
                " for this " + kind + " yet"};
    }
    if (package == nullptr) {
        return {"The game's own " + kind};
    }

    // One of a pack's outfits or boards has a name of its own: this says which pack.
    std::string about = package->description;
    if (nameFor(*package, list->place) != package->title) {
        about = package->title + (about.empty() ? "" : " - ") + about;
    }

    std::string maker = package->author.empty() ? "" : "Author: " + package->author;
    if (!package->version.empty()) {
        maker += maker.empty() ? "" : "   ";
        maker += "Version " + package->version;
    }
    return {about, maker};
}

// ---- The game's functions ----

// Each frame of these screens. While the list is open, the screen itself does not run, and
// so does not see what is pressed.
void updateMenu(std::uint32_t menu, RetrickyGuestFunction original) {
    GameCall call;
    const std::optional<std::size_t> player = playerOf(menu);
    if (!player) {
        original();
        return;
    }

    Screen& screen = screens[*player];
    const r3_menu::Held held = r3_menu::readHeld();
    const r3_menu::Held before = std::exchange(screen.heldBefore, held);
    if (list && list->menu == menu) {
        useList(screen, held, before);
        call.finish(0);
        return;
    }

    if (screen.waitsForRelease == menu && (held.select || held.back || held.open)) {
        call.finish(0);
        return;
    }
    screen.waitsForRelease = 0;

    showChosenName(menu, screen);
    if (held.open && !before.open && !list) {
        const std::optional<Place> place = placeInView(menu);
        if (place && hasPackagesFor(place->kind, place->rider)) {
            openList(menu, *place, *player);
            call.finish(0);
            return;
        }
    }
    original();
}

// The game makes the prompts before the rider is known, so there is always one for R3.
void makePrompts(Kind kind, RetrickyGuestFunction original) {
    const GameCall call;
    const bool hasAny = std::ranges::any_of(packages, [kind](const Package& package) {
        return std::ranges::find(package.items, kind, &Item::kind) != package.items.end();
    });
    if (hasAny && call.argument(0) == r3_menu::kMenuPrompts) {
        call.setArgument(0, r3_menu::kMenuPrompts | r3_menu::kR3Prompt);
    }
    original();
}

void showPrompts(std::uint32_t menu, Kind kind, RetrickyGuestFunction original) {
    const GameCall call;
    const std::optional<int> rider = riderOf(menu);
    if (call.argument(0) == r3_menu::kMenuPrompts && rider && hasPackagesFor(kind, *rider) &&
        r3_menu::setUpPrompt(menu, wordFor(kind) + " mods")) {
        call.setArgument(0, r3_menu::kMenuPrompts | r3_menu::kR3Prompt);
    }
    original();
}

// While the list is open it takes the place of the name in view.
bool drawListInstead(std::uint32_t line) {
    if (!list || list->line != line) {
        return false;
    }
    if (memory().read8(line + game_menus::kLineVisible) != 0) {
        list->isDrawn = true;
        const float width = widthOf(line, at(line, kLineText));
        list->middle = width > 0 ? readFloat(line + kLineLeft) + width / 2 : 320.0f;
    }
    GameCall().finish(0);
    return true;
}

// Takes out the packages that are off.
void useWhatIsOn(ModCategory category, mod_choices::Choices& modChoices) {
    std::vector<const Package*> inCategory;
    for (const Package& package : packages) {
        if (package.category == category) {
            inCategory.push_back(&package);
        }
    }
    // As the launcher shows them.
    std::ranges::stable_sort(inCategory, {}, [](const Package* package) {
        return mod_texts::inSmallLetters(package->title);
    });
    mod_choices::Folders found;
    for (const Package* package : inCategory) {
        found.push_back(package->folder);
    }

    const std::set<std::string> on = modChoices.startWith(category, found);
    std::erase_if(packages, [&](const Package& package) {
        return package.category == category && !on.contains(package.folder);
    });

    if (category != ModCategory::kUi) {
        const mod_choices::Rotation rotation = modChoices.rotation(category, found);
        takeTurns.mods.insert(takeTurns.mods.end(), rotation.mods.begin(), rotation.mods.end());
        takeTurns.isRandom = takeTurns.isRandom || rotation.isRandom;
    }
}

} // namespace

void prepare(const std::filesystem::path& mods, mod_choices::Choices& modChoices) {
    packages = custom_texture_packages::findPackages(mods);
    takeTurns = {};
    for (const ModCategory category :
         {ModCategory::kSkins, ModCategory::kBoards, ModCategory::kPacks, ModCategory::kUi}) {
        useWhatIsOn(category, modChoices);
    }
    for (const Package& package : packages) {
        log("Found \"" + package.title + "\" in " + package.folder +
            ", items: " + std::to_string(package.items.size()));
    }
    useWhatIsChosen();
}

bool runInstead(std::uint32_t function, RetrickyGuestFunction original) {
    if (packages.empty()) {
        return false;
    }
    if (function == game_menus::kDrawText) {
        return drawListInstead(GameCall().ecx());
    }
    if (function != game_menus::kShowPrompts && function != game_menus::kUpdateMenu &&
        function != game_menus::kMakePrompts) {
        return false;
    }

    const std::uint32_t menu = GameCall().ecx();
    const std::optional<Kind> kind = kindOf(menu);
    if (!kind) {
        return false;
    }
    if (function == game_menus::kUpdateMenu) {
        updateMenu(menu, original);
    } else if (function == game_menus::kMakePrompts) {
        makePrompts(*kind, original);
    } else {
        showPrompts(menu, *kind, original);
    }
    return true;
}

void menuIsShown(std::uint32_t menu) {
    if (packages.empty()) {
        return;
    }

    // The other player's screen can still be there beside one of these.
    const std::optional<std::size_t> player = kindOf(menu) ? playerOf(menu) : std::nullopt;
    for (std::size_t i = 0; i < screens.size(); ++i) {
        if (!player || player == i) {
            if (screens[i].name.menu != menu) {
                screens[i].name = {};
            }
            if (list && list->menu != menu && list->player == i) {
                closeList(false);
            }
        }
    }
}

void drawList(float menuZoom) {
    readChoices();
    if (!list || !std::exchange(list->isDrawn, false)) {
        return;
    }

    constexpr int kRows = 5; // With room for the notes.
    menu_list::View view;
    for (const Package* package : list->packages) {
        view.titles.push_back(titleOf(package, list->place));
    }
    view.notes = notesFor(list->packages[list->marked]);
    view.marked = static_cast<int>(list->marked);
    view.mostRows = kRows;
    view.middle = list->middle;
    view.zoom = menuZoom;
    r3_menu::drawList(std::move(view), list->line, list->firstRow);
}

bool hasPackages() {
    return !packages.empty();
}

std::shared_ptr<const game_window::TextureImage>
replacementFor(std::uint64_t hash, std::uint32_t width, std::uint32_t height) {
    return custom_texture_pictures::replacementFor(hash, width, height);
}

} // namespace custom_textures

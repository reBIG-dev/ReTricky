// See custom_maps.h.
//
// Select Venue shows ten venues. Its object starts with the address of its table of
// methods, and has the list of the venues' titles (kTitleList), the text below
// (kDescription) and the list of button prompts (kPrompts). The title in view belongs to
// a line of text, whose number says which venue it is.

#include "custom_maps.h"

#include "custom_map_records.h"
#include "game_call.h"
#include "game_menus.h"
#include "r3_menu.h"

#include "retricky/core/log.h"
#include "retricky/modding/custom_map_packages.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <fstream>
#include <iterator>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <system_error>
#include <unordered_map>
#include <utility>
#include <vector>

namespace custom_maps {
namespace {

using custom_map_packages::Map;
using game_menus::at;
using game_menus::callFromTable;
using game_menus::callMethod;
using game_menus::inGame;
using game_menus::kLineLeft;
using game_menus::kLineText;
using game_menus::kMenus;
using game_menus::kRenderer;
using game_menus::lineInView;
using game_menus::memory;
using game_menus::OwnText;
using game_menus::readFloat;
using game_menus::widthOf;
using game_menus::writeFloat;
using Image = std::shared_ptr<const game_window::TextureImage>;

// ---- The game's functions and objects ----

// Those that ReTricky runs something around (WRAPPED_FUNCTIONS in tools/lifter/lift.py).
constexpr std::uint32_t kHasComeToRest = 0x00031980;
constexpr std::uint32_t kGiveEffect = 0x00049960;
constexpr std::uint32_t kWriteResults = 0x0006C9A0;
constexpr std::uint32_t kDrawVenueScreen = 0x000812D0;
constexpr std::uint32_t kAcceptVenue = 0x000987A0;
constexpr std::uint32_t kEnterVenues = 0x00099530;
constexpr std::uint32_t kReturnToVenues = 0x000995E0;
constexpr std::uint32_t kOtherVenueInView = 0x00099600;
constexpr std::uint32_t kSaveGame = 0x000E5990;

// Others that it calls. All are methods.
constexpr std::uint32_t kDescribeVenue = 0x00098A40;  // Of Select Venue: (title)
constexpr std::uint32_t kSetDescription = 0x000A67E0; // Of the text below: (number of the text)

// The game's main object, and what it and its menus have.
constexpr std::uint32_t kGame = 0x001E3C7C;
constexpr std::uint32_t kCourseFiles = 0x64;
constexpr std::uint32_t kVenueScreens = 0xF4;
constexpr std::uint32_t kVideos = 0x11C;

// The kind of event chosen in the menus.
constexpr std::uint32_t kEvent = 0x001DEC94;
constexpr std::array<std::uint32_t, 4> kEventsWithMaps = {
    1, // Practice.
    2, // Single event: race.
    3, // Single event: showoff.
    7, // Single event: time challenge.
};

// The courses: one byte with the course's number for each venue, and a table of the
// courses, with their names.
constexpr std::uint32_t kCourseOfVenue = 0x001961F0;
constexpr std::uint32_t kCourses = 0x001B6470;
constexpr std::uint32_t kCourseSize = 0x1C;
constexpr std::uint32_t kCourseName = 0x4;
constexpr std::uint32_t kVenues = 10;

// The list of the courses' files: how many, and for each the path of its archive, the
// name of the files in it and the course's number.
constexpr std::uint32_t kFirstCourseFile = 0x4;
constexpr std::uint32_t kCourseFileSize = 0x84;
constexpr std::uint32_t kFileName = 0x40;
constexpr std::uint32_t kFileCourse = 0x80;
constexpr std::uint32_t kMostCourseFiles = 32;

// Select Venue.
constexpr std::uint32_t kVenueMethods = 0x00198438;
constexpr std::uint32_t kDescription = 0x44;

// A line of text, beside what is in game_menus.h.
constexpr std::uint32_t kLineEnabled = 0x92;
constexpr std::uint32_t kMarkedColour = 0x94;       // Four floats.
constexpr std::uint32_t kMarkedLockedColour = 0xC4; // The same, for a locked venue.
constexpr std::uint32_t kEnableLine = 0x7C;         // A method's place in its table.

// A venue's screen, the game's videos and the renderer's textures.
constexpr std::uint32_t kVideoOfScreen = 0xA0;
constexpr std::uint32_t kFirstPlayer = 0x10;
constexpr std::uint32_t kFirstVideoReady = 0x1C;
constexpr std::uint32_t kPlayersTexture = 0x8C;
constexpr std::uint32_t kTextureCount = 0x9B4C;
constexpr std::uint32_t kFirstTexture = 0x9B50;
constexpr std::uint32_t kTextureSize = 0x28;
constexpr std::uint32_t kTextureHeader = 0x10;
constexpr std::uint32_t kTexturePixels = 0x18;

// What is saved: the number of the course to race, and each course's records.
constexpr std::uint32_t kProfile = 0x001DBF50;
constexpr std::uint32_t kChosenCourse = kProfile + 0x2D40;
constexpr std::uint32_t kFirstRecords = kProfile + 0x1930;
constexpr std::uint32_t kCoursesWithRecords = 13;

std::string readString(std::uint32_t address, std::uint32_t mostCharacters) {
    std::string text;
    while (text.size() < mostCharacters) {
        const std::uint8_t character =
            memory().read8(address + static_cast<std::uint32_t>(text.size()));
        if (character == 0) {
            break;
        }
        text += static_cast<char>(character);
    }
    return text;
}

// ---- What is known ----
// Used by the game's threads only, one of which runs at a time.

struct Choice {
    std::size_t map;
    int venue;
};

// The title that shows a map, and what it was before.
struct ChangedTitle {
    std::uint32_t menu = 0;
    std::uint32_t line = 0;
    std::uint8_t enabled = 0;
    std::array<std::uint32_t, 4> lockedColour{};
    float venueWidth = 0; // Of the venue's name.
    float venueLeft = 0;  // Where the game puts that.
    float mapLeft = 0;    // Where the map's title goes, for the same middle.
};

// The map raced in the place of a course.
struct Race {
    std::size_t map = 0;
    std::string archive; // The path of the course's own archive.
};

// The records of the course, while a map's are in their place.
struct SwappedRecords {
    std::size_t map = 0;
    std::uint32_t course = 0;
    custom_map_records::Block ofCourse{};
    bool hasResults = false; // Of a race on the map.
};

Folders folders;
std::vector<Map> maps;
game_menus::TextInGame shownTitle;

std::optional<Choice> chosen;
ChangedTitle changedTitle;

bool listIsOpen = false;
bool listIsDrawn = false; // In this frame.
int marked = 0;
int firstRow = 0;
r3_menu::Held heldBefore;
bool waitsForRelease = false; // Of the button that closed the list.
r3_menu::Repeating up;
r3_menu::Repeating down;

std::optional<Race> race;
std::optional<SwappedRecords> swappedRecords;
std::optional<custom_map_records::Records> records;

struct VenuePicture {
    std::array<std::uint32_t, 2> pixels{}; // Of the video's texture.
    Image image;
};
VenuePicture venuePicture;

void log(const std::string& text) {
    retricky::core::logInfo("custom-maps", text);
}

void warn(const std::string& text) {
    retricky::core::logWarning("custom-maps", text);
}

bool eventHasMaps() {
    return std::ranges::find(kEventsWithMaps, memory().read32(kEvent)) != kEventsWithMaps.end();
}

bool isSelectVenue(std::uint32_t menu) {
    return memory().read32(menu) == kVenueMethods;
}

std::optional<int> venueOf(std::uint32_t line) {
    return game_menus::numberOf(line, kVenues);
}

std::uint32_t courseOf(int venue) {
    return memory().read8(kCourseOfVenue + static_cast<std::uint32_t>(venue));
}

// ---- A map's title and description on Select Venue ----

// The game puts a title in the middle by the width of the venue's name.
void centreTitle() {
    const float width = widthOf(changedTitle.line, at(changedTitle.line, kLineText));
    if (width <= 0 || changedTitle.venueWidth <= 0) {
        return;
    }
    changedTitle.mapLeft = changedTitle.venueLeft + (changedTitle.venueWidth - width) / 2;
    writeFloat(changedTitle.line + kLineLeft, changedTitle.mapLeft);
}

// The game can put the titles in their places again at any time.
void keepTitleCentred() {
    const float left = readFloat(changedTitle.line + kLineLeft);
    if (left != changedTitle.mapLeft) {
        changedTitle.venueLeft = left;
        centreTitle();
    }
}

std::string descriptionOf(const Map& map) {
    std::string text = map.description;
    text += text.empty() ? "" : "   ";
    text += "Author: " + map.author;
    if (!map.version.empty()) {
        text += "   Version " + map.version;
    }
    return text;
}

void rememberTitle(std::uint32_t menu, std::uint32_t line) {
    changedTitle = {};
    changedTitle.menu = menu;
    changedTitle.line = line;
    changedTitle.enabled = memory().read8(line + kLineEnabled);
    for (std::uint32_t i = 0; i < 4; ++i) {
        changedTitle.lockedColour[i] = memory().read32(line + kMarkedLockedColour + 4 * i);
    }
    changedTitle.venueLeft = changedTitle.mapLeft = readFloat(line + kLineLeft);
    changedTitle.venueWidth = widthOf(line, at(line, kLineText));
}

void showMap(std::uint32_t menu, std::uint32_t line, const Map& map) {
    if (line == 0) {
        return;
    }
    if (changedTitle.menu != menu || changedTitle.line != line) {
        rememberTitle(menu, line);
    }

    // A map can be raced in the place of a locked venue too.
    for (std::uint32_t i = 0; i < 4; ++i) {
        memory().write32(line + kMarkedLockedColour + 4 * i,
                         memory().read32(line + kMarkedColour + 4 * i));
    }
    shownTitle.write(map.title);
    game_menus::setText(line, shownTitle.address());
    callFromTable(line, kEnableLine, 1);
    centreTitle();

    game_menus::writeOwnText(OwnText::kDescription, descriptionOf(map));
    if (const std::uint32_t description = at(menu, kDescription)) {
        callMethod(kSetDescription, description,
                   {static_cast<std::uint32_t>(OwnText::kDescription)});
    }
}

void showVenueAgain(std::uint32_t menu, std::uint32_t line) {
    const std::optional<int> venue = venueOf(line);
    if (!venue) {
        return;
    }

    if (changedTitle.menu == menu && changedTitle.line == line) {
        for (std::uint32_t i = 0; i < 4; ++i) {
            memory().write32(line + kMarkedLockedColour + 4 * i, changedTitle.lockedColour[i]);
        }
        if (readFloat(line + kLineLeft) == changedTitle.mapLeft) {
            writeFloat(line + kLineLeft, changedTitle.venueLeft);
        }
        const std::uint32_t course = kCourses + courseOf(*venue) * kCourseSize;
        game_menus::setText(line, memory().read32(course + kCourseName));
        callFromTable(line, kEnableLine, changedTitle.enabled);
        changedTitle = {};
    }

    if (lineInView(menu) == line) {
        callMethod(kDescribeVenue, menu, {line});
    }
}

// Shows the map picked again after the game has made or changed the screen's texts.
void showChosenMapAgain(std::uint32_t menu) {
    if (changedTitle.menu != menu) {
        changedTitle = {}; // The screen it was on is gone.
    }
    if (!eventHasMaps()) {
        chosen.reset();
    }

    const std::uint32_t line = lineInView(menu);
    if (chosen && venueOf(line) == chosen->venue) {
        showMap(menu, line, maps[chosen->map]);
    }
}

// ---- The "custom maps" prompt ----

void makePrompts(RetrickyGuestFunction original) {
    const GameCall call;
    if (isSelectVenue(call.ecx()) && eventHasMaps() && call.argument(0) == r3_menu::kMenuPrompts) {
        call.setArgument(0, r3_menu::kMenuPrompts | r3_menu::kR3Prompt);
    }
    original();
}

void showPrompts(RetrickyGuestFunction original) {
    const GameCall call;
    if (isSelectVenue(call.ecx()) && call.argument(0) == r3_menu::kMenuPrompts && eventHasMaps() &&
        r3_menu::setUpPrompt(call.ecx(), "custom maps")) {
        call.setArgument(0, r3_menu::kMenuPrompts | r3_menu::kR3Prompt);
    }
    original();
}

// ---- The map's archive in place of the course's ----

struct CourseFile {
    std::string archive;
    std::string name;
};

std::optional<CourseFile> fileOf(std::uint32_t course) {
    const std::uint32_t list = memory().read32(kGame) + kCourseFiles;
    const std::uint32_t count = std::min(memory().read32(list), kMostCourseFiles);
    for (std::uint32_t i = 0; i < count; ++i) {
        const std::uint32_t file = list + kFirstCourseFile + i * kCourseFileSize;
        if (memory().read32(file + kFileCourse) == course) {
            return CourseFile{readString(file, kFileName), readString(file + kFileName, kFileName)};
        }
    }
    return std::nullopt;
}

std::string onDisc(const std::string& archive) {
    return "\\??\\D:\\" + archive;
}

void raceTheCourseItself() {
    if (race) {
        retricky::kernel::removeFileReplacement(onDisc(race->archive));
        race.reset();
    }
}

// The map's archive under the course's name, as a file for the game to read.
bool writeCopy(const Map& map, const std::string& course, const std::filesystem::path& copy) {
    std::ifstream original(map.course, std::ios::binary);
    const std::vector<std::uint8_t> archive{std::istreambuf_iterator<char>(original),
                                            std::istreambuf_iterator<char>()};
    const auto renamed = custom_map_packages::renamedFor(course, archive);
    if (!renamed) {
        return false;
    }

    std::error_code ignored;
    std::filesystem::create_directories(copy.parent_path(), ignored);
    std::ofstream file(copy, std::ios::binary);
    file.write(reinterpret_cast<const char*>(renamed->data()),
               static_cast<std::streamsize>(renamed->size()));
    file.close();
    return !file.fail();
}

bool raceMap(std::size_t number, std::uint32_t course) {
    const Map& map = maps[number];
    const std::optional<CourseFile> file = fileOf(course);
    if (!file || !writeCopy(map, file->name, folders.copy)) {
        warn(map.folder + " could not be prepared, so the venue's own course is raced");
        return false;
    }

    retricky::kernel::replaceFile(onDisc(file->archive), folders.copy);
    race = Race{number, file->archive};
    log("\"" + map.title + "\" is raced in place of " + file->archive);
    return true;
}

// ---- Props ----

// An effect can make a prop fall or roll. Its size and weight are then those of the
// effect or, if that has none, of the prop. Props made in Slopesmith can have neither,
// which the game does not check: it would crash. They stay where they are instead.
bool canMove(std::uint32_t prop, std::uint32_t effect) {
    constexpr std::uint32_t kBodyOfProp = 0xC0;
    constexpr std::uint32_t kKind = 0x8; // In an effect.
    constexpr std::uint32_t kMoves = 0;
    constexpr std::uint32_t kSize = 0x18; // Three floats.
    if (memory().read32(effect + kKind) != kMoves || at(prop, kBodyOfProp) != 0) {
        return true;
    }
    return readFloat(effect + kSize) != 0 || readFloat(effect + kSize + 4) != 0 ||
           readFloat(effect + kSize + 8) != 0;
}

void giveEffect(RetrickyGuestFunction original) {
    GameCall call;
    if (race && !canMove(call.ecx(), call.argument(0))) {
        call.finish(1);
    } else {
        original();
    }
}

// ---- The finish ----

// After the finish, the game waits until the players' riders have come to rest, and only
// then shows the results. A map can end at its finish line: a rider then falls for ever,
// and the results would never come. After this long in the air, that is the end as well.
constexpr int kLongestFall = 4 * 60; // Asked 60 times a second, but not while paused.

struct Fall {
    std::uint32_t finishTime = 0; // A restarted race has another.
    int asked = 0;
};
std::unordered_map<std::uint32_t, Fall> falls; // By the address of the rider's object.

bool fallsForEver(std::uint32_t rider) {
    constexpr std::uint32_t kFinishTime = 0x448; // Negative before the finish.
    constexpr std::uint32_t kState = 0x458;
    constexpr std::uint32_t kInTheAir = 0x10;
    const std::uint32_t finishTime = at(rider, kFinishTime);
    if (static_cast<std::int32_t>(finishTime) < 0 || at(rider, kState) != kInTheAir) {
        falls.erase(rider);
        return false;
    }

    Fall& fall = falls[rider];
    if (fall.finishTime != finishTime) {
        fall = {finishTime, 0};
    }
    return ++fall.asked > kLongestFall;
}

void hasComeToRest(RetrickyGuestFunction original) {
    GameCall call;
    if (race && fallsForEver(call.ecx())) {
        call.finish(0, 1);
    } else {
        original();
    }
}

// ---- Records ----

std::span<std::byte> recordsInGame(std::uint32_t course) {
    const auto address =
        kFirstRecords + course * static_cast<std::uint32_t>(custom_map_records::kSize);
    return {static_cast<std::byte*>(memory().hostPointer(address)), custom_map_records::kSize};
}

custom_map_records::Block readRecords(std::uint32_t course) {
    custom_map_records::Block block{};
    std::ranges::copy(recordsInGame(course), std::as_writable_bytes(std::span(block)).begin());
    return block;
}

void writeRecords(std::uint32_t course, const custom_map_records::Block& block) {
    std::ranges::copy(std::as_bytes(std::span(block)), recordsInGame(course).begin());
}

// Beside the game's saves, whose folder is known once the game has started.
custom_map_records::Records& recordsFile() {
    if (!records) {
        records.emplace(retricky::kernel::hostPath("\\??\\U:\\custom_map_records.json")
                            .value_or("custom_map_records.json"));
    }
    return *records;
}

void showRecordsOf(std::size_t map) {
    const std::uint32_t course = memory().read32(kChosenCourse);
    if (swappedRecords || course >= kCoursesWithRecords) {
        return;
    }
    swappedRecords = SwappedRecords{map, course, readRecords(course)};
    const custom_map_records::Block* ofMap = recordsFile().find(maps[map].folder);
    writeRecords(course, ofMap ? *ofMap : custom_map_records::emptied(swappedRecords->ofCourse));
}

void keepRecords() {
    const Map& map = maps[swappedRecords->map];
    recordsFile().keep(map.folder, map.title, readRecords(swappedRecords->course));
}

void showCoursesRecords() {
    if (swappedRecords) {
        // The player has entered a name for a new record since the results.
        if (swappedRecords->hasResults) {
            keepRecords();
        }
        writeRecords(swappedRecords->course, swappedRecords->ofCourse);
        swappedRecords.reset();
    }
}

// The end of an event. After a save, the map's records have to be put back first.
void writeResults(RetrickyGuestFunction original) {
    if (race) {
        showRecordsOf(race->map);
    }
    original();
    if (swappedRecords) {
        swappedRecords->hasResults = true;
        keepRecords();
    }
}

// ---- Pictures ----

// The preview of a map, or the picture for maps without one. Keeps the last one read.
Image previewOf(std::size_t number) {
    static std::optional<std::size_t> lastRead;
    static Image picture;
    if (lastRead != number) {
        lastRead = number;
        const std::filesystem::path& preview = maps[number].preview;
        picture = preview.empty() ? nullptr : r3_menu::readPicture(preview);
        if (!picture) {
            picture = r3_menu::readPicture(folders.pictures / "no-preview.png");
        }
    }
    return picture;
}

// Finds the texture that the video on this venue's screen is shown with.
void showPreviewOn(std::uint32_t screen) {
    venuePicture = {};
    const std::uint32_t videos = at(inGame(kMenus), kVideos);
    const std::uint32_t renderer = inGame(kRenderer);
    const auto video = std::bit_cast<std::int32_t>(at(screen, kVideoOfScreen));
    if (videos == 0 || renderer == 0 || video < 0) {
        return;
    }

    const std::uint32_t place = videos + 4 * static_cast<std::uint32_t>(video);
    const bool isReady = std::bit_cast<std::int32_t>(at(place, kFirstVideoReady)) > 0;
    const std::uint32_t player = at(place, kFirstPlayer);
    if (!isReady || player == 0) {
        return;
    }

    const std::uint32_t number = memory().read16(player + kPlayersTexture);
    if (number >= at(renderer, kTextureCount)) {
        return;
    }
    const std::uint32_t texture = renderer + kFirstTexture + number * kTextureSize;
    constexpr std::uint32_t kPixels = 4; // In a texture's header.
    venuePicture.pixels = {at(at(texture, kTextureHeader), kPixels), at(texture, kTexturePixels)};
    venuePicture.image = previewOf(chosen->map);
}

void drawVenueScreen(RetrickyGuestFunction original) {
    if (!chosen) {
        venuePicture = {};
    } else {
        const std::uint32_t screen = GameCall().ecx();
        const auto venue = static_cast<std::uint32_t>(chosen->venue);
        if (at(inGame(kMenus), kVenueScreens + 4 * venue) == screen) {
            showPreviewOn(screen);
        }
    }
    original();
}

// ---- The list ----

void openList(std::uint32_t menu, int venue) {
    const bool isChosenHere = chosen && chosen->venue == venue;
    marked = isChosenHere ? static_cast<int>(chosen->map) : 0;
    listIsOpen = true;
    up.ignoreUntilReleased();
    down.ignoreUntilReleased();
    showMap(menu, lineInView(menu), maps[static_cast<std::size_t>(marked)]);
    r3_menu::showPrompts(menu, r3_menu::kListPrompts);
}

void closeList(std::uint32_t menu, int venue) {
    listIsOpen = false;
    waitsForRelease = true;
    const std::uint32_t line = lineInView(menu);
    if (chosen && chosen->venue == venue) {
        showMap(menu, line, maps[chosen->map]);
    } else {
        showVenueAgain(menu, line);
    }
    r3_menu::showPrompts(menu, r3_menu::kMenuPrompts);
}

void moveInList(std::uint32_t menu, int by) {
    const int count = static_cast<int>(maps.size());
    marked = (marked + by + count) % count;
    showMap(menu, lineInView(menu), maps[static_cast<std::size_t>(marked)]);
    if (count > 1) {
        r3_menu::playMoveSound(menu);
    }
}

void useList(std::uint32_t menu, int venue, const r3_menu::Held& held,
             const r3_menu::Held& before) {
    if (up.counts(held.up)) {
        moveInList(menu, -1);
    } else if (down.counts(held.down)) {
        moveInList(menu, 1);
    }

    if (held.select && !before.select) {
        chosen = Choice{static_cast<std::size_t>(marked), venue};
        log("\"" + maps[chosen->map].title + "\" is picked");
        closeList(menu, venue);
    } else if ((held.back && !before.back) || (held.open && !before.open)) {
        closeList(menu, venue);
    }
}

// Each frame of any menu. While the list is open, Select Venue itself does not run, and
// so does not see what is pressed.
void updateMenu(RetrickyGuestFunction original) {
    GameCall call;
    const std::uint32_t menu = call.ecx();
    if (!isSelectVenue(menu)) {
        original();
        return;
    }

    const r3_menu::Held held = r3_menu::readHeld();
    const r3_menu::Held before = std::exchange(heldBefore, held);
    const std::optional<int> venue = venueOf(lineInView(menu));
    if (changedTitle.menu == menu) {
        keepTitleCentred();
    }

    waitsForRelease = waitsForRelease && (held.select || held.back || held.open);
    if (waitsForRelease) {
        call.finish(0);
    } else if (listIsOpen && venue) {
        useList(menu, *venue, held, before);
        call.finish(0);
    } else if (held.open && !before.open && venue && eventHasMaps()) {
        openList(menu, *venue);
        call.finish(0);
    } else {
        original();
    }
}

// While the list is open it takes the place of the title in view.
void drawText(RetrickyGuestFunction original) {
    GameCall call;
    if (listIsOpen && changedTitle.line == call.ecx()) {
        listIsDrawn = memory().read8(call.ecx() + game_menus::kLineVisible) != 0;
        call.finish(0);
    } else {
        original();
    }
}

// ---- Select Venue itself ----

void enterVenues(RetrickyGuestFunction original) {
    const std::uint32_t menu = GameCall().ecx();
    showCoursesRecords();
    raceTheCourseItself();
    listIsOpen = false;
    original();
    showChosenMapAgain(menu);
}

void returnToVenues(RetrickyGuestFunction original) {
    const std::uint32_t menu = GameCall().ecx();
    showCoursesRecords();
    listIsOpen = false;
    original();
    showChosenMapAgain(menu);
}

// Another venue in view: the map picked was for the one before.
void otherVenueInView(RetrickyGuestFunction original) {
    const GameCall call;
    const std::uint32_t before = call.argument(0);
    if (changedTitle.menu == call.ecx() && changedTitle.line == before && before != 0) {
        chosen.reset();
        showVenueAgain(call.ecx(), before);
    }
    original();
}

void acceptVenue(RetrickyGuestFunction original) {
    const std::optional<int> venue = venueOf(lineInView(GameCall().ecx()));
    showCoursesRecords();
    raceTheCourseItself();
    const bool isMap = chosen && venue == chosen->venue && eventHasMaps() &&
                       raceMap(chosen->map, courseOf(*venue));
    original();
    if (isMap) {
        showRecordsOf(chosen->map); // Now the game has set the course.
    }
}

// The game's save has the records of its own courses.
void saveGame(RetrickyGuestFunction original) {
    showCoursesRecords();
    original();
}

} // namespace

void prepare(const Folders& given, mod_choices::Choices& modChoices) {
    folders = given;
    maps = custom_map_packages::findMaps(folders.maps);
    mod_choices::Folders found;
    for (const Map& map : maps) {
        found.push_back(map.folder);
    }
    const std::set<std::string> on = modChoices.startWith(ModCategory::kMaps, found);
    std::erase_if(maps, [&on](const Map& map) { return !on.contains(map.folder); });

    for (const Map& map : maps) {
        log("Found \"" + map.title + "\" by " + map.author + " in " + map.folder);
    }
}

bool runInstead(std::uint32_t function, RetrickyGuestFunction original) {
    if (maps.empty()) {
        return false;
    }

    switch (function) {
    case kHasComeToRest:
        hasComeToRest(original);
        return true;
    case kGiveEffect:
        giveEffect(original);
        return true;
    case kWriteResults:
        writeResults(original);
        return true;
    case kDrawVenueScreen:
        drawVenueScreen(original);
        return true;
    case game_menus::kShowPrompts:
        showPrompts(original);
        return true;
    case game_menus::kUpdateMenu:
        updateMenu(original);
        return true;
    case game_menus::kMakePrompts:
        makePrompts(original);
        return true;
    case kAcceptVenue:
        acceptVenue(original);
        return true;
    case kEnterVenues:
        enterVenues(original);
        return true;
    case kReturnToVenues:
        returnToVenues(original);
        return true;
    case kOtherVenueInView:
        otherVenueInView(original);
        return true;
    case game_menus::kDrawText:
        drawText(original);
        return true;
    case kSaveGame:
        saveGame(original);
        return true;
    default:
        return false;
    }
}

void menuIsShown(std::uint32_t menu) {
    if (!isSelectVenue(menu)) {
        changedTitle = {};
        listIsOpen = false;
    }
}

void drawList(float menuZoom) {
    if (!std::exchange(listIsDrawn, false) || !listIsOpen) {
        return;
    }

    menu_list::View view;
    for (const Map& map : maps) {
        view.titles.push_back(map.title);
    }
    view.marked = marked;
    view.zoom = menuZoom;
    r3_menu::drawList(std::move(view), changedTitle.line, firstRow);
}

Image pictureInPlaceOf(std::uint32_t pixels) {
    // The same memory can be named by more than one address.
    constexpr std::uint32_t kInMemory = 0x03FFFFFF;
    const auto isIt = [pixels](std::uint32_t address) {
        return address != 0 && (address & kInMemory) == (pixels & kInMemory);
    };
    if (!venuePicture.image || !std::ranges::any_of(venuePicture.pixels, isIt)) {
        return nullptr;
    }
    return venuePicture.image;
}

} // namespace custom_maps

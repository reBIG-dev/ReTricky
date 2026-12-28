// See custom_maps.h.
//
// Select Venue shows ten venues. Its object starts with the address of its table of
// methods, and has the list of the venues' titles (kTitleList), the text below
// (kDescription) and the list of button prompts (kPrompts). The title in view belongs to
// a line of text, whose number says which venue it is.

#include "custom_maps.h"

#include "custom_map_list.h"
#include "custom_map_packages.h"
#include "custom_map_records.h"
#include "game_call.h"
#include "game_input.h"
#include "game_pictures.h"
#include "own_pictures.h"

#include "retricky/core/log.h"
#include "retricky/input/button_icons.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cstddef>
#include <fstream>
#include <initializer_list>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <unordered_map>
#include <utility>
#include <vector>

namespace custom_maps {
namespace {

using Clock = std::chrono::steady_clock;
using custom_map_packages::Map;
using Image = std::shared_ptr<const game_window::TextureImage>;

// ---- The game's functions and objects ----

// Those that ReTricky runs something around (WRAPPED_FUNCTIONS in tools/lifter/lift.py).
constexpr std::uint32_t kHasComeToRest = 0x00031980;
constexpr std::uint32_t kGiveEffect = 0x00049960;
constexpr std::uint32_t kWriteResults = 0x0006C9A0;
constexpr std::uint32_t kDrawVenueScreen = 0x000812D0;
constexpr std::uint32_t kShowPrompts = 0x00085000;
constexpr std::uint32_t kUpdateMenu = 0x00085D50;
constexpr std::uint32_t kMakePrompts = 0x00086170;
constexpr std::uint32_t kAcceptVenue = 0x000987A0;
constexpr std::uint32_t kEnterVenues = 0x00099530;
constexpr std::uint32_t kReturnToVenues = 0x000995E0;
constexpr std::uint32_t kOtherVenueInView = 0x00099600;
constexpr std::uint32_t kDrawText = 0x000A68B0;
constexpr std::uint32_t kSaveGame = 0x000E5990;
constexpr std::uint32_t kFindText = 0x0014FEC0;

// Others that it calls. All are methods.
constexpr std::uint32_t kDescribeVenue = 0x00098A40;  // Of Select Venue: (title)
constexpr std::uint32_t kFirstPrompt = 0x000A3940;    // Of a list: (0)
constexpr std::uint32_t kSizePicture = 0x000A41C0;    // Of a picture: (width, height, shape)
constexpr std::uint32_t kSetPrompt = 0x000A4410;      // Of a prompt: (shape, number of its text)
constexpr std::uint32_t kSetDescription = 0x000A67E0; // Of the text below: (number of the text)
constexpr std::uint32_t kMeasureText = 0x000C2940;    // Of a font: (text, box, letter size)

// The game's main object, and what it has.
constexpr std::uint32_t kGame = 0x001E3C7C;
constexpr std::uint32_t kCourseFiles = 0x64;
constexpr std::uint32_t kRenderer = 0x720;
constexpr std::uint32_t kMenus = 0x730;
constexpr std::uint32_t kMenuSounds = 0x9C; // In the menus.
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
constexpr std::uint32_t kTitleList = 0x34;
constexpr std::uint32_t kPrompts = 0x40;
constexpr std::uint32_t kDescription = 0x44;
constexpr std::uint32_t kTitleInView = 0x120; // In the list of titles, and the next.
constexpr std::uint32_t kMoveSound = 0xF1;

// A line of text.
constexpr std::uint32_t kLineNumber = 0x4;
constexpr std::uint32_t kLineVisible = 0x11;
constexpr std::uint32_t kLineLeft = 0x70;
constexpr std::uint32_t kLineEnabled = 0x92;
constexpr std::uint32_t kMarkedColour = 0x94;       // Four floats.
constexpr std::uint32_t kMarkedLockedColour = 0xC4; // The same, for a locked venue.
constexpr std::uint32_t kLineFont = 0xF0;
constexpr std::uint32_t kLetterSize = 0xF8;
constexpr std::uint32_t kLineText = 0x104;
// Places of methods in its table.
constexpr std::uint32_t kEnableLine = 0x7C;
constexpr std::uint32_t kSetLineText = 0xA8;

// The button prompts. A menu shows those of its list whose bits are set. Select Venue
// has no use for the one that says "accept" elsewhere, which becomes "custom maps".
constexpr std::uint32_t kVenuePrompts = 0x200A; // Select, previous and options.
constexpr std::uint32_t kListPrompts = 0x000A;  // Select and previous.
constexpr std::uint32_t kMapsPrompt = 0x4000;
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

// The numbers of ReTricky's own texts, past those in the language file.
constexpr std::uint32_t kPromptTextNumber = 0x7F00;
constexpr std::uint32_t kDescriptionNumber = 0x7F01;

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

// ---- Reading, writing and calling the game ----

retricky::core::GuestMemory& memory() {
    return GameCall::memory();
}

std::uint32_t at(std::uint32_t object, std::uint32_t place) {
    return object != 0 ? memory().read32(object + place) : 0;
}

std::uint32_t inGame(std::uint32_t place) {
    return at(memory().read32(kGame), place);
}

float readFloat(std::uint32_t address) {
    return std::bit_cast<float>(memory().read32(address));
}

void writeFloat(std::uint32_t address, float value) {
    memory().write32(address, std::bit_cast<std::uint32_t>(value));
}

std::uint32_t asArgument(float value) {
    return std::bit_cast<std::uint32_t>(value);
}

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

// Calls one of the game's methods and leaves the registers as they were.
std::uint32_t callMethod(std::uint32_t function, std::uint32_t object,
                         std::initializer_list<std::uint32_t> arguments) {
    RetrickyRegisters before{};
    retricky_read_registers(&before);
    RetrickyRegisters registers = before;
    registers.ecx = object;
    retricky_write_registers(&registers);
    const std::uint32_t result = retricky_call_guest_function(function, arguments.begin(),
                                                              static_cast<int>(arguments.size()));
    retricky_write_registers(&before);
    return result;
}

// The same for the method at this place in the object's table.
void callFromTable(std::uint32_t object, std::uint32_t place, std::uint32_t argument) {
    if (object != 0) {
        callMethod(at(at(object, 0), place), object, {argument});
    }
}

// Memory of the game's for ReTricky's texts and for what its functions write.
class SharedMemory {
  public:
    static constexpr std::uint32_t kMostCharacters = 1000; // Of the description.

    // Not before the game has started.
    std::uint32_t title() {
        return start();
    }
    std::uint32_t numbers() {
        return start() + 0x100;
    }
    std::uint32_t prompt() {
        return start() + 0x140;
    }
    std::uint32_t description() {
        return start() + 0x200;
    }

    void writeTitle(std::string_view text) {
        const std::string_view shown = text.substr(0, 0xFF);
        for (std::uint32_t i = 0; i < shown.size(); ++i) {
            memory().write8(title() + i, static_cast<std::uint8_t>(shown[i]));
        }
        memory().write8(title() + static_cast<std::uint32_t>(shown.size()), 0);
    }

    // As in the language file: two bytes for a character.
    void writeWide(std::uint32_t address, std::string_view text) {
        const std::string_view shown = text.substr(0, kMostCharacters);
        for (std::uint32_t i = 0; i < shown.size(); ++i) {
            memory().write16(address + 2 * i, static_cast<std::uint8_t>(shown[i]));
        }
        memory().write16(address + 2 * static_cast<std::uint32_t>(shown.size()), 0);
    }

  private:
    std::uint32_t start() {
        constexpr std::uint32_t kSize = 0x1000;
        if (start_ == 0) {
            start_ = retricky::kernel::allocateContiguousMemory(kSize);
        }
        return start_;
    }

    std::uint32_t start_ = 0;
};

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

// What the player holds down in the menu.
struct Held {
    bool open = false;
    bool select = false;
    bool back = false;
    bool up = false;
    bool down = false;
};

// Up or down: counts once when it is pressed, and again and again while it is held.
class Repeating {
  public:
    // Until it has been let go of, it does not count.
    void ignoreUntilReleased() {
        held_ = true;
        next_ = Clock::time_point::max();
    }

    bool counts(bool held) {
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

  private:
    bool held_ = false;
    Clock::time_point next_;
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
SharedMemory shared;

std::optional<Choice> chosen;
ChangedTitle changedTitle;
bool hasPrompt = false; // Select Venue shows "custom maps".

bool listIsOpen = false;
bool listIsDrawn = false; // In this frame.
int marked = 0;
int firstRow = 0;
Held heldBefore;
bool waitsForRelease = false; // Of the button that closed the list.
Repeating up;
Repeating down;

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

std::uint32_t titleInView(std::uint32_t menu) {
    return at(at(menu, kTitleList), kTitleInView);
}

std::optional<int> venueOf(std::uint32_t line) {
    const std::uint32_t venue = at(line, kLineNumber) & 0xFF;
    if (line == 0 || venue >= kVenues) {
        return std::nullopt;
    }
    return static_cast<int>(venue);
}

std::uint32_t courseOf(int venue) {
    return memory().read8(kCourseOfVenue + static_cast<std::uint32_t>(venue));
}

// ---- A map's title and description on Select Venue ----

// How wide a text is in this line's letters, or 0 if that is not known.
float widthOf(std::uint32_t line, std::uint32_t text) {
    const std::uint32_t font = at(line, kLineFont);
    if (font == 0 || text == 0) {
        return 0;
    }

    // Left, top, right and bottom.
    const std::uint32_t box = shared.numbers();
    callMethod(kMeasureText, font, {text, box, at(line, kLetterSize)});
    const auto left = std::bit_cast<std::int32_t>(memory().read32(box));
    const auto right = std::bit_cast<std::int32_t>(memory().read32(box + 8));
    return static_cast<float>(std::max(right - left, 0));
}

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
    shared.writeTitle(map.title);
    callFromTable(line, kSetLineText, shared.title());
    callFromTable(line, kEnableLine, 1);
    centreTitle();

    shared.writeWide(shared.description(), descriptionOf(map));
    if (const std::uint32_t description = at(menu, kDescription)) {
        callMethod(kSetDescription, description, {kDescriptionNumber});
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
        callFromTable(line, kSetLineText, memory().read32(course + kCourseName));
        callFromTable(line, kEnableLine, changedTitle.enabled);
        changedTitle = {};
    }

    if (titleInView(menu) == line) {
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

    const std::uint32_t line = titleInView(menu);
    if (chosen && venueOf(line) == chosen->venue) {
        showMap(menu, line, maps[chosen->map]);
    }
}

// ---- The "custom maps" prompt ----

std::uint32_t findPrompt(std::uint32_t menu, std::uint32_t bit) {
    const std::uint32_t list = at(menu, kPrompts);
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

// The screen makes its prompts anew each time it comes back, so this is done every time
// they are shown.
void setUpPrompt(std::uint32_t menu) {
    const std::uint32_t prompt = findPrompt(menu, kMapsPrompt);
    hasPrompt = prompt != 0;
    if (!hasPrompt) {
        return;
    }

    shared.writeWide(shared.prompt(), "custom maps");
    callMethod(kSetPrompt, prompt, {kLeftStickShape, kPromptTextNumber});
    if (const std::uint32_t picture = at(prompt, kPromptPicture)) {
        const std::uint32_t size = asArgument(kPromptPictureSize);
        callMethod(kSizePicture, picture, {size, size, kLeftStickShape});
    }

    // White and lined up at the right, as the game finishes its own.
    for (std::uint32_t i = 0; i < 4; ++i) {
        writeFloat(shared.numbers() + 4 * i, 1.0f);
    }
    callFromTable(prompt, kSetPromptColour, shared.numbers());
    if (const std::uint32_t text = at(prompt, kPromptText)) {
        memory().write8(text + kAlignRight, 1);
    }
}

void makePrompts(RetrickyGuestFunction original) {
    const GameCall call;
    if (isSelectVenue(call.ecx()) && eventHasMaps() && call.argument(0) == kVenuePrompts) {
        call.setArgument(0, kVenuePrompts | kMapsPrompt);
    }
    original();
}

void showPrompts(RetrickyGuestFunction original) {
    const GameCall call;
    if (!isSelectVenue(call.ecx())) {
        // Another screen takes over, and what is known of Select Venue is gone with it.
        hasPrompt = false;
        changedTitle = {};
        listIsOpen = false;
    } else if (call.argument(0) == kVenuePrompts && eventHasMaps()) {
        setUpPrompt(call.ecx());
        if (hasPrompt) {
            call.setArgument(0, kVenuePrompts | kMapsPrompt);
        }
    }
    original();
}

void findText(RetrickyGuestFunction original) {
    GameCall call;
    const std::uint32_t number = call.argument(1);
    if (number == kPromptTextNumber) {
        call.finish(0, shared.prompt()); // The caller removes the arguments.
    } else if (number == kDescriptionNumber) {
        call.finish(0, shared.description());
    } else {
        original();
    }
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

// Read once, as smooth when shown small as when shown large.
Image readPicture(const std::filesystem::path& file) {
    using Surface = std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)>;
    const std::u8string path = file.u8string();
    const Surface loaded(SDL_LoadPNG(std::string(path.begin(), path.end()).c_str()),
                         SDL_DestroySurface);
    const Surface picture(loaded ? SDL_ConvertSurface(loaded.get(), SDL_PIXELFORMAT_RGBA32)
                                 : nullptr,
                          SDL_DestroySurface);
    if (!picture) {
        warn(std::string(path.begin(), path.end()) + " could not be read: " + SDL_GetError());
        return nullptr;
    }
    return std::make_shared<const game_window::TextureImage>(
        own_pictures::withSmallerLevels(*picture, 1));
}

// The preview of a map, or the picture for maps without one. Keeps the last one read.
Image previewOf(std::size_t number) {
    static std::optional<std::size_t> lastRead;
    static Image picture;
    if (lastRead != number) {
        lastRead = number;
        const std::filesystem::path& preview = maps[number].preview;
        picture = preview.empty() ? nullptr : readPicture(preview);
        if (!picture) {
            picture = readPicture(folders.pictures / "no-preview.png");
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

// The sound of moving through the game's own lists.
void playMoveSound(std::uint32_t menu) {
    constexpr std::uint32_t kPlay = 0x24; // A method's place in its table.
    const std::uint32_t list = at(menu, kTitleList);
    if (list != 0) {
        const auto sound = static_cast<std::int8_t>(memory().read8(list + kMoveSound));
        callFromTable(at(inGame(kMenus), kMenuSounds), kPlay,
                      static_cast<std::uint32_t>(static_cast<std::int32_t>(sound)));
    }
}

void openList(std::uint32_t menu, int venue) {
    const bool isChosenHere = chosen && chosen->venue == venue;
    marked = isChosenHere ? static_cast<int>(chosen->map) : 0;
    listIsOpen = true;
    up.ignoreUntilReleased();
    down.ignoreUntilReleased();
    showMap(menu, titleInView(menu), maps[static_cast<std::size_t>(marked)]);
    callMethod(kShowPrompts, menu, {kListPrompts});
}

void closeList(std::uint32_t menu, int venue) {
    listIsOpen = false;
    waitsForRelease = true;
    const std::uint32_t line = titleInView(menu);
    if (chosen && chosen->venue == venue) {
        showMap(menu, line, maps[chosen->map]);
    } else {
        showVenueAgain(menu, line);
    }
    callMethod(kShowPrompts, menu, {kVenuePrompts});
}

void moveInList(std::uint32_t menu, int by) {
    const int count = static_cast<int>(maps.size());
    marked = (marked + by + count) % count;
    showMap(menu, titleInView(menu), maps[static_cast<std::size_t>(marked)]);
    if (count > 1) {
        playMoveSound(menu);
    }
}

void useList(std::uint32_t menu, int venue, const Held& held, const Held& before) {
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
        hasPrompt = false; // Going back to an earlier menu does not show its prompts again.
        original();
        return;
    }

    const Held held = readHeld();
    const Held before = std::exchange(heldBefore, held);
    const std::optional<int> venue = venueOf(titleInView(menu));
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
        listIsDrawn = memory().read8(call.ecx() + kLineVisible) != 0;
        call.finish(0);
    } else {
        original();
    }
}

struct Letters {
    game_pictures::Font font;
    std::uint64_t contentHash = 0;
    Image picture;
};

std::optional<Letters> readLetters() {
    game_pictures::Reader reader(folders.gameData);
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
    const std::optional<int> venue = venueOf(titleInView(GameCall().ecx()));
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

void prepare(const Folders& given) {
    folders = given;
    maps = custom_map_packages::findMaps(folders.maps);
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
    case kShowPrompts:
        showPrompts(original);
        return true;
    case kUpdateMenu:
        updateMenu(original);
        return true;
    case kMakePrompts:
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
    case kDrawText:
        drawText(original);
        return true;
    case kSaveGame:
        saveGame(original);
        return true;
    case kFindText:
        findText(original);
        return true;
    default:
        return false;
    }
}

void drawList(float menuZoom) {
    if (!std::exchange(listIsDrawn, false) || !listIsOpen) {
        return;
    }
    static const std::optional<Letters> letters = readLetters();
    static const Image arrow = readPicture(folders.pictures / "arrow.png");
    static const Image track = readPicture(folders.pictures / "track.png");
    static const Image slider = readPicture(folders.pictures / "slider.png");

    custom_map_list::View view;
    for (const Map& map : maps) {
        view.titles.push_back(map.title);
    }
    firstRow = custom_map_list::firstShown(firstRow, marked, static_cast<int>(maps.size()));
    view.first = firstRow;
    view.marked = marked;
    view.letterSize = readFloat(changedTitle.line + kLetterSize);
    view.zoom = menuZoom;

    custom_map_list::Pictures pictures{arrow, track, slider, nullptr};
    if (letters) {
        // ReTricky's letters or the player's own, if there are any (see own_pictures.h).
        pictures.letters = own_pictures::replacementFor(letters->contentHash);
        if (!pictures.letters) {
            pictures.letters = letters->picture;
        }
    }
    custom_map_list::draw(view, letters ? letters->font : game_pictures::Font{}, pictures);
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

bool promptIsShown() {
    return hasPrompt && !listIsOpen;
}

Image promptSheet() {
    if (!promptIsShown()) {
        return nullptr;
    }

    static const Image sheet = [] {
        // The sheet is 256 pixels wide and high in the game, and larger here. The place is
        // that of the left stick on it.
        constexpr int kLarger = 4;
        constexpr int kSize = 256 * kLarger;
        constexpr SDL_Rect kPlace = {97 * kLarger, 178 * kLarger, 34 * kLarger, 34 * kLarger};
        constexpr std::uint32_t kSmallestWidth = 128;

        using Surface = std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)>;
        const std::u8string path = (folders.pictures / "r3.png").u8string();
        const Surface button(SDL_LoadPNG(std::string(path.begin(), path.end()).c_str()),
                             SDL_DestroySurface);
        const Surface whole(SDL_CreateSurface(kSize, kSize, SDL_PIXELFORMAT_RGBA32),
                            SDL_DestroySurface);
        if (!button || !whole) {
            warn("The picture of R3 could not be read");
            return Image();
        }
        retricky::input::drawFitted(button.get(), whole.get(), kPlace);
        return Image(std::make_shared<const game_window::TextureImage>(
            own_pictures::withSmallerLevels(*whole, kSmallestWidth)));
    }();
    return sheet;
}

} // namespace custom_maps

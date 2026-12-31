#include "retricky/settings/setting_list.h"

#include "retricky/settings/discord_application.h"

#include <algorithm>
#include <cstddef>
#include <utility>

namespace retricky::settings {

namespace {

// Longer names of the player's files would not fit on a row.
std::string shortened(const std::string& name) {
    constexpr std::size_t kLongest = 16;
    if (name.size() <= kLongest) {
        return name;
    }

    // Not in the middle of a letter that takes several bytes.
    std::size_t end = kLongest - 3;
    while (end > 0 && (static_cast<unsigned char>(name[end]) & 0xC0) == 0x80) {
        --end;
    }
    return name.substr(0, end) + "...";
}

// Adds a choice. Two mods can have the same name for something: the second then gets a 2.
void addWithOwnLabel(std::vector<Choice>& choices, const std::string& value,
                     const std::string& name) {
    const std::string label = shortened(name);
    std::string own = label;
    const auto isTaken = [&own](const Choice& choice) { return choice.label == own; };
    for (int number = 2; std::any_of(choices.begin(), choices.end(), isTaken); ++number) {
        own = label + " " + std::to_string(number);
    }
    choices.push_back({value, own});
}

// Where the game's own pictures give way to others: ReTricky's or the player's.
void addTextureReplacement(std::vector<Setting>& list, const PlayersFiles& files) {
    const auto add = [&list](std::string name, std::string note, std::vector<Choice> choices,
                             std::function<std::string(const GameSettings&)> read,
                             std::function<void(GameSettings&, const std::string&)> write) {
        Setting setting{"graphics",         std::move(name), std::move(note),
                        std::move(choices), std::move(read), std::move(write)};
        setting.heading = "Texture Replacement";
        list.push_back(std::move(setting));
    };

    const std::vector<Choice> offOrReTricky = {{"off", "Off"}, {"on", "ReTricky"}};

    // Both the size of the menus and the pictures in them.
    add(
        "Menus",
        "ReTricky: the menus a little larger, with the border round their panels off the screen, "
        "as a TV showed them, and your own pictures from the folder user-data, pictures. Off: the "
        "original menus, border filled in.",
        offOrReTricky,
        [](const GameSettings& values) { return std::string(values.newMenus ? "on" : "off"); },
        [](GameSettings& values, const std::string& value) { values.newMenus = value == "on"; });

    add(
        "Text",
        "ReTricky: sharp new letters in the menus and the race HUD. Off: the game's own letters.",
        offOrReTricky,
        [](const GameSettings& values) { return std::string(values.hdText ? "on" : "off"); },
        [](GameSettings& values, const std::string& value) { values.hdText = value == "on"; });

    // A pack that was taken away shows Off, but is remembered.
    const std::vector<std::string>& packs = files.texturePacks;
    std::vector<Choice> packChoices = {{"", "Off"}};
    for (const std::string& pack : packs) {
        packChoices.push_back({pack, shortened(pack)});
    }

    add(
        "Texture Pack",
        packs.empty()
            ? "No texture packs found. Put the folder of a pack, unzipped, in the folder mods, "
              "texturepacks, and open this screen again."
            : "The packs in the folder mods, texturepacks, each in a folder of its own. Where a "
              "pack has no picture, the game's own is shown. The first race on a course can take "
              "a moment to show them all.",
        packChoices,
        [packs](const GameSettings& values) {
            const bool there =
                std::find(packs.begin(), packs.end(), values.texturePack) != packs.end();
            return there ? values.texturePack : std::string();
        },
        [](GameSettings& values, const std::string& value) { values.texturePack = value; });
    list.back().matters = [anyPacks = !packs.empty()](const GameSettings&) { return anyPacks; };

    const std::vector<std::string>& pictures = files.titlePictures;
    std::vector<Choice> titleChoices = {{kTitleArtworkOff, "Off"},
                                        {kTitleArtworkReTricky, "ReTricky"}};
    for (const std::string& picture : pictures) {
        addWithOwnLabel(titleChoices, picture, titlePictureLabel(picture, pictures));
    }
    if (files.hasTitleRotation) {
        titleChoices.push_back({kTitleArtworkInRotation, "In rotation"});
    }

    add(
        "Title Screen Artwork",
        "Title screens from UI mods, and your own pictures from the folder mods, ui, title. The "
        "launcher's Mods screen can let them take turns. ReTricky: the game's own picture, blended "
        "into a plain colour on wide screens. Off: as on the Xbox.",
        titleChoices,
        [pictures, hasRotation = files.hasTitleRotation](const GameSettings& values) {
            const bool inRotation = hasRotation && values.titleArtwork == kTitleArtworkInRotation;
            return inRotation || values.titleArtwork == kTitleArtworkOff
                       ? values.titleArtwork
                       : titlePictureFor(values.titleArtwork, pictures)
                             .value_or(kTitleArtworkReTricky);
        },
        [](GameSettings& values, const std::string& value) { values.titleArtwork = value; });
}

// The cameras for races. A preset that was taken away shows SSX Tricky, but is remembered.
Setting cameraPresetSetting(const std::vector<CameraPresetFile>& presets) {
    std::vector<Choice> choices = {{"", "SSX Tricky"}};
    for (const CameraPresetFile& preset : presets) {
        addWithOwnLabel(choices, preset.file, preset.name);
    }

    Setting setting{
        "gameplay",
        "Camera Presets",
        presets.empty()
            ? "No camera presets found. Get one on the launcher's Community page, or put its file "
              "in the folder mods, ui, camera, and open this screen again."
            : "The cameras for races, from UI mods and the folder mods, ui, camera. Can be "
              "switched while racing. Choose between a preset's cameras in the pause menu, under "
              "1P Camera.",
        choices,
        [choices](const GameSettings& values) {
            const std::string& chosen = values.cameraPreset;
            const auto isChosen = [&](const Choice& choice) { return choice.value == chosen; };
            const bool there = std::any_of(choices.begin(), choices.end(), isChosen);
            return there ? chosen : std::string();
        },
        [](GameSettings& values, const std::string& value) { values.cameraPreset = value; }};
    setting.heading = "Camera";
    setting.experimental = true;
    setting.matters = [anyPresets = !presets.empty()](const GameSettings&) { return anyPresets; };
    return setting;
}

} // namespace

std::string labelOf(const Choice& choice, const GameSettings& values) {
    if (choice.button) {
        for (const ShownControl& shown : shownControls(values.controllerProfile)) {
            if (shown.control == *choice.button) {
                return shown.name;
            }
        }
    }
    return choice.label;
}

std::vector<Setting> describeSettings(const PlayersFiles& files) {
    const std::vector<Choice> onOff = {{"on", "On"}, {"off", "Off"}};
    auto onOffSetting = [&onOff](std::string tab, std::string name, std::string note,
                                 bool GameSettings::*field) {
        return Setting{std::move(tab),
                       std::move(name),
                       std::move(note),
                       onOff,
                       [field](const GameSettings& values) {
                           return std::string(values.*field ? "on" : "off");
                       },
                       [field](GameSettings& values, const std::string& value) {
                           values.*field = value == "on";
                       }};
    };

    // A slider from lowest to highest in steps, shown as percent.
    auto percentSetting = [](std::string tab, std::string name, std::string note, int lowest,
                             int highest, int step, int GameSettings::*field) {
        std::vector<Choice> choices;
        for (int value = lowest; value <= highest; value += step) {
            choices.push_back({std::to_string(value), std::to_string(value) + "%"});
        }

        Setting setting{
            std::move(tab),
            std::move(name),
            std::move(note),
            std::move(choices),
            [field](const GameSettings& values) { return std::to_string(values.*field); },
            [field](GameSettings& values, const std::string& value) {
                values.*field = std::stoi(value);
            }};
        setting.slider = true;
        return setting;
    };

    // A choice between texts, written to the file as they are.
    auto textSetting = [](std::string tab, std::string name, std::string note,
                          std::vector<Choice> choices, std::string GameSettings::*field) {
        return Setting{
            std::move(tab),
            std::move(name),
            std::move(note),
            std::move(choices),
            [field](const GameSettings& values) { return values.*field; },
            [field](GameSettings& values, const std::string& value) { values.*field = value; }};
    };

    // Marks a setting "(Experimental)": the game side is not fully tested yet.
    auto experimental = [](Setting setting) {
        setting.experimental = true;
        return setting;
    };

    // Puts a setting below a heading.
    auto under = [](std::string heading, Setting setting) {
        setting.heading = std::move(heading);
        return setting;
    };

    std::vector<Setting> list;

    // Display: the window, the screen and what fits on it. Rows under "Other" are those
    // that belong to none of the tab's other headings.
    const auto window = [&under](Setting setting) {
        return under("Window Settings", std::move(setting));
    };
    const auto hud = [&under](Setting setting) {
        return under("HUD Settings", std::move(setting));
    };
    // The rows that do nothing while the whole race HUD is off.
    const auto partOfHud = [&hud](Setting setting) {
        setting.matters = [](const GameSettings& values) { return values.raceHud; };
        return hud(std::move(setting));
    };
    const auto other = [&under](Setting setting) { return under("Other", std::move(setting)); };

    list.push_back(window(textSetting(
        "display", "Display Mode",
        "Windowed: the game in a window you can move and resize. Borderless: the whole "
        "screen, without a border, and other windows are a click away.",
        {{"windowed", "Windowed"}, {"borderless", "Borderless"}}, &GameSettings::windowMode)));

    list.push_back(window(textSetting(
        "display", "Screen Shape",
        "The shape of your screen. Wider shapes show more of the mountain at the sides, and "
        "the menus fill them too.",
        {{"4:3", "4:3"}, {"16:10", "16:10"}, {"16:9", "16:9"}, {"21:9", "21:9"}, {"32:9", "32:9"}},
        &GameSettings::aspect)));

    list.push_back(window(onOffSetting("display", "Vertical Sync",
                                       "On: each frame is shown whole, in step with your screen. "
                                       "Off: shown the moment it is ready. The controls feel a "
                                       "little quicker, but the picture can tear.",
                                       &GameSettings::verticalSync)));

    list.push_back(window(
        Setting{"display",
                "Frame Rate Limit",
                "The most frames shown a second. The game moves 60 times a second. Above 60, "
                "pictures in between are added for smoother movement: they ask more of your "
                "processor, and the controls feel up to one frame slower.",
                {{"30", "30"},
                 {"60", "60"},
                 {"120", "120"},
                 {"144", "144"},
                 {"165", "165"},
                 {"240", "240"},
                 {std::to_string(kUnlimitedFrameRate), "Unlimited"}},
                [](const GameSettings& values) { return std::to_string(values.frameRate); },
                [](GameSettings& values, const std::string& value) {
                    values.frameRate = std::stoi(value);
                }}));

    list.push_back(window(
        onOffSetting("display", "Steady Frame Rate",
                     "On: when your graphics card can't keep up with the frame rate, the render "
                     "quality goes down by itself, to 75% at the lowest. Off: it always stays at "
                     "your choice, even if the game slows down.",
                     &GameSettings::steadyFrameRate)));

    list.push_back(window(percentSetting("display", "Field of View",
                                         "How wide the camera sees, compared with the game's own "
                                         "(100%). Higher shows more around you.",
                                         kLowestFieldOfView, kHighestFieldOfView, 5,
                                         &GameSettings::fieldOfView)));

    list.push_back(hud(onOffSetting(
        "display", "Race HUD",
        "Everything the game shows over a race: your place, speed, time, score, tricks and the "
        "boost bar. Off: only the race. The pause menu and the tips still show.",
        &GameSettings::raceHud)));

    list.push_back(partOfHud(
        textSetting("display", "Race HUD Shape",
                    "How far out the race HUD spreads. 4:3 keeps it in the middle as on the Xbox; "
                    "Whole screen puts it at the screen's edges.",
                    {{"4:3", "4:3"},
                     {"16:10", "16:10"},
                     {"16:9", "16:9"},
                     {"21:9", "21:9"},
                     {"32:9", "32:9"},
                     {"full", "Whole screen"}},
                    &GameSettings::hudAspect)));

    list.push_back(partOfHud(experimental(percentSetting(
        "display", "Race HUD Size",
        "The size of the race HUD (times, tricks, the boost bar), compared with the game's own "
        "(100%).",
        kLowestHudSize, kHighestHudSize, 5, &GameSettings::hudSize))));

    list.push_back(partOfHud(
        onOffSetting("display", "Countdown",
                     "The green numbers and GO in the middle of the screen at the start of a race.",
                     &GameSettings::hudCountdown)));

    list.push_back(partOfHud(onOffSetting(
        "display", "Score", "Your score at the top right, and the points of each trick.",
        &GameSettings::hudScore)));

    list.push_back(partOfHud(onOffSetting(
        "display", "Timer",
        "The time of your race at the bottom left, and the differences at the checkpoints.",
        &GameSettings::hudTimer)));

    list.push_back(other(onOffSetting("display", "Cinematic Black Bars",
                                      "The black bars above and below the picture during the look "
                                      "at the course before a race. Off shows the whole picture.",
                                      &GameSettings::cinematicBars)));

    // Graphics: how the world and the pictures in it are drawn.
    const auto performance = [&under](Setting setting) {
        return under("Performance", std::move(setting));
    };
    const auto visuals = [&under](Setting setting) {
        return under("Visuals/Environment", std::move(setting));
    };

    list.push_back(performance(percentSetting(
        "graphics", "Render Quality",
        "How sharp the picture is. 100% fits the window. Less is faster and softer; 200% draws "
        "it twice as wide and tall and shrinks it for smoother edges, which asks four times as "
        "much of your graphics card.",
        kLowestRenderScale, kHighestRenderScale, 25, &GameSettings::renderScale)));

    list.push_back(performance(textSetting(
        "graphics", "Draw Distance",
        "How far ahead you can see. Original is the Xbox's own; Far sees twice as far and Max "
        "four times. It only shows where the course is open enough to see that far, and it "
        "gives your PC more to draw everywhere.",
        {{"original", "Original"}, {"far", "Far"}, {"max", "Max"}}, &GameSettings::drawDistance)));

    addTextureReplacement(list, files);

    list.push_back(visuals(textSetting(
        "graphics", "Sun Glare",
        "The glare when looking towards the sun. Xbox: as strong as on the Xbox. PS2: the same "
        "glare at half the strength, as in the PS2 version. Off: none.",
        {{"xbox", "Xbox"}, {"ps2", "PS2"}, {"off", "Off"}}, &GameSettings::sunGlare)));

    list.push_back(visuals(textSetting(
        "graphics", "Snow Look",
        "Xbox: the original bumpy, grainy snow. PS2: smooth, soft snow, as in the PS2 version.",
        {{"xbox", "Xbox"}, {"ps2", "PS2"}}, &GameSettings::snowLook)));

    list.push_back(visuals(textSetting(
        "graphics", "Weather",
        "How a race looks while it snows. Xbox: thick fog. PS2: clear, with the sky in view. "
        "Only shows when it snows: see Snowfall.",
        {{"xbox", "Xbox"}, {"ps2", "PS2"}}, &GameSettings::weather)));

    list.push_back(visuals(textSetting(
        "graphics", "Snowfall",
        "When it snows in a race. By chance: now and then on a few courses, as in the game. "
        "Always: every race, on every course. Never: no snow.",
        {{"chance", "By chance"}, {"always", "Always"}, {"never", "Never"}},
        &GameSettings::snowfall)));

    list.push_back(other(onOffSetting("graphics", "Sharper Textures",
                                      "16x anisotropic filtering: the ground and walls stay sharp "
                                      "into the distance. Off is the Xbox's own filtering.",
                                      &GameSettings::sharperTextures)));

    list.push_back(other(experimental(
        onOffSetting("graphics", "Soft Shadows",
                     "Softens the edges of shadows. Off gives hard edges, like the original game.",
                     &GameSettings::softShadows))));

    Setting softness = other(experimental(percentSetting(
        "graphics", "Shadow Softness",
        "How soft the soft shadows are. Turn on Soft Shadows to use it.", kLowestShadowSoftness,
        kHighestShadowSoftness, 5, &GameSettings::shadowSoftness)));
    softness.matters = [](const GameSettings& values) { return values.softShadows; };
    list.push_back(std::move(softness));

    // Gameplay: the camera and the cheats.
    // Third person is the only camera until first person is ready.
    if constexpr (kFirstPersonReady) {
        list.push_back(experimental(textSetting(
            "gameplay", "Camera View",
            "Third person: the camera stays behind your rider, as in the game. First person: "
            "races are seen from your rider's eyes.",
            {{"third", "Third person"}, {"first", "First person"}}, &GameSettings::camera)));
    }

    list.push_back(cameraPresetSetting(files.cameraPresets));

    // The cheats go last, so nothing else seems to be one.
    auto cheat = [&under](Setting setting) { return under("Cheats", std::move(setting)); };

    list.push_back(
        cheat(onOffSetting("gameplay", "Unlock everything",
                           "Every track, rider, outfit and board can be picked. Your save "
                           "is not changed: turn this off and your own unlocks are back.",
                           &GameSettings::unlockEverything)));

    // While one of these two cannot be used it shows Off, but it is remembered.
    Setting fullStats = cheat(onOffSetting(
        "gameplay", "Unlock full stats",
        "Your rider's Edging, Speed, Stability and Tricks at that rider's own limit, up to 49. "
        "Rivals and your save stay as they are. Counts from the next race or restart. Turn on "
        "Unlock everything to use it.",
        &GameSettings::fullStats));
    fullStats.read = [](const GameSettings& values) {
        return std::string(usesFullStats(values) ? "on" : "off");
    };
    fullStats.matters = [](const GameSettings& values) { return values.unlockEverything; };
    list.push_back(std::move(fullStats));

    Setting brokenStats = cheat(experimental(
        percentSetting("gameplay", "Unlock broken stats",
                       "Stat points for all four stats, past every rider's limit of 49. 200 is "
                       "wildly fast, 500 is out of control. Counts from the next race or restart. "
                       "Turn on Unlock full stats to use it.",
                       kLowestBrokenStats, kHighestBrokenStats, 5, &GameSettings::brokenStats)));
    for (Choice& choice : brokenStats.choices) {
        choice.label = choice.value; // Points, not percent.
    }
    brokenStats.choices.insert(brokenStats.choices.begin(),
                               {std::to_string(kBrokenStatsOff), "Off"});

    brokenStats.read = [](const GameSettings& values) {
        return std::to_string(brokenStatsInUse(values));
    };
    brokenStats.matters = usesFullStats;
    list.push_back(std::move(brokenStats));

    list.push_back(cheat(onOffSetting(
        "gameplay", "Always TRICKY",
        "All six TRICKY letters are lit from the start: boost all the way down and do uber "
        "tricks at every jump. Rivals and your save stay as they are. Can be switched while "
        "racing.",
        &GameSettings::alwaysTricky)));

    list.push_back(cheat(onOffSetting(
        "gameplay", "Always Boost",
        "Your boost bar never runs out: hold the boost button for as long as you like. No "
        "TRICKY letters are lit. Rivals and your save stay as they are. Can be switched while "
        "racing.",
        &GameSettings::alwaysBoost)));

    // Controls: the keys and buttons themselves are no settings, see controls.h.
    Setting swapBack = onOffSetting(
        "controls", "Swap menu back button",
        "The button that goes back in the game's menus, shown here. Off: Triangle on a PS2 "
        "controller, B on the others. On: Circle instead of Triangle, Y instead of B. The races "
        "stay the same.",
        &GameSettings::swapMenuBack);
    swapBack.button = [](const GameSettings& values) {
        return menuButtons(values.controllerProfile, values.swapMenuBack).back;
    };
    list.push_back(std::move(swapBack));

    Setting cameraButton{
        "controls",
        "Change camera button",
        "Goes to the next camera while you ride, like \"1P Camera\" in the pause menu. Each "
        "player's button changes their own camera. With Triangle (Y on the Xbox), late tricks "
        "are on the D-pad only, not on the left stick. Can be switched while racing.",
        // The full names of the stick clicks do not fit on a row with their pictures.
        {{"none", "None"},
         {describe(Control::kY).settingName, "Y", Control::kY},
         {describe(Control::kB).settingName, "B", Control::kB},
         {describe(Control::kLeftStickClick).settingName, "L Stick Click"},
         {describe(Control::kRightStickClick).settingName, "R Stick Click"}},
        [](const GameSettings& values) { return values.cameraButton; },
        [](GameSettings& values, const std::string& value) { values.cameraButton = value; }};
    cameraButton.button = [](const GameSettings& values) {
        return cameraButtonNamed(values.cameraButton);
    };
    list.push_back(std::move(cameraButton));

    // Misc: whatever fits nowhere else.
    const auto preference = [&under](Setting setting) {
        return under("Preferences", std::move(setting));
    };

    list.push_back(preference(onOffSetting(
        "misc", "Discord Rich Presence",
        "Shows your friends on Discord that you are playing ReTricky, with the track, the event "
        "and your rider. Needs the Discord app, and the game started with the launcher.",
        &GameSettings::discord)));
    list.back().matters = [](const GameSettings&) { return !kDiscordApplicationId.empty(); };

    list.push_back(preference(onOffSetting("misc", "Skip Intro Videos",
                                           "On: the game goes straight to the title screen. "
                                           "Counts from the next start.",
                                           &GameSettings::skipIntroVideos)));

    list.push_back(preference(onOffSetting("misc", "Show Frame Rate",
                                           "How many pictures a second you see, in the top left "
                                           "corner while you play and at the bottom of the F1 "
                                           "menu. Screenshots leave it out.",
                                           &GameSettings::showFrameRate)));

    auto folderButton = [&under](std::string name, std::string note, Folder folder) {
        Setting setting{"misc",
                        std::move(name),
                        std::move(note),
                        {{"open", "Open"}},
                        [](const GameSettings&) { return std::string("open"); },
                        [](GameSettings&, const std::string&) {}};
        setting.folder = folder;
        return under("Folders", std::move(setting));
    };

    list.push_back(
        folderButton("Screenshots", "The pictures you took with F2.", Folder::kScreenshots));

    list.push_back(folderButton("Saved Games",
                                "The game's own saves. Copy this folder to keep them safe.",
                                Folder::kSavedGames));

    list.push_back(folderButton("Logs",
                                "What the game and the launcher noted down. If something goes "
                                "wrong, retricky.log says the most.",
                                Folder::kLogs));

    // Two settings in game.toml have no row: lightmap_smoothing, which the game
    // does not use yet, and show_screen_edge (the menu pieces at the screen's
    // edge), which is only of use when looking for mistakes.
    return list;
}

} // namespace retricky::settings

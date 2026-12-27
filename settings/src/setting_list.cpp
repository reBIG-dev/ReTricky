#include "retricky/settings/setting_list.h"

#include <utility>

namespace retricky::settings {

std::vector<Setting> describeSettings() {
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

    // Display: the window, the screen and what fits on it.
    list.push_back(
        Setting{"display",
                "Display mode",
                "Windowed: the game in a window you can move and resize. Borderless: the whole "
                "screen, without a border, and other windows are a click away.",
                {{"windowed", "Windowed"}, {"borderless", "Borderless"}},
                [](const GameSettings& values) { return values.windowMode; },
                [](GameSettings& values, const std::string& value) { values.windowMode = value; }});

    list.push_back(Setting{
        "display",
        "Screen shape",
        "The shape of your screen. Wider shapes show more of the mountain at the sides; "
        "the menus stay 4:3 in the middle.",
        {{"4:3", "4:3"}, {"16:9", "16:9"}, {"16:10", "16:10"}, {"21:9", "21:9"}, {"32:9", "32:9"}},
        [](const GameSettings& values) { return values.aspect; },
        [](GameSettings& values, const std::string& value) { values.aspect = value; }});

    list.push_back(onOffSetting("display", "Cinematic black bars",
                                "The black bars above and below the picture during the look at "
                                "the course before a race. Off shows the whole picture.",
                                &GameSettings::cinematicBars));

    list.push_back(onOffSetting("display", "VSync",
                                "On: each frame is shown whole, in step with your screen. Off: "
                                "shown the moment it is ready. The controls feel a little "
                                "quicker, but the picture can tear.",
                                &GameSettings::verticalSync));

    list.push_back(
        Setting{"display",
                "Frame rate limit",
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
                }});

    list.push_back(onOffSetting("display", "Steady frame rate",
                                "On: when your graphics card can't keep up with the frame rate, "
                                "the render scale goes down by itself, to 75% at the lowest. Off: "
                                "it always stays at your choice, even if the game slows down.",
                                &GameSettings::steadyFrameRate));

    list.push_back(percentSetting("display", "Field of view",
                                  "How wide the camera sees, compared with the game's own "
                                  "(100%). Higher shows more around you.",
                                  kLowestFieldOfView, kHighestFieldOfView, 5,
                                  &GameSettings::fieldOfView));

    list.push_back(Setting{
        "display",
        "Menus",
        "ReTricky: the menus a little larger, with the border round their panels off the "
        "screen, as a TV showed them. Original: all of the menus, border filled in.",
        {{"tv", "ReTricky"}, {"full", "Original"}},
        [](const GameSettings& values) { return std::string(values.menusLikeTv ? "tv" : "full"); },
        [](GameSettings& values, const std::string& value) {
            values.menusLikeTv = value == "tv";
        }});

    list.push_back(under(
        "HUD",
        Setting{"display",
                "Race HUD shape",
                "How far out the race HUD spreads. 4:3 keeps it in the middle as on the Xbox; "
                "Whole screen puts it at the screen's edges.",
                {{"4:3", "4:3"},
                 {"16:9", "16:9"},
                 {"16:10", "16:10"},
                 {"21:9", "21:9"},
                 {"32:9", "32:9"},
                 {"full", "Whole screen"}},
                [](const GameSettings& values) { return values.hudAspect; },
                [](GameSettings& values, const std::string& value) { values.hudAspect = value; }}));

    list.push_back(
        under("HUD", experimental(percentSetting(
                         "display", "Race HUD size",
                         "The size of the race HUD (times, tricks, the boost bar), compared with "
                         "the game's own (100%).",
                         kLowestHudSize, kHighestHudSize, 5, &GameSettings::hudSize))));

    // Graphics: how the world and the pictures in it are drawn.
    list.push_back(percentSetting(
        "graphics", "Render scale",
        "How sharp the picture is. 100% fits the window. Less is faster and softer; 200% draws "
        "it twice as wide and tall and shrinks it for smoother edges, which asks four times as "
        "much of your graphics card.",
        kLowestRenderScale, kHighestRenderScale, 25, &GameSettings::renderScale));

    list.push_back(Setting{
        "graphics",
        "Draw distance",
        "How far ahead you can see. Original is the Xbox's own; Far sees twice as far and Max "
        "four times. It only shows where the course is open enough to see that far, and it "
        "gives your PC more to draw everywhere.",
        {{"original", "Original"}, {"far", "Far"}, {"max", "Max"}},
        [](const GameSettings& values) { return values.drawDistance; },
        [](GameSettings& values, const std::string& value) { values.drawDistance = value; }});

    list.push_back(Setting{
        "graphics",
        "Texture Pack",
        "HD shows the textures by Bl4ckH4nd that you imported in the launcher, on this tab. Where "
        "there are none, the game's own are shown. Original always shows the game's own.",
        {{"original", "Original"}, {"hd", "HD (Bl4ckH4nd)"}},
        [](const GameSettings& values) {
            return std::string(values.hdTextures ? "hd" : "original");
        },
        [](GameSettings& values, const std::string& value) { values.hdTextures = value == "hd"; }});

    list.push_back(onOffSetting("graphics", "Sharper textures",
                                "16x anisotropic filtering: the ground and walls stay sharp into "
                                "the distance. Off is the Xbox's own filtering.",
                                &GameSettings::sharperTextures));

    list.push_back(onOffSetting(
        "graphics", "HD HUD and menus",
        "Sharp new letters in the menus and the race HUD, and your own pictures and letters from "
        "the folder user-data, pictures, where you have any. Off always shows the game's own.",
        &GameSettings::hdHud));

    list.push_back(experimental(
        onOffSetting("graphics", "Soft shadows",
                     "Softens the edges of shadows. Off gives hard edges, like the original game.",
                     &GameSettings::softShadows)));
    Setting softness = experimental(percentSetting(
        "graphics", "Shadow softness",
        "How soft the soft shadows are. Turn on Soft shadows to use it.", kLowestShadowSoftness,
        kHighestShadowSoftness, 5, &GameSettings::shadowSoftness));
    softness.matters = [](const GameSettings& values) { return values.softShadows; };

    list.push_back(std::move(softness));

    list.push_back(textSetting(
        "graphics", "Sun glare",
        "The glare when looking towards the sun. Xbox: as strong as on the Xbox. PS2: the same "
        "glare at half the strength, as in the PS2 version. Off: none.",
        {{"xbox", "Xbox"}, {"ps2", "PS2"}, {"off", "Off"}}, &GameSettings::sunGlare));

    list.push_back(textSetting(
        "graphics", "Snow look",
        "Xbox: the original bumpy, grainy snow. PS2: smooth, soft snow, as in the PS2 version.",
        {{"xbox", "Xbox"}, {"ps2", "PS2"}}, &GameSettings::snowLook));

    list.push_back(textSetting(
        "graphics", "Weather",
        "How a race looks while it snows. Xbox: thick fog. PS2: clear, with the sky in view. "
        "Only shows when it snows: see Snowfall.",
        {{"xbox", "Xbox"}, {"ps2", "PS2"}}, &GameSettings::weather));

    list.push_back(textSetting(
        "graphics", "Snowfall",
        "When it snows in a race. By chance: now and then on a few courses, as in the game. "
        "Always: every race, on every course. Never: no snow.",
        {{"chance", "By chance"}, {"always", "Always"}, {"never", "Never"}},
        &GameSettings::snowfall));

    // Gameplay: the camera, the title screen and the cheats.
    // Third person is the only camera until first person is ready.
    if constexpr (kFirstPersonReady) {
        list.push_back(experimental(textSetting(
            "gameplay", "Camera view",
            "Third person: the camera stays behind your rider, as in the game. First person: "
            "races are seen from your rider's eyes.",
            {{"third", "Third person"}, {"first", "First person"}}, &GameSettings::camera)));
    }

    list.push_back(onOffSetting("gameplay", "Title screen artwork",
                                "Shows your own title picture, if you made one, or else fills the "
                                "black around the game's on wide screens. Off shows the title "
                                "screen as on the Xbox.",
                                &GameSettings::titleFiller));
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
                       "Stat points for all four stats, past every rider's limit. 200 is wildly "
                       "fast. A stat never goes below its full stats value. Counts from the next "
                       "race or restart. Turn on Unlock full stats to use it.",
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

    list.push_back(cheat(experimental(onOffSetting(
        "gameplay", "Always TRICKY",
        "All six TRICKY letters are lit from the start: boost all the way down and do uber "
        "tricks at every jump. Rivals and your save stay as they are. Can be switched while "
        "racing.",
        &GameSettings::alwaysTricky))));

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

    // Misc: whatever fits nowhere else.
    list.push_back(Setting{"misc", "Discord Rich Presence",
                           "Not ready yet: will show on Discord that you are playing ReTricky.",
                           onOff, [](const GameSettings&) { return std::string("off"); },
                           [](GameSettings&, const std::string&) {}});
    list.back().matters = [](const GameSettings&) { return false; };

    list.push_back(onOffSetting("misc", "Skip intro videos",
                                "On: the game goes straight to the title screen. Counts from the "
                                "next start.",
                                &GameSettings::skipIntroVideos));

    list.push_back(onOffSetting("misc", "Show frame rate",
                                "How many pictures a second you see, in the top left corner while "
                                "you play and at the bottom of the F1 menu. Screenshots leave it "
                                "out.",
                                &GameSettings::showFrameRate));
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

    list.push_back(folderButton("Saved games",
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

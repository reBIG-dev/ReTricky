#include "retricky/settings/game_settings.h"

#include "retricky/core/settings_file.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <system_error>

namespace retricky::settings {

namespace {

// Every setting's full name, as written in the file. The controls are not in
// this list (see isKnownName).
const std::vector<std::string> kKnownNames = {
    "display.window",
    "display.render_scale",
    "display.frame_rate",
    "display.steady_frame_rate",
    "display.vsync",
    "display.field_of_view",
    "display.hud_size",
    "display.aspect",
    "display.hud_aspect",
    "display.race_hud",
    "display.hud_countdown",
    "display.hud_score",
    "display.hud_timer",
    "display.menus",
    "display.sun_glare",
    "display.title_artwork",
    "display.cinematic_bars",
    "display.sharper_textures",
    "display.show_frame_rate",
    "display.draw_distance",
    "display.show_screen_edge",
    "display.soft_shadows",
    "display.shadow_softness",
    "display.snow_look",
    "display.weather",
    "display.snowfall",
    "display.lightmap_smoothing",
    "display.hd_text",
    "display.texture_pack",

    // Only in older files. hd_menus, hd_textures and smooth_edges are ignored: the menus'
    // pictures go with display.menus now, a texture pack is chosen by its name, and edges
    // are always smoothed.
    "display.title_filler",
    "display.hd_hud",
    "display.hd_menus",
    "display.hd_textures",
    "display.smooth_edges",

    "game.unlock_everything",
    "game.full_stats",
    "game.broken_stats",
    "game.always_tricky",
    "game.always_boost",
    "game.camera",
    "game.camera_preset",
    "game.controller_profile",
    "game.swap_menu_back",
    "game.camera_button",
    "game.skip_intro_videos",
    "game.discord",
    "game.controls_version",
};

std::string trueOrFalse(bool value) {
    return value ? "true" : "false";
}

// Reads a number such as "16" or "2.35" that fills the whole text.
std::optional<float> wholeNumber(std::string_view text) {
    if (text.empty()) {
        return std::nullopt;
    }
    const std::string copy(text);
    char* end = nullptr;
    const float value = std::strtof(copy.c_str(), &end);
    if (end != copy.c_str() + copy.size() || !std::isfinite(value)) {
        return std::nullopt;
    }
    return value;
}

// Reads a whole number setting between lowest and highest. Anything else is
// reported in messages and leaves value as it was.
void readWholeNumber(const core::SettingsFile& file, const std::string& name, int lowest,
                     int highest, int& value, std::vector<std::string>& messages) {
    const std::optional<double> number = file.number(name);
    if (!number) {
        return;
    }
    if (*number >= lowest && *number <= highest && *number == std::floor(*number)) {
        value = static_cast<int>(*number);
    } else {
        messages.push_back(name + " should be a whole number from " + std::to_string(lowest) +
                           " to " + std::to_string(highest));
    }
}

// Reads a text setting that must be one of choices. Anything else is reported
// in messages and leaves value as it was.
void readOneOf(const core::SettingsFile& file, const std::string& name,
               const std::vector<std::string>& choices, std::string& value,
               std::vector<std::string>& messages) {
    const std::optional<std::string> text = file.text(name);
    if (!text) {
        return;
    }

    if (std::find(choices.begin(), choices.end(), *text) != choices.end()) {
        value = *text;
        return;
    }

    std::string message = name + " should be";
    for (std::size_t i = 0; i < choices.size(); ++i) {
        if (i > 0) {
            message += i + 1 == choices.size() ? " or" : ",";
        }

        message += " \"" + choices[i] + "\"";
    }

    messages.push_back(message);
}

// Reads a text setting that is the name of a file or folder, or empty. With isAllowed =
// isFileInMods it can also be the place of a file in a mod.
void readFileName(const core::SettingsFile& file, const std::string& name, std::string& value,
                  std::vector<std::string>& messages,
                  bool (*isAllowed)(std::string_view) = isFileName) {
    const std::optional<std::string> text = file.text(name);
    if (!text) {
        return;
    }
    if (text->empty() || isAllowed(*text)) {
        value = *text;
    } else {
        messages.push_back(name + " should be the name of a file or folder, without its path");
    }
}

// The controls' part of the file: one line for each, such as
// a = "Space".
std::string bindingsText(const Bindings& bindings) {
    std::string text;
    for (const ControlDescription& control : describeControls()) {
        text += std::string(control.settingName) + " = \"" + bindings[control.control] + "\"\n";
    }
    return text;
}

// Reads the controls in a section. One that is missing keeps its default.
// Whether an input's name means anything is checked where it is used.
void readBindings(const core::SettingsFile& file, const std::string& section, Bindings& bindings) {
    for (const ControlDescription& control : describeControls()) {
        if (const auto input = file.text(section + "." + control.settingName)) {
            bindings.set(control.control, *input);
        }
    }
}

// The section with a profile's buttons, such as "controller_ps2".
std::string sectionOf(const ControllerProfile& profile) {
    return std::string("controller_") + profile.value;
}

// Before every profile had buttons of its own, there was one section for all
// of them. What the player had changed there goes to the chosen profile.
constexpr const char* kSharedSection = "controller";

void readSharedButtons(const core::SettingsFile& file, Bindings& buttons) {
    const Bindings defaults(Device::kController);
    for (const ControlDescription& control : describeControls()) {
        const auto input = file.text(std::string(kSharedSection) + "." + control.settingName);
        if (input && *input != defaults[control.control]) {
            buttons.set(control.control, *input);
        }
    }
}

// Files have a version of the controls since every profile has the same
// buttons. Before that, each had defaults of its own.
constexpr int kControlsVersion = 2;

Bindings firstDefaults(const ControllerProfile& profile) {
    Bindings buttons(Device::kController);
    const std::string console = profile.console;
    if (console == "xbox") {
        buttons.set(Control::kWhite, "");
        buttons.set(Control::kBlack, "");
    } else if (console == "gamecube") {
        buttons.set(Control::kB, "x");
        buttons.set(Control::kX, "y");
        buttons.set(Control::kY, "rightshoulder");
        buttons.set(Control::kWhite, "");
        buttons.set(Control::kBlack, "b");
        buttons.set(Control::kBack, "y");
        buttons.set(Control::kLeftStickClick, "");
        buttons.set(Control::kRightStickClick, "");
    } else if (console == "switch") {
        buttons.set(Control::kA, "b");
        buttons.set(Control::kB, "a");
        buttons.set(Control::kX, "y");
        buttons.set(Control::kY, "x");
    }

    return buttons;
}

// Today's defaults with what the player had changed from the first ones.
Bindings withChanges(const Bindings& before, const Bindings& firstDefaults) {
    Bindings buttons(Device::kController);
    for (const ControlDescription& control : describeControls()) {
        const std::string& input = before[control.control];
        if (input != firstDefaults[control.control]) {
            buttons.swapIn(control.control, input);
        }
    }
    return buttons;
}

bool isKnownName(const std::string& name) {
    if (std::find(kKnownNames.begin(), kKnownNames.end(), name) != kKnownNames.end()) {
        return true;
    }
    std::vector<std::string> sections = {"keyboard", kSharedSection};
    for (const ControllerProfile& profile : controllerProfiles()) {
        sections.push_back(sectionOf(profile));
    }
    return std::any_of(sections.begin(), sections.end(), [&name](const std::string& section) {
        return std::any_of(describeControls().begin(), describeControls().end(),
                           [&](const ControlDescription& control) {
                               return name == section + "." + control.settingName;
                           });
    });
}

} // namespace

std::array<Bindings, kProfileCount> GameSettings::defaultControllers() {
    const Bindings buttons(Device::kController);
    return {buttons, buttons, buttons, buttons, buttons, buttons, buttons};
}

std::string GameSettings::fileText() const {
    std::string text;
    text += "# ReTricky's settings. The launcher changes these; they can also be changed\n";
    text += "# here. Options given on the game's command line win over them.\n";
    text += "\n";
    text += "[display]\n";
    text += "# \"windowed\", or \"borderless\" (the whole screen, without a border).\n";
    text += "window = \"" + windowMode + "\"\n";

    text += "# How sharp the picture is drawn, in percent of the window's size: 75 (softer,\n";
    text += "# faster) to 200 (drawn twice as wide and tall, then shrunk: smoother, more work).\n";
    text += "render_scale = " + std::to_string(renderScale) + "\n";

    text += "# The most frames shown a second (30 to 240), or 0 for no limit. The game moves\n";
    text += "# its world 60 times a second; above 60, pictures in between are shown too.\n";
    text += "frame_rate = " + std::to_string(frameRate) + "\n";

    text += "# Lower the render scale by itself while the graphics card cannot keep up.\n";
    text += "steady_frame_rate = " + trueOrFalse(steadyFrameRate) + "\n";

    text += "# Show each frame whole, in step with the screen. false: show it the moment it\n";
    text += "# is ready, which reacts a little faster but can tear.\n";
    text += "vsync = " + trueOrFalse(verticalSync) + "\n";

    text += "# The camera's field of view, in percent of the game's own (75 to 150).\n";
    text += "field_of_view = " + std::to_string(fieldOfView) + "\n";

    text += "# The race HUD's size, in percent of the game's own (50 to 150).\n";
    text += "hud_size = " + std::to_string(hudSize) + "\n";

    text += "# The screen's shape, such as \"4:3\" (the game's own), \"16:9\", \"21:9\"\n";
    text += "# or \"32:9\".\n";
    text += "aspect = \"" + aspect + "\"\n";

    text += "# The race HUD's shape, such as \"4:3\" (in the middle of the screen), \"16:9\",\n";
    text += "# or \"full\" (out to the edges of the screen).\n";
    text += "hud_aspect = \"" + hudAspect + "\"\n";

    text += "# Show the race HUD. false: none of it, whatever the three below say.\n";
    text += "race_hud = " + trueOrFalse(raceHud) + "\n";

    text += "# Show these parts of the race HUD: the countdown to the start, the score (with\n";
    text += "# the points of each trick) and the time.\n";
    text += "hud_countdown = " + trueOrFalse(hudCountdown) + "\n";
    text += "hud_score = " + trueOrFalse(hudScore) + "\n";
    text += "hud_timer = " + trueOrFalse(hudTimer) + "\n";

    text += "# \"tv\": the menus a little larger, with the border round their panels off the\n";
    text += "# screen, as a TV showed them. \"full\": the menus whole, border filled in.\n";
    text += std::string("menus = \"") + (newMenus ? "tv" : "full") + "\"\n";

    text += "# The sun's glare when looking towards the sun: \"xbox\", \"ps2\" (half as strong)\n";
    text += "# or \"off\".\n";
    text += "sun_glare = \"" + sunGlare + "\"\n";

    text += "# The title screen: \"off\" (as on the Xbox), \"retricky\" (artwork that fills the\n";
    text += "# black around the game's picture on wide screens), \"rotation\" (pictures take\n";
    text += "# turns, as set in the launcher under Mods), or the name of a picture in\n";
    text += "# mods/ui/title, or its place in mods/ui if it is in a mod. \"\": such a picture if\n";
    text += "# there is one, or else \"retricky\".\n";
    text += "title_artwork = \"" + titleArtwork + "\"\n";

    text += "# The black bars above and below the picture during the look at the course\n";
    text += "# before a race.\n";
    text += "cinematic_bars = " + trueOrFalse(cinematicBars) + "\n";

    text += "# 16x anisotropic filtering, so the ground stays sharp into the distance.\n";
    text += "# false: the Xbox's own filtering.\n";
    text += "sharper_textures = " + trueOrFalse(sharperTextures) + "\n";

    text += "# The number of pictures shown a second, in the window's corner.\n";
    text += "show_frame_rate = " + trueOrFalse(showFrameRate) + "\n";

    text += "# How far the camera sees: \"original\" (as on the Xbox), \"far\" (twice as\n";
    text += "# far) or \"max\" (four times).\n";
    text += "draw_distance = \"" + drawDistance + "\"\n";

    text += "# Also draw the menu pieces the game parks at the top and bottom edge\n";
    text += "# between screens (a TV hid them).\n";
    text += "show_screen_edge = " + trueOrFalse(showScreenEdge) + "\n";

    text += "# Shadows with soft edges. false: hard edges, as on the Xbox.\n";
    text += "soft_shadows = " + trueOrFalse(softShadows) + "\n";

    text += "# How soft the soft shadows are, 0 to 100.\n";
    text += "shadow_softness = " + std::to_string(shadowSoftness) + "\n";

    text += "# \"xbox\": the Xbox's grainy snow. \"ps2\": smoother snow, as on the PS2.\n";
    text += "snow_look = \"" + snowLook + "\"\n";

    text += "# \"xbox\": thick fog when it snows. \"ps2\": clearer skies, as on the PS2.\n";
    text += "weather = \"" + weather + "\"\n";

    text += "# When it snows in a race: \"chance\" (now and then, as in the game), \"always\"\n";
    text += "# or \"never\".\n";
    text += "snowfall = \"" + snowfall + "\"\n";

    text += "# Smooths the light baked into the snow and slopes.\n";
    text += "lightmap_smoothing = " + trueOrFalse(lightmapSmoothing) + "\n";

    text += "# Sharp new letters in the menus and the race HUD. false: the game's own.\n";
    text += "hd_text = " + trueOrFalse(hdText) + "\n";

    text +=
        "# The texture pack to show: the name of its folder in mods/texturepacks. \"\": none,\n";
    text += "# the game's own textures.\n";
    text += "texture_pack = \"" + texturePack + "\"\n";
    text += "\n";

    text += "[game]\n";
    text += "# Every track, rider, outfit and board can be picked (the save is not changed).\n";
    text += "unlock_everything = " + trueOrFalse(unlockEverything) + "\n";

    text += "# Your rider's stats at the rider's own highest (only with unlock_everything).\n";
    text += "full_stats = " + trueOrFalse(fullStats) + "\n";

    text += "# Those stats past what any rider can reach, in stat points: 65 to 500, or 0\n";
    text += "# for off (only with full_stats).\n";
    text += "broken_stats = " + std::to_string(brokenStats) + "\n";

    text += "# All six TRICKY letters lit: your boost bar stays full and Tricky mode on.\n";
    text += "always_tricky = " + trueOrFalse(alwaysTricky) + "\n";

    text += "# Your boost bar never runs out, without the letters and Tricky mode.\n";
    text += "always_boost = " + trueOrFalse(alwaysBoost) + "\n";

    text += "# \"third\": the camera behind the rider. \"first\": from the rider's eyes.\n";
    text += "camera = \"" + camera + "\"\n";

    text += "# The camera preset for races: the name of its file in mods/ui/camera, or its\n";
    text += "# place in mods/ui if it is in a mod. \"\": the game's own cameras.\n";
    text += "camera_preset = \"" + cameraPreset + "\"\n";

    text +=
        "# The controller you have: \"xbox\", \"xbox_alt\", \"xbox360\", \"ps2\", \"gamecube\",\n";
    text += "# \"gamecube_alt\" or \"switch\". The alt ones only have other pictures.\n";
    text += "# Its buttons are shown, and its part of the controls below is used.\n";
    text += "controller_profile = \"" + controllerProfile + "\"\n";

    text += "# Goes straight to the title screen when the game starts.\n";
    text += "skip_intro_videos = " + trueOrFalse(skipIntroVideos) + "\n";

    text += "# Shows on Discord which track, event and rider you are playing. Only when the\n";
    text += "# game was started with the launcher.\n";
    text += "discord = " + trueOrFalse(discord) + "\n";

    text += "# In the menus, Triangle goes back with a PS2 controller and B with the others.\n";
    text += "# true swaps Triangle with Circle, and B with Y.\n";
    text += "swap_menu_back = " + trueOrFalse(swapMenuBack) + "\n";

    text += "# The button that goes to the next camera in a race: \"none\", \"y\" or \"b\"\n";
    text += "# (Triangle and Circle on the PS2's), \"left_stick_click\" or\n";
    text += "# \"right_stick_click\".\n";
    text += "camera_button = \"" + cameraButton + "\"\n";

    text += "# Which defaults the controls below started from. Leave this as it is.\n";
    text += "controls_version = " + std::to_string(kControlsVersion) + "\n";
    text += "\n";
    text += "# The key for each of the Xbox controller's buttons, by its place on a US\n";
    text += "# keyboard. \"\" for none.\n";
    text += "[keyboard]\n";
    text += bindingsText(keyboard);
    text += "\n";
    text += "# The same for each controller. a, b, x and y go by position: a is the lowest of\n";
    text += "# the four, b the right one. + and - are the directions of a stick.\n";

    for (std::size_t i = 0; i < kProfileCount; ++i) {
        text += "[" + sectionOf(controllerProfiles()[i]) + "]\n";
        text += bindingsText(controllers[i]);
        text += i + 1 < kProfileCount ? "\n" : "";
    }

    return text;
}

std::filesystem::path gameSettingsPath(const std::filesystem::path& userData) {
    return userData / "game.toml";
}

ReadResult gameSettingsFromText(std::string_view text) {
    const core::SettingsFile file = core::SettingsFile::fromText(text);
    ReadResult result;
    result.fileFound = true;
    GameSettings& settings = result.settings;

    if (const std::optional<std::string> window = file.text("display.window")) {
        if (*window == "windowed" || *window == "borderless") {
            settings.windowMode = *window;
        } else {
            result.messages.push_back("display.window should be \"windowed\" or \"borderless\"");
        }
    }

    // Older files may ask for up to 400. They get the highest scale there is,
    // not the default.
    constexpr int kHighestRenderScaleBefore = 400;
    readWholeNumber(file, "display.render_scale", kLowestRenderScale, kHighestRenderScaleBefore,
                    settings.renderScale, result.messages);
    settings.renderScale = std::min(settings.renderScale, kHighestRenderScale);

    if (file.number("display.frame_rate") == kUnlimitedFrameRate) {
        settings.frameRate = kUnlimitedFrameRate;
    } else {
        readWholeNumber(file, "display.frame_rate", kLowestFrameRate, kHighestFrameRate,
                        settings.frameRate, result.messages);
    }

    settings.steadyFrameRate =
        file.yesOrNo("display.steady_frame_rate").value_or(settings.steadyFrameRate);
    settings.verticalSync = file.yesOrNo("display.vsync").value_or(settings.verticalSync);
    readWholeNumber(file, "display.field_of_view", kLowestFieldOfView, kHighestFieldOfView,
                    settings.fieldOfView, result.messages);
    readWholeNumber(file, "display.hud_size", kLowestHudSize, kHighestHudSize, settings.hudSize,
                    result.messages);
    if (const std::optional<std::string> aspect = file.text("display.aspect")) {
        if (widthOverHeight(*aspect)) {
            settings.aspect = *aspect;
        } else {
            result.messages.push_back("display.aspect should be a shape such as \"16:9\"");
        }
    }

    if (const std::optional<std::string> hudAspect = file.text("display.hud_aspect")) {
        if (*hudAspect == "full" || widthOverHeight(*hudAspect)) {
            settings.hudAspect = *hudAspect;
        } else {
            result.messages.push_back(
                "display.hud_aspect should be a shape such as \"16:9\", or \"full\"");
        }
    }

    if (const std::optional<std::string> menus = file.text("display.menus")) {
        if (*menus == "tv" || *menus == "full") {
            settings.newMenus = *menus == "tv";
        } else {
            result.messages.push_back("display.menus should be \"tv\" or \"full\"");
        }
    }

    if (const std::optional<std::string> distance = file.text("display.draw_distance")) {
        if (*distance == "original" || *distance == "far" || *distance == "max") {
            settings.drawDistance = *distance;
        } else {
            result.messages.push_back(
                "display.draw_distance should be \"original\", \"far\" or \"max\"");
        }
    }

    readWholeNumber(file, "display.shadow_softness", kLowestShadowSoftness, kHighestShadowSoftness,
                    settings.shadowSoftness, result.messages);
    readOneOf(file, "display.snow_look", {"xbox", "ps2"}, settings.snowLook, result.messages);
    readOneOf(file, "display.weather", {"xbox", "ps2"}, settings.weather, result.messages);
    readOneOf(file, "display.snowfall", {"chance", "always", "never"}, settings.snowfall,
              result.messages);
    std::vector<std::string> profiles;

    for (const ControllerProfile& profile : controllerProfiles()) {
        profiles.emplace_back(profile.value);
    }

    // Older files may name a "keyboard" profile. The keys work with every profile, so
    // it is passed over without a message.
    if (file.text("game.controller_profile") != "keyboard") {
        readOneOf(file, "game.controller_profile", profiles, settings.controllerProfile,
                  result.messages);
    }

    settings.swapMenuBack = file.yesOrNo("game.swap_menu_back").value_or(settings.swapMenuBack);
    std::vector<std::string> cameraButtons = {"none"};
    for (const Control control : kCameraButtons) {
        cameraButtons.emplace_back(describe(control).settingName);
    }
    readOneOf(file, "game.camera_button", cameraButtons, settings.cameraButton, result.messages);
    readOneOf(file, "game.camera", {"third", "first"}, settings.camera, result.messages);
    readFileName(file, "game.camera_preset", settings.cameraPreset, result.messages, isFileInMods);

    // Older files have true or false here.
    const std::string glare = file.text("display.sun_glare").value_or("");
    if (glare == "true" || glare == "false") {
        settings.sunGlare = glare == "true" ? "xbox" : "off";
    } else {
        readOneOf(file, "display.sun_glare", {"xbox", "ps2", "off"}, settings.sunGlare,
                  result.messages);
    }

    // Older files only have title_filler, true or false.
    if (file.yesOrNo("display.title_filler") == false) {
        settings.titleArtwork = kTitleArtworkOff;
    }
    readFileName(file, "display.title_artwork", settings.titleArtwork, result.messages,
                 isFileInMods);
    readFileName(file, "display.texture_pack", settings.texturePack, result.messages);

    settings.raceHud = file.yesOrNo("display.race_hud").value_or(settings.raceHud);
    settings.hudCountdown = file.yesOrNo("display.hud_countdown").value_or(settings.hudCountdown);
    settings.hudScore = file.yesOrNo("display.hud_score").value_or(settings.hudScore);
    settings.hudTimer = file.yesOrNo("display.hud_timer").value_or(settings.hudTimer);
    settings.cinematicBars =
        file.yesOrNo("display.cinematic_bars").value_or(settings.cinematicBars);
    settings.sharperTextures =
        file.yesOrNo("display.sharper_textures").value_or(settings.sharperTextures);
    settings.showFrameRate =
        file.yesOrNo("display.show_frame_rate").value_or(settings.showFrameRate);
    settings.skipIntroVideos =
        file.yesOrNo("game.skip_intro_videos").value_or(settings.skipIntroVideos);
    settings.discord = file.yesOrNo("game.discord").value_or(settings.discord);
    settings.showScreenEdge =
        file.yesOrNo("display.show_screen_edge").value_or(settings.showScreenEdge);
    settings.softShadows = file.yesOrNo("display.soft_shadows").value_or(settings.softShadows);
    settings.lightmapSmoothing =
        file.yesOrNo("display.lightmap_smoothing").value_or(settings.lightmapSmoothing);

    // hd_hud in older files was for the letters, and pictures if the player had any.
    const bool hdHud = file.yesOrNo("display.hd_hud").value_or(true);
    settings.hdText = file.yesOrNo("display.hd_text").value_or(hdHud);

    settings.unlockEverything =
        file.yesOrNo("game.unlock_everything").value_or(settings.unlockEverything);
    settings.fullStats = file.yesOrNo("game.full_stats").value_or(settings.fullStats);

    // Older files have true or false here, or points from 40 on. What was on stays on,
    // with the fewest points there are now.
    constexpr int kLowestBrokenStatsBefore = 40;
    const std::string broken = file.text("game.broken_stats").value_or("");
    if (broken == "true" || broken == "false") {
        settings.brokenStats = broken == "true" ? kLowestBrokenStats : kBrokenStatsOff;
    } else if (const auto points = file.number("game.broken_stats");
               points >= kLowestBrokenStatsBefore && points < kLowestBrokenStats) {
        settings.brokenStats = kLowestBrokenStats;
    } else if (points != kBrokenStatsOff) {
        readWholeNumber(file, "game.broken_stats", kLowestBrokenStats, kHighestBrokenStats,
                        settings.brokenStats, result.messages);
    }

    settings.alwaysTricky = file.yesOrNo("game.always_tricky").value_or(settings.alwaysTricky);
    settings.alwaysBoost = file.yesOrNo("game.always_boost").value_or(settings.alwaysBoost);

    readBindings(file, "keyboard", settings.keyboard);
    const bool isOlder = file.number("game.controls_version").value_or(1) < kControlsVersion;
    if (isOlder) {
        for (std::size_t i = 0; i < kProfileCount; ++i) {
            settings.controllers[i] = firstDefaults(controllerProfiles()[i]);
        }
    }
    readSharedButtons(file, settings.controller());
    for (std::size_t i = 0; i < kProfileCount; ++i) {
        const ControllerProfile& profile = controllerProfiles()[i];
        readBindings(file, sectionOf(profile), settings.controllers[i]);
        if (isOlder) {
            settings.controllers[i] = withChanges(settings.controllers[i], firstDefaults(profile));
        }
    }

    for (const std::string& name : file.names()) {
        if (!isKnownName(name)) {
            result.messages.push_back("Unknown setting " + name + " (ignored)");
        }
    }
    // Asked for last: the true/false reads above add their problems to these.
    for (const std::string& problem : file.problems()) {
        result.messages.push_back("In the settings file, " + problem);
    }
    return result;
}

std::filesystem::path folderPath(Folder folder, const std::filesystem::path& userData) {
    switch (folder) {
    case Folder::kScreenshots:
        return userData / "screenshots";
    case Folder::kSavedGames:
        // As on the Xbox's hard disk. 45410004 is SSX Tricky's number there.
        return userData / "harddisk" / "partition1" / "UDATA" / "45410004";
    case Folder::kLogs:
        return userData.parent_path() / "logs"; // Beside user-data.
    }
    return userData;
}

ReadResult readGameSettings(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        return ReadResult{};
    }
    const std::string text((std::istreambuf_iterator<char>(file)),
                           std::istreambuf_iterator<char>());
    return gameSettingsFromText(text);
}

bool writeGameSettings(const GameSettings& settings, const std::filesystem::path& path) {
    std::error_code error;
    if (path.has_parent_path()) {
        std::filesystem::create_directories(path.parent_path(), error);
    }

    std::filesystem::path newFile = path;
    newFile += ".new";
    {
        std::ofstream out(newFile, std::ios::binary);
        out << settings.fileText();

        if (!out) {
            return false;
        }
    }

    std::filesystem::rename(newFile, path, error);
    return !error;
}

bool isFileName(std::string_view text) {
    const bool plain = std::none_of(text.begin(), text.end(), [](char character) {
        const auto code = static_cast<unsigned char>(character);
        return code < ' ' || character == '/' || character == '\\' || character == '"' ||
               character == ':';
    });
    return plain && !text.empty() && text != "." && text != "..";
}

bool isFileInMods(std::string_view text) {
    const std::size_t slash = text.find('/');
    return slash == std::string_view::npos
               ? isFileName(text)
               : isFileName(text.substr(0, slash)) && isFileInMods(text.substr(slash + 1));
}

std::optional<float> widthOverHeight(std::string_view shape) {
    const std::size_t colon = shape.find(':');
    if (colon == std::string_view::npos) {
        return std::nullopt;
    }
    const std::optional<float> width = wholeNumber(shape.substr(0, colon));
    const std::optional<float> height = wholeNumber(shape.substr(colon + 1));
    if (!width || !height || *width <= 0 || *height <= 0) {
        return std::nullopt;
    }
    return *width / *height;
}

} // namespace retricky::settings

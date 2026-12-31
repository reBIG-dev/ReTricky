#include "live_settings.h"

#include "always_boost.h"
#include "always_tricky.h"
#include "camera_presets.h"
#include "controller_pictures.h"
#include "game_input.h"
#include "game_window.h"
#include "hd_textures.h"
#include "intro_videos.h"
#include "now_playing.h"
#include "own_pictures.h"
#include "rider_stats.h"
#include "shoulder_grabs.h"
#include "title_picture.h"

#include <optional>

using retricky::settings::GameSettings;

bool parseRatio(std::string_view text, float& ratio) {
    const std::optional<float> shape = retricky::settings::widthOverHeight(text);
    if (!shape) {
        return false;
    }
    ratio = *shape;
    return true;
}

bool parseHudRatio(std::string_view text, float& ratio) {
    if (text == "full") {
        ratio = 100.0f; // Wider than any screen: the whole width.
        return true;
    }
    return parseRatio(text, ratio);
}

bool parseDrawDistance(std::string_view text, float& multiple) {
    if (text == "original") {
        multiple = 1.0f;
    } else if (text == "far") {
        multiple = 2.0f;
    } else if (text == "max") {
        multiple = 4.0f;
    } else {
        return false;
    }
    return true;
}

bool parseConsole(std::string_view text, bool& likePs2) {
    if (text != "xbox" && text != "ps2") {
        return false;
    }
    likePs2 = text == "ps2";
    return true;
}

bool parseSnowfall(std::string_view text, game_cheats::Snowfall& snowfall) {
    if (text == "chance") {
        snowfall = game_cheats::Snowfall::kByChance;
    } else if (text == "always") {
        snowfall = game_cheats::Snowfall::kAlways;
    } else if (text == "never") {
        snowfall = game_cheats::Snowfall::kNever;
    } else {
        return false;
    }
    return true;
}

bool parseSunGlare(std::string_view text, game_cheats::SunGlare& glare) {
    if (text == "xbox") {
        glare = game_cheats::SunGlare::kXbox;
    } else if (text == "ps2") {
        glare = game_cheats::SunGlare::kPs2;
    } else if (text == "off") {
        glare = game_cheats::SunGlare::kOff;
    } else {
        return false;
    }
    return true;
}

hud_parts::Shown hudPartsShown(const GameSettings& settings) {
    return {settings.raceHud, settings.hudCountdown, settings.hudScore, settings.hudTimer};
}

namespace {

// The settings that say how the picture is made and shown.
void applyPictureChanges(const GameSettings& before, const GameSettings& now) {
    if (now.windowMode != before.windowMode) {
        game_window::setBorderlessFullScreen(now.windowMode == "borderless");
    }

    if (now.renderScale != before.renderScale) {
        game_window::setRenderScale(now.renderScale);
    }

    if (now.frameRate != before.frameRate) {
        game_window::setFrameRateLimit(now.frameRate == retricky::settings::kUnlimitedFrameRate
                                           ? game_window::kNoFrameRateLimit
                                           : now.frameRate);
    }

    if (now.steadyFrameRate != before.steadyFrameRate) {
        game_window::setSteadyFrameRate(now.steadyFrameRate);
    }

    if (now.verticalSync != before.verticalSync) {
        game_window::setVerticalSync(now.verticalSync);
    }

    if (now.sharperTextures != before.sharperTextures) {
        game_window::setTextureFiltering(now.sharperTextures
                                             ? game_window::TextureFiltering::kSharper
                                             : game_window::TextureFiltering::kAsTheGame);
    }

    if (now.newMenus != before.newMenus || now.hdText != before.hdText) {
        own_pictures::setShown(now.newMenus, now.hdText);
    }

    if (now.texturePack != before.texturePack) {
        hd_textures::setPack(now.texturePack);
        game_window::setHdTextures(!now.texturePack.empty());
    }

    if (now.softShadows != before.softShadows || now.shadowSoftness != before.shadowSoftness) {
        game_window::setSoftShadows(now.softShadows, now.shadowSoftness);
    }
}

// The settings that say what the camera, the menus and the race HUD show.
void applyViewChanges(const GameSettings& before, const GameSettings& now) {
    if (now.aspect != before.aspect) {
        float shape = 0.0f;
        if (parseRatio(now.aspect, shape)) {
            game_window::setAspectRatio(shape);
        }
    }

    if (now.hudAspect != before.hudAspect) {
        float shape = 0.0f;
        if (parseHudRatio(now.hudAspect, shape)) {
            game_window::setHudAspectRatio(shape);
        }
    }

    if (now.hudSize != before.hudSize) {
        game_window::setHudSize(static_cast<float>(now.hudSize) / 100.0f);
    }

    if (hudPartsShown(now) != hudPartsShown(before)) {
        hud_parts::setShown(hudPartsShown(now));
    }

    if (now.fieldOfView != before.fieldOfView) {
        game_window::setFieldOfView(static_cast<float>(now.fieldOfView) / 100.0f);
    }

    if (now.drawDistance != before.drawDistance) {
        float multiple = 1.0f;
        if (parseDrawDistance(now.drawDistance, multiple)) {
            game_window::setDrawDistance(multiple);
        }
    }

    if (now.newMenus != before.newMenus) {
        game_window::setMenusCroppedLikeTv(now.newMenus);
    }

    if (now.showScreenEdge != before.showScreenEdge) {
        game_window::setScreenEdgeHidden(!now.showScreenEdge);
    }

    if (now.cinematicBars != before.cinematicBars) {
        game_window::setCinematicBars(now.cinematicBars);
    }

    if (now.camera != before.camera) {
        game_window::setFirstPerson(retricky::settings::usesFirstPerson(now));
    }

    if (now.cameraPreset != before.cameraPreset) {
        camera_presets::setPreset(now.cameraPreset);
    }
    const auto cameraButton = retricky::settings::cameraButtonNamed(now.cameraButton);
    camera_presets::setChangeButton(cameraButton);
    shoulder_grabs::setModifierIsFree(cameraButton == retricky::settings::Control::kY);
}

// The settings that say how the game's world looks and what it allows.
void applyWorldChanges(const GameSettings& before, const GameSettings& now) {
    if (now.sunGlare != before.sunGlare) {
        game_cheats::SunGlare glare = game_cheats::SunGlare::kXbox;
        if (parseSunGlare(now.sunGlare, glare)) {
            game_cheats::setSunGlare(glare);
        }
    }

    if (now.titleArtwork != before.titleArtwork) {
        title_picture::setChoice(now.titleArtwork);
        game_window::setTitleFiller(now.titleArtwork != retricky::settings::kTitleArtworkOff);
    }

    if (now.snowLook != before.snowLook) {
        game_window::setSmoothSnow(now.snowLook == "ps2");
    }

    if (now.weather != before.weather) {
        game_cheats::setClearWeather(now.weather == "ps2");
    }

    if (now.snowfall != before.snowfall) {
        game_cheats::Snowfall snowfall = game_cheats::Snowfall::kByChance;
        if (parseSnowfall(now.snowfall, snowfall)) {
            game_cheats::setSnowfall(snowfall);
        }
    }

    if (now.unlockEverything != before.unlockEverything) {
        game_cheats::setUnlockEverything(now.unlockEverything);
    }

    if (retricky::settings::usesFullStats(now) != retricky::settings::usesFullStats(before)) {
        rider_stats::setFullStats(retricky::settings::usesFullStats(now));
    }

    if (retricky::settings::brokenStatsInUse(now) != retricky::settings::brokenStatsInUse(before)) {
        rider_stats::setBrokenStats(retricky::settings::brokenStatsInUse(now));
    }

    if (now.alwaysTricky != before.alwaysTricky) {
        always_tricky::setOn(now.alwaysTricky);
    }

    if (now.alwaysBoost != before.alwaysBoost) {
        always_boost::setOn(now.alwaysBoost);
    }
}

} // namespace

void applyChanges(const GameSettings& before, const GameSettings& now) {
    applyPictureChanges(before, now);
    applyViewChanges(before, now);
    applyWorldChanges(before, now);
    intro_videos::setSkipped(now.skipIntroVideos);
    now_playing::setOn(now.discord);
    if (now.keyboard != before.keyboard || now.controller() != before.controller()) {
        game_input::setBindings(now.keyboard, now.controller());
    }
    if (now.controllerProfile != before.controllerProfile) {
        controller_pictures::setProfile(now.controllerProfile);
    }
    game_input::setMenuButtons(
        retricky::settings::menuButtons(now.controllerProfile, now.swapMenuBack));
}

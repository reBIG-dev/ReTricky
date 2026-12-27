// What the texts in the settings file mean to the game, and changing settings
// while it runs (see settings_menu.h).
#pragma once

#include "game_cheats.h"
#include "hud_parts.h"

#include "retricky/settings/game_settings.h"

#include <string_view>

// Each reads a setting's text into its value. Returns false, and leaves the
// value alone, if the text is not one of the choices.
bool parseRatio(std::string_view text, float& ratio);           // Such as 16:9.
bool parseHudRatio(std::string_view text, float& ratio);        // The same, or full.
bool parseDrawDistance(std::string_view text, float& multiple); // original, far or max.
bool parseConsole(std::string_view text, bool& likePs2);        // xbox or ps2.
bool parseSnowfall(std::string_view text,
                   game_cheats::Snowfall& snowfall);                     // chance, always, never.
bool parseSunGlare(std::string_view text, game_cheats::SunGlare& glare); // xbox, ps2, off.

// The parts of the race HUD that the settings show.
hud_parts::Shown hudPartsShown(const retricky::settings::GameSettings& settings);

// Makes the running game go by the new settings where they differ from the
// ones before. What was set on the command line stays until its setting is
// changed. Called by the window's thread.
void applyChanges(const retricky::settings::GameSettings& before,
                  const retricky::settings::GameSettings& now);

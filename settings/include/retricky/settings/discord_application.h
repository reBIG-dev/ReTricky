// ReTricky's application on Discord (https://discord.com/developers/applications), which
// gives the name in "Playing ReTricky". The number is no secret: every program that shows
// something on Discord sends its own.
#pragma once

#include <string_view>

namespace retricky::settings {

// Empty: there is no application yet, and the setting is greyed out.
inline constexpr std::string_view kDiscordApplicationId = "1587274721806786783";

} // namespace retricky::settings

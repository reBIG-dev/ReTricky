// Colours for the top bar and the What's New box that go with the background picture on show.
#pragma once

#include <SDL3/SDL_surface.h>

#include <string>

namespace retricky::launcher {

// A colour as people describe one: hue in degrees round the colour wheel (0 red,
// 120 green, 240 blue), saturation from 0 (grey) to 1 (full colour).
struct MainColour {
    float hue = 0;
    float saturation = 0;
};

// The colour a picture mostly has. Looks at its left half, as riders stand on
// the right, and counts strong colours more than pale and dark ones.
MainColour mainColourOf(SDL_Surface* picture);

// Style rules (RCSS) that give the launcher this colour. They go over the ones in
// launcher.rcss: a dark bar, dark site buttons, and a bright chosen tab that can
// be read on it; and for the What's New box a frame that fades from a light to a
// deep shade, such as yellow to orange, with bright headings.
std::string matchingStyle(const MainColour& colour);

} // namespace retricky::launcher

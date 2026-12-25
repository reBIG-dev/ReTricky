// What one frame of the game holds, and the two ways the window can draw it.
//
// game_window.cpp collects the game's draws into a Frame and hands it to its
// window thread, which draws it with a FrameDrawer:
//   - gpu_drawer.cpp: the SDL3 GPU API, with a depth buffer. Used whenever the
//     PC's graphics driver allows it.
//   - software_drawer.cpp: SDL's simple 2D renderer, without depth. Used if no
//     GPU device can be made (for example on a test machine without a GPU).
#pragma once

#include "game_window.h"

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <vector>

struct SDL_Surface;
struct SDL_Window;

namespace game_window {

struct Batch {
    enum class Kind {
        kTriangles,  // Triangles, three vertices each.
        kFullScreen, // The texture alone, over the whole screen.
        kClearDepth, // Clears the depth and stencil buffers; the picture stays.
        kProgram,    // A draw whose vertices the GPU works out (ProgramDraw).
    };
    Kind kind = Kind::kTriangles;
    DrawSettings settings; // For full-screen pictures, only texture 0 is used.
    std::vector<Vertex> triangles;
    std::uint32_t programDraw = 0; // For kProgram: which of the frame's programDraws.
};

struct Frame {
    std::uint32_t clearColour = 0xFF000000;
    std::vector<Batch> batches;
    std::vector<ProgramDraw> programDraws;
    ProgramDrawData programDrawData;
    std::chrono::steady_clock::time_point handedOver; // By the game to the window.
    // The game's gamma ramp, applied as the picture is shown; null leaves
    // the picture as drawn.
    std::shared_ptr<const GammaRamp> gammaRamp;

    // Makes the frame empty, keeping its memory for the next one.
    void empty() {
        batches.clear();
        programDraws.clear();
        programDrawData.vertexData.clear();
        programDrawData.indices.clear();
        gammaRamp.reset();
    }
};

// About the picture drawn last, for the benchmark. Times are in milliseconds.
struct PictureTimes {
    double cardWorking = 0; // How long the graphics card worked since the one before.
    double drawing = 0;     // How long the window's thread took to draw it...
    double waiting = 0;     // ...and waited for the screen and the graphics card.
    int width = 0;          // Its size in pixels.
    int height = 0;
};

class FrameDrawer {
  public:
    virtual ~FrameDrawer() = default;

    // Draws a frame and shows it, waiting for the screen's refresh. With a
    // screenshot file name, the picture is also saved there, as shown, as a
    // PNG file.
    virtual void draw(const Frame& frame, std::uint64_t frameNumber,
                      const char* screenshotFile) = 0;

    // The same for the frame drawn last (with the same frame number), after a FrameBlender moved
    // what is in it. Most of the work done for that frame is used again.
    virtual void drawMoved(const Frame& frame, std::uint64_t frameNumber,
                           const char* screenshotFile) {
        draw(frame, frameNumber, screenshotFile);
    }

    // Puts the settings menu on top of the pictures from now on, in the
    // window's top left corner; null takes it away. A new number says that the
    // menu has changed. Screenshots leave it out. The surface stays the
    // caller's and must last until the next call.
    virtual void showMenu(const SDL_Surface* /*menu*/, int /*number*/) {}

    // For the log: how the frames are drawn.
    virtual const char* description() const = 0;

    virtual PictureTimes lastPictureTimes() const {
        return {};
    }

    // The graphics card's memory in use, for the log; empty if not known.
    virtual std::string memoryInUse() const {
        return "";
    }

    // True if this drawer can draw Batch::Kind::kProgram batches.
    virtual bool runsVertexPrograms() const {
        return false;
    }
};

// The game's picture size, which the drawers scale to the window.
constexpr int kGameWidth = 640;
constexpr int kGameHeight = 480;

// Return null if they cannot draw in this window.
std::unique_ptr<FrameDrawer> createGpuDrawer(SDL_Window* window);

// True if pictures in between two of the game's frames are shown: with a
// limit of more frames a second than the game draws.
bool showsPicturesInBetween();

// The folder given to setShaderCacheFolder, or an empty path.
std::filesystem::path shaderCacheFolder();
std::unique_ptr<FrameDrawer> createSoftwareDrawer(SDL_Window* window);

} // namespace game_window

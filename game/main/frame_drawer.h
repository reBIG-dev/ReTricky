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

#include <cstdint>
#include <filesystem>
#include <memory>
#include <vector>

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
    std::shared_ptr<const ProgramDraw> program; // For kProgram.
};

struct Frame {
    std::uint32_t clearColour = 0xFF000000;
    std::vector<Batch> batches;
    // The game's gamma ramp, applied as the picture is shown; null leaves
    // the picture as drawn.
    std::shared_ptr<const GammaRamp> gammaRamp;
};

class FrameDrawer {
  public:
    virtual ~FrameDrawer() = default;

    // Draws a frame and shows it, waiting for the screen's refresh. With a
    // screenshot file name, the game's picture is also saved there as a BMP
    // file (for testing).
    virtual void draw(const Frame& frame, std::uint64_t frameNumber,
                      const char* screenshotFile) = 0;

    // For the log: how the frames are drawn.
    virtual const char* description() const = 0;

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

// The folder given to setShaderCacheFolder, or an empty path.
std::filesystem::path shaderCacheFolder();
std::unique_ptr<FrameDrawer> createSoftwareDrawer(SDL_Window* window);

} // namespace game_window

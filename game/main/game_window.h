// The window the game is shown in.
//
// Direct3D's Clear and draw calls (replaced_direct3d.cpp) build up a frame
// here; Present hands it to the window. A frame holds triangles whose corners
// are already in screen coordinates, as the Xbox graphics chip would have
// worked them out (see docs/graphics/3d-drawing.md). frame_drawer.h says how
// they are drawn.
//
// The window has a thread of its own, opened by the first Clear, draw or
// Present. On a Mac that is the program's first thread (see playGame). The game may draw from any
// of its threads: they hand finished frames to the window thread, which shows them and handles the
// window's events.
#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <future>
#include <memory>
#include <vector>

namespace retricky::settings {
struct GameSettings;
}

namespace game_window {

// A decoded texture: RGBA pixels, bytes R, G, B, A. A new TextureImage object
// is made whenever the game's texture changes; the window uploads each object
// to the GPU once.
struct TextureImage {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::vector<std::uint32_t> pixels;

    // The texture's mip levels after the full-size one (pixels), each half
    // the size of the one before, if the game's texture has them. The GPU
    // reads them for parts of the scene far away. levels counts them all,
    // pixels included, and is known before the pixels are decoded.
    std::uint32_t levels = 1;
    std::vector<std::vector<std::uint32_t>> smallerLevels;
    bool redrawn = false; // Not the game's own, but at a higher resolution.

    // An HD texture (see hd_textures.h) has this in place of pixels and
    // smallerLevels: BC7 blocks of all its levels, one after another, which
    // the graphics card reads as they are.
    std::vector<std::uint8_t> compressed;

    // Set while the pixels are still being decoded on another thread (see
    // texture_decoder.h). Call waitUntilDecoded() before reading them.
    std::shared_future<void> decoded;

    // What to show until this picture is decoded and on the graphics card, for
    // those that take long. Without it, the window waits.
    std::shared_ptr<const TextureImage> meanwhile;

    bool isDecoded() const {
        return !decoded.valid() ||
               decoded.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
    }

    void waitUntilDecoded() const {
        if (decoded.valid()) {
            decoded.wait();
        }
    }
};

// Texture coordinates for one texture stage. Usually u and v, from 0 to 1;
// the game's pixel shaders can also divide them by q, or use all four
// numbers as a vector (see docs/graphics/3d-drawing.md).
struct TextureCoordinates {
    float u = 0;
    float v = 0;
    float r = 0;
    float q = 1;
};

constexpr int kTextureStages = 4;

// How a texture stage reads its texture, from the game's Direct3D texture
// stage states. The numbers are Direct3D's.
struct TextureSampling {
    // What lies past the texture's edges.
    enum Address : std::uint32_t {
        kWrap = 1,        // The texture repeats.
        kMirror = 2,      // It repeats, every other copy mirrored.
        kClamp = 3,       // Its edge pixels carry on.
        kBorder = 4,      // A border colour (drawn as kClamp).
        kClampToEdge = 5, // As kClamp.
    };

    // How texture pixels are blended for the screen's pixels.
    enum Filter : std::uint32_t {
        kNoFilter = 0, // For mip levels: only the full-size picture is read.
        kPoint = 1,    // The nearest texture pixel.
        kLinear = 2,   // The four nearest, blended.
        kAnisotropic = 3,
        kQuincunx = 4,
        kGaussian = 5,
    };

    std::uint32_t addressU = kWrap;
    std::uint32_t addressV = kWrap;
    std::uint32_t addressW = kWrap;
    std::uint32_t magnifyFilter = kLinear; // Texture pixels larger than the screen's.
    std::uint32_t minifyFilter = kLinear;  // Texture pixels smaller than the screen's.
    std::uint32_t mipFilter = kNoFilter;   // Between mip levels.
    std::uint32_t maxAnisotropy = 1;
    float mipLevelBias = 0; // Positive reads smaller (blurrier) mip levels.

    bool operator==(const TextureSampling&) const = default;
};

// One corner of a triangle, in the game's 640 x 480 screen coordinates.
struct Vertex {
    float x = 0;
    float y = 0;
    float z = 0;                         // Depth, 0 (near) to 1 (far).
    float rhw = 1;                       // 1 / w, for perspective-correct textures and colours.
    std::uint32_t colour = 0xFFFFFFFF;   // Diffuse colour, 0xAARRGGBB, as Direct3D gives it.
    std::uint32_t specular = 0xFF000000; // Specular colour, used by some pixel shaders.
    TextureCoordinates texture[kTextureStages]; // For texture stages 0 to 3.
};

// One of the game's pixel shaders: the settings for the Xbox graphics chip's
// register combiners, as Direct3D's D3DPIXELSHADERDEF holds them (60 words).
// screen.frag.hlsl carries them out.
struct PixelShader {
    std::array<std::uint32_t, 60> definition = {};

    bool operator==(const PixelShader&) const = default;
};

// How a draw is tested and blended into the picture. These are the Xbox
// graphics chip's own settings, which the game sets one by one; the numbers
// are the ones the chip uses, which are OpenGL's (for example 0x302 for
// "source alpha").
struct RenderStates {
    // Blending: picture = source * blendSource (+) picture * blendDestination.
    bool blend = false;
    std::uint32_t blendSource = 1;        // One.
    std::uint32_t blendDestination = 0;   // Zero.
    std::uint32_t blendEquation = 0x8006; // Add.
    std::uint32_t blendColour = 0;        // The constant colour, 0xAARRGGBB.

    // Which colour channels are written: bit 24 alpha, 16 red, 8 green, 0 blue.
    std::uint32_t colourMask = 0x01010101;

    bool depthTest = false;
    bool depthWrite = true;
    std::uint32_t depthFunction = 0x203; // Less or equal.

    // Pixels whose alpha (0 to 255) fails the test against alphaReference
    // are not drawn.
    bool alphaTest = false;
    std::uint32_t alphaFunction = 0x207; // Always.
    std::uint32_t alphaReference = 0;

    bool stencilTest = false;
    std::uint32_t stencilFunction = 0x207; // Always.
    std::uint32_t stencilReference = 0;
    std::uint32_t stencilReadMask = 0xFF;
    std::uint32_t stencilWriteMask = 0xFF;
    std::uint32_t stencilFail = 0x1E00;      // Keep.
    std::uint32_t stencilDepthFail = 0x1E00; // Keep.
    std::uint32_t stencilPass = 0x1E00;      // Keep.

    // Which triangles are skipped, by the way their corners go round on the
    // screen: kDrawBothSides, or kCullClockwise / kCullCounterClockwise
    // (the chip's numbers, OpenGL's GL_CW and GL_CCW).
    static constexpr std::uint32_t kDrawBothSides = 0;
    static constexpr std::uint32_t kCullClockwise = 0x900;
    static constexpr std::uint32_t kCullCounterClockwise = 0x901;
    std::uint32_t cullMode = kDrawBothSides;

    bool operator==(const RenderStates&) const = default;
};

// Fog, as Direct3D's fog render states set it. The fog amount at each pixel
// (1 = no fog, 0 = only the fog colour) comes from the fog distance the
// vertex program gave (its oFog output).
struct Fog {
    enum Mode : std::uint32_t {
        kNone = 0,               // No fog.
        kFromProgram = 1,        // The distance is the amount already.
        kLinear = 2,             // 1 at start, 0 at end.
        kExponential = 3,        // e to the power of -(density x distance).
        kExponentialSquared = 4, // e to the power of -(density x distance) squared.
    };

    std::uint32_t mode = kNone;
    float start = 0;
    float end = 1;
    float density = 1;
    std::uint32_t colour = 0; // 0xAARRGGBB.

    bool operator==(const Fog&) const = default;
};

// A draw that is part of one of the game's visibility tests: the GPU counts
// the pixels it reaches that are not hidden behind what is already drawn
// (see "Visibility tests" in docs/graphics/direct3d-replacement.md).
struct VisibilityTest {
    bool active = false;
    std::uint32_t number = 0; // Different for every test.
    // Where on the screen the draw can reach, in the game's pixels (640 x
    // 480): only that part of the picture is read back.
    float left = 0;
    float top = 0;
    float right = 0;
    float bottom = 0;

    bool operator==(const VisibilityTest&) const = default;
};

// How a draw's triangles are drawn.
struct DrawSettings {
    // The textures of stages 0 to 3. Any may be null (white).
    std::shared_ptr<const TextureImage> textures[kTextureStages];
    TextureSampling sampling[kTextureStages];

    // Stages the game set to the picture last shown (its front buffer), as
    // shiny outfits do for their reflections. The window gives them its copy
    // of the last frame's picture (see gpu_drawer.cpp); their textures stay
    // null.
    bool previousPicture[kTextureStages] = {};

    // Null: texture 0 times the diffuse colour.
    std::shared_ptr<const PixelShader> pixelShader;

    RenderStates states;

    Fog fog;

    VisibilityTest visibilityTest;

    bool operator==(const DrawSettings& other) const;
};

// A 3D draw whose vertices the GPU works out itself, by running the game's
// own vertex program for each one (game/shaders/program.vert.hlsl), instead
// of the processor doing it (see docs/graphics/3d-drawing.md).
struct ProgramDraw {
    // Where one of the program's inputs (v0 to v15) comes from.
    struct Attribute {
        std::uint32_t offset = 0;     // In the frame's vertex data, for vertex number 0.
        std::uint32_t stride = 0;     // Bytes from one vertex to the next.
        std::uint32_t type = 0;       // Number type, as Direct3D numbers them.
        std::uint32_t components = 0; // 0: not in the vertex data; use value instead.
        std::array<float, 4> value = {0, 0, 0, 1};
    };

    // The program's instructions, four words each. Shared by every draw that
    // uses the program.
    std::shared_ptr<const std::vector<std::uint32_t>> instructions;

    // The 192 constants (x, y, z, w each), shared while they do not change.
    std::shared_ptr<const std::array<float, 192 * 4>> constants;

    std::array<Attribute, 16> attributes;

    // For finding the same object in two frames (see frame_blender.h). object
    // is made from where the game keeps the vertices. The draw's own copy of
    // them is vertexBytes long and starts at firstVertexByte in the frame's
    // vertex data.
    std::uint64_t object = 0;
    std::uint32_t firstVertexByte = 0;
    std::uint32_t vertexBytes = 0;
    std::uint32_t lowestVertex = 0; // The first vertex number copied.
    std::uint32_t vertexCount = 0;

    // The draw is part of a menu or the race HUD: it stays where it is in
    // the pictures between two of the game's frames.
    bool still = false;

    // The draw is a track in the snow, spray, or the streak behind a spinning
    // board. The game makes them anew each frame, longer or shorter than
    // before.
    bool trail = false;

    // The triangles' vertex numbers, three each, in the frame's indices.
    std::uint32_t firstIndex = 0;
    std::uint32_t indexCount = 0;

    // The draw is a list of points: the falling snow and other particles.
    // Each is drawn as a square (see addPointCorners), and the numbers are
    // then those of the squares' corners: 4 x the vertex number, plus 1 for
    // the right side and 2 for the bottom.
    bool points = false;

    // The draw is a cloud of mist. All clouds on a course share one shape: they
    // are told apart by the place and size they are given.
    bool mist = false;

    // Texture coordinate scale per stage, for textures whose coordinates are
    // in texels rather than 0 to 1.
    std::array<float, kTextureStages> textureScaleU = {1, 1, 1, 1};
    std::array<float, kTextureStages> textureScaleV = {1, 1, 1, 1};
};

// Sets the folder where compiled shaders are saved, so that later runs of the
// game need not compile them again. Call before anything is drawn; without
// it nothing is saved.
void setShaderCacheFolder(const std::filesystem::path& folder);

// Sets the settings file the menu in the game (F1) reads and saves, and the
// folder for screenshots (F2). gameData: the files from the disc, where the menu
// finds pictures of the buttons. Call before anything is drawn.
void setSettingsMenuFiles(const std::filesystem::path& settingsFile,
                          const std::filesystem::path& screenshotFolder,
                          const std::filesystem::path& gameData);

// Runs the game, and returns when it has ended. Everything that is set before anything
// is drawn comes before this. game: starts the game's threads and waits for them to end.
// On a Mac, the calling thread has to be the program's first one, and becomes the
// window thread.
void playGame(const std::function<void()>& game);

// Has the game play and measure itself instead of being played, write a report
// and close (see benchmark.h). playersSettings: the settings the game starts
// with. Call before anything is drawn.
void runBenchmark(const retricky::settings::GameSettings& playersSettings,
                  const std::filesystem::path& reportFile);

// Sets the shape of the picture, width divided by height: 4/3 (the game's
// own) or wider, for wide screens. The 3D scene is drawn across the whole
// width; the game's menus and HUD stay 4:3 in the middle. Call before
// anything is drawn.
void setAspectRatio(float widthOverHeight);

// The width of the picture drawn, in game pixels: kGameWidth at 4:3, more on
// wider screens (see setAspectRatio). The game's own 640 x 480 sits in the
// middle, and the 3D scene is drawn across the whole width.
int pictureWidth();

// Game pixels left (and right) of the game's own 640 x 480.
float sideMargin();

// How many times wider the 3D scene is drawn than the game made it: 1 at 4:3.
// On wider screens the game is told the screen's shape (see
// replaced_SetDisplayMode), so it squeezes a wider view, culling included,
// into its 640 pixels, and the drawers stretch it back out by this much.
// Only the 3D scene is stretched: menus and the HUD are drawn with w = 1 and
// keep their shape in the middle.
float sceneStretch();

// Sets the shape of the race HUD, width divided by height: 4/3 (the game's
// own, in the middle of the screen) up to the picture's own shape. Its left
// and right parts move out towards the sides of a wide screen.
void setHudAspectRatio(float widthOverHeight);

// How far, in game pixels, the race HUD's left and right parts move out
// (0 at 4:3).
float hudMove();

// Whether menu pieces lying wholly in the strip at the top and bottom of the
// screen, which a TV would not show, are left out (they are unless switched
// off). The game parks its menu panels there between screens.
void setScreenEdgeHidden(bool hidden);
bool screenEdgeHidden();

// Whether the menus are shown a little larger, so the border round their
// panels that a TV would not show is off the screen, as on a TV (they are
// unless switched off). Otherwise the border is filled in.
void setMenusCroppedLikeTv(bool cropped);
bool menusCroppedLikeTv();

// Whether the title screen shows the player's own picture, if there is one, and
// artwork in the black around the game's on wide screens (it does unless
// switched off; see title_filler.h).
void setTitleFiller(bool shown);
bool titleFillerShown();

// Whether the game's black bars close in above and below the picture during
// the look at the course before a race (they do unless switched off; see
// replaced_SetDisplaySettings).
void setCinematicBars(bool shown);
bool cinematicBarsShown();

// How far the game's camera sees, as a multiple of the game's own distance:
// 1 as on the Xbox, more to see further (see replaced_PerspectiveFov).
void setDrawDistance(float multiple);
float drawDistance();

// Whether races are seen from the rider's eyes (first person) instead of
// from behind (third person, the game's own; see replaced_EyesView).
void setFirstPerson(bool firstPerson);
bool firstPerson();

// Whether the edges of everything drawn are smoothed with SMAA (see
// gpu_drawer.cpp). They are, but the benchmark turns it off to compare.
void setSmoothEdges(bool smooth);
bool smoothEdges();

// Whether the snow is smooth as on the PS2 (snow_look = "ps2"), or bumpy as
// on the Xbox (the default; see "Snow look" in docs/graphics/3d-drawing.md).
void setSmoothSnow(bool smooth);
bool smoothSnow();

// Shows the HD textures of the player's texture pack (see hd_textures.h). hdTextures()
// is false as well while the drawer cannot show them, which it says with
// setHdTexturesSupported().
void setHdTextures(bool on);
bool hdTextures();
void setHdTexturesSupported(bool supported);

// Whether the edges of shadows are softened, and by how much: 0 to 100
// (see the soft shadow steps in gpu_drawer.cpp).
void setSoftShadows(bool soft, int softness);
bool softShadows();
int shadowSoftness();

// How wide the game's camera sees, as a multiple of the game's own field of
// view: 1 as on the Xbox (see replaced_PerspectiveFov).
void setFieldOfView(float multiple);
float fieldOfView();

// The race HUD's size, as a multiple of the game's own: 1 as on the Xbox.
void setHudSize(float multiple);
float hudSize();

// How many pixels the game is drawn with, in percent of the window's own:
// 100 draws at the window's size, 200 draws twice as wide and twice
// as tall and shrinks the picture to the window, which smooths edges.
void setRenderScale(int percent);
int renderScale();

// The most frames shown a second; kNoFrameRateLimit for as many as the PC
// can. The game itself draws at most 60, as it moves its world 60 times a
// second. Above that, the window shows pictures in between (see
// frame_blender.h).
constexpr int kNoFrameRateLimit = 0;
void setFrameRateLimit(int framesASecond);
int frameRateLimit();

// Whether the render scale is lowered when the graphics card cannot keep up
// (see steady_frame_rate.h). Not unless asked.
void setSteadyFrameRate(bool steady);
bool steadyFrameRateOn();

// Whether each frame is shown whole, from one refresh of the screen to the
// next (vertical sync, the default). Without it, a frame is shown the moment
// it is ready, even halfway down a refresh, which can show as a tear.
void setVerticalSync(bool on);
bool verticalSyncOn();

// Whether the window covers the whole screen without a border (it is a
// normal window unless asked). Alt+Enter switches between the two.
void setBorderlessFullScreen(bool fullScreen);

// How smooth textures look. kAsTheGame reads them as the game asks (the
// Xbox's look); kSharper adds 16x anisotropic filtering to textures that
// have mip levels, so the ground stays sharp into the distance.
enum class TextureFiltering { kAsTheGame, kSharper };
void setTextureFiltering(TextureFiltering filtering);
TextureFiltering textureFiltering();

// The game's gamma ramp: for each colour channel, the brightness shown for
// each of the 256 brightnesses drawn (red, then green, then blue), as
// Direct3D's SetGammaRamp gives it. The game brightens the whole picture this
// way, more on some courses than others. It applies from the next frame shown.
using GammaRamp = std::array<std::uint8_t, 3 * 256>;
void setGammaRamp(const GammaRamp& ramp);

// Switches on logging of the flat draws (menus, HUD, text) of one frame
// every 20 seconds, used to work out the HUD's layout on wide screens.
void setLogFlatDraws(bool on);
bool logFlatDraws();

// Switches on logging of every 3D draw of one frame every 20 seconds (its
// shaders, textures and blending), used to find which draws make the snow,
// the weather and the baked light.
void setLogSceneDraws(bool on);
bool logSceneDraws();

// True if the window draws with the GPU and can take ProgramDraws. If not
// (no GPU, or the environment variable RETRICKY_CPU_VERTEX_PROGRAMS is set),
// the programs are run on the processor and drawn with drawTriangles.
bool gpuRunsVertexPrograms();

// The vertex data and vertex numbers of all the ProgramDraws of a frame. One
// of each for the whole frame, whose memory is used again for later frames:
// setting memory aside for every draw took longer than drawing.
struct ProgramDrawData {
    std::vector<std::byte> vertexData;
    std::vector<std::uint32_t> indices;
};

// Those of the frame being drawn, for the game's drawing code to add to
// before it calls drawProgram. Only one game thread draws at a time.
ProgramDrawData& programDrawData();

// The draws added with drawProgram to the frame being drawn, to change them
// before it is handed over.
std::vector<ProgramDraw>& programDraws();

// Adds a draw whose vertices the GPU works out to the frame being drawn.
void drawProgram(const DrawSettings& settings, const ProgramDraw& draw);

// The number of the game's pixels the GPU counted for a visibility test
// (VisibilityTest::number), or -1 if it has not finished counting yet. The
// GPU draws a frame or two behind the game, so a count comes some frames
// after the test was drawn. Only program draws are counted.
std::int64_t visibilityTestPixels(std::uint32_t number);

// For the drawers: hands over the count for a visibility test.
void reportVisibilityTestPixels(std::uint32_t number, std::uint64_t pixels);

// Fills the frame being drawn with a colour given as 0xAARRGGBB, removing
// everything drawn into it so far.
void clear(std::uint32_t argbColour);

// Clears the depth and stencil buffers of the frame being drawn, keeping the
// picture.
void clearDepth();

// Adds triangles (three vertices each) to the frame being drawn.
void drawTriangles(const DrawSettings& settings, std::vector<Vertex> triangles);

// Adds a picture covering the whole screen to the frame being drawn, such as a
// video frame the game wrote straight into the screen image.
void drawFullScreen(std::shared_ptr<const TextureImage> picture);

// Hands the frame drawn since the last call to the window and waits until it is
// on screen, so the game runs at the screen's refresh rate as it did on the
// Xbox. Closing the window ends the program.
void present();

} // namespace game_window

// The ReTricky launcher: shows the game's settings, saves them to
// user-data/game.toml and starts the game.
//
// It expects to sit in the same folder as the game (retricky.exe), game-data
// and user-data, with its screens in the launcher folder beside it, as
// build-game.bat lays out the dist folder.
//
// Usage: retricky-launcher [--page settings] [--screenshot <file.bmp>]
//   --page        Open on the settings screen instead of the home screen
//   --screenshot  Draw the screen once, save it as a BMP picture and close
//                 (for checking the look)

#include "game_starter.h"
#include "launcher_art.h"
#include "launcher_fonts.h"
#include "launcher_screens.h"
#include "rml_sdl_renderer.h"
#include "rml_sdl_system.h"

#include "retricky/settings/game_settings.h"

#include <RmlUi/Core.h>

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <random>
#include <string>
#include <string_view>
#include <vector>

using namespace retricky;
using namespace retricky::launcher;

namespace {

// The window's size when it opens, and the size the screens are laid out for.
constexpr int kWindowWidth = 1280;
constexpr int kWindowHeight = 720;

// Shown under the logo when the player has no quotes of their own.
constexpr const char* kTagline =
    "Everything that makes SSX Tricky great, rebuilt independently for modern PCs.";

std::vector<std::string> readLines(const std::filesystem::path& path) {
    std::vector<std::string> lines;
    std::ifstream file(path);
    std::string line;
    while (std::getline(file, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        if (!line.empty()) {
            lines.push_back(line);
        }
    }
    return lines;
}

// A random line from the player's own quotes file (theme/quotes.txt, one
// quote per line, such as: "I got the skills to pay the bills!" ~Mac Fraser),
// or the tagline if there is none.
std::string pickQuote(const std::filesystem::path& themeFolder) {
    const std::vector<std::string> quotes = readLines(themeFolder / "quotes.txt");
    if (quotes.empty()) {
        return kTagline;
    }
    std::random_device seed;
    std::uniform_int_distribution<std::size_t> pick(0, quotes.size() - 1);
    return quotes[pick(seed)];
}

// The notes panel: release-notes.txt beside the launcher, written by
// build-game.bat from the latest changes.
std::vector<std::string> readReleaseNotes(const std::filesystem::path& folder) {
    std::vector<std::string> notes = readLines(folder / "release-notes.txt");
    if (notes.empty()) {
        notes.push_back("This is a development build of ReTricky.");
    }
    return notes;
}

struct Options {
    std::string page = "home";
    std::string screenshot; // Empty: run normally.
};

bool parseArguments(int argc, char** argv, Options& options) {
    for (int i = 1; i < argc; ++i) {
        const std::string_view argument = argv[i];
        if (argument == "--page" && i + 1 < argc) {
            options.page = argv[++i];
        } else if (argument == "--screenshot" && i + 1 < argc) {
            options.screenshot = argv[++i];
        } else {
            std::fprintf(stderr, "Usage: retricky-launcher [--page settings] "
                                 "[--screenshot <file.bmp>]\n");
            return false;
        }
    }
    return true;
}

void saveScreenshot(SDL_Renderer* renderer, const std::string& path) {
    SDL_Surface* picture = SDL_RenderReadPixels(renderer, nullptr);
    if (!picture || !SDL_SaveBMP(picture, path.c_str())) {
        std::fprintf(stderr, "Could not save %s: %s\n", path.c_str(), SDL_GetError());
    }
    SDL_DestroySurface(picture);
}

// Says what went wrong in a message box (the launcher has no console).
int fail(const std::string& message) {
    std::fprintf(stderr, "%s\n", message.c_str());
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "ReTricky", message.c_str(), nullptr);
    return 1;
}

} // namespace

int main(int argc, char** argv) {
    Options options;
    if (!parseArguments(argc, argv, options)) {
        return 2;
    }
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        return fail(std::string("Could not start SDL: ") + SDL_GetError());
    }

    const std::filesystem::path folder = SDL_GetBasePath();
    const std::filesystem::path userData = folder / "user-data";
    const std::filesystem::path themeFolder = userData / "theme";

    SDL_Window* window = nullptr;
    SDL_Renderer* renderer = nullptr;
    if (!SDL_CreateWindowAndRenderer("ReTricky", kWindowWidth, kWindowHeight,
                                     SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY, &window,
                                     &renderer)) {
        return fail(std::string("Could not open the launcher's window: ") + SDL_GetError());
    }
    SDL_SetRenderVSync(renderer, 1);
    SDL_SetWindowMinimumSize(window, 960, 540);

    RmlSdlRenderer rmlRenderer(renderer);
    RmlSdlSystem rmlSystem;
    Rml::SetRenderInterface(&rmlRenderer);
    Rml::SetSystemInterface(&rmlSystem);
    Rml::Initialise();

    if (const std::string problem = loadFonts(themeFolder); !problem.empty()) {
        return fail(problem);
    }

    int pixelWidth = 0;
    int pixelHeight = 0;
    SDL_GetWindowSizeInPixels(window, &pixelWidth, &pixelHeight);
    Rml::Context* context = Rml::CreateContext("launcher", {pixelWidth, pixelHeight});

    bool quit = false;
    GameStarter game(folder);
    LauncherScreens screens(settings::gameSettingsPath(userData), readReleaseNotes(folder),
                            pickQuote(themeFolder),
                            {[&game] { return game.start(); }, [&quit] { quit = true; }});
    if (!screens.connect(*context)) {
        return fail("Could not set up the launcher's screens.");
    }

    const std::filesystem::path page = folder / "launcher" / "launcher.rml";
    Rml::ElementDocument* document = context->LoadDocument(page.string());
    if (!document) {
        return fail("Could not load " + page.string() +
                    ". Is the launcher folder next to "
                    "retricky-launcher?");
    }
    document->Show();
    screens.showPage(options.page);

    LauncherArt art(renderer, themeFolder);
    bool gameWasRunning = false;
    int framesDrawn = 0;
    while (!quit) {
        // Wake for input, or often enough for hover effects and the game check.
        SDL_Event event;
        bool haveEvent = SDL_WaitEventTimeout(&event, gameWasRunning ? 250 : 16);
        while (haveEvent) {
            if (event.type == SDL_EVENT_QUIT) {
                quit = true;
            } else if (event.type == SDL_EVENT_KEY_DOWN && event.key.key == SDLK_ESCAPE) {
                screens.showPage("home");
            } else {
                passMouseEvent(*context, event, SDL_GetWindowPixelDensity(window));
            }
            haveEvent = SDL_PollEvent(&event);
        }

        // Out of the way while the game runs; back when it closes.
        const bool gameRunning = game.running();
        if (gameRunning && !gameWasRunning) {
            SDL_HideWindow(window);
        } else if (!gameRunning && gameWasRunning) {
            SDL_ShowWindow(window);
            SDL_RaiseWindow(window);
            screens.setStatus("");
        }
        gameWasRunning = gameRunning;
        if (gameRunning) {
            continue;
        }

        SDL_GetWindowSizeInPixels(window, &pixelWidth, &pixelHeight);
        context->SetDimensions({pixelWidth, pixelHeight});
        // One dp is one pixel of a 720-pixel-high window.
        context->SetDensityIndependentPixelRatio(static_cast<float>(pixelHeight) /
                                                 static_cast<float>(kWindowHeight));
        context->Update();

        SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
        SDL_RenderClear(renderer);
        art.draw(static_cast<float>(pixelWidth), static_cast<float>(pixelHeight));
        rmlRenderer.beginFrame();
        context->Render();
        rmlRenderer.endFrame();

        // A few frames first, so pictures and fonts have loaded.
        if (!options.screenshot.empty() && ++framesDrawn == 3) {
            saveScreenshot(renderer, options.screenshot);
            quit = true;
        }
        SDL_RenderPresent(renderer);
    }

    Rml::Shutdown();
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}

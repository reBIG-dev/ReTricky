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

#include "disk_importer.h"
#include "game_starter.h"
#include "launcher_art.h"
#include "launcher_fonts.h"
#include "launcher_input.h"
#include "launcher_screens.h"
#include "rml_sdl_renderer.h"
#include "rml_sdl_system.h"
#include "site_links.h"
#include "updater.h"

#include "retricky/settings/game_settings.h"

#include <RmlUi/Core.h>

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <optional>
#include <random>
#include <string>
#include <string_view>
#include <vector>

using namespace retricky;
using namespace retricky::launcher;

namespace {

// The size the screens are laid out for. The window opens at this shape,
// smaller if the screen is small (see windowSize).
constexpr int kLayoutWidth = 1280;
constexpr int kLayoutHeight = 720;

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
            // Made absolute now, as the launcher moves to its own folder later.
            options.screenshot = std::filesystem::absolute(argv[++i]).string();
        } else {
            std::fprintf(stderr, "Usage: retricky-launcher [--page settings] "
                                 "[--screenshot <file.bmp>]\n");
            return false;
        }
    }
    return true;
}

// A 16:9 window at most two thirds of the screen's height, so it opens as a
// window with room around it, also on small screens and ones that are scaled.
SDL_Point windowSize() {
    SDL_Rect usable = {};
    if (!SDL_GetDisplayUsableBounds(SDL_GetPrimaryDisplay(), &usable) || usable.h <= 0) {
        return {kLayoutWidth, kLayoutHeight};
    }
    int height = std::min(kLayoutHeight, usable.h * 2 / 3);
    int width = height * 16 / 9;
    if (width > usable.w * 9 / 10) {
        width = usable.w * 9 / 10;
        height = width * 9 / 16;
    }
    return {width, height};
}

void saveScreenshot(SDL_Renderer* renderer, const std::string& path) {
    SDL_Surface* picture = SDL_RenderReadPixels(renderer, nullptr);
    if (!picture || !SDL_SaveBMP(picture, path.c_str())) {
        std::fprintf(stderr, "Could not save %s: %s\n", path.c_str(), SDL_GetError());
    }
    SDL_DestroySurface(picture);
}

// The disc image the player picked in the file window. The window answers on
// another thread, so the choice waits here until the next frame takes it.
struct PickedDiskImage {
    std::mutex lock;
    std::optional<std::filesystem::path> path;
};

void SDLCALL diskImagePicked(void* userData, const char* const* files, int) {
    if (files && files[0]) {
        auto* picked = static_cast<PickedDiskImage*>(userData);
        const std::lock_guard<std::mutex> guard(picked->lock);
        picked->path = std::filesystem::path(files[0]);
    }
}

void askForDiskImage(SDL_Window* window, PickedDiskImage& picked) {
    static const SDL_DialogFileFilter kFilters[] = {{"Xbox disc images", "iso;xiso"},
                                                    {"All files", "*"}};
    SDL_ShowOpenFileDialog(diskImagePicked, &picked, window, kFilters, 2, nullptr, false);
}

// Opens the launcher again (after an update) in the background.
void startLauncherAgain(const std::filesystem::path& folder) {
#ifdef _WIN32
    const std::string program = (folder / "retricky-launcher.exe").string();
#else
    const std::string program = (folder / "retricky-launcher").string();
#endif
    const char* arguments[] = {program.c_str(), nullptr};
    const SDL_PropertiesID properties = SDL_CreateProperties();
    SDL_SetPointerProperty(properties, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, arguments);
    SDL_SetBooleanProperty(properties, SDL_PROP_PROCESS_CREATE_BACKGROUND_BOOLEAN, true);
    SDL_Process* process = SDL_CreateProcessWithProperties(properties);
    SDL_DestroyProperties(properties);
    if (process) {
        SDL_DestroyProcess(process);
    }
}

// What the update line says, and its button, for the updater's state.
void showUpdateState(const Updater& updater, LauncherScreens& screens) {
    switch (updater.state()) {
    case Updater::State::kAvailable:
        screens.showUpdate("ReTricky " + updater.newVersion() + " is out.", "Update now");
        break;
    case Updater::State::kInstalling:
        screens.showUpdate("Updating to ReTricky " + updater.newVersion() + "...", "");
        break;
    case Updater::State::kInstalled:
        screens.showUpdate("Updated to ReTricky " + updater.newVersion() + ".", "Restart");
        break;
    case Updater::State::kFailed:
        screens.showUpdate(updater.message(), "");
        break;
    default:
        screens.showUpdate("", "");
        break;
    }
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
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) {
        return fail(std::string("Could not start SDL: ") + SDL_GetError());
    }

    const std::filesystem::path folder = SDL_GetBasePath();
    const std::filesystem::path userData = folder / "user-data";
    const std::filesystem::path themeFolder = userData / "theme";

    SDL_Window* window = nullptr;
    SDL_Renderer* renderer = nullptr;
    const SDL_Point size = windowSize();
    if (!SDL_CreateWindowAndRenderer("ReTricky", size.x, size.y,
                                     SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY, &window,
                                     &renderer)) {
        return fail(std::string("Could not open the launcher's window: ") + SDL_GetError());
    }
    SDL_SetRenderVSync(renderer, 1);
    SDL_SetWindowMinimumSize(window, 640, 360);
    // The snowflake in the title bar and task bar.
    if (SDL_Surface* icon =
            SDL_LoadSurface((folder / "launcher" / "retricky-icon.png").string().c_str())) {
        SDL_SetWindowIcon(window, icon);
        SDL_DestroySurface(icon);
    }

    RmlSdlRenderer rmlRenderer(renderer);
    RmlSdlSystem rmlSystem(folder / "logs" / "launcher.log");
    Rml::SetRenderInterface(&rmlRenderer);
    Rml::SetSystemInterface(&rmlSystem);
    Rml::Initialise();

    if (const std::string problem = loadFonts(themeFolder, folder / "launcher"); !problem.empty()) {
        return fail(problem);
    }

    int pixelWidth = 0;
    int pixelHeight = 0;
    SDL_GetWindowSizeInPixels(window, &pixelWidth, &pixelHeight);
    Rml::Context* context = Rml::CreateContext("launcher", {pixelWidth, pixelHeight});

    bool quit = false;
    GameStarter game(folder);
    DiskImporter importer(folder);
    PickedDiskImage pickedImage;
    Updater updater(folder);
    updater.startChecking();
    LauncherScreens screens(
        settings::gameSettingsPath(userData), readReleaseNotes(folder), pickQuote(themeFolder),
        {[&game] { return game.start(); }, [&quit] { quit = true; },
         [&] { askForDiskImage(window, pickedImage); }, [&updater] { updater.startInstalling(); },
         [&] {
             startLauncherAgain(folder);
             quit = true;
         },
         [](const std::string& address) { SDL_OpenURL(address.c_str()); }});
    screens.setSiteLinks(readSiteLinks(folder / "launcher" / "links.txt"));
    if (!screens.connect(*context)) {
        return fail("Could not set up the launcher's screens.");
    }

    // The screens are loaded by a path relative to the launcher's own folder.
    // RmlUi reads a Windows path with a drive letter ("G:\...") as a web
    // address and then cannot find the pictures the screens use.
    std::error_code folderProblem;
    std::filesystem::current_path(folder, folderProblem);
    const std::filesystem::path page = std::filesystem::path("launcher") / "launcher.rml";
    Rml::ElementDocument* document = context->LoadDocument(page.generic_string());
    if (!document) {
        return fail("Could not load " + (folder / page).string() +
                    ". Is the launcher folder next to "
                    "retricky-launcher?");
    }
    document->Show();
    screens.showPage(options.page);

    LauncherArt art(renderer, nextBackground(themeFolder, userData / "launcher.toml"), themeFolder);
    bool gameWasRunning = false;
    LauncherInput input;
    bool scrollToChosen = false;
    DiskImporter::State lastImportState = DiskImporter::State::kIdle;
    int framesDrawn = 0;
    while (!quit) {
        // Wake for input, or often enough for hover effects and the game check.
        SDL_Event event;
        bool haveEvent = SDL_WaitEventTimeout(&event, gameWasRunning ? 250 : 16);
        while (haveEvent) {
            if (event.type == SDL_EVENT_QUIT) {
                quit = true;
            } else if (!gameWasRunning && input.handle(event, screens)) {
                scrollToChosen = true;
            } else {
                passMouseEvent(*context, event, SDL_GetWindowPixelDensity(window));
            }
            haveEvent = SDL_PollEvent(&event);
        }

        // A disc image picked in the file window starts importing.
        {
            const std::lock_guard<std::mutex> guard(pickedImage.lock);
            if (pickedImage.path) {
                importer.start(*pickedImage.path);
                pickedImage.path.reset();
            }
        }
        const DiskImporter::State importState = importer.state();
        std::string diskMessage = importer.message();
        if (importState == DiskImporter::State::kIdle) {
            diskMessage = importer.diskImported() ? "Your disk is imported. Ready to play."
                                                  : "No disk imported yet.";
        }
        screens.showDisk(importer.diskImported(), importState == DiskImporter::State::kWorking,
                         importer.percent(), diskMessage);
        // Once the import is done, back to the home screen and its Play button.
        if (importState == DiskImporter::State::kDone && lastImportState != importState) {
            screens.showPage("home");
        }
        lastImportState = importState;
        showUpdateState(updater, screens);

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
                                                 static_cast<float>(kLayoutHeight));
        if (input.update(screens)) {
            scrollToChosen = true;
        }
        context->Update();
        // Keep the button chosen with keys in view when the rows scroll.
        if (scrollToChosen) {
            if (Rml::Element* chosen = document->QuerySelector(".focused")) {
                chosen->ScrollIntoView(Rml::ScrollIntoViewOptions(Rml::ScrollAlignment::Nearest));
            }
            scrollToChosen = false;
        }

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

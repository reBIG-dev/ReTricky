// The ReTricky launcher: shows the game's settings, saves them to
// user-data/game.toml and starts the game.
//
// It expects to sit in the same folder as the game (retricky.exe), game-data
// and user-data, with its screens in the launcher folder beside it, as
// build-game.bat lays out the dist folder. In a Mac app they are in the places macOS
// has for them (see retricky/input/program_folders.h).
//
// Usage: retricky-launcher [--page settings|mods|community] [--screenshot <file.bmp>]
//        retricky-launcher --install [--disc=<image>]
//   --page        Open on that screen instead of the home screen
//   --screenshot  Draw the screen once, save it as a BMP picture and close
//                 (for checking the look)
//   --install     Install the game without a window, say how far it is, and close
//                 (install_only.h)
//   --disc        The disc image to install from

#include "community_feed.h"
#include "disk_importer.h"
#include "game_builder.h"
#include "game_presence.h"
#include "game_starter.h"
#include "install_only.h"
#include "launcher_art.h"
#include "launcher_fonts.h"
#include "launcher_input.h"
#include "launcher_screens.h"
#include "mod_folders.h"
#include "mod_installer.h"
#include "mod_places.h"
#include "release_info.h"
#include "release_notes.h"
#include "rml_sdl_renderer.h"
#include "rml_sdl_system.h"
#include "site_links.h"
#include "top_bar.h"
#include "updater.h"
#include "whats_new.h"

#include "retricky/core/build_info.h"
#include "retricky/input/open_folder.h"
#include "retricky/input/program_folders.h"
#include "retricky/settings/game_settings.h"

#include <RmlUi/Core.h>

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <mutex>
#include <optional>
#include <random>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace retricky;
using namespace retricky::launcher;

namespace {

// The size the screens are laid out for. The window opens at this shape,
// smaller if the screen is small (see windowSize).
constexpr int kLayoutWidth = 1280;
constexpr int kLayoutHeight = 720;

// How high the top bar is in that layout, as in launcher.rcss.
constexpr float kBarHeight = 52.0f;

// Said when something needs ReTricky's files while an update replaces them.
constexpr const char* kWaitForUpdate = "ReTricky is updating. Please wait until it is done.";

// Said when the window to choose a disc image could not open. Windows and macOS
// have one of their own. On Linux it comes from the desktop, or from Zenity.
#ifdef __linux__
constexpr const char* kNoFileWindow =
    "The file window could not open. Install \"zenity\" with your "
    "system's software app, then start the launcher again.";
#else
constexpr const char* kNoFileWindow = "The file window could not open. Please try again.";
#endif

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
// or "" if there is none.
std::string pickQuote(const std::filesystem::path& themeFolder) {
    const std::vector<std::string> quotes = readLines(themeFolder / "quotes.txt");
    if (quotes.empty()) {
        return "";
    }
    std::random_device seed;
    std::uniform_int_distribution<std::size_t> pick(0, quotes.size() - 1);
    return quotes[pick(seed)];
}

struct Options {
    std::string page = "home";
    std::string screenshot; // Empty: run normally.
    bool install = false;   // Only install the game.
    std::filesystem::path disc;
};

bool parseArguments(int argc, char** argv, Options& options) {
    constexpr std::string_view kDisc = "--disc=";
    for (int i = 1; i < argc; ++i) {
        const std::string_view argument = argv[i];
        if (argument == "--page" && i + 1 < argc) {
            options.page = argv[++i];
        } else if (argument == "--screenshot" && i + 1 < argc) {
            // Made absolute now, as the launcher moves to its own folder later.
            options.screenshot = std::filesystem::absolute(argv[++i]).string();
        } else if (argument == "--install") {
            options.install = true;
        } else if (argument.starts_with(kDisc)) {
            options.disc = std::filesystem::path(argument.substr(kDisc.size()));
        } else {
            std::fprintf(stderr, "Usage: retricky-launcher [--page settings|mods|community] "
                                 "[--screenshot <file.bmp>]\n"
                                 "       retricky-launcher --install [--disc=<image>]\n");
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

// The disc image the player picked in the file window. The window
// answers on another thread, so the choice waits here until the next frame
// takes it.
struct PickedPath {
    std::mutex lock;
    std::optional<std::filesystem::path> path;
    bool couldNotOpen = false;

    // The choice, once, or nothing if none was made since the last time.
    std::optional<std::filesystem::path> take() {
        const std::lock_guard<std::mutex> guard(lock);
        return std::exchange(path, std::nullopt);
    }

    // Whether the file window failed to open since the last time.
    bool takeCouldNotOpen() {
        const std::lock_guard<std::mutex> guard(lock);
        return std::exchange(couldNotOpen, false);
    }
};

// SDL gives no list at all when the window could not open, and an empty one when
// the player closed it without a choice.
void SDLCALL pathPicked(void* userData, const char* const* files, int) {
    auto* picked = static_cast<PickedPath*>(userData);
    const std::lock_guard<std::mutex> guard(picked->lock);

    if (!files) {
        std::fprintf(stderr, "Could not open the file window: %s\n", SDL_GetError());
        picked->couldNotOpen = true;
    } else if (files[0]) {
        picked->path = std::filesystem::path(files[0]);
    }
}

void askForDiskImage(SDL_Window* window, PickedPath& picked) {
    static const SDL_DialogFileFilter kFilters[] = {{"Xbox disc images", "iso;xiso"},
                                                    {"All files", "*"}};
    SDL_ShowOpenFileDialog(pathPicked, &picked, window, kFilters, 2, nullptr, false);
}

// How far the game is installed: first the disk's files are copied
// (DiskImporter), then the game's code is built from them (GameBuilder).
LauncherScreens::Installation installationState(const DiskImporter& importer,
                                                const GameBuilder& builder) {
    LauncherScreens::Installation shown;
    shown.button = "Import disc image...";
    shown.copied = importer.diskImported();

    if (importer.state() == DiskImporter::State::kWorking) {
        shown.working = true;
        shown.percent = importer.percent();
        shown.message = importer.message();
        if (builder.needed()) {
            shown.message = "Step 1 of 2. " + shown.message;
        }
    } else if (builder.state() == GameBuilder::State::kWorking) {
        shown.working = true;
        shown.percent = builder.percent();
        shown.message = "Step 2 of 2. " + builder.message();
    } else if (importer.state() == DiskImporter::State::kFailed) {
        shown.ready = shown.copied && !builder.needed();
        shown.message = importer.message();
    } else if (!shown.copied) {
        shown.message = "No disk imported yet.";
    } else if (builder.needed()) {
        shown.message = builder.message();
        shown.button = "Try again";
    } else {
        shown.ready = true;
        shown.message = "Your disk is imported. Ready to play.";
    }

    return shown;
}

// What the update line says, and its button, for the updater's state.
void showUpdateState(const Updater& updater, LauncherScreens& screens) {
    switch (updater.state()) {
    case Updater::State::kAvailable:
        screens.showUpdate("ReTricky " + updater.newVersion() + " is out. You have " +
                               versionText(core::version()) + ".",
                           "Update");
        break;
    case Updater::State::kInstalling:
        screens.showUpdate(updater.percent() < 100
                               ? "Downloading ReTricky " + updater.newVersion() + ": " +
                                     std::to_string(updater.percent()) + "%"
                               : "Installing ReTricky " + updater.newVersion() + "...",
                           "");
        break;
    case Updater::State::kInstalled: // Only seen with unsaved settings: see main.
        screens.showUpdate("ReTricky " + updater.newVersion() + " is installed.", "Restart");
        break;
    case Updater::State::kFailed:
        screens.showUpdate(updater.message(), "Try again");
        break;
    case Updater::State::kChecking:
    case Updater::State::kUpToDate:
    case Updater::State::kUnknown:
        screens.showUpdate("", "");
        break;
    }
}

// Shows the latest release's notes in the What's New box. If there are none, the box
// keeps what it has.
void showReleaseNotes(const Updater& updater, LauncherScreens& screens) {
    const std::optional<Release> release = updater.latestRelease();
    WhatsNew news = release ? whatsNewFromRelease(*release) : WhatsNew{};
    if (!news.title.empty()) {
        screens.setWhatsNew(std::move(news));
    }
}

// Adds style rules to the screens, over the ones in launcher.rcss.
void addStyle(Rml::ElementDocument& document, const std::string& rules) {
    const Rml::SharedPtr<Rml::StyleSheetContainer> added =
        Rml::Factory::InstanceStyleSheetString(rules);
    if (added && document.GetStyleSheetContainer()) {
        document.SetStyleSheetContainer(
            document.GetStyleSheetContainer()->CombineStyleSheetContainer(*added));
    }
}

// Puts camera presets that lie too deep in the mods folder where they belong. The one that is
// chosen stays chosen.
void movePresets(const std::filesystem::path& userData, const std::filesystem::path& placesFile) {
    ModPlaces places(placesFile);
    mod_choices::Choices choices(mod_choices::choicesFile(userData));
    for (const MovedPreset& moved : moveNestedPresets(settings::modsFolder(userData))) {
        places.set(moved.mod, {"ui/" + moved.to});
        for (const std::string& name : settings::cameraPresetFilesOf(userData)) {
            if (name.starts_with(moved.to + "/")) {
                choices.rename(ModCategory::kCameras, moved.from + name.substr(moved.to.size()),
                               name);
                choices.write();
            }
        }

        const std::filesystem::path file = settings::gameSettingsPath(userData);
        settings::GameSettings values = settings::readGameSettings(file).settings;
        if (values.cameraPreset.starts_with(moved.from + "/")) {
            values.cameraPreset.replace(0, moved.from.size(), moved.to);
            settings::writeGameSettings(values, file);
        }
    }
}

// Opens a web address in the player's browser.
void openAddress(const std::string& address) {
    SDL_OpenURL(address.c_str());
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
    if (options.install) {
        return installOnly(input::playerFolder(), input::programFolder(), options.disc, std::cout);
    }
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) {
        return fail(std::string("Could not start SDL: ") + SDL_GetError());
    }

    // ReTricky's own files, and the player's. Only on a Mac are these two folders.
    const std::filesystem::path folder = input::programFolder();
    const std::filesystem::path playerFolder = input::playerFolder();
    const std::filesystem::path userData = playerFolder / "user-data";
    const std::filesystem::path themeFolder = userData / "theme";
    const std::filesystem::path modPlaces = userData / "community-mods.txt";
    makeModFolders(playerFolder / "mods");
    movePresets(userData, modPlaces);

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

    input::ButtonIcons icons(playerFolder / "game-data", input::iconsFolder());
    RmlSdlRenderer rmlRenderer(renderer, icons, userData, settings::modsFolder(userData),
                               userData / "community", userData / "trickyhub" / "avatar.jpg");
    RmlSdlSystem rmlSystem(playerFolder / "logs" / "launcher.log");
    rmlSystem.setWindow(window);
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
    GameStarter game(playerFolder);
    GamePresence presence(userData);
    DiskImporter importer(playerFolder);
    GameBuilder builder(playerFolder, folder);

    // The disk is there but the game's code is not, or it is from before an
    // update of ReTricky: build it without being asked.
    if (options.screenshot.empty() && importer.diskImported() && builder.needed()) {
        builder.start();
    }

    PickedPath pickedImage;
    const std::filesystem::path app = input::appAround(folder);
    Updater updater(app.empty() ? folder : app, playerFolder);
    updater.startChecking();
    ModInstaller installer(playerFolder / "mods", userData / "downloads", modPlaces);
    HubAccount account(userData / "trickyhub", openAddress);
    LauncherScreens screens(
        settings::gameSettingsPath(userData), icons, pickQuote(themeFolder),
        {[&]() -> std::string { return updater.replacingFiles() ? kWaitForUpdate : game.start(); },
         [&quit] { quit = true; },
         [&] {
             if (updater.replacingFiles()) {
                 screens.setStatus(kWaitForUpdate);
             } else if (importer.diskImported() && builder.needed()) {
                 builder.start(); // "Try again"
             } else {
                 askForDiskImage(window, pickedImage);
             }
         },
         [&] {
             // Importing uses files that the update replaces.
             if (importer.state() == DiskImporter::State::kWorking ||
                 builder.state() == GameBuilder::State::kWorking) {
                 screens.setStatus("ReTricky can update once the import is "
                                   "finished.");
             } else {
                 updater.startInstalling();
             }
         },
         [&] {
             updater.openLauncherAgain();
             quit = true;
         },
         openAddress,
         {openAddress, [&](const CommunityMod& mod) { installer.install(mod); },
          [&](const CommunityMod& mod) { return installer.progressOf(mod); },
          [&](const CommunityMod& mod) {
              screens.setStatus(input::openFolder(installer.folderOf(mod)));
          },
          [&] { account.signIn(); }, [&] { account.signOut(); }}});
    screens.setSiteLinks(readSiteLinks(folder / "launcher" / "links.txt"));
    screens.setWhatsNew(readWhatsNew(folder / "launcher" / "whats-new.txt"));
    showReleaseNotes(updater, screens); // From the last time, until GitHub answers.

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
    if (updater.justUpdated()) {
        screens.showDone("Updated to ReTricky " + versionText(core::version()) + ".");
    }

    LauncherArt art(renderer,
                    nextBackground(themeFolder, folder / "launcher" / "backgrounds",
                                   userData / "launcher.toml"),
                    folder / "launcher" / "backgrounds" / "community", themeFolder);
    addStyle(*document, matchingStyle(art.mainColour()));
    CommunityFeed community(folder / "launcher" / "community.txt", userData / "community");
    bool gameWasRunning = false;
    LauncherInput input;
    TopBar topBar;
    bool scrollToChosen = false;
    DiskImporter::State lastImportState = DiskImporter::State::kIdle;
    bool wasInstalling = false;
    bool saidUpToDate = false;
    bool checkedForRelease = false;
    int framesDrawn = 0;

    while (!quit) {
        // Wake for input, or often enough for hover effects and the game check.
        SDL_Event event;
        bool haveEvent = SDL_WaitEventTimeout(&event, gameWasRunning ? 250 : 16);
        while (haveEvent) {
            if (event.type == SDL_EVENT_QUIT) {
                quit = true;
            } else if (!gameWasRunning && passTextEvent(*context, event)) {
                // It was for the search field.
            } else if (!gameWasRunning && input.handle(event, screens)) {
                scrollToChosen = true;
            } else {
                passMouseEvent(*context, event, SDL_GetWindowPixelDensity(window));
            }

            // The player may have added a texture pack or a picture meanwhile.
            if (event.type == SDL_EVENT_WINDOW_FOCUS_GAINED) {
                screens.lookForFiles();
            }

            haveEvent = SDL_PollEvent(&event);
        }

        // A disc image picked in the file window starts importing.
        const auto image = pickedImage.take();
        if (image && updater.replacingFiles()) {
            screens.setStatus(kWaitForUpdate); // It began while the file window was open.
        } else if (image) {
            importer.start(*image);
        }

        if (pickedImage.takeCouldNotOpen()) {
            screens.setStatus(kNoFileWindow);
        }

        // Once its files are there, the game's code is built from them.
        const DiskImporter::State importState = importer.state();
        if (importState == DiskImporter::State::kDone && lastImportState != importState &&
            builder.needed()) {
            builder.start();
        }

        lastImportState = importState;
        const LauncherScreens::Installation installation = installationState(importer, builder);
        screens.showInstallation(installation);

        // Once it is installed, back to the home screen and its Play button.
        if (installation.ready && wasInstalling) {
            screens.showPage("home");
        }

        wasInstalling = installation.working || (wasInstalling && !installation.ready);
        showUpdateState(updater, screens);

        if (screens.page() == "community") {
            community.open();
            account.open();
        }
        if (std::optional<CommunityNews> news = community.takeNews()) {
            screens.community().setNews(std::move(*news));
        }
        if (std::optional<HubPlayer> player = account.takePlayer()) {
            screens.community().setPlayer(std::move(*player));
        }
        if (installer.takeChanged()) {
            screens.community().showProgress();
        }
        if (const auto message = installer.takeMessage()) {
            if (message->good) {
                screens.showDone(message->text);
            } else {
                screens.setStatus(message->text);
            }
        }

        if (!checkedForRelease && updater.state() != Updater::State::kChecking) {
            showReleaseNotes(updater, screens);
            checkedForRelease = true;
        }

        // Once updated, on with the new launcher. Settings that are not saved yet
        // would be lost, so then the player presses Restart.
        if (updater.state() == Updater::State::kInstalled && !screens.hasUnsavedSettings()) {
            updater.openLauncherAgain();
            quit = true;
        }

        if (installation.ready && !saidUpToDate && updater.state() == Updater::State::kUpToDate) {
            screens.showUpToDate();
            saidUpToDate = true;
        }

        // Out of the way while the game runs; back when it closes.
        const bool gameRunning = game.running();
        if (gameRunning && !gameWasRunning) {
            SDL_HideWindow(window);
        } else if (!gameRunning && gameWasRunning) {
            SDL_ShowWindow(window);
            SDL_RaiseWindow(window);
            screens.setStatus("");
            screens.gameClosed();
            openControllers(); // Those connected in the meantime.
        }
        gameWasRunning = gameRunning;
        presence.update(gameRunning);
        if (gameRunning) {
            continue;
        }

        SDL_GetWindowSizeInPixels(window, &pixelWidth, &pixelHeight);
        context->SetDimensions({pixelWidth, pixelHeight});

        // The screens are laid out for 1280 x 720 and scaled to fit the window
        // both ways, so nothing is cut off or overlaps in a narrow window.
        context->SetDensityIndependentPixelRatio(
            std::min(static_cast<float>(pixelWidth) / static_cast<float>(kLayoutWidth),
                     static_cast<float>(pixelHeight) / static_cast<float>(kLayoutHeight)));
        screens.updateCapture();

        if (input.update(screens)) {
            scrollToChosen = true;
        }

        screens.update(*context);
        topBar.fit(*document, *context);

        // Keep the button chosen with keys in view when the rows scroll.
        if (scrollToChosen) {
            if (Rml::Element* chosen = document->QuerySelector(".focused")) {
                chosen->ScrollIntoView(Rml::ScrollIntoViewOptions(Rml::ScrollAlignment::Nearest));
            }

            scrollToChosen = false;
        }

        SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
        SDL_RenderClear(renderer);
        if (screens.page() == "community") {
            art.drawCommunity(static_cast<float>(pixelWidth), static_cast<float>(pixelHeight),
                              kBarHeight * context->GetDensityIndependentPixelRatio());
        } else {
            art.draw(static_cast<float>(pixelWidth), static_cast<float>(pixelHeight));
        }
        rmlRenderer.beginFrame();
        context->Render();
        rmlRenderer.endFrame();

        // A few frames first, so pictures and fonts have loaded and the top bar fits,
        // and only once the release notes and the Community screen's videos are there.
        const bool filled =
            checkedForRelease && (screens.page() != "community" || community.finished());
        if (!options.screenshot.empty() && filled && ++framesDrawn == 8) {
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

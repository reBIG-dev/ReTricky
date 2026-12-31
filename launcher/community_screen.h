// The Community screen: TrickyHub's mods in the wide panel, with their details and downloads,
// and the Community Feed with videos and pictures in the narrow one.
//
// What is in them comes from CommunityFeed (community_feed.h), and ModInstaller
// (mod_installer.h) downloads the mods. The layout is in ui/launcher.rml.
#pragma once

#include "community_feed.h"
#include "hub_account.h"
#include "mod_installer.h"

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/DataModelHandle.h>

#include <functional>
#include <string>
#include <vector>

namespace retricky::launcher {

class CommunityScreen {
  public:
    struct Actions {
        // Opens a web address in the player's browser.
        std::function<void(const std::string&)> openAddress;
        std::function<void(const CommunityMod&)> install;
        std::function<ModInstaller::Progress(const CommunityMod&)> progressOf;
        // Shows an installed mod's folder.
        std::function<void(const CommunityMod&)> openFolder;
        std::function<void()> signIn; // To TrickyHub, in the browser.
        std::function<void()> signOut;
    };

    explicit CommunityScreen(Actions actions);

    // Makes the data the screen shows, as part of the launcher's.
    void bind(Rml::DataModelConstructor& constructor);

    // What to show. Can be called again with more.
    void setNews(CommunityNews news);

    // Who is signed in to TrickyHub.
    void setPlayer(HubPlayer player);

    // Shows again how far the downloads are.
    void showProgress();

    // Call before each update of the context.
    void update(Rml::Context& context);

    // The names of the buttons, as lines from top to bottom, and the first one.
    std::vector<std::vector<std::string>> focusLines() const;
    std::string firstFocus() const;

    // Presses a button by its name. Returns false if there is no such button.
    bool press(const std::string& name);

    // Closes the open menu or details. Returns false if neither was open.
    bool goBack();

    // Chooses the kind of mod to the left (-1) or right (1).
    void nextTab(int step);

  private:
    // A mod as the screen shows it.
    struct ModCard {
        std::string title;
        std::string author;
        std::string version;
        std::string kind; // Such as "Boards • BX, Freestyle".
        bool openTricky = false;
        bool reTricky = false;
        std::string likes;
        std::string favourites;
        std::string description;
        std::string size;
        std::string downloads;
        std::string date;
        std::string picture;
        std::string button; // What the download button says.
        bool ready = false; // That button starts a download.
        std::string tags;
    };

    // A video or a picture in the Community Feed.
    struct FeedCard {
        std::string title;
        std::string maker;   // Such as "VooseGames • Shorts".
        std::string initial; // The first letter of who made it.
        std::string tag;
        std::string picture;
        bool video = false; // Otherwise a picture from the gallery.
        std::string address;
    };

    ModCard cardOf(const CommunityMod& mod) const;
    void fillMods();
    void fillFeed();
    std::vector<FeedCard> modPictures() const;
    void pressDownload(const CommunityMod& mod);
    void changed(const char* variable);
    // The account menu's buttons, top to bottom.
    std::vector<std::string> accountButtons() const;
    // Presses one of them. Returns false if there is no such button.
    bool pressAccount(const std::string& name);

    Actions actions_;
    Rml::DataModelHandle model_;
    CommunityNews news_;
    HubPlayer player_;
    std::string playerInitial_; // Stands in for their picture.
    bool accountMenu_ = false;  // Whether the menu under their name is open.

    std::string tab_ = "all"; // Of the mods.
    std::string search_;
    std::string order_ = "newest";
    std::string orderName_;
    bool orderMenu_ = false;         // Whether the menu of the orders is open.
    std::vector<CommunityMod> mods_; // Those that fit the above.
    std::vector<ModCard> cards_;
    std::size_t cardsInRow_ = 3; // How many fit beside each other.
    CommunityMod detailsOf_;     // The mod whose details are open. Without an id, none is.
    ModCard details_;
    bool detailsOpen_ = false;

    std::string feedTab_ = "all";
    std::vector<FeedCard> feed_;

    bool toSearch_ = false;  // The search field is to be typed in, from the next update on.
    bool toTop_ = false;     // The mods are to be scrolled to the top,
    bool feedToTop_ = false; // and the feed.
};

} // namespace retricky::launcher

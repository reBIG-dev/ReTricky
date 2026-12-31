// Signs the player in to TrickyHub, in the background, without ever seeing a password.
//
// The launcher asks TrickyHub for a code and opens its page in the player's browser. There
// they sign in, compare the code and agree. Meanwhile the launcher asks again and again
// whether they have, and then gets a token of its own. All the token can do is say who the
// player is. It is kept in user-data/trickyhub, so the player stays signed in.
#pragma once

#include <atomic>
#include <filesystem>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <thread>

namespace retricky::launcher {

struct HubPlayer {
    std::string name; // "" if nobody is signed in.
    std::string pictureAddress;
    std::string picture; // For the screens (see RmlSdlRenderer), or "".
    bool admin = false;  // May approve mods.
    std::string code;    // While the browser is waited for: the code to compare, or "".
};

// Reads TrickyHub's answer about the player (JSON). Nobody if it has no name.
HubPlayer playerFromAnswer(const std::string& json);

// Whether it is a code such as "K7RM-4XPD". It becomes part of a web address.
bool isSignInCode(const std::string& code);

class HubAccount {
  public:
    // folder: where the token and the player's picture are kept.
    // openAddress: opens a page in the browser. It is called from another thread.
    HubAccount(std::filesystem::path folder, std::function<void(const std::string&)> openAddress);
    // Stops waiting for the browser.
    ~HubAccount();

    HubAccount(const HubAccount&) = delete;
    HubAccount& operator=(const HubAccount&) = delete;

    // The Community screen is open. The first time, this looks who is signed in.
    void open();

    // Opens the browser to sign in. While that is waited for already, opens it again.
    void signIn();
    void signOut();

    // Who is signed in, each time that has changed since the last call.
    std::optional<HubPlayer> takePlayer();

  private:
    void start(void (HubAccount::*work)());
    void lookWhoIsSignedIn();
    void waitForBrowser();
    void tellSignedOut();

    void show(HubPlayer player);
    // Shows the player of the kept answer, and fetches their picture.
    void showKept();
    void forget();
    // Asks TrickyHub, and gives its answer, or "" if there was none.
    std::string ask(const std::string& method, const std::string& path, const std::string& json,
                    bool withToken);

    std::filesystem::path folder_;
    std::function<void(const std::string&)> openAddress_;
    std::thread worker_;
    std::atomic<bool> stopping_ = false;
    std::atomic<bool> working_ = false;
    bool opened_ = false;

    std::mutex lock_; // For what follows.
    std::optional<HubPlayer> changed_;
    std::string page_; // The page that is open in the browser, or "".
};

} // namespace retricky::launcher

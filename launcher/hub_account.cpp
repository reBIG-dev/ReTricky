#include "hub_account.h"

#include "community_content.h"
#include "jpeg_picture.h"
#include "json_value.h"
#include "system_programs.h"

#include <algorithm>
#include <chrono>
#include <fstream>
#include <sstream>
#include <system_error>
#include <utility>

namespace retricky::launcher {

namespace {

constexpr std::chrono::seconds kAskAgain{3};
// TrickyHub forgets a code after ten minutes.
constexpr int kMostTries = 200;

constexpr const char* kPlayerFile = "player.json";
constexpr const char* kTokenFile = "token.txt"; // A whole line for curl: Authorization: ...
constexpr const char* kPictureFile = "avatar.jpg";

std::string readFile(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    std::ostringstream text;
    text << file.rdbuf();
    return text.str();
}

std::string valueOf(const std::string& json, const std::string& key) {
    std::size_t start = 0;
    return nextValue(json, key, start).value_or("");
}

// Whether the launcher can show the picture. Of the kinds that TrickyHub takes, it cannot
// read WebP. Then the player's first letter stays.
bool canBeShown(const std::filesystem::path& path) {
    const std::string file = readFile(path);
    return file.starts_with("\x89PNG") || readJpeg({file.begin(), file.end()}).has_value();
}

// What the screens call the player's picture. Each picture has its own name, as the screens
// keep what they have loaded.
std::string pictureName(const HubPlayer& player) {
    return "avatar:" + std::to_string(std::hash<std::string>{}(player.pictureAddress));
}

// Secrets and tokens have only these. Nothing else may get into a file that curl reads.
bool isPlainSecret(const std::string& text) {
    return text.size() >= 20 && text.size() <= 100 && std::ranges::all_of(text, [](char letter) {
               return (letter >= 'a' && letter <= 'z') || (letter >= 'A' && letter <= 'Z') ||
                      (letter >= '0' && letter <= '9') || letter == '-' || letter == '_';
           });
}

} // namespace

HubPlayer playerFromAnswer(const std::string& json) {
    HubPlayer player;
    player.name = valueOf(json, "username");
    const std::string picture = valueOf(json, "avatarUrl");
    if (picture.starts_with(kTrickyHub)) {
        player.pictureAddress = picture;
    }
    player.admin = json.find("\"isAdmin\":true") != std::string::npos;
    return player;
}

bool isSignInCode(const std::string& code) {
    if (code.size() != 9 || code[4] != '-') {
        return false;
    }
    return std::ranges::count_if(code, [](char letter) {
               return (letter >= 'A' && letter <= 'Z') || (letter >= '2' && letter <= '9');
           }) == 8;
}

HubAccount::HubAccount(std::filesystem::path folder,
                       std::function<void(const std::string&)> openAddress)
    : folder_(std::move(folder)), openAddress_(std::move(openAddress)) {}

HubAccount::~HubAccount() {
    stopping_ = true;
    if (worker_.joinable()) {
        worker_.join();
    }
}

void HubAccount::start(void (HubAccount::*work)()) {
    if (working_.exchange(true)) {
        return;
    }
    if (worker_.joinable()) {
        worker_.join(); // It has nothing left to do.
    }
    worker_ = std::thread([this, work] {
        std::error_code problem;
        std::filesystem::create_directories(folder_, problem);
        (this->*work)();
        working_ = false;
    });
}

void HubAccount::open() {
    if (!std::exchange(opened_, true) && std::filesystem::exists(folder_ / kTokenFile)) {
        start(&HubAccount::lookWhoIsSignedIn);
    }
}

void HubAccount::signIn() {
    std::string page;
    {
        const std::lock_guard<std::mutex> guard(lock_);
        page = page_;
    }
    if (page.empty()) {
        start(&HubAccount::waitForBrowser);
    } else {
        openAddress_(page);
    }
}

void HubAccount::signOut() {
    // Whatever else is being asked is of no more use.
    stopping_ = true;
    if (worker_.joinable()) {
        worker_.join();
    }
    stopping_ = false;
    working_ = false;

    show({});
    start(&HubAccount::tellSignedOut);
}

std::optional<HubPlayer> HubAccount::takePlayer() {
    const std::lock_guard<std::mutex> guard(lock_);
    return std::exchange(changed_, std::nullopt);
}

void HubAccount::show(HubPlayer player) {
    const std::lock_guard<std::mutex> guard(lock_);
    changed_ = std::move(player);
}

void HubAccount::forget() {
    std::error_code problem;
    for (const char* file : {kTokenFile, kPlayerFile, kPictureFile}) {
        std::filesystem::remove(folder_ / file, problem);
    }
    show({});
}

std::string HubAccount::ask(const std::string& method, const std::string& path,
                            const std::string& json, bool withToken) {
    const std::filesystem::path answer = folder_ / "answer.tmp";
    const std::filesystem::path question = folder_ / "question.tmp";
    std::error_code problem;
    std::filesystem::remove(answer, problem);

    std::vector<std::string> arguments = {systemProgram("curl"),
                                          "--silent",
                                          "--proto",
                                          "=https",
                                          "--connect-timeout",
                                          "10",
                                          "--max-time",
                                          "20",
                                          "--user-agent",
                                          "ReTricky-launcher",
                                          "--request",
                                          method,
                                          "--output",
                                          answer.string()};
    // From files, as other programs can see what is on a command line.
    if (withToken) {
        arguments.insert(arguments.end(), {"--header", "@" + (folder_ / kTokenFile).string()});
    }
    if (!json.empty()) {
        std::ofstream(question, std::ios::binary) << json;
        arguments.insert(arguments.end(), {"--header", "Content-Type: application/json", "--data",
                                           "@" + question.string()});
    }
    arguments.push_back(std::string(kTrickyHub) + "api/launcher/" + path);

    const bool answered = runToEnd(arguments, stopping_);
    std::string text = answered ? readFile(answer) : "";
    std::filesystem::remove(question, problem);
    std::filesystem::remove(answer, problem);
    return text;
}

void HubAccount::showKept() {
    HubPlayer player = playerFromAnswer(readFile(folder_ / kPlayerFile));
    const std::filesystem::path picture = folder_ / kPictureFile;
    std::error_code problem;
    if (!player.pictureAddress.empty() && !std::filesystem::exists(picture, problem)) {
        show(player); // Without their picture for now.
        const std::filesystem::path unfinished = folder_ / "avatar.tmp";
        if (runToEnd({systemProgram("curl"), "--silent", "--fail", "--proto", "=https",
                      "--max-time", "30", "--max-filesize", "10000000", "--user-agent",
                      "ReTricky-launcher", "--output", unfinished.string(), player.pictureAddress},
                     stopping_)) {
            std::filesystem::rename(unfinished, picture, problem);
        }
    }
    if (canBeShown(picture)) {
        player.picture = pictureName(player);
    }
    show(player);
}

void HubAccount::lookWhoIsSignedIn() {
    showKept(); // At once, and also without a network.

    const std::string answer = ask("GET", "me", "", true);
    const HubPlayer now = playerFromAnswer(answer);
    if (!now.name.empty()) {
        if (now.pictureAddress !=
            playerFromAnswer(readFile(folder_ / kPlayerFile)).pictureAddress) {
            std::error_code problem;
            std::filesystem::remove(folder_ / kPictureFile, problem);
        }
        std::ofstream(folder_ / kPlayerFile, std::ios::binary) << answer;
        showKept();
    } else if (valueOf(answer, "error") == "Not signed in.") {
        forget(); // Such as after the player changed their password.
    }
}

void HubAccount::waitForBrowser() {
    const std::string started = ask("POST", "start", "{}", false);
    const std::string code = valueOf(started, "code");
    const std::string secret = valueOf(started, "secret");
    if (!isSignInCode(code) || !isPlainSecret(secret)) {
        openAddress_(std::string(kTrickyHub) + "signin"); // The next best thing.
        return;
    }

    const std::string page = std::string(kTrickyHub) + "launcher?code=" + code;
    {
        const std::lock_guard<std::mutex> guard(lock_);
        page_ = page;
    }
    HubPlayer waiting;
    waiting.code = code;
    show(waiting);
    openAddress_(page);

    std::string answer;
    std::string state = "waiting";
    for (int tries = 0; tries < kMostTries && state != "done" && state != "gone"; ++tries) {
        const auto next = std::chrono::steady_clock::now() + kAskAgain;
        while (std::chrono::steady_clock::now() < next && !stopping_) {
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
        if (stopping_) {
            return;
        }
        answer = ask("POST", "finish", R"({"secret":")" + secret + "\"}", false);
        state = valueOf(answer, "state");
    }

    {
        const std::lock_guard<std::mutex> guard(lock_);
        page_.clear();
    }
    const std::string token = valueOf(answer, "token");
    if (state != "done" || !isPlainSecret(token)) {
        show({}); // The code has run out.
        return;
    }

    forget(); // What was kept of somebody else.
    const std::filesystem::path tokenFile = folder_ / kTokenFile;
    std::ofstream(tokenFile, std::ios::binary) << "Authorization: Bearer " << token << "\n";
    std::error_code problem;
    std::filesystem::permissions(
        tokenFile, std::filesystem::perms::owner_read | std::filesystem::perms::owner_write,
        problem);

    // The answer has the token too, which belongs in one place only.
    const std::size_t user = answer.find("\"user\"");
    std::ofstream(folder_ / kPlayerFile, std::ios::binary)
        << (user == std::string::npos ? "" : answer.substr(user));
    showKept();
}

void HubAccount::tellSignedOut() {
    ask("DELETE", "me", "", true);
    forget();
}

} // namespace retricky::launcher

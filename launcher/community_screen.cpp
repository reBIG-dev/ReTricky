#include "community_screen.h"

#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementDocument.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <iterator>
#include <string_view>
#include <utility>

namespace retricky::launcher {

namespace {

// The kinds of mods, left to right. Each is named after its folder.
constexpr std::array<std::string_view, 6> kTabs = {"all", "maps", "skins", "boards", "music", "ui"};
constexpr std::array<std::string_view, 3> kFeedTabs = {"all", "shorts", "gallery"};

struct Order {
    std::string_view name;
    const char* text; // The same as in the menu in ui/launcher.rml.
    ModOrder order;
};

constexpr std::array kOrders = {Order{"newest", "Newest", ModOrder::kNewest},
                                Order{"updated", "Updated", ModOrder::kUpdated},
                                Order{"downloads", "Downloads", ModOrder::kDownloads},
                                Order{"likes", "Likes", ModOrder::kLikes}};

// The width of a mod's card and of the space beside it, as in ui/launcher.rcss, in dp.
constexpr float kCardWidth = 307;
constexpr float kListMargin = 19;
constexpr std::size_t kDescriptionLetters = 80; // Two lines on a card.
constexpr std::size_t kVideosPerPicture = 2;    // In the feed, a picture follows this many.

constexpr const char* kDot = " \xE2\x80\xA2 "; // " • "

bool has(const std::vector<std::string>& texts, const char* text) {
    return std::ranges::find(texts, text) != texts.end();
}

std::string initialOf(const std::string& name) {
    return name.empty()
               ? ""
               : std::string(1,
                             static_cast<char>(std::toupper(static_cast<unsigned char>(name[0]))));
}

// All videos in the feed are about SSX, not always about Tricky.
const char* tagOf(const CommunityVideo& video) {
    const bool tricky = video.title.find("ricky") != std::string::npos ||
                        video.title.find("RICKY") != std::string::npos;
    return tricky ? "#SSXTricky" : "#SSX";
}

// The number at the end of a button's name, such as 3 in "download3", or -1 if the name does
// not start with `start`.
int numberAfter(const std::string& name, std::string_view start) {
    const bool numbered = name.size() > start.size() && name.starts_with(start) &&
                          std::isdigit(static_cast<unsigned char>(name[start.size()])) != 0;
    return numbered ? std::stoi(name.substr(start.size())) : -1;
}

} // namespace

CommunityScreen::CommunityScreen(Actions actions)
    : actions_(std::move(actions)), orderName_(kOrders[0].text) {}

void CommunityScreen::bind(Rml::DataModelConstructor& constructor) {
    if (auto card = constructor.RegisterStruct<ModCard>()) {
        card.RegisterMember("title", &ModCard::title);
        card.RegisterMember("author", &ModCard::author);
        card.RegisterMember("version", &ModCard::version);
        card.RegisterMember("kind", &ModCard::kind);
        card.RegisterMember("open_tricky", &ModCard::openTricky);
        card.RegisterMember("re_tricky", &ModCard::reTricky);
        card.RegisterMember("likes", &ModCard::likes);
        card.RegisterMember("favourites", &ModCard::favourites);
        card.RegisterMember("description", &ModCard::description);
        card.RegisterMember("size", &ModCard::size);
        card.RegisterMember("downloads", &ModCard::downloads);
        card.RegisterMember("date", &ModCard::date);
        card.RegisterMember("picture", &ModCard::picture);
        card.RegisterMember("button", &ModCard::button);
        card.RegisterMember("ready", &ModCard::ready);
        card.RegisterMember("tags", &ModCard::tags);
    }
    constructor.RegisterArray<std::vector<ModCard>>();

    if (auto card = constructor.RegisterStruct<FeedCard>()) {
        card.RegisterMember("title", &FeedCard::title);
        card.RegisterMember("maker", &FeedCard::maker);
        card.RegisterMember("initial", &FeedCard::initial);
        card.RegisterMember("tag", &FeedCard::tag);
        card.RegisterMember("picture", &FeedCard::picture);
        card.RegisterMember("video", &FeedCard::video);
    }
    constructor.RegisterArray<std::vector<FeedCard>>();

    constructor.Bind("hub_tab", &tab_);
    constructor.Bind("hub_search", &search_);
    constructor.Bind("hub_order", &order_);
    constructor.Bind("hub_order_name", &orderName_);
    constructor.Bind("hub_order_menu", &orderMenu_);
    constructor.Bind("hub_mods", &cards_);
    constructor.Bind("hub_complete", &news_.complete);
    constructor.Bind("hub_details_open", &detailsOpen_);
    constructor.Bind("hub_details", &details_);
    constructor.Bind("player_name", &player_.name);
    constructor.Bind("player_picture", &player_.picture);
    constructor.Bind("player_admin", &player_.admin);
    constructor.Bind("player_initial", &playerInitial_);
    constructor.Bind("sign_in_code", &player_.code);
    constructor.Bind("account_menu", &accountMenu_);
    constructor.Bind("feed_tab", &feedTab_);
    constructor.Bind("feed", &feed_);

    // The names are those of the buttons in focusLines, such as "download2".
    constructor.BindEventCallback("press_community", [this](Rml::DataModelHandle, Rml::Event& event,
                                                            const Rml::VariantList& values) {
        event.StopPropagation(); // Only the button counts, not the card it is on.
        if (!values.empty()) {
            press(values[0].Get<std::string>());
        }
    });
    constructor.BindEventCallback(
        "search_mods", [this](Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList&) {
            search_ = event.GetParameter<Rml::String>("value", "");
            fillMods();
            toTop_ = true;
        });

    model_ = constructor.GetModelHandle();
}

void CommunityScreen::changed(const char* variable) {
    if (model_) {
        model_.DirtyVariable(variable);
    }
}

void CommunityScreen::setNews(CommunityNews news) {
    news_ = std::move(news);
    fillMods();
    fillFeed();
    changed("hub_complete");
}

void CommunityScreen::setPlayer(HubPlayer player) {
    player_ = std::move(player);
    playerInitial_ = initialOf(player_.name);
    accountMenu_ = false;
    for (const char* variable : {"player_name", "player_picture", "player_admin", "player_initial",
                                 "sign_in_code", "account_menu"}) {
        changed(variable);
    }
}

std::vector<std::string> CommunityScreen::accountButtons() const {
    std::vector<std::string> buttons = {"account-upload", "account-profile", "account-settings"};
    if (player_.admin) {
        buttons.emplace_back("account-review");
    }
    buttons.emplace_back("account-sign-out");
    return buttons;
}

bool CommunityScreen::pressAccount(const std::string& name) {
    const std::string hub = kTrickyHub;
    if (name == "account-upload") {
        actions_.openAddress(hub + "upload");
    } else if (name == "account-profile") {
        actions_.openAddress(hub + "profile?u=" + player_.name); // Names have plain letters only.
    } else if (name == "account-settings") {
        actions_.openAddress(hub + "account");
    } else if (name == "account-review") {
        actions_.openAddress(hub + "admin");
    } else if (name == "account-sign-out") {
        actions_.signOut();
    } else {
        return false;
    }
    return true;
}

void CommunityScreen::showProgress() {
    fillMods();
}

CommunityScreen::ModCard CommunityScreen::cardOf(const CommunityMod& mod) const {
    using State = ModInstaller::Progress::State;

    ModCard card;
    card.title = mod.title;
    card.author = mod.author;
    card.version = mod.version;
    card.kind = mod.category + (mod.types.empty() ? "" : kDot + mod.types);
    card.openTricky = has(mod.ports, "OpenTricky");
    card.reTricky = has(mod.ports, "ReTricky");
    card.likes = std::to_string(mod.likes);
    card.favourites = std::to_string(mod.favourites);
    card.description = shortened(mod.description, kDescriptionLetters);
    card.size = sizeText(mod.size);
    card.downloads = std::to_string(mod.downloads);
    card.date = shortDate(mod.created);
    card.picture = mod.pictures.empty() ? "" : mod.pictures.front().picture;
    for (const std::string& tag : mod.tags) {
        card.tags += (card.tags.empty() ? "#" : "  #") + tag;
    }

    const ModInstaller::Progress progress = actions_.progressOf(mod);
    if (mod.folder().empty()) {
        card.button = "Open Page"; // Such as a tool, which is not for the mods folder.
    } else if (progress.state == State::kInstalled) {
        card.button = "Open Folder";
    } else if (progress.state == State::kWaiting) {
        card.button = "Waiting...";
    } else if (progress.state == State::kDownloading) {
        card.button = std::to_string(progress.percent) + "%";
    } else if (progress.state == State::kUnpacking) {
        card.button = "Unpacking...";
    } else {
        card.button = progress.state == State::kFailed ? "Try Again" : "Download";
        card.ready = true;
    }
    return card;
}

void CommunityScreen::fillMods() {
    const auto order = std::ranges::find(kOrders, order_, &Order::name);
    mods_ = chooseMods(news_.mods, tab_ == "all" ? "" : tab_, search_, order->order);
    cards_.clear();
    for (const CommunityMod& mod : mods_) {
        cards_.push_back(cardOf(mod));
    }
    changed("hub_mods");

    if (detailsOpen_) {
        // It may have a picture by now that it had not before.
        const auto newer = std::ranges::find(news_.mods, detailsOf_.id, &CommunityMod::id);
        if (newer != news_.mods.end()) {
            detailsOf_ = *newer;
        }
        details_ = cardOf(detailsOf_);
        details_.description = detailsOf_.longDescription.empty() ? detailsOf_.description
                                                                  : detailsOf_.longDescription;
        std::erase(details_.description, '\r');
        changed("hub_details");
    }
}

// What the gallery shows until members have shared pictures: those of the mods. The further
// pictures of a mod come first, as the main one is in the wide panel too.
std::vector<CommunityScreen::FeedCard> CommunityScreen::modPictures() const {
    std::vector<FeedCard> pictures;
    for (const bool main : {false, true}) {
        for (const CommunityMod& mod : news_.mods) {
            for (const ModPicture& picture : mod.pictures) {
                if (main == (&picture == &mod.pictures.front()) && !picture.picture.empty()) {
                    pictures.push_back({mod.title, "by TrickyHub User " + mod.author,
                                        initialOf(mod.author), "", picture.picture, false,
                                        mod.address()});
                }
            }
        }
    }
    return pictures;
}

void CommunityScreen::fillFeed() {
    std::vector<FeedCard> pictures;
    for (const GalleryPicture& picture : news_.gallery) {
        if (!picture.picture.empty()) {
            pictures.push_back({picture.title, "by TrickyHub User " + picture.author,
                                initialOf(picture.author), "", picture.picture, false,
                                picture.address()});
        }
    }
    if (pictures.empty()) {
        pictures = modPictures();
    }

    std::vector<FeedCard> videos;
    for (const CommunityVideo& video : news_.videos) {
        if (feedTab_ == "shorts" && !video.isShort) {
            continue;
        }
        videos.push_back({video.title, video.creator + kDot + (video.isShort ? "Shorts" : "Video"),
                          initialOf(video.creator), tagOf(video), video.picture, true,
                          video.address()});
    }

    feed_.clear();
    if (feedTab_ == "gallery") {
        feed_ = std::move(pictures);
    } else if (feedTab_ == "shorts") {
        feed_ = std::move(videos);
    } else {
        auto picture = pictures.begin();
        for (std::size_t i = 0; i < videos.size(); ++i) {
            feed_.push_back(std::move(videos[i]));
            if ((i + 1) % kVideosPerPicture == 0 && picture != pictures.end()) {
                feed_.push_back(std::move(*picture++));
            }
        }
        std::move(picture, pictures.end(), std::back_inserter(feed_));
    }
    changed("feed");
}

void CommunityScreen::update(Rml::Context& context) {
    Rml::ElementDocument* document = context.GetDocument(0);
    if (document == nullptr) {
        return;
    }

    const auto scrollUp = [document](bool& wanted, const char* name) {
        if (Rml::Element* list = wanted ? document->GetElementById(name) : nullptr) {
            list->SetScrollTop(0);
        }
        wanted = false;
    };
    scrollUp(toTop_, "hub-list");
    scrollUp(feedToTop_, "feed-list");

    // A wider window has more cards beside each other.
    if (Rml::Element* list = document->GetElementById("hub-list")) {
        const float width = list->GetClientWidth() / context.GetDensityIndependentPixelRatio();
        cardsInRow_ = static_cast<std::size_t>(std::max(1.0f, (width - kListMargin) / kCardWidth));
    }

    if (Rml::Element* search = toSearch_ ? document->GetElementById("hub-search") : nullptr) {
        search->Focus();
    }
    toSearch_ = false;
}

std::vector<std::vector<std::string>> CommunityScreen::focusLines() const {
    // Both panels at once, so that right and left go from one to the other.
    std::vector<std::vector<std::string>> lines;
    if (detailsOpen_) {
        lines = {{"back"}, {"get", "page"}};
    } else {
        lines.push_back({"sign-in"});
        if (accountMenu_) {
            for (const std::string& button : accountButtons()) {
                lines.push_back({button});
            }
            return lines;
        }
        lines.emplace_back();
        for (const std::string_view tab : kTabs) {
            lines.back().push_back("hub-" + std::string(tab));
        }
        lines.back().insert(lines.back().end(), {"search", "order"});
        if (orderMenu_) {
            for (const Order& order : kOrders) {
                lines.push_back({"order-" + std::string(order.name)});
            }
            return lines;
        }

        for (std::size_t i = 0; i < cards_.size(); ++i) {
            if (i % cardsInRow_ == 0) {
                lines.emplace_back();
            }
            lines.back().push_back("details" + std::to_string(i));
            lines.back().push_back("download" + std::to_string(i));
        }
    }

    for (const std::string_view tab : kFeedTabs) {
        lines[1].push_back("feed-" + std::string(tab));
    }
    for (std::size_t i = 0; i < feed_.size(); ++i) {
        if (i + 2 >= lines.size()) {
            lines.emplace_back();
        }
        lines[i + 2].push_back("feed" + std::to_string(i));
    }
    return lines;
}

std::string CommunityScreen::firstFocus() const {
    if (accountMenu_) {
        return accountButtons().front();
    }
    if (orderMenu_) {
        return "order";
    }
    return detailsOpen_ ? "get" : "hub-" + tab_;
}

void CommunityScreen::pressDownload(const CommunityMod& mod) {
    if (mod.folder().empty()) {
        actions_.openAddress(mod.address());
    } else if (actions_.progressOf(mod).state == ModInstaller::Progress::State::kInstalled) {
        actions_.openFolder(mod);
    } else {
        actions_.install(mod);
    }
}

bool CommunityScreen::goBack() {
    if (accountMenu_) {
        accountMenu_ = false;
        changed("account_menu");
        return true;
    }
    if (orderMenu_) {
        orderMenu_ = false;
        changed("hub_order_menu");
        return true;
    }
    if (detailsOpen_) {
        detailsOpen_ = false;
        changed("hub_details_open");
        return true;
    }
    return false;
}

void CommunityScreen::nextTab(int step) {
    const auto count = static_cast<int>(kTabs.size());
    const auto place = static_cast<int>(std::ranges::find(kTabs, tab_) - kTabs.begin());
    press("hub-" + std::string(kTabs[static_cast<std::size_t>((place + step + count) % count)]));
}

bool CommunityScreen::press(const std::string& name) {
    if (name == "order") {
        if (accountMenu_) {
            goBack(); // One menu at a time.
        }
        orderMenu_ = !orderMenu_;
        changed("hub_order_menu");
        return true;
    }
    if (name == "sign-in" && !player_.name.empty()) {
        accountMenu_ = !accountMenu_;
        changed("account_menu");
        return true;
    }
    if (orderMenu_ || accountMenu_) {
        goBack(); // Whatever is pressed, the menu closes.
    }
    if (pressAccount(name)) {
        return true;
    }
    for (const Order& order : kOrders) {
        if (name == "order-" + std::string(order.name)) {
            order_ = order.name;
            orderName_ = order.text;
            toTop_ = true;
            changed("hub_order");
            changed("hub_order_name");
            fillMods();
            return true;
        }
    }

    for (const std::string_view tab : kTabs) {
        if (name == "hub-" + std::string(tab)) {
            tab_ = tab;
            toTop_ = true;
            changed("hub_tab");
            fillMods();
            return true;
        }
    }
    for (const std::string_view tab : kFeedTabs) {
        if (name == "feed-" + std::string(tab)) {
            feedTab_ = tab;
            feedToTop_ = true;
            changed("feed_tab");
            fillFeed();
            return true;
        }
    }

    if (name == "hub") {
        actions_.openAddress(kTrickyHub);
    } else if (name == "sign-in") {
        actions_.signIn();
    } else if (name == "search") {
        toSearch_ = true;
    } else if (name == "back") {
        goBack();
    } else if (name == "get") {
        pressDownload(detailsOf_);
    } else if (name == "page") {
        actions_.openAddress(detailsOf_.address());
    } else if (const int feed = numberAfter(name, "feed");
               feed >= 0 && feed < static_cast<int>(feed_.size())) {
        actions_.openAddress(feed_[static_cast<std::size_t>(feed)].address);
    } else if (const int mod =
                   std::max(numberAfter(name, "details"), numberAfter(name, "download"));
               mod >= 0 && mod < static_cast<int>(mods_.size())) {
        const CommunityMod& chosen = mods_[static_cast<std::size_t>(mod)];
        if (name.starts_with("download")) {
            pressDownload(chosen);
        } else {
            detailsOf_ = chosen;
            detailsOpen_ = true;
            changed("hub_details_open");
            fillMods();
        }
    } else {
        return false;
    }
    return true;
}

} // namespace retricky::launcher

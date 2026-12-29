// The Community screen's part of LauncherScreens: TrickyHub with its newest mods in the
// wide panel, and the creators with their videos in the narrow one. What is in them comes
// from CommunityFeed (community_feed.h); a click opens the page in the player's browser.

#include "launcher_screens.h"

#include <RmlUi/Core/DataModelHandle.h>

#include <string>
#include <utility>

namespace retricky::launcher {

void LauncherScreens::bindCommunity(Rml::DataModelConstructor& constructor) {
    if (auto video = constructor.RegisterStruct<CommunityVideo>()) {
        video.RegisterMember("title", &CommunityVideo::title);
        video.RegisterMember("date", &CommunityVideo::date);
        video.RegisterMember("picture", &CommunityVideo::picture);
    }
    constructor.RegisterArray<std::vector<CommunityVideo>>();

    if (auto creator = constructor.RegisterStruct<CommunityCreator>()) {
        creator.RegisterMember("name", &CommunityCreator::name);
        creator.RegisterMember("videos", &CommunityCreator::videos);
    }
    constructor.RegisterArray<std::vector<CommunityCreator>>();

    if (auto mod = constructor.RegisterStruct<CommunityMod>()) {
        mod.RegisterMember("title", &CommunityMod::title);
        mod.RegisterMember("author", &CommunityMod::author);
        mod.RegisterMember("picture", &CommunityMod::picture);
    }
    constructor.RegisterArray<std::vector<CommunityMod>>();

    constructor.Bind("creators", &community_.creators);
    constructor.Bind("hub_mods", &community_.mods);
    constructor.Bind("hub_complete", &community_.complete);

    // The names are those of the buttons in focusLines, such as "video0-2".
    constructor.BindEventCallback("open_community", [this](Rml::DataModelHandle, Rml::Event&,
                                                           const Rml::VariantList& values) {
        if (!values.empty()) {
            openCommunity(values[0].Get<std::string>());
        }
    });
}

void LauncherScreens::setCommunity(CommunityNews news) {
    community_ = std::move(news);
    if (model_) {
        model_.DirtyVariable("creators");
        model_.DirtyVariable("hub_mods");
        model_.DirtyVariable("hub_complete");
    }
}

std::vector<std::vector<std::string>> LauncherScreens::communityLines() const {
    std::vector<std::vector<std::string>> lines = {{"hub"}};

    std::vector<std::string> mods;
    for (std::size_t i = 0; i < community_.mods.size(); ++i) {
        mods.push_back("hubmod" + std::to_string(i));
    }
    if (!mods.empty()) {
        lines.push_back(mods);
    }

    for (std::size_t i = 0; i < community_.creators.size(); ++i) {
        lines.push_back({"creator" + std::to_string(i)});
        for (std::size_t v = 0; v < community_.creators[i].videos.size(); ++v) {
            lines.push_back({"video" + std::to_string(i) + "-" + std::to_string(v)});
        }
    }
    return lines;
}

bool LauncherScreens::openCommunity(const std::string& name) {
    if (name == "hub") {
        actions_.openAddress(kTrickyHub);
        return true;
    }

    for (std::size_t i = 0; i < community_.mods.size(); ++i) {
        if (name == "hubmod" + std::to_string(i)) {
            actions_.openAddress(community_.mods[i].address());
            return true;
        }
    }

    for (std::size_t i = 0; i < community_.creators.size(); ++i) {
        const CommunityCreator& creator = community_.creators[i];
        if (name == "creator" + std::to_string(i)) {
            actions_.openAddress(creator.address());
            return true;
        }
        for (std::size_t v = 0; v < creator.videos.size(); ++v) {
            if (name == "video" + std::to_string(i) + "-" + std::to_string(v)) {
                actions_.openAddress(creator.videos[v].address());
                return true;
            }
        }
    }
    return false;
}

} // namespace retricky::launcher

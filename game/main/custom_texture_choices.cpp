// See custom_texture_choices.h.
//
// The file, custom_texture_choices.json:
//   { "skins": { "brodi 1": "folder" }, "boards": { "brodi 12": "folder" } }

#include "custom_texture_choices.h"

#include "retricky/core/log.h"
#include "retricky/modding/json.h"

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <fstream>
#include <iterator>
#include <string_view>
#include <system_error>
#include <utility>

namespace custom_texture_choices {
namespace {

using custom_texture_packages::Kind;
using custom_texture_packages::Place;

// Such as "brodi 1".
std::optional<Place> readPlace(Kind kind, std::string_view text) {
    const std::size_t space = text.find(' ');
    if (space == std::string_view::npos) {
        return std::nullopt;
    }

    const std::optional<int> rider = custom_texture_packages::riderNumber(text.substr(0, space));
    int number = 0;
    std::from_chars(text.data() + space + 1, text.data() + text.size(), number);
    const int most = kind == Kind::kOutfit ? custom_texture_packages::kOutfits
                                           : custom_texture_packages::kBoards;
    if (!rider || number < 1 || number > most) {
        return std::nullopt;
    }
    return Place{kind, *rider, number};
}

} // namespace

Choices::Choices(std::filesystem::path file) : file_(std::move(file)) {
    read();
}

void Choices::read() {
    std::ifstream file(file_, std::ios::binary);
    const std::string text{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
    const std::optional<json::Value> written = json::parse(text);
    if (!written) {
        if (!text.empty()) {
            retricky::core::logWarning(
                "custom-textures",
                "custom_texture_choices.json is damaged, so no outfits or boards are chosen");
        }
        return;
    }

    for (const auto& [name, kind] : {std::pair("skins", Kind::kOutfit), {"boards", Kind::kBoard}}) {
        const json::Value* chosen = written->find(name);
        const std::size_t count = chosen != nullptr ? chosen->names.size() : 0;
        for (std::size_t i = 0; i < count; ++i) {
            const std::optional<Place> place = readPlace(kind, chosen->names[i]);
            if (place && !chosen->items[i].text.empty()) {
                folders_[*place] = chosen->items[i].text;
            }
        }
    }
}

bool Choices::choose(const Place& place, const std::optional<std::string>& folder) {
    if (folder) {
        folders_[place] = *folder;
    } else {
        folders_.erase(place);
    }
    return write();
}

bool Choices::choose(const std::map<Place, std::string>& folders) {
    for (const auto& [place, folder] : folders) {
        folders_[place] = folder;
    }
    return write();
}

bool Choices::write() const {
    const auto listOf = [this](Kind kind) {
        std::string list;
        for (const auto& [place, folder] : folders_) {
            if (place.kind == kind) {
                const std::string name =
                    std::string(custom_texture_packages::riderName(place.rider)) + " " +
                    std::to_string(place.number);
                list += list.empty() ? "\n" : ",\n";
                list += "    " + json::inQuotes(name) + ": " + json::inQuotes(folder);
            }
        }
        return list.empty() ? "{}" : "{" + list + "\n  }";
    };
    const std::string text = "{\n  \"skins\": " + listOf(Kind::kOutfit) +
                             ",\n  \"boards\": " + listOf(Kind::kBoard) + "\n}\n";

    // Written beside it first, so that the choices are never half saved.
    std::error_code error;
    std::filesystem::create_directories(file_.parent_path(), error);
    std::filesystem::path unfinished = file_;
    unfinished += ".new";
    std::ofstream file(unfinished, std::ios::binary);
    file << text;
    file.close();
    if (file) {
        std::filesystem::rename(unfinished, file_, error);
    }
    if (!file || error) {
        retricky::core::logWarning("custom-textures",
                                   "custom_texture_choices.json could not be written");
        return false;
    }
    return true;
}

} // namespace custom_texture_choices

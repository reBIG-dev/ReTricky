// See mod_choices.h.
//
// The file, mods.json, has for each category what differs from every mod being on:
//   {
//     "maps": { "off": ["folder"] },
//     "ui": { "on": "folder", "rotation": ["folder", "folder"], "order": "random",
//             "last": "folder" }
//   }

#include "retricky/modding/mod_choices.h"

#include "retricky/core/log.h"
#include "retricky/modding/json.h"

#include <algorithm>
#include <cstddef>
#include <fstream>
#include <iterator>
#include <random>
#include <string_view>
#include <system_error>
#include <utility>

namespace mod_choices {
namespace {

constexpr std::string_view kRandom = "random";
constexpr std::string_view kNumbered = "numbered";

bool contains(const Folders& folders, const std::string& folder) {
    return std::ranges::find(folders, folder) != folders.end();
}

Folders textsIn(const json::Value& category, std::string_view name) {
    Folders texts;
    for (const json::Value& value : category.listOf(name)) {
        if (!value.text.empty() && !contains(texts, value.text)) {
            texts.push_back(value.text);
        }
    }
    return texts;
}

template <typename Texts> std::string listOf(const Texts& texts) {
    std::string list;
    for (const std::string& text : texts) {
        list += (list.empty() ? "" : ", ") + json::inQuotes(text);
    }
    return "[" + list + "]";
}

std::size_t randomBelow(std::size_t count) {
    static std::mt19937 generator{std::random_device{}()};
    return std::uniform_int_distribution<std::size_t>(0, count - 1)(generator);
}

} // namespace

std::string nextInRotation(const Rotation& rotation) {
    const std::size_t count = rotation.mods.size();
    if (count == 0) {
        return "";
    }

    const auto last = std::ranges::find(rotation.mods, rotation.last);
    const bool isFirstTime = last == rotation.mods.end();
    std::size_t step = 1;
    if (rotation.isRandom) {
        if (isFirstTime) {
            return rotation.mods[randomBelow(count)];
        }
        step = count > 1 ? 1 + randomBelow(count - 1) : 0;
    }
    if (isFirstTime) {
        return rotation.mods.front();
    }
    return rotation.mods[(static_cast<std::size_t>(last - rotation.mods.begin()) + step) % count];
}

Choices::Choices(std::filesystem::path file) : file_(std::move(file)) {
    read();
}

void Choices::read() {
    choices_.clear();
    std::ifstream file(file_, std::ios::binary);
    const std::string text{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
    const std::optional<json::Value> written = json::parse(text);
    if (!written) {
        if (!text.empty()) {
            retricky::core::logWarning("mods", "mods.json is damaged, so every mod is on");
        }
        return;
    }

    for (const ModCategory category : kModCategories) {
        const json::Value* values = written->find(modFolderName(category));
        if (values == nullptr) {
            continue;
        }

        OfCategory& choices = choices_[category];
        const Folders off = textsIn(*values, "off");
        choices.off = {off.begin(), off.end()};
        if (const json::Value* on = values->find("on")) {
            choices.on = on->text;
        }
        choices.rotation = {textsIn(*values, "rotation"), values->textOf("order") == kRandom,
                            values->textOf("last")};
    }
}

bool Choices::write() const {
    std::string text;
    for (const auto& [category, choices] : choices_) {
        std::string values;
        const auto add = [&values](std::string_view name, const std::string& value) {
            values += values.empty() ? "\n" : ",\n";
            values += "    " + json::inQuotes(name) + ": " + value;
        };

        if (!choices.off.empty()) {
            add("off", listOf(choices.off));
        }
        if (choices.on) {
            add("on", json::inQuotes(*choices.on));
        }
        if (!choices.rotation.mods.empty()) {
            add("rotation", listOf(choices.rotation.mods));
            add("order", json::inQuotes(choices.rotation.isRandom ? kRandom : kNumbered));
            add("last", json::inQuotes(choices.rotation.last));
        }
        if (!values.empty()) {
            text += text.empty() ? "\n" : ",\n";
            text += "  " + json::inQuotes(modFolderName(category)) + ": {" + values + "\n  }";
        }
    }

    // Written beside it first, so that the choices are never half saved.
    std::error_code error;
    std::filesystem::create_directories(file_.parent_path(), error);
    std::filesystem::path unfinished = file_;
    unfinished += ".new";
    std::ofstream file(unfinished, std::ios::binary);
    file << "{" << text << "\n}\n";
    file.close();
    if (file) {
        std::filesystem::rename(unfinished, file_, error);
    }
    if (!file || error) {
        retricky::core::logWarning("mods", "mods.json could not be written");
        return false;
    }
    return true;
}

// Until the player chooses, and when the one chosen is gone, it is the first there is.
std::string Choices::theOneOn(const OfCategory& choices, const Folders& found) const {
    if (choices.on && (choices.on->empty() || contains(found, *choices.on))) {
        return *choices.on;
    }
    return found.empty() ? "" : found.front();
}

bool Choices::isOn(ModCategory category, const std::string& folder, const Folders& found) const {
    const Folders takeTurns = rotation(category, found).mods;
    if (contains(takeTurns, folder)) {
        return true;
    }

    const auto known = choices_.find(category);
    const OfCategory choices = known != choices_.end() ? known->second : OfCategory{};
    if (onlyOneIsOn(category)) {
        return takeTurns.empty() && theOneOn(choices, found) == folder;
    }
    return !choices.off.contains(folder);
}

void Choices::setOn(ModCategory category, const std::string& folder, bool on,
                    const Folders& found) {
    OfCategory& choices = choices_[category];
    Folders takeTurns = rotation(category, found).mods;
    const bool tookTurns = contains(takeTurns, folder);
    if (on) {
        choices.off.erase(folder);
        if (onlyOneIsOn(category)) {
            choices.on = folder;
            choices.rotation = {};
        }
        return;
    }

    if (!onlyOneIsOn(category)) {
        choices.off.insert(folder);
    } else if (!tookTurns) {
        choices.on = "";
    }
    if (tookTurns) {
        std::erase(takeTurns, folder);
        choices.rotation.mods = takeTurns;
        if (takeTurns.size() < 2) {
            endRotation(category); // One mod has nothing to take turns with.
        }
    }
}

Rotation Choices::rotation(ModCategory category, const Folders& found) const {
    const auto known = choices_.find(category);
    if (known == choices_.end()) {
        return {};
    }
    Rotation rotation = known->second.rotation;
    std::erase_if(rotation.mods,
                  [&found](const std::string& folder) { return !contains(found, folder); });
    return rotation;
}

void Choices::setRotation(ModCategory category, Folders mods, bool isRandom) {
    OfCategory& choices = choices_[category];
    for (const std::string& folder : mods) {
        choices.off.erase(folder);
    }
    choices.rotation = {std::move(mods), isRandom, ""};
}

void Choices::endRotation(ModCategory category) {
    OfCategory& choices = choices_[category];
    const Rotation ended = std::exchange(choices.rotation, {});
    if (onlyOneIsOn(category) && !ended.mods.empty()) {
        choices.on = contains(ended.mods, ended.last) ? ended.last : ended.mods.front();
    }
}

std::set<std::string> Choices::startWith(ModCategory category, const Folders& found) {
    std::set<std::string> used;
    for (const std::string& folder : found) {
        if (isOn(category, folder, found)) {
            used.insert(folder);
        }
    }

    const bool isOfTheRiders = category != ModCategory::kMaps && category != ModCategory::kUi;
    const Rotation takeTurns = rotation(category, found);
    if (isOfTheRiders || takeTurns.mods.empty()) {
        return used;
    }

    for (const std::string& folder : takeTurns.mods) {
        used.erase(folder);
    }
    const std::string next = nextInRotation(takeTurns);
    used.insert(next);
    choices_[category].rotation.last = next;
    write();
    retricky::core::logInfo("mods", "Rotation of " + std::string(modFolderName(category)) +
                                        ": this time it is the turn of " + next);
    return used;
}

std::filesystem::path choicesFile(const std::filesystem::path& userData) {
    return userData / "mods.json";
}

} // namespace mod_choices

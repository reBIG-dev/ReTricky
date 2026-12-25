// Opens a folder in the computer's own file manager, such as Explorer.
#pragma once

#include <filesystem>
#include <string>

namespace retricky::input {

// A folder's address as file managers and browsers write it, such as
// "file:///G:/My%20Games/logs".
std::string fileAddress(const std::filesystem::path& folder);

// Opens the folder, and makes it first if it is not there yet. Returns "", or why it could not.
std::string openFolder(const std::filesystem::path& folder);

} // namespace retricky::input

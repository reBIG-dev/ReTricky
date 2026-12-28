// The updater of builds made without RETRICKY_SELF_UPDATE: it never finds an
// update, so the launcher never offers one (see updater.h).
#include "updater.h"

#include <utility>

namespace retricky::launcher {

Updater::Updater(std::filesystem::path folder, std::filesystem::path playerFolder)
    : folder_(std::move(folder)), playerFolder_(std::move(playerFolder)) {}

Updater::~Updater() = default;

void Updater::startChecking() {
    state_ = State::kUnknown;
}

void Updater::startInstalling() {}

void Updater::openLauncherAgain() {}

std::string Updater::newVersion() const {
    return "";
}

std::optional<Release> Updater::latestRelease() const {
    return std::nullopt;
}

std::string Updater::message() const {
    return "";
}

} // namespace retricky::launcher

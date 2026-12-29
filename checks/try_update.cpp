// Runs the launcher's updater without its window. Arguments: the app, the player's folder.
#include "updater.h"
#include <SDL3/SDL.h>
#include <chrono>
#include <cstdio>
#include <thread>
using retricky::launcher::Updater;
int main(int argc, char** argv) {
    Updater updater(argv[1], argv[2]);
    updater.startChecking();
    auto waitWhile = [&](Updater::State state) {
        while (updater.state() == state) {
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
    };
    waitWhile(Updater::State::kChecking);
    std::printf("after checking: %d, just updated: %d\n", int(updater.state()),
                updater.justUpdated());
    if (updater.state() != Updater::State::kAvailable) {
        return 1;
    }
    if (argc > 3) { // Only looking.
        return 0;
    }
    updater.startInstalling();
    waitWhile(Updater::State::kInstalling);
    std::printf("after installing: %d %s\n", int(updater.state()), updater.message().c_str());
    return updater.state() == Updater::State::kInstalled ? 0 : 1;
}

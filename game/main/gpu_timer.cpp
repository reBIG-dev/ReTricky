// See gpu_timer.h.

#include "gpu_timer.h"

#include <SDL3/SDL_timer.h>

#include <algorithm>
#include <utility>

namespace game_window {

namespace {

// How often a fence is looked at. The thread does not wait inside SDL: on
// Direct3D 12, two threads waiting for one fence can miss its signal.
constexpr Uint64 kLookEvery = SDL_US_TO_NS(500);

} // namespace

GpuTimer::GpuTimer(SDL_GPUDevice* device) : device_(device), watcher_([this] { watch(); }) {}

GpuTimer::~GpuTimer() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stopping_ = true;
    }
    wake_.notify_one();
    watcher_.join();
}

void GpuTimer::pictureHandedOver(SharedFence fence, Clock::time_point since) {
    if (!fence) {
        return;
    }
    {
        std::lock_guard<std::mutex> lock(mutex_);
        pictures_.push_back({std::move(fence), since});
    }
    wake_.notify_one();
}

double GpuTimer::takeWorkingTime() {
    std::lock_guard<std::mutex> lock(mutex_);
    return std::exchange(workingMilliseconds_, 0.0);
}

void GpuTimer::watch() {
    Clock::time_point lastFinished{};
    std::unique_lock<std::mutex> lock(mutex_);
    while (true) {
        wake_.wait(lock, [this] { return stopping_ || !pictures_.empty(); });

        if (stopping_) {
            return;
        }

        const Picture picture = std::move(pictures_.front());
        pictures_.pop_front();
        while (!stopping_ && !SDL_QueryGPUFence(device_, picture.fence.get())) {
            lock.unlock();
            SDL_DelayNS(kLookEvery);
            lock.lock();
        }

        const Clock::time_point finished = Clock::now();
        const Clock::time_point started = std::max(picture.handedOver, lastFinished);
        workingMilliseconds_ +=
            std::chrono::duration<double, std::milli>(finished - started).count();
        lastFinished = finished;
    }
}

} // namespace game_window

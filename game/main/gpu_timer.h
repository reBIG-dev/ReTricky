// Measures how long the graphics card works on each picture.
//
// A thread watches the fence of every picture handed to the card. A picture
// starts when it was handed over or when the one before it was finished,
// whichever came later, and ends when its fence is signalled.
#pragma once

#include <SDL3/SDL_gpu.h>

#include <chrono>
#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>
#include <thread>

namespace game_window {

// A fence that is released when nothing uses it any more.
using SharedFence = std::shared_ptr<SDL_GPUFence>;

class GpuTimer {
  public:
    explicit GpuTimer(SDL_GPUDevice* device);
    // Must happen before the device is destroyed.
    ~GpuTimer();

    GpuTimer(const GpuTimer&) = delete;
    GpuTimer& operator=(const GpuTimer&) = delete;

    using Clock = std::chrono::steady_clock;

    // Call when a picture was handed to the graphics card. since: when that
    // began.
    void pictureHandedOver(SharedFence fence, Clock::time_point since);

    // How long the card has worked since the last call, in milliseconds.
    double takeWorkingTime();

  private:
    struct Picture {
        SharedFence fence;
        Clock::time_point handedOver;
    };

    void watch();

    SDL_GPUDevice* device_;
    std::mutex mutex_; // Guards what follows.
    std::condition_variable wake_;
    std::deque<Picture> pictures_;
    double workingMilliseconds_ = 0;
    bool stopping_ = false;
    std::thread watcher_; // Last, so that it starts when the rest is ready.
};

} // namespace game_window

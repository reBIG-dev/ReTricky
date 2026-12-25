// A thread that runs jobs one after another, such as reading picture files.
// The threads of texture_decoder.h are not used for those: the game's own
// textures would have to wait for a large file.
#pragma once

#include <SDL3/SDL.h>

#include <condition_variable>
#include <deque>
#include <functional>
#include <mutex>
#include <thread>
#include <utility>

// Never destroy one: its thread runs until the program ends.
class BackgroundWorker {
  public:
    BackgroundWorker() {
        std::thread([this] { work(); }).detach();
    }

    void add(std::function<void()> job) {
        {
            std::lock_guard lock(mutex_);
            jobs_.push_back(std::move(job));
        }
        jobAdded_.notify_one();
    }

  private:
    void work() {
        SDL_SetCurrentThreadPriority(SDL_THREAD_PRIORITY_LOW); // The game goes first.
        for (;;) {
            std::function<void()> job;
            {
                std::unique_lock lock(mutex_);
                jobAdded_.wait(lock, [this] { return !jobs_.empty(); });
                job = std::move(jobs_.front());
                jobs_.pop_front();
            }
            job();
        }
    }

    std::mutex mutex_;
    std::condition_variable jobAdded_;
    std::deque<std::function<void()>> jobs_;
};

// See texture_decoder.h.

#include "texture_decoder.h"

#include <algorithm>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>

namespace texture_decoder {

namespace {

class Workers {
  public:
    Workers() {
        // Leave a core for the game and one for the window.
        const unsigned cores = std::thread::hardware_concurrency();
        const unsigned count = std::clamp(cores > 2 ? cores - 2 : 1u, 1u, 4u);
        for (unsigned i = 0; i < count; ++i) {
            std::thread([this] { work(); }).detach();
        }
    }

    std::shared_future<void> add(std::function<void()> job) {
        std::packaged_task<void()> task(std::move(job));
        std::shared_future<void> done = task.get_future().share();
        {
            std::lock_guard lock(mutex_);
            jobs_.push_back(std::move(task));
        }
        jobAdded_.notify_one();
        return done;
    }

  private:
    void work() {
        for (;;) {
            std::packaged_task<void()> task;
            {
                std::unique_lock lock(mutex_);
                jobAdded_.wait(lock, [this] { return !jobs_.empty(); });
                task = std::move(jobs_.front());
                jobs_.pop_front();
            }
            task();
        }
    }

    std::mutex mutex_;
    std::condition_variable jobAdded_;
    std::deque<std::packaged_task<void()>> jobs_;
};

} // namespace

std::shared_future<void> runLater(std::function<void()> job) {
    // Made on first use and never destroyed: the worker threads run until the
    // program ends.
    static Workers* workers = new Workers();
    return workers->add(std::move(job));
}

} // namespace texture_decoder

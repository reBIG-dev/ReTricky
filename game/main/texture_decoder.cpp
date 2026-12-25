// See texture_decoder.h.

#include "texture_decoder.h"

#include <algorithm>
#include <condition_variable>
#include <deque>
#include <exception>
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
        Job added{std::move(job), {}};
        std::shared_future<void> done = added.done.get_future().share();
        {
            std::lock_guard lock(mutex_);
            jobs_.push_back(std::move(added));
        }
        jobAdded_.notify_one();
        return done;
    }

  private:
    // The work and its "done" signal are kept apart on purpose. A
    // std::packaged_task keeps its work for as long as anyone holds the
    // signal, and here the work holds the image that holds the signal, so no
    // image would ever be freed.
    struct Job {
        std::function<void()> work;
        std::promise<void> done;
    };

    void work() {
        for (;;) {
            Job job;
            {
                std::unique_lock lock(mutex_);
                jobAdded_.wait(lock, [this] { return !jobs_.empty(); });
                job = std::move(jobs_.front());
                jobs_.pop_front();
            }
            try {
                job.work();
                job.done.set_value();
            } catch (...) {
                job.done.set_exception(std::current_exception());
            }
        }
    }

    std::mutex mutex_;
    std::condition_variable jobAdded_;
    std::deque<Job> jobs_;
};

} // namespace

std::shared_future<void> runLater(std::function<void()> job) {
    // Made on first use and never destroyed: the worker threads run until the
    // program ends.
    static Workers* workers = new Workers();
    return workers->add(std::move(job));
}

} // namespace texture_decoder

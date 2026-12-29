#include "retricky/discord/presence.h"

#include "connection.h"

#include "retricky/discord/messages.h"

#include <cstdint>
#include <memory>
#include <utility>

namespace retricky::discord {

namespace {

using Clock = std::chrono::steady_clock;

// One line to Discord, from the first message to the last.
class Session {
  public:
    // Nothing if Discord is not running.
    static std::optional<Session> begin(const std::string& applicationId) {
        std::unique_ptr<Connection> connection = Connection::open();
        if (!connection || !connection->send(packed(hello(applicationId)))) {
            return std::nullopt;
        }
        return Session(std::move(connection));
    }

    // Reads and answers what Discord sent. Returns false once the line is closed.
    bool listen() {
        if (!connection_->receive(received_) || isBroken(received_)) {
            return false;
        }
        while (std::optional<Message> message = takeMessage(received_)) {
            if (message->kind == Kind::kClose) {
                return false; // Such as for a wrong application number.
            }
            if (message->kind == Kind::kPing) {
                message->kind = Kind::kPong;
                if (!connection_->send(packed(*message))) {
                    return false;
                }
            }
            ready_ = ready_ || isReady(*message);
        }
        return true;
    }

    // Has Discord show the activity, unless it does already or had a change a moment
    // ago. Returns false if the line is broken.
    bool show(const std::optional<Activity>& activity, std::chrono::milliseconds pause) {
        const Clock::time_point now = Clock::now();
        if (!ready_ || activity == shown_ || (lastChange_ && now - *lastChange_ < pause)) {
            return true;
        }
        shown_ = activity;
        lastChange_ = now;
        return connection_->send(packed(showActivity(activity, processNumber(), ++messages_)));
    }

  private:
    explicit Session(std::unique_ptr<Connection> connection) : connection_(std::move(connection)) {}

    std::unique_ptr<Connection> connection_;
    std::string received_;
    bool ready_ = false;
    std::optional<Activity> shown_;
    std::optional<Clock::time_point> lastChange_;
    std::uint32_t messages_ = 0;
};

} // namespace

Presence::Presence(std::string applicationId, Pace pace)
    : applicationId_(std::move(applicationId)), pace_(pace), thread_([this] { run(); }) {}

Presence::~Presence() {
    {
        const std::lock_guard lock(mutex_);
        stopping_ = true;
    }
    changed_.notify_one();
    thread_.join();
}

void Presence::show(std::optional<Activity> activity) {
    {
        const std::lock_guard lock(mutex_);
        if (activity == wanted_) {
            return;
        }
        wanted_ = std::move(activity);
        isNew_ = true;
    }
    changed_.notify_one();
}

bool Presence::wait(std::chrono::milliseconds time) {
    std::unique_lock lock(mutex_);
    changed_.wait_for(lock, time, [this] { return isNew_ || stopping_; });
    isNew_ = false;
    return !stopping_;
}

void Presence::run() {
    std::optional<Session> session;
    std::optional<Clock::time_point> lastSearch;

    while (wait(pace_.betweenLooks)) {
        std::optional<Activity> wanted;
        {
            const std::lock_guard lock(mutex_);
            wanted = wanted_;
        }

        const Clock::time_point now = Clock::now();
        const bool maySearch = !lastSearch || now - *lastSearch >= pace_.betweenSearches;
        if (!session && wanted && maySearch) {
            lastSearch = now;
            session = Session::begin(applicationId_);
        }

        if (session && (!session->listen() || !session->show(wanted, pace_.betweenChanges))) {
            session.reset();
        }
    }
}

} // namespace retricky::discord

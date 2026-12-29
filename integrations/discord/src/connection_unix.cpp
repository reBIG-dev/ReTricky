#include "connection.h"

#include <array>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <utility>

namespace retricky::discord {

struct Connection::Line {
    int socket = -1;
};

namespace {

// Where Discord's socket is, by how Discord was installed: by itself, with Flatpak or
// with Snap.
constexpr std::array<const char*, 3> kPlaces = {"", "app/com.discordapp.Discord/", "snap.discord/"};

// Discord puts it in the first of these folders that is set, and /tmp without any.
std::string socketFolder() {
    for (const char* name : {"XDG_RUNTIME_DIR", "TMPDIR", "TMP", "TEMP"}) {
        const char* folder = std::getenv(name);
        if (folder != nullptr && *folder != '\0') {
            return std::string(folder) + "/";
        }
    }
    return "/tmp/";
}

// Returns -1 if nothing listens there.
int connectTo(const std::string& path) {
    sockaddr_un address{};
    address.sun_family = AF_UNIX;
    if (path.size() >= sizeof(address.sun_path)) {
        return -1;
    }
    std::memcpy(address.sun_path, path.c_str(), path.size() + 1);

    const int line = socket(AF_UNIX, SOCK_STREAM, 0);
    if (line < 0) {
        return -1;
    }

    // The game, which the launcher starts, should not keep the line open.
    fcntl(line, F_SETFD, FD_CLOEXEC);
    fcntl(line, F_SETFL, fcntl(line, F_GETFL) | O_NONBLOCK);
#ifdef SO_NOSIGPIPE // macOS has no MSG_NOSIGNAL.
    const int on = 1;
    setsockopt(line, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof(on));
#endif

    if (connect(line, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) != 0) {
        close(line);
        return -1;
    }
    return line;
}

} // namespace

Connection::Connection(std::unique_ptr<Line> line) : line_(std::move(line)) {}

Connection::~Connection() {
    close(line_->socket);
}

std::unique_ptr<Connection> Connection::open() {
    const std::string folder = socketFolder();
    for (const char* place : kPlaces) {
        for (int number = 0; number <= kHighestNumber; ++number) {
            const int line = connectTo(folder + place + "discord-ipc-" + std::to_string(number));
            if (line >= 0) {
                return std::unique_ptr<Connection>(
                    new Connection(std::make_unique<Line>(Line{line})));
            }
        }
    }
    return nullptr;
}

bool Connection::send(std::string_view bytes) {
#ifdef MSG_NOSIGNAL // Without it, a broken line would end the program.
    constexpr int kFlags = MSG_NOSIGNAL;
#else
    constexpr int kFlags = 0;
#endif
    // The messages are far smaller than what fits on the line, so one that does not go
    // through whole means that Discord stopped reading.
    const ssize_t sent = ::send(line_->socket, bytes.data(), bytes.size(), kFlags);
    return sent == static_cast<ssize_t>(bytes.size());
}

bool Connection::receive(std::string& received) {
    std::array<char, 4096> part{};
    for (;;) {
        const ssize_t count = recv(line_->socket, part.data(), part.size(), 0);
        if (count > 0) {
            received.append(part.data(), static_cast<std::size_t>(count));
        } else if (count == 0) {
            return false; // Discord closed it.
        } else if (errno != EINTR) {
            return errno == EAGAIN || errno == EWOULDBLOCK;
        }
    }
}

std::uint32_t processNumber() {
    return static_cast<std::uint32_t>(getpid());
}

} // namespace retricky::discord

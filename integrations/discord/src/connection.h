// The line to the Discord program on the same computer: a named pipe on Windows, a Unix
// socket elsewhere. Nothing here waits for Discord to answer.
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>

namespace retricky::discord {

class Connection {
  public:
    // Nothing if Discord is not running.
    static std::unique_ptr<Connection> open();

    ~Connection();
    Connection(const Connection&) = delete;
    Connection& operator=(const Connection&) = delete;

    // Returns false if the line is broken.
    bool send(std::string_view bytes);

    // Adds what has arrived since the last time. Returns false if the line is broken.
    bool receive(std::string& received);

  private:
    struct Line; // What the system calls it.
    explicit Connection(std::unique_ptr<Line> line);
    std::unique_ptr<Line> line_;
};

// The number of this program, as the system counts them.
std::uint32_t processNumber();

// Discord uses the first free name that ends in one of the numbers from 0 to this one.
inline constexpr int kHighestNumber = 9;

} // namespace retricky::discord

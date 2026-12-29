#include "connection.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <utility>

namespace retricky::discord {

struct Connection::Line {
    HANDLE pipe = INVALID_HANDLE_VALUE;
};

Connection::Connection(std::unique_ptr<Line> line) : line_(std::move(line)) {}

Connection::~Connection() {
    CloseHandle(line_->pipe);
}

std::unique_ptr<Connection> Connection::open() {
    for (int number = 0; number <= kHighestNumber; ++number) {
        const std::wstring name = L"\\\\.\\pipe\\discord-ipc-" + std::to_wstring(number);
        const HANDLE pipe = CreateFileW(name.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr,
                                        OPEN_EXISTING, 0, nullptr);
        if (pipe != INVALID_HANDLE_VALUE) {
            return std::unique_ptr<Connection>(new Connection(std::make_unique<Line>(Line{pipe})));
        }
    }
    return nullptr;
}

bool Connection::send(std::string_view bytes) {
    DWORD written = 0;
    return WriteFile(line_->pipe, bytes.data(), static_cast<DWORD>(bytes.size()), &written,
                     nullptr) &&
           written == bytes.size();
}

bool Connection::receive(std::string& received) {
    for (;;) {
        DWORD waiting = 0;
        if (!PeekNamedPipe(line_->pipe, nullptr, 0, nullptr, &waiting, nullptr)) {
            return false;
        }
        if (waiting == 0) {
            return true;
        }

        std::string part(waiting, '\0');
        DWORD count = 0;
        if (!ReadFile(line_->pipe, part.data(), waiting, &count, nullptr)) {
            return false;
        }
        received.append(part, 0, count);
    }
}

std::uint32_t processNumber() {
    return GetCurrentProcessId();
}

} // namespace retricky::discord

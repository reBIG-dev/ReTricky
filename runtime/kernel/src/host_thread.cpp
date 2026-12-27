#include "host_thread.h"

#include <memory>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#else
#include <pthread.h>
#endif

namespace retricky::kernel {

namespace {

#if defined(_WIN32)
DWORD WINAPI threadEntry(void* parameter) {
    std::unique_ptr<std::function<void()>> body(static_cast<std::function<void()>*>(parameter));
    (*body)();
    return 0;
}
#else
void* threadEntry(void* parameter) {
    std::unique_ptr<std::function<void()>> body(static_cast<std::function<void()>*>(parameter));
    (*body)();
    return nullptr;
}
#endif

} // namespace

bool startHostThread(std::function<void()> body) {
    auto* parameter = new std::function<void()>(std::move(body));
#if defined(_WIN32)
    HANDLE thread = CreateThread(nullptr, kHostStackSize, threadEntry, parameter,
                                 STACK_SIZE_PARAM_IS_A_RESERVATION, nullptr);
    if (thread == nullptr) {
        delete parameter;
        return false;
    }

    CloseHandle(thread);
    return true;
#else
    pthread_attr_t attributes;
    pthread_attr_init(&attributes);
    pthread_attr_setstacksize(&attributes, kHostStackSize);
    pthread_attr_setdetachstate(&attributes, PTHREAD_CREATE_DETACHED);
    pthread_t thread;
    const bool started = pthread_create(&thread, &attributes, threadEntry, parameter) == 0;
    pthread_attr_destroy(&attributes);

    if (!started) {
        delete parameter;
    }

    return started;
#endif
}

} // namespace retricky::kernel

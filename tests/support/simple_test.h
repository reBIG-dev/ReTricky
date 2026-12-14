// A deliberately small test helper, so the tests need no third-party framework.
//
// Usage:
//     #include "simple_test.h"
//
//     void versionIsNotEmpty() {
//         CHECK(!retricky::core::versionString().empty());
//     }
//
//     int main() {
//         RUN_TEST(versionIsNotEmpty);
//         return simple_test::finish();
//     }
//
// A failed CHECK prints the file, line and expression, and the program exits
// with a non-zero code so CTest reports the failure.
#pragma once

#include <cstdio>
#include <string>

namespace simple_test {

inline int& failureCount() {
    static int count = 0;
    return count;
}

inline void reportFailure(const char* file, int line, const std::string& message) {
    std::fprintf(stderr, "%s:%d: FAILED: %s\n", file, line, message.c_str());
    ++failureCount();
}

inline int finish() {
    if (failureCount() == 0) {
        std::printf("All checks passed.\n");
        return 0;
    }
    std::printf("%d check(s) failed.\n", failureCount());
    return 1;
}

} // namespace simple_test

// Fails the test if the expression is false.
#define CHECK(expression)                                                                          \
    do {                                                                                           \
        if (!(expression)) {                                                                       \
            simple_test::reportFailure(__FILE__, __LINE__, #expression);                           \
        }                                                                                          \
    } while (false)

// Fails the test if the two values differ.
#define CHECK_EQUAL(actual, expected)                                                              \
    do {                                                                                           \
        const auto& actualValue = (actual);                                                        \
        const auto& expectedValue = (expected);                                                    \
        if (!(actualValue == expectedValue)) {                                                     \
            simple_test::reportFailure(__FILE__, __LINE__, std::string(#actual " == " #expected)); \
        }                                                                                          \
    } while (false)

// Runs one test function and prints its name.
#define RUN_TEST(function)                                                                         \
    do {                                                                                           \
        std::printf("Running %s\n", #function);                                                    \
        function();                                                                                \
    } while (false)

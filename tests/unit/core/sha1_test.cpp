#include "retricky/core/sha1.h"

#include "simple_test.h"

#include <string>

using retricky::core::Sha1;

// Test vectors from FIPS 180 examples and RFC 3174.

void hashOfEmptyInput() {
    CHECK_EQUAL(Sha1::toHex(Sha1::of("")), std::string("da39a3ee5e6b4b0d3255bfef95601890afd80709"));
}

void hashOfAbc() {
    CHECK_EQUAL(Sha1::toHex(Sha1::of("abc")),
                std::string("a9993e364706816aba3e25717850c26c9cd0d89d"));
}

void hashOfTwoBlockMessage() {
    CHECK_EQUAL(Sha1::toHex(Sha1::of("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq")),
                std::string("84983e441c3bd26ebaae4aa1f95129e5e54670f1"));
}

void hashOfOneMillionAs() {
    Sha1 hasher;
    const std::string chunk(1000, 'a');
    for (int i = 0; i < 1000; ++i) {
        hasher.update(chunk.data(), chunk.size());
    }
    CHECK_EQUAL(Sha1::toHex(hasher.finish()),
                std::string("34aa973cd4c4daa4f61eeb2bdbad27316534016f"));
}

void stateCanBeSavedBetweenPieces() {
    // As the kernel does: the progress leaves the object and comes back.
    Sha1 first;
    first.update("abcdbcdecdefdefgefghfghighijhijk", 32);
    Sha1 second(first.state());
    second.update("ijkljklmklmnlmnomnopnopq", 24);
    CHECK_EQUAL(Sha1::toHex(second.finish()),
                std::string("84983e441c3bd26ebaae4aa1f95129e5e54670f1"));
}

int main() {
    RUN_TEST(hashOfEmptyInput);
    RUN_TEST(hashOfAbc);
    RUN_TEST(hashOfTwoBlockMessage);
    RUN_TEST(hashOfOneMillionAs);
    RUN_TEST(stateCanBeSavedBetweenPieces);
    return simple_test::finish();
}

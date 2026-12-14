#include "retricky/core/sha256.h"

#include "simple_test.h"

#include <string>

using retricky::core::Sha256;

// Test vectors from NIST (FIPS 180-4 examples) and the NESSIE test set.

void hashOfEmptyInput() {
    CHECK_EQUAL(Sha256::toHex(Sha256::of("")),
                std::string("e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"));
}

void hashOfAbc() {
    CHECK_EQUAL(Sha256::toHex(Sha256::of("abc")),
                std::string("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"));
}

void hashOfTwoBlockMessage() {
    CHECK_EQUAL(
        Sha256::toHex(Sha256::of("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq")),
        std::string("248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1"));
}

void hashOfOneMillionAs() {
    Sha256 hasher;
    const std::string chunk(1000, 'a');
    for (int i = 0; i < 1000; ++i) {
        hasher.update(chunk.data(), chunk.size());
    }
    CHECK_EQUAL(Sha256::toHex(hasher.finish()),
                std::string("cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0"));
}

void pieceByPieceMatchesOneCall() {
    const std::string text = "The quick brown fox jumps over the lazy dog";
    Sha256 hasher;
    for (char c : text) {
        hasher.update(&c, 1);
    }
    CHECK_EQUAL(Sha256::toHex(hasher.finish()), Sha256::toHex(Sha256::of(text)));
}

int main() {
    RUN_TEST(hashOfEmptyInput);
    RUN_TEST(hashOfAbc);
    RUN_TEST(hashOfTwoBlockMessage);
    RUN_TEST(hashOfOneMillionAs);
    RUN_TEST(pieceByPieceMatchesOneCall);
    return simple_test::finish();
}

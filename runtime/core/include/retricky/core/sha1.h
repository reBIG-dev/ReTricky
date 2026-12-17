// SHA-1 hashing (FIPS 180-4).
//
// The Xbox kernel offers SHA-1 to games (XcSHAInit, XcSHAUpdate, XcSHAFinal),
// which they use to sign their saved games. The kernel keeps the hash's
// progress in memory the game owns, between calls, so the progress can be
// taken out of a Sha1 object and put back in (State).
//
//     Sha1 hasher;
//     hasher.update(bytes.data(), bytes.size());
//     Sha1::Digest digest = hasher.finish();
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace retricky::core {

class Sha1 {
  public:
    using Digest = std::array<std::uint8_t, 20>;

    // Everything a hash in progress holds.
    struct State {
        std::array<std::uint32_t, 5> words;
        std::uint64_t totalBytes = 0;          // Bytes added so far.
        std::array<std::uint8_t, 64> buffer{}; // Bytes not yet hashed (totalBytes % 64).
    };

    Sha1();
    explicit Sha1(const State& state);

    // Adds more data to the hash.
    void update(const void* data, std::size_t size);

    // Completes the hash and returns it. The object must not be used afterwards.
    Digest finish();

    const State& state() const {
        return state_;
    }

    // Hashes a whole buffer in one call.
    static Digest of(std::string_view data);

    // Formats a digest as 40 lowercase hexadecimal characters.
    static std::string toHex(const Digest& digest);

  private:
    void processBlock(const std::uint8_t* block);

    State state_;
};

} // namespace retricky::core

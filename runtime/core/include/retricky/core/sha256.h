// SHA-256 hashing (FIPS 180-4).
//
// Used to identify the user's game disc and to check that extracted game
// files have not changed. Feed data in any number of pieces, then call
// finish() once.
//
//     Sha256 hasher;
//     hasher.update(bytes.data(), bytes.size());
//     std::string hex = Sha256::toHex(hasher.finish());
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace retricky::core {

class Sha256 {
  public:
    using Digest = std::array<std::uint8_t, 32>;

    Sha256();

    // Adds more data to the hash.
    void update(const void* data, std::size_t size);

    // Completes the hash and returns it. The object must not be used afterwards.
    Digest finish();

    // Hashes a whole buffer in one call.
    static Digest of(std::string_view data);

    // Formats a digest as 64 lowercase hexadecimal characters.
    static std::string toHex(const Digest& digest);

  private:
    void processBlock(const std::uint8_t* block);

    std::array<std::uint32_t, 8> state_;
    std::array<std::uint8_t, 64> buffer_{};
    std::size_t bufferedBytes_ = 0;
    std::uint64_t totalBytes_ = 0;
};

} // namespace retricky::core

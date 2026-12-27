#include "retricky/core/sha1.h"

namespace retricky::core {

namespace {

std::uint32_t rotateLeft(std::uint32_t value, int bits) {
    return (value << bits) | (value >> (32 - bits));
}

} // namespace

Sha1::Sha1() {
    state_.words = {0x67452301u, 0xEFCDAB89u, 0x98BADCFEu, 0x10325476u, 0xC3D2E1F0u};
}

Sha1::Sha1(const State& state) : state_(state) {}

void Sha1::update(const void* data, std::size_t size) {
    const auto* bytes = static_cast<const std::uint8_t*>(data);
    for (std::size_t i = 0; i < size; ++i) {
        const std::size_t buffered = static_cast<std::size_t>(state_.totalBytes % 64);
        state_.buffer[buffered] = bytes[i];
        ++state_.totalBytes;
        if (buffered == 63) {
            processBlock(state_.buffer.data());
        }
    }
}

Sha1::Digest Sha1::finish() {
    const std::uint64_t totalBits = state_.totalBytes * 8;
    // Padding: a 1 bit, zeros up to 56 bytes into a block, then the length.
    const std::uint8_t one = 0x80;
    update(&one, 1);
    const std::uint8_t zero = 0;
    while (state_.totalBytes % 64 != 56) {
        update(&zero, 1);
    }
    for (int shift = 56; shift >= 0; shift -= 8) {
        const auto byte = static_cast<std::uint8_t>(totalBits >> shift);
        update(&byte, 1);
    }

    Digest digest{};
    for (std::size_t i = 0; i < 5; ++i) {
        for (std::size_t b = 0; b < 4; ++b) {
            digest[i * 4 + b] = static_cast<std::uint8_t>(state_.words[i] >> (24 - 8 * b));
        }
    }
    return digest;
}

void Sha1::processBlock(const std::uint8_t* block) {
    std::array<std::uint32_t, 80> w{};
    for (std::size_t i = 0; i < 16; ++i) {
        w[i] = (std::uint32_t{block[i * 4]} << 24) | (std::uint32_t{block[i * 4 + 1]} << 16) |
               (std::uint32_t{block[i * 4 + 2]} << 8) | std::uint32_t{block[i * 4 + 3]};
    }
    for (std::size_t i = 16; i < 80; ++i) {
        w[i] = rotateLeft(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
    }

    std::uint32_t a = state_.words[0];
    std::uint32_t b = state_.words[1];
    std::uint32_t c = state_.words[2];
    std::uint32_t d = state_.words[3];
    std::uint32_t e = state_.words[4];
    for (std::size_t i = 0; i < 80; ++i) {
        std::uint32_t f = 0;
        std::uint32_t k = 0;
        if (i < 20) {
            f = (b & c) | (~b & d);
            k = 0x5A827999u;
        } else if (i < 40) {
            f = b ^ c ^ d;
            k = 0x6ED9EBA1u;
        } else if (i < 60) {
            f = (b & c) | (b & d) | (c & d);
            k = 0x8F1BBCDCu;
        } else {
            f = b ^ c ^ d;
            k = 0xCA62C1D6u;
        }

        const std::uint32_t next = rotateLeft(a, 5) + f + e + k + w[i];
        e = d;
        d = c;
        c = rotateLeft(b, 30);
        b = a;
        a = next;
    }

    state_.words[0] += a;
    state_.words[1] += b;
    state_.words[2] += c;
    state_.words[3] += d;
    state_.words[4] += e;
}

Sha1::Digest Sha1::of(std::string_view data) {
    Sha1 hasher;
    hasher.update(data.data(), data.size());
    return hasher.finish();
}

std::string Sha1::toHex(const Digest& digest) {
    static const char kDigits[] = "0123456789abcdef";
    std::string text;
    for (std::uint8_t byte : digest) {
        text += kDigits[byte >> 4];
        text += kDigits[byte & 0xF];
    }
    return text;
}

} // namespace retricky::core

#include "retricky/iso/known_discs.h"

#include "retricky/core/sha256.h"

#include <array>

namespace retricky::iso {

namespace {

// Only the USA Xbox release is supported (docs/phase0/04, section 1).
// Hash checked against the project owner's disc on 2026-12-14
// (title ID 45410004, version 1, built 2001-11-15).
constexpr std::array<KnownDisc, 1> kKnownDiscs = {{
    {"ssx-tricky-xbox-usa", "SSX Tricky (Xbox, USA)",
     "0128bbf6f86cc27307156f9206245115a9950541317d05b7037cab6ef063c84a"},
}};

} // namespace

DiscIdentity identifyDisc(DiscImage& image) {
    const DiscFile* executable = image.find("default.xbe");
    if (executable == nullptr) {
        throw DiscError("The disc image has no default.xbe, so it is not an Xbox game disc");
    }

    core::Sha256 hasher;
    image.readFile(*executable,
                   [&hasher](const char* data, std::size_t size) { hasher.update(data, size); });

    DiscIdentity identity;
    identity.xbeSha256 = core::Sha256::toHex(hasher.finish());

    for (const KnownDisc& disc : kKnownDiscs) {
        if (identity.xbeSha256 == disc.xbeSha256) {
            identity.supported = true;
            identity.disc = &disc;
            break;
        }
    }
    return identity;
}

std::string unsupportedDiscMessage(const DiscIdentity& identity) {
    return "This disc image is not supported. ReTricky needs the original USA Xbox release of "
           "SSX Tricky, unmodified. PS2, GameCube, PAL and Japanese versions are not supported. "
           "(default.xbe SHA-256: " +
           identity.xbeSha256 + ")";
}

} // namespace retricky::iso

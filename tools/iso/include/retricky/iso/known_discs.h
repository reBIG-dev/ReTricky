// The game discs ReTricky supports, and how to recognise them.
//
// A disc is identified by the SHA-256 hash of its default.xbe (the game's
// executable). This is reliable whichever image format the user has, because
// the executable is the same on every copy of the same release.
#pragma once

#include "retricky/iso/disc_image.h"

#include <string>

namespace retricky::iso {

struct KnownDisc {
    const char* id;        // Stable identifier used in files and logs
    const char* name;      // Shown to the user
    const char* xbeSha256; // SHA-256 of default.xbe, lowercase hex
};

struct DiscIdentity {
    bool supported = false;          // True if this is a disc ReTricky supports
    const KnownDisc* disc = nullptr; // Set when supported
    std::string xbeSha256;           // The hash we measured, for error messages and bug reports
};

// Hashes default.xbe on the disc and compares it with the supported discs.
// Throws DiscError if the disc has no default.xbe.
DiscIdentity identifyDisc(DiscImage& image);

// A short explanation for the user when a disc is not supported.
std::string unsupportedDiscMessage(const DiscIdentity& identity);

} // namespace retricky::iso

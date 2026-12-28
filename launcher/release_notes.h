// Turns the notes of a release on GitHub, which are written in Markdown, into
// the parts of the What's New box (whats_new.h).
#pragma once

#include "release_info.h"
#include "whats_new.h"

#include <string>
#include <vector>

namespace retricky::launcher {

// Headings start a new part, and lists, numbered lists and paragraphs become its
// lines. The box shows plain text: bold, links and the like keep only their words,
// and pictures are left out.
std::vector<WhatsNew::Section> sectionsFromMarkdown(const std::string& markdown);

// The What's New box for a release. Its title is "" if the release has no notes.
WhatsNew whatsNewFromRelease(const Release& release);

} // namespace retricky::launcher

#include "vertex_store.h"

#include <algorithm>
#include <bit>
#include <cstring>
#include <iterator>

namespace game_window {

namespace {

constexpr std::uint32_t kIndexBytes = sizeof(std::uint32_t);

// An object is kept once it was the same in two pictures, one after the other.
// One that changes each time is kept after this many: often only some of its
// attributes do. The game also builds shapes anew for each frame, wherever it
// has room. Those do not come this often in a row, so they take no place here.
constexpr std::uint32_t kPicturesInARow = 8;

// An object that differs from what is kept is looked at in every so many
// pictures. If it was the same as the last time this often in a row, it has
// stopped changing and is kept as it is now.
constexpr std::uint32_t kPicturesBetweenLooks = 4;
constexpr std::uint32_t kLooksUntilKeptAnew = 3;

// Objects not drawn for this many pictures are forgotten.
constexpr std::uint64_t kPicturesUntilForgotten = 240;

// The number types an attribute can have, as Direct3D numbers them (see
// program.vert.hlsl).
constexpr std::uint32_t kFloatNumbers = 2;
constexpr std::uint32_t kPackedNormal = 6;
constexpr std::uint32_t kShortNumbers[] = {1, 5};

// How many bytes one vertex's value of an attribute has, in whole words.
std::uint32_t valueBytes(const ProgramDraw::Attribute& attribute) {
    const std::uint32_t components = std::min(attribute.components, 4u);
    if (attribute.type == kFloatNumbers) {
        return components * 4;
    }
    if (attribute.type != kPackedNormal && std::ranges::count(kShortNumbers, attribute.type) != 0) {
        return (components + 1) / 2 * 4;
    }
    return 4; // Up to four bytes, or three numbers packed into one word.
}

bool same(std::span<const std::byte> a, std::span<const std::byte> b) {
    return a.size() == b.size() && (a.empty() || std::memcmp(a.data(), b.data(), a.size()) == 0);
}

// A number made from a few places all through the bytes. If it is the same as
// before, the bytes most likely are too. That is enough to decide whether they
// are worth keeping, and much quicker than looking at them all.
std::uint64_t sample(std::span<const std::byte> bytes, std::uint64_t number) {
    constexpr std::size_t kPlaces = 32;
    constexpr std::uint64_t kMix = 0x9E3779B97F4A7C15u;
    number ^= bytes.size();
    const std::size_t words = bytes.size() / sizeof(std::uint64_t);
    const std::size_t step = std::max<std::size_t>(1, words / kPlaces);
    for (std::size_t i = 0; i < words; i += step) {
        std::uint64_t word = 0;
        std::memcpy(&word, &bytes[i * sizeof(word)], sizeof(word));
        number = std::rotl((number ^ word) * kMix, 29);
    }
    return number;
}

// The vertices were copied to a place `distance` further on (numbers wrap
// round, so it can also be further back).
void moveAttributes(std::array<ProgramDraw::Attribute, 16>& attributes, std::uint32_t distance) {
    for (ProgramDraw::Attribute& attribute : attributes) {
        attribute.offset += distance;
    }
}

} // namespace

void VertexStore::startPicture(std::uint32_t changingStart) {
    ++picture_;
    changingStart_ = changingStart;
    changingVertices_.clear();
    changingIndices_.clear();
    timesDrawn_.clear();
    vertices_.startPicture();
    indices_.startPicture();
    if (picture_ % kPicturesUntilForgotten == 0) {
        removeUnused();
    }
}

VertexStore::Placed VertexStore::place(const ProgramDraw& draw, const ProgramDrawData& data) {
    const std::span<const std::byte> vertices =
        std::span(data.vertexData).subspan(draw.firstVertexByte, draw.vertexBytes);
    const std::span<const std::byte> indices =
        std::as_bytes(std::span(data.indices).subspan(draw.firstIndex, draw.indexCount));

    const Key key{draw.object, timesDrawn_[draw.object]++};
    Kept& kept = kept_[key];
    kept.picturesInARow = kept.lastDrawn + 1 == picture_ ? kept.picturesInARow + 1 : 1;
    kept.lastDrawn = picture_;
    if (!kept.inBuffers) {
        const std::uint64_t contents = sample(indices, sample(vertices, 0));
        const bool same = kept.picturesInARow > 1 && kept.contents == contents;
        kept.contents = contents;
        if (same || kept.picturesInARow >= kPicturesInARow) {
            keep(kept, vertices, indices);
        }
    }

    const bool sameSize = kept.inBuffers && kept.vertexBytes == vertices.size();
    bool sameIndices = kept.inBuffers && kept.indexBytes == indices.size() &&
                       same(indices, indices_.at(kept.indexStart, kept.indexBytes));
    bool sameVertices =
        sameSize && same(vertices, vertices_.at(kept.vertexStart, kept.vertexBytes));
    if (sameVertices && sameIndices) {
        kept.looksTheSame = 0;
    } else if (kept.inBuffers && (picture_ + key.object) % kPicturesBetweenLooks == 0) {
        const std::uint64_t contents = sample(indices, sample(vertices, 0));
        kept.looksTheSame = kept.contents == contents ? kept.looksTheSame + 1 : 1;
        kept.contents = contents;
        if (kept.looksTheSame >= kLooksUntilKeptAnew) {
            stopKeeping(kept);
            sameVertices = sameIndices = keep(kept, vertices, indices);
        }
    }

    Placed placed;
    placed.attributes = draw.attributes;
    if (sameVertices) {
        moveAttributes(placed.attributes, kept.vertexStart - draw.firstVertexByte);
    } else if (sameSize && kept.inBuffers) { // It may just have lost its place.
        sendChangedAttributes(draw, vertices, kept, placed);
    } else {
        const auto start = changingStart_ + static_cast<std::uint32_t>(changingVertices_.size());
        changingVertices_.insert(changingVertices_.end(), vertices.begin(), vertices.end());
        moveAttributes(placed.attributes, start - draw.firstVertexByte);
    }

    if (sameIndices) {
        placed.firstIndex = kept.indexStart / kIndexBytes;
    } else {
        placed.firstIndex =
            (indices_.room() + static_cast<std::uint32_t>(changingIndices_.size())) / kIndexBytes;
        changingIndices_.insert(changingIndices_.end(), indices.begin(), indices.end());
    }
    return placed;
}

bool VertexStore::keep(Kept& kept, std::span<const std::byte> vertices,
                       std::span<const std::byte> indices) {
    const std::optional<std::uint32_t> vertexStart = vertices_.add(vertices);
    if (!vertexStart) {
        return false;
    }

    const std::optional<std::uint32_t> indexStart = indices_.add(indices);
    if (!indexStart) {
        vertices_.remove(*vertexStart, static_cast<std::uint32_t>(vertices.size()));
        return false;
    }

    kept.inBuffers = true;
    kept.looksTheSame = 0;
    kept.vertexStart = *vertexStart;
    kept.vertexBytes = static_cast<std::uint32_t>(vertices.size());
    kept.indexStart = *indexStart;
    kept.indexBytes = static_cast<std::uint32_t>(indices.size());
    return true;
}

void VertexStore::stopKeeping(Kept& kept) {
    if (kept.inBuffers) {
        vertices_.remove(kept.vertexStart, kept.vertexBytes);
        indices_.remove(kept.indexStart, kept.indexBytes);
        kept.inBuffers = false;
    }
}

// Lets a draw read what did not change from the area that is kept, and puts
// the values of each other attribute, one after another, with what changes.
void VertexStore::sendChangedAttributes(const ProgramDraw& draw,
                                        std::span<const std::byte> vertices, const Kept& kept,
                                        Placed& placed) {
    const std::span<const std::byte> before = vertices_.at(kept.vertexStart, kept.vertexBytes);
    for (ProgramDraw::Attribute& attribute : placed.attributes) {
        if (attribute.components == 0) {
            continue;
        }

        const std::uint32_t bytes = valueBytes(attribute);

        // With no stride, all vertices share one value.
        const std::uint32_t values = attribute.stride == 0 ? 1 : draw.vertexCount;
        const std::uint32_t first =
            attribute.offset + attribute.stride * draw.lowestVertex - draw.firstVertexByte;

        bool changed = false;
        for (std::uint32_t i = 0; i < values && !changed; ++i) {
            const std::uint32_t at = first + i * attribute.stride;
            changed = std::memcmp(&vertices[at], &before[at], bytes) != 0;
        }

        if (!changed) {
            attribute.offset += kept.vertexStart - draw.firstVertexByte;
            continue;
        }

        const std::size_t start = changingVertices_.size();
        changingVertices_.resize(start + std::size_t{values} * bytes);
        for (std::uint32_t i = 0; i < values; ++i) {
            std::memcpy(&changingVertices_[start + std::size_t{i} * bytes],
                        &vertices[first + i * attribute.stride], bytes);
        }

        attribute.stride = attribute.stride == 0 ? 0 : bytes;

        // An offset is for vertex number 0, which may lie before the values,
        // even below 0: the numbers wrap round.
        attribute.offset = changingStart_ + static_cast<std::uint32_t>(start) -
                           attribute.stride * draw.lowestVertex;
    }
}

// Forgets objects that were not drawn for a while, so that others can have
// their places.
void VertexStore::removeUnused() {
    for (auto entry = kept_.begin(); entry != kept_.end();) {
        if (picture_ - entry->second.lastDrawn > kPicturesUntilForgotten) {
            stopKeeping(entry->second);
            entry = kept_.erase(entry);
        } else {
            ++entry;
        }
    }
}

void VertexStore::forget() {
    kept_.clear();
    vertices_.clear();
    indices_.clear();
}

std::optional<std::uint32_t> VertexStore::KeptArea::add(std::span<const std::byte> bytes) {
    if (bytes.empty()) {
        return 0;
    }

    const auto place = std::ranges::find_if(
        free_, [&bytes](const auto& range) { return range.second - range.first >= bytes.size(); });
    if (place == free_.end()) {
        return std::nullopt;
    }

    const auto [start, freeEnd] = *place;
    const std::uint32_t end = start + static_cast<std::uint32_t>(bytes.size());
    free_.erase(place);
    if (end != freeEnd) {
        free_.emplace(end, freeEnd);
    }

    std::ranges::copy(bytes, copy_.begin() + static_cast<std::ptrdiff_t>(start));
    if (!changed_.empty() && changed_.back().end == start) {
        changed_.back().end = end; // One larger piece is quicker to copy.
    } else {
        changed_.push_back({start, end});
    }

    return start;
}

void VertexStore::KeptArea::remove(std::uint32_t start, std::uint32_t bytes) {
    if (bytes == 0) {
        return;
    }
    // Joined with the free places right before and after it.
    std::uint32_t end = start + bytes;
    if (const auto after = free_.find(end); after != free_.end()) {
        end = after->second;
        free_.erase(after);
    }
    const auto next = free_.lower_bound(start);
    if (next != free_.begin() && std::prev(next)->second == start) {
        std::prev(next)->second = end;
    } else {
        free_.emplace(start, end);
    }
}

std::vector<VertexStore::Piece> VertexStore::KeptArea::newPieces() const {
    std::vector<Piece> pieces;
    for (const Range& range : changed_) {
        pieces.push_back({range.start, at(range.start, range.end - range.start)});
    }
    return pieces;
}

void VertexStore::KeptArea::clear() {
    free_.clear();
    free_.emplace(0, room_);
    changed_.clear();
}

} // namespace game_window

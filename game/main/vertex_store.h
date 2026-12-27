// Works out which of a picture's vertices and triangles must be sent to the
// graphics card, and which are there already. See "What is sent to the
// graphics card" in docs/graphics/3d-drawing.md.
#pragma once

#include "game_window.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <unordered_map>
#include <vector>

namespace game_window {

// Most of what the game draws has the same shape in every picture: only the
// numbers that place it on the screen change. Such vertices are kept in a
// buffer on the graphics card, and a draw reads them there. What changes is
// sent anew for each picture, and only the attributes (such as the positions)
// that did change.
//
// This class touches no graphics card: it says where in the buffers each draw
// finds its numbers, and what must be copied into them first. Each buffer has
// two areas: first the one for what is kept, then one for what changes.
class VertexStore {
  public:
    // roomForVertices, roomForIndices: how many bytes of each buffer are for
    // what is kept.
    VertexStore(std::uint32_t roomForVertices, std::uint32_t roomForIndices)
        : vertices_(roomForVertices), indices_(roomForIndices) {}

    // Begins a new picture. changingStart: where in the vertex buffer the
    // vertices that change will be put.
    void startPicture(std::uint32_t changingStart);

    // Where a draw's vertices and triangles are in the buffers.
    struct Placed {
        std::array<ProgramDraw::Attribute, 16> attributes; // The same draw's, with new offsets.
        std::uint32_t firstIndex = 0;
    };
    Placed place(const ProgramDraw& draw, const ProgramDrawData& data);

    // What this picture needs that is not kept. The vertices belong at
    // changingStart, the indices after the area for those that are kept.
    std::span<const std::byte> changingVertices() const {
        return changingVertices_;
    }
    std::span<const std::byte> changingIndices() const {
        return changingIndices_;
    }

    // Bytes to copy into the area that is kept, before this picture is drawn.
    struct Piece {
        std::uint32_t start = 0; // In the buffer.
        std::span<const std::byte> bytes;
    };
    std::vector<Piece> newVertices() const {
        return vertices_.newPieces();
    }
    std::vector<Piece> newIndices() const {
        return indices_.newPieces();
    }

    // Forgets everything that is kept: the buffers were made anew.
    void forget();

  private:
    // The area of a buffer for what is kept, with a copy of what is in it.
    class KeptArea {
      public:
        explicit KeptArea(std::uint32_t room) : room_(room), copy_(room) {
            clear();
        }

        std::uint32_t room() const {
            return room_;
        }
        // Puts the bytes in a free place and returns where. Nothing if there
        // is none large enough.
        std::optional<std::uint32_t> add(std::span<const std::byte> bytes);
        // Frees the place of what was added.
        void remove(std::uint32_t start, std::uint32_t bytes);
        std::span<const std::byte> at(std::uint32_t start, std::size_t bytes) const {
            return std::span(copy_).subspan(start, bytes);
        }
        std::vector<Piece> newPieces() const;
        void startPicture() {
            changed_.clear();
        }
        void clear();

      private:
        struct Range {
            std::uint32_t start;
            std::uint32_t end;
        };
        std::uint32_t room_;
        std::vector<std::byte> copy_;
        std::map<std::uint32_t, std::uint32_t> free_; // Where free places start and end.
        std::vector<Range> changed_;                  // In this picture.
    };

    // What is kept of an object. The same object can be drawn more than once
    // in a picture, so they are told apart by their order too.
    struct Key {
        std::uint64_t object;
        std::uint32_t timesDrawnBefore;
        bool operator==(const Key&) const = default;
    };

    struct KeyHash {
        std::size_t operator()(const Key& key) const {
            return static_cast<std::size_t>(key.object +
                                            key.timesDrawnBefore * 0x9E3779B97F4A7C15u);
        }
    };

    struct Kept {
        bool inBuffers = false; // False: not worth it so far, or no room.
        std::uint32_t vertexStart = 0;
        std::uint32_t vertexBytes = 0;
        std::uint32_t indexStart = 0;
        std::uint32_t indexBytes = 0;

        // While it is not in the buffers, or differs from what is there: a number
        // made from its contents when last looked at, and how many looks in a
        // row found that.
        std::uint64_t contents = 0;
        std::uint32_t looksTheSame = 0;
        std::uint32_t picturesInARow = 0; // How long it has been drawn without a break.
        std::uint64_t lastDrawn = 0;      // The picture's number.
    };

    // Keeps an object as it is now. False if there is no room.
    bool keep(Kept& kept, std::span<const std::byte> vertices, std::span<const std::byte> indices);
    void stopKeeping(Kept& kept);
    void sendChangedAttributes(const ProgramDraw& draw, std::span<const std::byte> vertices,
                               const Kept& kept, Placed& placed);
    void removeUnused();

    KeptArea vertices_;
    KeptArea indices_;
    std::unordered_map<Key, Kept, KeyHash> kept_;
    std::unordered_map<std::uint64_t, std::uint32_t> timesDrawn_; // Each object, in this picture.
    std::uint64_t picture_ = 0;
    std::uint32_t changingStart_ = 0;
    std::vector<std::byte> changingVertices_;
    std::vector<std::byte> changingIndices_;
};

} // namespace game_window

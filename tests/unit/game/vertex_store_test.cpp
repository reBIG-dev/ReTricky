// Checks what is kept on the graphics card and what is sent for each picture
// (vertex_store.h). A copy of the two buffers stands in for the card.

#include "vertex_store.h"

#include "simple_test.h"

#include <algorithm>
#include <cstring>

using game_window::ProgramDraw;
using game_window::ProgramDrawData;
using game_window::VertexStore;

namespace {

constexpr std::uint32_t kRoom = 4096;
constexpr std::uint32_t kChangingStart = kRoom + 256;
constexpr std::uint32_t kLowestVertex = 5;
constexpr std::uint32_t kFloats = 2; // The attribute type for floats.

struct Vertex {
    float position[3];
    float texture[2];
};

// One picture with one object of some vertices, numbered from kLowestVertex.
struct Picture {
    ProgramDrawData data;
    ProgramDraw draw;
};

Picture pictureOf(const std::vector<Vertex>& vertices, std::uint64_t object = 77) {
    Picture picture;
    picture.data.vertexData.resize(64); // Another draw's.
    picture.data.indices = {0, 0, 0};
    ProgramDraw& draw = picture.draw;
    draw.object = object;
    draw.firstVertexByte = 64;
    draw.vertexBytes = static_cast<std::uint32_t>(vertices.size() * sizeof(Vertex));
    draw.lowestVertex = kLowestVertex;
    draw.vertexCount = static_cast<std::uint32_t>(vertices.size());
    draw.firstIndex = 3;
    draw.indexCount = 3;
    const auto bytes = std::as_bytes(std::span(vertices));
    picture.data.vertexData.insert(picture.data.vertexData.end(), bytes.begin(), bytes.end());

    for (std::uint32_t corner = 0; corner < 3; ++corner) {
        picture.data.indices.push_back(kLowestVertex + corner);
    }

    const std::uint32_t vertexZero = 64 - kLowestVertex * std::uint32_t{sizeof(Vertex)};
    draw.attributes[0] = {vertexZero, sizeof(Vertex), kFloats, 3, {}};
    draw.attributes[9] = {vertexZero + 12, sizeof(Vertex), kFloats, 2, {}};
    return picture;
}

// The card's buffers.
struct Card {
    std::vector<std::byte> vertices = std::vector<std::byte>(4 * kRoom);
    std::vector<std::byte> indices = std::vector<std::byte>(4 * kRoom);
    std::size_t sent = 0; // For the last picture.

    void copy(std::vector<std::byte>& buffer, std::uint32_t start,
              std::span<const std::byte> bytes) {
        std::ranges::copy(bytes, buffer.begin() + start);
        sent += bytes.size();
    }

    VertexStore::Placed show(VertexStore& store, const Picture& picture) {
        store.startPicture(kChangingStart);
        const VertexStore::Placed placed = store.place(picture.draw, picture.data);
        sent = 0;
        for (const VertexStore::Piece& piece : store.newVertices()) {
            copy(vertices, piece.start, piece.bytes);
        }
        for (const VertexStore::Piece& piece : store.newIndices()) {
            copy(indices, piece.start, piece.bytes);
        }
        copy(vertices, kChangingStart, store.changingVertices());
        copy(indices, kRoom, store.changingIndices());
        return placed;
    }

    // Whether the card finds every number of the picture where it was told to
    // look.
    bool draws(const Picture& picture, const VertexStore::Placed& placed) const {
        const ProgramDraw& draw = picture.draw;
        if (std::memcmp(&indices[placed.firstIndex * 4], &picture.data.indices[draw.firstIndex],
                        draw.indexCount * 4) != 0) {
            return false;
        }

        for (const std::size_t input : {std::size_t{0}, std::size_t{9}}) {
            const ProgramDraw::Attribute& wanted = draw.attributes[input];
            const ProgramDraw::Attribute& found = placed.attributes[input];
            for (std::uint32_t i = 0; i < draw.vertexCount; ++i) {
                const std::uint32_t number = draw.lowestVertex + i;

                const std::uint32_t from = wanted.offset + number * wanted.stride;
                const std::uint32_t at = found.offset + number * found.stride;
                if (std::memcmp(&vertices[at], &picture.data.vertexData[from],
                                wanted.components * 4) != 0) {
                    return false;
                }
            }
        }

        return true;
    }
};

const std::vector<Vertex> kTriangle = {
    {{1, 2, 3}, {4, 5}}, {{6, 7, 8}, {9, 10}}, {{11, 12, 13}, {14, 15}}};

std::vector<Vertex> movedBy(float distance) {
    std::vector<Vertex> vertices = kTriangle;
    for (Vertex& vertex : vertices) {
        vertex.position[0] += distance;
    }
    return vertices;
}

// How often a picture is sent before it is kept.
constexpr int kTimesSent = 2;

void sendsWhatStaysTheSameOnlyAtFirst() {
    VertexStore store(kRoom, kRoom);
    Card card;
    const Picture picture = pictureOf(kTriangle);
    for (int i = 0; i < 2 * kTimesSent; ++i) {
        CHECK(card.draws(picture, card.show(store, picture)));
        CHECK_EQUAL(card.sent > 0, i < kTimesSent);
    }
}

void sendsOnlyTheAttributesThatChange() {
    VertexStore store(kRoom, kRoom);
    Card card;
    for (int i = 0; i < kTimesSent; ++i) {
        card.show(store, pictureOf(kTriangle));
    }
    const Picture moved = pictureOf(movedBy(1));
    CHECK(card.draws(moved, card.show(store, moved)));
    CHECK_EQUAL(card.sent, std::size_t{3 * 12}); // The positions.
}

void isRightThroughManyChanges() {
    VertexStore store(kRoom, kRoom);
    Card card;
    for (int i = 0; i < 3000; ++i) {
        // Moves for a while, stops, and now and then has another size.
        std::vector<Vertex> vertices = movedBy(static_cast<float>(i < 1000 ? i : 1000));
        if (i % 1500 > 900) {
            vertices.push_back({{20, 21, 22}, {23, 24}});
        }
        const Picture picture = pictureOf(vertices);
        CHECK(card.draws(picture, card.show(store, picture)));
    }
    CHECK_EQUAL(card.sent, std::size_t{0}); // It stopped changing long ago.
}

void worksWithoutRoom() {
    VertexStore store(kRoom, kRoom);
    Card card;
    // More objects than fit, drawn for long enough to be kept.
    for (std::uint64_t i = 0; i < 4000; ++i) {
        const Picture picture = pictureOf(kTriangle, i / 10);
        CHECK(card.draws(picture, card.show(store, picture)));
    }
}

// Objects come and go, as along a course: the places of those that went are
// used again, and nothing that is still drawn is sent once more.
void usesPlacesAgain() {
    VertexStore store(kRoom, kRoom);
    Card card;
    for (std::uint64_t object = 0; object < 200; ++object) {
        const Picture picture = pictureOf(kTriangle, object);
        for (int i = 0; i < 100; ++i) {
            CHECK(card.draws(picture, card.show(store, picture)));
            CHECK_EQUAL(card.sent > 0, i < kTimesSent);
        }
    }
}

void sendsAllAgainAfterForgetting() {
    VertexStore store(kRoom, kRoom);
    Card card;
    const Picture picture = pictureOf(kTriangle);
    for (int i = 0; i < kTimesSent; ++i) {
        card.show(store, picture);
    }
    store.forget();
    card = Card{};
    CHECK(card.draws(picture, card.show(store, picture)));
}

} // namespace

int main() {
    RUN_TEST(sendsWhatStaysTheSameOnlyAtFirst);
    RUN_TEST(sendsOnlyTheAttributesThatChange);
    RUN_TEST(isRightThroughManyChanges);
    RUN_TEST(worksWithoutRoom);
    RUN_TEST(usesPlacesAgain);
    RUN_TEST(sendsAllAgainAfterForgetting);
    return simple_test::finish();
}

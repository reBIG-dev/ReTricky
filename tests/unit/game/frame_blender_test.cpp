#include "frame_blender.h"

#include "simple_test.h"

#include <array>
#include <cmath>
#include <cstring>
#include <numbers>
#include <vector>

using game_window::Batch;
using game_window::Frame;
using game_window::FrameBlender;
using game_window::ProgramDraw;

namespace {

constexpr std::uint32_t kCorners = 3;
constexpr std::uint32_t kPositionBytes = 3 * sizeof(float);

const auto kInstructions = std::make_shared<const std::vector<std::uint32_t>>(4);
const auto kConstants = std::make_shared<const std::array<float, 192 * 4>>();

// Adds a triangle that starts at x, seen by a camera moved by cameraX.
void addTriangle(Frame& frame, float x, float cameraX, bool still) {
    ProgramDraw draw;
    draw.instructions = kInstructions;
    draw.constants = kConstants;
    draw.firstVertexByte = static_cast<std::uint32_t>(frame.programDrawData.vertexData.size());
    draw.vertexBytes = kCorners * kPositionBytes;
    draw.vertexCount = kCorners;
    draw.indexCount = kCorners;
    draw.still = still;
    draw.attributes[0] = {draw.firstVertexByte, kPositionBytes, 2, 3, {}};
    draw.attributes[11].value = {0.001f, 0, 0, cameraX};
    draw.attributes[12].value = {0, 0.001f, 0, 0};
    draw.attributes[13].value = {0, 0, 0.001f, 0};
    draw.attributes[14].value = {0, 0, 0, 1};

    const float corners[kCorners][3] = {{x, 0, 0}, {x + 1, 0, 0}, {x, 1, 0}};
    const auto* bytes = reinterpret_cast<const std::byte*>(corners);
    frame.programDrawData.vertexData.insert(frame.programDrawData.vertexData.end(), bytes,
                                            bytes + sizeof(corners));
    Batch batch;
    batch.kind = Batch::Kind::kProgram;
    batch.programDraw = static_cast<std::uint32_t>(frame.programDraws.size());
    frame.batches.push_back(batch);
    frame.programDraws.push_back(draw);
}

// A camera that looks along z, moved sideways by x. Its matrix, one row each.
std::array<std::array<float, 4>, 4> cameraAt(float x) {
    return {{{1, 0, 0, -x}, {0, 1, 0, 0}, {0, 0, 1, 100}, {0, 0, 1, 100}}};
}

// Scenery that stays where it is, seen by that camera.
void addScenery(Frame& frame, float cameraX) {
    for (int i = 0; i < 5; ++i) {
        addTriangle(frame, 10.0f * static_cast<float>(i), 0, false);
        for (std::size_t row = 0; row < 4; ++row) {
            frame.programDraws.back().attributes[11 + row].value = cameraAt(cameraX)[row];
        }
    }
}

// Adds someone in the crowd at x, whose place is in a matrix of their own
// rather than in the vertices.
void addPerson(Frame& frame, float x, float cameraX) {
    addTriangle(frame, 0, 0, false);
    ProgramDraw& draw = frame.programDraws.back();
    for (std::size_t row = 0; row < 4; ++row) {
        std::array<float, 4> numbers = cameraAt(cameraX)[row];
        numbers[3] += numbers[0] * x;
        std::vector<std::byte>& data = frame.programDrawData.vertexData;
        draw.attributes[11 + row] = {static_cast<std::uint32_t>(data.size()), 0, 2, 4, {}};
        const auto* bytes = reinterpret_cast<const std::byte*>(numbers.data());
        data.insert(data.end(), bytes, bytes + sizeof(numbers));
    }
}

// Where a person's middle is across the screen.
float personX(const Frame& frame, std::size_t draw) {
    std::array<float, 4> row;
    std::memcpy(row.data(),
                frame.programDrawData.vertexData.data() +
                    frame.programDraws[draw].attributes[11].offset,
                sizeof(row));
    return row[3];
}

float firstCornerX(const Frame& frame, std::size_t draw) {
    float x = 0;
    std::memcpy(&x,
                frame.programDrawData.vertexData.data() + frame.programDraws[draw].firstVertexByte,
                sizeof(x));
    return x;
}

} // namespace

void aMovedTriangleGoesHalfWay() {
    Frame before;
    Frame after;
    addTriangle(before, 10, 0, false);
    addTriangle(after, 20, 0, false);
    FrameBlender blender;
    std::vector<FrameBlender::Step> steps;
    blender.start(before, after, steps);
    CHECK(blender.movesAnything());
    CHECK_EQUAL(blender.statistics().found, 1u);
    blender.moveTo(0.5f);
    CHECK_EQUAL(firstCornerX(blender.picture(), 0), 15.0f);
    blender.moveTo(0.0f);
    CHECK_EQUAL(firstCornerX(blender.picture(), 0), 10.0f);
    blender.moveTo(1.0f);
    CHECK_EQUAL(firstCornerX(blender.picture(), 0), 20.0f);
}

void theCameraGoesHalfWay() {
    Frame before;
    Frame after;
    addTriangle(before, 10, 0, false);
    addTriangle(after, 10, 0.25f, false);
    FrameBlender blender;
    std::vector<FrameBlender::Step> steps;
    blender.start(before, after, steps);
    blender.moveTo(0.5f);
    CHECK_EQUAL(blender.picture().programDraws[0].attributes[11].value[3], 0.125f);
    CHECK_EQUAL(firstCornerX(blender.picture(), 0), 10.0f);
}

void menusAndTheHudStay() {
    Frame before;
    Frame after;
    addTriangle(before, 10, 0, true);
    addTriangle(after, 20, 0, true);
    FrameBlender blender;
    std::vector<FrameBlender::Step> steps;
    blender.start(before, after, steps);
    CHECK(!blender.movesAnything());
}

void aJumpOfTheViewHasNothingInBetween() {
    Frame before;
    Frame after;
    addTriangle(before, 10, 0, false);
    addTriangle(after, 10, 1.5f, false);
    FrameBlender blender;
    std::vector<FrameBlender::Step> steps;
    blender.start(before, after, steps);
    CHECK(blender.statistics().cut);
    CHECK(!blender.movesAnything());
}

// Scenery seen by a camera at a place, that looks along z, turned to the right by
// some degrees.
void addSceneryFrom(Frame& frame, float x, float z, float degrees) {
    const float turn = degrees * std::numbers::pi_v<float> / 180;
    const float across = std::cos(turn);
    const float ahead = std::sin(turn);
    addScenery(frame, 0);
    for (ProgramDraw& draw : frame.programDraws) {
        draw.attributes[11].value = {across, 0, -ahead, ahead * z - across * x};
        draw.attributes[13].value = {ahead, 0, across, -ahead * x - across * z};
        draw.attributes[14].value = draw.attributes[13].value;
    }
}

// True if nothing is shown between a camera at (0, -1000) that looks along z
// and one somewhere else.
bool isJump(float x, float z, float degrees) {
    Frame before;
    Frame after;
    addSceneryFrom(before, 0, -1000, 0);
    addSceneryFrom(after, x, z, degrees);
    FrameBlender blender;
    std::vector<FrameBlender::Step> steps;
    blender.start(before, after, steps);
    CHECK_EQUAL(blender.statistics().cut, !blender.movesAnything());
    return blender.statistics().cut;
}

// A replay often goes on to a camera from which the same things are in much
// the same place on the screen, or to one that sees none of them.
void anotherCameraHasNothingInBetween() {
    CHECK(isJump(0, -3000, 0));      // The same view from further away.
    CHECK(isJump(1000, -1000, -45)); // The same things from another side.
    CHECK(isJump(0, -1000, 180));    // The other way.
}

void aFastCameraIsNotAJump() {
    CHECK(!isJump(0, -750, 0));
    CHECK(!isJump(100, -900, 15));
}

void theCrowdStaysInItsPlace() {
    Frame before;
    Frame after;
    addScenery(before, 0);
    addScenery(after, 4);

    // The first person goes out of view and another one comes into view, far
    // away. The one in the middle is in both frames, and walks.
    addPerson(before, -300, 0);
    addPerson(before, 20, 0);
    addPerson(after, 22, 4);
    addPerson(after, 600, 4);
    FrameBlender blender;
    std::vector<FrameBlender::Step> steps;
    blender.start(before, after, steps);
    blender.moveTo(0.5f);
    CHECK_EQUAL(personX(blender.picture(), 5), 21.0f - 2.0f);
    CHECK_EQUAL(personX(blender.picture(), 6), 600.0f - 2.0f); // Only the camera moves.
    blender.moveTo(1.0f);
    CHECK_EQUAL(personX(blender.picture(), 6), 600.0f - 4.0f);
}

// The screen in the menu that shows a video of the course: it stays in its
// place among others like it, while its picture changes.
void aNewPictureOnTheSameShapeIsTheSameObject() {
    Frame before;
    Frame after;

    for (Frame* frame : {&before, &after}) {
        addTriangle(*frame, 10, 0, false);
        addTriangle(*frame, 50, 0, false);
        for (Batch& batch : frame->batches) {
            batch.settings.textures[0] = std::make_shared<game_window::TextureImage>();
        }
    }

    after.programDraws[0].object = 1; // Its vertices are kept elsewhere now.
    after.programDraws[1].object = 1;
    FrameBlender blender;
    std::vector<FrameBlender::Step> steps;
    blender.start(before, after, steps);
    CHECK_EQUAL(blender.statistics().found, 2u);
    CHECK_EQUAL(blender.statistics().followed, 0u);
    CHECK(!blender.movesAnything());
}

// Two patches of ground that share a corner are not one that moved.
void aShapeWithOneFarCornerIsAnotherObject() {
    Frame before;
    Frame after;
    addTriangle(before, 10, 0, false);
    addTriangle(after, 10, 0, false);
    const float farAway = 5000;
    std::memcpy(after.programDrawData.vertexData.data() + 2 * kPositionBytes, &farAway,
                sizeof(farAway));
    FrameBlender blender;
    std::vector<FrameBlender::Step> steps;
    blender.start(before, after, steps);
    CHECK_EQUAL(blender.statistics().found, 0u);
}

// A frame with some triangles, at these places. All of them look the same.
Frame frameWith(const std::vector<float>& places) {
    Frame frame;
    for (float x : places) {
        addTriangle(frame, x, 0, false);
    }
    return frame;
}

// A rider's two feet look the same, and at a high speed each of them comes
// closer to where the other one was than to where it was itself.
void twoFeetAreNotMixedUp() {
    FrameBlender blender;
    std::vector<FrameBlender::Step> steps;
    float x = 0;
    for (float speed = 10; speed <= 240; speed += 10) {
        blender.start(frameWith({x, x + 45}), frameWith({x + speed, x + speed + 45}), steps);
        blender.moveTo(0);
        CHECK_EQUAL(firstCornerX(blender.picture(), 0), x);
        CHECK_EQUAL(firstCornerX(blender.picture(), 1), x + 45);
        x += speed;
    }
}

// A tree goes out of view and another one, close by, comes into view.
void sceneryDoesNotMoveToItsNeighbour() {
    FrameBlender blender;
    std::vector<FrameBlender::Step> steps;
    blender.start(frameWith({0, 60}), frameWith({0, 60}), steps);
    blender.start(frameWith({0, 60}), frameWith({60, 120}), steps);
    blender.moveTo(0);
    CHECK_EQUAL(firstCornerX(blender.picture(), 0), 60.0f);
    CHECK_EQUAL(firstCornerX(blender.picture(), 1), 120.0f);
}

// From further away a rider is drawn with simpler shapes. The new shape
// carries on where the old one was going.
void aSimplerShapeMovesOnLikeTheOneBefore() {
    FrameBlender blender;
    std::vector<FrameBlender::Step> steps;
    // The triangles at 5000 are scenery.
    blender.start(frameWith({0, 5000}), frameWith({30, 5000}), steps);
    Frame simpler = frameWith({65, 5000});
    simpler.programDraws[0].indexCount = 6;
    blender.start(frameWith({30, 5000}), simpler, steps);
    CHECK_EQUAL(blender.statistics().followed, 1u);
    blender.moveTo(0);
    CHECK_EQUAL(firstCornerX(blender.picture(), 0), 35.0f);
}

// In a paused game nothing moves, but the riders are no scenery.
void aRiderGoesOnAfterAPause() {
    FrameBlender blender;
    std::vector<FrameBlender::Step> steps;
    blender.start(frameWith({0}), frameWith({90}), steps);
    blender.start(frameWith({90}), frameWith({90}), steps);
    CHECK(!blender.movesAnything());
    blender.start(frameWith({90}), frameWith({180}), steps);
    blender.moveTo(0);
    CHECK_EQUAL(firstCornerX(blender.picture(), 0), 90.0f);
}

// A strip with two vertices to each of these places, the newest place first:
// a track in the snow, or the streak behind a board.
Frame trailWith(const std::vector<float>& places, bool streak) {
    Frame frame;
    addTriangle(frame, 0, 0, false);
    std::vector<std::byte>& data = frame.programDrawData.vertexData;
    data.clear();

    for (float x : places) {
        const float sides[2][3] = {{x, 0, 0}, {x, 30, 0}};
        const auto* bytes = reinterpret_cast<const std::byte*>(sides);
        data.insert(data.end(), bytes, bytes + sizeof(sides));
    }

    ProgramDraw& draw = frame.programDraws[0];
    draw.trail = true;
    draw.vertexCount = static_cast<std::uint32_t>(2 * places.size());
    draw.vertexBytes = static_cast<std::uint32_t>(data.size());
    if (!streak) {
        draw.attributes[2] = {0, kPositionBytes, 2, 2, {}}; // A place in the picture.
    }

    return frame;
}

void checkTrail(const Frame& frame, const std::vector<float>& places) {
    for (std::size_t vertex = 0; vertex < 2 * places.size(); ++vertex) {
        float x = 0;
        std::memcpy(&x, frame.programDrawData.vertexData.data() + vertex * kPositionBytes,
                    sizeof(x));
        CHECK_EQUAL(x, places[vertex / 2]);
    }
}

// The board leaves a new place in its track. The rest lies in the snow.
void onlyTheNewEndOfATrackMoves() {
    FrameBlender blender;
    std::vector<FrameBlender::Step> steps;
    const Frame before = trailWith({290, 200, 100, 0}, false);
    blender.start(before, trailWith({390, 300, 200, 100, 0}, false), steps);
    CHECK_EQUAL(blender.statistics().found, 1u);
    blender.moveTo(0);
    checkTrail(blender.picture(), {290, 290, 200, 100, 0});
    blender.moveTo(0.5f);
    checkTrail(blender.picture(), {340, 295, 200, 100, 0});
    blender.moveTo(1);
    checkTrail(blender.picture(), {390, 300, 200, 100, 0});
}

// A streak is always as long, and fades from its first place to its last.
void allOfAStreakFollowsTheBoard() {
    FrameBlender blender;
    std::vector<FrameBlender::Step> steps;
    blender.start(trailWith({300, 200, 100, 0}, true), trailWith({400, 300, 200, 100}, true),
                  steps);
    blender.moveTo(0);
    checkTrail(blender.picture(), {300, 200, 100, 0});
    blender.moveTo(0.5f);
    checkTrail(blender.picture(), {350, 250, 150, 50});
}

// Another track, far away, is not where this one was.
void aNewTrackStaysWhereItIs() {
    FrameBlender blender;
    std::vector<FrameBlender::Step> steps;
    blender.start(trailWith({200, 100, 0}, false), trailWith({5200, 5100, 5000}, false), steps);
    blender.moveTo(0);
    checkTrail(blender.picture(), {5200, 5100, 5000});
}

// Puffs of spray: four corners in one place each, and a size. The camera is in
// inputs 7 to 9.
struct Puff {
    float x;
    float size;
};
Frame puffsWith(const std::vector<Puff>& puffs, float cameraX) {
    Frame frame;

    for (const Puff& puff : puffs) {
        addTriangle(frame, puff.x, 0, false);
        std::vector<std::byte>& data = frame.programDrawData.vertexData;
        ProgramDraw& draw = frame.programDraws.back();
        const std::size_t start = data.size();

        for (float side : {-1.0f, 1.0f, -1.0f, 1.0f}) {
            const float corner[] = {puff.x, 0, 0, side * puff.size, 0};
            const auto* bytes = reinterpret_cast<const std::byte*>(corner);
            data.insert(data.end(), bytes, bytes + sizeof(corner));
        }

        draw.trail = true;
        draw.vertexCount = 4;
        draw.lowestVertex = 0;
        draw.firstVertexByte = static_cast<std::uint32_t>(start);
        draw.vertexBytes = static_cast<std::uint32_t>(data.size() - start);
        constexpr std::uint32_t kStride = 5 * sizeof(float);
        draw.attributes[0] = {draw.firstVertexByte, kStride, 2, 3, {}};
        draw.attributes[2] = {draw.firstVertexByte + kPositionBytes, kStride, 2, 2, {}};
        draw.attributes[7].value = {1, 0, 0, -cameraX};
    }

    return frame;
}

float puffX(const Frame& frame, std::size_t draw) {
    float x = 0;
    std::memcpy(&x,
                frame.programDrawData.vertexData.data() + frame.programDraws[draw].firstVertexByte,
                sizeof(x));
    return x;
}

// Without this it is seen from the next frame's camera, and jumps.
void aNewPuffIsSeenFromTheSameCamera() {
    FrameBlender blender;
    std::vector<FrameBlender::Step> steps;
    blender.start(puffsWith({{0, 80}}, 0), puffsWith({{0, 80}, {900, 10}}, 40), steps);
    CHECK_EQUAL(blender.statistics().found, 1u);
    blender.moveTo(0.5f);
    CHECK_EQUAL(blender.picture().programDraws[0].attributes[7].value[3], -20.0f);
    CHECK_EQUAL(blender.picture().programDraws[1].attributes[7].value[3], -20.0f);
    CHECK_EQUAL(puffX(blender.picture(), 1), 900.0f);
}

// One puff fades away while another begins close by.
void aNewPuffDoesNotTakeThePlaceOfAnOldOne() {
    FrameBlender blender;
    std::vector<FrameBlender::Step> steps;
    blender.start(puffsWith({{0, 80}, {10, 40}}, 0), puffsWith({{4, 43}, {6, 83}, {60, 80}}, 0),
                  steps);
    CHECK_EQUAL(blender.statistics().found, 2u);
    blender.moveTo(0);
    CHECK_EQUAL(puffX(blender.picture(), 0), 10.0f);
    CHECK_EQUAL(puffX(blender.picture(), 1), 0.0f);
    CHECK_EQUAL(puffX(blender.picture(), 2), 60.0f);
}

// Points without places of their own, as the falling snow is drawn: all blocks
// share a list of random numbers and are given a place each.
Frame snowAt(const std::vector<float>& places) {
    Frame frame;
    for (float x : places) {
        addTriangle(frame, 0, 0, false);
        ProgramDraw& draw = frame.programDraws.back();
        draw.points = true;
        draw.object = 1;
        draw.attributes[0] = {draw.firstVertexByte, 0, 2, 1, {}};
        draw.attributes[1].value = {x, 0, 0, 1};
    }
    return frame;
}

float placeOf(const FrameBlender& blender, std::size_t draw) {
    return blender.picture().programDraws[draw].attributes[1].value[0];
}

// As the view moves on, the first block goes and a new one comes at the end.
void blocksOfSnowAreNotMixedUp() {
    FrameBlender blender;
    std::vector<FrameBlender::Step> steps;
    blender.start(snowAt({0, 350, 700}), snowAt({360, 710, 1060}), steps);
    blender.moveTo(0);
    CHECK_EQUAL(placeOf(blender, 0), 350.0f);
    CHECK_EQUAL(placeOf(blender, 1), 700.0f);
    CHECK_EQUAL(placeOf(blender, 2), 1060.0f);
}

constexpr std::size_t kAge = (96 + 21) * 4; // Constant 21.

struct Burst {
    float place = 0;
    float speed = 0;
    float age = 0;         // Of its first particle.
    int firstParticle = 0; // Where in the list of random numbers it starts.
};

// Adds a burst of 10 particles, each a second younger than the one before.
void addBurst(Frame& frame, const Burst& burst) {
    constexpr std::uint32_t kParticles = 10;
    addTriangle(frame, 0, 0, false);
    ProgramDraw& draw = frame.programDraws.back();
    draw.points = true;
    draw.object = 100 + static_cast<std::uint64_t>(burst.firstParticle);
    draw.vertexCount = kParticles;
    auto constants = std::make_shared<std::array<float, 192 * 4>>();
    (*constants)[kAge] = burst.age;
    (*constants)[kAge + 1] = 255.0f;
    draw.constants = constants;

    std::vector<std::byte>& data = frame.programDrawData.vertexData;
    draw.firstVertexByte = static_cast<std::uint32_t>(data.size());

    // Each particle has four random numbers, three of them shared with the next.
    for (std::uint32_t i = 0; i < kParticles + 3; ++i) {
        const float random = 0.37f * static_cast<float>(burst.firstParticle + static_cast<int>(i));
        const auto* bytes = reinterpret_cast<const std::byte*>(&random);
        data.insert(data.end(), bytes, bytes + sizeof(random));
    }

    const auto numbers = static_cast<std::uint32_t>(data.size());
    for (std::uint32_t i = 0; i < kParticles; ++i) {
        data.push_back(static_cast<std::byte>(i));
    }

    draw.vertexBytes = static_cast<std::uint32_t>(data.size()) - draw.firstVertexByte;
    draw.attributes[0] = {};
    draw.attributes[1].value = {burst.place, 0, 0, 1};
    draw.attributes[2].value = {burst.speed, 0, 0, 0};
    draw.attributes[4] = {draw.firstVertexByte, sizeof(float), 2, 4, {}};
    draw.attributes[7] = {numbers, 1, 4, 1, {}};
}

Frame burstsAt(const std::vector<Burst>& bursts) {
    Frame frame;
    for (const Burst& burst : bursts) {
        addBurst(frame, burst);
    }
    return frame;
}

float ageOf(const FrameBlender& blender, std::size_t draw) {
    return (*blender.picture().programDraws[draw].constants)[kAge];
}

// Particles that fly from one place one time after another.
void aNewBurstIsNotTheOldOne() {
    FrameBlender blender;
    std::vector<FrameBlender::Step> steps;
    blender.start(burstsAt({{500, 30, 2}}), burstsAt({{500, 30, 3}}), steps);
    blender.moveTo(0);
    CHECK_EQUAL(ageOf(blender, 0), 2.0f);
    blender.start(burstsAt({{500, 30, 3}}), burstsAt({{500, 30, 0.5f}}), steps);
    blender.moveTo(0);
    CHECK_EQUAL(ageOf(blender, 0), 0.5f);
    blender.start(burstsAt({{500, 30, 3}}), burstsAt({{500, 80, 4}}), steps);
    blender.moveTo(0);
    CHECK_EQUAL(ageOf(blender, 0), 4.0f);
}

// A burst that ends beside one that begins.
void aNewBurstDoesNotTakeThePlaceOfAnotherNearIt() {
    FrameBlender blender;
    std::vector<FrameBlender::Step> steps;
    blender.start(burstsAt({{500, 30, 3}}), burstsAt({{560, 30, 4}}), steps);
    blender.moveTo(0);
    CHECK_EQUAL(blender.statistics().found, 0u);
    CHECK_EQUAL(placeOf(blender, 0), 560.0f);
    CHECK_EQUAL(ageOf(blender, 0), 4.0f);
}

// Smoke: its two oldest particles went, so the one that is first now was the
// third before, two seconds younger than the first.
void smokeThatNeverEndsKeepsMoving() {
    FrameBlender blender;
    std::vector<FrameBlender::Step> steps;
    blender.start(burstsAt({{500, 30, 9, 20}}), burstsAt({{500, 30, 8, 22}}), steps);
    CHECK_EQUAL(blender.statistics().found, 1u);
    blender.moveTo(0);
    CHECK(std::abs(ageOf(blender, 0) - 7.0f) < 0.001f);
    blender.moveTo(0.5f);
    CHECK(std::abs(ageOf(blender, 0) - 7.5f) < 0.001f);
    blender.moveTo(1);
    CHECK_EQUAL(ageOf(blender, 0), 8.0f);
}

// What is new moves with the camera, but keeps its own numbers.
void aNewBurstTakesNothingFromOtherDraws() {
    FrameBlender blender;
    std::vector<FrameBlender::Step> steps;
    const Frame before = burstsAt({{0, 0, 5}});
    Frame after = burstsAt({{0, 0, 6}, {9000, 0, 40}});
    for (ProgramDraw& draw : after.programDraws) {
        draw.attributes[11].value[3] = 0.25f;
    }
    blender.start(before, after, steps);
    blender.moveTo(0);
    CHECK_EQUAL(ageOf(blender, 0), 5.0f);
    CHECK_EQUAL(ageOf(blender, 1), 40.0f);
    CHECK_EQUAL(placeOf(blender, 1), 9000.0f);
    CHECK_EQUAL(blender.picture().programDraws[1].attributes[11].value[3], 0.0f);
}

// Clouds of mist, which all have one shape. Each is given a place and a size.
Frame mistAt(const std::vector<float>& places) {
    Frame frame;
    for (float x : places) {
        addTriangle(frame, 0, 0, false);
        ProgramDraw& draw = frame.programDraws.back();
        draw.mist = true;
        draw.object = 1;
        draw.attributes[4].value = {x / 10, x / 10, x / 10, 0};
        draw.attributes[5].value = {x, 0, 0, 1};
    }
    return frame;
}

// One cloud goes out of view and another comes into it.
void cloudsOfMistDoNotTakeEachOthersPlaces() {
    const std::vector<float> places = {900, 300, 500};
    FrameBlender blender;
    std::vector<FrameBlender::Step> steps;
    blender.start(mistAt({100, 300, 500}), mistAt(places), steps);
    CHECK_EQUAL(blender.statistics().found, 2u);
    blender.moveTo(0.5f);
    for (std::size_t i = 0; i < places.size(); ++i) {
        const ProgramDraw& cloud = blender.picture().programDraws[i];
        CHECK_EQUAL(cloud.attributes[5].value[0], places[i]);
        CHECK_EQUAL(cloud.attributes[4].value[0], places[i] / 10);
    }
}

int main() {
    RUN_TEST(aMovedTriangleGoesHalfWay);
    RUN_TEST(theCameraGoesHalfWay);
    RUN_TEST(menusAndTheHudStay);
    RUN_TEST(aJumpOfTheViewHasNothingInBetween);
    RUN_TEST(anotherCameraHasNothingInBetween);
    RUN_TEST(aFastCameraIsNotAJump);
    RUN_TEST(theCrowdStaysInItsPlace);
    RUN_TEST(aNewPictureOnTheSameShapeIsTheSameObject);
    RUN_TEST(aShapeWithOneFarCornerIsAnotherObject);
    RUN_TEST(twoFeetAreNotMixedUp);
    RUN_TEST(sceneryDoesNotMoveToItsNeighbour);
    RUN_TEST(aSimplerShapeMovesOnLikeTheOneBefore);
    RUN_TEST(aRiderGoesOnAfterAPause);
    RUN_TEST(onlyTheNewEndOfATrackMoves);
    RUN_TEST(allOfAStreakFollowsTheBoard);
    RUN_TEST(aNewTrackStaysWhereItIs);
    RUN_TEST(aNewPuffIsSeenFromTheSameCamera);
    RUN_TEST(aNewPuffDoesNotTakeThePlaceOfAnOldOne);
    RUN_TEST(blocksOfSnowAreNotMixedUp);
    RUN_TEST(aNewBurstIsNotTheOldOne);
    RUN_TEST(aNewBurstTakesNothingFromOtherDraws);
    RUN_TEST(aNewBurstDoesNotTakeThePlaceOfAnotherNearIt);
    RUN_TEST(smokeThatNeverEndsKeepsMoving);
    RUN_TEST(cloudsOfMistDoNotTakeEachOthersPlaces);
    return simple_test::finish();
}

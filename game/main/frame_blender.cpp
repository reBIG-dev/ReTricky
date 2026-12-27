// See frame_blender.h.

#include "frame_blender.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <limits>
#include <numbers>
#include <optional>
#include <tuple>
#include <unordered_set>

namespace game_window {

namespace {

constexpr std::uint32_t kFloatNumbers = 2; // Direct3D's numbers for these types.
constexpr std::uint32_t kByteNumbers = 4;  // 0 to 255, which stand for 0 to 1.
constexpr std::uint32_t kFloatBytes = sizeof(float);

// The inputs in which the game gives its programs the matrix that takes the
// world to the screen, one row each. A point's distance in front of the
// camera is its product with the last row.
constexpr std::size_t kMatrixRows[] = {11, 12, 13, 14};
// Puffs of spray are turned to face the camera, so their program gets it in two
// steps: the world as the camera sees it in inputs 7, 8, 9 and 15, and in the
// four above only how that goes to the screen. Other programs get the distance
// in 9 again, for the fog.
constexpr std::size_t kCameraInputs[] = {7, 8, 9, 11, 12, 13, 14, 15};

// How far things move in one frame at most, in the game's units (a
// centimetre). A draw further away is another object.
//
// A rider at the game's own full speed moves about 100, and up to 250 with
// broken stats or in a long fall.
constexpr float kFurthestMove = 400.0f;

// How far an object can be from where its last move would have taken it. Also
// used for objects with bones, such as the crowd, which hardly move.
constexpr float kFurthestFromExpected = 100.0f;

// How much further than the whole object one of its vertices can move: the
// tip of a board in a fast spin.
constexpr float kFurthestTurn = 150.0f;

// What has always stood in its place is scenery. If something like it is
// further away than this, that is another copy of it.
constexpr float kFurthestFirstMove = 20.0f;

// Between two frames the older points of a track in the snow hardly move, and
// a puff of spray not much further than this. Riders leave dozens of puffs close
// together, so one further away is another puff.
constexpr float kFurthestStripMove = 20.0f;
constexpr float kFurthestPuffMove = 25.0f;

// The falling snow is drawn in blocks this far apart; a block moves only a few
// units a frame.
constexpr float kSnowBlockSize = 350.0f;

// How far the camera moves and turns in one frame at most. In 35,000 frames of
// races and replays it was 184 units and 18 degrees; anything more is a jump.
constexpr float kFurthestCameraMove = 400.0f;
constexpr float kFurthestCameraTurn = 20.0f; // Degrees.

// Draws whose middles are closer together than this can be parts of one rider.
constexpr float kAsLargeAsARider = 300.0f;

using Position = std::array<float, 3>;
using Step = FrameBlender::Step;
using Placement = FrameBlender::Placement;

// Combines numbers into one, for finding draws that are alike.
class Hash {
  public:
    void add(std::uint64_t value) {
        value_ = (value_ ^ value) * 0x100000001B3u; // As in the FNV hash.
        value_ ^= value_ >> 32;
    }
    void add(const void* address) {
        add(static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(address)));
    }
    std::uint64_t value() const {
        return value_;
    }

  private:
    std::uint64_t value_ = 0xCBF29CE484222325u;
};

const std::byte* vertexData(const Frame& frame, std::uint32_t offset) {
    return frame.programDrawData.vertexData.data() + offset;
}

bool sameVertices(const Frame& before, const ProgramDraw& was, const Frame& after,
                  const ProgramDraw& is) {
    return was.vertexBytes == is.vertexBytes &&
           std::memcmp(vertexData(before, was.firstVertexByte),
                       vertexData(after, is.firstVertexByte), is.vertexBytes) == 0;
}

// Where an attribute of a draw's first vertex is in the frame's vertex data.
// (Its offset is for vertex number 0, which may lie before the data, even
// below 0; the sum wraps round to the right place.)
std::uint32_t firstOffset(const ProgramDraw& draw, const ProgramDraw::Attribute& attribute) {
    return attribute.offset + attribute.stride * draw.lowestVertex;
}

// The attribute with the vertices' positions, or null if the draw has none
// (each vertex of falling snow is worked out from random numbers instead).
const ProgramDraw::Attribute* positionsOf(const ProgramDraw& draw) {
    const ProgramDraw::Attribute& first = draw.attributes[0];
    const bool positions = first.type == kFloatNumbers && first.components >= 3 &&
                           first.stride >= first.components * kFloatBytes;
    return positions ? &first : nullptr;
}

Position positionAt(const Frame& frame, const ProgramDraw& draw,
                    const ProgramDraw::Attribute& positions, std::uint32_t vertex) {
    Position position;
    std::memcpy(position.data(),
                vertexData(frame, firstOffset(draw, positions) + positions.stride * vertex),
                sizeof(position));
    return position;
}

float distanceBetween(const Position& a, const Position& b) {
    return std::hypot(a[0] - b[0], a[1] - b[1], a[2] - b[2]);
}

Position operator-(const Position& a, const Position& b) {
    return {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
}

Position operator+(const Position& a, const Position& b) {
    return {a[0] + b[0], a[1] + b[1], a[2] + b[2]};
}

// The middle of a draw's vertices, or nothing if it has no positions.
std::optional<Position> middleOf(const Frame& frame, const ProgramDraw& draw) {
    const ProgramDraw::Attribute* positions = positionsOf(draw);
    if (positions == nullptr || draw.vertexCount == 0) {
        return std::nullopt;
    }

    Position middle = {};
    for (std::uint32_t vertex = 0; vertex < draw.vertexCount; ++vertex) {
        const Position position = positionAt(frame, draw, *positions, vertex);
        for (std::size_t axis = 0; axis < middle.size(); ++axis) {
            middle[axis] += position[axis];
        }
    }

    for (float& sum : middle) {
        sum /= static_cast<float>(draw.vertexCount);
    }

    return middle;
}

// True if all of a draw's vertices share some attributes (a stride of 0). For
// a rider's body these are the matrices that place its bones, while the
// vertices themselves never change.
bool hasBones(const ProgramDraw& draw) {
    return std::ranges::any_of(draw.attributes, [](const ProgramDraw::Attribute& attribute) {
        return attribute.components != 0 && attribute.stride == 0;
    });
}

// One row of the matrix that takes an object with bones to the screen, or
// nothing if the draw keeps it some other way.
std::optional<std::array<float, 4>> boneRow(const Frame& frame, const ProgramDraw& draw,
                                            std::size_t row) {
    const ProgramDraw::Attribute& attribute = draw.attributes[row];
    if (attribute.components != 4 || attribute.stride != 0 || attribute.type != kFloatNumbers) {
        return std::nullopt;
    }
    std::array<float, 4> numbers;
    std::memcpy(numbers.data(), vertexData(frame, attribute.offset), sizeof(numbers));
    return numbers;
}

// Works out where in the world an object with bones is. Its matrix takes it
// straight to the screen; undoing the camera's, which the scenery is drawn
// with, leaves its place. Nothing if that cannot be done.
std::optional<Placement> placementOf(const Frame& frame, const ProgramDraw& draw,
                                     const ProgramDraw& camera) {
    // The rows for across, up and distance: enough to undo the camera's.
    constexpr std::size_t kRows[] = {kMatrixRows[0], kMatrixRows[1], kMatrixRows[3]};

    double m[3][3];
    double right[3][4];
    for (std::size_t i = 0; i < 3; ++i) {
        const auto numbers = boneRow(frame, draw, kRows[i]);
        if (!numbers) {
            return std::nullopt;
        }

        const std::array<float, 4>& view = camera.attributes[kRows[i]].value;
        for (std::size_t column = 0; column < 4; ++column) {
            right[i][column] = (*numbers)[column];
        }

        right[i][3] -= view[3];
        for (std::size_t column = 0; column < 3; ++column) {
            m[i][column] = view[column];
        }
    }

    auto cofactor = [&](std::size_t row, std::size_t column) {
        const std::size_t r1 = (row + 1) % 3;
        const std::size_t r2 = (row + 2) % 3;
        const std::size_t c1 = (column + 1) % 3;
        const std::size_t c2 = (column + 2) % 3;
        return m[r1][c1] * m[r2][c2] - m[r1][c2] * m[r2][c1];
    };

    const double determinant =
        m[0][0] * cofactor(0, 0) + m[0][1] * cofactor(0, 1) + m[0][2] * cofactor(0, 2);
    if (std::abs(determinant) < 1e-9) {
        return std::nullopt;
    }

    Placement placement;
    for (std::size_t axis = 0; axis < 3; ++axis) {
        for (std::size_t column = 0; column < 4; ++column) {
            double sum = 0;
            for (std::size_t i = 0; i < 3; ++i) {
                sum += cofactor(i, axis) * right[i][column];
            }

            placement[axis][column] = static_cast<float>(sum / determinant);
        }
    }

    return placement;
}

// True if all of a draw's vertices are where they were in the frame before.
bool samePlaces(const Frame& before, const ProgramDraw& was, const Frame& after,
                const ProgramDraw& is) {
    const ProgramDraw::Attribute* then = positionsOf(was);
    const ProgramDraw::Attribute* now = positionsOf(is);
    if (then == nullptr || now == nullptr || was.vertexCount != is.vertexCount) {
        return false;
    }
    for (std::uint32_t vertex = 0; vertex < is.vertexCount; ++vertex) {
        if (positionAt(before, was, *then, vertex) != positionAt(after, is, *now, vertex)) {
            return false;
        }
    }
    return true;
}

// How far an object moved and turned between two placements, or infinity if
// that is too far for one frame: then they are two objects.
float distanceBetween(const Placement& a, const Placement& b) {
    float turned = 0;
    std::array<float, 3> moved;
    for (std::size_t axis = 0; axis < 3; ++axis) {
        for (std::size_t column = 0; column < 3; ++column) {
            turned += std::abs(a[axis][column] - b[axis][column]);
        }
        moved[axis] = a[axis][3] - b[axis][3];
    }
    const float distance = std::hypot(moved[0], moved[1], moved[2]);
    return distance <= kFurthestFromExpected ? distance + turned
                                             : std::numeric_limits<float>::infinity();
}

// How unlikely it is that two draws of the same kind are the same object a
// frame later, or infinity if they cannot be: how far it is from where it was
// expected, plus how much its shape changed. A rider's two feet are alike and
// closer together than the rider moves in a frame, so the distance alone does
// not tell them apart. earlier says how the first of the draws moved before,
// or is null if that is not known; expected is how far it should have moved.
float unlikeness(const Frame& before, const ProgramDraw& was, const Frame& after,
                 const ProgramDraw& is, const Step* earlier, const Position& expected) {
    constexpr float kCannotBe = std::numeric_limits<float>::infinity();
    const ProgramDraw::Attribute* then = positionsOf(was);
    const ProgramDraw::Attribute* now = positionsOf(is);
    if (then == nullptr || now == nullptr) {
        // Without positions only the very same vertices will do.
        return sameVertices(before, was, after, is) ? 0 : kCannotBe;
    }

    // The first vertex rules out most.
    const float furthest =
        earlier != nullptr && !earlier->hasMoved ? kFurthestFirstMove : kFurthestMove;
    const float furthestTurn = std::min(furthest, kFurthestTurn);
    auto moveOf = [&](std::uint32_t vertex) {
        return positionAt(after, is, *now, vertex) - positionAt(before, was, *then, vertex);
    };

    const auto lengthOf = [](const Position& move) {
        return std::hypot(move[0], move[1], move[2]);
    };

    if (!(lengthOf(moveOf(0)) <= furthest + furthestTurn)) {
        return kCannotBe;
    }

    const std::optional<Position> middleThen = middleOf(before, was);
    const std::optional<Position> middleNow = middleOf(after, is);
    if (!middleThen || !middleNow) {
        return kCannotBe;
    }

    const Position move = *middleNow - *middleThen;
    const float fromExpected = distanceBetween(move, expected);

    // A rider can also stop at once, at a wall.
    if (!(lengthOf(move) <= furthest) ||
        (earlier != nullptr && !(fromExpected <= kFurthestFromExpected) &&
         !(lengthOf(move) <= kFurthestFromExpected))) {
        return kCannotBe;
    }

    float turned = 0;
    for (std::uint32_t vertex = 0; vertex < is.vertexCount; ++vertex) {
        const float further = distanceBetween(moveOf(vertex), move);
        if (!(further <= furthestTurn)) {
            return kCannotBe;
        }

        turned = std::max(turned, further);
    }

    return fromExpected + turned;
}

// A track in the snow, or the streak behind a spinning board, is a strip with
// two vertices to a point, the newest point first. As it grows, new points come
// in at the start and all others move up. Returns the place in the strip before
// of a vertex of the strip now, if that has this many new vertices. New points
// come out of the one that was first.
std::uint32_t vertexBefore(std::uint32_t vertex, std::uint32_t newVertices) {
    return vertex < newVertices + 2 ? vertex % 2 : vertex - newVertices;
}

// How one draw of the game's picture function became another.
struct Growth {
    float distance = std::numeric_limits<float>::infinity(); // How well they fit.
    std::uint32_t newVertices = 0;
};

// How large a puff of spray is, or 0 for a picture that lies in the world. All
// corners of a puff have the same position, and input 2 holds how far each is
// from there on the screen.
float puffSize(const Frame& frame, const ProgramDraw& draw) {
    const ProgramDraw::Attribute& positions = *positionsOf(draw);
    const ProgramDraw::Attribute& corners = draw.attributes[2];
    if (corners.type != kFloatNumbers || corners.components < 2 ||
        positionAt(frame, draw, positions, 0) !=
            positionAt(frame, draw, positions, draw.vertexCount - 1)) {
        return 0;
    }
    float across = 0;
    std::memcpy(&across, vertexData(frame, firstOffset(draw, corners)), sizeof(across));
    return std::abs(across);
}

// Compares two such draws: puffs of spray corner by corner and by their size,
// strips by the points after the first one, which stay where they are.
Growth growthBetween(const Frame& before, const ProgramDraw& was, const Frame& after,
                     const ProgramDraw& is) {
    constexpr std::uint32_t kPuffCorners = 4;
    constexpr std::uint32_t kMostNew = 4;
    constexpr std::uint32_t kEnough = 8; // Vertices to compare.
    const ProgramDraw::Attribute* then = positionsOf(was);
    const ProgramDraw::Attribute* now = positionsOf(is);
    Growth best;

    if (then == nullptr || now == nullptr) {
        return best;
    }

    const bool puff = is.vertexCount == kPuffCorners && was.vertexCount == kPuffCorners;
    const std::uint32_t first = puff ? 0 : 2;
    for (std::uint32_t added = 0; added <= (puff ? 0 : kMostNew); added += 2) {
        float sum = 0;
        std::uint32_t compared = 0;
        for (std::uint32_t vertex = first;
             compared < kEnough && vertex < was.vertexCount && vertex + added < is.vertexCount;
             ++vertex, ++compared) {
            sum += distanceBetween(positionAt(before, was, *then, vertex),
                                   positionAt(after, is, *now, vertex + added));
        }

        float distance = sum / static_cast<float>(compared);
        if (puff) {
            distance += std::abs(puffSize(after, is) - puffSize(before, was));
        }

        if (compared > 0 && distance <= (puff ? kFurthestPuffMove : kFurthestStripMove) &&
            distance < best.distance) {
            best = {distance, added};
        }
    }

    return best;
}

// The streak behind a spinning board has no picture, unlike a track. It fades
// by the place in the strip, so the whole strip follows the board.
bool isStreak(const ProgramDraw& draw) {
    constexpr std::size_t kPicturePlace = 2; // The program's input.
    return draw.attributes[kPicturePlace].components == 0;
}

// Inputs of the programs for falling snow and for bursts of particles.
constexpr std::size_t kPointsPlace = 1;
constexpr std::size_t kBurstSpeed = 2;
constexpr std::size_t kBurstRandom = 4; // The first of each particle's random numbers.
constexpr std::size_t kBurstNumber = 7; // Each particle's place in the burst, from 0.
// Constant 21: how old a burst's first particle is in seconds, then how much
// younger particle number 255 is.
constexpr std::size_t kBurstAge = (96 + 21) * 4;

// How far a block of falling snow moved, or infinity if these are two different
// ones. They cannot be told apart by their vertices: all blocks share a few
// lists of random numbers. What differs is the place they are given.
float snowMove(const ProgramDraw& was, const ProgramDraw& is) {
    const std::array<float, 4>& then = was.attributes[kPointsPlace].value;
    const std::array<float, 4>& now = is.attributes[kPointsPlace].value;
    const float distance = std::hypot(now[0] - then[0], now[1] - then[1], now[2] - then[2]);
    return distance < kSnowBlockSize / 2 ? distance : std::numeric_limits<float>::infinity();
}

// True for a burst of particles, such as smoke, flames and fireworks. Unlike
// flakes of falling snow, its particles are numbered.
bool isBurst(const ProgramDraw& draw) {
    return draw.points && draw.vertexCount > 0 && draw.attributes[kBurstNumber].components == 1 &&
           draw.attributes[kBurstNumber].type == kByteNumbers &&
           draw.attributes[kBurstRandom].components == 4 &&
           draw.attributes[kBurstRandom].type == kFloatNumbers;
}

// How much younger one of a burst's particles is than the first.
float secondsBehind(const Frame& frame, const ProgramDraw& draw, std::uint32_t particle) {
    const ProgramDraw::Attribute& numbers = draw.attributes[kBurstNumber];
    const auto number = std::to_integer<std::uint8_t>(
        *vertexData(frame, firstOffset(draw, numbers) + numbers.stride * particle));
    return static_cast<float>(number) / 255.0f * (*draw.constants)[kBurstAge + 1];
}

// A burst's age in the frame before, counted from the particle that is its
// first now, or nothing if these are two different bursts.
//
// Smoke and flames never end: as the oldest particles go, new ones come in at
// the end, and all others move up. So the particles now are those from before
// without the first few, which their random numbers show.
std::optional<float> earlierAge(const Frame& before, const ProgramDraw& was, const Frame& after,
                                const ProgramDraw& is) {
    if (was.instructions != is.instructions ||
        was.attributes[kPointsPlace].value != is.attributes[kPointsPlace].value ||
        was.attributes[kBurstSpeed].value != is.attributes[kBurstSpeed].value ||
        (*was.constants)[kBurstAge + 1] != (*is.constants)[kBurstAge + 1]) {
        return std::nullopt;
    }

    const auto sameParticle = [&](std::uint32_t then, std::uint32_t now) {
        const ProgramDraw::Attribute& a = was.attributes[kBurstRandom];
        const ProgramDraw::Attribute& b = is.attributes[kBurstRandom];
        return std::memcmp(vertexData(before, firstOffset(was, a) + a.stride * then),
                           vertexData(after, firstOffset(is, b) + b.stride * now),
                           4 * std::size_t{kFloatBytes}) == 0;
    };

    for (std::uint32_t gone = 0; gone < was.vertexCount; ++gone) {
        const std::uint32_t left = std::min(was.vertexCount - gone, is.vertexCount);
        std::uint32_t same = 0;
        while (same < left && sameParticle(gone + same, same)) {
            ++same;
        }

        if (same < left) {
            continue;
        }

        const float age = (*was.constants)[kBurstAge] - secondsBehind(before, was, gone) +
                          secondsBehind(after, is, 0);
        // The next burst from the same place is younger.
        if (age <= (*is.constants)[kBurstAge]) {
            return age;
        }
    }

    return std::nullopt;
}

// Whether two draws of mist are the same cloud. All clouds on a course share one
// shape. What differs is the place and size each is given, and neither changes.
bool isSameMist(const ProgramDraw& was, const ProgramDraw& is) {
    constexpr std::size_t kSize = 4; // Inputs of the program.
    constexpr std::size_t kPlace = 5;
    return was.attributes[kPlace].value == is.attributes[kPlace].value &&
           was.attributes[kSize].value == is.attributes[kSize].value;
}

// The matrix that takes a draw to the screen, as one number.
std::uint64_t matrixOf(const ProgramDraw& draw) {
    Hash hash;
    for (std::size_t row : kMatrixRows) {
        for (float number : draw.attributes[row].value) {
            hash.add(std::bit_cast<std::uint32_t>(number));
        }
    }
    return hash.value();
}

// The camera a draw is seen with, as one number.
std::uint64_t cameraOf(const ProgramDraw& draw) {
    Hash hash;
    hash.add(matrixOf(draw));
    if (draw.trail) {
        for (std::size_t input : {7u, 8u, 9u}) {
            for (float number : draw.attributes[input].value) {
                hash.add(std::bit_cast<std::uint32_t>(number));
            }
        }
    }
    return hash.value();
}

// For each draw, the nearest one before it (or else after it) that has the
// camera's own matrix, or -1. That is a matrix many draws of scenery share. In
// split screen each half has its own.
std::vector<std::int32_t> camerasIn(const Frame& frame) {
    constexpr std::uint32_t kEnough = 3;
    const std::vector<ProgramDraw>& draws = frame.programDraws;
    std::vector<std::uint64_t> matrices(draws.size(), 0);
    std::unordered_map<std::uint64_t, std::uint32_t> uses;

    for (std::size_t i = 0; i < draws.size(); ++i) {
        if (!draws[i].still && !draws[i].trail && !hasBones(draws[i]) &&
            positionsOf(draws[i]) != nullptr) {
            matrices[i] = matrixOf(draws[i]);
            ++uses[matrices[i]];
        }
    }

    std::vector<std::int32_t> cameras(draws.size(), -1);
    std::int32_t last = -1;
    std::int32_t first = -1;
    for (std::size_t i = 0; i < draws.size(); ++i) {
        if (matrices[i] != 0 && uses[matrices[i]] >= kEnough) {
            last = static_cast<std::int32_t>(i);
            first = first < 0 ? last : first;
        }

        cameras[i] = last;
    }

    std::ranges::replace(cameras, -1, first);
    return cameras;
}

// Where a camera stands, and the ways right, up and ahead as it sees them.
struct View {
    Position place = {};
    std::array<Position, 3> ways = {};
};

float product(const Position& a, const Position& b) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

// The view of the camera a draw's matrix is from, or nothing if the matrix is
// not a camera's: the three ways of a camera are at right angles.
std::optional<View> viewOf(const ProgramDraw& draw) {
    constexpr float kRightAngle = 0.01f;
    constexpr std::size_t kRows[] = {kMatrixRows[0], kMatrixRows[1], kMatrixRows[3]};
    View view;

    for (std::size_t i = 0; i < view.ways.size(); ++i) {
        const std::array<float, 4>& row = draw.attributes[kRows[i]].value;
        Position& way = view.ways[i];
        way = {row[0], row[1], row[2]};

        const float length = std::hypot(way[0], way[1], way[2]);
        if (!(length > 0)) {
            return std::nullopt;
        }

        for (std::size_t axis = 0; axis < way.size(); ++axis) {
            way[axis] /= length;
            view.place[axis] -= way[axis] * row[3] / length;
        }

        for (std::size_t other = 0; other < i; ++other) {
            if (std::abs(product(way, view.ways[other])) > kRightAngle) {
                return std::nullopt;
            }
        }
    }

    return view;
}

// True if a camera can get from one view to the other in one frame.
bool isNextView(const View& before, const View& after) {
    if (distanceBetween(before.place, after.place) > kFurthestCameraMove) {
        return false;
    }
    // Two times the cosine of the angle between the two, plus 1.
    float sum = 0;
    for (std::size_t i = 0; i < before.ways.size(); ++i) {
        sum += product(before.ways[i], after.ways[i]);
    }
    const float mostTurned = kFurthestCameraTurn * std::numbers::pi_v<float> / 180;
    return (sum - 1) / 2 >= std::cos(mostTurned);
}

// Draws that may be the same object, whatever picture is on it: the same
// shape, drawn the same way.
std::uint64_t shapeOf(const Batch& batch, const ProgramDraw& draw) {
    Hash hash;
    hash.add(draw.instructions.get());
    hash.add(draw.indexCount);
    hash.add(draw.vertexCount);
    hash.add(batch.settings.pixelShader.get());
    return hash.value();
}

// The same, with the same picture on it.
std::uint64_t likenessOf(const Batch& batch, const ProgramDraw& draw) {
    Hash hash;
    hash.add(draw.instructions.get());
    hash.add(draw.indexCount);
    hash.add(draw.vertexCount);
    hash.add(batch.settings.textures[0].get());
    hash.add(batch.settings.pixelShader.get());
    return hash.value();
}

// True for the draws that work out where riders' shadows fall: they count, in
// the stencil buffer, the sides of the space a rider keeps the light from.
bool isShadow(const Batch& batch, const ProgramDraw& draw) {
    return batch.settings.states.stencilTest && positionsOf(draw) != nullptr &&
           draw.vertexCount > 4; // Not the layer that then darkens the screen.
}

// Where on the screen a draw's first vertex is, from -1 to 1 across and up,
// or nothing if it is behind the camera.
std::optional<std::array<float, 2>> placeOnScreen(const Frame& frame, const ProgramDraw& draw) {
    const ProgramDraw::Attribute* positions = positionsOf(draw);
    if (positions == nullptr) {
        return std::nullopt;
    }

    const Position position = positionAt(frame, draw, *positions, 0);
    auto timesRow = [&](std::size_t row) {
        const std::array<float, 4>& numbers = draw.attributes[row].value;
        return position[0] * numbers[0] + position[1] * numbers[1] + position[2] * numbers[2] +
               numbers[3];
    };

    const float inFront = timesRow(kMatrixRows[3]);
    if (!(inFront > 0)) {
        return std::nullopt;
    }

    return std::array{timesRow(kMatrixRows[0]) / inFront, timesRow(kMatrixRows[1]) / inFront};
}

} // namespace

void FrameBlender::start(const Frame& before, const Frame& after, std::vector<Step>& steps) {
    picture_ = after;
    moves_.clear();
    from_.clear();
    to_.clear();
    constants_.clear();
    vertexMoveSources_.clear();
    statistics_ = {};
    statistics_.draws = static_cast<std::uint32_t>(after.programDraws.size());

    earlierSteps_ = std::move(steps);
    earlierSteps_.resize(before.programDraws.size());
    pairDraws(before, after);
    pairTrails(before, after);
    pairBursts(before, after);
    findSteps(before, after);
    steps = steps_;
    if (viewJumped(before, after)) {
        statistics_.cut = true;
        return;
    }

    // Objects that were not in the frame before must still move with the
    // camera. They take it from any draw with the same camera that was.
    std::unordered_map<std::uint64_t, std::size_t> drawWithCamera;
    for (std::size_t i = 0; i < pairs_.size(); ++i) {
        if (pairs_[i] >= 0) {
            drawWithCamera.try_emplace(cameraOf(after.programDraws[i]), i);
        }
    }

    const std::vector<ProgramDraw>& earlier = before.programDraws;
    std::vector<std::int32_t> cameras(pairs_.size(), -1); // In the frame after.
    for (std::size_t i = 0; i < pairs_.size(); ++i) {
        if (pairs_[i] < 0 && !after.programDraws[i].still) {
            const auto found = drawWithCamera.find(cameraOf(after.programDraws[i]));
            if (found != drawWithCamera.end()) {
                cameras[i] = static_cast<std::int32_t>(found->second);
            }
        }
    }

    std::vector<bool> shadows(pairs_.size(), false);
    for (const Batch& batch : after.batches) {
        if (batch.kind == Batch::Kind::kProgram) {
            shadows[batch.programDraw] = isShadow(batch, after.programDraws[batch.programDraw]);
        }
    }

    for (std::size_t i = 0; i < pairs_.size(); ++i) {
        ProgramDraw& is = picture_.programDraws[i];
        if (pairs_[i] >= 0) {
            const ProgramDraw& was = earlier[static_cast<std::size_t>(pairs_[i])];
            ++statistics_.found;

            if (is.trail) {
                moveTrail(before, was, is);
            } else if (hasBones(is)) {
                moveBones(before, was, is);
            } else {
                moveVertices(before, was, is);
            }

            moveValues(was, is);
            if (isBurst(is)) {
                moveBurst(was, is, earlierAges_[i]);
            } else {
                moveConstants(was, is);
            }
        } else if (placements_[i] && pairs_[static_cast<std::size_t>(afterCameras_[i])] >= 0) {
            const auto camera = static_cast<std::size_t>(afterCameras_[i]);
            standStill(is, *placements_[i], earlier[static_cast<std::size_t>(pairs_[camera])]);
        } else if (cameras[i] >= 0) {
            const auto camera = static_cast<std::size_t>(cameras[i]);
            const ProgramDraw& now = after.programDraws[camera];
            const ProgramDraw& then = earlier[static_cast<std::size_t>(pairs_[camera])];

            if (!shadows[i] && steps_[i].hasMoved) {
                moveWhole(is, steps_[i].move);
            }

            for (std::size_t input : kCameraInputs) {
                // Some programs get something else there.
                if (is.attributes[input].value == now.attributes[input].value) {
                    addMove(is.attributes[input].value.data(), then.attributes[input].value.data(),
                            4);
                }
            }
        }
    }

    // The shadows come last, as they move with the riders.
    if (std::ranges::find(shadows, true) != shadows.end()) {
        rememberVertexMoves();
        for (std::size_t i = 0; i < pairs_.size(); ++i) {
            if (shadows[i] && pairs_[i] < 0 && cameras[i] >= 0) {
                moveShadow(picture_.programDraws[i]);
            }
        }
    }
}

// Fills in pairs_.
void FrameBlender::pairDraws(const Frame& before, const Frame& after) {
    const std::vector<ProgramDraw>& earlier = before.programDraws;
    pairs_.assign(after.programDraws.size(), -1);
    afterCameras_ = camerasIn(after);
    earlierCameras_ = camerasIn(before);
    placeObjects(before, earlierCameras_, earlierPlacements_);
    placeObjects(after, afterCameras_, placements_);
    taken_.assign(earlier.size(), false);
    expectMoves(before);

    // First, what the game keeps in one place: the scenery, and the lists of
    // random numbers for falling snow. The same object can be
    // drawn more than once; its draws come in the same order, but those of snow
    // and mist are told apart by their places.
    std::unordered_multimap<std::uint64_t, std::size_t> byObject;
    byObject.reserve(earlier.size());

    for (std::size_t i = earlier.size(); i-- > 0;) {
        byObject.emplace(earlier[i].object, i);
    }

    std::unordered_map<std::uint64_t, std::vector<std::size_t>> byLikeness;
    for (std::size_t i = 0; i < pairs_.size(); ++i) {
        const ProgramDraw& is = after.programDraws[i];

        // The people in the crowd all have the same vertices: they are told
        // apart by their places, below.
        if (is.still || is.trail || placements_[i] || isBurst(is)) {
            continue;
        }

        const auto [first, last] = byObject.equal_range(is.object);
        std::size_t best = earlier.size();
        float nearest = std::numeric_limits<float>::infinity();
        for (auto candidate = first; candidate != last; ++candidate) {
            const std::size_t j = candidate->second;
            if (taken_[j] || !sameVertices(before, earlier[j], after, is) ||
                (is.mist && !isSameMist(earlier[j], is))) {
                continue;
            }

            const float move = is.points ? snowMove(earlier[j], is) : 0;
            const bool sameButEarlier = best < earlier.size() && move == nearest && j < best;
            if (move < nearest || sameButEarlier) {
                best = j;
                nearest = move;
            }
        }

        if (best < earlier.size()) {
            pairs_[i] = static_cast<std::int32_t>(best);
            taken_[best] = true;
        }
    }

    // Then what it makes anew each frame, such as the riders and the crowd:
    // of all draws of one shape and look, the two most likely to be the same, then
    // the next two, and so on. An object that was not in the frame before is left
    // without a pair, rather than given one that is far away.
    for (const Batch& batch : before.batches) {
        if (batch.kind == Batch::Kind::kProgram && !taken_[batch.programDraw] &&
            !earlier[batch.programDraw].still && !earlier[batch.programDraw].trail &&
            !earlier[batch.programDraw].points && !earlier[batch.programDraw].mist) {
            byLikeness[likenessOf(batch, earlier[batch.programDraw])].push_back(batch.programDraw);
        }
    }

    struct Candidate {
        float distance;
        std::size_t was;
        std::size_t is;
    };

    std::vector<Candidate> candidates;
    for (const Batch& batch : after.batches) {
        if (batch.kind != Batch::Kind::kProgram || pairs_[batch.programDraw] >= 0) {
            continue;
        }

        const std::size_t i = batch.programDraw;
        const ProgramDraw& is = after.programDraws[i];
        const auto alike = byLikeness.find(likenessOf(batch, is));
        if (is.still || is.trail || is.points || is.mist || isShadow(batch, is) ||
            alike == byLikeness.end()) {
            continue;
        }

        for (std::size_t j : alike->second) {
            float distance = std::numeric_limits<float>::infinity();
            if (hasBones(is) != hasBones(earlier[j])) {
                continue;
            }

            if (!hasBones(is)) {
                const Step& step = earlierSteps_[j];
                distance = unlikeness(before, earlier[j], after, is, step.known ? &step : nullptr,
                                      expectedMoves_[j]);
            } else if (placements_[i] && earlierPlacements_[j]) {
                distance = distanceBetween(*earlierPlacements_[j], *placements_[i]);
            }

            if (distance < std::numeric_limits<float>::infinity()) {
                candidates.push_back({distance, j, i});
            }
        }
    }

    std::ranges::stable_sort(candidates, {}, &Candidate::distance);
    for (const Candidate& candidate : candidates) {
        if (!taken_[candidate.was] && pairs_[candidate.is] < 0) {
            pairs_[candidate.is] = static_cast<std::int32_t>(candidate.was);
            taken_[candidate.was] = true;
        }
    }

    pairNewPictures(before, after);
}

// Fills in expectedMoves_: an object moves about as far as it did in the frame
// before. One that is new moves with what is nearest to it, as a rider's body
// is made of many draws.
void FrameBlender::expectMoves(const Frame& before) {
    expectedMoves_.assign(before.programDraws.size(), Position{});

    for (std::size_t j = 0; j < expectedMoves_.size(); ++j) {
        if (earlierSteps_[j].known) {
            expectedMoves_[j] = earlierSteps_[j].move;
            continue;
        }

        const ProgramDraw& draw = before.programDraws[j];
        const auto middle =
            draw.still || draw.trail || hasBones(draw) ? std::nullopt : middleOf(before, draw);
        if (!middle) {
            continue;
        }

        float nearest = kAsLargeAsARider;
        for (const Step& step : earlierSteps_) {
            if (step.known && step.hasMoved && distanceBetween(step.middle, *middle) < nearest) {
                nearest = distanceBetween(step.middle, *middle);
                expectedMoves_[j] = step.move;
            }
        }
    }
}

// Fills in steps_, once the draws have their pairs.
void FrameBlender::findSteps(const Frame& before, const Frame& after) {
    steps_.assign(after.programDraws.size(), Step{});
    std::vector<bool> shadows(steps_.size(), false);
    for (const Batch& batch : after.batches) {
        if (batch.kind == Batch::Kind::kProgram) {
            shadows[batch.programDraw] = isShadow(batch, after.programDraws[batch.programDraw]);
        }
    }

    for (std::size_t i = 0; i < steps_.size(); ++i) {
        const ProgramDraw& is = after.programDraws[i];
        if (is.still || is.trail || shadows[i] || hasBones(is)) {
            continue;
        }

        if (pairs_[i] < 0) {
            steps_[i] = stepOfNewShape(before, after, is);
            continue;
        }

        const auto j = static_cast<std::size_t>(pairs_[i]);
        const ProgramDraw& was = before.programDraws[j];
        if (samePlaces(before, was, after, is)) {
            // While the game is paused its riders stand still, but they are
            // no scenery, and go on as before afterwards.
            steps_[i] = earlierSteps_[j];
            steps_[i].known = true;
            continue;
        }

        const auto then = middleOf(before, was);
        const auto now = middleOf(after, is);
        if (then && now) {
            steps_[i] = {true, true, *now - *then, *now};
        }
    }
}

// For a draw without a pair: if it takes the place of something that moved,
// it moves as that did. A rider's body is drawn with other shapes when it is
// further away, for example.
FrameBlender::Step FrameBlender::stepOfNewShape(const Frame& before, const Frame& after,
                                                const ProgramDraw& is) const {
    Step found;

    const auto middle = middleOf(after, is);
    if (!middle) {
        return found;
    }

    float nearest = kFurthestFromExpected;
    for (std::size_t j = 0; j < earlierSteps_.size(); ++j) {
        const Step& step = earlierSteps_[j];
        if (taken_[j] || !step.known || !step.hasMoved ||
            before.programDraws[j].instructions != is.instructions) {
            continue;
        }

        const float distance = distanceBetween(step.middle + step.move, *middle);
        if (distance < nearest) {
            nearest = distance;
            found = {true, true, step.move, *middle};
        }
    }

    return found;
}

// Last, what stayed in its place but has another picture on it now, such as
// the screen that shows a video of the course in the menu.
void FrameBlender::pairNewPictures(const Frame& before, const Frame& after) {
    constexpr float kInItsPlace = 1.0f; // Placements are not worked out exactly.
    auto stayed = [&](std::size_t j, std::size_t i) {
        const ProgramDraw& was = before.programDraws[j];
        const ProgramDraw& is = after.programDraws[i];
        if (hasBones(was) != hasBones(is) || !samePlaces(before, was, after, is)) {
            return false;
        }

        return !hasBones(is) ||
               (earlierPlacements_[j] && placements_[i] &&
                distanceBetween(*earlierPlacements_[j], *placements_[i]) < kInItsPlace);
    };

    std::unordered_map<std::uint64_t, std::vector<std::size_t>> byShape;
    for (const Batch& batch : before.batches) {
        const std::size_t j = batch.programDraw;
        if (batch.kind == Batch::Kind::kProgram && !taken_[j] && !before.programDraws[j].still &&
            !before.programDraws[j].trail && !before.programDraws[j].points &&
            !before.programDraws[j].mist) {
            byShape[shapeOf(batch, before.programDraws[j])].push_back(j);
        }
    }

    for (const Batch& batch : after.batches) {
        const std::size_t i = batch.programDraw;
        if (batch.kind != Batch::Kind::kProgram || pairs_[i] >= 0 || after.programDraws[i].still ||
            after.programDraws[i].trail || after.programDraws[i].points ||
            after.programDraws[i].mist) {
            continue;
        }

        const auto alike = byShape.find(shapeOf(batch, after.programDraws[i]));
        if (alike == byShape.end()) {
            continue;
        }

        const auto same = std::ranges::find_if(
            alike->second, [&](std::size_t j) { return !taken_[j] && stayed(j, i); });
        if (same != alike->second.end()) {
            pairs_[i] = static_cast<std::int32_t>(*same);
            taken_[*same] = true;
        }
    }
}

// The tracks in the snow, the spray and the streaks behind the boards: those
// that fit best first.
void FrameBlender::pairTrails(const Frame& before, const Frame& after) {
    std::unordered_map<std::uint64_t, std::vector<std::size_t>> byLook;
    const auto lookOf = [](const Batch& batch, const ProgramDraw& draw) {
        Hash hash;
        hash.add(draw.instructions.get());
        hash.add(batch.settings.textures[0].get());
        return hash.value();
    };

    for (const Batch& batch : before.batches) {
        if (batch.kind == Batch::Kind::kProgram && before.programDraws[batch.programDraw].trail) {
            byLook[lookOf(batch, before.programDraws[batch.programDraw])].push_back(
                batch.programDraw);
        }
    }

    struct Candidate {
        float distance;
        std::size_t was;
        std::size_t is;
    };

    std::vector<Candidate> candidates;
    for (const Batch& batch : after.batches) {
        const std::size_t i = batch.programDraw;
        if (batch.kind != Batch::Kind::kProgram || !after.programDraws[i].trail) {
            continue;
        }

        const auto alike = byLook.find(lookOf(batch, after.programDraws[i]));
        if (alike == byLook.end()) {
            continue;
        }

        for (std::size_t j : alike->second) {
            const float distance =
                growthBetween(before, before.programDraws[j], after, after.programDraws[i])
                    .distance;
            if (distance < std::numeric_limits<float>::infinity()) {
                candidates.push_back({distance, j, i});
            }
        }
    }

    std::ranges::stable_sort(candidates, {}, &Candidate::distance);
    for (const Candidate& candidate : candidates) {
        if (!taken_[candidate.was] && pairs_[candidate.is] < 0) {
            pairs_[candidate.is] = static_cast<std::int32_t>(candidate.was);
            taken_[candidate.was] = true;
        }
    }
}

// The bursts of particles. A burst can be drawn several times, each a little
// older than the one before; these come in the same order.
void FrameBlender::pairBursts(const Frame& before, const Frame& after) {
    const std::vector<ProgramDraw>& earlier = before.programDraws;
    std::vector<std::size_t> bursts;

    for (std::size_t j = 0; j < earlier.size(); ++j) {
        if (isBurst(earlier[j])) {
            bursts.push_back(j);
        }
    }

    earlierAges_.assign(pairs_.size(), 0);
    for (std::size_t i = 0; i < pairs_.size(); ++i) {
        const ProgramDraw& is = after.programDraws[i];
        if (!isBurst(is)) {
            continue;
        }

        for (std::size_t j : bursts) {
            if (taken_[j]) {
                continue;
            }

            if (const std::optional<float> age = earlierAge(before, earlier[j], after, is)) {
                pairs_[i] = static_cast<std::int32_t>(j);
                taken_[j] = true;
                earlierAges_[i] = *age;
                break;
            }
        }
    }
}

// Works out where each object with bones is.
void FrameBlender::placeObjects(const Frame& frame, const std::vector<std::int32_t>& cameras,
                                std::vector<std::optional<Placement>>& placements) {
    placements.assign(frame.programDraws.size(), std::nullopt);
    for (std::size_t i = 0; i < placements.size(); ++i) {
        const ProgramDraw& draw = frame.programDraws[i];
        if (cameras[i] >= 0 && hasBones(draw)) {
            placements[i] =
                placementOf(frame, draw, frame.programDraws[static_cast<std::size_t>(cameras[i])]);
        }
    }
}

// True if the camera was somewhere else in the frame before, as when a replay
// goes on to its next camera.
bool FrameBlender::viewJumped(const Frame& before, const Frame& after) const {
    const std::optional<bool> jumped = cameraJumped(before, after);
    return jumped ? *jumped : sceneryJumped(before, after);
}

// True if most scenery is seen by a camera that could not have come from any of
// the frame before, or nothing if there are no cameras to compare. (In split
// screen each half has its own camera.)
std::optional<bool> FrameBlender::cameraJumped(const Frame& before, const Frame& after) const {
    std::vector<View> earlierViews;
    std::unordered_set<std::uint64_t> seen;

    for (std::size_t i = 0; i < earlierCameras_.size(); ++i) {
        const ProgramDraw& draw = before.programDraws[i];
        if (earlierCameras_[i] == static_cast<std::int32_t>(i) &&
            seen.insert(matrixOf(draw)).second) {
            if (const auto view = viewOf(draw)) {
                earlierViews.push_back(*view);
            }
        }
    }

    std::unordered_map<std::uint64_t, int> votes; // By camera: 1 if it jumped, or -1.
    int jumped = 0;
    bool compared = false;
    for (std::size_t i = 0; i < afterCameras_.size(); ++i) {
        if (afterCameras_[i] != static_cast<std::int32_t>(i)) {
            continue;
        }

        const ProgramDraw& draw = after.programDraws[i];
        const auto [vote, isNew] = votes.try_emplace(matrixOf(draw), 0);
        if (isNew) {
            if (const auto view = viewOf(draw)) {
                const bool found = std::ranges::any_of(
                    earlierViews, [&](const View& earlier) { return isNextView(earlier, *view); });
                vote->second = found ? -1 : 1;
                compared = !earlierViews.empty();
            }
        }

        jumped += vote->second;
    }

    return compared ? std::optional(jumped > 0) : std::nullopt;
}

// True if most scenery that does not move is in quite another place on the
// screen. Less certain, for when there are no cameras to compare.
bool FrameBlender::sceneryJumped(const Frame& before, const Frame& after) const {
    constexpr float kFurthestOnScreen = 0.5f; // A quarter of the screen.
    constexpr std::size_t kEnough = 100;

    std::size_t near = 0;
    std::size_t far = 0;
    for (std::size_t i = 0; i < pairs_.size() && near + far < kEnough; ++i) {
        const ProgramDraw& is = after.programDraws[i];
        if (pairs_[i] < 0 || is.trail || hasBones(is)) {
            continue;
        }

        const auto then =
            placeOnScreen(before, before.programDraws[static_cast<std::size_t>(pairs_[i])]);
        const auto now = placeOnScreen(after, is);
        if (then && now) {
            const float moved = std::hypot((*now)[0] - (*then)[0], (*now)[1] - (*then)[1]);
            ++(moved > kFurthestOnScreen ? far : near);
        } else if (then || now) {
            ++far;
        }
    }

    return far > near;
}

// Moves count numbers from other ones to where they are now.
void FrameBlender::addMove(float* target, const float* from, std::uint32_t count) {
    if (std::memcmp(from, target, count * kFloatBytes) == 0) {
        return;
    }
    moves_.push_back({reinterpret_cast<std::byte*>(target), 0, 1, count,
                      static_cast<std::uint32_t>(from_.size())});
    from_.insert(from_.end(), from, from + count);
    to_.insert(to_.end(), target, target + count);
}

// Only the vertices' positions move. How they are lit changes too little in
// one frame to see, and leaving that out saves most of the work.
void FrameBlender::moveVertices(const Frame& before, const ProgramDraw& was,
                                const ProgramDraw& is) {
    const ProgramDraw::Attribute* then = positionsOf(was);
    const ProgramDraw::Attribute* now = positionsOf(is);
    if (then == nullptr || now == nullptr || sameVertices(before, was, picture_, is)) {
        return;
    }

    constexpr std::uint32_t kSize = std::tuple_size_v<Position>;
    const auto first = static_cast<std::uint32_t>(from_.size());
    std::byte* target = picture_.programDrawData.vertexData.data() + firstOffset(is, *now);
    const std::byte* source = vertexData(before, firstOffset(was, *then));
    from_.resize(from_.size() + std::size_t{kSize} * is.vertexCount);
    to_.resize(from_.size());

    for (std::uint32_t vertex = 0; vertex < is.vertexCount; ++vertex) {
        const std::uint32_t at = first + kSize * vertex;
        std::memcpy(&from_[at], source + std::size_t{then->stride} * vertex, sizeof(Position));
        std::memcpy(&to_[at], target + std::size_t{now->stride} * vertex, sizeof(Position));
    }

    vertexMoveSources_.push_back(moves_.size());
    moves_.push_back({target, now->stride, is.vertexCount, kSize, first});
}

// The end of a track goes with the board and the rest stays; all of a streak
// goes with the board.
void FrameBlender::moveTrail(const Frame& before, const ProgramDraw& was, const ProgramDraw& is) {
    const ProgramDraw::Attribute& then = *positionsOf(was);
    const ProgramDraw::Attribute& now = *positionsOf(is);
    const bool streak = isStreak(is) && was.vertexCount >= 2;
    const std::uint32_t newVertices =
        streak ? 0 : growthBetween(before, was, picture_, is).newVertices;
    moves_.push_back({picture_.programDrawData.vertexData.data() + firstOffset(is, now), now.stride,
                      is.vertexCount, 3, static_cast<std::uint32_t>(from_.size())});
    for (std::uint32_t vertex = 0; vertex < is.vertexCount; ++vertex) {
        const Position to = positionAt(picture_, is, now, vertex);

        std::uint32_t earlier = vertexBefore(vertex, newVertices);
        if (streak && vertex >= was.vertexCount) {
            // The streak got longer: its new end comes out of the old one.
            earlier = was.vertexCount - 2 + vertex % 2;
        }

        Position from = to;
        if (earlier < was.vertexCount) {
            const Position there = positionAt(before, was, then, earlier);
            from = distanceBetween(there, to) <= kFurthestMove ? there : to;
        }

        from_.insert(from_.end(), from.begin(), from.end());
        to_.insert(to_.end(), to.begin(), to.end());
    }
}

void FrameBlender::moveBones(const Frame& before, const ProgramDraw& was, const ProgramDraw& is) {
    for (std::size_t i = 0; i < is.attributes.size(); ++i) {
        const ProgramDraw::Attribute& now = is.attributes[i];
        const ProgramDraw::Attribute& then = was.attributes[i];
        if (now.components == 0 || now.stride != 0 || now.type != kFloatNumbers ||
            then.stride != 0 || then.type != now.type || then.components != now.components) {
            continue;
        }

        std::array<float, 4> from;
        std::array<float, 4> to;
        const std::size_t bytes = now.components * kFloatBytes;
        std::byte* target = picture_.programDrawData.vertexData.data() + now.offset;
        std::memcpy(from.data(), vertexData(before, then.offset), bytes);
        std::memcpy(to.data(), target, bytes);

        if (std::memcmp(from.data(), to.data(), bytes) != 0) {
            moves_.push_back(
                {target, 0, 1, now.components, static_cast<std::uint32_t>(from_.size())});
            from_.insert(from_.end(), from.begin(), from.begin() + now.components);
            to_.insert(to_.end(), to.begin(), to.begin() + now.components);
        }
    }
}

// For an object with bones that was not in the frame before: it stands still
// in the world, and only the camera moves.
void FrameBlender::standStill(const ProgramDraw& is, const Placement& placement,
                              const ProgramDraw& earlierCamera) {
    const auto toDistance = boneRow(picture_, is, kMatrixRows[3]);
    for (std::size_t row = 0; row < is.attributes.size(); ++row) {
        const auto now = boneRow(picture_, is, row);

        // The game gives some programs the last row a second time.
        const bool last = now && now == toDistance;
        if (!now || (!last && std::ranges::find(kMatrixRows, row) == std::end(kMatrixRows))) {
            continue;
        }

        const std::array<float, 4>& view =
            earlierCamera.attributes[last ? kMatrixRows[3] : row].value;
        std::array<float, 4> from = {0, 0, 0, view[3]};
        for (std::size_t column = 0; column < from.size(); ++column) {
            for (std::size_t axis = 0; axis < placement.size(); ++axis) {
                from[column] += view[axis] * placement[axis][column];
            }
        }

        moves_.push_back({picture_.programDrawData.vertexData.data() + is.attributes[row].offset, 0,
                          1, 4, static_cast<std::uint32_t>(from_.size())});
        from_.insert(from_.end(), from.begin(), from.end());
        to_.insert(to_.end(), now->begin(), now->end());
    }
}

namespace {

// A vertex's place seen from above, as one number that is not 0. The space
// behind a rider that gets no light is drawn from the rider's own vertices
// and copies of them far below, so a shadow's vertices have the places of the
// rider's.
std::uint64_t placeOf(const float* position) {
    const std::uint64_t x = std::bit_cast<std::uint32_t>(position[0]);
    const std::uint64_t y = std::bit_cast<std::uint32_t>(position[1]);
    return (x << 32 | y) | 1u;
}

// Where to look first for a place in a table of the given size, a power of
// two.
std::size_t slotFor(std::uint64_t place, std::size_t size) {
    const std::uint64_t mixed = place * 0x9E3779B97F4A7C15u;
    return static_cast<std::size_t>(mixed >> 40) & (size - 1);
}

} // namespace

// Fills vertexMoves_ from the vertices that moveVertices moves.
void FrameBlender::rememberVertexMoves() {
    std::size_t vertices = 0;
    for (std::size_t source : vertexMoveSources_) {
        vertices += moves_[source].groups;
    }

    vertexMoves_.assign(std::bit_ceil(2 * vertices + 1), {});
    for (std::size_t source : vertexMoveSources_) {
        const Move& move = moves_[source];
        for (std::uint32_t vertex = 0; vertex < move.groups; ++vertex) {
            const float* from = &from_[move.first + move.groupSize * vertex];
            const float* to = &to_[move.first + move.groupSize * vertex];

            const std::uint64_t place = placeOf(to);
            std::size_t slot = slotFor(place, vertexMoves_.size());
            while (vertexMoves_[slot].place != 0 && vertexMoves_[slot].place != place) {
                slot = (slot + 1) & (vertexMoves_.size() - 1);
            }

            vertexMoves_[slot] = {place, {to[0] - from[0], to[1] - from[1], to[2] - from[2]}};
        }
    }
}

// A shadow's outline changes from frame to frame, but each of its vertices is
// one of the rider's, and moves with that. One that is not found moves as the
// others do on average. The same vertex must move the same way everywhere it
// is used: the shape would come open, and its dark inside would show as a long
// spike.
void FrameBlender::moveShadow(const ProgramDraw& is) {
    const ProgramDraw::Attribute& positions = *positionsOf(is);
    std::byte* target = picture_.programDrawData.vertexData.data() + firstOffset(is, positions);
    moves_.push_back(
        {target, positions.stride, is.vertexCount, 3, static_cast<std::uint32_t>(from_.size())});
    const std::size_t first = from_.size();
    std::vector<std::uint32_t> notFound;

    std::array<float, 3> average = {};
    for (std::uint32_t vertex = 0; vertex < is.vertexCount; ++vertex) {
        Position now;
        std::memcpy(now.data(), target + std::size_t{positions.stride} * vertex, sizeof(now));

        const std::uint64_t place = placeOf(now.data());
        std::size_t slot = slotFor(place, vertexMoves_.size());
        while (vertexMoves_[slot].place != 0 && vertexMoves_[slot].place != place) {
            slot = (slot + 1) & (vertexMoves_.size() - 1);
        }

        const bool found = vertexMoves_[slot].place == place;
        if (!found) {
            notFound.push_back(vertex);
        }

        for (std::size_t axis = 0; axis < now.size(); ++axis) {
            const float move = found ? vertexMoves_[slot].move[axis] : 0;
            average[axis] += move;
            from_.push_back(now[axis] - move);
            to_.push_back(now[axis]);
        }
    }

    if (notFound.empty() || notFound.size() == is.vertexCount) {
        return;
    }

    const auto foundCount = static_cast<float>(is.vertexCount - notFound.size());
    for (std::uint32_t vertex : notFound) {
        for (std::size_t axis = 0; axis < average.size(); ++axis) {
            from_[first + average.size() * vertex + axis] -= average[axis] / foundCount;
        }
    }
}

// The inputs that are the same for all of a draw's vertices: the camera and
// the object's own place, light and colour.
void FrameBlender::moveValues(const ProgramDraw& was, ProgramDraw& is) {
    for (std::size_t i = 0; i < is.attributes.size(); ++i) {
        if (is.attributes[i].components == 0) {
            addMove(is.attributes[i].value.data(), was.attributes[i].value.data(), 4);
        }
    }
}

void FrameBlender::moveConstants(const ProgramDraw& was, ProgramDraw& is) {
    if (was.constants == is.constants || !was.constants || !is.constants) {
        return;
    }
    std::shared_ptr<Constants>& moving = constants_[{was.constants.get(), is.constants.get()}];
    if (!moving) {
        moving = std::make_shared<Constants>(*is.constants);
        for (std::size_t constant = 0; constant < moving->size(); constant += 4) {
            addMove(&(*moving)[constant], &(*was.constants)[constant], 4);
        }
    }
    is.constants = moving;
}

// Where a burst's particles are follows from their age.
void FrameBlender::moveBurst(const ProgramDraw& was, ProgramDraw& is, float earlierAge) {
    const auto moving = std::make_shared<Constants>(*is.constants);
    Constants from = *was.constants;
    from[kBurstAge] = earlierAge;
    for (std::size_t constant = 0; constant < moving->size(); constant += 4) {
        addMove(&(*moving)[constant], &from[constant], 4);
    }
    is.constants = moving;
}

// For a draw whose shape was another one in the frame before: every vertex
// moves by the same amount.
void FrameBlender::moveWhole(const ProgramDraw& is, const Position& move) {
    ++statistics_.followed;
    const ProgramDraw::Attribute& positions = *positionsOf(is);
    vertexMoveSources_.push_back(moves_.size());
    moves_.push_back({picture_.programDrawData.vertexData.data() + firstOffset(is, positions),
                      positions.stride, is.vertexCount, 3,
                      static_cast<std::uint32_t>(from_.size())});
    for (std::uint32_t vertex = 0; vertex < is.vertexCount; ++vertex) {
        const Position now = positionAt(picture_, is, positions, vertex);
        const Position then = now - move;
        from_.insert(from_.end(), then.begin(), then.end());
        to_.insert(to_.end(), now.begin(), now.end());
    }
}

void FrameBlender::moveTo(float progress) {
    // At the end, exactly what the game gave: no rounding.
    const bool atEnd = progress >= 1.0f;
    for (const Move& move : moves_) {
        const float* from = &from_[move.first];
        const float* to = &to_[move.first];
        std::byte* target = move.target;
        for (std::uint32_t group = 0; group < move.groups; ++group) {
            std::array<float, 4> numbers; // The largest group.
            for (std::uint32_t i = 0; i < move.groupSize; ++i) {
                numbers[i] = atEnd ? to[i] : from[i] + (to[i] - from[i]) * progress;
            }

            std::memcpy(target, numbers.data(), move.groupSize * kFloatBytes);
            from += move.groupSize;
            to += move.groupSize;
            target += move.stride;
        }
    }
}

} // namespace game_window

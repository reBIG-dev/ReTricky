// Pictures in between two of the game's frames, for more than 60 frames a
// second.
//
// The game moves its world 60 times a second, so it never has more than 60
// different pictures a second to show. A FrameBlender finds each object of
// one frame in the frame before it, and can then put everything at any point
// on the way between the two: the camera, the riders, the snow. See "More
// than 60 frames a second" in docs/graphics/3d-drawing.md.
#pragma once

#include "frame_drawer.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <unordered_map>
#include <utility>
#include <vector>

namespace game_window {

class FrameBlender {
  public:
    // How one draw of a frame moved since the frame before.
    struct Step {
        bool known = false;             // False: it is new, or cannot be told.
        bool hasMoved = false;          // Now or earlier. False for the scenery.
        std::array<float, 3> move = {}; // Of its middle.
        std::array<float, 3> middle = {};
    };

    // Finds how to get from one frame to the next, and makes picture() a copy
    // of the frame after. steps holds how each draw of the frame before got
    // there (or nothing, for the first frame), and is replaced by the same for
    // the frame after: an object is easier to find if it is known where it was
    // going.
    void start(const Frame& before, const Frame& after, std::vector<Step>& steps);

    // Moves everything in the picture to a point on the way: 0 is where it was
    // in the frame before, 1 where it is in the frame after.
    void moveTo(float progress);
    const Frame& picture() const {
        return picture_;
    }

    // False if the two frames look the same, or have nothing to do with each
    // other: there is nothing in between.
    bool movesAnything() const {
        return !moves_.empty();
    }

    // How the last start went, for the log.
    struct Statistics {
        std::uint32_t draws = 0;
        std::uint32_t found = 0;    // The same object was in the frame before.
        std::uint32_t followed = 0; // Another shape now, but moves on as before.
        bool cut = false;           // The view jumped, so there is nothing in between.
    };
    const Statistics& statistics() const {
        return statistics_;
    }

    // Where an object is in the world and which way it is turned: the first
    // three columns are its own axes, the last its middle.
    using Placement = std::array<std::array<float, 4>, 3>;

  public:
    using Constants = std::array<float, 192 * 4>;

    // Groups of numbers in the picture that move: where they are, how many
    // bytes one group is from the next, and where in from_ and to_ their two
    // ends are, one group after another.
    struct Move {
        std::byte* target;
        std::uint32_t stride;
        std::uint32_t groups;
        std::uint32_t groupSize;
        std::uint32_t first;
    };

    // How far a rider's vertex moved, by its place in the frame after.
    struct VertexMove {
        std::uint64_t place = 0; // 0: none.
        std::array<float, 3> move = {};
    };

    void addMove(float* target, const float* from, std::uint32_t count);
    void pairDraws(const Frame& before, const Frame& after);
    void pairNewPictures(const Frame& before, const Frame& after);
    void pairTrails(const Frame& before, const Frame& after);
    void pairBursts(const Frame& before, const Frame& after);
    void expectMoves(const Frame& before);
    void findSteps(const Frame& before, const Frame& after);
    Step stepOfNewShape(const Frame& before, const Frame& after, const ProgramDraw& is) const;
    void placeObjects(const Frame& frame, const std::vector<std::int32_t>& cameras,
                      std::vector<std::optional<Placement>>& placements);
    void standStill(const ProgramDraw& is, const Placement& placement,
                    const ProgramDraw& earlierCamera);
    void moveVertices(const Frame& before, const ProgramDraw& was, const ProgramDraw& is);
    void moveTrail(const Frame& before, const ProgramDraw& was, const ProgramDraw& is);
    void moveBones(const Frame& before, const ProgramDraw& was, const ProgramDraw& is);
    void rememberVertexMoves();
    void moveShadow(const ProgramDraw& is);
    void moveValues(const ProgramDraw& was, ProgramDraw& is);
    void moveConstants(const ProgramDraw& was, ProgramDraw& is);
    void moveBurst(const ProgramDraw& was, ProgramDraw& is, float earlierAge);
    void moveWhole(const ProgramDraw& is, const std::array<float, 3>& move);
    bool viewJumped(const Frame& before, const Frame& after) const;
    std::optional<bool> cameraJumped(const Frame& before, const Frame& after) const;
    bool sceneryJumped(const Frame& before, const Frame& after) const;

    Frame picture_;
    std::vector<Move> moves_;
    std::vector<float> from_;
    std::vector<float> to_;

    // For each draw of the frame after, and of the one before: one with its
    // camera's matrix, or -1.
    std::vector<std::int32_t> afterCameras_;
    std::vector<std::int32_t> earlierCameras_;
    // Where each object with bones is, in the frame after and the one before.
    std::vector<std::optional<Placement>> placements_;
    std::vector<std::optional<Placement>> earlierPlacements_;

    // For each draw of the frame after, the same object's in the frame
    // before, or -1.
    std::vector<std::int32_t> pairs_;
    std::vector<bool> taken_; // Draws of the frame before that have a pair.
    // For each burst of particles with a pair: how old it was in the frame
    // before, counted from the particle that is its first now.
    std::vector<float> earlierAges_;

    // How each draw got to where it is in the frame before and the one after,
    // and how far each of the frame before is expected to move from there.
    std::vector<Step> earlierSteps_;
    std::vector<Step> steps_;
    std::vector<std::array<float, 3>> expectedMoves_;

    // Constants that move, by those of the frames before and after.
    std::map<std::pair<const Constants*, const Constants*>, std::shared_ptr<Constants>> constants_;

    // A table of where riders' vertices moved, for their shadows. Its size is
    // a power of two, at least twice as many as there are vertices.
    std::vector<VertexMove> vertexMoves_;
    std::vector<std::size_t> vertexMoveSources_; // In moves_.

    Statistics statistics_;
};

} // namespace game_window

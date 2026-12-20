// Decodes the game's textures on a few worker threads, so that a frame that
// meets many new textures at once (the first frame after a loading screen)
// doesn't hold up the game while they are decoded one after another.

#pragma once

#include <functional>
#include <future>

namespace texture_decoder {

// Runs a job on one of the worker threads, in the order given. The result
// is ready once the job has finished.
std::shared_future<void> runLater(std::function<void()> job);

} // namespace texture_decoder

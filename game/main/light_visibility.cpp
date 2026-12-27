#include "light_visibility.h"

#include <algorithm>
#include <cmath>

namespace {

// A light that was not tested for this many frames is forgotten.
constexpr std::uint64_t kFramesRemembered = 4;

// How far a light may be from where it was expected, in the game's pixels.
constexpr float kMostSurprise = 120.0f;

// More tests than ever wait for their count.
constexpr std::size_t kMostWaiting = 120;

} // namespace

void LightVisibility::startFrame() {
    matchTests();
    ++frame_;
    std::erase_if(lights_, [this](const std::shared_ptr<Light>& light) {
        return light->frame + kFramesRemembered < frame_;
    });
}

void LightVisibility::tested(std::uint32_t gameNumber, std::uint32_t test, float x, float y) {
    newTests_.push_back({gameNumber, test, x, y});
}

void LightVisibility::testedOffScreen(std::uint32_t gameNumber) {
    byGameNumber_.erase(gameNumber);
}

std::uint32_t LightVisibility::pixelsInView(std::uint32_t gameNumber, const Counted& counted) {
    matchTests();
    const auto found = byGameNumber_.find(gameNumber);
    if (found == byGameNumber_.end()) {
        return 0;
    }

    Light& light = *found->second;
    for (std::size_t i = light.waiting.size(); i-- > 0;) {
        const std::int64_t pixels = counted(light.waiting[i]);
        if (pixels >= 0) {
            light.pixels = static_cast<std::uint32_t>(pixels);
            light.waiting.erase(light.waiting.begin(),
                                light.waiting.begin() + static_cast<std::ptrdiff_t>(i) + 1);
            break;
        }
    }

    return light.pixels;
}

// Finds the light each new test belongs to: the closest pair of a test and a
// light first. A test without one is of a light that has just come into view.
void LightVisibility::matchTests() {
    struct Pair {
        float distance;
        std::size_t test;
        std::size_t light;
    };

    std::vector<Pair> pairs;
    for (std::size_t t = 0; t < newTests_.size(); ++t) {
        for (std::size_t l = 0; l < lights_.size(); ++l) {
            const Light& light = *lights_[l];
            const auto frames = static_cast<float>(frame_ - light.frame);
            const float distance = std::hypot(newTests_[t].x - (light.x + light.moveX * frames),
                                              newTests_[t].y - (light.y + light.moveY * frames));
            if (light.frame < frame_ && distance <= kMostSurprise) {
                pairs.push_back({distance, t, l});
            }
        }
    }

    std::ranges::stable_sort(pairs, {}, &Pair::distance);

    std::vector<bool> matched(newTests_.size(), false);
    for (const Pair& pair : pairs) {
        const std::shared_ptr<Light>& light = lights_[pair.light];
        if (!matched[pair.test] && light->frame < frame_) {
            matched[pair.test] = true;
            addTest(light, newTests_[pair.test]);
        }
    }
    for (std::size_t t = 0; t < newTests_.size(); ++t) {
        if (!matched[t]) {
            lights_.push_back(std::make_shared<Light>());
            addTest(lights_.back(), newTests_[t]);
        }
    }
    newTests_.clear();
}

void LightVisibility::addTest(const std::shared_ptr<Light>& light, const Test& test) {
    const bool isNew = light->frame == 0;
    const auto frames = static_cast<float>(frame_ - light->frame);
    light->moveX = isNew ? 0.0f : (test.x - light->x) / frames;
    light->moveY = isNew ? 0.0f : (test.y - light->y) / frames;
    light->x = test.x;
    light->y = test.y;
    light->frame = frame_;
    light->waiting.push_back(test.number);
    if (light->waiting.size() > kMostWaiting) {
        light->waiting.erase(light->waiting.begin());
    }
    byGameNumber_[test.gameNumber] = light;
}

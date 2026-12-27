#include "top_bar.h"

#include <RmlUi/Core/ComputedValues.h>
#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementDocument.h>

#include <algorithm>
#include <cmath>
#include <string>

namespace retricky::launcher {

namespace {

// In dp: a group's distance from the window's side, as in launcher.rcss, and
// the least space between it and the logo.
constexpr float kSide = 16.0f;
constexpr float kGap = 12.0f;

// From the first button's left side to the last one's right side.
float widthOfButtons(Rml::Element& group) {
    float left = 0;
    float right = 0;
    for (int i = 0; i < group.GetNumChildren(); ++i) {
        Rml::Element* button = group.GetChild(i);
        const float width = button->GetOffsetWidth();
        if (!button->IsVisible() || width <= 0) {
            continue;
        }
        const float start = button->GetAbsoluteLeft();
        left = right == 0 ? start : std::min(left, start);
        right = std::max(right, start + width);
    }
    return right - left;
}

// Makes the group's text at least one pixel smaller if it needs more room.
void shrinkToFit(Rml::Element& group, float room) {
    const float width = widthOfButtons(group);
    const float size = group.GetComputedValues().font_size();
    if (width <= room || size <= 1) {
        return;
    }
    const float smaller = std::min(std::floor(size * room / width), std::ceil(size) - 1);
    group.SetProperty("font-size", std::to_string(std::max(smaller, 1.0f)) + "px");
}

} // namespace

void TopBar::fit(Rml::ElementDocument& document, const Rml::Context& context) {
    Rml::Element* logo = document.GetElementById("logo");
    Rml::Element* tabs = document.GetElementById("nav");
    Rml::Element* links = document.GetElementById("links");
    if (logo == nullptr || tabs == nullptr || links == nullptr) {
        return;
    }

    if (context.GetDimensions() != windowSize_) {
        // Another window size: start again from the full size in launcher.rcss.
        windowSize_ = context.GetDimensions();
        tabs->RemoveProperty("font-size");
        links->RemoveProperty("font-size");
        return;
    }

    const float room = (static_cast<float>(windowSize_.x) - logo->GetOffsetWidth()) / 2 -
                       (kSide + kGap) * context.GetDensityIndependentPixelRatio();
    shrinkToFit(*tabs, room);
    shrinkToFit(*links, room);
}

} // namespace retricky::launcher

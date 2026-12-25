// Keeps the bar along the top of the launcher tidy whatever font it is in.
#pragma once

#include <RmlUi/Core/Types.h>

namespace Rml {
class Context;
class ElementDocument;
} // namespace Rml

namespace retricky::launcher {

// The tabs are on the left of the logo and the site buttons on its right. With
// a wide font (Eurostile Extended Bold is about a third wider than Arial) they
// would lie over the logo, so this makes a group's text smaller until it fits.
class TopBar {
  public:
    // Call after each update of the screens.
    void fit(Rml::ElementDocument& document, const Rml::Context& context);

  private:
    Rml::Vector2i windowSize_ = {0, 0}; // When the text last had its full size.
};

} // namespace retricky::launcher

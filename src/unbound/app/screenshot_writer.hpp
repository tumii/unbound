#pragma once

#include <string>

#include "src/unbound/render_api/screenshot.hpp"

namespace unbound::app {

// Saves RGBA pixel data as a timestamped BMP inside `dir` (created if absent).
// Returns the written path, or empty on failure.
std::string saveScreenshot(ScreenshotPixels const& pixels, std::string const& dir);

}  // namespace unbound::app

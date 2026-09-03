#pragma once

#include <string>

#include "src/unbound/render/screenshot.hpp"

namespace unbound::app {

// Saves RGBA pixel data as a timestamped BMP inside `dir` (created if absent).
// Returns the written path, or empty on failure.
std::string saveScreenshot(ScreenshotPixels const& pixels, std::string const& dir);

/// \brief Saves `pixels` as a BMP at the exact path `path` (its parent directory created if
///   absent), overwriting any file already there -- unlike `saveScreenshot`, the caller names the
///   file, so two calls with the same `path` are reproducible byte-for-byte (no wall-clock name).
/// \detail Used by tools/scene_viewer, which needs deterministic `<out>/<tick_ms>.bmp` names
///   instead of a timestamp. Returns false on a bad path, zero-sized pixels, or the underlying
///   `SDL_SaveBMP` failing; never throws.
[[nodiscard]] bool saveScreenshotTo(ScreenshotPixels const& pixels, std::string const& path);

}  // namespace unbound::app

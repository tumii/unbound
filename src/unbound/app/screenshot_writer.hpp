/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <string>

#include "src/unbound/render/screenshot.hpp"

namespace unbound::app {

/// \brief Saves RGBA pixel data as a timestamped PNG inside `dir` (created if absent).
/// \detail The filename is `screenshot_<local-clock timestamp>.png`, second resolution, so two
///   calls within the same second overwrite each other. Returns the written path (`dir` + "/" +
///   name, `dir` used verbatim, any length), or empty when `pixels` is rejected (see
///   `saveScreenshotTo`'s size rules) or the encoder fails to open/write the file. Prints
///   `[screenshot] <path>` on success. Never throws.
std::string saveScreenshot(ScreenshotPixels const& pixels, std::string const& dir);

/// \brief Saves `pixels` as a PNG at the exact path `path` (its parent directory created if
///   absent), overwriting any file already there -- the caller names the file, so two calls with
///   the same pixels are byte-for-byte identical (no wall-clock name, deterministic encoder).
/// \detail Encodes through the vendored stb_image_write (`stbi_write_png`, 4 channels, stride
///   `width * 4`, stb's default compression). Returns false, writing nothing, when
///   `pixels.width <= 0 || pixels.height <= 0`, when `pixels.data.size() < width * height * 4`
///   (a short buffer is never read past its end), when the parent directory cannot be created
///   (e.g. a path component that is an existing plain file), or when the file cannot be opened
///   or written. Extra trailing bytes in `data` are ignored. Never throws. The written file
///   starts with the 8-byte PNG signature `89 50 4E 47 0D 0A 1A 0A`.
/// \todo ISSUE 26-11-25-22 saveScreenshotTo does not document its success print
[[nodiscard]] bool saveScreenshotTo(ScreenshotPixels const& pixels, std::string const& path);

}  // namespace unbound::app

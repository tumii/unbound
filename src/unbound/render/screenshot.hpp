/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <memory>
#include <vector>

namespace unbound {

/// \brief Captured screenshot pixels: RGBA byte order (R at offset 0, A at offset 3), alpha forced
///   to 255 by the backend. SDL-free -- the app shell encodes these to PNG (app/screenshot_writer)
///   for saving.
struct ScreenshotPixels {
    std::vector<std::uint8_t> data;
    int width = 0;
    int height = 0;
};

/// \brief Owning, nullable handle to a captured screenshot; null means none captured/ready.
using ScreenshotPtr = std::unique_ptr<ScreenshotPixels>;

}  // namespace unbound

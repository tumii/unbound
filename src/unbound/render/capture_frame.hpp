/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <memory>
#include <vector>

namespace unbound {

/// \brief One presented frame read back for a live capture: width x height x 4 bytes in `data`,
///   B,G,R,A per pixel when `bgra`, else R,G,B,A; alpha unspecified. `tag` is the value given to
///   Renderer::requestCaptureFrame for the drawFrame that drew it.
struct CaptureFrame {
    std::uint64_t tag = 0;
    int width = 0;
    int height = 0;
    bool bgra = false;
    std::vector<std::uint8_t> data;
};

/// \brief Owning handle to one captured frame.
using CaptureFramePtr = std::unique_ptr<CaptureFrame>;

}  // namespace unbound

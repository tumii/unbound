#include "src/unbound/render/ui_scale.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace unbound::render {

namespace {

/// \brief The smallest float `l` with `l >= pixels / scale` (exact) and
///   `static_cast<int>(l * scale) == pixels`.
/// \pre pixels > 0 && scale > 0, scale a multiple of k_ui_scale_step.
float logicalExtent(int pixels, float scale) {
    float extent = static_cast<float>(pixels) / scale;
    auto const fits = [&](float l) {
        return static_cast<double>(l) * static_cast<double>(scale) >= static_cast<double>(pixels) &&
               static_cast<int>(l * scale) == pixels;
    };
    while (!fits(extent)) {
        extent = std::nextafter(extent, std::numeric_limits<float>::infinity());
    }
    while (true) {
        float const lower = std::nextafter(extent, 0.0f);
        if (!fits(lower)) {
            break;
        }
        extent = lower;
    }
    return extent;
}

}  // namespace

UiViewport uiViewport(int pixel_width, int pixel_height) {
    int const steps = std::max(1, std::min(pixel_width / 320, pixel_height / 180));
    float const scale = k_ui_scale_step * static_cast<float>(steps);
    return UiViewport{.width = logicalExtent(pixel_width, scale),
                      .height = logicalExtent(pixel_height, scale),
                      .scale = scale};
}

}  // namespace unbound::render

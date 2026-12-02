/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <optional>

#include "unbound/common/sign_content.hpp"
#include "unbound/structure/layer_style.hpp"

namespace unbound {

/// \brief A text sign placed in the world by a map (3D only, never solid, never in the sim).
/// \detail Millimetres, world frame: `x_mm`/`y_mm`/`z_mm` is the text block's centre, `height_mm`
///   one line's cap height (> 0). `yaw_rad`, when set, is the world yaw (CCW from +x) the readable
///   face looks toward; unset, the sign turns about z to face the camera. `max_distance_mm` 0 =
///   drawn at any distance. `color` straight RGBA in [0, 1]; the 3D view draws signs
///   opaque, so its alpha is stored and round-tripped but has no visible effect. Equality compares
///   every field.
struct MapSign {
    SignContent content;
    double x_mm = 0.0;
    double y_mm = 0.0;
    double z_mm = 0.0;
    double height_mm = 0.0;
    std::optional<double> yaw_rad;
    LayerRgba color{.r = 1.0F, .g = 1.0F, .b = 1.0F, .a = 1.0F};
    double max_distance_mm = 0.0;

    /// \brief Field-wise equality.
    friend bool operator==(MapSign const&, MapSign const&) = default;
};

}  // namespace unbound

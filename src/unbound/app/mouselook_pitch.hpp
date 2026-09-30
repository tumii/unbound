#pragma once

#include <algorithm>

#include "src/unbound/render/camera_pose.hpp"
#include "src/unbound/render/renderer_api.hpp"
#include "src/unbound/render/view_tuning.hpp"

// The shared third/first-person mouselook pitch clamp: pure data/algorithm
// leaf so the shell (main.cpp, which must not name a concrete renderer's
// internals -- see the `main` cc_binary comment) and any test can use it
// without pulling in view_cameras or a render backend.
namespace unbound::app {

/// \brief Pitch bound for `view_mode`: third-person clamps to the camera-tilt limit
///   (keeps the orbiting chase camera from swinging under/over the ego), first-person to
///   the near-vertical gimbal-flip limit (no chase camera to protect).
/// \detail `k_side` never drives a mouselook camera; it returns the third-person bound
///   defensively so the function stays total.
[[nodiscard]] inline double pitchLimitForView(unbound::ViewMode view_mode) {
    switch (view_mode) {
        case unbound::ViewMode::k_first:
            return render::k_first_pitch_limit;
        case unbound::ViewMode::k_third:
        case unbound::ViewMode::k_side:
            return render::k_third_pitch_limit;
    }
    return render::k_third_pitch_limit;  // unreachable; keeps the switch exhaustive
}

/// \brief Clamps `pitch` to the bound for `view_mode`.
/// \detail Used both for the live per-frame mouse-drag integration and to re-clamp the
///   retained pitch on a third<->first transition (the two views share one pitch value,
///   so a steep first-person look must not leak past third-person's tighter bound).
[[nodiscard]] inline double clampMouselookPitch(double pitch, unbound::ViewMode view_mode) {
    double const limit = pitchLimitForView(view_mode);
    return std::clamp(pitch, -limit, limit);
}

}  // namespace unbound::app

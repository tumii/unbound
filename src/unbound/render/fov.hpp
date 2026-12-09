/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>

// Pure field-of-view math for the 3D view: range normalisation, key/wheel
// command application, the render-side glide toward a target, and the
// horizontal -> vertical FOV conversion the projection matrix consumes.
// Dependency-free -- no SDL, no ImGui, no other render leaf -- so both the
// shell (shell/fov_input.hpp) and the 3D backend can use it without a cycle.
// Degrees throughout are HORIZONTAL field of view at the viewport's real
// aspect ratio; radians are used only for the vertical result callers feed
// straight into Camera3D::vertical_fov.
namespace unbound::render {

/// \brief Hard bounds of every FOV value the game accepts, in horizontal degrees; the config
///   schema's fov_*_deg fields carry the same two numbers (shell/fov_input_test.cc pins them
///   equal).
inline constexpr int k_fov_hard_min_deg = 10;
inline constexpr int k_fov_hard_max_deg = 170;

/// \brief An ordered FOV range: `lo_deg <= rest_deg <= hi_deg`, all within the hard bounds.
struct FovRange {
    double lo_deg = k_fov_hard_min_deg;
    double rest_deg = 90.0;
    double hi_deg = k_fov_hard_max_deg;
};

/// \brief Orders the three config values (fov_min_deg, fov_deg, fov_max_deg) into a FovRange.
/// \detail Each input is first clamped to [k_fov_hard_min_deg, k_fov_hard_max_deg]; then
///   `lo = min` of the three, `hi = max` of the three, `rest = rest_deg`. A reversed pair
///   (min > max) or coincident values therefore never produce an inverted or invalid range.
///   Pure.
[[nodiscard]] FovRange normalizeFovRange(int min_deg, int rest_deg, int max_deg);

/// \brief This frame's FOV key commands: `hold_*` are levels (held right now), the rest are
///   rising edges (one true per key press / wheel notch).
struct FovCommands {
    bool hold_in = false;
    bool hold_out = false;
    bool step_in = false;
    bool step_out = false;
    bool set_min = false;
    bool set_max = false;
    bool reset = false;
};

/// \brief The stepped FOV the player has dialled in, in horizontal degrees; survives across
///   frames, holds and view switches. The shell seeds it with fov_deg.
struct FovControlState {
    double base_deg = 90.0;
};

/// \brief Applies one frame's commands to `state` and returns the FOV target for this frame.
/// \detail Order: (1) `state->base_deg` is clamped into `[range.lo_deg, range.hi_deg]`; (2) at
///   most one set applies, precedence `reset` (-> rest) over `set_min` (-> lo) over `set_max`
///   (-> hi); (3) `step_in` subtracts `step_deg`, `step_out` adds it (both together cancel),
///   clamped to the range; the result is stored back in `state`. The RETURN value is `lo_deg`
///   while `hold_in && !hold_out`, `hi_deg` while `hold_out && !hold_in`, and `base_deg`
///   otherwise -- a hold never modifies `state`, so releasing it returns to the stepped base.
///   `step_deg <= 0` makes both steps no-ops. Pure apart from `state`.
/// \pre `range` is ordered (as normalizeFovRange returns it). An unordered range is a caller bug:
///   the clamp then yields whatever std::clamp gives for lo > hi (undefined by the standard).
[[nodiscard]] double applyFovCommands(FovControlState* state, FovRange const& range,
                                      double step_deg, FovCommands const& commands);

/// \brief The renderer-side glide from the last target to the current one.
struct FovTransition {
    double current_deg = 90.0;
    double start_deg = 90.0;
    double target_deg = 90.0;
    std::int64_t start_ns = -1;  ///< -1 until the first advance
};

/// \brief Advances `state` toward `target_deg` and returns the FOV to render this frame.
/// \detail The first call ever (`state->start_ns < 0`) snaps `current`, `start` and `target`
///   to `target_deg` and returns it -- no glide from the struct's placeholder. When
///   `target_deg != state->target_deg` the glide restarts: `start_deg = current_deg`,
///   `start_ns = now_ns`. Then, with `t = (now_ns - start_ns) / (transition_ms * 1e6)` clamped
///   to [0, 1] (`transition_ms <= 0` means `t = 1`), `current = start + (target - start) * t`.
///   Linear in degrees. A `now_ns` before `start_ns` gives `t = 0`. Pure apart from `state`.
[[nodiscard]] double advanceFovTransition(FovTransition* state, double target_deg,
                                          double transition_ms, std::int64_t now_ns);

/// \brief Vertical FOV in radians for a horizontal FOV of `horizontal_deg` on a viewport of
///   `aspect` = width / height: `2 * atan(tan(h / 2) / aspect)`.
/// \pre `0 < horizontal_deg < 180` and `aspect > 0` (the callers pass config-bounded degrees and
///   a window that is at least 320 x 240); violated -> asserted in debug builds, meaningless
///   value in release.
/// \detail `aspect == 1` returns exactly the horizontal angle in radians; a wider viewport
///   returns a smaller vertical angle (the horizontal span is what the number fixes).
[[nodiscard]] double verticalFovRad(double horizontal_deg, double aspect);

/// \brief How far below the viewport centre, in pixels, a direction at `elevation_rad` in the
///   camera's own vertical plane projects for a perspective camera pitched at `camera_pitch_rad`
///   with vertical FOV `vertical_fov_rad` on a viewport `viewport_h_px` tall (negative = above).
/// \pre `0 < vertical_fov_rad < pi`; `viewport_h_px >= 0`; the angles finite.
/// \detail With `d = elevation_rad - camera_pitch_rad` clamped to `[-pi/2 + 1e-3, pi/2 - 1e-3]`,
///   the result is `-(viewport_h_px / 2) * tan(d) / tan(vertical_fov_rad / 2)`, clamped to
///   `[-viewport_h_px / 2, +viewport_h_px / 2]` (a direction off screen pins the mark to the
///   edge). So `d == 0` gives 0, a direction above the view gives a negative offset (screen y
///   grows downward), and one on the top or bottom FOV edge gives `-/+ viewport_h_px / 2`. Pure.
[[nodiscard]] double crosshairOffsetYPx(double elevation_rad, double camera_pitch_rad,
                                        double vertical_fov_rad, double viewport_h_px);

}  // namespace unbound::render

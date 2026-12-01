/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/fov.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <numbers>

namespace unbound::render {

namespace {

[[nodiscard]] double clampDeg(double deg) {
    return std::clamp(deg, static_cast<double>(k_fov_hard_min_deg),
                      static_cast<double>(k_fov_hard_max_deg));
}

}  // namespace

FovRange normalizeFovRange(int min_deg, int rest_deg, int max_deg) {
    double const lo_in = clampDeg(static_cast<double>(min_deg));
    double const rest_in = clampDeg(static_cast<double>(rest_deg));
    double const hi_in = clampDeg(static_cast<double>(max_deg));
    FovRange range;
    range.lo_deg = std::min({lo_in, rest_in, hi_in});
    range.hi_deg = std::max({lo_in, rest_in, hi_in});
    range.rest_deg = rest_in;
    return range;
}

double applyFovCommands(FovControlState* state, FovRange const& range, double step_deg,
                        FovCommands const& commands) {
    state->base_deg = std::clamp(state->base_deg, range.lo_deg, range.hi_deg);

    if (commands.reset) {
        state->base_deg = range.rest_deg;
    } else if (commands.set_min) {
        state->base_deg = range.lo_deg;
    } else if (commands.set_max) {
        state->base_deg = range.hi_deg;
    }

    if (step_deg > 0.0) {
        if (commands.step_in) state->base_deg -= step_deg;
        if (commands.step_out) state->base_deg += step_deg;
        state->base_deg = std::clamp(state->base_deg, range.lo_deg, range.hi_deg);
    }

    if (commands.hold_in && !commands.hold_out) return range.lo_deg;
    if (commands.hold_out && !commands.hold_in) return range.hi_deg;
    return state->base_deg;
}

double advanceFovTransition(FovTransition* state, double target_deg, double transition_ms,
                            std::int64_t now_ns) {
    if (state->start_ns < 0) {
        state->current_deg = target_deg;
        state->start_deg = target_deg;
        state->target_deg = target_deg;
        state->start_ns = now_ns;
        return state->current_deg;
    }

    if (target_deg != state->target_deg) {
        state->start_deg = state->current_deg;
        state->target_deg = target_deg;
        state->start_ns = now_ns;
    }

    if (transition_ms <= 0.0) {
        state->current_deg = state->target_deg;
        return state->current_deg;
    }

    double const elapsed_ns = static_cast<double>(now_ns - state->start_ns);
    double const t = std::clamp(elapsed_ns / (transition_ms * 1e6), 0.0, 1.0);
    state->current_deg = state->start_deg + (state->target_deg - state->start_deg) * t;
    return state->current_deg;
}

double verticalFovRad(double horizontal_deg, double aspect) {
    assert(horizontal_deg > 0.0 && horizontal_deg < 180.0);
    assert(aspect > 0.0);
    double const horizontal_rad = horizontal_deg * (std::numbers::pi / 180.0);
    return 2.0 * std::atan(std::tan(horizontal_rad * 0.5) / aspect);
}

double crosshairOffsetYPx(double elevation_rad, double camera_pitch_rad, double vertical_fov_rad,
                          double viewport_h_px) {
    double const limit = std::numbers::pi / 2.0 - 1e-3;
    double const delta = std::clamp(elevation_rad - camera_pitch_rad, -limit, limit);
    double const half = viewport_h_px / 2.0;
    double const offset = -half * std::tan(delta) / std::tan(vertical_fov_rad / 2.0);
    return std::clamp(offset, -half, half);
}

}  // namespace unbound::render

/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cmath>
#include <numbers>

#include "unbound/common/vec3.hpp"
#include "unbound/modelling/suit/thruster.hpp"

// The hover fan: the outward exhaust each thruster role shows while its agent hovers nearly
// still. Presentation only; data apart from the rule (render/entity_effects.hpp). Header-only.
namespace unbound {

/// \brief The speed (mm/s) below which a hovering agent's pods show the hover fan instead of the
///   braking thrust (engineering).
inline constexpr double k_thruster_hover_fan_speed_mm_s = 500.0;

/// \brief The hover-fan exhaust of a pod with `role` on `side`, unit, in its bone's `(right,
///   forward, up)` axes.
/// \detail With `σ = 1` on `k_right` and `-1` on `k_left`: `k_shoulder` `(σ, 0, 1) / √2` (up and
///   out); `k_waist` `(σ, 0, 0)` (straight out); `k_heel_outer` `(σ, 0, -1) / √2` (down and out);
///   `k_heel_inner` `(-σ, 0, -1) / √2` (down and in); the mains `(σ sin θ, 0, -cos θ)` with `θ`
///   15° (`k_main_rear`), 30° (`k_main_lower`), 45° (`k_main_upper`), 60° (`k_main_lower_outer`)
///   out from straight down. Twins mirror in `right`; no component forward. Pure.
[[nodiscard]] inline Vec3<double> thrusterHoverFanAxis(ThrusterRole role, ThrusterSide side) {
    double const sigma = side == ThrusterSide::k_right ? 1.0 : -1.0;
    double const h = std::numbers::sqrt2 / 2.0;
    double theta_deg = 0.0;
    switch (role) {
        case ThrusterRole::k_shoulder:
            return Vec3<double>{sigma * h, 0.0, h};
        case ThrusterRole::k_waist:
            return Vec3<double>{sigma, 0.0, 0.0};
        case ThrusterRole::k_heel_outer:
            return Vec3<double>{sigma * h, 0.0, -h};
        case ThrusterRole::k_heel_inner:
            return Vec3<double>{-sigma * h, 0.0, -h};
        case ThrusterRole::k_main_rear:
            theta_deg = 15.0;
            break;
        case ThrusterRole::k_main_lower:
            theta_deg = 30.0;
            break;
        case ThrusterRole::k_main_upper:
            theta_deg = 45.0;
            break;
        case ThrusterRole::k_main_lower_outer:
            theta_deg = 60.0;
            break;
    }
    double const theta = theta_deg * std::numbers::pi / 180.0;
    return Vec3<double>{sigma * std::sin(theta), 0.0, -std::cos(theta)};
}

}  // namespace unbound

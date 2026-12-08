/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>

#include "unbound/common/vec3.hpp"

namespace unbound {

// Fixed-point angle quantization for wire-carried view angles (see
// PlayerInputState::view_yaw/view_pitch). Pure, leaf-level math -- no
// mp-units, no sim state -- so the wire struct stays plain integers.
// Convention: a full circle (2*pi) maps to 65536 quantum units, so a uint16
// yaw wraps modularly for free and a quarter turn (pi/2, i.e. 90 deg) is
// exactly 16384 units.
inline constexpr double k_angle_units_per_turn = 65536.0;  // uint16 range == one full circle
inline constexpr std::int16_t k_pitch_quarter_turn_units = 16384;  // pi/2 clamp bound (+/-90 deg)

namespace detail {
inline constexpr double k_two_pi = 2.0 * std::numbers::pi_v<double>;
inline constexpr double k_units_per_radian = k_angle_units_per_turn / k_two_pi;
inline constexpr double k_radians_per_unit = k_two_pi / k_angle_units_per_turn;
}  // namespace detail

/// \brief Rounds `radians` to the nearest yaw quantum, wrapping into [0, 2*pi) via
/// uint16 overflow; any real input is well-defined and exact 0 maps to 0.
[[nodiscard]] inline std::uint16_t yawToQuantum(double radians) {
    long long const rounded = std::llround(radians * detail::k_units_per_radian);
    return static_cast<std::uint16_t>(static_cast<std::uint64_t>(rounded));
}

/// \brief Converts a quantized yaw back to radians in [0, 2*pi).
[[nodiscard]] inline double yawFromQuantum(std::uint16_t units) {
    return static_cast<double>(units) * detail::k_radians_per_unit;
}

/// \brief Clamps `radians` to [-pi/2, +pi/2], then rounds to the nearest pitch
/// quantum; exact 0 maps to 0.
[[nodiscard]] inline std::int16_t pitchToQuantum(double radians) {
    double const clamped =
        std::clamp(radians, -std::numbers::pi_v<double> / 2.0, std::numbers::pi_v<double> / 2.0);
    long long const rounded = std::llround(clamped * detail::k_units_per_radian);
    return static_cast<std::int16_t>(
        std::clamp<long long>(rounded, -k_pitch_quarter_turn_units, k_pitch_quarter_turn_units));
}

/// \brief Converts a quantized pitch back to radians in [-pi/2, +pi/2].
[[nodiscard]] inline double pitchFromQuantum(std::int16_t units) {
    return static_cast<double>(units) * detail::k_radians_per_unit;
}

/// \brief Converts a signed angular rate in radians/second to the same quantized-angle-units
/// convention `yawToQuantum` uses for a position, so a fixed-point wire-carried turn rate (e.g.
/// `DeployableLive::aim_yaw_rate`) stays in the one unit family every quantized angle here does.
[[nodiscard]] constexpr double angleUnitsPerSecondFromRadians(double radians_per_second) {
    return radians_per_second * detail::k_units_per_radian;
}

/// \brief The inverse of `angleUnitsPerSecondFromRadians`: quantized-angle units/second to
/// radians/second.
[[nodiscard]] constexpr double radiansFromAngleUnitsPerSecond(double units_per_second) {
    return units_per_second * detail::k_radians_per_unit;
}

/// \brief The unit aim direction of `(yaw, pitch)` radians: `(cos p cos y, cos p sin y, sin p)`,
///   + pitch up -- the formula `render/camera3d.hpp`'s camera basis and the first-person camera
///   use.
[[nodiscard]] inline Vec3<double> aimDirFromYawPitch(double yaw_rad, double pitch_rad) {
    double const cos_pitch = std::cos(pitch_rad);
    return {cos_pitch * std::cos(yaw_rad), cos_pitch * std::sin(yaw_rad), std::sin(pitch_rad)};
}

}  // namespace unbound

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>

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

// radians -> quantized yaw. Rounds to the nearest quantum and wraps into
// [0, 2*pi) automatically (uint16 overflow == modular wraparound), so any real
// input -- negative, past 2*pi, or exact -- lands on a well-defined unit and an
// exact 0 maps to exactly 0.
[[nodiscard]] inline std::uint16_t yawToQuantum(double radians) {
    long long const rounded = std::llround(radians * detail::k_units_per_radian);
    return static_cast<std::uint16_t>(static_cast<std::uint64_t>(rounded));
}

// quantized yaw -> radians in [0, 2*pi).
[[nodiscard]] inline double yawFromQuantum(std::uint16_t units) {
    return static_cast<double>(units) * detail::k_radians_per_unit;
}

// radians -> quantized pitch. Clamps to [-pi/2, +pi/2] then rounds to the
// nearest quantum, so the result is always in [-16384, +16384]; an exact 0
// maps to exactly 0.
[[nodiscard]] inline std::int16_t pitchToQuantum(double radians) {
    double const clamped =
        std::clamp(radians, -std::numbers::pi_v<double> / 2.0, std::numbers::pi_v<double> / 2.0);
    long long const rounded = std::llround(clamped * detail::k_units_per_radian);
    return static_cast<std::int16_t>(
        std::clamp<long long>(rounded, -k_pitch_quarter_turn_units, k_pitch_quarter_turn_units));
}

// quantized pitch -> radians in [-pi/2, +pi/2].
[[nodiscard]] inline double pitchFromQuantum(std::int16_t units) {
    return static_cast<double>(units) * detail::k_radians_per_unit;
}

}  // namespace unbound

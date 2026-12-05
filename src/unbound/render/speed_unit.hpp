/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

// The display unit a player's speed reading is drawn in: the `player` config's `speed_unit` field
// and the arithmetic hud_bar_values.hpp's speed stat renders through. A leaf header with no
// dependencies at all, so render:api (HudState) and `config` (via the token string, never this
// enum) can each reach the concept from their own side without an include cycle.
namespace unbound::render {

/// \brief The display unit for speed readings; the `player` config's `speed_unit` token words are
///   `kmh` | `ms` | `mph`, in this order.
enum class SpeedUnit : std::uint8_t { k_kmh, k_ms, k_mph };

/// \brief Parses a config token: "kmh" -> k_kmh, "ms" -> k_ms, "mph" -> k_mph; anything else
///   (case-sensitive, including "") -> nullopt. Pure.
[[nodiscard]] constexpr std::optional<SpeedUnit> speedUnitFromToken(std::string_view token) {
    if (token == "kmh") return SpeedUnit::k_kmh;
    if (token == "ms") return SpeedUnit::k_ms;
    if (token == "mph") return SpeedUnit::k_mph;
    return std::nullopt;
}

/// \brief The config token for `unit` (inverse of speedUnitFromToken). Pure.
[[nodiscard]] constexpr std::string_view speedUnitToken(SpeedUnit unit) {
    switch (unit) {
        case SpeedUnit::k_kmh:
            return "kmh";
        case SpeedUnit::k_ms:
            return "ms";
        case SpeedUnit::k_mph:
            return "mph";
    }
    return "kmh";
}

/// \brief The caption drawn under a speed bar: "km/h", "m/s", "mph". Pure.
[[nodiscard]] constexpr std::string_view speedUnitCaption(SpeedUnit unit) {
    switch (unit) {
        case SpeedUnit::k_kmh:
            return "km/h";
        case SpeedUnit::k_ms:
            return "m/s";
        case SpeedUnit::k_mph:
            return "mph";
    }
    return "km/h";
}

/// \brief `speed_mm_per_s` expressed in `unit`.
/// \detail km/h = v * 3.6 / 1000; m/s = v / 1000; mph = km/h / 1.609344 (1 mile = 1609.344 m).
///   Linear in `speed_mm_per_s` (no clamping, no rounding): 0 maps to 0 in every unit, and a
///   negative input yields a negative result of the same magnitude relationship. Pure.
[[nodiscard]] constexpr double speedInUnit(double speed_mm_per_s, SpeedUnit unit) {
    switch (unit) {
        case SpeedUnit::k_kmh:
            return speed_mm_per_s * 3.6 / 1000.0;
        case SpeedUnit::k_ms:
            return speed_mm_per_s / 1000.0;
        case SpeedUnit::k_mph:
            return speed_mm_per_s * 3.6 / 1000.0 / 1.609344;
    }
    return speed_mm_per_s * 3.6 / 1000.0;
}

}  // namespace unbound::render

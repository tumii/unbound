/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <algorithm>

#include "unbound/common/fundamental_types.hpp"  // for U8, F32

namespace unbound {
inline namespace common {

/// @brief Exact color in 32bit
struct Color {
    U8 r;  ///< red
    U8 g;  ///< green
    U8 b;  ///< blue
    U8 a;  ///< alpha

    /// @brief exact, channel-wise equality
    [[nodiscard]] constexpr bool operator==(Color const&) const noexcept = default;
};

/// @brief Floating-point representation of \ref Color
struct ColorF32 {
    F32 r;  ///< red
    F32 g;  ///< green
    F32 b;  ///< blue
    F32 a;  ///< alpha
};

/// @brief Explicit conversion from \ref Color to \ref ColorF32 ([0-255] -> [0.F,1.F])
[[nodiscard]] constexpr inline ColorF32 toFloat(Color const& c) noexcept {
    return {static_cast<F32>(c.r) / 255.F,  //
            static_cast<F32>(c.g) / 255.F,  //
            static_cast<F32>(c.b) / 255.F,  //
            static_cast<F32>(c.a) / 255.F};
}

/// @brief Even (50/50) blend of \p a and \p b, per channel incl. alpha, rounded down
[[nodiscard]] constexpr Color mix(Color const& a, Color const& b) noexcept {
    auto const avg = [](U8 x, U8 y) { return static_cast<U8>((x + y) / 2); };
    return {avg(a.r, b.r), avg(a.g, b.g), avg(a.b, b.b), avg(a.a, b.a)};
}

/// @brief \p base moved \p percent % of the way toward \p over, per RGB channel, rounded to
///   nearest (half up): `(base * (100 - p) + over * p + 50) / 100` with `p = clamp(percent, 0,
///   100)`.
/// @details Alpha is \p base's. 0 (or less) returns \p base exactly; 100 (or more) returns
///   \p over's RGB with \p base's alpha. Identical inputs return the input for any percent.
[[nodiscard]] constexpr Color mixPercent(Color const& base, Color const& over,
                                         int percent) noexcept {
    int const p = std::clamp(percent, 0, 100);
    auto const lerp = [p](U8 x, U8 y) {
        return static_cast<U8>((x * (100 - p) + y * p + 50) / 100);
    };
    return {lerp(base.r, over.r), lerp(base.g, over.g), lerp(base.b, over.b), base.a};
}

}  // namespace common
}  // namespace unbound
#pragma once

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

}  // namespace common
}  // namespace unbound
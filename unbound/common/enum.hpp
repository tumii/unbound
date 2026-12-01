/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>      // for size_t
#include <type_traits>  // for is_enum_v, underlying_type_t

namespace unbound {
inline namespace common {

/// @brief C++20 stand-in for C++23 <tt>std::to_underlying</tt>
template <typename E>
    requires std::is_enum_v<E>
[[nodiscard]] constexpr std::underlying_type_t<E> toUnderlying(E e) noexcept {
    return static_cast<std::underlying_type_t<E>>(e);
}

/// @brief true iff every entry of \p table sits at the index of its own \c type member
/// @details for description tables indexed by an enum; use in a \c static_assert next to the table
template <typename Table>
[[nodiscard]] consteval bool isKeyedByIndex(Table const& table) {
    for (std::size_t i = 0; i < table.size(); ++i) {
        if (static_cast<std::size_t>(toUnderlying(table[i].type)) != i) {
            return false;
        }
    }
    return true;
}

}  // namespace common
}  // namespace unbound
